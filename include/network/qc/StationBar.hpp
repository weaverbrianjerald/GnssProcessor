#pragma once
/**
 * @file StationBar.hpp
 * @brief The bar on new integers at a station under a question, by constellation
 *        (@c network.station_verdict_question "closing", "quiet").
 *
 * While a question stands (network/qc/StationQuestion.hpp) the station may stand at a wrong place, and what it decides
 * then is wrong.  The bar keeps it from deciding; what it held before stays under the monitors that release holds.
 *
 * **Whom it bars.**  The constellations that asked (@ref stationAskSystems): the ring fix refuses their new integers with
 * cause "asked", after the fraction test, so the count is not changed by it; a link of theirs that leaves the tree keeps no
 * integer; and, with @c network.station_verdict_question_roles, the station is neither their component's datum receiver
 * nor a host of their satellites while another station can be.  When another constellation asks while the bar stands, or the
 * proof settles at another place that is not taken, the whole station is barred.  At its begin a bar gives back what the
 * barred constellations decided since the station's last ordinary window.
 *
 * **What ends it**, by the key's value, the second with the first:
 *
 * | value | the bar ends |
 * |---|---|
 * | "closing" | when the question is closed |
 * | "quiet" | at a window without a refused link of the barred constellations, and with evidence (@ref stationBarEvidence) |
 *
 * The question and its proof go on after an early end.  At the next window that would ask, the bar begins again.  A bar for
 * a proof that settled elsewhere is ended by the closing alone.
 *
 * **After it the links come back one an epoch** (easing), the most certain first: ten epochs of their own after the bar's
 * end would otherwise give them all back at one.  The datum roles come back with the first ordinary window with evidence,
 * which ends the easing.
 *
 * **While a first proof 2 to 4 cm off stands** (network/qc/StationSecondProof.hpp) the question sets no new bar and widens none, by a later
 * window or by a proof that settles elsewhere, and gives nothing back; the bar that is there stays, with its own ends (event
 * @c sta_bar_spared).  Barred again then, a station waited out its second receiver and a return's bar after it: 154 minutes without a held
 * link, where the first proof had bounded how far off it is on the level.  Not whether an integer is right: at a closing without a proof
 * those decided since the first proof are given back (network/qc/StationQuestion.hpp).
 *
 * **A station that returns** from a removal, or enters at a new place its proof was adopted at, comes back under a bar on
 * the whole station to its first ordinary window with evidence, two hours at the latest.  A question that opens meanwhile
 * takes the bar over, with its own ends.
 *
 * A bar is an event at both edges with the station's identity (tier TOPOLOGY): @c sta_barred, @c sta_bar_widened,
 * @c sta_bar_ended, @c sta_bar_eased.  It is kept in the station memory of a saved state (line SQ).
 */

#include <string>

#include "network/qc/StationAsk.hpp"   // StationAskLinks, StationAskTally, net::StationAskState

namespace GnssProcessor {

/**
 * @brief Whether the open window says anything about the links a bar holds back: of the station's counted links of the
 *        named constellations that were not held in half of the window, at least half came as far as the fraction test in
 *        half of its epochs.  A window in which they were only waiting refuses none and shows nothing.
 * @param tally   The window.
 * @param station The roster index.
 * @param q       The station's question (the constellations named).
 * @return True as well when no such link is left.
 */
bool stationBarEvidence(const StationAskTally& tally, int station, const net::StationAskState& q);

/**
 * @brief Begins a bar at a station with a question, widens the one that stands, or leaves it.
 * @param run     The run (written: the station table, the ring fix's links, the counters, the traces).
 * @param ep      The epoch.
 * @param station The roster index.
 * @param systems The constellations that ask, by letter (unused for "elsewhere": the whole station).
 * @param cause   "question", "again" (a later window while the question stands) or "elsewhere".
 */
void stationBarBegin(NetworkRun& run, const NetworkEpoch& ep, int station, const std::string& systems, const char* cause);

/**
 * @brief Ends a bar, or drops the easing after one.
 * @param run     The run (written: the counters, the traces).
 * @param time    The epoch.
 * @param station The roster index.
 * @param q       The station's question (written: the bar).
 * @param cause   Why, for the event.
 * @param eases   Its links come back one an epoch from here; false where the station is handed to another actor.
 */
void stationBarEnd(NetworkRun& run, const GnssTime& time, int station, net::StationAskState& q, const char* cause, bool eases);

/**
 * @brief Reads a closed window at a station with a bar or an easing: the end by a window with evidence and without a
 *        refused link, of a return's bar and of an easing by an ordinary window with evidence.  Not a window in which the
 *        bar or the easing began.
 * @param run     The run (written: the station table, the counters, the traces).
 * @param ep      The epoch that closed the window.
 * @param station The roster index.
 * @param own     The station's counted links (@ref stationAskCount).
 * @param p       Their probability (@ref stationAskProbability).
 */
void stationBarWindow(NetworkRun& run, const NetworkEpoch& ep, int station, const StationAskLinks& own, double p);

/**
 * @brief Bars a station that returns, wholly, to its first ordinary window with evidence.  Inert without a form that bars.
 * @param run     The run (written: the counters, the traces).
 * @param time    The epoch of the return.
 * @param station The roster index.
 * @param rec     Its verdict record (written: the bar).
 */
void stationBarOfReturn(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec);

}  // namespace GnssProcessor
