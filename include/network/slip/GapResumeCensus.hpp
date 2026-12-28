#pragma once
/**
 * @file GapResumeCensus.hpp
 * @brief The arc-resumption bridge census of one network epoch.
 *
 * Instrumentation only: nothing it writes changes a decision.  Of the arcs that came back
 * after a tracking break (SlipQcChannel::epoch.resumptions, collected by the PASS-A gap
 * instrument), it classifies each (station, satellite, signal) arc as re-entering on state
 * that bridged the break (the phase-leveling carry within network.phase_leveling_max_gap_s,
 * or a carried DD chord under network.carry_invariant), the harmful case when the raw level
 * shifted, or as a fresh float; a slip-funnel or freed arc is never bridged.  Counts land in
 * SlipQcChannel::counters (gap_{shifted,clean,unmeas}_{bridged,fresh}) and one T0_gap
 * arc_resume event per arc.
 *
 * Position: after the slip drains (the funnel is complete) and before
 * networkBuildCarryDdPriors re-keys the carry (carriedChordValue, the satellites' carry_vertex and the channels'
 * group_id, network/state/Entities.hpp, still describe the state the arc returns to).  group_id is read with
 * net::get, never net::put: minting a group id here would corrupt the driver's stable keying.
 * Armed by the gap instrument or by network.cycle_slip.gap_reentry_relevel
 * (SlipQcParams::collectsResumptions), its first line.
 *
 * The body was cut from the driver text of main 7141240 by scripts/nom_ep2_cut.py and has changed since
 * (scripts/nom_ep2_verify.py checks the commit of the cut only).
 */

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;

/**
 * @brief Classifies this epoch's arc resumptions as bridged or fresh (measure-only).
 *
 * @param run The run: reads the slip-QC channel's resumptions and parameters, the leveling
 *            carry, the DD-carry driver's chords and keying; writes the slip-QC counters and
 *            the events.
 * @param ep  The epoch, read: se (the event time), funnel.carry_slipped_ambs, events.slip.relevel, clock.pl_now_s.
 */
void networkGapResumeCensus(NetworkRun& run, const NetworkEpoch& ep);

} // namespace GnssProcessor
