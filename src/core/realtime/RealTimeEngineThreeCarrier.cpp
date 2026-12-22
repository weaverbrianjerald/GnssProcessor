/**
 * @file RealTimeEngineThreeCarrier.cpp
 * @brief The user's three-carrier slip test on GPS L1, L2 and L5 (estimation.cycle_slip.three_carrier_m).
 *
 * The test, its response, the rows a held step keeps out of the update and the run-end line.  detectAndRepairSlips
 * (RealTimeEngineSlipQc.cpp) calls the test first and the response after its own resets; the combination, the arc
 * state and the counters are the network's (network/slip/ThreeCarrier.hpp).
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "filter/StateKeySchema.hpp"
#include "math/StudentT.hpp"
#include "network/qc/CrossSectionTest.hpp"    // the small cross-section (the cold form)
#include "network/slip/GfArcJump.hpp"         // gfArcJumpLooCentreScale (the warm form's centre)
#include "network/slip/ThreeCarrier.hpp"      // the combination, the arc state and the counters (one owner)

#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// =====================================================================
// The three-carrier slip test at the user (card L5T2; estimation.cycle_slip.three_carrier_m)
// =====================================================================
//
// The network's test (network/slip/ThreeCarrier.hpp) at one receiver: D = IF(L1,L2) - IF(L1,L5) per GPS satellite
// with phase on bands 1, 2 and 5; the step's centre is the receiver's other three-band satellites' leave-one-out
// median (it takes out the receiver clock's and L5 bias's common part); the scale is the satellite's own variance
// over its last m unflagged values (Student t, m degrees of freedom).  Before that (the cold form) the step is
// tested by the small cross-section (network/qc/CrossSectionTest.hpp): against the mean of the receiver's other
// three-band steps of the epoch, the scale pooled over the last epochs' others with the tested satellite left out,
// Student t at the pool's degrees of freedom; it needs 3 three-band satellites where the median-and-MAD fit of
// the network needs 8, which a receiver of 5 or 6 never reaches.  The pool holds the epoch's candidate steps less
// the flagged ones: a flagged step, a spike's return and the step that resolves a hold are left out of it, and within
// the epoch the cold test runs in rounds, the largest refused step dropped before the rest are tested again, so
// one slip does not refuse its neighbours through their mean.  The user's rule differs from the
// network's in one place: the user has no ionosphere-free L1/L2 detector (no IF-TD), and its MW is blind to the
// classes (1,1), (4,5) and (3,4) that D sees on L1/L2 alone, so a held step resets L1, L2 and L5 (reset, not
// repair), where the network refloats L5 alone.

namespace {

constexpr double kTcUserNaN = std::numeric_limits<double>::quiet_NaN();

char tcUserDigit(const std::string& sig) {
    const auto s = SignalId::fromObsCode(System::GPS, sig);
    return s ? s->digit : '\0';
}

double tcUserFreq(const std::string& sig) {
    const auto s = SignalId::fromObsCode(System::GPS, sig);
    return s ? s->frequencyHz(0) : kTcUserNaN;
}

struct TcUserStep {
    std::string sat;
    ThreeCarrierLinkEpoch out;
    ThreeCarrierArc* arc{nullptr};
    double d_m{kTcUserNaN};
    double med{kTcUserNaN};
    double s_cs{kTcUserNaN};
    bool   adjacent{false};
    bool   candidate{false};   ///< A step to test this epoch (not a spike's return, not resolving a hold).
    bool   warm{false};        ///< Tested in the arc's own variance.
    bool   tested{false};      ///< Tested (warm, or by a formed small cross-section).
    bool   flag{false};        ///< p < kThreeCarrierAlpha.
    double v{kTcUserNaN};      ///< The step about its centre (m).
    double centre{kTcUserNaN}; ///< The centre (the others' median when warm, their mean when cold) (m).
    double scale{kTcUserNaN};  ///< The scale of v (m).
    double nu{kTcUserNaN};     ///< Degrees of freedom of the scale.
    double z{kTcUserNaN};      ///< |v| / scale.
};

}  // namespace

/**
 * @brief The test stage: every GPS satellite with phase on bands 1, 2 and 5: D, its step, its test against the
 *        receiver's other three-band satellites, the resolution of the previous epoch's holds.
 * @param ctx The epoch context (modeled observations, the gap flag).
 * @param[out] out Per satellite, what the test found this epoch.
 */
void RealTimeEngine::threeCarrierTest_(RtEpochContext& ctx, std::map<std::string, ThreeCarrierLinkEpoch>& out) {
    const int m = config_.getCycleSlipConfig().three_carrier_m;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    ThreeCarrierCounters& C = three_carrier_.counters;
    ++three_carrier_.epoch_idx;
    if (ctx.gap_detected) {
        for (auto& [sat, arc] : three_carrier_.arcs) {
            (void)sat;
            arc.own.clear();
            arc.held = false;
            arc.last_epoch = -1;
        }
        three_carrier_.small_pool.epochs.clear();
    }

    // (1) D and its step for every three-band GPS satellite (the phases the user models, read raw in cycles).
    std::vector<TcUserStep> S;
    for (const PppObservation& obs : modeled_obs) {
        const auto sid = SatId::parse(obs.satellite);
        if (!sid || sid->sys != System::GPS) continue;
        std::string sig[3];
        for (const auto& [code, val] : obs.observed) {
            (void)val;
            if (obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
            const char dg = tcUserDigit(code);
            const int b = dg == '1' ? 0 : dg == '2' ? 1 : dg == '5' ? 2 : -1;
            if (b >= 0 && sig[b].empty()) sig[b] = code;
        }
        if (sig[0].empty() || sig[1].empty() || sig[2].empty()) continue;
        double ph[3];
        bool ok = true;
        int lli[3] = {0, 0, 0};
        for (int b = 0; b < 3; ++b) {
            const auto it = obs.raw_observed.find(sig[b]);
            const double lam = Constants::SPEED_OF_LIGHT / tcUserFreq(sig[b]);
            if (it == obs.raw_observed.end() || !std::isfinite(it->second) || !(lam > 0.0)) { ok = false; break; }
            ph[b] = it->second * lam;
            const auto li = obs.lli_flags.find(sig[b]);
            lli[b] = li == obs.lli_flags.end() ? 0 : li->second;
        }
        if (!ok) continue;
        ++C.arcs_seen;
        TcUserStep st;
        st.sat = obs.satellite;
        for (int b = 0; b < 3; ++b) st.out.sig[b] = sig[b];
        st.out.el = obs.elevation;
        st.out.lli12 = ((lli[0] | lli[1]) & 1) != 0;
        st.out.lli5  = (lli[2] & 1) != 0;
        st.d_m = threeCarrierCombination(ph[0], ph[1], ph[2], tcUserFreq(sig[0]), tcUserFreq(sig[1]), tcUserFreq(sig[2]));
        ThreeCarrierArc& arc = three_carrier_.arcs[obs.satellite];
        st.arc = &arc;
        st.adjacent = arc.last_epoch >= 0 && arc.last_epoch == three_carrier_.epoch_idx - 1 && arc.sig1 == sig[0]
                   && arc.sig2 == sig[1] && arc.sig5 == sig[2] && !st.out.lli12 && !st.out.lli5;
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
    std::vector<double> y(S.size(), kTcUserNaN);
    for (std::size_t k = 0; k < S.size(); ++k) y[k] = S[k].out.y;
    for (std::size_t k = 0; k < S.size(); ++k)
        if (std::isfinite(y[k])) gfArcJumpLooCentreScale(y, k, S[k].med, S[k].s_cs);
    // (2) The tests, before any arc state changes.  Warm: the arc's own variance about the others' median.  Cold:
    // the small cross-section in rounds; the pool's epoch holds the candidates' steps, and a flagged step leaves it.
    const long long prev = three_carrier_.epoch_idx - 1;
    CrossSectionSmallEpoch now;
    for (TcUserStep& st : S) {
        const ThreeCarrierArc& arc = *st.arc;
        st.candidate = std::isfinite(st.out.y) && !arc.skip_next && !(arc.held && arc.held_epoch == prev);
        now.ids.push_back(st.sat);
        now.x.push_back(st.candidate ? st.out.y : kTcUserNaN);
        if (!st.candidate || !std::isfinite(st.med) || arc.own.size() < static_cast<std::size_t>(m)) continue;
        double ss = 0.0;
        for (double x : arc.own) ss += x;
        const double scale = std::sqrt(ss / static_cast<double>(arc.own.size()));
        if (!(scale > 0.0)) continue;
        st.warm = st.tested = true;
        st.centre = st.med;
        st.v = st.out.y - st.med;
        st.scale = scale;
        st.nu = static_cast<double>(m);
        st.z = std::abs(st.v) / scale;
        st.flag = StudentT::twoSidedTail(st.z, st.nu) < kThreeCarrierAlpha;
        if (st.flag) now.x.back() = kTcUserNaN;
    }
    crossSectionSmallPush(three_carrier_.small_pool, std::move(now));
    std::vector<double>& pooled = three_carrier_.small_pool.epochs.back().x;    // indexed as S
    std::vector<std::size_t> cold;
    for (std::size_t k = 0; k < S.size(); ++k)
        if (S[k].candidate && !S[k].warm) cold.push_back(k);
    while (!cold.empty()) {
        std::size_t worst = cold.size();
        for (std::size_t i = 0; i < cold.size(); ++i) {
            TcUserStep& st = S[cold[i]];
            const CrossSectionSmallTest r =
                crossSectionSmallTest(three_carrier_.small_pool, st.sat, kThreeCarrierAlpha);
            st.tested = r.formed;
            st.flag = false;
            if (!r.formed) continue;
            const double scale = r.scale * std::sqrt(1.0 + 1.0 / static_cast<double>(r.n - 1));
            st.v = r.t * scale;
            st.centre = st.out.y - st.v;
            st.scale = scale;
            st.nu = r.nu;
            st.z = std::abs(r.t);
            st.flag = r.refused;
            if (st.flag && (worst == cold.size() || st.z > S[cold[worst]].z)) worst = i;
        }
        if (worst == cold.size()) break;
        pooled[cold[worst]] = kTcUserNaN;           // the largest refusal leaves the pool; the rest are tested again
        cold.erase(cold.begin() + static_cast<std::ptrdiff_t>(worst));
    }
    // (3) Resolve the previous epoch's holds, test, open holds, settle.
    std::set<std::string> seen;
    for (TcUserStep& st : S) {
        ThreeCarrierArc& arc = *st.arc;
        ThreeCarrierLinkEpoch& o = st.out;
        seen.insert(st.sat);
        const bool spike_return = arc.skip_next;
        arc.skip_next = false;
        if (arc.held && arc.held_epoch == three_carrier_.epoch_idx - 1) {
            arc.held = false;
            if (st.adjacent && std::isfinite(st.med) && arc.held_scale > 0.0) {
                const double v2 = (st.d_m - arc.held_d_before) - (arc.held_centre + st.med);
                o.p = StudentT::twoSidedTail(std::abs(v2) / arc.held_scale, arc.held_nu);
                if (o.p < kThreeCarrierAlpha) { o.step_resolved = true; ++C.steps_held; }
                else                          { o.spike_resolved = true; ++C.spikes; }
            } else {
                o.unresolved = true;
                ++C.unresolved;
            }
        } else {
            arc.held = false;
            if (st.candidate) {
                (void)spike_return;                     // a spike's return is not a candidate (step 2)
                if (!st.tested) {
                    ++C.untested;
                } else {
                    o.tested = true;
                    o.warm   = st.warm;
                    o.v      = st.v;
                    o.scale  = st.scale;
                    o.p      = StudentT::twoSidedTail(st.z, st.nu);
                    o.d_flag = st.flag;
                    ++C.tests;
                    ++(o.warm ? C.tests_warm : C.tests_cold);
                    if (st.z > C.max_abs_z || C.max_abs_z_id.empty()) {
                        C.max_abs_z = st.z;
                        C.max_abs_z_id = st.sat + "@" + std::to_string(three_carrier_.epoch_idx);
                    }
                    if (!o.d_flag) {
                        arc.own.push_back(st.v * st.v);
                        while (arc.own.size() > static_cast<std::size_t>(m)) arc.own.pop_front();
                    } else {
                        ++C.flags;
                        arc.held          = true;
                        arc.held_epoch    = three_carrier_.epoch_idx;
                        arc.held_d_before = arc.d_m;
                        arc.held_centre   = st.centre;
                        arc.held_scale    = st.scale;
                        arc.held_nu       = st.nu;
                        arc.skip_next     = true;
                    }
                }
            }
        }
        arc.last_epoch = three_carrier_.epoch_idx;
        arc.sig1 = o.sig[0];
        arc.sig2 = o.sig[1];
        arc.sig5 = o.sig[2];
        arc.d_m  = st.d_m;
        out[st.sat] = o;
    }
    // (4) A held satellite with no row this epoch: unresolved.
    for (auto& [sat, arc] : three_carrier_.arcs)
        if (arc.held && arc.held_epoch == three_carrier_.epoch_idx - 1 && !seen.count(sat)) {
            arc.held = false;
            arc.skip_next = false;
            ThreeCarrierLinkEpoch o;
            o.sig[0] = arc.sig1;
            o.sig[1] = arc.sig2;
            o.sig[2] = arc.sig5;
            o.unresolved = true;
            ++C.unresolved;
            out[sat] = o;
        }
}

/**
 * @brief The response stage (the user's rule; RealTimeEngineThreeCarrier.cpp): resets, holds and events.
 * @param ctx       The epoch context (its held rows are written).
 * @param tc        The test stage's results.
 * @param mw_sats   Satellites with an MW mandate this epoch that was not a code outlier.
 */
void RealTimeEngine::threeCarrierRespond_(RtEpochContext& ctx, const std::map<std::string, ThreeCarrierLinkEpoch>& tc,
                                          const std::set<std::string>& mw_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    const double reset_std = config_.getAmbiguityStd();
    ThreeCarrierCounters& C = three_carrier_.counters;
    auto reset_all = [&](const std::string& sat, const ThreeCarrierLinkEpoch& o, int from) {
        int n = 0;
        for (int b = from; b < 3; ++b) {
            if (o.sig[b].empty()) continue;
            const std::string key = StateKeys::makeAmbiguityKey(sat, o.sig[b]);
            if (state_manager_->getAmbiguityIndex(key) < 0) continue;
            state_manager_->resetAmbiguity(key, reset_std);
            ++n;
        }
        C.bands_freed += n;
        if (n == 0) ++C.responses_no_arc;
        return n;
    };
    for (const auto& [sat, o] : tc) {
        const char* edge = nullptr;
        int from = 0;
        if (o.lli12) {
            // Loss of lock on L1 or L2: the LLI mandate resets the pair; L5 goes with it (equal slips are invisible).
            edge = "tc_lli12";
            ++C.responses[static_cast<std::size_t>(ThreeCarrierPattern::L12Only)];
            from = 2;
        } else if (o.lli5) {
            edge = "tc_lli5";
            ++C.lli5_refloats;
            from = 2;
        } else if (o.d_flag && mw_sats.count(sat)) {
            // D and an MW mandate (confirmed by the phase): the three carriers now.
            edge = "tc_reset";
            ++C.responses[static_cast<std::size_t>(ThreeCarrierPattern::DAndL12)];
        } else if (o.d_flag) {
            edge = "tc_hold";
            ++C.holds;
        } else if (o.step_resolved || o.unresolved) {
            edge = o.step_resolved ? "tc_step" : "tc_unresolved";
            ++C.responses[static_cast<std::size_t>(ThreeCarrierPattern::DOnly)];
        } else if (o.spike_resolved) {
            edge = "tc_spike";
        }
        if (edge == nullptr) continue;
        if (o.d_flag && !o.lli12 && !o.lli5 && !mw_sats.count(sat)) {
            // The hold: the satellite's three phase rows leave this epoch's update; the ambiguities are kept.
            for (int b = 0; b < 3; ++b)
                if (!o.sig[b].empty()) ctx.tc_hold_rows.insert(sat + "_" + o.sig[b]);
        } else if (std::string(edge) != "tc_spike") {
            const int n = reset_all(sat, o, from);
            if (o.d_flag && three_carrier_.arcs.count(sat)) {   // an immediate reset closes a hold opened this epoch
                ThreeCarrierArc& arc = three_carrier_.arcs[sat];
                if (arc.held) { arc.held = false; arc.skip_next = false; ++C.holds_overtaken; }
            }
            (void)n;
        }
        log->info("{}Three-carrier {} {}: {}/{}/{} step {:+.4f} m, centred {:+.4f}, scale {:.4f}, p {:.2e}, {}",
                  ctx.epoch_prefix, edge, sat, o.sig[0], o.sig[1], o.sig[2], o.y, o.v, o.scale, o.p,
                  o.warm ? "warm" : "cold");
        noteConsumerSatEvent_(sat + "|" + o.sig[2], edge);
    }
}

/**
 * @brief Add the held phase rows to the update's exclusions (a BSSD pivot's rows stand in every single
 *        difference and are kept).
 * @param ctx      The epoch context (its held rows).
 * @param excluded Row keys held out of the update (written).
 */
void RealTimeEngine::addThreeCarrierHoldExclusions_(const RtEpochContext& ctx, std::set<std::string>& excluded) {
    if (ctx.tc_hold_rows.empty()) return;
    const std::set<std::string>& pivots = state_manager_->getFrozenPivotSatellites();
    for (const std::string& key : ctx.tc_hold_rows) {
        if (pivots.count(key.substr(0, key.find('_')))) { ++three_carrier_.counters.responses_pivot; continue; }
        excluded.insert(key);
    }
}

/**
 * @brief One INFO line with the counters of the user's three-carrier slip test
 *        (estimation.cycle_slip.three_carrier_m; card L5T2). Silent unless armed. Called at the same tails as
 *        @c logCodeBiasGapSummary.
 *
 * @param tag Where the line comes from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logThreeCarrierSummary(const char* tag) const {
    if (config_.getCycleSlipConfig().three_carrier_m <= 0) return;   // silent unless armed (byte-identical)
    const ThreeCarrierCounters& C = three_carrier_.counters;
    const auto& R = C.responses;
    std::string by_sig;
    for (const auto& [sig, n] : C.code_outlier_by_signal)
        by_sig += (by_sig.empty() ? "" : ", ") + sig + " " + std::to_string(n);
    log_manager_.getLogger("rt_engine")->info(
        "[RT] Three-carrier slip test ({}, m {}, card L5T2): {} three-band satellite-epoch(s), {} step(s), {} "
        "restart(s), {} not tested; {} test(s) ({} own variance, {} cross-section), {} flag(s); holds {}: spikes "
        "{}, steps {}, unresolved {}, overtaken {}; resets: L1+L2+L5 now (D with MW) {}, after a held step or "
        "unresolved {}, L5 after loss of lock on L1/L2 {}, L5 for loss of lock on L5 {}; ambiguities reset {}, none "
        "live {}; held pivot rows kept {}; code outliers (MW mandate, phase kept) {}{}{}; largest |z| {:.1f} at {}",
        tag, config_.getCycleSlipConfig().three_carrier_m, C.arcs_seen, C.steps, C.restarts, C.untested, C.tests,
        C.tests_warm, C.tests_cold, C.flags, C.holds, C.spikes, C.steps_held, C.unresolved, C.holds_overtaken,
        R[static_cast<std::size_t>(ThreeCarrierPattern::DAndL12)],
        R[static_cast<std::size_t>(ThreeCarrierPattern::DOnly)],
        R[static_cast<std::size_t>(ThreeCarrierPattern::L12Only)], C.lli5_refloats, C.bands_freed,
        C.responses_no_arc, C.responses_pivot, C.code_outliers, by_sig.empty() ? "" : ": ", by_sig, C.max_abs_z,
        C.max_abs_z_id.empty() ? std::string("none") : C.max_abs_z_id);
}

}  // namespace GnssProcessor
