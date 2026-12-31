#pragma once
/**
 * @file RingFixOpenLevel.hpp
 * @brief The word to receivers on an open satellite level (@c network.ring_fix.open_level_unsettled): a satellite whose level
 *        the network itself has in doubt is not flagged settled on the wire.
 *
 * The level agreement (network/ar/RingFixLevelAgreement.hpp) moves one satellite at a time.  After its first move a
 * constellation stands on two levels: the moved satellite is right and, decided again, unsettled for a while, and the
 * neighbours that still stand off keep their settled flags.  A receiver that fixes on them, or holds integers on them, is
 * drawn off by centimetres until the last of them has come right.
 *
 * ## The word
 *
 * A satellite of a pair family is told open (@ref ringFixOpenLevelWord)
 *
 *   - while a guard stands for the family (network/ar/RingFixLevelGuard.hpp): when it is on the guard's open list, from the first
 *     move of the family since the guard began;
 *   - where no guard stands, within @ref kRingFixLevelHoldoffS of a move of the family: when its free links have said for
 *     @ref kRingFixOpenLevelStandS that it stands off (@ref ringFixOpenLevelAgree), and until their common fraction is back
 *     within @ref kRingFixLevelMinOffsetCyc or fewer than @ref kRingFixLevelMinLinks are left.  Links that disagree neither begin
 *     the word nor end it.
 *
 * The free links' bar is lower than the one a move needs, since a move acts on a level and the word only says that it is in
 * doubt.  Both ask for @ref kRingFixLevelMinLinks links and a common fraction over @ref kRingFixLevelMinOffsetCyc.  The word
 * lets the links scatter by as much as that fraction, where a move, which hangs the satellite on one of them, allows
 * @ref kRingFixLevelMaxSpreadCyc; it asks neither for free links beside the held ones, which a move contradicts, nor for the
 * stated sigma or the wide lane.
 *
 * Before the first move the constellation stands off together and a receiver on it is not drawn apart, so nothing is told.
 *
 * ## What it does
 *
 * A satellite told open is taken out of its family's settled set before the wait on the raise
 * (@c network.ring_fix.settled_wait_emissions).  Its phase-bias records then carry the integer flag 0, their counters step at
 * every emission with @c network.ring_fix.unsettled_steps, and the flag rises again after the same wait as for a satellite that
 * comes into the set.  No level, no integer, no tie and no other satellite's flag changes, and the settled rule's own set is as
 * without the key.
 *
 * Every receiver on the stream reads the flag, and so do those that the network runs itself: the proof of a station that
 * returns or is asked (network/qc/StationReturn.hpp, StationQuestion.hpp).  They leave a satellite told open out of their
 * integers too, so such a proof can end at another epoch, and the network differs from there on.
 *
 * ## The edges (standing invariant 7)
 *
 * RINGFIX events level_open_on (the word begins, and whether the flag stood) and level_open_off (the flag stands again: cause
 * raised; the satellite lost its ties meanwhile: untied; it left the tree: left); counters and a run-end line.  The satellites
 * told open are lines of the snapshot's chain memory section.  Off (default): nothing is read, written or printed.
 */

#include "network/ar/RingFixLevelAgreement.hpp"

#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkEpoch;   // network/driver/Epoch.hpp
struct NetworkRun;     // network/driver/Run.hpp

/// How long the free links say without a break that a satellite stands off before it is told open (s): the time the level
/// agreement itself takes for a break.  A shorter flash would cost receivers the satellite for the whole wait on the raise.
inline constexpr double kRingFixOpenLevelStandS = kRingFixLevelBreakS;

/// Whose word it is that a level is open.
enum class RingFixOpenLevelBy {
    Guard,       ///< The guard against a datum receiver in question has the satellite on its open list.
    FreeLinks,   ///< The satellite's free links agree that it stands off.
};

/// A satellite told open, from the word's first epoch until its flag stands again.
struct RingFixOpenLevelTold {
    double             since_s{0.0};                    ///< When the word began (continuous GPS seconds).
    RingFixOpenLevelBy by{RingFixOpenLevelBy::Guard};   ///< Whose word it was then.
    bool               lowered{false};                  ///< The settled flag stood at the epoch before.
};

/// The run's counts.
struct RingFixOpenLevelCounters {
    long long by_guard{0};        ///< Satellites told open by a guard.
    long long by_free_links{0};   ///< Satellites told open by their free links.
    long long lowered{0};         ///< ... of both, with a flag that stood: the flags lowered.
    long long raised{0};          ///< Flags that stood again after the word.
    long long untied{0};          ///< Satellites that lost their ties before their flag could rise.
    long long left{0};            ///< Satellites that left the tree before it.
    long long sat_epochs{0};      ///< Satellite-epochs of the word.
    long long kept_down{0};       ///< ... in the settled rule's set: only the word kept them unsettled.
    double    minutes{0.0};       ///< Minutes from the word's begin to its end, of those that ended.
};

/// The state (NetworkRingFix::open_level).
struct RingFixOpenLevel {
    bool on{false};   ///< @c network.ring_fix.open_level_unsettled.
    // This epoch's, replaced at every decision.
    /// (family, satellite) -> the rule's reading of its free links, its held links left out of the count.
    std::map<std::pair<std::string, std::string>, RingFixLevelVerdict> free_links;
    std::map<std::pair<std::string, std::string>, RingFixOpenLevelBy> word;   ///< (family, satellite) -> whose word it is.
    std::set<std::string> sats;   ///< The satellites of @ref word: taken out of every settled set.
    // Carried from epoch to epoch, and in the snapshot's chain memory section.
    std::map<std::pair<std::string, std::string>, RingFixOpenLevelTold> told;   ///< (family, satellite) -> told open.
    /// (family, satellite) -> since when, and when last, its free links say that it stands off (s).
    std::map<std::pair<std::string, std::string>, std::pair<double, double>> agree_s;
    RingFixOpenLevelCounters counters;
};

/// @brief Whether a satellite's free links say that it stands off: enough of them, a common fraction that counts as off, and a
///        scatter below that fraction.
/// @param v The reading of its free links.
/// @return True when they do.
bool ringFixOpenLevelAgree(const RingFixLevelVerdict& v);

/**
 * @brief The free links' clock of one satellite.
 * @param s      The state (written: agree_s).
 * @param key    (family, satellite).
 * @param agree  Whether its free links say at this epoch that it stands off.
 * @param now_s  The epoch (continuous GPS seconds).
 * @return True when they have said so for @ref kRingFixOpenLevelStandS; an epoch at which they do not, or a longer time
 *         without a reading, begins it again.
 */
bool ringFixOpenLevelStands(RingFixOpenLevel& s, const std::pair<std::string, std::string>& key, bool agree, double now_s);

/**
 * @brief Whether a satellite's level is open, and whose word it is.
 * @param level       The level agreement: its guards, its requests and its last moves.
 * @param family      The pair family.
 * @param sat         The satellite.
 * @param free_links  The rule's reading of its free links, the held ones not counted; null without one.
 * @param stands      The free links have said for the standing time that the satellite stands off.
 * @param told        The satellite is told open already and its flag has not risen since: its word goes on until its common
 *                    fraction is back, and on a guard's open list without a move (a question that replaced a guard, or came later).
 * @param now_s       The epoch (continuous GPS seconds).
 * @return Whose word it is; empty when the level is not in doubt.
 */
std::optional<RingFixOpenLevelBy> ringFixOpenLevelWord(const RingFixLevelAgreement& level, const std::string& family,
                                                       const std::string& sat, const RingFixLevelVerdict* free_links,
                                                       bool stands, bool told, double now_s);

/// @brief A settled set without the satellites told open.
/// @param rule_set  The settled rule's set of a family.
/// @param open      The satellites told open.
/// @return The satellites of @p rule_set that are not in @p open.
std::set<std::string> ringFixWithoutOpenLevels(const std::set<std::string>& rule_set, const std::set<std::string>& open);

/// @brief Write the satellites told open and the free links' clocks as lines of the chain memory section (tags RAT, RAO).
/// @param s   The state.
/// @param os  The section.
void ringFixWriteOpenLevelMemory(const RingFixOpenLevel& s, std::ostream& os);

/// @brief Read one of those lines back.
/// @param s  The state (written).
/// @param f  The line's fields.
/// @return Whether the line was one of them, whole.
bool ringFixReadOpenLevelLine(RingFixOpenLevel& s, const std::vector<std::string>& f);

/**
 * @brief The word of this epoch, after the level agreement and before the settled flags: which satellites are told open.
 *        No-op without the key.
 * @param run  The run (written: the ring fix's open levels, the RINGFIX level_open_on events).
 * @param ep   The epoch (its time and clock).
 */
void networkRingFixOpenLevel(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The other edge, after the settled flags: a satellite whose word has ended and whose flag stands again, or that is
 *        unsettled for another reason by now.  No-op without the key.
 * @param run  The run (written: the ring fix's open levels, the RINGFIX level_open_off events).
 * @param ep   The epoch (its time and clock).
 */
void networkRingFixOpenLevelRaise(NetworkRun& run, const NetworkEpoch& ep);

/// @brief The run-end text, without the log's prefix.
/// @param s The state at the run's end.
/// @return The line.
std::string ringFixOpenLevelRunEndText(const RingFixOpenLevel& s);

}  // namespace GnssProcessor
