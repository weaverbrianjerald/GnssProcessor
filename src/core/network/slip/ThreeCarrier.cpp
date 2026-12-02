/**
 * @file ThreeCarrier.cpp
 * @brief The three-carrier slip test (card L5T): the combination, the identification rule, the PASS-A test and
 *        response stages and the run-end report.  The design is in the header's file banner,
 *        include/network/slip/ThreeCarrier.hpp.
 */

#include "network/slip/ThreeCarrier.hpp"

#include "network/driver/SetupResult.hpp"     // NetworkSetupResult::stations (run-end names)
#include "common/GnssIdentity.hpp"            // SatId, SignalId, LosId
#include "network/runend/RunEnd.hpp"          // NetworkRunEndView
#include "network/driver/RunGroups.hpp"       // NetworkRunEndInputs::engines.slip_qc
#include "network/state/StationParams.hpp"    // the station's parameter set: the ambiguities of the bands
#include "rinex/MultiRinexSync.hpp"           // SyncedEpoch
#include "network/slip/SlipQc.hpp"            // NetStation, RelevelEpochState, RelevelPend, SlipQcChannel, commonBandMayFree
#include "network/slip/GfArcJump.hpp"         // gfArcJumpLooCentreScale, gfArcJumpMedian (the hybrid form's estimators)
#include "math/StudentT.hpp"                  // Student t tails and quantiles
#include "network/qc/CrossSectionTest.hpp"    // the cold fit (one owner with the jump trigger and the post-fit monitor)

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace GnssProcessor {

namespace {

constexpr double kTcNaN = std::numeric_limits<double>::quiet_NaN();

/// The causes of the earlier drains that name an L1/L2 PHASE detector firing on the arc (file banner, "The
/// response"): IF-TD, loss of lock and the GF jump trigger.  The MW cause is not one: MW carries code.
constexpr unsigned kTcL12PhaseCauses = RelevelEpochState::kCauseLli | RelevelEpochState::kCauseIfTd
                                     | RelevelEpochState::kCauseGfJump;

/// D's coefficient on the band-5 phase for GPS (f5^2 / (f1^2 - f5^2)); the hold sigma is the L5 phase step D implies.
double tcA5(double f1, double f5) { return f5 * f5 / (f1 * f1 - f5 * f5); }

/// The band digit of a GPS phase signal ('\0' when it does not parse).
char tcDigit(const std::string& sig) {
    const auto s = SignalId::fromObsCode(System::GPS, sig);
    return s ? s->digit : '\0';
}

double tcFreq(const std::string& sig) {
    const auto s = SignalId::fromObsCode(System::GPS, sig);
    return s ? s->frequencyHz(0) : kTcNaN;
}

/// One arc's step this epoch, before the decision.
struct TcStep {
    const RawSlipObs* row{nullptr};
    ThreeCarrierArc*  arc{nullptr};
    ThreeCarrierLinkEpoch out;
    double d_m{kTcNaN};            ///< D this epoch (m).
    double med{kTcNaN};            ///< The station's leave-one-out centre of the steps (m).
    double s_cs{kTcNaN};           ///< ...and its scale (m).
    bool   adjacent{false};        ///< The arc continued from the previous epoch with the same signals, no loss of lock.
    double a5{kTcNaN};             ///< D's band-5 coefficient.
};

/// What the drain did for one response.
struct TcAction {
    int         matched{0};
    int         freed{0};
    int         coincident{0};
    int         cb_kept{0};
    std::string freed_sigs;
};

/// Free the live ambiguities of (@p i, @p sat) on @p sigs (the jump trigger's refloat; file banner).
TcAction tcFreeSignals(SlipQcChannel& qc, NetStation& st, int i, const std::string& sat,
                       const std::vector<std::string>& sigs, bool carry_invariant, bool carry_warm,
                       std::set<std::pair<int, std::string>>& carry_slipped_ambs, RelevelEpochState* relevel,
                       std::map<std::tuple<int, std::string, std::string>, RelevelPend>* relevel_pend,
                       const CommonBandEpoch* common_band) {
    TcAction act;
    for (const auto& [arc, slot] : st.params.amb) {
        (void)slot;
        if (net::satKey(arc.sat) != sat) continue;
        const std::string arc_signal = net::signalKey(arc.signal);
        if (std::find(sigs.begin(), sigs.end(), arc_signal) == sigs.end()) continue;
        const std::string amb_key = net::ambKey(arc);
        ++act.matched;
        if (!commonBandMayFree(common_band, i, sat, arc_signal)) {
            ++act.cb_kept;
            continue;
        }
        const std::pair<int, std::string> key{i, amb_key};
        if (relevel && relevel->free_ambs.count(key)) {
            relevel->free_cause[key] |= RelevelEpochState::kCauseGfJump;
            ++act.coincident;
            continue;
        }
        if (carry_invariant) carry_slipped_ambs.insert(key);
        if (!carry_warm) continue;
        markPendingReseed(st.params, amb_key);
        ++act.freed;
        if (!act.freed_sigs.empty()) act.freed_sigs += "+";
        act.freed_sigs += arc_signal;
        if (relevel) {
            relevel->free_ambs.insert(key);
            relevel->free_cause[key] |= RelevelEpochState::kCauseGfJump;
            ++qc.counters.relevel_free_marked;
        }
    }
    if (act.freed > 0 && relevel_pend)
        for (auto pit = relevel_pend->begin(); pit != relevel_pend->end();)
            if (std::get<0>(pit->first) == i && std::get<1>(pit->first) == sat) {
                ++qc.counters.bridge_pend_voided;
                pit = relevel_pend->erase(pit);
            } else {
                ++pit;
            }
    return act;
}

/// An L1/L2 phase detector fired on (@p i, @p sat) this epoch: an earlier drain freed an L1/L2 signal of the arc
/// with an L1/L2 phase cause, or the GF trigger flagged the line of sight.
bool tcL12PhaseFired(const SlipQcChannel& qc, const NetStation& st, int i, const std::string& sat,
                     const std::string& sig1, const std::string& sig2, const RelevelEpochState* relevel) {
    if (const auto sid = SatId::parse(sat))
        if (qc.epoch.gf_jump_flagged.count(LosId{StationId{i}, *sid})) return true;
    if (relevel == nullptr) return false;
    for (const auto& [arc, slot] : st.params.amb) {
        (void)slot;
        if (net::satKey(arc.sat) != sat) continue;
        const std::string arc_signal = net::signalKey(arc.signal);
        if (arc_signal != sig1 && arc_signal != sig2) continue;
        const auto c = relevel->free_cause.find({i, net::ambKey(arc)});
        if (c != relevel->free_cause.end() && (static_cast<unsigned>(c->second) & kTcL12PhaseCauses) != 0u)
            return true;
    }
    return false;
}

}  // namespace

const char* threeCarrierPatternName(ThreeCarrierPattern p) {
    switch (p) {
        case ThreeCarrierPattern::DAndL12: return "D+L12";
        case ThreeCarrierPattern::L12Only: return "L12";
        case ThreeCarrierPattern::DOnly:   return "D";
        default:                           return "?";
    }
}

std::array<bool, 3> threeCarrierRefloatBands(bool l12_fired, bool d_flag, ThreeCarrierPattern* pattern) {
    if (l12_fired && d_flag) {
        if (pattern) *pattern = ThreeCarrierPattern::DAndL12;
        return {true, true, true};
    }
    if (l12_fired) {
        if (pattern) *pattern = ThreeCarrierPattern::L12Only;
        return {false, false, true};
    }
    if (d_flag) {
        if (pattern) *pattern = ThreeCarrierPattern::DOnly;
        return {false, false, true};
    }
    return {false, false, false};
}

double threeCarrierCombination(double p1_m, double p2_m, double p5_m, double f1, double f2, double f5) {
    const double f1s = f1 * f1, f2s = f2 * f2, f5s = f5 * f5;
    const double g12 = f1s / (f1s - f2s), g15 = f1s / (f1s - f5s);
    return (g12 - g15) * p1_m - (g12 - 1.0) * p2_m + (g15 - 1.0) * p5_m;
}

std::string threeCarrierCodeOutlierSignal(const std::set<std::pair<std::string, std::string>>& flagged_pairs) {
    if (flagged_pairs.size() != 2) return "undecided";
    const auto& a = *flagged_pairs.begin();
    const auto& b = *std::next(flagged_pairs.begin());
    std::string common;
    for (const std::string& x : {a.first, a.second})
        if (x == b.first || x == b.second) common = x;
    if (common.size() < 2) return "undecided";
    return "C" + common.substr(1);
}

// =====================================================================
// The test stage (before the common-band verdict)
// =====================================================================

void networkSlipTestThreeCarrier(SlipQcChannel& qc, std::vector<NetStation>& stations, const std::vector<bool>& present,
                                 int n_sta_total) {
    const ThreeCarrierParams& p = qc.params.three_carrier;
    if (!p.armed()) return;
    for (NetStation& st : stations) {
        st.tc_hold_phase_sigma_m.clear();
        st.tc_code_out.clear();
    }
    qc.epoch.three_carrier.clear();
    if (!qc.epoch.computed) return;
    if (qc.hist.size() < qc.epoch.rows.size()) qc.hist.resize(qc.epoch.rows.size());
    ThreeCarrierCounters& C = qc.counters.three_carrier;
    const int n_rows = std::min(n_sta_total, static_cast<int>(qc.epoch.rows.size()));
    const int n_live = std::min(n_rows, static_cast<int>(stations.size()));

    // (1) Every present station's three-band arcs: D, its step, and the station's leave-one-out centre and scale.
    std::vector<std::vector<TcStep>> steps(static_cast<std::size_t>(std::max(n_live, 0)));
    std::vector<double> pool;
    for (int i = 0; i < n_live; ++i) {
        if (i < static_cast<int>(present.size()) && !present[i]) continue;
        RawSlipHistory& h = qc.hist[static_cast<std::size_t>(i)];
        std::vector<TcStep>& S = steps[static_cast<std::size_t>(i)];
        for (const RawSlipObs& row : qc.epoch.rows[static_cast<std::size_t>(i)]) {
            if (!row.dual) continue;
            const auto sid = SatId::parse(row.satellite);
            if (!sid || sid->sys != System::GPS) continue;
            if (tcDigit(row.sig1) != '1' || tcDigit(row.sig2) != '2') continue;
            const RawSigObs* o[3] = {nullptr, nullptr, nullptr};
            for (const RawSigObs& s : row.sigs) {
                if (s.sig == row.sig1) o[0] = &s;
                else if (s.sig == row.sig2) o[1] = &s;
                else if (o[2] == nullptr && tcDigit(s.sig) == '5') o[2] = &s;
            }
            if (!o[0] || !o[1] || !o[2]) continue;
            ++C.arcs_seen;
            TcStep st;
            st.row = &row;
            for (int b = 0; b < 3; ++b) st.out.sig[b] = o[b]->sig;
            st.out.el = row.elev_deg;
            const double f[3] = {tcFreq(st.out.sig[0]), tcFreq(st.out.sig[1]), tcFreq(st.out.sig[2])};
            st.a5  = tcA5(f[0], f[2]);
            st.d_m = threeCarrierCombination(o[0]->phase_m, o[1]->phase_m, o[2]->phase_m, f[0], f[1], f[2]);
            ThreeCarrierArc& arc = h.tc_arcs[row.satellite];
            st.arc = &arc;
            const bool lli = ((o[0]->lli | o[1]->lli | o[2]->lli) & 1) != 0;
            st.out.lli5 = (o[2]->lli & 1) != 0;
            st.adjacent = arc.last_epoch >= 0 && arc.last_epoch == qc.epoch_idx - 1 && arc.sig1 == st.out.sig[0]
                       && arc.sig2 == st.out.sig[1] && arc.sig5 == st.out.sig[2] && !lli && std::isfinite(st.d_m);
            if (st.adjacent) {
                st.out.y = st.d_m - arc.d_m;
                ++C.steps;
            } else if (arc.last_epoch >= 0) {
                arc.own.clear();
                arc.skip_next = false;
                ++C.restarts;
            }
            S.push_back(std::move(st));
        }
        std::vector<double> y(S.size(), kTcNaN);
        for (std::size_t k = 0; k < S.size(); ++k) y[k] = S[k].out.y;
        for (std::size_t k = 0; k < S.size(); ++k) {
            if (!std::isfinite(y[k])) continue;
            gfArcJumpLooCentreScale(y, k, S[k].med, S[k].s_cs);
            if (std::isfinite(S[k].s_cs) && S[k].s_cs > 0.0) pool.push_back(std::abs(y[k] - S[k].med) / S[k].s_cs);
        }
    }

    // (2) The cold Student t, fitted on the network's pool at this epoch.
    double fit_nu = kTcNaN, fit_k = kTcNaN;
    {
        const CrossSectionTail tail = crossSectionTail(pool, kThreeCarrierFitP2, kThreeCarrierAlpha);
        if (tail.formed) {
            fit_nu = std::max(tail.nu, StudentT::kStudentTMinNu);
            fit_k  = gfArcJumpMedian(pool) / StudentT::twoSidedQuantile(0.5, fit_nu);
            ++C.fits;
            if (tail.cold) ++C.fits_cold_nu;
            C.nu_sum += fit_nu;
        }
    }

    // (3) Resolve the holds of the previous epoch, test the steps, open the holds, settle the arcs.
    for (int i = 0; i < n_live; ++i) {
        std::vector<TcStep>& S = steps[static_cast<std::size_t>(i)];
        RawSlipHistory& h = qc.hist[static_cast<std::size_t>(i)];
        NetStation& sta = stations[static_cast<std::size_t>(i)];
        std::set<std::string> seen;
        for (TcStep& st : S) {
            ThreeCarrierArc& arc = *st.arc;
            ThreeCarrierLinkEpoch& out = st.out;
            seen.insert(st.row->satellite);
            const bool spike_return = arc.skip_next;
            arc.skip_next = false;
            // (a) A hold from the previous epoch: the two-epoch change decides.
            if (arc.held && arc.held_epoch == qc.epoch_idx - 1) {
                arc.held = false;
                if (st.adjacent && std::isfinite(st.med) && arc.held_scale > 0.0) {
                    const double v2 = (st.d_m - arc.held_d_before) - (arc.held_centre + st.med);
                    const double p2 = StudentT::twoSidedTail(std::abs(v2) / arc.held_scale, arc.held_nu);
                    out.p = p2;
                    if (p2 < kThreeCarrierAlpha) {
                        out.step_resolved = true;
                        ++C.steps_held;
                    } else {
                        out.spike_resolved = true;
                        ++C.spikes;
                        arc.skip_next = false;
                    }
                } else {
                    out.unresolved = true;
                    ++C.unresolved;
                }
                // The step after a hold is the spike's return or the level after a step: either way it is not a
                // value of the arc's own noise, so it is neither tested nor kept.
                arc.last_epoch = qc.epoch_idx;
                arc.sig1 = out.sig[0];
                arc.sig2 = out.sig[1];
                arc.sig5 = out.sig[2];
                arc.d_m  = st.d_m;
                qc.epoch.three_carrier[{i, st.row->satellite}] = out;
                continue;
            }
            arc.held = false;
            // (b) The step's test.
            if (std::isfinite(out.y) && !spike_return) {
                if (!std::isfinite(st.med)) {
                    ++C.untested;
                } else {
                    const double v = out.y - st.med;
                    double scale = kTcNaN, nu = kTcNaN;
                    if (arc.own.size() >= static_cast<std::size_t>(p.m)) {
                        double ss = 0.0;
                        for (double x : arc.own) ss += x;
                        scale = std::sqrt(ss / static_cast<double>(arc.own.size()));
                        nu = static_cast<double>(p.m);
                        out.warm = scale > 0.0;
                    }
                    if (!out.warm && std::isfinite(st.s_cs) && st.s_cs > 0.0 && std::isfinite(fit_nu)) {
                        scale = st.s_cs * fit_k;
                        nu = fit_nu;
                    }
                    if (std::isfinite(scale) && scale > 0.0) {
                        out.tested = true;
                        out.v = v;
                        out.scale = scale;
                        out.p = StudentT::twoSidedTail(std::abs(v) / scale, nu);
                        out.d_flag = out.p < kThreeCarrierAlpha;
                        ++C.tests;
                        ++(out.warm ? C.tests_warm : C.tests_cold);
                        ++h.tc_tests;
                        const double z = std::abs(v) / scale;
                        if (z > C.max_abs_z || C.max_abs_z_id.empty()) {
                            C.max_abs_z    = z;
                            C.max_abs_z_id = fmt::format("{}|{}@{:.0f}|el={:.1f}", sta.name, st.row->satellite,
                                                         static_cast<double>(qc.epoch_idx), out.el);
                        }
                        if (!out.d_flag) {
                            arc.own.push_back(v * v);
                            while (arc.own.size() > static_cast<std::size_t>(p.m)) arc.own.pop_front();
                        } else {
                            ++C.flags;
                            ++h.tc_flags;
                            // (c) Open the hold: the L5 row folds at a sigma of at least the L5 phase step D implies;
                            //     the response stage closes it at once if an L1/L2 phase detector fired.
                            arc.held          = true;
                            arc.held_epoch    = qc.epoch_idx;
                            arc.held_d_before = arc.d_m;
                            arc.held_centre   = st.med;
                            arc.held_scale    = scale;
                            arc.held_nu       = nu;
                            arc.skip_next     = true;
                            sta.tc_hold_phase_sigma_m[st.row->satellite + "_" + out.sig[2]] =
                                std::abs(v) / std::abs(st.a5);
                        }
                    } else {
                        ++C.untested;
                    }
                }
            }
            arc.last_epoch = qc.epoch_idx;
            arc.sig1 = out.sig[0];
            arc.sig2 = out.sig[1];
            arc.sig5 = out.sig[2];
            arc.d_m  = st.d_m;
            qc.epoch.three_carrier[{i, st.row->satellite}] = out;
        }
        // (d) A held arc with no row this epoch: unresolved.
        for (auto& [sat, arc] : h.tc_arcs)
            if (arc.held && arc.held_epoch == qc.epoch_idx - 1 && !seen.count(sat)) {
                arc.held = false;
                arc.skip_next = false;
                ThreeCarrierLinkEpoch out;
                out.sig[0] = arc.sig1;
                out.sig[1] = arc.sig2;
                out.sig[2] = arc.sig5;
                out.unresolved = true;
                ++C.unresolved;
                qc.epoch.three_carrier[{i, sat}] = out;
            }
    }
}

// =====================================================================
// The response stage (after the GF jump trigger)
// =====================================================================

void networkSlipDrainThreeCarrier(SlipQcChannel& qc,
                                  std::vector<NetStation>& stations,
                                  const std::vector<bool>& present,
                                  int i_lo, int n_sta_total,
                                  bool carry_invariant, bool carry_warm,
                                  std::set<std::pair<int, std::string>>& carry_slipped_ambs,
                                  const SyncedEpoch& se, NetworkRunTraces& traces,
                                  const std::shared_ptr<spdlog::logger>& log,
                                  RelevelEpochState* relevel,
                                  std::map<std::tuple<int, std::string, std::string>, RelevelPend>* relevel_pend,
                                  const CommonBandEpoch* common_band) {
    const ThreeCarrierParams& p = qc.params.three_carrier;
    if (!p.armed()) return;
    (void)present;
    ThreeCarrierCounters& C = qc.counters.three_carrier;
    int n_resp = 0;
    std::string log_detail;
    for (const auto& [key, out] : qc.epoch.three_carrier) {
        const int i = key.first;
        const std::string& sat = key.second;
        if (i < 0 || i >= n_sta_total || static_cast<std::size_t>(i) >= stations.size()) continue;
        NetStation& sta = stations[static_cast<std::size_t>(i)];
        ThreeCarrierArc& arc = qc.hist[static_cast<std::size_t>(i)].tc_arcs[sat];
        const bool l12 = tcL12PhaseFired(qc, sta, i, sat, out.sig[0], out.sig[1], relevel);
        const bool d_evidence = out.d_flag || out.step_resolved || out.unresolved;
        const char* edge = nullptr;
        std::array<bool, 3> bands{false, false, false};
        ThreeCarrierPattern pat = ThreeCarrierPattern::kCount;
        if (l12) {
            bands = threeCarrierRefloatBands(true, d_evidence, &pat);
            edge = d_evidence ? "refloat" : "refloat";
            if (out.d_flag && arc.held && arc.held_epoch == qc.epoch_idx) {
                // An L1/L2 phase detector confirms the step: no hold, the bands are refloated now.
                arc.held = false;
                arc.skip_next = false;
                sta.tc_hold_phase_sigma_m.erase(sat + "_" + out.sig[2]);
                ++C.holds_overtaken;
            }
        } else if (out.lli5) {
            // Loss of lock on the band-5 signal alone: an L5 detector fired, so L5 alone, now.
            bands = threeCarrierRefloatBands(false, true, &pat);
            edge = "lli5";
            ++C.lli5_refloats;
            if (arc.held && arc.held_epoch == qc.epoch_idx) {
                arc.held = false;
                arc.skip_next = false;
                sta.tc_hold_phase_sigma_m.erase(sat + "_" + out.sig[2]);
            }
        } else if (out.d_flag) {
            // D alone: the hold opened in the test stage; nothing is freed now.
            ++C.holds;
            edge = "hold";
        } else if (out.step_resolved) {
            bands = threeCarrierRefloatBands(false, true, &pat);
            edge = "step";
        } else if (out.unresolved) {
            bands = threeCarrierRefloatBands(false, true, &pat);
            edge = "unresolved";
        } else if (out.spike_resolved) {
            edge = "spike";
        }
        if (edge == nullptr) continue;
        std::vector<std::string> sigs;
        for (int b = 0; b < 3; ++b)
            if (bands[b]) sigs.push_back(out.sig[b]);
        const char* action = sigs.empty() ? edge : "diagnostic";
        TcAction act;
        if (!sigs.empty()) {
            ++C.responses[static_cast<std::size_t>(pat)];
            if (i < i_lo) {
                ++C.responses_pivot;
                action = "pivot";
            } else {
                act = tcFreeSignals(qc, sta, i, sat, sigs, carry_invariant, carry_warm, carry_slipped_ambs, relevel,
                                    relevel_pend, common_band);
                C.bands_freed      += act.freed;
                C.bands_coincident += act.coincident;
                C.bands_cb_kept    += act.cb_kept;
                if (!carry_warm)             { ++C.responses_cold;   action = "diagnostic"; }
                else if (act.matched == 0)   { ++C.responses_no_arc; action = "no_arc"; }
                else if (act.freed > 0)      action = "refloat";
                else if (act.coincident > 0) action = "coincident";
                else                         action = "cb_kept";
            }
        }
        std::string want;
        for (const std::string& s : sigs) want += (want.empty() ? "" : "+") + s;
        const char* pname = sigs.empty() ? "D" : threeCarrierPatternName(pat);
        traces.emitEvent(se.time, "T1_three_carrier", edge, sat, sta.name, out.p, kThreeCarrierAlpha, action,
                         fmt::format("{};{};{};pattern={};refloat={};freed={};step={:+.4f};centred={:+.4f};"
                                     "scale={:.4f};{};l12={};el={:.1f}",
                                     out.sig[0], out.sig[1], out.sig[2], pname, want.empty() ? std::string("-") : want,
                                     act.freed_sigs.empty() ? std::string("-") : act.freed_sigs, out.y, out.v,
                                     out.scale, out.warm ? "warm" : "cold", l12 ? 1 : 0, out.el));
        if (++n_resp <= 12)
            log_detail += fmt::format("{}{}/{} {}", log_detail.empty() ? "" : ", ", sta.name, sat, edge);
    }
    if (n_resp > 0)
        log->info("Network[three-carrier]: TOW {:.1f} {} edge(s){} [{}]", se.time.tow, n_resp,
                  carry_warm ? "" : " (carry cold; diagnostic)", log_detail);
}

int networkThreeCarrierRunEnd(const NetworkRunEndView& v) {
    const SlipQcChannel& slip_qc = v.run.engines.slip_qc;
    const ThreeCarrierParams& p = slip_qc.params.three_carrier;
    if (!p.armed()) return 0;
    const ThreeCarrierCounters& C = slip_qc.counters.three_carrier;
    const auto& R = C.responses;
    v.log->info("Network (three-carrier, card L5T): m {}, alpha {}: {} three-band arc-epoch(s), {} step(s), {} "
                "restart(s), {} step(s) not tested (fewer than {} others or no scale); {} test(s) ({} in the arc's own "
                "variance, {} in the station's cross-section); {} D flag(s) ({:.2e} per test).  Cold fits {} ({} with "
                "nu fixed), mean nu {:.2f}.  Holds {}: {} spike(s) (nothing refloated), {} step(s) (L5 refloated one "
                "epoch late), {} unresolved (L5 refloated), {} overtaken by an L1/L2 phase detector.  Responses by "
                "pattern: D+L12 {} (L1, L2, L5), L12 {} (L5 after an L1/L2 phase detector), D {} (L5 after a held "
                "step or unresolved); bands freed {}, coincident with an earlier drain {}, kept by the common-band "
                "verdict {}; {} with no live arc, {} cold (diagnostic), {} at a pinned station.  Largest |z| {:.1f} at "
                "{}.",
                p.m, kThreeCarrierAlpha, C.arcs_seen, C.steps, C.restarts, C.untested, kThreeCarrierMinOthers,
                C.tests, C.tests_warm, C.tests_cold, C.flags,
                C.tests > 0 ? static_cast<double>(C.flags) / static_cast<double>(C.tests) : 0.0, C.fits,
                C.fits_cold_nu, C.fits > 0 ? C.nu_sum / static_cast<double>(C.fits) : 0.0, C.holds, C.spikes,
                C.steps_held, C.unresolved, C.holds_overtaken,
                R[static_cast<std::size_t>(ThreeCarrierPattern::DAndL12)],
                R[static_cast<std::size_t>(ThreeCarrierPattern::L12Only)],
                R[static_cast<std::size_t>(ThreeCarrierPattern::DOnly)], C.bands_freed, C.bands_coincident,
                C.bands_cb_kept, C.responses_no_arc, C.responses_cold, C.responses_pivot, C.max_abs_z,
                C.max_abs_z_id.empty() ? std::string("none") : C.max_abs_z_id);
    std::string by_sig;
    for (const auto& [sig, n] : C.code_outlier_by_signal) by_sig += fmt::format("{}{} {}", by_sig.empty() ? "" : ", ", sig, n);
    v.log->info("Network (three-carrier): {} code-outlier verdict(s) (an MW flag no phase-only test confirmed; no "
                "phase band refloated): {}.", C.code_outliers, by_sig.empty() ? std::string("none") : by_sig);
    const auto& stations = v.setup.stations;
    std::vector<std::pair<long long, std::size_t>> by_sta;
    for (std::size_t i = 0; i < slip_qc.hist.size(); ++i)
        if (slip_qc.hist[i].tc_flags > 0) by_sta.emplace_back(slip_qc.hist[i].tc_flags, i);
    std::stable_sort(by_sta.begin(), by_sta.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::string top;
    for (std::size_t k = 0; k < by_sta.size() && k < 10; ++k) {
        const std::size_t i = by_sta[k].second;
        const std::string name = i < stations.size() ? stations[i].name : fmt::format("#{}", i);
        top += fmt::format("{}{} {}/{}", top.empty() ? "" : ", ", name, by_sta[k].first, slip_qc.hist[i].tc_tests);
    }
    v.log->info("Network (three-carrier): {} station(s) flagged; top (flags/tests): {}.", by_sta.size(),
                top.empty() ? std::string("none") : top);
    if (C.arcs_seen == 0)
        v.log->warn("Network (three-carrier): network.cycle_slip.three_carrier_m is armed and saw NO three-band arc: "
                    "no GPS row carried a band-5 phase with its code (standing invariant 4).");
    return 0;
}

}  // namespace GnssProcessor
