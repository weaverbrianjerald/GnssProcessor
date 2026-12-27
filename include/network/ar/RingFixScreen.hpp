#pragma once
/**
 * @file RingFixScreen.hpp
 * @brief The link ionosphere screen of the ring fix (@c network.ring_fix.link_iono_screen): a pair of whole numbers
 *        whose link ionosphere stands a whole step off its neighbours' is not taken, not kept and not pinned.
 *
 * The test itself is one epoch's arithmetic (network/qc/LinkIonoScreen.hpp).  This file feeds it and acts on it.
 *
 * What it reads, each epoch after the solve: the slant ionosphere of every link whose pair is whole,
 *   - a link the ring fix holds in this epoch's solve,
 *   - a tree edge of the chain (its pair is the datum's zero on both bands),
 *   - a link about to be decided: its float's ionosphere moved to the pair it would be held at.
 *
 * What it does with a link the test names, at the same epoch:
 *
 *   | the link            | the edge that is closed                    | the edge that opens again                   |
 *   |---------------------|--------------------------------------------|---------------------------------------------|
 *   | about to be decided | refused (cause neighbours), the count of   | the ring fix's own gate; the pair it brings |
 *   |                     | equal epochs starts again                  | is tested at that epoch                     |
 *   | held                | released before the next PASS B by the     | the same                                    |
 *   |                     | monitor's path (trigger neighbours): both  |                                             |
 *   |                     | bands' carried entries open                |                                             |
 *   | a tree edge         | cut at the next election (cause            | it returns as a chord, then the same        |
 *   |                     | tree_edge_split)                           |                                             |
 *
 * The pair itself is never moved, and no waiting time is added.  A held link or tree edge that is named loses its
 * integer mark on the link-ionosphere wire in the same epoch, so a reader's surface does not take it.
 *
 * What it cannot see: a step common to all links of a station (that is the receiver's offset) or of a satellite (its
 * phase bias), which harm nothing; and any link without neighbours.  A network whose stations are far apart is
 * therefore left as it is, and the run-end report says so.
 *
 * Needs the decision rule "gated" with the order "certain" (all of an epoch's decisions are read together) and the
 * chain's slip row (the cut acts through it).  Off (default): nothing is read or written.
 */

#include "network/ar/RingFix.hpp"          // NetworkRingFix, RingFixLinkId, RingFixDecideObs, RingFixEvent
#include "network/diag/BoundedTally.hpp"   // BoundedTally
#include "network/qc/LinkIonoScreen.hpp"   // LinkIonoReading, LinkIonoState

#include <spdlog/spdlog.h>

#include <Eigen/Dense>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkConfig;        // config/NetworkConfigTypes.hpp
struct NetworkRun;           // network/driver/Run.hpp
struct NetworkEpoch;         // network/driver/Epoch.hpp
struct NetworkRunEndView;    // network/runend/RunEnd.hpp

/// Why a link's pair is whole at the epoch.
enum class RingFixScreenRole : std::uint8_t {
    Held,       ///< The ring fix holds it in this epoch's solve.
    Tree,       ///< The chain pins it on both bands.
    Candidate,  ///< It would be decided at this epoch.
};
/// Number of roles.
inline constexpr std::size_t kRingFixScreenRoleCount = 3;

/// @brief The role's name in events and run-end lines ("held", "tree", "candidate").
/// @param r The role.
/// @return Its name.
const char* ringFixScreenRoleName(RingFixScreenRole r);

/// One link of the epoch with its whole pair.
struct RingFixScreenLink {
    RingFixLinkId     id;                               ///< The link.
    RingFixScreenRole role{RingFixScreenRole::Held};    ///< Why its pair is whole.
    std::string       group;                            ///< Tree edges: the band-1 group, as the chain names it.
    double            lambda1{0.0};                     ///< Wavelength of band 1 (m).
    double            lambda2{0.0};                     ///< Wavelength of band 2 (m).
    long long         n1{0};                            ///< Band 1's whole number.
    long long         n2{0};                            ///< Band 2's whole number.
    double            iono_m{0.0};                      ///< Slant ionosphere on the reference band at that pair (m).
    double            elevation_deg{0.0};               ///< Elevation at the station (degrees).
    bool              have_truth{false};                ///< Simulation only: the link's true pair is known,
    bool              right{false};                     ///< ...and it is this one.
    LinkIonoReading   reading;                          ///< What the test says (@ref ringFixScreenStep).
    bool              at_zero{false};                   ///< Named because zero is refused, half a step not told.
};

/// One epoch of the screen: what the seam gathers, what the decision step adds, and what the test says.
struct RingFixScreenEpoch {
    bool   on{false};              ///< The key is on and the epoch covers a time (the first epoch covers none).
    double false_per_day{0.0};     ///< The refusals a day accepted (network.ring_fix.link_iono_screen_false_per_day).
    /// A decision is named as soon as zero is refused (network.ring_fix.link_iono_screen_refuse_at_zero).
    bool   refuse_at_zero{false};
    double dt_s{0.0};              ///< Seconds since the epoch before.
    std::vector<Eigen::Vector3d> ecef;   ///< Station positions by roster index (m).
    /// (station, satellite) -> the epoch's slant ionosphere on the reference band (m) and the elevation (degrees).
    std::map<std::pair<int, std::string>, std::pair<double, double>> iono;
    std::vector<RingFixScreenLink> links;   ///< The links with a whole pair and an ionosphere, tree edges first.
    std::size_t without_iono{0};   ///< Links with a whole pair and no ionosphere state this epoch: not read.
    std::size_t refused{0};        ///< Links refused at zero (named or not), over the systems.
    double      expected{0.0};     ///< Refusals this epoch's level allows for with nothing wrong.
};

/// What the screen did over the run (counters; nothing in the solve reads them).
struct RingFixScreenTally {
    long long epochs{0};                                  ///< Epochs with links read.
    long long links[kRingFixScreenRoleCount]{};           ///< Link-epochs read, by role.
    long long states[kLinkIonoStateCount]{};              ///< Link-epochs by what the test said.
    long long without_iono{0};                            ///< Links with a whole pair and no ionosphere state.
    long long refused{0};                                 ///< Refusals of zero.
    double    expected{0.0};                              ///< Refusals the levels allowed for.
    long long named[kRingFixScreenRoleCount]{};           ///< Link-epochs named, by role.
    long long named_at_zero{0};                           ///< Of the decisions: half a step could not be told.
    long long cut_requested{0};                           ///< Tree edges put to the next election.
    long long cut_waiting{0};                             ///< Tree-edge-epochs named while the edge's last cut is recent.
    long long cut_deseated{0};                            ///< Cuts that moved the satellite or station to another edge.
    long long cut_in_place{0};                            ///< Cuts with no other route: released with an unknown step.
    long long cut_gone{0};                                ///< Cuts whose edge had left the tree by itself.
    long long again_same{0};                              ///< Named links decided later at the numbers that were named.
    long long again_other{0};                             ///< ...at others: another pair, or an arc renumbered since.
    long long again_stood{0};                             ///< Of both: at a pair that stood the test at that epoch.
    long long truth_right{0};                             ///< Simulation only: link-epochs named at their true pair.
    long long truth_wrong{0};                             ///< Simulation only: link-epochs named at another pair.
    std::map<RingFixLinkId, std::pair<long long, long long>> pending;   ///< Named links not decided since: the pair named.
    std::set<int> stations_tested;                        ///< Stations with a link tested at any epoch.
    double first_tested_s{-1.0};                          ///< When a link was first tested (continuous GPS seconds).
    BoundedTally<RingFixNamedLink> named_links[kRingFixScreenRoleCount];   ///< The first links named, by role.
};

/// The screen's counters as a base of the run's service counters.
struct RingFixScreenCounters {
    RingFixScreenTally link_screen;   ///< The link ionosphere screen's counters (all zero with the key off).
};

/**
 * @brief Reads the screen's keys into the ring fix and names the rule at the run's start.
 * @param rf       The ring fix. Written: link_iono_screen, link_iono_screen_false_per_day,
 *                 link_iono_screen_refuse_at_zero.
 * @param nc       The network's configuration.
 * @param slip_row The chain's slip row is armed (the cut acts through it).
 * @param stations Stations of the network, for the start line.
 * @param log      The logger.
 * @throws std::runtime_error When the key is on and the rule, the order or the slip row it needs is not.
 */
void ringFixArmLinkIonoScreen(NetworkRingFix& rf, const NetworkConfig& nc, bool slip_row, std::size_t stations,
                              const std::shared_ptr<spdlog::logger>& log);

/**
 * @brief Adds a link to the epoch with its ionosphere at the pair (@p n1, @p n2).
 *
 * A link about to be decided is read at the pair it would take: its float's ionosphere moved from (@p o.f1, @p o.f2)
 * to that pair (@ref linkIonoPairMove).  A held link's floats are its pair already, so it is read as it is.  A link
 * without an ionosphere state this epoch is counted and left out.
 *
 * @param s    The epoch. Written: its links, or without_iono.
 * @param o    The link's reading this epoch.
 * @param role Held or Candidate.
 * @param n1   Band 1's whole number.
 * @param n2   Band 2's whole number.
 */
void ringFixScreenAdd(RingFixScreenEpoch& s, const RingFixDecideObs& o, RingFixScreenRole role, long long n1,
                      long long n2);

/**
 * @brief The test over the epoch's links, one satellite system at a time, at the level of the epoch's share of the day.
 * @param s The epoch. Written: every link's reading, refused, expected.
 */
void ringFixScreenStep(RingFixScreenEpoch& s);

/**
 * @brief Opens the epoch: the slant ionosphere of every station's satellites as solved, and the chain's tree edges.
 *
 * Returns an epoch that is off at once without the key.
 *
 * @param run The run. Read: the ring fix's keys, the estimator, the stations.
 * @param ep  The epoch after the solve: ep.solve (x_s), ep.assembly (asm_res, est_index_of), ep.pass_a.modeled (the
 *            elevations), ep.events.phase_datum.chain, ep.clock.dt.
 * @return The epoch, with its tree edges as links.
 */
RingFixScreenEpoch networkRingFixScreenOpen(const NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Acts on the epoch's named links beyond the decision step: the cut requests, the wire's marks, the events and
 *        the counters.
 * @param run       The run. Written: the ring fix's tree-edge cut requests, the link-ionosphere wire's withdrawn
 *                  marks, run.traces (RINGFIX screen_refuse, screen_release and screen_cut events), the screen's
 *                  counters. Read: run.setup.stations.
 * @param ep        The epoch: ep.se.time, ep.clock.pl_now_s.
 * @param s         The epoch as the decision step left it.
 * @param decisions This epoch's decision events (a named link's next decision is counted).
 */
void networkRingFixScreenAct(NetworkRun& run, const NetworkEpoch& ep, const RingFixScreenEpoch& s,
                             const std::vector<RingFixEvent>& decisions);

/**
 * @brief The run-end report's text, without its lead.
 * @param t        The counters.
 * @param stations Station names by roster index.
 * @return The lines, in print order.
 */
std::vector<std::string> ringFixScreenRunEndText(const RingFixScreenTally& t, const std::vector<std::string>& stations);

/**
 * @brief The screen's run-end report. Prints nothing with the key off.
 * @param v The run at its end.
 * @return 0.
 */
int networkRingFixScreenRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
