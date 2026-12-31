#pragma once
/**
 * @file Entities.hpp
 * @brief The network producer's cross-epoch run state as entity tables.
 *
 * Read this header first.  An **entity** is one thing the network carries state about from
 * one epoch to the next: a constellation, a satellite, a satellite signal, a station, a line
 * of sight (station, satellite) or an arc (station, satellite, signal).  Each entity has one
 * **table**, an ordered map from the entity's typed identity (common/GnssIdentity.hpp) to
 * a **row**, a plain struct whose members are the entity's carried fields.  The six tables
 * are the members of @ref GnssProcessor::net::NetworkEntities "net::NetworkEntities", held by the run context as
 * @c NetworkRunContext::entities beside the flat @c NetworkCarryState they replace one
 * entity per sub-step (scripts/nom3_designs/N4_design.md section 6).
 *
 * **Presence.**  A field that was a map entry is a @c std::optional in the row, present
 * exactly when the old map held the key; a set membership is a @c bool.  A row is created
 * by the first write of any of its fields and is never erased (decision D8): erasing an
 * entry resets the field, and the row stays.  Access is by the free functions below, with no member behaviour; several
 * functions open rows in place.  @c get and @ref GnssProcessor::net::put "put" replace @c find / @c operator[], @c drop
 * and @ref GnssProcessor::net::dropAll "dropAll" replace @c erase / @c clear, @c present replaces @c size, and
 * @ref GnssProcessor::net::forEach "forEach" replaces a range loop.  A field keyed below the entity (a station's signals)
 * lives in a nested map of the row, with the same functions taking the sub-key.
 *
 * **Iteration order** (design section 4).  A table iterates in the order of its identity,
 * and every identity's comparator reproduces the string order of the key it replaced
 * (tests/test_gnss_identity.cpp), so @ref GnssProcessor::net::forEach "forEach" visits the present rows of a field in the
 * order the old map did.  Constellations order by RINEX letter (@ref GnssProcessor::net::ByLetter "ByLetter").  A member
 * that was keyed by station NAME is walked in name order where the order matters (@ref GnssProcessor::net::byStationName
 * "byStationName", or a name-keyed view); a member whose order no typed key reproduces keeps its old key inside the
 * row that owns it (O4).  No loop is fused across members (O7).
 *
 * **Persistence.**  Every moved field has one @ref GnssProcessor::net::FieldDecl "FieldDecl" row in its entity's field table
 * (@ref GnssProcessor::net::kStationFields "kStationFields" and its siblings, src/core/network/state/Entities.cpp): its name, the
 * @c NetworkCarryState member it was, how it survives a restart (@ref GnssProcessor::net::Persist "Persist") and, for a
 * snapshot record, the two functions that fill the record from the table and the table
 * from the record.  The snapshot writer and reader call those functions where the old copy
 * blocks stood; the reader keeps today's restore order (@ref GnssProcessor::net::kRestoreOrder "kRestoreOrder").
 *
 * **Lifecycle.**  The satellite, station and arc rows declare a @ref GnssProcessor::net::Lifecycle "Lifecycle" (decision
 * D4): a return is never read as a first sighting (standing invariant 7).  It is filled
 * where an owner computes it; a row whose owner does not yet compute it stays
 * @c Life::Absent.
 *
 * **Parallel access.**  The station produce runs in parallel over stations and only reads
 * the tables (@c get on a const table is a @c std::map::find, safe against concurrent
 * readers).  Rows are inserted only by serial code (the harvests and the serial seams), so
 * no insert can race a read (verifier check V5, scripts/nom_n4_verify.py).
 *
 * **The reach table** ("entities as carried", run end): per declared field its maximum and
 * final present rows, with its persistence and record, and per identity converter its
 * round-trip failures.  It is the reader's view of the run state and the evidence that an
 * arm reached a field.  Its log lines are trace class.
 */
#include <array>
#include <cstddef>
#include <iosfwd>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <type_traits>
#include <vector>

#include "common/GnssIdentity.hpp"
#include "network/state/ArcLedger.hpp"            // ArcRecord (an arc's ledger record, step N4f2)
#include "network/ar/ArcLife.hpp"        // ArcLifeStamp (the pinned life of an eq34 tree edge)
#include "network/ar/ArCycleBasis.hpp"   // ArFamilyKey, ArBasisMemory
#include "network/qc/GrossLos.hpp"       // GrossLosState
#include "network/qc/StationAskState.hpp"   // StationAskState (a question to a station that stays in)
#include "network/emit/PbHoldClone.hpp"    // PbHoldClone
#include "network/emit/PhaseFrameHold.hpp" // PhaseFrameSample
#include "network/solve/Sbasis.hpp"         // NetworkSbasis::PinPairHold
#include "network/assembly/MeasurementAdmission.hpp"   // MeasurementAdmissionArc
#include "network/carry/PhaseBiasDrift.hpp"   // PbDriftArc, PbDriftSat
#include "network/assembly/SignalIntegrity.hpp"   // SignalIntegrityArc
#include "network/assembly/BandIdentityThird.hpp"   // ThirdBandStore
#include "network/slip/RawObservables.hpp"   // IonoCsState
#include "network/driver/RunTypes.hpp"   // LocalCarry, SdEwlFix
#include "network/carry/ZwdEdge.hpp"   // ZwdCoupleEdge (the wet delay's edge record)
#include "model/PppModel.hpp"           // PppModel::CanonicalSignal

namespace GnssProcessor {
    struct NetworkRunContext;
    struct NetworkStateSnapshot;
    struct NetworkRun;
    struct NetworkEpoch;
    struct NetworkRunEndView;
}

namespace GnssProcessor::net {

// ===========================================================================
// Declarations: persistence, lifecycle, field rows
// ===========================================================================

/**
 * @brief How a field survives a restart: the persistence column of
 *        scripts/nom3_designs/N4_fields.tsv.
 */
enum class Persist : std::uint8_t {
    Record,           ///< Written to and restored from a snapshot record.
    ResumeSeeded,     ///< Not a record; seeded by the warm resume from other records.
    ColdStart,        ///< Starts empty, warm or cold, except what the chain, station, clock-step or parked-carry restore puts back.
    Pending,          ///< A hand-off kept until its consumer takes it (a mark waits for the satellite's next emission).
    RunConst,         ///< Set once at setup and read for the run.
    WriterTelemetry,  ///< The snapshot writer's own counters.
    Epoch,            ///< A per-epoch value: a member of EpochEvents (network/driver/Epoch.hpp), built with the epoch.
    Latch,            ///< Set at one epoch and consumed at the next.
    ResumeHandoff,    ///< Set by the warm resume, consumed where the leg first reads it (resume.adm is never cleared).
    EngineEpoch,      ///< Rebuilt every epoch by its owner but kept in the run: the run end or a held pointer reads it.
};

/// @brief The name of a persistence class, as the reach table prints it.
/// @param p The persistence class.
/// @return Static, null-terminated name of @p p; the pointer stays valid for the whole run.
const char* persistName(Persist p);

/**
 * @brief An entity's lifecycle state.  A return is never read as a first sighting
 *        (standing invariant 7).
 */
enum class Life : std::uint8_t {
    Absent,    ///< Never seen (or not computed by any owner yet).
    Present,   ///< Seen at the latest epoch, continuously since its first sighting.
    Departed,  ///< Seen before, not at the latest epoch.
    Returned,  ///< Seen again after a departure.
};

/// The lifecycle of one row: its state and the loop epochs of its first and latest sighting.
struct Lifecycle {
    Life      life{Life::Absent};   ///< State at the latest epoch; a return after a departure is Returned, never a first sighting.
    long long ep_first{-1};   ///< Loop epoch of the first sighting.
    long long ep_last{-1};    ///< Loop epoch of the latest sighting.
};

struct NetworkEntities;

/**
 * @brief One declared field of an entity: one row of the entity's field table, or of the
 *        run remainder's table @ref kRunFields.
 *
 * A Record field of an entity names its snapshot tag and has both fill functions; every
 * other field has them null.  A @ref kRunFields row has every function null: a run record
 * keeps its copy block in the snapshot writer and reader, and the reach table samples the
 * entity tables only.  The fill functions take the run context because a record's copy reads
 * the knobs the old copy block read (the shared-history marginal variance of the Z and L rows,
 * the first-stash variance of the L rows).
 */
struct FieldDecl {
    const char* name;          ///< The member, as spelled in the row struct.
    const char* was;           ///< Its former @c NetworkCarryState member (the G1 trail).
    Persist     persist;       ///< How it survives a restart.
    const char* record;        ///< Snapshot tag ("Z"); "" unless Persist::Record.
    const char* fingerprint;   ///< The knob whose fingerprint makes a toggle cold-start, or "".
    /// Fills the record from the table (Record only; the writer gates the call).
    void (*to_snapshot)(const NetworkRunContext& ctx, NetworkStateSnapshot& snap);
    /// Fills the table from the record (Record only; the reader gates the call).
    void (*from_snapshot)(const NetworkStateSnapshot& snap, NetworkRunContext& ctx);
    /// The number of rows (of cells, for a member keyed below the row) where the field is present (the reach table).
    std::size_t (*rows)(const NetworkEntities& e);
};

/// One entity's field table, named.
struct EntityFields {
    const char*                   entity;  ///< "station", "satellite", ...
    const std::vector<FieldDecl>* fields;  ///< Its declared fields.
};

// ===========================================================================
// The rows
// ===========================================================================

/// Constellations order by RINEX letter, the order of today's char and one-letter keys (O5).
struct ByLetter {
    /**
     * @brief Strict weak order of two constellations by RINEX letter.
     *
     * @param a First constellation.
     * @param b Second constellation.
     * @return True when the RINEX letter of @p a sorts before that of @p b ('C' before 'E' before 'G').
     */
    bool operator()(System a, System b) const { return traitsOf(a).letter < traitsOf(b).letter; }
};

/**
 * @brief The causes of a pending per-satellite wire discontinuity (decision D7): one bit of
 *        @ref GnssProcessor::net::SatelliteState::disc_pending "SatelliteState::disc_pending" per drain-on-emission queue.
 */
enum class Disc : unsigned {
    UraRetro    = 1u << 0,  ///< Retro-bump (B1), gross-LOS mark, reference-path slip or anchor handover.  Record R.
    EphCutover  = 1u << 1,  ///< An ephemeris roll without its prior version.  Record X.
    CbExcursion = 1u << 2,  ///< A code-bias carry excursion (SPEC_day129_frame_guards 2.1).
    ClockAnchor = 1u << 3,  ///< A decoupled temporal clock anchor (Q3).
    CbReseed    = 1u << 4,  ///< A time-linked code-bias datum re-seed.
};

/// One signal family of a constellation, in @ref GnssProcessor::net::ConstellationState::channels "ConstellationState::channels": each member
/// has its own key space (the signal string its old key carried after the constellation,
/// O4), and a cell is present in a member exactly when the old map held (constellation, key).
struct ChannelState {
    /// Stable group key of the (constellation, signal) carry group (decomposition INC-4:
    /// plain-data tier-1 entities), numbered in first-sighting order from 1.  Was
    /// @c NetworkCarryState::carry_group_id.  Record GG.
    std::optional<int> group_id;
    /// The code-bias datum's previous-epoch solved values, satellite -> value.  The
    /// veteran-referenced sum-to-zero RHS and the IF-pin RHS read it at gauge construction;
    /// it is cleared and rebuilt from the solved shared vector at the D2 harvest (kept
    /// epochs only, so a departed satellite is dropped and its return re-seeds that satellite
    /// alone).  Snapshotted only under network.state_snapshot_datum_capture and restored only
    /// under network.resume_datum_restore; otherwise a warm resume re-seeds, and marks the satellite's emitted clock
    /// and code bias as discontinuous.  Key: the signal of "<constellation>|<signal>".  Was
    /// @c NetworkCarryState::code_bias_prev_.  Record CBP.
    std::optional<std::map<std::string, double>> code_bias_prev;
    /// The eq34 component datum receiver of the signal family last epoch (the old key was
    /// "<constellation>|<signal>").  Was @c NetworkCarryState::eq34_datum_rx.  Record EQD.
    std::optional<std::string> datum_rx;
    /// DD-trace reference age (section 6.12.5): satellite -> consecutive traced epochs the
    /// satellite has been present at >= 2 stations.  An absence erases the entry, so the
    /// count is a continuous run, not a lifetime total.  Advanced and read only inside the
    /// stride-gated dd-frac emit, so it stays empty on a run that does not trace.  Not
    /// snapshotted: the trace is a diagnostic, and a warm resume restarts its ages from zero;
    /// the first traced epoch after a seam then re-elects by the tie-break, which the run-end
    /// switch count shows.  Was @c NetworkCarryState::ddfrac_ref_age.  ColdStart.
    std::optional<std::map<std::string, long long>> ddfrac_ref_age;
    /// Last reference elected for the (constellation, signal): the switch detector.  Was
    /// @c NetworkCarryState::ddfrac_ref_prev.  ColdStart.
    std::optional<std::string> ddfrac_ref_prev;
    /// The family-difference partner the secondary-family channel's level was realized
    /// against at the last kept epoch, "" for the sum-to-zero row: the baseline a
    /// switch between the two rows is declared against, advanced only on kept epochs.
    /// Empty unless the family-difference arm is on under the time link.  Was
    /// @c NetworkCarryState::last_cb_family_partner ("<constellation>|<signal>"; step N4e2,
    /// re-placed from the satellite rows).  ColdStart.
    std::optional<std::string> last_cb_family_partner;
};

/// One earlier reading of a satellite's step, for its clock's own motion (network/solve/ClockFollow.hpp).
struct ClockFollowPast {
    double step_m{0.0};    ///< The step about its constellation's quiet clocks (m, in the sense of the measured range).
    double se_m{0.0};      ///< Its standard error (m).
    double se_free{0.0};   ///< The degrees of freedom behind that error.
    double epochs{1.0};    ///< The epochs it ran over.
};

/// Where a clock pivot's own clock stands by its measured steps (network/solve/ClockStepMove.hpp).
struct PivotLevel {
    std::string         sat;               ///< The pivot.
    /// The last epoch into which the constellation's other clocks went without being held (continuous-GPS s; 0: none), of
    /// an earlier pivot's turn as well: they took what the pivot did then.
    double              loose_s{0.0};
    /// Its steps added up since it took the role (m, in the sense of the range): the sums after the last ten epochs that
    /// read one, oldest first.
    std::vector<double> sums{0.0};
    double              pinned_m{0.0};     ///< The sum its pinned value stands for, while it is followed.
    double              told_m{0.0};       ///< The sum up to which the emission knows its steps, while it is followed.
    double              bar_m2{0.0};       ///< The bars of the readings since its value moved last, squared and added up (m2), while it is followed.
    int                 settled_ep{0};     ///< Epochs read since its last large step, while it is followed.
    int                 moves{0};          ///< Moves of its pinned value since the following began.
    bool                followed{false};   ///< Its pinned value follows its clock.
};

/// One constellation's carried state (step N4b).  The constellation's own fields are keyed
/// by @c System in letter order (O5); a member keyed below the constellation keeps the string
/// its old key carried after the constellation, in @ref ConstellationState::channels (O4).
struct ConstellationState {
    /// The clock pivot satellite of the constellation at the last emitted epoch, replaced wholesale at each
    /// emission (handover detect).  Was @c NetworkCarryState::prev_pivot.  Record V.
    std::optional<std::string> prev_pivot;
    /// Persistent last-ever pivot (A1).  Merge-updated at each emission, never overwritten wholesale: the incumbent of
    /// the election with network.sticky_pivot and, with network.pivot_vanish_return_signal, the baseline by which a
    /// constellation that vanishes for an epoch and returns with a different pivot raises datum_changed.
    /// Was @c NetworkCarryState::last_pivot.  Record V (its lines in the snapshot file are tagged W).
    std::optional<std::string> last_pivot;
    /// The pivot the coverage election (network.pivot_election) left in force at the latest epoch whose clock
    /// datum was built (before the rank gate and the solve).  An election runs when no incumbent (@c last_pivot, the
    /// pivot of the last emitted product) is registered and healthy; epochs that are not
    /// emitted would otherwise elect again at every epoch, so the pick is held here and kept
    /// while it stays registered and healthy.  Written at each such epoch under the knob,
    /// never read without it.  Starts empty on every run, warm or cold: a resumed run has
    /// @c last_pivot from the snapshot.  ColdStart.
    std::optional<std::string> elected_pivot;
    /// The exact update (network.carry_coupling_exact_update): the pinned clock satellite and its
    /// pinned value at the stash.  Not snapshotted; seeded from the V rows by the warm
    /// resume.  Was @c NetworkCarryState::cxu_pivot.  ResumeSeeded.
    std::optional<std::pair<std::string, double>> cxu_pivot;
    /// The clock pivot's level by its measured steps, which its pinned value follows for a while after a large one
    /// (network/solve/ClockStepMove.hpp).  Empty where measured steps are not applied to the clocks, a run with a
    /// snapshot among them.  ColdStart.
    std::optional<PivotLevel> pivot_level;
    /// What is left of the pinned clock's own motion in this epoch (m^2; network.clock_anchor_follow, network/solve/ClockFollow.hpp):
    /// all the other clocks take it together.  Written anew at every epoch; empty for a quiet pivot and with the key off.  ColdStart.
    std::optional<double> clock_follow_pivot_m2;
    /// The clock pivot the stashed posterior was pinned on (the frame the carried
    /// clocks are in).  Recorded at every stash and restored from the snapshot's pivots, both only with
    /// network.clock_pivot_frame_q on (absent otherwise).  Was @c NetworkCarryState::pfq_pivot.
    /// ResumeSeeded.
    std::optional<std::string> pfq_pivot;
    /// M, the accumulated common clock step (m): the sum over emitted epochs of the
    /// median, over the constellation's satellites with an emitted clock at both that epoch
    /// and the previous emitted epoch, of the emitted clock step.  Absent unless
    /// network.emit_pb_hold_phase_clock or network.emit_pb_hold_smoothed.  Snapshotted with the phase-bias hold
    /// (network.state_snapshot_hold_capture).  Was @c NetworkCarryState::pb_hold_frz_M.  Record PHM.
    std::optional<double> pb_hold_frz_M;
    /// The phase-visible frame hold (network.emit_phase_frame_hold): the constellation's frame
    /// G (m), added to every emitted phase bias of its satellites; present once its first vote
    /// started it.  ColdStart (a warm resume marks the seam).
    std::optional<double> phase_frame_g_m;
    /// The sticky component reference station name of the SD EWL search (A2's r0).  Was
    /// @c NetworkCarryState::sd_ewl_r0.  ColdStart.
    std::optional<std::string> sd_ewl_r0;
    /// The producer AR search's cycle-basis memory (step AGT-5,
    /// network/ar/ArCycleBasis.hpp): per family of the constellation, keyed by its bands
    /// (O4: a family spans several channels), the last search's links, basis, arc life
    /// tracks and DD identities, which the next search keeps its links from and maps its
    /// basis against.  Written and read at SB_NETAR only.  Empty and untouched unless
    /// network.ambiguity_resolution.cycle_basis.  Not snapshotted and not fingerprinted (the
    /// search by itself changes no product): a resumed leg rebuilds, counted.  Was
    /// @c NetworkCarryState::ar_basis.  ColdStart.
    std::map<ArFamilyKey, ArBasisMemory> ar_basis;
    /// The members keyed below the constellation.
    std::map<std::string, ChannelState> channels;
};

/// One satellite's carried state, keyed by @c SatId in the string order of the old satellite
/// keys (O1; "" is the no-satellite @c SatId{}).  Step N4e1 fills its clock half: the clock
/// carries, the clock level monitor, the re-admission windows, the URA and retro-bump state
/// and the clock baselines of the hold and the CB excursion test; step N4e2 the datum and QC
/// half.  A field is present exactly when the old map held the satellite; a set membership
/// is a flag.
struct SatelliteState {
    Lifecycle seen;  ///< Decision D4; stays Absent until something needs it.
    /// Two-state oscillator clock state per satellite (network.clock_model): the carried
    /// [offset, drift] and 2×2 covariance, persisted across epochs.  Empty and inert
    /// unless clk_model_on.
    /// per-sat carried [offset,drift]+cov+t_last (P0-3: t_last drives per-sat prediction/drift-FD across gaps)
    /// Was @c NetworkCarryState::clock_osc.  Record K.
    std::optional<ClockOsc> clock_osc;
    /// Per-satellite clock sanity monitor (network.clock_monitor): the previous epoch's solved clock (less its
    /// constellation's median in the sum-to-zero mode) and the continuous-GPS second it was stashed, for the
    /// adjacent-epoch jump test.  Erased on refloat so the post-reinit clock re-baselines.
    /// sat -> {Δδtˢ (m), seen_s}
    /// Was @c NetworkCarryState::prev_clk.  Record J.
    std::optional<std::pair<double, double>> prev_clk;
    /// sats currently emitting c1=0 (ZOH); edge trigger for the R6 event (L2/T5)
    /// (a set membership: the flag).
    /// Was @c NetworkCarryState::c1_zoh_active.  Record C.
    bool c1_zoh_active{false};
    /// Clock-level monitor: satellite -> accumulated code-only level information I_L (1/m^2), undecayed
    /// Was @c NetworkCarryState::clm_info.  ColdStart.
    std::optional<double> clm_info;
    /// Clock-level monitor, constellation contrast: satellite -> code-only level information in the constellation contrast, 1/(s0^2 Q) summed (1/m^2)
    /// Was @c NetworkCarryState::clm_info_c.  Record LB.
    std::optional<double> clm_info_c;
    /// Clock-level monitor: satellite -> epochs of code information accumulated
    /// Was @c NetworkCarryState::clm_n.  Record LB.
    std::optional<int> clm_n;
    /// previous monitored epoch's clock per satellite (m), the innovation's prior mean
    /// Was @c NetworkCarryState::clm_prev_clk.  ColdStart.
    std::optional<double> clm_prev_clk;
    /// satellite -> row of clm_prev_pclk
    /// Was @c NetworkCarryState::clm_prev_pidx.  ColdStart.
    std::optional<int> clm_prev_pidx;
    /// The satellite's block label at the run's start ("BLOCKIIF", from its antenna entry "G08_BLOCKIIF_G048" as
    /// SatAttitude::blockAttitudeLaw reads it), written once at setup by
    /// networkPhaseBiasQClassArm (network/carry/PhaseBiasQClass.cpp) when network.sat_phase_bias_q_classes is
    /// non-empty and by networkClockAnchorQClassArm (network/solve/ClockAnchorQClass.cpp) when
    /// network.clock_anchor_q_classes names a block, both through networkResolveSatelliteBlocks; read by
    /// networkPhaseBiasQ and networkClockAnchorQ.  Absent: no block class applies.
    /// ColdStart: re-derived from the antenna file at every setup, a warm resume included.
    std::optional<std::string> block;
    /// The in-run band-5 phase-bias drift state (network.sat_phase_bias_drift; network/carry/PhaseBiasDrift.hpp):
    /// drifting or not, its rate, its last window statistic.  Written by networkPhaseBiasDriftEpoch, read by
    /// networkPhaseBiasQ and the ring fix's cascade release.  Absent unless armed.  ColdStart: a resumed run
    /// starts every satellite stiff.
    std::optional<PbDriftSat> pb_drift;
    /// per-satellite window sums
    /// Was @c NetworkCarryState::clm_win.  ColdStart.
    std::optional<ClockLevelInnovWin> clm_win;
    /// sat → n_loop_epochs of its last stash with a registered clock column (the re-admission detector)
    /// Was @c NetworkCarryState::readmit_last_seen_ep.  ColdStart.
    std::optional<long long> readmit_last_seen_ep;
    /// sat → loop epoch at which its post-re-admission coupling marginalization expires
    /// Was @c NetworkCarryState::readmit_marg.  ColdStart.
    std::optional<long long> readmit_marg;
    /// sat → continuous-GPS s of its last clock seed (the guard's "moved" attribution window)
    /// Was @c NetworkCarryState::readmit_seeded_s.  ColdStart.
    std::optional<double> readmit_seeded_s;
    /// sat -> epochs remaining of post-refloat URA inflation.
    /// Was @c NetworkCarryState::ura_refloat_horizon.  Record Y.
    std::optional<int> ura_refloat_horizon;
    /// The causes of a pending wire discontinuity, one bit per drain-on-emission queue
    /// (decision D7, @ref Disc): set when a source queues the satellite, cleared when its
    /// mark lands at an emitted epoch where the satellite is present (a satellite absent
    /// from the emission keeps the bit).  Each queue drains at its own place in the emit
    /// preparation, in satellite order.  Was @c NetworkCarryState::ura_retro_sats (Record
    /// R), @c eph_cutover_disc_pending (Record X), @c cb_excursion_pending_bump,
    /// @c clk_anchor_disc_pending and @c cb_reseed_disc_pending (Pending).
    unsigned disc_pending{0};
    /// Retro-bump (B1; P0-2/P1-3): per satellite, tier-independent, edge-triggered.  The
    /// satellite is flagged and already bumped (its @ref Disc::UraRetro bit is the pending
    /// bump), so a satellite that stays flagged during recovery is bumped once, on its
    /// rising edge, with no per-constellation reset storm.
    /// Was @c NetworkCarryState::retro_active.  Record A.
    bool retro_active{false};
    /// Satellite -> the clock (m) this producer emitted at that satellite's previous
    /// emission: the baseline of the coupled-mark clock step (@c NetworkCarryState::pb_hold_coupled_step_m).
    /// Maintained only while the phase-bias hold is armed; snapshotted with it (network.state_snapshot_hold_capture).
    /// Was @c NetworkCarryState::pb_hold_prev_clock_m.  Record PHC.
    std::optional<double> pb_hold_prev_clock_m;
    /// Satellite -> emitted clock (m) at the previous emitted epoch, holding
    /// only that epoch's satellites (a satellite absent there contributes no step).
    /// Snapshotted with the phase-bias hold (network.state_snapshot_hold_capture).
    /// Was @c NetworkCarryState::pb_hold_frz_prev_clk.  Record PHF.
    std::optional<double> pb_hold_frz_prev_clk;
    /// sat -> previous epoch's solved clock (m)
    /// Was @c NetworkCarryState::cb_exc_prev_clk.  ColdStart.
    std::optional<double> cb_exc_prev_clk;

    // ---- Step N4e2: the datum and QC half ----

    /// The satellite's previous wire stamp (IODE), for the switch flag of the O
    /// trace and the run-end switch count.  Empty unless the native broadcast clock a
    /// priori is armed.  Was @c NetworkCarryState::nbp_prev_iode.  ColdStart.
    std::optional<int> nbp_prev_iode;
    /// The tracked broadcast a priori (network.apriori_clock_track): the satellite's track U
    /// (m), the sum of its IF-TD columns' increments; the a priori of the solve is a + U and
    /// the wire adds U after the hold.  Empty unless armed.  ColdStart (fingerprinted).
    std::optional<double> apriori_track_m;
    /// Consecutive epochs the tracked satellite had no IF-TD column (its track held); the
    /// resumption edge reads it.  ColdStart.
    std::optional<int> apriori_track_paused;
    /// Sizes of the satellite's last between-epoch steps in the pooled phase (m), oldest first, at most 60:
    /// its ordinary step, for the clock anchor's release on a step (network.clock_anchor_step_release,
    /// network/slip/SatelliteStep.hpp) and for a step applied to the clock itself
    /// (network/solve/ClockStepMove.hpp).  Empty where neither reads it.  ColdStart, but carried in the station memory
    /// section (CS); without that a resumed run reads the bar's floor until it has 10 again.
    std::optional<std::vector<double>> clock_step_sizes;
    /// The measured steps of this satellite's clock that its value has moved by since its last emission (m, in the
    /// clock's own sign; network/solve/ClockStepMove.hpp): the emitter's continuity tests read across them
    /// (NetworkSatSolution::record_step_m).  Empty without such a step.  ColdStart.
    std::optional<double> clock_stepped_m;
    /// The last epoch in which the step of this satellite's clock was read for the clocks themselves (continuous-GPS s;
    /// network/solve/ClockStepMove.hpp): the next one is read from there.  Empty where steps are not applied to the
    /// clocks.  ColdStart.
    std::optional<double> clock_read_s;
    /// The satellite's last readings, for its clock's own motion (network.clock_anchor_follow, network/solve/ClockFollow.hpp), oldest
    /// first, at most 60.  Empty with the key off.  ColdStart: every clock counts as quiet until its readings say otherwise.
    std::optional<std::vector<ClockFollowPast>> clock_follow_past;
    /// Whether the satellite's clock counted as restless at its last reading (its edges are events).  ColdStart.
    std::optional<bool> clock_follow_restless;
    /// The noise of this epoch's tie of a restless clock (m^2), read through clockTieNoise.  Written anew at every epoch; empty for a
    /// quiet clock, the pivot and with the key off.  ColdStart.
    std::optional<double> clock_follow_tie_m2;
    /// This epoch's step has moved the satellite's held clock by the rule of network.clock_anchor_follow, so the single moves
    /// (network/solve/ClockStepMove.hpp) leave it.  Written anew at every epoch; empty for every other clock.  ColdStart.
    std::optional<bool> clock_follow_moved;
    /// The phase-visible frame hold: the satellite's phase-visible correction at the previous emitted epoch (against
    /// the raw a priori, or in the hold's level when the frame votes in it), only that epoch's satellites.  ColdStart.
    std::optional<PhaseFrameSample> phase_frame_prev;
    /// The clock-monitor refloat flag at the last stash: hard-refloat mode skip-stashes the
    /// satellite, so the D2 stash cannot carry the flag.  Was
    /// @c NetworkCarryState::prev_clock_refloat_sats.  Record QR.
    bool prev_clock_refloat{false};
    /// The ionosphere-free pin pair (sig1, sig2) of the last emitted product, compared and
    /// advanced only at the emit site, so a withheld epoch leaves it untouched.  Populated
    /// only under emit_clock_disc; not snapshotted (a warm resume has no prior for its
    /// first emit).  Was @c NetworkCarryState::last_if_pin_sel.  ColdStart.
    std::optional<std::pair<std::string, std::string>> last_if_pin_sel;
    /// Continuous GPS seconds of the satellite's last declared code-reference move or landed code-datum re-seed,
    /// written at the emit site under network.ring_fix.code_event_window_s and read by the ring fix's window.
    /// ColdStart; the chain memory section carries it (network.state_snapshot_chain_capture).
    std::optional<double> code_ref_event_s;
    /// The pin pair hold of the last kept epoch, the baseline the begin and the
    /// end of a hold are declared against, advanced only on kept epochs.  Telemetry only,
    /// not snapshotted.  Was @c NetworkCarryState::last_if_pin_holds.  ColdStart.
    std::optional<NetworkSbasis::PinPairHold> last_if_pin_hold;
    /// The satellite's open single-leg edge (network.code_pin_single_leg_hold): the pin pair
    /// lost one leg and the surviving column is held at its pre-edge value until the parked leg returns, or the edge is
    /// abandoned: the other leg leaves too, or another pair comes back (NetworkSbasis::CodePinLegEdge).  Advanced on
    /// kept epochs only, by networkCodePinLegKeptEpoch.  ColdStart in the generic snapshot; carried in the station
    /// memory section (lines OP): an edge open at a stop stays open.
    std::optional<NetworkSbasis::CodePinLegEdge> code_pin_leg_edge;
    /// The satellite participates in a datum direction constrained last epoch (the
    /// completion rows, standing invariant #7): present here but in no direction this epoch
    /// is the release edge.  Was @c NetworkCarryState::sbc_active_sats.  ColdStart.
    bool sbc_active{false};
    /// The broadcast-ephemeris IODE the satellite's carried clock state is referenced to, advanced at the eph-cutover
    /// re-level (after the rank gate, before the solve: not on an epoch the gate withholds, but on one withheld later).
    /// Empty and inert unless brdc_rts.  Was @c NetworkCarryState::relevel_iode.  Record I.
    std::optional<int> relevel_iode;
    /// The IF-pin reference pair {sig1, sig2} that produced the code-bias datum's previous
    /// values (@ref ChannelState::code_bias_prev), with the same kept-epoch lifecycle.  Was
    /// @c NetworkCarryState::code_bias_ifpin_pair_.  Record CBI.
    std::optional<std::pair<std::string, std::string>> code_bias_ifpin_pair;
    /// The satellite's code-bias split has been harvested before: a later re-seed is a
    /// return (disc bump), not a first appearance.  Accumulates for the process.  Was
    /// @c NetworkCarryState::code_bias_sat_seen_.  Record CBS.
    bool code_bias_seen{false};
    /// Stood down as a whole (network.gross_los_sat_standdown; SPEC_event_harness §24.19): the per-LOS declarations
    /// are refused and the satellite routes to the consensus-fault response.  Empty unless knobs.gl2_on.  Not
    /// snapshotted: one epoch of evidence earns it again.  Was @c NetworkCarryState::gl2_sat_down.  ColdStart.
    bool gl2_down{false};
    /// TOW at which the stand-down edge fired, for the release event's detail.
    /// Was @c NetworkCarryState::gl2_sat_since.  ColdStart.
    std::optional<double> gl2_since;
    /// The satellite is stood down (@ref gl2_down) and is to be pruned from the next emission by @c networkSolPrep;
    /// rebuilt every screened epoch.  Empty unless network.gross_los_sat_wire_withhold is on (the default).  Was
    /// @c NetworkCarryState::gl2_wire_pending.  Pending.
    bool wire_prune_pending{false};
    /// A mark the product owes this satellite from an earlier decided epoch
    /// (@c network.gross_los_emit_edges only): the gross-LOS screen re-seeded the satellite's
    /// carried ambiguity, whose response reaches the solve one epoch later, so one more mark is
    /// handed to the product's mark queue (@ref Disc::UraRetro) at the next decided epoch, which
    /// lands it at the satellite's first emission from there.  Set and cleared by
    /// @c networkGrossLosScreen.  Pending.
    bool gl_mark_owed{false};
    /// A slip at the gauge-pinned datum receiver queued the satellite's shared phase-bias
    /// skip-stash (consumed and cleared at this epoch's stash).  Not snapshotted.  Was
    /// @c NetworkCarryState::datum_reref_pb_sats.  ColdStart.
    bool datum_reref_pb{false};
    /// The same slip queued the network-wide ambiguity reseed, applied at the first drain
    /// after the skip-stash.  Was @c NetworkCarryState::datum_reref_amb_sats.  ColdStart.
    bool datum_reref_amb{false};
    /// The satellite's stable vertex id in the invariant-carry graph (a disjoint high
    /// range, numbered in first-sighting order).  Was @c NetworkCarryState::carry_sat_vertex.
    /// Record SV.
    std::optional<int> carry_vertex;
};

/// One open INC-2 bridge: the key's gauge is realized by a soft shared row at
/// @c value instead of a tree-edge or anchor pin.
struct PinBridge {
    double value = 0.0;      ///< the held shared phase bias (m), from pb_level_prev at open time
    int    folds = 0;        ///< consecutive epochs this bridge has been folded (staleness bound)
    double opened_tow = 0.0; ///< TOW of the epoch it opened (trace only)
};

/// One (satellite, signal) key's emit-side phase-bias hold state.
struct PbHoldKey {
    double        held_m{0.0};       ///< The estimate at the generation's start; emissions write it plus any transfer.
    std::uint32_t generation{0};     ///< 1-based; 0 never appears on a live entry.
    double        last_emit_s{0.0};  ///< Product content time (s) of this key's last emission.
    /// The level-aware hold (@c network.emit_pb_hold_phase_clock, and the bridge of @c network.emit_pb_hold_smoothed):
    /// the satellite's common-removed emitted clock @f$\tilde c = c - M@f$ at this generation's start (moved when a
    /// smoothed key leaves its clone).  The held emission is @c held_m + (c~(t) - frz_ref).  0 and unread
    /// unless one of the two modes is armed.
    double        frz_ref{0.0};
    /// False when the generation started on an epoch without an emitted
    /// clock for the satellite (no reference; the key is held plainly).
    bool          frz_ok{false};
    /// The transfer written at this key's last held emission (m), reused
    /// on an epoch without an emitted clock for the satellite.
    double        frz_last{0.0};
    /// The key's clone died this generation of a cause other than the
    /// anchor's withdrawal or disengagement, and the key carries the level-aware hold's
    /// transfer from the switch on for the rest of the generation.
    bool          smh_reverted{false};
    /// The clone's transfer written at this key's last smoothed emission (m).
    double        smh_last{0.0};
    /// The key left its clone while it had no reference (@ref frz_ref; its generation started without an emitted
    /// clock), so the reference is taken at the satellite's next emitted clock, where the transfer continues from the
    /// last one written.  A key that has a reference does not wait: when it leaves the clone, the clone's passed
    /// motion is folded into the reference.
    bool          smh_ref_pending{false};
    /// The key's last held emission wrote its clone's transfer (so a
    /// clone that is not live now is a switch to the bridge).
    bool          smh_on_clone{false};
    /// The level-aware hold's transfer at the key's last smoothed emission (m).  The clone's transfer is this value
    /// minus the clone's passed motion (@ref PbHoldClone::phi).  Reused on an epoch without an emitted clock for the
    /// satellite.
    double        smh_lah_last{0.0};
};

/// One satellite signal's carried state (step N4d), keyed by @c SatSignalId in (satellite,
/// signal) order: the order of the "<sat>_<signal>" (ambiguity) and "<sat>|<signal>" (hold)
/// keys it replaces, whose signal is a phase code (O1, O2).  A cell is present exactly when
/// the old map held the key.
struct SatSignalState {
    /// Kind → content time of the last reinit fold of the (satellite, signal), the old
    /// (kind, sat, signal) key below the satellite signal (O4), for multi-epoch-gap
    /// coverage.  An empty signal (the satellite-wide @c SignalId{}) is the wildcard: the clock-QC
    /// feeds (inflate_q stash marks, clock refloats) mark a whole satellite kind by
    /// kind, a datum-station slip marks the satellite's phase biases, other reinit sources one (sat, signal) family,
    /// because that is the granularity at which a phase-bias datum is re-referenced.
    /// buildCplRow probes the exact key, then the wildcard.
    /// Was @c NetworkCarryState::tu_reinit_hist.  ResumeSeeded.
    std::optional<std::map<SharedParamKind, double>> tu_reinit;
    /// The anchor station name of the (satellite, signal), read when electing and advanced at the election: the sticky
    /// incumbent under network.phase_datum_prioritized (kept while it still tracks the satellite), the station of the
    /// satellite's parent edge under network.phase_datum_eq34; empty and unread on the legacy path.  Written to
    /// the snapshot under network.state_snapshot_frame_capture and restored under
    /// network.resume_frame_restore.
    /// Was @c NetworkCarryState::anchor_incumbent.  Record PA.
    std::optional<std::string> anchor_incumbent;
    /// Sticky continuous target (R2): the pin target at which each incumbent anchor is
    /// currently realized, per (sat, signal) "sat_signal" key.  Without it the
    /// continuous handover is a one-epoch deferral: the ledger pin reverts to 0 at T+1
    /// and the frame steps anyway (measured null in §5.0).  Entries exist only for keys
    /// whose last handover was continuous (a cold pin or a first sighting realizes the
    /// 0-frame and stores nothing); rebuilt with anchor_incumbent at each election, so
    /// a key that leaves the union drops its target with its incumbent.  Empty unless
    /// `knobs.pd_handover_continuous`.  Written to the snapshot only under
    /// network.state_snapshot_frame_capture and restored only under
    /// network.resume_frame_restore; otherwise a resume's first handover is cold.
    /// Was @c NetworkCarryState::anchor_pin_target.  Record PT.
    std::optional<double> anchor_pin_target;
    /// Bridge source (INC-2): the last solved shared phase bias per "sat_signal",
    /// harvested at the D2 stash (kept epochs only, like code_bias_prev_).  Kept apart
    /// from prev_carry on purpose: under carry_invariant the shared PhaseBias carry is
    /// not stashed at all, so prev_carry would be an empty source there.
    /// Was @c NetworkCarryState::pb_level_prev.  ColdStart.
    std::optional<double> pb_level_prev;
    /// The open INC-2 bridge of the key (absent: no bridge).
    /// Was @c NetworkCarryState::pin_bridge.  ColdStart.
    std::optional<PinBridge> pin_bridge;
    /// The held S-basis ledger: ambiguity key -> the frozen datum
    /// (@ref PhaseBasisEntry).  Written once per anchor tenure by the election and read
    /// by it on every later epoch of that tenure, so the pinned value is a constant
    /// rather than something re-derived from a moving carry.  Empty on every run
    /// without network.phase_datum_held_basis.
    /// Was @c NetworkCarryState::phase_basis.  ColdStart.
    std::optional<PhaseBasisEntry> phase_basis;
    /// "<sat>|<signal>" -> the held value and its generation (knob
    /// @c network.emit_pb_hold).  Owned here rather than in the seam because it must
    /// survive the epoch loop; empty and never touched when the knob is off.  Written to
    /// the snapshot under network.state_snapshot_hold_capture and restored under
    /// network.resume_hold_restore; otherwise a warm resume first-sights every
    /// key: it starts again at generation 1 from the current estimate, which re-levels the wire by the whole
    /// difference the hold had accumulated.  A key that was in generation 1 when the snapshot was written shows the
    /// consumer no change of generation, so the consumer does not re-float its ambiguity for that step.
    /// Was @c NetworkCarryState::pb_hold.  Record PH.
    std::optional<PbHoldKey> pb_hold;
    /// Hold key ("sat|signal") -> its clock clone (network.emit_pb_hold_smoothed).
    /// A clone lives at most for its key's generation; a dead one stays until a clone born again in the same
    /// generation replaces it, or the next generation drops it.  Empty and untouched unless the mode is armed.  Not
    /// snapshotted: the clone is a coupling row stamped on the write epoch's stash; the
    /// hold restore (network.resume_hold_restore) queues its birth again in the restored generation
    /// (@ref smh_pending, the rule a generation start applies), and the key carries the
    /// level-aware hold's transfer until the birth, the continuous switch of a clone's death.
    /// Was @c NetworkCarryState::smh_clone.  ColdStart.
    std::optional<PbHoldClone> smh_clone;
    /// The key's queued clone birth (sat, signal and generation filled in): at a generation's start, after the clock
    /// anchor left its clone, or by the hold restore; it waits for the first stash at which the anchor holds the clock.
    /// Was @c NetworkCarryState::smh_pending.  Pending.
    std::optional<PbHoldClone> smh_pending;
    /// Hold key ("sat|signal") -> its block clone (a clock row and the
    /// phase-visible row on one lifetime).  Carried whenever the smoothed hold is armed,
    /// as its instrument (the split of the passed motion); the wire never reads it.
    /// Was @c NetworkCarryState::smh_block.  ColdStart.
    std::optional<PbHoldClone> smh_block;
    /// Hold keys whose block clone waits for a birth (as @c smh_pending).
    /// Was @c NetworkCarryState::smh_block_pending.  Pending.
    std::optional<PbHoldClone> smh_block_pending;
    /// The anchor station name of the last emitted product, advanced only at emit (as the last-ever pivot); a change
    /// against it is traced as an event, and the consumer's discontinuity comes from the emitter's bias-jump test.
    /// Never erased: a returning key is compared with the anchor of its last emission.  Was
    /// @c NetworkCarryState::emitted_anchor ("sat_signal"; step N4e2, re-placed from the
    /// satellite rows).  ColdStart; the chain memory section carries it.
    std::optional<std::string> emitted_anchor;
    /// The continuous-GPS second at which the key's datum was last realized and emitted
    /// (eq34 reattach hygiene, warm conditioning): advanced at the emit site of
    /// @ref emitted_anchor and read by network/solve/AnchorHygiene.cpp.  Empty unless the mechanism is armed;
    /// snapshotted in the chain memory section only.  Was @c NetworkCarryState::emitted_anchor_s (step
    /// N4e2, re-placed from the satellite rows).  ColdStart.
    std::optional<double> emitted_anchor_s;
    /// The satellite signal's component datum receiver r1 last epoch: a root change shifts the whole component frame,
    /// so it re-references every satellite even where all tree edges survived, unless the root row of the event table
    /// pins the new root at its carried bias.  Replaced wholesale per election.  Was
    /// @c NetworkCarryState::eq34_sat_root ("sat_signal"; step N4e2, re-placed from the
    /// satellite rows).  Record EQS.
    std::optional<std::string> eq34_sat_root;
    /// The key was a satellite of its band's eq34 chain tree at an earlier election: set at each
    /// election for every satellite of the tree of the key's band, never cleared.  The returning and the slip
    /// row of the chain's event table read it to tell a satellite that rejoins the tree after an
    /// absence from one it has never seen (a birth, which both rows leave alone).  Written only with
    /// @c network.phase_datum_eq34_event_rows holding @c returning or @c slip, so it is false on every other run.
    /// ColdStart: after a warm resume the absent vertices are births unless the chain memory section restores it.
    bool eq34_tree_seen{false};
    /// The datum receiver of the eq34 chain tree this key's satellite was a vertex of at the last
    /// election on the key's band.  Replaced wholesale at each election, so a satellite absent from the
    /// last election's trees has none (unlike @ref eq34_sat_root, the extend-only merge-back does not keep
    /// it).  The merge and split row of the chain's event table compares the two ends of a tree edge by
    /// it.  Written only with @c network.phase_datum_eq34_event_rows holding @c merge_split, so it is
    /// absent on every other run.  ColdStart: only the chain memory section carries it, and the loader drops the entry
    /// when a snapshot is written without that section (network.state_snapshot_chain_capture).
    std::optional<std::string> eq34_tree_root;
};

/// The station-level dispositions (@c network.gross_los_station_tier),
/// keyed by station.  @c gross means every one of that station's code rows
/// folds at the deweight; @c sats is the satellite set the last screened epoch saw,
/// which @ref networkGrossLosPublishScales turns into per-satellite scales (the
/// assembly's map is per satellite, so a station-wide fold is expressed as "every
/// satellite this station tracks").  Empty unless @c knobs.gl_station_tier.
struct GrossLosStationState {
    bool   gross{ false };       ///< The station is declared.
    int    clear_streak{ 0 };    ///< Consecutive screened epochs at or under the cap while declared.
    double declared_tow{ 0.0 };  ///< TOW of the standing declaration.
    long long n_declared{ 0 };   ///< Declarations over the run for this station.
    std::set<std::string> sats;  ///< Satellites the station was last seen screening.
};

/// The drift half of the carried (bias, drift) pair for RX-CLK-in-block, keyed like
/// @ref StationSignalState::rx_clk but populated only for the primary clock (kind ""); an ISB is a
/// near-constant bias and takes a pure random walk.  Kept in its own field rather
/// than added to @c LocalCarry, because @c LocalCarry is shared machinery used by
/// the other carries, none of which has a rate.
///
/// This state exists because the network producer never writes its solution back
/// into the station's parameter set: @c x_lin(clock) is set once (0, or the latched
/// cold_clock_seed median) and is constant for the run, so @c x_r carries the whole
/// clock including its ramp of about 0.3 m/s (9 m per 30 s epoch, about 30 sigma
/// against a bias-only prior).  The rate is a scalar Kalman state driven by the
/// harvested increments; it also supplies the one-step prediction whose innovation
/// is the clock-jump detector.
struct RxClkRate {
    double rate{0.0};          ///< Estimated drift, m/s (GPS-referenced, same frame as the clock state).
    double rate_var{-1.0};     ///< Its variance, m^2/s^2.  < 0 = never updated, so the injector uses network.carry_rx_clock_rate_var0_m2ps2.
    double prev_abs{0.0};      ///< Previous harvested absolute clock (m): the increment's left end.
    double prev_s{-1.0};       ///< Its time (s).  < 0 = no previous sighting.
    double prev_var{0.0};      ///< Its harvested variance (m^2), for the increment's measurement noise.
    long long n_incr{0};       ///< Increments folded.  0 = no rate yet: the jump gate then tests with an uninformative rate prior.
};

/// One station's carried state below the station, in @ref GnssProcessor::net::StationState::signals "StationState::signals": each
/// member has its own key space (the string its old key carried after the station index),
/// and a cell is present in a member exactly when the old map held (station, key).
struct StationSignalState {
    /// The carried receiver-clock-family local columns for RX-CLK-in-block
    /// (@c network.carry_rx_clock_in_block), keyed (station index, kind), with kind ""
    /// for the primary receiver clock and the system name for each ISB.  The value is
    /// the absolute clock/ISB in metres (x_lin + x_r) as of @c last_seen_s, with the
    /// F3 bookkeeping (@c blk / @c blk_idx / @c coupling) that every in-block column
    /// carries.  Not snapshotted: a warm resume cold-starts it, which is one epoch of
    /// white-clock behaviour, and a restored entry would carry no block anyway.
    /// Key: the clock kind ("" for the primary clock, the system name for an ISB).  Was
    /// @c NetworkCarryState::rx_clk_carry.  ColdStart.
    std::optional<LocalCarry> rx_clk;
    /// The drift half of @ref rx_clk (the struct @ref RxClkRate documents it); the primary
    /// clock only.  Was @c NetworkCarryState::rx_clk_rate.  ColdStart.
    std::optional<RxClkRate> rx_clk_rate;
    /// Per-(station index, "sys_RPB_σ") receiver phase-bias carry for the eq34 chain datum:
    /// local time-linking of δ_{r,σ} (spec D6 v2 in its minimal local form, with no
    /// border promotion).  Re-estimating the RPB fresh each epoch injects
    /// anti-correlated per-epoch wander into every individual ambiguity float of that
    /// (station, σ): DDs cancel it exactly, but the per-key phase-leveling carry does
    /// not, which damages the datum-invariant DD steps.  Read-only during the parallel
    /// matrix build (fold), written at the serial post-solve stash, moved at the election with a known step of the
    /// receiver's chain frame and erased when that step is unknown (any step with the carry shift off), and pruned on
    /// gap like @ref ArcState::amb.  Inert unless network.phase_datum_eq34 with
    /// phase_datum_eq34_rpb_q_m2s > 0.  With network.phase_datum_eq34_rpb_in_block the same
    /// entry also holds the bias's regression on the border and its row of the station's
    /// harvest block, and folds as a column of the station's block instead of a diagonal
    /// prior (network/carry/RxPhaseBiasCarry.hpp); the chain's root row reads its value on
    /// either route.
    /// Key: the receiver phase-bias state key ("sys_RPB_signal").  Was
    /// @c NetworkCarryState::rpb_carry.  ColdStart as a record; the saved state holds it with the stations' joint covariances
    /// (network/state/StationJointMemory.hpp).
    std::optional<LocalCarry> rpb;
    /// rx-CB carry: carried receiver code-bias posteriors, keyed (station index, CB
    /// state key).  Harvested outside the carry_warm bracket, so that it works without phase leveling, except with
    /// network.carry_rx_code_bias_in_block: then in the block harvest, inside the bracket.  Inert unless
    /// network.carry_rx_code_bias.
    /// Key: the code-bias state key.  Was @c NetworkCarryState::rx_cb_carry.  Record RC.
    std::optional<LocalCarry> rx_cb;
    /// The receiver's parent-edge satellite in last epoch's eq34 spanning tree, for the
    /// signal family "<c>|<sigma>" (the key; the old key was "<station name>|<c>|<sigma>").
    /// With @c anchor_incumbent (the satellite side) it is last epoch's tree; replaced
    /// wholesale per election.  Was @c NetworkCarryState::eq34_rx_parent.  Record EQP.
    std::optional<std::string> eq34_rx_parent;
    /// The receiver was a vertex of the eq34 chain tree of the signal family "<c>|<sigma>" (the
    /// key) at an earlier election, as a root or below one: set at each election for every
    /// receiver of the tree of that family, never cleared.  The returning and the slip row of the chain's
    /// event table read it to tell a receiver that rejoins the tree after an absence from one it
    /// has never seen (a birth, which both rows leave alone).  Written only with
    /// @c network.phase_datum_eq34_event_rows holding @c returning or @c slip, so it is false on every other
    /// run.  ColdStart: after a warm resume the absent vertices are births unless the chain memory section restores it.
    bool eq34_tree_seen{false};
    /// The value (m) the eq34 chain pinned this receiver's phase bias at, for the signal family's
    /// receiver phase-bias key (the key, like @ref rpb), when the receiver is a component root and a
    /// root handover pinned it at its carried value.  The root row of the chain's event table keeps
    /// the target while the receiver stays a root, so a pinned bias that the carry no longer
    /// refreshes keeps its frame.  Replaced wholesale at each election: a receiver that is no root
    /// now loses it.  Written only with @c network.phase_datum_eq34_event_rows holding @c root, so it
    /// is absent on every other run.  ColdStart: only the chain memory section carries it, and the loader drops the
    /// @c root entry when a snapshot is written without that section (network.state_snapshot_chain_capture).
    std::optional<double> eq34_root_rpb_target;
    /// The datum receiver of the eq34 chain tree this receiver was a vertex of at the last election on
    /// the signal family "<c>|<sigma>" (the key): the receiver itself when it was the root.  Replaced
    /// wholesale at each election, so a receiver absent from the last election's trees has none.  The
    /// merge and split row of the chain's event table compares the two ends of a tree edge by it.  Written
    /// only with @c network.phase_datum_eq34_event_rows holding @c merge_split, so it is absent on every
    /// other run.  ColdStart: only the chain memory section carries it (writing a snapshot without it drops the entry).
    std::optional<std::string> eq34_tree_root;
};

/// The memo of one anchor-level hold (network/solve/AnchorLevelHold.hpp): what the
/// hold of one (station, constellation) did last epoch.  Written by the serial tally only.
struct LevelHoldMemo {
    bool      held{false};        ///< A hold row was built last epoch.
    bool      tenure{false};      ///< The station anchored a family of the constellation last epoch.
    long long since_ep{0};        ///< The loop epoch the current hold started.
    double    level{0.0};         ///< The carried level the last row held (a_r^T x_prev, m).
};

/// The memo of the receiver geometry-free datum of one (station, constellation)
/// (@c network.rx_gf_datum birth_prior or hard): what the datum did last epoch, read by the serial
/// tally networkRxGfDatumTally to classify an uncarried DCB column (birth, return, uncarried) and
/// to raise the datum's edges as events.  Written by that tally only.
struct RxGfDatumMemo {
    bool      active{false};     ///< The DCB column was present (a record was written) last epoch.
    bool      carried{false};    ///< It folded a carried row last epoch.
    double    last_s{0.0};       ///< The carry clock (s) of the last epoch with the column present.
    long long since_ep{0};       ///< The loop epoch of the current placement (birth or return).
    double    target{0.0};       ///< The last hard row's target (m, absolute).
};

/// The band identity check's memory of one constellation at a station (network/assembly/BandIdentity.hpp).
/// Written by networkBandIdentity only.  The times are continuous GPS seconds; -1 is none.
struct BandIdentityMemo {
    double    fail_from_s{-1.0};     ///< The first epoch of the unbroken run of failing epochs.
    long long fail_epochs{0};        ///< The failing epochs of that run.
    double    clean_from_s{-1.0};    ///< The first epoch of the unbroken run of clean epochs.
    double    parked_from_s{-1.0};   ///< The epoch the constellation was parked (-1: it is not).
    std::set<std::string> failing;   ///< The satellites that failed when last judged (trace on only; not while parked).
    ThirdBandStore third;            ///< The third-band trigger's stretches (empty unless it is on).
    bool third_firing{false};        ///< The third-band trigger fired, and has not passed since.
};

/// The SD EWL integer fixes of one station: constellation letter -> satellite -> fix.
using SdEwlFixes = std::map<char, std::map<std::string, SdEwlFix>>;

/// The station verdict's states (network.station_verdict, network/qc/StationVerdict.hpp).
enum class StationVerdictState : std::uint8_t {
    In = 0,        ///< In the network, every role open (but the datum receiver's in its first hour after a return).
    Suspect = 1,   ///< Named by RAIM's attribution: barred as datum receiver and satellite host; its data kept.
    Out = 2,       ///< Confirmed (or planted): its observations withheld until its return (or to the end of the run).
};

/// Why a station out stays out to the end of the run (network.station_verdict_return), or, with the way back armed
/// (network.station_verdict_retry), until its next retry (by the operator: until the operator's return).
enum class StationVerdictFinal : std::uint8_t {
    None = 0,        ///< Not final: a station out returns after its proof.
    Unsettled = 1,   ///< Its station-user had not settled 3 hours after the out edge.
    Unstable = 2,    ///< Out for the third time in the run, or named by the pull after a return (a moving station, network.station_verdict_pull).
    NamedAgain = 3,  ///< Named by rule K or rule V after a return at its held coordinate; with the way back armed also out by any rule within a day of a retry's return.
    Operator = 4,    ///< Out by the operator's command (network.station_verdict_commands): no proof, no retry.
    OperatorRefused = 5,   ///< The operator's coordinate refused by the up check (network.station_verdict_up_check): no retry, until the operator confirms it or gives another.
};

/// The way back of a station the verdict holds out for good (network.station_verdict_retry,
/// network/qc/StationWayBack.hpp); untouched with it off, clocks in continuous GPS s.  Written by its two steps, by the
/// return with its up check and by the operator's commands; snapshotted but for @c proof_s (a proof starts again).
struct StationWayBack {
    double final_s{-1.0};        ///< The final edge being waited on (-1: not final, or not read yet).
    double next_retry_s{-1.0};   ///< When it is proven again (-1: no retry set, as when given up).
    int    failed{0};            ///< Failed retries in a row.
    bool   trying{false};        ///< In a retry: its proof, or its return less than a day ago.
    std::array<double, 3> out_history_s{-1.0, -1.0, -1.0};   ///< Last three out edges by a rule, newest last (-1 none).
    double proof_s{-1.0};        ///< Its station-user's start: the settle limit counts from it (-1: none started).
    bool   operator_coord{false};   ///< Its held coordinate was given by the operator (network.station_verdict_commands).
    bool   operator_check{false};   ///< The proof under way tests that coordinate: its settle says whether the data agree.
};

/// One station's verdict (network.station_verdict).  Written by networkStationVerdict (after the FrameDiag observers),
/// the return, the way back and the operator's commands; read at the next epoch by networkStationVerdictWithhold (Out)
/// and the chain's election (not In).  Carried across a warm resume in the station memory section (SV lines; the windows
/// of rule K, the pull and rule V in the lines VW), but for the shield's flag, the gap time, the planted return time,
/// adopted_* and return_sigma_enu.  Clocks: continuous GPS seconds, across the week's roll; *_max_tow: times of week.
struct StationVerdictRecord {
    StationVerdictState state{StationVerdictState::In};   ///< The current state.
    double first_swept_s{-1.0};      ///< The station's first congruence sweep (its first minutes are not read).
    bool   calibrated{false};        ///< A sweep of the station has been read against a calibrated sigma0.
    double suspect_since_s{-1.0};    ///< The current suspect episode's first naming.
    double last_named_s{-1.0};       ///< The last epoch RAIM named the station over the bar.
    double last_prominence{0.0};     ///< That naming's prominence.
    bool   chronic_reported{false};  ///< The current suspect episode passed an hour and was reported.
    /// The earthquake response's opening shielded the station at the last epoch (network/qc/StationOpen.hpp,
    /// stationOpenShields): the verdict read it, and its out edges but a plant's were withheld.
    bool   open_shielded{false};
    double out_s{-1.0};              ///< The epoch the station went out.
    double out_t{0.0};               ///< The congruence t that confirmed it (rule F; 0 for every other out edge).
    bool   planted{false};           ///< It went out on a planted verdict or by the operator's command.
    /// That planted verdict's return time (-1 none): with "STATION@out@back" the station is out by the operator's word
    /// until that epoch, with no station-user and no settle limit; its proof starts there.  A back time of week under
    /// the out time of week is in the next week.  Not in the snapshot: a warm resume reads it from the plants again.
    double planted_back_s{-1.0};
    /// The time the settle limit does not count (s): network-wide gaps (stationVerdictRestartDue) since the out edge,
    /// with the way back since its station-user's start, and the time before a planted return.  Not in the snapshot.
    double gap_s{0.0};
    // The return (network.station_verdict_return); with it off the verdict still counts out_edges.
    int    out_edges{0};             ///< Out edges in the run, planted too; with the way back armed, the rules' in the last 7 days.
    int    adoptions{0};             ///< Times its held coordinate was replaced by a settled position.
    StationVerdictFinal final_out{StationVerdictFinal::None};   ///< Why a station stays out (None: a proof decides).
    bool   return_pending{false};    ///< Returned at the last epoch: the cold drop runs at this one.
    double returned_s{-1.0};         ///< The last return (continuous GPS seconds): no datum receiver for an hour.
    /// The last adoption (continuous GPS seconds; -1 none), written at the epoch of the move: a state about the
    /// station's coordinate carried from before it (the position prior's offset) predates the move.  Not in the
    /// snapshot: after a warm resume it reads -1 (the resume restores the adopted coordinate as the held one).
    double adopted_s{-1.0};
    std::array<double, 3> adopted_shift_ecef{0.0, 0.0, 0.0};   ///< That adoption's move of the held coordinate (ECEF, m).
    std::array<double, 3> adopted_sigma_enu{0.0, 0.0, 0.0};    ///< The station-user's stated sigma at its settle (east, north, up; m).
    /// The station-user's stated sigma at the settle of the last return, adopted or at the held coordinate (east,
    /// north, up; m): the birth sigma of the position prior's re-birth at the cold entry.  Not in the snapshot.
    std::array<double, 3> return_sigma_enu{0.0, 0.0, 0.0};
    /// The last return was at the held coordinate, with no adoption: rule K or rule V naming the station again keeps it
    /// out to the end (the pull naming a returned station keeps it out whatever the return).  Written at every return;
    /// in the SV line with network.station_verdict_fraction, network.station_verdict_pull or
    /// network.station_verdict_variance.
    bool returned_held{false};
    // Rule K (network.station_verdict_fraction); untouched with it off.  In the station section's line VW.
    long long k_rows{0};             ///< Its ring-fix rows in the open window.
    long long k_fraction{0};         ///< Of them, refused for fraction.
    long long k_held{0};             ///< Of them, held or decided.
    int    k_present{0};             ///< Windows with rows, in a row, before the open one.
    int    k_over{0};                ///< Read windows in a row at or over the bar (network.station_verdict_fraction_windows).
    double k_max_signal{0.0};        ///< The largest signal read (0 before one is read).
    double k_max_tow{-1.0};          ///< The epoch that closed that window (-1: none read).
    // The pull (network.station_verdict_pull); untouched with it off.  In the station section's line VW.
    double p_window_max{-1.0};       ///< Its largest pull in the open window (-1: none read).
    std::array<double, 3> p_window_enu{0.0, 0.0, 0.0};   ///< The carried offset at that pull (east, north, up; m).
    int    p_over{0};                ///< Closed windows in a row at or over the bar and past the return's moved floors.
    double p_max_signal{0.0};        ///< The largest pull read in a closed window (0 before one is read).
    double p_max_tow{-1.0};          ///< The epoch that closed that window (-1: none read).
    // Rule V (network.station_verdict_variance); untouched with it off.  In the station section's line VW.
    int    v_over{0};                ///< Read windows of the network variance ratio in a row at both of rule V's bars.
    int    v_last_window{-1};        ///< The last such window's index (-1: none): the next counts on only if it follows.
    double v_max_signal{0.0};        ///< The largest reading of a read window, min(phase ratio / 4, code ratio / 5).
    double v_max_tow{-1.0};          ///< The epoch that closed that window (-1: none read).
    StationWayBack way;              ///< The way back from a final edge (network.station_verdict_retry).
    StationFirstProof first_proof;   ///< The proof a second one has to agree with (network.station_verdict_question; line SF).
    StationAskState ask;             ///< The question that stands at the station (network.station_verdict_ask); not in the snapshot.

    /**
     * @brief Whether the station began afresh within some time: by a return, or where a repeated question closed at its held place.
     * @param now_s    The epoch (continuous GPS seconds).
     * @param within_s The time (s).
     */
    bool beganAfresh(double now_s, double within_s) const {
        const double since_s = returned_s > ask.fresh_s ? returned_s : ask.fresh_s;
        return since_s >= 0.0 && now_s - since_s < within_s;
    }
    /**
     * @brief Whether the station gives up the datum roles of some constellation.
     * @param question_roles Whether a question's bar takes the datum roles too (network.station_verdict_question_roles).
     * @return True for a suspect or out station, and for one that a question bars or whose links come back after the bar.
     */
    bool rolesBarred(bool question_roles) const {
        return state != StationVerdictState::In || (question_roles && (ask.barred() || ask.easing()));
    }
    /**
     * @brief Whether the station gives up the datum roles of one constellation: the one rule for the chain's election
     *        (network/solve/ChainDatum.cpp), which refuses it a new edge as a host while another station can be, and for
     *        whoever asks the election for a host (network/ar/RingFixLevelAgreement.cpp).
     * @param system         The constellation's letter.
     * @param question_roles Whether a question's bar takes the datum roles too (network.station_verdict_question_roles).
     * @return True for a suspect or out station in every constellation, and for one under a question where the bar, or the
     *         easing after it, names the constellation.
     */
    bool rolesBarredFor(char system, bool question_roles) const {
        return state != StationVerdictState::In || (question_roles && ask.rolesBarredFor(system));
    }
};

/// A station's entry bookkeeping (network.station_single_band_park, network.station_entry_cold):
/// whether it has been in the solve, the current absence of a station that had data and was not
/// admitted, and the current park episode.  Written by networkStationEntryTrack after the
/// station loop; read by the cold entry at the next epoch's start.
struct StationEntryRecord {
    bool        ever_in_solve{false};   ///< The station has entered the solve at least once.
    long long   out_epochs{0};          ///< Consecutive epochs refused (had data, not admitted); 0 = not out.
    double      refused_at_tow{-1.0};   ///< TOW of the first epoch of the current absence.
    std::string family;                 ///< The column family that failed at that refusal ("RPB", "unnamed", "assembly").
    long long   park_epochs{0};         ///< Consecutive admitted epochs with a parked column; 0 = no episode open.
    std::string park_families;          ///< The families parked when the episode opened.
    std::vector<std::string> park_keys; ///< The receiver phase-bias keys parked during the episode (their carries are dropped when it closes).
};

/// The place that a reading of the whole network gave a station over a stop (network/slip/StationMovePlace.hpp), kept with the opening
/// about it until the network's shape has been asked whether the reading was right, and written into the saved state with it.
struct StationPositionGiven {
    std::array<double, 3> old_enu{0.0, 0.0, 0.0};    ///< The offsets before the opening (east, north, up; m): the old place.
    std::array<double, 3> move_enu{0.0, 0.0, 0.0};   ///< The estimate (m): the given place is @c old_enu plus this.
    /// Its stated sigma, one axis across (m).  Of a station that could not be read: how well its old place was known (the carried sigma before
    /// the opening), at which a give-back puts it back; 0: not known, since an earlier opening still stood, and it does not go back.
    double sigma_across_m{0.0};
    int    asked{0};                                 ///< Of the judge's times, how many are past.
    double last_s{-1.0};                             ///< The last epoch the judge has counted (continuous GPS seconds); -1: none yet.
    double stopped_s{0.0};                           ///< Seconds of further stops since the opening: they do not count toward the judge's times.
    bool   pending{true};                            ///< The judge has not decided yet.
    /// The station went back to its old place; the opening is the one it went back with.  With @c placed false: opened for a reason of its own,
    /// its opening stood outside the frame, or left it, when the others went back.
    bool   back{false};
    /// False: the station could not be read over the stop.  It is opened about its old place and nothing is asked of it; until it is
    /// seen again the opening begins anew at each epoch, so that it stands its full time from then on (@c networkStationOpenAfterSolve).
    /// A give-back gives it its old place (@c move_enu zero), and this is true from then on.
    bool   placed{true};
    /// Of a station that was read while an earlier opening still stood: how well each axis of @c old_enu was known at this opening (m), at
    /// which a give-back puts it back where that is looser than the prior's own sigma.  0: no earlier opening stood.
    std::array<double, 3> old_sigma_enu{0.0, 0.0, 0.0};
};

/// The opening (the earthquake response, network.station_open_response; network/qc/StationOpen.hpp): the in-run form
/// of a planted opening (network.station_position_sigma_by_station with "from_tow").  From @c open_s the station is at
/// its opened sigmas, out of the frame set, and the pull does not read it; the variance step is taken once, by the
/// first carry after @c open_s.  The opening ends when the station rejoins the frame (@c joined_s), after which the
/// station is at the network's sigmas and in the frame set again, or 2 hours after @c open_s at the most, closed
/// then whatever its state in the same way (@c closed_by_limit), or when an operator's plant takes the station out
/// (@c closed_by_plant) or the station verdict does after the shield's hour (@c closed_by_verdict).  At an opening by
/// route B or C, the station's arcs born since the event (@c event_s) are born again at its first epoch
/// (@c since_event) and its holds decided since the event are released at the decision.
struct StationPositionOpening {
    double open_s{-1.0};      ///< When the opening takes effect (continuous GPS seconds).
    double sigma_h_m{0.0};    ///< The opened sigma of the east and north offsets (m).
    double sigma_u_m{0.0};    ///< The opened sigma of the up offset (m); 0 when up is held.
    double joined_s{-1.0};    ///< When the station rejoined the frame; -1: the opening stands.
    /// The offsets (east, north, up; m) at the rejoin: the point about which the pull is read after it.
    std::array<double, 3> joined_enu{0.0, 0.0, 0.0};
    /// Their stated sigmas then (m; 0 where nothing was carried).  The pull after the rejoin counts them, since the
    /// estimate goes on from that point to the station's position as the data improve.  Offset and sigma of an axis are
    /// taken once more when the station is known well enough (@ref stationOpenOriginStep).
    std::array<double, 3> joined_sigma_enu{0.0, 0.0, 0.0};
    /// Route C: every arc of the station is to enter PASS A's free-epoch latch at its first epoch from @c open_s
    /// (network/slip/PassASlipDrains.hpp, passAStationOpenRestartStage); cleared when done.  With an opening at the old place after a
    /// give-back (@c given->back): the arcs that are carried as floats alone.
    bool   restart{false};
    /// The opening was closed by its 2-hour limit, not by the stability test (@c joined_s is the close).
    bool   closed_by_limit{false};
    /// The opening was closed by an operator's plant taking the station out (@c joined_s is the close, when it stood);
    /// it shields nothing after.
    bool   closed_by_plant{false};
    /// The opening was closed by the station verdict taking the station out after the shield's hour (@c joined_s is
    /// the close).
    bool   closed_by_verdict{false};
    /// The event's epoch the opening dates the move from (continuous GPS seconds; routes B and C): the epoch of route A
    /// or D that opened route B's window, just after the last sweep that read the station under the bar for route C (at
    /// most 300 s back).  -1: none (routes A and D, whose openings act inside the event's epoch).
    double event_s{-1.0};
    /// Routes B and C: the station's arcs born since @c event_s are to enter PASS A's free-epoch latch at the
    /// opening's first epoch (network/slip/PassASlipDrains.hpp, passAStationOpenRestartStage); cleared when done.
    /// Not set with @c restart, which latches every arc.
    bool   since_event{false};
    char   route{'A'};        ///< The route that opened it: 'A', 'B', 'C' or 'D'.
    int    group{0};          ///< The group's size; for route B the stations at the bar outside route A's or D's group.
    double stat{0.0};         ///< RAIM's prominence (route A), the screen's statistic (routes B and C) or the move's (route D).
    int    count{0};          ///< Openings of the station in the run.
    /// The rejoin test: the end of the window being filled (continuous GPS seconds; -1: none yet).
    double window_end_s{-1.0};
    /// The rejoin test: the offsets (east, north, up; m) at the ends of the windows since the opening's window, the
    /// most recent last (at most 6 are kept).
    std::vector<std::array<double, 3>> marks{};
    /// The new place it was opened about (@c network.station_open_field_place); absent: opened about the offsets it had.
    std::optional<StationPositionGiven> given{};

    /// @return True while the opening stands at @p now_s (taken effect, not rejoined).
    bool standsAt(double now_s) const { return open_s >= 0.0 && now_s >= open_s && joined_s < 0.0; }
};

/// A station's carried position offsets (network.station_position_prior): east, north and up
/// about its roster coordinate, one carry entry per axis.  An axis without an entry is not carried
/// yet (no harvest) or not estimated (up held when its sigma is 0).  The value of an entry is the
/// offset itself (m): the block's position columns are linearized at the roster coordinate, so
/// their linearization point is 0.
///
/// The re-birth (the station verdict's return, network.station_verdict_return): at the cold entry
/// of a station the verdict returned, adopted or at its held coordinate, the three entries are
/// dropped and the station's birth sigma becomes the station-user's stated sigma at its settle
/// (@c reborn_sigma), so the offset is born again at 0 about the coordinate the station comes back
/// at.  A re-born station is out of the frame set from then to the end of the run.
struct StationPositionCarry {
    std::array<std::optional<LocalCarry>, 3> enu{};  ///< East, north, up.
    /// The birth sigma from the last re-birth (east, north, up; m); 0 on an axis: the network's (or
    /// the station's own) birth sigma.
    std::array<double, 3> reborn_sigma{0.0, 0.0, 0.0};
    double reborn_s{-1.0};   ///< The last re-birth (continuous GPS seconds); -1: never re-born.
    int    reborns{0};       ///< Re-births in the run.
    /// The first harvest of the station's position (continuous GPS seconds): the earthquake response's guard counts
    /// from it (and from the last re-birth).  -1 until then, and always with network.station_open_response off.
    double first_s{-1.0};
    /// The station's last opening by the earthquake response (the struct documents it); absent: never opened.
    std::optional<StationPositionOpening> opening{};
    /// The last sweep of the congruence screen the earthquake response read that had the station under its bar
    /// (continuous GPS seconds; -1: none): route C dates an event from just after it.
    double screen_under_s{-1.0};
};

/// A station's current absence from the solve, as the absent update of its carried rows sees it
/// (network.coupling_absent_update; network/carry/CouplingAbsent.hpp).  Opened at the first epoch
/// the station is out of the solve with carried rows, written at each absent epoch, read by the
/// return's event (network.trace_station_return) and by the wet delay's re-coupling edge, and
/// closed (reset) at the first harvest after the return.
struct StationAbsentCarry {
    int       epochs{0};          ///< Consecutive absent epochs with the update run.
    double    present_s{0.0};     ///< The last epoch the station was harvested (continuous GPS s): the horizon's origin.
    long long updates{0};         ///< Rows written by the update over the absence (exact and fallback).
    int       fallback_rows{0};   ///< Fallback writes over the absence, one per row and epoch (the coupling cleared).
};

/// One station's carried state (step N4a).
///
/// The station's own fields are keyed by roster index (StationId); a member keyed below
/// the station keeps the string its old key carried after the station index (O4), in
/// @ref StationState::signals.  The receiver-side eq34 parent edges, keyed by station
/// NAME before N4a, are walked through @ref byStationName (O3).
struct StationState {
    Lifecycle seen;  ///< Decision D4; Absent: no owner computes a station presence edge on every run yet.
    /// The station's carried position offsets (network.station_position_prior; the struct documents it).  Written by
    /// networkHarvestRxPosition, networkStationPositionRebirth (a verdict's return) and the earthquake response, its
    /// coupling terms also by the walks that move a carried reference (network/state/CarrySites.hpp);
    /// read by it, by the next block (networkStationPositionBlockCols), its birth step, the verdict and the trace.
    /// ColdStart as a record; the saved state holds it in a section of its own (network/state/StationPositionMemory.hpp).
    /// The snapshot fingerprint refuses a snapshot written without the prior.
    std::optional<StationPositionCarry> pos;
    /// Per-station ZWD carry (B9): persistent across epochs, keyed by station index (one
    /// ZWD per station).  Solve-inert unless network.carry_zwd (every-epoch inject) or a
    /// live zwd_seam_ep_left window (post-resume inject).  Also kept fresh (capture
    /// only, no inject) on any snapshot-armed run (knobs.zwd_capture), so every RTB-7
    /// snapshot serializes Z rows regardless of carry_zwd.
    /// Was @c NetworkCarryState::zwd_carry.  Record Z.
    std::optional<LocalCarry> zwd;
    /// The open edge of the station's carried wet delay under the float vehicle's event
    /// response (network/carry/ZwdEdge.hpp): why the entry last stopped folding (a slip-latch, RAIM per-arc or
    /// prior-channel response, which with network.zwd_event_inflate_m keeps the entry and widens it, a gap prune, or
    /// the first sighting) and when, until the first fold of the entry the harvest re-creates.  Measure-only: written
    /// while NetworkKnobs::zwd_event_on is armed, read by the harvest's re-coupling count and its
    /// identity rows and by the run-end report; nothing on the solve path reads it.  Not
    /// serialized: a warm resume restores the entries without their records, so a restored
    /// entry's first fold after the seam is a re-coupling of cause return_in_horizon.  New with
    /// the re-coupling identity rows.  ColdStart.
    std::optional<ZwdCoupleEdge> zwd_edge;
    /// The station-level gross line-of-sight disposition (the struct documents it).  Was
    /// @c NetworkCarryState::gl_sta_state.  ColdStart.
    std::optional<GrossLosStationState> gross_los;
    /// The station's entry bookkeeping (the struct documents it).  Present only when
    /// network.station_single_band_park or network.station_entry_cold is armed.  ColdStart.
    std::optional<StationEntryRecord> entry;
    /// The station verdict (network.station_verdict): in, suspect or out, and the evidence of its last edge.
    /// ColdStart in the generic snapshot; carried in the station memory section (SV lines).
    std::optional<StationVerdictRecord> verdict;
    /// The station's current absence as the absent update of its carried rows sees it (the struct
    /// documents it).  Present only with network.coupling_absent_update, while the station is out of
    /// the solve with carried rows, and at its return epoch.  ColdStart in the generic snapshot; its origin and
    /// length are carried in the station memory section (lines OA), its counts of rows begin anew.
    std::optional<StationAbsentCarry> coupling_absent;
    /// --- Slow channel of the declared per-station variance factor (QUEUE item 4 R2):
    /// an EWMA over emitted epochs.  The seam runs only after acceptance, so the factor
    /// freezes across withholds by construction.  Keyed by station index (the roster is
    /// stable).  Not snapshotted: a warm resume re-converges the EWMA over about τ, the
    /// conservative direction.
    /// EWMA of the per-epoch factor
    /// Was @c NetworkCarryState::staf_ewma.  ColdStart.
    std::optional<double> staf_ewma;
    /// EWMA update count (declaration warm-up).  Was @c NetworkCarryState::staf_updates.
    /// ColdStart.
    std::optional<long long> staf_updates;
    /// The station is past the depart edge.  Was @c NetworkCarryState::staf_departed.
    /// ColdStart.
    bool staf_departed{false};
    /// The last walked epoch's iono_sh_row count (INC-4), rebuilt at each: absent for a station outside that walk.
    /// Was @c NetworkCarryState::topo_prev_tie.  ColdStart; the chain memory section carries it.
    std::optional<int> topo_prev_tie;
    /// The local-column keys currently flagged unobservable (the decoupling-edge set; an
    /// entry appearing is an event, an entry disappearing is a counted re-couple).  Was
    /// @c NetworkCarryState::redun_unobs_active.  ColdStart.
    std::optional<std::set<std::string>> redun_unobs_active;
    /// Station indices whose first post-resume screened epoch has already happened:
    /// the per-station half of @c NetworkCarryState::resume.adm.  Bounded by the station roster;
    /// empty and unread on a cold start.
    /// Was @c NetworkCarryState::adm_resume_seen.  ColdStart.
    bool adm_resume_seen{false};
    /// The snapshot's RL rows for network.resume_rxcb_lin_restore: station roster index ->
    /// (CB state key -> the writer's @c x_lin, metres).  Stashed by
    /// @c networkTryWarmResume beside the restore of the RC rows and consumed once, by
    /// @c networkApplyRxCbLinRestore, which installs each station's map on its own
    /// parameter set before the first epoch.  Empty on every other run.
    /// CB state key -> the writer's @c x_lin (m).  Was
    /// @c NetworkCarryState::rxcb_lin_restore.  ResumeSeeded.
    std::optional<std::map<std::string, double>> rxcb_lin_restore;
    /// Snapshot: exempt (SPEC_event_harness §21.16); a resume-response staging buffer, filled by
    /// networkTryWarmResume and drained by networkRestoreCanonicalSignals in the same
    /// process.  The parsed CN rows, keyed by station roster index, wait here for the
    /// driver to hand them to the station models (networkTryWarmResume has no
    /// `stations` and must not grow one; the restore is the seam right after it).  Empty
    /// on every run that does not resume with network.resume_signal_canon_restore armed.
    /// Was @c NetworkCarryState::resume_canon_rows.  ResumeSeeded.
    std::optional<std::vector<PppModel::CanonicalSignal>> resume_canon_rows;
    /// The SD EWL integer fixes published for PASS B (increment 2a), constellation letter ->
    /// satellite -> fix; cleared every epoch before the decision (O4: the old key was
    /// (station index, constellation)).  Not snapshotted (the SD EWL block of
    /// NetworkCarryState states why).  Was @c NetworkCarryState::sd_ewl_fix.  ColdStart.
    std::optional<SdEwlFixes> sd_ewl_fix;
    /// Census-epoch index of the station's last emitted CONGRUENCE event (the rate limit).
    /// Was @c NetworkCarryState::cg_event_last (keyed by station NAME, O3; step N4e2,
    /// re-placed from the satellite rows).  ColdStart.
    std::optional<long long> cg_event_last;
    /// Ambiguity key ("sat_signal") -> the loop epoch of that arc's last screen flag: a slip response, or RAIM's T4 /
    /// T3 refloat (a gross-LOS declaration does not write it).  Read by the held basis's election and by the arc's
    /// life stamp (@c arcLifeStamp).  Written only when the held basis is armed.  The
    /// old key (station index, ambiguity key) keeps its string below the station (O4).  Was
    /// @c NetworkCarryState::amb_flag_ep (step N4f1, re-placed from the arc rows).  ColdStart.
    std::map<std::string, long long> amb_flag_ep;
    /// Channel key ("<sat>|<band>") -> the measurement admission record of the channel
    /// (product-referenced admission), aged out after kAdmArcForgetEp unseen epochs.  Not
    /// serialized (the mechanism is not fingerprinted).  Was @c NetworkCarryState::adm_arc
    /// (step N4f1, re-placed from the arc rows; O4).  ColdStart.
    std::map<std::string, MeasurementAdmissionArc> adm_arc;
    /// "event|sat|band" -> the processed-epoch index of its last emitted ADMISSION event
    /// (the rate limit of the INC-3 census and the guard event).  Was
    /// @c NetworkCarryState::adm_event_last ("event|station|sat|band", the station by NAME,
    /// O3; step N4f1, re-placed from the arc rows; O4).  ColdStart.
    std::map<std::string, long long> adm_event_last;
    /// Unit -> the processed-epoch index at which its current second-band withhold began
    /// (network.second_band_admission).  A unit is present exactly while it is withheld: the
    /// constellation name under station scope ("BeiDou"), the satellite under satellite scope
    /// ("C06"); the two key spaces cannot meet because one scope runs at a time.  A return is
    /// the re-coupling edge, so the entry is erased at it.  Not serialized (the mechanism is not
    /// fingerprinted); a warm resume starts every unit admitted and the first withheld epoch
    /// raises its decoupling edge again.  New in the second-band admission.  ColdStart.
    std::map<std::string, long long> sba_since;
    /// Constellation -> the memo of the station's anchor-level hold of that constellation
    /// (network/solve/AnchorLevelHold.hpp): what the hold did last epoch, read by the
    /// serial tally to raise the hold's start, end and handover as events.  A cell exists once
    /// the step considered the (station, constellation); empty on every unarmed run.  Not
    /// serialized: a warm resume raises the hold's start again at its first epoch.  New with
    /// the hold.  ColdStart.
    std::map<System, LevelHoldMemo, ByLetter> level_hold;
    /// Constellation -> the memo of the station's receiver geometry-free datum
    /// (@c network.rx_gf_datum birth_prior or hard): what the
    /// datum did on the receiver DCB last epoch, read by the serial tally to classify a placement
    /// (birth, return, uncarried) and raise its edges as events.  Empty on every unarmed run.  Not
    /// serialized: a warm resume raises a placement again at its first epoch.  New with the key.
    /// ColdStart.
    std::map<System, RxGfDatumMemo, ByLetter> rx_gf;
    /// Per constellation, the band identity check's memory (network.band_identity.*): its runs of failing and clean
    /// epochs, and whether the constellation is parked.  Read by networkBandIdentity only.  Carried in the station
    /// memory section (BI) but for the third-band trigger's stretches; without that section no constellation is parked
    /// after a warm resume, and one that still fails is parked again after the span.  New with the keys.  ColdStart.
    std::map<System, BandIdentityMemo, ByLetter> band_identity;
    /// The members keyed below the station.
    std::map<std::string, StationSignalState> signals;
};

/// The event holdoff clocks of one line of sight, in @ref GnssProcessor::net::LosState::events "LosState::events": each member has
/// its own key space (the part of its old key besides the station and the satellite), and a
/// cell is present in a member exactly when the old map held the key.  They thin the event
/// streams, never the counts.
struct LosEventState {
    /// Census pass of the last emitted uncheckable-hot-cell event (holdoff
    /// network.redundancy_event_holdoff_ep).  Key: the row class.  Was
    /// @c NetworkCarryState::redun_event_last ("station\x1fsat\x1fclass").  ColdStart.
    std::optional<long long> redun_event_last;
    /// MDB sequence of the last emitted MDB event.  Key: the row class.  Was
    /// @c NetworkCarryState::mdb_event_last ("station\x1fsat\x1fclass").  ColdStart.
    std::optional<long long> mdb_event_last;
    /// Census-epoch index of the last emitted PRIORRES event.  Key: "family\x1fsignal".
    /// Was @c NetworkCarryState::prires_event_last ("family\x1fstation\x1fsat\x1fsignal").
    /// ColdStart.
    std::optional<long long> prires_event_last;
    /// Processed-epoch index of the last emitted PREFIT event (INC-1 and INC-2 rate limit).
    /// Key: "<event>|<class>".  Was @c NetworkCarryState::prefit_event_last
    /// ("<event>|<station>|<sat>|<class>", "?" for no satellite).  ColdStart.
    std::optional<long long> prefit_event_last;
};

/// One line of sight's carried state (step N4c), keyed (station, satellite) in that order
/// (the order of the old (station index, satellite) keys, O1).  The satellite of a station's
/// own rows (a receiver row of a census, whose old key carried an empty satellite) is the
/// no-satellite identity @c SatId{}.  Members keyed by station NAME before N4c (@ref sh_dev
/// and the event clocks) convert the name to its StationId (O3).
struct LosState {
    /// Last epoch's arc elevation (deg), for the rising-vs-setting test that ranks new
    /// spanning-tree edges by how long they will survive.  Rebuilt each epoch from sat_el; empty and unread unless
    /// network.phase_datum_eq34_longevity_election or network.ring_fix.held_first_by_life is on.  Was
    /// @c NetworkCarryState::eq34_prev_el.  Record EQE.
    std::optional<double> eq34_prev_el;
    /// The signal-integrity arc record (flicker/gap signal integrity).  Empty unless
    /// ctx.knobs.sig_integrity_on.  ColdStart in the generic snapshot; carried in the station
    /// memory section (lines OB).  From a state without them a resumed leg's first epoch sees
    /// every LOS as a first sighting and re-vets it.  Was @c NetworkCarryState::si_arc.
    std::optional<SignalIntegrityArc> si_arc;
    /// The line of sight's arc of the three-carrier combination for the band-5 drift estimate
    /// (network.sat_phase_bias_drift; network/carry/PhaseBiasDrift.hpp).  Written and read only by
    /// networkPhaseBiasDriftEpoch.  Absent unless armed.  ColdStart: a resumed run starts every arc cold.
    std::optional<PbDriftArc> pb_drift_arc;
    /// I-in-block per-LOS slant-iono carry (network.carry_iono_in_block): the absolute slant
    /// delay in metres at L1 (x_lin + x_r), with the F3 bookkeeping (blk / blk_idx /
    /// coupling / birth_s), folded as a column of the station's whitened block like a carried
    /// ambiguity.  Not snapshotted: a warm resume cold-starts it.  Was
    /// @c NetworkCarryState::iono_blk_carry.  ColdStart.
    std::optional<LocalCarry> iono_blk;
    /// The gross line-of-sight disposition (docs/record/SPEC_event_harness.md section
    /// 24.18): the streaks of every screened line of sight and the declared subset, pruned on
    /// the absent-satellite edge (network.gross_los_max_gap_s).  Empty unless knobs.gl_on.
    /// No snapshot record of its own; the station memory section carries it (GL lines), and without the section two
    /// epochs of evidence earn it again.  Was @c NetworkCarryState::gl_state.  ColdStart.
    std::optional<GrossLosState> gross_los;
    /// Last gross-LOS event sequence, for network.gross_los_event_holdoff_ep.
    /// Empty at the default holdoff 0.  Was @c NetworkCarryState::gl_event_last
    /// ("station\x1fsat").  ColdStart.
    std::optional<long long> gl_event_last;
    /// Census-epoch index of the last emitted BLOCKBAARDA event of the line of sight (the
    /// rate limit).  Was @c NetworkCarryState::bb_event_last ("station\x1fsat", the station
    /// by NAME, O3; step N4e2, re-placed from the satellite rows).  ColdStart.
    std::optional<long long> bb_event_last;
    /// The gross screen's held slant ionosphere (network.gross_los_bound), the frozen twin of @ref iono_blk while the
    /// declaration stands (as @ref ArcState::gl_hold_amb).  Was @c NetworkCarryState::gl_hold_iono_blk.  ColdStart.
    std::optional<LocalCarry> gl_hold_iono_blk;
    /// The CS-GF level-authority recursion of the line of sight
    /// (network.level_authority_csgf, the level census).  Was @c NetworkCarryState::iono_cs.
    /// ColdStart.
    std::optional<IonoCsState> iono_cs;
    /// The phase-colour carry.  Was @c NetworkCarryState::pc_carry.  ColdStart as a record; the saved state holds it with the stations' joint
    /// covariances (network/state/StationJointMemory.hpp).
    std::optional<LocalCarry> pc;
    /// Consecutive post-fit RAIM spikes of the arc (network.raim_arc_persist_epochs > 1).
    /// Was @c NetworkCarryState::arc_spike_streak.  ColdStart.
    std::optional<int> arc_spike_streak;
    /// The Iono-2 per-LOS SH deviation carry (T5v2).  Was @c NetworkCarryState::sh_dev_carry
    /// (keyed "<station name>|<sat>", O3).  Record SD.
    std::optional<ShDevCarry> sh_dev;
    /// The SD EWL flip memory: (integer, the detector's lagged count).  Was
    /// @c NetworkCarryState::sd_ewl_prev (keyed (station, constellation, satellite); the
    /// constellation is the satellite's).  ColdStart.
    std::optional<std::pair<long long, std::size_t>> sd_ewl_prev;
    /// The last walked epoch's data-class bitmask (INC-4), a bit each for code, phase, other and tie rows; no band.
    /// Was @c NetworkCarryState::topo_prev_kind.  ColdStart; the chain memory section carries it.
    std::optional<unsigned> topo_prev_kind;
    /// Seen in the last epoch's prefit walk; absence on a present LOS is the birth (INC-3).
    /// Was @c NetworkCarryState::prefit_present_prev.  ColdStart.
    bool prefit_present_prev{false};
    /// Flagged by the last prefit walk's code census (the admission re-vet trigger).  Was
    /// @c NetworkCarryState::prefit_code_flag.  ColdStart.
    bool prefit_code_flag{false};
    /// The event holdoff clocks keyed below the line of sight.
    std::map<std::string, LosEventState> events;
    /// The bridge v2 pend store, keyed by the signal pair "sig1_sig2" (O4): persistent
    /// across epochs (the MW integer arrives one or two epochs after the T1 flag), swept for
    /// expiry and replacement at the top of the MW drain.  Not snapshotted.  Was
    /// @c NetworkCarryState::relevel_pend ((station index, sat, "sig1_sig2"); step N4f1,
    /// re-placed from the arc rows).  ColdStart.
    std::map<std::string, RelevelPend> relevel_pend;
};

/// One arc's carried state (step N4f1: the carries; N4f2 adds the ledger's record), keyed by
/// @c ArcId in (station, satellite, signal) order: the order of the (station index,
/// satellite, signal) and (station index, "sat_signal") keys it replaces, whose signal is a
/// phase code (O1, O2).  A field is present exactly when the old map held the key; a set
/// membership is a flag.  The members keyed below the arc by a string no typed key
/// reproduces keep that key on the owner of their typed prefix (O4):
/// @ref StationState::amb_flag_ep, @ref StationState::adm_arc,
/// @ref StationState::adm_event_last and @ref LosState::relevel_pend.
struct ArcState {
    /// Decision D4, filled by the arc ledger's machine (step N4f2): Present at the first
    /// sighting, Departed when a gap opens, Returned at the next sighting.  The row is never
    /// erased (D8), so the lifecycle outlives the ledger's forget window: a return after it
    /// is Returned here while the ledger reports a first sighting.  Read by no output.
    Lifecycle seen;
    /// The arc's lifecycle record: its raw and admitted states, gap
    /// lengths, generations and reason masks, advanced once per epoch by the ledger's
    /// machine (@c ctx.arc_ledger, network/state/ArcLedger.hpp) and read, among others, by the roster's audit, the
    /// re-entry response, the anchor hygiene, the coverage gate, the ledger emit and @c arcLifeStamp.  Present from the
    /// first sighting until the forget window resets it.  Was the record map of
    /// @c ArcLedger (not a @c NetworkCarryState member).  ColdStart: not snapshotted.
    std::optional<ArcRecord> ledger;
    /// The phase-leveling ambiguity carry (increment 1): persistent across epochs.  The
    /// table is ordered, so the inject order (which feeds rank-1 LDLT updates) is
    /// byte-identical serial and parallel.  Inert unless network.phase_leveling.  Was
    /// @c NetworkCarryState::local_carry.  Record L.
    std::optional<LocalCarry> amb;
    /// The gross screen's held ambiguity (network.gross_los_bound): written once at the
    /// declaration from the pre-declaration entry with its border coupling and joint block
    /// cleared, re-applied over @ref amb after every harvest while the declaration stands,
    /// reset at the release or the expiry.  Empty unless knobs.gl_bound.  Was
    /// @c NetworkCarryState::gl_hold_amb.  ColdStart.
    std::optional<LocalCarry> gl_hold_amb;
    /// Last epoch's eq34 pin target: the same-station pinmove baseline of the
    /// shift walk, keyed per station because an interior satellite carries several pins.
    /// Replaced wholesale each election.  Was @c NetworkCarryState::eq34_prev_target.
    /// Record EQT.
    std::optional<double> eq34_prev_target;
    /// The fold-realized target of a seed-round pin (network.phase_datum_eq34_seed_round): the
    /// election declared the pin with its target deferred, the fold rounded the value the
    /// pre-pass had just seeded, and the pin audit records it here for an accepted station.
    /// The next election reads it in place of @ref eq34_prev_target (the pin's previous target
    /// is the realized one) and drains it when it replaces the targets, so the pin audit never
    /// writes the election's memory.  Its values reach the snapshot inside record EQT, over
    /// @ref eq34_prev_target.  Latch: set after one epoch's consume, consumed by the next
    /// election; empty unless the seed round is armed.
    std::optional<double> eq34_seed_realized;
    /// The arc's life stamp at the election that last pinned it as a tree edge, one entry per
    /// pinned edge of every band (the band extension's included).  The kept row of the chain's
    /// event table reads it to tell an arc whose pinned life continues from one that was
    /// reborn, re-entered after a gap or flagged since (@c arcPinnedLifeContinues).  Replaced
    /// wholesale each election, and written only with
    /// @c network.phase_datum_eq34_event_rows holding @c kept, so it is empty on every other
    /// run.  ColdStart: after a warm resume the row holds its first edges one election late,
    /// unless the chain memory section restores the lives (network.resume_chain_restore); the
    /// first election then judges each restored life on the run's own ledger and flags
    /// (@c arcRestoredLifeContinues).
    std::optional<ArcLifeStamp> eq34_pin_life;
    /// A tree edge retained across the current gap because its leveling carry is still
    /// alive (network.phase_datum_eq34_extend_only); rebuilt at each election.  Was
    /// @c NetworkCarryState::eq34_retained_edges.  Record EQR.
    bool eq34_retained_edge{false};
    /// Consecutive epochs the arc has been present with an anchorable phase-bias state
    /// (the eq34 reattach hygiene): rebuilt wholesale each election, so an absent arc drops
    /// out; zero on a slip-funnel hit or a pending reseed (standing invariant #1).  Was
    /// @c NetworkCarryState::anchor_arc_age.  ColdStart.
    std::optional<int> anchor_arc_age;
};

/// An entity table: an ordered map from the identity to the row.
template <class Id, class Row, class Cmp = std::less<Id>>
using Table = std::map<Id, Row, Cmp>;

/// The constellation table, in letter order (O5).
using ConstellationTable = Table<System, ConstellationState, ByLetter>;

/// The station table.
using StationTable = Table<StationId, StationState>;

/// The line-of-sight table, in (station, satellite) order.
using LosTable = Table<LosId, LosState>;

/// The satellite table, in satellite order.
using SatTable = Table<SatId, SatelliteState>;

/// The satellite-signal table, in (satellite, signal) order.
using SatSignalTable = Table<SatSignalId, SatSignalState>;

/// The arc table, in (station, satellite, signal) order.
using ArcTable = Table<ArcId, ArcState>;

/// The old key of an arc's leveling carry: (station index, satellite, phase signal).
using ArcTuple = std::tuple<int, std::string, std::string>;

// ===========================================================================
// Station names and the identity converters
// ===========================================================================

/**
 * @brief The run's station names in roster order, for the members keyed by station NAME
 *        (design O3).  Filled once at setup and constant for the run.
 */
struct StationNames {
    std::vector<std::string>   names;    ///< Roster order: names[i] is StationId{i}.
    std::vector<int>           by_name;  ///< Roster indices in name order.
    std::map<std::string, int> index;    ///< Name to roster index.
    /// @brief Replaces the roster with @p roster_names (roster order).
    /// @param roster_names Station names in roster order; rebuilds @c names, @c index and
    ///                     @c by_name from it.
    void assign(std::vector<std::string> roster_names);
};

/// The identity converters the reach table counts round-trip failures for (O2).
enum class Converter : std::uint8_t {
    StationName,  ///< A station name to its StationId (name keys, O3).
    ConstellationLetter,  ///< A constellation letter (char or one-letter string) to its System (O5).
    Satellite,    ///< A satellite string to its SatId ("" is the no-satellite SatId{}, O2).
    SatSignal,    ///< A "<sat>_<signal>" / "<sat>|<signal>" key to its SatSignalId (O2).
    Arc,          ///< A (station index, satellite, signal) key to its ArcId (O2).
    Count
};

/// @brief The name of a converter, as the reach table prints it.
/// @param c The converter.
/// @return Static, null-terminated name of @p c; the pointer stays valid for the whole run.
const char* converterName(Converter c);

/**
 * @brief The reach table's own instrument state: the maximum present rows of every declared
 *        field over the sampled epochs, and the round-trip failures per converter.  Trace
 *        class: written by the sampler and the converters, read only by the run-end report.
 */
struct EntityReach {
    std::vector<std::size_t> max_rows;  ///< Per declared field, in the order of @ref kEntityFieldTables.
    long long                sampled{0};   ///< Epochs on which the entity tables were sampled for @c max_rows.
    std::array<long long, static_cast<std::size_t>(Converter::Count)> failures{};   ///< Round-trip failures counted per @ref Converter.
};

/**
 * @brief Every entity table of the run, the station names they convert through, and the
 *        reach table's state.
 */
struct NetworkEntities {
    ConstellationTable                          constellations;   ///< One row per constellation, in RINEX-letter order.
    SatTable                                    sats;             ///< One row per satellite, in satellite order.
    SatSignalTable                              sat_signals;      ///< One row per (satellite, signal), in that order.
    StationTable                                stations;         ///< One row per station, in roster order.
    LosTable                                    los;              ///< One row per (station, satellite) line of sight.
    ArcTable                                    arcs;             ///< One row per (station, satellite, signal) arc.
    StationNames                                names;   ///< Run constant (setup).
    mutable EntityReach                         reach;   ///< Trace class.
};

/**
 * @brief The station of a name, counting a failure when the roster has no such name.
 * @param e    The entities (their names, and the converter tally).
 * @param name A station name.
 * @return The station, or @c std::nullopt (counted under Converter::StationName).
 */
std::optional<StationId> stationOfName(const NetworkEntities& e, const std::string& name);

/**
 * @brief The constellation of a RINEX letter, counting a failure when the letter does not
 *        round-trip (O2: @c rinexLetter(systemFromLetter(c)) == c).
 * @param e      The entities (the converter tally).
 * @param letter A constellation letter ('G', 'E', ...).
 * @return The constellation, or @c std::nullopt (counted under Converter::ConstellationLetter).
 */
std::optional<System> constellationOfLetter(const NetworkEntities& e, char letter);

/**
 * @brief The constellation of a one-letter key ("G"), counting a failure when the key is not
 *        one round-tripping letter.
 * @param e   The entities (the converter tally).
 * @param key A one-letter constellation key, as @c constellationKey writes it.
 * @return The constellation, or @c std::nullopt (counted under Converter::ConstellationLetter).
 */
std::optional<System> constellationOfKey(const NetworkEntities& e, const std::string& key);

/**
 * @brief Splits a "<constellation>|<signal>" key into its constellation and signal,
 *        counting a failure when the key has no one-letter constellation before a bar.
 * @param e   The entities (the converter tally).
 * @param key The channel key.
 * @return (constellation, signal), or @c std::nullopt (counted).
 */
std::optional<std::pair<System, std::string>> channelOfKey(const NetworkEntities& e,
                                                           const std::string& key);

/**
 * @brief A constellation-keyed string field as the one-letter-keyed map its readers take
 *        (the pivot maps: the clock datum's election, the handover test, the health row), in letter order.
 * @param t The constellation table.
 * @param f The field.
 * @return One-letter key -> value, for every row where the field is present.
 */
std::map<std::string, std::string> letterMap(const ConstellationTable& t,
                                             std::optional<std::string> ConstellationState::*f);

/**
 * @brief A channel field as the "<letter>|<signal>"-keyed map its readers take (the
 *        code-bias datum builder, @c NetworkSbasis), in (letter, signal) order.
 * @param t The constellation table.
 * @param f The channel field.
 * @tparam V Value type held by the channel field.
 * @return "<letter>|<signal>" -> value, for every cell where the field is present.
 */
template <class V>
std::map<std::string, V> channelMap(const ConstellationTable& t, std::optional<V> ChannelState::*f);

/**
 * @brief Replaces a constellation-keyed string field with a one-letter-keyed map: the old
 *        map's assignment (@c prev_pivot = plan.clock_pivot).  Serial code only.
 * @param e The entities (the table, and the converter tally for a key that is not a letter).
 * @param f The field.
 * @param m One-letter key -> value.
 */
void assignLetterMap(NetworkEntities& e, std::optional<std::string> ConstellationState::*f,
                     const std::map<std::string, std::string>& m);

/**
 * @brief Merges a one-letter-keyed map into a constellation-keyed string field without
 *        resetting the constellations it does not hold (the last-ever pivot, A1).  Serial
 *        code only.
 * @param e The entities.
 * @param f The field.
 * @param m One-letter key -> value.
 */
void mergeLetterMap(NetworkEntities& e, std::optional<std::string> ConstellationState::*f,
                    const std::map<std::string, std::string>& m);

/**
 * @brief The line of sight of (station index, satellite string), without counting: the
 *        reader's converter (safe in the parallel produce).  "" is the no-satellite
 *        @c SatId{}; any other string must round-trip through @c SatId (O2).
 * @param station The station's roster index.
 * @param sat     The satellite ("G05"), or "" for a station's own rows.
 * @return The line of sight, or @c std::nullopt when the satellite does not round-trip.
 */
std::optional<LosId> losKey(int station, const std::string& sat);

/**
 * @brief The line of sight of (station index, satellite string), counting a failure under
 *        Converter::Satellite (the writer's converter; serial code).
 * @param e       The entities (the converter tally).
 * @param station The station's roster index.
 * @param sat     The satellite, or "".
 * @return The line of sight, or @c std::nullopt (counted).
 */
std::optional<LosId> losOf(const NetworkEntities& e, int station, const std::string& sat);

/**
 * @brief The line of sight of (station NAME, satellite string) (O3), counting either
 *        converter's failure (serial code).
 * @param e       The entities (the names and the converter tallies).
 * @param station A station name.
 * @param sat     The satellite, or "".
 * @return The line of sight, or @c std::nullopt (counted).
 */
std::optional<LosId> losOfName(const NetworkEntities& e, const std::string& station,
                               const std::string& sat);

/**
 * @brief The satellite signal of (satellite, signal) strings, without counting: the
 *        reader's converter (safe in the parallel produce).  The signal is a phase code
 *        ("L1C") or "", the satellite-wide @c SignalId{} (the wildcard of
 *        @ref GnssProcessor::net::SatSignalState::tu_reinit "SatSignalState::tu_reinit"); a satellite "" is the no-satellite @c SatId{}.
 *        An empty component keeps its row; any other string must round-trip (O2).
 * @param sat    The satellite ("G05"), or "".
 * @param signal The phase code, or "".
 * @return The satellite signal, or @c std::nullopt when either string does not round-trip.
 */
std::optional<SatSignalId> satSignalKey(const std::string& sat, const std::string& signal);

/**
 * @brief The satellite signal of an old key, "<sat>_<signal>" (the ambiguity form) or
 *        "<sat>|<signal>" (the hold form), split at the first '_' or '|' (no satellite
 *        string holds either), without counting.
 * @param key The old key.
 * @return The satellite signal, or @c std::nullopt when the key does not round-trip.
 */
std::optional<SatSignalId> satSignalKey(const std::string& key);

/**
 * @brief The satellite and phase signal of a satellite phase-bias key, "<sat>|<signal>|PB"
 *        ("G05|L1C|PB"), without counting: the text a border column's key and the
 *        second-phase scope's cells carry.
 *
 * The satellite part reads as a satellite id (@c SatId::parse), the signal part as a signal of the satellite's
 * constellation (@c SignalId::fromObsCode), so the key of a phase bias the station parameter set holds converts to
 * the identity it is stored under.
 *
 * @param key The key.
 * @return The satellite signal, or @c std::nullopt when the key has no "|PB" suffix or
 *         either part does not read as an identity.
 */
std::optional<SatSignalId> satPhaseBiasKey(const std::string& key);

/**
 * @brief The satellite signal of an old key, counting a failure under
 *        Converter::SatSignal (the writer's converter; serial code).
 * @param e   The entities (the converter tally).
 * @param key The old key, in either form.
 * @return The satellite signal, or @c std::nullopt (counted).
 */
std::optional<SatSignalId> satSignalOf(const NetworkEntities& e, const std::string& key);

/// @brief The satellite string of a satellite: "" for the no-satellite @c SatId{}.
/// @param s The satellite.
/// @return The satellite string ("G05"), or the empty string for the no-satellite id.
std::string satKey(const SatId& s);

/// @brief The signal string of a satellite signal: its phase code, or "" for @c SignalId{}.
/// @param s The signal.
/// @return The phase code ("L1C"), or the empty string for the satellite-wide signal.
std::string signalKey(const SignalId& s);

/// @brief The ambiguity-form key "<sat>_<signal>" of a satellite signal.
/// @param id The satellite signal.
/// @return The key text ("G05_L1C"); the satellite part is empty for the no-satellite id and
///         the signal part is empty for the satellite-wide signal.
inline std::string ambKey(const SatSignalId& id) { return net::satKey(id.sat) + "_" + signalKey(id.signal); }

/// @brief The hold-form key "<sat>|<signal>" of a satellite signal.
/// @param id The satellite signal.
/// @return The key text ("G05|L1C"); the satellite part is empty for the no-satellite id and
///         the signal part is empty for the satellite-wide signal.
inline std::string holdKey(const SatSignalId& id) { return net::satKey(id.sat) + "|" + signalKey(id.signal); }

/// @brief The satellite string of a line of sight's satellite: "" for the no-satellite @c SatId{}.
/// @param s The line of sight's satellite.
/// @return The satellite string ("G05"), or the empty string for the no-satellite id.
std::string satKey(const SatId& s);

/// @brief The old (station index, satellite) key of a line of sight.
/// @param id The line of sight.
/// @return (station roster index, satellite string); the satellite string is empty for a
///         station's own rows (the no-satellite id).
inline std::pair<int, std::string> losPair(const LosId& id) {
    return {id.station.index, satKey(id.sat)};
}

// ===========================================================================
// Field access: free functions over a table
// ===========================================================================

/// A pointer to @p V, const when @p T is const.
template <class T, class V>
using FieldPtr = std::conditional_t<std::is_const_v<T>, const V*, V*>;

/**
 * @brief The value of field @p f of row @p id, or null when the row or the field is
 *        absent: the old map's @c find.
 *
 * @tparam T Table type (const-qualified for a read-only access).
 * @tparam R Row type of the table; declares field @p f.
 * @tparam V Value type held by the field.
 * @param t  The table.
 * @param id Identity of the row.
 * @param f  Pointer to the optional field of the row.
 * @return Pointer to the value (const when @p T is const), or null when the row or the field
 *         is absent.  Never inserts a row.
 */
template <class T, class R, class V>
FieldPtr<T, V> get(T& t, const typename std::remove_const_t<T>::key_type& id,
                   std::optional<V> R::*f) {
    const auto it = t.find(id);
    if (it == t.end() || !(it->second.*f)) return nullptr;
    return &*(it->second.*f);
}

/**
 * @brief The value of field @p f of row @p id, created with the row when absent: the old
 *        map's @c operator[].  Serial code only (it may insert a row).
 *
 * @tparam T Table type.
 * @tparam R Row type of the table; declares field @p f.
 * @tparam V Value type held by the field.
 * @param[in,out] t The table; gains the row when @p id is absent.
 * @param id Identity of the row.
 * @param f  Pointer to the optional field of the row.
 * @return Reference to the field's value, default-constructed when it was absent.
 */
template <class T, class R, class V>
V& put(T& t, const typename T::key_type& id, std::optional<V> R::*f) {
    std::optional<V>& o = t[id].*f;
    if (!o) o.emplace();
    return *o;
}

/// @brief Resets field @p f of row @p id; 1 when it was present: the old map's @c erase(key).
/// @tparam T Table type.
/// @tparam R Row type of the table; declares field @p f.
/// @tparam V Value type held by the field.
/// @param[in,out] t The table.
/// @param id Identity of the row.
/// @param f  Pointer to the optional field of the row.
/// @return 1 when the field was present and is now reset, 0 otherwise.  The row itself stays.
template <class T, class R, class V>
std::size_t drop(T& t, const typename T::key_type& id, std::optional<V> R::*f) {
    const auto it = t.find(id);
    if (it == t.end() || !(it->second.*f)) return 0;
    (it->second.*f).reset();
    return 1;
}

/// @brief Resets field @p f on every row: the old map's @c clear().
/// @tparam T Table type.
/// @tparam R Row type of the table; declares field @p f.
/// @tparam V Value type held by the field.
/// @param[in,out] t The table.
/// @param f Pointer to the optional field to reset.
template <class T, class R, class V>
void dropAll(T& t, std::optional<V> R::*f) {
    for (auto& kv : t) (kv.second.*f).reset();
}

/// @brief The number of rows where field @p f is present: the old map's @c size().
/// @tparam T Table type.
/// @tparam R Row type of the table; declares field @p f.
/// @tparam V Value type held by the field.
/// @param t The table.
/// @param f Pointer to the optional field to count.
/// @return Number of rows whose field is present.
template <class T, class R, class V>
std::size_t present(const T& t, std::optional<V> R::*f) {
    std::size_t n = 0;
    for (const auto& kv : t) n += (kv.second.*f) ? 1 : 0;
    return n;
}

/**
 * @brief Calls @p fn(id, value) for every row where field @p f is present, in identity
 *        order: the old map's range loop.  @p fn must not insert rows.
 *
 * @tparam T  Table type (const-qualified for a read-only walk).
 * @tparam R  Row type of the table; declares field @p f.
 * @tparam V  Value type held by the field.
 * @tparam Fn Callable type of @p fn.
 * @param t  The table.
 * @param f  Pointer to the optional field to visit.
 * @param fn Called as fn(id, value) with the row identity and a reference to the field's value
 *           (const when @p T is const).
 */
template <class T, class R, class V, class Fn>
void forEach(T& t, std::optional<V> R::*f, Fn fn) {
    for (auto& kv : t)
        if (kv.second.*f) fn(kv.first, *(kv.second.*f));
}

/**
 * @brief @ref GnssProcessor::net::forEach "forEach" for a reader that also reads the row's other fields: calls
 *        @p fn(id, value, row) for every row where field @p f is present, in identity order
 *        (one row holds an arc's ledger record and its carry, step N4f2).  @p fn must not
 *        insert rows; it may reset field @p f of the row it is given.
 *
 * @tparam T  Table type.
 * @tparam R  Row type of the table; declares field @p f.
 * @tparam V  Value type held by the field.
 * @tparam Fn Callable type of @p fn.
 * @param t  The table.
 * @param f  Pointer to the optional field to visit.
 * @param fn Called as fn(id, value, row) with the row identity, a reference to the field's
 *           value and the whole row.
 */
template <class T, class R, class V, class Fn>
void forEachRow(T& t, std::optional<V> R::*f, Fn fn) {
    for (auto& kv : t)
        if (kv.second.*f) fn(kv.first, *(kv.second.*f), kv.second);
}

/// @brief True when the set-membership field @p f of row @p id is set: the old set's @c count.
/// @tparam T Table type.
/// @tparam R Row type of the table; declares flag @p f.
/// @param t  The table.
/// @param id Identity of the row.
/// @param f  Pointer to the bool flag of the row.
/// @return True when the row exists and the flag is set; false when the row is absent or the
///         flag is clear.
template <class T, class R>
bool has(const T& t, const typename T::key_type& id, bool R::*f) {
    const auto it = t.find(id);
    return it != t.end() && it->second.*f;
}

/// @brief Sets field @p f of row @p id; true when it was not set: the old set's @c insert().second.
/// @tparam T Table type.
/// @tparam R Row type of the table; declares flag @p f.
/// @param[in,out] t The table; gains the row when @p id is absent.
/// @param id Identity of the row.
/// @param f  Pointer to the bool flag of the row.
/// @return True when the flag was clear (the call set it), false when it was already set.
template <class T, class R>
bool mark(T& t, const typename T::key_type& id, bool R::*f) {
    bool& b = t[id].*f;
    const bool inserted = !b;
    b = true;
    return inserted;
}

/// @brief Clears field @p f of row @p id; 1 when it was set: the old set's @c erase(key).
/// @tparam T Table type.
/// @tparam R Row type of the table; declares flag @p f.
/// @param[in,out] t The table.
/// @param id Identity of the row.
/// @param f  Pointer to the bool flag of the row.
/// @return 1 when the flag was set and is now clear, 0 otherwise.
template <class T, class R>
std::size_t unmark(T& t, const typename T::key_type& id, bool R::*f) {
    const auto it = t.find(id);
    if (it == t.end() || !(it->second.*f)) return 0;
    it->second.*f = false;
    return 1;
}

/// @brief The number of rows where field @p f is set: the old set's @c size().
/// @tparam T Table type.
/// @tparam R Row type of the table; declares flag @p f.
/// @param t The table.
/// @param f Pointer to the bool flag to count.
/// @return Number of rows whose flag is set.
template <class T, class R>
std::size_t present(const T& t, bool R::*f) {
    std::size_t n = 0;
    for (const auto& kv : t) n += (kv.second.*f) ? 1 : 0;
    return n;
}

// ---- Fields keyed below the entity: a nested map of the row (a station's signals) ----

/// @brief The value of nested field @p f at (@p id, @p k), or null: the old pair-keyed map's @c find.
/// @tparam T  Table type (const-qualified for a read-only access).
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares field @p f.
/// @tparam V  Value type held by the field.
/// @param t   The table.
/// @param id  Identity of the row.
/// @param sub Pointer to the row's nested map.
/// @param k   Key of the sub-row in the nested map.
/// @param f   Pointer to the optional field of the sub-row.
/// @return Pointer to the value (const when @p T is const), or null when the row, the sub-row
///         or the field is absent.  Never inserts.
template <class T, class R, class M, class SR, class V>
FieldPtr<T, V> get(T& t, const typename std::remove_const_t<T>::key_type& id, M R::*sub,
                   const typename M::key_type& k, std::optional<V> SR::*f) {
    const auto it = t.find(id);
    if (it == t.end()) return nullptr;
    const auto jt = (it->second.*sub).find(k);
    if (jt == (it->second.*sub).end() || !(jt->second.*f)) return nullptr;
    return &*(jt->second.*f);
}

/// @brief The value of nested field @p f at (@p id, @p k), created when absent: @c operator[].
/// @tparam T  Table type.
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares field @p f.
/// @tparam V  Value type held by the field.
/// @param[in,out] t The table; gains the row when @p id is absent.
/// @param id  Identity of the row.
/// @param sub Pointer to the row's nested map; gains the sub-row when @p k is absent.
/// @param k   Key of the sub-row in the nested map.
/// @param f   Pointer to the optional field of the sub-row.
/// @return Reference to the field's value, default-constructed when it was absent.
template <class T, class R, class M, class SR, class V>
V& put(T& t, const typename T::key_type& id, M R::*sub, const typename M::key_type& k,
       std::optional<V> SR::*f) {
    std::optional<V>& o = (t[id].*sub)[k].*f;
    if (!o) o.emplace();
    return *o;
}

/// @brief Resets nested field @p f at (@p id, @p k); 1 when it was present: @c erase(key).
/// @tparam T  Table type.
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares field @p f.
/// @tparam V  Value type held by the field.
/// @param[in,out] t The table.
/// @param id  Identity of the row.
/// @param sub Pointer to the row's nested map.
/// @param k   Key of the sub-row in the nested map.
/// @param f   Pointer to the optional field of the sub-row.
/// @return 1 when the field was present and is now reset, 0 otherwise.  The sub-row stays.
template <class T, class R, class M, class SR, class V>
std::size_t drop(T& t, const typename T::key_type& id, M R::*sub,
                 const typename M::key_type& k, std::optional<V> SR::*f) {
    const auto it = t.find(id);
    if (it == t.end()) return 0;
    const auto jt = (it->second.*sub).find(k);
    if (jt == (it->second.*sub).end() || !(jt->second.*f)) return 0;
    (jt->second.*f).reset();
    return 1;
}

/// @brief Resets nested field @p f everywhere: @c clear().
/// @tparam T  Table type.
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares field @p f.
/// @tparam V  Value type held by the field.
/// @param[in,out] t The table.
/// @param sub Pointer to the rows' nested map.
/// @param f   Pointer to the optional field of the sub-row to reset.
template <class T, class R, class M, class SR, class V>
void dropAll(T& t, M R::*sub, std::optional<V> SR::*f) {
    for (auto& kv : t)
        for (auto& sk : kv.second.*sub) (sk.second.*f).reset();
}

/// @brief The number of (row, sub-key) cells where nested field @p f is present: @c size().
/// @tparam T  Table type.
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares field @p f.
/// @tparam V  Value type held by the field.
/// @param t   The table.
/// @param sub Pointer to the rows' nested map.
/// @param f   Pointer to the optional field of the sub-row to count.
/// @return Number of cells whose field is present, summed over all rows.
template <class T, class R, class M, class SR, class V>
std::size_t present(const T& t, M R::*sub, std::optional<V> SR::*f) {
    std::size_t n = 0;
    for (const auto& kv : t)
        for (const auto& sk : kv.second.*sub) n += (sk.second.*f) ? 1 : 0;
    return n;
}

/// @brief True when the set-membership field @p f at (@p id, @p k) is set: the nested form of @c has.
/// @tparam T  Table type.
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares flag @p f.
/// @param t   The table.
/// @param id  Identity of the row.
/// @param sub Pointer to the row's nested map.
/// @param k   Key of the sub-row in the nested map.
/// @param f   Pointer to the bool flag of the sub-row.
/// @return True when the row and the sub-row exist and the flag is set; false otherwise.
template <class T, class R, class M, class SR>
bool has(const T& t, const typename T::key_type& id, M R::*sub, const typename M::key_type& k,
         bool SR::*f) {
    const auto it = t.find(id);
    if (it == t.end()) return false;
    const auto jt = (it->second.*sub).find(k);
    return jt != (it->second.*sub).end() && jt->second.*f;
}

/// @brief Sets the set-membership field @p f at (@p id, @p k), creating the row and the cell; true when
/// it was not set: the nested form of @ref GnssProcessor::net::mark "mark".  Serial code only.
/// @tparam T  Table type.
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares flag @p f.
/// @param[in,out] t The table; gains the row when @p id is absent.
/// @param id  Identity of the row.
/// @param sub Pointer to the row's nested map; gains the sub-row when @p k is absent.
/// @param k   Key of the sub-row in the nested map.
/// @param f   Pointer to the bool flag of the sub-row.
/// @return True when the flag was clear (the call set it), false when it was already set.
template <class T, class R, class M, class SR>
bool mark(T& t, const typename T::key_type& id, M R::*sub, const typename M::key_type& k,
          bool SR::*f) {
    bool& b = (t[id].*sub)[k].*f;
    const bool inserted = !b;
    b = true;
    return inserted;
}

/// @brief The number of (row, sub-key) cells where the set-membership field @p f is set: the nested
/// form of the bool @c present.
/// @tparam T  Table type.
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares flag @p f.
/// @param t   The table.
/// @param sub Pointer to the rows' nested map.
/// @param f   Pointer to the bool flag of the sub-row to count.
/// @return Number of cells whose flag is set, summed over all rows.
template <class T, class R, class M, class SR>
std::size_t present(const T& t, M R::*sub, bool SR::*f) {
    std::size_t n = 0;
    for (const auto& kv : t)
        for (const auto& sk : kv.second.*sub) n += (sk.second.*f) ? 1 : 0;
    return n;
}

/// @brief Resets field @p f on every row where @p fn(id, value) returns true, in identity order:
/// the old map's erase-while-iterating loop.  @p fn must not insert rows.
/// @tparam T  Table type.
/// @tparam R  Row type of the table; declares field @p f.
/// @tparam V  Value type held by the field.
/// @tparam Fn Callable type of @p fn.
/// @param[in,out] t The table.
/// @param f  Pointer to the optional field to test and reset.
/// @param fn Called as fn(id, value) with the row identity and a reference to the field's
///           value; returns true to reset the field.  The row itself stays.
template <class T, class R, class V, class Fn>
void eraseIf(T& t, std::optional<V> R::*f, Fn fn) {
    for (auto& kv : t)
        if ((kv.second.*f) && fn(kv.first, *(kv.second.*f))) (kv.second.*f).reset();
}

// ---- Lines of sight addressed by the old (station index, satellite) key ----

/// @brief The value of field @p f of the line of sight (@p station, @p sat), or null (no count).
/// @tparam T Table type (const-qualified for a read-only access).
/// @tparam V Value type held by the field.
/// @param t       The line-of-sight table.
/// @param station The station's roster index.
/// @param sat     The satellite ("G05"), or "" for a station's own rows.
/// @param f       Pointer to the optional field of the line-of-sight row.
/// @return Pointer to the value (const when @p T is const), or null when the satellite does not
///         round-trip, or the row or the field is absent.
template <class T, class V>
FieldPtr<T, V> getLos(T& t, int station, const std::string& sat, std::optional<V> LosState::*f) {
    const std::optional<LosId> id = losKey(station, sat);
    return id ? get(t, *id, f) : nullptr;
}

/// @brief True when set-membership field @p f of (@p station, @p sat) is set (no count).
/// @param t       The line-of-sight table.
/// @param station The station's roster index.
/// @param sat     The satellite ("G05"), or "" for a station's own rows.
/// @param f       Pointer to the bool flag of the line-of-sight row.
/// @return True when the satellite round-trips, the row exists and the flag is set; false otherwise.
inline bool hasLos(const LosTable& t, int station, const std::string& sat, bool LosState::*f) {
    const std::optional<LosId> id = losKey(station, sat);
    return id && has(t, *id, f);
}

/**
 * @brief The value of field @p f of (@p station, @p sat), created when absent: the old
 *        map's @c operator[].  Serial code only.  A satellite that does not round-trip is
 *        counted and gets a scratch value the table never holds.
 *
 * @tparam V Value type held by the field.
 * @param[in,out] e The entities (the line-of-sight table, the station and satellite converters and
 *                  their failure tally).
 * @param station The station's roster index.
 * @param sat     The satellite ("G05"), or "" for a station's own rows.
 * @param f       Pointer to the optional field of the line-of-sight row.
 * @return Reference to the field's value in the table (default-constructed when it was absent),
 *         or to a thread-local scratch value when the satellite does not round-trip.
 */
template <class V>
V& putLos(NetworkEntities& e, int station, const std::string& sat, std::optional<V> LosState::*f);

/// @brief Resets field @p f of (@p station, @p sat); 1 when it was present: the old map's erase.
/// @tparam V Value type held by the field.
/// @param[in,out] t The line-of-sight table.
/// @param station The station's roster index.
/// @param sat     The satellite ("G05"), or "" for a station's own rows.
/// @param f       Pointer to the optional field of the line-of-sight row.
/// @return 1 when the field was present and is now reset, 0 otherwise (also 0 when the satellite
///         does not round-trip).
template <class V>
std::size_t dropLos(LosTable& t, int station, const std::string& sat, std::optional<V> LosState::*f) {
    const std::optional<LosId> id = losKey(station, sat);
    return id ? drop(t, *id, f) : 0;
}

/// @brief Replaces set-membership field @p f with @p cells: the old set's assignment.  Serial code only.
/// @param[in,out] e The entities (the line-of-sight table and the converters).
/// @param f     Pointer to the bool flag of the line-of-sight row.
/// @param cells (station index, satellite) cells to set; every other row's flag is cleared.
void assignLosFlags(NetworkEntities& e, bool LosState::*f,
                    const std::set<std::pair<int, std::string>>& cells);

/// @brief Replaces field @p f with the cells of @p m: the old map's assignment.  Serial code only.
/// @tparam V Value type held by the field.
/// @param[in,out] e The entities (the line-of-sight table and the converters).
/// @param f Pointer to the optional field of the line-of-sight row.
/// @param m (station index, satellite) to value; the field is reset everywhere first, then set
///          at these cells.
template <class V>
void assignLos(NetworkEntities& e, std::optional<V> LosState::*f,
               const std::map<std::pair<int, std::string>, V>& m) {
    dropAll(e.los, f);
    for (const auto& [k, v] : m) putLos(e, k.first, k.second, f) = v;
}

/// @brief The first present cell of nested field @p f in (identity, sub-key) order, or null: the
/// old pair-keyed map's @c begin().
/// @tparam T  Table type (const-qualified for a read-only access).
/// @tparam R  Row type of the table; declares the nested map @p sub.
/// @tparam M  Nested map type of the row (sub-key to sub-row).
/// @tparam SR Sub-row type of the nested map; declares field @p f.
/// @tparam V  Value type held by the field.
/// @param t   The table.
/// @param sub Pointer to the rows' nested map.
/// @param f   Pointer to the optional field of the sub-row.
/// @return Pointer to the first present value (const when @p T is const), or null when the field
///         is present nowhere.
template <class T, class R, class M, class SR, class V>
FieldPtr<T, V> first(T& t, M R::*sub, std::optional<V> SR::*f) {
    for (auto& kv : t)
        for (auto& sk : kv.second.*sub)
            if (sk.second.*f) return &*(sk.second.*f);
    return nullptr;
}

/**
 * @brief Calls @p fn(id, k, value) for every cell where nested field @p f is present, in
 *        (identity, sub-key) order: the old pair-keyed map's range loop.
 *
 * @tparam T  Table type (const-qualified for a read-only walk).
 * @tparam R  Row type of the table; declares the nested map @p sub.
 * @tparam M  Nested map type of the row (sub-key to sub-row).
 * @tparam SR Sub-row type of the nested map; declares field @p f.
 * @tparam V  Value type held by the field.
 * @tparam Fn Callable type of @p fn.
 * @param t   The table.
 * @param sub Pointer to the rows' nested map.
 * @param f   Pointer to the optional field of the sub-row.
 * @param fn  Called as fn(id, k, value) with the row identity, the sub-key and a reference to the
 *            field's value (const when @p T is const).
 */
template <class T, class R, class M, class SR, class V, class Fn>
void forEach(T& t, M R::*sub, std::optional<V> SR::*f, Fn fn) {
    for (auto& kv : t)
        for (auto& sk : kv.second.*sub)
            if (sk.second.*f) fn(kv.first, sk.first, *(sk.second.*f));
}

// ---- Satellites addressed by the old satellite-string key (step N4e1) ----

/// @brief The satellite of a satellite string, without counting (the reader's converter, safe in
/// the parallel produce): "" is the no-satellite @c SatId{}; any other string must
/// round-trip (O2).
/// @param sat The satellite string ("G05"), or "".
/// @return The satellite, or @c std::nullopt when the string does not round-trip.
std::optional<SatId> satIdKey(const std::string& sat);

/// @brief The satellite of a satellite string, counting a failure under Converter::Satellite (the
/// writer's converter; serial code).
/// @param e   The entities (the converter tally).
/// @param sat The satellite string ("G05"), or "".
/// @return The satellite, or @c std::nullopt (counted).
std::optional<SatId> satIdOf(const NetworkEntities& e, const std::string& sat);

/// @brief The value of field @p f of satellite @p sat, or null (no count).
/// @tparam T Table type (const-qualified for a read-only access).
/// @tparam V Value type held by the field.
/// @param t   The satellite table.
/// @param sat The satellite ("G05").
/// @param f   Pointer to the optional field of the satellite row.
/// @return Pointer to the value (const when @p T is const), or null when the satellite does not
///         round-trip, or the row or the field is absent.
template <class T, class V>
FieldPtr<T, V> getSat(T& t, const std::string& sat, std::optional<V> SatelliteState::*f) {
    const std::optional<SatId> id = satIdKey(sat);
    return id ? get(t, *id, f) : nullptr;
}

/// @brief True when flag @p f of satellite @p sat is set (no count): the old set's @c count().
/// @param t   The satellite table.
/// @param sat The satellite ("G05").
/// @param f   Pointer to the bool flag of the satellite row.
/// @return True when the satellite round-trips, the row exists and the flag is set; false otherwise.
inline bool hasSat(const SatTable& t, const std::string& sat, bool SatelliteState::*f) {
    const std::optional<SatId> id = satIdKey(sat);
    return id && has(t, *id, f);
}

/**
 * @brief The value of field @p f of satellite @p sat, created when absent: the old map's
 *        @c operator[].  Serial code only.  A satellite that does not round-trip is counted
 *        and gets a scratch value the table never holds.
 *
 * @tparam V Value type held by the field.
 * @param[in,out] e The entities (the satellite table, the converter and its failure tally).
 * @param sat The satellite ("G05").
 * @param f   Pointer to the optional field of the satellite row.
 * @return Reference to the field's value in the table (default-constructed when it was absent),
 *         or to a thread-local scratch value when the satellite does not round-trip.
 */
template <class V>
V& putSat(NetworkEntities& e, const std::string& sat, std::optional<V> SatelliteState::*f);

/// @brief Resets field @p f of satellite @p sat; 1 when it was present: the old map's erase.
/// @tparam V Value type held by the field.
/// @param[in,out] t The satellite table.
/// @param sat The satellite ("G05").
/// @param f   Pointer to the optional field of the satellite row.
/// @return 1 when the field was present and is now reset, 0 otherwise (also 0 when the satellite
///         does not round-trip).
template <class V>
std::size_t dropSat(SatTable& t, const std::string& sat, std::optional<V> SatelliteState::*f) {
    const std::optional<SatId> id = satIdKey(sat);
    return id ? drop(t, *id, f) : 0;
}

/// @brief Sets flag @p f of satellite @p sat; true when it was not set: the old set's
/// @c insert().second.  Serial code only (counted on a failed conversion).
/// @param[in,out] e The entities (the satellite table, the converter and its failure tally).
/// @param sat The satellite ("G05").
/// @param f   Pointer to the bool flag of the satellite row.
/// @return True when the flag was clear (the call set it), false when it was already set; true
///         also when the satellite does not round-trip (counted, nothing set).
bool markSat(NetworkEntities& e, const std::string& sat, bool SatelliteState::*f);

/// @brief Clears flag @p f of satellite @p sat; 1 when it was set: the old set's @c erase(key).
/// @param[in,out] t The satellite table.
/// @param sat The satellite ("G05").
/// @param f   Pointer to the bool flag of the satellite row.
/// @return 1 when the flag was set and is now clear, 0 otherwise.
std::size_t unmarkSat(SatTable& t, const std::string& sat, bool SatelliteState::*f);

/// @brief Flag @p f as the satellite-string set its readers and the snapshot take, in id order.
/// @param t The satellite table.
/// @param f Pointer to the bool flag of the satellite row.
/// @return Satellite strings of the rows whose flag is set.
std::set<std::string> satSet(const SatTable& t, bool SatelliteState::*f);

/// @brief Replaces flag @p f with the satellites of @p s: the old set's assignment.  Serial code only.
/// @param[in,out] e The entities (the satellite table and the converter).
/// @param f Pointer to the bool flag of the satellite row.
/// @param s Satellites whose flag is set afterwards; every other row's flag is cleared.
void assignSatFlags(NetworkEntities& e, bool SatelliteState::*f, const std::set<std::string>& s);

// ---- The discontinuity bits (decision D7): the flag forms over one bit of disc_pending ----

/// @brief True when bit @p d of satellite @p sat is set (no count): the old set's @c count().
/// @param t   The satellite table.
/// @param sat The satellite ("G05").
/// @param d   The discontinuity cause (one bit of @c disc_pending).
/// @return True when the satellite round-trips, the row exists and the bit is set; false otherwise.
bool hasSat(const SatTable& t, const std::string& sat, Disc d);

/// @brief Sets bit @p d of satellite @p sat; true when it was not set: the old set's
/// @c insert().second.  Serial code only (counted on a failed conversion).
/// @param[in,out] e The entities (the satellite table, the converter and its failure tally).
/// @param sat The satellite ("G05").
/// @param d   The discontinuity cause (one bit of @c disc_pending).
/// @return True when the bit was clear (the call set it), false when it was already set; true
///         also when the satellite does not round-trip (counted, nothing set).
bool markSat(NetworkEntities& e, const std::string& sat, Disc d);

/// @brief Clears bit @p d of satellite @p sat; 1 when it was set: the old set's @c erase(key).
/// @param[in,out] t The satellite table.
/// @param sat The satellite ("G05").
/// @param d   The discontinuity cause (one bit of @c disc_pending).
/// @return 1 when the bit was set and is now clear, 0 otherwise.
std::size_t unmarkSat(SatTable& t, const std::string& sat, Disc d);

/// @brief The number of satellites with bit @p d set: the old set's @c size().
/// @param t The satellite table.
/// @param d The discontinuity cause (one bit of @c disc_pending).
/// @return Number of satellite rows with the bit set.
std::size_t present(const SatTable& t, Disc d);

/// @brief Bit @p d as the satellite-string set its drain and the snapshot take, in id order.
/// @param t The satellite table.
/// @param d The discontinuity cause (one bit of @c disc_pending).
/// @return Satellite strings of the rows with the bit set.
std::set<std::string> satSet(const SatTable& t, Disc d);

/// @brief Replaces bit @p d with the satellites of @p s: the old set's assignment (a drain writing
/// back its still-pending satellites).  Serial code only.
/// @param[in,out] e The entities (the satellite table and the converter).
/// @param d The discontinuity cause (one bit of @c disc_pending).
/// @param s Satellites with the bit set afterwards; the bit is cleared on every other row.
void assignSatFlags(NetworkEntities& e, Disc d, const std::set<std::string>& s);

/// @brief Field @p f as the satellite-string-keyed map its readers and the snapshot take, in id
/// order (the string order of the keys, O1).
/// @tparam V Value type held by the field.
/// @param t The satellite table.
/// @param f Pointer to the optional field of the satellite row.
/// @return Satellite string to value, for every row where the field is present; empty when none.
template <class V>
std::map<std::string, V> satMap(const SatTable& t, std::optional<V> SatelliteState::*f) {
    std::map<std::string, V> out;
    forEach(t, f, [&](const SatId& id, const V& v) { out.emplace(satKey(id), v); });
    return out;
}

/// @brief Replaces field @p f with the cells of the satellite-keyed map @p m: the old map's
/// assignment.  Serial code only.
/// @tparam V Value type held by the field.
/// @param[in,out] e The entities (the satellite table and the converter).
/// @param f Pointer to the optional field of the satellite row.
/// @param m Satellite string to value; the field is reset everywhere first, then set at these cells.
template <class V>
void assignSat(NetworkEntities& e, std::optional<V> SatelliteState::*f,
               const std::map<std::string, V>& m) {
    dropAll(e.sats, f);
    for (const auto& [k, v] : m) putSat(e, k, f) = v;
}

// ---- Satellite signals addressed by the old string keys (step N4d) ----

/// @brief The value of field @p f of the satellite signal of old key @p key, or null (no count).
/// @tparam T Table type (const-qualified for a read-only access).
/// @tparam V Value type held by the field.
/// @param t   The satellite-signal table.
/// @param key The old key, "sat_signal" (ambiguity form) or "sat|signal" (hold form).
/// @param f   Pointer to the optional field of the satellite-signal row.
/// @return Pointer to the value (const when @p T is const), or null when the key does not
///         round-trip, or the row or the field is absent.
template <class T, class V>
FieldPtr<T, V> getSig(T& t, const std::string& key, std::optional<V> SatSignalState::*f) {
    const std::optional<SatSignalId> id = satSignalKey(key);
    return id ? get(t, *id, f) : nullptr;
}

/**
 * @brief The value of field @p f of the satellite signal of old key @p key, created when
 *        absent: the old map's @c operator[].  Serial code only.  A key that does not
 *        round-trip is counted and gets a scratch value the table never holds.
 *
 * @tparam V Value type held by the field.
 * @param[in,out] e The entities (the satellite-signal table, the converter and its failure tally).
 * @param key The old key, "sat_signal" or "sat|signal".
 * @param f   Pointer to the optional field of the satellite-signal row.
 * @return Reference to the field's value in the table (default-constructed when it was absent),
 *         or to a thread-local scratch value when the key does not round-trip.
 */
template <class V>
V& putSig(NetworkEntities& e, const std::string& key, std::optional<V> SatSignalState::*f);

/// @brief Sets field @p f of old key @p key to @p v when absent; true when it was absent: the old
/// map's @c emplace.  Serial code only.
/// @tparam V Value type held by the field.
/// @param[in,out] e The entities (the satellite-signal table, the converter and its failure tally).
/// @param key The old key, "sat_signal" or "sat|signal".
/// @param f   Pointer to the optional field of the satellite-signal row.
/// @param v   Value to store when the field is absent.
/// @return True when the field was absent and now holds @p v (also when the key does not
///         round-trip: counted, and @p v goes to a scratch value the table never holds); false
///         when the field was already present (left unchanged).
template <class V>
bool emplaceSig(NetworkEntities& e, const std::string& key, std::optional<V> SatSignalState::*f,
                const V& v);

/// @brief The (satellite, signal) forms of @ref GnssProcessor::net::getSig "getSig" and @ref GnssProcessor::net::putSig "putSig" ("" is the satellite-wide
/// @c SignalId{}): the old (kind, sat, signal) tuple keys.
/// @tparam T Table type (const-qualified for a read-only access).
/// @tparam V Value type held by the field.
/// @param t      The satellite-signal table.
/// @param sat    The satellite ("G05").
/// @param signal The phase code ("L1C"), or "" for the satellite-wide signal.
/// @param f      Pointer to the optional field of the satellite-signal row.
/// @return Pointer to the value (const when @p T is const), or null when the key does not
///         round-trip, or the row or the field is absent.
template <class T, class V>
FieldPtr<T, V> getSig(T& t, const std::string& sat, const std::string& signal,
                      std::optional<V> SatSignalState::*f) {
    const std::optional<SatSignalId> id = satSignalKey(sat, signal);
    return id ? get(t, *id, f) : nullptr;
}
/// @brief The (satellite, signal) form of @ref GnssProcessor::net::putSig "putSig": the value of field @p f, created when absent.
/// Serial code only.
/// @tparam V Value type held by the field.
/// @param[in,out] e The entities (the satellite-signal table, the converter and its failure tally).
/// @param sat    The satellite ("G05").
/// @param signal The phase code ("L1C"), or "" for the satellite-wide signal.
/// @param f      Pointer to the optional field of the satellite-signal row.
/// @return Reference to the field's value in the table (default-constructed when it was absent),
///         or to a thread-local scratch value when the key does not round-trip.
template <class V>
V& putSig(NetworkEntities& e, const std::string& sat, const std::string& signal,
          std::optional<V> SatSignalState::*f) {
    return putSig(e, sat + "_" + signal, f);
}

/// @brief Resets field @p f of old key @p key; 1 when it was present: the old map's erase.
/// @tparam V Value type held by the field.
/// @param[in,out] t The satellite-signal table.
/// @param key The old key, "sat_signal" or "sat|signal".
/// @param f   Pointer to the optional field of the satellite-signal row.
/// @return 1 when the field was present and is now reset, 0 otherwise (also 0 when the key does
///         not round-trip).
template <class V>
std::size_t dropSig(SatSignalTable& t, const std::string& key, std::optional<V> SatSignalState::*f) {
    const std::optional<SatSignalId> id = satSignalKey(key);
    return id ? drop(t, *id, f) : 0;
}

/**
 * @brief Field @p f as the string-keyed map its pure readers take (the anchor election,
 *        the common-band scope), keyed "<sat><sep><signal>"; in id order, which is the
 *        string order of the keys (O1).
 * @param t   The table.
 * @param f   The field.
 * @param sep '_' for the ambiguity form, '|' for the hold form.
 * @tparam V Value type held by the field.
 * @return Key string to value, for every row where the field is present; empty when none.
 */
template <class V>
std::map<std::string, V> sigMap(const SatSignalTable& t, std::optional<V> SatSignalState::*f, char sep) {
    std::map<std::string, V> out;
    forEach(t, f, [&](const SatSignalId& id, const V& v) {
        out.emplace(net::satKey(id.sat) + std::string(1, sep) + signalKey(id.signal), v);
    });
    return out;
}

/// @brief Replaces field @p f with the cells of the old-keyed map @p m: the old map's assignment
/// (the election's results written back).  Serial code only.
/// @tparam V Value type held by the field.
/// @param[in,out] e The entities (the satellite-signal table, the converter and its failure tally).
/// @param f Pointer to the optional field of the satellite-signal row.
/// @param m Old key ("sat_signal" or "sat|signal") to value; the field is reset everywhere first,
///          then set at these cells.
template <class V>
void assignSig(NetworkEntities& e, std::optional<V> SatSignalState::*f,
               const std::map<std::string, V>& m) {
    dropAll(e.sat_signals, f);
    for (const auto& [k, v] : m) putSig(e, k, f) = v;
}

// ---- Arcs addressed by the old (station index, satellite, signal) keys (step N4f1) ----

/// @brief The arc of an old key, without counting (the reader's converter, safe in the parallel
/// produce): the satellite and signal convert as for @ref GnssProcessor::net::satSignalKey "satSignalKey" ("" keeps its row as
/// @c SatId{} / @c SignalId{}; any other string must round-trip, O2).
/// @param k The old key (station index, satellite, phase signal).
/// @return The arc, or @c std::nullopt when the satellite or the signal does not round-trip.
std::optional<ArcId> arcKey(const ArcTuple& k);

/// @brief The arc of an old (station index, "sat_signal") key, without counting.
/// @param station The station's roster index.
/// @param amb     The ambiguity key, "sat_signal".
/// @return The arc, or @c std::nullopt when the key does not round-trip.
std::optional<ArcId> arcKey(int station, const std::string& amb);

/// @brief The arc of an old key, counting a failure under Converter::Arc (the writer's
/// converter; serial code).
/// @param e The entities (the converter tally).
/// @param k The old key (station index, satellite, phase signal).
/// @return The arc, or @c std::nullopt (counted).
std::optional<ArcId> arcOf(const NetworkEntities& e, const ArcTuple& k);

/// @brief The arc of an old (station index, "sat_signal") key, counting a failure under
/// Converter::Arc (serial code).
/// @param e       The entities (the converter tally).
/// @param station The station's roster index.
/// @param amb     The ambiguity key, "sat_signal".
/// @return The arc, or @c std::nullopt (counted).
std::optional<ArcId> arcOfAmb(const NetworkEntities& e, int station, const std::string& amb);

/// @brief The old key of an arc.
/// @param id The arc.
/// @return (station roster index, satellite string, phase signal string); empty strings stand
///         for the no-satellite and satellite-wide identities.
ArcTuple arcTuple(const ArcId& id);

/// @brief The old (station index, "sat_signal") key of an arc.
/// @param id The arc.
/// @return (station roster index, ambiguity key "sat_signal").
std::pair<int, std::string> arcPair(const ArcId& id);

/// @brief The value of field @p f of the arc of old key @p k, or null (no count).
/// @tparam T Table type (const-qualified for a read-only access).
/// @tparam V Value type held by the field.
/// @param t The arc table.
/// @param k The old key (station index, satellite, phase signal).
/// @param f Pointer to the optional field of the arc row.
/// @return Pointer to the value (const when @p T is const), or null when the key does not
///         round-trip, or the row or the field is absent.
template <class T, class V>
FieldPtr<T, V> getArc(T& t, const ArcTuple& k, std::optional<V> ArcState::*f) {
    const std::optional<ArcId> id = arcKey(k);
    return id ? get(t, *id, f) : nullptr;
}

/// @brief The value of field @p f of the arc of old key (@p station, @p amb), or null (no count).
/// @tparam T Table type (const-qualified for a read-only access).
/// @tparam V Value type held by the field.
/// @param t       The arc table.
/// @param station The station's roster index.
/// @param amb     The ambiguity key, "sat_signal".
/// @param f       Pointer to the optional field of the arc row.
/// @return Pointer to the value (const when @p T is const), or null when the key does not
///         round-trip, or the row or the field is absent.
template <class T, class V>
FieldPtr<T, V> getArcAmb(T& t, int station, const std::string& amb, std::optional<V> ArcState::*f) {
    const std::optional<ArcId> id = arcKey(station, amb);
    return id ? get(t, *id, f) : nullptr;
}

/// @brief True when flag @p f of the arc of old key (@p station, @p amb) is set (no count).
/// @param t       The arc table.
/// @param station The station's roster index.
/// @param amb     The ambiguity key, "sat_signal".
/// @param f       Pointer to the bool flag of the arc row.
/// @return True when the key round-trips, the row exists and the flag is set; false otherwise.
bool hasArcAmb(const ArcTable& t, int station, const std::string& amb, bool ArcState::*f);

/**
 * @brief The value of field @p f of the arc of old key @p k, created when absent: the old
 *        map's @c operator[].  Serial code only.  A key that does not round-trip is counted
 *        and gets a scratch value the table never holds.
 *
 * @tparam V Value type held by the field.
 * @param[in,out] e The entities (the arc table, the converter and its failure tally).
 * @param k The old key (station index, satellite, phase signal).
 * @param f Pointer to the optional field of the arc row.
 * @return Reference to the field's value in the table (default-constructed when it was absent),
 *         or to a thread-local scratch value when the key does not round-trip.
 */
template <class V>
V& putArc(NetworkEntities& e, const ArcTuple& k, std::optional<V> ArcState::*f);

/// @brief @ref GnssProcessor::net::putArc "putArc" for an old (station index, "sat_signal") key.  Serial code only.
/// @tparam V Value type held by the field.
/// @param[in,out] e The entities (the arc table, the converter and its failure tally).
/// @param station The station's roster index.
/// @param amb     The ambiguity key, "sat_signal".
/// @param f       Pointer to the optional field of the arc row.
/// @return Reference to the field's value in the table (default-constructed when it was absent),
///         or to a thread-local scratch value when the key does not round-trip.
template <class V>
V& putArcAmb(NetworkEntities& e, int station, const std::string& amb, std::optional<V> ArcState::*f);

/// @brief Sets flag @p f of the arc of old key (@p station, @p amb); true when it was not set.
/// Serial code only (counted on a failed conversion).
/// @param[in,out] e The entities (the arc table, the converter and its failure tally).
/// @param station The station's roster index.
/// @param amb     The ambiguity key, "sat_signal".
/// @param f       Pointer to the bool flag of the arc row.
/// @return True when the flag was clear (the call set it), false when it was already set; true
///         also when the key does not round-trip (counted, nothing set).
bool markArcAmb(NetworkEntities& e, int station, const std::string& amb, bool ArcState::*f);

/// @brief Resets field @p f of the arc of old key @p k; 1 when it was present: the old map's erase.
/// @tparam V Value type held by the field.
/// @param[in,out] t The arc table.
/// @param k The old key (station index, satellite, phase signal).
/// @param f Pointer to the optional field of the arc row.
/// @return 1 when the field was present and is now reset, 0 otherwise (also 0 when the key does
///         not round-trip).
template <class V>
std::size_t dropArc(ArcTable& t, const ArcTuple& k, std::optional<V> ArcState::*f) {
    const std::optional<ArcId> id = arcKey(k);
    return id ? drop(t, *id, f) : 0;
}

/**
 * @brief The first arc at or after the old key (@p station, @p sat, "") (O8): the old
 *        @c lower_bound(std::make_tuple(station, sat, std::string{})).  The rows of the
 *        satellite at the station follow it in signal order; a range scan stops at the first
 *        row of another (station, satellite).  A satellite that does not round-trip has no
 *        rows: the end.
 *
 * @tparam T Arc table type (const-qualified for a read-only scan).
 * @param t       The arc table.
 * @param station The station's roster index.
 * @param sat     The satellite ("G05").
 * @return Iterator to the first row at or after (@p station, @p sat) in table order; the end
 *         iterator when the satellite does not round-trip.
 */
template <class T>
auto arcsFrom(T& t, int station, const std::string& sat) -> decltype(t.begin()) {
    const std::optional<SatId> s = satIdKey(sat);
    if (!s) return t.end();
    return t.lower_bound(ArcId{StationId{station}, *s, SignalId{}});
}

/// @brief The first arc of station @p station (O8): the old
/// @c lower_bound(std::make_tuple(station, std::string{}, std::string{})); a scan stops at the
/// first row of another station.
/// @tparam T Arc table type (const-qualified for a read-only scan).
/// @param t       The arc table.
/// @param station The station's roster index.
/// @return Iterator to the first row at or after the station's first possible arc in table order
///         (the end iterator when the station has none and no later station exists).
template <class T>
auto arcsOfStation(T& t, int station) -> decltype(t.begin()) {
    return t.lower_bound(ArcId{StationId{station}, SatId{}, SignalId{}});
}

/// @brief True when @p id is an arc of (@p station, @p sat): the stop test of an @ref GnssProcessor::net::arcsFrom "arcsFrom" scan
/// (the old @c std::get<0>(key) == station && @c std::get<1>(key) == sat).
/// @param id      The arc identity under the scan iterator.
/// @param station The station's roster index of the scan.
/// @param sat     The satellite string of the scan ("" matches the no-satellite id).
/// @return True when the arc belongs to that station and satellite; false ends the scan.
inline bool arcOfLos(const ArcId& id, int station, const std::string& sat) {
    return id.station.index == station && satKey(id.sat) == sat;
}

/// @brief Field @p f as the old tuple-keyed map (only the tests take it; the snapshot's record L walks the table), in
/// id order, which is the old key order (O1).
/// @tparam V Value type held by the field.
/// @param t The arc table.
/// @param f Pointer to the optional field of the arc row.
/// @return Old key (station index, satellite, phase signal) to value, for every row where the
///         field is present; empty when none.
template <class V>
std::map<ArcTuple, V> arcMap(const ArcTable& t, std::optional<V> ArcState::*f) {
    std::map<ArcTuple, V> out;
    forEach(t, f, [&](const ArcId& id, const V& v) { out.emplace_hint(out.end(), arcTuple(id), v); });
    return out;
}

/// @brief @ref GnssProcessor::net::putArc "putArc" on a bare table (a pure function's fixture: no converter tally); a key that
/// does not round-trip gets a scratch value the table never holds.
/// @tparam V Value type held by the field.
/// @param[in,out] t The arc table; gains the row when the key is new.
/// @param k The old key (station index, satellite, phase signal).
/// @param f Pointer to the optional field of the arc row.
/// @return Reference to the field's value in the table (default-constructed when it was absent),
///         or to a thread-local scratch value when the key does not round-trip.
template <class V>
V& putArcIn(ArcTable& t, const ArcTuple& k, std::optional<V> ArcState::*f) {
    if (const std::optional<ArcId> id = arcKey(k)) return put(t, *id, f);
    static thread_local std::optional<V> scratch;
    scratch.emplace();
    return *scratch;
}

/// @brief An arc table holding field @p f from the old tuple-keyed map @p m (a pure function's
/// fixture; a key that does not round-trip is left out, uncounted).
/// @tparam V Value type held by the field.
/// @param m Old key (station index, satellite, phase signal) to value.
/// @param f Pointer to the optional field of the arc row that receives the values.
/// @return A new arc table with one row per convertible key of @p m.
template <class V>
ArcTable arcTableOf(const std::map<ArcTuple, V>& m, std::optional<V> ArcState::*f) {
    ArcTable t;
    for (const auto& [k, v] : m)
        if (const std::optional<ArcId> id = arcKey(k)) t[*id].*f = v;
    return t;
}

/// @brief An arc table holding field @p f from the old (station index, "sat_signal")-keyed map @p m
/// (a fixture, as @ref GnssProcessor::net::arcTableOf "arcTableOf").
/// @tparam V Value type held by the field.
/// @param m Old key (station index, ambiguity key "sat_signal") to value.
/// @param f Pointer to the optional field of the arc row that receives the values.
/// @return A new arc table with one row per convertible key of @p m.
template <class V>
ArcTable arcAmbTableOf(const std::map<std::pair<int, std::string>, V>& m, std::optional<V> ArcState::*f) {
    ArcTable t;
    for (const auto& [k, v] : m)
        if (const std::optional<ArcId> id = arcKey(k.first, k.second)) t[*id].*f = v;
    return t;
}

/// @brief Replaces field @p f with the cells of the old tuple-keyed map @p m: the old map's
/// assignment.  Serial code only.
/// @tparam V Value type held by the field.
/// @param[in,out] e The entities (the arc table, the converter and its failure tally).
/// @param f Pointer to the optional field of the arc row.
/// @param m Old key (station index, satellite, phase signal) to value; the field is reset
///          everywhere first, then set at these cells.
template <class V>
void assignArc(NetworkEntities& e, std::optional<V> ArcState::*f, const std::map<ArcTuple, V>& m) {
    dropAll(e.arcs, f);
    for (const auto& [k, v] : m) putArc(e, k, f) = v;
}

/// @brief Field @p f as the old (station index, "sat_signal")-keyed map (for record EQT and the chain memory section).
/// @tparam V Value type held by the field.
/// @param t The arc table.
/// @param f Pointer to the optional field of the arc row.
/// @return (station index, ambiguity key) to value, for every row where the field is present;
///         empty when none.
template <class V>
std::map<std::pair<int, std::string>, V> arcAmbMap(const ArcTable& t, std::optional<V> ArcState::*f) {
    std::map<std::pair<int, std::string>, V> out;
    forEach(t, f, [&](const ArcId& id, const V& v) { out.emplace(arcPair(id), v); });
    return out;
}

/// @brief Replaces field @p f with the cells of the old (station index, "sat_signal")-keyed map
/// @p m: the old map's assignment.  Serial code only.
/// @tparam V Value type held by the field.
/// @param[in,out] e The entities (the arc table, the converter and its failure tally).
/// @param f Pointer to the optional field of the arc row.
/// @param m (station index, ambiguity key) to value; the field is reset everywhere first, then
///          set at these cells.
template <class V>
void assignArcAmb(NetworkEntities& e, std::optional<V> ArcState::*f,
                  const std::map<std::pair<int, std::string>, V>& m) {
    dropAll(e.arcs, f);
    for (const auto& [k, v] : m) putArcAmb(e, k.first, k.second, f) = v;
}

/// @brief Flag @p f as the old (station index, "sat_signal") set.
/// @param t The arc table.
/// @param f Pointer to the bool flag of the arc row.
/// @return (station index, ambiguity key) of every arc whose flag is set; empty when none.
std::set<std::pair<int, std::string>> arcAmbSet(const ArcTable& t, bool ArcState::*f);

/// @brief Replaces flag @p f with the arcs of the old set @p s.  Serial code only.
/// @param[in,out] e The entities (the arc table, the converter and its failure tally).
/// @param f Pointer to the bool flag of the arc row.
/// @param s (station index, ambiguity key) of the arcs whose flag is set afterwards; every other
///          arc's flag is cleared.
void assignArcAmbFlags(NetworkEntities& e, bool ArcState::*f,
                       const std::set<std::pair<int, std::string>>& s);

/// @brief The bridge v2 pends (@ref GnssProcessor::net::LosState::relevel_pend "LosState::relevel_pend") as the old (station index, sat,
/// "sig1_sig2")-keyed map its drains take, in the old key order.
/// @param t The line-of-sight table.
/// @return Old key (station index, satellite, signal pair "sig1_sig2") to pend, for every line
///         of sight and pair holding one; empty when none.
std::map<ArcTuple, RelevelPend> relevelPendMap(const LosTable& t);

/// @brief Replaces the bridge v2 pends with the cells of @p m.  Serial code only.
/// @param[in,out] e The entities (the line-of-sight table and the converters).
/// @param m Old key (station index, satellite, signal pair) to pend; the pends are cleared
///          everywhere first, then set at these cells.
void assignRelevelPend(NetworkEntities& e, const std::map<ArcTuple, RelevelPend>& m);

/// @brief The flag epoch of arc (@p station, ambiguity key @p amb), or null (no count).
/// @param t       The station table.
/// @param station The station's roster index.
/// @param amb     The ambiguity key, "sat_signal".
/// @return Pointer to the flag epoch (loop epoch the arc was flagged), or null when the station
///         or the arc has none.
inline const long long* getAmbFlagEp(const StationTable& t, int station, const std::string& amb) {
    const auto it = t.find(StationId{station});
    if (it == t.end()) return nullptr;
    const auto jt = it->second.amb_flag_ep.find(amb);
    return jt == it->second.amb_flag_ep.end() ? nullptr : &jt->second;
}

/// @brief The flag epoch cell of arc (@p station, @p amb), created when absent: the old map's
/// @c operator[].  Serial code only.
/// @param[in,out] e The entities (the station table gains the station row and the cell).
/// @param station The station's roster index.
/// @param amb     The ambiguity key, "sat_signal".
/// @return Reference to the arc's flag epoch cell (zero-initialized when it was created).
inline long long& putAmbFlagEp(NetworkEntities& e, int station, const std::string& amb) {
    return e.stations[StationId{station}].amb_flag_ep[amb];
}

/// @brief The arc flag epochs (@ref GnssProcessor::net::StationState::amb_flag_ep "StationState::amb_flag_ep") as the old (station index, ambiguity
/// key)-keyed map the held basis reads, in the old key order.
/// @param t The station table.
/// @return (station index, ambiguity key) to flag epoch, for every station and arc holding one;
///         empty when none.
std::map<std::pair<int, std::string>, long long> ambFlagEpMap(const StationTable& t);

/**
 * @brief Calls @p fn(id, row) for every station row in station-name order (O3): the order
 *        of a map keyed by the name, or by "<name>|..." when no name is a proper prefix of
 *        another (the reach table's station-name line counts prefix pairs).
 *
 * @tparam T  Station table type (const-qualified for a read-only walk).
 * @tparam Fn Callable type of @p fn.
 * @param t     The station table.
 * @param names The run's station names (supplies the name order).
 * @param fn    Called as fn(id, row) for each station row present in @p t, in name order.
 */
template <class T, class Fn>
void byStationName(T& t, const StationNames& names, Fn fn) {
    for (int idx : names.by_name) {
        const auto it = t.find(StationId{idx});
        if (it != t.end()) fn(it->first, it->second);
    }
}

template <class V>
std::map<std::string, V> channelMap(const ConstellationTable& t, std::optional<V> ChannelState::*f) {
    std::map<std::string, V> out;
    forEach(t, &ConstellationState::channels, f,
            [&](System sys, const std::string& sig, const V& v) {
                out.emplace(constellationKey(sys) + "|" + sig, v);
            });
    return out;
}

template <class V>
V& putLos(NetworkEntities& e, int station, const std::string& sat, std::optional<V> LosState::*f) {
    if (const std::optional<LosId> id = losOf(e, station, sat)) return put(e.los, *id, f);
    static thread_local std::optional<V> scratch;
    scratch.emplace();
    return *scratch;
}

template <class V>
V& putSat(NetworkEntities& e, const std::string& sat, std::optional<V> SatelliteState::*f) {
    if (const std::optional<SatId> id = satIdOf(e, sat)) return put(e.sats, *id, f);
    static thread_local std::optional<V> scratch;
    scratch.emplace();
    return *scratch;
}

template <class V>
V& putSig(NetworkEntities& e, const std::string& key, std::optional<V> SatSignalState::*f) {
    if (const std::optional<SatSignalId> id = satSignalOf(e, key)) return put(e.sat_signals, *id, f);
    static thread_local std::optional<V> scratch;
    scratch.emplace();
    return *scratch;
}

template <class V>
V& putArc(NetworkEntities& e, const ArcTuple& k, std::optional<V> ArcState::*f) {
    if (const std::optional<ArcId> id = arcOf(e, k)) return put(e.arcs, *id, f);
    static thread_local std::optional<V> scratch;
    scratch.emplace();
    return *scratch;
}

template <class V>
V& putArcAmb(NetworkEntities& e, int station, const std::string& amb, std::optional<V> ArcState::*f) {
    if (const std::optional<ArcId> id = arcOfAmb(e, station, amb)) return put(e.arcs, *id, f);
    static thread_local std::optional<V> scratch;
    scratch.emplace();
    return *scratch;
}

template <class V>
bool emplaceSig(NetworkEntities& e, const std::string& key, std::optional<V> SatSignalState::*f,
                const V& v) {
    if (getSig(e.sat_signals, key, f)) return false;
    putSig(e, key, f) = v;
    return true;
}

// ===========================================================================
// The field tables, the record functions, the reach table
// ===========================================================================

extern const std::vector<FieldDecl> kConstellationFields;  ///< Step N4b.
extern const std::vector<FieldDecl> kSatelliteFields;      ///< Steps N4e1, N4e2.
extern const std::vector<FieldDecl> kSatSignalFields;      ///< Step N4d.
extern const std::vector<FieldDecl> kStationFields;        ///< Step N4a.
extern const std::vector<FieldDecl> kLosFields;            ///< Step N4c.
extern const std::vector<FieldDecl> kArcFields;            ///< Steps N4f1, N4f2.

/**
 * @brief The run remainder's declarations (step N4g, src/core/network/state/RunFields.cpp): one row per member of
 *        @c NetworkCarryState left in the run state (per member of its @c ResumeHandoff group and of the ring fix's
 *        state), one per member step N4g moved to @c NetworkServiceCounters (decision D6) and one per value moved to
 *        @c EpochEvents.  @c name is the path from the run context ("carry.prev_carry", "carry.resume.adm",
 *        "counters.carry_born_total") or, for the last, from the epoch ("events.slip.relevel").  With the
 *        entity tables, every former @c NetworkCarryState member has exactly one row (G1,
 *        scripts/nom_n4_verify.py --whole).  Not sampled by the reach table.
 */
extern const std::vector<FieldDecl> kRunFields;

/// Every entity's field table, in the order the reach table prints them.
extern const std::array<EntityFields, 6> kEntityFieldTables;

/// The snapshot tags the reader restores, in today's restore order (design section 5);
/// scripts/nom_n4_verify.py check V6 compares it with the reader's call order.
extern const std::vector<const char*> kRestoreOrder;

/**
 * @brief One function that binds entity tables for writing: a row of @ref kEntityWriters.
 *
 * A function writes an entity table through a non-const binding in its opening block, and
 * every write goes through that binding: `net::LosTable& los_rows = ctx.entities.los;` for
 * the helpers that take a table (`drop*`, `put`, `eraseIf`, ...), or
 * `NetworkEntities& entities = ctx.entities;   // written: sats los` for the helpers that
 * take the whole set (`putSat`, `markSat`, `assign*`, ...: they resolve a name through the
 * roster) and for a callee that is handed the set.  The `// written:` list names the tables
 * written through the whole-set binding; a whole-set binding without a list stands for every
 * table.  A read binds the table const or reads `ctx.entities` in place.
 * scripts/nom_epoch_lint.py (check V12) fails a write with no binding in its function, a
 * write to a table the whole-set binding does not list, a non-const binding missing from its
 * row and a row no binding supports.
 */
struct EntityWriterRow {
    const char* seam;     ///< The function's name.
    const char* home;     ///< Its file under src/core/.
    const char* tables;   ///< The tables it binds non-const (or lists after `// written:`), space-separated in name order; "all" for an unlisted whole-set binding.
};

/// Every function that binds an entity table for writing (defined in Entities.cpp).
extern const std::vector<EntityWriterRow> kEntityWriters;

/**
 * @brief The declared Record row of a snapshot tag.
 * @param tag The tag ("Z").
 * @return The row, or null when no Record row declares the tag.
 */
const FieldDecl* recordRow(const char* tag);

/**
 * @brief The snapshot writer's call for one record: the @c to_snapshot of every Record row
 *        declaring the tag, in table order (V spans the two pivot rows).
 * @param tag  The tag (a Record row must declare it; a missing row throws).
 * @param ctx  The run context.
 * @param snap The snapshot being filled.
 */
void recordToSnapshot(const char* tag, const NetworkRunContext& ctx, NetworkStateSnapshot& snap);

/**
 * @brief The snapshot reader's call for one record: the @c from_snapshot of every Record
 *        row declaring the tag, in table order.
 * @param tag  The tag (a Record row must declare it; a missing row throws).
 * @param snap The snapshot read.
 * @param ctx  The run context.
 */
void recordFromSnapshot(const char* tag, const NetworkStateSnapshot& snap, NetworkRunContext& ctx);

/**
 * @brief Write the chain's memories in the entity tables to the snapshot's chain memory section
 *        (network.state_snapshot_chain_capture), one line each (tags @c C*): the satellite bands and the receiver
 *        bands seen in an earlier tree (@c eq34_tree_seen), their last tree roots (@c eq34_tree_root), the root row's
 *        pinned receiver phase-bias targets (@c eq34_root_rpb_target), the pinned lives of the tree edges
 *        (@c eq34_pin_life), the arcs' anchor ages (@c anchor_arc_age), the re-level stamps of the arcs' leveling
 *        carries (@c LocalCarry::relevel_s, which the snapshot's carry records do not carry), the satellites' last
 *        code-reference events (@c code_ref_event_s), the emitter's anchor baseline (@c emitted_anchor,
 *        @c emitted_anchor_s) and the topology ledger's memory (@c topo_prev_tie, @c topo_prev_kind).  A station's
 *        band cells are written by its name, its other fields and the arcs and lines of sight by its index.
 * @param e  The entities.
 * @param os The section being written.
 */
void chainMemoryWriteEntities(const NetworkEntities& e, std::ostream& os);

/**
 * @brief Read one line of the chain's memories back into the entity tables (network.resume_chain_restore).
 * @param e The entities; written: arcs, los, sats, sat_signals, stations.
 * @param f The line's comma-separated fields, the tag first.
 * @return True when the line is one of the chain's and was read; false for another tag, a malformed line, a station
 *         or key the roster does not resolve, or a re-level stamp of an arc that has no leveling carry.
 */
bool chainMemoryReadEntityLine(NetworkEntities& e, const std::vector<std::string>& f);

/**
 * @brief The reach sampler, an epoch observer (slot StashTail): raises each declared
 *        field's maximum present rows.  Always armed; it writes only @ref GnssProcessor::net::EntityReach "EntityReach".
 * @param run The run.
 * @param ep  The epoch (unread).
 */
void networkEntitiesReachSample(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The run-end reach table ("entities as carried"): per declared field its maximum
 *        and final present rows, persistence and record; per converter its round-trip
 *        failures.  Always printed; trace class.
 * @param v The run-end view.
 * @return 0.
 */
int networkEntitiesRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor::net
