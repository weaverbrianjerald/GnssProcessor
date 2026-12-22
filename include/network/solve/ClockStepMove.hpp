#pragma once
/**
 * @file ClockStepMove.hpp
 * @brief A satellite clock step the network's phase measured, applied to the clock itself
 *        (@c network.clock_anchor_step_move).
 *
 * The carried clocks of a constellation are held stiff and measured against one satellite, the clock
 * pivot, whose own clock is pinned.  The slip layer names a step of a satellite's clock in the epoch in
 * which it happens, with its size read from the stations' phases
 * (@c EpochEvents::Slip::sat_clock_step).  A held clock with such an event is let go and finds its new
 * level in the solve.  The pivot has no carried clock that could be let go: its step stands against every
 * other clock at once, the held clocks cannot follow it, and it ends in the pivot's own links, from
 * about a decimetre on as a whole cycle on both bands.  The anchor's test cannot see it either, because it
 * takes out what a constellation's clocks have in common.
 *
 * With the key the measured step is applied where the clock is kept: the value the pivot is pinned at, or
 * the carried value of any other satellite, in every reference to it that the carry holds.  Nothing else
 * moves:
 *
 *   - the other clocks stay held, a parked one included, and no clock mark is written for them;
 *   - every carried station state keeps its terms on the pivot about the moved value, so the step reaches
 *     no ambiguity, zenith delay, position or receiver bias;
 *   - the datum plan pins a standing pivot at the moved value (@ref GnssProcessor::pinMovedPivots
 *     "pinMovedPivots"), from then on until another satellite takes over;
 *   - a change of pivot re-expresses every clock by the incoming pivot's level, which has its own step in
 *     it; with network.handover_stransform_dense the outgoing pivot joins the carried clocks at its moved
 *     value (the diagonal form does not carry it at all).
 *
 * A carried clock with an event is let go besides, as without the key.
 *
 * The step is applied in the carry before the epoch's rows are built, so an epoch that ends early keeps
 * it: the next one starts from the moved value.  It is applied once: a station that comes back from an
 * absence reads every step since it left, so a step read mostly by such stations is not applied
 * (@c cta_step_move_late).
 *
 * What it does not cover: a step no source reads (under the slip layer's threshold, or seen by too few
 * stations), a step common to a constellation, and a pivot whose clock wanders in many small steps, of
 * which only the larger ones are named.
 */

#include "network/solve/Sbasis.hpp"     // NetworkSbasis::Plan
#include "network/state/Entities.hpp"   // net::ConstellationTable

#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkEpoch;
struct NetworkRun;
class NetworkEstimator;

/**
 * @brief Apply this epoch's measured satellite clock steps to the clocks they belong to.
 *
 * Called once an epoch, after the slip scan has named the steps and before the fold decision, the
 * coupling rows' inputs and the station rows read the carry.  A step is in the sense of the measured
 * range, and a clock enters the range with the opposite sign (@c kSatClockPartial), so every reference
 * to the satellite's clock moves by minus the step: those of the carry's site list
 * (@ref GnssProcessor::ephCutoverShiftCarry "ephCutoverShiftCarry", one clock by a known amount), and the
 * terms of the stations' carried positions and the level monitor's baseline, which that list does not
 * hold.
 *
 * Gate: @c network.clock_anchor_step_move; off, or without an event, nothing is touched.
 * @param run The run (written: the satellite's clock references in the carry, the counters
 *            @c cta_step_move_*, one event row a step).
 * @param ep  The epoch (read: its time, @c events.slip.sat_clock_step and which stations see the
 *            satellite).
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
 * With @p keep_absent the record of a constellation without a registered clock this epoch stays: its
 * parked clocks and the stations' terms still stand against that value, and the same pivot takes its
 * role up again when the constellation returns.  Without it every record is dropped, which is the same
 * as long as every pivot stands at 0.
 * @param rows The run's constellation rows (written: @c cxu_pivot).
 * @param registered_clock_sats This epoch's registered satellite clocks.
 * @param keep_absent @c network.clock_anchor_step_move.
 */
void dropStashedClockPivots(net::ConstellationTable& rows,
                            const std::vector<std::string>& registered_clock_sats, bool keep_absent);

}  // namespace GnssProcessor
