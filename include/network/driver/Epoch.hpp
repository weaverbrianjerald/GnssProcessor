#pragma once
/**
 * @file Epoch.hpp
 * @brief One epoch of the network producer: everything the stages of
 *        Application::networkProcessEpoch_ hand each other.
 *
 * Built once per synced epoch past the start offset (a decimated one too), right after the record-level steps
 * (the event injector, the station verdict's withhold, the canonical-pair, second-band and band-identity
 * admissions) fix the observations the producer sees, and destroyed at the epoch's end.  Construction is the
 * per-epoch reset; a value that must survive to the next epoch is run state (NetworkRunContext), never a member here.
 *
 * Members in the order the stages fill them.  "Written by" is the authoritative list, and
 * scripts/nom_epoch_lint.py (check V11) proves it against the spine on every run: a writer
 * receives its group as a non-const parameter on its spine line.  By hand,
 * `grep -nE "ep\.pass_a[,)]" src/core/network/driver/ApplicationNetworkEpoch.cpp` lists the spine
 * lines that hand the layout to a writer, and `grep -rnE "n?ep\.pass_a\.present" src`
 * every read of `present` through the epoch (a binding, an adapter's forwarding argument, the
 * spine's own store); a writer binds it through its `pass_a` output instead.
 *
 *   member        group type           available from            written by
 *   se            const SyncedEpoch&   construction              the admission (before construction)
 *   clock         EpochClock           the epoch top             the driver, once
 *   funnel        NetworkSlipFunnel    the funnel's opening      networkSlipFunnelOpen, networkPassASlipScan_ (raw subset), networkSlipFunnelUnionRaw,
 *                                                                networkSignalIntegrity, networkMeasurementAdmission (network/slip/SlipFunnel.hpp)
 *   pass_a        EpochPassA           PASS A's sizing           networkPassAHead_, networkPassASlipScan_, networkAprioriClockTrack (modeled), networkAssemblyPrefilter_,
 *                                                                networkSignalIntegrity, networkMeasurementAdmission, networkPhaseAnchorEpoch
 *                                                                (shared_phase_keys), networkPassB_ (present; modeled is read only);
 *                                                                in the fast process networkFastEngineLayout (shared_phase_keys)
 *   columns       EpochColumns         networkAssemblyRegisterColumns_   that seam only
 *   assembly      EpochAssembly        networkPassB_             networkPassB_; est_index_of also networkSolveGlue (each T2 replay rebuilds it);
 *                                                                asm_res also networkRhsAttribHandOver (the epoch's last statement: the retained
 *                                                                frame takes the blocks by swap); in the fast process
 *                                                                networkFastEngineRows alone (network/solve/FastEngine.hpp: the data rows)
 *   dd_build      EpochDdBuild         the DD build              networkBuildCarryDdPriors (the driver's primary call), networkSolveGlue
 *                                                                (each replay's DD rebuild)
 *   ws            EpochWorkspace       construction (empty)      networkSolveGlue (the primary DD build reads it empty)
 *   solve         NetworkSolveGlueResult  the solve              the driver stores the solve's return; solve.handoff also networkPostFitRaim, networkClockQc
 *   ar_fixes      ArEpochFixes         the producer AR           the driver stores networkProducerAr's return
 *   fixed_cycles  FixedCycleEmission   the fixed-cycle fold      the driver stores networkFixedCycles's return
 *   prep          NetworkSolPrepResult solution prep             the driver stores networkSolPrep's return; prep.sol also networkEmitStore (the re-base)
 *   emitted       bool                 after networkEmitStore    the driver, once
 *   events        EpochEvents          construction (empty)      networkObserveEpoch (the recorder rows), networkSlipFunnelOpen,
 *                                                                networkPassASlipScan_, networkMeasurementAdmission, networkPhaseAnchorEpoch,
 *                                                                networkAmbFloatDropEpoch, networkHandoverStransformBeforeRows,
 *                                                                networkSolveGlue, networkInstallCarry, networkGrossLosScreen, networkSolPrep,
 *                                                                networkShHealth, networkLeveling, networkClockQc, networkStashStatus
 *                                                                (each writes its own group; the EpochEvents comment lists them)
 *
 * How a seam reads and writes it:
 *   - every converted seam takes `const NetworkEpoch& ep`; the groups it writes arrive as
 *     separate non-const parameters named after the member (`EpochPassA& pass_a`);
 *   - its preamble binds each name it reads through `ep`, with the frozen declarator
 *     (`const std::vector<bool>& present = ep.pass_a.present;`), and each name it writes
 *     through its output, marked `// written`; below the preamble the body never spells `ep.`;
 *   - a seam reads only groups available at its spine line (scripts/nom_epoch_lint.py);
 *   - no seam keeps a pointer or a copy of an epoch member across a call (a past defect
 *     was a by-value pointer copy that stayed null while the original moved on).
 * After the solve the seams' outputs are solve.handoff, prep.sol, events (each writer its own group of it) and, in
 * the epoch's last statement, assembly; the driver's own writes are the four stores above (the lint checks the
 * driver, the compiler checks the seams).
 * Inside networkPassB_ its outputs reach its own serial stages, not the
 * spine: networkPrefitFuseEpoch writes the assembly, networkAssemblyConsume writes pass_a and
 * the assembly; the tally, the in-solve track and the eq34 audit take the assembly as a const
 * parameter, since a group the caller is still writing is not read through `ep`.
 *
 * Const is deep but for one member, events.phase_datum.chain, a smart pointer to a record that is not const: no
 * other member, here or in a struct held by value inside it, is a non-const reference, a pointer to non-const, a
 * smart pointer or a std::function.  Not covered: epoch-scoped state a run-owned engine
 * holds (the estimator's per-epoch columns and blocks, SlipQcChannel::epoch); its writers are
 * the engines' own callers.
 *
 * Neither copyable nor movable (se is a reference); it cannot bind a temporary epoch.
 */
#include "network/driver/RunTypes.hpp"      // StationAssembly, EpochWorkspace, EpochAction
#include "network/solve/SolveGlue.hpp"     // NetworkSolveGlueResult, NetworkPostFitHandoff
#include "network/emit/SolPrep.hpp"       // NetworkSolPrepResult
#include "network/ar/ArCycleBasis.hpp"  // ArEpochFixes
#include "network/ar/FixedCycles.hpp"   // FixedCycleEmission
#include "network/ar/ZStore.hpp"        // ArcKey
#include "network/slip/SlipFunnel.hpp"    // NetworkSlipFunnel
#include "network/state/ArcLedger.hpp"            // ArcReentryOutcomeMap, ArcLedger::Key
#include "network/solve/Sbasis.hpp"        // the code-datum records
#include "network/qc/BlockBaarda.hpp"   // BlockBaardaHit
#include "network/qc/Congruence.hpp"    // CongruenceHit
#include "network/qc/GrossLosTypes.hpp"   // GrossLosLeftOut
#include "network/assembly/RowClassify.hpp"   // kNetDataClasses
#include "network/slip/SatelliteStep.hpp"   // ClockStepNoise
#include "network/slip/HeldSide.hpp"        // HeldSideValue
#include "common/PppObservation.hpp"
#include <Eigen/Core>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct ChainEpochObs;   // network/solve/ChainFrame.hpp (held through a pointer: EpochEvents::PhaseDatum::chain)

struct SyncedEpoch;
struct NetworkRun;

/// The epoch's time base and the phase-leveling carry's warmth, stored once at the epoch top
/// from the driver's three const locals (dt, pl_now_s, carry_warm), which keep their names
/// for the inline blocks.
struct EpochClock {
    double dt{0.0};           ///< Seconds since the previous processed epoch, week-aware; 0 on the first.  (The DD-carry predict uses its own TOW-only step)
    double pl_now_s{0.0};     ///< This epoch in continuous GPS seconds.
    bool   carry_warm{false}; ///< The phase-leveling carry is past its warm-up (the emitted-epoch count reached network.phase_leveling_warmup_epochs).
    /// Seconds since the last stash of the shared values, week-aware: what their process noise runs over.  The same
    /// as @c dt unless an epoch in between ended without a stored solution; 0 before the first stash.
    double carry_dt{dt};
};

/// The layout after PASS A.
struct EpochPassA {
    std::vector<std::vector<PppObservation>> modeled;   ///< Per station: this epoch's modelled observations.
    std::vector<bool>                        present;   ///< Per station: modelled this epoch and still in the solve.
    std::set<std::string>                    shared_phase_keys;  ///< Legacy: the pivot's keys; prioritized: the anchored union.
    int                                      n_dropped_sats{0};  ///< Satellites the observability prefilter dropped.
};

/// The shared columns registered for this epoch (written once, by networkAssemblyRegisterColumns_).
struct EpochColumns {
    std::vector<std::string>                         registered_clock_sats;  ///< Satellites whose clock column was registered, in first-seen order.
    std::vector<std::pair<std::string, std::string>> registered_code_keys;   ///< (satellite, signal) of each registered code-bias column.
    std::vector<std::string>                         col_desc;   ///< One readable descriptor per shared column.
    int n_clock{0};    ///< Registered clock columns (the size of @c registered_clock_sats).
    int n_pb{0};       ///< Registered phase-bias columns (the size of the shared phase-key set).
    int n_cb{0};       ///< Registered code-bias columns (the size of @c registered_code_keys).
    int n_present{0};  ///< Stations present when the columns are registered; a PASS B refusal does not lower it.
};

/// The station blocks PASS B assembled.
struct EpochAssembly {
    std::vector<StationAssembly> asm_res;            ///< Per station: the assembled block.
    std::vector<int>             est_index_of;       ///< Per station: its estimator slot, -1 when not added (each T2 replay rebuilds it).
    int                          total_pins{0};      ///< Ambiguity pins folded this epoch.
    double                       sec_asm_ms_epoch{0.0}; ///< This epoch's assembly wall (D0; wall clock only).
};

/// The DD build's reverse map (carry group -> chord -> ambiguity key); the last build before
/// the accepted solve wins; read by networkInstallCarry.
struct EpochDdBuild {
    std::map<int, std::map<ArcKey, std::string>> carry_arc_amb_key;  ///< Carry group -> chord (ArcKey) -> ambiguity key.
};

/**
 * @brief The events of one epoch: the flags, sets, verdicts and counts a stage records for
 *        later stages and for the traces of the same epoch.
 *
 * Built with the epoch, so no member is cleared by hand and none reaches the next epoch: a
 * value an epoch skipped or withheld before its reader leaves nothing behind.  A value that
 * must survive the epoch (a one-epoch latch, a hand-off pending until the stash) is run
 * state in NetworkCarryState with its net::kRunFields row, never a member here.
 *
 * One group per writing stage, in spine order.  A writer receives `EpochEvents& events` as
 * an output parameter and binds the group it writes (`EpochEvents::Gross& gross =
 * events.gross;   // written`); a reader binds through `ep.events`.
 *
 *   group        written by
 *   slip         networkSlipFunnelOpen (carry_innov_flat_now); networkPassASlipScan_
 *                (relevel, sid_reentry_outcome, sat_clock_step, sat_centre_col); networkAmbFloatDropEpoch only reads it;
 *                networkMeasurementAdmission (relevel, sid_reentry_outcome)
 *   admission    networkMeasurementAdmission
 *   phase_datum  networkPhaseAnchorEpoch
 *   handover     networkHandoverStransformBeforeRows (sts_pre); networkSolveGlue (the rest)
 *   code_datum   networkSolveGlue
 *   solve        networkSolveGlue
 *   install      networkInstallCarry
 *   gross        networkGrossLosScreen
 *   qc           networkSolveGlue, networkSolPrep, networkShHealth (rhs_trip_pending);
 *                networkClockQc (cb_excursion_sats)
 *   harvest      networkLeveling
 *   census       networkObserveEpoch, through the recorder rows of the FrameDiag slot
 *                (networkPrefitCensus, networkRedundancyCensus); networkBlockBaardaEmit and
 *                networkCongruenceEmit only read it
 *   status       networkStashStatus
 *
 * Member names are those of the former NetworkCarryState members (each row's `was` in
 * net::kRunFields), so a grep for the old name finds the new home.
 */
struct EpochEvents {
    /// PASS A's slip scans and the slip funnel.
    struct Slip {
        /// The corroborated-flat subset of last epoch's carry-innovation latch: a member not
        /// also in this epoch's raw funnel subset keeps its carried DD instead of being
        /// refloated by the DD-prior build.
        std::set<std::pair<int, std::string>> carry_innov_flat_now;
        /// The phase-leveling free-epoch latch: the ambiguities freed this epoch and why,
        /// written by the PASS-A slip responses; the float vehicle's drop, the inject and the harvest read it.
        RelevelEpochState relevel;
        /// The re-entry response's per-arc record (observatory: the solve does not read it).
        ArcReentryOutcomeMap sid_reentry_outcome;
        /// The satellites the IF-TD pools read as a satellite clock event this epoch, each with its
        /// common step (m): the pooled rule (network.cycle_slip.if_phase_td_sat_clock_event) and the
        /// release on a satellite's own step (network.clock_anchor_step_release); empty with both off.
        /// Read by the carry fold (an anchored one folds loose) and by the clock anchor guard, which decouples it.
        std::map<std::string, double> sat_clock_step;
        /// One satellite's own between-epoch step as the phase reads it (network/slip/SatelliteStep.hpp).
        struct SatelliteStepSeen {
            double step_m{0.0};    ///< The step, in the sense of the measured range (m).
            bool   large{false};   ///< More than its own noise allows (isClockStep), and borne out by its stations.
            bool   split{false};   ///< Beyond that bar, but read so by fewer than kSatelliteStepShare of its stations: stations that moved together, not its clock.
            double since_s{0.0};   ///< The epoch it is read from (continuous-GPS s).
            ClockStepNoise noise{};   ///< Its own noise.
        };
        /// Every satellite whose step was read this epoch, its ordinary steps included, for the clocks themselves
        /// (network/solve/ClockStepMove.hpp); empty where measured steps are not applied to them.
        std::map<std::string, SatelliteStepSeen> sat_step_seen;
        /// The same readings once more after all slip tests, without the arcs they flagged, for the clocks that follow their steps
        /// (network.clock_anchor_follow, network/solve/ClockFollow.hpp); empty with the key off.
        std::map<std::string, SatelliteStepRead> clock_follow_read;
        /// The IF-TD two-way centring's column of each satellite this epoch (m), from the pool
        /// with the most non-reference samples (network.cycle_slip.if_phase_td_sat_centre);
        /// filled only under network.apriori_clock_track, whose seam reads it.
        std::map<std::string, double> sat_centre_col;
        /// The slip test's values over a stop of the whole network, every arc of every station, at the first epoch after
        /// it (passAStopMoveStage); empty at every other epoch and with network.ring_fix.network_stop_test_stations off.
        /// Read by the test of the held integers, which asks them which side of the network moved (network/slip/HeldSide.hpp).
        std::vector<HeldSideValue> stop_values;
    };
    /// The measurement admission's epoch summary, stamped with the epoch's TOW.
    struct Admission {
        double adm_ep_tow = -1.0;           ///< TOW of the stamp; -1 when the admission screened no station.
        double ep_adm_sta_worst_z = 0.0;    ///< Median over screened stations of each station's worst |z| (m).
        double ep_adm_net_worst_z = 0.0;    ///< Network maximum |z| (m).
    };
    /// The phase-datum election.
    struct PhaseDatum {
        /// "<sat>_<sig>" -> the anchor station's name: the anchors elected this epoch and, under the chain with
        /// network.phase_datum_eq34_extend_only, the tree edges kept across a row gap (joined at the election's end).
        std::map<std::string, std::string> this_epoch_anchor;
        std::map<std::string, int> eq34_epoch_declared;         ///< Per group: the declared gauge dimension.
        std::map<std::string, int> eq34_epoch_bridged;          ///< Per group: the shared-side bridge pins.
        std::set<std::pair<std::string, std::string>> eq34_reref;  ///< (sat, signal) re-referenced by the chain election.
        /// The chain election's record (network/solve/ChainFrame.hpp), read by the ring fix, the
        /// stream's step declaration, the link ionosphere records and the frame observatory; null without an election.
        std::shared_ptr<ChainEpochObs> chain;
    };
    /// The clock-pivot handover's S-transform.
    struct Handover {
        /// What the dense kernel did for one constellation it re-expressed.
        struct StsDense {
            std::string q;                    ///< The incoming pivot.
            std::string p;                    ///< The outgoing pivot (the frame the block was in).
            double      c0{0.0};              ///< The incoming pivot's carried level before (m).
            double      pqq{0.0};             ///< Its block variance before, P_qq (m^2).
            std::size_t k_old{0};             ///< Block size before the outgoing pivot was appended.
            int         iq{-1};               ///< The incoming pivot's block row.
            bool        p_added{false};       ///< The outgoing pivot was appended.
            bool        selfcheck_ok{true};   ///< The kernel's self-check.
            std::set<std::string> row_sats;   ///< The constellation's clocks with a block row (q included).
            std::set<std::string> clean;      ///< ...whose carried entry equalled its fold decision before the transform.
        };
        /// What the preview before PASS B did for one changed constellation.
        struct StsBeforeRows {
            std::string pivot;              ///< The incoming pivot the preview elected.
            bool        already{false};     ///< The carry was already in that pivot's datum (a re-detection after a skipped epoch).
            bool        applied{false};     ///< The transform moved the carry.
            double      c0{0.0};            ///< The coefficient applied (m).
            double      var_q{0.0};         ///< The incoming pivot's carried variance (m^2).
            long long   rows{0};            ///< Carried clock entries re-expressed.
            double      x_q_post{0.0};      ///< The incoming pivot's carried level after it (expected 0).
            bool        selfcheck_ok{true}; ///< The exactness self-check.
        };
        std::map<char, StsBeforeRows> sts_pre;   ///< The preview, per constellation (empty with its knob off).
        std::set<char> sts_consts;               ///< Constellations whose carry the transform re-expressed (the fold skip is released).
        std::map<char, double> sts_c0;           ///< The coefficient applied per constellation (m).
        std::map<char, StsDense> sts_dense;      ///< The dense kernel's record, per constellation.
        /// The carried clocks of a constellation as they stood before this epoch's transform after the rows.  An
        /// epoch that ends without a stored solution puts them back (networkHandoverStransformWithheld).
        struct StsBeforeTransform {
            std::map<std::string, std::pair<double, double>> clocks;   ///< Satellite -> value (m), variance (m^2).
            std::shared_ptr<const SharedCarryCov> block;   ///< The joint block, with the dense kernel (else null).
        };
        std::map<char, StsBeforeTransform> sts_before;   ///< One record a constellation transformed after the rows.
    };
    /// The code-bias datum the solve built.
    struct CodeDatum {
        std::map<std::string, std::pair<std::string, std::string>> this_epoch_if_pin_sel;   ///< Satellite -> the IF-pin pair selected.
        std::map<std::string, NetworkSbasis::PinPairChange> this_epoch_if_pin_changes;   ///< Satellites whose IF-pin pair changed.
        std::map<std::string, NetworkSbasis::PinPairHold> this_epoch_if_pin_holds;       ///< Satellites whose IF-pin pair was held.
        std::map<std::string, NetworkSbasis::CodePinLegRecord> this_epoch_cb_pin_leg;   ///< Satellites whose pin pair has one leg (network.code_pin_single_leg_hold): the edge and its step.
        std::map<std::string, NetworkSbasis::FamilyRowRealization> this_epoch_cb_family_rows;  ///< The family rows realized.
        std::vector<NetworkSbasis::FamilyBirthPrior> this_epoch_cb_family_births;        ///< The family birth priors.
        std::vector<NetworkSbasis::FamilyBirthSkipRecord> this_epoch_cb_family_birth_skips;  ///< Satellites given no birth row.
        std::map<std::string, std::pair<std::string, std::string>> this_epoch_if_pin_real;  ///< Satellite -> the IF-pin pair realized.
        std::set<std::string> this_epoch_extra_band_held;   ///< "sat|signal" extra-band columns held (not measured).
        std::map<std::string, std::pair<std::string, std::string>> this_epoch_cb_ifpin;   ///< Satellite -> the IF-pin pair pinned on.
        std::set<std::string> this_epoch_cb_reseed;            ///< Satellites whose code bias was re-seeded.
        std::set<std::string> this_epoch_cb_reseed_channels;   ///< "<letter>|<signal>" whose sum-to-zero row re-seeded.
    };
    /// The solve's re-admission seeds and the within-epoch RAIM tier's observability.
    struct Solve {
        /// One re-admission seed, checked against the solve at the stash.
        struct ReadmitSeed {
            SharedParamKind kind;    ///< The seeded kind: the satellite clock or the satellite code bias.
            std::string     sat,     ///< Satellite of the seeded column.
                            signal;  ///< Signal of a code-bias seed (not used for a clock).
            double          value,   ///< The value the column was seeded with (m).
                            var_eff; ///< The effective prior variance of the seed (m^2).
        };
        std::vector<ReadmitSeed> readmit_seed_check;   ///< This epoch's seeds.
        double      ep_sigma0_first = -1.0;      ///< First-assess sigma0 (pre-adaptation); < 0 when not assessed.
        int         ep_we_refloat_sats = -1;     ///< Whole-satellite refloats settled this epoch; < 0 when not assessed.
        double      ep_we_clk_move_max = -1.0;   ///< Max |final - primary| clock move (m); < 0 when not assessed.
        std::string ep_we_clk_move_sat;          ///< The satellite of that maximum.
        /// (station, satellite) whose code rows the within-epoch tier left out this epoch (network.raim_postfit_code,
        /// network.gross_los_tested_edges); the gross line-of-sight screen's emit edge sets no mark for their onset.
        std::vector<std::pair<int, std::string>> we_code_los;
        /// Lines of sight whose code rows the within-epoch tier left out of the epoch the gross line-of-sight
        /// screen declares them in (network.gross_los_tested_edges), each with the verdict of the solve that
        /// held the rows; the screen declares them on it.  Their pairs are in @ref we_code_los too.
        std::vector<GrossLosLeftOut> we_gross_los;
    };
    /// The carry install's churn, differenced from the driver's run totals.
    struct Install {
        long long ep_chord_births = 0,   ///< DD chords born fresh this epoch (the driver's chords_born delta).
                  ep_slip_refloats = 0,  ///< Carried chords refloated fresh this epoch because a slip invalidated an arc (slip_kills delta).
                  ep_d5_flags = 0,       ///< Chord rows the post-solve innovation gate flagged this epoch.
                  ep_d5_retaps = 0;      ///< Flagged chord rows re-tapped fresh at install this epoch.
    };
    /// The gross-LOS screen's decisions, deferred to its act half and the emit prep.
    struct Gross {
        std::set<std::string> gl_emit_withhold;                    ///< Satellites withheld from the wire.
        std::set<std::string> gl_emit_disc;                        ///< Satellites given a discontinuity.
        std::vector<std::pair<int, std::string>> gl_act_declare;   ///< (station, satellite) declared.
        std::vector<std::pair<int, std::string>> gl_act_release;   ///< (station, satellite) released.
        std::vector<std::pair<int, bool>> gl_act_station;          ///< (station, declared) station-level edges.
        std::vector<std::pair<int, std::string>> gl_act_cold_refloat;  ///< (station, satellite) cold-bound refloats.
    };
    /// Quality-control events.
    struct Qc {
        std::string rhs_trip_pending;            ///< The first trip reason ("" = none); names the flight-recorder dump.
        std::set<std::string> cb_excursion_sats; ///< Satellites whose code-bias carry the stash inflates.
    };
    /// Rows the carry harvest buffers for writers that run after it.
    struct Harvest {
        std::vector<std::string> pc_trace_rows;             ///< network_phase_colour.csv rows.
        std::vector<std::string> amb_if_rows;               ///< network_amb_if.csv rows.
        std::vector<ArcLedger::Key> sid_carry_prune_deaths; ///< Arcs the prune killed, for the roster audit's death rows.
    };
    /// The FrameDiag censuses, for the epoch-status row, the MDB join, the station verdict and the earthquake response.
    struct Census {
        double    ep_pc_max_s[kNetDataClasses]{};       ///< Prefit census: max |s| per data class.
        double    ep_pc_p99_s[kNetDataClasses]{};       ///< Prefit census: p99 |s| per data class.
        long long ep_pc_n_gt_10[kNetDataClasses]{};     ///< Prefit census: rows with |s| > 10.
        long long ep_pc_n_gt_1000[kNetDataClasses]{};   ///< Prefit census: rows with |s| > 1000.
        long long ep_pc_rows = 0;                       ///< Prefit census data rows (0 means blank columns).
        double    redun_ep_tow = -1.0;                  ///< TOW stamp of the redundancy census.
        long long ep_redun_rows = 0;                    ///< Data rows swept.
        long long ep_uncheckable_rows = 0;              ///< Of those, uncheckable.
        double    ep_uncheckable_max_s = 0.0;           ///< The worst uncheckable |s|.
        long long ep_unobservable_local = 0;            ///< Locally unobservable rows.
        std::vector<BlockBaardaHit> bb_hits;            ///< Reportable blocks, for the block-Baarda emission.
        std::vector<CongruenceHit> cg_hits;             ///< Per station: emission, verdict, earthquake response.
    };
    /// The prior-residual census of the stash, read by the epoch-status row.
    struct Status {
        double    prires_ep_tow = -1.0;       ///< TOW stamp of the census.
        long long ep_prires_rows = 0;         ///< Carried priors censused.
        long long ep_prires_resp = 0;         ///< Of those, labelled responded.
        long long ep_prires_frame = 0;        ///< Of those, labelled frame.
        long long ep_prires_reported = 0;     ///< Of those, |t| above the trace threshold.
        double    ep_prires_max_t = 0.0;      ///< The worst |t|.
        bool      ep_s0g_formed = false;      ///< sigma0_global was defined (false: blank column).
        double    ep_s0g_sigma0 = 0.0;        ///< sigma0_global.
        bool      ep_s0g_tension_def = false; ///< The tension ratio had a data side.
        double    ep_s0g_tension = 0.0;       ///< The prior tension ratio.
        int       ep_s0g_flags = 0;           ///< NetworkPriorResidual::GlobalFlag bitmask.
    };

    Slip        slip;         ///< PASS A's slip scans and the slip funnel.
    Admission   admission;    ///< The measurement admission's epoch summary.
    PhaseDatum  phase_datum;  ///< The phase-datum election.
    Handover    handover;     ///< The clock-pivot handover's S-transform.
    CodeDatum   code_datum;   ///< The code-bias datum the solve built.
    Solve       solve;        ///< The solve's re-admission seeds and the within-epoch RAIM tier's observability.
    Install     install;      ///< The carry install's churn.
    Gross       gross;        ///< The gross-LOS screen's decisions.
    Qc          qc;           ///< Quality-control events.
    Harvest     harvest;      ///< Rows the carry harvest buffers for later writers.
    Census      census;       ///< The FrameDiag censuses.
    Status      status;       ///< The prior-residual census of the stash.
};

/**
 * @brief One processed epoch of the network producer: the admitted observations and one group
 *        per stage that writes values for later stages.
 *
 * The file banner lists, for every member, when it is available and which stage writes it.
 * Built once per epoch and destroyed at its end; neither copyable nor movable.
 */
struct NetworkEpoch {
    /**
     * @brief Build the epoch over an admitted observation set; every group starts empty.
     * @param se The admitted epoch: the source's epoch, or a scratch copy the epoch function
     *           owns and declares before this object (the injector's or another record-level step's).
     */
    explicit NetworkEpoch(const SyncedEpoch& se) : se(se) {}
    /** @brief Deleted: @c se is held by reference, so an epoch cannot bind a temporary. */
    NetworkEpoch(const SyncedEpoch&&) = delete;
    /** @brief Deleted: an epoch is not copyable (it holds a reference and per-epoch state). */
    NetworkEpoch(const NetworkEpoch&) = delete;
    /** @brief Deleted: an epoch is not copy-assignable (it holds a reference member).
     *  @return Not applicable: the operator is deleted. */
    NetworkEpoch& operator=(const NetworkEpoch&) = delete;
    /** @brief Deleted: an epoch is not movable. */
    NetworkEpoch(NetworkEpoch&&) = delete;
    /** @brief Deleted: an epoch is not move-assignable.
     *  @return Not applicable: the operator is deleted. */
    NetworkEpoch& operator=(NetworkEpoch&&) = delete;

    const SyncedEpoch&     se;            ///< The admitted observations.
    EpochClock             clock;         ///< dt, the epoch's seconds, the carry's warmth.
    NetworkSlipFunnel      funnel;        ///< The slip funnel.
    EpochPassA             pass_a;        ///< The layout.
    EpochColumns           columns;       ///< The shared columns.
    EpochAssembly          assembly;      ///< The station blocks.
    EpochDdBuild           dd_build;      ///< The DD build's reverse map.
    EpochWorkspace         ws;            ///< The replay capture channel, the clock maps, the within-epoch culprit sets.
    NetworkSolveGlueResult solve;         ///< The shared solution and its datum; solve.handoff is the post-fit hand-off.
    ArEpochFixes           ar_fixes;      ///< The producer AR search's fixes.
    FixedCycleEmission     fixed_cycles;  ///< The fixed-cycle fold's held solve.
    NetworkSolPrepResult   prep;          ///< The solution prepared for the wire.
    bool                   emitted{false};///< This epoch's solution reached the wire (networkEmitStore counted an emission).
    EpochEvents            events;        ///< The epoch's events, one group per writing stage.

    /**
     * @brief The solution the wire carries: the held vector when the fixed-cycle fold emits, else
     * the float solve.  Read by solution prep and the emitter; every other seam
     * reads solve.x_s.
     * @return Reference to @c fixed_cycles.x_held when @c fixed_cycles.emit is true, else to
     *         @c solve.x_s; valid for the lifetime of this epoch.
     */
    const Eigen::VectorXd& x_emit() const { return fixed_cycles.emit ? fixed_cycles.x_held : solve.x_s; }
};

static_assert(!std::is_copy_constructible_v<NetworkEpoch> && !std::is_move_constructible_v<NetworkEpoch>);
static_assert(!std::is_copy_assignable_v<NetworkEpoch> && !std::is_move_assignable_v<NetworkEpoch>);

/// A measure-only per-epoch instrument's form (the row type of step EP3's
/// kNetworkEpochObservers).  Every converted seam that returns void and has no kept or
/// output parameter has it.
using NetworkEpochObserver = void (*)(NetworkRun& run, const NetworkEpoch& ep);

/// A per-epoch instrument that also records events a later stage of the same epoch reads
/// (the recorder rows of kNetworkEpochObservers): the observer form with the events output.
using NetworkEpochRecorder = void (*)(NetworkRun& run, const NetworkEpoch& ep, EpochEvents& events);

} // namespace GnssProcessor
