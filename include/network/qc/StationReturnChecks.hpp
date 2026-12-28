#pragma once
/**
 * @file StationReturnChecks.hpp
 * @brief Two additions to the return of a station the verdict took out (network/qc/StationReturn.hpp): the up check
 *        of a settled proof, and the proof that goes on once past its settle limit.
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
 * Default off: the return to the byte.
 */

#include <Eigen/Dense>

#include <string>
#include <vector>

namespace GnssProcessor {

struct GnssTime;
struct NetworkRunEndView;
struct NetworkRunTraces;
struct StationUser;
struct StationUserProof;
namespace net { struct StationVerdictRecord; }   // network/state/Entities.hpp

/// Run-end tallies of the return's two additions (a base of @c NetworkServiceCounters).
struct StationReturnCheckCounters {
    long long rc_up_read = 0;           ///< Settled proofs with no horizontal move, read by the up check.
    long long rc_up_reported = 0;       ///< Of them, over the bar at the station's own or a confirmed coordinate: reported.
    long long rc_operator_refused = 0;  ///< Of them, over the bar at the operator's coordinate under test: refused.
    long long rc_operator_confirmed = 0;   ///< Refused coordinates the operator confirmed (network/qc/StationCommands.hpp).
    long long rc_at_limit = 0;          ///< Proofs at the settle limit, read for the extension.
    long long rc_extended = 0;          ///< Of them, gone on.
};

/// What the two additions write to, and when.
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
 * @brief Run-end readout of the return's two additions (standing invariant 4).
 * @param v The run-end view.
 * @return 0.
 */
int networkStationReturnChecksRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
