/**
 * @file SignalIntegrity.cpp
 * @brief Flicker and gap signal integrity: the band-state classifier, the demotion of
 *        unvetted phase, the regain refloat, and the run-end report.
 *
 * SignalIntegrity.hpp explains why this seam is not a slip detector, gives the design
 * case and states the ordering contract.
 */

#include "network/assembly/SignalIntegrity.hpp"

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"   // obsTypeOf
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "network/state/StationParams.hpp"   // the station's parameter set: whether an ambiguity column exists
#include "network/diag/RunTraces.hpp"
#include "network/slip/LossOfLock.hpp"
#include "math/TimeUtils.hpp"   // GnssTime (event stamps)

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>

// The run-end reports at the end of this file:
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunTypes.hpp"
#include <memory>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "rinex/MultiRinexSync.hpp"

namespace GnssProcessor {

namespace {

/// A line-of-sight (LOS) record not seen for this many processed epochs is forgotten
/// (one day at 30 s).  This is a memory bound only: the key set is stations x
/// satellites (about 12 k at 305 stations), so it does not bind in practice.  A
/// forgotten LOS that returns is classified as a first sighting instead of a
/// re-entry.  Each drop is counted in arcs_forgotten.
constexpr long long kArcForgetEp = 2880;

/// True for a phase observable key.  The uncombined producer path always uses the raw
/// 3-character RINEX 3 codes ("L1C", "C2W"), so the type character alone decides.
inline bool isPhaseKey(const std::string& k) { return obsTypeOf(k) == ObsType::Phase; }

} // namespace

const char* signalIntegrityStateName(SignalIntegrityState s) {
    switch (s) {
        case SignalIntegrityState::Stable:        return "stable";
        case SignalIntegrityState::New:           return "new";
        case SignalIntegrityState::Reentry:       return "reentry";
        case SignalIntegrityState::FlickerRegain: return "flicker_regain";
        case SignalIntegrityState::Degraded:      return "degraded";
    }
    return "?";
}

std::set<std::string> signalIntegrityPhaseBands(const PppObservation& obs) {
    std::set<std::string> bands;
    for (const auto& [key, val] : obs.observed) {
        (void)val;
        if (isPhaseKey(key)) bands.insert(key);
    }
    return bands;
}

void networkSignalIntegrity(NetworkRun& run, const NetworkEpoch& ep, EpochPassA& pass_a,
                            NetworkSlipFunnel& funnel) {
    // ---- From the run and the epoch ----
    // Reads bind through `ep`; writes go through the output parameters and are marked
    // `// written`.
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const GnssTime& t = ep.se.time;
    long long epoch_idx = run.engines.slip_qc.epoch_idx;
    const int lli_bits = run.engines.slip_qc.params.lli_bits;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<bool>& present = ep.pass_a.present;
    std::vector<std::vector<PppObservation>>& modeled = pass_a.modeled;  // written
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = funnel.carry_slipped_ambs;  // written
    std::set<std::pair<int, std::string>>& carry_slipped_raw = funnel.carry_slipped_raw;  // written
    bool carry_invariant = run.ctx.knobs.carry_invariant;
    bool carry_warm = ep.clock.carry_warm;
    // ---- End of the bindings ----
    (void)config_;   // every mode predicate is already resolved into ctx.knobs
    if (!ctx.knobs.sig_integrity_on) return;   // OFF: no map, no row, no observable

    const double scale        = ctx.knobs.sig_unvetted_scale;    // 1.0 = no deweight
    const bool   withhold     = ctx.knobs.sig_withhold;
    const int    revet_ep     = ctx.knobs.sig_revet_ep;
    const int    flicker_max  = ctx.knobs.sig_flicker_max_ep;
    const bool   refloat_on   = ctx.knobs.sig_refloat_regain;
    const bool   deweight     = scale > 1.0;

    net::LosTable& los_rows = ctx.entities.los;   // the arc records
    net::NetworkEntities& entities = ctx.entities;   // written: los
    auto& ctr  = ctx.counters.sig;
    ++ctr.epochs;

    // Resume warm-up.  From a saved state without the slip tests' memory a warm resume has
    // tight carries but no detector state, so for the first revet_ep epochs the whole network
    // is warm and unmonitored at once.  The per-arc rule below cannot see this: it reads the
    // band history (which the state holds, lines OB), not whether a test works.  The restore
    // then leaves a countdown (si_resume_warmup_ep) that overrides the per-arc verdict while
    // it runs.  It is zero with the memory back, and on a cold start, so cold starts stay
    // exempt by rule, not by a special case.
    const bool resume_warmup = ctx.carry.si_resume_warmup_ep > 0;
    if (resume_warmup) --ctx.carry.si_resume_warmup_ep;

    auto emit = [&](const char* event, const std::string& sat,
                    const std::string& station, std::optional<double> statistic,
                    std::optional<double> threshold, const char* action,
                    const std::string& detail) {
        traces.emitEvent(t, "SIGNAL", event, sat, station, statistic, threshold,
                         action, detail);
    };

    // Every LOS classified this epoch.  The disappearance sweep below uses it to tell
    // a LOS that vanished from one at an absent station.
    std::set<std::pair<int, std::string>> seen;

    for (std::size_t i = 0; i < stations.size(); ++i) {
        NetStation& st = stations[i];
        // Republish the per-epoch demotion map for every station, present or not.
        // This seam is the only place that rebuilds it each epoch.  A stale scale
        // left from an earlier epoch would demote an arc that was not classified now.
        std::map<std::string, double> new_scale;
        if (!present[i]) { st.phase_sigma_scale.swap(new_scale); continue; }
        const int si = static_cast<int>(i);
        std::set<std::string> withheld_pb;   // "sat|signal" keys of the phase-bias (PB) states to prune
        bool prune_pb = false;

        for (PppObservation& obs : modeled[i]) {
            const std::string& sat = obs.satellite;
            if (sat.empty()) continue;
            seen.insert({si, sat});
            ++ctr.los_epochs;

            const std::set<std::string> cur = signalIntegrityPhaseBands(obs);
            const bool first = net::getLos(los_rows, si, sat, &net::LosState::si_arc) == nullptr;
            SignalIntegrityArc& a = net::putLos(entities, si, sat, &net::LosState::si_arc);

            const long long gap = first ? -1 : (epoch_idx - a.last_seen_ep - 1);
            if (cur.size() >= 2) a.ever_dual = true;
            if (cur.empty()) ++ctr.no_phase_epochs;

            // ---- (1) classify ------------------------------------------------
            // Precedence: a gap dominates a band event, and a band event dominates the
            // steady state.  An arc that was absent and returns with fewer bands is a
            // Reentry (its whole band set is re-established), not a Degraded
            // continuation of a set nobody observed across the gap.
            SignalIntegrityState state = SignalIntegrityState::Stable;
            bool transition = false;
            std::set<std::string> regained;   // bands that returned (FlickerRegain)

            if (first) {
                state = SignalIntegrityState::New;
                transition = true;
                a.ref_bands = cur;
                a.missing_since.clear();
                ++ctr.new_arcs;
                // No event row: the first epoch at 305 stations would write about
                // 12 000.  The census reads the new_arcs counter against `los_epochs`.
            } else if (gap >= 1) {
                state = SignalIntegrityState::Reentry;
                transition = true;
                // The reference set is re-established on the bands that came back.
                // An arc that returns single-frequency therefore re-vets on one band
                // and returns to full weight instead of staying demoted.  Whether a
                // standing single-frequency arc should stay demoted is an open policy
                // question; ever_dual keeps such arcs visible in the census.
                a.ref_bands = cur;
                a.missing_since.clear();
                ++ctr.reentries;
                if (gap == 1)      ++ctr.reentry_gap_1;
                else if (gap <= 5) ++ctr.reentry_gap_2_5;
                else               ++ctr.reentry_gap_gt5;
                emit("reentry", sat, st.name, static_cast<double>(gap), std::nullopt,
                     "reentry", fmt::format("gap_ep={};bands={}", gap, cur.size()));
            } else {
                // Continuous: the LOS was present at the immediately preceding
                // processed epoch, so band arrivals and departures are observed
                // events rather than inferences across an outage.
                for (const std::string& b : cur) {
                    auto mit = a.missing_since.find(b);
                    if (mit != a.missing_since.end()) {
                        // A reference band is back and the LOS never went away.  While another phase tracked on, the
                        // row-level gap tier registered nothing (the per-signal tier may have).  This is the flicker
                        // case (the design case in SignalIntegrity.hpp).
                        regained.insert(b);
                        a.missing_since.erase(mit);
                        ++ctr.band_regain;
                    } else if (!a.ref_bands.count(b)) {
                        a.ref_bands.insert(b);
                        transition = true;
                        ++ctr.band_gained;
                    }
                }
                if (!regained.empty()) {
                    state = SignalIntegrityState::FlickerRegain;
                    transition = true;
                    emit("band_regain", sat, st.name,
                         static_cast<double>(regained.size()),
                         static_cast<double>(flicker_max), "refloat",
                         fmt::format("{};bands={}", *regained.begin(), cur.size()));
                }
                // Reference bands that are not present this epoch.
                for (const std::string& b : a.ref_bands) {
                    if (cur.count(b)) continue;
                    if (a.missing_since.emplace(b, epoch_idx).second) {
                        transition = true;
                        ++ctr.band_lost;
                        if (!a.degraded_open) {
                            a.degraded_open = true;
                            emit("band_lost", sat, st.name,
                                 static_cast<double>(cur.size()),
                                 static_cast<double>(a.ref_bands.size()), "degrade",
                                 fmt::format("{};missing={}", b,
                                             a.missing_since.size()));
                        }
                    }
                }
                // A band missing for more than flicker_max epochs is treated as gone.
                // It leaves the reference set, the arc re-vets on the reduced set, and
                // its eventual return is a band gain (the estimator creates a fresh
                // ambiguity as usual) rather than a flicker regain.  Without this the
                // arc would stay Degraded, and demoted, for the rest of its life, which
                // would settle the open single-frequency policy by default.
                for (auto mit = a.missing_since.begin(); mit != a.missing_since.end();) {
                    if (epoch_idx - mit->second > flicker_max) {
                        a.ref_bands.erase(mit->first);
                        transition = true;
                        ++ctr.band_dropped_perm;
                        mit = a.missing_since.erase(mit);
                    } else {
                        ++mit;
                    }
                }
                if (!a.missing_since.empty()
                    && state != SignalIntegrityState::FlickerRegain) {
                    state = SignalIntegrityState::Degraded;
                }
            }
            if (a.missing_since.empty()) a.degraded_open = false;

            const bool full_band = a.missing_since.empty();
            if (!full_band) ++ctr.degraded_epochs;
            if (a.ever_dual && cur.size() < 2) ++ctr.sf_continuation_epochs;
            if (!a.ever_dual) {
                ++ctr.standing_sf_epochs;
                if (!a.sf_counted) { a.sf_counted = true; ++ctr.standing_sf_arcs; }
            }

            // ---- (2) vet verdict and demotion --------------------------------
            // The vet count is tested before this epoch's increment, so the demoted
            // window runs from the transition epoch through the epoch that completes
            // the vet.  The transition sets vet to 0 (demoted), each of the next
            // revet_ep full-band epochs is demoted while the count rises, and full
            // weight resumes the epoch after.  With revet_ep = 3 and 30 s epochs, a
            // regain at 19:25:30 stays demoted through 19:27:00.  By then IF-TD (from 19:26:00)
            // and MW (two time-difference samples at 19:26:30) can test the line of sight.
            if (transition || !full_band) a.vet = 0;
            const bool unvetted = a.vet < revet_ep;

            // The demotion needs warm state for a slip to corrupt.  The damage a phase
            // row can do scales with its weight and with how tight the state it
            // updates is.  An arc that has never completed a re-vet in this run has a
            // diffuse ambiguity (σ 1000 m) and no tight carried state, so its own
            // priors already act as the demotion, and vetting it would only slow its
            // convergence.  A cold start is therefore exempt by rule: no arc has
            // converged there.  The resume warm-up overrides this, because after a
            // resume the carries are tight even though every arc looks new here.
            const bool has_warm_state = a.ever_stable || resume_warmup;

            if (unvetted) {
                ++ctr.unvetted_los_epochs;
                if (!has_warm_state) ++ctr.birth_exempt_los_epochs;
                else if (resume_warmup && !a.ever_stable) ++ctr.resume_warmup_los_epochs;
            }
            if (unvetted && has_warm_state) {
                if (withhold) {
                    // Withhold: remove this LOS's phase observables for the epoch.
                    // This is done on the observation rather than by zeroing the row
                    // weight later.  A zero-weight row still contributes its Jacobian
                    // (H) column to the station's local-state block (A_r), so its
                    // ambiguity column would enter that block carrying no information
                    // and trip the per-station positive-definiteness (PD) guard,
                    // turning a per-arc demotion into a whole-station exclusion.
                    // With the observable erased, PASS B's births prune the ambiguity before
                    // the split; it is born again at the first epoch its phase is back.
                    // raw_observed is left untouched: the slip detectors own it, have
                    // already run this epoch, and must keep seeing the true tracking
                    // state.
                    std::size_t n_removed = 0;
                    for (auto oit = obs.observed.begin(); oit != obs.observed.end();) {
                        if (isPhaseKey(oit->first)) { oit = obs.observed.erase(oit); ++n_removed; }
                        else ++oit;
                    }
                    if (n_removed > 0) {
                        ++ctr.withheld_los_epochs;
                        ctr.withheld_rows += static_cast<long long>(n_removed);
                        // Also prune this station's satellite phase-bias states for the
                        // withheld signals, the way the coverage gate prunes a thin
                        // key's.  Required: the anchor election runs after this seam
                        // and derives its candidates from the phase-bias states, not
                        // from the observables.  Without the prune it could elect a
                        // datum pin whose supporting row was just removed.  The pin
                        // would then fail to fold silently and the gauge would lose a
                        // constraint.
                        prune_pb = true;
                        for (const std::string& b : cur)
                            withheld_pb.insert(sat + "|" + b);
                    }
                } else if (deweight) {
                    new_scale[sat] = scale;
                    ++ctr.demoted_los_epochs;
                }
            }
            if (!transition && full_band && a.vet < revet_ep) {
                if (++a.vet >= revet_ep) { ++ctr.vet_completions; a.ever_stable = true; }
            }

            // ---- (3) reset response -------------------------------------------
            // Reset rather than repair: across a loss of lock nothing bounds the
            // slip, so there is no value to correct toward, only a state to discard.
            // The insertion goes into the slip funnel (NetworkSlipFunnel, the epoch's
            // set of slipped (station, ambiguity) arcs), the same path as the MW
            // (Melbourne-Wübbena), LLI (loss-of-lock indicator) and IF-TD
            // (ionosphere-free time difference) detections.  A parallel reset path
            // would be a second definition of "this arc starts over".  It covers all
            // of the LOS's bands because a flicker window slips all of them at once.
            if (state == SignalIntegrityState::FlickerRegain
                || state == SignalIntegrityState::Reentry) {
                // The keys are built from this epoch's bands and are not gated on a
                // live ambiguity in the parameter set.  `networkBirthLocalStates`
                // prunes every ambiguity whose phase observable is absent, with no
                // grace epoch (at a present station; an absent one keeps its set), so a
                // re-entering LOS and a regained band normally have no state at this
                // point.  Gating on one would make every counter below read zero and
                // every insertion a no-op while the log stayed clean.  The funnel is
                // keyed by string and its consumers resolve the key against this
                // epoch's arcs, so an insertion for a key that PASS B (the per-station
                // row assembly that follows) is about to allocate lands correctly.
                // `markPendingReseed` is a plain set insert and is likewise safe ahead
                // of the allocation.
                std::vector<std::string> amb_keys;
                amb_keys.reserve(cur.size());
                bool any_marked = false, any_state = false;
                for (const std::string& b : cur) {
                    const std::string amb = StateKeys::makeAmbiguityKey(sat, b);
                    amb_keys.push_back(amb);
                    if (carry_slipped_ambs.count({si, amb})
                        || pendingReseed(st.params, amb))
                        any_marked = true;
                    if (findAmbiguity(st.params, amb) >= 0) any_state = true;
                }

                if (state == SignalIntegrityState::Reentry && !amb_keys.empty()) {
                    // Measure the premise without acting on it: a true re-entry
                    // already refloats via the funnel.  Acting here would add about
                    // 1.7 funnel entries per epoch to a channel that the ionosphere
                    // deviation carry's erase policy is tuned on, so the premise is
                    // counted and the count decides any follow-up.
                    // Guarded on a non-empty band set: a code-only re-entry (bands=0,
                    // seen in field data) has no ambiguity to refloat, and counting it
                    // as "not already refloated" would inflate the number the premise
                    // is judged on with cases it does not cover.
                    if (any_marked) ++ctr.reentry_already_refloated;
                    else            ++ctr.reentry_unrefloated;
                    if (any_state)  ++ctr.reentry_amb_state_live;

                    // Audit: does an LLI raised on a re-entry epoch reach the refloat
                    // drain when the arc is too young for MW / IF-TD?  The PASS A slip
                    // drains ran before this seam, so the funnel read here is what
                    // they left.
                    bool lli = false;
                    const LossOfLockScope scope = lossOfLockScopeOf(stations[i]);
                    for (const auto& [okey, flag] : obs.lli_flags)
                        if (lossOfLockReported(obs, okey, flag, lli_bits, scope)) { lli = true; break; }
                    if (lli) {
                        ++ctr.lli_at_reentry;
                        if (any_marked) ++ctr.lli_at_reentry_funnelled;
                    }
                } else if (state == SignalIntegrityState::FlickerRegain && refloat_on) {
                    // FlickerRegain: reset unconditionally.  No time-difference detector can see a
                    // flicker (MW and geometry-free (GF) both need the same dual pair on both sides of the
                    // step, and the missing band breaks that); the per-signal gap tier can, and answers through
                    // the free-epoch latch, which `any_marked` does not read, so it is not consulted.
                    long long n_ins = 0, n_seed = 0;
                    for (const std::string& amb : amb_keys) {
                        // Same gates as the MW / LLI drain (SlipQc.cpp), which also fills the free-epoch latch.
                        // The raw set is written too: a band that vanished and came
                        // back is a raw observable event.  With
                        // estimation.global_vtec_sh.rep_error_d5_keep on, the spherical
                        // harmonic (SH) deviation carry (LosState::sh_dev) keeps its
                        // level for slips no raw detector confirmed.  Without this
                        // insertion it would keep a level carried across a loss of lock
                        // instead of erasing this line of sight's deviation.
                        if (carry_invariant) {
                            carry_slipped_raw.insert({si, amb});
                            if (carry_slipped_ambs.insert({si, amb}).second) ++n_ins;
                        }
                        if (carry_warm) {
                            markPendingReseed(st.params, amb);
                            ++n_seed;
                        }
                    }
                    ctr.refloat_regain_ambs   += n_ins;
                    ctr.refloat_regain_reseeds += n_seed;
                    ++ctr.refloat_regain;
                }
            }

            a.bands = cur;
            a.last_seen_ep = epoch_idx;
        }

        st.phase_sigma_scale.swap(new_scale);
        if (prune_pb) {
            std::set<SatSignalId> keep_pb_ids;
            for (const auto& kv : st.params.shared.sat_phase_bias) {
                if (withheld_pb.count(net::holdKey(kv.first))) {
                    ++ctr.withheld_pb_pruned;
                    continue;
                }
                keep_pb_ids.insert(kv.first);
            }
            pruneSatPhaseBiasExcept(st.params, keep_pb_ids);
        }
    }

    // --- Disappearance sweep and record ageing -----------------------------
    // A LOS that was present at the previous processed epoch and is absent now, at a
    // station that is present, is a candidate for "LOS dropped on band loss".  The
    // count is read against sf_continuation_epochs: if the producer drops a
    // degrading arc, this count is large and the continuation count near zero; if it
    // continues the arc single-frequency, the reverse.  The audit needs both.
    net::eraseIf(los_rows, &net::LosState::si_arc, [&](const LosId& id, SignalIntegrityArc& a) {
        const int si = id.station.index;
        if (seen.count(net::losPair(id))) return false;
        const bool sta_present = si >= 0 && si < static_cast<int>(present.size())
                                 && present[static_cast<std::size_t>(si)];
        if (sta_present && a.last_seen_ep == epoch_idx - 1) {
            ++ctr.los_vanished;
            if (a.bands.size() >= 2) ++ctr.los_vanished_dual;
        }
        if (epoch_idx - a.last_seen_ep > kArcForgetEp) {
            ++ctr.arcs_forgotten;
            return true;
        }
        return false;
    });

    if (ctr.epochs == 1)
        log->debug("Network (signal integrity): first classifier pass — {} line(s) of "
                   "sight classified, {} first sighting(s), demotion {}.",
                   ctr.los_epochs, ctr.new_arcs,
                   withhold ? "WITHHOLD" : (deweight ? "deweight" : "OFF (census only)"));
}

// ---- Run-end reports ----

// Run-end report: the flicker and gap signal integrity.
int networkSignalIntegrityRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const std::vector<NetStation>& stations = v.setup.stations;

    // --- Flicker and gap signal integrity run-end telemetry --------------------
    // The classifier counters are the telemetry of the armed path: a run with zero
    // classified lines of sight is dead wiring, not a quiet network, and only the
    // denominators tell the two apart.  The demoted-row count is summed here from the
    // per-station counters because the fold runs inside the parallel produce phase.
    // A live map with zero demoted rows means the map is written and never read: live
    // counters over dead wiring.  The census block states the audit answer directly
    // rather than leaving it to be inferred from two raw counts.
    if (!ctx.knobs.sig_integrity_on) return 0;
    auto s = ctx.counters.sig;   // a local copy: the demoted-row sum below is this report's own
    for (const auto& st : stations) s.demoted_rows += st.si_rows_demoted;
    log->info("Network (signal integrity): {} classifier pass(es), {} line-of-sight "
              "epoch(s) classified; {} first sighting(s), {} re-entry(ies) "
              "(gap 1 / 2-5 / >5 = {} / {} / {}), {} LOS disappearance(s) of which "
              "{} were DUAL at their last epoch.",
              s.epochs, s.los_epochs, s.new_arcs, s.reentries, s.reentry_gap_1,
              s.reentry_gap_2_5, s.reentry_gap_gt5, s.los_vanished,
              s.los_vanished_dual);
    log->info("Network (signal integrity BAND census): {} band loss(es) while the "
              "LOS stayed present, {} regained inside {} epoch(s) (FLICKER), {} "
              "dropped from the reference set as permanently gone, {} band "
              "gain(s); {} degraded LOS-epoch(s); {} code-only LOS-epoch(s).",
              s.band_lost, s.band_regain, ctx.knobs.sig_flicker_max_ep,
              s.band_dropped_perm, s.band_gained, s.degraded_epochs,
              s.no_phase_epochs);
    // Audit answer: does an arc born dual-frequency that degrades mid-arc ever
    // continue single-frequency (a phase that cannot be monitored, at full weight,
    // with no gap registered)?  The two numbers are reported together and interpreted
    // in the line, because either one alone is ambiguous.
    log->info("Network (signal integrity AUDIT — spec INC-0): {} LOS-epoch(s) in "
              "which an EVER-DUAL arc contributed with fewer than two phase "
              "bands, against {} disappearance(s) of a dual arc.  A large first "
              "number means the producer CONTINUES a degraded arc "
              "single-frequency; a large second with a small first means it drops "
              "the line of sight instead, or only that satellites set.  Separately, {} "
              "line(s) of sight were first seen with fewer than two phase bands ({} "
              "LOS-epoch(s) before the first dual one, if one came): an upper bound on the "
              "standing single-frequency class, whose permanent-demotion policy this audit "
              "deliberately leaves open (spec section 7).",
              s.sf_continuation_epochs, s.los_vanished_dual, s.standing_sf_arcs,
              s.standing_sf_epochs);
    log->info("Network (signal integrity INC-2): {} unvetted LOS-epoch(s) "
              "(re-vet window {} epoch(s), {} completion(s)), of which {} were "
              "EXEMPT as never-converged arcs and {} were carried by the RESUME "
              "WARMUP; {} deweighted LOS-epoch(s) driving {} PHASE row(s) at "
              "sigma x {:g}; {} withheld LOS-epoch(s) removing {} phase "
              "observable(s) and pruning {} phase-bias state(s).  CODE rows were "
              "never touched.",
              s.unvetted_los_epochs, ctx.knobs.sig_revet_ep, s.vet_completions,
              s.birth_exempt_los_epochs, s.resume_warmup_los_epochs,
              s.demoted_los_epochs, s.demoted_rows, ctx.knobs.sig_unvetted_scale,
              s.withheld_los_epochs, s.withheld_rows, s.withheld_pb_pruned);
    log->info("Network (signal integrity INC-3): {} flicker regain(s) handed to the "
              "regain refloat -> {} funnel insertion(s) + {} pending-reseed mark(s) (the "
              "set-up of the station's states uses such a mark up before the carry is read, "
              "so by itself it frees no ambiguity and keeps no carried level out); re-entries with a "
              "phase: {} with a slip-funnel or pending-reseed mark vs {} with neither (the "
              "free-epoch latch, through which the gap re-entry response answers a pruned "
              "ambiguity, is not read here), with {} carrying a surviving ambiguity STATE; LLI "
              "on a re-entry epoch {} of which {} had such a mark.",
              s.refloat_regain, s.refloat_regain_ambs, s.refloat_regain_reseeds,
              s.reentry_already_refloated, s.reentry_unrefloated,
              s.reentry_amb_state_live, s.lli_at_reentry,
              s.lli_at_reentry_funnelled);
    // --- Distinguish "ran and found nothing" from "never ran" ---
    if (s.epochs == 0)
        log->warn("Network (signal integrity): ARMED but the classifier ran on ZERO "
                  "epochs — the wiring never executed (invariant #4).  Nothing in "
                  "this run is evidence about the classifier.");
    else if (s.los_epochs == 0)
        log->warn("Network (signal integrity): ARMED and the classifier ran, but it "
                  "classified ZERO lines of sight — every verdict was the default, "
                  "so the census is INERT despite looking live (invariant #4).");
    if (ctx.knobs.sig_unvetted_scale > 1.0 && s.demoted_los_epochs > 0
        && s.demoted_rows == 0)
        log->warn("Network (signal integrity INC-2): {} LOS-epoch(s) published a "
                  "sigma scale and ZERO phase rows were folded at it — the map is "
                  "WRITTEN and never READ.  That is live counters over dead wiring "
                  "(invariant #4), not a quiet run: check that the demotion hook "
                  "in networkSplitStation is compiled in and that the satellite "
                  "keys match em.satellite_ids.",
                  s.demoted_los_epochs);
    if (ctx.knobs.sig_refloat_regain && s.refloat_regain > 0
        && s.refloat_regain_ambs == 0 && s.refloat_regain_reseeds == 0)
        log->warn("Network (signal integrity INC-3): {} regain(s) fired and NOT ONE "
                  "ambiguity was reset — neither refloat feed is live (the funnel "
                  "insert needs network.carry_invariant, the pending-reseed needs "
                  "a warm network.phase_leveling).  The regains are being COUNTED "
                  "and nothing is happening.",
                  s.refloat_regain);
    if (s.reentry_amb_state_live > 0)
        log->warn("Network (signal integrity): {} re-entry(ies) arrived with a "
                  "SURVIVING ambiguity state.  This follows when the whole station was out of the "
                  "network through the gap (an outage, or a check that took it out): the set-up "
                  "of a station's states prunes an ambiguity whose phase is absent, but it does "
                  "not run for a station without observations in the epoch, which comes back "
                  "with the ambiguities it had.  At a station in use through the gap it would "
                  "be a fault.",
                  s.reentry_amb_state_live);
    if (s.lli_at_reentry > s.lli_at_reentry_funnelled)
        log->warn("Network (signal integrity INC-3c): {} of {} loss-of-lock "
                  "assertion(s) raised ON a re-entry epoch left no slip-funnel or "
                  "pending-reseed mark.  The MW/LLI drain matches an assertion against the "
                  "parameter set's ambiguities, and a re-entering arc's ambiguity was usually "
                  "pruned in the gap, so that drain finds nothing to mark.  The gap re-entry "
                  "response, where armed, answers such an arc through the free-epoch latch, "
                  "which this check does not read: an arc counted here may have been answered.  "
                  "This check only counts.",
                  s.lli_at_reentry - s.lli_at_reentry_funnelled, s.lli_at_reentry);
    if (s.reentry_unrefloated > 0)
        log->warn("Network (signal integrity INC-3a): {} of {} re-entry(ies) came back "
                  "with a phase and without a slip-funnel or pending-reseed mark.  The count "
                  "can include returns that were answered: the gap re-entry and wind-up "
                  "restart responses, where armed, answer a pruned ambiguity through the "
                  "free-epoch latch, which this check does not read.  A return judged clean is "
                  "bridged on purpose.  This check only counts.",
                  s.reentry_unrefloated, s.reentries);
    if (s.arcs_forgotten > 0)
        log->info("Network (signal integrity): {} LOS record(s) forgotten after a "
                  "very long absence (memory bound) — their eventual return is "
                  "classified as a first sighting rather than a re-entry.",
                  s.arcs_forgotten);
    return 0;
}

// ---- End of the run-end reports ----

} // namespace GnssProcessor
