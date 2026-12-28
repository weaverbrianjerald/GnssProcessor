/**
 * @file CodeBiasDatum.cpp
 * @brief Stage 2 of the network solve: the satellite code-bias datum (W6 in log tags and config keys).
 *        The declarations and their Doxygen are in network/solve/CodeBiasDatum.hpp.
 */

#include "network/solve/CodeBiasDatum.hpp"
#include "network/solve/SolveGlue.hpp"   // SolveDatum and the other typed values of the solve

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"   // systemOfSat, letterOfSat, constellationKey, SignalId
#include "network/state/StationParams.hpp"   // the stations' parameter sets: the satellite code biases
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/solve/ChainDatum.hpp"
#include "network/solve/ClockAnchor.hpp"   // guarded temporal clock anchor
#include "network/carry/ClockClone.hpp"    // the one-epoch clock clone
#include "network/carry/SharedHistory.hpp" // the shared history
#include "network/solve/DatumGraph.hpp"   // datum graph census: the per-epoch spectral hand-off
#include "network/diag/FrameDiag.hpp"   // networkDatumInfoRatio
#include "network/solve/HandoverStransform.hpp"   // the clock-pivot handover S-transform
#include "network/solve/PhaseDatum.hpp"
#include "network/solve/PivotHandover.hpp"
#include "network/qc/PrefitCensus.hpp"   // networkPrefitSigma0, the census-fed H σ̂₀
#include "network/qc/Raim.hpp"           // RaimPoolAdmissionTally: the within-epoch pool's admission tally
#include "network/qc/Relevel.hpp"
#include "network/qc/RhsAttrib.hpp"   // flight-recorder trip latch and inline dump
#include "network/qc/RobustStats.hpp"
#include "network/assembly/RowClassify.hpp"   // the row tags' readers: the pools' admission rule
#include "network/solve/Sbasis.hpp"
#include "filter/StateKeySchema.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/ProductCache.hpp"        // the bias product's clock-reference pair (network.n3c_bia_pin_pair)
#include "products/NetworkProductEmitter.hpp"
#include "math/TimeUtils.hpp"

#include <Eigen/Dense>

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "network/carry/DdPriorBuild.hpp"   // the replay's builders

namespace GnssProcessor {

// ---- Solve stages ----
/// The (satellite, signal) inter-signal corrections the present stations' data determine (Doxygen at the declaration).
std::set<std::string> networkIscBridgedRoster(const std::vector<NetStation>& stations,
                                              const std::vector<bool>& present,
                                              const GnssConfig& config_) {
    // --- ISC bridging roster --------------------------------------------
    // Which (satellite, companion signal) inter-signal corrections the data can reach
    // this epoch.  The test is per satellite and per same-band signal pair, not per
    // channel: an ISC is a pure bias difference, so it is determined if and only if some
    // present station carries both signals of that satellite in its own code-bias slots
    // (StationParams::shared.sat_code_bias, keyed by SatSignalId); the shared columns are
    // registered from the same map (networkAssemblyRegisterColumns_ in
    // ApplicationNetworkAssembly.cpp).  A channel that is dense network-wide, or two
    // signals present at different stations, does not determine it, because each
    // station's own receiver code bias absorbs its half.
    //
    // Built here rather than in the row builder because the builder never sees the
    // stations.  Empty unless network.sat_isc_state is armed, so an unarmed run never
    // reaches the builder's lookups.
    std::set<std::string> isc_bridged;
    if (config_.getNetworkConfig().sat_isc_state) {
        for (size_t i = 0; i < stations.size(); ++i) {
            if (!present[i]) continue;
            // sat -> the signals this station holds for it
            std::map<std::string, std::set<std::string>> by_sat;
            for (const auto& [code, slot] : stations[i].params.shared.sat_code_bias) {
                (void)slot;
                by_sat[net::satKey(code.sat)].insert(code.signal.obsCode(ObsType::Code));
            }
            for (const auto& [sat, sigs] : by_sat) {
                // The band digit of each signal, read once; a code that does not parse
                // has no band and no band-mate.
                const System sys = systemOfSat(sat);
                std::vector<std::pair<std::string, char>> digit_of;
                for (const auto& s : sigs)
                    if (const std::optional<SignalId> id = SignalId::fromObsCode(sys, s))
                        digit_of.emplace_back(s, id->digit);
                for (const auto& [a, da] : digit_of)
                    for (const auto& [b, db] : digit_of)
                        if (a != b && da == db)
                            isc_bridged.insert(sat + "|" + a);   // a is bridged to its band-mate
            }
        }
    }
    return isc_bridged;
}

/// The (satellite, extra signal, pin pair) code-bias columns the data determine (Doxygen at the declaration).
std::set<std::string> networkExtraBandRoster(const std::vector<NetStation>& stations,
                                             const std::vector<bool>& present,
                                             const GnssConfig& config_) {
    // --- Extra-band determination roster -----------------------------------
    // Which (satellite, extra signal) code-bias columns the data determine this epoch,
    // for a given pin pair.  The test is per satellite and per station, not per channel:
    // with the pinned pair fixing that station's slant ionosphere and the satellite
    // clock, one station carrying code on the pair's first band, on its second band and
    // on the extra signal determines d_k up to the family constant that its own receiver
    // extra-band code bias absorbs.  A channel that is dense network-wide does not: three
    // stations each holding one of the three codes leave the ionosphere free at all three.
    //
    // Keys carry the pin pair's band digits as well as the satellite and signal
    // ("sat|signal|b1b2"), because the builder's realized pair is not always (L1, L2)
    // (the selection follows the registered signal set, and the family pair hold can hold
    // it), and a roster that answered for the wrong pair would free a column that nothing
    // determines.  Built here rather than in the row builder because the builder never
    // sees the stations.  Empty unless network.sat_gf_extra_band_free is armed, so an unarmed
    // run never reaches the builder's lookups.
    std::set<std::string> extra_band_determined;
    if (config_.getNetworkConfig().sat_gf_extra_band_free) {
        for (size_t i = 0; i < stations.size(); ++i) {
            if (!present[i]) continue;
            // sat -> the code signals this station holds for it (the set's sat_code_bias is
            // code-only: networkAdmitSharedStates adds slots for raw code signals alone).
            std::map<std::string, std::set<std::string>> by_sat;
            for (const auto& [code, slot] : stations[i].params.shared.sat_code_bias) {
                (void)slot;
                by_sat[net::satKey(code.sat)].insert(code.signal.obsCode(ObsType::Code));
            }
            for (const auto& [sat, sigs] : by_sat) {
                const System sys = systemOfSat(sat);
                std::set<char> bands;   // RINEX band digits
                for (const auto& s : sigs)
                    if (const auto id = SignalId::fromObsCode(sys, s)) bands.insert(id->digit);
                if (bands.size() < 3) continue;   // a pair plus an extra band, or nothing
                for (const auto& sk : sigs) {
                    const std::optional<SignalId> id_k = SignalId::fromObsCode(sys, sk);
                    if (!id_k) continue;
                    for (const char b1 : bands) {
                        if (b1 == id_k->digit) continue;
                        for (const char b2 : bands) {
                            if (b2 == b1 || b2 == id_k->digit) continue;
                            extra_band_determined.insert(sat + "|" + sk + "|"
                                                         + std::string{b1, b2});
                        }
                    }
                }
            }
        }
    }
    return extra_band_determined;
}

/// The on-path telemetry of the folded datum rows and the emit site's ISC verdicts (Doxygen at the declaration).
void networkCodeBiasDatumRecord(NetworkRun& run, const NetworkEpoch& ep,
                                const NetworkSbasis::CodeBiasDatumRows& cbd,
                                const std::set<std::string>& isc_bridged, EpochEvents& events) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::vector<std::pair<std::string, std::string>>& registered_code_keys =
        ep.columns.registered_code_keys;
    auto& this_epoch_if_pin_real = events.code_datum.this_epoch_if_pin_real;   // read: the realized pin pairs
    std::set<std::string>& this_epoch_extra_band_held = events.code_datum.this_epoch_extra_band_held;   // written
    // ---- End of the bindings ----
    // On-path telemetry.  In the no-constraint posture these rows are the
    // whole satellite code-bias datum, not a gauge beside an ionosphere constraint,
    // so the run counts the epochs that folded them and the channel levels they
    // pinned.  A count of 0 folded identifies inert wiring, which the log alone
    // cannot tell apart from a working run.
    if (config_.getNetworkConfig().w6_iono_constraint
        == NetworkW6IonoConstraint::None) {
        ++ctx.counters.n_w6_iono_none_epochs;
        ctx.counters.n_w6_iono_none_s2z_rows +=
            static_cast<std::size_t>(cbd.n_s2z_channels);
    }
    // On-path telemetry.  Under the no-constraint posture this row is the
    // datum for the between-satellite geometry-free split, so the run counts the
    // satellites that received one and, under broadcast_tgd, how many got a real
    // group delay and how many a fallback zero.
    if (config_.getNetworkConfig().sat_gf_datum != NetworkSatGfDatum::NoneMode) {
        ++ctx.counters.n_sat_gf_epochs;
        ctx.counters.n_sat_gf_rows   += static_cast<std::size_t>(cbd.n_sat_gf_rows);
        ctx.counters.n_sat_gf_tgd    += static_cast<std::size_t>(cbd.n_sat_gf_tgd_hits);
        ctx.counters.n_sat_gf_tgd0   += static_cast<std::size_t>(cbd.n_sat_gf_tgd_zero);
        ctx.counters.n_sat_gf_fallback +=
            static_cast<std::size_t>(cbd.n_sat_gf_tgd_missing
                                     + cbd.n_sat_gf_pair_not_l1l2);
        ctx.counters.n_sat_gf_extra    += static_cast<std::size_t>(cbd.n_sat_gf_extra_rows);
        ctx.counters.n_sat_gf_isc0     += static_cast<std::size_t>(cbd.n_sat_gf_isc_zero);
        ctx.counters.n_sat_gf_sameband += static_cast<std::size_t>(cbd.n_sat_gf_sameband_free);
        ctx.counters.n_sat_gf_s2z_suppressed +=
            static_cast<std::size_t>(cbd.n_s2z_suppressed);
        ctx.counters.n_sat_gf_carried += static_cast<std::size_t>(cbd.n_sat_gf_carried);
        ctx.counters.n_sat_gf_anchored+= static_cast<std::size_t>(cbd.n_sat_gf_anchored);
        // The anchored rows of satellites seen before (row-epochs).
        prmRespond(ctx.counters.prm_resp, ResponseSite::CbTimeLinkReanchor,
                   cbd.n_sat_gf_reanchored);
        ctx.counters.n_isc_observed += static_cast<std::size_t>(cbd.n_isc_observed);
        ctx.counters.n_isc_pinned   += static_cast<std::size_t>(cbd.n_isc_pinned);
        // The same counters per constellation letter.
        for (const auto& [cst, g] : cbd.sat_gf_by_const) {
            auto& a = ctx.counters.sat_gf_by_const[cst];
            a.rows += g.rows;              a.tgd_hits += g.tgd_hits;
            a.tgd_zero += g.tgd_zero;      a.tgd_missing += g.tgd_missing;
            a.pair_no_gd += g.pair_no_gd;  a.extra_rows += g.extra_rows;
            a.isc_zero += g.isc_zero;      a.sameband_free += g.sameband_free;
            a.carried += g.carried;        a.anchored += g.anchored;
        }
        // The three extra-band dispositions, and the sum-to-zero level re-references of
        // every channel that keeps its row, freed or not, which are a decoupling edge.
        ctx.counters.n_extra_band_free    += static_cast<std::size_t>(cbd.n_extra_band_free);
        ctx.counters.n_extra_band_carried += static_cast<std::size_t>(cbd.n_extra_band_carried);
        ctx.counters.n_extra_band_held    += static_cast<std::size_t>(cbd.n_extra_band_held);
        ctx.counters.n_s2z_reseed_rows    += static_cast<std::size_t>(cbd.n_s2z_reseed_rows);
        ctx.counters.n_s2z_reseed_sats    += static_cast<std::size_t>(cbd.n_s2z_reseed_sats);
        // The held keys are taken from the builder rather than re-derived here.  The
        // ISC verdicts below are re-derived because they are a two-way test on one
        // roster; a hold is a three-way branch over the roster and the carry map, and
        // a second derivation of it could drift from the first.  Empty unless armed.
        this_epoch_extra_band_held = cbd.extra_band_held;
        // Re-derive the per-key verdicts for the emit side from the same two inputs the
        // row builder used: this epoch's realized IF pin pair (so a held or
        // re-selected pair is respected) and the bridging roster.  They are derived
        // here rather than returned from the builder because the emit prep needs them
        // keyed, and a second return channel for the same fact could drift from the
        // first.
        ctx.carry.this_epoch_isc_obs.clear();
        ctx.carry.this_epoch_isc_pinned.clear();
        // The verdicts exist only under network.sat_isc_state, as the networkSolPrep
        // erase site assumes (both sets are empty unless the knob is armed).  With the
        // knob off, isc_bridged is empty by construction, so this
        // loop would class every companion on the pin pair's second band as pinned
        // and the emit prep would erase it from the wire, including a Galileo C5X
        // column beside the (C1C, C5Q) pair, which the per-signal datum rows pin at the
        // pair's own target and which the combined-channel consumer needs.  With the
        // knob off that rule stands: the column is pinned, the assertion is counted
        // in n_sat_gf_isc_zero, and the bias is emitted.  On the GPS dual posture no
        // band-2 companion is registered (C2W is every station's latch), so GPS-only
        // output does not depend on this guard.
        if (config_.getNetworkConfig().sat_isc_state) {
            for (const auto& [sat, sig] : registered_code_keys) {
                const auto pit = this_epoch_if_pin_real.find(sat);
                if (pit == this_epoch_if_pin_real.end()) continue;
                const std::string& sig1 = pit->second.first;
                const std::string& sig2 = pit->second.second;
                if (sig == sig1 || sig == sig2) continue;
                const System sys = systemOfSat(sat);
                const std::optional<SignalId> id_sig  = SignalId::fromObsCode(sys, sig);
                const std::optional<SignalId> id_sig2 = SignalId::fromObsCode(sys, sig2);
                if (!id_sig || !id_sig2 || id_sig->digit != id_sig2->digit) continue;
                (isc_bridged.count(sat + "|" + sig) ? ctx.carry.this_epoch_isc_obs
                                                    : ctx.carry.this_epoch_isc_pinned)
                    .insert(sat + "|" + sig);
            }
        }
    }
}

/// The first-N code-bias datum summary line, gated on the estimability budget (Doxygen at the declaration).
void networkCodeBiasDatumFirstNLog(NetworkRun& run, const NetworkEpoch& ep,
                                   const NetworkSbasis::CodeBiasDatumRows& cbd) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkEstimator& est = run.engines.est;
    int n_cb = ep.columns.n_cb;
    auto& spectrum_diag_budget = ctx.counters.spectrum_diag_budget;
    // ---- End of the bindings ----
    if (spectrum_diag_budget > 0)   // first-N (stage 5, networkEstimabilityDump, spends the budget)
        log->warn("Network[W6-cb]{}: nshared={}, n_cb={}, folded {} code-bias gauge "
                  "rows (IF pin for {} sats + sum-to-zero for {} (const,signal) levels"
                  "{})",
                  // In the no-constraint posture these rows are the whole satellite
                  // code-bias datum, not a gauge beside an ionosphere constraint.
                  // Naming the posture on the line that reports the row count lets a
                  // first-N read of any log tell which datum produced the product.
                  config_.getNetworkConfig().w6_iono_constraint
                          == NetworkW6IonoConstraint::None
                      ? "[iono-none]" : "",
                  est.numShared(), n_cb, cbd.H.rows(), cbd.n_if_pin_sats,
                  cbd.n_s2z_channels,
                  // Name the datum on the line that reports the row count, so a first-N
                  // read of any log tells which S-basis produced the product: the zero
                  // and TGD frames differ by mu_j*c*T_GD on a band-j code bias, mu_j =
                  // (f_1/f_j)^2, and by -c*T_GD in the emitted ionosphere.
                  cbd.n_sat_gf_rows > 0
                      ? fmt::format(
                            " + SAT-GF {} datum for {} sats{}",
                            config_.getNetworkConfig().sat_gf_datum
                                    == NetworkSatGfDatum::BroadcastTgd
                                ? "broadcast_tgd" : "zero",
                            cbd.n_sat_gf_rows,
                            config_.getNetworkConfig().sat_gf_datum
                                    == NetworkSatGfDatum::BroadcastTgd
                                ? fmt::format(" ({} at c*T_GD, {} broadcast T_GD=0, "
                                              "{} fallback-to-zero)",
                                              cbd.n_sat_gf_tgd_hits, cbd.n_sat_gf_tgd_zero,
                                              cbd.n_sat_gf_tgd_missing
                                                  + cbd.n_sat_gf_pair_not_l1l2)
                                : std::string())
                      : std::string());
}

/// The satellite code-bias datum: the rosters, the rows, their fold and capture (Doxygen at the declaration).
void networkCodeBiasDatum(NetworkRun& run, const NetworkEpoch& ep, EpochWorkspace& ws, EpochEvents& events) {
    // ---- From the run, the epoch and the solve's values ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    NetworkSetupResult& setup = run.setup;
    NetworkEstimator& est = run.engines.est;
    const std::vector<bool>& present = ep.pass_a.present;
    const std::vector<std::pair<std::string, std::string>>& registered_code_keys =
        ep.columns.registered_code_keys;
    const bool   within_epoch_armed = ctx.knobs.within_epoch_armed;   // network.raim_within_epoch
    auto& stations = setup.stations;
    EpochEvents::CodeDatum& code_datum_ev = events.code_datum;   // written
    auto& this_epoch_if_pin_sel = code_datum_ev.this_epoch_if_pin_sel;
    auto& this_epoch_if_pin_real = code_datum_ev.this_epoch_if_pin_real;
    // The previous-epoch code-bias values as the builder reads them ("<c>|<signal>" -> sat).
    const std::map<std::string, std::map<std::string, double>> code_bias_prev_ =
        net::channelMap(ctx.entities.constellations, &net::ChannelState::code_bias_prev);
    // The IF-pin pairs and the seen set as the builder reads them.
    const std::map<std::string, std::pair<std::string, std::string>> code_bias_ifpin_pair_ =
        net::satMap(ctx.entities.sats, &net::SatelliteState::code_bias_ifpin_pair);
    auto& this_epoch_cb_ifpin = code_datum_ev.this_epoch_cb_ifpin;
    // The single-leg edges open at the last kept epoch (network.code_pin_single_leg_hold).
    const std::map<std::string, NetworkSbasis::CodePinLegEdge> code_pin_leg_edge =
        net::satMap(ctx.entities.sats, &net::SatelliteState::code_pin_leg_edge);
    auto& this_epoch_cb_reseed = code_datum_ev.this_epoch_cb_reseed;
    const std::set<std::string> code_bias_sat_seen_ =
        net::satSet(ctx.entities.sats, &net::SatelliteState::code_bias_seen);
    auto& code_bias_datum_resumed_ = ctx.carry.code_bias_datum_resumed_;
    const bool   emit_clock_disc = ctx.knobs.emit_clock_disc;            // clock disc channel and per-constellation bump scoping
    const bool   cb_time_linked  = ctx.knobs.cb_time_linked;      // impose the code-bias datum (IF pin and per-(constellation, signal) s2z) as a time datum: pin the change from the previous epoch's solved values rather than the level to zero
    auto& cap_H = ws.cap_H;
    auto& cap_z = ws.cap_z;
    auto& cap_constraint_weight = ws.cap_constraint_weight;
    auto& cap_has_constraint = ws.cap_has_constraint;
    // ---- End of the bindings ----
    // The satellite code-bias datum rows are built by
    // NetworkSbasis::buildCodeBiasDatumRows, whose Doxygen holds the design
    // (IF pin and per-(constellation, signal) sum-to-zero, time-linking).  The
    // fold, the RAIM-replay cap_* capture and the first-N summary stay here (writer-site
    // list, RunTypes.hpp).
    // The code-datum events start empty every epoch (EpochEvents), so an entry of an epoch
    // that was then withheld, or whose code-bias block below was skipped, cannot reach this
    // epoch's emit site.
    if (config_.estimateNetworkSatCodeBias() && !registered_code_keys.empty()) {
        // Carrier frequency of a (sat,signal) from any present station's model.
        auto freqOf = [&](const std::string& sat, const std::string& sig) -> double {
            for (size_t i = 0; i < stations.size(); ++i)
                if (present[i]) {
                    const double f = stations[i].rows->freq.getFrequency(sig, systemOfSat(sat), sat);
                    if (std::isfinite(f) && f > 0.0) return f;
                }
            return 0.0;
        };

        std::set<std::string> isc_bridged = networkIscBridgedRoster(stations, present, config_);

        // The family clock datum's arms; the builder reads the two family arms only under the
        // time link (and the first-sighting prior only with the family difference).  The pin
        // reference is the bias product's clock-reference pair per constellation, supplied
        // only under network.n3c_bia_pin_pair.
        NetworkSbasis::CodeDatumFamilyArms family_arms{config_.networkCodeDatumPairContinuity(),
                                                       config_.networkCodeDatumFamilyDifference(),
                                                       config_.networkCodeFamilyBirthPriorSigmaM()};
        if (config_.networkN3cBiaPinPair())
            for (const auto& [letter, ref] : ProductCache::getInstance().getClockRefSignals())
                family_arms.pin_reference.emplace(letter, std::make_pair(ref.sig1, ref.sig2));

        std::set<std::string> extra_band_determined = networkExtraBandRoster(stations, present, config_);

        // The first-sighting family prior keys its birth test on how this
        // epoch's carry folds each code-bias column (decided before PASS B by
        // networkCarryDecide), so a READMIT seed is not a birth.  Collected only with the prior
        // armed; the builder reads it only then.
        const NetworkSbasis::CodeBiasCarryMap cb_carry =
            config_.networkCodeFamilyBirthPriorSigmaM() > 0.0 ? networkCodeBiasCarryMap(ctx)
                                                              : NetworkSbasis::CodeBiasCarryMap{};
        // The single-leg hold (network.code_pin_single_leg_hold) and the edges open at the
        // last kept epoch; empty and off unless armed.
        NetworkSbasis::CodePinLegHoldArm pin_leg_hold;
        pin_leg_hold.armed = config_.networkCodePinSingleLegHold();
        if (pin_leg_hold.armed) pin_leg_hold.open = code_pin_leg_edge;
        const auto cbd = NetworkSbasis::buildCodeBiasDatumRows(
            est, registered_code_keys, freqOf,
            cb_time_linked, emit_clock_disc,
            // The satellite GF datum mode and the run-latched broadcast targets.  The
            // targets are empty in every mode except broadcast_tgd, and an empty target
            // makes the builder fall back to zero rather than guess.
            config_.getNetworkConfig().sat_gf_datum, setup.sat_gf_target_m,
            // The time link of those rows.
            config_.getNetworkConfig().sat_gf_datum_time_linked,
            config_.getNetworkConfig().sat_isc_state, isc_bridged,
            // The extra-band columns the data determine, and the knob that frees them.
            config_.getNetworkConfig().sat_gf_extra_band_free, extra_band_determined,
            code_bias_prev_, code_bias_ifpin_pair_,
            code_bias_sat_seen_, code_bias_datum_resumed_,
            this_epoch_if_pin_sel, this_epoch_if_pin_real,
            this_epoch_cb_ifpin, this_epoch_cb_reseed,
            family_arms,
            cb_carry,
            pin_leg_hold,
            // BeiDou's TGD1 describes (B1I, B3I) (default off).
            config_.getNetworkConfig().sat_gf_bds_tgd1);
        // Hand this epoch's pair holds, pair changes, family-row realizations and
        // first-sighting prior rows and skips to the emit site (networkCodeDatumFamilyKeptEpoch) and the
        // single-leg records to the stash (networkCodePinLegKeptEpoch), which count them once per kept
        // epoch.  The containers are empty unless an arm is effective, so the default path copies nothing.
        code_datum_ev.this_epoch_if_pin_holds = cbd.if_pin_pair_holds;
        code_datum_ev.this_epoch_cb_pin_leg = cbd.pin_leg;
        code_datum_ev.this_epoch_if_pin_changes = cbd.if_pin_pair_changes;
        code_datum_ev.this_epoch_cb_family_rows = cbd.family_rows;
        code_datum_ev.this_epoch_cb_family_births = cbd.family_birth_priors;
        code_datum_ev.this_epoch_cb_family_birth_skips = cbd.family_birth_skips;
        // The channels whose sum-to-zero row re-seeded, for the receiver IFB carry of the band-5 receiver delay
        // (the harvest erases the entries of a re-seeded family; nothing reads it otherwise).
        code_datum_ev.this_epoch_cb_reseed_channels = cbd.reseed_channels;
        // Record the IF pin pair election in the signal roster.  This is the only site that
        // knows which signals the S-basis pinned this epoch (the realized pair, after the family
        // pair hold).  It fills BandRoster::datum_code / datum_phase and a
        // census; the solve does not read them (the wire's signal declaration does, in
        // networkLedgerEmitBuildDeclaration).  No knob of its own; a no-op while the
        // roster is inactive.
        networkSignalRosterDatumPin(ctx, this_epoch_if_pin_real);
        if (cbd.H.rows() > 0) {
            // One kind per row, by row type (the builder's row_kinds); a size
            // mismatch would leave the fold without a kind, on the table's integrity line.
            est.contributionRowKinds(&cbd.row_kinds);
            est.addSharedConstraintRows(cbd.H, cbd.z, NetworkSbasis::kCodeBiasGaugeWeight);
            networkCodeBiasDatumRecord(run, ep, cbd, isc_bridged, events);
            if (within_epoch_armed) {
                cap_H = cbd.H; cap_z = cbd.z;
                ws.cap_row_kinds = cbd.row_kinds;   // the replay names the same kinds
                cap_constraint_weight = NetworkSbasis::kCodeBiasGaugeWeight;
                cap_has_constraint = true;
            }
        }
        // --- The first-sighting family prior (network.code_family_birth_prior_sigma_m) ---
        // One soft row d_X - d_P = mu per satellite whose Galileo band-1 X column or partner
        // column is born this epoch (NetworkSbasis::codeFamilyBirthPriors).  The fold path is
        // its own call at its own weight 1/sigma^2 (NetworkSbasis::foldFamilyBirthRows, kind
        // CbFamilyBirth), and the rows are captured for the RAIM replay in their own slot
        // (EpochWorkspace::cap_birth_*), not stacked into the gauge capture above.  The
        // alternative, scaling each soft row by sqrt(w_soft/w_gauge) inside cbd.H so the one
        // H/z/weight capture carries it, folds the same information only to rounding
        // (w_gauge * s * s is not exactly 1/sigma^2), and it would make cbd.H stop being the
        // gauge stack it is documented as: the first-N summary log would count soft priors as gauge
        // rows, and every per-row reader of the stack (the row kinds, the per-kind RHS capture
        // of addSharedConstraintRows) would have to tell the two apart.  A separate capture
        // costs three workspace fields and one re-fold through the same helper, and keeps
        // "gauge row" meaning one thing.  Contribution kind: CbFamilyBirth, its own line in the
        // "contributions as armed" table (shared_rows, satellite, rows, weight
        // 1/sigma^2), which reads 0 on every run without the prior.  Folded once per
        // (satellite, birth): the builder's birth test reads the carry, so a born column is a
        // veteran from the next kept epoch on and a READMIT seed is not a birth.  Empty unless
        // the prior is effective (no fold, no capture).
        if (cbd.family_birth_H.rows() > 0) {
            NetworkSbasis::foldFamilyBirthRows(est, cbd.family_birth_H, cbd.family_birth_z,
                                               cbd.family_birth_weight);
            if (within_epoch_armed) {
                ws.cap_birth_H      = cbd.family_birth_H;
                ws.cap_birth_z      = cbd.family_birth_z;
                ws.cap_birth_weight = cbd.family_birth_weight;
            }
        }
        networkFoldCodeBiasKaulaPrior(run, ep, ws);
        networkCodeBiasDatumFirstNLog(run, ep, cbd);
    }
}
// ---- End of the solve stages ----

} // namespace GnssProcessor
