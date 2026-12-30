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
 * **What it does not see.**  A fault that both receivers begin in, or a network that is itself wrong at the station: two receivers
 * of the same products agree on that.
 *
 * The rule holds for every station out while the key is on, whatever took it out.  A question whose own proof settles at a new place
 * takes its station out (@ref stationQuestionOut) with that proof written down.  A return at the held place never waits.
 *
 * What is written down belongs to one removal: an out edge or an operator's coordinate begins anew, a retry after the settle limit and
 * a network-wide gap do not.  It crosses a restart (station memory, line SF); the receiver under way does not and begins again.
 *
 * Edges, events of @c network.trace_topology: @c sta_second_proof with the action "prove" (a proof written down, a new receiver
 * asked), "agrees", "differs" or "held" (what the new receiver said of the one before it), and @c sta_adopted, whose words name the
 * number of proofs.  Each names @c code_worst, the largest five-minute code ratio of the proof in its own sigmas
 * (@ref StationUserProof::code_worst): measured only.
 *
 * Off with @c network.station_verdict_question "off": one proof adopts, to the byte.
 */

#include <Eigen/Dense>

#include <string>

namespace GnssProcessor {

struct GnssTime;
struct NetworkRun;
struct StationUser;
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

/// @param u A receiver whose proof has settled.
/// @return Where it settled (ECEF, antenna reference point, m).
Eigen::Vector3d stationSettledPlace(const StationUser& u);

/**
 * @brief Writes a settled proof down as the one the next receiver has to agree with, and says so (event, report, counter).
 * @param run     The run (written: the counters, the report, the traces).
 * @param time    The epoch.
 * @param station The roster index.
 * @param rec     Its verdict record, out (written: the proof).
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
