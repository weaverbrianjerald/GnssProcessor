/**
 * @file Congruence.cpp
 * @brief Station congruence screen: the per-station coordinate sweep and its
 *        emission.  See Congruence.hpp for the design argument, the sign
 *        convention and the two @f$\hat\sigma_0@f$ corrections taken from the
 *        block census.
 *
 * Measure-only.  Nothing here writes a weight, a state, a coordinate or a
 * decision; this translation unit reads the solved system and emits counters, one
 * trace row per swept station, a per-station MDB table and events.  The responses, each an event
 * with two edges (decoupling and re-coupling), are separate mechanisms that read its hits later in
 * the epoch: the station verdict (StationVerdict.cpp) takes a station out, the earthquake response
 * (StationOpen.cpp) opens its position.
 *
 * ## Cost
 *
 * The sweep runs inside the redundancy census's swept branch, so it inherits that
 * census's stride, targeted-escalation and trip schedule and adds no scheduler.
 * Per swept station it forms one @f$b\times b@f$ residual cofactor
 * over the station's data rows, one @f$b\times 3@f$ contraction and one
 * @f$3\times 3@f$ eigensolve.  The cofactor and the @c rowRedundancy call the
 * census already made for the same station are dominated by the same two terms
 * (@f$N_{rr}^{-1}N_{sr}^\top@f$ and an @f$n_{shared}^2@f$ Gram), which keeps
 * the budget ("≤ 2× the redundancy sweep it rides") within reach.  @c tallies.wall_ms times the
 * sweep here; under network.parallel_redundancy_census the cofactor is computed ahead and is not in it.
 *
 * The post-fit residual is not recomputed here: the census's rider block forms it and passes it
 * to this screen, the block census and the variance-factor rider.
 */

#include "network/qc/Congruence.hpp"

#include <chrono>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include <fmt/format.h>

#include "network/state/RunContext.hpp"
#include "network/solve/NormalEquations.hpp"
#include "network/diag/RunTraces.hpp"

// Used by the seams, the run-end report and the station step below:
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunTypes.hpp"
#include <memory>
#include <spdlog/spdlog.h>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "rinex/MultiRinexSync.hpp"
#include "network/assembly/StationBuild.hpp"   // StationBuild, StationCarryFrame
#include "network/solve/Estimator.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/carry/Coupling.hpp"
#include "network/assembly/ParamInventory.hpp"
#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include "math/Coordinates.hpp"

namespace GnssProcessor {

// ===========================================================================
//  The per-station congruence sweep
// ===========================================================================

namespace {

/// The rows of one station that carry position information (the congruence screen's rows):
/// observation rows with a nonzero finite geometry triple, a positive finite weight and a finite
/// residual.  Counts the code and phase rows kept and the rows dropped for want of any of the three.
std::vector<Eigen::Index> congruenceRows(const StationAssembly& R, const std::vector<NetRowClass>& cls,
                                         const Eigen::VectorXd& resid, Eigen::Index m,
                                         int& n_code, int& n_phase, long long& dropped_geom) {
    const Eigen::Index m_geo = R.row_pos_enu.rows();
    std::vector<Eigen::Index> rows;
    rows.reserve(static_cast<std::size_t>(m));
    for (Eigen::Index row = 0; row < m; ++row) {
        const NetRowClass k = cls[static_cast<std::size_t>(row)];
        if (k != NetRowClass::ObsCode && k != NetRowClass::ObsPhase) continue;
        if (row >= m_geo || R.row_pos_enu.cols() != 3) { ++dropped_geom; continue; }
        const double w_i = (row < R.w.size()) ? R.w(row) : 0.0;
        if (!(w_i > 0.0) || !std::isfinite(w_i)) { ++dropped_geom; continue; }
        if (!std::isfinite(resid(row)))          { ++dropped_geom; continue; }
        const Eigen::Vector3d h = R.row_pos_enu.row(row).transpose();
        if (!h.allFinite() || h.isZero(0.0))     { ++dropped_geom; continue; }
        rows.push_back(row);
        if (k == NetRowClass::ObsCode) ++n_code; else ++n_phase;
    }
    return rows;
}

} // namespace

CongruenceCofactor networkCongruenceCofactor(const NetworkCongruence& acc,
                                             const NetworkNormalEquations& kernel,
                                             std::size_t slot, const StationAssembly& R,
                                             const std::vector<NetRowClass>& cls,
                                             const Eigen::VectorXd& resid,
                                             const Eigen::MatrixXd& cov_free) {
    CongruenceCofactor c;
    if (!acc.enabled()) return c;
    const Eigen::Index m = R.y.size();
    if (m <= 0 || resid.size() != m
        || static_cast<Eigen::Index>(cls.size()) < m) return c;
    int n_code = 0, n_phase = 0;
    long long dropped_geom = 0;
    const std::vector<Eigen::Index> rows =
        congruenceRows(R, cls, resid, m, n_code, n_phase, dropped_geom);
    if (rows.empty()) return c;
    const Eigen::Index b = static_cast<Eigen::Index>(rows.size());
    Eigen::MatrixXd Bs(b, R.A_s.cols()), Br(b, R.A_r.cols());
    Eigen::VectorXd bw(b);
    for (Eigen::Index i = 0; i < b; ++i) {
        const Eigen::Index row = rows[static_cast<std::size_t>(i)];
        Bs.row(i) = R.A_s.row(row);
        Br.row(i) = R.A_r.row(row);
        bw(i) = R.w(row);
    }
    c.formed = true;
    try {
        c.Q = kernel.blockResidualCofactor(slot, Bs, Br, bw, cov_free);
        c.ok = true;
    } catch (...) {
        c.ok = false;
    }
    return c;
}

CongruenceSolve networkCongruenceSolveStation(const NetworkEstimator& est, std::size_t slot, const StationAssembly& R,
                                              const Eigen::VectorXd& x_s, const Eigen::MatrixXd& cov_free) {
    const Eigen::Index m = R.y.size();
    if (!R.ok || m <= 0 || R.A_s.cols() != x_s.size()) return {};
    try {
        const Eigen::VectorXd x_r = est.reconstructStation(slot, x_s);
        if (x_r.size() != R.A_r.cols()) return {};
        const Eigen::VectorXd resid = R.y - R.A_s * x_s - R.A_r * x_r;
        std::vector<NetRowClass> cls(static_cast<std::size_t>(m));
        for (Eigen::Index row = 0; row < m; ++row) {
            std::string sat;
            cls[static_cast<std::size_t>(row)] = classifyRow(R, row, &sat);
        }
        int n_code = 0, n_phase = 0;
        long long dropped_geom = 0;
        const std::vector<Eigen::Index> rows = congruenceRows(R, cls, resid, m, n_code, n_phase, dropped_geom);
        if (rows.empty()) return {};
        const Eigen::Index b = static_cast<Eigen::Index>(rows.size());
        Eigen::MatrixXd Bs(b, R.A_s.cols()), Br(b, R.A_r.cols()), Hd(b, 3);
        Eigen::VectorXd bw(b), be(b);
        for (Eigen::Index i = 0; i < b; ++i) {
            const Eigen::Index row = rows[static_cast<std::size_t>(i)];
            Bs.row(i) = R.A_s.row(row);
            Br.row(i) = R.A_r.row(row);
            bw(i)     = R.w(row);
            be(i)     = resid(row);
            Hd.row(i) = -R.row_pos_enu.row(row);   // the error in the held coordinate, as in the sweep
        }
        return congruenceStatistic(Hd, bw, est.normals().blockResidualCofactor(slot, Bs, Br, bw, cov_free), be,
                                   /*delta_0=*/1.0);
    } catch (...) {
        return {};
    }
}

void networkCongruenceSweepStation(NetworkCongruence& acc,
                                   const NetworkNormalEquations& kernel,
                                   std::size_t slot, int station_index,
                                   const StationAssembly& R,
                                   const std::vector<NetRowClass>& cls,
                                   const Eigen::VectorXd& resid,
                                   const Eigen::MatrixXd& cov_free,
                                   double delta_0, bool datum_changed,
                                   bool block_known, bool block_flagged,
                                   NetworkCongruenceTallies& tallies,
                                   std::vector<CongruenceHit>& hits,
                                   const CongruenceCofactor* cofactor) {
    if (!acc.enabled()) return;
    const Eigen::Index m = R.y.size();
    if (m <= 0 || resid.size() != m
        || static_cast<Eigen::Index>(cls.size()) < m) return;

    const auto t0 = std::chrono::steady_clock::now();
    ++tallies.station_sweeps;

    // ---- which rows carry position information -----------------------------
    // Observation rows only (code and phase), and only those with a nonzero,
    // finite geometry triple, a positive weight and a finite residual.  Pins and
    // coupling rows are excluded for the reason the block census excludes them: a
    // pin's ~1e10 weight would swamp anything it joined, and on a within-epoch
    // re-solve the coupling rows are re-whitened in a copy and no longer describe
    // the system that was solved.  SH↔slant tie rows are excluded because they
    // have no position dependence; their partial is exactly zero and would only
    // add null rows to the contraction.
    //
    // `row < R.row_pos_enu.rows()` is a structural bound: every fold after the
    // split appends rows, so only the leading block can carry geometry.  A station
    // assembled before the screen was armed (or one whose position column was
    // missing) has an empty row_pos_enu; its rows are counted in no_geom_rows
    // rather than read as "no fault here".
    int n_code = 0, n_phase = 0;
    long long dropped_geom = 0;
    const std::vector<Eigen::Index> rows =
        congruenceRows(R, cls, resid, m, n_code, n_phase, dropped_geom);
    tallies.no_geom_rows += dropped_geom;
    if (rows.empty()) {
        ++tallies.no_rows;
        tallies.wall_ms += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return;
    }

    const Eigen::Index b = static_cast<Eigen::Index>(rows.size());
    Eigen::MatrixXd Bs(b, R.A_s.cols()), Br(b, R.A_r.cols()), Hd(b, 3);
    Eigen::VectorXd bw(b), be(b);
    for (Eigen::Index i = 0; i < b; ++i) {
        const Eigen::Index row = rows[static_cast<std::size_t>(i)];
        Bs.row(i) = R.A_s.row(row);
        Br.row(i) = R.A_r.row(row);
        bw(i) = R.w(row);
        be(i) = resid(row);
        // Sign: row_pos_enu is dy/d(Delta) with Delta = p_true - p_held (the data
        // rows' own position partial).  The reported quantity is the held coordinate's
        // error d = p_held - p_true = -Delta, so H_B = -row_pos_enu, and a +5 cm
        // East perturbation of a held coordinate reads delta_E = +5 cm.  M, T and
        // every MDB are invariant to this sign; only delta depends on it.  See the
        // sign section of Congruence.hpp.
        Hd.row(i) = -R.row_pos_enu.row(row);
    }

    // The residual cofactor: precomputed (network.parallel_redundancy_census, the same call on
    // the same rows) or computed here.
    Eigen::MatrixXd Q;
    bool q_failed = false;
    if (cofactor && cofactor->formed) {
        if (cofactor->ok) Q = cofactor->Q;
        else              q_failed = true;
    } else {
        try { Q = kernel.blockResidualCofactor(slot, Bs, Br, bw, cov_free); }
        catch (...) { q_failed = true; }
    }
    if (q_failed) {
        ++tallies.solve_failed;
        tallies.wall_ms += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return;
    }
    if (Q.rows() != b) {
        ++tallies.solve_failed;
        tallies.wall_ms += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return;
    }

    // Q is used forward only (H'P Q P H) and never inverted, so a rank-deficient
    // block is admissible and needs no uncheckable category.  The degeneracy that
    // matters appears in the 3x3 eigenproblem, where it is named per direction
    // rather than pooled into one yes/no.
    NetworkCongruence::Input in;
    in.station = station_index;
    in.solve   = congruenceStatistic(Hd, bw, Q, be, delta_0);
    in.n_code  = n_code;
    in.n_phase = n_phase;
    in.label   = datum_changed ? CongruenceLabel::Frame : CongruenceLabel::Clean;
    in.block_known   = block_known;
    in.block_flagged = block_flagged;

    const NetworkCongruence::StationStat st = acc.addStation(in);
    if (!st.accepted) {
        ++tallies.solve_failed;
        tallies.wall_ms += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return;
    }
    tallies.rows += b;
    if (st.degenerate) ++tallies.degenerate;
    if (st.reported)   ++tallies.reported;

    CongruenceHit h;
    h.station = station_index;
    h.solve   = in.solve;
    h.n_code = n_code; h.n_phase = n_phase;
    h.t = st.t; h.sigma0 = st.sigma0;
    h.raw_formal = st.raw_formal;
    h.reported   = st.reported;
    h.null_geom  = st.null_geom;
    h.label = in.label;
    h.block_known = block_known;
    h.block_flagged = block_flagged;
    hits.push_back(std::move(h));

    if (st.t > tallies.max_t) {
        tallies.max_t = st.t;
        tallies.max_id = fmt::format(
            "#{} d=({:.4f},{:.4f},{:.4f}) m ENU q={} @tow {:.1f}", station_index,
            in.solve.delta(0), in.solve.delta(1), in.solve.delta(2),
            in.solve.dof, acc.lastTow());
    }

    tallies.wall_ms += std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
}

// ===========================================================================
//  Emission
// ===========================================================================

namespace {

/// Station name for a station index, or a positional fallback ("#<idx>", or
/// "(network)" for a negative index), so a finding without a name is still reported.
std::string stationName(const std::vector<NetStation>& stations, int idx) {
    if (idx < 0 || idx >= static_cast<int>(stations.size()))
        return (idx < 0) ? std::string("(network)") : fmt::format("#{}", idx);
    return stations[static_cast<std::size_t>(idx)].name;
}

/// A metre-valued cell with three distinct states:
///   * a number: the value in metres (an MDB, for example);
///   * `inf`: the direction is not estimable; a category, never a large number a
///     consumer could act on (@ref BaardaReliability.hpp's convention);
///   * `n/a` (NaN input): there was no sample to summarize.
/// The last two stay separate: "the screen never had a usable epoch here" and
/// "this direction is unobservable" are different findings.
std::string mCell(double v) {
    if (std::isnan(v)) return std::string("n/a");
    return std::isfinite(v) ? fmt::format("{:.6g}", v) : std::string("inf");
}

}  // namespace

void networkCongruenceEmit(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch.  Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<CongruenceHit>& cg_hits = ep.events.census.cg_hits;
    // ---- End of the bindings ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written
    if (!ctx.knobs.cg_on) return;   // arming gate
    (void)config_;
    (void)log;
    NetworkCongruence& acc = ctx.carry.cg;
    NetworkCongruenceTallies& t = ctx.counters.cg;
    if (!acc.enabled()) return;

    const auto t0 = std::chrono::steady_clock::now();
    ++t.passes;
    if (acc.epochStations() > 0) ++t.epochs;

    // ---- one row per swept station ----------------------------------------
    // The block census writes per-epoch rows per (family x label) ladder; this
    // screen's primary product is the per-station record instead: the run-median
    // of delta_E is per station, and the MDB table is a per-station,
    // per-direction quantity.  Neither survives aggregation, so the trace carries
    // each station-epoch.  The ladder counts are written nowhere; the run end prints geo(t).
    if (traces.congruence_trace.is_open()) {
        for (const CongruenceHit& h : cg_hits) {
            auto& o = traces.congruence_trace;
            o << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
              << stationName(stations, h.station) << ','
              << congruenceLabelName(h.label) << ','
              << h.solve.b << ',' << h.n_code << ',' << h.n_phase << ','
              << h.solve.dof << ',' << (h.null_geom ? 1 : 0) << ','
              << fmt::format("{:.6g}", h.solve.delta(0)) << ','
              << fmt::format("{:.6g}", h.solve.delta(1)) << ','
              << fmt::format("{:.6g}", h.solve.delta(2)) << ','
              << fmt::format("{:.6g}", h.solve.T_raw) << ','
              << fmt::format("{:.6g}", h.t) << ','
              << fmt::format("{:.6g}", h.sigma0) << ','
              << (h.raw_formal ? 1 : 0) << ','
              << (acc.sigma0Warm() ? 1 : 0) << ','
              << fmt::format("{:.6g}", acc.sigma0Neff()) << ','
              << mCell(h.solve.mdb(0)) << ',' << mCell(h.solve.mdb(1)) << ','
              << mCell(h.solve.mdb(2)) << ','
              << mCell(h.solve.mdb(0) * h.sigma0) << ','
              << mCell(h.solve.mdb(1) * h.sigma0) << ','
              << mCell(h.solve.mdb(2) * h.sigma0) << ','
              << fmt::format("{:.6g}", h.solve.eval(0)) << ','
              << fmt::format("{:.6g}", h.solve.eval(2)) << ','
              << fmt::format("{:.4f}", h.solve.null_dir(0)) << ','
              << fmt::format("{:.4f}", h.solve.null_dir(1)) << ','
              << fmt::format("{:.4f}", h.solve.null_dir(2)) << ','
              << (h.block_known ? (h.block_flagged ? 1 : 0) : -1) << ','
              << (h.reported ? 1 : 0) << '\n';
        }
    }

    // ---- identities of reported stations, rate-limited ---------------------
    const long long now_ep = acc.epochs();
    const long long holdoff = ctx.knobs.cg_event_holdoff;
    for (const CongruenceHit& h : cg_hits) {
        if (!h.reported) continue;
        const std::string sname = stationName(stations, h.station);
        // The station's holdoff clock (by name).
        const std::optional<StationId> sid = net::stationOfName(ctx.entities, sname);
        const long long* last =
            sid ? net::get(ctx.entities.stations, *sid, &net::StationState::cg_event_last) : nullptr;
        if (last != nullptr && now_ep - *last < holdoff)
            continue;
        if (sid) net::put(sta_rows, *sid, &net::StationState::cg_event_last) = now_ep;
        // The statistic goes in `detail` as well as in the typed column, because
        // emitEvent formats statistic and threshold with a fixed 6 decimals, which
        // prints a small t_i as 0.000000.
        traces.emitEvent(
            se.time, "CONGRUENCE", "coordinate_offset", "", sname, h.t,
            acc.reportSigma(), "observe",
            fmt::format("t={:.6g};T={:.6g};d_e={:.4f};d_n={:.4f};d_u={:.4f};"
                        "mdb_e={};mdb_n={};mdb_u={};b={};n_code={};n_phase={};"
                        "q={};sigma0={:.6g};label={};block_flagged={};raw_formal={}",
                        h.t, h.solve.T_raw, h.solve.delta(0), h.solve.delta(1),
                        h.solve.delta(2), mCell(h.solve.mdb(0)),
                        mCell(h.solve.mdb(1)), mCell(h.solve.mdb(2)), h.solve.b,
                        h.n_code, h.n_phase, h.solve.dof, h.sigma0,
                        congruenceLabelName(h.label),
                        h.block_known ? (h.block_flagged ? "1" : "0") : "unknown",
                        h.raw_formal ? 1 : 0));
        ++t.events;
    }

    t.wall_ms += std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
}

// ===========================================================================
//  Run-end readout
// ===========================================================================

void networkCongruenceRunEnd(const NetworkRunContext& ctx,
                             const std::shared_ptr<spdlog::logger>& log,
                             const std::vector<NetStation>& stations) {
    const NetworkCongruence& acc = ctx.carry.cg;
    const NetworkCongruenceTallies& t = ctx.counters.cg;
    if (!acc.enabled()) return;

    // Denominators first: this line separates "the screen ran and found nothing"
    // from "the screen never ran".
    log->info("Network (station congruence): {} emission pass(es), {} with a swept "
              "station, {} station-sweep(s) over {} data row(s) ({} code / {} phase); "
              "{} row(s) without usable geometry, {} station(s) with no post-fit "
              "residual, {} with no geometric row at all, {} whose 3x3 information "
              "yielded no statistic; {} degenerate (q < 3), {} reported, {} event(s); "
              "{:.1f} ms.",
              t.passes, t.epochs, t.station_sweeps, t.rows, acc.runCodeRows(),
              acc.runPhaseRows(), t.no_geom_rows, t.no_resid, t.no_rows,
              t.solve_failed, t.degenerate, t.reported, t.events, t.wall_ms);

    if (t.station_sweeps == 0) {
        log->info("Network (station congruence): ARMED but NO station sweep ever ran "
                  "— the redundancy census's stride/escalation never selected a station "
                  "(or every one was skipped).  This is a WIRING reading, not a finding.");
        return;
    }
    if (t.rows == 0) {
        log->info("Network (station congruence): {} station-sweep(s) contracted ZERO "
                  "rows.  Every observation row was dropped for want of a position "
                  "partial ({} such rows), so StationAssembly::row_pos_enu was never "
                  "populated — the INC-0 retention is not wired for this run.  NOT a "
                  "finding about the coordinates.",
                  t.station_sweeps, t.no_geom_rows);
        return;
    }

    log->info("Network (station congruence): sigma0 = {:.4g} ({}, n_eff = {:.1f}).  "
              "ONE network-wide family by design — a per-station sigma0 would let a "
              "faulty station calibrate its own fault away.  It is a SCALE, not a "
              "test, and deliberately unclamped: below 1 means the station-epochs are "
              "QUIETER than the model says and every t below is inflated accordingly.",
              acc.sigma0(), acc.sigma0Warm() ? "warm" : "WARM-UP", acc.sigma0Neff());

    // ---- the MDB table ------------------------------------------------------
    // The smallest coordinate fault this network can see, per station and per
    // direction, next to the run-median offset it measured.  The Up column is
    // expected to be large or infinite where the clock and ZWD absorb the
    // vertical; that is not tuned away, so it is printed as measured.
    log->info("Network (station congruence) MDB TABLE (SPEC 7.3) — per station: "
              "run-median delta (cm, ENU) +- MAD, and the FORMAL coordinate MDB (m) "
              "with its unobservable-epoch count.  delta is the ERROR OF THE "
              "POSITION THE NETWORK USES: the held coordinate, plus the offset it already "
              "carries for the station under network.station_position_prior.  +East means "
              "that position sits that far East of where the data puts the antenna, so "
              "SUBTRACT it to correct.  'inf' counts the "
              "station-epochs behind these medians at which that direction was not "
              "estimable (the null-geometry ones are counted apart), and an MDB of n/a "
              "means it never was: neither is a large number to act on.  geo(t) is a "
              "calibrated ratio, not the geometric mean of t: 1 where sigma0 fits that "
              "station's sweeps.");
    for (const auto& kv : acc.stations()) {
        const int sta = kv.first;
        for (int li = 0; li < kCongruenceLabels; ++li) {
            const auto lab = static_cast<CongruenceLabel>(li);
            const NetworkCongruence::Ladder& L = acc.runLadder(sta, lab);
            if (L.n_epochs == 0) continue;
            const NetworkCongruence::DeltaStats d = acc.deltaStats(sta, lab);
            const NetworkCongruence::MdbStats  q = acc.mdbStats(sta, lab);
            log->info("Network (station congruence) {}/{}: n = {} station-epoch(s) "
                      "({} rows, {} degenerate, {} null-geometry, {} raw-formal)  |  "
                      "delta = E {:+.2f}+-{:.2f}  N {:+.2f}+-{:.2f}  U {:+.2f}+-{:.2f} cm "
                      "|  MDB = E {} ({} inf)  N {} ({} inf)  U {} ({} inf) m  |  "
                      "geo(t) = {:.3g}, {} over t > {:g}",
                      stationName(stations, sta), congruenceLabelName(lab),
                      L.n_epochs, L.n_rows, L.n_degenerate, L.n_null, L.n_raw_formal,
                      100.0 * d.med(0), 100.0 * d.mad(0),
                      100.0 * d.med(1), 100.0 * d.mad(1),
                      100.0 * d.med(2), 100.0 * d.mad(2),
                      mCell(q.med(0)), q.n_inf[0], mCell(q.med(1)), q.n_inf[1],
                      mCell(q.med(2)), q.n_inf[2],
                      L.geoT(), L.n_reported, acc.reportSigma());
            // The worst-epoch identity line is written only where there is a
            // finding to name.  On a 305-station roster an unconditional second
            // line would double a 600-line table; the line above already carries the
            // count over the threshold, and a finding needs a name, not every denominator.
            if (L.n_reported > 0)
                log->info("Network (station congruence) {}/{}: worst station-epoch "
                          "t = {:.4g} (T = {:.4g}, q = {}) with delta = "
                          "({:+.4f}, {:+.4f}, {:+.4f}) m ENU @tow {:.1f}",
                          stationName(stations, sta), congruenceLabelName(lab),
                          L.max_t, L.max_T, L.max_dof, L.max_delta(0),
                          L.max_delta(1), L.max_delta(2), L.max_tow);
        }
    }

    // ---- the degenerate population, named -----------------------------------
    if (t.degenerate > 0)
        log->info("Network (station congruence): {} of {} station-epoch(s) ({:.1f} %) "
                  "had at least one UNOBSERVABLE direction — the per-epoch station "
                  "clock and ZWD absorbing vertical is the expected cause, and the "
                  "MDB table's 'inf' counts say which direction and how often.  "
                  "MEASURED absorption, not a failure.",
                  t.degenerate, t.station_sweeps,
                  100.0 * static_cast<double>(t.degenerate)
                        / static_cast<double>(std::max<long long>(1, t.station_sweeps)));
    else
        log->info("Network (station congruence): NOT ONE station-epoch was degenerate "
                  "— all three ENU directions carried information at every sweep.  On "
                  "a lineage that estimates a per-epoch station clock and a ZWD this is "
                  "worth a second look at the eigenvalue columns before it is believed.");

    // ---- the separability 2x2 ---------------------------------------------
    // A coordinate fault is coherent across all lines of sight and should not
    // excite the per-LOS block tier; a single-LOS fault should excite that tier and
    // not this one.  Mass in c[0][0] (loud here, no block flagged) and c[1][1] (quiet here, a block
    // flagged) is the evidence that the two tiers partition the fault classes rather than duplicate each other.
    if (acc.separabilityKnown() == 0) {
        log->info("Network (station congruence): INC-3 separability is UNMEASURED — "
                  "the block-Baarda census was not armed, so no per-LOS verdict existed "
                  "to join against.  That is 'no verdict', which is NOT the same as "
                  "'the two tiers agreed'.  Arm network.block_baarda to measure it.");
    } else {
        const auto c = acc.separability();
        const long long n = c[0][0] + c[0][1] + c[1][0] + c[1][1];
        log->info("Network (station congruence): INC-3 separability over {} joined "
                  "station-epoch(s) — congruence LOUD x [block quiet {}, block flagged "
                  "{}] | congruence quiet x [{}, {}].  The a-cell (loud here, quiet "
                  "there) is the population ONLY this screen can see: a coherent "
                  "all-LOS coordinate offset.  A large b-cell instead means the two "
                  "tiers are firing on the same events and this screen is not adding a "
                  "fault class.",
                  n, c[0][0], c[0][1], c[1][0], c[1][1]);
    }

    // ---- no silent caps ------------------------------------------------------
    const long long dropped = acc.droppedSamples();
    if (dropped > 0)
        log->warn("Network (station congruence): {} station-epoch sample(s) were DROPPED "
                  "past the {}-per-(station x label) retention cap, so the medians and "
                  "MADs above cover the FIRST {} swept epochs of those stations, not the "
                  "whole run.  Raise the cap or shorten the run before quoting them as "
                  "run-wide numbers.",
                  dropped, kCongruenceMaxSamples, kCongruenceMaxSamples);

    if (!t.max_id.empty())
        log->info("Network (station congruence): worst station-epoch of the run "
                  "t = {:.4g} at {}.", t.max_t, t.max_id);
    log->info("Network (station congruence): MEASURE-ONLY in itself: the screen moved, "
              "deweighted and re-estimated no coordinate.  Where armed, the station verdict "
              "(network.station_verdict) takes a suspect station out on its t, and the "
              "earthquake response (network.station_open_response) opens station positions "
              "on it.");
}

// ---- The predict half ----
void networkCongruencePredict(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch.  Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const SyncedEpoch& se = ep.se;
    const double pl_now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (ctx.knobs.cg_on) ctx.carry.cg.beginEpoch(pl_now_s, se.time.tow);
}

// ---- Run-end reports ----

// Run-end report: the station congruence screen.
int networkCongruenceRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const NetworkSetupResult& setup = v.setup;

    // --- Station congruence run-end telemetry --------------------------------
    // "Every held coordinate on this network is right" and "the screen never
    // swept a station" produce identical silence, so the denominators come
    // first.  Then comes the MDB table, a service deliverable rather than a
    // diagnostic: the smallest coordinate fault this network can detect, per
    // station and per direction.  The body is in network/qc/Congruence.cpp, next
    // to the sweep that produces the numbers.
    if (ctx.knobs.cg_on)
        networkCongruenceRunEnd(ctx, log, setup.stations);
    return 0;
}

// ---- End of the run-end reports ----

// ---- PASS B station steps ----

StationStep networkCongruenceRowGeometry(StationBuild& build) {
    // ---- From the station build ----
    const NetworkRunContext& ctx = build.ctx;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    const StationDataRows& rows = build.rows;
    // Station congruence screen.  The one thing the assembly owes it: retain each
    // data row's position partial, which networkSplitStation drops unless
    // network.station_position_prior is on.  With the screen off the block below never
    // runs and StationAssembly::row_pos_enu stays empty (byte-identical, no allocation).
    const bool congruence_rows         = ctx.knobs.cg_on;
    // ---- End of the bindings ----

    // --- Station congruence screen
    // Retain the per-row position partial, the entries of the rows at the three position
    // slots, rotated into the station's local ENU frame.  With every coordinate held,
    // networkSplitStation has just left those slots out (its linearity guard throws if one
    // reaches A_r), and without this block a wrong held coordinate leaves no observable
    // footprint anywhere downstream.  Under network.station_position_prior (on in both
    // reference files) the split keeps them in A_r as east, north and up offsets, and this
    // block is the screen's own copy.
    //
    // ∂y/∂δp_ENU = ∂y/∂δp_ECEF · R_{ENU→ECEF}, because δp_ECEF =
    // R_{ENU→ECEF} δp_ENU and the columns of enuToEcefMatrix are the E/N/U
    // unit vectors in ECEF.  The partial is copied as is rather than rebuilt
    // from obs.los: the rows' entries and innovations come from one linearization,
    // so y ≈ H δx holds row by row for every observable the observation equation
    // can produce, and a sign convention re-derived per row type would be a
    // second source of truth that could disagree.
    //
    // Only the data rows exist at this point: every later step of kStationBuildSteps that writes rows (datum
    // pins, the anchor level hold, GLONASS anchors, ionosphere and troposphere constraints, SD-EWL rows,
    // carried priors, birth rows) appends them, so sizing to rows.rows() is
    // exact and the consumer's `row < row_pos_enu.rows()` test is the
    // structural bound on which rows can carry geometry.
    //
    // Thread-safety: pure per-station read of st.ecef + the rows, written into this
    // station's own slot.  Safe in the parallel produce phase.
    //
    // A station with no usable ECEF would rotate through a meaningless
    // lat/lon, so its matrix is left empty instead: the sweep then counts its
    // rows in `no_geom_rows` and reports the station as having no geometry.
    // A mis-rotated Jacobian would attribute a real offset to the wrong
    // direction.
    if (!(congruence_rows && rows.rows() > 0 && st.ecef.norm() > 1.0)) return StationStep::Next;
    const Eigen::Index pos_i = static_cast<Eigen::Index>(st.params.position[0]);
    if (pos_i >= 0 && pos_i + 2 < static_cast<Eigen::Index>(rows.n_slots)) {
        const Coordinates::Llh llh = Coordinates::ecefToLlh(st.ecef);
        const Eigen::Matrix3d R_enu2ecef =
            Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
        R.row_pos_enu.noalias() =
            slotColumns(rows, static_cast<int>(pos_i), 3) * R_enu2ecef;
    }
    return StationStep::Next;
}

// ---- End of the PASS B station steps ----

}  // namespace GnssProcessor
