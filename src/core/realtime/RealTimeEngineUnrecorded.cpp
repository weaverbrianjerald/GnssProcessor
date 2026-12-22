/**
 * @file RealTimeEngineUnrecorded.cpp
 * @brief The user leaves out a satellite that lacks its stream records (processing.ssr_drop_unrecorded).
 *
 * The seam asks the correction store, erases what the gate leaves out before the model chooses its reference satellite,
 * logs both edges, and prunes the satellite states of an epoch without a corrected solution.  The decisions and the
 * counters are realtime/UnrecordedSatGate.hpp; the rule of a third carrier is realtime/ThirdSignal.hpp.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/GnssIdentity.hpp"
#include "common/SignalBand.hpp"
#include "filter/StateKeySchema.hpp"
#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"   // getOrbitClock, getPhaseBias (the unrecorded-satellite rule)
#include "realtime/ThirdSignal.hpp"
#include "realtime/UnrecordedSatGate.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

namespace {

/// One log line per edge of the satellite rule and of its solvable floor.
void logUnrecordedEvents(const std::vector<UnrecordedSatGate::Event>& events, std::size_t min_kept,
                         const std::string& epoch_prefix, const std::shared_ptr<spdlog::logger>& log) {
    const auto ageText = [](double a) {
        return a < 0.0 ? std::string("none") : fmt::format("{:.0f} s", a);
    };
    for (const auto& ev : events) {
        switch (ev.kind) {
        case UnrecordedSatGate::EventKind::Drop:
            if (ev.missing == UnrecordedSatGate::Missing::PhaseBias)
                log->info("{}Unrecorded-satellite rule: DROP {} ({}): no phase-bias record for {} "
                          "(last record {}){}; left out of the solution, its ambiguity and "
                          "ionosphere pruned",
                          epoch_prefix, ev.sat, UnrecordedSatGate::causeName(ev.cause), ev.signal,
                          ageText(ev.record_age_s),
                          ev.was_reference ? "; it was the reference satellite" : "");
            else
                log->info("{}Unrecorded-satellite rule: DROP {} ({}): no stream record (last clock "
                          "record {}){}; left out of the solution, its ambiguity and ionosphere "
                          "pruned",
                          epoch_prefix, ev.sat, UnrecordedSatGate::causeName(ev.cause),
                          ageText(ev.record_age_s),
                          ev.was_reference ? "; it was the reference satellite" : "");
            break;
        case UnrecordedSatGate::EventKind::Readmit:
            log->info("{}Unrecorded-satellite rule: READMIT {}: its stream record returned after {}; "
                      "back in the solution, its ambiguity and ionosphere seeded afresh",
                      epoch_prefix, ev.sat,
                      ev.gap_s < 0.0 ? std::string("an unknown gap") : fmt::format("{:.0f} s", ev.gap_s));
            break;
        case UnrecordedSatGate::EventKind::NoSolutionBegin:
            log->warn("{}Unrecorded-satellite rule: NO CORRECTED SOLUTION from this epoch: {} "
                      "satellite(s) keep their stream records, below the floor of {}; every "
                      "satellite left out, the filter predicts only",
                      epoch_prefix, ev.kept, min_kept);
            break;
        case UnrecordedSatGate::EventKind::NoSolutionEnd:
            log->info("{}Unrecorded-satellite rule: corrected solutions RESUME: {} satellite(s) keep "
                      "their stream records (floor {})", epoch_prefix, ev.kept, min_kept);
            break;
        }
    }
}

} // namespace

/// The third-signal rule, before the satellite rule: a third carrier without its phase-bias record leaves its satellite
/// on the primary two bands, so the satellite rule below never leaves a satellite out for it.
void RealTimeEngine::dropThirdSignalsWithoutBias_(RtEpochContext& ctx) {
    if (!config_.ssrDropUnrecordedThirdSignal()) return;
    const SsrCorrectionStore& tstore = ssrStore();
    const bool   tgate = config_.enableSsrBiasMaxAge();
    const double tmax  = config_.getSsrBiasMaxAge() * config_.getSsrBiasStaleHoldFactor();
    const auto&  primary = config_.getArPrimaryBands();
    for (auto& obs : ctx.modeled_obs) {
        std::set<char> lacking;
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
            if (!isThirdSignal(code, systemName(obs.system), primary)) continue;
            const bool has = tgate ? tstore.getPhaseBias(obs.satellite, code, obs.time, tmax).has_value()
                                   : tstore.getPhaseBias(obs.satellite, code).has_value();
            if (!has) lacking.insert(code[1]);
        }
        if (lacking.empty()) continue;
        ++signal_rules_.third_signal_sat_epochs;
        for (const char band : lacking) signal_rules_.third_signal_removed += eraseBandObservables(obs, band);
    }
}

/// An unsettled third-signal phase bias (signal_integer 0): its phase leaves the update, its code stays; an event at
/// both edges (the satellite enters the set, and leaves it to re-enter with a fresh ambiguity).
void RealTimeEngine::dropUnsettledThirdSignals_(RtEpochContext& ctx) {
    if (!config_.getArBand5UnsettledResponse()) return;
    const SsrCorrectionStore& ustore = ssrStore();
    const auto unsettled = unsettledThirdSignalSatellites(
        ctx.modeled_obs, config_.getArPrimaryBands(),
        [&ustore](const std::string& sat, const std::string& code) -> std::optional<bool> {
            const auto pb = ustore.getPhaseBias(sat, code);
            if (!pb) return std::nullopt;
            return pb->signal_integer;
        });
    auto ulog = log_manager_.getLogger("rt_engine");
    std::set<std::string> carriers_now;   // satellites with a third-signal phase this epoch (before the removal)
    for (const auto& obs : ctx.modeled_obs)
        for (const auto& kv : obs.modeled)
            if (kv.first.size() >= 2 && kv.first[0] == 'L' && !isIonoFreePairLabel(kv.first)
                && isThirdSignal(kv.first, systemName(obs.system), config_.getArPrimaryBands()))
                carriers_now.insert(obs.satellite);
    for (auto& obs : ctx.modeled_obs) {
        if (!unsettled.count(obs.satellite)) continue;
        std::vector<std::string> codes;
        for (const auto& kv : obs.modeled)
            if (kv.first.size() >= 2 && kv.first[0] == 'L' && !isIonoFreePairLabel(kv.first)
                && isThirdSignal(kv.first, systemName(obs.system), config_.getArPrimaryBands()))
                codes.push_back(kv.first);
        for (const auto& c : codes) eraseObservable(obs, c);
        ++signal_rules_.band5_unsettled_sat_epochs;
    }
    for (const auto& s : unsettled)
        if (!signal_rules_.band5_unsettled_prev.count(s)) {
            ++signal_rules_.band5_unsettled_entered;
            ulog->info("{}Third-signal phase of {} left out: its phase bias is unsettled (band5_unsettled_response)",
                       ctx.epoch_prefix, s);
        }
    for (const auto& s : signal_rules_.band5_unsettled_prev)
        if (!unsettled.count(s) && carriers_now.count(s)) {   // settled, not set or lost
            ++signal_rules_.band5_unsettled_left;
            ulog->info("{}Third-signal phase of {} re-enters with a fresh ambiguity: its phase bias is settled",
                       ctx.epoch_prefix, s);
        }
    signal_rules_.band5_unsettled_prev = unsettled;
}

/// An unsettled phase bias on any band: the phase leaves the update, its code stays (ssr_unsettled_phase_out).
void RealTimeEngine::dropUnsettledPhases_(RtEpochContext& ctx) {
    if (!config_.ssrUnsettledPhaseOut()) return;
    const SsrCorrectionStore& pstore = ssrStore();
    const auto keys = unsettledPhaseSignals(
        ctx.modeled_obs, [&pstore](const std::string& sat, const std::string& code) -> std::optional<bool> {
            const auto pb = pstore.getPhaseBias(sat, code);
            if (!pb) return std::nullopt;
            return pb->signal_integer;
        });
    std::set<std::string> present;   // every raw phase signal this epoch, before the removal
    for (const auto& obs : ctx.modeled_obs)
        for (const auto& kv : obs.modeled)
            if (kv.first.size() >= 2 && kv.first[0] == 'L' && !isIonoFreePairLabel(kv.first))
                present.insert(obs.satellite + "|" + kv.first);
    for (auto& obs : ctx.modeled_obs) {
        std::vector<std::string> codes;
        for (const auto& kv : obs.modeled)
            if (keys.count(obs.satellite + "|" + kv.first)) codes.push_back(kv.first);
        for (const auto& c : codes) signal_rules_.unsettled_phase_rows += eraseObservable(obs, c) ? 1 : 0;
    }
    auto plog = log_manager_.getLogger("rt_engine");
    for (const auto& k : keys)
        if (!signal_rules_.unsettled_phase_prev.count(k)) {
            ++signal_rules_.unsettled_phase_entered;
            plog->debug("{}Phase {} left out: its bias is unsettled (ssr_unsettled_phase_out)", ctx.epoch_prefix, k);
        }
    for (const auto& k : signal_rules_.unsettled_phase_prev)
        if (!keys.count(k) && present.count(k)) {
            ++signal_rules_.unsettled_phase_left;
            plog->debug("{}Phase {} returns with a fresh ambiguity: its bias is settled", ctx.epoch_prefix, k);
        }
    signal_rules_.unsettled_phase_prev = keys;
}

/// Each satellite of the epoch's set with the stream record it lacks, if any, under the armed rules.
std::vector<UnrecordedSatGate::SatState> RealTimeEngine::unrecordedSatStates_(const RtEpochContext& ctx) const {
    const bool phase_rule = config_.ssrDropUnrecordedPhaseBias();
    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const SsrCorrectionStore& store = ssrStore();
    const double max_age = config_.getSsrMaxAge();
    // The phase-bias apply site's own freshness test (ObservationEquation addSsrBias).
    const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
    const double bias_max_age  = config_.getSsrBiasMaxAge() * config_.getSsrBiasStaleHoldFactor();
    const double t_s = TimeUtils::continuousGpsSeconds(current_time);
    // The reference satellites the model elected at the previous epoch (this epoch's election
    // comes later, inside the measurement update).
    const auto& references = meas_model_->getBssdPivotSatellites();
    const auto ageOf = [&](const std::optional<GnssTime>& rec) {
        return rec ? t_s - TimeUtils::continuousGpsSeconds(*rec) : -1.0;
    };
    std::vector<UnrecordedSatGate::SatState> sats;
    sats.reserve(modeled_obs.size());
    for (const auto& obs : modeled_obs) {
        UnrecordedSatGate::SatState st;
        st.sat = obs.satellite;
        const auto ref_it = references.find(systemName(obs.system));
        st.was_reference = (ref_it != references.end() && ref_it->second == obs.satellite);
        const auto oc = store.getOrbitClock(obs.satellite, current_time, max_age);
        if (!(oc.has_value() && oc->has_clock)) {
            st.missing      = UnrecordedSatGate::Missing::Clock;
            st.record_age_s = ageOf(store.getSsrEpoch(obs.satellite));
        } else if (phase_rule) {
            for (const auto& kv : obs.modeled) {
                const std::string& code = kv.first;
                if (obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
                const bool has = bias_age_gate
                    ? store.getPhaseBias(obs.satellite, code, obs.time, bias_max_age).has_value()
                    : store.getPhaseBias(obs.satellite, code).has_value();
                if (!has) {
                    st.missing      = UnrecordedSatGate::Missing::PhaseBias;
                    st.signal       = code;
                    st.record_age_s = store.getPhaseBias(obs.satellite, code)
                                          ? ageOf(store.getPhaseBiasTime(obs.satellite)) : -1.0;
                    break;
                }
            }
        }
        sats.push_back(st);
    }
    return sats;
}

/// The re-coupling edge: the satellite's states are new this epoch, so the flip and
/// discontinuity reactions later in the epoch must not reset them a second time.
void RealTimeEngine::noteReadmittedSatellites_(const RtEpochContext& ctx,
                                               const std::vector<UnrecordedSatGate::Event>& events) {
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const SsrCorrectionStore& store = ssrStore();
    const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
    const double bias_max_age  = config_.getSsrBiasMaxAge() * config_.getSsrBiasStaleHoldFactor();
    for (const auto& ev : events) {
        if (ev.kind != UnrecordedSatGate::EventKind::Readmit) continue;
        for (const auto& obs : modeled_obs) {
            if (obs.satellite != ev.sat) continue;
            if (auto c = store.getClockDiscontinuity(obs.satellite))
                (void)state_manager_->noteSsrDiscontinuity("SC|" + obs.satellite, *c);
            for (const auto& kv : obs.modeled) {
                const std::string& code = kv.first;
                if (isIonoFreePairLabel(code)) continue;
                if (obsTypeOf(code) == ObsType::Phase) {
                    const std::string key = obs.satellite + "|" + code;
                    if (auto pb = store.getPhaseBias(obs.satellite, code))
                        (void)state_manager_->noteSsrDiscontinuity(key, pb->discontinuity_counter);
                    if (bias_age_gate)
                        ssr_phase_bias_applied_[key] =
                            store.getPhaseBias(obs.satellite, code, obs.time, bias_max_age).has_value();
                    noteConsumerSatEvent_(key, "readmit_unrec");   // consumer satellite trace (no-op unarmed)
                } else if (obsTypeOf(code) == ObsType::Code && config_.estimateIfb()) {
                    const std::string fkey = "CB|" + obs.satellite + "|" + code;
                    if (auto c = store.getCodeBiasDiscontinuity(obs.satellite, code))
                        (void)state_manager_->noteSsrDiscontinuity(fkey, *c);
                    if (bias_age_gate)
                        ssr_code_bias_applied_[fkey] =
                            store.hasCodeBias(obs.satellite, code, obs.time, bias_max_age);
                }
            }
        }
    }
}

/**
 * @brief Leave out of the solution every satellite that lacks its stream records (the clock rule,
 *        processing.ssr_drop_unrecorded, derived from network.closed_loop.drop_unrecorded; the
 *        phase-bias rule, processing.ssr_drop_unrecorded_phase_bias, derived from
 *        network.closed_loop.drop_unrecorded_phase_bias).
 *
 * A satellite has its clock record when the store returns a clock for it at the model's own
 * freshness limit (getSsrMaxAge), the test by which the model applies the stream's correction.  A
 * satellite without one keeps the a priori clock and no bias, so a term the stream's corrections
 * share would be a between-satellite term in every single difference that pairs it with a corrected
 * satellite.  Under the phase-bias rule a satellite with its clock also needs a phase-bias record for
 * every raw phase signal the receiver uses for it, asked with the phase-bias apply site's own test
 * (ObservationEquation addSsrBias: the bias age limit times the stale-hold factor at the observation
 * time when the bias staleness gate is on, the latest record otherwise); a missing code bias is no
 * reason to leave a satellite out.  The decisions and counters are UnrecordedSatGate's; this seam
 * asks the store, erases the satellites the gate leaves out (before the model chooses its pivot and
 * builds its rows) and logs each edge with its satellite and missing record.  At a drop the model
 * prunes the satellite's ambiguity and ionosphere states as for a satellite out of view; at a
 * readmit they are seeded afresh.  The seam runs before the phase-bias reaction of the epoch
 * (resetOnPhaseBiasDisc), so a satellite left out is not seen by its freshness-flip test.
 *
 * The decoupling edge names the drop's cause (first sighting, record lost while in view, back in
 * view on a record that is too old), the age of the last record of the missing kind and whether the
 * satellite was its constellation's reference satellite at the previous epoch.  The re-coupling edge
 * sets the readmitted satellite's flip memories (phase and code biases) and its discontinuity
 * memories (phase bias, code bias, clock) to the returned records, so the reactions later in the
 * epoch make no second reset of states that are new anyway; the readmit is written to the consumer
 * satellite trace (readmit_unrec) with the gap in the log line.
 *
 * The solvable floor: when fewer satellites keep their records than the corrections-ready gate's
 * min_satellites, the epoch has no corrected solution.  Every satellite is erased, so the filter
 * predicts only.  An empty set makes no state pre-pass in the update, so the seam itself prunes
 * every ambiguity and ionosphere state as for satellites out of view, with the reference satellites,
 * the held pairs and the soft-LLI protections (pruneSatelliteStatesForNoSolution_); the first and
 * last epochs of such a run are events, the epochs are counted, and
 * lastEpochWithoutCorrectedSolution() tells the closed-loop harnesses to mark the epoch.
 */
void RealTimeEngine::dropUnrecorded(RtEpochContext& ctx) {
    // The signal rules first, so the satellite rule below never leaves a satellite out for a signal they remove.
    dropThirdSignalsWithoutBias_(ctx);
    dropUnsettledThirdSignals_(ctx);
    dropUnsettledPhases_(ctx);

    if (!config_.ssrDropUnrecorded() && !config_.ssrDropUnrecordedPhaseBias()) return;
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const double t_s = TimeUtils::continuousGpsSeconds(current_time);
    const std::vector<UnrecordedSatGate::SatState> sats = unrecordedSatStates_(ctx);
    const auto min_kept = static_cast<std::size_t>(
        std::max(1, config_.getCorrectionsReadyGate().min_satellites));
    std::set<std::string> out;
    const auto events = unrecorded_gate_.step(sats, out, t_s, min_kept);
    no_corrected_solution_ = unrecorded_gate_.noSolution();
    logUnrecordedEvents(events, min_kept, epoch_prefix, log);
    noteReadmittedSatellites_(ctx, events);
    if (out.empty()) return;
    // The solvable floor: with every satellite erased the update makes no state pre-pass, so the
    // floor prunes the satellite states itself (the decoupling edge of the whole set).
    if (no_corrected_solution_) {
        std::set<std::string> in_view;
        for (const auto& st : sats) in_view.insert(st.sat);
        pruneSatelliteStatesForNoSolution_(epoch_prefix, in_view);
    }
    modeled_obs.erase(std::remove_if(modeled_obs.begin(), modeled_obs.end(),
                                     [&](const PppObservation& o) { return out.count(o.satellite) > 0; }),
                      modeled_obs.end());
}

/**
 * @brief The solvable floor's teardown: every ambiguity and ionosphere state is pruned, as the
 *        model prunes a satellite out of view, with the bookkeeping that names them (the
 *        reference satellites, the resolver's held pairs, the soft-LLI protections).
 *
 * Called by dropUnrecorded at each epoch without a corrected solution.  With every satellite
 * erased the measurement update returns before the model's state pre-pass, so nothing else
 * prunes; the readmits at the stream's return then seed the states afresh, which is what lets
 * them set the discontinuity memories to the returned records.  A no-op once the states are
 * gone (the later epochs of the same spell).
 * @param epoch_prefix Log prefix of the epoch.
 * @param in_view      The satellites of the epoch's modelled set (their held pairs are forgotten
 *                     with those of the resolver's held satellites).
 */
void RealTimeEngine::pruneSatelliteStatesForNoSolution_(const std::string& epoch_prefix,
                                                        const std::set<std::string>& in_view) {
    const std::size_t n_amb  = state_manager_->getAmbiguities().size();
    const std::size_t n_iono = state_manager_->getIonosphereStates().size();
    if (n_amb == 0 && n_iono == 0) return;   // torn down at an earlier epoch of this spell
    state_manager_->pruneAmbiguitiesExcept({});
    state_manager_->pruneIonosphereStatesExcept({});
    // A protection or a bridge snapshot that outlived its ambiguity would restore a pre-gap value
    // onto the state reborn at the return.
    if (soft_lli_) soft_lli_->reset();
    meas_model_->setProtectedAmbiguityKeys({});
    // The reference satellites' states are gone with the rest; the return elects new ones.
    if (config_.enableBetweenSatelliteSd()) meas_model_->getPivotManager().dropAllPivots(*state_manager_);
    std::size_t n_pairs = 0;
    if (ambiguity_resolver_) {
        std::set<std::string> sats = in_view;
        const auto& held = ambiguity_resolver_->heldSatellites();
        sats.insert(held.begin(), held.end());
        n_pairs = static_cast<std::size_t>(ambiguity_resolver_->forgetHeldPairs(sats));
    }
    log_manager_.getLogger("rt_engine")->info(
        "{}Unrecorded-satellite rule: no corrected solution: {} ambiguity and {} ionosphere state(s) "
        "pruned, {} held pair(s) forgotten, reference satellites dropped; the readmits at the "
        "stream's return seed them afresh",
        epoch_prefix, n_amb, n_iono, n_pairs);
}

/**
 * @brief One INFO line with the counters of the rule for satellites without their stream
 *        records. Silent unless armed. Called at the same tails
 *        as @c logInnovationScreenSummary.
 *
 * @param tag Where the line comes from (for example "closed loop", "end of replay").
 */
void RealTimeEngine::logUnrecordedGateSummary(const char* tag) const {
    const bool phase_rule = config_.ssrDropUnrecordedPhaseBias();
    if (!config_.ssrDropUnrecorded() && !phase_rule) return;   // both off: never printed (byte-identical)
    const auto& c = unrecorded_gate_.counters();
    std::string still;
    for (const auto& s : unrecorded_gate_.dropped()) still += (still.empty() ? "" : ",") + s;
    auto log = log_manager_.getLogger("rt_engine");
    if (!phase_rule) {
        log->info(
            "[RT] Unrecorded-satellite rule ({}): epochs {}; drops {} (first sightings {}), "
            "readmits {}; satellite-epochs left out {} of {}; still out at the end: {}",
            tag, c.epochs, c.drops, c.drops_first_sighting, c.readmits, c.sat_epochs_out,
            c.sat_epochs_seen, still.empty() ? "none" : still);
    } else {
        log->info(
            "[RT] Unrecorded-satellite rule with phase biases ({}): epochs {}; drops {} (first "
            "sightings {}; {} for a missing phase-bias record), readmits {}; satellite-epochs left "
            "out {} of {} ({} for a missing phase-bias record); still out at the end: {}",
            tag, c.epochs, c.drops, c.drops_first_sighting, c.drops_no_phase_bias, c.readmits,
            c.sat_epochs_out, c.sat_epochs_seen, c.sat_epochs_out_no_phase_bias,
            still.empty() ? "none" : still);
    }
    const auto& a = c.drops_by_age;
    const auto& g = c.readmits_by_gap;
    log->info(
        "[RT] Unrecorded-satellite rule, edges ({}): drops by cause: first sighting {}, record lost "
        "{}, back on a stale record {}; reference satellites lost {}; drops by record age: none {}, "
        "<=60 s {}, <=5 min {}, <=30 min {}, longer {}; readmits by gap: <=60 s {}, <=5 min {}, "
        "<=30 min {}, longer or unknown {}; epochs without a corrected solution {} in {} spell(s) "
        "(floor {} satellites)",
        tag, c.drops_first_sighting, c.drops_record_lost, c.drops_back_on_stale,
        c.references_lost, a[0], a[1], a[2], a[3], a[4], g[0], g[1], g[2], g[3],
        c.epochs_no_solution, c.no_solution_spells,
        std::max(1, config_.getCorrectionsReadyGate().min_satellites));
}

}  // namespace GnssProcessor
