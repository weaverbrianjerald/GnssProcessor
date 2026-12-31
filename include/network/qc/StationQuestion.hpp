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
 * | settles at the held place | closed | stays in; refused again after such a closing, it begins afresh |
 * | settles at another place, taken | closed | goes out with that proof written down; adopted when a second receiver agrees (network/qc/StationSecondProof.hpp) |
 * | not settled yet, its integers held, far from the held place (@ref stationQuestionFar) | closed | goes out; a new receiver proves its place there |
 * | moves by more than it states, for the second time in one question | closed | goes out; its place is proved there |
 * | settles at another place, not taken by the place test | stands | stays in, the proof goes on |
 * | has stood 2 to 4 cm off for half an hour, the first of the question | stands | stays in, a second receiver begins |
 * | has stood there for half an hour too, the second one | closed | adopted at the mean of the two: it stays in and begins cold |
 * | the same, the mean of the two within 2 cm | closed | stays in at its held place |
 * | has stood for half an hour at a third place | closed | stays in at its held place |
 * | is not settled after @ref StationUserRule::kSettleLimitS, its receiver holding its integers | stands | stays in, the proof goes on once for as long again |
 * | is not settled then, or its receiver holds none | stands | stays in, a new proof begins |
 * | none of these @ref kStationQuestionLimitS after the question, a second one standing with the first for two windows | closed | adopted, as above |
 * | none of these @ref kStationQuestionLimitS after the question | closed | stays in at its held place |
 *
 * **2 to 4 cm off a question has an end too.**  A station that had moved by 3 cm was read by the place test 16 times in a day and never named;
 * its proof said "elsewhere", barred every link, and began again to the day's end.  What one epoch cannot say a second receiver can
 * (network/qc/StationSecondProof.hpp, @ref stationQuestionNear).  Not a first one alone, nor at once: stations at rest stand there too, 14
 * times on file, eleven of them for no more than 25 minutes.  The station stays in, since one at rest would lose hours by going
 * out, and only the question's own bar holds.  The limit of four hours holds for every question, however far off its receiver stands.
 *
 * **A closing without a proof is remembered** (@ref stationQuestionCloseUnproven): four hours over, two places, or a mean within 2 cm.  A
 * station refused again within the wait is then asked in full.  The fresh start at once states the settle test's 3 mm for its place, because
 * a proof settled there minutes ago; here none did.  Its second such closing begins it afresh at the floors of "moved".
 *  From 4 cm on, or at the place test's word, everything is as it was.
 *
 * **What was decided shortly before is let go** (with a bar): the integers since the last ordinary window in the constellations that
 * asked, and those of the last hour (@ref kStationQuestionYoungS) in every one.  A fault of the station's data makes wrong integers
 * before enough links are refused for a question; kept, they stood while the station proved its place, and after.  At a closing at the
 * held place those decided while the question stood are let go as well (event @c sta_links_again) and decided again, in the constellations
 * the bar never held back: a held-back one got new integers only after a window without a refused link, the others all along, and
 * the closing says that the place is right, not that these integers are.  At 21 known led stations the 8 wrong ones of 130 were all of
 * such a constellation.  Which was held back crosses a restart; where a state was saved without it, every one is let go.
 *
 * **A datum receiver that asks goes out** (with a bar that gives up datum roles, @c network.station_verdict_question_roles).
 * The rest of its constellation is read against it, so its role and its data leave the solve together, by the verdict's out
 * edge, and the return proves its place (network/qc/StationReturn.hpp).  A station that lost the role and stayed in had every link
 * of the constellation opened at once: its code stood tens of metres off, and the satellites it carried shifted for the whole
 * network.  A station under a question is elected nobody's datum receiver (solve/ChainDatum.cpp).
 *
 * A receiver that holds its integers lacks time and nothing else: its stated sigma falls with every epoch, and a new proof
 * would begin without them.  One that holds none may hang on a wrong satellite or a wrong integer, and begins anew.
 *
 * **Far is an answer** (with a bar).  A receiver that holds its integers more than @ref kStationQuestionFarM across from the held
 * place, by @ref kStationQuestionFarSigmas of its stated sigmas, has said that the coordinate is wrong before it has settled where
 * the station is.  Kept in for the rest of the proof, the wrong coordinate drew the satellites' levels along for hours.  From this
 * distance on a settled proof is taken without the place test, so the word anticipates the proof and overrules nothing.  It counts
 * only while the receiver's phases fit it, by the settle test's own bar (@ref StationUserRule::kVarPhaseMax; before the bar's six windows
 * are full it is not asked), and while the estimate stands still, and a receiver that drifts is replaced before it says a word
 * (network/qc/StationSecondProof.hpp).
 *
 * **A station that was opened is read from where the network carries it** (@ref stationCarriedPlace; with
 * @c network.station_open_move_field, whose field opens many stations at once).  An opening lets the coordinate go: the station's move
 * is carried as an offset from the held coordinate, which itself stays where it was.  Read from there, two stations the network
 * had followed to 1 and 3 mm were "far" by 40 and 54 mm and went out.  "Far" and "settled away" are said against the carried place, in
 * the root sum of squares of
 * the receiver's sigma and the network's: a place the network does not know yet, and says so, is no wrong coordinate held in the solve.
 * A station out is read from its held coordinate, as ever: two receivers have to agree on the place there, whatever the network
 * carried.  Such a station does not begin afresh, which would put it back to the held coordinate.
 *
 * **The proof after "far" begins with a new receiver**, as after every other out edge.  The receiver that said "far" was begun
 * at the question, so inside whatever made the station's links refused.  Where that was a fault of the station's code and not
 * its place, it took wrong integers, kept them when the fault was over, and settled or stalled at a wrong place.  A station that did
 * move is adopted later by the minutes from its question to the word, and gives nothing else up: it is out from the same epoch.
 *
 * **Refused again at a place found right, a station begins afresh** (@ref stationQuestionBeginAfresh).  Its coordinate is not the
 * cause, so the cause may be what the solve carries of it.  Left as it was, a station was asked again five minutes after each of three
 * closings and held one link for three hours.  Not at the first closing: most stations go on well after it, and a fresh start costs
 * an hour of links.  When, by the bar's own word:
 * - **at once, at the asking,** when its last question closed with a proof, the station's links still come back from the bar that stood
 * at the closing
 *   (@ref net::StationAskState::easesSince), so without an ordinary window since its place was proved, and none of them holds once it has
 *   given back what a question takes.  No second question, and nothing to lose.  A station that still held links lost them for an
 *   hour and more: 11 and 8 of them at two stations of the observed days, which held on through a question;
 * - **at the second closing,** when it was asked within @ref StationAskRule::kAgainS of the first and its bar still stands.  A station
 *   whose bar has ended has its links in order and keeps them;
 * - **once in a row of questions,** each asked within the wait after the one before: a cause that outlives a fresh start (codes
 *   that go on pointing elsewhere) is not cured by another, and each costs half the station's links.
 *
 * It gives back every integer, its carries and its chain memory are dropped at the next epoch
 * (@ref networkStationVerdictColdReturn), it gets new integers under the bar of a return and is nobody's datum receiver for an hour.
 * It has not been out: a later naming is read as a first one.
 *
 * **A bound on receivers that move** (@ref kStationQuestionReceivers).  Two in a row have not said "at its place", and the station would
 * go on with its links barred and its data in the solve: it goes out, and two proofs guard what follows.
 *
 * No station goes out for want of time: a proof that begins again for the second time says so in its event, and what the
 * question withholds meanwhile rests on the last ten minutes' refusals and not on its age (network/qc/StationBar.hpp).  Taken or not is
 * the return's own rule, unchanged: past the floors of "moved"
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
 * none, "closing" and "quiet" bar the constellations that asked and name what ends it.
 *
 * Edges, events of @c network.trace_topology with the station's identity: @c sta_asked and @c sta_ask_ended
 * (network/qc/StationAsk.cpp), the bar's own, @c sta_question_proof (a proof begun, or its receiver failed), @c sta_question_elsewhere,
 * @c sta_second_proof (2 to 4 cm off: "prove", "agrees", "differs"), @c sta_question_limit,
 * @c sta_question_extended (a proof goes on past the limit), @c sta_question_again (cause limit, network_gap, moved or second_proof),
 * @c sta_question_closed, @c sta_fresh_start, @c sta_out (a datum receiver that asks, a station far from its place or settled away from
 * it), and those of
 * the second proof; measure only: @c sta_question_window (a closed window's offset, sigma, ratios and
 * failing bars).
 *
 * A restart from a saved state keeps the question (station memory, line SQ) and begins its proof again, with the whole limit
 * and its one extension: both count the time of a receiver, and this one starts cold.
 *
 * Off (the default) nothing is read or written: every output to the byte.
 */

#include <Eigen/Dense>

#include <optional>
#include <string>
#include <vector>

#include "network/qc/StationAskState.hpp"      // StationQuestionForm
#include "network/qc/StationReturnChecks.hpp"   // kStationPlaceAskedUnderM

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;
struct NetworkRunContext;
struct ConsumerSatRow;             // realtime/ConsumerSatTrace.hpp
struct StationReturnCheckSinks;    // network/qc/StationReturnChecks.hpp
struct StationUser;                // network/qc/StationReturn.hpp
struct StationUserEpoch;
struct StationUserProof;
struct GnssTime;                  // math/TimeUtils.hpp
namespace net { struct StationVerdictRecord; }   // network/state/Entities.hpp

/**
 * @brief The configured form by name.
 * @param name "off", "proof", "closing" or "quiet".
 * @return The form, or nothing for another name.
 */
std::optional<StationQuestionForm> stationQuestionFormOf(const std::string& name);

/// @param f A form.
/// @return Its name in the configuration.
const char* stationQuestionFormName(StationQuestionForm f);

/// Where the network carries a station, from its held coordinate.
struct StationCarriedPlace {
    Eigen::Vector3d enu{Eigen::Vector3d::Zero()};         ///< East, north, up (m).
    Eigen::Vector3d sigma_enu{Eigen::Vector3d::Zero()};   ///< Its stated sigma (m).
};

/**
 * @brief The place a question reads its station from in place of the held coordinate.
 * @param ctx     The run's context (the knob of the smooth field, the station's carried position).
 * @param station The roster index.
 * @return Where the network carries a station whose opening has ended with it in the solve; nothing for a station never opened, while
 *         an opening stands, without a carried east and north, and with @c network.station_open_move_field off.  Nothing for a station born
 *         again since its opening: it came back about a proven coordinate, which is the held one now.  Nothing too for a station that
 *         went back to its old place at a give-back (network/slip/StationMovePlace.hpp), where that place is the held coordinate within the
 *         floors of "moved" (@ref stationPastMovedFloors).
 */
std::optional<StationCarriedPlace> stationCarriedPlace(const NetworkRunContext& ctx, int station);

/// Receivers a question may drop for moving by more than they state: with this many the station goes out.
inline constexpr int kStationQuestionReceivers = 2;

/// Why a question's own receivers take its station out.
enum class StationQuestionLeaves {
    Far,           ///< A receiver stands far from the held place (@ref stationQuestionFar).
    SettledAway,   ///< One has settled at another place: the first of the two proofs.
    NoWitness,     ///< The second one was dropped for moving by more than it states.
};

/// What an epoch of its proof says to a question.
enum class StationProofWord {
    Open,        ///< Not settled, or settled elsewhere and said already: the proof goes on.
    Held,        ///< Settled at the held place.
    Adopt,       ///< Settled at another place, and taken: the first of the two proofs an adoption needs.
    Moved,       ///< Settled at another place while the estimate still moves: the receiver is dropped (network/qc/StationSecondProof.hpp).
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
 * @brief Whether a question's proof has reached its limit without settling: @ref StationUserRule::kSettleLimitS after its
 *        begin, and the extension it was given.
 * @param u     The receiver (its start, its extension).
 * @param now_s The epoch (continuous GPS seconds).
 */
bool stationQuestionProofOver(const StationUser& u, double now_s);

/**
 * @brief Whether a question's proof at its limit may go on: once, for @ref StationUserRule::kSettleLimitS more, while its
 *        receiver holds its integers (the settle test's bar "hold": held pairs at each of the last
 *        @ref StationUserRule::kHoldEpochs epochs) and has had a solution within @ref kStationQuestionFreshS.
 * @param u     The receiver (its proof, its last epoch, the extension it was given).
 * @param now_s The epoch (continuous GPS seconds).
 */
bool stationQuestionProofMayGoOn(const StationUser& u, double now_s);

/**
 * @brief At its limit a question's proof goes on once when it may (@ref stationQuestionProofMayGoOn): written, reported, counted.
 *        For a question that stands and for the proof of a station that a question's "far" took out.
 * @param run     The run (written: the counters, the report, the traces).
 * @param time    The epoch.
 * @param name    The station.
 * @param u       The receiver (written: its extension).
 * @param minutes Minutes since the question, or since the receiver's start where the station is out.
 * @return Whether it goes on.
 */
bool stationQuestionProofExtend(NetworkRun& run, const GnssTime& time, const std::string& name, StationUser& u, double minutes);

/// From this distance across a settled proof is adopted without the place test (m): @ref stationQuestionFar.
inline constexpr double kStationQuestionFarM = kStationPlaceAskedUnderM;
/// And by this many of the larger stated horizontal sigma.
inline constexpr double kStationQuestionFarSigmas = 5.0;

/**
 * @brief Whether a question's receiver says that the station is far from its held place: its integers held at each of the last
 *        @ref StationUserRule::kHoldEpochs epochs, its phase ratio within the settle test's bar, and past both bounds above.  Of 52
 *        words on file 49 had a ratio of at most 0.20 or none yet, the three of a station at rest 0.55 and 0.65.
 * @param p The proof after the epoch.
 * @param e The epoch.
 */
bool stationQuestionFar(const StationUserProof& p, const StationUserEpoch& e);

/**
 * @brief Takes a station out on the word of its question's receivers (@ref StationQuestionLeaves): the bar
 *        and the question end, the receiver with them, the verdict's out edge follows, and its proof begins at this epoch with a new
 *        receiver, which keeps the one extension of a question's proof (@ref stationQuestionProofExtend).  A settled proof is written
 *        down for the new one to agree with; "far" is no proof.  No proof begins where the out edge is final.
 * @param run     The run (written: the receivers, the counters, the report, the traces).
 * @param time    The epoch.
 * @param station The roster index.
 * @param rec     Its verdict record (written: the question's end, the out edge).
 * @param e       The receiver's epoch.
 * @param why     What they said.
 */
void stationQuestionOut(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                        const StationUserEpoch& e, StationQuestionLeaves why);

/**
 * @brief Begins a station afresh that stays in at its held place (the file comment): every integer given back, a cold entry at the
 *        next epoch, the bar of a return, nobody's datum receiver for an hour.
 * @param run       The run (written: the ring fix's links, the window of the count, the counters, the report, the traces).
 * @param ep        The epoch, read: se, clock.
 * @param station   The roster index.
 * @param rec       Its verdict record, without a question or a bar (written).
 * @param sigma_enu How well its place is known (east, north, up; m): the position prior's re-birth.
 * @param cause     Why, for the event and the report.
 */
void stationQuestionBeginAfresh(NetworkRun& run, const NetworkEpoch& ep, int station, net::StationVerdictRecord& rec,
                                const Eigen::Vector3d& sigma_enu, const std::string& cause);

/**
 * @brief Closes a question whose proof settled at the held place: the bar and the question end, the receiver with them, and a station
 *        asked again within the wait after such a closing begins afresh when its bar still stands (@ref stationQuestionBeginAfresh).
 * @param run       The run (written: the question's receiver, the ring fix's links, the window of the count, the counters, the traces).
 * @param ep        The epoch, read: se, clock.
 * @param station   The roster index.
 * @param rec       Its verdict record (written).
 * @param sigma_enu The settled proof's stated sigma (east, north, up; m).
 * @param proven    A proof settled at the held place (@ref stationQuestionCloseUnproven where none did).
 */
void stationQuestionCloseHeld(NetworkRun& run, const NetworkEpoch& ep, int station, net::StationVerdictRecord& rec,
                              const Eigen::Vector3d& sigma_enu, bool proven = true);

/**
 * @brief A question's receiver stands 2 to 4 cm from the held place (@ref stationNearHolds).  After half an hour the first is written down
 *        and a second one begins with the station's next observations; a second one that has stood there as long and agrees (@ref
 *        stationNearProofWord) adopts the mean, the station staying in: its integers given back, the verdict's windows begun anew
 *        as for a station that was out, a cold entry at the next epoch, the bar of a
 *        return; one at a third place, or a mean within 2 cm, closes the question at the held one.
 * @param run     The run (written: the held coordinate at an adoption, the question's receiver, the ring fix's links, the window of the
 *                count, the counters, the report, the traces).
 * @param ep      The epoch, read: se, clock.
 * @param station The roster index; its question stands, its receiver's place is in @c proof.at.
 * @param rec     Its verdict record (written).
 * @param at_limit The question ends at this epoch (@ref stationNearProofWord).
 * @return Whether it acted: the receiver is gone.
 */
bool stationQuestionNear(NetworkRun& run, const NetworkEpoch& ep, int station, net::StationVerdictRecord& rec, bool at_limit = false);

/**
 * @brief Closes a question at the held place without a proof of it: as @ref stationQuestionCloseHeld, a fresh start at the floors of
 *        "moved" for sigma, and noted (@c net::StationAskState::unproven), so that no fresh start at once follows it.  The integers decided
 *        since a first proof was written down are given back, in every constellation; the second such closing in a row begins the station
 *        afresh, whether or not its bar stands.
 * @param run     The run.
 * @param ep      The epoch, read: se, clock.
 * @param station The roster index.
 * @param rec     Its verdict record (written).
 */
void stationQuestionCloseUnproven(NetworkRun& run, const NetworkEpoch& ep, int station, net::StationVerdictRecord& rec);

/**
 * @brief One epoch of a question's receiver with a solution: its proof steps, and what it says ends the question, ends the receiver or lets
 *        both go on.
 * @param run  The run (written: as @ref networkStationQuestion).
 * @param ep   The epoch, read: se, clock.
 * @param si   The roster index.
 * @param rec  Its verdict record, its question open (written).
 * @param u    Its receiver, the question's in the run's set (written; it may be gone at the return).
 * @param e    Its solution.
 * @param rows The engine's rows of the epoch, for the place test.
 */
void stationQuestionRead(NetworkRun& run, const NetworkEpoch& ep, int si, net::StationVerdictRecord& rec, StationUser& u,
                         const StationUserEpoch& e, const std::vector<ConsumerSatRow>& rows);

/// How long a question may stand (s): four hours, two proofs 2 to 4 cm off at the pace of the slowest on file.  Of 1,085 questions on file
/// 23 ended later.
inline constexpr double kStationQuestionLimitS = 14400.0;

/// How long before a question a link may have been decided to be let go with it, of any constellation (s).  Counted on the known led
/// stations: half an hour leaves half of the wrong links, an hour and a half takes no more than an hour.
inline constexpr double kStationQuestionYoungS = 3600.0;

/// How old the last epoch with a solution may be for "holds its integers" to be said of now (s): one window of the count.
inline constexpr double kStationQuestionFreshS = 600.0;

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
