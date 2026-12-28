/**
 * @file RealTimeEngineSsrBreaks.cpp
 * @brief SSR datum-break reactions for RealTimeEngine::processEpoch.
 *
 * The reactions to a change of the producer's datum: the solution generation (reactToGenerationChange), the
 * producer's status (logProducerStatus), the code biases (reinflateOnCodeBiasDisc), the clocks
 * (reinflateOnClockDisc) and the declared level steps (reactToDeclaredLevelSteps_), with the declared-roster
 * consumer.  Two groups that the driver calls between them have files of their own: the tests that keep a
 * satellite's phase (RealTimeEngineKeepHolds.cpp) and the phase-bias reactions (RealTimeEnginePhaseBiasStep.cpp).
 * The broadcast-baseline jump response
 * (reactToEphemerisJumps_) sits here too: it answers a change of the broadcast
 * record under the SSR rather than a step of the SSR itself.
 *
 * Order matters: reactToGenerationChange answers for all signals at once (a
 * producer restart re-realizes every bias and level, with disc counters
 * re-seeded to 0): it resets every ambiguity and re-inflates every receiver
 * code-bias state.  It must run before the per-signal handlers, which would
 * otherwise see 0->0 as "no change".  The SSR reactions are no-ops without SSR
 * content, so live RTCM streams stay byte-identical.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/Constants.hpp"           // the L1 reference frequency
#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"          // a phase signal's carrier
#include "config/NetworkConfigTypes.hpp"
#include "filter/StateKeySchema.hpp"      // the ambiguity keys
#include "math/TimeUtils.hpp"
#include "measurement/StateInitializer.hpp"
#include "products/LiveEphemerisStore.hpp" // the user's broadcast records
#include "products/SsrCorrectionStore.hpp"

#include <Eigen/Dense>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {
/// Cap on the ARC rows one consumer writes for freshness flips, so a pathological
/// wire cannot flood the log.  The counters record every flip regardless of the
/// cap.
constexpr long long kRosterFlipEventCap = 400;
}  // namespace

// ---------------------------------------------------------------------------
// The declared signal roster at the consumer
// ---------------------------------------------------------------------------

/// Read the producer's declared signal roster out of the SSR store once per
/// epoch, before @c computeModels, and hand it to the latch.
/// The latch is decided inside that call at a constellation's first
/// epoch, so a declaration that arrives later is too late, and the counters
/// record that.  No-op on every wire that carries no declaration (every
/// producer before the declared roster, every RTCM stream), which keeps a legacy
/// consumer byte-identical.
void RealTimeEngine::refreshDeclaredRoster_() {
    ++declared_roster_.counters.epochs;
    NetworkSignalDeclaration decl = ssrStore().declaredRoster();
    const bool changed = (decl != declared_roster_.declaration);
    if (decl.present) ++declared_roster_.counters.epochs_declared;
    if (changed) {
        if (declared_roster_.declaration.present) ++declared_roster_.counters.decl_changes;
        declared_roster_.declaration = std::move(decl);
    }
    // The latch is decided inside computeModels at a constellation's first epoch,
    // so the declaration must reach the model before that call.  It is handed
    // over on every change and on the first epoch, so a mid-run change also
    // reaches a constellation whose latch is not yet decided.
    if (changed || declared_roster_.counters.epochs == 1)
        ppp_model_->setDeclaredSignalRoster(declared_roster_.declaration,
                                            config_.consumerRosterLatch());

    if (declared_roster_.logged) return;
    // Log one line, once, in either direction: an armed knob on a wire that
    // carries no declaration is inert and reports it (standing invariant 4), and
    // a declaration arriving at an unarmed consumer is logged as the phase-5a
    // observatory.
    auto log = log_manager_.getLogger("rt_engine");
    if (declared_roster_.declaration.present) {
        declared_roster_.logged = true;
        log->info("[RT] Signal identity: the producer DECLARES its signal roster on this "
                  "wire: {}.  The consumer's band latch {} it (network.closed_loop."
                  "roster_latch {}), and every freshness flip is attributed against it.",
                  signalDeclarationSummary(declared_roster_.declaration),
                  config_.consumerRosterLatch() ? "FOLLOWS" : "is only COMPARED with",
                  config_.consumerRosterLatch() ? "armed" : "off");
    } else if (config_.consumerRosterLatch() && declared_roster_.counters.epochs > 1) {
        declared_roster_.logged = true;
        log->warn("[RT] Signal identity: network.closed_loop.roster_latch is armed but this "
                  "wire carries NO declared signal roster (the producer did not arm "
                  "network.ledger_emit), so the knob is INERT: the latch keeps the "
                  "consumer's own rule and every freshness flip keeps today's response.");
    }
}

/// Classify one fresh-to-stale (or stale-to-fresh) freshness flip against the
/// declaration and the family's presence on the wire, count it, and write an
/// @c ARC event carrying its identity, up to a per-run cap
/// (E3).
///
/// @param key       "sat|signal" (phase) or "CB|sat|signal" (code).
/// @param sat       Satellite id.
/// @param signal    RINEX signal.
/// @param cons      Constellation display name.
/// @param domain    "phase" or "code".
/// @param was_fresh The flag's previous value.
/// @param now_fresh Its value now.
/// @param on_wire   Whether an ungated read finds a record for this key.
/// @param t         Epoch time.
/// @return true when the flip is absent by declaration (the network declares
///         no family for this signal) and @c network.closed_loop.roster_latch
///         is armed: the one class whose response the declared roster
///         suppresses.  The reset reaction withholds its reset on true; the
///         carry and translation reactions record the flip and keep their
///         own answer.
bool RealTimeEngine::noteFreshnessFlip_(const std::string& key, const std::string& sat,
                                        const std::string& signal, const std::string& cons,
                                        const char* domain, bool was_fresh, bool now_fresh,
                                        bool on_wire, const GnssTime& t) {
    (void)key;
    ++declared_roster_.counters.flips;
    if (domain[0] == 'p') ++declared_roster_.counters.flips_phase; else ++declared_roster_.counters.flips_code;
    if (now_fresh) ++declared_roster_.counters.flip_to_fresh; else ++declared_roster_.counters.flip_to_stale;

    // The three-way split of E3, read in this order because each test is only
    // meaningful when the one before it failed:
    //   1. the declaration names no family for this signal at all: the network
    //      structurally does not carry it, so its absence is not a staleness;
    //   2. it does, but the store holds no record for this satellite: the family
    //      exists and is absent here (the dropouts of the multi-site consumer);
    //   3. a record exists and the age gate refused it: a genuine staleness.
    const bool have_decl = declared_roster_.declaration.present;
    const FlipAttribution att = signalDeclarationAttributeFlip(
        declared_roster_.declaration, cons, signal, domain[0] == 'p', on_wire);
    const char* cls = flipAttributionName(att);
    switch (att) {
    case FlipAttribution::NoDeclaration: ++declared_roster_.counters.flip_no_decl;    break;
    case FlipAttribution::Undeclared:    ++declared_roster_.counters.flip_undeclared; break;
    case FlipAttribution::OffWire:       ++declared_roster_.counters.flip_off_wire;   break;
    case FlipAttribution::Stale:         ++declared_roster_.counters.flip_stale;      break;
    }
    const bool undeclared = (att == FlipAttribution::Undeclared);

    if (declared_roster_.counters.flip_events < kRosterFlipEventCap) {
        ++declared_roster_.counters.flip_events;
        // Record the identity of the flip (satellite, signal, from, to, epoch)
        // on the ARC tier the other lifecycle edges use, for both edges
        // of the gate.
        if (consumer_trace_.armed)
            noteConsumerSatEvent_(sat + "|" + signal,
                                  now_fresh ? "flip_to_fresh" : "flip_to_stale");
        auto log = log_manager_.getLogger("rt_engine");
        log->info("[RT] ARC ssr_freshness_flip {} {} {} ({} -> {}) class={} on_wire={} "
                  "declared={} tow={:.1f}",
                  domain, sat, signal, was_fresh ? "fresh" : "stale",
                  now_fresh ? "fresh" : "stale", cls, on_wire ? 1 : 0,
                  have_decl ? 1 : 0, t.tow);
    } else {
        ++declared_roster_.counters.flip_events_suppressed;
    }
    // Only the Undeclared class is suppressed, and only with the knob armed (C2).
    return undeclared && config_.consumerRosterLatch();
}

std::string RealTimeEngine::chosenSignalsText() const {
    std::map<std::string, std::string> by_constellation;
    if (ppp_model_)
        for (const auto& choice : ppp_model_->exportCanonicalSignals())
            if (ppp_model_->canonicalDecided(choice.constellation)) by_constellation[choice.constellation] += " " + choice.signal;
    std::string out;
    for (const auto& [constellation, signals] : by_constellation)
        out += (out.empty() ? "" : ";") + constellation + signals;
    return out;
}

const PppModel::DeclaredLatchCounters& RealTimeEngine::declaredLatchCounters() const {
    return ppp_model_->declaredLatchCounters();
}

/**
 * @brief One INFO block with both censuses.  Silent when no
 *        declaration was ever seen and @c network.closed_loop.roster_latch is off,
 *        so a consumer of a wire without a declaration prints nothing.
 *
 * @param tag Where the line comes from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logRosterConsumerSummary(const char* tag) const {
    if (!ppp_model_) return;   // an engine that was never initialized has no census
    const auto& r = declared_roster_.counters;
    const auto& d = ppp_model_->declaredLatchCounters();
    // Silent when no declaration was ever seen and the knob is off: a consumer of
    // an earlier wire prints nothing, so its log is byte-identical.
    if (r.epochs_declared == 0 && !config_.consumerRosterLatch()) return;
    auto log = log_manager_.getLogger("rt_engine");
    log->info("[RT] Signal identity, declared roster ({}): {} of {} epoch(s) held a "
              "declaration ({} change(s)) -> latch compared {} cells: agree {} / differ {} "
              "(of which the consumer's own signal is NOT declared at all: {}) / none of "
              "the declared signals tracked {}; latch taken FROM the declaration {} / left "
              "on the consumer's own rule {} (roster_latch {})",
              tag, r.epochs_declared, r.epochs, r.decl_changes, d.compared, d.agree,
              d.differ, d.own_not_declared, d.none_tracked, d.from_roster, d.own_rule,
              config_.consumerRosterLatch() ? "ARMED" : "off");
    log->info("[RT] Signal identity, freshness flips ({}): {} total (phase {} / code {}; "
              "to stale {} / to fresh {}) -> UNDECLARED {} (the network carries no family "
              "for the signal) / OFF-WIRE {} (it does, and this satellite has no record) / "
              "STALE {} (a record exists and the age gate refused it) / unattributable {} "
              "(no declaration held); responses SUPPRESSED by the declaration {}; ARC rows "
              "{} ({} suppressed by the cap of {})",
              tag, r.flips, r.flips_phase, r.flips_code, r.flip_to_stale, r.flip_to_fresh,
              r.flip_undeclared, r.flip_off_wire, r.flip_stale, r.flip_no_decl,
              r.flip_suppressed, r.flip_events, r.flip_events_suppressed,
              kRosterFlipEventCap);
    if (config_.ssrPhaseBiasStepTranslate() || config_.ssrPhaseBiasDiscCarry())
        log->info("[RT] Signal identity: this consumer runs the phase-bias translation or the "
                  "declared-step carry as its phase-bias reaction.  The flip census above "
                  "counts its phase flips, but the declaration's suppression applies on the "
                  "reset path only: the carry and the translation answer every phase flip "
                  "through their own ledgers.");
}

/**
 * @brief Solution-generation id change -> global datum break (RTA-3).
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1648-1670); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::reactToGenerationChange(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;

    const auto gid = ssrStore().getGenerationId();
    if (gid) {
        if (last_ssr_generation_id_ != 0 && *gid != last_ssr_generation_id_) {
            log->warn("{}SSR solution-generation id changed ({} -> {}): producer restart / "
                      "global datum re-realization — resetting ALL network-corrected "
                      "ambiguities and re-inflating receiver code-bias states.",
                      epoch_prefix, last_ssr_generation_id_, *gid);
            const double reset_std = config_.getAmbiguityStd();
            std::vector<std::string> keys;   // copy: resetAmbiguity may touch the map
            keys.reserve(state_manager_->getAmbiguities().size());
            for (const auto& kv : state_manager_->getAmbiguities()) keys.push_back(kv.first);
            for (const auto& k : keys) state_manager_->resetAmbiguity(k, reset_std);
            // Record the global reset per ambiguity key, so the per-satellite rows
            // of that epoch show it and a mass reset is not mistaken for an
            // undeclared one.  No-op unarmed.
            if (consumer_trace_.armed)
                for (const auto& k : keys) {
                    const auto parts = StateKeys::parseAmbiguityKey(k);
                    if (!parts) continue;
                    noteConsumerSatEvent_(parts->satellite + "|" + parts->signal,
                                          "reset_gen");
                }
            const double cb_var =
                config_.codeBiasReinflateStd() * config_.codeBiasReinflateStd();
            std::vector<std::string> cb_keys;
            cb_keys.reserve(state_manager_->getCodeBiasStates().size());
            for (const auto& kv : state_manager_->getCodeBiasStates())
                cb_keys.push_back(kv.first);
            for (const auto& k : cb_keys)
                state_manager_->reinflateCodeBiasVariance(k, cb_var);
        }
        last_ssr_generation_id_ = *gid;
    }
}

/**
 * @brief Producer epoch-status heartbeat -> one log line per transition (RTA-10).
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1684-1699); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::logProducerStatus(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;

    const auto pst = ssrStore().getProducerStatus();
    if (pst && (!last_producer_status_ || *last_producer_status_ != pst->state)) {
        const char* from = last_producer_status_
                               ? NetworkProducerStatus::stateName(*last_producer_status_)
                               : "(none)";
        const char* to = NetworkProducerStatus::stateName(pst->state);
        if (pst->state == NetworkProducerStatus::State::Ok)
            log->info("{}Network producer status: {} -> {} (heartbeat tow {:.1f}).",
                      epoch_prefix, from, to, pst->time.tow);
        else
            log->warn("{}Network producer status: {} -> {} (heartbeat tow {:.1f}, "
                      "sigma0 {:.2f}, withheld [{}], {} sat(s) published).",
                      epoch_prefix, from, to, pst->time.tow, pst->sigma0,
                      pst->withheld, pst->n_sats_published);
        last_producer_status_ = pst->state;
    }
}

/**
 * @brief The built-in user's receiver-satellite code-bias state of (@p satellite, @p code) back to the prior
 *        when the stream's code bias of that pair steps (network.closed_loop.rx_sat_code_bias; card RSCBU).
 *
 * A reset, not a repair: the published bias the state was the deviation from has changed.  Counted by kind
 * and logged.  No-op unless armed on the derived consumer or when the pair has no state.
 *
 * @param satellite    Satellite ("G05").
 * @param code         Raw code signal of the stream record ("C1C").
 * @param flip         True for a freshness flip, false for a discontinuity counter.
 * @param epoch_prefix The epoch's log prefix.
 */
void RealTimeEngine::resetRxSatCodeBiasOnStep_(const std::string& satellite, const std::string& code,
                                               bool flip, const std::string& epoch_prefix) {
    if (!config_.userRxSatCodeBiasArmed()) return;   // the built-in user's key off: untouched
    if (!state_manager_->resetRxSatCodeBiasStateToPrior(StateKeys::makeRxSatCodeBiasKey(satellite, code)))
        return;
    ++(flip ? rx_sat_cb_resets_.flip : rx_sat_cb_resets_.disc);
    log_manager_.getLogger("rt_engine")->info(
        "{}RSCB return to the prior: {} {} (stream code-bias {})", epoch_prefix, satellite, code,
        flip ? "freshness flip" : "discontinuity");
}

/**
 * @brief The receiver-satellite code-bias family on the built-in user
 *        (network.closed_loop.rx_sat_code_bias; card RSCBU): one INFO line with the family's counters
 *        and its returns to the prior by kind, then one line per state with its final value and sd
 *        ("RSCB final <sat> <signal>: value <m>, sd <m>").  Silent unless armed on the derived consumer.
 *        Printed by @c logUserRunEndReport and @c flush().
 *
 * @param tag Where the lines come from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logRxSatCodeBiasSummary(const char* tag) const {
    if (!config_.userRxSatCodeBiasArmed() || !state_manager_) return;   // silent unless armed (byte-identical)
    auto log = log_manager_.getLogger("rt_engine");
    const auto& family = state_manager_->getRxSatCodeBiasStates();
    const Eigen::VectorXd& x = state_manager_->getStateVector();
    const Eigen::MatrixXd& P = state_manager_->getCovariance();
    const auto& c = state_manager_->rxSatCodeBiasCounters();
    log->info("[RT] Receiver-satellite code bias on the built-in user ({}): states {}, born {}, returns to the "
              "prior {} (wide-lane contradiction {}, stream discontinuity {}, freshness flip {}; satellites {})",
              tag, family.size(), c.born, c.reset, rx_sat_cb_resets_.wide_lane, rx_sat_cb_resets_.disc,
              rx_sat_cb_resets_.flip, c.reset_satellites);
    for (const auto& [key, raw_idx] : family) {
        const auto idx = static_cast<Eigen::Index>(raw_idx);
        if (idx >= x.size() || idx >= P.rows()) continue;
        const auto parts = StateKeys::parseRxSatCodeBiasKey(key);
        log->info("RSCB final {} {}: value {:+.4f} m, sd {:.4f} m", parts ? parts->satellite : key,
                  parts ? parts->signal : std::string(), x(idx), std::sqrt(std::max(P(idx, idx), 0.0)));
    }
}

/**
 * @brief SSR code-bias datum re-reference -> receiver code-bias reinflation.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1766-1868); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::reinflateOnCodeBiasDisc(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    if (config_.estimateIfb()) {
        const auto& ssr = ssrStore();
        const double cb_var =
            config_.codeBiasReinflateStd() * config_.codeBiasReinflateStd();
        const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
        const double bias_max_age  = config_.getSsrBiasMaxAge()
                                   * config_.getSsrBiasStaleHoldFactor();
        std::set<std::string> reref_systems;   // system-name prefixes whose datum stepped
        for (const auto& obs : modeled_obs) {
            for (const auto& kv : obs.modeled) {
                const std::string& code = kv.first;
                if (obsTypeOf(code) != ObsType::Code) continue;                // code obs only
                if (isIonoFreePairLabel(code)) continue;              // raw signal only
                if (auto c = ssr.getCodeBiasDiscontinuity(obs.satellite, code)) {
                    if (state_manager_->noteSsrDiscontinuity(
                            "CB|" + obs.satellite + "|" + code, *c)) {
                        reref_systems.insert(systemName(obs.system));
                        // The rx code-bias re-inflation is constellation-scoped, but
                        // the declaration that triggered it belongs to this (sat,
                        // signal), so the event is recorded there (no-op
                        // unarmed).
                        noteConsumerSatEvent_(obs.satellite + "|" + code, "reinflate_disc");
                        log->info("{}SSR code-bias discontinuity: {} {} (datum re-reference)",
                                  epoch_prefix, obs.satellite, code);
                        resetRxSatCodeBiasOnStep_(obs.satellite, code, false, epoch_prefix);
                    }
                }
                // Code analogue of the phase flip (A5, P1-4): with the bias
                // staleness gate on, a code bias that goes stale, or vanishes from
                // a wholesale-replacing producer push (no disc counter travels for
                // an absent signal), steps the applied ssr_bias_term by the full
                // bias with no counter change.  The near-frozen receiver code-bias
                // state would carry that step for many epochs, so a fresh↔absent
                // flip is treated like a datum re-reference and re-inflates.  With
                // the gate off there are no flips, so the output is byte-identical.
                if (bias_age_gate) {
                    const bool applied_now =
                        ssr.hasCodeBias(obs.satellite, code, obs.time, bias_max_age);
                    const std::string fkey = "CB|" + obs.satellite + "|" + code;
                    const auto it = ssr_code_bias_applied_.find(fkey);
                    if (it != ssr_code_bias_applied_.end() && it->second != applied_now) {
                        // Record and attribute the flip.  The code-bias dropouts of
                        // the multi-site consumer arrive through this edge, and the re-inflation it
                        // drives is an unbounded decoupling edge.  A signal the
                        // producer declares no family for is structurally absent, not
                        // stale, so its disappearance is not a datum re-reference.
                        const bool suppress = noteFreshnessFlip_(
                            fkey, obs.satellite, code,
                            systemName(obs.system), "code",
                            it->second, applied_now,
                            ssr.hasCodeBias(obs.satellite, code), obs.time);
                        if (suppress) {
                            ++declared_roster_.counters.flip_suppressed;
                            log->info("{}SSR code-bias freshness flip ({} -> {}) on {} {}: NOT a "
                                      "datum re-reference: the producer declares no code-bias "
                                      "family for this signal, so the receiver code-bias states "
                                      "are left alone",
                                      epoch_prefix, it->second ? "applied" : "absent",
                                      applied_now ? "applied" : "absent", obs.satellite, code);
                        } else {
                            reref_systems.insert(systemName(obs.system));
                            noteConsumerSatEvent_(obs.satellite + "|" + code,
                                                  "reinflate_flip");   // consumer satellite trace (no-op unarmed)
                            log->info("{}SSR code-bias freshness flip ({} -> {}): {} {} "
                                      "(re-inflating rx code-bias states)",
                                      epoch_prefix, it->second ? "applied" : "absent",
                                      applied_now ? "applied" : "absent",
                                      obs.satellite, code);
                            resetRxSatCodeBiasOnStep_(obs.satellite, code, true, epoch_prefix);
                        }
                    }
                    ssr_code_bias_applied_[fkey] = applied_now;
                }
            }
        }
        // Re-inflate every receiver code-bias state of each re-referenced
        // constellation (keys "<sys>_DCB" / "<sys>_IFB<band>").  The scope is the
        // constellation rather than the band so that it reaches the reference-band
        // DCB without a fragile signal->band->state-key mapping.  The receiver
        // clock cannot absorb that DCB step: the clock is shared across
        // constellations and across code and phase, so steering it injects a
        // transient into every other residual.  The few extra IFB/DCB states the
        // wider scope touches re-converge within an epoch or two from informative
        // code under the modest re-inflation variance.
        // Per-satellite scoping is not possible here (T3g): the receiver code-bias
        // states are per (system, band), and there is no per-satellite receiver
        // code-bias state.  A satellite's code bias sits on the satellite side and is
        // already per satellite in the SSR product; this reaction re-inflates the
        // receiver states that absorb the datum move.  A per-band scope could miss
        // the reference-band DCB described above, so it is not used.  The
        // per-satellite scoping that applies (the emitted satellite discontinuity)
        // lives on the producer side (markSatDiscontinuity).
        for (const auto& [key, idx] : state_manager_->getCodeBiasStates()) {
            (void)idx;
            for (const std::string& sys : reref_systems) {
                if (key.rfind(sys + "_", 0) == 0) {
                    state_manager_->reinflateCodeBiasVariance(key, cb_var);
                    break;
                }
            }
        }
    } else {
        // With estimate_ifb off there are no receiver code-bias states to absorb a
        // network code-bias datum re-reference.  For a standalone consumer of a network
        // product that emits satellite code biases this is a misconfiguration that would
        // otherwise go unreported (the closed-loop consumer inherits estimate_ifb=true
        // from the producer, so it is not affected).  Warn once if the stream carries a
        // network code-bias discontinuity counter (A5 part b).
        if (!warned_ssr_cb_no_ifb_) {
            const auto& ssr = ssrStore();
            for (const auto& obs : modeled_obs) {
                bool hit = false;
                for (const auto& kv : obs.modeled) {
                    const std::string& code = kv.first;
                    if (obsTypeOf(code) != ObsType::Code || isIonoFreePairLabel(code)) continue;
                    if (ssr.getCodeBiasDiscontinuity(obs.satellite, code)) { hit = true; break; }
                }
                if (hit) {
                    log->warn("{}Consuming NETWORK satellite code biases but estimation.estimate_ifb "
                              "is OFF — no receiver code-bias state exists to absorb a code-bias datum "
                              "re-reference; enable estimate_ifb for a standalone network-code-bias "
                              "consumer (the closed-loop consumer inherits it automatically).",
                              epoch_prefix);
                    warned_ssr_cb_no_ifb_ = true;
                    break;
                }
            }
        }
    }
}

/**
 * @brief SSR clock datum re-reference -> receiver-clock note + scoped ISB re-inflation (A2).
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1889-1943); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::reinflateOnClockDisc(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const auto& ssr = ssrStore();
    const double isb_std = config_.clockDiscIsbReinflateStd();
    std::set<std::string> reref_isb;   // ISB system names whose clock datum stepped
    std::set<std::string> present_isb; // all non-reference ISBs observed this epoch
    bool reference_stepped = false;    // a reference-constellation (GPS) clock re-referenced
    for (const auto& obs : modeled_obs) {
        if (isb_std > 0.0) {
            const std::string sn = StateInitializer::systemToIsbName(obs.system);
            if (!sn.empty()) present_isb.insert(sn);
        }
        if (auto c = ssr.getClockDiscontinuity(obs.satellite)) {
            if (state_manager_->noteSsrDiscontinuity("SC|" + obs.satellite, *c)) {
                // The clock declaration applies to this satellite.  The reaction
                // below is necessarily constellation-scoped (one receiver clock, one
                // ISB per constellation; see the T3g note below), so the row records
                // that the declaration arrived and whether the consumer's only
                // possible response fires: "reinflate_isb" with
                // estimation.clock_disc_isb_reinflate_std > 0, "reinflate_isb_skipped"
                // at 0 (the default), where the declaration is noted and nothing is
                // re-inflated.
                if (isb_std > 0.0)
                    noteConsumerSatEvent_(obs.satellite + "|CLK", "reinflate_isb");
                else
                    noteConsumerSatEvent_(obs.satellite + "|CLK", "reinflate_isb_skipped");
                log->info("{}SSR clock discontinuity: {} (datum re-reference)",
                          epoch_prefix, obs.satellite);
                // A receiver clock estimated fresh each epoch (white noise)
                // re-absorbs the common-mode part with no action; the ISB
                // re-inflation below handles the differential part.
                // The clock discontinuity is detected per satellite
                // (getClockDiscontinuity(obs.satellite)), but the receiver-side
                // reaction cannot be per satellite: there is one ISB per
                // constellation and one shared receiver clock, with no per-satellite
                // receiver clock or ISB state.  The constellation scope below is the
                // finest granularity available (T3g).
                if (isb_std > 0.0) {
                    const std::string sys_name =
                        StateInitializer::systemToIsbName(obs.system);
                    if (!sys_name.empty()) {
                        // Non-reference constellation stepped: the differential
                        // lands on its own ISB, so only that one is re-inflated.
                        reref_isb.insert(sys_name);
                    } else {
                        // Reference constellation (GPS) re-referenced: the receiver
                        // clock absorbs the common mode, but the step lands
                        // differentially on every non-reference ISB (each is defined
                        // relative to the GPS datum).  systemToIsbName(GPS) is "", so
                        // scoping to it would re-inflate nothing and leave every
                        // Galileo/GLONASS/BeiDou ISB carrying the step for many
                        // epochs, which is the GPS-to-non-reference offset this
                        // handler exists to correct.  Mark the reference step; the
                        // ISBs are re-inflated below.
                        reference_stepped = true;
                    }
                }
            }
        }
    }
    // On a reference re-reference, every allocated non-reference ISB is re-inflated,
    // observed this epoch or not.  The ISB is a difference of two clock datums, and the
    // declaration is consumed once per satellite, so an ISB whose constellation is absent
    // from the step epoch would otherwise return stale by the whole step.
    const std::set<std::string> isbs =
        isbReinflationSet(reference_stepped, reref_isb,
                          state_manager_->getSystemTimeOffsetStates());
    if (reference_stepped && !isbs.empty())
        log->info("{}Reference (GPS) clock re-reference — re-inflating {} "
                  "non-reference ISB variance(s) for the differential step ({} observed "
                  "this epoch; every allocated ISB is re-inflated).",
                  epoch_prefix, isbs.size(), present_isb.size());
    for (const std::string& sys : isbs)
        state_manager_->reinflateSystemTimeOffsetVariance(sys, isb_std * isb_std);
}

/**
 * @brief Log this consumer's state-manager re-inflation counters.
 *
 * One line, "[RT] state re-inflations (<tag>): code_bias raised=N kept=M | isb ... |
 * iono ... | iono_rate ... | sat_bias ... | sat_phase_bias ... | sat_clock ...", on the
 * @c rt_engine logger.  A nonzero kept count names a re-inflation that left a larger
 * current variance in place, where the earlier rule would have lowered it.
 *
 * @param tag Where the line comes from ("end of run", "closed loop", "end of replay").
 */
void RealTimeEngine::logReinflateSummary(const char* tag) const {
    if (!state_manager_) return;
    log_manager_.getLogger("rt_engine")->info(
        "[RT] state re-inflations ({}): {}", tag,
        StateManager::reinflateSummary(state_manager_->reinflateCounters()));
    if (config_.ssrLevelStepInflate())
        log_manager_.getLogger("rt_engine")->info(
            "[RT] declared level steps ({}): {} (satellite, epoch) above the dead "
            "band, {} answered along the phase-blind direction, {} refused; mean sigma "
            "{:.4f} m, max {:.4f} m, scale k {:.2f}.",
            tag, level_steps_.events, level_steps_.inflated, level_steps_.refused,
            level_steps_.inflated > 0
                ? level_steps_.sigma_sum_m / static_cast<double>(level_steps_.inflated) : 0.0,
            level_steps_.sigma_max_m, config_.ssrLevelStepInflateK());
}

/**
 * @brief Answer a declared code-level step (processing.ssr_level_step_inflate).
 *
 * For each satellite of this epoch whose declared step totals in the SSR store moved
 * since the engine last read them (the first reading only records), the change of
 * each of its code signals' prediction is -(clock step) + (that signal's code-bias
 * step), and sigma is the largest.  The engine's covariance then gains
 * (k sigma)^2 v v^T along the satellite's phase-blind direction v (ionosphere +1,
 * each phase ambiguity +alpha_f): the direction an undifferenced consumer absorbed the
 * old code level in, which the next epochs' code rows re-determine while the phase
 * rows stay as they were.  No-op when unarmed.
 */
void RealTimeEngine::reactToDeclaredLevelSteps_(RtEpochContext& ctx) {
    if (!config_.ssrLevelStepInflate() || !state_manager_) return;
    constexpr double kDeadBandM = 1e-4;
    const auto& ssr = ssrStore();
    // This epoch's raw code and phase signals per satellite (combinations skipped).
    std::map<std::string, std::pair<std::set<std::string>, std::set<std::string>>> sigs;
    for (const auto& obs : ctx.modeled_obs) {
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (code.size() != 3) continue;
            if (obsTypeOf(code) == ObsType::Code)       sigs[obs.satellite].first.insert(code);
            else if (obsTypeOf(code) == ObsType::Phase) sigs[obs.satellite].second.insert(code);
        }
    }
    std::vector<std::pair<std::vector<std::pair<int, double>>, double>> inflations;
    for (const auto& [sat, cp] : sigs) {
        const auto cur = ssr.getDeclaredLevelSteps(sat);
        const SsrCorrectionStore::DeclaredLevelSteps now =
            cur ? *cur : SsrCorrectionStore::DeclaredLevelSteps{};
        auto it = level_steps_.seen.find(sat);
        if (it == level_steps_.seen.end()) {   // the first reading only records
            level_steps_.seen.emplace(sat, now);
            continue;
        }
        const double d_clock = now.clock_m - it->second.clock_m;
        double sigma = 0.0;
        for (const std::string& c : cp.first) {
            double d_bias = 0.0;
            if (const auto a = now.bias_m.find(c); a != now.bias_m.end()) d_bias += a->second;
            if (const auto b = it->second.bias_m.find(c); b != it->second.bias_m.end())
                d_bias -= b->second;
            sigma = std::max(sigma, std::abs(-d_clock + d_bias));
        }
        it->second = now;
        if (!(sigma > kDeadBandM)) continue;
        ++level_steps_.events;
        const int iono_idx = state_manager_->getIonosphereIndex(sat);
        if (iono_idx < 0 || !(state_manager_->getStateVariance(iono_idx) > 0.0)) {
            ++level_steps_.refused;   // no ionosphere state, or a frozen (pivot) row
            continue;
        }
        std::vector<std::pair<int, double>> v;
        v.emplace_back(iono_idx, 1.0);
        for (const std::string& ph : cp.second) {
            const int ai = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, ph));
            if (ai < 0) continue;
            const double lam = bandNominalWavelengthMeters(classifySignalForSat(sat, ph).band);
            if (!(lam > 0.0)) continue;
            const double f = Constants::SPEED_OF_LIGHT / lam;
            v.emplace_back(ai, (Constants::GPS_L1_FREQ * Constants::GPS_L1_FREQ) / (f * f));
        }
        if (v.size() < 2) {   // without an ambiguity the direction is not phase-blind
            ++level_steps_.refused;
            continue;
        }
        const double s = config_.ssrLevelStepInflateK() * sigma;
        inflations.emplace_back(std::move(v), s * s);
        ++level_steps_.inflated;
        level_steps_.sigma_sum_m += sigma;
        level_steps_.sigma_max_m  = std::max(level_steps_.sigma_max_m, sigma);
        noteConsumerSatEvent_(sat + "|LVL", "level_step_inflate");
    }
    if (inflations.empty()) return;
    Eigen::MatrixXd P = state_manager_->getCovariance();
    for (const auto& [v, var] : inflations)
        for (const auto& [i, ci] : v)
            for (const auto& [j, cj] : v) P(i, j) += var * ci * cj;
    state_manager_->setCovariance(P);
}

// ---------------------------------------------------------------------------
// Broadcast-baseline jumps
// ---------------------------------------------------------------------------

/**
 * @brief Answer a broadcast-baseline jump (processing.ephemeris_jump_reseed).
 *
 * For each satellite of this epoch whose orbit came from the live broadcast store
 * (@c PppObservation::live_orbit; an SP3-modelled satellite is not tested), the
 * broadcast record its geometry uses (the selection @c Geometry makes: the version
 * matching the SSR orbit IOD when held) is handed to eph_jump_.ledger.  A change of
 * the record's orbit or clock content is
 * logged with both sources and the modelled-range change Δρ.  When |Δρ| exceeds
 * the threshold, the states that absorbed the old record's range are re-seeded
 * (reseedAfterEphemerisJump_): the satellite itself, or, when it is a
 * between-satellite pivot, every other satellite of its constellation, whose
 * single-differenced states all carry the pivot's range.  Runs before the
 * measurement update, so this epoch's rows re-determine the states.  No-op when
 * unarmed.
 */
void RealTimeEngine::reactToEphemerisJumps_(RtEpochContext& ctx) {
    if (!config_.ephemerisJumpReseed() || !state_manager_) return;
    const auto& store = LiveEphemerisStore::getInstance();
    if (store.isEmpty()) return;
    auto log = log_manager_.getLogger("rt_engine");
    eph_jump_.ledger.setThreshold(config_.ephemerisJumpThresholdM());

    // The pivot of each constellation under between-satellite differencing.
    const std::map<std::string, std::string> no_pivots;
    const auto& pivots = (config_.enableBetweenSatelliteSd() && meas_model_)
                       ? meas_model_->getBssdPivotSatellites() : no_pivots;
    auto source = [](bool from_igs) { return from_igs ? "IGS stream" : "receiver"; };

    const double ssr_max_age = config_.getSsrMaxAge();
    std::vector<EphemerisJumpLedger::Event> jumps;
    for (const auto& obs : ctx.modeled_obs) {
        // A broadcast record moves the modelled range only when the orbit came from
        // it; a satellite modelled from an SP3 this epoch is not tested.
        if (!obs.live_orbit) continue;
        // The record Geometry's broadcast fallback selects: the version the SSR orbit
        // correction names when one is held, otherwise the closest toe.
        const auto ssr = ssrStore().getOrbitClock(obs.satellite, ctx.current_time, ssr_max_age);
        const int ssr_iode = (ssr && ssr->has_orbit) ? ssr->iode : -1;
        const auto rec = store.selectedRecord(obs.satellite, ctx.current_time, ssr_iode);
        if (!rec) continue;
        const auto ev = eph_jump_.ledger.observe(obs.satellite, *rec, ctx.current_time,
                                                 ppp_state_.position);
        if (!ev) continue;
        if (ev->jump) {
            jumps.push_back(*ev);
        } else if (!ev->decided) {
            log->info("{}EPH-CHANGE {}: {} record iode {} -> {} record iode {}: the old record "
                      "is not evaluable at this epoch, so the change is not tested",
                      ctx.epoch_prefix, ev->satellite, source(ev->old_from_igs), ev->old_iode,
                      source(ev->new_from_igs), ev->new_iode);
        } else if (ev->sourceSwitched()) {
            log->info("{}EPH-SOURCE-SWITCH {}: {} record iode {} -> {} record iode {}, "
                      "modelled range {:+.3f} m",
                      ctx.epoch_prefix, ev->satellite, source(ev->old_from_igs), ev->old_iode,
                      source(ev->new_from_igs), ev->new_iode, ev->range_jump_m);
        } else {
            log->debug("{}EPH-CHANGE {}: iode {} -> {}, modelled range {:+.3f} m",
                       ctx.epoch_prefix, ev->satellite, ev->old_iode, ev->new_iode,
                       ev->range_jump_m);
        }
    }
    if (jumps.empty()) return;

    // Every satellite holding a state this epoch, for the pivot case.
    std::set<std::string> state_sats;
    for (const auto& kv : state_manager_->getIonosphereStates()) state_sats.insert(kv.first);
    for (const auto& kv : state_manager_->getSatBiasStates())
        state_sats.insert(kv.first.substr(0, kv.first.find('|')));
    for (const auto& kv : state_manager_->getAmbiguities())
        state_sats.insert(kv.first.substr(0, kv.first.find('_')));

    for (const auto& ev : jumps) {
        const std::string cons = systemName(systemOfSat(ev.satellite));
        const auto pit = pivots.find(cons);
        const bool is_pivot = pit != pivots.end() && pit->second == ev.satellite;
        if (is_pivot) ++eph_jump_.pivot_jumps;
        const std::set<std::string> targets =
            ephemerisJumpTargets(ev.satellite, is_pivot, state_sats);
        int n_amb = 0;
        std::string names;
        for (const std::string& sat : targets) {
            n_amb += reseedAfterEphemerisJump_(sat, std::abs(ev.range_jump_m));
            noteConsumerSatEvent_(sat + "|EPH", "eph_jump_reseed");
            if (!names.empty()) names += ",";
            names += sat;
        }
        log->warn("{}EPH-JUMP {}: {} record iode {} -> {} record iode {} moves the modelled "
                  "range by {:+.3f} m (threshold {:.1f} m): re-seeded {}{} ({} ambiguities "
                  "reset)",
                  ctx.epoch_prefix, ev.satellite, source(ev.old_from_igs), ev.old_iode,
                  source(ev.new_from_igs), ev.new_iode, ev.range_jump_m, eph_jump_.ledger.threshold(),
                  is_pivot ? fmt::format("the {} pivot's partners ", cons) : std::string(),
                  names.empty() ? std::string("nothing (no state)") : names, n_amb);
    }
}

/**
 * @brief Re-seed one satellite's states after a broadcast-baseline jump.
 *
 * Ionosphere (and its rate) and satellite-bias variances are raised to at least
 * the jump's square, and every ambiguity of the satellite is reset at a standard
 * deviation of at least the jump (pending a geometry seed).  The state values are
 * kept: with the raised variance the next update moves them to what the new record
 * explains.  States that do not exist are skipped by the primitives.
 *
 * @param sat    Satellite id.
 * @param jump_m |Δρ| of the jump (m).
 * @return The number of ambiguities reset.
 */
int RealTimeEngine::reseedAfterEphemerisJump_(const std::string& sat, double jump_m) {
    const double var = jump_m * jump_m;
    state_manager_->reinflateIonosphereVariance(sat, var);
    // Constant-velocity model: decorrelate the companion rate too (no-op unless the
    // ionosphere rate is estimated; 0.0 selects its initial variance).
    state_manager_->reinflateIonosphereRateVariance(sat, 0.0);
    state_manager_->reinflateSatBiasVariancesForSat(sat, var);
    std::vector<std::string> amb_keys;   // copy: resetAmbiguity may touch the map
    for (const auto& kv : state_manager_->getAmbiguities())
        if (kv.first.substr(0, kv.first.find('_')) == sat) amb_keys.push_back(kv.first);
    const double amb_std = std::max(config_.getAmbiguityStd(), jump_m);
    int n = 0;
    for (const auto& k : amb_keys)
        if (state_manager_->resetAmbiguity(k, amb_std)) ++n;
    ++eph_jump_.reseeded_sats;
    eph_jump_.amb_resets += n;
    return n;
}

/**
 * @brief The satellites whose states a jump of @p sat re-seeds.
 *
 * @p sat alone, unless it is its constellation's between-satellite pivot: then
 * every satellite of that constellation in @p state_sats except the pivot.
 *
 * @param sat        The satellite whose record jumped.
 * @param is_pivot   @p sat is the pivot of its constellation.
 * @param state_sats Satellites holding any state (ionosphere, satellite bias or
 *                   ambiguity) this epoch.
 * @return The satellites to re-seed.
 */
std::set<std::string> RealTimeEngine::ephemerisJumpTargets(
        const std::string& sat, bool is_pivot, const std::set<std::string>& state_sats) {
    if (!is_pivot) return { sat };
    const std::string cons = systemName(systemOfSat(sat));
    std::set<std::string> out;
    for (const std::string& s : state_sats)
        if (s != sat && systemName(systemOfSat(s)) == cons) out.insert(s);
    return out;
}

void RealTimeEngine::logEphemerisJumpSummary_(const char* tag) const {
    if (!config_.ephemerisJumpReseed()) return;
    const auto& c = eph_jump_.ledger.counters();
    log_manager_.getLogger("rt_engine")->info(
        "[RT] broadcast-baseline jumps ({}): {} record change(s), {} source switch(es); "
        "{} below {:.1f} m, {} undecided, {} jump(s) ({} of a pivot); {} satellite re-seed(s), "
        "{} ambiguity reset(s); largest |range change| {:.3f} m{}{}; closure {}.",
        tag, c.record_changes, c.source_switches, c.below_threshold, eph_jump_.ledger.threshold(),
        c.undecided, c.jumps, eph_jump_.pivot_jumps, eph_jump_.reseeded_sats, eph_jump_.amb_resets,
        c.max_abs_jump_m, c.max_jump_satellite.empty() ? "" : " on ",
        c.max_jump_satellite, c.closureHolds() ? "holds" : "BROKEN");
}

std::set<std::string> RealTimeEngine::isbReinflationSet(
        bool reference_stepped, const std::set<std::string>& stepped,
        const std::map<std::string, size_t>& allocated) {
    std::set<std::string> out = stepped;   // a set: one entry per ISB, once per epoch
    if (reference_stepped)
        for (const auto& [sys, idx] : allocated) {
            (void)idx;
            out.insert(sys);
        }
    return out;
}

} // namespace GnssProcessor
