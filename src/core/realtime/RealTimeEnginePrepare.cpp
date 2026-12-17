/**
 * @file RealTimeEnginePrepare.cpp
 * @brief Measurement-set conditioning seams for RealTimeEngine::processEpoch.
 *
 * Steps that reshape the epoch's observation set or the filter's starting
 * point after computeModels and before the KF predict.
 *
 * seedClockFromWls and regaugeBssd are mutually exclusive by construction:
 * the seed requires hasClock(), the re-gauge requires !hasClock() (and BSSD
 * enabled).  Under BSSD the filter carries no receiver clock state to seed,
 * and the re-gauge exists for that case.  Each self-gates, so the driver
 * calls both unconditionally.
 */

#include "realtime/RealTimeEngine.hpp"
#include "common/GnssIdentity.hpp"
#include "math/TimeUtils.hpp"
#include "math/WlsEstimator.hpp"
#include "products/SsrCorrectionStore.hpp"   // getOrbitClock, getPhaseBias (the unrecorded-satellite rule)
#include "products/LiveEphemerisStore.hpp"   // the stamped-record rule's held test
#include "realtime/ThirdSignal.hpp"
#include "filter/StateKeySchema.hpp"      // makeAmbiguityKey (the gross-row test's phase half)
#include "measurement/ObservationEquation.hpp"   // kSatBiasSign (the gross-row test's prefits)
#include <fmt/format.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Drop broadcast-grade satellites (@c broadcast_only set) from the precise SSR
 *        PPP-RTK solution when the corrections-ready gate's drop_broadcast_grade is set.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1235-1244); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::dropBroadcastGrade(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    if (config_.getCorrectionsReadyGate().drop_broadcast_grade) {
        size_t dropped = 0;
        for (auto it = modeled_obs.begin(); it != modeled_obs.end(); ) {
            if (it->broadcast_only) { it = modeled_obs.erase(it); ++dropped; }
            else ++it;
        }
        if (dropped > 0)
            log->debug("{}Dropped {} broadcast-grade sat(s) (no SSR clock) from the precise solution",
                       epoch_prefix, dropped);
    }
}

/**
 * @brief Leave out every satellite whose stamped broadcast record is not held, on a wire whose clock refers to it.
 *
 * On a wire whose clock store declares @c stampedClockWire (S line "brdc:<nav>": the network ran on the broadcast
 * orbit and clock; or "sp3+brdc:<SP3>|<nav>|ttom": the precise orbit and the broadcast clock) each clock record
 * corrects the broadcast clock of the record it is stamped with.  The stamped IODE is the one the clock application
 * uses (@c GnssCorrections::stampedClockIode, the same freshness window); the record is held when the ephemeris
 * store returns a record whose IODE matches it, the clock gate's own test (@c SsrCorrectionStore::iodeMatches).  A
 * satellite whose record is not held would otherwise keep the bare broadcast clock, metres off, beside corrected
 * satellites (or, with no record held at all, the correction on a zero clock).  It is erased from the epoch before
 * the slip detectors and the update, so its absence is handled as any other (its states pruned by the update, new
 * at its return).  A satellite without a clock record is not this rule's (processing.ssr_drop_unrecorded is).
 */
void RealTimeEngine::dropUnheldStamped(RtEpochContext& ctx) {
    const SsrCorrectionStore& clock_store =
        clock_store_override_ ? *clock_store_override_ : SsrCorrectionStore::getInstance();
    if (!ppp_model_ || !clock_store.stampedClockWire()) return;
    const GnssCorrections& corrections = ppp_model_->getCorrections();
    const LiveEphemerisStore& eph = LiveEphemerisStore::getInstance();
    std::vector<StampedRecordGate::SatState> sats;
    sats.reserve(ctx.modeled_obs.size());
    for (const auto& obs : ctx.modeled_obs) {
        StampedRecordGate::SatState st;
        st.sat          = obs.satellite;
        st.stamped_iode = corrections.stampedClockIode(obs.satellite, obs.time);
        if (st.stamped_iode >= 0) {
            const auto bc = eph.computeSatelliteClock(obs.satellite, obs.time, st.stamped_iode);
            st.held_iode  = bc ? bc->iode : -1;
            st.held       = bc.has_value() && SsrCorrectionStore::iodeMatches(bc->iode, st.stamped_iode);
        }
        sats.push_back(st);
    }
    std::set<std::string> out;
    const auto events = stamped_gate_.step(sats, TimeUtils::continuousGpsSeconds(ctx.current_time), out);
    if (!out.empty()) {
        auto& obs = ctx.modeled_obs;
        obs.erase(std::remove_if(obs.begin(), obs.end(),
                                 [&out](const PppObservation& o) { return out.count(o.satellite) > 0; }),
                  obs.end());
    }
    auto log = log_manager_.getLogger("rt_engine");
    for (const auto& ev : events) {
        if (ev.kind == StampedRecordGate::EventKind::LeftOut)
            log->info("{}Stamped-record rule: LEFT OUT {}: the network's clock refers to broadcast record IODE {}, "
                      "the receiver holds {}; out of the solution until it holds that record",
                      ctx.epoch_prefix, ev.sat, ev.stamped_iode,
                      ev.held_iode < 0 ? std::string("none") : std::to_string(ev.held_iode));
        else
            log->info("{}Stamped-record rule: BACK {} after {:.0f} s: the receiver holds IODE {}; its states are new",
                      ctx.epoch_prefix, ev.sat, ev.gap_s, ev.stamped_iode);
    }
}

void RealTimeEngine::logStampedRecordSummary(const char* tag) const {
    if (rec_hist_rebased_ > 0 || rec_hist_unknown_ > 0)
        log_manager_.getLogger("rt_engine")->info(
            "Broadcast record changes in the step tests ({}): {} history(ies) re-expressed in the new record, "
            "{} left as they were (a record not held)", tag, rec_hist_rebased_, rec_hist_unknown_);
    const auto& counts = stamped_gate_.counts();
    if (counts.empty()) return;
    std::size_t spells = 0, epochs = 0;
    double seconds = 0.0;
    std::string per_sat;
    for (const auto& [sat, c] : counts) {
        spells  += c.spells;
        epochs  += c.epochs_out;
        seconds += c.seconds_out;
        per_sat += fmt::format("{}{} {}x/{:.0f}s", per_sat.empty() ? "" : ", ", sat, c.spells, c.seconds_out);
    }
    std::string open;
    for (const auto& [sat, t] : stamped_gate_.open()) open += (open.empty() ? "" : " ") + sat;
    log_manager_.getLogger("rt_engine")->info(
        "Stamped-record rule ({}): {} satellite(s) left out in {} spell(s), {} satellite-epoch(s), {:.0f} s in all "
        "(per satellite, spells/seconds: {}); still left out: {}",
        tag, counts.size(), spells, epochs, seconds, per_sat, open.empty() ? std::string("none") : open);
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
    // The third-signal rule first: a third carrier without its phase-bias record leaves its satellite on the
    // primary two bands, so the satellite rule below never leaves a satellite out for it.
    if (config_.ssrDropUnrecordedThirdSignal()) {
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
            ++third_signal_sat_epochs_;
            for (const char band : lacking) third_signal_removed_ += eraseBandObservables(obs, band);
        }
    }
    // An unsettled third-signal phase bias (signal_integer 0): its phase leaves the update, its code stays; an event at
    // both edges (the satellite enters the set, and leaves it to re-enter with a fresh ambiguity).
    if (config_.getArBand5UnsettledResponse()) {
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
            ++band5_unsettled_sat_epochs_;
        }
        for (const auto& s : unsettled)
            if (!band5_unsettled_prev_.count(s)) {
                ++band5_unsettled_entered_;
                ulog->info("{}Third-signal phase of {} left out: its phase bias is unsettled (band5_unsettled_response)",
                           ctx.epoch_prefix, s);
            }
        for (const auto& s : band5_unsettled_prev_)
            if (!unsettled.count(s) && carriers_now.count(s)) {   // settled, not set or lost
                ++band5_unsettled_left_;
                ulog->info("{}Third-signal phase of {} re-enters with a fresh ambiguity: its phase bias is settled",
                           ctx.epoch_prefix, s);
            }
        band5_unsettled_prev_ = unsettled;
    }
    // An unsettled phase bias on any band: the phase leaves the update, its code stays (ssr_unsettled_phase_out).
    if (config_.ssrUnsettledPhaseOut()) {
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
            for (const auto& c : codes) unsettled_phase_rows_ += eraseObservable(obs, c) ? 1 : 0;
        }
        auto plog = log_manager_.getLogger("rt_engine");
        for (const auto& k : keys)
            if (!unsettled_phase_prev_.count(k)) {
                ++unsettled_phase_entered_;
                plog->debug("{}Phase {} left out: its bias is unsettled (ssr_unsettled_phase_out)", ctx.epoch_prefix, k);
            }
        for (const auto& k : unsettled_phase_prev_)
            if (!keys.count(k) && present.count(k)) {
                ++unsettled_phase_left_;
                plog->debug("{}Phase {} returns with a fresh ambiguity: its bias is settled", ctx.epoch_prefix, k);
            }
        unsettled_phase_prev_ = keys;
    }
    const bool phase_rule = config_.ssrDropUnrecordedPhaseBias();
    if (!config_.ssrDropUnrecorded() && !phase_rule) return;
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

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
    const auto min_kept = static_cast<std::size_t>(
        std::max(1, config_.getCorrectionsReadyGate().min_satellites));
    std::set<std::string> out;
    const auto events = unrecorded_gate_.step(sats, out, t_s, min_kept);
    no_corrected_solution_ = unrecorded_gate_.noSolution();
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
    // The re-coupling edge: the satellite's states are new this epoch, so the flip and
    // discontinuity reactions later in the epoch must not reset them a second time.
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

/**
 * @brief WLS receiver-clock seed.  Self-gated on hasClock(), so it never runs together with
 *        regaugeBssd().  Overwrites the KF clock with the WLS clock when they differ by at
 *        least 0.05 ms (about 15 km), after a data gap, or on the first epoch.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1249-1271); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::seedClockFromWls(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const bool gap_detected = ctx.gap_detected;

    if (state_manager_->hasClock()) {
        const auto wls_result = wls_estimator_->estimate(current_time, modeled_obs);
        if (wls_result.success() && wls_result.state.size() >= 4) {
            const double wls_clock = wls_result.state(3);
            const Eigen::VectorXd sv = state_manager_->getStateVector();
            const size_t clk_idx = state_manager_->getClockIndex();
            const double kf_clock = (sv.size() > static_cast<Eigen::Index>(clk_idx))
                                    ? sv(clk_idx) : 0.0;

            constexpr double kJumpThresh = 0.00005 * 299792458.0; // 0.05 ms (5e-5 s), about 14.99 km
            const double delta = wls_clock - kf_clock;
            const bool should_seed = (std::abs(delta) >= kJumpThresh)
                                     || gap_detected || first_epoch_;
            if (should_seed && sv.size() > static_cast<Eigen::Index>(clk_idx)) {
                Eigen::VectorXd sv2 = sv;
                sv2(clk_idx) = wls_clock;
                state_manager_->setStateVector(sv2);
                ppp_state_.clock_bias = wls_clock;
                log->info("{}Seeded clock: wls={:.1f} kf={:.1f} d={:.1f}",
                          epoch_prefix, wls_clock, kf_clock, delta);
            }
        }
    }
}

/**
 * @brief BSSD code/phase re-gauge: remove the bulk receiver clock.  Self-gated on
 *        enableBetweenSatelliteSd() and !hasClock(), so it never runs together with
 *        seedClockFromWls().  Subtracts the median code innovation (metres) from every
 *        code and phase observable; a common-mode shift leaves the SD observations unchanged.
 *
 * Relocated verbatim from the pre-cut RealTimeEngine::processEpoch
 * (frozen lines 1300-1333); see scripts/rt_seam_verify.py.
 */
void RealTimeEngine::regaugeBssd(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    if (config_.enableBetweenSatelliteSd() && !state_manager_->hasClock()) {
        std::vector<double> code_innov;
        code_innov.reserve(modeled_obs.size());
        for (const auto& o : modeled_obs) {
            for (const auto& [code, val] : o.observed) {
                if (obsTypeOf(code) != ObsType::Code) continue;            // code only
                const auto mit = o.modeled.find(code);
                if (mit == o.modeled.end()) continue;
                const double innov = val - mit->second;
                if (std::isfinite(innov)) code_innov.push_back(innov);
            }
        }
        if (!code_innov.empty()) {
            const size_t mid = code_innov.size() / 2;
            std::nth_element(code_innov.begin(), code_innov.begin() + mid, code_innov.end());
            const double common_clock_m = code_innov[mid];
            if (std::isfinite(common_clock_m)) {
                size_t n_reduced = 0;
                for (auto& o : modeled_obs) {
                    for (auto& kv : o.observed) {
                        const std::string& code = kv.first;
                        if (code.empty()) continue;
                        const ObsType type = obsTypeOf(code);
                        if (type != ObsType::Code && type != ObsType::Phase) continue;  // code + phase
                        kv.second -= common_clock_m;               // common-mode: SD-invariant
                        ++n_reduced;
                    }
                }
                log->debug("{}BSSD re-gauge: removed common rx clock {:.3f} m "
                           "(median of {} code innovations) from {} observables",
                           epoch_prefix, common_clock_m, code_innov.size(), n_reduced);
            }
        }
    }
}


namespace {

/// One satellite's inputs and the engine-side facts the trace and the response need.
struct GrossRowSatFacts {
    std::size_t obs_index{ 0 };   ///< Index into the epoch's modelled set.
    std::string bands;            ///< "1:+12.345;2:+10.111" (code prefits by band, m).
    bool        was_reference{ false };
};

const char* grossRowSysLetter(System sys) {
    switch (sys) {
        case System::GPS:     return "G";
        case System::Galileo: return "E";
        case System::BeiDou:  return "C";
        case System::QZSS:    return "J";
        default:              return "?";
    }
}

}  // namespace

/**
 * @brief The pre-update gross-error test of each satellite's code (processing.gross_row_test).
 *
 * The inputs, per satellite of a CDMA constellation (GLONASS is not tested):
 *  - one code prefit per band (the first code signal of each frequency digit in the modelled set):
 *    observed minus modelled minus the stream code bias, asked with the apply site's own test
 *    (ObservationEquation addSsrBias: the bias age limit times the stale-hold factor when the
 *    bias staleness gate is on; nothing on the network producer, which estimates its biases);
 *  - its row variance (the stochastic model's, as the update will use it);
 *  - the predicted position's variance along the line of sight, a^T P_pred a, with
 *    P_pred = P_pos + q_pos dt I without a velocity state and the CWNA block with one (the
 *    prediction of this epoch has not run yet, and the process noise is what the update will
 *    see: 3,000 m^2 per 30 s epoch at q_pos 100 m^2/s);
 *  - the slant ionosphere state and its variance, or the filter's initial ionosphere variance;
 *  - for the phase half, the L1 phase prefit with the stream phase bias, the carried ambiguity,
 *    the phase colour (when carried) removed and the ionosphere added back, its variance the row's
 *    plus those states' (correlations between them are ignored: the phase half measures only).
 *
 * The response (act mode only, code half only): a declared satellite without an ambiguity state
 * leaves the epoch whole, before the model chooses its reference satellite and builds its rows, so
 * nothing is seeded from it; the first epoch it is not declared seeds it afresh.  A declared
 * satellite with carried ambiguities loses every code observable, also from @c raw_observed, so the
 * seed, the slip detectors and the update see its phase only.  Every epoch re-tests every
 * satellite; the episodes close by a return or a loss, with the closure at run end.
 */
void RealTimeEngine::testGrossRows_(RtEpochContext& ctx) {
    const GrossRowMode mode = parseGrossRowMode(config_.getGrossRowTest());
    if (mode == GrossRowMode::Off) return;
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const GnssTime& current_time = ctx.current_time;
    const double dt = std::max(ctx.dt, 0.0);
    std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const SsrCorrectionStore& store = ssrStore();
    const bool   apply_bias   = config_.getProcessingMode() != ProcessingMode::PPP_RTK_Network;
    const bool   bias_gate    = config_.enableSsrBiasMaxAge();
    const double bias_max_age = config_.getSsrBiasMaxAge() * config_.getSsrBiasStaleHoldFactor();
    const double f_ref        = nominalCarrierFrequencyHz(kIonoReferenceBand);
    const double iono_sd0     = config_.getInitialStd().ionosphere;
    const auto&  references   = meas_model_->getBssdPivotSatellites();

    // The predicted position covariance (this epoch's prediction runs later, in the update).
    Eigen::Matrix3d p_pos = state_manager_->getPositionCovariance();
    const auto& pn = config_.getProcessNoise();
    if (state_manager_->hasVelocity()) {
        const Eigen::MatrixXd P = state_manager_->getCovariance();
        const Eigen::Index ip = static_cast<Eigen::Index>(state_manager_->getPositionIndex());
        const Eigen::Index iv = static_cast<Eigen::Index>(state_manager_->getVelocityIndex());
        p_pos = P.block<3, 3>(ip, ip) + dt * (P.block<3, 3>(ip, iv) + P.block<3, 3>(iv, ip))
              + dt * dt * P.block<3, 3>(iv, iv)
              + Eigen::Matrix3d::Identity() * (pn.acceleration_psd * dt * dt * dt / 3.0);
    } else {
        p_pos += Eigen::Matrix3d::Identity() * (pn.position * dt);
    }
    const Eigen::VectorXd x = state_manager_->getStateVector();

    std::vector<gross_row::SatInput> in;
    std::vector<GrossRowSatFacts> facts;
    for (std::size_t k = 0; k < modeled_obs.size(); ++k) {
        const PppObservation& obs = modeled_obs[k];
        if (obs.system == System::GLONASS) continue;   // FDMA: no common band set
        gross_row::SatInput si;
        GrossRowSatFacts f;
        f.obs_index = k;
        si.sat = obs.satellite;
        si.sys = obs.system;
        si.elev_deg = obs.elevation;
        si.f_ref_hz = f_ref;
        si.iono_prior_var_m2 = iono_sd0 * iono_sd0;
        si.geom_var_m2 = std::max(0.0, obs.los.dot(p_pos * obs.los));
        const int iono_idx = state_manager_->getIonosphereIndex(obs.satellite);
        if (iono_idx >= 0) {
            si.has_iono = true;
            si.iono_ref_m = x(iono_idx);
            si.iono_var_m2 = state_manager_->getStateVariance(iono_idx);
        }
        std::string l1_phase;
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (isIonoFreePairLabel(code) || code.size() < 2) continue;
            const auto o = obs.observed.find(code);
            const auto v = obs.variances.find(code);
            if (o == obs.observed.end() || v == obs.variances.end()) continue;
            const ObsType type = obsTypeOf(code);
            if (type == ObsType::Phase) {
                if (state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(obs.satellite, code)) >= 0)
                    si.has_ambiguity = true;
                if (code[1] == '1' && l1_phase.empty()) l1_phase = code;
                continue;
            }
            if (type != ObsType::Code) continue;
            const char digit = code[1];
            if (std::any_of(si.code.begin(), si.code.end(),
                            [digit](const gross_row::CodeBand& b) { return b.digit == digit; }))
                continue;
            const double freq = nominalCarrierFrequencyOfDigitHz(obs.system, digit);
            if (!(freq > 0.0)) continue;
            double bias = 0.0;
            if (apply_bias)
                bias = kSatBiasSign * (bias_gate ? store.getCodeBias(obs.satellite, code, obs.time, bias_max_age)
                                                 : store.getCodeBias(obs.satellite, code));
            const double u = o->second - kv.second - bias;
            si.code.push_back({ digit, freq, u, v->second });
            f.bands += fmt::format("{}{}:{:+.3f}", f.bands.empty() ? "" : ";", digit, u);
        }
        if (!l1_phase.empty() && si.has_iono) {
            const int amb_idx = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(obs.satellite, l1_phase));
            if (amb_idx >= 0) {
                double pb = 0.0;
                if (apply_bias) {
                    const auto rec = bias_gate ? store.getPhaseBias(obs.satellite, l1_phase, obs.time, bias_max_age)
                                               : store.getPhaseBias(obs.satellite, l1_phase);
                    if (rec) pb = kSatBiasSign * rec->bias_m;
                }
                const double f1 = nominalCarrierFrequencyOfDigitHz(obs.system, '1');
                const double mu1 = (f1 > 0.0) ? (f_ref / f1) * (f_ref / f1) : 1.0;
                double colour = 0.0, colour_var = 0.0;
                const int col_idx = state_manager_->getPhaseColourIndex(obs.satellite);
                if (col_idx >= 0) { colour = x(col_idx); colour_var = state_manager_->getStateVariance(col_idx); }
                si.phase_testable = true;
                si.phase_u_m = obs.observed.at(l1_phase) - obs.modeled.at(l1_phase) - pb - x(amb_idx)
                             + mu1 * si.iono_ref_m - colour;
                si.phase_var_m2 = obs.variances.at(l1_phase) + state_manager_->getStateVariance(amb_idx)
                                + mu1 * mu1 * si.iono_var_m2 + colour_var + si.geom_var_m2;
            }
        }
        const auto ref_it = references.find(systemName(obs.system));
        f.was_reference = (ref_it != references.end() && ref_it->second == obs.satellite);
        in.push_back(std::move(si));
        facts.push_back(std::move(f));
    }

    const gross_row::EpochVerdict verdict = gross_row::evaluateGrossRows(in);

    // Counters.
    auto& c = gross_row_counters_;
    ++c.epochs;
    std::set<System> abstaining_sys;
    for (const auto& cv : verdict.cons) {
        if (cv.n_code > 0 && !cv.tested) ++c.too_few;
        if (cv.abstained) { ++c.abstained; abstaining_sys.insert(cv.sys); }
        if (cv.phase_abstained) ++c.phase_abstained;
    }
    std::set<std::string> present, declared, abstaining;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const auto& v = verdict.sats[i];
        present.insert(v.sat);
        if (abstaining_sys.count(v.sys)) abstaining.insert(v.sat);
        if (v.tested) {
            ++c.sat_epochs;
            if (v.n_bands == 1) ++c.single_band;
            if (v.T > gross_row::kNormalCrit) ++c.over_range;
        }
        if (v.resid_tested) {
            ++c.resid_tested;
            if (v.resid_chi2 > v.resid_crit) ++c.over_resid;
        }
        if (v.declared) {
            declared.insert(v.sat);
            ++c.declared;
            if (v.n_bands == 1) ++c.declared_single_band;
        }
        if (v.phase_tested) ++c.phase_sat_epochs;
        if (v.phase_over) ++c.phase_over;
    }

    // The response (act mode, code half).
    std::vector<std::string> action(in.size(), "none");
    std::set<std::size_t> erase_whole;
    if (mode == GrossRowMode::Act) {
        for (std::size_t i = 0; i < in.size(); ++i) {
            if (!verdict.sats[i].declared) continue;
            PppObservation& obs = modeled_obs[facts[i].obs_index];
            if (!in[i].has_ambiguity) {
                erase_whole.insert(facts[i].obs_index);
                action[i] = "whole";
                ++c.declared_whole;
                continue;
            }
            std::vector<std::string> codes;
            for (const auto& kv : obs.observed)
                if (obsTypeOf(kv.first) == ObsType::Code) codes.push_back(kv.first);
            for (const auto& kv : obs.modeled)
                if (obsTypeOf(kv.first) == ObsType::Code
                    && std::find(codes.begin(), codes.end(), kv.first) == codes.end())
                    codes.push_back(kv.first);
            for (const auto& code : codes) eraseObservable(obs, code);
            for (auto it = obs.raw_observed.begin(); it != obs.raw_observed.end();) {
                if (obsTypeOf(it->first) == ObsType::Code) it = obs.raw_observed.erase(it);
                else ++it;
            }
            action[i] = "code_out";
            ++c.declared_code_out;
        }
    }

    // The trace: one row per tested-constellation satellite.
    if (!gross_row_trace_tried_) {
        gross_row_trace_tried_ = true;
        std::error_code ec;
        const std::filesystem::path log_dir{ "logs" };
        std::filesystem::create_directories(log_dir, ec);
        gross_row_trace_.open(log_dir / "gross_row_test.csv");
        if (gross_row_trace_)
            gross_row_trace_ << "week,tow,sat,sys,elev_deg,n_bands,bands_u_m,has_amb,has_iono,was_ref,geom_sd_m,"
                                "tested,range_m,centre_m,sigma_m,robust_m,T,resid_dof,resid_chi2,resid_crit,over,"
                                "declared,abstained,phase_tested,phase_d_m,phase_scale_m,phase_T,phase_over,action\n";
        else
            log->warn("Real-time engine: failed to open the gross-row trace {}",
                      (log_dir / "gross_row_test.csv").string());
    }
    if (gross_row_trace_) {
        for (std::size_t i = 0; i < in.size(); ++i) {
            const auto& v = verdict.sats[i];
            gross_row_trace_ << fmt::format(
                "{},{:.3f},{},{},{:.2f},{},{},{},{},{},{:.3f},{},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{},{:.4f},{:.4f},"
                "{},{},{},{},{:.4f},{:.4f},{:.4f},{},{}\n",
                current_time.week, current_time.tow, v.sat, grossRowSysLetter(v.sys), in[i].elev_deg, v.n_bands,
                facts[i].bands, in[i].has_ambiguity ? 1 : 0, in[i].has_iono ? 1 : 0, facts[i].was_reference ? 1 : 0,
                std::sqrt(in[i].geom_var_m2), v.tested ? 1 : 0, v.range_m, v.centre_m, v.sigma_m, v.robust_m, v.T,
                v.resid_dof, v.resid_chi2, v.resid_crit, v.over ? 1 : 0, v.declared ? 1 : 0,
                abstaining.count(v.sat) ? 1 : 0, v.phase_tested ? 1 : 0, v.phase_d_m, v.phase_scale_m, v.phase_T,
                v.phase_over ? 1 : 0, action[i]);
        }
    }

    // The episode edges.
    const auto events = gross_row_episodes_.step(present, declared, abstaining, c);
    for (const auto& ev : events) {
        using Kind = gross_row::GrossRowEpisodes::Event::Kind;
        if (ev.kind == Kind::Open) {
            const auto it = std::find_if(verdict.sats.begin(), verdict.sats.end(),
                                         [&](const gross_row::SatVerdict& v) { return v.sat == ev.sat; });
            const std::size_t i = static_cast<std::size_t>(it - verdict.sats.begin());
            log->info("{}Gross-row test: {} declared (range statistic {:.1f}, offset {:+.3f} m, scale {:.3f} m; "
                      "band-fit residual {}; {} band(s), elevation {:.1f} deg; {}; action {})",
                      epoch_prefix, ev.sat, it->T, it->range_m - it->centre_m, std::max(it->sigma_m, it->robust_m),
                      it->resid_tested ? fmt::format("{:.1f} of {:.1f}", it->resid_chi2, it->resid_crit) : std::string("untested"),
                      it->n_bands, in[i].elev_deg, in[i].has_ambiguity ? "carried ambiguities" : "no ambiguity state",
                      action[i]);
        } else if (ev.kind == Kind::Return) {
            log->info("{}Gross-row test: {} returns ({})", epoch_prefix, ev.sat,
                      ev.by_abstention ? "its constellation abstains" : "below the bar");
        } else {
            log->info("{}Gross-row test: {} lost while declared (left the epoch's set)", epoch_prefix, ev.sat);
        }
    }

    if (!erase_whole.empty()) {
        std::vector<PppObservation> kept;
        kept.reserve(modeled_obs.size());
        for (std::size_t k = 0; k < modeled_obs.size(); ++k)
            if (!erase_whole.count(k)) kept.push_back(std::move(modeled_obs[k]));
        modeled_obs = std::move(kept);
    }
}

void RealTimeEngine::logGrossRowTestSummary(const char* tag) const {
    if (parseGrossRowMode(config_.getGrossRowTest()) == GrossRowMode::Off) return;   // key off: never printed
    const auto& c = gross_row_counters_;
    auto log = log_manager_.getLogger("rt_engine");
    log->info("[RT] Consumer gross-row test ({}, mode '{}', alpha {:g}, max fraction {:.2f}): epochs {} / "
              "satellite-epochs tested {} (single-band {}) -> over the range bar {}, over the residual bar {} "
              "(of {} tested); declared {} (single-band {}); act: whole {} / code out {}; abstained {} / "
              "too few {} constellation-epochs",
              tag, config_.getGrossRowTest(), gross_row::kAlpha, gross_row::kMaxFraction, c.epochs, c.sat_epochs,
              c.single_band, c.over_range, c.over_resid, c.resid_tested, c.declared, c.declared_single_band,
              c.declared_whole, c.declared_code_out, c.abstained, c.too_few);
    log->info("[RT] Consumer gross-row test ({}): phase half (measured only) satellite-epochs {} -> over {}, "
              "abstained {}; episodes {} -> returned {} (by abstention {}) / lost {} / still out {}; closure {}",
              tag, c.phase_sat_epochs, c.phase_over, c.phase_abstained, c.opened, c.returned,
              c.returned_by_abstention, c.lost, gross_row_episodes_.open(),
              gross_row_episodes_.closureHolds(c) ? "HOLDS" : "BROKEN");
}

} // namespace GnssProcessor
