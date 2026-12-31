#pragma once
/**
 * @file StationSecondProof.hpp
 * @brief No station is adopted at a new place on one proof alone (part of @c network.station_verdict_question).
 *
 * A proof is one receiver's word (network/qc/StationReturn.hpp).  A receiver that begins while the station's codes are wrong
 * takes wrong integers, keeps them when the fault is over, and settles decimeters or centimeters off with a stated sigma of 2 mm:
 * its five bars read its own consistency, and from 4 cm on nothing else is asked.  Such a station was adopted 12 cm from
 * where it stands.
 *
 * **The rule.**  A proof that settles away from the held place (@ref stationUserMoveOf, and where it is asked the place test)
 * is written down (@ref net::StationFirstProof) and moves nobody.  A new receiver begins at the next epoch.  By then the settle
 * test has held for its thirty minutes, the codes' variance among its bars: a fault the codes show is over.  Then:
 *
 * | the new receiver settles | the station |
 * |---|---|
 * | away from the held place, where the one before it settled (@ref stationPlacesAgree) | is adopted there |
 * | away from the held place, somewhere else | stays out; this proof takes the place of the one before, and a new receiver begins |
 * | at the held place | returns there, at once |
 *
 * So two receivers have to agree of which the second began after the first had settled.  A disagreement does not cost two new
 * proofs: the later one is a full proof itself and waits for one more.
 *
 * **Agree** is written in the two proofs' own stated sigmas: across and up, @ref kStationQuestionFarSigmas of their root sum of squares.
 *
 * **"Agrees" need not wait for the second one's stated sigma** (@ref stationSecondProofAgreesNow).  Its other four bars standing, it waited
 * 54 minutes in the middle case for that alone.  What is asked of it is which of two places it stands at: the held place is more than
 * @ref kStationQuestionFarSigmas of its own sigmas away, the first proof's place is not.  A receiver too uncertain to tell the two
 * apart says nothing.  The place that is adopted then is the first one's, the one full proof, and that is old where the antenna still
 * moves: so across the two may differ only by what two proofs like the first would, @ref StationUserRule::kMovedSigmas of their root sum
 * of squares.  With the second one's wider sigma in the bar three creeping antennas were adopted 12 to 15 mm behind.  "No" costs time
 * only: the receiver goes on to settle, and is adopted at its own place.  Read at a window's close.  "Somewhere else" and "at the held
 * place" wait for the whole settle test.
 *
 * **A word counts only while the estimate stands still** (@ref stationWordMoved), "far" (network/qc/StationQuestion.hpp) as well as a
 * new place.  A still receiver's estimate settles: from one epoch to a later one it changes by no more than it stated at the first.
 * One station at rest drifted from 9 to 41 mm in an hour while it stated 1.7 mm, and its word "far" took it out.  So over the closes of
 * the last half hour with integers held the estimate may have changed, across, by at most @ref kStationQuestionFarSigmas of the sigma it
 * stated then.  Else the word is withheld and the receiver dropped, and a new one begins: left to run, that one stood still 54 mm off half
 * an hour later, and the next found the held place to 0.4 mm.  "At the held place" needs no such reading.
 *
 * **A question's receiver is read so at every window's close, word or not** (@ref stationReceiverDrifts).  One that drifted
 * by 6.4 of its stated sigmas never came to a word: its phases misfitted for hours, and its station held no link from the evening
 * to midnight.  With integers held for the whole half hour, of 2,794 closes on file 31 were over five, all at two such receivers.
 *
 * **What it does not see.**  A fault that both receivers begin in, or a network that is itself wrong at the station: two receivers
 * of the same products agree on that.
 *
 * The rule holds for every station out while the key is on, whatever took it out.  A question whose own proof settles at a new place
 * takes its station out (@ref stationQuestionOut) with that proof written down.  A return at the held place never waits.
 *
 * What is written down belongs to one removal: an out edge or an operator's coordinate begins anew, a retry after the settle limit and
 * a network-wide gap do not.  It crosses a restart (station memory, line SF); the receiver under way does not and begins again.
 *
 * **2 to 4 cm off, the station stays in** while the second receiver works.  The place test reads one epoch's phases, which know a place to 7
 * to 25 mm and cannot name such a move; two receivers can.  A question's receiver stands there (@ref stationNearHolds) when the settle test
 * lacks at most the stated sigma of the height: the horizontal place is known by then, and the height takes 55 to 80 minutes more.  Once it
 * has stood for half an hour without a break it is written down for the question (@ref stationNearProofWord) and a second one begins, held
 * to the same half hour: receivers of stations at rest pass through, and one window of the second would let two of them agree in passing.
 * Where the two agree the station is adopted at their weighted mean (@ref stationTwoProofsPlace), if the mean is itself a move
 * (@ref stationUserMoveOf) and the two together state the height within @ref StationUserRule::kSigmaUM, as one full proof does; until then
 * the second one goes on, at most to the question's limit, where the height goes along with the sigma it has: a place 2 to 4 cm wrong is the
 * worse end.  The second one's level sigma may be @ref kStationNearSecondSigmaM.  A mean within 2 cm, or half an hour at a third place,
 * leaves the station where it is held
 * (network/qc/StationQuestion.hpp).
 *
 * Edges, events of @c network.trace_topology: @c sta_second_proof with the action "prove" (a proof written down, a new receiver
 * asked), "agrees", "differs" or "held" (what the new receiver said of the one before it), and @c sta_adopted, whose words name the
 * number of proofs; @c sta_word_withheld (a word that did not count).  Each second proof names @c code_worst, the largest five-minute
 * code ratio of the proof in its own sigmas
 * (@ref StationUserProof::code_worst): measured only.
 *
 * Off with @c network.station_verdict_question "off": one proof adopts, to the byte.
 */

#include <Eigen/Dense>

#include <string>

#include "network/qc/StationReturnChecks.hpp"   // kStationPlaceEveryEpochs

namespace GnssProcessor {

struct GnssTime;
struct NetworkRun;
struct StationReturnCheckSinks;   // network/qc/StationReturnChecks.hpp
struct StationAdoptedPlace;       // network/qc/StationReturn.hpp
struct StationUser;
struct StationUserEpoch;
struct StationUserProof;
namespace net {
struct StationFirstProof;      // network/qc/StationAskState.hpp
struct StationVerdictRecord;   // network/state/Entities.hpp
}

/// How far two settled places lie apart.
struct StationPlacesApart {
    double across_m = 0.0;       ///< East and north together (m).
    double up_m = 0.0;           ///< Up, its magnitude (m).
    double across_bar_m = 0.0;   ///< The most that agrees across (m).
    double up_bar_m = 0.0;       ///< And up (m).
    /// @return Whether the places agree.
    bool agree() const { return across_m <= across_bar_m && up_m <= up_bar_m; }
};

/**
 * @brief Whether two proofs settled at one place: across and up within @ref kStationQuestionFarSigmas of the root sum of squares of
 *        their stated sigmas (across, the larger of east and north).
 * @param first     The first place (ECEF, antenna reference point, m).
 * @param first_enu Its stated sigma (east, north, up; m).
 * @param later     The later place.
 * @param later_enu Its stated sigma.
 */
StationPlacesApart stationPlacesAgree(const Eigen::Vector3d& first, const Eigen::Vector3d& first_enu,
                                      const Eigen::Vector3d& later, const Eigen::Vector3d& later_enu);

/**
 * @brief How far a proof's estimate has moved over the closes of its last half hour with integers held.
 * @param p The proof (its marks).
 * @param e The epoch.
 * @return The largest change across from one of those closes to this epoch, in the sigma stated at that close; 0 without one.
 */
double stationWordMoved(const StationUserProof& p, const StationUserEpoch& e);

/**
 * @brief Whether a word of a receiver, "far" or a new place, counts at this epoch: its estimate stands.  If not, the proof is not settled,
 *        its bar "still" fails, and the withheld word is counted and said; the caller drops the receiver.
 * @param sinks The counters, the report, the traces and the epoch.
 * @param name  The station.
 * @param u     The receiver (written as said).
 * @param e     Its epoch.
 */
bool stationWordStands(const StationReturnCheckSinks& sinks, const std::string& name, StationUser& u, const StationUserEpoch& e);

/**
 * @brief Whether a receiver that has said nothing yet is no witness: at a window's close, its integers held for the whole half hour
 *        that is read (@ref StationUserRule::kIntegerEpochs), its estimate has moved by more than it stated (@ref stationWordMoved).
 * @param p The proof after the epoch.
 * @param e The epoch.
 */
bool stationReceiverDrifts(const StationUserProof& p, const StationUserEpoch& e);

/// @param u A receiver whose proof has settled.
/// @return Where it settled (ECEF, antenna reference point, m).
Eigen::Vector3d stationSettledPlace(const StationUser& u);

/// The largest east or north sigma a second receiver may state 2 to 4 cm off (m); the first one's bar is the settle test's 3 mm.  The first
/// one gives the place.  The second one is asked which of two places the station stands at, so it has to exclude the held one: by
/// @ref kStationQuestionFarSigmas of its sigmas, the measure of @ref stationSecondProofAgreesNow, from the smallest move on: 2 cm over 5.
inline constexpr double kStationNearSecondSigmaM = 0.004;

/**
 * @brief Whether a question's receiver stands 2 to 4 cm from the place it is read from at this epoch: no bar of the settle test fails but the
 *        stated sigma or the place test, its east and north sigmas are within theirs (@ref kStationNearSecondSigmaM for a second
 *        one), and the offset is a move (@ref stationUserMoveOf) under
 *        @ref kStationPlaceAskedUnderM.
 * @param u The receiver, its proof stepped by the epoch (written: since when, without a break).
 * @param e The epoch.
 * @param second A first proof is written down for its question.
 */
bool stationNearHolds(StationUser& u, const StationUserEpoch& e, bool second);

/// How long a second receiver has to have stood there when the question's limit comes (epochs): two of its windows.  The windows' means are
/// steady over half an hour already, or it would not stand there at all; the rest of its own half hour is what the limit cuts off.
inline constexpr long long kStationNearAtLimitEpochs = 20;

/// @param u      A question's receiver.
/// @param epochs How long, in its epochs.
/// @return Whether it has stood there so long without a break.
bool stationNearStands(const StationUser& u, long long epochs = kStationPlaceEveryEpochs);

/// What a receiver that stands 2 to 4 cm from the held place says to its question.
enum class StationNearWord {
    Open,          ///< Nothing yet: its half hour is not over, or the two do not know the height yet.
    WrittenDown,   ///< The first of the question, after half an hour there: a second receiver has to agree.
    Agrees,        ///< Half an hour where the first one stood, and the mean of the two is a move.
    MeanHeld,      ///< The same, but the mean lies within the floor of "moved": the held place.
    Differs,       ///< Half an hour at a third place.
};

/**
 * @brief Reads such a receiver against the proof written down for the question, or writes it down (counters, event, report).  The caller acts.
 * @param run     The run (written: the counters, the report, the traces).
 * @param time    The epoch.
 * @param station The roster index.
 * @param rec     Its verdict record, its question open (written: the first proof).
 * @param u       The receiver, its place in @c proof.at.
 * @param at_limit The question ends now: a second one that agrees needs @ref kStationNearAtLimitEpochs alone, and the height is waited for no
 *                 longer and goes along with the sigma it has.
 * @return The word.
 */
StationNearWord stationNearProofWord(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                                     const StationUser& u, bool at_limit = false);

/// @param p The proof written down for the question.
/// @param u The second receiver, which agrees with it (its place in @c proof.at).
/// @return The mean of the two places, each component by its stated sigmas, from the held coordinate.
StationAdoptedPlace stationTwoProofsPlace(const net::StationFirstProof& p, const StationUser& u);

/**
 * @brief Writes a settled proof down as the one the next receiver has to agree with, and says so (event, report, counter).
 *        For the removal of a station out, for the question of one that is in.
 * @param run     The run (written: the counters, the report, the traces).
 * @param time    The epoch.
 * @param station The roster index.
 * @param rec     Its verdict record, out or with an open question (written: the proof).
 * @param u       The receiver, settled at this epoch away from the held place.
 */
void stationFirstProofWrite(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                            const StationUser& u);

/**
 * @brief Begins a new receiver for a station out at this epoch, with its own settle limit and one extension
 *        (@ref stationQuestionProofExtend).  Whatever receiver proved the station before is gone.
 * @param run     The run (written: the receivers, the counters, the traces).
 * @param time    The epoch.
 * @param station The roster index.
 * @param rec     Its verdict record (written: the clock of the settle limit).
 * @param cause   Why, for the event.
 */
void stationProofBeginNew(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                          const char* cause);

/**
 * @brief Whether a proof that settled away from the held place may adopt it: it agrees with the proof written down.  If not, it is
 *        written down itself and a new receiver begins, so @p u is gone when this returns false.
 * @param run     The run (written as by the two functions above).
 * @param time    The epoch.
 * @param station The roster index.
 * @param rec     Its verdict record (written: the proof written down).
 * @param u       The receiver, settled at this epoch.
 * @return True to adopt.
 */
bool stationSecondProofAgrees(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                              const StationUser& u);

/**
 * @brief Whether a second receiver that has not settled says already that the station stands where the first proof settled: at a window's
 *        close, its stated sigma the only bar that fails, its estimate standing (@ref stationWordMoved), past the floors of "moved" and
 *        @ref kStationQuestionFarSigmas of its own sigmas from the held place, and agreeing with the first (@ref stationPlacesAgree), across
 *        within @ref StationUserRule::kMovedSigmas of what two proofs like the first state.
 * @param rec The station's verdict record (its proof written down).
 * @param u   The receiver, its proof stepped by the epoch.
 * @param e   The epoch.
 */
bool stationSecondProofAgreesNow(const net::StationVerdictRecord& rec, const StationUser& u, const StationUserEpoch& e);

/// @param p        A proof written down.
/// @param held_arp The held place it is read against (ECEF, m).
/// @return Its place, as it is adopted.
StationAdoptedPlace stationFirstProofPlace(const net::StationFirstProof& p, const Eigen::Vector3d& held_arp);

/**
 * @brief Says that the receiver begun after a proof away from the held place settled at the held place: the station returns there, and
 *        what was written down is dropped.  Nothing without a proof written down.
 * @param run     The run (written: the counters, the report, the traces).
 * @param time    The epoch.
 * @param station The roster index.
 * @param rec     Its verdict record (written: the proof dropped).
 * @param u       The receiver, settled at this epoch.
 */
void stationSecondProofHeld(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                            const StationUser& u);

}  // namespace GnssProcessor
