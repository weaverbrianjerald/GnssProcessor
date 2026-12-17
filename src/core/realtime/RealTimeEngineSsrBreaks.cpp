/**
 * @file RealTimeEngineSsrBreaks.cpp
 * @brief SSR datum-break reactions for RealTimeEngine::processEpoch.
 *
 * Five relocated handlers react when the network producer moves its datum
 * (reactToGenerationChange, logProducerStatus, resetOnPhaseBiasDisc,
 * reinflateOnCodeBiasDisc, reinflateOnClockDisc); the file also holds the
 * declared-roster consumer and the hold, carry and translate variants that
 * resetOnPhaseBiasDisc dispatches.  The broadcast-baseline jump response
 * (reactToEphemerisJumps_) sits here too: it answers a change of the broadcast
 * record under the SSR rather than a step of the SSR itself.
 *
 * Order matters: reactToGenerationChange applies the union of the
 * finer-grained reactions globally (a producer restart re-realizes every
 * bias and level at once, with disc counters re-seeded to 0), so it must
 * run before the per-signal handlers, which would otherwise see 0->0 as "no
 * change".  All five are no-ops without SSR content, so live RTCM streams
 * stay byte-identical.
 */

#include "realtime/RealTimeEngine.hpp"
#include "realtime/AppliedCorrection.hpp"  // what a phase row applies of clock and bias
#include "realtime/UserReadClock.hpp"      // the step tests' histories across a broadcast record change
#include "products/LiveEphemerisStore.hpp" // the user's broadcast records
#include "config/NetworkConfigTypes.hpp"   // network.closed_loop.unsettled_float and keep_test_form
#include "common/GnssIdentity.hpp"
#include "math/TimeUtils.hpp"
#include "common/PppUtils.hpp"
#include "measurement/StateInitializer.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "common/Constants.hpp"           // the L1 reference frequency
#include "common/SignalBand.hpp"          // a phase signal's carrier
#include "filter/StateKeySchema.hpp"      // the ambiguity keys
#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <map>
#include <fmt/format.h>
#include <set>
#include <string>
#include <tuple>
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

void RealTimeEngine::refreshDeclaredRoster_() {
    ++roster_consumer_.epochs;
    NetworkSignalDeclaration decl = ssrStore().declaredRoster();
    const bool changed = (decl != ssr_declared_roster_);
    if (decl.present) ++roster_consumer_.epochs_declared;
    if (changed) {
        if (ssr_declared_roster_.present) ++roster_consumer_.decl_changes;
        ssr_declared_roster_ = std::move(decl);
    }
    // The latch is decided inside computeModels at a constellation's first epoch,
    // so the declaration must reach the model before that call.  It is handed
    // over on every change and on the first epoch, so a mid-run change also
    // reaches a constellation whose latch is not yet decided.
    if (changed || roster_consumer_.epochs == 1)
        ppp_model_->setDeclaredSignalRoster(ssr_declared_roster_,
                                            config_.consumerRosterLatch());

    if (declared_roster_logged_) return;
    // Log one line, once, in either direction: an armed knob on a wire that
    // carries no declaration is inert and reports it (standing invariant 4), and
    // a declaration arriving at an unarmed consumer is logged as the phase-5a
    // observatory.
    auto log = log_manager_.getLogger("rt_engine");
    if (ssr_declared_roster_.present) {
        declared_roster_logged_ = true;
        log->info("[RT] Signal identity: the producer DECLARES its signal roster on this "
                  "wire: {}.  The consumer's band latch {} it (network.closed_loop."
                  "roster_latch {}), and every freshness flip is attributed against it.",
                  signalDeclarationSummary(ssr_declared_roster_),
                  config_.consumerRosterLatch() ? "FOLLOWS" : "is only COMPARED with",
                  config_.consumerRosterLatch() ? "armed" : "off");
    } else if (config_.consumerRosterLatch() && roster_consumer_.epochs > 1) {
        declared_roster_logged_ = true;
        log->warn("[RT] Signal identity: network.closed_loop.roster_latch is armed but this "
                  "wire carries NO declared signal roster (the producer did not arm "
                  "network.ledger_emit), so the knob is INERT: the latch keeps the "
                  "consumer's own rule and every freshness flip keeps today's response.");
    }
}

bool RealTimeEngine::noteFreshnessFlip_(const std::string& key, const std::string& sat,
                                        const std::string& signal, const std::string& cons,
                                        const char* domain, bool was_fresh, bool now_fresh,
                                        bool on_wire, const GnssTime& t) {
    (void)key;
    ++roster_consumer_.flips;
    if (domain[0] == 'p') ++roster_consumer_.flips_phase; else ++roster_consumer_.flips_code;
    if (now_fresh) ++roster_consumer_.flip_to_fresh; else ++roster_consumer_.flip_to_stale;

    // The three-way split of E3, read in this order because each test is only
    // meaningful when the one before it failed:
    //   1. the declaration names no family for this signal at all: the network
    //      structurally does not carry it, so its absence is not a staleness;
    //   2. it does, but the store holds no record for this satellite: the family
    //      exists and is absent here (the dropouts of the multi-site consumer);
    //   3. a record exists and the age gate refused it: a genuine staleness.
    const bool have_decl = ssr_declared_roster_.present;
    const FlipAttribution att = signalDeclarationAttributeFlip(
        ssr_declared_roster_, cons, signal, domain[0] == 'p', on_wire);
    const char* cls = flipAttributionName(att);
    switch (att) {
    case FlipAttribution::NoDeclaration: ++roster_consumer_.flip_no_decl;    break;
    case FlipAttribution::Undeclared:    ++roster_consumer_.flip_undeclared; break;
    case FlipAttribution::OffWire:       ++roster_consumer_.flip_off_wire;   break;
    case FlipAttribution::Stale:         ++roster_consumer_.flip_stale;      break;
    }
    const bool undeclared = (att == FlipAttribution::Undeclared);

    if (roster_consumer_.flip_events < kRosterFlipEventCap) {
        ++roster_consumer_.flip_events;
        // Record the identity of the flip (satellite, signal, from, to, epoch)
        // on the ARC tier the other lifecycle edges use, for both edges
        // of the gate.
        if (consumer_sat_trace_)
            noteConsumerSatEvent_(sat + "|" + signal,
                                  now_fresh ? "flip_to_fresh" : "flip_to_stale");
        auto log = log_manager_.getLogger("rt_engine");
        log->info("[RT] ARC ssr_freshness_flip {} {} {} ({} -> {}) class={} on_wire={} "
                  "declared={} tow={:.1f}",
                  domain, sat, signal, was_fresh ? "fresh" : "stale",
                  now_fresh ? "fresh" : "stale", cls, on_wire ? 1 : 0,
                  have_decl ? 1 : 0, t.tow);
    } else {
        ++roster_consumer_.flip_events_suppressed;
    }
    // Only the Undeclared class is suppressed, and only with the knob armed (C2).
    return undeclared && config_.consumerRosterLatch();
}

const PppModel::DeclaredLatchCounters& RealTimeEngine::declaredLatchCounters() const {
    return ppp_model_->declaredLatchCounters();
}

void RealTimeEngine::logRosterConsumerSummary(const char* tag) const {
    const auto& r = roster_consumer_;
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
            if (consumer_sat_trace_)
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
 * @brief A datum change of the network -> keep or reset each satellite, re-validate, count
 *        (card DHH, @c network.closed_loop.datum_change_keep_holds).
 *
 * Under @c network.datum_change_mark_scope "clock" a datum change steps only the clock
 * counters of its constellation; a satellite whose phase counter stepped too is handled by
 * the phase reactions below as before.  For the others the drift-corrected step of the
 * satellite's correction per phase signal (@ref keepTestCorrectionM: clock c0 plus phase bias
 * as built, what the row applies under @c network.closed_loop.keep_test_form "applied" and
 * "applied_iono_free") is
 * compared with the median of the stepped satellites (@ref decideDatumHold).  Over unequal
 * intervals (after a skip, or a product epoch that did not come) the drift of the interval before is
 * scaled to this one and the step's bound grows with its extrapolation (DatumHold.hpp).  A kept satellite
 * keeps its states, the receiver clock takes the common step (reinflateOnClockDisc), a refused one has
 * its ambiguities reset as on a phase discontinuity.  The re-coupling edge is the hold
 * release rule, whose releases are counted for kDatumHoldWindowEpochs epochs.
 */
void RealTimeEngine::reactToDatumChange_(RtEpochContext& ctx) {
    if (!config_.ssrDatumChangeKeepHolds()) return;   // arming gate
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const auto& ssr = ssrStore();

    // Re-coupling edge: the integer search of the previous epoch, inside the window.
    if (dhh_window_left_ > 0) {
        if (last_ar_ran_) dhh_counters_.released_in_window += last_ar_result_.held_left;
        if (--dhh_window_left_ == 0 && last_ar_ran_)
            dhh_counters_.held_at_window_end += last_ar_result_.n_held_pairs;
    }
    if (!config_.enableBetweenSatelliteSd()) {
        if (!dhh_inert_logged_)
            log->warn("{}network.closed_loop.datum_change_keep_holds is armed on an undifferenced "
                      "user: inert (the check rests on between-satellite differences).", epoch_prefix);
        dhh_inert_logged_ = true;
        return;
    }

    // Gather: for every observed satellite with a clock, its counters and the
    // correction of each raw phase signal; a satellite of a datum change is one whose clock
    // counter stepped (after a first sighting) while none of its phase counters did.
    const KeepTestForm form = parseKeepTestForm(config_.getNetworkConfig().closed_loop.keep_test_form)
                                  .value_or(KeepTestForm::ClockPlusBias);
    std::vector<DatumHoldSample> samples;
    std::map<std::string, std::vector<std::string>> codes_of;   // stepped sat -> its phase signals
    struct Update { std::string key; double t_s; double value_m; };
    std::vector<Update> updates;
    for (const auto& obs : modeled_obs) {
        const auto oc = ssr.getOrbitClock(obs.satellite, obs.time);
        const auto clk_ctr = ssr.getClockDiscontinuity(obs.satellite);
        if (!oc || !clk_ctr) continue;
        const double t_s = oc->epoch_time.week * 604800.0 + oc->epoch_time.tow;
        const auto last_clk = dhh_last_clk_ctr_.find(obs.satellite);
        const bool clk_stepped = last_clk != dhh_last_clk_ctr_.end() && last_clk->second != *clk_ctr;
        dhh_last_clk_ctr_[obs.satellite] = *clk_ctr;
        bool pb_stepped = false;
        std::vector<std::pair<std::string, double>> corr;   // signal -> its correction (keepTestCorrectionM)
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
            const auto pb = ssr.getPhaseBias(obs.satellite, code);
            if (!pb) continue;
            const std::string key = obs.satellite + "|" + code;
            const auto last_pb = dhh_last_pb_ctr_.find(key);
            if (last_pb != dhh_last_pb_ctr_.end() && last_pb->second != pb->discontinuity_counter)
                pb_stepped = true;
            dhh_last_pb_ctr_[key] = pb->discontinuity_counter;
            corr.emplace_back(code, keepTestCorrectionM(oc->c0, pb->bias_m, form));
        }
        // The history is read in the broadcast record of this epoch's correction (a no-op without a stamp).
        const int record = ownClockStamp(oc->iode, oc->clock_iode);
        for (const auto& [code, value] : corr) {
            const std::string key = obs.satellite + "|" + code;
            if (const auto hk = dhh_hist_.find(key); hk != dhh_hist_.end())
                rebaseStepHistory_(obs.satellite, hk->second, dhh_hist_n_[key], dhh_hist_rec_[key], record,
                                   keepTestClockCoefficient(form));
            else
                dhh_hist_rec_[key] = record;
            if (clk_stepped && !pb_stepped) {
                DatumHoldSample s;
                s.sat           = obs.satellite;
                s.constellation = obs.satellite.empty() ? 'G' : obs.satellite[0];
                s.signal        = code;
                const auto h = dhh_hist_.find(key);
                const auto n = dhh_hist_n_.find(key);
                if (h != dhh_hist_.end() && n != dhh_hist_n_.end() && n->second >= 2) {
                    const double dt1 = t_s - h->second[0].first;
                    const double dt2 = h->second[0].first - h->second[1].first;
                    if (dt1 > 0.0 && std::abs(dt1 - dt2) < 1e-3) {
                        s.has_step = true;
                        s.step_m = (value - h->second[0].second) - (h->second[0].second - h->second[1].second);
                        s.dt1_s  = dt1;
                        s.dt2_s  = dt2;
                    } else if (dt1 > 0.0 && dt2 > 0.0) {
                        // Unequal intervals: the drift of the interval before, scaled to this one; the
                        // step carries the extrapolation's extra uncertainty.
                        s.has_step      = true;
                        s.step_m        = (value - h->second[0].second)
                                        - (h->second[0].second - h->second[1].second) * (dt1 / dt2);
                        s.extra_sigma_m = datumHoldExtraSigmaM(dt1, dt2);
                        s.dt1_s         = dt1;
                        s.dt2_s         = dt2;
                    }
                }
                samples.push_back(s);
                codes_of[obs.satellite].push_back(code);
            }
            updates.push_back({key, t_s, value});
        }
    }
    // The histories advance once per product epoch (a repeated product epoch is not a step).
    for (const auto& u : updates) {
        auto& h = dhh_hist_[u.key];
        int& n = dhh_hist_n_[u.key];
        if (n > 0 && h[0].first == u.t_s) continue;
        h[1] = h[0];
        h[0] = { u.t_s, u.value_m };
        n = std::min(n + 1, 2);
    }
    if (samples.empty()) return;

    // Decoupling edge: keep or refuse each satellite.
    const auto verdicts = decideDatumHold(samples);
    ++dhh_counters_.changes_met;
    if (last_ar_ran_) dhh_counters_.holds_at_change += last_ar_result_.n_held_pairs;
    dhh_window_left_ = kDatumHoldWindowEpochs;
    const double reset_std = config_.getAmbiguityStd();
    std::size_t kept = 0;
    for (const auto& v : verdicts) {
        if (v.keep) {
            ++kept;
            ++dhh_counters_.sats_kept;
            dhh_counters_.max_residual_m = std::max(dhh_counters_.max_residual_m, v.residual_m);
            continue;
        }
        ++dhh_counters_.sats_refused;
        switch (v.why) {
            case DatumHoldRefusal::NoHistory:     ++dhh_counters_.refused_no_history; break;
            case DatumHoldRefusal::OverBound:     ++dhh_counters_.refused_over_bound; break;
            case DatumHoldRefusal::FewSatellites: ++dhh_counters_.refused_few;        break;
            case DatumHoldRefusal::DriftOverLine: ++dhh_counters_.refused_drift_over_line; break;
            case DatumHoldRefusal::None:          break;
        }
        for (const auto& code : codes_of[v.sat]) {
            state_manager_->resetAmbiguity(StateKeys::makeAmbiguityKey(v.sat, code), reset_std);
            noteConsumerSatEvent_(v.sat + "|" + code, "dhh_refused");   // consumer satellite trace (no-op unarmed)
            noteAmbLevelDisturbed_(v.sat);                               // ambiguity level check (no-op unarmed)
        }
        if (v.why == DatumHoldRefusal::DriftOverLine)
            log->info("{}Datum change: {} refused (drift_over_line: its step over {:.0f} s after {:.0f} s carries "
                      "{:.0f} x {:.4f} m of extrapolated drift, over the line {:.4f} m): ambiguities reset",
                      epoch_prefix, v.sat, v.dt1_s, v.dt2_s, kDatumHoldDriftSigmas, v.extra_sigma_m, kDatumHoldBoundM);
        else
            log->info("{}Datum change: {} refused ({}, residual {:.4f} m): ambiguities reset",
                      epoch_prefix, v.sat, datumHoldRefusalName(v.why), v.residual_m);
    }
    log->info("{}Datum change: {} satellite(s) of a clock-only step, {} kept, {} refused; holds "
              "re-validated over the next {} epochs.", epoch_prefix, verdicts.size(), kept,
              verdicts.size() - kept, kDatumHoldWindowEpochs);
}

/**
 * @brief Re-expresses one step-test history in the broadcast record of this epoch's correction.
 *
 * The three step tests that follow the correction from epoch to epoch (the keep test of a datum change,
 * the keep test of a single-satellite mark, the pair step of the unsettled float) call it before they
 * read a key's history, so a change of the stamped record (the correction steps by the record
 * difference while the clock the user applies does not move) is no step of the satellite.  On a
 * "brdc:" product (SsrCorrectionStore::broadcastReferencedWire) the radial change of the orbit is
 * part of the record difference; on a "sp3+brdc:" product the clock only.
 */
void RealTimeEngine::rebaseStepHistory_(const std::string& sat, std::array<std::pair<double, double>, 2>& hist,
                                        int n, int& hist_record, int record, double clock_coeff) {
    const auto r = rebaseHistoryToRecord(LiveEphemerisStore::getInstance(), sat, hist, n, hist_record, record,
                                         clock_coeff, ssrStore().broadcastReferencedWire());
    if (r == HistoryRebase::Rebased) ++rec_hist_rebased_;
    else if (r == HistoryRebase::Unknown) ++rec_hist_unknown_;
}

void RealTimeEngine::logDatumHoldSummary(const char* tag) const {
    if (!config_.ssrDatumChangeKeepHolds()) return;   // key off: never printed (byte-identical)
    const auto& c = dhh_counters_;
    log_manager_.getLogger("rt_engine")->info(
        "Datum-change keep-holds ({}): changes met {}; satellites kept {} / refused {} "
        "(no_history {} / over_bound {} / few_satellites {}), drift_over_line {}; max residual kept {:.4f} m; "
        "holds at change {}; released in the re-validation window {}; held at window end {}",
        tag, c.changes_met, c.sats_kept, c.sats_refused, c.refused_no_history,
        c.refused_over_bound, c.refused_few, c.refused_drift_over_line, c.max_residual_m, c.holds_at_change,
        c.released_in_window, c.held_at_window_end);
}

/**
 * @brief A single-satellite mark without a product step -> keep the satellite, re-validate,
 *        count (card SMK, @c network.closed_loop.mark_keep_unstepped).
 *
 * The network marks one satellite (its phase counters step) for reasons of its own, such as
 * the gross line-of-sight screen's emit mark.  When the products did not move at the mark, the
 * reset of the satellite's ambiguities discards phase information the mark does not concern.
 * Here, ahead of resetOnPhaseBiasDisc, every observed satellite's correction per phase signal
 * (@ref keepTestCorrectionM: clock c0 plus phase bias as built, what the row applies under
 * @c network.closed_loop.keep_test_form "applied" and "applied_iono_free") is followed; at an epoch
 * with marked satellites @ref decideMarkKeep compares each marked satellite's drift-corrected step
 * with the median of the unmarked satellites, per signal; under "applied_iono_free"
 * @ref decideMarkKeepIonoFree tests the ionosphere-free step of a satellite's signal pair, with a
 * floor from the row's sigma in the user's stochastic model (the modelled variance of each signal at
 * this epoch, elevation included), and its wide-lane step.  A kept satellite's counter steps are
 * consumed (noteSsrDiscontinuity),
 * so the reset path leaves it alone; a refused one is reset by the reset path, as without the
 * key.  The re-coupling edge is the hold release rule, whose releases are counted for
 * kMarkKeepWindowEpochs epochs, and the post-fit phase test, which still sees every row.
 */
void RealTimeEngine::keepUnsteppedMarks_(RtEpochContext& ctx) {
    if (!config_.ssrMarkKeepUnstepped()) return;   // arming gate
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const auto& ssr = ssrStore();

    // Re-coupling edge: the integer search of the previous epoch, inside the window.
    if (smk_window_left_ > 0) {
        if (last_ar_ran_) smk_counters_.released_in_window += last_ar_result_.held_left;
        --smk_window_left_;
    }
    if (!config_.enableBetweenSatelliteSd() || config_.ssrPhaseBiasStepTranslate()
        || config_.ssrPhaseBiasDiscCarry()) {
        if (!smk_inert_logged_)
            log->warn("{}network.closed_loop.mark_keep_unstepped is armed on a user that is "
                      "undifferenced or carries / translates phase-bias steps itself: inert.",
                      epoch_prefix);
        smk_inert_logged_ = true;
        return;
    }

    // Gather one sample per (observed satellite, raw phase signal with a bias); a key whose
    // entry carries a hold generation belongs to the phase-bias hold reaction and is left out.
    const PppUtils& utils = ppp_model_->pppUtils();
    const KeepTestForm form = parseKeepTestForm(config_.getNetworkConfig().closed_loop.keep_test_form)
                                  .value_or(KeepTestForm::ClockPlusBias);
    std::vector<MarkKeepSample> samples;
    std::map<std::string, std::vector<std::pair<std::string, int>>> marks_of;   // sat -> (signal, counter)
    struct Update { std::string key; double t_s; double value_m; };
    std::vector<Update> updates;
    for (const auto& obs : modeled_obs) {
        const auto oc = ssr.getOrbitClock(obs.satellite, obs.time);
        if (!oc) continue;
        const double t_s = oc->epoch_time.week * 604800.0 + oc->epoch_time.tow;
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
            const auto pb = ssr.getPhaseBias(obs.satellite, code);
            if (!pb || pb->hold_generation != 0) continue;
            const std::string key = obs.satellite + "|" + code;
            MarkKeepSample s;
            s.sat           = obs.satellite;
            s.constellation = obs.satellite.empty() ? 'G' : obs.satellite[0];
            s.signal        = code;
            s.wavelength_m  = utils.getWavelength(obs.system, code, obs.satellite);
            const auto last_ctr = smk_last_pb_ctr_.find(key);
            s.marked = last_ctr != smk_last_pb_ctr_.end() && last_ctr->second != pb->discontinuity_counter;
            smk_last_pb_ctr_[key] = pb->discontinuity_counter;
            const auto last_flag = smk_last_flag_.find(key);
            s.settled = pb->signal_integer && last_flag != smk_last_flag_.end() && last_flag->second;
            smk_last_flag_[key] = pb->signal_integer;
            if (const auto var = obs.variances.find(code); var != obs.variances.end() && var->second > 0.0)
                s.phase_sigma_m = std::sqrt(var->second);   // the row's sigma, read by the ionosphere-free form only
            const double value = keepTestCorrectionM(oc->c0, pb->bias_m, form);
            // The history is read in the broadcast record of this epoch's correction (a no-op without a stamp).
            if (const auto hk = smk_hist_.find(key); hk != smk_hist_.end())
                rebaseStepHistory_(obs.satellite, hk->second, smk_hist_n_[key], smk_hist_rec_[key],
                                   ownClockStamp(oc->iode, oc->clock_iode), keepTestClockCoefficient(form));
            else
                smk_hist_rec_[key] = ownClockStamp(oc->iode, oc->clock_iode);
            const auto h = smk_hist_.find(key);
            const auto n = smk_hist_n_.find(key);
            if (h != smk_hist_.end() && n != smk_hist_n_.end() && n->second >= 2) {
                const double dt1 = t_s - h->second[0].first;
                const double dt2 = h->second[0].first - h->second[1].first;
                if (dt1 > 0.0 && std::abs(dt1 - dt2) < 1e-3) {
                    s.has_step = true;
                    s.step_m = (value - h->second[0].second) - (h->second[0].second - h->second[1].second);
                }
            }
            if (s.marked) marks_of[obs.satellite].emplace_back(code, pb->discontinuity_counter);
            samples.push_back(s);
            updates.push_back({key, t_s, value});
        }
    }
    // The histories advance once per product epoch (a repeated product epoch is not a step).
    for (const auto& u : updates) {
        auto& h = smk_hist_[u.key];
        int& n = smk_hist_n_[u.key];
        if (n > 0 && h[0].first == u.t_s) continue;
        h[1] = h[0];
        h[0] = { u.t_s, u.value_m };
        n = std::min(n + 1, 2);
    }
    if (marks_of.empty()) return;

    // Decoupling edge: keep or refuse each marked satellite.
    const char* left_to = config_.getNetworkConfig().closed_loop.unsettled_float == "off"
                              ? "the phase-bias reset"
                              : "the unsettled float, else to the phase-bias reset";
    const auto verdicts = form == KeepTestForm::AppliedIonoFree ? decideMarkKeepIonoFree(samples)
                                                                : decideMarkKeep(samples);
    ++smk_counters_.epochs_marked;
    bool any_kept = false;
    for (const auto& v : verdicts) {
        if (!v.keep) {
            ++smk_counters_.sats_refused;
            switch (v.why) {
                case MarkKeepRefusal::DatumWide:     ++smk_counters_.refused_datum_wide; break;
                case MarkKeepRefusal::Unsettled:     ++smk_counters_.refused_unsettled;  break;
                case MarkKeepRefusal::NoHistory:     ++smk_counters_.refused_no_history; break;
                case MarkKeepRefusal::NoScale:       ++smk_counters_.refused_no_scale;   break;
                case MarkKeepRefusal::NoPower:       ++smk_counters_.refused_no_power;   break;
                case MarkKeepRefusal::OverBound:     ++smk_counters_.refused_over_bound; break;
                case MarkKeepRefusal::WideLane:      ++smk_counters_.refused_wide_lane;  break;
                case MarkKeepRefusal::None:          break;
            }
            if (v.iono_free)
                log->info("{}Single-satellite mark: {} refused ({}, ionosphere-free step {:.2f} mm, bound {:.2f} mm = "
                          "{:.2f} robust sigmas of {} steps, floor {:.2f} mm, wide lane {:+.3f} cycle): left to {}",
                          epoch_prefix, v.sat, markKeepRefusalName(v.why), 1e3 * v.residual_m, 1e3 * v.bound_m,
                          v.multiplier, v.n_ref, 1e3 * v.floor_m, v.wide_lane_cyc, left_to);
            else
                log->info("{}Single-satellite mark: {} refused ({}, residual {:.3f} cycle, bound {:.3f} = {:.2f} "
                          "robust sigmas of {} steps): left to {}", epoch_prefix, v.sat,
                          markKeepRefusalName(v.why), v.residual_cyc, v.bound_cyc, v.multiplier, v.n_ref, left_to);
            continue;
        }
        any_kept = true;
        ++smk_counters_.sats_kept;
        if (v.under_floor) ++smk_counters_.kept_under_floor;
        smk_counters_.max_residual_cyc = std::max(smk_counters_.max_residual_cyc, v.residual_cyc);
        for (const auto& [code, ctr] : marks_of[v.sat]) {
            state_manager_->noteSsrDiscontinuity(v.sat + "|" + code, ctr);   // consumed: no reset
            noteConsumerSatEvent_(v.sat + "|" + code, "mark_kept");          // consumer satellite trace (no-op unarmed)
        }
        if (v.iono_free)
            log->info("{}Single-satellite mark: {} kept (ionosphere-free step {:.2f} mm, bound {:.2f} mm = {:.2f} "
                      "robust sigmas of {} steps, floor {:.2f} mm{}, wide lane {:+.3f} cycle): its ambiguities and "
                      "holds are untouched", epoch_prefix, v.sat, 1e3 * v.residual_m, 1e3 * v.bound_m, v.multiplier,
                      v.n_ref, 1e3 * v.floor_m, v.under_floor ? ", over the bound and under the floor" : "",
                      v.wide_lane_cyc);
        else
            log->info("{}Single-satellite mark: {} kept (residual {:.3f} cycle, bound {:.3f} = {:.2f} robust "
                      "sigmas of {} steps): its ambiguities and holds are untouched", epoch_prefix, v.sat,
                      v.residual_cyc, v.bound_cyc, v.multiplier, v.n_ref);
    }
    if (any_kept) {
        if (last_ar_ran_) smk_counters_.holds_at_keep += last_ar_result_.n_held_pairs;
        smk_window_left_ = kMarkKeepWindowEpochs;
    }
}

void RealTimeEngine::logMarkKeepSummary(const char* tag) const {
    if (!config_.ssrMarkKeepUnstepped()) return;   // key off: never printed (byte-identical)
    const auto& c = smk_counters_;
    log_manager_.getLogger("rt_engine")->info(
        "Single-satellite mark keep ({}): epochs with a mark {}; satellites kept {} / refused {} "
        "(datum_wide {} / unsettled {} / no_history {} / no_scale {} / no_power {} / over_bound {}); "
        "max residual kept {:.3f} cycle; holds at keep {}; released in the re-validation window {}",
        tag, c.epochs_marked, c.sats_kept, c.sats_refused, c.refused_datum_wide,
        c.refused_unsettled, c.refused_no_history, c.refused_no_scale, c.refused_no_power,
        c.refused_over_bound,
        c.max_residual_cyc, c.holds_at_keep, c.released_in_window);
    if (parseKeepTestForm(config_.getNetworkConfig().closed_loop.keep_test_form) == KeepTestForm::AppliedIonoFree)
        log_manager_.getLogger("rt_engine")->info(
            "Single-satellite mark keep ({}), form applied_iono_free: refused for the wide-lane step {}; kept over "
            "the bound and under the floor {} (under this form the largest kept residual is in narrow-lane cycles)",
            tag, c.refused_wide_lane, c.kept_under_floor);
}

/**
 * @brief The user keeps a float through a satellite's unsettled time
 *        (@c network.closed_loop.unsettled_float; UnsettledFloat.hpp).
 *
 * Ahead of resetOnPhaseBiasDisc and after keepUnsteppedMarks_, every observed satellite's integer
 * pair (its two raw phase signals with a phase bias, none held by the pb-hold reaction) is followed:
 * the counters, the integer flags and the applied ionosphere-free correction b_IF - c0
 * (@ref appliedCorrectionM).  A pair whose counter stepped while its flags are not both up, or
 * rose this epoch, is decided by @ref decideUnsettledFloat; one with a held ambiguity
 * (@ref unsettledFloatPairHeld) is reset.  A kept pair has its counter steps consumed
 * (noteSsrDiscontinuity), so the reset path leaves it alone, its null direction re-floated and q added on its IF
 * functional (@ref unsettledFloatCovarianceEdit), and its continuity generations advanced, so no
 * hold memory bridges the unsettled time; a pair the decision resets is left to the reset path.
 * Both edges are counted (entering the kept state, settling with the kept float's age, a reset
 * inside unsettled time, a satellite lost while unsettled), and the first search outcomes after a
 * settle are counted for kUnsettledWindowEpochs epochs.
 */
void RealTimeEngine::keepUnsettledFloat_(RtEpochContext& ctx) {
    const std::string& mode_text = config_.getNetworkConfig().closed_loop.unsettled_float;
    if (mode_text == "off") return;   // arming gate
    const auto mode = parseUnsettledFloatMode(mode_text).value_or(UnsettledFloatMode::Off);
    if (mode == UnsettledFloatMode::Off) return;
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const auto& ssr = ssrStore();

    // Re-coupling edge: the integer search of the previous epoch, inside the window after a settle.
    if (usf_window_left_ > 0) {
        if (last_ar_ran_) {
            ++usf_counters_.searched_in_window;
            usf_counters_.held_in_window     += last_ar_result_.n_held_pairs;
            usf_counters_.released_in_window += last_ar_result_.held_left;
        }
        --usf_window_left_;
    }
    if (const char* why = unsettledFloatInertReason(config_.enableBetweenSatelliteSd(),
                                                    config_.networkRequireSignalIntegerForAr(),
                                                    config_.ssrPhaseBiasStepTranslate(),
                                                    config_.ssrPhaseBiasDiscCarry())) {
        if (!usf_inert_logged_)
            log->warn("{}network.closed_loop.unsettled_float is armed but inert: {}.", epoch_prefix, why);
        usf_inert_logged_ = true;
        return;
    }

    // One sample per observed satellite with exactly two raw phase signals carrying an unheld bias.
    const PppUtils& utils = ppp_model_->pppUtils();
    // The user's reference satellites: the state's live pivot set (PivotManager writes it at every
    // handover) and the measurement model's map, whichever names the satellite.
    const auto& pivots = meas_model_->getBssdPivotSatellites();
    const std::set<std::string>& live_pivots = state_manager_->getFrozenPivotSatellites();
    const double code_zenith_m = config_.getDefaultMeasurementNoise().code_std_m;
    const double code_power    = config_.getCodeElevationPower();
    struct Pair {
        std::string code1, code2;            // code1 the higher frequency
        double a1{0.0}, a2{0.0};
        std::vector<std::pair<std::string, int>> counters;   // (signal, counter) of this epoch
    };
    std::map<std::string, Pair> pairs;
    // The covariance, loaded at the epoch's first pair of this seam: the held test reads it and a
    // kept pair's edit writes it.
    Eigen::MatrixXd P;
    bool p_loaded = false, p_dirty = false;
    const double hold_variance = config_.getArHoldVariance();
    // The states of the same signal's ambiguities at the constellation's other satellites.
    auto partnersOf = [&](const std::string& sat, const std::string& code) {
        std::vector<int> out;
        for (const auto& [key, idx] : state_manager_->getAmbiguities()) {
            const auto parts = StateKeys::parseAmbiguityKey(key);
            if (!parts || parts->signal != code || parts->satellite == sat) continue;
            if (systemOfSat(parts->satellite) != systemOfSat(sat)) continue;
            out.push_back(static_cast<int>(idx));
        }
        return out;
    };
    std::vector<UnsettledFloatSample> samples;
    std::set<std::string> seen;
    struct Update { std::string sat; double t_s; double value_m; };
    std::vector<Update> updates;
    for (const auto& obs : modeled_obs) {
        const auto oc = ssr.getOrbitClock(obs.satellite, obs.time);
        if (!oc) continue;
        struct Sig { std::string code; double f_hz; double bias_m; int ctr; bool flag; };
        std::vector<Sig> sigs;
        bool held = false;
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
            const auto pb = ssr.getPhaseBias(obs.satellite, code);
            if (!pb) continue;
            if (pb->hold_generation != 0) { held = true; continue; }
            const double lambda = utils.getWavelength(obs.system, code, obs.satellite);
            if (!(lambda > 0.0)) continue;
            sigs.push_back({ code, Constants::SPEED_OF_LIGHT / lambda, pb->bias_m, pb->discontinuity_counter,
                             pb->signal_integer });
        }
        if (held || sigs.size() != 2) continue;
        if (sigs[0].f_hz < sigs[1].f_hz) std::swap(sigs[0], sigs[1]);
        seen.insert(obs.satellite);
        Pair p;
        p.code1 = sigs[0].code;
        p.code2 = sigs[1].code;
        std::tie(p.a1, p.a2) = ionoFreeCoefficients(sigs[0].f_hz, sigs[1].f_hz);

        UnsettledFloatSample s;
        s.sat           = obs.satellite;
        s.constellation = obs.satellite.empty() ? 'G' : obs.satellite[0];
        for (const auto& g : sigs) {
            const std::string key = obs.satellite + "|" + g.code;
            const auto last = usf_last_ctr_.find(key);
            if (last != usf_last_ctr_.end() && last->second != g.ctr) s.stepped = true;
            usf_last_ctr_[key] = g.ctr;
            p.counters.emplace_back(g.code, g.ctr);
        }
        s.flagged_now = sigs[0].flag && sigs[1].flag;
        const auto lf = usf_last_flag_.find(obs.satellite);
        s.flagged_before = lf != usf_last_flag_.end() && lf->second;
        usf_last_flag_[obs.satellite] = s.flagged_now;

        // The applied ionosphere-free correction (b_IF - c0), and its drift-corrected step.
        const double value = p.a1 * appliedCorrectionM(oc->c0, sigs[0].bias_m)
                           + p.a2 * appliedCorrectionM(oc->c0, sigs[1].bias_m);
        const double t_s = oc->epoch_time.week * 604800.0 + oc->epoch_time.tow;
        // The history is read in the broadcast record of this epoch's correction (a no-op without a
        // stamp); the clock enters the pair at (a1 + a2) times its sign in the row.
        if (const auto hk = usf_hist_.find(obs.satellite); hk != usf_hist_.end())
            rebaseStepHistory_(obs.satellite, hk->second, usf_hist_n_[obs.satellite], usf_hist_rec_[obs.satellite],
                               ownClockStamp(oc->iode, oc->clock_iode), (p.a1 + p.a2) * kSatClockPartial);
        else
            usf_hist_rec_[obs.satellite] = ownClockStamp(oc->iode, oc->clock_iode);
        const auto h = usf_hist_.find(obs.satellite);
        const auto n = usf_hist_n_.find(obs.satellite);
        if (h != usf_hist_.end() && n != usf_hist_n_.end() && n->second >= 2) {
            const double dt1 = t_s - h->second[0].first;
            const double dt2 = h->second[0].first - h->second[1].first;
            if (dt1 > 0.0 && std::abs(dt1 - dt2) < 1e-3) {
                s.has_step = true;
                s.step_m = (value - h->second[0].second) - (h->second[0].second - h->second[1].second);
            }
        }
        updates.push_back({ obs.satellite, t_s, value });

        const double sin_el = std::sin(obs.elevation * Constants::PI / 180.0);
        const double code_sigma = sin_el > 1e-6 ? code_zenith_m * std::pow(sin_el, -code_power) : code_zenith_m;
        s.reset_scale_m = unsettledFloatResetScale(p.a1, p.a2, code_sigma);
        s.is_reference = live_pivots.count(obs.satellite) > 0;
        for (const auto& kv : pivots)
            if (kv.second == obs.satellite) s.is_reference = true;
        if (unsettledFloatDecides(s)) {
            const int i1 = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(obs.satellite, p.code1));
            const int i2 = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(obs.satellite, p.code2));
            if (i1 >= 0 && i2 >= 0) {
                if (!p_loaded) { P = state_manager_->getCovariance(); p_loaded = true; }
                s.is_held = unsettledFloatPairHeld(P, i1, partnersOf(obs.satellite, p.code1), i2,
                                                   partnersOf(obs.satellite, p.code2), hold_variance);
            }
        }
        samples.push_back(s);
        pairs[obs.satellite] = p;
    }
    // The histories advance once per product epoch (a repeated product epoch is not a step).
    for (const auto& u : updates) {
        auto& h = usf_hist_[u.sat];
        int& n = usf_hist_n_[u.sat];
        if (n > 0 && h[0].first == u.t_s) continue;
        h[1] = h[0];
        h[0] = { u.t_s, u.value_m };
        n = std::min(n + 1, 2);
    }
    // A kept satellite that left view before settling.
    for (auto it = usf_age_.begin(); it != usf_age_.end();) {
        if (!seen.count(it->first)) {
            ++usf_counters_.lost_unsettled;
            log->info("{}Unsettled float: {} left view before settling (kept float age {} epochs)", epoch_prefix,
                      it->first, it->second);
            it = usf_age_.erase(it);
        } else {
            ++it;
        }
    }

    const auto verdicts = decideUnsettledFloat(samples, mode);
    if (verdicts.empty()) return;
    const double sigma_r = config_.getAmbiguityStd();
    for (const auto& v : verdicts) {
        const Pair& p = pairs.at(v.sat);
        const char cons = v.sat.empty() ? 'G' : v.sat[0];
        if (!v.referenced) {
            ++usf_counters_.no_reference;
            if (unsettledFloatLacksReference(samples, cons) && !usf_no_reference_logged_) {
                log->info("{}Unsettled float: fewer than {} settled satellites of {} to reference the step; "
                          "the step is used unreferenced (counted as no_reference)",
                          epoch_prefix, kUnsettledMinRefSats, cons);
                usf_no_reference_logged_ = true;
            }
        }
        const bool keep = v.action == UnsettledFloatAction::Keep || v.action == UnsettledFloatAction::Settle;
        if (!keep) {
            switch (v.action) {
                case UnsettledFloatAction::ResetOverBound: ++usf_counters_.reset_over_bound; break;
                case UnsettledFloatAction::ResetNoHistory: ++usf_counters_.reset_no_history; break;
                case UnsettledFloatAction::ResetReference: ++usf_counters_.reset_reference;  break;
                case UnsettledFloatAction::ResetHeld:      ++usf_counters_.reset_held;       break;
                default: break;
            }
            for (const auto& [code, ctr] : p.counters)
                noteConsumerSatEvent_(v.sat + "|" + code, "unsettled_reset");
            if (v.action == UnsettledFloatAction::ResetOverBound)
                log->info("{}Unsettled float: {} reset (step {:.1f} mm over the bound {:.1f} mm, {}): left to the "
                          "phase-bias reset", epoch_prefix, v.sat, v.step_m * 1e3, v.bound_m * 1e3,
                          v.referenced ? "referenced" : "unreferenced");
            else if (v.action == UnsettledFloatAction::ResetHeld)
                log->info("{}Unsettled float: {} reset (an ambiguity of the pair is held): left to the phase-bias "
                          "reset", epoch_prefix, v.sat);
            usf_age_.erase(v.sat);   // the reset path re-floats it; a later keep enters anew
            continue;
        }
        const int i1 = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(v.sat, p.code1));
        const int i2 = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(v.sat, p.code2));
        if (i1 < 0 || i2 < 0) continue;   // no float to keep: the reset path (a first sighting) handles it
        if (!p_loaded) { P = state_manager_->getCovariance(); p_loaded = true; }
        const bool refloat = v.action == UnsettledFloatAction::Keep;
        if (!unsettledFloatCovarianceEdit(P, i1, i2, p.a1, p.a2, sigma_r, v.q_m2, refloat)) continue;
        p_dirty = true;
        for (const auto& [code, ctr] : p.counters) {
            state_manager_->noteSsrDiscontinuity(v.sat + "|" + code, ctr);   // consumed: no reset
            if (refloat) state_manager_->noteAmbiguityDiscontinuity(StateKeys::makeAmbiguityKey(v.sat, code));
            noteConsumerSatEvent_(v.sat + "|" + code, refloat ? "unsettled_keep" : "unsettled_settle");
        }
        usf_counters_.q_sum_m2 += v.q_m2;
        usf_counters_.max_abs_step_kept_m = std::max(usf_counters_.max_abs_step_kept_m, std::abs(v.step_m));
        if (refloat) {
            ++usf_counters_.epochs_kept;
            auto it = usf_age_.find(v.sat);
            if (it == usf_age_.end()) {
                ++usf_counters_.entered;
                usf_age_[v.sat] = 1;
                log->info("{}Unsettled float: {} enters (pair {}/{}, step {:.1f} mm, bound {:.1f} mm, {})",
                          epoch_prefix, v.sat, p.code1, p.code2, v.step_m * 1e3, v.bound_m * 1e3,
                          unsettledFloatModeName(mode));
            } else {
                ++it->second;
            }
        } else {
            const auto it = usf_age_.find(v.sat);
            const long long age = it == usf_age_.end() ? 0 : it->second;
            ++usf_counters_.settled;
            usf_counters_.age_at_settle_sum += age;
            usf_counters_.age_at_settle_max = std::max(usf_counters_.age_at_settle_max, age);
            log->info("{}Unsettled float: {} settles, kept float age {} epochs", epoch_prefix, v.sat, age);
            if (it != usf_age_.end()) usf_age_.erase(it);
            usf_window_left_ = kUnsettledWindowEpochs;
        }
    }
    if (p_dirty) state_manager_->setCovariance(P);
}

void RealTimeEngine::logUnsettledFloatSummary(const char* tag) const {
    if (config_.getNetworkConfig().closed_loop.unsettled_float == "off") return;   // key off: never printed
    const auto& c = usf_counters_;
    log_manager_.getLogger("rt_engine")->info(
        "Unsettled float ({}, {}): entered {}; kept {} epochs; settled {} (age at settle mean {:.1f}, max {} "
        "epochs); resets over bound {} / no history {} / reference {} / held {}; no reference {}; "
        "lost while unsettled {}; "
        "max step kept {:.1f} mm; q summed {:.3e} m2; in the window: searched {}, held {}, released {}",
        tag, config_.getNetworkConfig().closed_loop.unsettled_float, c.entered, c.epochs_kept, c.settled,
        c.settled > 0 ? static_cast<double>(c.age_at_settle_sum) / static_cast<double>(c.settled) : 0.0,
        c.age_at_settle_max, c.reset_over_bound, c.reset_no_history, c.reset_reference, c.reset_held,
        c.no_reference, c.lost_unsettled, c.max_abs_step_kept_m * 1e3, c.q_sum_m2, c.searched_in_window, c.held_in_window,
        c.released_in_window);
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
                        ++roster_consumer_.flip_suppressed;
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
 */
void RealTimeEngine::carryOnPhaseBiasDisc_(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const auto& ssr = ssrStore();
    const double reset_std = config_.getAmbiguityStd();
    const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
    const double bias_max_age  = config_.getSsrBiasMaxAge()
                               * config_.getSsrBiasStaleHoldFactor();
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
            if (flip) {
                // The flip census and its ARC row, as on the reset path.  Its
                // suppression verdict is not applied: the carry shifts the ambiguity
                // by the step it applies and keeps its convergence, so a flip of a
                // family the network does not declare costs no re-float to avoid.
                (void)noteFreshnessFlip_(key, obs.satellite, code, systemName(obs.system),
                                         "phase", !applied_now, applied_now,
                                         static_cast<bool>(ssr.getPhaseBias(obs.satellite, code)),
                                         obs.time);
                countPbHoldPresenceEdge_(key, applied_now, false);
            }

            const auto d = pb_disc_carry_.react(*state_manager_, key, amb_key, bump, flip,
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
            pb_disc_carry_.record(key, applied_now_m);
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
 */
void RealTimeEngine::translatePhaseBiasStep_(RtEpochContext& ctx) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;

    const auto& ssr = ssrStore();
    const double reset_std = config_.getAmbiguityStd();
    const double eps_m     = config_.getSsrPhaseBiasStepTranslateEpsM();
    const bool   bias_age_gate = config_.enableSsrBiasMaxAge();
    const double bias_max_age  = config_.getSsrBiasMaxAge()
                               * config_.getSsrBiasStaleHoldFactor();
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
            // Under a hold the applied value is constant within a generation, and the
            // hold seam already re-floated a generation change, so for a claimed key
            // only the presence edge is translated; any other epoch is recorded only
            //.
            if (claimed && !flip) {
                pb_step_translate_.record(key, applied_now, applied_now_m);
                if (bias_age_gate) ssr_phase_bias_applied_[key] = applied_now;
                continue;
            }
            if (flip) {
                // The flip census and its ARC row, as on the reset path.  Its
                // suppression verdict is not applied: the translation answers the
                // flip through its own ledger (a translation or a declared reset),
                // and that answer is unchanged by the census.
                (void)noteFreshnessFlip_(key, obs.satellite, code, systemName(obs.system),
                                         "phase", !applied_now, applied_now,
                                         static_cast<bool>(ssr.getPhaseBias(obs.satellite, code)),
                                         obs.time);
                countPbHoldPresenceEdge_(key, applied_now, false);
            }

            const auto d = pb_step_translate_.react(*state_manager_, key, amb_key,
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
            pb_step_translate_.record(key, applied_now, applied_now_m);
            if (bias_age_gate) ssr_phase_bias_applied_[key] = applied_now;
        }
    }
}

void RealTimeEngine::logPbStepTranslateSummary_(const char* tag) {
    if (!config_.ssrPhaseBiasStepTranslate()) return;   // knob off: never printed (byte-identical)
    const auto& c = pb_step_translate_.counters();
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
        c.closureHolds() ? "HOLDS" : "BROKEN", pb_step_translate_.size());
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
            const auto d = pb_hold_.react(key, pb->hold_generation, disc_changed);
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
    const auto& c = pb_hold_.counters();
    if (c.cells == 0) return;
    log_manager_.getLogger("rt_engine")->info(
        "SSR phase-bias HOLD ({}): cells {} over {} held key(s) -> first_sight {} / held {} / "
        "refloats {} (generation changes re-floated through the reset path); "
        "disc-counter changes IGNORED {} (no value step under a hold); closure {}",
        tag, c.cells, c.keys, c.first_sight, c.held, c.refloats, c.disc_ignored,
        c.closureHolds() ? "HOLDS" : "BROKEN");
}

void RealTimeEngine::countPbHoldPresenceEdge_(const std::string& key, bool applied_now,
                                              bool suppressed) {
    if (!config_.ssrPbHoldPresenceFlip() || !pb_hold_.recorded(key)) return;
    if (applied_now) ++pb_hold_presence_.appear; else ++pb_hold_presence_.vanish;
    if (suppressed) ++pb_hold_presence_.suppressed;
}

void RealTimeEngine::logPbHoldPresenceSummary(const char* tag) const {
    // Printed only when armed and a held entry was seen, so every other consumer
    // keeps a byte-identical log.  Armed with held keys and 0 edges means no held
    // bias appeared on, or left, a row in use: an inert knob on this wire.
    if (!config_.ssrPbHoldPresenceFlip() || pb_hold_.counters().cells == 0) return;
    const auto& c = pb_hold_presence_;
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
    const auto& c = pb_disc_carry_.counters();
    log_manager_.getLogger("rt_engine")->info(
        "SSR phase-bias declared-step carry ({}): events {} (disc bumps {} + freshness flips {}) "
        "-> pb_disc_carried {} / pb_flip_carried {}; pb_disc_reset_first_sight {} / "
        "pb_disc_reset_basis {} / pb_disc_reset_bssd {} / pb_disc_reset_unknown_key {}; "
        "closure carried + resets == events: {}; {} keys recorded",
        tag, c.events, c.disc_bumps, c.flips, c.disc_carried, c.flip_carried,
        c.reset_first_sight, c.reset_basis, c.reset_bssd, c.reset_unknown_key,
        c.closureHolds() ? "HOLDS" : "BROKEN", pb_disc_carry_.size());
}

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
                            ++roster_consumer_.flip_suppressed;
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
            tag, level_step_events_, level_step_inflated_, level_step_refused_,
            level_step_inflated_ > 0
                ? level_step_sigma_sum_ / static_cast<double>(level_step_inflated_) : 0.0,
            level_step_sigma_max_, config_.ssrLevelStepInflateK());
}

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
        auto it = level_steps_seen_.find(sat);
        if (it == level_steps_seen_.end()) {   // the first reading only records
            level_steps_seen_.emplace(sat, now);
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
        ++level_step_events_;
        const int iono_idx = state_manager_->getIonosphereIndex(sat);
        if (iono_idx < 0 || !(state_manager_->getStateVariance(iono_idx) > 0.0)) {
            ++level_step_refused_;   // no ionosphere state, or a frozen (pivot) row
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
            ++level_step_refused_;
            continue;
        }
        const double s = config_.ssrLevelStepInflateK() * sigma;
        inflations.emplace_back(std::move(v), s * s);
        ++level_step_inflated_;
        level_step_sigma_sum_ += sigma;
        level_step_sigma_max_  = std::max(level_step_sigma_max_, sigma);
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

void RealTimeEngine::reactToEphemerisJumps_(RtEpochContext& ctx) {
    if (!config_.ephemerisJumpReseed() || !state_manager_) return;
    const auto& store = LiveEphemerisStore::getInstance();
    if (store.isEmpty()) return;
    auto log = log_manager_.getLogger("rt_engine");
    eph_jump_.setThreshold(config_.ephemerisJumpThresholdM());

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
        const auto ev = eph_jump_.observe(obs.satellite, *rec, ctx.current_time,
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
        if (is_pivot) ++eph_jump_pivot_;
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
                  source(ev.new_from_igs), ev.new_iode, ev.range_jump_m, eph_jump_.threshold(),
                  is_pivot ? fmt::format("the {} pivot's partners ", cons) : std::string(),
                  names.empty() ? std::string("nothing (no state)") : names, n_amb);
    }
}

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
    ++eph_jump_reseeded_sats_;
    eph_jump_amb_resets_ += n;
    return n;
}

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
    const auto& c = eph_jump_.counters();
    log_manager_.getLogger("rt_engine")->info(
        "[RT] broadcast-baseline jumps ({}): {} record change(s), {} source switch(es); "
        "{} below {:.1f} m, {} undecided, {} jump(s) ({} of a pivot); {} satellite re-seed(s), "
        "{} ambiguity reset(s); largest |range change| {:.3f} m{}{}; closure {}.",
        tag, c.record_changes, c.source_switches, c.below_threshold, eph_jump_.threshold(),
        c.undecided, c.jumps, eph_jump_pivot_, eph_jump_reseeded_sats_, eph_jump_amb_resets_,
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
