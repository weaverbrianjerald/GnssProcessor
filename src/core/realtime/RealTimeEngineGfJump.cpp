/**
 * @file RealTimeEngineGfJump.cpp
 * @brief The user's slip tests that reset a flagged satellite's phases: the geometry-free jump and the pair step.
 *
 * Three parts, in this order: the response the two tests share (what a reset meets, the reset itself, the edges of the
 * held set around it); the two-carrier geometry-free jump test on GPS L1/L2 (estimation.cycle_slip.gf_jump_m), which
 * may ask the satellite's other phases before it resets; the step test on two phases of one frequency
 * (estimation.cycle_slip.pair_step_cyc).  Both are called by detectAndRepairSlips (RealTimeEngineSlipQc.cpp).
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"
#include "filter/StateKeySchema.hpp"
#include "math/TimeUtils.hpp"
#include "network/qc/CrossSectionTest.hpp"    // the small cross-section (the cold form)
#include "network/slip/GfArcJump.hpp"         // the test's arc, law and advance (one owner with the network)
#include "realtime/GfJumpUser.hpp"            // the test's result and counters
#include "slip/GfJumpWitness.hpp"             // what the other phases say to a geometry-free flag
#include "slip/PairStepDetector.hpp"          // the step test on two phases of one frequency
#include "slip/SlipResetWatch.hpp"            // what a slip test's resets met

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// =====================================================================
// The response of a slip test that flags a satellite: reset its phases (the geometry-free jump and pair-step tests)
// =====================================================================

namespace {

/// Log what the held set shows of a test's last resets: the satellites that left it and those held again.
void logHeldSetEdges(spdlog::logger& log, const std::string& prefix, const char* test,
                     const SlipResetWatch::Census& census) {
    for (const std::string& sat : census.left)
        log.info("{}{}: {} left the held set at the census after the flag of {} (not flagged itself)", prefix, test, sat,
                 census.reset);
    for (const auto& [sat, epochs] : census.back)
        log.info("{}{}: {} held again, {} epoch(s) after its reset", prefix, test, sat, epochs);
}

}  // namespace

const std::set<std::string>& RealTimeEngine::heldSatellites_() const {
    static const std::set<std::string> kNoneHeld;
    return ambiguity_resolver_ ? ambiguity_resolver_->heldSatellites() : kNoneHeld;
}

/**
 * @brief What a slip test's reset of a satellite meets.  Resets nothing.
 * @param sat        The satellite.
 * @param reset_sats Satellites another test resets this epoch.
 * @return What it meets, with no ambiguity reset.
 */
SlipReset RealTimeEngine::slipResetMeets_(const std::string& sat, const std::set<std::string>& reset_sats) const {
    SlipReset out;
    out.satellite  = sat;
    out.held       = heldSatellites_().count(sat) > 0;
    out.pivot      = state_manager_->getFrozenPivotSatellites().count(sat) > 0;
    out.with_other = reset_sats.count(sat) > 0;
    if (last_ar_ran_)
        for (const auto& h : last_ar_result_.held_pairs) out.reference = out.reference || h.sat_ref == sat;
    return out;
}

/**
 * @brief Reset a satellite's phases for a slip test (reset, not repair).
 * @param sat        The satellite.
 * @param signals    The phases.
 * @param reset_sats Satellites another test resets this epoch.
 * @return What the reset met.
 */
SlipReset RealTimeEngine::resetSlippedPhases_(const std::string& sat, const std::array<std::string, 2>& signals,
                                              const std::set<std::string>& reset_sats) {
    SlipReset out = slipResetMeets_(sat, reset_sats);
    for (const std::string& sig : signals) {
        const std::string key = StateKeys::makeAmbiguityKey(sat, sig);
        if (state_manager_->getAmbiguityIndex(key) < 0) continue;
        state_manager_->resetAmbiguity(key, config_.getAmbiguityStd());
        ++out.ambiguities;
    }
    return out;
}

// =====================================================================
// The two-carrier geometry-free jump test at the user (card GFU; estimation.cycle_slip.gf_jump_m)
// =====================================================================
//
// The network's hybrid jump test (network/slip/GfArcJump.hpp, "The hybrid form"; card GFI2) at one receiver, on GPS
// L1/L2 (the pair whose integer signatures the network's statistic is built on).  Per satellite: the 30 s
// geometry-free step against the arc's last clean step and the one-epoch Melbourne-Wubbena step, each in the
// satellite's own variance over its last m unflagged values, or in the receiver's small cross-section before that;
// the joint p-value over the integer pairs nearest no slip, a flag where it is below 1e-3 and a slip explains the step
// better than no slip.  The ionosphere-free term of the network's test is absent: the user has no ionosphere-free
// time-difference detector.  The response resets the satellite's L1 and L2 ambiguities (reset, not repair: the
// geometry-free change cannot say which carrier slipped); the held set's edges around each flag are counted with
// identity (standing invariant 7).  With estimation.cycle_slip.gf_jump_witness the response first asks the satellite's
// other phases (slip/GfJumpWitness.hpp): where they show that nothing broke, neither in the flagged step nor in the one
// the test compares it with, the reset is withheld, and the next epoch looks again.  The test itself does not know of it:
// its flags, arcs and scales stay the same.

namespace {

constexpr double kGfuNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kGfuC   = Constants::SPEED_OF_LIGHT;
constexpr double kGfuF1  = 1575.42e6;   ///< GPS L1: the test reads GPS satellites on L1 and L2 only
constexpr double kGfuF2  = 1227.60e6;   ///< GPS L2

/// The code of the band of phase signal @p ph: the same tracking attribute first, else the band's first code.
std::string gfuCodeOf(const PppObservation& obs, const std::string& ph) {
    const std::string same = "C" + ph.substr(1);
    if (obs.raw_observed.count(same)) return same;
    for (const auto& [code, val] : obs.raw_observed) {
        (void)val;
        if (code.size() >= 3 && obsTypeOf(code) == ObsType::Code && !isIonoFreePairLabel(code) && code[1] == ph[1])
            return code;
    }
    return std::string();
}

/// The L1 and L2 phase signals the user models for a GPS satellite (the first of each band) and their codes.
bool gfuSignals(const PppObservation& obs, std::string& l1, std::string& l2, std::string& c1, std::string& c2) {
    const auto sid = SatId::parse(obs.satellite);
    if (!sid || sid->sys != System::GPS) return false;
    for (const auto& [code, val] : obs.observed) {
        (void)val;
        if (code.size() < 3 || obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
        if (code[1] == '1' && l1.empty()) l1 = code;
        if (code[1] == '2' && l2.empty()) l2 = code;
    }
    if (l1.empty() || l2.empty()) return false;
    c1 = gfuCodeOf(obs, l1);
    c2 = gfuCodeOf(obs, l2);
    return true;
}

/// A raw observable's value; NaN when the signal is absent or empty.
double gfuRaw(const PppObservation& obs, const std::string& code) {
    if (code.empty()) return kGfuNaN;
    const auto it = obs.raw_observed.find(code);
    return it == obs.raw_observed.end() ? kGfuNaN : it->second;
}

/// The user's stochastic-model variance (m^2, elevation-amplified, from PppModel) of @p code; for a code signal the
/// user does not model, the variance of the first modelled code of the same band.  NaN when there is none.
double gfuVar(const PppObservation& obs, const std::string& code) {
    if (code.empty()) return kGfuNaN;
    if (const auto it = obs.variances.find(code); it != obs.variances.end() && it->second > 0.0) return it->second;
    if (obsTypeOf(code) != ObsType::Code) return kGfuNaN;
    for (const auto& [c, v] : obs.variances)
        if (c.size() >= 3 && obsTypeOf(c) == ObsType::Code && !isIonoFreePairLabel(c) && c[1] == code[1] && v > 0.0)
            return v;
    return kGfuNaN;
}

/// The unit of the Melbourne-Wubbena term: the standard deviation of one MW value under the user's stochastic model at
/// the satellite's elevation, propagated from the four signals' variances.  The MW terms of satellites at different
/// elevations (and of one arc across its elevations) are compared in this unit, as the GF terms are in the slant
/// factor.  NaN (the term is left out) when a variance is missing.
double gfuMwUnit(const PppObservation& obs, const std::string& l1, const std::string& l2, const std::string& c1,
                 const std::string& c2) {
    const double a1 = kGfuF1 / (kGfuF1 - kGfuF2), a2 = kGfuF2 / (kGfuF1 - kGfuF2);
    const double b1 = kGfuF1 / (kGfuF1 + kGfuF2), b2 = kGfuF2 / (kGfuF1 + kGfuF2);
    const double v = a1 * a1 * gfuVar(obs, l1) + a2 * a2 * gfuVar(obs, l2) + b1 * b1 * gfuVar(obs, c1)
                   + b2 * b2 * gfuVar(obs, c2);
    return std::isfinite(v) && v > 0.0 ? std::sqrt(v) : kGfuNaN;
}

/// Loss of lock (bit 0) on a signal.
bool gfuLli(const PppObservation& obs, const std::string& sig) {
    const auto it = obs.lli_flags.find(sig);
    return it != obs.lli_flags.end() && (it->second & 1) != 0;
}

/// One tested satellite of the epoch.
struct GfuStep {
    std::string         sat;
    GfArcJumpArc*       arc{nullptr};
    GfArcJumpVerdict    v;
    GfJumpUserLinkEpoch o;
    double unit[kGfJumpUserTerms]{1.0, 1.0};          ///< The slant factor M for the GF term; the model's MW sigma for MW.
    double val[kGfJumpUserTerms]{kGfuNaN, kGfuNaN};   ///< The terms over their unit (the pools' and histories' values).
    double s_own[kGfJumpUserTerms]{kGfuNaN, kGfuNaN}; ///< The own scale (m); NaN before m values.
    /// The floor on each own scale (m): none for GF (NaN), the model's sigma of one MW value for MW (the own scale
    /// in the model unit at least 1).  The user's phase sigma is a weight chosen to be safe, not the receiver's
    /// noise, so a GF floor taken from it would sit above the real noise of r and blind the test.
    double floor[kGfJumpUserTerms]{kGfuNaN, kGfuNaN};
    bool   floored[kGfJumpUserTerms]{false, false};  ///< The own scale was raised to its floor.
    bool   cold{false};                               ///< A present term has no own scale yet.
};

}  // namespace

/**
 * @brief The geometry-free jump test's test stage (card GFU; RealTimeEngineGfJump.cpp): every GPS satellite
 *        with phase on L1 and L2: its geometry-free step against the arc's last clean step and its
 *        Melbourne-Wubbena step, each in its own variance or the receiver's small cross-section, and the joint
 *        decision.  Writes only the test's own arc state, pools and counters.
 * @param ctx The epoch context (modeled observations, the epoch time, the gap flag).
 * @param[out] out Per satellite, what the test found this epoch.
 */
void RealTimeEngine::gfJumpTest_(RtEpochContext& ctx, std::map<std::string, GfJumpUserLinkEpoch>& out) {
    const int m = config_.getCycleSlipConfig().gf_jump_m;
    GfJumpUserCounters& C = gf_jump_.counters;
    ++gf_jump_.epoch_idx;
    if (ctx.gap_detected) {
        gf_jump_.arcs.clear();
        for (CrossSectionSmallPool& pool : gf_jump_.pool) pool.epochs.clear();
    }
    GfArcJumpParams prm;
    prm.armed    = true;
    prm.hybrid_m = m;
    const double t_s  = TimeUtils::continuousGpsSeconds(ctx.current_time);
    const double lam1 = kGfuC / kGfuF1, lam2 = kGfuC / kGfuF2;

    // (1) Each satellite's GF and MW, the arc's step against its last clean step, the terms and their own scales.
    std::vector<GfuStep> S;
    for (const PppObservation& obs : ctx.modeled_obs) {
        std::string l1, l2, c1, c2;
        if (!gfuSignals(obs, l1, l2, c1, c2)) continue;
        const double L1 = gfuRaw(obs, l1), L2 = gfuRaw(obs, l2);
        if (!std::isfinite(L1) || !std::isfinite(L2)) continue;
        ++C.sats_seen;
        GfJumpUserLinkEpoch o;
        o.sig1 = l1;
        o.sig2 = l2;
        o.el   = obs.elevation;
        o.lli  = gfuLli(obs, l1) || gfuLli(obs, l2);
        if (o.lli) {                                   // the LLI mandate answers; the arc opens again next epoch
            if (gf_jump_.arcs.erase(obs.satellite)) ++C.lli_restarts;
            out[obs.satellite] = o;
            continue;
        }
        const double p1 = L1 * lam1, p2 = L2 * lam2;
        const double P1 = gfuRaw(obs, c1), P2 = gfuRaw(obs, c2);
        const double mw = std::isfinite(P1) && std::isfinite(P2)
                        ? (kGfuF1 * p1 - kGfuF2 * p2) / (kGfuF1 - kGfuF2) - (kGfuF1 * P1 + kGfuF2 * P2) / (kGfuF1 + kGfuF2)
                        : kGfuNaN;
        GfuStep st;
        st.sat = obs.satellite;
        st.arc = &gf_jump_.arcs[obs.satellite];
        st.v   = gfArcJumpAdvance(*st.arc, gf_jump_.epoch_idx, t_s, l1, l2, p1 - p2, prm, mw);
        st.o   = o;
        if (st.v.restarted) ++C.restarts;
        if (!st.v.tested) { out[obs.satellite] = o; continue; }
        st.o.r_m        = st.v.r_m;
        st.o.clean_back = 1 + st.arc->flag_run;        // the flagged steps since the clean one
        st.o.mw_step_m  = st.v.mw_step_m;
        st.unit[0] = gfArcJumpSlantFactor(obs.elevation);
        st.unit[1] = gfuMwUnit(obs, l1, l2, c1, c2);
        st.val[0]  = st.v.r_m / st.unit[0];
        st.val[1]  = st.v.mw_step_m / st.unit[1];      // NaN (no MW term) without the model's variances
        st.floor[1] = st.unit[1];
        const std::deque<double>* own[kGfJumpUserTerms] = {&st.arc->hyb_gf, &st.arc->hyb_mw};
        for (int t = 0; t < kGfJumpUserTerms; ++t) {
            st.v.hyb_val[t] = st.val[t];               // what the arc keeps if the step stays unflagged
            if (!std::isfinite(st.val[t])) continue;
            if (own[t]->size() >= static_cast<std::size_t>(m)) {
                double ss = 0.0;
                for (double x : *own[t]) ss += x * x;
                st.s_own[t] = st.unit[t] * std::sqrt(ss / static_cast<double>(own[t]->size()));
                if (st.floor[t] > st.s_own[t]) {
                    st.s_own[t]   = st.floor[t];
                    st.floored[t] = true;
                }
            }
            if (!(st.s_own[t] > 0.0)) st.cold = true;
        }
        S.push_back(std::move(st));
    }

    // (2) The decisions.  The pools' epoch holds every tested satellite's terms; a flagged satellite leaves it.  A
    //     satellite whose terms are all in its own variance is decided first; the others are decided in rounds, the
    //     most significant flag leaving the pools before the rest are decided again (one slip does not refuse its
    //     neighbours through their mean).
    for (int t = 0; t < kGfJumpUserTerms; ++t) {
        CrossSectionSmallEpoch e;
        for (const GfuStep& st : S) {
            e.ids.push_back(st.sat);
            e.x.push_back(st.val[t]);
        }
        crossSectionSmallPush(gf_jump_.pool[t], std::move(e));
    }
    auto decide = [&](GfuStep& st) {
        GfJumpUserLinkEpoch& o = st.o;
        double y[3] = {kGfuNaN, kGfuNaN, kGfuNaN}, s[3] = {kGfuNaN, kGfuNaN, kGfuNaN}, nu[3] = {kGfuNaN, kGfuNaN, kGfuNaN};
        for (int t = 0; t < kGfJumpUserTerms; ++t) {
            o.form[t] = '-';
            if (!std::isfinite(st.val[t])) continue;
            if (st.s_own[t] > 0.0) {
                y[t]  = st.unit[t] * st.val[t];
                s[t]  = st.s_own[t];
                nu[t] = static_cast<double>(m);
                o.form[t] = st.floored[t] ? 'F' : 'w';
            } else {
                const CrossSectionSmallTest r = crossSectionSmallTest(gf_jump_.pool[t], st.sat, kGfArcJumpHybridAlpha);
                if (!r.formed || !(r.scale > 0.0)) continue;
                const double sc = r.scale * std::sqrt(1.0 + 1.0 / static_cast<double>(r.n - 1));
                y[t]  = st.unit[t] * r.t * sc;
                s[t]  = st.unit[t] * sc;
                nu[t] = r.nu;
                o.form[t] = 'c';
            }
        }
        for (int t = 0; t < kGfJumpUserTerms; ++t) { o.y[t] = y[t]; o.s[t] = s[t]; o.nu[t] = nu[t]; }
        const GfSlipSteps& slips = gfSlipSteps(kGfuF1, kGfuF2);
        o.p      = gfArcJumpExactPValue(slips, y, s, nu, &o.t);
        o.tested = std::isfinite(o.p);
        o.flag   = o.tested && o.p < kGfArcJumpHybridAlpha && o.t > 0.0;
        o.reject_no_pair = o.tested && o.p < kGfArcJumpHybridAlpha && !(o.t > 0.0);
        o.n1 = o.n2 = 0;
        if (std::isfinite(o.t)) gfArcJumpJointStat(slips, y, s, &o.n1, &o.n2);
    };
    auto leavePools = [&](std::size_t k) {
        for (CrossSectionSmallPool& pool : gf_jump_.pool) pool.epochs.back().x[k] = kGfuNaN;
    };
    std::vector<std::size_t> cold;
    for (std::size_t k = 0; k < S.size(); ++k) {
        if (S[k].cold) { cold.push_back(k); continue; }
        decide(S[k]);
        if (S[k].o.flag) leavePools(k);
    }
    while (!cold.empty()) {
        std::size_t worst = cold.size();
        for (std::size_t i = 0; i < cold.size(); ++i) {
            decide(S[cold[i]]);
            const GfJumpUserLinkEpoch& o = S[cold[i]].o;
            if (o.flag && (worst == cold.size() || o.p < S[cold[worst]].o.p)) worst = i;
        }
        if (worst == cold.size()) break;
        leavePools(cold[worst]);
        cold.erase(cold.begin() + static_cast<std::ptrdiff_t>(worst));
    }

    // (3) Settle every arc on its decision (a flagged step never becomes the reference or enters the own variance)
    //     and count.
    for (GfuStep& st : S) {
        const GfJumpUserLinkEpoch& o = st.o;
        gfArcJumpSettle(*st.arc, st.v, o.flag, prm);
        if (!o.tested) {
            ++C.untested;
        } else {
            ++C.tests;
            for (int t = 0; t < kGfJumpUserTerms; ++t)
            {
                ++(o.form[t] == 'w' || o.form[t] == 'F' ? C.terms_warm[t] : o.form[t] == 'c' ? C.terms_cold[t]
                                                                                             : C.terms_none[t]);
                if (o.form[t] == 'F') ++C.terms_floored[t];
            }
            const int band = std::clamp(static_cast<int>(std::floor(o.el / 10.0)) * 10, 0, 80);
            auto& by = C.by_elevation[band];
            ++by[0];
            if (o.flag) { ++C.flags; ++by[1]; }
            if (o.reject_no_pair) ++C.rejects_no_pair;
            if (o.p < C.min_p || C.min_p_id.empty()) {
                C.min_p    = o.p;
                C.min_p_id = st.sat + "@" + std::to_string(gf_jump_.epoch_idx);
            }
        }
        out[st.sat] = o;
    }
}

/**
 * @brief The geometry-free jump test's response stage: a flag resets the satellite's L1 and L2 ambiguities
 *        (reset, not repair); the held set's edges around each flag are counted with identity.  With
 *        estimation.cycle_slip.gf_jump_witness the satellite's other phases are asked first (slip/GfJumpWitness.hpp).
 * @param ctx       The epoch context (epoch prefix).
 * @param gf        The test stage's results.
 * @param mw_sats   Satellites with an MW or LLI mandate this epoch (a coincident flag is counted).
 * @return The satellites reset.
 */
std::set<std::string> RealTimeEngine::gfJumpRespond_(RtEpochContext& ctx,
                                                     const std::map<std::string, GfJumpUserLinkEpoch>& gf,
                                                     const std::set<std::string>& mw_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::set<std::string>& held = heldSatellites_();
    logHeldSetEdges(*log, ctx.epoch_prefix, "GF jump", gf_jump_.resets.begin(held));
    const bool witness = GfJumpWitness::armed(config_.getCycleSlipConfig());
    std::set<std::string> reset_sats;
    for (const auto& [sat, o] : gf) {
        if (!o.flag) continue;
        std::string other_phases;   // what they said, at the end of the line
        if (witness) {
            const SlipReset     met     = slipResetMeets_(sat, mw_sats);
            const GfJumpVerdict verdict = gf_jump_.witness.judge(sat, o.sig1, o.sig2, o.clean_back, met);
            if (verdict.withheld) {
                log->info("{}GF jump withheld {} tow {:.1f}: {}; r {:+.4f} m (scale {:.4f}, {}), p {:.2e}, pair "
                          "({:+d},{:+d}), el {:.1f}; {}{}", ctx.epoch_prefix, sat, ctx.current_time.tow,
                          verdict.reading.text(), o.r_m, o.s[0], o.form[0], o.p, o.n1, o.n2, o.el, met.text("a mandate"),
                          verdict.comparedText());
                noteConsumerSatEvent_(sat + "|" + o.sig1, "gf_jump_withheld");
                continue;
            }
            other_phases = "; other phases: " + verdict.reading.text() + verdict.comparedText();
        }
        const SlipReset reset = resetSlippedPhases_(sat, { o.sig1, o.sig2 }, mw_sats);
        gf_jump_.resets.add(reset);
        reset_sats.insert(sat);
        log->info("{}GF jump {}: {}/{} r {:+.4f} m (scale {:.4f}, {}), MW step {:+.3f} m (scale {:.3f}, {}), p {:.2e}, "
                  "T {:.1f}, pair ({:+d},{:+d}), el {:.1f}; {}{}",
                  ctx.epoch_prefix, sat, o.sig1, o.sig2, o.r_m, o.s[0], o.form[0], o.mw_step_m, o.s[1], o.form[1],
                  o.p, o.t, o.n1, o.n2, o.el, reset.text("a mandate"), other_phases);
        noteConsumerSatEvent_(sat + "|" + o.sig1, "gf_jump");
    }
    if (witness) gfJumpLateResets_(ctx, gf, mw_sats, reset_sats);
    gf_jump_.resets.end(held);
    return reset_sats;
}

/**
 * @brief One epoch after a reset was withheld: reset the satellites of which a phase broke after all.
 * @param ctx        The epoch context (epoch prefix, the epoch time).
 * @param gf         The test stage's results.
 * @param mw_sats    Satellites with an MW or LLI mandate this epoch (a coincident reset is counted).
 * @param reset_sats The satellites the test resets this epoch (added to; one in it is not reset twice).
 */
void RealTimeEngine::gfJumpLateResets_(const RtEpochContext& ctx, const std::map<std::string, GfJumpUserLinkEpoch>& gf,
                                       const std::set<std::string>& mw_sats, std::set<std::string>& reset_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    for (const GfJumpSecondLook& look : gf_jump_.witness.secondLooks()) {
        if (look.reading.quiet()) continue;
        const std::string& sat = look.satellite;
        if (!look.reading.read()) {
            const auto it = gf.find(sat);
            log->info("{}GF jump withheld before, not read now {} tow {:.1f}: {}; the test {} now", ctx.epoch_prefix, sat,
                      ctx.current_time.tow, look.reading.text(),
                      it == gf.end() || !it->second.tested ? "does not test it"
                      : it->second.flag                    ? "flags it again"
                                                           : "does not flag it");
            continue;
        }
        std::string met = "reset with the test's new flag";
        if (reset_sats.insert(sat).second) {
            const SlipReset reset = resetSlippedPhases_(sat, { kGfJumpWitnessTaken[0], kGfJumpWitnessTaken[1] }, mw_sats);
            gf_jump_.resets.add(reset);
            met = reset.text("a mandate");
        }
        log->info("{}GF jump late {} tow {:.1f}: {}; {}", ctx.epoch_prefix, sat, ctx.current_time.tow, look.reading.text(),
                  met);
        noteConsumerSatEvent_(sat + "|" + kGfJumpWitnessTaken[0], "gf_jump_late");
    }
}

/**
 * @brief One INFO line with the counters of the user's two-carrier geometry-free jump test
 *        (estimation.cycle_slip.gf_jump_m; card GFU). Silent unless armed.  With
 *        estimation.cycle_slip.gf_jump_witness a second line: what the other phases said to each flag.
 *        Printed by @c logUserRunEndReport and @c flush().
 *
 * @param tag Where the line comes from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logGfJumpSummary(const char* tag) const {
    if (config_.getCycleSlipConfig().gf_jump_m <= 0) return;   // silent unless armed (byte-identical)
    const GfJumpUserCounters& C = gf_jump_.counters;
    std::string elev;
    for (const auto& [b, tf] : C.by_elevation)
        elev += (elev.empty() ? "" : ", ") + std::to_string(b) + "-" + std::to_string(b + 10) + " "
              + std::to_string(tf[1]) + "/" + std::to_string(tf[0]);
    const double per_k = C.tests > 0 ? 1000.0 * static_cast<double>(C.flags) / static_cast<double>(C.tests) : 0.0;
    auto log = log_manager_.getLogger("rt_engine");
    log->info(
        "[RT] Geometry-free jump test ({}, m {}, card GFU): {} L1/L2 satellite-epoch(s), {} restart(s), {} for loss "
        "of lock; {} test(s), {} untested; terms GF own {} / cross-section {} / none {}, MW own {} "
        "(at the floor {}) / cross-section {} / none {}; exact law; {} flag(s) ({:.2f} per 1,000), {} rejected for no "
        "pair; {}; flags/tests by elevation {}; smallest p {:.2e} at {}",
        tag, config_.getCycleSlipConfig().gf_jump_m, C.sats_seen, C.restarts, C.lli_restarts, C.tests, C.untested,
        C.terms_warm[0], C.terms_cold[0], C.terms_none[0], C.terms_warm[1], C.terms_floored[1], C.terms_cold[1],
        C.terms_none[1],
        C.flags, per_k, C.rejects_no_pair, gf_jump_.resets.counts().text("an MW or LLI mandate"),
        elev.empty() ? std::string("none") : elev, C.min_p, C.min_p_id.empty() ? std::string("none") : C.min_p_id);
    if (!GfJumpWitness::armed(config_.getCycleSlipConfig())) return;
    log->info("[RT] Geometry-free jump test asks the other phases ({}): {}", tag, gf_jump_.witness.summary());
    if (gf_jump_.witness.neverRead())
        log->warn("[RT] Geometry-free jump test ({}): it is to ask the other phases and never read them, though flagged "
                  "satellites have L2C and L5.", tag);
}

// =====================================================================
// The step test on two phases of one frequency (estimation.cycle_slip.pair_step_cyc)
// =====================================================================

/**
 * @brief The pair-step test and its response (RealTimeEngineGfJump.cpp): where the difference of two phases of one
 *        frequency steps, the satellite's taken phases are reset, as the geometry-free jump test resets them.
 *        Every satellite is tested before the first reset.
 * @param ctx        The epoch context (modeled observations, the epoch time, the gap flag).
 * @param reset_sats Satellites another test resets this epoch (a coincident reset is counted).
 */
void RealTimeEngine::testPairSteps_(const RtEpochContext& ctx, const std::set<std::string>& reset_sats) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::set<std::string>& held = heldSatellites_();
    logHeldSetEdges(*log, ctx.epoch_prefix, "Pair step", pair_step_resets_.begin(held));
    const std::vector<PairStep> steps = pair_steps_.detect(
        ctx.modeled_obs, TimeUtils::continuousGpsSeconds(ctx.current_time), ctx.dt, ctx.gap_detected,
        config_.getCycleSlipConfig());
    for (const PairStep& s : steps) {
        const SlipReset reset = resetSlippedPhases_(s.satellite, { s.row->taken[0], s.row->taken[1] }, reset_sats);
        pair_step_resets_.add(reset);
        log->info("{}Pair step {} tow {:.1f}: {} less {} {:+.3f} cycle, bound {:.2f}, el {:.1f}; {}", ctx.epoch_prefix,
                  s.satellite, ctx.current_time.tow, s.row->phase, s.partner, s.step_cyc, s.bound_cyc, s.elevation,
                  reset.text("another test"));
        noteConsumerSatEvent_(s.satellite + "|" + s.row->phase, "pair_step");
    }
    pair_step_resets_.end(held);
}

/**
 * @brief The run-end line of the user's pair-step test (estimation.cycle_slip.pair_step_cyc).  Silent unless armed;
 *        a warning when armed and never tested.  Printed by @c logUserRunEndReport and @c flush().
 *
 * @param tag Where the line comes from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logPairStepSummary(const char* tag) const {
    const CycleSlipConfig& config = config_.getCycleSlipConfig();
    if (!PairStepDetector::armed(config)) return;   // silent unless armed (byte-identical)
    auto log = log_manager_.getLogger("rt_engine");
    log->info("[RT] Pair-step test ({}): {}; {}", tag, pair_steps_.summary(config),
              pair_step_resets_.counts().text("another test"));
    if (pair_steps_.neverTested(config))
        log->warn("[RT] Pair-step test ({}): a pair is armed and was never tested.", tag);
}

}  // namespace GnssProcessor
