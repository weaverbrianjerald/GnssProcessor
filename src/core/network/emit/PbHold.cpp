/**
 * @file PbHold.cpp
 * @brief Implementation of @ref networkPbHold, the emit-side phase-bias hold
 *        (@c network.emit_pb_hold).
 *
 * Written as a seam, not relocated from the driver.  Seam contract: a free function
 * over @c (NetworkRunContext&, const GnssConfig&, log, NetworkRunTraces&, …) that owns no state: the held keys, their
 * clones, M and the clock baselines are in @c ctx.entities, the run-end distributions in @c ctx.carry.
 */

#include "network/emit/PbHold.hpp"
#include "network/solve/ChainFrame.hpp"   // the chain record of the pre-hold trace

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"   // letterOfSat
#include "config/GnssConfig.hpp"
#include "network/diag/RunTraces.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

namespace {

/// A held emission counts as moved by the transfer above this (m).
constexpr double kFrzMovedM = 1e-6;

}  // namespace

std::map<std::string, double> pbHoldDecommonedClockStep(
    const NetworkSolutionEpoch& sol,
    const std::map<std::string, double>& prev_clock_m) {
    std::map<std::string, double>              raw;
    std::map<char, std::vector<double>>        pop;   // the step of each satellite, per constellation
    for (const auto& s : sol.sats) {
        if (!s.has_clock || s.sat.empty()) continue;
        const auto it = prev_clock_m.find(s.sat);
        if (it == prev_clock_m.end()) continue;
        const double d = s.clock_c0_m - it->second;
        if (!std::isfinite(d)) continue;
        raw[s.sat] = d;
        pop[letterOfSat(s.sat)].push_back(d);
    }
    std::map<char, double> med;
    for (auto& [cc, v] : pop) {
        std::sort(v.begin(), v.end());
        const std::size_t n = v.size();
        med[cc] = (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
    }
    for (auto& [sat, d] : raw) d -= med[letterOfSat(sat)];
    return raw;
}

bool pbHoldCommonClockStep(const NetworkSolutionEpoch& sol,
                           const std::map<std::string, double>& prev_clock_m,
                           char constellation, double& median_m) {
    std::vector<double> pop;
    for (const auto& s : sol.sats) {
        if (!s.has_clock || s.sat.empty() || !std::isfinite(s.clock_c0_m)) continue;
        if (letterOfSat(s.sat) != constellation) continue;
        const auto it = prev_clock_m.find(s.sat);
        if (it == prev_clock_m.end()) continue;
        pop.push_back(s.clock_c0_m - it->second);
    }
    if (pop.empty()) return false;
    std::sort(pop.begin(), pop.end());
    const std::size_t n = pop.size();
    median_m = (n % 2 == 1) ? pop[n / 2] : 0.5 * (pop[n / 2 - 1] + pop[n / 2]);
    return true;
}

void networkPbHold(NetworkRunContext& ctx,
                   const GnssConfig& config_,
                   const std::shared_ptr<spdlog::logger>& log,
                   NetworkRunTraces& traces,
                   const NetworkProductEmitter& emitter,
                   const SyncedEpoch& se,
                   NetworkSolutionEpoch& sol) {
    net::NetworkEntities& entities = ctx.entities;   // written: constellations sat_signals sats
    (void)config_;   // the live values are the ctx.knobs snapshot (seam contract)
    if (!ctx.knobs.emit_pb_hold) return;
    if (sol.sats.empty()) {
        // An emitted epoch with no satellite (every one pruned) is still an emission, so
        // the phase-clock mode's next step is taken against it: nothing.
        if (ctx.knobs.emit_pb_hold_phase_clock || ctx.knobs.emit_pb_hold_smoothed)
            net::dropAll(entities.sats, &net::SatelliteState::pb_hold_frz_prev_clk);
        return;
    }

    net::SatSignalTable& sigs = ctx.entities.sat_signals;   // pb_hold and the clones
    using SG = net::SatSignalState;
    const double max_gap_s = ctx.knobs.emit_pb_hold_max_gap_s;
    const double epoch_s   = sol.epoch_time.week * 604800.0 + sol.epoch_time.tow;

    // Coupled marks (invariant #7).  A mark naming both the clock and the phase bias
    // of a satellite states that the two moved together.  This is the one case in
    // which the identity-passing contract loses information, because the hold does
    // not pass on the phase-bias half of the move.  The satellite's de-commoned clock
    // step at that epoch is recorded, so the run-end summary states the size of what
    // was not transferred.  The marks pending at this point are those of every marking site ahead of this seam.  Three
    // sites follow it (EmitStore.cpp): the warm-resume seam (network.resume_pb_seam_mark), which reads the held
    // emission, the phase-visible frame's datum mark (network.emit_phase_frame_hold) and the chain's released signals
    // (network.disc_step_class_pairs).  emitToStore, which consumes them, runs after all of them.
    const std::map<std::string, double> clk_step =
        pbHoldDecommonedClockStep(sol, net::satMap(ctx.entities.sats, &net::SatelliteState::pb_hold_prev_clock_m));

    bool logged_arm = ctx.counters.n_pbh_held_emissions > 0
                      || ctx.counters.n_pbh_gen_first > 0;

    // Phase-clock mode (network.emit_pb_hold_phase_clock): the held key keeps the satellite's
    // phase-visible clock c - p instead of its phase bias.  c~ = c - M_k, with M_k the
    // accumulated median emitted-clock step of constellation k over its satellites
    // present at this and the previous emission.  A move common to a constellation (its
    // pivot handover, the frame hold's per-constellation re-anchor) therefore stays on
    // the clock, where the consumer's receiver clock and inter-system bias absorb it on
    // code and phase alike, and a satellite's own move (its level included) is written
    // into its held phase biases as well.  Built before the sweep from the clocks about
    // to be emitted (the frame-held values in sol).
    // The smoothed hold (network.emit_pb_hold_smoothed) runs the same machinery: it is the
    // transfer a key reverts to when its clock clone dies, and the shadow the clone's
    // transfer is compared with.
    const bool smh_on = ctx.knobs.emit_pb_hold_smoothed;
    const bool frz_on = ctx.knobs.emit_pb_hold_phase_clock || smh_on;
    const long long loop_ep = static_cast<long long>(ctx.counters.n_loop_epochs);
    if (smh_on && ctx.carry.smh_t_first_s < 0.0) ctx.carry.smh_t_first_s = epoch_s;
    std::map<std::string, double> frz_c;   // satellite -> c~(t), satellites with a clock
    if (frz_on) {
        std::set<char> ccs;
        for (const auto& s : sol.sats)
            if (s.has_clock && !s.sat.empty() && std::isfinite(s.clock_c0_m))
                ccs.insert(letterOfSat(s.sat));
        bool advanced = false;
        const std::map<std::string, double> frz_prev =   // pb_hold_frz_prev_clk (N4e1)
            net::satMap(ctx.entities.sats, &net::SatelliteState::pb_hold_frz_prev_clk);
        for (char cc : ccs) {
            double med = 0.0;
            if (pbHoldCommonClockStep(sol, frz_prev, cc, med)) {
                net::put(entities.constellations, systemFromLetter(cc),
                         &net::ConstellationState::pb_hold_frz_M) += med;
                advanced = true;
            }
        }
        if (advanced) ++ctx.counters.n_pbh_frz_epochs;
        net::dropAll(entities.sats, &net::SatelliteState::pb_hold_frz_prev_clk);
        for (const auto& s : sol.sats) {
            if (!s.has_clock || s.sat.empty() || !std::isfinite(s.clock_c0_m)) continue;
            net::putSat(entities, s.sat, &net::SatelliteState::pb_hold_frz_prev_clk) = s.clock_c0_m;
            frz_c[s.sat] = s.clock_c0_m - net::put(entities.constellations, systemOfSat(s.sat),
                                                   &net::ConstellationState::pb_hold_frz_M);
        }
    }

    for (auto& s : sol.sats) {
        if (s.sat.empty() || s.phase_bias.empty()) continue;
        const auto     fcit    = frz_on ? frz_c.find(s.sat) : frz_c.end();
        const bool     has_frz = frz_on && fcit != frz_c.end();
        const unsigned marked  = emitter.pendingMarkChannels(s.sat);
        const bool     coupled = (marked & NetworkProductEmitter::kDiscChanClock)
                                 && (marked & NetworkProductEmitter::kDiscChanPhaseBias);
        bool counted_coupled = false;

        for (auto& [signal, npb] : s.phase_bias) {
            const std::string key = s.sat + "|" + signal;
            net::PbHoldKey* it = net::getSig(sigs, key, &SG::pb_hold);
            const bool first = (it == nullptr);
            const bool gap   = !first && max_gap_s > 0.0
                               && (epoch_s - it->last_emit_s) > max_gap_s;
            // A satellite in the set has a clock the anchor guard declared moved apart from its prior: its test
            // tripped, or the IF-TD pools read a satellite clock event (never a frame retirement).  Its keys start
            // a generation at this epoch, the edge a gap opens.  The set is empty unless the guard declared one
            // this epoch, and the knob snapshot is false with the knob off.
            // Under the clock_event trigger only a satellite clock event opens one; a test
            // trip is counted per key and the key stays in its generation.
            const auto stp      = ctx.carry.clk_anchor.stepped.find(s.sat);
            const bool declared = ctx.knobs.emit_pb_hold_trip_gen
                                  && stp != ctx.carry.clk_anchor.stepped.end();
            const bool test_only = declared && ctx.knobs.emit_pb_hold_trip_clock_event_only
                                   && stp->second == ClockStepCause::TestTrip;
            const bool trip_gen = declared && !test_only;
            if (test_only && !first && !gap) ++ctx.counters.n_pbh_trip_test_skipped;

            if (first || gap || trip_gen) {
                // Re-coupling edge: a generation starts here.  The current estimate
                // becomes the held value (the one epoch per generation at which the
                // wire equals the estimate), and the declaration is the stamped
                // generation number, which the consumer reacts to.
                net::PbHoldKey st;
                st.generation  = first ? 1u : (it->generation + 1u);
                st.held_m      = npb.bias_m;
                st.last_emit_s = epoch_s;
                if (has_frz) {                // the phase-visible clock is held from here
                    st.frz_ref = fcit->second;
                    st.frz_ok  = true;
                }
                if (smh_on) {
                    // The generation's clock clone is born at this epoch's
                    // stash, or at the first later one at which the clock anchor holds
                    // the clock; the previous generation's clone retires here.
                    net::dropSig(sigs, key, &SG::smh_clone);
                    PbHoldClone pc;
                    pc.sat        = s.sat;
                    pc.signal     = signal;
                    pc.generation = st.generation;
                    pc.queued_ep  = loop_ep;
                    net::putSig(entities, key, &SG::smh_pending) = pc;
                    // The generation's block clone, under the same rule.
                    net::dropSig(sigs, key, &SG::smh_block);
                    pc.block = true;
                    net::putSig(entities, key, &SG::smh_block_pending) = pc;
                }
                if (first) {
                    net::putSig(entities, key, &SG::pb_hold) = st;
                    ++ctx.counters.n_pbh_keys;
                    ++ctx.counters.n_pbh_gen_first;
                } else {
                    const double prev_gap = epoch_s - it->last_emit_s;
                    *it = st;
                    if (gap) {
                        ++ctx.counters.n_pbh_gen_gap;
                        traces.emitEvent(se.time, "PB_HOLD", "gen_start", s.sat, "",
                                         prev_gap, max_gap_s, "gap",
                                         fmt::format("sig={} gen={} held={:.6f} m gap={:.1f} s",
                                                     signal, st.generation, st.held_m, prev_gap));
                    } else {
                        ++ctx.counters.n_pbh_gen_trip;
                        traces.emitEvent(se.time, "PB_HOLD", "gen_start", s.sat, "",
                                         std::nullopt, std::nullopt, "trip",
                                         fmt::format("sig={} gen={} held={:.6f} m",
                                                     signal, st.generation, st.held_m));
                    }
                }
                if (first)
                    traces.emitEvent(se.time, "PB_HOLD", "gen_start", s.sat, "",
                                     std::nullopt, std::nullopt, "first",
                                     fmt::format("sig={} gen={} held={:.6f} m",
                                                 signal, st.generation, st.held_m));
                npb.hold_generation = st.generation;
                // The emitted value is the estimate on the generation's first epoch,
                // so there is no deviation to record and nothing was hidden.
                continue;
            }

            // Decoupling edge: the hold writes.  |estimate - held| is the whole cost,
            // and it is recorded on every held emission, not sampled.
            auto& st = *it;
            double held_emit = st.held_m;
            // Phase-clock mode: the held phase bias moves with the satellite's common-removed
            // clock, so c - p stays at its generation-start value.  An epoch without the
            // satellite's clock reuses the last transfer; a generation started without
            // one is held plainly (both counted).
            // Smoothed hold: a live clone updated this epoch writes the phase-clock transfer minus
            // the clone's frame-free passed motion Phi: the members of the hold family
            // share that transfer's frame and median and differ only by Phi, so a smoothed key
            // and a bridged neighbour stay consistent.  A key with no live clone of its
            // generation (not yet born, or killed by the anchor's disengagement) bridges on
            // the phase-clock transfer until a clone is born.  A clone dead of any other
            // cause reverts the key to that transfer for the rest of the generation.
            // Every switch is continuous.
            bool smh_written = false;
            if (smh_on) {
                // The key's block clone against the emitter's marks on the
                // satellite's phase channel (a retirement, or its unmarked steps and the
                // split of its passed motion).
                networkPbHoldBlockAtHold(
                    ctx, key, st.generation,
                    (marked & NetworkProductEmitter::kDiscChanPhaseBias) != 0u, epoch_s,
                    [&emitter, &s](const std::string& sg) { return emitter.discThresholdM(s.sat, sg); });
                // The member that writes: the smoothed hold's clock clone.  The block clone
                // is an instrument only (above, and the trace columns below).
                const PbHoldClone* cit = net::getSig(sigs, key, &SG::smh_clone);
                const bool mine = cit && cit->generation == st.generation;
                const bool live = !st.smh_reverted && mine && cit->alive
                                  && cit->updated_ep == loop_ep;
                const bool structural = mine && !cit->alive
                                        && cit->death != PbHoldCloneDeath::Withdrawn
                                        && cit->death != PbHoldCloneDeath::Disengaged
                                        && cit->death != PbHoldCloneDeath::Followed
                                        && cit->death != PbHoldCloneDeath::PairLost;
                if (live) {
                    const PbHoldClone& c = *cit;
                    const double nan = std::numeric_limits<double>::quiet_NaN();
                    // The writing row: the clock row.
                    const double c_phi     = c.phi;
                    const bool   c_phi_ok  = c.phi_ok;
                    const double c_W       = c.W;
                    const bool   c_w_valid = c.w_valid;
                    const double c_vpost   = c.vpost;
                    const double c_var     = c.var;
                    if (!st.smh_on_clone) {
                        st.smh_on_clone = true;
                        // The transfer's reference continues from the value the key reached: a
                        // generation started without an emitted clock (no reference yet), or
                        // a bridge still waiting for one, takes it here.
                        if ((!st.frz_ok || st.smh_ref_pending) && has_frz) {
                            st.frz_ref         = fcit->second - st.frz_last;
                            st.frz_ok          = true;
                            st.smh_ref_pending = false;
                        }
                        st.smh_lah_last = st.frz_last;
                    }
                    // The phase-clock transfer, the frame every member shares; an epoch without the
                    // satellite's clock reuses the last one.
                    const double lah_m = (st.frz_ok && has_frz) ? fcit->second - st.frz_ref : nan;
                    if (std::isfinite(lah_m)) st.smh_lah_last = lah_m;
                    const double xfer_m = st.smh_lah_last - c_phi;
                    st.smh_last  = xfer_m;
                    held_emit   += xfer_m;
                    smh_written  = true;
                    ++ctx.counters.smh_held_smoothed;
                    ctx.counters.smh_xfer_abs.push_back(std::abs(xfer_m));
                    if (std::isfinite(lah_m)) ctx.counters.smh_diff_abs.push_back(std::abs(xfer_m - lah_m));
                    double r = nan;
                    if (c_phi_ok) {
                        ctx.counters.smh_phi_abs.push_back(std::abs(c_phi));
                        const double den = c_W - c_vpost;
                        if (!c_w_valid) {
                            ++ctx.counters.smh_w_invalid;
                        } else if (den > 0.0) {
                            r = c_phi * c_phi / den;
                            const int hour = static_cast<int>(std::floor((epoch_s - ctx.carry.smh_t_first_s) / 3600.0));
                            auto& acc = ctx.counters.smh_r[{letterOfSat(s.sat), hour}];
                            acc.first  += r;
                            acc.second += 1;
                        }
                    }
                    if (traces.pb_hold_clone_trace.is_open()) {
                        // The key's block clone beside the writing clock clone (the
                        // split of its passed motion on its own birth), empty when not live.
                        // Then the revision, the step, the stated variance of D(t0)
                        // (now and at birth), the filtered variance of D and the epoch's walk.
                        std::string bcols = ",,,,,,,,,,,,,";
                        const PbHoldClone* bit = net::getSig(sigs, key, &SG::smh_block);
                        if (bit && bit->generation == st.generation
                            && bit->alive && bit->updated_ep == loop_ep
                            && bit->phi_ok && bit->pv_phi_ok) {
                            const PbHoldClone& b = *bit;
                            const double bden = b.pv_W - b.pv_vpost;
                            std::string pair;
                            for (std::size_t j = 0; j < b.pv_pair.sig.size(); ++j)
                                pair += (j ? "+" : "") + b.pv_pair.sig[j];
                            bcols = fmt::format("{:.1f},{:.6f},{:.6f},{:.6f},{:.6e},{:.6e},", epoch_s - b.t0_s,
                                                b.phi, b.pv_phi, b.phi - b.pv_phi, b.pv_W, b.pv_vpost)
                                    + (b.pv_w_valid && bden > 0.0
                                           ? fmt::format("{:.4f}", b.pv_phi * b.pv_phi / bden) : std::string{})
                                    + ',' + pair
                                    + fmt::format(",{:.6f},{:.6f},{:.9e},{:.9e},{:.9e},{:.9e}", b.pv_rev,
                                                  b.pv_sd, b.pv_vd0, b.pv_vd0_birth, b.pv_pd, b.pv_dw);
                        }
                        traces.pb_hold_clone_trace
                            << sol.epoch_time.week << ',' << fmt::format("{:.3f}", sol.epoch_time.tow) << ','
                            << s.sat << ',' << signal << ',' << st.generation << ','
                            << fmt::format("{:.1f},{:.6f},", epoch_s - c.t0_s, xfer_m)
                            << (std::isfinite(lah_m) ? fmt::format("{:.6f}", lah_m) : std::string{}) << ','
                            << (c_phi_ok ? fmt::format("{:.6f}", c_phi) : std::string{}) << ','
                            << fmt::format("{:.6e},{:.6e},{:.6e},", c_W, c_vpost, c_var)
                            << (std::isfinite(r) ? fmt::format("{:.4f}", r) : std::string{}) << ','
                            << (std::isfinite(c.pd0) ? fmt::format("{:.6e}", c.pd0) : std::string{}) << ','
                            << (std::isfinite(c.f0) ? fmt::format("{:.4f}", c.f0) : std::string{}) << ','
                            << "clk" << ',' << bcols << '\n';
                    }
                } else if (!st.smh_reverted) {
                    // Leaving the clone: the phase-clock transfer continues with the passed motion
                    // the clone had reached folded into its reference, so this epoch's
                    // clock step is transferred as in that mode and C - P stays
                    // continuous (re-referencing the transfer on the last
                    // written transfer dropped that step, a step of C - P at every switch).
                    // Without a reference yet, it is taken at the next emitted clock.
                    // A key already on the bridge is continuous as it stands.
                    const bool was_on = st.smh_on_clone;
                    if (was_on) {
                        if (st.frz_ok) {
                            st.frz_ref += st.smh_lah_last - st.smh_last;
                        } else {
                            st.frz_ok          = true;
                            st.smh_ref_pending = true;
                        }
                        st.frz_last     = st.smh_last;
                        st.smh_on_clone = false;
                    }
                    const int why = mine ? static_cast<int>(cit->death) : -1;
                    if (structural) {
                        st.smh_reverted = true;
                        ++ctx.counters.smh_reverts;
                        traces.emitEvent(se.time, "PB_HOLD", "smh_revert", s.sat, "",
                                         st.frz_last, std::nullopt, "clone_dead",
                                         fmt::format("sig={} gen={} death={} transfer={:.6f} m",
                                                     signal, st.generation, why, st.frz_last));
                    } else if (was_on) {
                        ++ctx.counters.smh_bridges;
                        traces.emitEvent(se.time, "PB_HOLD", "smh_bridge", s.sat, "",
                                         st.frz_last, std::nullopt,
                                         why == static_cast<int>(PbHoldCloneDeath::Withdrawn) ? "withdrawn"
                                         : why == static_cast<int>(PbHoldCloneDeath::Followed) ? "followed"
                                         : why == static_cast<int>(PbHoldCloneDeath::PairLost) ? "pair_lost"
                                                                                                : "disengaged",
                                         fmt::format("sig={} gen={} death={} transfer={:.6f} m",
                                                     signal, st.generation, why, st.frz_last));
                    }
                }
            }
            if (frz_on && !smh_written) {
                if (smh_on) {
                    if (st.smh_reverted) ++ctx.counters.smh_held_lah;
                    else                 ++ctx.counters.smh_held_bridged;
                }
                if (st.smh_ref_pending && has_frz) {
                    // Continue the phase-clock transfer from the clone's last one.
                    st.frz_ref         = fcit->second - st.frz_last;
                    st.smh_ref_pending = false;
                }
                if (!st.frz_ok) {
                    ++ctx.counters.n_pbh_frz_noref;
                } else {
                    double xfer_m = st.frz_last;
                    if (has_frz) {
                        xfer_m = fcit->second - st.frz_ref;
                        ctx.carry.pb_hold_frz_step_abs_m.push_back(std::abs(xfer_m - st.frz_last));
                    } else {
                        ++ctx.counters.n_pbh_frz_noclock;
                    }
                    st.frz_last = xfer_m;
                    held_emit += xfer_m;
                    // "Moved": the transfer is above a micrometre (an exact-zero test
                    // would count rounding residue of the median subtraction).
                    if (std::abs(xfer_m) > kFrzMovedM) ++ctx.counters.n_pbh_frz_moved;
                    ctx.carry.pb_hold_frz_total_abs_m.push_back(std::abs(xfer_m));
                }
            }
            const double dev = npb.bias_m - held_emit;
            if (std::isfinite(dev)) ctx.carry.pb_hold_dev_abs_m.push_back(std::abs(dev));
            npb.bias_m          = held_emit;
            npb.hold_generation = st.generation;
            st.last_emit_s      = epoch_s;
            ++ctx.counters.n_pbh_held_emissions;

            if (coupled && !counted_coupled && frz_on && !smh_written && st.frz_ok && has_frz) {
                // The phase-clock mode writes the satellite's clock step into the held
                // phase bias, so a coupled move is transferred, not lost.
                counted_coupled = true;
                ++ctx.counters.n_pbh_frz_coupled;
            }
            if (coupled && !counted_coupled) {
                counted_coupled = true;
                ++ctx.counters.n_pbh_coupled_marks;
                const auto cit = clk_step.find(s.sat);
                const double step = (cit == clk_step.end()) ? 0.0 : cit->second;
                ctx.carry.pb_hold_coupled_step_m.push_back(std::abs(step));
                traces.emitEvent(se.time, "PB_HOLD", "coupled_mark", s.sat, "",
                                 step, std::nullopt, "not_transferred",
                                 fmt::format("sig={} gen={} de-commoned clock step the hold "
                                             "does NOT transfer to the phase bias",
                                             signal, st.generation));
            }
        }
    }

    // Refresh the clock baseline for the next epoch's de-commoned step.  Written after
    // the sweep, so the step above is taken against the previous emission, and only
    // for satellites that carry a clock this epoch.
    for (const auto& s : sol.sats)
        if (s.has_clock && !s.sat.empty())
            net::putSat(entities, s.sat, &net::SatelliteState::pb_hold_prev_clock_m) = s.clock_c0_m;

    if (!logged_arm && log && ctx.counters.n_pbh_gen_first > 0) {
        logged_arm = true;
        log->info("Network: emit-side phase-bias HOLD armed — {} key(s) held at "
                  "their first emitted value, max_gap_s {:.1f}.  The estimator keeps running "
                  "behind the hold; the solve, the C records and the B records are unchanged.",
                  ctx.counters.n_pbh_gen_first, max_gap_s);
    }
}

std::vector<PbPreholdSample> networkPbPreholdSample(const NetworkRunContext& ctx,
                                                    const NetworkSolutionEpoch& sol) {
    std::vector<PbPreholdSample> out;
    if (!ctx.knobs.trace_pb_prehold) return out;
    for (const NetworkSatSolution& s : sol.sats)
        for (const auto& [signal, npb] : s.phase_bias) {
            PbPreholdSample p;
            p.sat = s.sat;
            p.signal = signal;
            p.pb_m = npb.bias_m;
            p.sigma_m = npb.sigma_m;
            p.has_clk = s.has_clock;
            p.clk_m = s.clock_c0_m;
            out.push_back(std::move(p));
        }
    return out;
}

void networkPbPreholdWrite(NetworkRunContext& ctx, NetworkRunTraces& traces,
                           const SyncedEpoch& se, const std::vector<PbPreholdSample>& pre,
                           const NetworkSolutionEpoch& sol, const ChainEpochObs* chain_rec) {
    if (pre.empty() || !traces.pb_prehold_trace.is_open()) return;
    const ChainEpochObs no_record;
    const ChainEpochObs& chain = chain_rec != nullptr ? *chain_rec : no_record;
    // What the hold emitted, by key.
    std::map<std::pair<std::string, std::string>, const NetworkPhaseBias*> emitted;
    for (const NetworkSatSolution& s : sol.sats)
        for (const auto& [signal, npb] : s.phase_bias) emitted[{s.sat, signal}] = &npb;
    // The satellite's place in the chain: its parent edge, or a bridge root.
    std::map<std::pair<std::string, std::string>, const ChainEdgeObs*> parent;
    std::map<std::pair<std::string, std::string>, const ChainComponentObs*> bridged;
    if (chain.armed) {
        for (const ChainEdgeObs& e : chain.edges)
            if (e.sat_is_child) parent[{e.sat, e.signal}] = &e;
        for (const ChainComponentObs& k : chain.comps)
            for (const std::string& b : k.bridged) bridged[{b, k.signal}] = &k;
    }
    for (const PbPreholdSample& p : pre) {
        const auto em = emitted.find({p.sat, p.signal});
        std::string role, comp, r1, attach, depth;
        if (chain.armed) {
            const auto pe = parent.find({p.sat, p.signal});
            const auto br = bridged.find({p.sat, p.signal});
            if (br != bridged.end()) {
                role = "bridged";
                comp = std::to_string(br->second->comp);
                r1 = br->second->r1;
                depth = "0";
            } else if (pe != parent.end()) {
                const ChainEdgeObs& e = *pe->second;
                role = e.station_name == e.r1 ? "root_adj" : "tree";
                comp = std::to_string(e.comp);
                r1 = e.r1;
                attach = e.station_name;
                depth = std::to_string(e.depth);
            } else {
                role = "gated";
            }
        }
        traces.pb_prehold_trace
            << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ',' << p.sat << ','
            << p.signal << ',' << fmt::format("{:.6f}", p.pb_m) << ','
            << fmt::format("{:.6f}", p.sigma_m) << ','
            << (p.has_clk ? fmt::format("{:.6f}", p.clk_m) : std::string()) << ','
            << (p.has_clk ? fmt::format("{:.6f}", p.clk_m - p.pb_m) : std::string()) << ','
            << (em != emitted.end() ? fmt::format("{:.6f}", em->second->bias_m) : std::string())
            << ',' << (em != emitted.end() ? std::to_string(em->second->hold_generation) : std::string())
            << ',' << role << ',' << comp << ',' << r1 << ',' << attach << ',' << depth << '\n';
        ++ctx.counters.cf_pb_prehold_rows;
    }
}

}  // namespace GnssProcessor
