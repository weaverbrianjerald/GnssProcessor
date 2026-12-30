#pragma once
/**
 * @file StationReturnChecks.hpp
 * @brief Three additions to the return of a station the verdict took out (network/qc/StationReturn.hpp): the up check
 *        of a settled proof, the proof that goes on once past its settle limit, and the place test of an adoption.
 *
 * **The up check** (@c network.station_verdict_up_check).  An up-only offset is never adopted: the station-user's up is
 * its weak component.  The station then comes back at a height its own data contradict.  With the check on, a proof
 * that settles with no horizontal move and more than @c network.station_verdict_up_bar_m (and
 * @ref StationUserRule::kMovedSigmas stated sigmas) from the held height is a contradiction:
 * - **a coordinate the operator gave is refused** (network/qc/StationCommands.hpp): the station stays out, final by
 *   @c net::StationVerdictFinal::OperatorRefused, with no retry, since the question is the operator's.  Event
 *   @c sta_operator_refused.  A refusal is never a dead end: the same coordinate given again with the word
 *   @c confirmed is taken (event @c sta_operator_confirmed), the station is proven once more and comes back at it with
 *   the difference reported.  Any other return command leaves the held coordinate, or the new one, under test;
 * - **any other held coordinate**: the station comes back as without the check, and the difference is reported.  Event
 *   @c sta_up_contradicted (measure only).
 *
 * Both name the held and the proven height (above the ellipsoid, at the antenna reference point) and the number of
 * stations out then.  Either height can be the wrong one: at LCK400IND the station-user settles 4 to 9 cm low with
 * the coordinate right, which is why a station's own coordinate is only reported on; with 20 stations out at once 3
 * proofs of 34 were wrong by more than 5 cm.
 *
 * **The extension** (@c network.station_verdict_extend_s).  A proof that reaches the settle limit with every bar of the
 * settle test held but the stated up sigma lacks time, nothing else: the sigma falls with every epoch.  It goes on for
 * the key's seconds more, once.  Any other bar failing ends it at the limit as before.  Event @c sta_proof_extended.
 * The extension belongs to the station-user, which is run state: a proof that starts again after a warm resume has its
 * own.
 *
 * **The place test** (@c network.station_verdict_place_test).  A settled proof past the floors of "moved" is adopted by
 * its size alone: the station-user's stated 2 mm take its epochs for independent, so every offset over 2 cm passes
 * three of its sigmas.  On 2026 day 145 this moved SOLO00SLB by 22 mm and on day 154 DJIG00DJI by 22 mm, each in
 * disturbed air and with a held coordinate right to a few millimetres.  With the test on, such a
 * proof is adopted only when one epoch's own phases say "moved" at a stated level (network/qc/StationPlaceTest.hpp).
 * It is asked for offsets under @ref kStationPlaceAskedUnderM alone.  A proof that settles farther off is adopted at
 * once: no station at rest has settled there (70 proofs of whole 2026 days, the largest 22 mm off), and a proof that
 * waits can run into the settle limit, is thrown away and tried again hours later.  The offset is read against the
 * network as it stands: while other moved stations hold their old coordinates the network is shifted with them, and a
 * station moved by 6 cm can settle 3.5 cm off and be asked.
 * Until then it goes on (the bar "place" fails): the test is read again after @ref kStationPlaceEveryEpochs epochs, the
 * span of the settle test's windows, so that each reading has data of its own; a proof whose offset comes back under the
 * floors returns the station at its held coordinate as ever, and one that does neither ends unsettled at the settle
 * limit.  Event @c sta_place_test.  Its price: a station that really moved by little more than the floor waits, and its
 * offset can fall under the floor meanwhile, so it comes back where it no longer stands.  The level is one reading's:
 * at most five fit into a proof, and a retry (@c network.station_verdict_retry) starts a proof with readings of its own.
 * At a proof that settles under the floors the test is read as well and its chance written into the return's event,
 * without a part in the decision: the test's own record at stations taken for unmoved.
 *
 * Default off: the return to the byte.
 */

#include <Eigen/Dense>

#include <string>
#include <vector>

namespace GnssProcessor {

struct GnssTime;
struct NetworkRunEndView;
struct NetworkRunTraces;
struct ConsumerSatRow;   // realtime/ConsumerSatTrace.hpp
struct StationUser;
struct StationUserProof;
namespace net { struct StationVerdictRecord; }   // network/state/Entities.hpp

/// Epochs from one reading of the place test to the next: the span of the settle test's windows (30 minutes at 30 s).
inline constexpr long long kStationPlaceEveryEpochs = 60;

/// The horizontal offset from which a settled proof is adopted without the place test (m): 4.8 times the still
/// receiver's own place error, 8.4 mm root mean square across over 23 station days at rest on 2026 days.  It belongs to
/// that error: a network whose still receiver is noisier needs a larger one.
inline constexpr double kStationPlaceAskedUnderM = 0.040;

/// Run-end tallies of the return's three additions (a base of @c NetworkServiceCounters).
struct StationReturnCheckCounters {
    long long rc_up_read = 0;           ///< Settled proofs with no horizontal move, read by the up check.
    long long rc_up_reported = 0;       ///< Of them, over the bar at the station's own or a confirmed coordinate: reported.
    long long rc_operator_refused = 0;  ///< Of them, over the bar at the operator's coordinate under test: refused.
    long long rc_operator_confirmed = 0;   ///< Refused coordinates the operator confirmed (network/qc/StationCommands.hpp).
    long long rc_at_limit = 0;          ///< Proofs at the settle limit, read for the extension.
    long long rc_extended = 0;          ///< Of them, gone on.
    long long rc_place_read = 0;        ///< Place tests read at a settled proof past the floors of "moved".
    long long rc_place_moved = 0;       ///< Of them, "moved": adopted.
    long long rc_place_far = 0;         ///< Proofs settled at @ref kStationPlaceAskedUnderM or farther off: adopted without the test.
    long long rc_place_unread = 0;      ///< Epochs of such a proof with too few held satellites to read the test.
    long long rc_place_waited = 0;      ///< Epochs such a proof went on for want of the test's word.
    long long rc_place_held_read = 0;   ///< Place tests read at proofs settled under the floors: written, not acted on.
    long long rc_word_withheld = 0;     ///< Epochs at which "far" or a new place did not count: the estimate still moved (network/qc/StationSecondProof.hpp).
    long long rc_place_held_low = 0;    ///< Of them, under the level.
};

/// What the three additions write to, and when.
struct StationReturnCheckSinks {
    StationReturnCheckCounters& counters;   ///< Written.
    std::vector<std::string>&   report;     ///< Written: one line per edge, in the verdict's own run-end report (@c sv_report).
    NetworkRunTraces&           traces;     ///< Written (events of @c network.trace_topology).
    const GnssTime&             time;       ///< The epoch.
    bool                        topo;       ///< @c network.trace_topology.
};

/**
 * @brief Whether a settled proof contradicts the held height: no horizontal move (a move is adopted whole, its up with
 *        it), and the up offset over the bar and @ref StationUserRule::kMovedSigmas stated sigmas.
 * @param offset_enu The settled offset, east, north, up (m).
 * @param sigma_enu  Its stated sigma (m).
 * @param bar_m      @c network.station_verdict_up_bar_m.
 */
bool stationReturnUpContradicted(const Eigen::Vector3d& offset_enu, const Eigen::Vector3d& sigma_enu, double bar_m);

/**
 * @brief Refuses the operator's coordinate: the station stays out, final by OperatorRefused, with no proof and no retry
 *        until the operator's next command.  The coordinate stays under test: only the operator's confirmation takes it.
 * @param rec The station's verdict record (written).
 */
void stationOperatorRefuse(net::StationVerdictRecord& rec);

/**
 * @brief The up check of a settled proof that adopts nothing: a contradiction is reported, or, when the held coordinate
 *        is the operator's under test, refused (@ref stationOperatorRefuse).
 * @param sinks The counters, the traces and the epoch.
 * @param name  The station.
 * @param user  Its station-user, settled.
 * @param bar_m @c network.station_verdict_up_bar_m.
 * @param n_out The stations out at this epoch, this one among them: with many out a proof's own height is worse.
 * @param rec   The station's verdict record (written when refused).
 * @return True when the coordinate was refused: the station does not return.
 */
bool stationReturnUpCheck(const StationReturnCheckSinks& sinks, const std::string& name, const StationUser& user,
                          double bar_m, int n_out, net::StationVerdictRecord& rec);

/**
 * @brief Whether a proof at its settle limit fails on its stated up sigma alone: an epoch with a solution, every bar
 *        held there but the stated sigma, and the east and north sigmas within theirs.
 * @param p The proof.
 */
bool stationProofFailsOnUpSigmaAlone(const StationUserProof& p);

/**
 * @brief The settle limit's one extension: a proof that fails on its up sigma alone, not extended before, goes on for
 *        @p extend_s more (kept in the station-user, read by @ref stationUserSettleLimitReached).
 * @param sinks    The counters, the traces and the epoch.
 * @param name     The station.
 * @param user     Its station-user; null when none is running (written: its extension).
 * @param extend_s @c network.station_verdict_extend_s (s; 0: off).
 * @return True when the proof goes on.
 */
bool stationProofExtend(const StationReturnCheckSinks& sinks, const std::string& name, StationUser* user,
                        double extend_s);

/**
 * @brief Whether a settled offset past the floors of "moved" is near enough to be asked: under
 *        @ref kStationPlaceAskedUnderM horizontally.
 * @param offset_enu The settled offset, east, north, up (m).
 */
bool stationPlaceAsked(const Eigen::Vector3d& offset_enu);

/**
 * @brief The place test of a settled proof past the floors of "moved" (the file comment).
 * @param sinks The counters, the traces and the epoch.
 * @param name  The station.
 * @param user  Its station-user, settled at this epoch (written: its place readings; not proven, the proof is no longer
 *              settled and its bar "place" fails).
 * @param rows  The engine's rows of the epoch (@c RealTimeEngine::consumerSatRows).
 * @return True when the settled position is adopted: the epoch's own phases say "moved", or the offset is too large to
 *         be asked (@ref stationPlaceAsked).
 */
bool stationPlaceProven(const StationReturnCheckSinks& sinks, const std::string& name, StationUser& user,
                        const std::vector<ConsumerSatRow>& rows);

/**
 * @brief The place test's words for the event of a return: at an adoption its last chance and its readings, at a return
 *        at the held coordinate a reading of this epoch, which decides nothing.
 * @param c      The tallies (written at a return at the held coordinate).
 * @param user   The station-user, settled.
 * @param rows   The engine's rows of the epoch.
 * @param adopts The settled position is adopted.
 * @return ";place_chance=...;place_tests=..." and, at the held coordinate, the reading's satellites and degrees of
 *         freedom.  The chance is a number only where one was read: "far" at a proof too far off to be asked, "unread"
 *         with too few satellites.
 */
std::string stationPlaceWords(StationReturnCheckCounters& c, const StationUser& user,
                              const std::vector<ConsumerSatRow>& rows, bool adopts);

/**
 * @brief Run-end readout of the return's three additions (standing invariant 4).
 * @param v The run-end view.
 * @return 0.
 */
int networkStationReturnChecksRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
