/**
 * @file StationSplit.cpp
 * @brief One station's data rows: the measurement update and the column split into the shared border and the local block.
 */

#include "network/solve/StationEntry.hpp"   // networkSingleBandConstellations
#include "network/assembly/StationSplit.hpp"
#include "network/assembly/StationBuild.hpp"   // StationBuild, StationCarryFrame
#include "network/driver/Epoch.hpp"
#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/solve/Estimator.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/carry/Coupling.hpp"
#include "network/assembly/ParamInventory.hpp"
#include "network/assembly/LocalBirth.hpp"   // networkBirthLocalStates
#include "network/assembly/StationRows.hpp"   // networkStationRows
#include "network/state/Entities.hpp"       // net::satKey
#include "network/state/StationParams.hpp"
#include "filter/StateKeySchema.hpp"
#include "rinex/MultiRinexSync.hpp"
#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include "rinex/MultiRinexSync.hpp"
#include "network/solve/Estimator.hpp"
#include "filter/IlsCore.hpp"                 // producer-side network AR: ils::ilsFix
#include "network/solve/Sbasis.hpp"
#include "network/assembly/ExtraBandScope.hpp"  // the extra-band / primary-pair predicates
#include "network/assembly/SecondCodeScope.hpp" // secondCodeCellEdges, the two cell edges
#include "network/assembly/SecondPhaseScope.hpp" // the cell edges + the witness
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector
#include "network/carry/CarryVce.hpp"        // LS-VCE carry-row variance-component monitor
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "network/ar/SdEwlAr.hpp"               // the shared EWL band table (sdEwlBands)
#include "network/carry/Coupling.hpp"       // conditional coupling-row builder
#include "network/assembly/ParamInventory.hpp" // the parameter inventory and the receiver IFB rule
#include "network/assembly/Contributions.hpp" // row tags and the contribution tallies
#include "network/qc/PrefitCensus.hpp"   // structural fuse
#include "network/diag/ShDevVtec.hpp"     // networkShDevCarryAge
#include "network/assembly/StationBuild.hpp"  // networkAssemblyTally
#include "network/solve/SolveStations.hpp" // the consume and the in-solve track
#include "network/solve/ChainDatum.hpp"    // networkEq34PinAudit
#include "network/ar/ArSuspect.hpp"      // arSuspectNote: the AR search's suspect-corner stamps
#include "filter/StateKeySchema.hpp"
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation / StationAssembly / carry PODs
#include "network/qc/RobustStats.hpp"   // median/MAD robust attribution helpers
#include "logging/CsvRotator.hpp"     // size-based rotation of the unbounded service CSVs
#include "network/diag/RunTraces.hpp" // trace-stream ownership + open logic + roster + FlagRate
#include "network/state/RunContext.hpp"    // ctx: knobs + carry state + service counters
#include "network/driver/SetupResult.hpp"   // setup-phase handoff (setup) + navAvailabilityGpsSeconds
#include "slip/MwSlipDetector.hpp"      // phase-leveling slip repair
#include "slip/TurboEditResolver.hpp"   // per-signal MW+GF integer repair
#include "slip/IfPhaseSlipDetector.hpp" // IF-phase between-sat/between-epoch slip detection
#include "network/slip/SlipQc.hpp"       // slip-QC pure helpers: ifElevMap / parseIfPairResetKey
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"    // identity reads (systemOfSat, ObservableId, ...), carriers
#include "common/PppUtils.hpp"        // signal wavelengths for the DD fractional-cycle diagnostic
#include "math/TimeUtils.hpp"
#include "math/Coordinates.hpp"
#include <Eigen/Dense>
#include <Eigen/Core>          // Eigen::setNbThreads / nbThreads: Eigen is pinned to 1 thread inside the per-station OpenMP region, which avoids nested oversubscription and keeps the result deterministic
#include <fmt/format.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <ctime>
#include <deque>
#include <random>
#include <limits>
#include <fstream>
#include <map>
#include <memory>
#include <numeric>             // std::iota
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun

namespace GnssProcessor {

// ---- PASS B station steps ----

StationStep networkStationDataRows(StationBuild& build) {
    // ---- From the station build ----
    const NetworkRunContext& ctx = build.ctx;
    const GnssConfig& config_ = build.config;
    const NetworkEstimator& est = build.est;
    const std::vector<std::vector<PppObservation>>& modeled = build.pass_a.modeled;
    const int i = build.i;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    // ---- End of the bindings ----

    // The station's births, then its rows over the set they leave.
    const StationRowContext row_ctx = rowContextOf(config_, st);
    networkBirthLocalStates(row_ctx, st.params, modeled[i]);
    build.rows = networkStationRows(row_ctx, st.params, modeled[i], &st.pin_leg_known_cb);
    const StationDataRows& rows = build.rows;
    if (rows.innovations.size() == 0) {
        R.empty_innov = true;
        return StationStep::Done;
    }
    if (rows.n_slots != st.params.slots.size()) {
        R.state_mismatch = true;
        R.err = fmt::format("{} vs {}", rows.n_slots, st.params.slots.size());
        return StationStep::Done;
    }

    // Alias into the assembly slot so the slot->A_r column map survives
    // for the later steps and the post-solve readers.
    std::map<int, int>& h2local = R.h2local;
    std::vector<ParamDisposition> col_disp;
    // The split tags its data rows (kind, satellite, signal) in its own
    // weight passes; every later step that appends rows appends their tags in
    // lockstep (StationAssembly::row_tags).  Every reader that asks what a row is
    // reads its tag (network/assembly/RowClassify).
    networkSplitStation(config_, st, est, rows, ctx.param_inventory.rx_ifb,
                         R.A_s, R.A_r, R.w, R.y, h2local, col_disp, R.row_tags);
    R.n_data_rows = R.A_s.rows();
    // The station's parameter set takes the disposition the split just gave each column and
    // sorts the shared parameters a gate withheld from the station this epoch.  The parameter
    // inventory records it into this station's own slot (no shared write; drained serially
    // after the parallel produce).
    settleStationParams(st.params, col_disp);
    recordStationParams(st.params, i, R.param_inv);
    return StationStep::Next;
}

// The split of a station's data rows into the shared border A_s (clock, phase-bias and
// code-bias columns) and the local nuisance block A_r (every slot except the held coordinates, the
// shared slots, the receiver IFBs and receiver phase biases held at their seed, and the unobserved
// slots).  First, per slot of the set, the disposition the split gives it (the parameter inventory
// records it; each branch below sets one) and the slot -> A_r-column map (read by the later steps, the
// harvest and the traces); then every Jacobian entry of the rows goes to its slot's border or local column.
// No dense matrix of rows by slots is formed.  The receiver IFB drop reads the run's rule,
// built once in NetworkRunContext.
void networkSplitStation(const GnssConfig& config_, NetStation& st, const NetworkEstimator& est,
                         const StationDataRows& rows, const RxIfbRule& ifb_rule,
                         Eigen::MatrixXd& A_s, Eigen::MatrixXd& A_r, Eigen::VectorXd& w,
                         Eigen::VectorXd& y, std::map<int, int>& h2local,
                         std::vector<ParamDisposition>& col_disp, std::vector<RowTag>& tags) {
    const Eigen::Index m       = rows.rows();
    const Eigen::Index nstate  = static_cast<Eigen::Index>(rows.n_slots);
    const Eigen::Index nshared = est.numShared();
    A_s = Eigen::MatrixXd::Zero(m, nshared);
    col_disp.assign(static_cast<std::size_t>(nstate), ParamDisposition::Unobserved);

    // The border column of each shared slot (a slot is one parameter, so it has one).  A border
    // column that two entries name takes the partials of the later entry in the order of the
    // three loops below, and both slots count as shared.
    std::set<int> shared_cols;  // slots that map to the shared border
    std::vector<Eigen::Index> border_of(static_cast<std::size_t>(nstate), -1);
    std::vector<int> border_owner(static_cast<std::size_t>(nshared), -1);
    const auto toBorder = [&](int slot, Eigen::Index col) {
        border_of[static_cast<std::size_t>(slot)]   = col;
        border_owner[static_cast<std::size_t>(col)] = slot;
        shared_cols.insert(slot);
    };
    for (const auto& kv : st.params.shared.sat_clock) {
        Eigen::Index col;
        try { col = est.clockColumn(net::satKey(kv.first)); } catch (...) { continue; }
        toBorder(kv.second, col);
    }
    for (const auto& kv : st.params.shared.sat_phase_bias) {
        Eigen::Index col;
        try { col = est.phaseBiasColumn(net::satKey(kv.first.sat), net::signalKey(kv.first.signal)); }
        catch (...) { continue; }
        toBorder(kv.second, col);
    }
    // Satellite code bias: each per-(sat,signal) slot with a registered column goes to the shared border (one the
    // code-pair admission keeps out has none and stays a local column).  The set holds only the network-owned
    // satellite code biases; GLONASS has none (code-only scope).
    for (const auto& kv : st.params.shared.sat_code_bias) {
        Eigen::Index col;
        try { col = est.codeBiasColumn(net::satKey(kv.first.sat), kv.first.signal.obsCode(ObsType::Code)); }
        catch (...) { continue; }
        toBorder(kv.second, col);
    }

    // Receiver inter-frequency-bias (IFB) columns on the bands outside each
    // constellation's clock-reference pair (the "<sys>_IFB<band>" states, e.g.
    // GPS_IFB5): two treatments, chosen once per run by the declared rule
    // (networkRxIfbRule, passed in as ifb_rule).  The receiver DCB between
    // the two pair bands ("<sys>_DCB") is always kept, and the GLONASS per-slot IFB (a
    // different form, not governed by the rule) is untouched.
    //
    //  - Dropped (network.estimate_sat_code_bias on, the knob below off): the column is
    //    left out of the local block and held at the value its birth seed gave it on the station's first epoch (a
    //    column born later, or born again after an epoch without its code, is held at 0), so it enters every
    //    extra-band code row as a constant.  The station's geometry-free level direction (slant ionosphere level,
    //    receiver DCB and ambiguities moving together, which leaves every pair-band row
    //    unchanged) needs the extra-band delay to move with it, so the held value closes
    //    that direction with the extra-band code rows' information.  The drop was
    //    introduced under a GIM posture (GIM rows leaving each station's level
    //    almost free, the legacy pivot datum, rank tolerance 1e-9), with the record that
    //    keeping the column drove the per-constellation L5Q phase-bias common mode below
    //    the null-space cutoff and withheld the epoch.  The likely mechanism (a rank model
    //    of the observation equations, not a run): with the column kept, the level
    //    direction of a station whose ambiguities are pinned was closed only by the GIM
    //    common mode, and its footprint on the shared columns is that phase-bias common
    //    mode.  The rule's premise (the GIM weighting leaves the level free to absorb the
    //    delay) is false without the weighting (network.w6_iono_constraint none, the
    //    goldens); the held value is then a seed error in every extra-band code row, and
    //    the parameter inventory prints a WARNING.
    //  - Estimated (network.estimate_rx_extra_band_code_delay): the column takes
    //    the ordinary path below (a local column unless no row informs it) and from there
    //    the receiver code-bias carry, harvest, snapshot and trace paths, which key on the
    //    local columns.  An extra-band code row whose satellite code bias is not a shared
    //    column carries that bias unmodelled and is excluded (zero weight,
    //    rxIfbExcludedRows); a local column left with no weighted row is left out.  The
    //    new null direction (per constellation, extra-band code family and connected
    //    component of the family's station-satellite graph, the receivers' delays against
    //    the satellites' extra-band code biases) is closed by the satellite code-bias
    //    datum rows, and the station geometry-free level direction by
    //    network.rx_code_bias_datum.
    //
    // The rule names the columns through the parameter classifier: a receiver code-bias
    // key of the IFB form, the one test RxIfbRule::governs.  The parameter inventory
    // prints the instances and their treatment.
    std::set<int> drop_cols;
    if (ifb_rule.drop) {
        for (const auto& kv : st.params.rx_cb) {
            const ParamInstanceId id = paramInstanceOf(rxCodeBiasRef(kv.first));
            if (ifb_rule.drops(id)) drop_cols.insert(kv.second);
        }
    }
    // The extra-band code rows excluded at zero weight (empty unless the knob
    // turned the drop off), as a row mask for the column test below.
    std::vector<char> excluded_row;
    if (ifb_rule.estimated_by_knob) {
        const std::vector<int> ex = rxIfbExcludedRows(st.l5b, st.params, rows, shared_cols);
        if (!ex.empty()) {
            excluded_row.assign(static_cast<std::size_t>(m), 0);
            for (const int r : ex) excluded_row[static_cast<std::size_t>(r)] = 1;
        }
    }

    // network.station_single_band_park: a constellation whose phase rows entering the solve are
    // all on one band has its receiver phase bias, inter-system offset and slant ionospheres
    // free to shift together (no row informs the shift), so the station would fail the
    // positive-definiteness test.  Its receiver phase biases are held at their seed, outside the
    // block (the dropped receiver IFBs' disposition); a datum receiver's pinned bias keeps its
    // column.  Off: the set stays empty and the keys are not touched.
    std::set<int> held_cols;
    if (config_.getNetworkConfig().station_single_band_park) {
        st.held_rpb_keys.clear();
        const std::set<System> single =
            networkSingleBandConstellations(rows.satellite_ids, rows.signal_types, excluded_row);
        for (const auto& [sig, idx] : st.params.rx_pb) {
            if (!single.count(sig.sys)) continue;
            const std::string key = keyText(slotAt(st.params, idx).ref);
            if (st.pinned_rpb_keys.count(key)) continue;
            held_cols.insert(idx);
            st.held_rpb_keys.push_back(key);
        }
    }

    // Which slots a row reads with a nonzero entry, and which with a nonzero entry on a row
    // that keeps its weight.  A zero entry (a partial of plus or minus zero) reads nothing,
    // as a dense column whose largest magnitude is 0 read nothing; a NaN entry reads.
    std::vector<char> read(static_cast<std::size_t>(nstate), 0);
    std::vector<char> read_weighted(static_cast<std::size_t>(nstate), 0);
    for (Eigen::Index r = 0; r < m; ++r) {
        const auto ru = static_cast<std::size_t>(r);
        const bool weighted_row = excluded_row.empty() || !excluded_row[ru];
        for (std::size_t e = rows.row_start[ru]; e < rows.row_start[ru + 1]; ++e) {
            const RowPartial& p = rows.partials[e];
            if (p.value == 0.0) continue;
            read[static_cast<std::size_t>(p.slot)] = 1;
            if (weighted_row) read_weighted[static_cast<std::size_t>(p.slot)] = 1;
        }
    }

    const int pos = st.params.position[0];  // 0
    // The station position prior (network.station_position_prior): the coordinate slots become
    // local columns, east and north always, up only with a birth sigma above 0.  Their entries
    // are rotated to east, north and up below, so each column is an offset about the held
    // coordinate along one local axis.  Off: every coordinate slot is pinned, as before.
    const NetworkConfig& pos_nc = config_.getNetworkConfig();
    const bool pos_est = pos_nc.station_position_prior && pos >= 0 && st.ecef.norm() > 1.0;
    const bool pos_up_est = pos_est && pos_nc.station_position_sigma_u_m > 0.0;
    const auto positionHeld = [&](int c) {
        if (!pos_est) return true;
        return c == pos + 2 && !pos_up_est;
    };
    std::vector<int> local_cols;
    local_cols.reserve(static_cast<size_t>(nstate));
    std::vector<Eigen::Index> local_of(static_cast<std::size_t>(nstate), -1);   // slot -> A_r column
    for (int c = 0; c < static_cast<int>(nstate); ++c) {
        ParamDisposition& disp = col_disp[static_cast<std::size_t>(c)];
        if ((c == pos || c == pos + 1 || c == pos + 2) && positionHeld(c)) {   // coords fixed
            disp = ParamDisposition::Pinned;
            continue;
        }
        if (shared_cols.count(c)) {                              // shared border
            disp = ParamDisposition::EstimatedBorder;
            continue;
        }
        if (drop_cols.count(c)) {                                // non-primary rx IFB (dropped)
            disp = ifb_rule.disposition;
            continue;
        }
        if (held_cols.count(c)) {                                // single-band receiver phase bias
            disp = ParamDisposition::HeldAtSeed;
            continue;
        }
        // Drop a structurally unobservable local state (no row reads it this
        // epoch).  The usual case is the Galileo inter-system-bias state of a
        // station that tracks no Galileo this epoch (the station's parameter set holds
        // an ISB per active non-GPS system regardless of per-station, per-epoch
        // visibility); another is the ambiguity or ionosphere of a satellite whose stored geometry the row
        // loop refuses (the births have already pruned those of a satellite not observed).  A zero column makes
        // the local normal block N_rr singular, and the kernel then rejects the
        // whole station, including its valid GPS observations.  Excluding only
        // the zero column lets the station contribute every observable state it
        // has; its receiver clock absorbs its GPS rows, so the GPS clock
        // common-mode gauge stays intact.
        if (!read[static_cast<std::size_t>(c)]) {
            disp = ParamDisposition::Unobserved;
            continue;
        }
        // The same for a column whose only rows are excluded rows: with zero
        // weight they inform nothing, so the column (a receiver IFB with no shared-column
        // row, a station-local sponge) would make N_rr singular.
        if (!excluded_row.empty() && !read_weighted[static_cast<std::size_t>(c)]) {
            disp = ParamDisposition::Unobserved;
            continue;
        }
        disp = ParamDisposition::EstimatedLocal;
        h2local[c] = static_cast<int>(local_cols.size());
        local_of[static_cast<std::size_t>(c)] = static_cast<Eigen::Index>(local_cols.size());
        local_cols.push_back(c);
    }
    // --- Linearity invariant ------------------------------------------------
    // Every column retained in local_cols becomes a column of A_r, a parameter
    // the Schur kernel treats as linear in the observations.  With every coordinate held
    // (no network.station_position_prior) that holds because the 3 position columns
    // (pos..pos+2) are dropped above ("coords fixed"), so A_r contains only
    // linear nuisances (rx clock, tropo ZWD and gradients, per-sat slant iono and phase
    // colour, ambiguities, code/phase biases, ISBs).  A position column is nonlinear in the
    // geometry (its H entry is the line-of-sight unit vector, re-linearized each epoch
    // about a moving point) and must not enter A_r for a fixed-coordinate
    // station.  A float-coordinate (non-fiducial) station reaching this point
    // would violate the fixed-linear-block assumption and give a wrong estimate
    // with no other symptom, so the scan throws instead.  The loop above already
    // skips every held coordinate, so the scan
    // never fires and changes nothing; a throw is caught by the
    // produce-phase try/catch (per-station, thread-safe), which dispositions the
    // failed station.
    // With the position prior on, an east, north or up column is allowed here: it is
    // linear by construction, an offset about the held coordinate, with the geometry
    // evaluated at that coordinate (the offset is never fed back into the geometry).
    for (int lc : local_cols) {
        if ((lc == pos || lc == pos + 1 || lc == pos + 2) && positionHeld(lc)) {
            throw std::runtime_error(fmt::format(
                "Network splitStation: position column {} of station '{}' survived "
                "into the linear local block A_r. The network holds all station "
                "coordinates fixed; a position column here breaks the "
                "linear-in-observation invariant of A_r (is_pivot={}).",
                lc, st.name, st.is_pivot));
        }
    }
    // Every entry of the rows into its slot's border column and local column.  Both blocks
    // start at zero, so an entry the rows do not hold is zero, and an entry is written as it
    // is, a zero with its sign.
    A_r = Eigen::MatrixXd::Zero(m, static_cast<Eigen::Index>(local_cols.size()));
    for (Eigen::Index r = 0; r < m; ++r) {
        const auto ru = static_cast<std::size_t>(r);
        for (std::size_t e = rows.row_start[ru]; e < rows.row_start[ru + 1]; ++e) {
            const RowPartial& p = rows.partials[e];
            const auto s = static_cast<std::size_t>(p.slot);
            const Eigen::Index bc = border_of[s];
            if (bc >= 0 && border_owner[static_cast<std::size_t>(bc)] == p.slot) A_s(r, bc) = p.value;
            if (local_of[s] >= 0) A_r(r, local_of[s]) = p.value;
        }
    }
    // The position columns hold east, north and up, not x, y and z: each row's entry is its
    // ECEF partial times the station's ENU-to-ECEF rotation (the congruence screen's
    // row_pos_enu), dy/d(d_ENU) = dy/d(d_ECEF) R_enu2ecef.  The held up axis, if any, keeps
    // its share in the rotation and has no column.
    if (pos_est && pos + 2 < static_cast<int>(nstate)) {
        const Coordinates::Llh llh = Coordinates::ecefToLlh(st.ecef);
        const Eigen::Matrix3d R_enu2ecef = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
        const Eigen::MatrixXd g_enu = slotColumns(rows, pos, 3) * R_enu2ecef;
        for (int a = 0; a < 3; ++a) {
            const Eigen::Index col = local_of[static_cast<std::size_t>(pos + a)];
            if (col >= 0) A_r.col(col) = g_enu.col(a);
        }
    }
    // A station-epoch with a receiver IFB column in the block counts once.
    if (ifb_rule.estimated_by_knob) {
        bool ifb_estimated = false;
        for (const auto& [key, sidx] : st.params.rx_cb) {
            const ParamInstanceId id = paramInstanceOf(rxCodeBiasRef(key));
            if (RxIfbRule::governs(id.cls) && h2local.count(sidx)) ifb_estimated = true;
        }
        if (ifb_estimated) ++st.l5b.est_epochs;
    }

    w = rows.R_v.cwiseInverse();   // per-obs information = 1/σ²
    // One contribution tag per data row: code or phase with the row's
    // satellite and signal.  The weight passes below that scale a row as a second-channel
    // row change its kind where they decide it, so a tag and a weight cannot disagree.
    tagDataRows(tags, m, rows.satellite_ids, rows.signal_types);
    // The excluded extra-band code rows carry no information (rxIfbExcludedRows).
    // The scalings below keep a zero at zero.
    for (std::size_t r = 0; r < excluded_row.size(); ++r)
        if (excluded_row[r]) w(static_cast<Eigen::Index>(r)) = 0.0;
    // --- Flicker/gap signal integrity ---
    // Down-weight the phase rows of every line of sight the classifier marked: one that converged earlier in
    // this run and is not yet re-vetted after a re-entry, a band change or a degraded spell (one that never
    // converged is exempt, except during a resume warm-up), i.e. one inside the window where the time-difference
    // detectors have no value yet or little history (MW needs Welford history, IF-TD the pair at the previous epoch
    // too, the geometry-free arc trigger three consecutive epochs, LLI is at the receiver's discretion).
    // Across a loss of lock the slip magnitude is unbounded and unknown (a
    // proportional counter reset is invisible to both MW and GF), so the phase is
    // down-weighted until a detector can monitor it again.
    //
    // Code rows are left untouched (not ObsType::Phase): they are slip-immune, and
    // they re-anchor the float to a bounded error.  The phase row is down-weighted,
    // not excluded (prefer-fallback): it still contributes, at σ × scale.
    //
    // This is the one site that needs it, and the cheapest: `rows.satellite_ids` /
    // `rows.signal_types` are row-aligned with the rows and R_v by construction, so
    // phase-vs-code and the satellite are O(1) lookups with no matrix scan (the
    // post-assembly sites, the within-epoch code/ionosphere RAIM screen and the
    // frame diagnostic among them, read the rows' tags instead).
    // Everything folded later (the datum pins, the anchor rows and priors, the
    // SH/GIM iono rows, the SD-EWL rows, the coupling rows, the birth
    // rows) is appended, so rows [0, rows.rows()) are the data rows and nothing
    // else is scaled here.
    //
    // Thread-safety: `st.phase_sigma_scale` is republished serially by
    // @ref networkSignalIntegrity before the parallel produce and only read (find)
    // here (the pinned_amb_sigma_scale contract).  Off
    // byte-identity: the map is never populated when the feature is disarmed, so `w`
    // keeps the exact cwiseInverse result with no additional floating-point
    // operations.
    if (!st.phase_sigma_scale.empty()) {
        const Eigen::Index mr = std::min<Eigen::Index>(
            m, static_cast<Eigen::Index>(rows.signal_types.size()));
        long long n_dem = 0;
        for (Eigen::Index r = 0; r < mr; ++r) {
            const std::string& sig = rows.signal_types[static_cast<std::size_t>(r)];
            if (obsTypeOf(sig) != ObsType::Phase) continue;      // code untouched
            if (r >= static_cast<Eigen::Index>(rows.satellite_ids.size())) break;
            const auto sc = st.phase_sigma_scale.find(
                rows.satellite_ids[static_cast<std::size_t>(r)]);
            if (sc == st.phase_sigma_scale.end() || !(sc->second > 1.0)) continue;
            w(r) /= sc->second * sc->second;                      // σ × scale
            ++n_dem;
        }
        st.si_rows_demoted += n_dem;
    }
    // --- Three-carrier hold (network/slip/ThreeCarrier.hpp) -----------
    // A phase row the three-carrier test holds folds with a sigma of at least the L5 phase step it flagged: the
    // weight is the smaller of its own and 1 / sigma_hold^2, so the row is effectively out of this epoch's update
    // while its column (and the carried ambiguity) stays.  Same thread-safety contract as `phase_sigma_scale`:
    // rebuilt serially in PASS A, only read (find) here.  Off byte-identity: the map is never populated while the
    // test is off, so `w` keeps the exact cwiseInverse result.
    if (!st.tc_hold_phase_sigma_m.empty()) {
        const Eigen::Index mr = std::min<Eigen::Index>(
            m, static_cast<Eigen::Index>(rows.signal_types.size()));
        long long n_held = 0;
        for (Eigen::Index r = 0; r < mr; ++r) {
            const std::string& sig = rows.signal_types[static_cast<std::size_t>(r)];
            if (obsTypeOf(sig) != ObsType::Phase) continue;
            if (r >= static_cast<Eigen::Index>(rows.satellite_ids.size())) break;
            const auto hs = st.tc_hold_phase_sigma_m.find(rows.satellite_ids[static_cast<std::size_t>(r)] + "_" + sig);
            if (hs == st.tc_hold_phase_sigma_m.end() || !(hs->second > 0.0)) continue;
            w(r) = std::min(w(r), 1.0 / (hs->second * hs->second));
            ++n_held;
        }
        st.tc_rows_held += n_held;
    }
    // --- Gross line-of-sight code deweight ---------------------------
    // The code counterpart of the signal-integrity demotion above.  It bounds a gross code error on a single line
    // of sight that stays below the measurement admission's bound (network.adm_screen removes a band beyond it).
    // The post-fit RAIM screens only carried-ambiguity phase rows (the pool admission test |A_r(row, amb_col)| >
    // 0.5 in Raim.cpp), so a code-only fault is out of its reach, not merely under-weighted.  Inside an epoch,
    // network.raim_we_code_iono and network.raim_postfit_code can test the code rows.
    // A LOS that @ref networkGrossLosScreen declared gross
    // folds its code rows at σ × f.  The weight is capped, the row is not dropped
    // (prefer-fallback): the row keeps its sign and still re-anchors the float if
    // the LOS's phase rows disappear.
    //
    // Phase rows are left untouched here: the declaration already erased the
    // LOS's carried levels and marked its ambiguities pending-reseed (or, with
    // network.gross_los_bound, froze them), which is the phase-side response, and down-weighting
    // the phase rows as well would remove the information the refloat re-draws from.
    //
    // Same thread-safety contract as `phase_sigma_scale`: `gl_code_sigma_scale` is
    // republished serially (after the previous epoch's solve, by the screen's decision half) and only
    // read (find) here.  Off byte-identity: the map is never populated when
    // network.gross_los_screen is off, so `w` keeps the exact cwiseInverse result
    // with no additional floating-point operations.
    if (!st.gl_code_sigma_scale.empty()) {
        const Eigen::Index mr = std::min<Eigen::Index>(
            m, static_cast<Eigen::Index>(rows.signal_types.size()));
        long long n_dw = 0;
        for (Eigen::Index r = 0; r < mr; ++r) {
            const std::string& sig = rows.signal_types[static_cast<std::size_t>(r)];
            if (sig.empty() || obsTypeOf(sig) == ObsType::Phase) continue;   // phase untouched
            if (r >= static_cast<Eigen::Index>(rows.satellite_ids.size())) break;
            const auto sc = st.gl_code_sigma_scale.find(
                rows.satellite_ids[static_cast<std::size_t>(r)]);
            if (sc == st.gl_code_sigma_scale.end() || !(sc->second > 1.0)) continue;
            w(r) /= sc->second * sc->second;                      // σ × scale
            ++n_dw;
        }
        st.gl_rows_deweighted += n_dw;
    }
    // --- Extra-band code deweight -----------------------------------
    // The code rows of a signal whose band is neither band of the constellation's
    // ionosphere-free pin pair fold at σ × scale.  The data rows' weights are formed in this function
    // (the structural fuse, network.prefit_fuse_sigma, may lower them in place later), so the solve, the
    // pre-fit census and every post-fit screen read the same number: they all read R.w, which is this vector.
    //
    // Why code only, and why here rather than in the station's row builder: this step
    // separates two effects that removing the band-5 code rows would remove
    // together, the band-5 pairs of the wide-lane detector (the mw_detect_pairs
    // knob) and the pull the band-5 code rows have on the shared states.  With
    // network.sat_gf_extra_band_free armed, the band-5 code-bias column is determined
    // by those same rows, so down-weighting them keeps the wire's band-5 code bias (a
    // drop would not) while shrinking their contribution to the clock, the code biases
    // and the slant ionosphere.  The band-5 phase rows are left untouched, so the L5
    // phase is still used.
    //
    // Thread-safety: networkPinBandsFor is a const read of the product cache's
    // clock-reference map, filled once at product load and never mutated in the
    // epoch loop (the same contract ReceiverBiasResolver::resolveReceiverBias relies
    // on in this parallel produce).  The per-system result is memoized locally,
    // so each station resolves each constellation once.
    //
    // Off byte-identity: at the default 1.0 the whole block is skipped, so `w`
    // keeps the exact cwiseInverse result with no additional floating-point
    // operations.
    //
    // The phase twin (network.extra_band_phase_sigma_scale, a diagnostic lever) applies the same rule to the
    // extra band's phase rows; at its default 1.0 the phase rows are skipped before any test, so the code
    // path above is unchanged.
    const double eb_scale  = config_.networkExtraBandCodeSigmaScale();
    const double ebp_scale = config_.networkExtraBandPhaseSigmaScale();
    if (eb_scale > 1.0 || ebp_scale > 1.0) {
        const Eigen::Index mr = std::min<Eigen::Index>(
            m, static_cast<Eigen::Index>(rows.signal_types.size()));
        std::map<char, NetworkPinBands> pin_by_sys;
        long long n_eb = 0, n_ebp = 0, n_nopin = 0;
        for (Eigen::Index r = 0; r < mr; ++r) {
            const std::string& sig = rows.signal_types[static_cast<std::size_t>(r)];
            if (sig.empty()) continue;
            const bool   phase = obsTypeOf(sig) == ObsType::Phase;
            const double scale = phase ? ebp_scale : eb_scale;
            if (!(scale > 1.0)) continue;                          // this kind's rows untouched
            if (r >= static_cast<Eigen::Index>(rows.satellite_ids.size())) break;
            const std::string& sat = rows.satellite_ids[static_cast<std::size_t>(r)];
            if (sat.empty()) continue;
            const char cons = letterOfSat(sat);
            auto pit = pin_by_sys.find(cons);
            if (pit == pin_by_sys.end())
                pit = pin_by_sys.emplace(cons, networkPinBandsFor(cons, &config_)).first;
            // A constellation with no resolvable pin pair is counted (eb_rows_no_pin),
            // not treated as all-extra-band or as all-primary.
            if (!pit->second.valid()) { if (!phase) ++n_nopin; continue; }   // the code report's count
            if (!networkSignalIsExtraBand(sig, pit->second)) continue;
            w(r) /= scale * scale;                                 // σ × scale
            ++(phase ? n_ebp : n_eb);
        }
        st.eb_rows_deweighted       += n_eb;
        st.eb_phase_rows_deweighted += n_ebp;
        st.eb_rows_no_pin           += n_nopin;
    }
    // --- Second-code rows ----------------------------------
    // Two tasks share one walk because both need the same test: which rows route
    // through the receiver inter-signal state rather than through the per-band DCB.
    //
    // The test reads the state set, not the configuration: a row routes through
    // the inter-signal state exactly when this station holds
    // "<system>_ISC_<signal>", which is the state
    // @c ReceiverBiasResolver::resolveReceiverBias allocated from the same predicate.
    // Deriving it again from the allow-list and the latch would be a second copy
    // of that predicate, free to drift; reading the states cannot disagree with
    // the Jacobian.
    //
    // The first task scales those rows' code sigma.  The second splits them into companion
    // rows (the cell is republished serially into st.scc_cells after PASS A) and fallback
    // rows (an allow-listed band-1 code that arrived with no canonical code beside
    // it; the receiver bias resolver routes it through the same state, and a nonzero
    // count is a finding about the canonical latch, not about second-code routing).
    // The counters run whether or not the scale is applied: a scale of 1 is the default
    // posture, not an unarmed one.
    //
    // Which rows match: secondCodeIscRows.  The receiver states are keyed on the
    // constellation and the signal; with network.second_code_system_aware off the match
    // reads the observation code alone (the historic test), so another constellation's
    // row with the same code (a Galileo C1C row beside GPS_ISC_C1C) is scaled, tagged and
    // counted as a fallback row although no state of its own exists.  Those rows are
    // counted in both forms (scc_other_system_rows).
    //
    // Off: the whole block is skipped and the output is byte-identical.  With the
    // knob armed at scale 1 the weights are untouched (no division is performed).
    if (config_.networkSecondCodeRowsActive()) {
        const std::vector<std::size_t> isc_rows = secondCodeIscRows(
            st.params.rx_cb, rows.satellite_ids, rows.signal_types,
            static_cast<std::size_t>(m), config_.networkSecondCodeSystemAware(),
            &st.scc_other_system_rows);
        if (!isc_rows.empty()) {
            const double sc_scale = config_.networkSecondCodeSigmaScale();
            long long n_comp = 0, n_fall = 0;
            for (const std::size_t r : isc_rows) {
                const std::string& sig = rows.signal_types[r];
                const std::string& sat = rows.satellite_ids[r];
                // A companion or a fallback row (one kind for both, the rows
                // routed through the inter-signal state).
                tags[r].kind = ContributionKind::DataCodeCompanion;
                if (st.scc_cells.count(StateKeys::makeSatBiasKey(sat, sig))) ++n_comp;
                else                                                         ++n_fall;
                if (sc_scale > 1.0) w(static_cast<Eigen::Index>(r)) /= sc_scale * sc_scale;  // σ × scale
            }
            st.scc_rows          += n_comp;
            st.scc_fallback_rows += n_fall;
        }
    }
    // --- Second-phase rows ------------------------
    // The phase counterpart of the block above, with one structural difference: second-code routing
    // recognizes its rows by the receiver state they route through, while a second
    // phase row is modelled exactly like the latched one (its float ambiguity
    // absorbs the receiver inter-signal constant, so no such state exists).  The
    // test therefore reads the republished cell set: the (satellite, signal) keys
    // the serial PASS-A sweep took from `PppObservation::second_phases`, which is
    // the selection's own output and cannot disagree with which rows were added.
    //
    // The block scales those rows' phase sigma and counts them.  The count runs whether
    // or not the scale is applied: a scale of 1 is the default posture, not
    // an unarmed one.
    //
    // Off: the cell set is never populated, the whole block is skipped and the
    // output is byte-identical.  With the knob armed at scale 1 the weights are
    // untouched (no division is performed).
    if (!st.spc_cells.empty()) {
        const double sp_scale = config_.networkSecondPhaseSigmaScale();
        const Eigen::Index mr = std::min<Eigen::Index>(
            m, static_cast<Eigen::Index>(rows.signal_types.size()));
        long long n_sp = 0;
        for (Eigen::Index r = 0; r < mr; ++r) {
            const std::string& sig = rows.signal_types[static_cast<std::size_t>(r)];
            if (obsTypeOf(sig) != ObsType::Phase) continue;      // code untouched
            if (r >= static_cast<Eigen::Index>(rows.satellite_ids.size())) break;
            const std::string& sat = rows.satellite_ids[static_cast<std::size_t>(r)];
            if (sat.empty()) continue;
            if (!st.spc_cells.count(StateKeys::makeSatPhaseBiasKey(sat, sig))) continue;
            tags[static_cast<std::size_t>(r)].kind = ContributionKind::DataPhaseSecond;
            ++n_sp;
            if (sp_scale > 1.0) w(r) /= sp_scale * sp_scale;       // σ × scale
        }
        st.spc_rows += n_sp;
    }
    y = rows.innovations;
}

std::vector<int> rxIfbExcludedRows(RxIfbStationState& s, const StationParams& set,
                                   const StationDataRows& rows, const std::set<int>& shared_cols) {
    std::set<int> excluded;
    const Eigen::Index nstate = static_cast<Eigen::Index>(rows.n_slots);
    const Eigen::Index mr = std::min<Eigen::Index>(
        rows.rows(), static_cast<Eigen::Index>(
            std::min(rows.satellite_ids.size(), rows.signal_types.size())));
    std::map<std::string, bool> registered_now;
    for (const auto& [cb_key, sidx] : set.rx_cb) {
        if (!RxIfbRule::governs(paramInstanceOf(rxCodeBiasRef(cb_key)).cls)) continue;
        const std::string key = keyText(rxCodeBiasRef(cb_key));
        const int c = sidx;
        if (c < 0 || c >= nstate) continue;
        std::set<std::string> signals;
        long long n_rows = 0, n_excluded = 0;
        for (Eigen::Index r = 0; r < mr; ++r) {
            if (rowPartial(rows, r, c) == 0.0) continue;
            ++n_rows;
            const std::string& sat = rows.satellite_ids[static_cast<std::size_t>(r)];
            const std::string& sig = rows.signal_types[static_cast<std::size_t>(r)];
            signals.insert(sig);
            const std::string row_key = StateKeys::makeSatBiasKey(sat, sig);
            int hc = -1;
            if (const std::optional<SatId> sat_id = canonicalSat(sat)) {
                if (const std::optional<SignalId> sig_id = canonicalSignal(sat_id->sys, sig)) {
                    const auto held = set.shared.sat_code_bias.find(SatSignalId{*sat_id, *sig_id});
                    if (held != set.shared.sat_code_bias.end()) hc = held->second;
                }
            }
            const bool registered = hc >= 0 && shared_cols.count(hc) != 0;
            // The row joins or leaves the solve with its satellite column (a row
            // seen for the first time is neither); each is counted as an edge.
            const auto pit = s.row_registered.find(row_key);
            if (pit != s.row_registered.end() && pit->second != registered)
                ++(registered ? s.reg_edges : s.dereg_edges);
            registered_now[row_key] = registered;
            if (!registered) {
                excluded.insert(static_cast<int>(r));
                ++n_excluded;
            }
        }
        if (n_rows == 0) continue;
        s.signals[key] = std::move(signals);
        s.rows_unregistered += n_excluded;
        if (n_excluded == n_rows) ++s.cols_unregistered;
    }
    s.row_registered.swap(registered_now);
    return std::vector<int>(excluded.begin(), excluded.end());
}

// ---- End of the PASS B station steps ----

} // namespace GnssProcessor
