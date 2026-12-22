/**
 * @file RealTimeEngineKeepHolds.cpp
 * @brief The user's three tests that keep a satellite's phase through a counter step the products do not show.
 *
 * Each runs ahead of the phase-bias reactions (RealTimeEnginePhaseBiasStep.cpp).  The first resets what it refuses; the
 * other two consume the counter steps of what they keep, so the phase-bias reactions reset only what they refused:
 *  - reactToDatumChange_: a datum change of the network (network.closed_loop.datum_change_keep_holds);
 *  - keepUnsteppedMarks_: a mark on one satellite without a product step (network.closed_loop.mark_keep_unstepped);
 *  - keepUnsettledFloat_: a satellite's unsettled time (network.closed_loop.unsettled_float).
 * The decisions are pure functions (realtime/DatumHold.hpp, MarkKeep.hpp, UnsettledFloat.hpp); this file gathers their
 * inputs, applies them and counts.  The order of the reactions is the driver's (RealTimeEngineSsrBreaks.cpp says why).
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "common/PppUtils.hpp"
#include "common/SignalBand.hpp"
#include "config/NetworkConfigTypes.hpp"   // network.closed_loop.unsettled_float and keep_test_form
#include "filter/StateKeySchema.hpp"
#include "math/TimeUtils.hpp"
#include "products/LiveEphemerisStore.hpp" // the user's broadcast records
#include "products/SsrCorrectionStore.hpp"
#include "realtime/AppliedCorrection.hpp"  // what a phase row applies of clock and bias
#include "realtime/DatumHold.hpp"
#include "realtime/MarkKeep.hpp"
#include "realtime/UnsettledFloat.hpp"
#include "realtime/UserReadClock.hpp"      // the step tests' histories across a broadcast record change

#include <Eigen/Dense>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {

/**
 * @brief A datum change of the network -> keep or reset each satellite, re-validate, count
 *        (card DHH, @c network.closed_loop.datum_change_keep_holds).
 *
 * Under @c network.datum_change_mark_scope "clock" a datum change steps only the clock
 * counters of its constellation; a satellite whose phase counter stepped too is handled by
 * the phase-bias reactions (RealTimeEnginePhaseBiasStep.cpp) as before.  For the others the drift-corrected step of the
 * satellite's correction per phase signal (@ref keepTestCorrectionM: clock c0 plus phase bias
 * as built, what the row applies under @c network.closed_loop.keep_test_form "applied" and
 * "applied_iono_free") is
 * compared with the median of the stepped satellites (@ref decideDatumHold).  Over unequal
 * intervals (after a skip, or a product epoch that did not come) the drift of the interval before is
 * scaled to this one and the step's bound grows with its extrapolation (DatumHold.hpp).  A kept satellite
 * keeps its states, the receiver clock takes the common step (reinflateOnClockDisc), a refused one has
 * its ambiguities reset as on a phase discontinuity.  The re-coupling edge is the hold
 * release rule, whose releases are counted for kDatumHoldWindowEpochs epochs.
 *
 * Runs after reactToGenerationChange and before the per-signal handlers.  A satellite whose clock counter stepped while
 * none of its phase counters did is a satellite of a datum change.  The arming gate is the first statement: off, it
 * returns at once.  Only a between-satellite differenced user acts; an undifferenced one logs once that it is inert.
 */
void RealTimeEngine::reactToDatumChange_(RtEpochContext& ctx) {
    if (!config_.ssrDatumChangeKeepHolds()) return;   // arming gate
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const auto& ssr = ssrStore();

    // Re-coupling edge: the integer search of the previous epoch, inside the window.
    if (datum_hold_.window_left > 0) {
        if (last_ar_ran_) datum_hold_.counters.released_in_window += last_ar_result_.held_left;
        if (--datum_hold_.window_left == 0 && last_ar_ran_)
            datum_hold_.counters.held_at_window_end += last_ar_result_.n_held_pairs;
    }
    if (!config_.enableBetweenSatelliteSd()) {
        if (!datum_hold_.inert_logged)
            log->warn("{}network.closed_loop.datum_change_keep_holds is armed on an undifferenced "
                      "user: inert (the check rests on between-satellite differences).", epoch_prefix);
        datum_hold_.inert_logged = true;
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
        const auto last_clk = datum_hold_.last_clk_ctr.find(obs.satellite);
        const bool clk_stepped = last_clk != datum_hold_.last_clk_ctr.end() && last_clk->second != *clk_ctr;
        datum_hold_.last_clk_ctr[obs.satellite] = *clk_ctr;
        bool pb_stepped = false;
        std::vector<std::pair<std::string, double>> corr;   // signal -> its correction (keepTestCorrectionM)
        for (const auto& kv : obs.modeled) {
            const std::string& code = kv.first;
            if (obsTypeOf(code) != ObsType::Phase || isIonoFreePairLabel(code)) continue;
            const auto pb = ssr.getPhaseBias(obs.satellite, code);
            if (!pb) continue;
            const std::string key = obs.satellite + "|" + code;
            const auto last_pb = datum_hold_.last_pb_ctr.find(key);
            if (last_pb != datum_hold_.last_pb_ctr.end() && last_pb->second != pb->discontinuity_counter)
                pb_stepped = true;
            datum_hold_.last_pb_ctr[key] = pb->discontinuity_counter;
            corr.emplace_back(code, keepTestCorrectionM(oc->c0, pb->bias_m, form));
        }
        // The history is read in the broadcast record of this epoch's correction (a no-op without a stamp).
        const int record = ownClockStamp(oc->iode, oc->clock_iode);
        for (const auto& [code, value] : corr) {
            const std::string key = obs.satellite + "|" + code;
            if (const auto hk = datum_hold_.hist.find(key); hk != datum_hold_.hist.end())
                rebaseStepHistory_(obs.satellite, hk->second, datum_hold_.hist_n[key], datum_hold_.hist_rec[key],
                                   record, keepTestClockCoefficient(form));
            else
                datum_hold_.hist_rec[key] = record;
            if (clk_stepped && !pb_stepped) {
                DatumHoldSample s;
                s.sat           = obs.satellite;
                s.constellation = obs.satellite.empty() ? 'G' : obs.satellite[0];
                s.signal        = code;
                const auto h = datum_hold_.hist.find(key);
                const auto n = datum_hold_.hist_n.find(key);
                if (h != datum_hold_.hist.end() && n != datum_hold_.hist_n.end() && n->second >= 2) {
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
        auto& h = datum_hold_.hist[u.key];
        int& n = datum_hold_.hist_n[u.key];
        if (n > 0 && h[0].first == u.t_s) continue;
        h[1] = h[0];
        h[0] = { u.t_s, u.value_m };
        n = std::min(n + 1, 2);
    }
    if (samples.empty()) return;

    // Decoupling edge: keep or refuse each satellite.
    const auto verdicts = decideDatumHold(samples);
    ++datum_hold_.counters.changes_met;
    if (last_ar_ran_) datum_hold_.counters.holds_at_change += last_ar_result_.n_held_pairs;
    datum_hold_.window_left = kDatumHoldWindowEpochs;
    const double reset_std = config_.getAmbiguityStd();
    std::size_t kept = 0;
    for (const auto& v : verdicts) {
        if (v.keep) {
            ++kept;
            ++datum_hold_.counters.sats_kept;
            datum_hold_.counters.max_residual_m = std::max(datum_hold_.counters.max_residual_m, v.residual_m);
            continue;
        }
        ++datum_hold_.counters.sats_refused;
        switch (v.why) {
            case DatumHoldRefusal::NoHistory:     ++datum_hold_.counters.refused_no_history; break;
            case DatumHoldRefusal::OverBound:     ++datum_hold_.counters.refused_over_bound; break;
            case DatumHoldRefusal::FewSatellites: ++datum_hold_.counters.refused_few;        break;
            case DatumHoldRefusal::DriftOverLine: ++datum_hold_.counters.refused_drift_over_line; break;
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

/// One INFO line with the keep-holds counters; silent unless armed.
/// @param tag Label of the line ("end of run", "end of replay", "closed loop").
void RealTimeEngine::logDatumHoldSummary(const char* tag) const {
    if (!config_.ssrDatumChangeKeepHolds()) return;   // key off: never printed (byte-identical)
    const auto& c = datum_hold_.counters;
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
 *
 * Runs after reactToDatumChange_ and before resetOnPhaseBiasDisc.  A satellite whose phase counter stepped while fewer
 * than half of the epoch's satellites did is checked by @ref decideMarkKeep: settled integer flags, and the step.  The
 * arming gate is the first statement: off, it returns at once.  An undifferenced user, or one with the phase-bias carry
 * or step translation armed, logs once that it is inert.
 */
void RealTimeEngine::keepUnsteppedMarks_(RtEpochContext& ctx) {
    if (!config_.ssrMarkKeepUnstepped()) return;   // arming gate
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const auto& ssr = ssrStore();

    // Re-coupling edge: the integer search of the previous epoch, inside the window.
    if (mark_keep_.window_left > 0) {
        if (last_ar_ran_) mark_keep_.counters.released_in_window += last_ar_result_.held_left;
        --mark_keep_.window_left;
    }
    if (!config_.enableBetweenSatelliteSd() || config_.ssrPhaseBiasStepTranslate()
        || config_.ssrPhaseBiasDiscCarry()) {
        if (!mark_keep_.inert_logged)
            log->warn("{}network.closed_loop.mark_keep_unstepped is armed on a user that is "
                      "undifferenced or carries / translates phase-bias steps itself: inert.",
                      epoch_prefix);
        mark_keep_.inert_logged = true;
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
            const auto last_ctr = mark_keep_.last_pb_ctr.find(key);
            s.marked = last_ctr != mark_keep_.last_pb_ctr.end() && last_ctr->second != pb->discontinuity_counter;
            mark_keep_.last_pb_ctr[key] = pb->discontinuity_counter;
            const auto last_flag = mark_keep_.last_flag.find(key);
            s.settled = pb->signal_integer && last_flag != mark_keep_.last_flag.end() && last_flag->second;
            mark_keep_.last_flag[key] = pb->signal_integer;
            if (const auto var = obs.variances.find(code); var != obs.variances.end() && var->second > 0.0)
                s.phase_sigma_m = std::sqrt(var->second);   // the row's sigma, read by the ionosphere-free form only
            const double value = keepTestCorrectionM(oc->c0, pb->bias_m, form);
            // The history is read in the broadcast record of this epoch's correction (a no-op without a stamp).
            if (const auto hk = mark_keep_.hist.find(key); hk != mark_keep_.hist.end())
                rebaseStepHistory_(obs.satellite, hk->second, mark_keep_.hist_n[key], mark_keep_.hist_rec[key],
                                   ownClockStamp(oc->iode, oc->clock_iode), keepTestClockCoefficient(form));
            else
                mark_keep_.hist_rec[key] = ownClockStamp(oc->iode, oc->clock_iode);
            const auto h = mark_keep_.hist.find(key);
            const auto n = mark_keep_.hist_n.find(key);
            if (h != mark_keep_.hist.end() && n != mark_keep_.hist_n.end() && n->second >= 2) {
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
        auto& h = mark_keep_.hist[u.key];
        int& n = mark_keep_.hist_n[u.key];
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
    ++mark_keep_.counters.epochs_marked;
    bool any_kept = false;
    for (const auto& v : verdicts) {
        if (!v.keep) {
            ++mark_keep_.counters.sats_refused;
            switch (v.why) {
                case MarkKeepRefusal::DatumWide:     ++mark_keep_.counters.refused_datum_wide; break;
                case MarkKeepRefusal::Unsettled:     ++mark_keep_.counters.refused_unsettled;  break;
                case MarkKeepRefusal::NoHistory:     ++mark_keep_.counters.refused_no_history; break;
                case MarkKeepRefusal::NoScale:       ++mark_keep_.counters.refused_no_scale;   break;
                case MarkKeepRefusal::NoPower:       ++mark_keep_.counters.refused_no_power;   break;
                case MarkKeepRefusal::OverBound:     ++mark_keep_.counters.refused_over_bound; break;
                case MarkKeepRefusal::WideLane:      ++mark_keep_.counters.refused_wide_lane;  break;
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
        ++mark_keep_.counters.sats_kept;
        if (v.under_floor) ++mark_keep_.counters.kept_under_floor;
        mark_keep_.counters.max_residual_cyc = std::max(mark_keep_.counters.max_residual_cyc, v.residual_cyc);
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
        if (last_ar_ran_) mark_keep_.counters.holds_at_keep += last_ar_result_.n_held_pairs;
        mark_keep_.window_left = kMarkKeepWindowEpochs;
    }
}

/// One INFO line with the keep-reaction counters; silent unless armed.
/// @param tag Label of the line ("end of run", "end of replay", "closed loop").
void RealTimeEngine::logMarkKeepSummary(const char* tag) const {
    if (!config_.ssrMarkKeepUnstepped()) return;   // key off: never printed (byte-identical)
    const auto& c = mark_keep_.counters;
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

/// The epoch's values that the steps of keepUnsettledFloat_ share.
struct RealTimeEngine::UnsettledEpoch {
    UnsettledFloatMode mode{ UnsettledFloatMode::Off };
    /// A satellite's two phase signals.
    struct Pair {
        std::string code1, code2;            // code1 the higher frequency
        double a1{0.0}, a2{0.0};
        std::vector<std::pair<std::string, int>> counters;   // (signal, counter) of this epoch
    };
    std::map<std::string, Pair> pairs;           ///< Satellite -> its pair.
    std::vector<UnsettledFloatSample> samples;   ///< One per pair.
    std::set<std::string> seen;                  ///< The satellites with a pair.
    struct Update { std::string sat; double t_s; double value_m; };
    std::vector<Update> updates;                 ///< The applied corrections that enter the histories.
    // The covariance, loaded at the epoch's first pair of this seam: the held test reads it and a
    // kept pair's edit writes it.
    Eigen::MatrixXd P;
    bool p_loaded{ false }, p_dirty{ false };
};

void RealTimeEngine::loadUnsettledCovariance_(UnsettledEpoch& e) const {
    if (!e.p_loaded) { e.P = state_manager_->getCovariance(); e.p_loaded = true; }
}

// One sample per observed satellite with exactly two raw phase signals carrying an unheld bias.
void RealTimeEngine::sampleUnsettledPairs_(const RtEpochContext& ctx, UnsettledEpoch& e) {
    const std::vector<PppObservation>& modeled_obs = ctx.modeled_obs;
    const auto& ssr = ssrStore();
    const PppUtils& utils = ppp_model_->pppUtils();
    // The user's reference satellites: the state's live pivot set (PivotManager writes it at every
    // handover) and the measurement model's map, whichever names the satellite.
    const auto& pivots = meas_model_->getBssdPivotSatellites();
    const std::set<std::string>& live_pivots = state_manager_->getFrozenPivotSatellites();
    const double code_zenith_m = config_.getDefaultMeasurementNoise().code_std_m;
    const double code_power    = config_.getCodeElevationPower();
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
        e.seen.insert(obs.satellite);
        UnsettledEpoch::Pair p;
        p.code1 = sigs[0].code;
        p.code2 = sigs[1].code;
        std::tie(p.a1, p.a2) = ionoFreeCoefficients(sigs[0].f_hz, sigs[1].f_hz);

        UnsettledFloatSample s;
        s.sat           = obs.satellite;
        s.constellation = obs.satellite.empty() ? 'G' : obs.satellite[0];
        for (const auto& g : sigs) {
            const std::string key = obs.satellite + "|" + g.code;
            const auto last = unsettled_float_.last_ctr.find(key);
            if (last != unsettled_float_.last_ctr.end() && last->second != g.ctr) s.stepped = true;
            unsettled_float_.last_ctr[key] = g.ctr;
            p.counters.emplace_back(g.code, g.ctr);
        }
        s.flagged_now = sigs[0].flag && sigs[1].flag;
        const auto lf = unsettled_float_.last_flag.find(obs.satellite);
        s.flagged_before = lf != unsettled_float_.last_flag.end() && lf->second;
        unsettled_float_.last_flag[obs.satellite] = s.flagged_now;

        // The applied ionosphere-free correction (b_IF - c0), and its drift-corrected step.
        const double value = p.a1 * appliedCorrectionM(oc->c0, sigs[0].bias_m)
                           + p.a2 * appliedCorrectionM(oc->c0, sigs[1].bias_m);
        const double t_s = oc->epoch_time.week * 604800.0 + oc->epoch_time.tow;
        // The history is read in the broadcast record of this epoch's correction (a no-op without a
        // stamp); the clock enters the pair at (a1 + a2) times its sign in the row.
        if (const auto hk = unsettled_float_.hist.find(obs.satellite); hk != unsettled_float_.hist.end())
            rebaseStepHistory_(obs.satellite, hk->second, unsettled_float_.hist_n[obs.satellite],
                               unsettled_float_.hist_rec[obs.satellite],
                               ownClockStamp(oc->iode, oc->clock_iode), (p.a1 + p.a2) * kSatClockPartial);
        else
            unsettled_float_.hist_rec[obs.satellite] = ownClockStamp(oc->iode, oc->clock_iode);
        const auto h = unsettled_float_.hist.find(obs.satellite);
        const auto n = unsettled_float_.hist_n.find(obs.satellite);
        if (h != unsettled_float_.hist.end() && n != unsettled_float_.hist_n.end() && n->second >= 2) {
            const double dt1 = t_s - h->second[0].first;
            const double dt2 = h->second[0].first - h->second[1].first;
            if (dt1 > 0.0 && std::abs(dt1 - dt2) < 1e-3) {
                s.has_step = true;
                s.step_m = (value - h->second[0].second) - (h->second[0].second - h->second[1].second);
            }
        }
        e.updates.push_back({ obs.satellite, t_s, value });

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
                loadUnsettledCovariance_(e);
                s.is_held = unsettledFloatPairHeld(e.P, i1, partnersOf(obs.satellite, p.code1), i2,
                                                   partnersOf(obs.satellite, p.code2), hold_variance);
            }
        }
        e.samples.push_back(s);
        e.pairs[obs.satellite] = p;
    }
}

void RealTimeEngine::advanceUnsettledHistories_(const UnsettledEpoch& e, const std::string& epoch_prefix) {
    auto log = log_manager_.getLogger("rt_engine");
    // The histories advance once per product epoch (a repeated product epoch is not a step).
    for (const auto& u : e.updates) {
        auto& h = unsettled_float_.hist[u.sat];
        int& n = unsettled_float_.hist_n[u.sat];
        if (n > 0 && h[0].first == u.t_s) continue;
        h[1] = h[0];
        h[0] = { u.t_s, u.value_m };
        n = std::min(n + 1, 2);
    }
    // A kept satellite that left view before settling.
    for (auto it = unsettled_float_.age.begin(); it != unsettled_float_.age.end();) {
        if (!e.seen.count(it->first)) {
            ++unsettled_float_.counters.lost_unsettled;
            log->info("{}Unsettled float: {} left view before settling (kept float age {} epochs)", epoch_prefix,
                      it->first, it->second);
            it = unsettled_float_.age.erase(it);
        } else {
            ++it;
        }
    }
}

void RealTimeEngine::resetUnsettledPair_(const UnsettledFloatVerdict& v,
                                         const std::vector<std::pair<std::string, int>>& counters,
                                         const std::string& epoch_prefix) {
    auto log = log_manager_.getLogger("rt_engine");
    switch (v.action) {
        case UnsettledFloatAction::ResetOverBound: ++unsettled_float_.counters.reset_over_bound; break;
        case UnsettledFloatAction::ResetNoHistory: ++unsettled_float_.counters.reset_no_history; break;
        case UnsettledFloatAction::ResetReference: ++unsettled_float_.counters.reset_reference;  break;
        case UnsettledFloatAction::ResetHeld:      ++unsettled_float_.counters.reset_held;       break;
        default: break;
    }
    for (const auto& [code, ctr] : counters)
        noteConsumerSatEvent_(v.sat + "|" + code, "unsettled_reset");
    if (v.action == UnsettledFloatAction::ResetOverBound)
        log->info("{}Unsettled float: {} reset (step {:.1f} mm over the bound {:.1f} mm, {}): left to the "
                  "phase-bias reset", epoch_prefix, v.sat, v.step_m * 1e3, v.bound_m * 1e3,
                  v.referenced ? "referenced" : "unreferenced");
    else if (v.action == UnsettledFloatAction::ResetHeld)
        log->info("{}Unsettled float: {} reset (an ambiguity of the pair is held): left to the phase-bias "
                  "reset", epoch_prefix, v.sat);
    unsettled_float_.age.erase(v.sat);   // the reset path re-floats it; a later keep enters anew
}

void RealTimeEngine::keepUnsettledPair_(const UnsettledFloatVerdict& v, UnsettledEpoch& e,
                                        const std::string& epoch_prefix) {
    auto log = log_manager_.getLogger("rt_engine");
    const UnsettledEpoch::Pair& p = e.pairs.at(v.sat);
    const double sigma_r = config_.getAmbiguityStd();
    const int i1 = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(v.sat, p.code1));
    const int i2 = state_manager_->getAmbiguityIndex(StateKeys::makeAmbiguityKey(v.sat, p.code2));
    if (i1 < 0 || i2 < 0) return;   // no float to keep: the reset path (a first sighting) handles it
    loadUnsettledCovariance_(e);
    const bool refloat = v.action == UnsettledFloatAction::Keep;
    if (!unsettledFloatCovarianceEdit(e.P, i1, i2, p.a1, p.a2, sigma_r, v.q_m2, refloat)) return;
    e.p_dirty = true;
    for (const auto& [code, ctr] : p.counters) {
        state_manager_->noteSsrDiscontinuity(v.sat + "|" + code, ctr);   // consumed: no reset
        if (refloat) state_manager_->noteAmbiguityDiscontinuity(StateKeys::makeAmbiguityKey(v.sat, code));
        noteConsumerSatEvent_(v.sat + "|" + code, refloat ? "unsettled_keep" : "unsettled_settle");
    }
    unsettled_float_.counters.q_sum_m2 += v.q_m2;
    unsettled_float_.counters.max_abs_step_kept_m =
        std::max(unsettled_float_.counters.max_abs_step_kept_m, std::abs(v.step_m));
    if (refloat) {
        ++unsettled_float_.counters.epochs_kept;
        auto it = unsettled_float_.age.find(v.sat);
        if (it == unsettled_float_.age.end()) {
            ++unsettled_float_.counters.entered;
            unsettled_float_.age[v.sat] = 1;
            log->info("{}Unsettled float: {} enters (pair {}/{}, step {:.1f} mm, bound {:.1f} mm, {})",
                      epoch_prefix, v.sat, p.code1, p.code2, v.step_m * 1e3, v.bound_m * 1e3,
                      unsettledFloatModeName(e.mode));
        } else {
            ++it->second;
        }
    } else {
        const auto it = unsettled_float_.age.find(v.sat);
        const long long age = it == unsettled_float_.age.end() ? 0 : it->second;
        ++unsettled_float_.counters.settled;
        unsettled_float_.counters.age_at_settle_sum += age;
        unsettled_float_.counters.age_at_settle_max = std::max(unsettled_float_.counters.age_at_settle_max, age);
        log->info("{}Unsettled float: {} settles, kept float age {} epochs", epoch_prefix, v.sat, age);
        if (it != unsettled_float_.age.end()) unsettled_float_.age.erase(it);
        unsettled_float_.window_left = kUnsettledWindowEpochs;
    }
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
 *
 * The arming gate is the first statement: off, it returns at once.  An undifferenced user, one without
 * network.require_signal_integer_for_ar, or one with the phase-bias carry or step translation armed logs once that it
 * is inert.
 */
void RealTimeEngine::keepUnsettledFloat_(RtEpochContext& ctx) {
    const std::string& mode_text = config_.getNetworkConfig().closed_loop.unsettled_float;
    if (mode_text == "off") return;   // arming gate
    const auto mode = parseUnsettledFloatMode(mode_text).value_or(UnsettledFloatMode::Off);
    if (mode == UnsettledFloatMode::Off) return;
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;

    // Re-coupling edge: the integer search of the previous epoch, inside the window after a settle.
    if (unsettled_float_.window_left > 0) {
        if (last_ar_ran_) {
            ++unsettled_float_.counters.searched_in_window;
            unsettled_float_.counters.held_in_window     += last_ar_result_.n_held_pairs;
            unsettled_float_.counters.released_in_window += last_ar_result_.held_left;
        }
        --unsettled_float_.window_left;
    }
    if (const char* why = unsettledFloatInertReason(config_.enableBetweenSatelliteSd(),
                                                    config_.networkRequireSignalIntegerForAr(),
                                                    config_.ssrPhaseBiasStepTranslate(),
                                                    config_.ssrPhaseBiasDiscCarry())) {
        if (!unsettled_float_.inert_logged)
            log->warn("{}network.closed_loop.unsettled_float is armed but inert: {}.", epoch_prefix, why);
        unsettled_float_.inert_logged = true;
        return;
    }

    UnsettledEpoch e;
    e.mode = mode;
    sampleUnsettledPairs_(ctx, e);
    advanceUnsettledHistories_(e, epoch_prefix);

    const auto verdicts = decideUnsettledFloat(e.samples, mode);
    if (verdicts.empty()) return;
    for (const auto& v : verdicts) {
        const char cons = v.sat.empty() ? 'G' : v.sat[0];
        if (!v.referenced) {
            ++unsettled_float_.counters.no_reference;
            if (unsettledFloatLacksReference(e.samples, cons) && !unsettled_float_.no_reference_logged) {
                log->info("{}Unsettled float: fewer than {} settled satellites of {} to reference the step; "
                          "the step is used unreferenced (counted as no_reference)",
                          epoch_prefix, kUnsettledMinRefSats, cons);
                unsettled_float_.no_reference_logged = true;
            }
        }
        const bool keep = v.action == UnsettledFloatAction::Keep || v.action == UnsettledFloatAction::Settle;
        if (keep) keepUnsettledPair_(v, e, epoch_prefix);
        else resetUnsettledPair_(v, e.pairs.at(v.sat).counters, epoch_prefix);
    }
    if (e.p_dirty) state_manager_->setCovariance(e.P);
}

/// One INFO line with the unsettled-float counters; silent with the key off.
/// @param tag Label of the line ("end of run", "end of replay", "closed loop").
void RealTimeEngine::logUnsettledFloatSummary(const char* tag) const {
    if (config_.getNetworkConfig().closed_loop.unsettled_float == "off") return;   // key off: never printed
    const auto& c = unsettled_float_.counters;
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

}  // namespace GnssProcessor
