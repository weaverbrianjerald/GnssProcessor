#pragma once
/**
 * @file RingFixHold.hpp
 * @brief The ring fix's hold epoch before PASS B as named stages: the chain's cuts, the held
 *        links through them, the links that entered the tree, the pinned root handovers, the
 *        release step, the cascades' releases, the old hosts, the targets for the next epoch and
 *        the hold table PASS B folds.
 *
 * networkRingFixHoldEpoch (network/ar/RingFixSeams.cpp, declared in network/ar/RingFix.hpp) gates
 * on the ring fix's state and calls the stages in this order:
 *
 *   stage                               what it does
 *   networkRingFixHoldTruth             the truth's arcs of this epoch (simulation only)
 *   networkRingFixHoldCuts              1. the cuts of the chain record's releases, each with whether its
 *                                          entry's held integer is the known step
 *   networkRingFixHoldThroughCuts       2. the near-null guard's moved chords re-opened, then the held links
 *                                          through the cuts: re-expressed by a known step, released across an
 *                                          unknown one; the held-first re-attachment rows
 *   networkRingFixHoldPlantToTree       3a. a planted wrong hold at the moment a held link enters the tree
 *                                          (network.inject ring_fix_plant mode to_tree, simulation only)
 *   networkRingFixHoldToTree            3. a held link that became a tree edge leaves the held set
 *   networkRingFixHoldRoots             4. a held link kept through a root handover the root row pinned
 *   networkRingFixHoldReleases          5. the response to a tracking break of a link's own, then the release step
 *   networkRingFixHoldTreeEdgeCuts      5b. the cuts of the tree-edge test this election read: their outcome, the
 *                                          link's carried entries re-opened, its integers barred
 *   networkRingFixHoldCascadeReleases   6. the cascades' releases
 *   networkRingFixHoldPlant             6b. a planted wrong hold (network.inject kind ring_fix_plant,
 *                                          simulation only; no-op without one)
 *   networkRingFixHoldInherit           7. the old hosts: last epoch's tree edges that are chords now
 *   networkRingFixHoldTargets           8. this epoch's targets, for the next epoch's old hosts
 *   networkRingFixHoldTable             9. the hold table PASS B folds
 *
 * The order is load-bearing:
 *   - The cuts (1) come before every stage that reads them (2, 6, 7).
 *   - The near-null re-opens come before the cuts apply (2): a re-open sets a link's re-base flag,
 *     which a cut release clears.
 *   - The cuts apply (2) before the tree edges leave the held set (3), and both before the release
 *     step (5): the release step's two chain inputs (a tree edge now, a vertex on a cut's moved
 *     side) are then false, and its chain cause is a root change alone.
 *   - A plant at the tree entry (3a) reads the link while it is still held, before it leaves the held set (3).
 *   - A pinned root handover (4) moves the link's root before the release step (5) compares it.
 *   - The tree-edge test's cuts (5b) re-open the cut link's carried entries as the release step's
 *     releases do, and come before the old hosts (7), which leave a link cut in this epoch unheld.
 *   - The release step (5) comes before the cascades' releases (6): a cascade link is released with
 *     its pair.
 *   - A planted wrong hold (6b) lands after every release (5, 6) and before the hold table (9), so it
 *     is planted only on a link still held in this epoch and enters this epoch's hold rows.
 *   - The old hosts (7) read the previous epoch's targets, which the targets stage (8) replaces.
 *   - The hold table (9) is last: it holds every link the earlier stages left held.
 *
 * Every stage is called by networkRingFixHoldEpoch after its gate, with the ring fix armed
 * (run.ctx.carry.ring_fix is not null); each binds the ring fix's state in its opening block.
 */

#include "network/ar/RingFix.hpp"   // NetworkRingFix, RingFixCut, RingFixLinkId; net::ArcTuple

#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;      // network/driver/Run.hpp
struct NetworkEpoch;    // network/driver/Epoch.hpp
struct ChainEpochObs;   // network/solve/ChainFrame.hpp

/// What the hold epoch's stages read from the chain record: its tree arcs, chords, roots and depths.
struct RingFixChainFacts {
    std::set<net::ArcTuple> tree;    ///< Tree edges (station, satellite, signal).
    std::set<net::ArcTuple> chords;  ///< Chords (station, satellite, signal).
    /// group -> vertex key -> its component's root receiver.
    std::map<std::string, std::map<std::string, std::string>> root_of;
    /// group -> vertex key -> its depth below its component's root.
    std::map<std::string, std::map<std::string, int>> depth_of;
    /// @brief A link's ring in a group (the larger depth of its two vertices; -1 when unknown).
    /// @param g The group. @param r The receiver key. @param v The satellite key. @return The ring.
    int ring(const std::string& g, const std::string& r, const std::string& v) const {
        const auto gi = depth_of.find(g);
        if (gi == depth_of.end()) return -1;
        const auto a = gi->second.find(r), b = gi->second.find(v);
        if (a == gi->second.end() || b == gi->second.end()) return -1;
        return std::max(a->second, b->second);
    }
    /// @brief The root of a vertex's component in a group ("" when unknown).
    /// @param g The group. @param v The vertex key. @return The root receiver's name.
    std::string root(const std::string& g, const std::string& v) const {
        const auto gi = root_of.find(g);
        if (gi == root_of.end()) return {};
        const auto vi = gi->second.find(v);
        return vi == gi->second.end() ? std::string{} : vi->second;
    }
};

/**
 * @brief The facts of a chain record: every tree edge with its root and depth, every chord.
 * @param obs The epoch's chain record; null or not armed gives empty facts.
 * @return The record's tree arcs, chords, roots and depths by group.
 */
RingFixChainFacts ringFixChainFacts(const ChainEpochObs* obs);

/**
 * @brief The truth's arcs (simulation only, network.ring_fix.truth_root): every (receiver,
 *        satellite) the slip channel modelled this epoch, the rows network_slip_raw.csv writes,
 *        observed for the truth audit in each epoch's frame.
 *
 * Returns at once without the truth or without this epoch's slip evidence.
 *
 * @param run The run. Written: the ring fix's truth. Read: run.engines.slip_qc (this epoch's rows).
 * @param ep  The epoch: ep.se.time, ep.pass_a.present.
 */
void networkRingFixHoldTruth(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Stage 1: the cuts of this epoch, one per release in the chain record.
 *
 * Each cut takes its whole moved side, the released vertex's subtree in this epoch's tree on the
 * band: a release nested below another lists only its own part, and a link from the nested part to
 * outside the outer side crosses both cuts (the steps add).  The step of a moved side is known where
 * its released edge was a usable held link; whether that held integer is the known step is
 * @ref chainEntryStep's (with network.ring_fix.entry_revalidate or a resume_response the entry's gap re-entry is asked
 * too, with the first its near-null signature as well, and each refused entry is reported once per epoch).
 *
 * @param run     The run. Written: the ring fix's counters (nested cuts, entry checks), run.traces
 *                (RINGFIX entry_refused events). Read: run.setup.stations, run.engines.slip_qc (the gap
 *                resumptions).
 * @param ep      The epoch: ep.se.time, ep.events.phase_datum.chain.
 * @param latched This epoch's latched arcs (@ref ringFixLatchedArcs).
 * @return This epoch's cuts in the record's release order; empty without an armed record.
 */
std::vector<RingFixCut> networkRingFixHoldCuts(NetworkRun& run, const NetworkEpoch& ep,
                                               const std::set<net::ArcTuple>& latched);

/**
 * @brief Stage 2: the held links through the cuts.
 *
 * First the chords the near-null guard moved after the last solve (network.ring_fix.nn_guard) have
 * their carried entries re-opened as at a release, so that the hold rows at their new integers
 * re-level them, and their re-base flag set.  Then @ref ringFixApplyCuts re-expresses the held links
 * crossing a known cut and releases those crossing an unknown one; each released link's carried
 * entries are re-opened and an event names it; a suspension a cut separates ends (resume_clear).  Last, one
 * re-attachment row per entry the walk took through a held link first (network.ring_fix.held_first), naming the link
 * and the number of held links kept across its cuts.
 *
 * @param run     The run. Written: the ring fix's links, re-opens and counters, the released links'
 *                carried entries (@ref networkRingFixReopenCarry), run.traces (RINGFIX release, reexpress,
 *                reattach and resume_clear events). Read: run.setup.stations.
 * @param ep      The epoch: ep.se.time, ep.clock.pl_now_s.
 * @param latched This epoch's latched arcs.
 * @param cuts    This epoch's cuts (stage 1).
 */
void networkRingFixHoldThroughCuts(NetworkRun& run, const NetworkEpoch& ep, const std::set<net::ArcTuple>& latched,
                                   const std::vector<RingFixCut>& cuts);

/**
 * @brief Stage 3: a held link that became a tree edge leaves the held set (the chain pins it).
 *
 * With the settled flags (network.ring_fix.settled_flags) the edge is certified for the settled set
 * while it stays in the tree.
 *
 * @param run   The run. Written: the ring fix's links, certified edges and counters, run.traces
 *              (RINGFIX to_tree events). Read: run.setup.stations.
 * @param ep    The epoch: ep.se.time, ep.clock.pl_now_s.
 * @param facts The chain record's facts (its tree arcs).
 */
void networkRingFixHoldToTree(NetworkRun& run, const NetworkEpoch& ep, const RingFixChainFacts& facts);

/// The fewest crossing chords at the tree entry for a plant at "any" station (mode to_tree): the fewest at which the
/// tree-edge test's flag can fire (its null's quantile is 1 below 12).
inline constexpr int kRingFixPlantMinCrossing = 12;

/**
 * @brief Stage 3a: a wrong hold planted at the moment a held link enters the chain's tree (network.inject kind
 *        ring_fix_plant with mode to_tree; simulation only, the loader requires network.ring_fix.truth_root).
 *
 * Each staged plant of this mode fires at the first epoch at which a held link of its station and satellite (or,
 * with station "any", the first held link, of the system a one-letter satellite names or of any with "any", whose
 * band-1 edge is crossed by at least @ref kRingFixPlantMinCrossing chords of the record) is a band-1 tree edge of
 * this election: its band-1 held integer, its band-1 carried entry, the
 * band-1 pin target of this epoch and that pin's remembered target move by the plant's delta (cycles, times the
 * band-1 wavelength).  The wide lane then carries the wrong integer, the carry agrees with it, and the next
 * election's kept row keeps the moved target: a wrong hold that survives as a tree edge.  The chain record of this
 * epoch still shows the target the election wrote.  A plant whose link does not enter the tree stays staged; one
 * that never fires fails the run at its end.  With no such plant staged nothing is read or written.
 *
 * @param run   The run. Written: the planted link's held band-1 integer, the band-1 carried entry and remembered
 *              target (run.ctx.entities.arcs), the band-1 pin target (run.setup.stations), run.ctx.inject (the
 *              event's ledger), run.traces (an INJECT ring_fix_plant event).
 * @param ep    The epoch: ep.se.time, ep.events.phase_datum.chain (the chords that cross the entering edge).
 * @param facts The chain record's facts (its tree arcs).
 */
void networkRingFixHoldPlantToTree(NetworkRun& run, const NetworkEpoch& ep, const RingFixChainFacts& facts);

/**
 * @brief Stage 4: a held link whose component's root changed in a handover the root row pinned at
 *        the carried receiver phase bias keeps the frame: its remembered root becomes the new one.
 *
 * Returns at once without an armed record or without root handovers in it.
 *
 * @param run   The run. Written: the ring fix's links (their roots) and counters.
 * @param ep    The epoch: ep.events.phase_datum.chain (its root handovers).
 * @param facts The chain record's facts (the roots by vertex).
 */
void networkRingFixHoldRoots(NetworkRun& run, const NetworkEpoch& ep, const RingFixChainFacts& facts);

/**
 * @brief Stage 5: the response to a tracking break of a link's own (@ref ringFixResumeStep), then the release step
 *        (@ref ringFixReleaseStep), over every held link's reading.
 *
 * Both re-open a released link's carried entries, unless something re-levelled them since the decision.  A refloat's
 * drop already ran (the floor still binds where it left the entry tighter); a slip's own drop follows this stage, in
 * the vehicle's drop pass (networkAmbFloatDropEpoch).
 *
 * @param run     The run. Written: the ring fix's links and counters, the links' carried entries, run.traces (RINGFIX
 *                release and resume_* events). Read: run.setup.stations, the carried entries, the gap resumptions.
 * @param ep      The epoch: ep.se.time, ep.clock.pl_now_s.
 * @param facts   The chain record's facts (chords and roots; for a suspended link its tree arcs).
 * @param latched This epoch's latched arcs.
 */
void networkRingFixHoldReleases(NetworkRun& run, const NetworkEpoch& ep, const RingFixChainFacts& facts,
                                const std::set<net::ArcTuple>& latched);

/**
 * @brief Stage 5b: the tree-edge cuts this election read (chainArcCut), requests of network.ring_fix.tree_edge_test
 *        ("cut"), of network.ring_fix.link_iono_screen and of the test after a stop (network/ar/RingFixStopTest.hpp).
 *
 * Each takes its outcome from the chain record: released in place when the slip row released the edge for the cut,
 * de-seated when the edge lost its seat, gone when neither (the edge had left the tree by itself).  A request of the
 * test after a stop gets that answer and nothing more (networkRingFixStopEdgeAnswered).  For the others the link's two
 * carried entries re-open (as a release's do) and, when the request read both pins (the screen's does not), their
 * integers are barred for @ref kRingFixTreeEdgeBarS; a TREE_EDGE cut event names the edge, the score, the outcome and
 * the bar.  The request moves to the cut records, followed under "cut" to the link's return as a chord and its next
 * decision; the screen's are counted in its own counters as well.  No-op without a pending request.
 *
 * @param run   The run. Written: the ring fix's tree-edge state and counters, the links' bars, the carried entries
 *              (networkRingFixReopenCarry), run.traces (TREE_EDGE cut events). Read: run.setup.stations.
 * @param ep    The epoch: ep.se.time, ep.clock.pl_now_s, ep.events.phase_datum.chain (de-seats and releases).
 * @param facts The chain record's facts (its tree arcs).
 */
void networkRingFixHoldTreeEdgeCuts(NetworkRun& run, const NetworkEpoch& ep, const RingFixChainFacts& facts);

/**
 * @brief Stage 6b: a wrong hold planted by the event injector (network.inject kind ring_fix_plant;
 *        simulation only, the loader requires network.ring_fix.truth_root).
 *
 * Each staged plant (mode to_tree apart, which is stage 3a's) fires at the first epoch at which the ring fix holds a
 * link of its station and satellite (the first such link in the links' order): both bands' held integers are shifted
 * by the plant's delta, and the hold stays at the shifted integers until a release.  With mode "chord"
 * both bands' carried entries move with them (delta times each band's wavelength), so the carry
 * does not contradict the wrong hold.  A plant whose link is not held stays staged for the next
 * epoch; one that never fires fails the run at its end (the injector's rule).  With no plant
 * staged (every run without the event) nothing is read or written.
 *
 * @param run The run. Written: the planted link's held integers, mode chord its carried entries
 *            (run.ctx.entities.arcs), run.ctx.inject (the event's ledger), run.traces (an INJECT
 *            ring_fix_plant event). Read: run.setup.stations.
 * @param ep  The epoch: ep.se.time.
 */
void networkRingFixHoldPlant(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Stage 6: the cascades' releases (network.ring_fix.cascade).
 *
 * A held cascade link whose third-signal arc is a tree edge of its band this epoch moves to the tree: counted as
 * to_tree, the carried entry kept (the tree edge pins it at the held integer) and, under the settled flags, the edge
 * certified, as the pair's links move to the tree (@ref networkRingFixHoldToTree).  Otherwise it is released with its
 * pair, at a slip of its third signal, when its satellite's band-5 phase bias starts to drift, by its monitor, after a
 * gap, or across a cut of the third band (the first cause that applies); each such release re-opens its carried entry.
 *
 * @param run     The run. Written: the ring fix's cascade links and counters, certified edges and cut candidates, the
 *                third signals' carried entries, run.traces (RINGFIX cascade_release and cascade_to_tree events).
 *                Read: run.setup.stations.
 * @param ep      The epoch: ep.se.time, ep.clock.pl_now_s.
 * @param facts   This epoch's chain facts (its tree edges).
 * @param latched This epoch's latched arcs.
 * @param cuts    This epoch's cuts (stage 1).
 */
void networkRingFixHoldCascadeReleases(NetworkRun& run, const NetworkEpoch& ep, const RingFixChainFacts& facts,
                                       const std::set<net::ArcTuple>& latched, const std::vector<RingFixCut>& cuts);

/**
 * @brief Stage 7: the old hosts, last epoch's tree edges that are chords of their pair family now,
 *        held at their previous targets moved by the known steps of this epoch's cuts
 *        (@ref ringFixInherit).  At a station with an open question (network.station_verdict_ask) an old
 *        host keeps no integer and its float is opened.
 *
 * Returns at once without previous targets or without an armed record.
 *
 * @param run     The run. Written: the ring fix's links and counters, the question's counter, the opened
 *                floats (networkRingFixReopenCarry), run.traces (RINGFIX hold events with the action
 *                inherit, not_inherited). Read: run.setup.stations, the station table.
 * @param ep      The epoch: ep.se.time, ep.clock.pl_now_s, ep.events.phase_datum.chain.
 * @param facts   The chain record's facts (tree arcs, chords, rings and roots).
 * @param latched This epoch's latched arcs.
 * @param cuts    This epoch's cuts (stage 1).
 */
void networkRingFixHoldInherit(NetworkRun& run, const NetworkEpoch& ep, const RingFixChainFacts& facts,
                               const std::set<net::ArcTuple>& latched, const std::vector<RingFixCut>& cuts);

/**
 * @brief Stage 8: this epoch's tree-edge targets (cycles), for the next epoch's old hosts.
 *
 * Returns at once without an armed record (the previous targets are then kept).
 *
 * @param run The run. Written: the ring fix's previous targets.
 * @param ep  The epoch: ep.events.phase_datum.chain (its edges).
 */
void networkRingFixHoldTargets(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Stage 9: the hold table PASS B folds, emptied and rebuilt: lambda times the integer of
 *        both bands of every held link and of the third band of every held cascade link.
 *
 * Reads no epoch group.
 *
 * @param run The run. Written: the ring fix's hold table.
 */
void networkRingFixHoldTable(NetworkRun& run);

/**
 * @brief networkRingFixReopenCarry (below the next function): re-opens the carried entry of one signal of a link.
 *
 * The entry is re-opened when nothing re-levelled it since @p stamp, and also, on the float vehicle,
 * when what did (a refloat's drop) left it tighter than the release floor
 * (@ref kRingFixReleaseFloorM2): an entry born under the hold (held from its first stash, or
 * re-created after a cut erased it) has the hold's own variance as its birth variance, which a drop
 * restores.  On the float vehicle the entry takes the vehicle's bounded drop to at least the release floor; on the
 * leveling vehicle a stale entry is erased.  Called by stages 2, 5, 5b and 6, the network stop and the station release.
 *
 * @param run   The run. Written: the link's carried entry, the ring fix's re-open counters, the carry-state
 *              trace (network.trace_amb_state). Read: the float vehicle's knobs, run.config (the code
 *              elevation power), run.setup.stations, the loop epoch count.
 * @param ep    The epoch: ep.se.time, ep.clock.pl_now_s.
 * @param id    The link.
 * @param sig   The link's signal whose entry is re-opened.
 * @param stamp The entry's re-level stamp at the link's decision (+infinity: re-open in any case).
 */
/**
 * @brief The RINGFIX rows of the response to a tracking break (network.ring_fix.resume_response): a release as a
 *        @c release row with cause @c resume, a suspension as @c resume_suspend, an ended suspension as
 *        @c resume_clear with its verdict; each names the station, the satellite, the signals, the held integers,
 *        the class, the carry (bridged or fresh), the geometry-free change, the gap and the loss-of-lock bit.
 *        Nothing is written for an empty list (always, with the key off).
 * @param run   The run (its traces are written; the station names are read).
 * @param ep    The epoch (its time).
 * @param edges The edges of the epoch's stage.
 */
void networkRingFixTraceResumeEdges(NetworkRun& run, const NetworkEpoch& ep, const std::vector<RingFixResumeEdge>& edges);

void networkRingFixReopenCarry(NetworkRun& run, const NetworkEpoch& ep, const RingFixLinkId& id,
                               const std::string& sig, double stamp);

/**
 * @brief Releases one held cascade link: its state, its third signal's carried entry (re-opened against its stamp),
 *        its counter by cause and its RINGFIX @c cascade_release row.
 *
 * Called by the hold epoch's cascade stage for each of its causes and by the stop of the whole network
 * (@ref networkRingFixNetworkStop, cause @c resume).
 *
 * @param run   The run. Written: the cascade link and its counters, its carried entry, run.traces. Read: the station names.
 * @param ep    The epoch: ep.se.time, ep.clock.pl_now_s.
 * @param id    The cascade link (station, satellite, reference, third signal), held.
 * @param c     Its cascade.
 * @param cause The cause named in the counter and the row.
 */
void networkRingFixReleaseCascadeLink(NetworkRun& run, const NetworkEpoch& ep, const RingFixLinkId& id,
                                      const RingFixCascade& c, const std::string& cause);

/**
 * @brief A parked station's links are forgotten (@ref ringFixForgetStation), with a RINGFIX @c release row of cause
 *        @c gap and @c park=1 for each held one.  Nothing without the ring fix.
 *
 * Called by the band identity check before the epoch is formed, hence the time in place of the epoch.  The station's
 * carried entries are the caller's to erase.
 *
 * @param run     The run. Written: the ring fix's links and release counters, the traces. Read: the station names.
 * @param t       The epoch.
 * @param station The station's roster index.
 * @param only    The constellation; none forgets every one.
 * @return The held links released.
 */
long long networkRingFixForgetStation(NetworkRun& run, const GnssTime& t, int station, const std::optional<System>& only);

/**
 * @brief The earthquake response opened a station: its holds decided since the event are released
 *        (@ref ringFixReleaseStationSince, cause @c opening), each link's carried entries re-opened as for every other
 *        release cause (@ref networkRingFixReopenCarry), with a RINGFIX @c release event each.
 *
 * Called at the decision, after the epoch's solve and the ring fix's decision, so the release takes effect from the
 * next epoch.  A no-op without the ring fix.
 *
 * @param run     The run. Written: the ring fix's links and release counters, the carried entries, the traces.
 * @param ep      The epoch (its time and clock).
 * @param station The station's roster index.
 * @param since_s The event's epoch (continuous GPS seconds).
 * @param systems The constellations released, by letter; empty: every one.
 * @return The held links released.
 */
long long networkRingFixReleaseStationSince(NetworkRun& run, const NetworkEpoch& ep, int station, double since_s,
                                            const std::string& systems = {});

} // namespace GnssProcessor
