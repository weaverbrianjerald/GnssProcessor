// The station verdict (network.station_verdict): RAIM's attribution makes a station suspect, the congruence
// screen confirms it out; a suspect station is barred from the chain's datum roles (ChainDatum.cpp), an out
// station's observations are withheld at the network's input.  The file comment of
// include/network/qc/StationVerdict.hpp states the rule and its numbers.

#include "network/qc/StationVerdict.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"   // TimeUtils::continuousGpsSeconds (the verdict's clock)
#include "network/carry/StationPositionPrior.hpp"   // stationPositionPullOf (the pull)
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/Congruence.hpp"  // CongruenceHit
#include "network/qc/Raim.hpp"        // networkRaimStationMisfit, stationMisfitStands (rule F)
#include "network/qc/StationAsk.hpp"  // stationAskWindow (the count behind a question)
#include "network/qc/StationOpen.hpp"  // stationOpenShields, stationOpenCloseByVerdict (the earthquake response)
#include "network/qc/StationReturn.hpp"  // StationUserRule (the return's limit on out edges)
#include "network/runend/RunEnd.hpp"
#include "network/slip/StationMove.hpp"  // stationMoveLevel (the level of rule F's misfit test)
#include "network/solve/SolveGlue.hpp"  // NetworkPostFitHandoff
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// Whether one of @p plants takes @p name out at @p tow, to half a second ("STATION@tow" or "STATION@out@back").
bool plantedAt(const std::vector<std::string>& plants, const std::string& name, double tow) {
    for (const std::string& p : plants) {
        const std::size_t at = p.find('@');
        if (at == std::string::npos || p.compare(0, at, name) != 0 || at != name.size()) continue;
        if (std::abs(std::strtod(p.c_str() + at + 1, nullptr) - tow) < 0.5) return true;
    }
    return false;
}

/// The return time of the planted verdict for @p name at @p tow ("STATION@out@back"); -1 for none.
double plantedBackTow(const std::vector<std::string>& plants, const std::string& name, double tow) {
    for (const std::string& p : plants) {
        const std::size_t at = p.find('@');
        if (at == std::string::npos || p.compare(0, at, name) != 0 || at != name.size()) continue;
        char* end = nullptr;
        if (std::abs(std::strtod(p.c_str() + at + 1, &end) - tow) >= 0.5) continue;
        return end != nullptr && *end == '@' ? std::strtod(end + 1, nullptr) : -1.0;
    }
    return -1.0;
}

}  // namespace

double stationVerdictPlantedBackS(double out_s, double back_tow) {
    if (back_tow < 0.0 || out_s < 0.0) return -1.0;
    const double out_tow = stationVerdictTowOf(out_s);
    const double ahead = back_tow >= out_tow ? back_tow - out_tow : back_tow + 604800.0 - out_tow;
    return out_s + ahead;
}

double stationVerdictPlantedBackOf(const std::vector<std::string>& plants, const std::string& name, double out_s) {
    if (out_s < 0.0) return -1.0;
    return stationVerdictPlantedBackS(out_s, plantedBackTow(plants, name, stationVerdictTowOf(out_s)));
}

namespace {

/// The median of @p v (the mean of the two middle values for an even count); 0 for none.
double medianOf(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 == 1 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

/// The out edge's report line and event, the same for every rule and a planted verdict; with the return armed,
/// a third out edge is final (Unstable).  @p value and @p bar are the event's value and threshold.
void writeOutEdge(StationVerdictCounters& c, NetworkRunTraces& traces, const GnssTime& time, bool topo, bool returns,
                  net::StationVerdictRecord& rec, const std::string& name, const std::string& how,
                  std::optional<double> value, std::optional<double> bar) {
    const double tow = time.tow;
    c.sv_report.push_back(fmt::format("OUT {} at tow {:.1f} ({}); its observations withheld from the next "
                                      "epoch {}", name, tow, how,
                                      returns ? fmt::format("until its return (out edge {})", rec.out_edges)
                                              : std::string("to the end of the run")));
    if (topo)
        traces.emitEvent(time, "TOPOLOGY", "sta_out", "", name, value, bar, "decouple",
                         returns ? fmt::format("{};return=after_proof;out_edge={}", how, rec.out_edges)
                                 : fmt::format("{};return=not_built", how));
    // A station out for the third time is not a still point: final, with no station-user (the way back may retry it).
    if (returns && rec.out_edges >= StationUserRule::kUnstableOutEdges) {
        rec.final_out = net::StationVerdictFinal::Unstable;
        ++c.sv_unstable;
        c.sv_report.push_back(fmt::format("UNSTABLE {} at tow {:.1f}: out {} times; out to the end of the run, or "
                                          "until its next retry while network.station_verdict_retry leaves it one",
                                          name, tow, rec.out_edges));
        if (topo)
            traces.emitEvent(time, "TOPOLOGY", "sta_unstable", "", name, static_cast<double>(rec.out_edges),
                             static_cast<double>(StationUserRule::kUnstableOutEdges), "stay_out",
                             fmt::format("adoptions={}", rec.adoptions));
    }
}

/// An out edge the earthquake response's shield withheld (network/qc/StationOpen.hpp): its event.
void outWithheld(NetworkRunTraces& traces, const GnssTime& time, bool topo, const std::string& name, const char* rule,
                 double value, double bar) {
    if (topo)
        traces.emitEvent(time, "TOPOLOGY", "sta_out_withheld", "", name, value, bar, "keep",
                         fmt::format("rule={};cause=station_open", rule));
}

/// The out edge of a window rule (rule K, the pull or rule V, named @p rule in the report): the station out by the
/// verdict's out edge.  Named by the pull after a return (adopted or at its held coordinate), a moving station: final,
/// with no second proof.  Named by rule K or rule V after a return at its held coordinate: final as well.  With the
/// way back armed a final station is tried again later (network/qc/StationWayBack.hpp).
void windowRuleOut(StationVerdictCounters& c, NetworkRunTraces& traces, const GnssTime& time, bool topo,
                   net::StationVerdictRecord& rec, const std::string& name, bool by_pull, const char* rule,
                   const std::string& how, double value, double bar) {
    rec.state = net::StationVerdictState::Out;
    rec.out_s = TimeUtils::continuousGpsSeconds(time);
    rec.out_t = 0.0;
    rec.gap_s = 0.0;
    rec.planted = false;
    rec.p_over = 0;
    ++rec.out_edges;
    writeOutEdge(c, traces, time, topo, true, rec, name, how, value, bar);
    if (rec.final_out != net::StationVerdictFinal::None) return;   // out for the third time
    // Named by the pull after a return: the constraint dragged in one direction against a coordinate just learned, a
    // station moving steadily.  A still station-user cannot prove a moving antenna (its adoption lags by construction),
    // so this out edge is final.
    if (by_pull && rec.returned_s >= 0.0) {
        rec.final_out = net::StationVerdictFinal::Unstable;
        ++c.sv_unstable;
        ++c.sv_p_moving;
        c.sv_report.push_back(fmt::format("UNSTABLE {} at tow {:.1f}: named by the pull after its return ({}): a "
                                          "moving station; out with no second proof, to the end of the run or until "
                                          "its next retry while network.station_verdict_retry leaves it one", name,
                                          time.tow, rec.returned_held ? "at its held coordinate" : "adopted"));
        if (topo)
            traces.emitEvent(time, "TOPOLOGY", "sta_unstable", "", name, value, bar, "stay_out",
                             fmt::format("reason=moving;rule=pull;returned={:.1f};returned_held={};out_edge={};"
                                         "adoptions={}", rec.returned_s, rec.returned_held ? 1 : 0, rec.out_edges,
                                         rec.adoptions));
        return;
    }
    // Named by rule K or rule V after a return at its held coordinate: the proof found no move, yet the fault is back.
    if (rec.returned_held) {
        rec.final_out = net::StationVerdictFinal::NamedAgain;
        ++c.sv_named_again;
        c.sv_report.push_back(fmt::format("NAMED AGAIN {} at tow {:.1f} by {}: named after its return at its held "
                                          "coordinate; out to the end of the run, or until its next retry while "
                                          "network.station_verdict_retry leaves it one", name, time.tow, rule));
        if (topo)
            traces.emitEvent(time, "TOPOLOGY", "sta_named_again", "", name, value, bar, "stay_out",
                             fmt::format("rule={};returned={:.1f};out_edge={};adoptions={}", rule, rec.returned_s,
                                         rec.out_edges, rec.adoptions));
    }
}

/// Rule K and the pull at one epoch (network.station_verdict_fraction, network.station_verdict_pull): an epoch of a
/// later window closes the open one (every station read by each rule that is on; a station named and still in, or
/// suspect, taken out by the verdict's out edge, rule K first), then this epoch's tally of the ring fix's rows and
/// its pulls go into the open window.
/// @param k_windows Rule K's read windows in a row at or over the bar that name a station
///                  (network.station_verdict_fraction_windows; 1: one window names).
/// @param pull_now This epoch's pull by station index (negative: not read); empty with the pull off.
/// @param enu_now  The carried offsets at those pulls (east, north, up; m).
/// @param shielded The stations the earthquake response shields this epoch (empty: none): read as any other, a naming
///                 does not take them out (withheld and counted).
void windowRulesEpoch(StationVerdictCounters& c, StationVerdictWindows& win, bool k_on, bool k_acts, int k_windows, bool p_on,
                      const std::vector<double>& pull_now, const std::vector<std::array<double, 3>>& enu_now,
                      const std::vector<bool>& shielded, net::StationTable& sta_rows,
                      const std::vector<NetStation>& stations, NetworkRunTraces& traces, const GnssTime& time,
                      bool topo) {
    using R = StationVerdictRule;
    using S = net::StationVerdictState;
    using F = net::StationVerdictFinal;
    const double now_s = time.week * 604800.0 + time.tow;
    if (win.t0_s < 0.0) win.t0_s = now_s;
    const long long w = static_cast<long long>(std::floor((now_s - win.t0_s) / R::kFractionWindowS + 1e-9));
    const std::size_t n = stations.size();
    if (win.open >= 0 && w > win.open) {
        std::vector<long long> rows(n, 0), fraction(n, 0), held(n, 0);
        std::vector<int> before(n, 0);
        for (std::size_t i = 0; i < n; ++i) {
            const net::StationVerdictRecord* rec =
                net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict);
            if (rec == nullptr) continue;
            rows[i] = rec->k_rows;
            fraction[i] = rec->k_fraction;
            held[i] = rec->k_held;
            before[i] = rec->k_present;
        }
        const bool fit_before = win.k_fit >= 0 && win.open - win.k_fit >= R::kFitWindowsBefore;
        const std::vector<StationFractionReading> rd =
            k_on ? stationVerdictFractionWindow(rows, fraction, before, fit_before)
                 : std::vector<StationFractionReading>(n);
        ++c.sv_windows;
        // Windows the network passed whole (no epoch in them) had no rows anywhere: every stretch starts again.
        const bool passed = w > win.open + 1;
        const auto windowTow = [&win](long long k) {   // the time of week window k starts at
            return std::fmod(win.t0_s + static_cast<double>(k) * R::kFractionWindowS, 604800.0);
        };
        const double start_tow = windowTow(win.open);
        if (k_on) {
            // Rule K's start: the first window it reads after the run's first epoch or a network-wide gap is said once,
            // the windows it reads no station in are counted; then this window's own fitness, for the windows after it.
            const long long n_read = std::count_if(rd.begin(), rd.end(), [](const auto& r) { return r.read; });
            if (n_read == 0) {
                ++c.sv_k_blind_windows;
            } else if (win.k_first_read < 0) {
                win.k_first_read = win.open;
                ++c.sv_k_begins;
                const double blind_s = static_cast<double>(win.open) * R::kFractionWindowS;
                c.sv_report.push_back(fmt::format("RULE K READS from the window at tow {:.1f} ({} station(s)), {:.0f} "
                                                  "min after the start at tow {:.1f}; the network fit from the window "
                                                  "at tow {:.1f}", start_tow, n_read, blind_s / 60.0, windowTow(0),
                                                  windowTow(win.k_fit)));
                if (topo)
                    traces.emitEvent(time, "TOPOLOGY", "verdict_k_reads", "", "", blind_s, std::nullopt, "read",
                                     fmt::format("start={:.1f};fit_window={:.1f};first_window={:.1f};stations={}",
                                                 windowTow(0), windowTow(win.k_fit), start_tow, n_read));
            }
            if (win.k_fit < 0 && stationVerdictNetworkFit(rows, fraction, held).fit) win.k_fit = win.open;
            if (passed) win.k_fit = win.k_first_read = -1;
        }
        for (std::size_t i = 0; i < n; ++i) {
            net::StationVerdictRecord& rec = net::put(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict);
            const std::string& name = stations[i].name;
            // Rule K's reading.
            const StationFractionReading& r = rd[i];
            bool k_named = false;
            int k_over_named = 0;   // the count at a naming, for its report
            if (k_on) {
                rec.k_rows = 0;
                rec.k_fraction = 0;
                rec.k_held = 0;
                rec.k_present = r.present && !passed ? rec.k_present + 1 : 0;
                if (r.present && !r.read) {
                    ++c.sv_k_not_read;
                    if (before[i] >= R::kFractionFirstWindows) ++c.sv_k_not_fit;
                }
                if (r.read) {
                    ++c.sv_k_read;
                    if (rec.k_max_tow < 0.0 || r.signal > rec.k_max_signal) {
                        rec.k_max_signal = r.signal;
                        rec.k_max_tow = time.tow;
                    }
                }
                // Read windows in a row at or over the bar; any other window starts the count again.
                rec.k_over = r.read && r.named ? rec.k_over + 1 : 0;
                k_named = rec.k_over >= k_windows;
                k_over_named = rec.k_over;
                if (passed) rec.k_over = 0;
            }
            // The pull's reading.
            StationPullReading pr;
            const double p_max = rec.p_window_max;
            const std::array<double, 3> p_enu = rec.p_window_enu;
            if (p_on) {
                pr = stationVerdictPullClose(rec.p_over, p_max, p_enu);
                if (pr.read) {
                    ++c.sv_p_read;
                    if (pr.under_floor) ++c.sv_p_under_floor;
                    if (rec.p_max_tow < 0.0 || p_max > rec.p_max_signal) {
                        rec.p_max_signal = p_max;
                        rec.p_max_tow = time.tow;
                    }
                }
                rec.p_over = passed ? 0 : pr.over;
                rec.p_window_max = -1.0;
            }
            const bool shield = i < shielded.size() && shielded[i];
            if (k_named && !k_acts) {
                rec.k_over = 0;
                ++c.ask.k_not_acting;   // the question stands for rule K's out edge (network.station_verdict_ask)
            } else if (k_named) {
                rec.k_over = 0;
                if (rec.state == S::Out || rec.final_out != F::None) {
                    ++c.sv_k_named_not_in;   // out by rule F at this epoch: its edge is written already
                } else if (shield) {
                    ++c.sv_open_withheld_k;
                    outWithheld(traces, time, topo, name, "K", r.signal, R::kFractionBar);
                } else {
                    ++c.sv_k_out;
                    windowRuleOut(c, traces, time, topo, rec, name, /*by_pull=*/false, "rule K",
                                  fmt::format("rule K: share {:.4f} refused for fraction less the median {:.4f} = "
                                              "{:.4f} (at or over {:g}) in the window from tow {:.1f}, its window {} "
                                              "of rows in a row{}", r.share, r.share - r.signal, r.signal,
                                              R::kFractionBar, start_tow, before[i] + 1,
                                              k_windows > 1 ? fmt::format(", its window {} in a row at or over",
                                                                          k_over_named)
                                                            : std::string()),
                                  r.signal, R::kFractionBar);
                }
            }
            if (pr.named) {
                if (rec.state == S::Out || rec.final_out != F::None) {
                    ++c.sv_p_named_not_in;   // out by rule F at this epoch or by rule K at this close
                } else if (shield) {
                    ++c.sv_open_withheld_p;
                    rec.p_over = 0;   // its windows in a row start again, as at an out edge
                    outWithheld(traces, time, topo, name, "pull", p_max, R::kPullBar);
                } else {
                    ++c.sv_p_out;
                    windowRuleOut(c, traces, time, topo, rec, name, /*by_pull=*/true, "the pull",
                                  fmt::format("the pull: carried position offset over its birth sigma {:.2f} (at or "
                                              "over {:g}) in the window from tow {:.1f}, its window {} in a row at "
                                              "or over beyond the floors of moved ({:g} m horizontal or {:g} m up); "
                                              "offset E {:.4f} N {:.4f} U {:.4f} m", p_max, R::kPullBar,
                                              start_tow, pr.over, StationUserRule::kFloorHM,
                                              StationUserRule::kFloorUM, p_enu[0], p_enu[1], p_enu[2]),
                                  p_max, R::kPullBar);
                }
            }
        }
    }
    win.open = w;
    if (k_on) {
        for (std::size_t i = 0; i < c.sv_k_epoch_rows.size() && i < n; ++i) {
            if (c.sv_k_epoch_rows[i] <= 0) continue;
            net::StationVerdictRecord& rec = net::put(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict);
            rec.k_rows += c.sv_k_epoch_rows[i];
            rec.k_fraction += c.sv_k_epoch_fraction[i];
            rec.k_held += c.sv_k_epoch_held[i];
        }
        std::fill(c.sv_k_epoch_rows.begin(), c.sv_k_epoch_rows.end(), 0);
        std::fill(c.sv_k_epoch_fraction.begin(), c.sv_k_epoch_fraction.end(), 0);
        std::fill(c.sv_k_epoch_held.begin(), c.sv_k_epoch_held.end(), 0);
    }
    if (p_on) {
        for (std::size_t i = 0; i < pull_now.size() && i < n; ++i) {
            if (pull_now[i] < 0.0) continue;
            net::StationVerdictRecord& rec = net::put(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict);
            if (pull_now[i] > rec.p_window_max) {
                rec.p_window_max = pull_now[i];
                rec.p_window_enu = enu_now[i];
            }
        }
    }
}

/// Rule V at one epoch (network.station_verdict_variance): each window the network variance ratio closed at this epoch
/// (networkPostfitSigma0, which runs before the verdict) read for its station; a station named and still in, or
/// suspect, taken out by the verdict's out edge.  Then a station out has its open window dropped (rows from before
/// its out edge are never read) and its count started again.
/// @param shielded The stations the earthquake response shields this epoch (empty: none).
void varianceRuleEpoch(StationVerdictCounters& c, const std::vector<bool>& shielded, net::StationTable& sta_rows,
                       const std::vector<NetStation>& stations, NetworkRunTraces& traces, const GnssTime& time,
                       bool topo) {
    using R = StationVerdictRule;
    using S = net::StationVerdictState;
    using F = net::StationVerdictFinal;
    for (std::size_t i = 0; i < stations.size() && i < c.sv_nv.size(); ++i) {
        StationNetVar& s = c.sv_nv[i];
        net::StationVerdictRecord& rec = net::put(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict);
        const std::string& name = stations[i].name;
        if (s.closed_now) {
            s.closed_now = false;
            const StationNetVarWindow& w = s.closed;
            const StationVarianceReading r = stationVerdictVarianceClose(rec, w, time.tow);
            if (r.read) ++c.sv_v_read;
            if (r.both) ++c.sv_v_both;
            if (r.named) {
                const double start_tow = std::fmod(c.sv_nv_t0 + static_cast<double>(w.window) * R::kNetVarWindowS,
                                                   604800.0);
                if (rec.state == S::Out || rec.final_out != F::None) {
                    ++c.sv_v_named_not_in;   // out by rule F, rule K or the pull at this epoch
                } else if (i < shielded.size() && shielded[i]) {
                    ++c.sv_open_withheld_v;
                    outWithheld(traces, time, topo, name, "V", r.signal, 1.0);
                } else {
                    ++c.sv_v_out;
                    windowRuleOut(c, traces, time, topo, rec, name, /*by_pull=*/false, "rule V",
                                  fmt::format("rule V: phase ratio {:.2f} and code ratio {:.2f} over the station's "
                                              "reference (at or over {:g} and {:g}) in the window from tow {:.1f}, its "
                                              "window {} in a row at both", w.ratio_phase, w.ratio_code,
                                              R::kVarPhaseBar, R::kVarCodeBar, start_tow, r.over),
                                  r.signal, 1.0);
                }
            }
        }
        if (rec.state == S::Out || rec.final_out != F::None) {
            if (s.window >= 0) {
                s.window = -1;
                s.code_z2 = s.phase_z2 = 0.0;
                s.code_n = s.phase_n = 0;
                ++c.sv_v_dropped;
            }
            rec.v_over = 0;
            rec.v_last_window = -1;
        }
    }
}

}  // namespace

StationVarianceReading stationVerdictVarianceClose(net::StationVerdictRecord& rec, const StationNetVarWindow& w,
                                                   double now_tow) {
    using R = StationVerdictRule;
    StationVarianceReading r;
    r.read = w.read;
    if (!r.read) {
        rec.v_over = 0;
        rec.v_last_window = -1;
        return r;
    }
    r.signal = std::min(w.ratio_phase / R::kVarPhaseBar, w.ratio_code / R::kVarCodeBar);
    if (rec.v_max_tow < 0.0 || r.signal > rec.v_max_signal) {
        rec.v_max_signal = r.signal;
        rec.v_max_tow = now_tow;
    }
    r.both = w.ratio_phase >= R::kVarPhaseBar && w.ratio_code >= R::kVarCodeBar;
    if (!r.both) {
        rec.v_over = 0;
        rec.v_last_window = -1;
        return r;
    }
    rec.v_over = rec.v_last_window >= 0 && w.window == rec.v_last_window + 1 ? rec.v_over + 1 : 1;
    rec.v_last_window = w.window;
    r.over = rec.v_over;
    r.named = rec.v_over >= R::kVarWindows;
    if (r.named) {
        rec.v_over = 0;
        rec.v_last_window = -1;
    }
    return r;
}

void stationVerdictVarianceRestartReference(StationVerdictCounters& c, net::StationVerdictRecord& rec, int station) {
    rec.v_over = 0;
    rec.v_last_window = -1;
    ++c.sv_v_ref_restarts;
    if (station < 0 || static_cast<std::size_t>(station) >= c.sv_nv.size()) return;
    StationNetVar& s = c.sv_nv[static_cast<std::size_t>(station)];
    s.base_code.clear();
    s.base_phase.clear();
    s.window = -1;
    s.code_z2 = s.phase_z2 = 0.0;
    s.code_n = s.phase_n = 0;
    s.closed_now = false;
}

bool stationVerdictReads(const net::StationVerdictRecord& r, const StationVerdictInput& in) {
    return r.state != net::StationVerdictState::Out && (r.calibrated || (in.swept && in.calibrated)) && r.first_swept_s >= 0.0
        && in.now_s >= r.first_swept_s + StationVerdictRule::kStationGuardS;
}

StationVerdictEdges stationVerdictStep(net::StationVerdictRecord& r, const StationVerdictInput& in) {
    using S = net::StationVerdictState;
    using R = StationVerdictRule;
    StationVerdictEdges e;
    if (r.state == S::Out) return e;   // the return edge is the station-user's (network/qc/StationReturn.cpp)
    if (in.swept) {
        if (r.first_swept_s < 0.0) r.first_swept_s = in.now_s;
        if (in.calibrated) r.calibrated = true;
    }
    if (in.planted) {
        r.state = S::Out;
        r.out_s = in.now_s;
        r.out_t = 0.0;
        r.gap_s = 0.0;
        r.planted = true;
        r.planted_back_s = in.planted_back_s;
        ++r.out_edges;
        e.out = true;
        return e;
    }
    // The guard: nothing is read before the screen is calibrated for the station, nor in its first sweeps.
    const bool readable = stationVerdictReads(r, in);
    const bool named = in.prominence && *in.prominence > R::kSuspectProminence;
    const bool over_t = in.swept && in.calibrated && in.t > R::kOutT;
    if (!readable) {
        e.guarded = named || over_t;
        return e;
    }
    // The clearing first: a naming at this epoch opens a new episode rather than extending a stale one.
    if (r.state == S::Suspect && in.now_s - r.last_named_s >= R::kClearQuietS) {
        r.state = S::In;
        r.chronic_reported = false;
        e.cleared = true;
    }
    if (named) {
        e.named = true;
        if (r.state != S::Suspect) {
            r.state = S::Suspect;
            r.suspect_since_s = in.now_s;
            e.suspect = true;
        }
        r.last_named_s = in.now_s;
        r.last_prominence = *in.prominence;
        if (!r.chronic_reported && in.now_s - r.suspect_since_s > R::kChronicS) {
            r.chronic_reported = true;
            e.chronic = true;
        }
    }
    if (r.state == S::Suspect && over_t && in.out_withheld) {
        e.out_withheld = true;   // the earthquake response's shield: the station stays suspect
        return e;
    }
    if (r.state == S::Suspect && over_t) {
        r.state = S::Out;
        r.out_s = in.now_s;
        r.out_t = in.t;
        r.gap_s = 0.0;
        ++r.out_edges;
        e.out = true;
    }
    return e;
}

bool stationVerdictRestart(net::StationVerdictRecord& r) {
    if (r.state == net::StationVerdictState::Out) return false;   // out stays out; its station-user goes on
    const bool was_suspect = r.state == net::StationVerdictState::Suspect;
    r.state = net::StationVerdictState::In;
    r.first_swept_s = -1.0;   // rule F's guard runs anew from the station's first sweep after the gap
    r.suspect_since_s = -1.0;
    r.last_named_s = -1.0;
    r.chronic_reported = false;
    r.k_rows = 0;
    r.k_fraction = 0;
    r.k_held = 0;
    r.k_present = 0;
    r.k_over = 0;
    r.p_window_max = -1.0;
    r.p_over = 0;
    r.v_over = 0;
    r.v_last_window = -1;
    return was_suspect;
}

void stationVerdictNetVarianceRestart(StationVerdictCounters& c) {
    for (StationNetVar& s : c.sv_nv) {
        if (s.window >= 0 && (s.code_n > 0 || s.phase_n > 0)) ++c.sv_restart_nv_dropped;
        s.window = -1;
        s.code_z2 = s.phase_z2 = 0.0;
        s.code_n = s.phase_n = 0;
        s.closed_now = false;
    }
}

void stationVerdictReturned(net::StationVerdictRecord& r, double now_s) {
    r.state = net::StationVerdictState::In;
    r.return_pending = true;
    r.returned_s = now_s;
    r.first_swept_s = -1.0;   // the guard starts again from the station's first sweep back
    r.suspect_since_s = -1.0;
    r.last_named_s = -1.0;
    r.chronic_reported = false;
    r.planted = false;
    r.planted_back_s = -1.0;
}

bool stationVerdictPullRestart(net::StationVerdictRecord& r) {
    const bool had = r.p_over > 0 || r.p_window_max >= 0.0;
    r.p_window_max = -1.0;
    r.p_window_enu = {0.0, 0.0, 0.0};
    r.p_over = 0;
    return had;
}

std::vector<StationFractionReading> stationVerdictFractionWindow(const std::vector<long long>& rows,
                                                                 const std::vector<long long>& fraction,
                                                                 const std::vector<int>& present_before,
                                                                 bool fit_before) {
    using R = StationVerdictRule;
    std::vector<StationFractionReading> out(rows.size());
    std::vector<double> shares;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i] <= 0) continue;
        out[i].present = true;
        out[i].share = static_cast<double>(i < fraction.size() ? fraction[i] : 0) / static_cast<double>(rows[i]);
        shares.push_back(out[i].share);
    }
    const double med = medianOf(shares);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        StationFractionReading& r = out[i];
        if (!r.present) continue;
        r.signal = r.share - med;
        r.read = fit_before && i < present_before.size() && present_before[i] >= R::kFractionFirstWindows;
        r.named = r.read && r.signal >= R::kFractionBar;
    }
    return out;
}

StationNetworkFit stationVerdictNetworkFit(const std::vector<long long>& rows, const std::vector<long long>& fraction,
                                           const std::vector<long long>& held) {
    std::vector<double> refused_share, held_share;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i] <= 0) continue;
        const double n = static_cast<double>(rows[i]);
        refused_share.push_back(static_cast<double>(i < fraction.size() ? fraction[i] : 0) / n);
        held_share.push_back(static_cast<double>(i < held.size() ? held[i] : 0) / n);
    }
    StationNetworkFit f;
    if (refused_share.empty()) return f;
    f.share = medianOf(refused_share);
    f.held = medianOf(held_share);
    f.fit = f.share == 0.0 && f.held >= StationVerdictRule::kFitHeldShare;
    return f;
}

StationPullReading stationVerdictPullClose(int over_before, double window_max, const std::array<double, 3>& offset_enu) {
    StationPullReading r;
    r.read = window_max >= 0.0;
    const bool at_bar = r.read && window_max >= StationVerdictRule::kPullBar;
    // The return's floors of "moved": a bar in sigmas alone names a healthy station under a tight prior.
    const bool moved =
        stationPastMovedFloors(std::hypot(offset_enu[0], offset_enu[1]), std::abs(offset_enu[2])).any();
    r.under_floor = at_bar && !moved;
    r.over = at_bar && moved ? over_before + 1 : 0;
    r.named = r.over >= StationVerdictRule::kPullWindows;
    return r;
}

void stationVerdictTallyLink(StationVerdictCounters& c, int station, bool fraction, bool held) {
    if (station < 0) return;
    const std::size_t i = static_cast<std::size_t>(station);
    if (c.sv_k_epoch_rows.size() <= i) {
        c.sv_k_epoch_rows.resize(i + 1, 0);
        c.sv_k_epoch_fraction.resize(i + 1, 0);
        c.sv_k_epoch_held.resize(i + 1, 0);
    }
    ++c.sv_k_epoch_rows[i];
    if (fraction) ++c.sv_k_epoch_fraction[i];
    if (held) ++c.sv_k_epoch_held[i];
}

namespace {

/// Closes a station's open window: its means, then into the reference or read against it.
StationNetVarWindow closeNetVarWindow(StationVerdictCounters& c, StationNetVar& s) {
    using R = StationVerdictRule;
    StationNetVarWindow w;
    w.window = s.window;
    w.code_n = s.code_n;
    w.phase_n = s.phase_n;
    w.code = s.code_n > 0 ? s.code_z2 / static_cast<double>(s.code_n) : 0.0;
    w.phase = s.phase_n > 0 ? s.phase_z2 / static_cast<double>(s.phase_n) : 0.0;
    const bool code_ref = static_cast<int>(s.base_code.size()) < R::kNetVarBaseWindows;
    const bool phase_ref = static_cast<int>(s.base_phase.size()) < R::kNetVarBaseWindows;
    if (code_ref && s.code_n > 0) s.base_code.push_back(w.code);
    if (phase_ref && s.phase_n > 0) s.base_phase.push_back(w.phase);
    if (code_ref || phase_ref) return w;   // a reference window: not read
    w.base_code = medianOf(s.base_code);
    w.base_phase = medianOf(s.base_phase);
    if (w.base_code > 0.0 && s.code_n > 0) w.ratio_code = w.code / w.base_code;
    if (w.base_phase > 0.0 && s.phase_n > 0) w.ratio_phase = w.phase / w.base_phase;
    w.read = true;
    ++s.windows_read;
    ++c.sv_nv_windows;
    s.max_code = std::max(s.max_code, w.ratio_code);
    if (w.ratio_phase > s.max_phase) {
        s.max_phase = w.ratio_phase;
        s.max_phase_window = w.window;
    }
    if (w.ratio_phase >= R::kNetVarPhaseBar) {
        ++s.over;
        ++c.sv_nv_over;
    }
    return w;
}

}  // namespace

std::optional<StationNetVarWindow> stationVerdictNetVarianceEpoch(StationVerdictCounters& c, int station,
                                                                  int n_stations, double now_s, double code_z2,
                                                                  long long code_n, double phase_z2,
                                                                  long long phase_n) {
    if (station < 0 || station >= n_stations || (code_n <= 0 && phase_n <= 0)) return std::nullopt;
    if (c.sv_nv_t0 < 0.0) c.sv_nv_t0 = now_s;
    if (static_cast<int>(c.sv_nv.size()) < n_stations) c.sv_nv.resize(static_cast<std::size_t>(n_stations));
    StationNetVar& s = c.sv_nv[static_cast<std::size_t>(station)];
    const int w = static_cast<int>(std::floor((now_s - c.sv_nv_t0) / StationVerdictRule::kNetVarWindowS));
    std::optional<StationNetVarWindow> closed;
    if (w != s.window) {
        if (s.window >= 0 && (s.code_n > 0 || s.phase_n > 0)) {
            closed = closeNetVarWindow(c, s);
            s.closed = *closed;   // rule V reads it at this epoch (network.station_verdict_variance)
            s.closed_now = true;
        }
        s.window = w;
        s.code_z2 = s.phase_z2 = 0.0;
        s.code_n = s.phase_n = 0;
    }
    s.code_z2 += code_z2;
    s.code_n += code_n;
    s.phase_z2 += phase_z2;
    s.phase_n += phase_n;
    return closed;
}

void networkStationVerdict(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_verdict) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const std::vector<std::pair<int, double>>& prominence = ep.solve.handoff.station_prominence;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const NetworkEstimator::Datum& shared_datum = ep.solve.plan.shared_datum;
    const double dt_s = ep.clock.dt;
    const std::vector<CongruenceHit>& cg_hits = ep.events.census.cg_hits;
    const NetworkConfig& nc = run.config.getNetworkConfig();
    const double pl_now_s = ep.clock.pl_now_s;   // continuous GPS seconds: the position prior's clock (the pull)
    // ---- End of the bindings ----
    StationVerdictCounters& c = ctx.counters;
    const double tow = se.time.tow;
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);   // the verdict's clock
    const bool topo = nc.trace_topology;
    // The first epoch after a warm resume that put the verdict's states back from a state without its windows (line VN):
    // the evidence of rule K, the pull and rule V starts again here and the first windows are not read.  Said once and counted.
    if (c.sv_last_s < 0.0 && ctx.counters.station_memory_verdicts_restored > 0) {
        c.sv_resumed = true;
        if (topo)
            traces.emitEvent(se.time, "TOPOLOGY", "verdict_windows_restarted", "", "",
                             static_cast<double>(ctx.counters.station_memory_verdicts_restored), std::nullopt, "restart",
                             "a warm resume: the windows of rule K, the pull and rule V start again");
    }
    const double gap = stationVerdictGapS(c, now_s);   // since the last epoch the verdict read
    c.sv_last_s = now_s;
    // A network-wide gap is a start for the verdict: every station re-couples at once when the network's epochs
    // resume, which is not a station fault.  Each station not out starts as at the run's first epoch, with the windows
    // of rule K and the pull; a station out stays out (its settle limit does not count the gap: networkStationReturn).
    if (stationVerdictRestartDue(gap)) {
        long long cleared = 0, out_kept = 0;
        for (std::size_t i = 0; i < stations.size(); ++i) {
            if (net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict) == nullptr) continue;
            net::StationVerdictRecord& rec = net::put(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict);
            if (rec.state == net::StationVerdictState::Out) {
                ++out_kept;
                continue;
            }
            const double since_s = rec.suspect_since_s, last_s = rec.last_named_s;
            if (!stationVerdictRestart(rec)) continue;
            ++cleared;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_cleared", "", stations[i].name, std::nullopt, std::nullopt,
                                 "recouple",
                                 fmt::format("suspect_since={:.1f};last_named={:.1f};cause=verdict_restart",
                                             stationVerdictTowOf(since_s), stationVerdictTowOf(last_s)));
        }
        const StationVerdictWindows& ended = ctx.carry.verdict_windows;
        if (ctx.knobs.station_verdict_fraction && ended.t0_s >= 0.0 && ended.k_first_read < 0) ++c.sv_k_starts_unread;
        ctx.carry.verdict_windows = StationVerdictWindows{};   // rule K's and the pull's windows start at this epoch
        ctx.carry.station_ask.window.clear();   // the count behind a question as well; this epoch's rows are kept
        ctx.carry.station_ask.epochs = 0;
        ctx.carry.station_ask.open = -1;
        ctx.carry.station_ask.restart = true;   // the questions end (network/qc/StationAsk.hpp)
        ++c.sv_restarts;
        c.sv_restart_max_gap_s = std::max(c.sv_restart_max_gap_s, gap);
        c.sv_restart_cleared += cleared;
        c.sv_restart_out_kept += out_kept;
        c.sv_report.push_back(fmt::format("RESTART at tow {:.1f}: the network's epochs resumed after {:.0f} s; every "
                                          "station's evidence starts again ({} suspect cleared, {} out kept out)",
                                          tow, gap, cleared, out_kept));
        if (topo)
            traces.emitEvent(se.time, "TOPOLOGY", "verdict_restart", "", "", gap, StationVerdictRule::kStationGuardS,
                             "restart", fmt::format("gap_s={:.0f};suspect_cleared={};out_kept={}", gap, cleared,
                                                    out_kept));
    }
    const std::map<int, double> prom_of(prominence.begin(), prominence.end());
    std::map<int, const CongruenceHit*> hit_of;
    for (const CongruenceHit& h : cg_hits)
        if (h.station >= 0 && !h.null_geom) hit_of[h.station] = &h;
    // The earthquake response's shield: a station whose opening by the response started less than an hour ago,
    // whatever its state, is read as any other, rule F's suspect state and its bar included, but no rule takes it
    // out: each out edge is withheld and counted (network/qc/StationOpen.hpp).  An operator's plant goes through and
    // closes the opening.  An out station is not shielded (its data are withheld).
    std::vector<bool> shielded;
    if (ctx.knobs.station_open) {
        shielded.assign(stations.size(), false);
        for (std::size_t i = 0; i < stations.size(); ++i) {
            const int si = static_cast<int>(i);
            const net::StationPositionCarry* pc = net::get(sta_rows, StationId{si}, &net::StationState::pos);
            net::StationVerdictRecord* rec = &net::put(sta_rows, StationId{si}, &net::StationState::verdict);
            shielded[i] = rec->state != net::StationVerdictState::Out && stationOpenShields(ctx.knobs, pc, pl_now_s);
            if (shielded[i] && !rec->open_shielded) ++c.sv_open_shield_starts;
            rec->open_shielded = shielded[i];
        }
    }
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int si = static_cast<int>(i);
        const std::string& name = stations[i].name;
        const bool shield = i < shielded.size() && shielded[i];
        if (shield) ++c.sv_open_shielded;
        StationVerdictInput in;
        in.now_s = now_s;
        if (const auto p = prom_of.find(si); p != prom_of.end()) in.prominence = p->second;
        if (const auto h = hit_of.find(si); h != hit_of.end()) {
            in.swept = true;
            in.calibrated = !h->second->raw_formal;
            in.t = h->second->t;
        }
        in.planted = plantedAt(nc.station_verdict_plant, name, tow);
        in.out_withheld = shield;
        if (in.planted)
            in.planted_back_s = stationVerdictPlantedBackOf(nc.station_verdict_plant, name, now_s);
        net::StationVerdictRecord& rec = net::put(sta_rows, StationId{si}, &net::StationState::verdict);
        // Over the bar a station stands far from the others.  With the misfit test it is named only if its phases misfit beyond
        // their stated noise.
        if (ctx.knobs.station_misfit_test && in.prominence && *in.prominence > StationVerdictRule::kSuspectProminence && stationVerdictReads(rec, in)) {
            const StationPhaseMisfit m = networkRaimStationMisfit(run, ep, est_index_of, x_s, shared_datum, si);
            const double level = stationMisfitLevel(stationMoveLevel(ctx.knobs.open_move_false_per_day, dt_s, /*readings=*/1),
                                                    static_cast<int>(prominence.size()), /*group_min=*/1);
            double needed = 0.0;
            if (!stationMisfitStands(m, level, &needed)) {
                ++c.sv_fit;
                if (topo)
                    traces.emitEvent(se.time, "TOPOLOGY", "sta_fits", "", name, m.misfit, needed, "none",
                                     fmt::format("prominence={:.1f};redundancy={:.3g};level={:.3g}", *in.prominence,
                                                 m.redundancy, level));
                in.prominence.reset();
            }
        }
        const StationVerdictEdges e = stationVerdictStep(rec, in);
        if (e.guarded) ++c.sv_guarded;
        if (e.out_withheld) {
            ++c.sv_open_withheld_f;
            outWithheld(traces, se.time, topo, name, "F", in.t, StationVerdictRule::kOutT);
        }
        // The operator's out outranks the shield: the station is out, its opening closed with the epoch's other out
        // edges (the end of this seam).
        if (e.out && rec.planted && shield) ++c.sv_open_plant_closed;
        if (e.named) ++c.sv_namings;
        if (e.cleared) {
            ++c.sv_cleared;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_cleared", "", name, std::nullopt, std::nullopt, "recouple",
                                 fmt::format("suspect_since={:.1f};last_named={:.1f}",
                                             stationVerdictTowOf(rec.suspect_since_s),
                                             stationVerdictTowOf(rec.last_named_s)));
        }
        if (e.suspect) {
            ++c.sv_suspect_episodes;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_suspect", "", name, rec.last_prominence,
                                 StationVerdictRule::kSuspectProminence, "bar_roles",
                                 "barred as datum receiver and satellite host from the next epoch; data kept");
        }
        if (e.chronic) {
            ++c.sv_chronic;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_chronic", "", name, now_s - rec.suspect_since_s,
                                 StationVerdictRule::kChronicS, "report",
                                 fmt::format("suspect_since={:.1f};prominence={:.1f}",
                                             stationVerdictTowOf(rec.suspect_since_s), rec.last_prominence));
        }
        if (e.out) {
            if (rec.planted) ++c.sv_out_planted;
            else ++c.sv_out;
            const std::string how = rec.planted
                ? std::string("planted")
                : fmt::format("rule: t={:.2f} (over {:g}), prominence {:.1f} (over {:g}), suspect since {:.1f}", rec.out_t,
                              StationVerdictRule::kOutT, rec.last_prominence, StationVerdictRule::kSuspectProminence,
                              stationVerdictTowOf(rec.suspect_since_s));
            writeOutEdge(c, traces, se.time, topo, ctx.knobs.station_verdict_return, rec, name, how,
                         rec.planted ? std::optional<double>() : std::optional<double>(rec.out_t),
                         rec.planted ? std::optional<double>() : std::optional<double>(StationVerdictRule::kOutT));
        }
    }
    // The pull: each station's carried position over its birth sigma, as the position prior gives it, read while the
    // station is in (or suspect), the prior says it is readable, and past its first hour after a re-birth.
    const bool p_on = ctx.knobs.station_verdict_pull && ctx.knobs.pos_prior_on;
    std::vector<double> pull_now;
    std::vector<std::array<double, 3>> enu_now;
    if (p_on) {
        pull_now.assign(stations.size(), -1.0);
        enu_now.assign(stations.size(), {0.0, 0.0, 0.0});
        for (std::size_t i = 0; i < stations.size(); ++i) {
            const int si = static_cast<int>(i);
            const net::StationVerdictRecord* rec = net::get(sta_rows, StationId{si}, &net::StationState::verdict);
            if (rec == nullptr || rec->state == net::StationVerdictState::Out
                || rec->final_out != net::StationVerdictFinal::None || rec->return_pending)
                continue;
            const StationPositionPull pp = stationPositionPullOf(ctx, si, stations[i].name, pl_now_s);
            if (!pp.readable) continue;
            if (pp.reborn && pp.since_birth_s >= 0.0 && pp.since_birth_s < StationVerdictRule::kPullRejoinS) {
                ++c.sv_p_rejoin;
                continue;
            }
            pull_now[i] = pp.pull;
            enu_now[i] = pp.offset_enu;
        }
    }
    if (ctx.knobs.station_verdict_fraction || p_on)
        windowRulesEpoch(c, ctx.carry.verdict_windows, ctx.knobs.station_verdict_fraction,
                         ctx.knobs.station_ask == StationAskForm::Off, ctx.knobs.station_verdict_fraction_windows, p_on, pull_now, enu_now, shielded,
                         sta_rows, stations, traces, se.time, topo);
    stationAskWindow(run, ep, shielded);   // the count behind a question, on the window just closed; inert when off
    if (ctx.knobs.station_verdict_variance) varianceRuleEpoch(c, shielded, sta_rows, stations, traces, se.time, topo);
    // The earthquake response: an out edge of this epoch, by any rule or a plant, closes the station's opening that
    // stands (network/qc/StationOpen.hpp).  The shield withholds every out edge but a plant's for an hour from the
    // opening's start, so a rule's out edge reaches an opening only after that hour.
    if (ctx.knobs.station_open)
        for (std::size_t i = 0; i < stations.size(); ++i) {
            const int si = static_cast<int>(i);
            const net::StationVerdictRecord* rec = net::get(sta_rows, StationId{si}, &net::StationState::verdict);
            if (rec != nullptr && rec->state == net::StationVerdictState::Out && std::abs(rec->out_s - now_s) < 1e-6)
                stationOpenCloseByVerdict(run, se.time, si, pl_now_s, rec->planted);
        }
}

const SyncedEpoch& networkStationVerdictWithhold(NetworkRun& run, const SyncedEpoch& se_in, SyncedEpoch& scratch,
                                                 std::map<std::string, std::vector<RinexObservation>>& withheld) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_verdict) return se_in;
    // ---- From the run ----
    const net::StationTable& sta_rows = ctx.entities.stations;
    const std::vector<NetStation>& stations = run.setup.stations;
    // ---- End of the bindings ----
    StationVerdictCounters& c = ctx.counters;
    std::vector<const std::string*> out;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const net::StationVerdictRecord* rec =
            net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::verdict);
        if (rec != nullptr && rec->state == net::StationVerdictState::Out) out.push_back(&stations[i].name);
    }
    if (out.empty()) return se_in;
    scratch = se_in;
    for (const std::string* name : out) {
        const auto it = scratch.by_station.find(*name);
        if (it == scratch.by_station.end() || it->second.empty()) continue;
        ++c.sv_withheld_station_epochs;
        c.sv_withheld_records += static_cast<long long>(it->second.size());
        // The station-users read what the withhold takes out (network/qc/StationReturn.cpp).
        if (ctx.knobs.station_verdict_return) withheld[*name] = std::move(it->second);
        it->second.clear();
    }
    return scratch;
}

void stationVerdictOutByAnswer(NetworkRun& run, const GnssTime& time, int station, const std::string& how, double value,
                               double bar, const char* rule) {
    // ---- From the run ----
    net::StationTable& sta_rows = run.ctx.entities.stations;   // written: stations
    // ---- End of the bindings ----
    net::StationVerdictRecord& rec = net::put(sta_rows, StationId{station}, &net::StationState::verdict);
    windowRuleOut(run.ctx.counters, run.traces, time, run.config.getNetworkConfig().trace_topology, rec,
                  run.setup.stations[static_cast<std::size_t>(station)].name, /*by_pull=*/false, rule, how,
                  value, bar);
}

int networkStationVerdictRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_verdict) return 0;
    const StationVerdictCounters& c = ctx.counters;
    long long n_suspect = 0, n_out = 0;
    std::string out_now;
    for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
        const net::StationVerdictRecord* rec =
            net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
        if (rec == nullptr) continue;
        if (rec->state == net::StationVerdictState::Suspect) ++n_suspect;
        if (rec->state == net::StationVerdictState::Out) {
            ++n_out;
            out_now += (out_now.empty() ? "" : " ") + v.setup.stations[i].name;
        }
    }
    v.log->info("Network (station verdict): ARMED.  {} station-epoch(s) named by RAIM's attribution over a prominence "
                "of {:g} and read, {} named or swept over a bar and not read (before the congruence screen's "
                "calibration or in a station's first {:g} s of sweeps); {} suspect episode(s), {} cleared, {} reported "
                "chronic; {} station(s) out by the rule (t over {:g} while suspect), {} planted; the withhold removed {} "
                "station-epoch(s), {} observation record(s); the chain passed over a barred datum receiver in {} "
                "election(s) and dropped {} satellite host incumbenc(y/ies) at a barred station.  At the end: {} "
                "suspect, {} out{}{}.  {}  0 "
                "named with namings read is a network the rule found no station fault in; 0 namings read is inert "
                "wiring or a quiet network.",
                c.sv_namings, StationVerdictRule::kSuspectProminence, c.sv_guarded, StationVerdictRule::kStationGuardS,
                c.sv_suspect_episodes, c.sv_cleared,
                c.sv_chronic, c.sv_out, StationVerdictRule::kOutT, c.sv_out_planted, c.sv_withheld_station_epochs,
                c.sv_withheld_records, c.sv_root_barred, c.sv_host_barred, n_suspect, n_out,
                out_now.empty() ? "" : ": ", out_now,
                ctx.knobs.station_verdict_return
                    ? "The return is armed (network.station_verdict_return): its line follows."
                    : "The return is not armed (network.station_verdict_return): a station out stays out to the "
                      "end of the run.");
    if (ctx.knobs.station_misfit_test)
        v.log->info("Network (station verdict, rule F's misfit test): {} station-epoch(s) over the prominence bar were not "
                    "named: their phases fit their own stated noise.", c.sv_fit);
    if (ctx.knobs.station_open)
        v.log->info("Network (station verdict, the earthquake response's shield): {} station-epoch(s) shielded in the "
                    "hour from the response's opening of the station, in {} shield(s), "
                    "read as any other; out edges withheld: rule F {}, rule K {}, the pull {}, rule V {}; {} planted "
                    "out edge(s) through a shield (the opening closed).",
                    c.sv_open_shielded, c.sv_open_shield_starts, c.sv_open_withheld_f, c.sv_open_withheld_k,
                    c.sv_open_withheld_p, c.sv_open_withheld_v, c.sv_open_plant_closed);
    if (ctx.knobs.station_verdict_fraction) {
        // Rule K: its windows, its readings, its edges, and the stations with the largest signals read.
        std::vector<std::pair<double, std::size_t>> by_signal;
        for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
            const net::StationVerdictRecord* rec =
                net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
            if (rec != nullptr && rec->k_max_tow >= 0.0) by_signal.emplace_back(rec->k_max_signal, i);
        }
        std::sort(by_signal.begin(), by_signal.end(),
                  [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        std::string top;
        for (std::size_t k = 0; k < by_signal.size() && k < 6; ++k)
            top += fmt::format("{}{} {:.3f}", k ? ", " : "", v.setup.stations[by_signal[k].second].name,
                               by_signal[k].first);
        const StationVerdictWindows& win = ctx.carry.verdict_windows;
        v.log->info("Network (station verdict, rule K): ARMED (network.station_verdict_fraction).  {} window(s) of {:g} s "
                    "closed from tow {:.1f}; {} station-window(s) read, {} with rows not read: {} in a station's first {} "
                    "windows of rows in a row, {} past them with the network not fit yet (no earlier window with a median "
                    "share of 0 and half of the median station's rows held); {} named at or over {:g} (a share refused for fraction over the window's median share): {} "
                    "out edge(s), {} of a station already out; {} station(s) out to the end (or until a retry, "
                    "network.station_verdict_retry), named again by rule K or rule V "
                    "after a return at the held coordinate; {} return(s) antenna-like (an up-only offset, "
                    "not adopted).  Largest signals read: {}.  The window open at the run's end is not "
                    "read.  0 windows read is inert wiring (no ring fix rows).",
                    c.sv_windows, StationVerdictRule::kFractionWindowS,
                    win.t0_s < 0.0 ? -1.0 : std::fmod(win.t0_s, 604800.0), c.sv_k_read, c.sv_k_not_read,
                    c.sv_k_not_read - c.sv_k_not_fit, StationVerdictRule::kFractionFirstWindows, c.sv_k_not_fit, c.sv_k_out + c.sv_k_named_not_in,
                    StationVerdictRule::kFractionBar, c.sv_k_out, c.sv_k_named_not_in, c.sv_named_again,
                    c.sv_antenna_like, top.empty() ? std::string("none") : top);
        v.log->info("Network (station verdict, rule K): no station was read in {} of the {} window(s) closed ({:.0f} "
                    "minutes); it began to read {} time(s) (events verdict_k_reads), {} start(s) ended before it did"
                    "{}.  Rule F, rule V and the pull do not wait for it.",
                    c.sv_k_blind_windows, c.sv_windows,
                    static_cast<double>(c.sv_k_blind_windows) * StationVerdictRule::kFractionWindowS / 60.0,
                    c.sv_k_begins, c.sv_k_starts_unread,
                    win.t0_s >= 0.0 && win.k_first_read < 0 ? ", and at the run's end it still waited" : "");
        if (ctx.knobs.station_verdict_fraction_windows != 1)
            v.log->info("Network (station verdict, rule K): a station is named at or over the bar in {} read windows "
                        "in a row (network.station_verdict_fraction_windows).",
                        ctx.knobs.station_verdict_fraction_windows);
    }
    if (ctx.knobs.station_verdict_pull) {
        // The pull: its readings, its edges, and the stations with the largest pulls read.
        std::vector<std::pair<double, std::size_t>> by_pull;
        for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
            const net::StationVerdictRecord* rec =
                net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
            if (rec != nullptr && rec->p_max_tow >= 0.0) by_pull.emplace_back(rec->p_max_signal, i);
        }
        std::sort(by_pull.begin(), by_pull.end(),
                  [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        std::string top;
        for (std::size_t k = 0; k < by_pull.size() && k < 6; ++k)
            top += fmt::format("{}{} {:.2f}", k ? ", " : "", v.setup.stations[by_pull[k].second].name, by_pull[k].first);
        v.log->info("Network (station verdict, the pull): ARMED (network.station_verdict_pull).  {} window(s) of {:g} s "
                    "closed; {} station-window(s) read, {} of them at or over the bar with the offset within the "
                    "floors of moved (not counted), {} station-epoch(s) not read in a station's first {:g} s after "
                    "its position's re-birth; {} named (the carried position offset over its birth sigma at or over {:g}, "
                    "the offset beyond {:g} m horizontal or {:g} m up, in {} windows in a row): {} out edge(s), {} of a "
                    "station already out; {} of the out edges after a "
                    "return, final for the run or until a retry (network.station_verdict_retry): a moving "
                    "station (sta_unstable, reason moving); {} return(s) "
                    "antenna-like (an up-only offset, not adopted).  Largest pulls read: {}.  The window open at the run's end is not read.  0 "
                    "station-windows read is inert wiring (no carried position).",
                    c.sv_windows, StationVerdictRule::kFractionWindowS, c.sv_p_read, c.sv_p_under_floor,
                    c.sv_p_rejoin, StationVerdictRule::kPullRejoinS, c.sv_p_out + c.sv_p_named_not_in,
                    StationVerdictRule::kPullBar, StationUserRule::kFloorHM, StationUserRule::kFloorUM,
                    StationVerdictRule::kPullWindows, c.sv_p_out, c.sv_p_named_not_in, c.sv_p_moving,
                    c.sv_antenna_like, top.empty() ? std::string("none") : top);
    }
    {
        // The network variance ratio (measure only): the stations with the largest ratios.
        std::vector<std::pair<double, std::size_t>> by_phase, by_code;
        for (std::size_t i = 0; i < c.sv_nv.size() && i < v.setup.stations.size(); ++i) {
            if (c.sv_nv[i].windows_read == 0) continue;
            by_phase.emplace_back(c.sv_nv[i].max_phase, i);
            by_code.emplace_back(c.sv_nv[i].max_code, i);
        }
        auto top = [&](std::vector<std::pair<double, std::size_t>>& list) {
            std::sort(list.begin(), list.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
            std::string s;
            for (std::size_t k = 0; k < list.size() && k < 6; ++k)
                s += fmt::format("{}{} {:.2f}", k ? ", " : "", v.setup.stations[list[k].second].name, list[k].first);
            return s.empty() ? std::string("none") : s;
        };
        v.log->info("Network (station verdict, the network variance ratio: measure only): each station's mean w v^2 "
                    "in the network's post-fit rows by window of {:g} s, against the median of its own first {} "
                    "windows; {} station-window(s) read, {} with a phase ratio at or over {:g} (events sta_var_net); "
                    "largest phase ratios: {}; largest code ratios: {}.  It reads only with "
                    "network.trace_postfit_sigma0, network.trace_postfit_keyed or network.trace_postfit_rows on; "
                    "by itself it acts on nothing (rule V, network.station_verdict_variance, reads its windows).",
                    StationVerdictRule::kNetVarWindowS, StationVerdictRule::kNetVarBaseWindows, c.sv_nv_windows,
                    c.sv_nv_over, StationVerdictRule::kNetVarPhaseBar, top(by_phase), top(by_code));
    }
    if (ctx.knobs.station_verdict_variance) {
        // Rule V: its readings, its edges, and the stations with the largest readings.
        std::vector<std::pair<double, std::size_t>> by_signal;
        for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
            const net::StationVerdictRecord* rec =
                net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
            if (rec != nullptr && rec->v_max_tow >= 0.0) by_signal.emplace_back(rec->v_max_signal, i);
        }
        std::sort(by_signal.begin(), by_signal.end(),
                  [](const auto& a, const auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
        std::string top;
        for (std::size_t k = 0; k < by_signal.size() && k < 6; ++k)
            top += fmt::format("{}{} {:.2f}", k ? ", " : "", v.setup.stations[by_signal[k].second].name,
                               by_signal[k].first);
        v.log->info("Network (station verdict, rule V): ARMED (network.station_verdict_variance).  {} station-window(s) "
                    "of the network variance ratio read against a reference, {} at or over both bars (phase {:g} and "
                    "code {:g}); {} named ({} windows in a row): {} out edge(s), {} of a station already out; {} open "
                    "window(s) of a station out dropped; {} reference(s) started again at an adoption.  Largest "
                    "readings (min of phase / {:g} and code / {:g}): {}.  The window open at the run's end is not "
                    "read.  0 windows read is inert wiring (no post-fit rows).",
                    c.sv_v_read, c.sv_v_both, StationVerdictRule::kVarPhaseBar, StationVerdictRule::kVarCodeBar,
                    c.sv_v_out + c.sv_v_named_not_in, StationVerdictRule::kVarWindows, c.sv_v_out,
                    c.sv_v_named_not_in, c.sv_v_dropped, c.sv_v_ref_restarts, StationVerdictRule::kVarPhaseBar,
                    StationVerdictRule::kVarCodeBar, top.empty() ? std::string("none") : top);
    }
    // Only after a warm resume: the evidence the seam cost.
    if (c.sv_resumed)
        v.log->info("Network (station verdict, the warm resume): {} station state(s) put back; the windows of rule K, "
                    "the pull and rule V started again at the resume (event verdict_windows_restarted): {} "
                    "station-window(s) of rule K with rows not read while its first {} windows count anew.",
                    ctx.counters.station_memory_verdicts_restored, c.sv_k_not_read, StationVerdictRule::kFractionFirstWindows);
    // Only with a start: a run without such a gap keeps its log.
    if (c.sv_restarts > 0)
        v.log->info("Network (station verdict, the start at a network-wide gap): {} start(s), the network's epochs "
                    "resuming after more than {:g} s (the longest gap {:.0f} s); {} suspect station(s) cleared, {} "
                    "station(s) out kept out (their settle limits do not count the gap), {} open window(s) of the "
                    "network variance ratio dropped.",
                    c.sv_restarts, StationVerdictRule::kStationGuardS, c.sv_restart_max_gap_s, c.sv_restart_cleared,
                c.sv_restart_out_kept, c.sv_restart_nv_dropped);
    for (const std::string& line : c.sv_report) v.log->info("Network (station verdict): {}", line);
    return 0;
}

}  // namespace GnssProcessor
