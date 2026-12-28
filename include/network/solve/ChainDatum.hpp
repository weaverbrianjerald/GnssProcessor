#pragma once
/**
 * @file ChainDatum.hpp
 * @brief Eq-34 / de Jonge single-receiver-chain phase-bias datum for the PPP-RTK
 *        network producer.
 *
 * For each connected component of the bipartite (receiver × satellite) observation graph of
 * a family (a constellation's phase signal, or with the pair family two phase signals of different
 * bands; see "Families" at the election), the election picks a datum receiver r1
 * (its receiver phase bias is pinned to 0, or by the root row at its carried value) and pins the ambiguities on the
 * edges of a sticky spanning tree rooted at r1.  Every between-satellite reference is then an
 * integer combination across the whole component, including satellites r1 does not
 * see, because each chain hop contributes only an integer: the hop receiver's
 * fractional bias is its own estimable RPB state δ_{r,σ} and is not part of the pin.
 * With full visibility (the regional case) the chain reduces to the Odijk Eq-34 star.
 *
 * Gauge bookkeeping, cross-checked every epoch (the RPB allocation rests on it):
 * a component with n_c stations and m_c satellites gets (n_c + m_c − 1) tree-edge
 * ambiguity pins plus 1 RPB pin, n_c + m_c in total, which equals the gauge
 * dimension.  Every RPB-carrying station is a tree vertex, so it gets at least one
 * pin and its local normal block N_rr stays positive-definite.
 *
 * Sibling of network/solve/PhaseDatum.hpp, which owns
 * the candidate census consumed here, the non-chain realization (the anchor
 * election) and the drop-and-heal.  Owns no state: every carry object
 * is a reference into the caller's NetworkRunContext.  It changes the ring fix's state only through
 * the ring fix's functions (network/ar/RingFix.hpp): the evidence of the check of a kept carry, gathered before the
 * election (network.ring_fix.entry_revalidate), the re-attachment's outcomes, which retire its moves
 * (network.ring_fix.reattach), the counters and refusals of the rehost row's keeps and a cascade's tree counts.
 *
 * Ordering contract: this function mutates persistent carries before the solve.  It
 * erases the arcs' leveling carries (ArcState::amb) for re-referenced (sat,σ), erases
 * and shifts the receiver phase-bias carries (StationSignalState::rpb), shifts
 * prev_carry PhaseBias entries, and fills events.phase_datum.eq34_reref (read
 * downstream, among others, by carryFoldDecide, whose decision networkInjectD2CarryPrior applies, by
 * networkCouplingReinitHistory and the carry variance-component monitor's shared-prior snapshot).  It therefore runs:
 *   - after networkAssemblyPrefilter_ (its phase-bias prune is a precondition);
 *   - before networkReceiverPhaseBiasAllocation.  This
 *     function is the only writer of shared_phase_keys on the eq34 path, and the
 *     allocation derives this epoch's need_rpb set from it.  If the allocation ran
 *     first it would read an empty shared set (EpochPassA is built with the epoch) and
 *     prune every receiver phase-bias state of the present stations: this epoch's
 *     pinned_rpb_keys would name states that are gone, and no station would get a
 *     δ_{r,σ} column.  The rank cross-check counts recorded pins, not allocated columns, so
 *     it would not report this; the pin audit (networkEq34PinAudit) would, as groups short
 *     of their datum receivers' pins;
 *   - and hence before est.reset() / est.beginEpoch() (inside
 *     networkAssemblyRegisterColumns_), networkPassB_ and networkStashCarry.
 * Inside the function, the extend-only merge runs before the sticky baselines are
 * replaced (its retained anchors join `this_epoch_anchor`, which becomes `anchor_incumbent`).
 */

#include "network/driver/RunTypes.hpp"   // NetStation / PhaseDatumCandidates
#include "network/solve/AnchorHygiene.hpp"   // AnchorHygiene (eq34 reattach hygiene)
#include "network/state/CarrySites.hpp"      // CarrySiteCounts
#include "network/assembly/LatchCauses.hpp"  // LatchCauseCounts (the slip row's edges by cause)
#include "network/assembly/PhaseFamily.hpp"   // PhaseFamilyTable (eq34ShiftCarry: the band of a carried arc)
#include "network/diag/BoundedTally.hpp"      // BoundedTally (the pair family's elections per signal, named)

#include <array>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <utility>
#include <string>
#include <vector>
#include <cstddef>

namespace spdlog { class logger; }

namespace GnssProcessor {

struct EpochEvents;   // network/driver/Epoch.hpp

class GnssConfig;
struct NetworkRunContext;   // network/state/RunContext.hpp, included in the .cpp only

/**
 * @brief The eq34 chain datum's carry shift through the traversal of carried references
 *        (@c CarryMechanism::Eq34Shift).
 *
 * The rule of the apply: a carried ambiguity moves by
 * @f$-\Delta b_s - \Delta\delta_r@f$ (its satellite's and its receiver's chain steps, formed in
 * that order and added once), a carried receiver phase bias by its own
 * @f$\Delta\delta_r@f$, a carried satellite phase bias by @f$\Delta b_s@f$, and the s_prev of
 * every phase-bias coupling term on a shifted satellite column (in the ambiguity, receiver
 * phase-bias and wet-delay carries) by @f$\Delta b_s@f$.  A non-finite or zero step moves
 * nothing.
 *
 * With @p complete (@c network.carry_rebase_complete) the walk also moves
 * the sites the mechanism table exempts as owed, each by the same rule: the gross screen's
 * held ambiguity like the ambiguity (@f$-\Delta b_s - \Delta\delta_r@f$), the last solved
 * phase bias (@c pb_level_prev, "SAT_SIGNAL") like the carried phase bias
 * (@f$+\Delta b_s@f$), and the phase-bias coupling terms on a shifted satellite column in
 * every other coupling map (the in-block slant ionosphere, the gross screen's held ambiguity and held
 * ionosphere, the receiver clock and code bias, the phase colour, the station position) by @f$\Delta b_s@f$.
 * The phase hold's held value (an emitted value) and an open pin bridge (a root of the chain
 * with a zero shift) are not moved.
 * @param carry     the run's carried state.
 * @param entities the run's entity tables (the station carries).
 * @param shift_sat (satellite, signal) -> @f$\Delta b_s@f$.
 * @param shift_rxg (station, constellation, signal) -> @f$\Delta\delta_r@f$.
 * @param shift_rpb (station, receiver phase-bias key) -> @f$\Delta\delta_r@f$.
 * @param n_values  out: carried values moved (ambiguities, receiver and satellite phase
 *                  biases; the held ambiguity and the last solved phase bias moved under
 *                  @p complete are counted in @p counts only).
 * @param n_terms   out: coupling terms moved.
 * @param counts    optional out: per-site tallies (accumulated).
 * @param complete  also move the owed sites (false = the walk without them).
 * @param families  optional: the phase-family table (network.phase_families); a carried ambiguity's signal (its
 *                  arc's) is mapped to its band's identity before the band's shifts are read.  Null: none.
 */
void eq34ShiftCarry(NetworkCarryState& carry, net::NetworkEntities& entities,
                    const std::map<std::pair<std::string, std::string>, double>& shift_sat,
                    const std::map<std::tuple<int, char, std::string>, double>& shift_rxg,
                    const std::map<std::pair<int, std::string>, double>& shift_rpb,
                    long long& n_values, long long& n_terms,
                    CarrySiteCounts* counts = nullptr, bool complete = false,
                    const PhaseFamilyTable* families = nullptr);

/**
 * @brief Elect the eq34 chain datum for this epoch.
 *
 * Resets every station's pins, seeds the shared set from the (post-gate) union,
 * builds the bipartite graph of each family, elects r1 and grows a
 * sticky spanning tree per connected component, then runs the carry hygiene
 * (re-reference erase + S-transformation apply + extend-only merge-back) and
 * advances the sticky baselines.
 *
 * The graph, its components and the tree are those of network/ar/ArcGraph.hpp:
 * arcgraph::buildArcGraph per family (stations in roster order,
 * satellites in string order, arcs in usable_keys order), arcgraph::arcComponents in
 * the chain's vertex order (arcgraph::chainVertexRank) and arcgraph::growChainForest per
 * component (roots r1 and the bridged satellites, the live incumbent arcs as the
 * sticky seed).  The pins are recorded by replaying the tree's edges in attachment
 * order after the walk, which is exact because the walk reads nothing a pin writes.
 *
 * ## Families
 *
 * The unit of the election is a family.  By default (@c network.phase_datum_eq34_family
 * "signal") every (constellation, phase signal) group is a family of one band.  With "pair" a
 * constellation that tracks exactly two phase signals of different bands in the epoch forms one
 * family of both: one graph whose arcs carry a presence bit per band, one forest per component
 * of the arcs both bands carry, so the same tree edges are pinned on both bands, and one datum
 * receiver per component, pinned on both bands' receiver phase-bias keys.  The pins, the frame
 * steps and the observatory's records stay per band.  A vertex only one band tracks (a station or
 * satellite none of whose arcs both bands carry) is attached afterwards, on its band alone, to the
 * pair tree its band's graph reaches it from (the band extension); a component of one band's graph
 * with no vertex in any pair tree is elected on that band as a one-band component.  A constellation that tracks more
 * than two phase signals forms the pairs of network.phase_datum_eq34_family_pairs whose two signals it tracks, and
 * every other signal is a family of its own; any other constellation is elected per signal in that epoch.  The pin
 * bridge grounds a satellite per (satellite, signal) key, which one shared tree cannot hold: the loader falls back to
 * the signal family, with a warning, when the pin bridge is on; a pair family is never rooted at a bridged satellite.
 *
 * ## Event rows
 *
 * The frame is the set of (arc, target) pins plus the receiver phase-bias pin of each root; it does
 * not depend on the direction of an arc.  The as-built rule keys a tree edge on its child's
 * incumbent parent, so an arc that stays in the tree with its direction reversed (a fragment that
 * re-attaches through one new edge reverses the path to its old top) reads as a re-host, and it
 * re-reads its target from the arc's leveling carry, which a pinned arc never refreshes: a stale
 * chord carry, then nothing, so the target falls back to 0.  With the kept row armed
 * (@c network.phase_datum_eq34_event_rows "kept") an incumbent tree edge, in either direction,
 * whose pinned life continues (@c arcPinnedLifeContinues against the stamp remembered in
 * @c ArcState::eq34_pin_life), that is not in the epoch's free-epoch latch, whose satellite does
 * not remember another root and that has a previous target, is held: it keeps its previous target
 * and takes no frame step of its own, so the shift walk gives its child the parent's step exactly
 * and an unknown parent step passes down.  An edge the row does not hold runs the as-built rule.
 *
 * With the returning row armed (@c "returning") a tree edge whose child vertex rejoins the tree
 * after an absence takes the cut release.  The child is absent from the last election's tree on
 * the band (a satellite with no incumbent anchor; a receiver with no incumbent parent that was
 * not a root, the band's remembered datum receiver or a satellite's remembered root), was a
 * vertex of an earlier election's tree (@c eq34_tree_seen, so a vertex never seen is a birth and
 * keeps the as-built rule) and the arc is not in the epoch's free-epoch latch (that is the slip
 * row's case).  The moved side M is the vertex and its subtree in this election's tree.  The
 * release takes the first-sighting target (0, or the seed round's) with an unknown step in place
 * of the as-built draft, which may have read the target from the arc's old-frame carry; the
 * unknown step re-references the satellites of M and drops the receiver phase-bias carries of
 * its receivers, and the release then erases every leveling carry that touches M (a satellite of
 * M at any station, a receiver of M to any satellite on the band, at present and absent
 * stations) before the shift walk applies.  The keys of M's satellites are the moved keys the
 * observatory declares.  The row certifies nothing: a returning vertex's own carries are never
 * trusted to keep its old frame, so every returning edge takes the release.
 *
 * With the rehost row armed (@c "rehost") a tree edge whose child had a parent at the last
 * election but whose arc was no tree edge then, in either direction, takes the same cut release.
 * The arc is not in the epoch's free-epoch latch (that is the slip row's case).  The pin keeps the
 * target the as-built rule drafted, which is already an integer (the rounded carry of the new host
 * or the seed round's first-sighting target), with an unknown step: the integer of a chord the
 * previous epoch certified is not read, so every re-host takes this rule, except one kept on a
 * link the ring fix holds (network.ring_fix.rehost_keep_carry: the held integer at a step of 0,
 * no release; see applyRehostRow in ChainDatum.cpp).  The release is the
 * returning row's: the moved side is the child and its subtree, whose satellites are
 * re-referenced and declared moved and whose receivers lose their carries.  A held or flipped
 * kept edge below a released re-host joins its moved side.
 *
 * With the root row armed (@c "root") a component whose datum receiver is new pins the new root's
 * receiver phase bias at the value its last solve gave it, in place of 0.  In a chain frame the
 * root's pin is a constant the S-basis leaves free, and as built it is 0, so a new root's real bias
 * becomes a step of the whole component (marked unknown, every satellite of the component
 * re-referenced).  Pinned at its carried value the frame every other carry is in does not step.  The
 * row applies to a handover when: some satellite of the component remembers a root other than the
 * new one; the new root had a parent edge in the last tree on the band (so the old root is known);
 * the component is the piece that keeps the old root (the piece holding the old root's station, else
 * the largest piece, as the observatory reads a split); and the new root's receiver phase-bias
 * carry is no older than the carry horizon.  A satellite edge whose satellite remembers the old
 * root is then not marked unknown on that account (it keeps its carries); a satellite that remembers
 * any other root (a merge) stays unknown.  A root that stays a root keeps its pinned target (the
 * station's @c eq34_root_rpb_target), because a pinned bias is not refreshed by the carry.  Every
 * other handover runs the as-built rule and is counted by cause.
 *
 * With the slip row armed (@c "slip") an arc in the epoch's free-epoch latch
 * (@c RelevelEpochState::free_ambs, the arcs PASS A's drains freed for this epoch, with
 * their cause bits) leaves the tree at the slip epoch.  An incumbent tree edge on such an arc loses
 * its seat and a new edge on one is refused while another route exists; in a pair family this holds
 * when either band's arc is latched, because the bands share one tree.  The old child re-attaches
 * through a new edge, which is that edge's own row's: the rehost row takes it, its certified branch
 * held, so the old child's moved side takes the cut release, and with the rehost row off it runs the
 * as-built rule.  When no other route reaches the child, the slipped arc stays and the slip row
 * releases it, on the band whose arc is latched: the moved side is the child and its subtree, and the
 * pin takes the first-sighting target for a returning child, the arc's previous target for an arc
 * that was a tree edge at the last election, else the as-built draft.  A child never seen in a tree
 * before is a birth and keeps the as-built rule.
 *
 * With the merge and split row armed (@c "merge_split", which needs @c "root") the graph's component
 * events keep the frame or declare its move.  At a split, a piece that does not keep the old root takes
 * the root row's rule: its new root's receiver phase bias is pinned at the carried value, so the piece's
 * frame does not step and its carries stay.  At a merge, a tree edge whose child was in another tree of
 * the last election than its parent's side (the memory @c eq34_tree_root, written only with the row armed)
 * is released, whichever other row its arc would fall under: the two trees' frames differ by a real number
 * no carried value relates, so the moved side, the child and its subtree, takes the cut release, and the
 * pin keeps the target the as-built rule drafted with an unknown step.  The edges inside that side keep
 * their targets through the kept row: its integers stand, and the release moves them with it.  The datum
 * receiver is elected by the satellites' memory, so the side with more satellites keeps its root and the
 * other is absorbed.  With a row off nothing here changes.
 *
 * @param ctx           [in/out] carry + counters.  The whole context is passed
 *                      instead of about twenty individual references because the
 *                      body value-mutates the leveling carries, the receiver
 *                      phase-bias carries and prev_carry, all of which are copyable:
 *                      a single missing `&` in an enumerated parameter list would
 *                      compile and silently drop the S-transform.
 * @param config_       networkPhaseDatumEq34Receiver / Eq34PinRound.
 * @param log           "main_log": the pin/gauge-mismatch and non-canonical-name warnings, 2 info lines (the configured
 *                      families when they change, the restored pinned lives after a resume) and 2 debug lines.
 * @param stations      [in/out] the pins: pinned_amb_targets / _sigma_scale / _seed_lambda, pinned_rpb_keys / _targets.
 * @param present       This epoch's presence mask.
 * @param cnd           Candidate census (sat_el / usable_keys / cover / union_keys).
 * @param hyg           eq34 reattach hygiene verdicts for this epoch
 *                      (network/solve/AnchorHygiene.hpp).  Default-constructed
 *                      (inactive), the election is unchanged from the pre-hygiene
 *                      behavior: every arc is an eligible host, nothing is bridged
 *                      and no pin is σ-scaled.  When active it (a) restricts which
 *                      arcs may become new tree edges, (b) adds spanning-forest
 *                      roots (a bridged satellite is grounded by its shared
 *                      pseudo-obs row instead of a parent edge) and (c) supplies the
 *                      σ multiplier of a pin whose host arc is younger than the end of the fresh-pin ramp.
 * @param carry_slipped_ambs  This epoch's complete slip funnel as (station index, ambiguity
 *                      key), read only under @c network.phase_datum_eq34_slip_aware_election;
 *                      a slipped arc is then kept out of the spanning tree where the graph
 *                      allows it.  Not modified.
 * @param shared_phase_keys [out] the post-gate union's phase-bias keys.
 * @param events The epoch's events; writes phase_datum.
 * @param now_s  This epoch in continuous GPS seconds (the root row's carry age); 0 when omitted.
 */
void networkElectChainDatum(NetworkRunContext& ctx,
                            const GnssConfig& config_,
                            const std::shared_ptr<spdlog::logger>& log,
                            std::vector<NetStation>& stations,
                            const std::vector<bool>& present,
                            const PhaseDatumCandidates& cnd,
                            const AnchorHygiene& hyg,
                            /// This epoch's complete slip funnel as (station index,
                            /// ambiguity key).  Read only under
                            /// network.phase_datum_eq34_slip_aware_election, to keep a slipped
                            /// arc out of the spanning tree where the graph allows it (a
                            /// slipped tree edge refloats every fundamental cycle through it; a
                            /// slipped chord costs one DD).  The caller must not insert into
                            /// the funnel after this call; the election already runs after
                            /// every PASS-A drain, signal integrity and measurement
                            /// admission.
                            const std::set<std::pair<int, std::string>>& carry_slipped_ambs,
                            std::set<std::string>& shared_phase_keys, EpochEvents& events,
                            /// This epoch in continuous GPS seconds (@c EpochClock::pl_now_s).  The
                            /// root row reads it for the age of a receiver phase-bias carry.  The
                            /// default 0 serves callers whose carries carry no time.
                            double now_s = 0.0);

struct NetworkRun;     // network/driver/Run.hpp
struct NetworkEpoch;   // network/driver/Epoch.hpp
struct EpochPassA;     // network/driver/Epoch.hpp

/**
 * @brief The chain election as a seam of the phase-datum stage: the epoch form of the election above.
 *
 * Gate: network.phase_datum_eq34 (its own first statement; off, nothing runs and nothing is written).
 * Called by networkPhaseAnchorEpoch after the candidate census and the reattach hygiene, which it
 * takes as kept parameters.  With the ring fix armed it first gathers the keep-carry path's entry
 * evidence (@ref ringFixGatherKeepEvidence: the slip layer's gap resumptions, final after PASS A, and
 * the near-null signature of the ring fix's state at the epoch's start), then runs the election of
 * the explicit form above.  The ordering contract of the file banner applies.
 *
 * @param run     The run. Written: run.ctx (the chain's carries, memories and counters, the ring
 *                fix's entry evidence and the election's counts of it), run.setup.stations (the pins).
 *                Read: run.config, run.log, run.engines.slip_qc (the gap resumptions).
 * @param ep      The epoch: ep.funnel.carry_slipped_ambs, ep.clock.pl_now_s.
 * @param cnd     This epoch's candidate census (sat_el / usable_keys / cover / union_keys).
 * @param hyg     This epoch's eq34 reattach hygiene verdicts.
 * @param pass_a  PASS A's layout: present is read, shared_phase_keys written (the post-gate union's
 *                phase-bias keys).
 * @param events  The epoch's events: the latch (slip.relevel) is read, phase_datum written.
 */
void networkElectChainDatum(NetworkRun& run, const NetworkEpoch& ep, const PhaseDatumCandidates& cnd,
                            const AnchorHygiene& hyg, EpochPassA& pass_a, EpochEvents& events);

// ---- Run-end reports ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the eq34 chain datum: re-references, pin audit, seed round, slip-aware election.
 *
 * The eq34 chain datum: the re-reference totals, the pair family, the configured family pairs, the kept, returning,
 * rehost, root, slip, and merge and split rows, the pin audit, the seed round, highest first, the slip-aware election.
 *
 * Each block is a file-local section of ChainDatum.cpp, walked in this order by networkRunEndSections
 * (network/runend/RunEnd.hpp) and gated on its own condition: the totals and the pin audit on
 * `config_.networkPhaseDatumEq34()`; the pair family on `ctx.knobs.eq34_pair_family`; the family pairs on a list
 * `ctx.knobs.eq34_family_pairs` that is not empty; the rows on `ctx.knobs.eq34_row_kept`,
 * `ctx.knobs.eq34_row_returning`, `ctx.knobs.eq34_row_rehost`, `ctx.knobs.eq34_row_root`,
 * `ctx.knobs.eq34_row_slip` and `ctx.knobs.eq34_row_merge_split`; the seed round on
 * `config_.networkPhaseDatumEq34SeedRound()`; highest first on `ctx.knobs.eq34_highest_first`; the
 * slip-aware election on `config_.networkPhaseDatumEq34SlipAwareElection()`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkChainDatumRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp
struct EpochPassA;              // network/driver/Epoch.hpp
struct EpochAssembly;           // network/driver/Epoch.hpp

// ---- PASS B serial stages, declarations ----

/**
 * @brief The eq34 chain-pin audit: declared, folded, landed and short pins per group, and the
 *        seed-round targets of accepted stations for the next election.
 *
 * No-op unless NetworkKnobs::phase_datum_eq34 and the epoch was not aborted. Called by
 * networkPassB_ after the consume.
 *
 * @param run The run (network/driver/Run.hpp). Bindings: run.ctx (ctx), run.setup (setup).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.events.phase_datum
 *           (phase_datum_ev).
 * @param assembly The station blocks, read (pin_audit, pin_seed_targets, est_index_of), passed
 *                 because networkPassB_ still writes the group. Bindings: assembly.asm_res
 *                 (asm_res), assembly.est_index_of (est_index_of).
 * @param epoch_ok The consume's verdict (kept).
 */
void networkEq34PinAudit(NetworkRun& run, const NetworkEpoch& ep, const EpochAssembly& assembly,
                         bool epoch_ok);

// ---- End of the PASS B serial stages, declarations ----

// ---- Harvest half, declarations ----

struct NetworkRun;                          // network/driver/Run.hpp
struct NetworkEpoch;                        // network/driver/Epoch.hpp
struct HarvestBorder;                       // network/carry/LocalCarryHarvest.hpp
struct StationHarvestBlock;                 // network/carry/LocalCarryHarvest.hpp

/**
 * @brief Eq34: each receiver phase bias with its diagonal conditional variance (no
 *        coupling, by design), then the prune. No-op unless NetworkKnobs::eq34_rpb_q > 0
 *        (network.phase_datum_eq34_rpb_q_m2s; forced to 0 when eq34 is off or carry_invariant is on).
 *
 * With network.phase_datum_eq34_rpb_in_block the stash is the block harvest's
 * (networkHarvestRxPbBlock, network/carry/RxPhaseBiasCarry.hpp), which runs before this
 * function; only the prune runs here, for both routes.
 *
 * @param run The run: its context (carry, counters, knobs), setup (stations) and engines.
 * @param ep This epoch after the solve (the solution with its datum plan, the assembly and the clock are
 *           read; nothing is written).
 */
void networkHarvestRxPhaseBias(NetworkRun& run, const NetworkEpoch& ep);

// ---- End of the harvest half, declarations ----

// ---- The pair family's elections per signal, by name ----

/**
 * @brief Why a constellation-epoch formed a family of one band under the pair family
 *        (@c network.phase_datum_eq34_family "pair") and was elected per signal.
 *
 * The causes follow the branches of the family formation (chainFamiliesOf in ChainDatum.cpp) in order.
 */
enum class ChainPairFallbackCause {
    OneSignal,              ///< The constellation tracks one phase signal in the epoch.
    TwoOfOneBand,           ///< Two phase signals of the same band.
    UnparsedSignal,         ///< Two phase signals, one of which no SignalId reads (no band to compare).
    ThreeOrMore,            ///< Three or more phase signals and no configured pairs for the constellation.
    NotInConfiguredPairs,   ///< Three or more, and a signal the configured pairs (network.phase_datum_eq34_family_pairs) leave alone.
};

/**
 * @brief The name of a cause, as the run-end line prints it.
 * @param c The cause.
 * @return "one signal", "two of one band", "a signal without a band", "three or more" or "a signal not in the configured pairs".
 */
const char* chainPairFallbackCauseName(ChainPairFallbackCause c);

/**
 * @brief The cause of an election per signal under the pair family, read from the constellation's signal set.
 *
 * Call it only for a constellation-epoch whose families include one of one band; it reads the same facts as the
 * family formation (the number of signals, their bands, whether the constellation has configured pairs).
 * @param sys The constellation.
 * @param signals Its phase signals of the epoch, in signal-string order.
 * @param has_configured_pairs Whether network.phase_datum_eq34_family_pairs names the constellation.
 * @return The cause.
 */
ChainPairFallbackCause chainPairFallbackCause(System sys, const std::vector<std::string>& signals,
                                              bool has_configured_pairs);

/**
 * @brief The key of an election per signal in the run-end tally: the constellation, its signal set and the cause.
 */
struct ChainPairFallbackKey {
    System                   sys{System::GPS};   ///< The constellation.
    std::vector<std::string> signals;            ///< Its phase signals of the epoch, in signal-string order.
    ChainPairFallbackCause   cause{ChainPairFallbackCause::OneSignal};   ///< The cause.
    /** @brief Equality of every field.  @param o The other key.  @return True when equal. */
    bool operator==(const ChainPairFallbackKey& o) const {
        return sys == o.sys && signals == o.signals && cause == o.cause;
    }
};

/**
 * @brief A key as the run-end line prints it: "E {L1C L1X L5Q} three or more".
 * @param k The key.
 * @return The text.
 */
std::string chainPairFallbackKeyText(const ChainPairFallbackKey& k);

struct ChainDatumCounters;

/**
 * @brief The clause the pair family's run-end lines end with: per constellation, the constellation-epochs elected
 *        per signal of those seen, then the elections per signal by signal set and cause (the first ten).
 *
 * Example: "  Per constellation: GPS 0 of 240 constellation-epoch(s) elected per signal, Galileo 0 of 240; per
 * signal: none."
 * @param c The counters at the run end.
 * @return The clause, with its two leading spaces.
 */
std::string chainPairFallbackClause(const ChainDatumCounters& c);

// ---- End of the pair family's elections per signal ----

/// @brief Run-scope counters of ChainDatum, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct ChainDatumCounters {

    // Slip-aware eq34 election (network.phase_datum_eq34_slip_aware_election).
    // All three are needed to read the mechanism, because two of them are the policy
    // working and the third is the graph refusing it:
    //   * deseeded:   slipped incumbents denied their sticky tree seat;
    //   * demoted:    slipped arcs whose arcLife ranking was pushed below the clean
    //                 band (counted only while the lives are scored: under the longevity
    //                 election or network.ring_fix.held_first_by_life); each slipped arc counts once per epoch;
    //   * readmitted: slipped arcs that became tree edges anyway, because the
    //                 component had no other route to the vertex.  Those still
    //                 mass-refloat, and a large share here means the topology, not the
    //                 election, is the binding constraint (so "deseeded > 0" does not
    //                 mean "no tree edge slipped").
    long long eq34_slip_deseeded   = 0;   ///< slipped incumbents denied their sticky tree seat
    long long eq34_slip_demoted    = 0;   ///< slipped arcs whose arcLife ranking was pushed below the clean band (once per arc per epoch)
    long long eq34_slip_readmitted = 0;   ///< slipped arcs that became tree edges anyway, the component having no other route to the vertex
    // Highest first (network.phase_datum_eq34_highest_first): how its trees grew, read once per component and election.
    /// @brief Run tallies of the highest-first growth: the new edges the rule took and how deep its trees stood.
    struct Eq34HighestFirst {
        long long elections{0};   ///< Components grown under the rule.
        long long edges{0};       ///< New edges taken as the highest on offer.
        long long held{0};        ///< New edges a held link took before the rule (network.ring_fix.held_first).
        long long kept{0};        ///< Edges kept from the last election.
        int       max_depth{0};   ///< The deepest tree of the run (edges from the root to the farthest vertex).
    };
    Eq34HighestFirst eq34_highest;
    // Run tallies of the chain-pin audit, keyed "<cons>|<signal>" (the band's key, chainBandText in ChainDatum.cpp).
    // A pin can leak silently from a three-stage pipeline: declared (the election's
    // per-group Σ (n_c + m_c) gauge dimension), folded (foldAmb/foldRpb built the 1e10
    // row; the lambdas return early on a missing state index or a missing live phase
    // row), and landed (the folded row sits on a station that est.addStation accepted;
    // a rejected or dropped station takes every folded pin down with it, the loss mode
    // network.station_pd_pin_aware exists to prevent).  A group whose landed <
    // declared − bridged in any epoch ran with an under-constrained datum that reads
    // like a working one.  Accumulated serially after PASS B's
    // consume; logged once by networkChainDatumRunEnd.  All zero unless
    // network.phase_datum_eq34.
    /// @brief Run tallies of the eq34 chain-pin audit per "cons|signal" group: pins declared by
    ///        the election, folded into station rows, landed on accepted stations, or lost on
    ///        the way, with the epochs that fell short.
    struct Eq34PinAudit {
        std::map<std::string, long long> declared;         ///< Σ per-epoch gauge dim (n_c+m_c)
        std::map<std::string, long long> bridged;          ///< Σ hygiene bridge pins (shared-side)
        std::map<std::string, long long> folded;           ///< pins foldAmb/foldRpb built (all producing stations)
        std::map<std::string, long long> landed;           ///< folded pins on accepted stations
        std::map<std::string, long long> miss_state;       ///< fold refused: state index absent
        std::map<std::string, long long> miss_row;         ///< fold refused: no live phase row (h2local miss)
        std::map<std::string, long long> dropped_station;  ///< folded pins lost with dropped/rejected stations
        std::map<std::string, int>       short_epochs;     ///< epochs with landed < declared − bridged
        std::map<std::string, int>       worst_short;      ///< max per-epoch shortfall
        int epochs = 0;                                    ///< audited (consumed, non-aborted) epochs
    } eq34_pin_audit;   ///< The run's chain-pin audit tallies.
    // Run tallies of the seed round.  The audit asserts |pin innovation| ≤ λ/2
    // at all times, so a max_abs_y above λ_max/2 is a logic error.  `pins` counts
    // election-side targets (the state existed at election time); `deferred` counts
    // fold-computed targets (state allocated in PASS B: cold start and new arcs);
    // `target_steps` counts same-station target changes between epochs (the reref
    // pressure this knob generates; about 0 expected on static receivers).  All zero
    // unless network.phase_datum_eq34_seed_round.
    long long seed_round_pins         = 0;   ///< election-side targets (the ambiguity state existed at election time)
    long long seed_round_deferred     = 0;   ///< fold-computed targets (state allocated in PASS B: cold start and new arcs)
    long long seed_round_frozen       = 0;   ///< previous targets reused (chainPrevTarget), so the frame is realized once
    long long seed_round_target_steps = 0;   ///< same-station target changes between epochs (the reref pressure the knob generates)
    double    seed_round_max_abs_y_m  = 0.0; ///< largest |pin innovation| (target minus float, m); above half the longest wavelength is a logic error
    // Re-host tallies.  `framed` = re-hosts whose frame step was computed
    // from the new host's own state and therefore stayed shiftable (the carried PB
    // prior is S-transformed, not marginalized); `cold` = re-hosts that could
    // not be framed (no allocated state: the fold-deferred path), which keep the legacy
    // unknown-step reref.  `max_step_m` is the largest |frame step| any framed re-host
    // applied.  It is bounded by λ/2 only when the new host's float is
    // frame-consistent, so a large value signals that the solution at the new host had
    // drifted off the realized frame: read it as a diagnostic of the runaway the audit
    // probes, never as a quality bound.
    long long seed_round_rehost_framed  = 0;   ///< re-hosts whose frame step was computed from the new host's own state (stayed shiftable)
    long long seed_round_rehost_cold    = 0;   ///< re-hosts that could not be framed (no allocated state): the legacy unknown-step reref
    double    seed_round_rehost_max_step_m = 0.0;   ///< largest |frame step| any framed re-host applied (m); a diagnostic, not a quality bound

    // One-solve frame skips: the frame stepped, so the carried value is stale in the
    // old gauge; the same epoch's harvest re-stashes any still-tracked arc, so the
    // cost is one solve of continuity.
    long long n_cr_eq34_reref         = 0;  ///< eq34 chain-datum re-reference
    long long n_cr_rpb_gap_prune      = 0;  ///< receiver-PB carry entries dropped by the pl_max_gap_s prune
    long long n_resume_datum_first_reref    = 0; ///< PHASE_DATUM/eq34_reref (sat,σ) at the first post-resume epoch
    // Held phase-bias emissions (pb_hold) of a (satellite,
    // signal) family that a phase-bias shift moved (the eq34 shift, the declared anchor
    // handover) and that stayed in the old frame: PbHold is exempt from both shifts with or
    // without network.carry_rebase_complete.  Measure-only.
    long long prm_pbhold_unmoved_at_shift = 0;   ///< held phase-bias emissions of a shifted (satellite, signal) family that stayed in the old frame
    // Run-scope observability counters of the eq34 datum, logged once by networkChainDatumRunEnd (the
    // per-epoch reref/erase log lines are debug-only; with network.trace_events networkLeveling also writes
    // the re-references as PHASE_DATUM/eq34_reref rows of network_events.csv).  Untouched on non-eq34 runs.
    long long eq34_reref_total = 0, /**< (satellite, signal) re-references over the run */ eq34_erase_total = 0;   ///< local ambiguity carries erased for those re-references
    long long eq34_shift_total = 0;   ///< carry values S-transformed over the run
    long long eq34_cpl_sprev_total = 0;   ///< coupling s_prev references re-based with those shifts; structurally 0 with coupling off, since the stashes are empty
    long long eq34_gap_repin_total = 0;   ///< tree edges resumed from a carry-alive gap, re-pinned to their pre-gap integer instead of re-leveling from 0
    int eq34_mismatch_epochs = 0;   ///< epochs whose recorded pin count differed from the gauge dimension (the rank cross-check)
    // The pair family (network.phase_datum_eq34_family "pair"); all four stay 0 with the knob off.
    // A pair family that is elected but never attaches a band-only vertex is the ordinary case on a
    // bed where every arc carries both bands, so the last two are read against the bed, not alone.
    long long eq34_pair_families = 0;         ///< pair families elected (a constellation with configured pairs can form several in one epoch)
    long long eq34_pair_fallbacks = 0;        ///< constellation-epochs with a signal elected alone (one signal, two of one band, or three or more with one in no pair)
    long long eq34_pair_ext_edges = 0;        ///< tree edges the band extension added: a band-only vertex attached to a pair tree, on its own band
    long long eq34_pair_band_only_comps = 0;  ///< band-only components elected on their own band: a band component with no vertex in any pair tree
    // The pair family's elections per signal by name; all stay empty with the knob off.  Filled in
    // the serial election only; read by the run-end line only.
    std::map<System, long long> eq34_pair_epochs_by_sys;      ///< constellation-epochs seen with the pair family on, by constellation
    std::map<System, long long> eq34_pair_fallbacks_by_sys;   ///< of them, elected per signal (their sum is eq34_pair_fallbacks)
    BoundedTally<ChainPairFallbackKey> eq34_pair_fallback_sets;   ///< the elections per signal by constellation, signal set and cause (first ten named)
    // The configured pair families (network.phase_datum_eq34_family_pairs); all stay empty with the list empty.
    std::map<std::string, long long> eq34_family_epochs;   ///< constellation-epochs per family as elected ("E:L1C/L5Q"; a family of one band "E:L1C")
    std::map<System, std::string>    eq34_family_line;     ///< each constellation's families as last named in the log (a line is written when they change)
    long long eq34_family_lines = 0;                       ///< family lines written (at most kChainFamilyLineCap)
    // The kept row of the chain's event table (network.phase_datum_eq34_event_rows "kept"); all stay 0
    // with the row off.  An incumbent arc is a pinned tree edge whose arc was a tree edge at the last
    // election, in either direction.  The row holds it (previous target kept, no frame step of its own)
    // or not; every incumbent arc of an election lands in exactly one of the tallies below, the first cause that
    // applies in the order listed (in none when only a requested cut of a tree edge names it).  The tallies are per
    // election: an edge counts once per election, and a target the as-built rule would re-read differently counts
    // at every election until the two agree (the observatory counts such a difference once, at its onset).  The
    // seed-round tallies above count the as-built draft of a held edge as well.
    long long eq34_kept_held = 0;             ///< incumbent arcs the row held
    long long eq34_kept_flipped = 0;          ///< ...of them, arcs whose direction reversed (the as-built rule read a re-host)
    long long eq34_kept_unknown = 0;          ///< ...of them, edges whose as-built step was unknown (a re-reference of the subtree)
    long long eq34_kept_step_whole = 0;       ///< ...of them, edges whose as-built step was a known nonzero step of whole cycles
    long long eq34_kept_step_frac = 0;        ///< ...of them, edges whose as-built step was a known nonzero step that is not whole cycles (or that has no wavelength)
    long long eq34_kept_rehost = 0;           ///< ...of them, edges whose as-built rule read a host change
    long long eq34_kept_not_freed = 0;        ///< incumbent arcs not held: the arc is in the epoch's free-epoch latch (the slip row's case)
    long long eq34_kept_not_root = 0;         ///< ...a satellite's remembered root differs from the component's datum receiver (the root row's case)
    long long eq34_kept_not_target = 0;       ///< ...the arc has no previous target
    long long eq34_kept_not_life = 0;         ///< ...the arc has no remembered pin life (not pinned at the last election, or a warm resume)
    long long eq34_kept_not_ended = 0;        ///< ...the arc's pinned life ended (reborn, re-entered after a gap, flagged)
    /// Of the held edges, those at whose election a life read from the date of the ledger's state would have ended,
    /// because the ledger did not see the station in the epoch after the arc's return
    /// (@ref GnssProcessor::arcRunDatedAgain "arcRunDatedAgain").  An election in a withheld epoch counts the edge
    /// again.
    long long eq34_kept_from_return = 0;
    // The pinned lives the chain memory section restored at a warm resume (network.resume_chain_restore): the first
    // election judges each once on this run's own ledger and flags (arcRestoredLifeContinues).  Both stay 0 on a
    // run that restores none; the ended ones are also counted in eq34_kept_not_ended and named at that election.
    long long eq34_kept_restored_continued = 0;   ///< restored pinned lives judged continuing at the first election
    long long eq34_kept_restored_ended = 0;       ///< restored pinned lives judged ended (flagged, or in a gap or dead)
    // The returning row of the chain's event table (network.phase_datum_eq34_event_rows "returning"); all
    // stay 0 with the row off.  A returning edge is a tree edge whose child vertex was absent from the last
    // election's tree on its band and a vertex of an earlier one.  The row releases it (the cut release) or,
    // when its arc is in the epoch's free-epoch latch, leaves it to the slip row.  The as-built tallies state
    // what the as-built draft of a released edge had been, before the release replaced it; they and the
    // released count are per election.  The cut tallies are what the releases took, per release.
    long long eq34_ret_released = 0;          ///< returning edges the row released
    long long eq34_ret_not_freed = 0;         ///< returning edges not released: the arc is in the epoch's free-epoch latch (the slip row's case)
    long long eq34_ret_with_state = 0;        ///< ...released edges whose moved side held at least one leveling carry, receiver phase-bias carry or satellite phase-bias prior that the release took
    long long eq34_ret_asbuilt_zero = 0;      ///< ...released edges whose as-built step was a known zero
    long long eq34_ret_asbuilt_whole = 0;     ///< ...a known nonzero step of whole cycles
    long long eq34_ret_asbuilt_frac = 0;      ///< ...a known nonzero step that is not whole cycles (or that has no wavelength)
    long long eq34_ret_asbuilt_unknown = 0;   ///< ...an unknown step
    long long eq34_ret_asbuilt_pinround = 0;  ///< ...released edges whose as-built target was read from the arc's old-frame carry (pin-to-round)
    long long eq34_ret_arcs = 0;              ///< leveling carries the releases erased: every carry of a satellite of a moved side at any station, and every carry of a receiver of a moved side on its band
    long long eq34_ret_rpb = 0;               ///< receiver phase-bias carries the releases dropped
    long long eq34_ret_pb = 0;                ///< satellite phase-bias priors of the moved sides (measure-only: the re-reference marginalizes them)
    long long eq34_ret_declared = 0;          ///< (satellite, signal) keys of the moved sides, declared moved
    // The rehost row of the chain's event table (network.phase_datum_eq34_event_rows "rehost"); all stay 0
    // with the row off.  A re-host edge is a tree edge whose child had a parent at the last election and
    // whose arc was no tree edge then, in either direction.  The row releases it (the cut release the
    // returning row takes), leaves it to the slip row when its arc is in the epoch's free-epoch latch, or keeps it on
    // an integer the ring fix holds (network.ring_fix.rehost_keep_carry; the ring fix counts those, not these tallies).
    // The as-built tallies state what the as-built draft of a released edge had been, before the release replaced its
    // step; they and the released count are per election.  The cut tallies are what the releases took, per release.
    long long eq34_pin_decided = 0;           ///< tree pins that took a held link's integer where the rounded carry was another (draftPinTarget); in any election, the row armed or not
    long long eq34_rh_released = 0;           ///< re-host edges the row released
    long long eq34_rh_not_freed = 0;          ///< re-host edges not released: the arc is in the epoch's free-epoch latch (the slip row's case)
    long long eq34_rh_with_state = 0;         ///< ...released edges whose moved side held at least one leveling carry, receiver phase-bias carry or satellite phase-bias prior that the release took
    long long eq34_rh_carry = 0;              ///< ...released edges whose as-built target was read from the new host's carried value (pin-to-round)
    long long eq34_rh_cold = 0;               ///< ...released edges with no carried value at the new host
    long long eq34_rh_asbuilt_zero = 0;       ///< ...released edges whose as-built step was a known zero
    long long eq34_rh_asbuilt_whole = 0;      ///< ...a known nonzero step of whole cycles
    long long eq34_rh_asbuilt_frac = 0;       ///< ...a known nonzero step that is not whole cycles (or that has no wavelength)
    long long eq34_rh_asbuilt_unknown = 0;    ///< ...an unknown step
    long long eq34_rh_arcs = 0;               ///< leveling carries the rehost releases erased: every carry of a satellite of a moved side at any station, and every carry of a receiver of a moved side on its band
    long long eq34_rh_rpb = 0;                ///< receiver phase-bias carries the rehost releases dropped
    long long eq34_rh_pb = 0;                 ///< satellite phase-bias priors of the moved sides (measure-only: the re-reference marginalizes them)
    long long eq34_rh_declared = 0;           ///< (satellite, signal) keys of the moved sides, declared moved
    // The root row of the chain's event table (network.phase_datum_eq34_event_rows "root"); all stay 0
    // with the row off.  A handover is a component of one band whose datum receiver is not the root its
    // satellites remember.  The row pins the new root's receiver phase bias at its carried value when the
    // new root was a vertex of the last tree, the component is the piece that keeps the old root (with the merge
    // and split row armed: any piece of it) and a carried bias is inside the horizon; every other handover runs the
    // as-built rule.  The tallies are per election, one per component and band.
    long long eq34_root_handovers = 0;        ///< handovers seen: components whose root is new and whose satellites remember another root
    long long eq34_root_pinned = 0;           ///< ...handovers whose new root is pinned at its carried receiver phase bias
    long long eq34_root_kept_edges = 0;       ///< satellite edges of pinned handovers the as-built rule would have marked unknown and whose frame stayed in the old root's (not released, and not below a cut release or another unknown step)
    long long eq34_root_not_vertex = 0;       ///< ...handovers left as built: the new root was no vertex of the last tree on the band
    long long eq34_root_not_keeper = 0;       ///< ...handovers left as built: the component is a split piece other than the one that keeps the old root
    long long eq34_root_not_carry = 0;        ///< ...handovers left as built: no receiver phase-bias carry for the new root inside the horizon
    // The slip row of the chain's event table (network.phase_datum_eq34_event_rows "slip"); all stay 0 with
    // the row off.  An arc in the epoch's free-epoch latch leaves the tree while another route reaches its
    // child.  A de-seated edge is an incumbent tree edge of a band that left the band's tree this way; the new
    // edge that re-attaches its child is that edge's own row's, and what a release took there is counted under
    // that row.  An edge on a latched arc that no other route could replace is released here, on the band whose
    // arc is latched.  The tallies are per election and band; the cut tallies are what the slip row's releases took.
    long long eq34_sl_deseated = 0;           ///< incumbent tree edges de-seated: the arc is latched on some band of the family and is no tree edge of this band now
    long long eq34_sl_deseated_family = 0;    ///< ...of them, edges whose arc is latched only on the family's other band
    long long eq34_sl_released = 0;           ///< edges on a latched arc the row released: no other route reached the child
    LatchCauseCounts eq34_sl_by_cause{};      ///< de-seated and released edges by each cause of the latch on their band (RelevelEpochState::kCause*; an edge with several counts under each)
    long long eq34_sl_birth = 0;              ///< edges on a latched arc left as built: the child was never a vertex of a tree
    long long eq34_sl_with_state = 0;         ///< ...released edges whose moved side held at least one leveling carry, receiver phase-bias carry or satellite phase-bias prior that the release took
    long long eq34_sl_asbuilt_zero = 0;       ///< ...released edges whose as-built step was a known zero
    long long eq34_sl_asbuilt_whole = 0;      ///< ...a known nonzero step of whole cycles
    long long eq34_sl_asbuilt_frac = 0;       ///< ...a known nonzero step that is not whole cycles (or that has no wavelength)
    long long eq34_sl_asbuilt_unknown = 0;    ///< ...an unknown step
    long long eq34_sl_arcs = 0;               ///< leveling carries the slip row's releases erased: every carry of a satellite of a moved side at any station, and every carry of a receiver of a moved side on its band
    long long eq34_sl_rpb = 0;                ///< receiver phase-bias carries the slip row's releases dropped
    long long eq34_sl_pb = 0;                 ///< satellite phase-bias priors of the moved sides (measure-only: the re-reference marginalizes them)
    // The merge and split row (network.phase_datum_eq34_event_rows "merge_split"; all 0 with the row off).
    long long eq34_split_pinned = 0;          ///< split pieces (without the old root) whose new root is pinned at its carried receiver phase bias, per band
    long long eq34_split_no_carry = 0;        ///< ...split pieces left as built: no receiver phase-bias carry for the new root inside the horizon
    long long eq34_mg_released = 0;           ///< tree edges released because they join two trees of the last election
    long long eq34_mg_absorbed_held = 0;      ///< tree edges inside an absorbed side that the kept row held at their targets
    long long eq34_mg_with_state = 0;         ///< ...released edges whose moved side held at least one leveling carry, receiver phase-bias carry or satellite phase-bias prior
    long long eq34_mg_asbuilt_zero = 0;       ///< ...released edges whose as-built step was a known zero
    long long eq34_mg_asbuilt_whole = 0;      ///< ...a known nonzero step of whole cycles
    long long eq34_mg_asbuilt_frac = 0;       ///< ...a known nonzero step that is not whole cycles (or that has no wavelength)
    long long eq34_mg_asbuilt_unknown = 0;    ///< ...an unknown step
    long long eq34_mg_arcs = 0;               ///< leveling carries the merges' releases erased
    long long eq34_mg_rpb = 0;                ///< receiver phase-bias carries the merges' releases dropped
    long long eq34_mg_pb = 0;                 ///< satellite phase-bias priors of the moved sides (measure-only: the re-reference marginalizes them this epoch)
    long long eq34_mg_declared = 0;           ///< (satellite, signal) keys of the moved sides, declared moved
    long long eq34_sl_declared = 0;           ///< slip row: (satellite, signal) keys of the moved sides, declared moved
};

} // namespace GnssProcessor
