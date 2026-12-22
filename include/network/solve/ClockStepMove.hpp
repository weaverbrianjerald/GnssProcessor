#pragma once
/**
 * @file ClockStepMove.hpp
 * @brief A satellite clock step the network's phase measured, applied to the clock itself
 *        (@c network.clock_anchor_step_move).
 *
 * The carried clocks of a constellation are held stiff and measured against one satellite, the clock
 * pivot, whose own clock is pinned.  A step of a satellite's clock is read from the stations' phases in the
 * epoch in which it happens.  A held clock with such an event is let go and finds its new level in the
 * solve.  The pivot has no carried clock that could be let go: its step stands against every other clock at
 * once, the held clocks cannot follow it, and it ends in the pivot's own links, from about a decimetre on as
 * a whole cycle on both bands.  The anchor's test cannot see it either, because it takes out what a
 * constellation's clocks have in common.
 *
 * ## What the key does
 *
 * **A pivot is followed** from its first step that is large against its own ordinary steps
 * (network/slip/SatelliteStep.hpp: beyond the larger of a floor and a multiple of what this clock does
 * anyway).  From then on its measured steps are added up at every epoch, the small ones included, and the value
 * it is pinned at moves with its clock whenever that has gone the floor from it.  The following ends when
 * another satellite takes over, and when the clock has been quiet for the whole of its history of steps (sixty
 * epochs); a later large step starts it again.  Nothing else moves:
 *
 *   - the other clocks stay held, a parked one included, and no clock mark is written for them;
 *   - every carried station state keeps its terms on the pivot about the moved value, so the step reaches
 *     no ambiguity, zenith delay, position or receiver bias;
 *   - the datum plan pins a standing pivot at its moved value (@ref GnssProcessor::pinMovedPivots
 *     "pinMovedPivots").
 *
 * Every step from there on, and not the large ones alone: a clock that jitters goes and comes back, its
 * larger steps are the only ones that stand out, and their sum is a walk the clock never made (a metre in
 * eighty minutes for a real one).  Not for ever: the readings of a quiet clock are noise of two millimetres,
 * which adds up to a few centimetres in hours.  And not a clock that has jittered all along: held clocks bear
 * a pivot that goes and comes back; what they do not bear is a step that stays.
 *
 * **Another satellite's large step**, or one the slip layer names (@c EpochEvents::Slip::sat_clock_step), moves
 * its carried value.  A named one lets the clock go besides, as without the key; one that is not named leaves it
 * held, at the moved value, where the anchor's test still judges it.  At a change of pivot the incoming
 * satellite's step is therefore in the level every clock is re-expressed by; with
 * network.handover_stransform_dense the outgoing pivot joins the carried clocks at its moved value (the diagonal
 * form does not carry it at all).
 *
 * The steps are applied in the carry before the epoch's rows are built, so an epoch that ends early keeps
 * them.  Each is applied once: a station that comes back from an absence reads every step since it left, so a
 * reading whose stations mostly start from before the last one applied is left (@c cta_step_move_late).
 *
 * **A clock steps by the same amount at every station.**  A reading beyond the bar that fewer than three quarters
 * of the satellite's stations bear out is a move that neighbouring stations share, an earthquake for one, and is
 * left (@c cta_step_move_split); a named one is then let go only, as without the key.
 *
 * What it does not cover: a step under the floor or of a satellite read by fewer than five stations, one in a
 * satellite's first ten epochs, one common to a constellation, and a slow drift of the pivot against its a
 * priori.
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
 * Called once an epoch, after the slip scan has read the steps and before the fold decision, the
 * coupling rows' inputs and the station rows read the carry.  A step is in the sense of the measured
 * range, and a clock enters the range with the opposite sign (@c kSatClockPartial), so every reference
 * to the satellite's clock moves by minus the step: those of the carry's site list
 * (@ref GnssProcessor::ephCutoverShiftCarry "ephCutoverShiftCarry", one clock by a known amount), and the
 * terms of the stations' carried positions and the level monitor's baseline, which that list does not
 * hold.
 *
 * Gate: @c network.clock_anchor_step_move; off, nothing is touched.  On, nothing is touched until a satellite
 * takes a large step or one is named.
 * @param run The run (written: the satellites' clock references in the carry, the constellations'
 *            @c pivot_followed, the satellites' @c clock_step_used_s, the counters @c cta_step_move_*, an event
 *            row for each move of a value, each step left out and each following that ends quiet).
 * @param ep  The epoch (read: its time, @c events.slip.sat_step_seen and @c sat_clock_step).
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
