#pragma once
#include <cstddef>
/**
 * @file PhaseAnchorEpoch.hpp
 * @brief The phase datum of one network epoch: the shared phase-bias set, the station that
 *        anchors each (sat,signal), and the eq34 receiver phase-bias allocation
 *        (a stage of the per-epoch spine).
 *
 * The algorithms are elsewhere: the candidate census and the elections in
 * network/solve/PhaseDatum.hpp, the reattach hygiene in network/solve/AnchorHygiene.hpp, the
 * chain datum in network/solve/ChainDatum.hpp.
 *
 * Position (Application::networkProcessEpoch_): after the PASS-A slip drains and the two
 * admission screens (the funnel is complete, and their withholds have pruned the states an
 * election could otherwise pin), and before the level-authority census, the column
 * registration, est.beginEpoch and PASS B.
 */

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct EpochEvents;             // network/driver/Epoch.hpp
struct EpochPassA;

/**
 * @brief The final shared phase-bias set and the anchor election.
 *
 * Legacy (network.phase_datum_prioritized and network.phase_datum_eq34 both off): the pivot's phase-bias
 * states are the shared set.  Either key on: the candidate census and coverage gate
 * (networkBuildPhaseDatumCandidates), the eq34 reattach hygiene, then either the chain datum
 * (network.phase_datum_eq34) or the two-edge continuous handover election (anchor-slip handover, cold
 * fallback candidacy, the held S-basis, the incumbent swap and its carry re-reference).  Writes events
 * (PHASE_ANCHOR, INJECT, PBGAUGE, STRANSFORM) and the phase-datum counters.
 *
 * @param run    The run: the stations' phase-bias states and pins, ctx.entities (the incumbents, the pin targets, the
 *               held basis, the arc carries), ctx.carry (the re-referenced set), ctx.counters, the traces.
 * @param ep     The epoch, read: se, funnel.carry_slipped_ambs, events.slip.relevel.
 * @param pass_a PASS A's layout: reads modeled and present, writes shared_phase_keys.
 * @param events The epoch's events; written: phase_datum.
 */
void networkPhaseAnchorEpoch(NetworkRun& run, const NetworkEpoch& ep, EpochPassA& pass_a, EpochEvents& events);

/**
 * @brief The eq34 receiver phase-bias allocation.
 *
 * A present station carries the per-(receiver,system,signal) split state if and only if it
 * carries an ungated shared phase-bias column on that signal; the set is re-derived each epoch
 * (allocate what is needed, prune the rest), before est.reset() and PASS B.  Inert (no
 * allocation) unless network.phase_datum_eq34.
 *
 * @param run The run: the stations' parameter sets (written).
 * @param ep  The epoch, read: pass_a.present, pass_a.shared_phase_keys.
 */
void networkReceiverPhaseBiasAllocation(NetworkRun& run, const NetworkEpoch& ep);

/// @brief Run-scope counters of PhaseAnchorEpoch, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct PhaseAnchorEpochCounters {
    // On-path telemetry of the held S-basis.
    long long n_pb_basis_held          = 0;  ///< family-epochs re-pinned at their frozen basis value (the held property in action).
    long long n_pb_basis_elected       = 0;  ///< new basis entries: first sightings, handovers, incumbents without one.
    long long n_pb_basis_cold          = 0;  ///< …of which cold (no level to inherit): pinned at 0, so the emitted phase bias steps by the successor's level.
    long long n_pb_basis_refuse_young  = 0;  ///< candidate-family evaluations refused by the arc-age gate (never a newborn low arc).
    long long n_pb_basis_refuse_flagged= 0;  ///< …refused by the screen-flag quiet window, which also deposes an incumbent flagged on its own basis column.
    long long n_pb_basis_rank_changed  = 0;  ///< elections whose elevation rank picked a different station than the coverage order would have, plus incumbents deposed by a flag.
    long long n_pb_basis_declared      = 0;  ///< handovers marked for the consumer: cold ones under network.phase_datum_held_mark_cold, else those whose basis value changed.
    long long n_pb_basis_declared_cold = 0;  ///< …of which cold, i.e. the wire's phase bias stepped.
    // Why the datum moved: one counter per deposition cause.
    long long n_pb_basis_refuse_unusable = 0; ///< candidate evaluations refused because their carried level is not usable as a datum (the continuous branch's ledgerVerdict).
    long long n_pb_basis_elev_fallback   = 0; ///< elections where no candidate was ledger-usable and the rank fell back to elevation only (a cold pin).
    long long n_pb_basis_depose_flag     = 0; ///< incumbents deposed by a screen flag on their own basis column.
    long long n_pb_basis_depose_death    = 0; ///< …deposed because no earlier branch kept them (absent, no longer tracking the key, banned or flag-deposed).
    long long n_pb_basis_depose_unusable = 0; ///< Always 0: an incumbent's own ledger verdict is not tested (kept so a build can show it).
    long long n_pb_basis_value_drift   = 0;  ///< mid-tenure basis-value changes refused: the alarm of the held property itself.  Must read 0.
    long long n_cr_phase_datum_reref  = 0;  ///< phase-datum family re-reference
    /// Anchor-slip handover (network.cycle_slip.anchor_slip_handover).  staged: directives the seam put up (families
    /// whose anchor arc a slip response freed).  handed: of those, the ones the election
    /// re-hosted.  continuous / cold: the successor pinned at its own carried value_abs,
    /// or pinned at 0 because no usable ledger entry survived the variance gates; a cold
    /// outcome is a gauge re-realization and is never folded into the continuous total.
    /// no_successor: the ban left the family no candidate (the freed anchor was its only tracker),
    /// and it went unpinned for the epoch.
    /// inert: the election passed the directive's key over (gated, bridged or pruned column), or a
    /// scripted handover of the same family took its place (test schedules only).
    /// Armed with staged = 0 on a run whose detectors fired does not prove a quiet network; it is
    /// the first thing to check.  staged > 0 with handed and no_successor both 0 is dead wiring: every
    /// directive was passed over.  handed, no_successor and inert add up to staged.
    long long n_anc_slip_staged = 0, n_anc_slip_handed = 0,   ///< staged directives the election re-hosted
              n_anc_slip_continuous = 0,   ///< handed families whose successor was pinned at its own carried value_abs
              n_anc_slip_cold = 0,   ///< handed families whose successor was pinned at 0 (no usable ledger entry survived the variance gates)
              n_anc_slip_no_successor = 0,   ///< directives whose ban left the family no candidate
              n_anc_slip_inert = 0,   ///< directives whose key the election passed over
              n_anc_slip_epochs = 0;   ///< epochs on which at least one directive was staged
    /// Split-referenced satellite census, run at every anchor election whether or not
    /// network.cycle_slip.common_band_scope is on: how many satellites have >= 2 anchored
    /// phase-bias families whose anchors sit at different stations.  The per-frequency biases of
    /// such a satellite are realized against arc levels that walk independently, and this is the
    /// instrument that shows a split-reference regression, so it is not gated by that key.  Under
    /// the eq34 chain and the legacy pivot datum no anchor election runs, and all four counters
    /// read 0.  Sum and epochs give the mean; the max is the worst epoch; the mean of multi_sum is
    /// the population that can split.
    long long n_cb_split_sats_sum = 0, n_cb_split_sats_max = 0,   ///< the largest per-epoch count of split-referenced satellites (the worst epoch)
              n_cb_split_multi_sum = 0,   ///< the per-epoch count of satellites with two or more anchored families, summed over epochs
              n_cb_split_epochs = 0;   ///< epochs censused (those with an anchor election)
    // The coverage gate's drop edge (network.phase_datum_gate_drop_erase;
    // the rule is network/solve/PhaseGateDrop.hpp).  Counted in both knob states, so an
    // off run reports the size of the class and an armed run reports how much of it the
    // response reached (a counter that exists only on the armed path cannot say
    // whether arming would matter).
    /// (sat,signal) families the gate excluded while they still held an anchor
    /// incumbent from the previous epoch.
    size_t n_pd_gate_drop_edges = 0;
    /// …of which the knob added to the re-reference set (= edges when armed with
    /// phase_anchor_carry_reref, 0 when off or inert).
    size_t n_pd_gate_drop_handled = 0;
    /// Per-station carried ambiguities erased because of a drop edge: the subset of the
    /// re-reference erase that the drop-edge response owns, separated from the
    /// handover-driven `n_cr_phase_datum_reref` population it shares the path with (and
    /// tagged `erase:gate_drop` in network_amb_state.csv).
    size_t n_pd_gate_drop_arcs = 0;
    // Run-scope totals of the anchor carry re-reference, as for eq34_reref_total: families marginalized
    // and phase-leveling local carries erased over the run.
    long long pa_reref_total = 0, /**< (satellite, signal) families marginalized by the anchor carry re-reference */ pa_reref_erase_total = 0;   ///< phase-leveling local carries erased by it
};

} // namespace GnssProcessor
