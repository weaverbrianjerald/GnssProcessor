/**
 * @file StationMemory.cpp
 * @brief The station memory section of the snapshot: its fingerprint, its writer and its restore
 *        (network.state_snapshot_station_memory_capture, network.resume_station_memory_restore).  The format is
 *        described in the header.
 */

#include "network/state/StationMemory.hpp"
#include "network/driver/Epoch.hpp"
#include "network/diag/RunTraces.hpp"
#include "common/GnssIdentity.hpp"   // rinexLetter, systemFromLetter
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/StationWayBackConfig.hpp"
#include "corrections/GnssCorrections.hpp"
#include "model/PppModel.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"   // moveStationHeldCoordinate
#include "network/qc/GrossLos.hpp"
#include "network/qc/StationVerdict.hpp"   // stationVerdictPlantedBackOf
#include "network/slip/GfArcJump.hpp"
#include "network/state/Entities.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/OpenEdgeMemory.hpp"  // the edges open at the end of an epoch
#include "network/state/ProductMemory.hpp"  // the accuracy's scale, the marks still owed
#include "network/state/ScreenMemory.hpp"   // the coordinate screen's scale, the window after an earthquake
#include "network/state/VerdictWindowMemory.hpp"   // the station verdict's windows
#include "network/state/WideLaneMemory.hpp"   // the wide-lane slip test's lines
#include "network/slip/RawObservables.hpp"
#include "network/state/RunContext.hpp"
#include "math/TimeUtils.hpp"
#include "products/NetworkStateSnapshot.hpp"   // NetworkStateSnapshotIO::fnv1a64
#include "rinex/MultiRinexSync.hpp"             // SyncedEpoch
#include "slip/IfPhaseSlipDetector.hpp"        // its chains' states
#include <fmt/format.h>
#include <spdlog/spdlog.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <deque>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace GnssProcessor {

using namespace memory_lines;

namespace {

/// The section's format version, the second field of its header line.
constexpr const char* kStationMemoryVersion = "v5";
/// The version before it, without the lines GH, IE, IC and BI.  It is still read: the slip tests then begin those parts of their
/// memory anew at the resume and no constellation is parked, as with that version.
constexpr const char* kStationMemoryVersionBefore = "v4";

/// clocks (NetworkKnobs::cta_step_move): a build without those lines would pin a moved reference clock at 0, so it must refuse it.
constexpr const char* kStationMemoryVersionClocks = "v6";

/// The ionosphere-free slip detector's memory at one station, as its lines are read.
struct IfDetectorMemory {
    bool                        detector{false};   ///< Its own line (IE) is there; without it the chains' counters mean nothing.
    IfPhaseSlipDetector::Memory m;
};

/// The settings that the slip tests' lines (GH, IE, IC) depend on: a state written under others keeps its other lines, and these begin anew.
/// They stand on a line of their own (IM), the run's epoch interval behind them, and not in the section's fingerprint, which
/// refuses the whole resume.
std::string slipMemorySettings(const GnssConfig& config) {
    const auto& sq = config.getNetworkConfig().slip_qc;
    return fmt::format("{},{},{},{}", sq.gf_arc_jump_hybrid_m, config.networkCycleSlipIfPhaseTdPairs() == NetworkIfPhaseTdPairs::All ? 1 : 0,
                       sq.ref_elev_norm ? 1 : 0, sq.ref_elev_norm ? sq.ref_elev_clamp_deg : 0.0);
}

/// The detector's own line.
std::string detectorLine(const std::string& station, const IfPhaseSlipDetector::Memory& m) {
    const IfPhaseSlipDetector::WetDelay w = m.wet_delay.value_or(IfPhaseSlipDetector::WetDelay{});
    return fmt::format("IE,{},{},{},{},{},{},{},{},{}\n", station, m.epoch_counter, m.epoch_stamp_s, m.shortest_step_s, m.wet_delay ? 1 : 0, w.zenith_m,
                       w.var_m2, w.at_s, w.q_m2_s);
}

/// The memory of such a line without its chains, or false.
bool parseDetector(const std::vector<std::string>& f, IfPhaseSlipDetector::Memory& m) {
    FieldReader r(f, 2);
    m.epoch_counter   = r.whole();
    m.epoch_stamp_s   = r.number();
    m.shortest_step_s = r.number();
    const bool wet    = r.flag();
    IfPhaseSlipDetector::WetDelay w;
    w.zenith_m = r.number();
    w.var_m2   = r.number();
    w.at_s     = r.number();
    w.q_m2_s   = r.number();
    if (wet) m.wet_delay = w;
    return r.atEnd() && !f[1].empty() && m.epoch_counter >= 0;
}

/// One gradient chain's line.
std::string chainLine(const std::string& station, const std::string& key, const IfPhaseSlipDetector::ConstellationState& c) {
    std::ostringstream os;
    os << fmt::format("IC,{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}", station, key, c.prev_s, c.has_prev_position ? 1 : 0, c.prev_position.x(),
                      c.prev_position.y(), c.prev_position.z(), c.ref_satellite, c.ref_elevation, c.ref_scale_ewma, c.ref_scale_count, c.ref_fire_sat,
                      c.ref_last_fire_epoch, c.ref_consec_fires, c.ref_force_reselect ? 1 : 0, c.ref_exclude);
    std::size_t n = 0;
    for (const auto& [sat, g] : c.prev_grad) n += std::isfinite(g) ? 1 : 0;
    os << ',' << n;
    for (const auto& [sat, g] : c.prev_grad)
        if (std::isfinite(g)) os << fmt::format(",{},{}", sat, g);
    os << ',' << c.reseeded.size();
    for (const std::string& sat : c.reseeded) os << ',' << sat;
    os << ',' << c.prev_mf_w.size();   // the wet mapping functions of that epoch (network.cycle_slip.if_phase_td_wet_delay)
    for (const auto& [sat, mf] : c.prev_mf_w) os << fmt::format(",{},{}", sat, std::isfinite(mf) ? mf : 0.0);
    os << '\n';
    return os.str();
}

/// The chain of such a line, or false.
bool parseChain(const std::vector<std::string>& f, IfPhaseSlipDetector::ConstellationState& c) {
    FieldReader r(f, 3);
    c.prev_s = r.number();
    c.has_prev_position = r.flag();
    for (int k = 0; k < 3; ++k) c.prev_position(k) = r.number();
    c.ref_satellite = r.text();
    c.ref_elevation = r.number();
    c.ref_scale_ewma = r.number();
    c.ref_scale_count = static_cast<long>(r.whole());
    c.ref_fire_sat = r.text();
    c.ref_last_fire_epoch = r.whole();
    c.ref_consec_fires = static_cast<int>(r.whole());
    c.ref_force_reselect = r.flag();
    c.ref_exclude = r.text();
    for (std::size_t n = r.length(2); n > 0 && r.ok; --n) {
        const std::string sat = r.text();
        c.prev_grad[sat] = r.number();
    }
    for (std::size_t n = r.length(1); n > 0 && r.ok; --n) c.reseeded.insert(r.text());
    for (std::size_t n = r.length(2); n > 0 && r.ok; --n) {
        const std::string sat = r.text();
        c.prev_mf_w[sat] = r.number();
    }
    return r.atEnd() && f.size() > 3 && !f[1].empty() && !f[2].empty();
}

/// The way back's eight fields at the end of a verdict line @p f, behind their mark "WB" (network.station_verdict_retry).
bool parseWayBack(const std::vector<std::string>& f, net::StationWayBack& w) {
    const std::size_t at = f.size() - 8;
    long long failed = 0, trying = 0, by_operator = 0;
    if (!parseExact(f[at], w.final_s) || !parseExact(f[at + 1], w.next_retry_s) || !parseInt(f[at + 2], failed)
        || failed < 0 || !parseInt(f[at + 3], trying))
        return false;
    for (std::size_t k = 0; k < 3; ++k)
        if (!parseExact(f[at + 4 + k], w.out_history_s[k])) return false;
    if (!parseInt(f[at + 7], by_operator) || by_operator < 0 || by_operator > 3) return false;
    w.operator_coord = (by_operator & 1) != 0;
    w.operator_check = (by_operator & 2) != 0;
    w.failed = static_cast<int>(failed);
    w.trying = trying != 0;
    return true;
}

/// The section fingerprint as the header writes it: 16 lower-case hexadecimal digits.
std::string fingerprintText(std::uint64_t fp) { return fmt::format("{:016x}", fp); }

}  // namespace

std::vector<std::string> networkStationMemoryFingerprintTokens(const GnssConfig& config) {
    std::vector<std::string> t;
    // The wind-up model and its posture: an accumulated angle exists only with both on.
    t.push_back(fmt::format("windup={},{}", config.getModelCorrections().enable_phase_windup,
                            config.accumulatePhaseWindUp()));
    // The continuity horizon decides which saved entries continue and which restart.
    t.push_back(fmt::format("windup_gap={}", config.phaseWindUpMaxGapS()));
    // The frame the angle is built in: the Sun-referenced frame and the noon-turn attitude.
    t.push_back(fmt::format("windup_frame={},{}", config.enableSunFrameCorrection(),
                            config.enableNoonTurnAttitude())
                + (config.enableEclipseAttitude() ? ",eclipse" : ""));   // only when on: the item is unchanged off
    // The gap bridge, which may continue an entry across a gap past the horizon.
    t.push_back(fmt::format("windup_bridge={},{},{},{}", config.phaseWindUpGapBridge(),
                            config.phaseWindUpBridgeMaxGapS(), config.phaseWindUpBridgeStepS(),
                            config.getEclipseShadowScale()));
    // The GF arc-jump trigger: its arcs' references, windows and flag runs mean what these settings make them.
    const auto& sq = config.getNetworkConfig().slip_qc;
    t.push_back(fmt::format("gf_arc_jump={},{},{},{},{}", sq.gf_arc_jump, sq.gf_arc_jump_m, sq.gf_arc_jump_k,
                            sq.gf_arc_jump_window, sq.gf_arc_jump_min_count));
    // The raw slip history: whether the per-signal records are kept.
    t.push_back(fmt::format("raw_hist={}", sq.gap_reentry_per_signal));
    // The gross line-of-sight screen: its streaks and declarations mean what its bars and bounds make them.
    const auto& gnc = config.getNetworkConfig();
    t.push_back(fmt::format("gross_los={},{},{}", gnc.gross_los_screen, gnc.gross_los_cold_bound_m,
                            gnc.gross_los_station_tier));
    // The station verdict: its states mean what its rule makes them, and its clocks (the SV line's times) are in
    // continuous GPS seconds, so a memory written with times of week is not read.  Only when on: the token list is
    // unchanged off.
    if (gnc.station_verdict) {
        t.push_back("station_verdict=1");
        t.push_back("station_verdict_clock=gps_s");
    }
    // The return: a station's held coordinate may be one the run adopted (SA lines), which a run without the return
    // would not put back; and the verdict lines carry the return's fields.  Only when on.
    if (gnc.station_verdict_return) t.push_back("station_verdict_return=1");
    // Rule K: a station named again after a return at its held coordinate stays out, so the verdict lines carry the
    // last return's kind.  Only when on.
    if (gnc.station_verdict_fraction) t.push_back("station_verdict_fraction=1");
    // The pull: the same field, the same rule of a station named again.  Only when on.
    if (gnc.station_verdict_pull) t.push_back("station_verdict_pull=1");
    // Rule V: the same field, the same rule of a station named again.  Only when on.
    if (gnc.station_verdict_variance) t.push_back("station_verdict_variance=1");
    // The question the return's proof answers: its lines (SQ) mean nothing to a run without it.  Only when on.
    if (gnc.station_verdict_question != "off") t.push_back("station_verdict_question=1");
    // The way back: a final station waits for a retry, so the verdict lines carry its waits and its last out edges.
    // The wait's length is not a token: a saved retry time holds under another wait.  Only when on.
    if (gnc.station_way_back && gnc.station_way_back->armed()) t.push_back("station_verdict_retry=1");
    // The tries without end: a station whose three retries failed waits for the next instead of being given up, so its
    // saved wait means something else.  The wait's length is not a token, as for the retry's.  Only when on.
    if (gnc.station_way_back && gnc.station_way_back->armed() && gnc.station_way_back->every_s > 0.0)
        t.push_back("station_verdict_retry_every=1");
    return t;
}

std::uint64_t networkStationMemoryFingerprint(const GnssConfig& config) {
    std::string text;
    for (const std::string& token : networkStationMemoryFingerprintTokens(config)) {
        text += token;
        text += '\x1f';
    }
    return NetworkStateSnapshotIO::fnv1a64(text);
}

std::string stationMemoryFingerprintText(const std::vector<std::string>& tokens) {
    std::string text;
    for (const std::string& token : tokens) {
        text += token;
        text += '\x1f';
    }
    return fingerprintText(NetworkStateSnapshotIO::fnv1a64(text));
}

std::string stationMemoryTokenDifference(const std::string& saved, const std::vector<std::string>& tokens) {
    // One token of this run's that the writer did not have.
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        std::vector<std::string> t = tokens;
        t.erase(t.begin() + static_cast<std::ptrdiff_t>(i));
        if (stationMemoryFingerprintText(t) == saved)
            return fmt::format("this run has '{}' and the writer did not", tokens[i]);
    }
    // One on/off token the writer had and this run does not, at any place.
    for (const char* extra : {"station_verdict=1", "station_verdict_return=1", "station_verdict_fraction=1",
                              "station_verdict_pull=1", "station_verdict_variance=1",
                              "station_verdict_question=1", "station_verdict_retry_every=1"}) {
        if (std::find(tokens.begin(), tokens.end(), extra) != tokens.end()) continue;
        for (std::size_t i = 0; i <= tokens.size(); ++i) {
            std::vector<std::string> t = tokens;
            t.insert(t.begin() + static_cast<std::ptrdiff_t>(i), extra);
            if (stationMemoryFingerprintText(t) == saved)
                return fmt::format("the writer had '{}' and this run does not", extra);
        }
    }
    // The wind-up frame's eclipse mark, turned.
    const std::string kEclipse = ",eclipse";
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (tokens[i].rfind("windup_frame=", 0) != 0) continue;
        std::vector<std::string> t = tokens;
        const bool has = t[i].size() >= kEclipse.size()
                         && t[i].compare(t[i].size() - kEclipse.size(), kEclipse.size(), kEclipse) == 0;
        t[i] = has ? t[i].substr(0, t[i].size() - kEclipse.size()) : t[i] + kEclipse;
        if (stationMemoryFingerprintText(t) == saved)
            return fmt::format("the writer had '{}' where this run has '{}'", t[i], tokens[i]);
    }
    return {};
}

double networkRunEpochStepS(const NetworkRun& run) {
    if (run.nc.streaming.enable) return run.nc.streaming.epoch_interval_s;
    return run.setup.sync ? networkEpochStepS(run.setup.sync->getSyncedEpochs(), run.ctx.knobs.epoch_decimation_n) : 0.0;
}

double networkEpochStepS(const std::vector<SyncedEpoch>& epochs, std::size_t every_n) {
    std::vector<double> steps;
    for (std::size_t k = 1; k < epochs.size(); ++k)
        steps.push_back(TimeUtils::continuousGpsSeconds(epochs[k].time) - TimeUtils::continuousGpsSeconds(epochs[k - 1].time));
    if (steps.empty()) return 0.0;
    const auto middle = steps.begin() + static_cast<std::ptrdiff_t>(steps.size() / 2);
    std::nth_element(steps.begin(), middle, steps.end());
    return *middle * static_cast<double>(std::max<std::size_t>(every_n, 1));
}

bool networkSlipMemoryFits(const std::string& saved, const std::string& settings, double step_s) {
    const std::size_t last = saved.rfind(',');
    double saved_step = 0.0;
    if (last == std::string::npos || saved.substr(0, last) != settings || !parseExact(saved.substr(last + 1), saved_step)) return false;
    return !(saved_step > 0.0) || !(step_s > 0.0) || std::abs(saved_step - step_s) < 1.0e-3;
}

std::string networkStationMemoryWrite(const NetworkRun& run, long long& n_records) {
    const GnssConfig& config = run.config;
    const std::vector<NetStation>& stations = run.setup.stations;
    const SlipQcChannel& qc = run.engines.slip_qc;
    // ---- End of the bindings ----
    n_records = 0;
    std::ostringstream os;
    os << "STMEM," << kStationMemoryVersion << ',' << fingerprintText(networkStationMemoryFingerprint(config))
       << '\n';
    for (const NetStation& st : stations) {
        if (!st.model) continue;
        for (const GnssCorrections::WindUpRecord& r : st.model->windUpRecords()) {
            os << fmt::format("WU,{},{},{},{},{}\n", st.name, r.sat, r.angle_rad, r.epoch_s, r.start_epoch_s);
            ++n_records;
        }
    }
    // The slip channel's processed-epoch counter, so the arcs' epoch stamps below keep their meaning in the resumed
    // run (its counter continues instead of restarting at 0).
    os << fmt::format("SQE,{}\n", qc.epoch_idx);
    os << fmt::format("IM,{},{:.3f}\n", slipMemorySettings(config), networkRunEpochStepS(run));
    // The GF arc-jump trigger's arcs (network.cycle_slip.gf_arc_jump), by station and satellite: the last sample, the
    // reference step, the flag run and the clean residuals of the robust scale.
    if (qc.params.gf_jump.armed) {
        for (std::size_t i = 0; i < qc.hist.size() && i < stations.size(); ++i) {
            for (const auto& [sat, a] : qc.hist[i].gf_arcs) {
                os << fmt::format("GA,{},{},{},{},{},{},{},{},{},{},{},{}", stations[i].name, sat, a.last_epoch,
                                  a.last_t_s, a.sig1, a.sig2, a.gf_m, a.has_ref ? 1 : 0, a.ref_step_m, a.ref_span_s,
                                  a.flag_run, a.clean_r.size());
                for (const double r : a.clean_r) os << fmt::format(",{}", r);
                os << '\n';
                // The rest of the arc's memory: its last step and wide-lane value, and the histories its own scales are
                // formed from.
                os << fmt::format("GH,{},{},{},{},{},{}", stations[i].name, sat, a.has_prev_step ? 1 : 0, a.prev_step_m, a.hyb_last_mw_m,
                                  a.hyb_last_mw_epoch);
                for (const std::deque<double>* v : {&a.steps, &a.mw, &a.mw_joint, &a.hyb_gf, &a.hyb_mw, &a.hyb_if}) putList(os, *v);
                os << '\n';
                n_records += 2;
            }
        }
    }
    // The ionosphere-free slip detector of every station: its call counter (IE) and its gradient chains (IC).  Its double
    // differences run from the epoch before, so without them no satellite has one in a resumed run's first epoch.
    for (const NetStation& st : stations) {
        if (!st.if_slip) continue;
        // Its own noise scale of each signal pair (IP), from which the test's bar comes.  Begun anew, the bar leans on the network's scale
        // for the first ten minutes, which is too low for a noisy station.
        for (const auto& [pair, s] : st.if_pair_scale) {
            os << fmt::format("IP,{},{},{},{}\n", st.name, pair, s.count, s.ewma_scale);
            ++n_records;
        }
        const IfPhaseSlipDetector::Memory m = st.if_slip->memory();
        os << detectorLine(st.name, m);
        ++n_records;
        for (const auto& [key, c] : m.chains) {
            os << chainLine(st.name, key, c);
            ++n_records;
        }
    }
    // The wide-lane slip test of every station that has one (MS, ML, MA, MD, MB): its arcs' means and scales, without which it judges the
    // second sample of every arc by scales it does not have yet.
    if (std::any_of(stations.begin(), stations.end(), [](const NetStation& st) { return st.mw_slip != nullptr; }))
        os << fmt::format("MS,{},{:.3f}\n", wideLaneMemorySettings(config), networkRunEpochStepS(run));
    for (const NetStation& st : stations)
        if (st.mw_slip) n_records += wideLaneMemoryWrite(os, st.name, st.mw_slip->memory());
    // The sizes of each satellite's last steps, from which the release of a held clock takes its bar (CS; network.clock_anchor_step_release).
    // Where the steps move the held clocks, they stand with the clocks (network/state/ClockStepMemory.hpp).
    if (!run.ctx.knobs.cta_step_move) net::forEach(run.ctx.entities.sats, &net::SatelliteState::clock_step_sizes, [&](const SatId& id, const std::vector<double>& sizes) {
        os << "CS," << net::satKey(id);
        putList(os, {sizes.begin(), sizes.end()});
        os << '\n';
        ++n_records;
    });
    // The raw slip history of every station: its previous raw row per satellite (with the epoch it came from), the
    // per-signal continuity records, and the station's step scales and LLI credibility.  Without them a satellite
    // returning from a gap that spans the seam re-enters unmeasured and is refloated.
    for (std::size_t i = 0; i < qc.hist.size() && i < stations.size(); ++i) {
        const RawSlipHistory& h = qc.hist[i];
        const std::string& sta = stations[i].name;
        os << fmt::format("RH,{},{},{},{},{},{},{},{}\n", sta, h.lli_frac_ewma, h.lli_frac_count, h.lli_credible ? 1 : 0,
                          h.mw_step_scale, h.mw_step_count, h.gf_step_scale, h.gf_step_count);
        ++n_records;
        for (const auto& [sat, p] : h.prev) {
            const RawSlipObs& o = p.obs;
            os << fmt::format("RP,{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}", sta, sat, p.epoch_idx, o.sig1,
                              o.sig2, o.elev_deg, o.dual ? 1 : 0, o.mw_m, o.gf_m, o.gf_code_m, o.gf_denom, o.lam1_m,
                              o.l1_c1_m, o.lambda_wl_m, o.lli1, o.lli2, o.code1, o.code2, o.sigs.size());
            for (const RawSigObs& s : o.sigs) os << fmt::format(",{},{},{},{}", s.sig, s.phase_m, s.code_m, s.lli);
            os << '\n';
            ++n_records;
        }
        for (const auto& [sat, sigs] : h.sig_prev) {
            for (const auto& [sig, r] : sigs) {
                os << fmt::format("RS,{},{},{},{},{},{},{},{},{}", sta, sat, sig, r.last_epoch, r.run_start, r.phase_m,
                                  r.code_m, r.lli, r.gf_snap.size());
                for (const auto& [other, v] : r.gf_snap) os << fmt::format(",{},{}", other, v);
                os << '\n';
                ++n_records;
            }
        }
    }
    // The gross line-of-sight screen: every line of sight's streaks and declaration (GL) and every station's
    // station-tier disposition (GT).  Without them a line of sight or station declared before the seam reads as
    // clean in the resumed run and its code rows fold at full weight until the evidence is re-earned.
    const net::NetworkEntities& entities = run.ctx.entities;
    net::forEach(entities.los, &net::LosState::gross_los, [&](const LosId& id, const GrossLosState& g) {
        const std::size_t i = static_cast<std::size_t>(id.station.index);
        if (i >= stations.size()) return;
        os << fmt::format("GL,{},{},{},{},{},{},{},{},{},{},{}\n", stations[i].name, net::satKey(id.sat), g.over_streak,
                          g.clear_streak, g.gross ? 1 : 0, g.declared_tow, g.last_seen_s, g.n_declared,
                          g.first_over_tow, g.first_over_age_ep, g.cold ? 1 : 0);
        ++n_records;
    });
    net::forEach(entities.stations, &net::StationState::gross_los,
                 [&](const StationId& si, const net::GrossLosStationState& g) {
                     const std::size_t i = static_cast<std::size_t>(si.index);
                     if (i >= stations.size()) return;
                     os << fmt::format("GT,{},{},{},{},{},{}", stations[i].name, g.gross ? 1 : 0, g.clear_streak,
                                       g.declared_tow, g.n_declared, g.sats.size());
                     for (const std::string& sat : g.sats) os << ',' << sat;
                     os << '\n';
                     ++n_records;
                 });
    // The band identity check (BI): its runs of failing and clean epochs and whether the constellation is parked.  Without
    // them a constellation whose second band carries another frequency is back in the network until it is parked again.  The
    // third-band trigger's stretches are not saved: they fill within its own window.
    for (const auto& [sid, row] : entities.stations) {
        const std::size_t i = static_cast<std::size_t>(sid.index);
        if (i >= stations.size()) continue;
        for (const auto& [sys, m] : row.band_identity) {
            if (m.fail_from_s < 0.0 && m.clean_from_s < 0.0 && m.parked_from_s < 0.0 && !m.third_firing) continue;
            os << fmt::format("BI,{},{},{},{},{},{},{},{}", stations[i].name, rinexLetter(sys), m.fail_from_s, m.fail_epochs, m.clean_from_s,
                              m.parked_from_s, m.third_firing ? 1 : 0, m.failing.size());
            for (const std::string& sat : m.failing) os << ',' << sat;
            os << '\n';
            ++n_records;
        }
    }
    // The station verdict (SV): every station's state and the evidence of its last edge.  Without them a station the
    // verdict took out before the seam would return in the resumed run with no check, and a suspect one would hold
    // its datum roles again.  Written only for the records the verdict made (none with it off).
    net::forEach(entities.stations, &net::StationState::verdict,
                 [&](const StationId& si, const net::StationVerdictRecord& r) {
                     const std::size_t i = static_cast<std::size_t>(si.index);
                     if (i >= stations.size()) return;
                     os << fmt::format("SV,{},{},{},{},{},{},{},{},{},{},{}", stations[i].name,
                                       static_cast<int>(r.state), r.first_swept_s, r.calibrated ? 1 : 0,
                                       r.suspect_since_s, r.last_named_s, r.last_prominence,
                                       r.chronic_reported ? 1 : 0, r.out_s, r.out_t, r.planted ? 1 : 0);
                     // The return's fields (network.station_verdict_return), only with it on: the line is build 1's off.
                     if (config.getNetworkConfig().station_verdict_return)
                         os << fmt::format(",{},{},{},{},{}", r.out_edges, r.adoptions, static_cast<int>(r.final_out),
                                           r.return_pending ? 1 : 0, r.returned_s);
                     // The field of rule K, the pull and rule V (network.station_verdict_fraction,
                     // network.station_verdict_pull, network.station_verdict_variance), only with one of them on.
                     if (config.getNetworkConfig().station_verdict_fraction || config.getNetworkConfig().station_verdict_pull
                         || config.getNetworkConfig().station_verdict_variance)
                         os << fmt::format(",{}", r.returned_held ? 1 : 0);
                     // The way back's eight (network.station_verdict_retry), after a mark that says they are there: the
                     // field before them is not always written.  Only with it on.
                     if (config.getNetworkConfig().station_way_back && config.getNetworkConfig().station_way_back->armed())
                         os << fmt::format(",WB,{},{},{},{},{},{},{},{}", r.way.final_s, r.way.next_retry_s, r.way.failed,
                                           r.way.trying ? 1 : 0, r.way.out_history_s[0], r.way.out_history_s[1],
                                           r.way.out_history_s[2],
                                           (r.way.operator_coord ? 1 : 0) + (r.way.operator_check ? 2 : 0));
                     os << '\n';
                     ++n_records;
                 });
    // The questions (SQ, network.station_verdict_question): what stands at a station and what its next question reads.
    // Without them a restart would forget a question, and the next one would take back every integer the station holds.
    // The proof itself is not saved: it begins again, as a returning station's does.  Only with the key on.
    if (config.getNetworkConfig().station_verdict_question != "off")
        net::forEach(entities.stations, &net::StationState::verdict,
                     [&](const StationId& si, const net::StationVerdictRecord& r) {
                         const std::size_t i = static_cast<std::size_t>(si.index);
                         const net::StationAskState& q = r.ask;
                         if (i >= stations.size() || (q.asked == 0 && q.ordinary_s < 0.0 && !q.barred() && !q.easing())) return;
                         os << fmt::format("SQ,{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}{}\n", stations[i].name, q.open_s, q.barred_s,
                                           q.again_s, q.p_ask, q.asked, q.ordinary_s, q.opened_first ? 1 : 0,
                                           static_cast<int>(q.restart_system), q.bar_of.empty() ? "-" : q.bar_of, q.easing_s,
                                           static_cast<int>(q.bar_by), q.fresh_s, q.again ? 1 : 0, q.dropped,
                                           q.held_back.empty() ? "-" : q.held_back, q.unproven ? ",1" : "");   // its last field only where it says something
                         ++n_records;
                     });
    // The proof a second one has to agree with (SF, the same key), at a station out or for its question.
    if (config.getNetworkConfig().station_verdict_question != "off")
        net::forEach(entities.stations, &net::StationState::verdict,
                     [&](const StationId& si, const net::StationVerdictRecord& r) {
                         const std::size_t i = static_cast<std::size_t>(si.index);
                         const net::StationFirstProof& p = r.first_proof;
                         const bool out = r.state == net::StationVerdictState::Out;
                         if (i >= stations.size() || !(out ? p.standsFor(r.out_s) : r.ask.open() && p.standsFor(r.ask.open_s))) return;
                         os << fmt::format("SF,{},{},{},{},{},{},{},{},{},{},{}\n", stations[i].name, p.settled_s, p.of_out_s,
                                           p.place_ecef[0], p.place_ecef[1], p.place_ecef[2], p.sigma_enu[0], p.sigma_enu[1],
                                           p.sigma_enu[2], p.code_worst, p.proofs);
                         ++n_records;
                     });
    // The windows of rule K, the pull and rule V (VN, VW, VV): begun anew, rule K names nobody for an hour.
    n_records += verdictWindowMemoryWrite(run, os);
    // The scale of the stated clock accuracies with the census's phase (VF, VC), and the marks the product still owes (DP).
    n_records += productMemoryWrite(run, os);
    // The coordinate screen's own scale (KS), and the window after an earthquake while it is open (KO).
    n_records += screenMemoryWrite(run, os);
    // The edges that stand open (OP a pinned pair with one leg, OA a station away, OB the bands of a line of sight).
    n_records += openEdgeMemoryWrite(run, os);
    // The held coordinates the return adopted or the operator gave (SA): the station's coordinate as the run holds it
    // at the snapshot.  Without them the resumed run would hold such a station at its configured coordinate.
    if (config.getNetworkConfig().station_verdict_return)
        net::forEach(entities.stations, &net::StationState::verdict,
                     [&](const StationId& si, const net::StationVerdictRecord& r) {
                         const std::size_t i = static_cast<std::size_t>(si.index);
                         if (i >= stations.size() || (r.adoptions <= 0 && !r.way.operator_coord)) return;
                         const Eigen::Vector3d& x = stations[i].ecef;
                         os << fmt::format("SA,{},{},{},{}\n", stations[i].name, x.x(), x.y(), x.z());
                         ++n_records;
                     });
    // The operator's last command applied (SC): a restart reads the file again and applies none twice.
    if (config.getNetworkConfig().station_way_back && !config.getNetworkConfig().station_way_back->commands.empty()) {
        os << fmt::format("SC,{}\n", run.ctx.carry.station_commands.last_number);
        ++n_records;
    }
    os << "SMEND\n";
    return os.str();
}

std::string networkStationMemorySectionRefusal(const std::string& section, const GnssConfig& config) {
    if (section.empty()) return "absent (the writer ran without network.state_snapshot_station_memory_capture)";
    const std::string header = section.substr(0, section.find('\n'));
    const std::vector<std::string> h = splitFields(header);
    const std::string live = fingerprintText(networkStationMemoryFingerprint(config));
    if (h.size() != 3 || h[0] != "STMEM" || (h[1] != kStationMemoryVersion && h[1] != kStationMemoryVersionBefore))
        return fmt::format("its header '{}' is not this build's ('STMEM,{},<fingerprint>', or {})", header,
                           kStationMemoryVersion, kStationMemoryVersionBefore);
    if (h[2] != live) {
        const std::vector<std::string> tokens = networkStationMemoryFingerprintTokens(config);
        const std::string one = stationMemoryTokenDifference(h[2], tokens);
        if (!one.empty())
            return fmt::format("its fingerprint {} does not match this run's {}: {}", h[2], live, one);
        std::string list;
        for (const std::string& t : tokens) list += (list.empty() ? "" : "; ") + t;
        return fmt::format("its fingerprint {} does not match this run's {}: the keys that give the saved state its "
                           "meaning differ by more than one token (the wind-up posture, its continuity horizon, frame, "
                           "noon-turn attitude or gap bridge; the GF arc-jump trigger; the raw slip history; the gross "
                           "line-of-sight screen; the station verdict and its return); this run's tokens: {}",
                           h[2], live, list);
    }
    return {};
}

std::string networkStationMemoryResumeRefusal(const std::string& section, const GnssConfig& config) {
    if (!config.networkResumeStationMemoryRestore() || !config.accumulatePhaseWindUp()) return {};
    return networkStationMemorySectionRefusal(section, config);
}

void networkStationMemoryColdStartEvent(NetworkRun& run, const NetworkEpoch& ep) {
    auto& counters = run.ctx.counters;   // written: the event's count
    NetworkRunTraces& traces = run.traces;
    const GnssTime& t = ep.se.time;
    // ---- End of the bindings ----
    if (counters.station_memory_cold_starts == 0 || counters.station_memory_cold_events_written > 0) return;
    // A refused resume is a re-coupling edge of its own (standing invariant 7): the run starts cold here, and the row
    // says why the saved state was not used.
    traces.emitEvent(t, "RESUME", "station_memory_cold_start", "", "", 1.0, std::nullopt, "cold_start",
                     counters.station_memory_cold_why == 1 ? "station memory section refused; resume refused whole"
                                                           : "station memory section absent; resume refused whole");
    ++counters.station_memory_cold_events_written;
}

void networkStationMemoryRestore(NetworkRun& run) {
    const GnssConfig& config = run.config;
    std::vector<NetStation>& stations = run.setup.stations;        // written: the wind-up accumulators, adopted coordinates
    SlipQcChannel& qc = run.engines.slip_qc;                        // written: the epoch counter, the slip histories
    net::NetworkEntities& entities = run.ctx.entities;              // written: the gross line-of-sight, verdict states
    std::string& staged = run.ctx.carry.resume.station_memory;     // written: consumed here
    int& warmup_ep = run.ctx.carry.si_resume_warmup_ep;             // written: 0 where the slip tests have their memory back
    int& wide_lane_warmup_ep = run.ctx.carry.resume_slip_warmup_left;   // written: 0 where the wide-lane test has its memory back
    auto& counters = run.ctx.counters;                              // written: the restore's counters
    const std::shared_ptr<spdlog::logger>& log = run.log;
    // ---- End of the bindings ----
    if (staged.empty()) return;
    const std::string text = staged;
    staged.clear();
    // The header: the format version and the fingerprint of the keys that give the saved state its meaning.
    const std::string refusal = networkStationMemorySectionRefusal(text, config);
    const std::string live = fingerprintText(networkStationMemoryFingerprint(config));
    if (!refusal.empty()) {
        ++counters.station_memory_refused;
        log->warn("Network (station memory restore): the snapshot's station memory section is REFUSED: {}.  Nothing "
                  "of it is restored, and the warm resume goes on without it (every station's wind-up accumulator "
                  "starts from its first epoch's raw angle).", refusal);
        return;
    }
    ++counters.station_memory_restored;
    // Group the records by station, in the section's order.
    std::map<std::string, std::vector<GnssCorrections::WindUpRecord>> by_station;
    std::map<std::string, std::map<std::string, GfArcJumpArc>> gf_by_station;
    std::map<std::string, IfDetectorMemory> if_by_station;
    std::map<std::string, std::map<std::string, NetStation::IfPairScale>> pair_scale_by_station;
    std::map<std::string, std::vector<double>> step_sizes_by_sat;
    bool slip_memory_ours = false;       // the slip tests' lines were written under this run's settings (IM)
    std::map<std::string, MwSlipDetector::Memory> wide_lane_by_station;
    bool      wide_lane_ours = false;    // the wide-lane test's lines were (MS)
    long long n_wide_lane_malformed = 0;
    long long n_other_settings = 0;
    std::map<std::string, std::map<System, net::BandIdentityMemo>> bi_by_station;
    // The raw slip history, by station: the scales line, the previous rows and the per-signal records.
    struct RawHist {
        bool have_scales{false};
        RawSlipHistory h;
    };
    std::map<std::string, RawHist> raw_by_station;
    // The gross line-of-sight screen, by station.
    std::map<std::string, std::map<std::string, GrossLosState>> gl_by_station;
    std::map<std::string, net::GrossLosStationState> gt_by_station;
    // The station verdict, by station, and the held coordinates its return adopted.
    std::map<std::string, net::StationVerdictRecord> sv_by_station;
    std::map<std::string, net::StationAskState> sq_by_station;
    std::map<std::string, net::StationFirstProof> sf_by_station;
    VerdictWindowMemory verdict_windows;
    ProductMemory product_memory;
    ScreenMemory screen_memory;
    OpenEdgeMemory open_edges;
    std::map<std::string, Eigen::Vector3d> sa_by_station;
    long long epoch_idx = -1;
    long long n_malformed = 0;
    long long n_question_malformed = 0;   // of them, lines of the station questions (SQ, SF)
    std::string first_malformed;
    std::istringstream is(text);
    std::string line;
    while (std::getline(is, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line == "SMEND" || line.rfind("STMEM,", 0) == 0) continue;
        const std::vector<std::string> f = splitFields(line);
        if (!f.empty() && f[0] == "SQE") {
            double v = 0.0;
            if (f.size() == 2 && parseExact(f[1], v) && v >= 0.0) {
                epoch_idx = static_cast<long long>(v);
            } else if (n_malformed++ == 0) {
                first_malformed = line;
            }
            continue;
        }
        if (!f.empty() && f[0] == "GA") {
            GfArcJumpArc a;
            double last_epoch = 0.0, has_ref = 0.0, flag_run = 0.0, n = -1.0;
            bool ok = f.size() >= 13 && !f[1].empty() && !f[2].empty() && parseExact(f[3], last_epoch)
                   && parseExact(f[4], a.last_t_s) && parseExact(f[7], a.gf_m) && parseExact(f[8], has_ref)
                   && parseExact(f[9], a.ref_step_m) && parseExact(f[10], a.ref_span_s)
                   && parseExact(f[11], flag_run) && parseExact(f[12], n) && n >= 0.0
                   && f.size() == 13 + static_cast<std::size_t>(n);
            for (std::size_t k = 13; ok && k < f.size(); ++k) {
                double r = 0.0;
                ok = parseExact(f[k], r);
                a.clean_r.push_back(r);
            }
            if (!ok) {
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            a.last_epoch = static_cast<long long>(last_epoch);
            a.sig1 = f[5];
            a.sig2 = f[6];
            a.has_ref = has_ref != 0.0;
            a.flag_run = static_cast<int>(flag_run);
            gf_by_station[f[1]][f[2]] = std::move(a);
            continue;
        }
        if (!f.empty() && f[0] == "IM") {   // it stands before the lines it speaks of
            slip_memory_ours = networkSlipMemoryFits(line.size() > 3 ? line.substr(3) : std::string{}, slipMemorySettings(config), networkRunEpochStepS(run));
            continue;
        }
        if (!f.empty() && f[0] == "MS") {   // as IM, for the wide-lane test's lines
            wide_lane_ours = networkSlipMemoryFits(line.size() > 3 ? line.substr(3) : std::string{}, wideLaneMemorySettings(config), networkRunEpochStepS(run));
            continue;
        }
        if (!f.empty() && isWideLaneMemoryLine(f[0])) {
            if (!wide_lane_ours) {
                ++n_other_settings;
            } else if (f.size() < 2 || !wideLaneMemoryRead(f, wide_lane_by_station[f[1]])) {
                ++n_wide_lane_malformed;
                if (n_malformed++ == 0) first_malformed = line;
            }
            continue;
        }
        if (!f.empty() && (f[0] == "GH" || f[0] == "IE" || f[0] == "IC" || f[0] == "IP" || f[0] == "CS") && !slip_memory_ours) {
            ++n_other_settings;
            continue;
        }
        if (!f.empty() && f[0] == "IP") {
            FieldReader r(f, 1);
            const std::string sta = r.text(), pair = r.text();
            NetStation::IfPairScale s;
            s.count      = static_cast<long>(r.whole());
            s.ewma_scale = r.number();
            if (r.atEnd() && !sta.empty() && !pair.empty() && s.count >= 0) pair_scale_by_station[sta][pair] = s;
            else if (n_malformed++ == 0) first_malformed = line;
            continue;
        }
        if (!f.empty() && f[0] == "CS") {
            FieldReader r(f, 2);
            const std::deque<double> sizes = r.list();
            if (r.atEnd() && f.size() > 1 && systemOfSat(f[1]) != System::Unknown) step_sizes_by_sat[f[1]] = {sizes.begin(), sizes.end()};
            else if (n_malformed++ == 0) first_malformed = line;
            continue;
        }
        if (!f.empty() && f[0] == "GH") {   // the rest of the arc whose line GA stands before it
            GfArcJumpArc* a = nullptr;
            if (f.size() > 2)
                if (const auto s = gf_by_station.find(f[1]); s != gf_by_station.end())
                    if (const auto it = s->second.find(f[2]); it != s->second.end()) a = &it->second;
            FieldReader r(f, 3);
            GfArcJumpArc read;
            read.has_prev_step = r.flag();
            read.prev_step_m = r.number();
            read.hyb_last_mw_m = r.number();
            read.hyb_last_mw_epoch = r.whole();
            for (std::deque<double>* v : {&read.steps, &read.mw, &read.mw_joint, &read.hyb_gf, &read.hyb_mw, &read.hyb_if}) *v = r.list();
            if (a == nullptr || !r.atEnd()) {
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            a->has_prev_step = read.has_prev_step;
            a->prev_step_m = read.prev_step_m;
            a->hyb_last_mw_m = read.hyb_last_mw_m;
            a->hyb_last_mw_epoch = read.hyb_last_mw_epoch;
            a->steps = std::move(read.steps);
            a->mw = std::move(read.mw);
            a->mw_joint = std::move(read.mw_joint);
            a->hyb_gf = std::move(read.hyb_gf);
            a->hyb_mw = std::move(read.hyb_mw);
            a->hyb_if = std::move(read.hyb_if);
            continue;
        }
        if (!f.empty() && f[0] == "BI") {
            const System sys = f.size() > 2 && f[2].size() == 1 ? systemFromLetter(f[2][0]) : System::Unknown;
            net::BandIdentityMemo m;
            FieldReader r(f, 3);
            m.fail_from_s = r.number();
            m.fail_epochs = r.whole();
            m.clean_from_s = r.number();
            m.parked_from_s = r.number();
            m.third_firing = r.flag();
            for (std::size_t n = r.length(1); n > 0 && r.ok; --n) m.failing.insert(r.text());
            if (r.atEnd() && !f[1].empty() && sys != System::Unknown) bi_by_station[f[1]][sys] = std::move(m);
            else if (n_malformed++ == 0) first_malformed = line;
            continue;
        }
        if (!f.empty() && (f[0] == "IE" || f[0] == "IC")) {
            bool ok = false;
            if (f[0] == "IE") {
                IfPhaseSlipDetector::Memory m;
                ok = parseDetector(f, m);
                if (ok) if_by_station[f[1]] = {true, std::move(m)};   // before its chains
            } else {
                IfPhaseSlipDetector::ConstellationState c;
                ok = parseChain(f, c);
                if (ok) if_by_station[f[1]].m.chains[f[2]] = std::move(c);
            }
            if (!ok && n_malformed++ == 0) first_malformed = line;
            continue;
        }
        if (!f.empty() && f[0] == "GL") {
            GrossLosState g;
            long long over = 0, clear = 0, gross = 0, n_decl = 0, age = 0, cold = 0;
            const bool ok = f.size() == 12 && !f[1].empty() && !f[2].empty() && parseInt(f[3], over)
                         && parseInt(f[4], clear) && parseInt(f[5], gross) && parseExact(f[6], g.declared_tow)
                         && parseExact(f[7], g.last_seen_s) && parseInt(f[8], n_decl)
                         && parseExact(f[9], g.first_over_tow) && parseInt(f[10], age) && parseInt(f[11], cold);
            if (!ok) {
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            g.over_streak = static_cast<int>(over);
            g.clear_streak = static_cast<int>(clear);
            g.gross = gross != 0;
            g.n_declared = n_decl;
            g.first_over_age_ep = static_cast<int>(age);
            g.cold = cold != 0;
            gl_by_station[f[1]][f[2]] = g;
            continue;
        }
        if (!f.empty() && f[0] == "SV") {
            net::StationVerdictRecord r;
            long long state = -1, calibrated = 0, chronic = 0, planted = 0;
            long long out_edges = 0, adoptions = 0, final_out = 0, pending = 0, returned_held = 0;
            // 12 fields: build 1's line; 17: with the return's five (network.station_verdict_return); 18: with the
            // one of rule K, the pull and rule V (network.station_verdict_fraction, network.station_verdict_pull,
            // network.station_verdict_variance).  Behind them the way back's eight with their mark
            // (network.station_verdict_retry), read and taken off first.
            net::StationWayBack way;
            std::vector<std::string> sv = f;
            const bool with_way = sv.size() > 20 && sv[sv.size() - 9] == "WB";
            const bool way_ok = !with_way || parseWayBack(sv, way);
            if (with_way) sv.resize(sv.size() - 9);
            r.way = way;
            bool ok = way_ok && (sv.size() == 12 || sv.size() == 17 || sv.size() == 18) && !f[1].empty() && parseInt(f[2], state)
                         && state >= 0
                         && state <= 2
                         && parseExact(f[3], r.first_swept_s) && parseInt(f[4], calibrated)
                         && parseExact(f[5], r.suspect_since_s) && parseExact(f[6], r.last_named_s)
                         && parseExact(f[7], r.last_prominence) && parseInt(f[8], chronic)
                         && parseExact(f[9], r.out_s) && parseExact(f[10], r.out_t) && parseInt(f[11], planted);
            if (ok && sv.size() >= 17) {
                ok = parseInt(f[12], out_edges) && parseInt(f[13], adoptions) && parseInt(f[14], final_out)
                     && final_out >= 0 && final_out <= (with_way ? 5 : sv.size() == 18 ? 3 : 2) && parseInt(f[15], pending)
                     && parseExact(f[16], r.returned_s);
                if (ok && sv.size() == 18) {
                    ok = parseInt(f[17], returned_held);
                    r.returned_held = returned_held != 0;
                }
                r.out_edges = static_cast<int>(out_edges);
                r.adoptions = static_cast<int>(adoptions);
                r.final_out = static_cast<net::StationVerdictFinal>(final_out);
                r.return_pending = pending != 0;
            }
            if (!ok) {
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            r.state = static_cast<net::StationVerdictState>(state);
            r.calibrated = calibrated != 0;
            r.chronic_reported = chronic != 0;
            r.planted = planted != 0;
            sv_by_station[f[1]] = r;
            continue;
        }
        if (!f.empty() && f[0] == "SQ") {
            net::StationAskState q;
            long long asked = 0, first = 0, system = 0, by = 0, again = 0, dropped = 0, unproven = 0;
            // The line has grown: a state of 2026-12-29 ends at the bar's cause (no fresh start then, nothing asked again), one of the
            // days after with the last fresh start and "asked again", then with the receivers dropped, today's with the constellations
            // the bar has held back, and where the last question closed without a proof one field more.
            const bool grown = f.size() == 13
                               || (f.size() >= 15 && f.size() <= 18 && parseExact(f[13], q.fresh_s) && parseInt(f[14], again)
                                   && (f.size() == 15 || (parseInt(f[15], dropped) && dropped >= 0)) && (f.size() < 17 || !f[16].empty())
                                   && (f.size() < 18 || parseInt(f[17], unproven)));
            const bool ok = grown && !f[1].empty() && parseExact(f[2], q.open_s) && parseExact(f[3], q.barred_s)
                         && parseExact(f[4], q.again_s) && parseExact(f[5], q.p_ask) && parseInt(f[6], asked) && asked >= 0
                         && parseExact(f[7], q.ordinary_s) && parseInt(f[8], first) && parseInt(f[9], system) && system >= 0
                         && system < 128 && !f[10].empty() && parseExact(f[11], q.easing_s) && parseInt(f[12], by) && by >= 0
                         && by <= static_cast<long long>(StationBarBy::Elsewhere);
            if (!ok) {   // this station's question is forgotten, nobody else's
                ++n_question_malformed;
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            q.asked = static_cast<int>(asked);
            q.opened_first = first != 0;
            q.again = again != 0;
            q.dropped = static_cast<int>(dropped);
            q.restart_system = static_cast<char>(system);
            if (f[10] != "-") q.bar_of = f[10];
            if (f.size() >= 17 && f[16] != "-") q.held_back = f[16];
            q.unproven = unproven != 0;
            q.bar_by = static_cast<StationBarBy>(by);
            sq_by_station[f[1]] = q;
            continue;
        }
        if (!f.empty() && f[0] == "SF") {
            net::StationFirstProof p;
            long long proofs = 0;
            const bool ok = f.size() == 12 && !f[1].empty() && parseExact(f[2], p.settled_s) && p.settled_s >= 0.0
                         && parseExact(f[3], p.of_out_s) && parseExact(f[4], p.place_ecef[0]) && parseExact(f[5], p.place_ecef[1])
                         && parseExact(f[6], p.place_ecef[2]) && parseExact(f[7], p.sigma_enu[0]) && parseExact(f[8], p.sigma_enu[1])
                         && parseExact(f[9], p.sigma_enu[2]) && parseExact(f[10], p.code_worst) && parseInt(f[11], proofs) && proofs > 0;
            if (!ok) {
                ++n_question_malformed;
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            p.proofs = static_cast<int>(proofs);
            sf_by_station[f[1]] = p;
            continue;
        }
        if (!f.empty() && isVerdictWindowLine(f[0])) {
            if (!verdictWindowMemoryRead(f, verdict_windows) && n_malformed++ == 0) first_malformed = line;
            continue;
        }
        if (!f.empty() && isProductMemoryLine(f[0])) {
            if (!productMemoryRead(f, product_memory) && n_malformed++ == 0) first_malformed = line;
            continue;
        }
        if (!f.empty() && isOpenEdgeMemoryLine(f[0])) {
            if (!openEdgeMemoryRead(f, open_edges) && n_malformed++ == 0) first_malformed = line;
            continue;
        }
        if (!f.empty() && isScreenMemoryLine(f[0])) {
            if (!screenMemoryRead(f, screen_memory) && n_malformed++ == 0) first_malformed = line;
            continue;
        }
        if (!f.empty() && f[0] == "SC") {
            long long number = 0;
            if (f.size() != 2 || !parseInt(f[1], number) || number < 0) {
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            run.ctx.carry.station_commands.last_number = number;
            continue;
        }
        if (!f.empty() && f[0] == "SA") {
            Eigen::Vector3d x;
            const bool ok = f.size() == 5 && !f[1].empty() && parseExact(f[2], x.x()) && parseExact(f[3], x.y())
                         && parseExact(f[4], x.z());
            if (!ok) {
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            sa_by_station[f[1]] = x;
            continue;
        }
        if (!f.empty() && f[0] == "GT") {
            net::GrossLosStationState g;
            long long gross = 0, clear = 0, n_decl = 0, n = -1;
            bool ok = f.size() >= 7 && !f[1].empty() && parseInt(f[2], gross) && parseInt(f[3], clear)
                   && parseExact(f[4], g.declared_tow) && parseInt(f[5], n_decl) && parseInt(f[6], n) && n >= 0
                   && f.size() == 7 + static_cast<std::size_t>(n);
            for (std::size_t k = 7; ok && k < f.size(); ++k) {
                ok = !f[k].empty();
                g.sats.insert(f[k]);
            }
            if (!ok) {
                if (n_malformed++ == 0) first_malformed = line;
                continue;
            }
            g.gross = gross != 0;
            g.clear_streak = static_cast<int>(clear);
            g.n_declared = n_decl;
            gt_by_station[f[1]] = std::move(g);
            continue;
        }
        if (!f.empty() && (f[0] == "RH" || f[0] == "RP" || f[0] == "RS")) {
            bool ok = f.size() >= 2 && !f[1].empty();
            if (ok && f[0] == "RH") {
                RawSlipHistory& h = raw_by_station[f[1]].h;
                long long frac_count = 0, cred = 0, mw_count = 0, gf_count = 0;
                ok = f.size() == 9 && parseExact(f[2], h.lli_frac_ewma) && parseInt(f[3], frac_count)
                  && parseInt(f[4], cred) && parseExact(f[5], h.mw_step_scale) && parseInt(f[6], mw_count)
                  && parseExact(f[7], h.gf_step_scale) && parseInt(f[8], gf_count);
                if (ok) {
                    h.lli_frac_count = static_cast<long>(frac_count);
                    h.lli_credible = cred != 0;
                    h.mw_step_count = static_cast<long>(mw_count);
                    h.gf_step_count = static_cast<long>(gf_count);
                    raw_by_station[f[1]].have_scales = true;
                }
            } else if (ok && f[0] == "RP") {
                RawSlipHistory::Prev p;
                RawSlipObs& o = p.obs;
                long long dual = 0, lli1 = 0, lli2 = 0, n = -1;
                ok = f.size() >= 20 && !f[2].empty() && parseInt(f[3], p.epoch_idx) && parseExact(f[6], o.elev_deg)
                  && parseInt(f[7], dual) && parseExact(f[8], o.mw_m) && parseExact(f[9], o.gf_m)
                  && parseExact(f[10], o.gf_code_m) && parseExact(f[11], o.gf_denom) && parseExact(f[12], o.lam1_m)
                  && parseExact(f[13], o.l1_c1_m) && parseExact(f[14], o.lambda_wl_m) && parseInt(f[15], lli1)
                  && parseInt(f[16], lli2) && parseInt(f[19], n) && n >= 0
                  && f.size() == 20 + 4 * static_cast<std::size_t>(n);
                for (std::size_t k = 20; ok && k < f.size(); k += 4) {
                    RawSigObs s;
                    long long lli = 0;
                    s.sig = f[k];
                    ok = !s.sig.empty() && parseExact(f[k + 1], s.phase_m) && parseExact(f[k + 2], s.code_m)
                      && parseInt(f[k + 3], lli);
                    s.lli = static_cast<int>(lli);
                    o.sigs.push_back(std::move(s));
                }
                if (ok) {
                    o.satellite = f[2];
                    o.sig1 = f[4];
                    o.sig2 = f[5];
                    o.dual = dual != 0;
                    o.lli1 = static_cast<int>(lli1);
                    o.lli2 = static_cast<int>(lli2);
                    o.code1 = f[17];
                    o.code2 = f[18];
                    raw_by_station[f[1]].h.prev[f[2]] = std::move(p);
                }
            } else if (ok && f[0] == "RS") {
                RawSlipHistory::SigPrev r;
                long long lli = 0, n = -1;
                ok = f.size() >= 10 && !f[2].empty() && !f[3].empty() && parseInt(f[4], r.last_epoch)
                  && parseInt(f[5], r.run_start) && parseExact(f[6], r.phase_m) && parseExact(f[7], r.code_m)
                  && parseInt(f[8], lli) && parseInt(f[9], n) && n >= 0
                  && f.size() == 10 + 2 * static_cast<std::size_t>(n);
                for (std::size_t k = 10; ok && k < f.size(); k += 2) {
                    double v = 0.0;
                    ok = !f[k].empty() && parseExact(f[k + 1], v);
                    r.gf_snap[f[k]] = v;
                }
                if (ok) {
                    r.lli = static_cast<int>(lli);
                    raw_by_station[f[1]].h.sig_prev[f[2]][f[3]] = std::move(r);
                }
            }
            if (!ok && n_malformed++ == 0) first_malformed = line;
            continue;
        }
        GnssCorrections::WindUpRecord r;
        const bool ok = f.size() == 6 && f[0] == "WU" && !f[1].empty() && !f[2].empty()
                     && parseExact(f[3], r.angle_rad) && parseExact(f[4], r.epoch_s)
                     && parseExact(f[5], r.start_epoch_s);
        if (!ok) {
            if (n_malformed++ == 0) first_malformed = line;
            continue;
        }
        r.sat = f[2];
        by_station[f[1]].push_back(r);
    }
    // Put each station's records back into its model.
    long long n_restored = 0, n_unknown = 0, n_fractional = 0, n_stations = 0;
    std::string first_unknown;
    std::map<std::string, NetStation*> by_name;
    for (NetStation& st : stations)
        if (st.model) by_name[st.name] = &st;
    for (const auto& [name, records] : by_station) {
        const auto it = by_name.find(name);
        if (it == by_name.end()) {
            n_unknown += static_cast<long long>(records.size());
            if (first_unknown.empty()) first_unknown = name;
            continue;
        }
        if (!it->second->model->restoreWindUpRecords(records)) {
            n_fractional += static_cast<long long>(records.size());
            continue;
        }
        n_restored += static_cast<long long>(records.size());
        ++n_stations;
    }
    // The slip channel's counter continues the writer's, and each station's GF arcs are put back by name.
    long long n_gf = 0, n_gf_unknown = 0;
    if (epoch_idx >= 0) qc.epoch_idx = epoch_idx;
    if (!gf_by_station.empty()) {
        if (qc.hist.size() < stations.size()) qc.hist.resize(stations.size());
        std::map<std::string, std::size_t> index_of;
        for (std::size_t i = 0; i < stations.size(); ++i) index_of[stations[i].name] = i;
        for (auto& [name, arcs] : gf_by_station) {
            const auto it = index_of.find(name);
            if (it == index_of.end()) {
                n_gf_unknown += static_cast<long long>(arcs.size());
                continue;
            }
            n_gf += static_cast<long long>(arcs.size());
            qc.hist[it->second].gf_arcs = std::move(arcs);
        }
    }
    // The ionosphere-free slip detectors: each station's chains, where this run has a detector there.
    long long n_if = 0;
    for (NetStation& st : stations)
        if (const auto it = pair_scale_by_station.find(st.name); it != pair_scale_by_station.end() && st.if_slip) st.if_pair_scale = std::move(it->second);
    for (NetStation& st : stations) {
        const auto it = if_by_station.find(st.name);
        if (it == if_by_station.end()) continue;
        if (st.if_slip && it->second.detector) {
            n_if += static_cast<long long>(it->second.m.chains.size());
            st.if_slip->restoreMemory(std::move(it->second.m));
        }
        if_by_station.erase(it);
    }
    for (const auto& [name, m] : if_by_station) {   // stations that are not in this run
        n_unknown += static_cast<long long>(m.m.chains.size());
        if (first_unknown.empty()) first_unknown = name;
    }
    counters.station_memory_if_chains_restored += n_if;
    // The wide-lane slip tests, where this run has one at the station.
    long long n_wide_lane = 0;
    for (NetStation& st : stations) {
        const auto it = wide_lane_by_station.find(st.name);
        if (it == wide_lane_by_station.end() || !st.mw_slip) continue;
        n_wide_lane += static_cast<long long>(it->second.arcs.size());
        st.mw_slip->restoreMemory(std::move(it->second));
    }
    counters.station_memory_wide_lane_arcs_restored += n_wide_lane;
    // Its warm-up (network.resume_slip_warmup_ep) is for a test that knows nothing: it only reports for some epochs.  With its memory back it
    // judges the first epoch as the run that did not stop does.
    if (wide_lane_warmup_ep > 0 && n_wide_lane > 0 && n_wide_lane_malformed == 0) {
        wide_lane_warmup_ep = 0;
        log->info("Network (resume slip warm-up): LEFT OUT: the saved state holds the wide-lane test's memory, {} arc(s).", n_wide_lane);
    }
    for (auto& [sat, sizes] : step_sizes_by_sat) net::putSat(entities, sat, &net::SatelliteState::clock_step_sizes) = std::move(sizes);
    if (n_other_settings > 0)
        log->warn("Network (station memory restore): {} line(s) of the slip tests' memory were written under other settings (hybrid window, band pairs, "
                  "reference gate, wide-lane statistic) or at another epoch interval than this run's {:.3f} s and are not taken: those parts begin anew.", n_other_settings,
                  networkRunEpochStepS(run));
    // The band identity check's memory: a constellation parked before the seam stays parked.
    long long n_parked = 0;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const auto it = bi_by_station.find(stations[i].name);
        if (it == bi_by_station.end()) continue;
        for (auto& [sys, m] : it->second) {
            n_parked += m.parked_from_s >= 0.0 ? 1 : 0;
            entities.stations[StationId{static_cast<int>(i)}].band_identity[sys] = std::move(m);
        }
        bi_by_station.erase(it);
    }
    for (const auto& [name, cells] : bi_by_station) {   // stations that are not in this run
        n_unknown += static_cast<long long>(cells.size());
        if (first_unknown.empty()) first_unknown = name;
    }
    counters.station_memory_parked_restored += n_parked;
    // The raw slip history: the scales, previous rows and per-signal records of each station, put back by name (the
    // run counters of the history stay the leg's own).
    long long n_raw = 0;
    if (!raw_by_station.empty()) {
        if (qc.hist.size() < stations.size()) qc.hist.resize(stations.size());
        std::map<std::string, std::size_t> index_of;
        for (std::size_t i = 0; i < stations.size(); ++i) index_of[stations[i].name] = i;
        for (auto& [name, rh] : raw_by_station) {
            const auto it = index_of.find(name);
            const long long n_lines = static_cast<long long>(rh.h.prev.size()) + (rh.have_scales ? 1 : 0)
                                    + [&] { long long c = 0; for (const auto& [s, m] : rh.h.sig_prev) c += static_cast<long long>(m.size()); return c; }();
            if (it == index_of.end()) {
                n_gf_unknown += n_lines;
                continue;
            }
            RawSlipHistory& dst = qc.hist[it->second];
            dst.prev = std::move(rh.h.prev);
            dst.sig_prev = std::move(rh.h.sig_prev);
            if (rh.have_scales) {
                dst.lli_frac_ewma = rh.h.lli_frac_ewma;
                dst.lli_frac_count = rh.h.lli_frac_count;
                dst.lli_credible = rh.h.lli_credible;
                dst.mw_step_scale = rh.h.mw_step_scale;
                dst.mw_step_count = rh.h.mw_step_count;
                dst.gf_step_scale = rh.h.gf_step_scale;
                dst.gf_step_count = rh.h.gf_step_count;
            }
            n_raw += n_lines;
        }
    }
    counters.station_memory_raw_lines_restored += n_raw;
    // The gross line-of-sight screen, put back by station name.
    long long n_gl = 0;
    if (!gl_by_station.empty() || !gt_by_station.empty()) {
        std::map<std::string, int> index_of;
        for (std::size_t i = 0; i < stations.size(); ++i) index_of[stations[i].name] = static_cast<int>(i);
        for (const auto& [name, lines] : gl_by_station) {
            const auto it = index_of.find(name);
            if (it == index_of.end()) {
                n_gf_unknown += static_cast<long long>(lines.size());
                continue;
            }
            for (const auto& [sat, g] : lines) {
                net::putLos(entities, it->second, sat, &net::LosState::gross_los) = g;
                ++n_gl;
            }
        }
        for (auto& [name, g] : gt_by_station) {
            const auto it = index_of.find(name);
            if (it == index_of.end()) {
                ++n_gf_unknown;
                continue;
            }
            net::put(entities.stations, StationId{it->second}, &net::StationState::gross_los) = std::move(g);
            ++n_gl;
        }
    }
    counters.station_memory_gross_los_restored += n_gl;
    // The station verdict, put back by station name.
    long long n_sv = 0;
    if (!sv_by_station.empty()) {
        std::map<std::string, int> index_of;
        for (std::size_t i = 0; i < stations.size(); ++i) index_of[stations[i].name] = static_cast<int>(i);
        for (const auto& [name, r] : sv_by_station) {
            const auto it = index_of.find(name);
            if (it == index_of.end()) {
                ++n_unknown;
                if (first_unknown.empty()) first_unknown = name;
                continue;
            }
            net::StationVerdictRecord& rec = net::put(entities.stations, StationId{it->second}, &net::StationState::verdict);
            rec = r;
            // A planted station's return time is the configuration's, not the memory's.
            if (rec.planted && rec.state == net::StationVerdictState::Out)
                rec.planted_back_s = stationVerdictPlantedBackOf(config.getNetworkConfig().station_verdict_plant, name,
                                                                 rec.out_s);
            ++n_sv;
        }
    }
    counters.station_memory_verdicts_restored += n_sv;
    // The questions, after the verdicts whose records hold them: a standing one goes on, its proof begins again.
    long long n_sq = 0;
    for (const auto& [name, q] : sq_by_station) {
        const auto it = std::find_if(stations.begin(), stations.end(), [&](const NetStation& s) { return s.name == name; });
        if (it == stations.end()) {
            ++n_unknown;
            if (first_unknown.empty()) first_unknown = name;
            continue;
        }
        net::put(entities.stations, StationId{static_cast<int>(it - stations.begin())}, &net::StationState::verdict).ask = q;
        ++n_sq;
    }
    for (const auto& [name, p] : sf_by_station) {
        const auto it = std::find_if(stations.begin(), stations.end(), [&](const NetStation& s) { return s.name == name; });
        if (it == stations.end()) {
            ++n_unknown;
            if (first_unknown.empty()) first_unknown = name;
            continue;
        }
        net::put(entities.stations, StationId{static_cast<int>(it - stations.begin())}, &net::StationState::verdict).first_proof = p;
    }
    counters.question.restored += n_sq;
    if (n_sq > 0)
        log->info("Network (station memory restore): the questions' state restored at {} station(s) "
                  "(network.station_verdict_question): a standing question goes on, its proof begins again.", n_sq);
    if (const long long n = verdictWindowMemoryRestore(run, verdict_windows); n > 0)
        log->info("Network (station memory restore): the windows of rule K, the pull and rule V go on at {} station(s) (network.station_verdict).", n);
    if (const long long n = productMemoryRestore(run, product_memory); n > 0)
        log->info("Network (station memory restore): the scale of the stated clock accuracies goes on, with the census's epochs and the marks still owed; {} line(s).", n);
    if (openEdgeMemoryRestore(run, open_edges) > 0)
        log->info("Network (station memory restore): {} pinned pair(s) with one leg, {} station(s) away and the bands of {} line(s) of sight go on.",
                  open_edges.pin_legs.size(), open_edges.absent.size(), open_edges.bands.size());
    if (screenMemoryRestore(run, screen_memory) > 0)
        log->info("Network (station memory restore): the coordinate screen's scale goes on{}.",
                  screen_memory.window ? fmt::format("; the window after an earthquake stays open for {} epoch(s), {} station(s) in the event's group",
                                                     screen_memory.window->left, screen_memory.window->group.size())
                                       : std::string{});
    // The adopted held coordinates: each station moved from its configured coordinate to the one the writer held, by
    // the one owner of the move (its model's position and its position slots with it).
    long long n_sa = 0;
    for (const auto& [name, x] : sa_by_station) {
        NetStation* st = nullptr;
        for (NetStation& s : stations)
            if (s.name == name) st = &s;
        if (st == nullptr) {
            ++n_unknown;
            if (first_unknown.empty()) first_unknown = name;
            continue;
        }
        const Eigen::Vector3d d = x - st->ecef;
        moveStationHeldCoordinate(*st, d);
        ++n_sa;
        log->info("Network (station memory restore): {} held at its ADOPTED coordinate ({:.4f}, {:.4f}, {:.4f}), "
                  "{:.4f} m from its configured one (network.station_verdict_return).", name, x.x(), x.y(), x.z(),
                  d.norm());
    }
    counters.station_memory_adoptions_restored += n_sa;
    if (n_sv > 0)
        log->info("Network (station memory restore): {} station verdict state(s) restored (network.station_verdict): "
                  "a station out before the seam stays out, a suspect one stays barred from the datum roles.", n_sv);
    counters.station_memory_gf_arcs_restored += n_gf;
    n_unknown += n_gf_unknown;
    counters.station_memory_records_restored += n_restored;
    counters.station_memory_refused_station += n_unknown;
    counters.station_memory_refused_malformed += n_malformed;
    counters.station_memory_refused_fractional += n_fractional;
    // The signal check's warm-up is for a start whose slip tests know nothing: for some epochs it takes every phase at a fraction of its weight,
    // since no test could find a slip.  With their memory back the tests judge the first epoch as the run that did not stop does.
    // A damaged line of a question says nothing about that memory.
    if (warmup_ep > 0 && slip_memory_ours && n_if > 0 && n_malformed == n_question_malformed) {
        warmup_ep = 0;
        ++counters.station_memory_warmup_left_out;
    }
    log->info("Network (station memory restore): the station memory section restored at the resume (fingerprint "
              "{}): {} wind-up accumulator(s) at {} station(s) continue the writer's unwrapped angles; {} GF arc-jump "
              "arc(s), {} gradient chain(s) of the ionosphere-free slip detectors, {} arc(s) of the wide-lane slip tests, {} constellation(s) parked by the band identity check, {} raw "
              "slip history line(s) and {} gross line-of-sight state(s) restored; the slip channel's "
              "epoch counter {}; refused: {} for a station not in this run, {} malformed, {} at a station without an "
              "accumulator.",
              live, n_restored, n_stations, n_gf, n_if, n_wide_lane, n_parked, n_raw, n_gl,
              epoch_idx >= 0 ? fmt::format("continues at {}", epoch_idx) : std::string("not in the section"),
              n_unknown, n_malformed, n_fractional);
    if (n_unknown > 0)
        log->warn("Network (station memory restore): {} record(s) name a station this run does not hold (the first: "
                  "'{}'); those stations' accumulators start from their first epoch.", n_unknown, first_unknown);
    if (n_malformed > 0)
        log->warn("Network (station memory restore): {} line(s) of the section are malformed and not read (the "
                  "first: '{}').", n_malformed, first_malformed);
}

}  // namespace GnssProcessor
