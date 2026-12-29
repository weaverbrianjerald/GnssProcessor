#pragma once
/**
 * @file StationQuestion.hpp
 * @brief A question to a station that stays in, answered by the return's own proof beside the network
 *        (@c network.station_verdict_question).
 *
 * Rule K of the station verdict (network/qc/StationVerdict.hpp) takes a station out when many of its links are refused
 * for their fraction.  The count sees that something is wrong and not what.  With this key on, rule K takes nobody out.
 * The count asks, by constellation (network/qc/StationAsk.hpp: @ref stationAskWindow, @ref stationAskCount; pairs only, a
 * satellite that most other stations refuse left out), the station gives back the integers it decided since its last
 * ordinary window, and what proves a station's return proves its place here, while the station stays in: a still receiver
 * of its own with the settle test's five bars (@ref stationUserProofStep) and, when armed, the place test
 * (@c network.station_verdict_place_test).
 *
 * **How a proof ends** (@ref stationQuestionProofRead):
 *
 * | the proof | the question | the station |
 * |---|---|---|
 * | settles at the held place | closed | stays in |
 * | settles at another place, taken | closed | the return's adoption (@ref stationReturnAdopt): new held coordinate, its integers given back, a cold entry at the next epoch |
 * | settles at another place, not taken by the place test | stands | stays in, the proof goes on |
 * | is not settled after @ref StationUserRule::kSettleLimitS | stands | stays in, a new proof begins |
 *
 * No station goes out for want of an answer.  Taken or not is the return's own rule, unchanged: past the floors of "moved"
 * (@ref stationUserMoveOf), and under 4 cm only on the place test's word.
 *
 * **One actor at a time**, as for @c network.station_verdict_ask: an out edge of another rule or of the operator ends the
 * question, and so does an earthquake opening.  A network-wide gap does not: the question stands, its proof begins again,
 * for the gap says nothing about the station.
 *
 * After a closing at the held place a new question within @ref StationAskRule::kAgainS needs a less probable count, and
 * the search for a wrong first link runs, both as after "not moved" (network/qc/StationAsk.hpp).
 *
 * **The bar** on new integers and datum roles while the question stands is network/qc/StationBar.hpp: the form "proof" sets
 * none, "closing", "quiet" and "near" bar the constellations that asked and name what ends it.
 *
 * Edges, events of @c network.trace_topology with the station's identity: @c sta_asked and @c sta_ask_ended
 * (network/qc/StationAsk.cpp), the bar's own, @c sta_question_proof (a proof begun, or its receiver failed), @c sta_question_elsewhere,
 * @c sta_question_again (cause limit or network_gap), @c sta_question_closed, @c sta_adopted; measure only:
 * @c sta_question_window (a closed window's offset, sigma, ratios and failing bars) and @c sta_question_near (the receiver
 * came to exclude a place 20 cm off, or no longer does).
 *
 * A restart from a saved state keeps the question (station memory, line SQ) and begins its proof again.
 *
 * Off (the default) nothing is read or written: every output to the byte.
 */

#include <optional>
#include <string>
#include <vector>

#include "network/qc/StationAskState.hpp"   // StationQuestionForm

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;
struct ConsumerSatRow;             // realtime/ConsumerSatTrace.hpp
struct StationReturnCheckSinks;    // network/qc/StationReturnChecks.hpp
struct StationUser;                // network/qc/StationReturn.hpp
struct StationUserEpoch;

/**
 * @brief The configured form by name.
 * @param name "off", "proof", "closing", "quiet" or "near".
 * @return The form, or nothing for another name.
 */
std::optional<StationQuestionForm> stationQuestionFormOf(const std::string& name);

/// @param f A form.
/// @return Its name in the configuration.
const char* stationQuestionFormName(StationQuestionForm f);

/// What an epoch of its proof says to a question.
enum class StationProofWord {
    Open,        ///< Not settled, or settled elsewhere and said already: the proof goes on.
    Held,        ///< Settled at the held place.
    Adopt,       ///< Settled at another place, and taken.
    Elsewhere,   ///< Settled at another place, not taken: said at the first epoch of it, the proof goes on.
};

/**
 * @brief Steps a question's proof by one epoch with a solution and reads it.
 * @param sinks      The counters, the traces and the epoch of the place test.
 * @param name       The station.
 * @param u          Its still receiver (written: the proof, its place readings, that it stands elsewhere).
 * @param e          The receiver's epoch.
 * @param rows       The engine's rows of the epoch (@c RealTimeEngine::consumerSatRows), for the place test.
 * @param place_test @c network.station_verdict_place_test.
 * @return The word.
 */
StationProofWord stationQuestionProofRead(const StationReturnCheckSinks& sinks, const std::string& name, StationUser& u,
                                          const StationUserEpoch& e, const std::vector<ConsumerSatRow>& rows,
                                          bool place_test);

/**
 * @brief Whether a question's proof has run for @ref StationUserRule::kSettleLimitS without settling.
 * @param u     The receiver (its start).
 * @param now_s The epoch (continuous GPS seconds).
 */
bool stationQuestionProofOver(const StationUser& u, double now_s);

/**
 * @brief The questions that stand, at one epoch: each station's still receiver steps with the station's observations on
 *        this epoch's products; the proof's word closes the question, adopts a new place, or lets it stand.  Runs after
 *        the verdict's step, beside @ref networkStationAsk.  Gated on @c ctx.knobs.station_question.
 * @param run The run (written: the station table, the held coordinates at an adoption, the receivers, the ring fix's links
 *            of an adopted station, the counters, the traces).
 * @param ep  The epoch, read: se, prep.sol, clock.
 */
void networkStationQuestion(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end readout of the questions and their proofs (standing invariant 4).
 * @param v The run-end view.
 * @return 0.
 */
int networkStationQuestionRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
