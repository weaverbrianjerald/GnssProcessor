#pragma once
/**
 * @file ClockStepMove.hpp
 * @brief The answer to a satellite clock step the network's phase measured: it is applied to the clock itself.
 *
 * The carried clocks of a constellation are held stiff and measured against one satellite, the clock
 * pivot, whose own clock is pinned.  The pivot has no carried clock that could be let go: a step of its
 * clock stands against every other clock at once, the held clocks cannot follow it, and it ends in the
 * pivot's own links, from about a decimetre on as a whole cycle on both bands.  The anchor's test cannot
 * see it either, because it takes out what a constellation's clocks have in common.
 *
 * ## What is done
 *
 * **Every step is read from the stations' phases in the epoch in which it happens**
 * (network/slip/SatelliteStep.hpp), by the stations that were there in the epoch before.  It is large when it
 * is more than its own noise allows at one accepted rate of false steps (@c isClockStep: with a precise a priori from 1 to
 * 3 cm on where ten stations and more see the satellite, from more with fewer, @ref
 * GnssProcessor::kClockStepFalsePerDay "kClockStepFalsePerDay"), and when three quarters of its stations bear it out: a
 * clock steps by the same amount at every station, a move that neighbouring stations share, an earthquake for one, does
 * not.
 *
 * **The pivot.**  Its first large step moves the value it is pinned at, and every reference to its clock with
 * it.  From then on its steps are added up at every epoch, the small ones included, and the value moves again
 * when one is large or when their sum since its last move is more than their noise added up, by the same bar.
 * Once ten epochs have passed without a large step the clock has settled and the value is left alone, at the
 * middle of its level over those epochs if it has had to move again.  Nothing else moves:
 *
 *   - the other clocks stay held, a parked one included, and no clock mark is written for them;
 *   - every carried station state keeps its terms on the pivot about the moved value, so the step reaches
 *     no ambiguity, zenith delay, position or receiver bias;
 *   - the datum plan pins a standing pivot at its moved value (@ref GnssProcessor::pinMovedPivots
 *     "pinMovedPivots").
 *
 * Why every step for a while, and not the large ones alone: a clock that turns restless goes and comes back, its
 * larger steps are the only ones that stand out, and their sum is a walk the clock never made.  Why not for
 * longer: the readings lean to one side, by up to a millimetre an epoch and for hours, with the wet delays of the
 * stations that see the satellite rise and set, and added up over hours they walk away by decimetres.  A
 * clock whose restless steps have become its ordinary ones is left alone: held clocks bear a pivot that goes
 * and comes back; what they do not bear is a step that stays.
 *
 * **Any other satellite that the slip layer names** (@c EpochEvents::Slip::sat_clock_step: the pooled clock event
 * rule, or network.clock_anchor_step_release, which names every large step).  Its clock is let go for the step
 * anyhow; now the carried value and every reference to the clock move by it first, so the solve starts from where
 * the clock is.  At a change of pivot the incoming satellite's named step is therefore in the level every clock
 * is re-expressed by; with network.handover_stransform_dense the outgoing pivot joins the carried clocks at its
 * moved value (the diagonal form does not carry it at all).
 *
 * **The users.**  A clock that steps does so in their phases too, and a change of the a priori product cancels in
 * what they apply, so neither breaks an ambiguity.  The emitter would read such a move as a step of the
 * satellite's phase biases, from about 3 cm on, and declare it; when a value moves it is told the clock's own steps
 * behind the move (@c NetworkSatSolution::record_step_m) and reads across them.  The rest it declares from its own
 * bars on: a move to the middle of a level, and a step that was read late, after an outage, which the users' phases
 * took at an epoch that was emitted without it.  Nor is a clock mark written for a clock that is let go at its moved
 * value and told: in the reference files it would step the satellite's phases as well.
 *
 * **Outages.**  The steps are applied in the carry before the epoch's rows are built, so an epoch that ends early
 * keeps them.  Each satellite is read from its own last reading on, by the stations whose phase differences run from
 * that epoch.  A held one that fewer than five stations read stays where it is; when five that were away since then are
 * back in one epoch, they tell what it did meanwhile.  If they come back one after another, or after more than the
 * anchor's longest gap (network.clock_anchor_max_gap_s), it is read on from the last epoch and what it did is lost, which
 * the run's end counts for the pivots.  A late reading of a pivot is left, too, when the other clocks were loose in an
 * epoch it runs over, after a change of pivot for one: they have taken what the pivot did.  Nor is a step read across a stop of the whole network longer than that gap: every
 * clock has been let go by then, and the phases have changed by more than the clocks, by whole cycles of their wind-up
 * for instance.
 *
 * ## Where it applies
 *
 * It is a part of the temporal clock anchor (@c network.clock_temporal_anchor) and has no key of its own.  It is at
 * work wherever a step can be read, the moved value can be kept and nothing else answers the same step
 * (@ref GnssProcessor::clockStepMoveOffReason "clockStepMoveOffReason"); a run with held clocks in which it is not
 * names the reason at its end.  Until a satellite takes a large step nothing changes.
 *
 * What it does not cover: a late reading over an epoch in which up to half of a constellation's clocks were loose (those have
 * taken the pivot's step, and the pivot takes it again), another satellite's step that nothing names, a step within its noise or of a satellite
 * read by fewer than five stations, one at a satellite's first reading or while the satellite itself is away,
 * one common to a constellation, and a slow drift of the pivot against its a priori.  The size of a step is not on
 * the wire: at a change of pivot in the same epoch or the next, a user's own test of that change still restarts the
 * satellite's ambiguities.  What it cannot tell from a
 * clock is a move that all the network's stations share, unless their own moves are read first
 * (network.station_open_move).
 */

#include "network/solve/Sbasis.hpp"     // NetworkSbasis::Plan
#include "network/state/Entities.hpp"   // net::ConstellationTable

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

class GnssConfig;
struct NetworkCarryState;
struct NetworkEpoch;
struct NetworkRun;
class NetworkEstimator;

/// Epochs without a large step after which a followed pivot's clock has settled, and the epochs its level before a step is read from.
inline constexpr std::size_t kPivotSettledEpochs = 10;

/**
 * @brief Why a run does not apply measured clock steps to its clocks.
 *
 * They need held clocks; the exact coupling update (network.carry_coupling_exact_update), with whose stash the value
 * a pivot is pinned at is kept; and the IF-TD detectors, with a setting that lets their gradients outlive a step over
 * the slip threshold.  They stay out where something else answers the same step (network.apriori_source brdc_rts,
 * network.apriori_clock_track) and where the moved value would be lost or carried on wrongly
 * (network.handover_stransform_before_rows, network.emit_pb_hold).  A saved state holds it (network/state/ClockStepMemory.hpp).
 * @param config The run's configuration, loaded.
 * @return The reason in words; nullptr where the steps are applied (@c NetworkKnobs::cta_step_move).
 */
const char* clockStepMoveOffReason(const GnssConfig& config);

/**
 * @brief Move every reference to one satellite's clock by minus a step.
 * @param[in,out] carry    The run's carry.
 * @param[in,out] entities The run's entity tables.
 * @param sat  The satellite.
 * @param step The step (m, in the sense of the measured range).
 * @return The number of references moved; 0 when no clock of the satellite is kept yet.
 */
long long moveSatelliteClock(NetworkCarryState& carry, net::NetworkEntities& entities, const std::string& sat, double step);

/**
 * @brief @ref moveSatelliteClock for several satellites, in one walk over the carry.
 * @param[in,out] carry    The run's carry.
 * @param[in,out] entities The run's entity tables.
 * @param steps Satellite to its step (m, in the sense of the measured range).
 * @return Satellite to the number of references moved.
 */
std::map<std::string, long long> moveSatelliteClocks(NetworkCarryState& carry, net::NetworkEntities& entities,
                                                     const std::map<std::string, double>& steps);

/**
 * @brief Apply this epoch's measured satellite clock steps to the clocks they belong to.
 *
 * Called once an epoch, after the slip scan has read the steps and before the fold decision, the
 * coupling rows' inputs and the station rows read the carry.  A step is in the sense of the measured
 * range, and a clock enters the range with the opposite sign (@c kSatClockPartial), so every reference
 * to the satellite's clock moves by minus the step: those of the carry's site list
 * (@ref GnssProcessor::ephCutoverShiftCarry "ephCutoverShiftCarry", one clock by a known amount), and the level
 * monitor's baseline, which that list does not hold.
 *
 * A satellite whose clock @c network.clock_anchor_follow has moved in this epoch (network/solve/ClockFollow.hpp) is left alone here, and
 * a pivot's level begins anew after it.
 *
 * Gate: @c NetworkKnobs::cta_step_move (@ref clockStepMoveOffReason); off, nothing is touched.  On, only the pivots'
 * levels are kept until a satellite takes a large step.
 * @param run The run (written: the satellites' clock references in the carry, their @c clock_stepped_m and
 *            @c clock_read_s, the constellations' @c pivot_level, @c clock_steps_s, the counters @c cta_step_move_*, an
 *            event row for each move of a value,
 *            each step its stations do not bear out or whose clock is not kept yet, and each following that ends).
 * @param ep  The epoch (read: its time and clock, @c events.slip.sat_step_seen and @c sat_clock_step).
 */
void networkClockStepMove(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Pin a standing clock pivot at the value it was pinned at last, moved by its steps since.
 *
 * @ref GnssProcessor::NetworkSbasis::buildSharedDatum "buildSharedDatum" pins every pivot at 0, which is
 * its value until its clock steps.  A satellite that has just taken over stays at 0: the change of pivot
 * re-expresses the constellation's clocks by its level.
 * @param entities  The run's entity tables (read: the constellations' @c cxu_pivot, the last pinned pivot
 *                  and its value).
 * @param est       The estimator (read: the clock columns).
 * @param[in,out] plan The epoch's datum plan; only the value of a pivot's pin is written.
 * @return The number of pins that are not at 0.
 */
int pinMovedPivots(const net::NetworkEntities& entities, const NetworkEstimator& est,
                   NetworkSbasis::Plan& plan);

/**
 * @brief Drop the recorded pinned pivots before the stash writes this epoch's (@c cxu_pivot).
 *
 * With @p keep_absent the record of a constellation without a registered clock this epoch stays when its pivot stands
 * elsewhere than at 0: its parked clocks and the stations' terms still stand against that value, and the same pivot takes
 * its role up again when the constellation returns.  A record at 0 is dropped as without it, so that until a pivot steps
 * the readers of the record find what they would find in a run that does not apply steps.
 * @param rows The run's constellation rows (written: @c cxu_pivot).
 * @param registered_clock_sats This epoch's registered satellite clocks.
 * @param keep_absent Whether a pivot can stand elsewhere than at 0 (@c NetworkKnobs::cta_step_move).
 */
void dropStashedClockPivots(net::ConstellationTable& rows,
                            const std::vector<std::string>& registered_clock_sats, bool keep_absent);

}  // namespace GnssProcessor
