/**
 * @file RealTimeEnginePhaseBiasStep.cpp
 * @brief The user's reactions to a step or a hold of the stream's phase biases.
 *
 * resetOnPhaseBiasDisc is the driver's one call: it handles the held keys first (reactToPbHold_), then answers a
 * discontinuity or a freshness flip in one of three ways, chosen by the configuration:
 *  - the reset of the ambiguity (the default, in resetOnPhaseBiasDisc itself);
 *  - the carry of a declared step into the ambiguity (carryOnPhaseBiasDisc_);
 *  - the translation of every step of the applied value, declared or not (translatePhaseBiasStep_).
 * The ledgers decide (realtime/PbDiscCarryLedger.hpp, PbStepTranslateLedger.hpp, PbHoldLedger.hpp); this file reads the
 * stream, applies and reports.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"
#include "filter/StateKeySchema.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/PbDiscCarryLedger.hpp"
#include "realtime/PbHoldLedger.hpp"
#include "realtime/PbStepTranslateLedger.hpp"

#include <string>
#include <vector>

namespace GnssProcessor {

/**
 * @brief SSR phase-bias discontinuity / freshness flip -> ambiguity reset.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1708-1751); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::resetOnPhaseBiasDisc(RtEpochContext& ctx) {
    // Held keys are handled first, keyed on the data rather than on a consumer
    // knob: the consumer cannot know that the producer armed network.emit_pb_hold,
    // it can only read SsrPhaseBiasEntry::hold_generation.  Every key handled
    // there lands in ctx.pb_hold_handled and is skipped by whichever of the three
    // reactions below runs, so each key is visited once per epoch (the same
    // guarantee the PBT-before-CC dispatch gives).  With an unheld product the set
    // stays empty and all three bodies are unchanged.
    reactToPbHold_(ctx);
    // With the step translation armed, it replaces the whole reaction for declared
    // and undeclared steps alike, so it is dispatched before the declared-step carry.
    // That precedence is what gives the once-only guarantee when both knobs are
    // on: one seam reacts per epoch, it visits each (sat, signal) key once, and
    // PbStepTranslateLedger::react makes at most one shiftAmbiguity call per cell.
    // carryOnPhaseBiasDisc_ is then never entered, so a declared step cannot be
    // translated twice.
    if (config_.ssrPhaseBiasStepTranslate()) { translatePhaseBiasStep_(ctx); return; }
    // With the declared-step carry armed, the whole reaction is the carry seam;
    // everything below is the original reset path, verbatim.
    if (config_.ssrPhaseBiasDiscCarry()) { carryOnPhaseBiasDisc_(ctx); return; }

    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const auto& ssr = ssrStore();
    const double reset_std = config_.getAmbiguityStd();
    const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
    // Stale hold (A5): probe with the same effective limit the apply site uses
    // (hold_factor × max_age), so the flip detector fires when the applied
    // ssr_bias_term steps: once per real outage, not once per provider-update
    // cycle hovering near max_age.
    const double bias_max_age  = config_.getSsrBiasMaxAge()
                               * config_.getSsrBiasStaleHoldFactor();
    const bool   presence_on_hold = config_.ssrPbHoldPresenceFlip();
    for (const auto& obs : modeled_obs) {
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase) continue;             // phase only
            if (isIonoFreePairLabel(code)) continue;           // raw signal only
            const std::string key = obs.satellite + "|" + code;
            // A key the hold seam claimed skips the discontinuity-counter reaction,
            // which the hold owns.  With processing.ssr_pb_hold_presence_flip
            // off it skips the A5 edge below as well; armed, that edge runs as on an
            // unheld key.
            const bool claimed = ctx.pb_hold_handled.count(key) > 0;
            if (claimed && !presence_on_hold) continue;
            if (!claimed) {
                if (auto pb = ssr.getPhaseBias(obs.satellite, code)) {
                    if (state_manager_->noteSsrDiscontinuity(
                            key, pb->discontinuity_counter)) {
                        state_manager_->resetAmbiguity(StateKeys::makeAmbiguityKey(obs.satellite, code), reset_std);
                        noteConsumerSatEvent_(key, "reset_disc");   // consumer satellite trace (no-op unarmed)
                        noteAmbLevelDisturbed_(obs.satellite);      // ambiguity level check (no-op unarmed)
                        log->info("{}SSR phase-bias discontinuity: reset {} {}",
                                  epoch_prefix, obs.satellite, code);
                    }
                }
            }
            // With the bias staleness gate on, a phase bias that goes stale (age-gated
            // out) mid-arc and later returns steps the applied ssr_bias_term by the
            // full bias with no producer disc-counter change; the ambiguity would
            // absorb the jump unannounced and the next AR would fix a wrong integer.
            // Track whether the bias is currently applied (fresh within the gate) and
            // reset the ambiguity on any fresh↔stale flip, so the step re-floats.
            // With the gate off there are no flips, so the output is byte-identical
            // (A5, P1-4).
            if (bias_age_gate) {
                const bool applied_now =
                    static_cast<bool>(ssr.getPhaseBias(obs.satellite, code, obs.time, bias_max_age));
                const auto it = ssr_phase_bias_applied_.find(key);
                if (it != ssr_phase_bias_applied_.end() && it->second != applied_now) {
                    // The flip is recorded as an ARC row naming the satellite, the
                    // signal, both sides of the edge and the epoch, and attributed
                    // against the producer's declared roster and the family's
                    // presence on the wire.  The attribution also decides the
                    // response: a signal the network declares no family for is
                    // structurally absent, not stale, so resetting its ambiguity
                    // would re-float on a non-event.  Suppression needs
                    // network.closed_loop.roster_latch and a declaration, so every
                    // earlier wire keeps the existing reaction unchanged.
                    const bool suppress = noteFreshnessFlip_(
                        key, obs.satellite, code, systemName(obs.system),
                        "phase", it->second, applied_now,
                        static_cast<bool>(ssr.getPhaseBias(obs.satellite, code)),
                        obs.time);
                    countPbHoldPresenceEdge_(key, applied_now, suppress);
                    if (suppress) {
                        ++declared_roster_.counters.flip_suppressed;
                        log->info("{}SSR phase-bias freshness flip ({} -> {}) on {} {}: NOT a "
                                  "staleness: the producer declares no phase-bias family for "
                                  "this signal, so the ambiguity is left alone",
                                  epoch_prefix, it->second ? "fresh" : "stale",
                                  applied_now ? "fresh" : "stale", obs.satellite, code);
                    } else {
                        state_manager_->resetAmbiguity(StateKeys::makeAmbiguityKey(obs.satellite, code), reset_std);
                        noteConsumerSatEvent_(key, "reset_flip");   // consumer satellite trace (no-op unarmed)
                        noteAmbLevelDisturbed_(obs.satellite);      // ambiguity level check (no-op unarmed)
                        log->info("{}SSR phase-bias freshness flip ({} -> {}): reset {} {}",
                                  epoch_prefix, it->second ? "fresh" : "stale",
                                  applied_now ? "fresh" : "stale", obs.satellite, code);
                    }
                }
                ssr_phase_bias_applied_[key] = applied_now;
            }
        }
    }
}

/// What the wire says of one phase bias at this epoch, as the carry and the translation both read it.
struct RealTimeEngine::PhaseBiasOnWire {
    bool   bump;            ///< The disc counter changed (never for a key the hold claimed).
    bool   applied_now;     ///< The measurement model applies a bias this epoch.
    double applied_now_m;   ///< The value it applies (m); 0 when it applies none.
    bool   flip;            ///< It applied one at the last epoch and none now, or the reverse (age gate on).
};

RealTimeEngine::PhaseBiasOnWire RealTimeEngine::readPhaseBiasOnWire_(const PppObservation& obs, const std::string& code,
                                                                     const std::string& key, bool claimed) {
    const auto& ssr = ssrStore();
    const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
    const double bias_max_age  = config_.getSsrBiasMaxAge()
                               * config_.getSsrBiasStaleHoldFactor();
    // The disc-counter bump: the ungated read, exactly as the reset path.
    bool bump = false;
    if (!claimed)
        if (auto pb = ssr.getPhaseBias(obs.satellite, code))
            bump = state_manager_->noteSsrDiscontinuity(key, pb->discontinuity_counter);

    // The value the model applies this epoch (the model's own read).
    const auto applied = bias_age_gate
        ? ssr.getPhaseBias(obs.satellite, code, obs.time, bias_max_age)
        : ssr.getPhaseBias(obs.satellite, code);
    const bool   applied_now   = static_cast<bool>(applied);
    const double applied_now_m = applied ? applied->bias_m : 0.0;

    // The A5 freshness flip, on the same flag memory the reset path keeps
    // (and the RT snapshot restores); only tracked under the gate.
    bool flip = false;
    if (bias_age_gate) {
        const auto it = ssr_phase_bias_applied_.find(key);
        flip = (it != ssr_phase_bias_applied_.end() && it->second != applied_now);
    }
    return { bump, applied_now, applied_now_m, flip };
}

void RealTimeEngine::notePhaseBiasFlip_(const PppObservation& obs, const std::string& code, const std::string& key,
                                        bool applied_now) {
    const auto& ssr = ssrStore();
    (void)noteFreshnessFlip_(key, obs.satellite, code, systemName(obs.system),
                             "phase", !applied_now, applied_now,
                             static_cast<bool>(ssr.getPhaseBias(obs.satellite, code)),
                             obs.time);
    countPbHoldPresenceEdge_(key, applied_now, false);
}

/**
 * @brief SSR phase-bias discontinuity / freshness flip -> ambiguity carry
 *        (amb -= Δ), the knob-on counterpart of resetOnPhaseBiasDisc.
 *
 * New code, not a relocation.  The per-key sweep matches the reset reaction
 * (the raw phase signals of every modeled satellite, the same ungated read for
 * the disc counter and the same gated (hold_factor × max_age) read for the A5
 * applied flag) and adds the value the measurement model applies this epoch,
 * taken with the same read the model makes (MeasurementModel.cpp ssr_bias_term:
 * gated ⇒ getPhaseBias(sat, code, obs.time, max_age); ungated otherwise; 0 when
 * it yields nothing).  Δ = applied_now − applied_prev is one translation per
 * event, whether the event is a counter bump, a flip, or both in the same epoch.
 * PbDiscCarryLedger::react decides and mutates; a refusal takes the existing reset.
 *
 * Update site: the ledger's record() runs at the tail of each key's iteration,
 * after the reaction.  This epoch's Δ is therefore taken against the value the
 * model applied at the previous update, and the next epoch's Δ against the
 * value the update after this reaction is about to apply.  The A5 flag map is
 * refreshed at the same site with the same value the reset path would write.
 *
 * With processing.ssr_phase_bias_disc_carry armed, resetOnPhaseBiasDisc runs this instead of its reset body.
 */
void RealTimeEngine::carryOnPhaseBiasDisc_(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const double reset_std = config_.getAmbiguityStd();
    const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
    const bool basis_nlwl = (config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl);
    const bool bssd       = config_.enableBetweenSatelliteSd();
    const bool presence_on_hold = config_.ssrPbHoldPresenceFlip();
    for (const auto& obs : modeled_obs) {
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase) continue;             // phase only
            if (isIonoFreePairLabel(code)) continue;           // raw signal only
            const std::string key     = obs.satellite + "|" + code;
            // A claimed key: the hold owns its counter; armed, its A5 edge
            // is carried here as an unheld key's is.
            const bool claimed = ctx.pb_hold_handled.count(key) > 0;
            if (claimed && !presence_on_hold) continue;
            const std::string amb_key = StateKeys::makeAmbiguityKey(obs.satellite, code);

            const auto [bump, applied_now, applied_now_m, flip] = readPhaseBiasOnWire_(obs, code, key, claimed);
            if (flip) {
                // The flip census and its ARC row, as on the reset path.  Its
                // suppression verdict is not applied: the carry shifts the ambiguity
                // by the step it applies and keeps its convergence, so a flip of a
                // family the network does not declare costs no re-float to avoid.
                notePhaseBiasFlip_(obs, code, key, applied_now);
            }

            const auto d = pb_step_.carry.react(*state_manager_, key, amb_key, bump, flip,
                                                applied_now_m, basis_nlwl, bssd, reset_std);
            // Any action other than None wrote this key (a carry shifts the value, a
            // refusal resets it), so the level window for this satellite restarts
            //.
            if (d.action != PbDiscCarryLedger::Action::None)
                noteAmbLevelDisturbed_(obs.satellite);          // ambiguity level check (no-op unarmed)
            using A = PbDiscCarryLedger::Action;
            switch (d.action) {
                case A::None: break;
                case A::CarriedDisc:
                    noteConsumerSatEvent_(key, "carry_disc");   // consumer satellite trace (no-op unarmed)
                    log->info("{}SSR phase-bias discontinuity: carried {} {} by {:+.3f} m",
                              epoch_prefix, obs.satellite, code, -d.delta_m);
                    break;
                case A::CarriedFlip:
                    noteConsumerSatEvent_(key, "carry_flip");   // consumer satellite trace (no-op unarmed)
                    log->info("{}SSR phase-bias freshness flip ({} -> {}): carried {} {} by "
                              "{:+.3f} m", epoch_prefix, applied_now ? "stale" : "fresh",
                              applied_now ? "fresh" : "stale", obs.satellite, code,
                              -d.delta_m);
                    break;
                default:
                    // A refused carry took the reset; the event names the refusal so
                    // the row differs from a plain declared reset.
                    noteConsumerSatEvent_(key, PbDiscCarryLedger::actionName(d.action));
                    log->info("{}SSR phase-bias {}: reset {} {} ({} — carry refused)",
                              epoch_prefix, bump ? "discontinuity" : "freshness flip",
                              obs.satellite, code, PbDiscCarryLedger::actionName(d.action));
                    break;
            }

            // Update site (after the reaction): the value the coming update applies.
            pb_step_.carry.record(key, applied_now_m);
            if (bias_age_gate) ssr_phase_bias_applied_[key] = applied_now;
        }
    }
}

/**
 * @brief Every phase-bias product step, declared or not -> ambiguity translation.
 *        Replaces resetOnPhaseBiasDisc / carryOnPhaseBiasDisc_.
 *
 * New code, not a relocation.  The per-key sweep matches the reset and carry
 * reactions (the raw phase signals of every modeled satellite, the same ungated
 * read for the disc counter and the same gated (hold_factor × max_age) read for
 * the A5 applied flag), with one difference: the reaction keys on the step in
 * the applied value, not on the declaration.
 *
 * Applied-value guard: Δ is formed from the value the measurement model
 * applies, taken here with the model's own read (the `ssr_bias_term` block in
 * MeasurementModel.cpp buildJacobianRow: gated ⇒ getPhaseBias(sat, code,
 * obs.time, max_age), ungated otherwise, 0 when it yields nothing).  The
 * previous side of the difference is this ledger's record of that same read at
 * the last epoch, never a fresh re-read of the product, so an interpolation
 * change, a provider update landing mid-epoch or a staleness hold cannot make
 * the translation disagree with the step the phase row took.
 *
 * Update site: the ledger's record() runs at the tail of each key's iteration,
 * after the reaction.  This epoch's Δ is therefore taken against the value the
 * model applied at the previous update, and the next epoch's Δ against the
 * value the update after this reaction is about to apply.  The A5 flag map is
 * refreshed at the same site with the same value the reset path would write,
 * and the disc counter is advanced by the same noteSsrDiscontinuity call, so
 * flipping the knob mid-lineage cannot leave either memory stale.
 *
 * With processing.ssr_phase_bias_step_translate armed, resetOnPhaseBiasDisc runs this instead of its reset body and of
 * carryOnPhaseBiasDisc_.  Every change in the applied phase bias (declared or not) beyond pb_step_translate_eps_m
 * translates the ambiguity by −Δ (PbStepTranslateLedger::react).  Because it replaces the whole reaction, a declared
 * step is translated once, not twice, even with the declared-step carry also armed.
 */
void RealTimeEngine::translatePhaseBiasStep_(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const double reset_std = config_.getAmbiguityStd();
    const double eps_m     = config_.getSsrPhaseBiasStepTranslateEpsM();
    const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
    const bool basis_nlwl = (config_.getStateAmbiguityBasis() == StateAmbiguityBasis::NlWl);
    const bool bssd       = config_.enableBetweenSatelliteSd();
    const bool presence_on_hold = config_.ssrPbHoldPresenceFlip();
    for (const auto& obs : modeled_obs) {
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase) continue;             // phase only
            if (isIonoFreePairLabel(code)) continue;           // raw signal only
            const std::string key     = obs.satellite + "|" + code;
            // A claimed key: the hold owns its counter; armed, its A5 edge
            // is translated here as an unheld key's step is.
            const bool claimed = ctx.pb_hold_handled.count(key) > 0;
            if (claimed && !presence_on_hold) continue;
            const std::string amb_key = StateKeys::makeAmbiguityKey(obs.satellite, code);

            const auto [bump, applied_now, applied_now_m, flip] = readPhaseBiasOnWire_(obs, code, key, claimed);
            // Under a hold the applied value is constant within a generation, and the
            // hold seam already re-floated a generation change, so for a claimed key
            // only the presence edge is translated; any other epoch is recorded only
            //.
            if (claimed && !flip) {
                pb_step_.translate.record(key, applied_now, applied_now_m);
                if (bias_age_gate) ssr_phase_bias_applied_[key] = applied_now;
                continue;
            }
            if (flip) {
                // The flip census and its ARC row, as on the reset path.  Its
                // suppression verdict is not applied: the translation answers the
                // flip through its own ledger (a translation or a declared reset),
                // and that answer is unchanged by the census.
                notePhaseBiasFlip_(obs, code, key, applied_now);
            }

            const auto d = pb_step_.translate.react(*state_manager_, key, amb_key,
                                                    bump || flip, applied_now, applied_now_m,
                                                    basis_nlwl, bssd, eps_m, reset_std);
            // Every action except None, SkippedEps and RefusedUndeclared wrote this
            // key (a translation shifts the value, a declared refusal resets it), so
            // the level window for this satellite restarts.  The three that write
            // nothing leave the window alone, so an empty declaration does not cost
            // the check a whole window.
            if (d.action != PbStepTranslateLedger::Action::None
                && d.action != PbStepTranslateLedger::Action::SkippedEps
                && d.action != PbStepTranslateLedger::Action::RefusedUndeclared)
                noteAmbLevelDisturbed_(obs.satellite);          // ambiguity level check (no-op unarmed)
            using A = PbStepTranslateLedger::Action;
            switch (d.action) {
                case A::None:
                case A::SkippedEps:
                    break;                                       // nothing written
                case A::TranslateDeclared:
                    noteConsumerSatEvent_(key, "translate_disc");   // consumer satellite trace (no-op unarmed)
                    log->info("{}SSR phase-bias DECLARED step: translated {} {} by {:+.3f} m",
                              epoch_prefix, obs.satellite, code, -d.delta_m);
                    break;
                case A::TranslateUndeclared:
                    noteConsumerSatEvent_(key, "translate_undeclared");  // consumer satellite trace (no-op unarmed)
                    log->info("{}SSR phase-bias UNDECLARED step: translated {} {} by {:+.3f} m",
                              epoch_prefix, obs.satellite, code, -d.delta_m);
                    break;
                case A::RefusedUndeclared:
                    // An undeclared step blocked by a refusal class: as on the
                    // original path, nothing is written, but the refusal is recorded
                    // as an event so it is not silent (invariant #4).
                    noteConsumerSatEvent_(key, PbStepTranslateLedger::actionName(d.action));
                    break;
                default:
                    // A declared cell the translation could not reach took the
                    // existing reset; the event names the refusal so the CST row
                    // differs from a plain declared reset.
                    noteConsumerSatEvent_(key, PbStepTranslateLedger::actionName(d.action));
                    log->info("{}SSR phase-bias declared step: reset {} {} ({} — translate "
                              "refused)", epoch_prefix, obs.satellite, code,
                              PbStepTranslateLedger::actionName(d.action));
                    break;
            }

            // Update site (after the reaction): the value the coming update applies.
            pb_step_.translate.record(key, applied_now, applied_now_m);
            if (bias_age_gate) ssr_phase_bias_applied_[key] = applied_now;
        }
    }
}

void RealTimeEngine::logPbStepTranslateSummary_(const char* tag) {
    if (!config_.ssrPhaseBiasStepTranslate()) return;   // knob off: never printed (byte-identical)
    const auto& c = pb_step_.translate.counters();
    log_manager_.getLogger("rt_engine")->info(
        "SSR phase-bias STEP translation ({}): cells {} (declared {}) -> "
        "n_pb_translate_declared {} / n_pb_translate_undeclared {}; "
        "sum_abs_translate_m {:.3f} (max |d| {:.3f} m); "
        "n_pb_translate_skipped_eps {} (of which declared-but-EMPTY {}); "
        "declared resets first_sight {} / basis {} / bssd {} / unknown_key {}; "
        "undeclared refused {}; no_pair {}; closure {}; {} keys recorded",
        tag, c.cells, c.declared_seen, c.translate_declared, c.translate_undeclared,
        c.sum_abs_translate_m, c.max_abs_translate_m, c.skipped_eps,
        c.skipped_eps_declared, c.reset_first_sight, c.reset_basis, c.reset_bssd,
        c.reset_unknown_key, c.refused_undeclared, c.no_pair,
        c.closureHolds() ? "HOLDS" : "BROKEN", pb_step_.translate.size());
}

/**
 * @brief Reaction to a held phase bias.
 *
 * New code, not a relocation.  Dispatched first inside @ref resetOnPhaseBiasDisc,
 * and keyed on the wire rather than on a knob: a consumer cannot know that the
 * producer armed @c network.emit_pb_hold, it can only see a nonzero
 * @c SsrPhaseBiasEntry::hold_generation.  Zero there means an unheld product (every
 * RTCM stream, every pre-PBH file, every run with the hold off) and this seam
 * handles nothing, so the three reactions after it are byte-identical.
 *
 * Under a hold the emitted value is constant within a generation, which changes
 * the meaning of both signals the original reactions key on:
 *
 *  - The discontinuity counter no longer implies a value step.  It is still read,
 *    so the per-key memory in @c StateManager advances and a key that later leaves
 *    the hold does not produce a spurious reset from a stale comparison, but the
 *    reaction is suppressed and counted: the hold exists so that the consumer
 *    does not react to the producer's discontinuity marks.
 *  - The generation becomes the declaration.  A change of a previously seen nonzero
 *    generation means the producer re-levelled this key, so the ambiguity re-floats
 *    through the existing reset path (@c StateManager::resetAmbiguity at
 *    @c getAmbiguityStd, the same call @c reset_disc uses) and notifies the ambiguity level check
 *    as that reset does.  A first sighting is not a change: there is no prior
 *    state that could have drifted against it.
 *
 * The A5 freshness flip is not handled or suppressed here: it is a step in the
 * applied correction (a bias gated out and back in), which the hold does not
 * touch.  Keys this seam handled are recorded in @c ctx.pb_hold_handled and skipped
 * downstream, so a held key is never visited twice in one epoch.
 *
 * The presence-edge fix corrects two premises above.  A first sighting has no prior state only
 * when the row is new: a held bias that appears on a phase row the consumer was
 * already using without it steps the applied correction by the whole bias, and so
 * does one that leaves the row.  And the A5 edge is reachable on the closed-loop
 * postures, because the harness arms the staleness gate on its derived consumer;
 * the downstream skip of a claimed key is what left both edges unanswered (the
 * wire's L1W family flips at the stations that track it, e.g. G32 L1W appearing at
 * 92.4 m).  With @c processing.ssr_pb_hold_presence_flip armed the downstream
 * reactions skip only a claimed key's counter reaction and run its A5 edge.
 */
void RealTimeEngine::reactToPbHold_(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const auto&  ssr       = ssrStore();
    const double reset_std = config_.getAmbiguityStd();
    for (const auto& obs : modeled_obs) {
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase) continue;             // phase only
            if (isIonoFreePairLabel(code)) continue;           // raw signal only
            // The ungated read, exactly as the three reactions below make it.
            const auto pb = ssr.getPhaseBias(obs.satellite, code);
            if (!pb || pb->hold_generation == 0) continue;        // not held: unchanged path
            const std::string key = obs.satellite + "|" + code;
            ctx.pb_hold_handled.insert(key);

            // Consume the counter so StateManager's per-key memory tracks, then let
            // the ledger record that it was ignored.
            const bool disc_changed =
                state_manager_->noteSsrDiscontinuity(key, pb->discontinuity_counter);
            const auto d = pb_step_.hold.react(key, pb->hold_generation, disc_changed);
            if (d.action == PbHoldLedger::Action::Refloat) {
                state_manager_->resetAmbiguity(StateKeys::makeAmbiguityKey(obs.satellite, code), reset_std);
                noteConsumerSatEvent_(key, "reset_hold_gen");   // consumer satellite trace (no-op unarmed)
                noteAmbLevelDisturbed_(obs.satellite);          // ambiguity level check (no-op unarmed)
                log->info("{}SSR phase-bias HOLD generation {} -> {}: reset {} {}",
                          epoch_prefix, d.previous_generation, pb->hold_generation,
                          obs.satellite, code);
            }
        }
    }
}

void RealTimeEngine::logPbHoldSummary_(const char* tag) {
    // Printed only when a held entry was seen, so a consumer reading an unheld
    // product is byte-identical.  A run that reports 0 cells here had an inert
    // hold on the producer side, however clean the wire reads.
    const auto& c = pb_step_.hold.counters();
    if (c.cells == 0) return;
    log_manager_.getLogger("rt_engine")->info(
        "SSR phase-bias HOLD ({}): cells {} over {} held key(s) -> first_sight {} / held {} / "
        "refloats {} (generation changes re-floated through the reset path); "
        "disc-counter changes IGNORED {} (no value step under a hold); closure {}",
        tag, c.cells, c.keys, c.first_sight, c.held, c.refloats, c.disc_ignored,
        c.closureHolds() ? "HOLDS" : "BROKEN");
}

/**
 * @brief Count one A5 presence edge if it belongs to a held key.
 *
 * Called by the three phase-bias reactions at an A5 edge.  Counts only with
 * @c processing.ssr_pb_hold_presence_flip armed (the off path never reaches a
 * claimed key's edge) and only for a key the hold ledger has recorded, so an
 * unheld key's edge is not attributed to the hold.
 *
 * @param key         The "<sat>|<signal>" key.
 * @param applied_now The bias is applied this epoch (an appearance) or not (a vanish).
 * @param suppressed  The declared-roster rule left the edge alone.
 */
void RealTimeEngine::countPbHoldPresenceEdge_(const std::string& key, bool applied_now,
                                              bool suppressed) {
    if (!config_.ssrPbHoldPresenceFlip() || !pb_step_.hold.recorded(key)) return;
    if (applied_now) ++pb_step_.hold_presence.appear; else ++pb_step_.hold_presence.vanish;
    if (suppressed) ++pb_step_.hold_presence.suppressed;
}

/**
 * @brief Log the held-key presence-edge counters on @c rt_engine.
 *
 * Silent when no held entry was ever seen, so a consumer of an unheld product
 * keeps a byte-identical log.  The replay, which never calls @c flush(), prints it
 * through @c logUserRunEndReport.
 *
 * @param tag Where the line comes from ("end of run", "closed loop", "end of replay").
 */
void RealTimeEngine::logPbHoldPresenceSummary(const char* tag) const {
    // Printed only when armed and a held entry was seen, so every other consumer
    // keeps a byte-identical log.  Armed with held keys and 0 edges means no held
    // bias appeared on, or left, a row in use: an inert knob on this wire.
    if (!config_.ssrPbHoldPresenceFlip() || pb_step_.hold.counters().cells == 0) return;
    const auto& c = pb_step_.hold_presence;
    log_manager_.getLogger("rt_engine")->info(
        "[RT] SSR phase-bias HOLD presence edges ({}, phase-bias hold): {} (appear {} / vanish {}) "
        "answered by the A5 reaction ({}), {} left alone by the declared roster",
        tag, c.appear + c.vanish, c.appear, c.vanish,
        config_.ssrPhaseBiasStepTranslate() ? "translate"
        : config_.ssrPhaseBiasDiscCarry()   ? "carry" : "reset",
        c.suppressed);
}

void RealTimeEngine::logPbDiscCarrySummary_(const char* tag) {
    if (!config_.ssrPhaseBiasDiscCarry()) return;   // knob off: never printed (byte-identical)
    const auto& c = pb_step_.carry.counters();
    log_manager_.getLogger("rt_engine")->info(
        "SSR phase-bias declared-step carry ({}): events {} (disc bumps {} + freshness flips {}) "
        "-> pb_disc_carried {} / pb_flip_carried {}; pb_disc_reset_first_sight {} / "
        "pb_disc_reset_basis {} / pb_disc_reset_bssd {} / pb_disc_reset_unknown_key {}; "
        "closure carried + resets == events: {}; {} keys recorded",
        tag, c.events, c.disc_bumps, c.flips, c.disc_carried, c.flip_carried,
        c.reset_first_sight, c.reset_basis, c.reset_bssd, c.reset_unknown_key,
        c.closureHolds() ? "HOLDS" : "BROKEN", pb_step_.carry.size());
}

}  // namespace GnssProcessor
