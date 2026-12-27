/**
 * @file SetupStations.cpp
 * @brief @internal The setup stages of the stations, and the run-end report of the stations as set up.
 *
 * Three stages of kNetworkSetupStages (ApplicationNetworkSetup.cpp), in the order they run: the stations (behind the
 * network-wide coverage gates), the phase families as armed and the roster's table.  The run-end part repeats what the
 * setup found: the marker to antenna-reference-point reduction and each station's ocean tide loading source.
 */

#include "network/driver/SetupStages.hpp"

#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "corrections/OceanTideSource.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "model/PppModel.hpp"
#include "network/assembly/MultiGnss.hpp"      // networkMultiGnssActive
#include "network/assembly/PhaseFamily.hpp"
#include "network/assembly/SignalRoster.hpp"   // signalRosterPhaseFamilies
#include "network/assembly/StationRows.hpp"    // StationRowInputs
#include "network/diag/RunTraces.hpp"          // writeStationRoster
#include "network/driver/Run.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"     // startStationParams
#include "products/ProductParser.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "rinex/RinexParser.hpp"
#include "slip/IfPhaseSlipDetector.hpp"
#include "slip/MwSlipDetector.hpp"
#include "slip/TurboEditResolver.hpp"

#include <Eigen/Dense>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// The stations and the source of each one's ocean tide loading, for the line that counts them.
static std::vector<OceanTideStation> oceanTideStations(const std::vector<NetStation>& stations) {
    std::vector<OceanTideStation> out;
    out.reserve(stations.size());
    for (const NetStation& st : stations)
        out.push_back({ st.name, st.model->getGeometry().oceanTideSource() });
    return out;
}

// Joins names into a comma-separated list for the summary lines.
static std::string stationNameList(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) { if (i) s += ", "; s += v[i]; }
    return s;
}

// What the coverage gates admit, per constellation; an empty map admits every code or phase signal.
struct SignalGates {
    std::map<std::string, std::set<std::string>> signal_allowlist;       // drop gate (code and phase)
    std::map<std::string, std::set<std::string>> phase_bias_allowlist;   // float gate (phase only)
};

// The network-wide coverage gates: the codes admitted per constellation and the phase signals that keep a satellite
// bias.
static SignalGates networkSetupSignalCoverage(const NetworkSetupEnv& env, const NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const auto& synced = setup.sync->getSyncedEpochs();
    SignalGates gates;
    auto& signal_allowlist     = gates.signal_allowlist;       // written
    auto& phase_bias_allowlist = gates.phase_bias_allowlist;   // written

    // --- Network-wide signal coverage gate (network.signal_min_station_fraction) ---
    // A RINEX code enters the solve only if enough of the network tracks it, so a
    // sparse channel (e.g. GPS L2S, ~13% of stations) is dropped at every station
    // instead of being mixed in only at the stations that track it, which is what
    // the per-station channel_mode does.  Every retained signal's satellite bias is
    // then estimated from a dense, consistent station set.  Coverage is tallied over
    // the synced epochs: a station tracks a code if it reports it for any satellite
    // in any epoch, and coverage = (#stations tracking the code) / (#stations
    // observing that constellation).  Off (0) leaves the allowlist empty, so every
    // tracked channel is admitted (byte-identical to the ungated producer).
    //
    // Two independent gates share one coverage tally.  signal_min_station_fraction
    // drops a sparse code (PppModel::setSignalAllowlist).
    // network.phase_bias_min_station_fraction floats it instead: the observation is
    // kept but its satellite phase-bias state is withheld
    // (the allow-list networkAdmitSharedStates reads), so the float ambiguity absorbs
    // the bias and the signal is not AR-eligible.  Both default to 0 (empty
    // allowlists, byte-identical).
    const double sig_cover_min = config_.networkSignalMinStationFraction();
    const double pb_cover_min  = config_.networkPhaseBiasMinStationFraction();
    // Under the all-channel widening the tally is reported even with the gate at 0:
    // "0 = every tracked channel admitted" is a statement about which channels
    // entered the solve, and the run log has to make it.
    const bool chan_all_tally = config_.networkChannelModeAll();
    if (sig_cover_min > 0.0 || pb_cover_min > 0.0 || chan_all_tally) {
        std::map<std::string, std::set<std::pair<std::string, std::string>>> sta_tracks; // station -> {(system, code)}
        for (const auto& se : synced) {
            for (const auto& [sta, sat_obs] : se.by_station) {
                if (sat_obs.empty()) continue;
                auto& trk = sta_tracks[sta];
                for (const auto& ob : sat_obs) {
                    if (ob.system == System::Unknown) continue;
                    const std::string sys = systemName(ob.system);
                    for (const auto& [code, val] : ob.measurements) {
                        (void)val;
                        const ObsType t = obsTypeOf(code);
                        if (t != ObsType::Code && t != ObsType::Phase)
                            continue;   // code + phase channels only
                        trk.insert({sys, code});
                    }
                }
            }
        }
        std::map<std::string, int> sys_n;                          // system -> #stations observing it
        std::map<std::pair<std::string, std::string>, int> code_n; // (system, code) -> #stations tracking it
        for (const auto& [sta, trk] : sta_tracks) {
            (void)sta;
            std::set<std::string> sys_here;
            for (const auto& sc : trk) { ++code_n[sc]; sys_here.insert(sc.first); }
            for (const auto& sys : sys_here) ++sys_n[sys];
        }
        for (const auto& [key, n] : code_n) {
            if (sys_n[key.first] <= 0) continue;
            const double frac = static_cast<double>(n) / sys_n[key.first];
            if (sig_cover_min > 0.0 && frac >= sig_cover_min)
                signal_allowlist[key.first].insert(key.second);
            // The float gate applies to phase codes only (it withholds phase-bias states).
            if (pb_cover_min > 0.0 && obsTypeOf(key.second) == ObsType::Phase
                && frac >= pb_cover_min)
                phase_bias_allowlist[key.first].insert(key.second);
        }
        auto reportGate = [&](const char* label, double thr,
                              const std::map<std::string, std::set<std::string>>& allow,
                              bool phase_only, bool force = false) {
            if (thr <= 0.0 && !force) return;
            for (const auto& [sys, ns] : sys_n) {
                std::set<std::string> codes;
                for (const auto& [key, cnt] : code_n) {
                    (void)cnt;
                    if (key.first != sys) continue;
                    if (phase_only && obsTypeOf(key.second) != ObsType::Phase) continue;
                    codes.insert(key.second);
                }
                std::string keep, gate;
                auto ait = allow.find(sys);
                for (const auto& c : codes) {
                    const std::string tag = fmt::format("{}({:.0f}%)", c, 100.0 * code_n[{sys, c}] / ns);
                    // A threshold of 0 leaves the allow-list empty, which the producer
                    // reads as "admit every tracked channel"; without this clause the
                    // forced tally would print the whole list under
                    // GATE, the opposite of what the run does.
                    const bool admitted =
                        (thr <= 0.0) ? true : (ait != allow.end() && ait->second.count(c));
                    std::string& tgt = admitted ? keep : gate;
                    tgt += (tgt.empty() ? "" : " ") + tag;
                }
                log->info("Network {} gate [{}≥{:.0f}%]: {} stations observe {} — "
                          "KEEP [{}] | GATE [{}]", label, sys, 100.0 * thr, ns, sys, keep, gate);
            }
        };
        reportGate("signal-coverage (drop)", sig_cover_min, signal_allowlist, false,
                   chan_all_tally);
        reportGate("phase-bias (float)",     pb_cover_min,  phase_bias_allowlist, true);
        if (chan_all_tally && sig_cover_min <= 0.0)
            log->info("Network: the coverage gate "
                      "network.signal_min_station_fraction is 0, so EVERY tracked "
                      "channel above is admitted and the widening models all of them.  "
                      "The KEEP list is the whole tally and the GATE list is empty by "
                      "construction; the per-channel percentages are what a nonzero "
                      "gate would cut against.");
    }
    return gates;
}

// What the station build finds about the roster, for the summary lines and the run-end report.
struct StationRosterCensus {
    // Stations whose RINEX receiver antenna matched no loaded ATX entry (zero receiver
    // PCO/PCV applied).  Collected during buildStation for a single startup summary
    // warning; the per-observation site logs only at trace level.
    std::vector<std::string> unmatched_antenna_stations;
    // Tier 1 (the always-on radome→NONE fallback): stations matched through the
    // type-preserving, radome-agnostic NONE calibration (mm-level) instead of an
    // exact (type, radome) entry.  Reported once.
    std::vector<std::string> radome_fallback_stations;
    // Tier 2 (network.exclude_unmodeled_antenna_stations): stations dropped from
    // the network because their receiver antenna type is unknown to the loaded
    // ANTEX even after the radome→NONE fallback (unmodelled receiver PCO/PCV).
    std::vector<std::string> excluded_unmodeled_antenna_stations;
    // Per active constellation with a priority list, the route each station's
    // receiver correction takes on the two lowest bands of that list ("exact",
    // "same_system", "cross_system", "none"), collected for one summary line:
    // system -> route -> station names.  Filled only when a constellation other than
    // GPS is active, so a GPS-only setup log is unchanged.
    std::map<std::string, std::map<std::string, std::vector<std::string>>> atx_src_by_sys;
    // The marker to antenna-reference-point reduction (network.station_marker_to_arp), counted in both knob states.
    int    n_ecc_stations   = 0;        // roster stations with a nonzero header eccentricity
    int    n_ecc_reduced    = 0;        // of those, the ones actually moved
    int    n_ecc_over_1cm   = 0;        // |H|, |E| or |N| above 0.01 m
    double ecc_max_h        = 0.0;      // largest |H| on the roster (signed value kept)
    double ecc_max_abs      = 0.0;      // largest |H|, |E| or |N| on the roster
    std::string ecc_max_h_station;
    std::vector<std::string> no_ecc_record_stations;  // header carried no record at all
};

// buildStation outcome: Built (pushed to `stations`), ExcludedUnmodeledAntenna
// (tier-2 policy drop: counted, not built), or Failed (parser/load error).
enum class StationOutcome { Built, ExcludedUnmodeledAntenna, Failed };

// --- Marker → ARP roster reduction ----------------------------
// Marker → antenna-reference-point reduction of the roster's configured
// coordinates (network.station_marker_to_arp).  The
// eccentricities are read in both knob states (standing invariant #4: a run
// with the knob off still reports the size of the error it does not correct);
// the reduction is applied only when network.station_marker_to_arp is armed.
//
// `position_ecef` is a published coordinate (IGS SSC/SINEX, NGS SIF, a
// surveyed RINEX header) and therefore references the monument, while the
// observations refer to the antenna and the ATX phase-centre model is defined
// relative to the antenna reference point.  The reduction happens here, once,
// before st.ecef reaches the station's parameter set (startStationParams), the PppModel, the
// row inputs, st.pstate or any geometry, through the same
// Coordinates::markerToArp that the held-out consumer's truth uses.
// markerToArp is an exact no-op at or below a 1e-6 m eccentricity, so a
// 0/0/0 station is bit-for-bit unchanged in either knob state.
static void reduceMarkerToArp(const NetworkSetupEnv& env, const StationConfig& cfg, const RinexParser& parser,
                              NetStation& st, StationRosterCensus& census) {   // both written
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const bool marker_to_arp = config_.networkStationMarkerToArp();

    const Eigen::Vector3d hen = parser.getAntennaDeltaHen();
    const bool   has_record = parser.hasAntennaDeltaHen();
    const double ecc_norm   = hen.norm();
    const double abs_max    = hen.cwiseAbs().maxCoeff();
    if (!has_record) {
        // Left unchanged, with a warning (U1).  A missing record is not a zero
        // eccentricity: the coordinate cannot be reduced, so any eccentricity
        // the station has stays in the run as a modelling error, whether or
        // not the knob is armed.
        census.no_ecc_record_stations.push_back(cfg.name);
        log->warn("Network: station '{}' has NO 'ANTENNA: DELTA H/E/N' record "
                  "in its RINEX header — its configured coordinate is used as given "
                  "(no marker -> ARP reduction possible). If that coordinate is a "
                  "monument coordinate the station is held below its antenna.",
                  cfg.name);
    } else if (ecc_norm > 1e-6) {
        ++census.n_ecc_stations;
        if (abs_max > 0.01) ++census.n_ecc_over_1cm;
        if (abs_max > census.ecc_max_abs) census.ecc_max_abs = abs_max;
        if (std::abs(hen(0)) > std::abs(census.ecc_max_h)) {
            census.ecc_max_h = hen(0);
            census.ecc_max_h_station = cfg.name;
        }
        if (marker_to_arp) {
            st.ecef = Coordinates::markerToArp(st.ecef, hen);
            ++census.n_ecc_reduced;
        }
        log->info("Network: station '{}' ANTENNA: DELTA H/E/N "
                  "({:.4f}, {:.4f}, {:.4f}) m — marker -> ARP reduction {} "
                  "(network.station_marker_to_arp).",
                  cfg.name, hen(0), hen(1), hen(2),
                  marker_to_arp ? "APPLIED" : "NOT applied");
    }
}

// The station's observation model, armed for a producer station, and its row inputs.
static void buildStationModel(const NetworkSetupEnv& env, const NetworkSetupResult& setup, const SignalGates& gates,
                              const RinexParser& parser, NetStation& st) {   // st: written
    const GnssConfig& config_ = env.config;
    LogManager& log_manager_ = env.log_manager;
    ProductParser* const product_parser_ = &env.product_parser;
    const bool brdc_rts = setup.brdc_rts;

    st.model = std::make_unique<PppModel>(
        config_, *product_parser_, log_manager_, parser);
    // Label the canonical-signal rider with the station name, unconditionally.  The
    // latch's own "locked for GPS …" line goes to the ppp_model logger, which is
    // empty in every run, so the labelled rider (SPEC_event_harness §21.16)
    // is what shows a warm resume re-deciding a station's per-band channel.
    // The label is also the name matched against
    // processing.canonical_signal_priority_stations: with that list
    // set it selects the station's canonical-signal rule; with the list empty it
    // changes log text only.
    st.model->setCanonicalTraceLabel(st.name);
    // Wind-up census (estimation.trace_windup_census): read-only per-receiver
    // step/gap counters, armed on every station so the run-end readout is a
    // roster sum.  The carry horizon is passed so the census can bucket the
    // gap population against it: a gap in the (wind-up horizon, carry horizon] bucket
    // restarts an accumulated wind-up while the leveling carry survives (invariant #1);
    // network.cycle_slip.windup_restart_refloat is the response.
    if (config_.traceWindUpCensus())
        st.model->antenna().enableWindUpCensus(config_.phaseWindUpMaxGapS(),
                                               config_.networkPhaseLevelingMaxGapS());
    // Network coverage gate: restrict this station's model to the codes that
    // enough of the whole network tracks (empty allowlist ⇒ no-op, admit all).
    if (!gates.signal_allowlist.empty()) st.model->setSignalAllowlist(gates.signal_allowlist);
    // In brdc_rts the a-priori satellite clock is broadcast-grade, but the network
    // estimates the clock (Δδtˢ against that a-priori), so a producer station's
    // carrier phase is informative and must be kept.  The code-only
    // broadcast-phase gate is therefore suppressed on producer models only:
    // buildStation never builds the held-out closed-loop consumer (the roster loop
    // below skips it), so the consumer keeps the default gate.  sp3 mode passes
    // false (byte-identical).
    st.model->setBroadcastPhaseGateSuppressed(brdc_rts);
    // A producer station's a priori satellite clock is the native broadcast
    // a priori (null in every other mode, byte-identical).  buildStation never builds
    // the held-out consumer, which reconstructs brdc(iode) + C from the store.
    st.model->setBroadcastClockApriori(setup.brdc_apriori.get());
    // The station's row inputs.  The phase-bias float gate withholds the satellite phase
    // bias of signals below network coverage (an empty allowlist admits every phase
    // signal).  The frequency helper takes the station's own RINEX-header GLONASS FCN slots,
    // so the GLONASS iono coefficient and carrier wavelength in the Jacobian use the actual
    // channel, not the compiled-in default table (an empty map for GPS and Galileo; matters
    // only under enableGlonassNetwork()).
    st.rows = std::make_unique<StationRowInputs>(config_, *st.model, log_manager_,
                                                 parser.getGlonassFreqSlots(),
                                                 gates.phase_bias_allowlist);
}

// Whether a receiver antenna correction is applied at all (model_corrections.enable_receiver_pco, _pcv).
static bool receiverCorrectionOn(const GnssConfig& config_) {
    const auto& mc = config_.getModelCorrections();
    return mc.enable_receiver_pco || mc.enable_receiver_pcv;
}

// Receiver-antenna ATX match check (startup diagnostic and the optional station
// exclusion, network.exclude_unmodeled_antenna_stations).  A receiver antenna
// type that matches no loaded ANTEX entry gets zero receiver PCO/PCV
// (getAntennaCorrection returns only the satellite-side terms): a cm-level,
// elevation-dependent phase-centre error that is otherwise visible only at trace
// level (antenna.log is empty at default verbosity).  Checked once per station
// here; the per-observation trace still fires.  Only meaningful when a receiver
// correction would actually be applied.
// Returns false when the station is refused: it leaves the network or, as the clock-datum station, ends the setup.
static bool admitStationAntenna(const NetworkSetupEnv& env, const RinexParser& parser, const NetStation& st, bool is_pivot,
                                StationRosterCensus& census) {   // written
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const bool rx_corr_on = receiverCorrectionOn(config_);

    if (rx_corr_on && !st.model->antenna().hasReceiverAntennaMatch()) {
        std::string rx_ant = parser.getReceiverAntennaType();
        const auto last = rx_ant.find_last_not_of(" \t\r\n");
        rx_ant = (last == std::string::npos) ? std::string{} : rx_ant.substr(0, last + 1);
        log->warn("Network: station '{}' receiver antenna '{}' has NO ATX model match "
                  "(even after the radome→NONE fallback) — receiver PCO/PCV NOT applied "
                  "(zero antenna correction on the receiver side).",
                  st.name, rx_ant.empty() ? "<none in RINEX header>" : rx_ant);

        // Tier 2 (network.exclude_unmodeled_antenna_stations): the always-on
        // radome→NONE fallback has already run, so a still-unmatched antenna is an
        // unknown type with entirely unmodelled receiver PCO/PCV, a systematic error
        // in every observation this station feeds into the shared clocks and biases.
        // With the knob armed the station is dropped from the network (a policy
        // backstop, off by default).
        if (config_.networkExcludeUnmodeledAntennaStations()) {
            // The clock-datum pivot realizes the datum and cannot be dropped;
            // networkSetupStations turns this outcome into a hard build error.
            if (is_pivot) return false;
            census.excluded_unmodeled_antenna_stations.push_back(st.name);
            log->warn("Network: station '{}' EXCLUDED from the network — unknown "
                      "receiver antenna TYPE (no ATX model; unmodelled receiver "
                      "PCO/PCV would be a systematic in the shared clocks/biases) "
                      "(network.exclude_unmodeled_antenna_stations).", st.name);
            return false;
        }

        // Kept (not excluded) but unmatched: recorded for the loaded-station summary
        // warning below.
        census.unmatched_antenna_stations.push_back(st.name);
    } else if (rx_corr_on) {
        // Matched.  A match that came only through the always-on type-preserving
        // radome→NONE fallback (mm-level radome-agnostic calibration) is logged once
        // per station, so the substitution is visible outside the per-observation
        // trace.
        std::string detail;
        if (st.model->antenna().receiverAntennaViaRadomeFallback(&detail)) {
            log->warn("Network: station '{}' receiver antenna {}", st.name, detail);
            census.radome_fallback_stations.push_back(st.name);
        }
    }
    return true;
}

// The receiver ATX frequency source per active constellation, on the two lowest
// bands of its priority list (the dual pair: GPS 1 and 2, Galileo 1 and 5).  A
// station whose route is not "exact" on some band gets its own line; every
// station lands in the summary.  Measure-only.
static void censusAtxSources(const NetworkSetupEnv& env, const RinexParser& parser, const NetStation& st,
                             StationRosterCensus& census) {   // written
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    if (!receiverCorrectionOn(config_) || !networkMultiGnssActive(config_)) return;

    std::string rx_ant = parser.getReceiverAntennaType();
    const auto last = rx_ant.find_last_not_of(" \t\r\n");
    rx_ant = (last == std::string::npos) ? std::string{} : rx_ant.substr(0, last + 1);
    std::string per_sys;
    bool any_not_exact = false;
    for (const std::string& sys_name : config_.getActiveSystems()) {
        const auto pit = config_.getSignalPriorities().find(sys_name);
        if (pit == config_.getSignalPriorities().end()) continue;
        const System sys = systemFromName(sys_name);
        if (sys == System::Unknown) continue;
        std::set<char> bands;   // the band digits of the priority list's code and phase entries
        for (const std::string& s : pit->second) {
            const auto o = ObservableId::parse(sys, s);
            if (o && (o->type == ObsType::Code || o->type == ObsType::Phase))
                bands.insert(o->signal.digit);
        }
        std::string worst = "exact";
        std::string band_txt;
        int n_band = 0;
        for (const char b : bands) {
            if (n_band++ >= 2) break;
            std::string key;
            // The band's phase with attribute C, "L<b>C".
            const std::string sig = SignalId{sys, b, 'C'}.obsCode(ObsType::Phase);
            const std::string route = st.model->antenna().receiverAtxFrequencySource(sig, sys, &key);
            band_txt += fmt::format("{}band {} {}{}", band_txt.empty() ? "" : ", ", b,
                                    route, key.empty() ? std::string() : " (" + key + ")");
            if (route == "none") worst = "none";
            else if (route == "cross_system" && worst != "none") worst = "cross_system";
            else if (route == "same_system" && worst == "exact") worst = "same_system";
        }
        if (worst != "exact") any_not_exact = true;
        census.atx_src_by_sys[sys_name][worst].push_back(st.name);
        per_sys += fmt::format("{}{}: {}", per_sys.empty() ? "" : " | ", sys_name, band_txt);
    }
    if (any_not_exact)
        log->warn("Network (receiver ATX source): station '{}' antenna '{}' "
                  "does not resolve every band exactly: {}.  'cross_system' borrows "
                  "the nearest GPS band (model_corrections."
                  "enable_receiver_cross_system_atx_fallback); 'none' leaves the "
                  "receiver correction of that band at ZERO.",
                  st.name, rx_ant.empty() ? "<none in RINEX header>" : rx_ant, per_sys);
}

// The station's cycle-slip detectors: the wide-lane detector with its repair, and the ionosphere-free phase detector.
static void buildStationSlipDetectors(const NetworkSetupEnv& env, bool is_pivot, NetStation& st) {   // st: written
    const GnssConfig& config_ = env.config;
    LogManager& log_manager_ = env.log_manager;

    // Phase-leveling slip repair (T0, Increment 2): a persistent per-station MW
    // detector, with the MW + GF TurboEdit resolver under turbo_edit (see below),
    // for cycle-slip repair of the carried ambiguities.  On the legacy path it is
    // built for non-pivot stations only: the single pivot's ambiguities are all
    // gauge-pinned, and a repair there needs Increment 4 (design §6).  Under the
    // prioritized datum, and under the eq34 chain with network.cycle_slip.unpinned_station_detectors,
    // the former pivot carries arcs it does not anchor, so it is built for every station
    // (networkStationNeedsSlipDetectors); the PASS-A refloat still does nothing on a station's
    // anchored (uncarried) arcs.  network.cycle_slip.datum_station_detect extends this to the
    // legacy datum station, which needs the same MW detector running for its slips to be
    // detected at all (§9.7.10, where the response is a network re-reference, not a local
    // refloat).  Constructed only when the carry and a detector are both
    // on, so the off path is byte-identical.  setCorrections(&this station's
    // GnssCorrections) engages the BIA-corrected wide-lane path (integer dN) where
    // biases are available; arc state lives on the detector and is station-local
    // (parallel-safe).
    const bool build_slip_for_pl =
        (config_.networkStationNeedsSlipDetectors(is_pivot)
         || config_.networkCycleSlipDatumStationDetect())
        && config_.networkPhaseLeveling()
        && (config_.networkCycleSlipTurboEdit() || config_.networkCycleSlipMwDetect());

    if (build_slip_for_pl) {
        st.mw_slip = std::make_unique<MwSlipDetector>(config_, log_manager_);
        // Every station's detector shares one logger, whose records are keyed
        // only by <sat>_<sig1>_<sig2>; the label is what lets the MWDEC / MWSKIP
        // decision lines be read per station.  Log text only; nothing else reads
        // the label.  Design: §14.10 of docs/record/SPEC_event_harness.md.
        st.mw_slip->setStationLabel(st.name);
        st.mw_slip->setCorrections(&st.model->getCorrections());
        if (config_.networkCycleSlipLliModelledOnly()) st.mw_slip->applyStationLockLossScope();
        // The TurboEdit MW+GF integer repair resolver is built only for turbo_edit
        // (higher-rate 1 s data, where the geometry-free ionospheric drift over the
        // epoch gap is small enough to trust an integer).  mw_detect uses the same MW
        // detector as a pure detector followed by a refloat, so it needs no resolver;
        // the null st.turbo_edit is what steers the PASS-A branch to the refloat path.
        if (config_.networkCycleSlipTurboEdit()) {
            st.turbo_edit = std::make_unique<TurboEditResolver>(config_, log_manager_);
            st.turbo_edit->setCorrections(&st.model->getCorrections());
        }
    }

    // IF-phase triple-difference slip detection: a persistent per-station
    // between-satellite/between-epoch ionosphere-free phase OMC detector.  Built for the
    // stations networkStationNeedsSlipDetectors names: every station but the legacy pivot, and
    // the former pivot too under the prioritized datum or the eq34 chain with
    // unpinned_station_detectors (it then carries unpinned arcs).  Constructed whenever network.cycle_slip.if_phase_td
    // is on, independent of phase leveling, so it can run as a pure diagnostic in the
    // absolute solve; the refloat it drives is gated on the carry being active at the
    // call site.  Detector state is station-local (parallel-safe).
    if (config_.networkStationNeedsSlipDetectors(is_pivot)
        && config_.networkCycleSlipIfPhaseTd()) {
        st.if_slip = std::make_unique<IfPhaseSlipDetector>(config_, log_manager_);
        st.if_slip->setDeferFlagging(true);  // network pools per-pair MAD; the driver flags
        // network.cycle_slip.if_phase_td_pairs = all evaluates every distinct band
        // pair, each on its own gradient chain, instead of only the first two
        // signals of each satellite.  The default `first` leaves the detector as it
        // was, so the off path is byte-identical; `all` closes the equal-count trap
        // on the pairs no chain watched.  Design: §14.10 of docs/record/SPEC_event_harness.md.
        st.if_slip->setAllPairs(
            config_.networkCycleSlipIfPhaseTdPairs() == NetworkIfPhaseTdPairs::All);
        // Push the hardened reference-satellite gate
        // (docs/record/SPEC_slip_qc_hardening.md §2); it is pushed only here, so the staged
        // user/kinematic path keeps the legacy gate (spec R5).  With
        // network.cycle_slip.if_phase_td_ref_gate off, rg.enable is false and the
        // gate is disabled (byte-identical).
        {
            const auto& sq = config_.getNetworkConfig().slip_qc;
            IfPhaseSlipDetector::RefGateParams rg;
            rg.enable          = sq.ref_gate;
            rg.k               = sq.ref_k;
            rg.min_n           = sq.ref_min_n;
            rg.thin_widen      = sq.ref_thin_widen;
            rg.coherence       = sq.ref_coherence;
            rg.max_consecutive = sq.ref_max_consecutive;
            rg.ewma_alpha      = sq.ref_ewma_alpha;
            rg.shrink_kappa    = sq.ref_shrink_kappa;
            rg.floor_frac      = sq.ref_floor_frac;
            rg.warmup_abstain  = sq.ref_warmup_abstain;   // item 1 of §6.14.6
            rg.elev_norm       = sq.ref_elev_norm;        // item 2 of §6.14.6
            rg.elev_clamp_deg  = sq.ref_elev_clamp_deg;
            st.if_slip->setRefGate(rg);
            // Run the reference arm on the additional chains too (SPEC_event_harness
            // §22.6); the loader disarms it unless pairs = all and ref_gate are
            // both set, and the detector refuses the combination a second time,
            // so pushing the raw flag here cannot reopen the noise-driven false
            // detections that §14.10.3 there describes.
            st.if_slip->setRefArmAllChains(sq.ref_arm_all);
        }
    }
}

// Builds one station and appends it to setup.stations.
static StationOutcome buildStation(const NetworkSetupEnv& env, NetworkSetupResult& setup, const SignalGates& gates,
                                   const StationConfig& cfg, bool is_pivot, StationRosterCensus& census) {   // written
    const std::shared_ptr<spdlog::logger>& log = env.log;

    const RinexParser* parser = setup.sync->parserOf(cfg.name);
    if (!parser) {
        log->error("Network: station '{}' parser unavailable", cfg.name);
        return StationOutcome::Failed;
    }
    NetStation st;
    st.name     = cfg.name;
    st.ecef      = Eigen::Vector3d(cfg.position_ecef.data());
    reduceMarkerToArp(env, cfg, *parser, st, census);
    st.is_pivot  = is_pivot;
    st.params    = startStationParams(env.config, st.ecef);   // the set holds the core columns before the first epoch
    buildStationModel(env, setup, gates, *parser, st);
    if (!admitStationAntenna(env, *parser, st, is_pivot, census)) return StationOutcome::ExcludedUnmodeledAntenna;
    censusAtxSources(env, *parser, st, census);
    buildStationSlipDetectors(env, is_pivot, st);

    st.pstate.position        = st.ecef;
    st.pstate.clock_bias      = 0.0;
    st.pstate.troposphere_zwd = 0.0;
    setup.stations.push_back(std::move(st));
    return StationOutcome::Built;
}

// The receiver antennas of the roster: unmatched, matched without the radome, excluded, and the frequency sources.
static void logAntennaCensus(const NetworkSetupEnv& env, const std::vector<NetStation>& stations,
                             const StationRosterCensus& census) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;

    if (!census.unmatched_antenna_stations.empty()) {
        std::string names;
        for (size_t i = 0; i < census.unmatched_antenna_stations.size(); ++i) {
            if (i) names += ", ";
            names += census.unmatched_antenna_stations[i];
        }
        log->warn("Network: {} of {} loaded station(s) have NO receiver antenna ATX match "
                  "(receiver PCO/PCV zeroed there): {} — supply their ATX models, or set "
                  "network.exclude_unmodeled_antenna_stations to exclude them",
                  census.unmatched_antenna_stations.size(), stations.size(), names);
    }
    // Receiver ATX source summary per constellation: the route of each station's
    // worst band (exact < same_system < cross_system < none).
    for (const auto& [sys_name, by_route] : census.atx_src_by_sys) {
        std::string t;
        for (const char* route : { "exact", "same_system", "cross_system", "none" }) {
            const auto it = by_route.find(route);
            const std::size_t n = (it == by_route.end()) ? 0 : it->second.size();
            t += fmt::format("{}{} {}", t.empty() ? "" : "; ", route, n);
            if (n > 0 && std::string(route) != "exact")
                t += " [" + stationNameList(it->second) + "]";
        }
        log->info("Network (receiver ATX source, {}): per station, the route of "
                  "its worst band on the dual pair: {}.  (cross-system fallback {}.)",
                  sys_name, t,
                  config_.getModelCorrections().enable_receiver_cross_system_atx_fallback
                      ? "ARMED" : "off");
    }
    // Tier 1 (always-on radome→NONE): report the stations whose receiver PCO/PCV
    // came from the radome-agnostic NONE calibration (mm-level).  They are matched,
    // not dropped; one summary line keeps the substitution visible.
    if (!census.radome_fallback_stations.empty()) {
        log->info("Network: {} of {} loaded station(s) matched their receiver antenna via "
                  "the type-preserving radome→NONE fallback (radome uncalibrated; NONE "
                  "PCO/PCV applied, mm-level): {}",
                  census.radome_fallback_stations.size(), stations.size(),
                  stationNameList(census.radome_fallback_stations));
    }
    // Tier 2 (network.exclude_unmodeled_antenna_stations): the count of stations
    // dropped because their receiver antenna type is unknown to the ANTEX even after
    // the radome→NONE fallback, logged at setup as the knob's on-path telemetry
    // (invariant #4).  With the knob armed and nothing dropped, the zero is logged.
    if (!census.excluded_unmodeled_antenna_stations.empty()) {
        log->warn("Network: {} station(s) excluded (unmodeled receiver antenna): {}",
                  census.excluded_unmodeled_antenna_stations.size(),
                  stationNameList(census.excluded_unmodeled_antenna_stations));
    } else if (config_.networkExcludeUnmodeledAntennaStations()) {
        log->info("Network: 0 stations excluded (unmodeled receiver antenna) — every "
                  "loaded station's receiver antenna resolved (radome→NONE fallback "
                  "covered any uncalibrated radomes).");
    }
}

// The marker to antenna-reference-point reduction of the roster: into the setup's result, then the summary lines.
static void logMarkerToArpCensus(const NetworkSetupEnv& env, const StationRosterCensus& census,
                                 NetworkSetupResult& setup) {   // written
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const std::vector<NetStation>& stations = setup.stations;
    const bool marker_to_arp = config_.networkStationMarkerToArp();

    // --- Marker → ARP summary -----------------
    // Emitted in both knob states.  With the knob on it records the roster's frame;
    // with it off it measures the error the run carries, which is the number the
    // fix is judged against (standing invariant #4).
    setup.n_marker_arp_ecc       = census.n_ecc_stations;
    setup.n_marker_arp_reduced   = census.n_ecc_reduced;
    setup.n_marker_arp_over_1cm  = census.n_ecc_over_1cm;
    setup.n_marker_arp_no_record = static_cast<int>(census.no_ecc_record_stations.size());
    setup.marker_arp_max_h       = census.ecc_max_h;
    setup.marker_arp_max_h_station = census.ecc_max_h_station;
    if (marker_to_arp) {
        log->info("Network: marker -> ARP roster reduction ON — {} of {} loaded "
                  "station(s) carry an 'ANTENNA: DELTA H/E/N' eccentricity ({} above 0.01 m), "
                  "{} reduced to the antenna reference point; largest H {:+.4f} m at '{}'. "
                  "The roster is now in the SAME frame as the antenna model and as the "
                  "held-out consumer's truth.",
                  census.n_ecc_stations, stations.size(), census.n_ecc_over_1cm, census.n_ecc_reduced,
                  census.ecc_max_h, census.ecc_max_h_station.empty() ? "<none>" : census.ecc_max_h_station);
    } else if (census.n_ecc_over_1cm > 0) {
        log->warn("Network: marker -> ARP roster reduction OFF — {} of {} loaded "
                  "station(s) carry an eccentricity above 0.01 m (largest component {:.4f} m; "
                  "largest H {:+.4f} m at '{}') and are held at their MONUMENT coordinate while "
                  "their observations refer to the antenna. Each such station misfits every "
                  "range by about H*sin(elev); its zenith wet delay absorbs roughly a quarter "
                  "of H and the remainder reaches the satellite clocks regionally "
                  "(docs/record/refound/UPO_consumer_up_offset_2026-09-22.md). Set "
                  "network.station_marker_to_arp to reduce them.",
                  census.n_ecc_over_1cm, stations.size(), census.ecc_max_abs, census.ecc_max_h,
                  census.ecc_max_h_station.empty() ? "<none>" : census.ecc_max_h_station);
    } else {
        log->info("Network: marker -> ARP roster reduction OFF — no loaded station "
                  "carries an eccentricity above 0.01 m ({} with any nonzero record), so the "
                  "roster's monument and antenna-reference-point frames coincide to within a "
                  "centimetre.", census.n_ecc_stations);
    }
    if (!census.no_ecc_record_stations.empty())
        log->warn("Network: {} of {} loaded station(s) carry NO 'ANTENNA: DELTA "
                  "H/E/N' record and cannot be reduced in either knob state: {}",
                  census.no_ecc_record_stations.size(), stations.size(),
                  stationNameList(census.no_ecc_record_stations));
}

// The stations: each one's parameters, model, row inputs and slip detectors, then what the roster was found to be.
int networkSetupStations(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const ClosedLoopConfig& cl = env.config.getNetworkConfig().closed_loop;
    const BaselineConfig& roster = setup.roster;
    const bool closed_loop_on = setup.closed_loop_on;
    const std::vector<NetStation>& stations = setup.stations;
    const SignalGates gates = networkSetupSignalCoverage(env, setup);
    StationRosterCensus census;

    // --- Phase 4: the stations (clock-datum station at index 0) -------------
    // Each station gets a parameter set (coordinates at the configured ECEF, or at its ARP reduction under
    // network.station_marker_to_arp: held there, or under network.station_position_prior estimated as offsets
    // about it), a PppModel bound to its RinexParser, its row inputs and its slip detectors.  The pivot is
    // built first so PASS A can seed its phase-signal set before the others.
    switch (buildStation(env, setup, gates, roster.reference, /*is_pivot=*/true, census)) {
        case StationOutcome::Built:
            break;
        case StationOutcome::ExcludedUnmodeledAntenna:
            log->error("Network: clock-datum station '{}' has an unknown receiver antenna "
                       "TYPE with no ATX model (even after the radome→NONE fallback) and "
                       "network.exclude_unmodeled_antenna_stations is set — the datum "
                       "station cannot be dropped. Supply its ATX model or choose a "
                       "different network.clock_datum_station. Aborting.",
                       roster.reference.name);
            return 1;
        case StationOutcome::Failed:
            log->error("Network: clock datum station '{}' failed to load; the network "
                       "cannot be built without its datum. Aborting.",
                       roster.reference.name);
            return 1;
    }
    for (const auto& rv : roster.rovers) {
        if (closed_loop_on && rv.name == cl.station.name) continue;  // held-out consumer
        switch (buildStation(env, setup, gates, rv, /*is_pivot=*/false, census)) {
            case StationOutcome::Built:
                break;
            case StationOutcome::ExcludedUnmodeledAntenna:
                // Already warned + counted inside buildStation; the network proceeds
                // with the remaining stations.
                continue;
            case StationOutcome::Failed:
                log->warn("Network: station '{}' failed to load; skipping it (the "
                          "network proceeds with the remaining stations).", rv.name);
                continue;
        }
    }
    log->info("Network: {} station estimators constructed (pivot '{}')",
              stations.size(), stations.front().name);
    logOceanTideSources(log, "Network: ", oceanTideStations(stations));
    logAntennaCensus(env, stations, census);
    logMarkerToArpCensus(env, census, setup);
    return 0;
}

// The phase families as armed: who tracks the identity, the member or (refused) both.
int networkSetupPhaseFamiliesAsArmed(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    MultiRinexSync& sync = *setup.sync;
    std::vector<NetStation>& stations = setup.stations;   // written

    // --- The phase families as armed (network.phase_families) ---------------
    // From the table and the parse alone: per row, the receivers that track the identity, those that track the member
    // (read in under the identity's name) and those whose files declare both (refused below); each receiver's tracking
    // is kept on its station for the stations trace, so the true tracking signal is not lost.
    {
        const PhaseFamilyTable families = signalRosterPhaseFamilies(config_);
        if (!families.empty()) {
            std::map<std::size_t, std::array<std::vector<std::string>, 3>> by_row;   // row -> identity, member, both
            std::array<std::vector<std::string>, 2> renamed_by_version;   // RINEX 2, RINEX 3: stations with a code renamed
            for (auto& st : stations) {
                const RinexParser* rp = sync.parserOf(st.name);
                if (rp == nullptr) continue;
                if (!rp->appliedObsCodeRenames().empty())
                    renamed_by_version[rp->getHeader().version < 3.0 ? 0 : 1].push_back(st.name);
                std::map<char, std::string> per_sys;
                for (std::size_t k = 0; k < families.size(); ++k) {
                    const PhaseFamilyRow& r = families[k];
                    const std::string mem = r.member.obsCode(ObsType::Phase);
                    const std::string ide = r.identity.obsCode(ObsType::Phase);
                    bool renamed = false;
                    if (const auto a = rp->appliedObsCodeRenames().find(r.member.sys);
                        a != rp->appliedObsCodeRenames().end())
                        for (const auto& [from, to] : a->second) renamed = renamed || (from == mem && to == ide);
                    // The names the engine reads the file under (a RINEX 2 file's codes translated and renamed).
                    const std::vector<std::string> codes = rp->engineObsCodes(r.member.sys);
                    const bool has_ide = std::find(codes.begin(), codes.end(), ide) != codes.end();
                    const bool has_mem = std::find(codes.begin(), codes.end(), mem) != codes.end();
                    std::string token;
                    if (renamed) {
                        token = mem + ">" + ide;
                        // The codes-shared form: the member's code renamed as well.
                        const std::string cmem = r.member.obsCode(ObsType::Code), cide = r.identity.obsCode(ObsType::Code);
                        if (const auto a = rp->appliedObsCodeRenames().find(r.member.sys);
                            a != rp->appliedObsCodeRenames().end())
                            for (const auto& [from, to] : a->second)
                                if (from == cmem && to == cide) token += " " + cmem + ">" + cide;
                        by_row[k][1].push_back(st.name);
                    }
                    else if (has_ide && has_mem)   { token = ide + "+" + mem; by_row[k][2].push_back(st.name); }
                    else if (has_ide)              { token = ide;             by_row[k][0].push_back(st.name); }
                    if (token.empty()) continue;
                    std::string& s = per_sys[rinexLetter(r.member.sys)];
                    s += (s.empty() ? "" : " ") + token;
                }
                for (const auto& [letter, s] : per_sys)
                    st.phase_tracking += (st.phase_tracking.empty() ? "" : ";") + std::string(1, letter) + ":" + s;
            }
            log->warn("Network (phase-family intake): {} station(s) had a code renamed: {} from RINEX 2 files [{}], {} from "
                      "RINEX 3 files [{}].", renamed_by_version[0].size() + renamed_by_version[1].size(),
                      renamed_by_version[0].size(), stationNameList(renamed_by_version[0]), renamed_by_version[1].size(),
                      stationNameList(renamed_by_version[1]));
            for (std::size_t k = 0; k < families.size(); ++k) {
                const auto& g = by_row[k];
                log->warn("Network (phase families as armed): {} {} with member {}: {} receiver(s) track {} [{}]; {} track "
                          "{}, read as {} [{}]; {} declare both [{}].",
                          constellationKey(families[k].member.sys), families[k].identity.obsCode(ObsType::Phase),
                          families[k].member.obsCode(ObsType::Phase), g[0].size(),
                          families[k].identity.obsCode(ObsType::Phase), stationNameList(g[0]), g[1].size(),
                          families[k].member.obsCode(ObsType::Phase), families[k].identity.obsCode(ObsType::Phase),
                          stationNameList(g[1]), g[2].size(), stationNameList(g[2]));
            }
            // A file that declares both a member and its identity keeps both at the intake, so that receiver's member
            // arcs would keep their own name beside the identity's and its member records would be overwritten at the
            // emission: such a receiver is refused.
            std::string both;
            for (std::size_t k = 0; k < families.size(); ++k)
                for (const std::string& n : by_row[k][2])
                    both += (both.empty() ? "" : ", ") + n + " (" + families[k].identity.obsCode(ObsType::Phase) + " and "
                          + families[k].member.obsCode(ObsType::Phase) + ")";
            if (!both.empty())
                throw std::runtime_error("network.phase_families: the file of " + both + " declares both a member and "
                                         "its identity; the table reads one tracking per receiver and band (remove one "
                                         "of the two from the file, or the table).");
        }
    }
    return 0;
}

// The station roster's table for the viewers (network.trace_stations).
int networkSetupStationRosterTrace(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const std::filesystem::path& log_dir_ = env.log_dir;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    const ClosedLoopConfig& cl = env.config.getNetworkConfig().closed_loop;
    const bool closed_loop_on = setup.closed_loop_on;
    const std::vector<NetStation>& stations = setup.stations;

    // --- Station roster (viz) -----------------------------------------------
    // A tiny static CSV of the stations that actually loaded (id, role, ECEF) so
    // the pyviz worldmap reflects the real run, not just the config.  The
    // held-out closed-loop consumer (if any) is listed with role "held_out".
    if (nc.trace_stations)
        NetworkRunTraces::writeStationRoster(log_dir_, stations,
                                             closed_loop_on ? &cl.station : nullptr, log);
    return 0;
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

// Run-end section: the marker to ARP roster reduction.
static int networkMarkerArpRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // Marker to antenna-reference-point roster frame, reported in both knob
    // states (invariant #4).  With the knob off this line gives the size of the modelling
    // error the run carried, the number the fix is judged against; armed, it states that
    // the roster is held at the antenna reference points rather than the published
    // monument coordinates, which a reader of the products has to know.
    if (!(ctx.counters.n_marker_arp_ecc > 0 || ctx.counters.n_marker_arp_no_record > 0)) return 0;
    if (config_.networkStationMarkerToArp())
        log->info("Network: marker -> ARP roster reduction ON — {} station(s) "
                  "carried an eccentricity ({} above 0.01 m) and {} were reduced to their "
                  "antenna reference point; largest H {:+.4f} m at '{}'; {} station(s) had "
                  "no header record and were left at their configured coordinate.",
                  ctx.counters.n_marker_arp_ecc, ctx.counters.n_marker_arp_over_1cm,
                  ctx.counters.n_marker_arp_reduced, ctx.counters.marker_arp_max_h,
                  ctx.counters.marker_arp_max_h_station.empty()
                      ? "<none>" : ctx.counters.marker_arp_max_h_station,
                  ctx.counters.n_marker_arp_no_record);
    else
        log->info("Network: marker -> ARP roster reduction OFF — {} station(s) "
                  "carried an eccentricity ({} above 0.01 m; largest H {:+.4f} m at '{}') "
                  "and were held at their MONUMENT coordinate for the whole run, while "
                  "their observations refer to the antenna; {} station(s) had no header "
                  "record. This count is the size of the class on this run "
                  "(network.station_marker_to_arp).",
                  ctx.counters.n_marker_arp_ecc, ctx.counters.n_marker_arp_over_1cm,
                  ctx.counters.marker_arp_max_h,
                  ctx.counters.marker_arp_max_h_station.empty()
                      ? "<none>" : ctx.counters.marker_arp_max_h_station,
                  ctx.counters.n_marker_arp_no_record);
    return 0;
}

// Run-end section: the sources of the stations' ocean tide loading, as at the run start.
static int networkOceanTideRunEnd(const NetworkRunEndView& v) {
    logOceanTideSources(v.log, "Network: ", oceanTideStations(v.setup.stations));
    return 0;
}

// Run-end report of the set-up: its sections in print order (declared in
// network/driver/SetupResult.hpp).
int networkStationSetupRunEnd(const NetworkRunEndView& v) {
    return networkRunEndSections(v, {
        networkMarkerArpRunEnd,
        networkOceanTideRunEnd
    });
}

// ---- End of the run-end reports ----

// Setup builder; documented at its declaration in network/driver/SetupResult.hpp.
void networkMarkerArpCensusCopy(NetworkRunContext& ctx, const GnssConfig& config_, const NetworkSetupResult& setup) {
    // ---- End of the bindings ----
    // The marker → ARP roster census is measured in networkSetup_, which runs
    // before this context exists.  It is copied into the counters because the
    // run-end readout and the run manifest read ctx.counters, and both report it
    // in either knob state.
    ctx.counters.marker_arp_armed         = config_.networkStationMarkerToArp();
    ctx.counters.n_marker_arp_ecc         = setup.n_marker_arp_ecc;
    ctx.counters.n_marker_arp_reduced     = setup.n_marker_arp_reduced;
    ctx.counters.n_marker_arp_over_1cm    = setup.n_marker_arp_over_1cm;
    ctx.counters.n_marker_arp_no_record   = setup.n_marker_arp_no_record;
    ctx.counters.marker_arp_max_h         = setup.marker_arp_max_h;
    ctx.counters.marker_arp_max_h_station = setup.marker_arp_max_h_station;
}

}  // namespace GnssProcessor
