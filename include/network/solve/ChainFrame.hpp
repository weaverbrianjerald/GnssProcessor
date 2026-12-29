#pragma once
/**
 * @file ChainFrame.hpp
 * @brief The frame observatory of the eq34 chain datum: the chain-event table, the record of
 *        each epoch's tree, the previous epoch's chord table and the run-end census.
 *        Measure-only, except the record: the ring fix and the emission read it.
 *
 * ## The frame
 *
 * Per (constellation, signal) component the chain datum (network/solve/ChainDatum.hpp) pins the
 * ambiguities of a spanning tree at targets k_e and the root receiver's phase bias.  Those pins
 * are the frame.  Two frames give phase biases that differ, per satellite, by an integer number
 * of cycles plus a constant common to the component only when every event that changes the tree
 * keeps the pins' integers consistent with the carried estimates.  An event that sets a new pin
 * from a float estimate steps the frame by a fraction, and no consumer can recover that.
 *
 * The observatory records, for every tree edge of every epoch, which row of the chain-event
 * table (@ref GnssProcessor::kChainEventSpec "kChainEventSpec") the edge took part in, what the as-built (legacy) rule did to it,
 * and what the integer rule of that row would have needed: for a re-host, an integer certified
 * from the previous epoch's chord table.  A row's integer rule is switched on by its entry of
 * @c network.phase_datum_eq34_event_rows and applied by the election itself (the kept row: an
 * arc that stays in the tree keeps its previous pin target and puts no frame step of its own on
 * the frame; the returning row: a vertex that rejoins the tree after an absence takes the cut
 * release and a first-sighting target; the rehost row: a vertex that moves to a new parent
 * edge takes the cut release and keeps the rounded target of its pin (or, onto a link the ring fix holds with its
 * carry on the held integer, takes that integer and no release, network.ring_fix.rehost_keep_carry); the root row: a
 * new datum receiver pins its receiver phase bias at its carried value and the satellites of its old frame keep their
 * carries; the slip row: an arc in the free-epoch latch leaves the tree at the slip epoch, and a slipped arc no other
 * route can replace takes the cut release; the merge and split row: the side a merge absorbs takes the cut release,
 * and the new root of a piece that split off is pinned at its carried bias); the observatory then records the edge as
 * the election realized it, with the facts the as-built rule drafted next to it, and the cut releases with the keys
 * they declare moved.  The election reads nothing this file writes; every output is a trace row, an event row or a
 * counter, except @ref GnssProcessor::chainDeclaredKeys "chainDeclaredKeys", which the step declaration reads.
 *
 * ## One epoch, in order
 *
 *  1. Every election (@c networkElectChainDatum) records each tree edge with its legacy facts, each component, the
 *     armed rows' root handovers, cut releases and de-seated edges, the known frame steps and each chord's fundamental
 *     cycle into the epoch's @ref GnssProcessor::ChainEpochObs "ChainEpochObs" (@c EpochEvents::PhaseDatum::chain); the
 *     re-referenced keys are beside it (@c eq34_reref).  The ring fix and the stream's step declaration read the record
 *     too, so it does not depend on @c network.trace_chain_datum, which arms only the observatory's traces below.
 *  2. After the solve and the harvests (the StashTail observer slot), @ref GnssProcessor::networkChainFrameObserve "networkChainFrameObserve"
 *     classifies each edge against the observatory's memory of the last observed epoch (its
 *     vertices, components and chord table), certifies the re-hosts from that chord table, writes
 *     @c network_chain_edges.csv and the CHAIN rows of @c network_events.csv, builds this
 *     epoch's chord table (@c network_chain_frame.csv) and replaces the memory.  With
 *     @c network.trace_rpb_states armed it also writes @c network_rpb_states.csv.
 *  3. The run end (@ref GnssProcessor::networkChainFrameRunEnd "networkChainFrameRunEnd") prints the census.
 *
 * An epoch the run skips after the election leaves the memory at the last observed epoch, so
 * the next classification compares against that epoch; the chord table records its epoch.
 *
 * ## Certification
 *
 * A re-host moves a vertex's parent edge onto an arc that was a chord at the last observed epoch.
 * That chord's integer in the incumbent frame is read from the chord table: its two-band float
 * (the arc's band-1 and band-2 ambiguities in cycles) and their 2x2 conditional covariance, scaled
 * by @ref GnssProcessor::kChainCertSigmaScale "kChainCertSigmaScale" in sigma, are fixed with @c ils::ilsFixDecorrelatedPartial and
 * the producer search's acceptance gates; the band's integer is certified when it is determined
 * (conditional sigma at most @ref GnssProcessor::kChainCertDeterminedSigmaCyc "kChainCertDeterminedSigmaCyc") and kept.  When the producer's
 * lattice of fixed cycles (@c network.ambiguity_resolution.trace_lattice) implies the chord's
 * integer, it is a cross-check: a disagreement is a conflict and counts as uncertified.
 */

#include "network/ar/ArcGraph.hpp"                 // arcgraph::Cycle
#include "network/solve/ChainFrameCounters.hpp"   // ChainFrameCounters, kChainEventRowCount
#include "network/solve/ChainVertex.hpp"          // chainVertexKey, chainVertexOfKey: the record's vertex keys

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;          // network/driver/Run.hpp
struct NetworkEpoch;        // network/driver/Epoch.hpp
struct NetworkRunEndView;   // network/runend/RunEnd.hpp
struct NetworkKnobs;        // network/state/RunContext.hpp

// ---- The chain-event table ----------------------------------------------------------------------

/// The rows of the chain-event table, one per event class.
enum class ChainEventRow : std::uint8_t {
    Kept,               ///< The edge stays in the tree (its arc and direction, or its arc flipped).
    Birth,              ///< A vertex never seen before joins the tree.
    Returning,          ///< A vertex seen earlier, absent at the last observed epoch, rejoins.
    RehostCertified,    ///< A vertex moves to a new parent edge whose integer the chord table certifies.
    RehostUncertified,  ///< A vertex moves to a new parent edge the chord table does not certify.
    RootHandover,       ///< The component's datum receiver changed.
    TreeEdgeSlip,       ///< The edge's arc slipped this epoch (the free-epoch latch named it).
    Merge,              ///< The edge joins two components of the last observed epoch.
    Split,              ///< The component split off a component of the last observed epoch.
};

static_assert(kChainEventRowCount == static_cast<std::size_t>(ChainEventRow::Split) + 1,
              "kChainEventRowCount (ChainFrameCounters.hpp) counts the ChainEventRow values");

/// The frame step the integer rule of a row puts on the frame.
enum class ChainStep : std::uint8_t {
    Zero,              ///< None.
    New,               ///< A new key enters the frame.
    ZeroOrCutRelease,  ///< None when certified, else a cut release.
    CutRelease,        ///< The moved side takes an integer step, declared.
};

/// What the integer rule of a row does to the carries.
enum class ChainCarry : std::uint8_t {
    Keep,              ///< Every carry kept.
    KeepOrCutRelease,  ///< Kept when certified, else the cut is released.
    CutRelease,        ///< The carried priors across the cut are erased.
    ReleaseArc,        ///< The slipped arc's carry is released.
};

/// What the wire declares under the integer rule of a row.
enum class ChainWire : std::uint8_t {
    None,                ///< Nothing.
    NewKey,              ///< A new key.
    NoneOrDeclareMoved,  ///< Nothing when certified, else the moved keys.
    DeclareMoved,        ///< The moved keys.
    ComponentChange,     ///< The component token changes.
};

/// One row of the chain-event table: the event class, the as-built rule, the integer rule and
/// what that rule does to the frame, the carries and the wire.
struct ChainEventSpec {
    ChainEventRow row;           ///< The class.
    const char*   name;          ///< Its name in the traces ("Kept", "RehostCertified", ...).
    const char*   rows_entry;    ///< The entry of network.phase_datum_eq34_event_rows that arms its integer rule ("" when none).
    const char*   event;         ///< Its CHAIN event name in network_events.csv ("" when the class writes none).
    const char*   legacy_rule;   ///< What the as-built election does.
    const char*   integer_rule;  ///< What the integer rule does.
    ChainStep     step;          ///< The integer rule's frame step.
    ChainCarry    carry;         ///< The integer rule's carry action.
    ChainWire     wire;          ///< The integer rule's declaration.
    bool          built;         ///< The integer rule is built, so the loader takes the row's entry (the rows are built in table order).
    /// The row's own integer rule is held: with its entry armed the row is armed, but its edges take
    /// the rule of the entry's built row (the certified re-host is released like the uncertified one).
    bool          held{false};
};

/// The chain-event table, in @ref ChainEventRow order.
extern const std::array<ChainEventSpec, kChainEventRowCount> kChainEventSpec;

/**
 * @brief The table row of a class.
 * @param r The class.
 * @return Its row of @ref GnssProcessor::kChainEventSpec "kChainEventSpec".
 */
const ChainEventSpec& chainEventSpec(ChainEventRow r);

/**
 * @brief The entries of @c network.phase_datum_eq34_event_rows: the distinct non-empty
 *        @c rows_entry of @ref GnssProcessor::kChainEventSpec "kChainEventSpec", in table order.
 * @return @c kept, @c returning, @c rehost, @c root, @c slip, @c merge_split.
 */
std::vector<std::string> chainEventRowEntries();

/**
 * @brief Whether the integer rule of an entry of @c network.phase_datum_eq34_event_rows is built.
 * @param entry An entry from @ref GnssProcessor::chainEventRowEntries "chainEventRowEntries".
 * @return True when every row of the table that names @p entry is built or held and at least one
 *         is built; false for an entry the table does not name.
 */
bool chainEventRowEntryBuilt(const std::string& entry);

/**
 * @brief Whether the integer rule of a row is armed for this run.
 * @param k The run's knob snapshot (@c eq34_row_kept resolves @c kept, @c eq34_row_returning @c returning,
 *          @c eq34_row_rehost both re-host rows, @c eq34_row_root the root row, @c eq34_row_slip the slip row and
 *          @c eq34_row_merge_split the merge and the split rows, and only on the chain).
 * @param r The row.
 * @return True when the row's entry is armed (the certified re-host too: its own rule is held and it takes the
 *         uncertified one's); false otherwise, and always for the birth row, which has no entry.
 */
bool chainEventRowArmed(const NetworkKnobs& k, ChainEventRow r);

/**
 * @brief The name of a @ref GnssProcessor::ChainStep "ChainStep" value ("Zero", "New", "ZeroOrCutRelease", "CutRelease").
 * @param s  The step.
 * @return The enumerator's own spelling as a static string; "?" for a value outside the enum.
 *         Never null.
 */
const char* chainStepName(ChainStep s);
/**
 * @brief The name of a @ref GnssProcessor::ChainCarry "ChainCarry" value.
 * @param c  The carry action.
 * @return The enumerator's own spelling ("Keep", "KeepOrCutRelease", "CutRelease", "ReleaseArc") as
 *         a static string; "?" for a value outside the enum.  Never null.
 */
const char* chainCarryName(ChainCarry c);
/**
 * @brief The name of a @ref GnssProcessor::ChainWire "ChainWire" value.
 * @param w  The wire declaration.
 * @return The enumerator's own spelling ("None", "NewKey", "NoneOrDeclareMoved", "DeclareMoved",
 *         "ComponentChange") as a static string; "?" for a value outside the enum.  Never null.
 */
const char* chainWireName(ChainWire w);

// ---- What the legacy rule did to one pin --------------------------------------------------------

/// Why the as-built election set a pin's target and step as it did.
enum class ChainLegacyCause : std::uint8_t {
    SameEdge,       ///< No other incumbent parent edge, and the arc has a last target: the step is the difference.
    FirstSighting,  ///< No other incumbent parent edge and no last target: the step is the target against 0.
    RehostCarry,    ///< A new parent edge with a carry at the new host: the step is target minus that carry.
    RehostFramed,   ///< A new parent edge, the step from the new host's own state (seed-round re-host frame).
    RehostCold,     ///< A new parent edge without a carry: an unknown step (the key is re-referenced).
    SeedDeferred,   ///< A seed-round target decided at the fold: an unknown step.
    SeedStep,       ///< A seed-round target that moved: an unknown step.
    RootHandover,   ///< The satellite's remembered root differs from this epoch's: an unknown step.
};

/**
 * @brief The name of a @ref GnssProcessor::ChainLegacyCause "ChainLegacyCause" value ("same_edge", "first_sighting", ...).
 * @param c  The cause.
 * @return The lower-case snake_case name of the cause ("rehost_carry", "seed_step",
 *         "root_handover", ...) as a static string; "?" for a value outside the enum.  Never null.
 */
const char* chainLegacyCauseName(ChainLegacyCause c);

/// Which source certified a re-host's integer.
enum class ChainCertSource : std::uint8_t {
    None,     ///< Uncertified.
    Pair,     ///< The two-band fix of the chord table.
    Lattice,  ///< The producer's lattice of fixed cycles (reserved: no rule assigns it until the lattice of fixed cycles is certified).
};

/**
 * @brief The name of a @ref GnssProcessor::ChainCertSource "ChainCertSource" value ("none", "pair", "lattice").
 * @param s  The certification source.
 * @return "none", "pair" or "lattice" as a static string; "?" for a value outside the enum.
 *         Never null.
 */
const char* chainCertSourceName(ChainCertSource s);

/// Sigma scale of the chord covariance in the certification (the measured optimism of the
/// carried covariance); the variances are multiplied by its square.  3.0: at 2.0 the would-be
/// certifications of the sim beds were wrong against truth, and the frozen certification rule
/// raises the scale to 3.0 for the re-measurement.
inline constexpr double kChainCertSigmaScale = 3.0;
/// Conditional sigma (cycles) at or below which the certification counts a band's integer as
/// determined.
inline constexpr double kChainCertDeterminedSigmaCyc = 0.05;

// ---- One epoch's record -------------------------------------------------------------------------

/**
 * @brief One tree edge of the epoch as the election realized it, with its legacy facts; the
 *        observer fills the classification fields.
 *
 * A vertex is named by a key: "R:<station index>" for a receiver, "S:<satellite>" for a
 * satellite.
 */
struct ChainEdgeObs {
    std::string group;          ///< "<constellation key>|<signal>", the election's group key (one per band, also in a pair family).
    std::string sys;            ///< Constellation key ("G", "E", ...).
    std::string signal;         ///< Phase signal of the group (the band this edge is pinned on).
    std::string family{"signal"};  ///< The election family that grew the edge: "signal" (one band) or "pair" (two bands on one shared tree).
    int         comp{0};        ///< Component index within the group (the election's order, per band).
    std::string r1;             ///< The component's datum receiver.
    int         station{-1};    ///< The arc's station (roster index).
    std::string station_name;   ///< Its name.
    std::string sat;            ///< The arc's satellite.
    bool        sat_is_child{true};   ///< The edge attaches the satellite (else the station).
    std::string child;          ///< Vertex key of the attached endpoint.
    std::string parent;         ///< Vertex key of the other endpoint.
    int         depth{0};       ///< The child's depth below its root (an edge on r1 has depth 1).
    double      lambda_m{0.0};  ///< The group's carrier wavelength (0: no integer target, an FDMA group).
    double      target_m{0.0};  ///< The pin target (m) as the election realized it (the as-built target unless @ref row_armed).
    double      prev_target_m{std::numeric_limits<double>::quiet_NaN()};  ///< The last target on this (station, ambiguity) (NaN: none).
    double      carry_m{std::numeric_limits<double>::quiet_NaN()};        ///< The new host's carried value (NaN: none read).
    double      pinmove_m{0.0}; ///< The pin displacement as realized (the as-built displacement unless @ref row_armed).
    bool        known{true};    ///< The step as realized is known (else the key is re-referenced).
    double      step_m{std::numeric_limits<double>::quiet_NaN()};  ///< The child's frame step from the shift walk (NaN: unknown).
    ChainLegacyCause cause{ChainLegacyCause::SameEdge};  ///< What the as-built rule did or would have done (named from the as-built facts even when @ref row_armed).
    bool        root_unknown{false};    ///< The satellite's remembered root differs from r1.
    bool        edge_changed{false};    ///< The election saw a new parent edge (the as-built reading unless @ref row_armed).
    // The integer rule of the edge's row and the as-built facts it replaced.
    bool        row_armed{false};       ///< An event row decided it: held (kept row), released (returning, rehost, slip or merge row), kept on a held integer (rehost row), or kept through a root handover (root row).
    bool        slip_released{false};   ///< The slip row released it: the arc slipped or the tree-edge test cut it, with no other route to the child.
    bool        merge_released{false};  ///< The merge and split row released this edge: it joins two trees of the last election.
    bool        absorbed{false};        ///< The merge and split row: the edge lies inside an absorbed side (its ends in one old tree, another than the one the root continues).
    std::string merge_from;             ///< The released edge's child's old root (@ref merge_released).
    std::string merge_into;             ///< The old root its parent's side continues (@ref merge_released).
    double      legacy_target_m{0.0};   ///< The target the as-built rule drafted (@ref target_m when no rule applied).
    double      legacy_pinmove_m{0.0};  ///< The displacement the as-built rule drafted (@ref pinmove_m when no rule applied).
    bool        legacy_known{true};     ///< Whether the as-built step was known (@ref known when no rule applied).
    bool        had_parent{false};      ///< The child had an incumbent parent edge.
    std::string prev_parent;            ///< That incumbent parent's vertex key ("" when none).
    bool        incumbent_same{false};  ///< The incumbent parent edge is this arc, same direction.
    bool        incumbent_flipped{false};  ///< This arc was an incumbent tree edge attaching the other endpoint.
    bool        from_incumbent{false};  ///< Grown from the incumbent seed.
    bool        second_pass{false};     ///< Admitted only in the walk's second pass.
    bool        held_first{false};      ///< A new edge the walk took because the ring fix holds its integer (network.ring_fix.held_first).
    double      sigma_scale{1.0};       ///< The pin's sigma multiplier (a soft pin above 1).
    std::string life_stamp;             ///< The arc's life stamp, as a token.
    // Filled by the classification.
    ChainEventRow   row{ChainEventRow::Kept};        ///< The table row.
    bool            certified{false};                ///< A re-host whose integer the chord table certifies.
    ChainCertSource cert_source{ChainCertSource::None};  ///< Its source.
    long long       cert_int{0};                     ///< The certified integer (cycles).
    bool            conflict{false};                 ///< The pair and the lattice disagree.
    bool            returning{false};                ///< The child was absent at the last observed epoch and seen before.
    std::uint16_t   slip_cause{0};                   ///< Free-epoch cause bits of the arc (TreeEdgeSlip).
};

/// What the root row did with one root handover of a component on a band.
enum class ChainRootOutcome : std::uint8_t {
    Pinned,      ///< The new root's receiver phase bias is pinned at its carried value.
    NotVertex,   ///< Left as built: the new root was no vertex of the last tree on the band (the old root is unknown).
    NotKeeper,   ///< Left as built: a split piece that does not keep the old root (merge and split row off), or the old root has no piece left.
    NoCarry,     ///< Left as built: the new root has no receiver phase-bias carry inside the horizon.
};

/**
 * @brief The name of a @ref GnssProcessor::ChainRootOutcome "ChainRootOutcome" value ("pinned", "not_vertex", "not_keeper", "no_carry").
 * @param o  The root row's outcome.
 * @return One of the four names above as a static string; "?" for a value outside the enum.
 *         Never null.
 */
const char* chainRootOutcomeName(ChainRootOutcome o);

/**
 * @brief One root handover of the epoch the root row decided: a component of one band whose datum
 *        receiver is new and whose satellites remember another root.
 *
 * Recorded for every handover that reaches the old root's identification (a first election or a
 * component whose satellites remember no other root has none).
 */
struct ChainRootObs {
    std::string      group;       ///< "<constellation key>|<signal>", the group of the band.
    std::string      signal;      ///< Phase signal of the band.
    int              comp{0};     ///< Component index within the group (the election's order, per band).
    std::string      old_root;    ///< The root the satellites remember ("" when the new root was no vertex of the last tree).
    std::string      new_root;    ///< The component's datum receiver.
    ChainRootOutcome outcome{ChainRootOutcome::NotVertex};   ///< What the row did.
    double           target_m{0.0};   ///< The pinned value (m); meaningful when @ref outcome is Pinned.
    double           sigma_m{0.0};    ///< The standard deviation (m) of that carried value; meaningful when Pinned.
    bool             split{false};    ///< The component is a split piece other than the one that keeps the old root.
};

/// One component of one group.
struct ChainComponentObs {
    std::string              group;     ///< Group key.
    std::string              sys;       ///< Constellation key.
    std::string              signal;    ///< Phase signal.
    int                      comp{0};   ///< Index within the group.
    std::string              r1;        ///< Datum receiver name.
    int                      r1_station{-1};  ///< Its roster index.
    std::vector<int>         stations;  ///< Member stations (roster index).
    std::vector<std::string> sats;      ///< Member satellites.
    std::vector<std::string> bridged;   ///< Satellites grounded by a shared-side bridge row (roots).
    int                      declared{0};  ///< n_c + m_c, the gauge dimension.
    int                      n_edges{0};   ///< Tree edges recorded.
};

/// The fundamental cycle of one chord in the epoch's tree, with the tree pins on its path.
struct ChainChordCycle {
    int              station{-1};   ///< The chord's station (roster index).
    std::string      sat;           ///< Its satellite.
    std::string      signal;        ///< Its signal.
    arcgraph::Cycle  cycle;         ///< The chord (+1, station to satellite) and its tree path.
    double           pin_sum_cyc{0.0};  ///< Sum over the tree terms of coefficient times target (cycles).
    bool             pins_integer{true};  ///< Every target on the path is an integer number of cycles.
};

/// The event row whose integer rule released a tree edge.
enum class ChainReleaseRow : std::uint8_t {
    Returning,  ///< The returning row: a vertex rejoined the tree after an absence.
    Rehost,     ///< The rehost row: a vertex moved to a new parent edge.
    Slip,       ///< The slip row: the arc slipped, or the tree-edge test cut it, and no other route reached the vertex.
    Merge,      ///< The merge and split row: the edge joins two trees of the last election.
};

/**
 * @brief The name of a @ref GnssProcessor::ChainReleaseRow "ChainReleaseRow" value ("returning", "rehost", "slip", "merge").
 * @param r  The releasing event row.
 * @return One of the four names above as a static string; "?" for a value outside the enum.
 *         Never null.
 */
const char* chainReleaseRowName(ChainReleaseRow r);

/**
 * @brief One cut release of the epoch: an event row (@ref ChainReleaseRow) released a tree edge
 *        (it re-attached a vertex after an absence, moved it to a new parent edge, kept it on an arc that slipped or
 *        that the tree-edge test cut, or joined two old trees), with every carry that touches the vertex's moved side.
 *
 * The moved side M is the released vertex and its subtree in the epoch's tree on one band.  A
 * subtree vertex that is itself a released vertex opens a release of its own, and the release
 * above it does not list the vertices below it, so each vertex of a moved side is listed once.
 * The counts are what the release took: the leveling carries erased, the receiver phase-bias
 * carries dropped and the satellite phase-bias priors of the satellites in M.
 */
struct ChainReleaseObs {
    ChainReleaseRow row{ChainReleaseRow::Returning};   ///< The row that released the edge.
    std::string group;          ///< "<constellation key>|<signal>", the group of the band.
    std::string signal;         ///< Phase signal of the band.
    int         comp{0};        ///< Component index within the group (the election's order, per band).
    int         station{-1};    ///< The released edge's station (roster index).
    std::string sat;            ///< The released edge's satellite.
    bool        sat_is_child{true};   ///< The released vertex is the satellite (else the station).
    std::string vertex;         ///< Vertex key of the released vertex ("S:<satellite>" or "R:<station index>").
    std::vector<std::string> sats;       ///< Satellites of M, in the order the walk attached them.
    std::vector<int>         stations;   ///< Receivers of M (roster index), in the order the walk attached them.
    long long   arcs{0};        ///< Leveling carries erased: every carry of a satellite of M at any station, and every carry of a receiver of M on the band.
    long long   rpb{0};         ///< Receiver phase-bias carries dropped (the receivers of M).
    long long   pb{0};          ///< Satellite phase-bias priors of M in the border stash (measure-only: the re-reference marginalizes them).
    bool        tree_edge_split{false};   ///< The slip row released the edge for a cut of the tree-edge test (cause tree_edge_split), not a slip.
};

/**
 * @brief One tree edge the slip row de-seated: an incumbent edge of the band whose arc is in the
 *        epoch's free-epoch latch, or that a cut of the tree-edge test names (network.ring_fix.tree_edge_test
 *        "cut", cause tree_edge_split), and is no tree edge of the band at this election.
 *
 * The decoupling edge of the event is the arc itself.  The re-coupling edge is where the old child
 * hangs now: its new parent and, when an event row released the moved side it lies in, that
 * release's edge.  The release is the other row's, usually the rehost row's: the slip row does not
 * release an edge it de-seated.
 */
struct ChainDeseatObs {
    std::string  group;         ///< "<constellation key>|<signal>", the group of the band.
    std::string  signal;        ///< Phase signal of the band.
    int          comp{-1};      ///< Component index of the old child at this election (-1: the child is no vertex of the band's trees).
    int          station{-1};   ///< The arc's station (roster index).
    std::string  station_name;  ///< Its name.
    std::string  sat;           ///< The arc's satellite.
    bool         sat_is_child{true};   ///< The edge attached the satellite (else the station).
    std::string  child;         ///< Vertex key of the old child.
    std::string  parent;        ///< Vertex key of the old parent.
    double       lambda_m{0.0}; ///< The band's carrier wavelength (0: no integer target).
    double       prev_target_m{std::numeric_limits<double>::quiet_NaN()};  ///< The arc's target at the last election (NaN: none).
    std::uint16_t cause{0};     ///< Free-epoch cause bits of the arc on this band (0: the other band is latched, or a tree-edge cut).
    bool         band_latched{true};   ///< The latch names the arc on this band (else the other band's slip or a tree-edge cut moved it).
    std::string  new_parent;    ///< Vertex key of the old child's parent at this election ("": a root, or no vertex).
    bool         released{false};      ///< An event row released the moved side the old child lies in.
    ChainReleaseRow release_row{ChainReleaseRow::Rehost};   ///< That row (meaningful when @ref released).
    int          release_station{-1};  ///< That released edge's station (roster index).
    std::string  release_sat;   ///< That released edge's satellite.
    std::string  release_vertex;   ///< Vertex key of the released vertex.
    bool         tree_edge_split{false};   ///< The edge lost its seat for a cut of the tree-edge test (cause tree_edge_split).
};

/// The record of one epoch's chain (EpochEvents::PhaseDatum::chain), written by every election, null without one.
/// Readers: the ring fix, the step declaration, the emitted link ionosphere, the pre-hold trace and the observatory.
struct ChainEpochObs {
    bool armed{false};                        ///< The election recorded this epoch.
    std::vector<ChainEdgeObs>      edges;     ///< Tree edges, in election order.
    std::vector<ChainComponentObs> comps;     ///< Components, in election order.
    std::vector<ChainChordCycle>   chords;    ///< Chords of the tree, per component in arc order.
    std::vector<ChainReleaseObs>   releases;  ///< Cut releases of the returning, rehost, slip and merge rows, in election order (empty with none armed).
    std::vector<ChainRootObs>      roots;     ///< The root handovers the root row decided, in election order (empty unless the row is armed).
    std::vector<ChainDeseatObs>    deseats;   ///< The tree edges the slip row de-seated, per family and band in seed order (empty unless the row is armed).
    std::map<std::pair<std::string, std::string>, double> shift_sat;  ///< (sat, signal) -> the legacy known frame step (m).
    std::map<std::pair<int, std::string>, double>         shift_rpb;  ///< (station, receiver phase-bias key) -> its step (m).
    long long gated_keys{0};                  ///< Usable (station, ambiguity) keys the coverage gate or hygiene held out.
    long long soft_pins{0};                   ///< Pins with a sigma multiplier above 1.
    long long bridges{0};                     ///< Shared-side bridge pins.
};

/**
 * @brief The constellations whose datum receiver a station is at an epoch: of any component of any family, by letter.
 * @param obs     The epoch's chain record (null or not armed: none).
 * @param station The station's name.
 * @return The letters, each once, in order; empty when it is nobody's.
 */
std::string chainDatumReceiverOf(const ChainEpochObs* obs, const std::string& station);

// ---- The chord table ----------------------------------------------------------------------------

/// One chord of the chord table: an arc carried in both bands of a pair family and a chord of both
/// bands' trees.
struct ChainChordRow {
    std::string family;          ///< "<constellation key>|<band-1 signal>+<band-2 signal>".
    std::string sig1;            ///< Band-1 signal.
    std::string sig2;            ///< Band-2 signal.
    int         station{-1};     ///< Station (roster index).
    std::string station_name;    ///< Its name.
    std::string sat;             ///< Satellite.
    double      float_cyc_1{0.0};   ///< Band-1 ambiguity (cycles).
    double      float_cyc_2{0.0};   ///< Band-2 ambiguity (cycles).
    double      q11{0.0};        ///< Its conditional covariance (cycles^2), unscaled.
    double      q12{0.0};        ///< The band-1 and band-2 ambiguities' conditional covariance (cycles^2), unscaled.
    double      q22{0.0};        ///< The band-2 ambiguity's conditional variance (cycles^2), unscaled.
    bool        have_int_1{false};  ///< The two-band fix determined band 1.
    bool        have_int_2{false};  ///< ... band 2.
    long long   int_1{0};        ///< The integer (cycles) the two-band fix gave band 1; read only when @c have_int_1.
    long long   int_2{0};        ///< The integer (cycles) the two-band fix gave band 2; read only when @c have_int_2.
    bool        have_lat_1{false};  ///< The lattice implies band 1's chord integer.
    bool        have_lat_2{false};  ///< The lattice implies band 2's chord integer.
    long long   lat_1{0};        ///< The chord integer (cycles) the lattice implies for band 1; read only when @c have_lat_1.
    long long   lat_2{0};        ///< The chord integer (cycles) the lattice implies for band 2; read only when @c have_lat_2.
    bool        conflict{false};    ///< The pair and the lattice disagree on a band.
};

// ---- The observatory's run state ----------------------------------------------------------------

/// The observatory's memory of the last observed epoch (nothing in the solve reads it).
struct ChainFrameMemory {
    bool   have{false};      ///< An epoch has been observed.
    int    week{0};          ///< Its week.
    double tow{0.0};         ///< Its time of week (s).
    /// group -> vertex key -> component index at that epoch.
    std::map<std::string, std::map<std::string, int>> vertex_comp;
    /// group -> component index -> datum receiver name.
    std::map<std::string, std::map<int, std::string>> comp_root;
    /// group -> vertex key -> its parent vertex key at that epoch (a root has no entry).
    std::map<std::string, std::map<std::string, std::string>> vertex_parent;
    /// group -> vertex key -> time (continuous GPS seconds) it was last a vertex.
    std::map<std::string, std::map<std::string, double>> last_seen_s;
    /// group -> vertex key -> its parent vertex key at the last epoch it was a vertex ("" for a
    /// root).  Carried forward across epochs like @ref last_seen_s, so a vertex that left keeps
    /// the parent it had when it was last seen; the returning row's leave row names it.
    std::map<std::string, std::map<std::string, std::string>> last_parent;
    /// (station, satellite, signal) -> (chord row, band 1 or 2): the chord table of that epoch.
    std::map<std::tuple<int, std::string, std::string>, std::pair<ChainChordRow, int>> chords;
    /// (station, satellite, signal) -> the as-built target (m) the as-built rule drafted for the arc
    /// at that epoch, for every arc an event row decided then (@c ChainEdgeObs::row_armed); for an arc the returning,
    /// rehost, slip or merge row released then it is the realized target instead (the release erased the
    /// old-frame carry the draft read, so the next draft reads the carry of the realized target).
    /// Replaced wholesale at each observed epoch, and
    /// empty while no row is armed.  A held arc keeps its frozen target while the as-built draft may
    /// differ from it for any number of elections, so the as-built rule's own step is measured
    /// against this value: a difference that persists is one event, at the epoch the draft changed.
    std::map<std::tuple<int, std::string, std::string>, double> kept_as_built_target;
};

// ChainFrameCounters, the run tallies with this memory behind a pointer, is in
// network/solve/ChainFrameCounters.hpp.

// ---- The classification ---------------------------------------------------------------------------

/// One component's event at this epoch, against the last observed epoch.
struct ChainComponentEvent {
    std::string group;           ///< Group key.
    std::string signal;          ///< Phase signal.
    int         comp{0};         ///< Component index.
    std::string r1;              ///< Its datum receiver.
    bool        root_changed{false};  ///< Its root differs from its predecessor's (and it is no split piece).
    bool        split{false};    ///< It split off a component of the last epoch (not the piece that continues it).
    int         merged{0};       ///< Components of the last epoch it absorbed beyond the first.
    std::string old_root;        ///< The predecessor's datum receiver ("" when none).
};

/// One epoch's classification: the edges with their table rows and the component events.
struct ChainEpochClass {
    std::vector<ChainEdgeObs>        edges;   ///< The epoch's edges, classified, in election order.
    std::vector<ChainComponentEvent> comps;   ///< One per component, in election order.
};

/**
 * @brief Classify one epoch's chain against the memory of the last observed epoch.
 *
 * Each edge takes the first row that applies: Merge (the merge and split row released it);
 * TreeEdgeSlip (the free-epoch latch names its arc); Kept (its arc was the child's incumbent
 * parent edge, in this direction or flipped); RehostCertified or RehostUncertified (the child had
 * another incumbent parent edge; certified when the memory's chord table determines the new arc's
 * band integer and the lattice, when it has one, agrees); Merge (child and parent lay in different
 * components); Returning or Birth (the child was absent, seen earlier or never); RootHandover (the
 * child was a root).  A Kept edge whose satellite remembers another root takes RootHandover, or
 * Split in a split-off piece, unless the merge and split row marked it inside an absorbed side (it
 * stays Kept).  With that row off, an edge that joins two components through a child with a parent
 * reads as a re-host and the kept edges of the absorbed side as a root handover: the component event
 * (@ref GnssProcessor::ChainComponentEvent::merged "ChainComponentEvent::merged") is what counts the merge.
 * Every count of @p cnt that the classification determines is accumulated, an edge
 * an armed row decided (@c row_armed) also in @c cf_rows_armed, the epoch's cut releases
 * (@ref GnssProcessor::ChainEpochObs::releases "ChainEpochObs::releases") in the cut and declared counts and its de-seated edges
 * (@ref GnssProcessor::ChainEpochObs::deseats "ChainEpochObs::deseats") in @c cf_sl_deseats.
 *
 * @param obs        The epoch's chain record.
 * @param mem        The memory of the last observed epoch.
 * @param free_ambs  This epoch's free-epoch latch, (station, ambiguity key).
 * @param free_cause Its cause bits.
 * @param cnt        [in/out] The run tallies.
 * @return The classification.
 */
ChainEpochClass chainClassifyEpoch(const ChainEpochObs& obs, const ChainFrameMemory& mem,
                                   const std::set<std::pair<int, std::string>>& free_ambs,
                                   const std::map<std::pair<int, std::string>, std::uint16_t>& free_cause,
                                   ChainFrameCounters& cnt);

/**
 * @brief The memory after an observed epoch: its vertices, components, parents, sightings, the
 *        parent each vertex had when it was last seen, the chord table and the as-built
 *        targets of the edges an event row decided.  Counts the vertices of the last epoch that
 *        left.
 *
 * @param obs    The epoch's chain record.
 * @param cls    Its classification.
 * @param chords This epoch's chord table, keyed (station, satellite, signal) -> (row, band).
 * @param week   The epoch's week.
 * @param tow    Its time of week (s).
 * @param now_s  Its time in continuous GPS seconds.
 * @param cnt    [in/out] The run tallies: the memory is replaced, cf_departed accumulated.
 */
void chainRememberEpoch(const ChainEpochObs& obs, const ChainEpochClass& cls,
                        std::map<std::tuple<int, std::string, std::string>, std::pair<ChainChordRow, int>> chords,
                        int week, double tow, double now_s, ChainFrameCounters& cnt);

// ---- The observer and the run end -----------------------------------------------------------------

/**
 * @brief The step the as-built rule would have put on an edge the kept row held.
 *
 * The as-built rule steps an edge by the change of its target, so the step is measured against the
 * as-built rule's own previous target.  That is not the frozen target the kept row realized: a
 * held arc whose chord carry was pruned keeps its frozen target, while the as-built rule would
 * have fallen to 0 once and stayed there.  The previous as-built target is @p remembered when the
 * kept row held the arc at the last observed epoch; otherwise the arc was elected by the as-built
 * rule then, and its realized previous target is the as-built one.  A reversed arc is a host
 * change for the as-built rule, whose displacement (the target less the new host's carry) does
 * not depend on any previous target.
 *
 * @param e          A classified edge the kept row held (@ref GnssProcessor::ChainEdgeObs::row_armed "ChainEdgeObs::row_armed").
 * @param remembered The as-built target (m) drafted for the arc at the last observed epoch if the
 *                   kept row held it then (@ref GnssProcessor::ChainFrameMemory::kept_as_built_target "ChainFrameMemory::kept_as_built_target"), else null.
 * @return NaN when the as-built step was unknown (@c legacy_known false); for a reversed arc, or
 *         when @p remembered is null, the draft's own displacement (@c legacy_pinmove_m); else
 *         the as-built target (@c legacy_target_m) less @p remembered.
 */
double chainKeptAsBuiltStep(const ChainEdgeObs& e, const double* remembered);

/**
 * @brief Whether the as-built rule would have moved an edge the kept row held, at this election.
 *
 * The observer writes a @c kept event row only for such an edge, once per move.  A held arc whose
 * as-built target differs from its frozen target keeps differing at every election until the two
 * agree, but the as-built rule would have moved the edge only at the election its target changed,
 * so the persistent difference is one event at its onset (@ref GnssProcessor::chainKeptAsBuiltStep "chainKeptAsBuiltStep") and held
 * edges the as-built rule would have left alone are the common case.
 *
 * @param e          A classified edge.
 * @param remembered The as-built target (m) drafted for the arc at the last observed epoch if the
 *                   kept row held it then, else null (@ref GnssProcessor::chainKeptAsBuiltStep "chainKeptAsBuiltStep").
 * @return True when @ref GnssProcessor::ChainEdgeObs::row_armed "ChainEdgeObs::row_armed" and the arc reversed direction
 *         (@c incumbent_flipped), the as-built step was unknown (@c legacy_known false) or the
 *         as-built step is nonzero.
 */
bool chainKeptEdgeMoved(const ChainEdgeObs& e, const double* remembered);

/**
 * @brief Classify, trace and remember this epoch's chain (file banner, step 2).
 *
 * Observer of the StashTail slot.  Gate: network.trace_chain_datum (the chain trace and the
 * memory) or network.trace_rpb_states (the receiver phase-bias trace), on an eq34 run.  Writes only its
 * traces, its CHAIN event rows, @ref GnssProcessor::ChainFrameCounters "ChainFrameCounters" and the ring fix's
 * counts of reused chord floats.  An edge the kept row held, where the as-built rule would have moved it at this
 * election (@ref GnssProcessor::chainKeptEdgeMoved "chainKeptEdgeMoved"), writes a @c kept row: one row, action
 * @c hold, or for an arc that reversed direction two, @c leave (the incumbent orientation) and @c join (this
 * epoch's).  A difference between the as-built target and the frozen one that persists is written once, at the
 * election the as-built target changed.
 *
 *
 * An edge the rehost row decided, released or kept on an integer the ring fix holds (@c ChainEdgeObs::row_armed,
 * classified RehostCertified or RehostUncertified), keeps its @c leave and @c join rows and appends the as-built
 * tokens the returning rows carry (@c legacy_cause, @c legacy_known, @c legacy_pinmove_m, @c legacy_target_cyc).
 *
 * An edge the returning row released (@ref GnssProcessor::ChainEdgeObs::row_armed "ChainEdgeObs::row_armed", classified Returning) writes
 * two @c returning rows, @c leave (the vertex and the parent it had when it was last seen) and
 * @c join (the new edge), each with its @c gap_s, @c child and @c parent.  Each release of the
 * epoch (@ref GnssProcessor::ChainEpochObs::releases "ChainEpochObs::releases") then writes one @c cut_release row (action @c release,
 * with the counts the release took) and one @c declared_keys row per satellite of its moved side
 * (its @c cause token names the row that released: @c returning, @c rehost, @c slip or @c merge), which the frame
 * grader reads as the keys the producer declares moved.  A returning edge no row
 * decided writes the one @c join row it always has.
 *
 * With the root row armed the @c root_handover leave and join rows of a component whose root
 * changed append @c outcome (the row's @ref GnssProcessor::ChainRootOutcome "ChainRootOutcome" name) and, for a pinned handover,
 * @c rpb_target_m and @c rpb_sigma_m (the carried value the new root is pinned at and its standard
 * deviation).  The edges the row kept are in the edge trace with @c row_armed set; no per-edge
 * event rows are added.  With the merge and split row armed the @c split rows of a piece that split
 * off append the same tokens.
 *
 * An edge the merge and split row released (@ref GnssProcessor::ChainEdgeObs::merge_released "ChainEdgeObs::merge_released") writes two @c merge
 * rows: @c leave names the absorbed tree's old root and @c join the new edge, each with @c old_root,
 * @c into_root, @c child, @c parent and the as-built tokens.  Its release writes the same
 * @c cut_release and @c declared_keys rows as the others (@c cause=merge).  With the row off an edge
 * classified Merge writes the one @c join row.
 *
 * The body is five steps in order, the first and the last pure functions of this header: classify and
 * certify (@ref GnssProcessor::chainClassifyEpoch "chainClassifyEpoch"), the pin identity
 * (@ref GnssProcessor::networkChainFramePinIdentity "networkChainFramePinIdentity"), the edge trace and
 * the CHAIN rows (@ref GnssProcessor::networkChainFrameEventRows "networkChainFrameEventRows"), this
 * epoch's chord table (@ref GnssProcessor::networkChainFrameChordTable "networkChainFrameChordTable") and
 * the memory replaced (@ref GnssProcessor::chainRememberEpoch "chainRememberEpoch"); then, with its own
 * gate, the receiver phase-bias trace (@ref GnssProcessor::networkChainFrameRpbStates "networkChainFrameRpbStates").
 * The classification and the event rows read the memory of the last observed epoch, and the new
 * memory holds this epoch's chord table, so the memory is replaced last.
 *
 * @param run The run (its context, traces, setup and engines).
 * @param ep  The epoch after the solve and the harvests.
 */
void networkChainFrameObserve(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The observer's step 2, the pin identity of this epoch per group: the traced pins (the tree
 *        edges, one root pin per component and its bridged satellites) equal the declared gauge
 *        dimension, and the pins PASS B folded equal the declared ones less the bridged.
 *
 * Called by @ref GnssProcessor::networkChainFrameObserve "networkChainFrameObserve" with the chain trace
 * armed and an armed record.
 *
 * @param run The run. Written: the observatory's counters (the pin epochs and the mismatch epochs).
 *            Read: run.setup.stations.
 * @param ep  The epoch: ep.assembly.asm_res (the folded pins), ep.events.phase_datum (the declared and
 *            bridged pins).
 * @param obs The epoch's chain record (its components).
 * @param cls Its classification (the edges).
 */
void networkChainFramePinIdentity(NetworkRun& run, const NetworkEpoch& ep, const ChainEpochObs& obs,
                                  const ChainEpochClass& cls);

/**
 * @brief The observer's step 3: network_chain_edges.csv (one row per classified edge) and the CHAIN
 *        event rows: each edge's rows by its table row (a re-host, a returning edge, a kept edge, a
 *        slipped edge, a merge), then the de-seated edges, the cut releases with their declared keys,
 *        and the root handovers and splits of the components.
 *
 * Called by @ref GnssProcessor::networkChainFrameObserve "networkChainFrameObserve" with the chain trace
 * armed and an armed record, before the memory is replaced.
 *
 * @param run The run. Written: run.traces (the edge trace and the CHAIN events), the observatory's
 *            counters. Read: the knobs (the armed event rows), run.setup.stations.
 * @param ep  The epoch: ep.se.time, ep.clock.pl_now_s.
 * @param obs The epoch's chain record (its de-seats, releases and root handovers).
 * @param cls Its classification (the edges and the component events).
 * @param mem The memory of the last observed epoch (sightings, parents, the kept rows' as-built targets).
 */
void networkChainFrameEventRows(NetworkRun& run, const NetworkEpoch& ep, const ChainEpochObs& obs,
                                const ChainEpochClass& cls, const ChainFrameMemory& mem);

/**
 * @brief The observer's step 4, this epoch's chord table: every chord of every station in the solve
 *        with its two-band float and covariance (@c chainChordFloats), certified by the two-band fix
 *        (@ref GnssProcessor::chainCertifyChord "chainCertifyChord") and read against the lattice; one
 *        row of network_chain_frame.csv per chord.
 *
 * Called by @ref GnssProcessor::networkChainFrameObserve "networkChainFrameObserve" with the chain trace
 * armed and an armed record.
 *
 * @param run The run. Written: run.traces (network_chain_frame.csv), the observatory's counters, the ring fix's
 *            counts of reused chord floats. Read: run.engines.est, run.setup.stations,
 *            run.nc.ambiguity_resolution (the fix's gates), the lattice, the ring fix's chord floats of the epoch.
 * @param ep  The epoch after the solve: ep.solve (x_s, plan), ep.assembly (asm_res, est_index_of),
 *            ep.se.time.
 * @param obs The epoch's chain record (its chord cycles).
 * @param cls Its classification (the tree arcs and bands).
 * @return The chord table, (station, satellite, signal) -> (row, band 1 or 2), for the memory.
 */
std::map<std::tuple<int, std::string, std::string>, std::pair<ChainChordRow, int>>
networkChainFrameChordTable(NetworkRun& run, const NetworkEpoch& ep, const ChainEpochObs& obs,
                            const ChainEpochClass& cls);

/**
 * @brief network_rpb_states.csv: each receiver phase bias with its prior and posterior, its parent
 *        edge's satellite, depth, component and event, and the chain's shift of it; the time-link NEES
 *        terms.
 *
 * Returns at once unless network.trace_rpb_states is armed and its trace is open.
 *
 * @param run        The run. Written: run.traces (network_rpb_states.csv), the observatory's counters.
 *                   Read: run.engines.est, run.setup.stations.
 * @param ep         The epoch after the solve: ep.solve (x_s, plan), ep.assembly (asm_res,
 *                   est_index_of), ep.se.time.
 * @param obs        The epoch's chain record (its receiver phase-bias shifts; its edges when nothing was
 *                   classified).
 * @param classified This epoch's classified edges (empty without the chain trace or an armed record).
 */
void networkChainFrameRpbStates(NetworkRun& run, const NetworkEpoch& ep, const ChainEpochObs& obs,
                                const std::vector<ChainEdgeObs>& classified);

/**
 * @brief The keys the chain declares moved at this epoch: every (satellite, phase signal) of the moved
 *        side of each cut release, the declared_keys rows of the event trace.
 *
 * @param obs The epoch's chain record.
 * @return (satellite, signal) pairs, e.g. ("E14", "L1C"); empty when nothing was released.
 */
std::set<std::pair<std::string, std::string>> chainDeclaredKeys(const ChainEpochObs& obs);

/**
 * @brief Run-end report: the frame census of the eq34 chain datum.
 *
 * Gate: network.trace_chain_datum on an eq34 run.  Prints the events by table row with their
 * legacy step classes, the certified share by source, the conflicts and the wrong-certification
 * candidates, the targets, soft pins and bridges, the legacy re-references and fractional
 * shifts, the cut releases and declarations (0 while no row is armed), the component census,
 * the pin identity, the per-site moved-value counts of the chain shift, and the receiver
 * phase-bias time-link NEES when network.trace_rpb_states is armed.  With a row armed the
 * first line names the armed rows and says the others ran the as-built rule, and an armed
 * row prints its count of edges under the integer rule, its unknown and fractional counts
 * being the steps as realized, one line counts the kept rows written (the reversed arcs and the
 * hold rows, by the kind of the as-built step), and one line each counts the returning, the rehost, the slip and the
 * merge rows written: the edges by the kind of the as-built step, the cut releases and the declared keys, on the
 * rehost line also how many edges the chord table certified, on the slip line the de-seated edges and on the merge
 * line the split pieces pinned at a carried bias and those left without one.  The table
 * line of a held row says it is held and that its edges took the rule of the entry's built row.
 * With the root row armed one line counts the root handovers it pinned at a carried bias and those
 * it left as built, by outcome.
 * The line of cut and declared counts names the armed rows that cut and declare.  A run with no
 * row armed prints what it printed before the rows existed.
 *
 * @param v The run at its end.
 * @return 0 (this report does not set the exit code).
 */
int networkChainFrameRunEnd(const NetworkRunEndView& v);

/**
 * @brief The certification of one chord: the two-band fix of its float with the scaled
 *        covariance.
 *
 * @param f1        Band-1 float (cycles).
 * @param f2        Band-2 float (cycles).
 * @param q11       Covariance (cycles^2), unscaled.
 * @param q12       Covariance.
 * @param q22       Covariance.
 * @param min_success_rate  The search's bootstrap gate.
 * @param ratio_threshold   The search's ratio gate.
 * @param ratio_upper_bound The search's ratio upper bound.
 * @param max_frac          The search's per-entry fraction cap.
 * @param row       [out] have_int_1/2 and int_1/2 set when determined and kept.
 */
void chainCertifyChord(double f1, double f2, double q11, double q12, double q22,
                       double min_success_rate, double ratio_threshold,
                       double ratio_upper_bound, double max_frac, ChainChordRow& row);

} // namespace GnssProcessor
