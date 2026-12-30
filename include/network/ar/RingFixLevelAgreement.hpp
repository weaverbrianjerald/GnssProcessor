#pragma once
/**
 * @file RingFixLevelAgreement.hpp
 * @brief The level agreement of the ring fix (@c network.ring_fix.level_agreement): a satellite whose free links agree on
 *        one fraction of a cycle has its tie to the tree moved onto one of them, by a known step.
 *
 * A satellite that one station ties to the network takes that station's error (its held coordinate, its wet delay) as the
 * level of its phase bias.  The level is carried almost without process noise, so its stated error falls as if the
 * station's error averaged out, and every other link of the satellite then stands off the integers by the same part of a
 * cycle and is refused (@ref kRingFixMaxFracCyc).  A change of the tie keeps the level: the new edge joins with a known step
 * of 0.  Nothing in the data's own weight moves it back in less than an hour or two.
 *
 * ## The rule
 *
 * Every epoch, after the decisions, per pair family and satellite of its tree.  The free links are the links with a valid
 * gate reading that are not held and whose station does not hang below the satellite (a station below it carries the same
 * error, so its link says nothing).  The satellite AGREES (@ref ringFixLevelVerdict) when
 *
 *   - it has at least @ref kRingFixLevelMinLinks free links, and at least @ref kRingFixLevelFreePerHeld times its held ones,
 *   - the circular spread of their signed ionosphere-free fractions n_if - n1 is under @ref kRingFixLevelMaxSpreadCyc,
 *   - their circular mean is over @ref kRingFixLevelMinOffsetCyc and over @ref kRingFixLevelSigmas times the median of their
 *     stated sigmas, and
 *   - their common wide-lane fraction is within @ref kRingFixLevelMaxWlCyc (a satellite whose wide lane stands off as well
 *     is another fault, and is counted and left alone).
 *
 * An agreement that stands @ref kRingFixLevelStandS without a break asks the next election for a move; the satellite is not
 * asked for again within @ref kRingFixLevelHoldoffS.
 *
 * A request that the election turns down before it touches the tree, or whose family is not elected, moved nothing and gives
 * the hold-off back (@ref ringFixLevelGiveBack).  What keeps a lasting cause from a request at every epoch is the standing
 * time: the request ended the agreement, so the next one comes after another @ref kRingFixLevelStandS of it.
 *
 * ## The move
 *
 * The election (network/solve/ChainDatum.cpp, the level row) hangs the satellite on the chosen link at that link's own
 * integers, in both bands, with a KNOWN step: what takes the link's carried float onto its integer.  The shift walk then moves
 * every carried value of the satellite, and of whatever hangs below it, by that step.  Nothing is erased and no link's window
 * starts again.  A branch below the satellite that a held link ties to the rest of the network loses its edge to the
 * satellite (@ref ringFixLevelUnseat): it is held in place by that link and must not follow.
 *
 * ## The edges (standing invariant 7)
 *
 * The epoch of the move, before PASS B (@ref networkRingFixHoldLevelMoves): a held link that the step took off its integer is
 * released, its float re-opened, to be decided again; the arcs that were the satellite's tree edges keep no integer from their
 * old pins (networkRingFixHoldInherit).  The moved satellites' phase biases reach receivers with the discontinuity mark
 * (NetworkCarryState::chain_release_keys).  RINGFIX events level_agree_on / level_agree_off, level_move, level_applied /
 * level_missed and release (cause level); counters and a run-end line.
 *
 * ## A datum receiver in question
 *
 * The rule says that a satellite and the integers of the stations that vote on it disagree, not which of them is wrong.  While
 * a datum receiver is in question, or has left and its satellites are not settled, the rule reads only the links, free and held,
 * of stations that do not rest on that receiver: network/ar/RingFixLevelGuard.hpp.
 *
 * The clocks (since when a satellite agrees, its last move), a requested move and a guard are in the snapshot's chain memory section.
 * Off (default): nothing is read, written or printed.  @c network.ring_fix.reattach, the earlier re-attachment of untied
 * satellites, is another mechanism with its own state; the loader refuses the two together.
 */

#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct ChainEdgeObs;             // network/solve/ChainFrame.hpp
struct NetworkEpoch;             // network/driver/Epoch.hpp
struct NetworkRingFix;           // network/ar/RingFix.hpp
struct NetworkRun;               // network/driver/Run.hpp
struct RingFixDecideReadings;    // network/ar/RingFixDecide.hpp

/// The fewest free links that can agree.
inline constexpr std::size_t kRingFixLevelMinLinks = 5;
/// The free links a satellite needs per held link: the held ones are contradicted by the move.
inline constexpr std::size_t kRingFixLevelFreePerHeld = 3;
/// The largest circular standard deviation of the free links' ionosphere-free fractions (cycles).
inline constexpr double kRingFixLevelMaxSpreadCyc = 0.10;
/// The smallest common fraction that moves a level (cycles).
inline constexpr double kRingFixLevelMinOffsetCyc = 0.15;
/// The common fraction exceeds this many times the median stated sigma of the free links.
inline constexpr double kRingFixLevelSigmas = 3.0;
/// The largest common wide-lane fraction, and the largest one of the chosen link (cycles): the bound within which the reference
/// files let a link's wide lane be decided (network.ring_fix.wl_frac_max), so that the pair's wide lane is the right whole number.
inline constexpr double kRingFixLevelMaxWlCyc = 0.25;
/// Two links whose distances from the common fraction differ by less than this are equally near (cycles): above a double's rounding.
inline constexpr double kRingFixLevelTieCyc = 1e-9;
/// How long the agreement stands without a break before the move is asked for (s).
inline constexpr double kRingFixLevelStandS = 600.0;
/// A time without a reading longer than this breaks the agreement (s).
inline constexpr double kRingFixLevelBreakS = 120.0;
/// How long after a move its satellite is not moved again (s); a request that moved nothing does not count.
inline constexpr double kRingFixLevelHoldoffS = 5400.0;
/// The part of a cycle by which a frame step may miss a whole number and still leave a held integer standing.
inline constexpr double kRingFixLevelStepTolCyc = 0.01;

/// One free link of a satellite, as the rule reads it.
struct RingFixLevelLink {
    int       station{-1};      ///< The link's station (roster index).
    double    frac_if{0.0};     ///< Its ionosphere-free fraction n_if - n1 (cycles of band 1, [-0.5, 0.5]).
    double    frac_wl{0.0};     ///< Its wide-lane fraction (f1 - f2) - wl (cycles, [-0.5, 0.5]).
    double    sigma_if{0.0};    ///< The stated sigma of @ref frac_if (cycles).
    long long n1{0};            ///< The gate's nearest band-1 integer.
    long long n2{0};            ///< The band-2 integer of the same pair (n1 - wl).
    bool      may_host{true};   ///< The satellite may be hung on it (its station is not barred from the datum roles).
};

/// Why a satellite's free links do or do not ask for a move.
enum class RingFixLevelCause {
    Agree,       ///< They agree on a common fraction that is no integer.
    Few,         ///< Too few free links, or too few beside the held ones.
    Spread,      ///< They disagree.
    Small,       ///< They agree on a fraction within the bound or their sigma: the level stands or converges.
    WideLane,    ///< Their common wide-lane fraction is off as well.
    NoHost,      ///< They agree, and none of them may carry the satellite.
};
/// The number of causes.
inline constexpr std::size_t kRingFixLevelCauseCount = 6;

/// The rule's reading of one satellite at one epoch.
struct RingFixLevelVerdict {
    RingFixLevelCause cause{RingFixLevelCause::Few};
    std::size_t n_free{0};       ///< The free links read.
    std::size_t n_held{0};       ///< The held links beside them.
    double common_if{0.0};       ///< The circular mean of the ionosphere-free fractions (cycles, (-0.5, 0.5]).
    double spread_if{0.0};       ///< Their circular standard deviation (cycles).
    double sigma_if{0.0};        ///< The median of their stated sigmas (cycles).
    double common_wl{0.0};       ///< The circular mean of the wide-lane fractions (cycles).
    int    host{-1};             ///< The chosen link, an index into the links (-1 unless @ref cause is Agree).
};

/**
 * @brief The rule on one satellite's free links.
 *
 * The host is the link nearest the common fraction among those that may host, whose stated sigma is at most the median and whose
 * wide-lane fraction is within @ref kRingFixLevelMaxWlCyc; ties by the lower index.
 *
 * @param links   The satellite's free links.
 * @param n_held  Its held links, those of stations below it left out.
 * @return The reading.
 */
RingFixLevelVerdict ringFixLevelVerdict(const std::vector<RingFixLevelLink>& links, std::size_t n_held);

/// What hangs below one satellite in one band's tree: each vertex with the station, a child of the satellite, whose branch it is in.
struct RingFixLevelSide {
    std::map<int, int>         station_branch;   ///< Station (roster index) -> the branch's top station.
    std::map<std::string, int> sat_branch;       ///< Satellite -> the branch's top station.
};

/**
 * @brief The vertices below a satellite in one band's trees.
 * @param edges   The epoch's tree edges, parents before children (ChainEpochObs::edges).
 * @param sat     The satellite.
 * @param signal  The band's signal.
 * @return The side; empty when nothing hangs below the satellite.
 */
RingFixLevelSide ringFixLevelSideOf(const std::vector<ChainEdgeObs>& edges, const std::string& sat, const std::string& signal);

/**
 * @brief The branches that must not follow a move: a held link ties them to the rest of the network.
 *
 * A branch with a held link to a vertex outside the satellite's side is tied; so is one with a held link to a tied branch.
 *
 * @param side  The satellite's side.
 * @param sat   The satellite (a held link on it ties no branch).
 * @param held  The family's held links, (station, satellite).
 * @return The top stations of the tied branches.
 */
std::set<int> ringFixLevelUnseat(const RingFixLevelSide& side, const std::string& sat,
                                 const std::vector<std::pair<int, std::string>>& held);

/// A move the rule asks of the next election.
struct RingFixLevelMove {
    std::string   family;            ///< The pair family, "<constellation key>:<signal 1>/<signal 2>".
    std::string   sig1, sig2;        ///< Its two signals.
    int           station{-1};       ///< The station of the chosen link (roster index).
    long long     n1{0}, n2{0};      ///< The integers the new edge is pinned at (cycles of band 1 and band 2).
    double        common_if{0.0};    ///< The common fraction that asked for it (cycles).
    std::set<int> unseat;            ///< The stations whose edge to the satellite is given up with it.
    // The vote, for a guard that begins at this very epoch (network/ar/RingFixLevelGuard.hpp); not in the snapshot.
    std::vector<RingFixLevelLink> votes;           ///< The free links that voted.
    std::vector<int>              held_stations;   ///< The stations that hold the satellite, those below it left out.
};

/// @brief Hangs a request on one of the links that voted for it.
/// @param m          The request (written: its station, its integers, its common fraction).
/// @param host       The link.
/// @param common_if  The common fraction of the votes that chose it (cycles).
void ringFixLevelHang(RingFixLevelMove& m, const RingFixLevelLink& host, double common_if);

/// The guard of one pair family against a datum receiver in question (network/ar/RingFixLevelGuard.hpp).
struct RingFixLevelGuard {
    int                           receiver{-1};   ///< The receiver (roster index).
    double                        since_s{0.0};   ///< When the guard began (continuous GPS seconds).
    std::set<std::string>         firm;           ///< The satellites whose levels do not rest on the receiver: a station that holds one votes.
    std::set<std::string>         open;           ///< The satellites whose levels do, and are not settled again.
    std::map<std::string, double> seen_s;         ///< When each was last in the tree (continuous GPS seconds).
    /// Satellite -> since when, and when last, all its votes agree and those that count do not (s): the refusals' clock.  Nothing
    /// is decided by it; not in the snapshot.
    std::map<std::string, std::pair<double, double>> outvoted_s;
};

/// What the election did with a move, per band.
struct RingFixLevelOutcome {
    std::string family, sat, signal;   ///< The family, the satellite and the band's signal.
    int         station{-1};           ///< The station of the chosen link.
    bool        applied{false};        ///< The satellite hangs on it by a known step.
    double      step_m{0.0};           ///< That step of its phase bias (m).
    std::string cause;                 ///< Why not, when not applied.
};

/// The run's counts of the rule.
struct RingFixLevelCounters {
    long long sat_epochs{0};                                  ///< Satellite-epochs read.
    std::array<long long, kRingFixLevelCauseCount> by_cause{};   ///< ... by cause.
    long long agreements{0};                                  ///< Agreements begun.
    long long held_off{0};                                    ///< Satellite-epochs that asked within the hold-off.
    long long requested{0};                                   ///< Moves asked of the election.
    long long applied{0};                                     ///< Band-moves applied by a known step.
    long long missed{0};                                      ///< Band-moves not applied.
    long long given_back{0};                                  ///< Hold-offs given back: requests that moved nothing.
    long long unseated{0};                                    ///< Branches that gave up their edge to a moved satellite.
    long long released{0};                                    ///< Held links released because the step took them off their integer.
    long long not_inherited{0};                               ///< Old tree edges of a moved satellite that keep no integer.
    long long marked{0};                                      ///< Satellite signals sent to receivers with the mark for a move.
    std::map<std::string, int> moves_of;                      ///< Satellite -> its moves asked for.
    // The guard against a datum receiver in question.
    long long guard_begun{0};                                 ///< Guards begun.
    long long guard_idle{0};                                  ///< Questions to a datum receiver that left no satellite in doubt.
    double    guard_minutes{0.0};                             ///< Minutes of the guards that ended.
    long long refused{0};                                     ///< Requests refused: too few of their votes counted.
    std::map<std::string, int> refused_of;                    ///< Satellite -> its requests refused.
};

/// The rule's state (NetworkRingFix::level).
struct RingFixLevelAgreement {
    bool on{false};   ///< @c network.ring_fix.level_agreement.
    // Carried from epoch to epoch, and in the snapshot's chain memory section.
    std::map<std::pair<std::string, std::string>, std::pair<double, double>> agree_s;   ///< (family, satellite) -> agrees since, last read (s).
    std::map<std::pair<std::string, std::string>, double> last_move_s;                  ///< (family, satellite) -> its last move, or a request not answered yet (s).
    std::map<std::string, RingFixLevelMove> moves;   ///< Satellite -> the move asked of the next election.
    std::map<std::string, RingFixLevelGuard> guards;   ///< Pair family -> the guard that stands.
    std::map<std::string, std::pair<int, double>> guarded_question;   ///< Pair family -> the last question that had a guard: its station, when it was opened (s).
    std::vector<RingFixLevelOutcome> outcomes;       ///< What this epoch's election did with the moves (replaced by every election).
    RingFixLevelCounters counters;

    /// @brief Whether this epoch's election moved a satellite.
    /// @param sat The satellite.
    /// @param signal One of its signals.
    /// @return True when the band's move was applied.
    bool movedNow(const std::string& sat, const std::string& signal) const;
};

/**
 * @brief One satellite's clock: the agreement's start, its break and the request.
 * @param s        The rule's state (written: agree_s, last_move_s, counters).
 * @param key      (family, satellite).
 * @param agree    Whether the satellite agrees at this epoch.
 * @param now_s    The epoch (continuous GPS seconds).
 * @param began    Out: an agreement began at this epoch.
 * @param ended    Out: an agreement ended at this epoch.
 * @return True when the move is to be asked for now.
 */
bool ringFixLevelClock(RingFixLevelAgreement& s, const std::pair<std::string, std::string>& key, bool agree, double now_s,
                       bool& began, bool& ended);

/**
 * @brief Gives a satellite's hold-off back: its request moved nothing, so another agreement of the standing time may ask again.
 *        Not for a move that one of the election's other rows took over: the satellite's tie may have changed there.
 * @param s The rule's state (written: last_move_s, counters).
 * @param m The request.
 * @param sat Its satellite.
 */
void ringFixLevelGiveBack(RingFixLevelAgreement& s, const RingFixLevelMove& m, const std::string& sat);

/// @brief Write the rule's clocks, requests and guards as lines of the chain memory section (tags RAA, RAL, RAM, RAU, RAG, RAS, RAQ).
/// @param s   The state.
/// @param os  The section.
void ringFixWriteLevelMemory(const RingFixLevelAgreement& s, std::ostream& os);

/// @brief Read one of those lines back.
/// @param s  The state (written).
/// @param f  The line's fields.
/// @return Whether the line was one of the rule's, whole.
bool ringFixReadLevelLine(RingFixLevelAgreement& s, const std::vector<std::string>& f);

/**
 * @brief The rule's epoch step in the ring fix's decision seam, after the decisions: every satellite's reading, the clocks and
 *        the requests to the next election.
 * @param run       The run (written: the ring fix's level state; the RINGFIX events).
 * @param ep        The epoch: its chain record and clock.
 * @param readings  The ring fix's readings (the links and their gates).
 */
void networkRingFixLevelAgreement(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings);

/**
 * @brief The hold stage of a move, before PASS B: the election's outcomes as events, and every held link that an applied step
 *        took off its integer released and its float re-opened.  No-op without a move at this election.
 * @param run  The run (written: the links, their carried entries, the counters, the RINGFIX level_applied, level_missed and
 *             release events).
 * @param ep   The epoch: its chain record (the frame steps) and clock.
 */
void networkRingFixHoldLevelMoves(NetworkRun& run, const NetworkEpoch& ep);

/// @brief The rule's run-end text, without the log's prefix.
/// @param s The state at the run's end.
/// @return The line.
std::string ringFixLevelRunEndText(const RingFixLevelAgreement& s);

}  // namespace GnssProcessor
