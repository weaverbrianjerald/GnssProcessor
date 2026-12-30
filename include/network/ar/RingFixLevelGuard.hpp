#pragma once
/**
 * @file RingFixLevelGuard.hpp
 * @brief The guard of the level agreement (@c network.ring_fix.level_agreement) against a datum receiver in question: whose
 *        votes count while the levels that receiver gave the network are in doubt.
 *
 * The level agreement (network/ar/RingFixLevelAgreement.hpp) reads a satellite against the integers that the voting stations
 * hold.  It says that the satellite and those integers disagree, not which of them is wrong.  A datum receiver at a wrong
 * coordinate displaces every satellite it ties itself, each by its own line of sight, and stations that hold such satellites
 * alone then outvote a satellite that stands right.
 *
 * ## Which satellites are in doubt
 *
 * Every vertex of a chain's tree hangs through its datum receiver, so "tied through it" alone separates nothing.  The tree is
 * cut at the receiver (@ref ringFixLevelGuardCut).  What is left are branches, one per satellite that the receiver ties itself.
 * Inside a branch the levels rest on other stations; between two branches they rest on the receiver, however large both are.  The
 * satellites of the largest branch (of equal ones, the first by name) are therefore FIRM and those of every other one OPEN.  A
 * component that does not hang on the receiver is firm too.
 *
 * ## What the guard does
 *
 * While it stands, a station is a witness only when it holds a firm satellite besides the one voted on (one that holds none:
 * when its tree edge hangs it on a firm one).  The rule reads the links of witnesses alone (@ref ringFixLevelGuardRead), by its
 * own constants: at least five free links that agree, three for each held one.  The links of the other stations count in neither
 * direction.  Their free links do not ask for a move, and their held links do not speak against one: a displaced satellite is
 * held by stations that hold displaced satellites alone, and those agree with it because they share its error.  A satellite is
 * moved by who votes on it, whether it is open itself or not.
 *
 * A satellite whose votes all agree for the standing time while those that count do not is REFUSED: the rule without the guard
 * would have moved it.  The refusal is written and counted, and written again after another standing time.
 *
 * ## The edges (standing invariant 7)
 *
 * It begins at the epoch of the question to a datum receiver (network/qc/StationQuestion.hpp), for each pair family whose
 * datum it is, and reads the requests of that same epoch again: the question comes after the rule in the epoch, the election
 * at the next.  A request refused there gives its hold-off back.  An agreement that began before the guard goes on when the
 * votes that count agree too.  An open satellite becomes firm when the rule moves it (cause moved), or when @ref kRingFixLevelMinLinks
 * stations hold it beside a firm one (cause held); it leaves the guard with the tree (cause left).  A satellite that rises or
 * comes back while the guard stands is neither: it becomes firm in the same way, held beside a firm one (cause risen), and the
 * guard does not wait for it.  The guard ends with its last
 * open satellite, or when the receiver's proof finds it at its held place (cause proven).  Where every satellite is held
 * beside a firm one already, nothing is in doubt and it does not begin.  There is no time in it.  Another question to a datum
 * receiver of the family replaces a guard that stands (cause replaced): what was open stays so.  The end "proven" is for the
 * postures in which a datum receiver that is asked stays in; where it leaves with its question, no proof of the question follows.
 *
 * RINGFIX events level_guard_on, level_guard_off (one per satellite, with its cause), level_guard_end and level_refused;
 * counters and a sentence of the rule's run-end line; the guard is in the snapshot's chain memory section.
 */

#include "network/ar/RingFixLevelAgreement.hpp"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// What a family's stations hold and hang on at one epoch, as the guard reads it.
struct RingFixLevelTies {
    std::map<int, std::set<std::string>> held;     ///< Station (roster index) -> the satellites whose links it holds.
    std::map<int, std::string>           parent;   ///< Station -> the satellite its tree edge hangs it on.
    std::set<std::string>                sats;     ///< The satellites of the tree.
};

/// A satellite whose level is settled again, or that left the guard.
struct RingFixLevelGuardOff {
    std::string sat;     ///< The satellite.
    const char* cause;   ///< "moved", "held", "risen" or "left".
};

/**
 * @brief The satellites of a family's trees by whether their levels rest on one datum receiver, from the tree cut at it.
 * @param edges     The epoch's tree edges, parents before children (ChainEpochObs::edges).
 * @param receiver  The datum receiver (roster index).
 * @param system    The constellation's letter.
 * @param signal    One of the family's signals (both bands share the tree).
 * @return The guard with its receiver, its firm and its open satellites; its family and its times are the caller's.
 */
RingFixLevelGuard ringFixLevelGuardCut(const std::vector<ChainEdgeObs>& edges, int receiver, char system, const std::string& signal);

/**
 * @brief Whether a station's vote on a satellite counts.
 * @param g        The guard.
 * @param ties     The epoch's ties.
 * @param station  The voting station.
 * @param sat      The satellite voted on.
 * @return True when it holds a firm satellite other than @p sat, or holds none and hangs on a firm one; never for the
 *         receiver in question.
 */
bool ringFixLevelVoteCounts(const RingFixLevelGuard& g, const RingFixLevelTies& ties, int station, const std::string& sat);

/// A vote as the guard reads it: the links that count and the rule's verdict on them.
struct RingFixLevelGuarded {
    std::vector<RingFixLevelLink> links;     ///< The free links whose votes count.
    std::vector<int>              held;      ///< The stations that hold the satellite and count.
    RingFixLevelVerdict           verdict;   ///< The rule on them (its host is an index into @ref links).
};

/**
 * @brief The rule on one satellite's votes that count.
 * @param g             The guard.
 * @param ties          The epoch's ties.
 * @param sat           The satellite.
 * @param links         Its free links.
 * @param held_stations The stations that hold it, those below it left out.
 * @return The links that count and the verdict on them.
 */
RingFixLevelGuarded ringFixLevelGuardRead(const RingFixLevelGuard& g, const RingFixLevelTies& ties, const std::string& sat,
                                          const std::vector<RingFixLevelLink>& links, const std::vector<int>& held_stations);

/**
 * @brief One epoch of a guard: the satellites that become firm, and the open ones that left the tree.
 * @param g      The guard (written).
 * @param ties   The epoch's ties.
 * @param moved  The satellites the election moved at this epoch.
 * @param now_s  The epoch (continuous GPS seconds).
 * @return Those satellites with their causes; the guard is over when none is open.
 */
std::vector<RingFixLevelGuardOff> ringFixLevelGuardStep(RingFixLevelGuard& g, const RingFixLevelTies& ties,
                                                        const std::set<std::string>& moved, double now_s);

/// @brief A family's ties at one epoch.
/// @param rf      The ring fix (its held links).
/// @param edges   The epoch's tree edges.
/// @param ck      The family's constellation key.
/// @param sig1    Its first signal.
/// @param sig2    Its second signal.
/// @return The ties.
RingFixLevelTies ringFixLevelTies(const NetworkRingFix& rf, const std::vector<ChainEdgeObs>& edges, const std::string& ck,
                                  const std::string& sig1, const std::string& sig2);

/**
 * @brief The guard's step for one family in the rule's epoch step, before its satellites are read: no-op without a guard.
 * @param run     The run (written: the guard, its counters, the RINGFIX events).
 * @param ep      The epoch.
 * @param family  The pair family.
 * @param ties    Its ties.
 */
void networkRingFixLevelGuardEpoch(NetworkRun& run, const NetworkEpoch& ep, const std::string& family, const RingFixLevelTies& ties);

/**
 * @brief The refusals' clock of one satellite while a guard stands: refuses it when all its votes have agreed for the standing time
 *        and those that count do not.
 * @param run      The run (written: the guard's clock, the rule's counters, the RINGFIX event).
 * @param ep       The epoch.
 * @param sat      The satellite.
 * @param all      The rule on all its votes, with the host and the family of the request it would be.
 * @param agree    Whether all its votes agree.
 * @param guarded  The vote as the guard read it.
 */
void networkRingFixLevelOutvoted(NetworkRun& run, const NetworkEpoch& ep, const std::string& sat, const RingFixLevelMove& all, bool agree,
                                 const RingFixLevelGuarded& guarded);

/**
 * @brief Refuses a request in the run's record: the count and the event.
 * @param run      The run (written: the rule's counters, the RINGFIX event).
 * @param ep       The epoch.
 * @param sat      The satellite.
 * @param m        The request.
 * @param guarded  The vote as the guard read it.
 * @param n_free   The free links that voted.
 */
void networkRingFixLevelRefuse(NetworkRun& run, const NetworkEpoch& ep, const std::string& sat, const RingFixLevelMove& m,
                               const RingFixLevelGuarded& guarded, std::size_t n_free);

/**
 * @brief A question stands at a datum receiver: the guard begins for every pair family whose datum it is, once per question,
 *        and reads the requests of this epoch again.  No-op with the rule off.
 * @param run      The run (written: the rule's state, the RINGFIX events).
 * @param ep       The epoch: its chain record.
 * @param station  The station (roster index).
 * @param asked_s  When the question was opened (continuous GPS seconds).
 */
void networkRingFixLevelGuardBegin(NetworkRun& run, const NetworkEpoch& ep, int station, double asked_s);

/**
 * @brief The receiver's proof found it at its held place: its guards end.  No-op without one.
 * @param run      The run (written: the rule's state, the RINGFIX events).
 * @param ep       The epoch.
 * @param station  The station (roster index).
 */
void networkRingFixLevelGuardProven(NetworkRun& run, const NetworkEpoch& ep, int station);

}  // namespace GnssProcessor
