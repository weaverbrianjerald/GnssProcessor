/**
 * @file Knobs.cpp
 * @brief @internal NetworkKnobs::snapshot: the run's configuration, read once into the
 *        const knob table of the network run context.
 *
 * One function, called by the NetworkRunContext constructor
 * (include/network/state/RunContext.hpp) and directly by unit tests.  Many assignments
 * combine knobs assigned above them, so the order of the lines matters.
 *
 * The run context's other functions are in src/core/network/state/ and network/carry/; each
 * declaration names its file, and include/network/state/RunContext.hpp lists the files.
 */

#include "network/state/RunContext.hpp"
#include "network/qc/PrefitCensus.hpp"   // parseDataClassMask (the prefit census class masks)
#include "network/qc/StationAsk.hpp"      // stationAskFormOf
#include "network/qc/StationQuestion.hpp"   // stationQuestionFormOf

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/StationOpenConfig.hpp"   // the earthquake response's keys
#include "config/StationWayBackConfig.hpp"   // the way back's keys
#include "config/StationReturnConfig.hpp"    // the return's three additions
#include "network/carry/CarryVce.hpp"       // NetworkCarryVce::parseComponents (the prior-residual families)
#include "network/solve/ClockFollow.hpp"    // clockFollowActs
#include "network/solve/ClockStepMove.hpp"  // clockStepMoveOffReason

#include <algorithm>

namespace GnssProcessor {

NetworkKnobs NetworkKnobs::snapshot(const GnssConfig& config_, const NetworkConfig& nc, double run_start_s) {
    NetworkKnobs k;
    k.q_clock = config_.getProcessNoise().sat_clock;
    k.q_pb = config_.getProcessNoise().sat_phase_bias;
    k.pb_q_classes = nc.sat_phase_bias_q_classes;
    k.pb_drift = nc.sat_phase_bias_drift;
    k.pb_drift_phase_std_m = config_.getDefaultMeasurementNoise().phase_std_m;
    k.q_cb = config_.getProcessNoise().sat_code_bias;
    k.ledger_reentry = config_.networkLedgerReentry();
    k.ledger_screens = config_.networkLedgerScreens();
    k.ledger_anchor  = config_.networkLedgerAnchor();
    k.pl_on = config_.networkPhaseLeveling();
    k.pl_q_amb = config_.networkPhaseLevelingQAmb();
    k.pl_warmup = config_.networkPhaseLevelingWarmupEpochs();
    k.pl_max_gap_s = config_.networkPhaseLevelingMaxGapS();
    k.pl_var_floor = config_.networkPhaseLevelingVarFloorM2();
    // Under the float_kf vehicle the station-wide jointly whitened local block is part of
    // the vehicle, not a knob: `buildLocalBlock` is the vehicle's definition of the fold.
    // pl_local_block is therefore the resolved predicate (local-block knob or vehicle), and
    // every downstream consumer (the PASS-B inject, the harvest's cross-covariance stash, the
    // run-end readout, the trace's `route`) follows the vehicle with no further branch.
    // The loader forces the local-block knob itself off under float_kf, so one switch
    // controls the fold.  The vehicle is read from the config, not from `k`: the amb_float_*
    // members are filled below, and reading them here would leave the block disarmed without
    // a warning.
    k.pl_blk_from_vehicle = config_.getNetworkConfig().ambiguity_vehicle
                            == NetworkAmbiguityVehicle::FloatKf;
    k.pl_local_block = config_.networkPhaseLevelingLocalBlock() || k.pl_blk_from_vehicle;
    // Ambiguity vehicle and its supporting knobs.  The joint block follows the vehicle
    // (above); the birth variance, the drop and the declared anchor S-transform each have
    // their own knob below.
    k.amb_float_kf = config_.getNetworkConfig().ambiguity_vehicle
                     == NetworkAmbiguityVehicle::FloatKf;
    k.amb_birth_var_floor = config_.getNetworkConfig().amb_float_birth_var_m2;
    // Drop decoupling at birth strength.  Gated on the vehicle here, so every downstream
    // site reads one bool and a knob set without float_kf resolves to false instead of
    // acting at some sites and not at others.
    k.amb_drop_decouple_always = k.amb_float_kf && config_.networkAmbFloatDropDecoupleAlways();
    // The loader has validated the phase-colour posture, so the knob is read as is.
    k.pc_on        = nc.phase_colour_state;
    k.pc_sigma_zen = nc.phase_colour_sigma_zen_m;
    k.pc_tau_s     = nc.phase_colour_tau_s;
    k.pc_floor_deg = nc.phase_colour_elev_floor_deg;
    k.pc_max_gap_s = nc.phase_colour_max_gap_s;
    k.pc_trace     = nc.phase_colour_state && nc.trace_phase_colour;
    k.tgrad_on     = nc.estimate_tropo_gradients;
    k.tgrad_prior_sigma_m = nc.tropo_gradient_prior_sigma_m;
    k.amb_if_trace = nc.trace_amb_if;
    // Variance floor applied at the drop only; resolves to 0 off the vehicle.
    k.amb_drop_var_floor  = k.amb_float_kf
                                ? config_.getNetworkConfig().amb_float_drop_var_m2 : 0.0;
    k.amb_drop_jump_k     = k.amb_float_kf ? nc.amb_float_drop_jump_k : 0.0;
    k.amb_drop_jump_by_signal = k.amb_drop_jump_k > 0.0 && nc.amb_float_drop_jump_by_signal;
    k.amb_drop_gap_cover  = k.amb_float_kf ? nc.amb_float_drop_gap_cover : NetworkAmbGapCover::Off;
    k.amb_drop_declared_var = k.amb_float_kf ? nc.amb_float_drop_declared_var_m2 : 0.0;
    // The drop floor's warm-up gate has no meaning without the floor, so it
    // resolves to 0 when the floor is off; a site reads the pair as "floor, from epoch N".
    k.amb_drop_floor_after_ep =
        (k.amb_drop_var_floor > 0.0)
            ? config_.getNetworkConfig().amb_float_drop_floor_after_ep : 0;
    k.amb_float_declared_handover = config_.getNetworkConfig().amb_float_declared_handover;
    // Held S-basis.  The loader already interlocks it with float_kf and
    // phase_datum_prioritized; the vehicle test is repeated here so that a later loader
    // edit cannot arm it on the level vehicle through this path.
    k.pd_held_basis = config_.networkPhaseDatumHeldBasis()
                      && config_.getNetworkConfig().ambiguity_vehicle
                             == NetworkAmbiguityVehicle::FloatKf;
    k.pd_held_cold_release = k.pd_held_basis && config_.networkPhaseDatumHeldColdRelease();
    k.pd_held_mark_cold    = k.pd_held_basis && config_.networkPhaseDatumHeldMarkCold();
    k.pa_min_age_ep    = config_.networkPhaseAnchorMinAgeEp();
    k.pa_flag_quiet_ep = config_.networkPhaseAnchorFlagQuietEp();
    k.trace_amb_state = config_.getNetworkConfig().trace_amb_state;
    k.trace_amb_state_every =
        std::max(1, config_.getNetworkConfig().trace_amb_state_every);
    k.pb_var_floor = config_.networkSharedCarryVarFloorPbM2();
    k.cb_var_floor = config_.networkSharedCarryVarFloorCbM2();
    k.fullcov_on = config_.networkSharedCarryFullCov();
    k.carry_cpl_cond = config_.networkCarryConditionalCoupling();
    k.carry_cpl_tu = config_.networkCarryCouplingTimeUpdate();
    k.carry_cpl_exact = config_.networkCarryCouplingExactUpdate();   // loader guarantees tu + fullcov
    k.carry_cpl_exact_cross = config_.networkCarryCouplingExactCross();   // loader guarantees exact
    k.coupling_absent = config_.getNetworkConfig().coupling_absent_update;   // loader guarantees exact
    k.trace_station_return = config_.getNetworkConfig().trace_station_return;
    // The loader guarantees fullcov and the pin datum.  Clocks that follow their steps use the same term for what is left of the
    // reference clock's motion (network/solve/ClockFollow.hpp).
    k.pfq_model = config_.networkClockPivotFrameQ();
    k.pfq_on    = k.pfq_model || clockFollowActs(nc.clock_anchor_follow);
    k.carry_cpl_clone = config_.networkCarryCouplingClockClone();   // loader guarantees exact + fullcov
    k.carry_cpl_shx   = config_.networkCarryCouplingSharedHistory();       // loader guarantees carry_cpl_clone
    k.shx_rank        = config_.networkCarryCouplingSharedHistoryRank();   // loader guarantees [1, 8]
    k.carry_cpl_bclone = config_.networkCarryCouplingBiasClone();       // loader guarantees carry_cpl_clone
    k.carry_cpl_dclone = config_.networkCarryCouplingDepartedClone();   // loader guarantees carry_cpl_clone
    k.clm_on    = config_.networkClockLevelMonitor();      // clock-level monitor (trace class)
    k.clm_raise = config_.networkClockLevelBoundRaise();   // clock-level raise; loader guarantees clm_on
    k.clm_innov_window_ep = config_.networkClockLevelInnovWindowEp();
    k.pv_on        = config_.networkPhaseVisibleMonitor();     // phase-visible monitor (trace class)
    k.nbp_on       = config_.networkAprioriBrdcClock();        // broadcast clock a priori (fingerprinted in SnapshotFingerprint.cpp)
    k.apriori_track_on = config_.networkAprioriBrdcClock()
                      && config_.networkAprioriClockTrack();      // the tracked broadcast a priori (fingerprinted)
    k.apriori_track_pc_hold = k.apriori_track_on
                           && config_.networkAprioriClockTrackPhaseClockHold();   // loader guarantees the phase-clock hold
    k.phase_frame_hold    = config_.networkEmitPhaseFrameHold();      // the phase-visible clock's held frame (outputs only)
    k.phase_frame_leash_m = config_.networkPhaseFrameLeashM();
    k.phase_frame_level_vote = config_.networkPhaseFrameHoldLevelVote();   // the frame's vote in the hold's level
    k.phase_frame_quorum  = config_.networkPhaseFrameQuorum();        // the share of the constellation its plain vote needs
    k.pv_window_ep = config_.networkPhaseVisibleWindowEp();
    k.clm_restore_credit_ep = config_.networkClockLevelRestoreCreditEp();
    k.clm_restore_raise = config_.networkClockLevelRestoreRaise();       // loader guarantees clm_on
    k.carry_cpl_gauge  = config_.networkCarryCouplingGaugeProject();
    k.carry_cpl_reinit = config_.networkCarryCouplingReinitSources();
    k.zwd_on = config_.networkCarryZwd();
    k.zwd_in_block = config_.networkCarryZwdInBlock();  // ZWD in the local block; loader guarantees zwd_on + pl_local_block
    k.zwd_q = config_.networkZwdCarryQ();
    k.zwd_seam_on = config_.networkZwdSeamReseed();
    k.zwd_seam_epochs = config_.networkZwdSeamReseedEpochs();
    k.zwd_seam_q = config_.networkZwdSeamReseedQ();
    k.resume_frame_restore   = config_.networkResumeFrameRestore();      // frame state
    k.resume_coupling_restore = config_.networkResumeCouplingRestore();  // coupling rows
    k.resume_datum_restore   = config_.networkResumeDatumRestore();      // datum tree
    k.resume_emit_restore    = config_.networkResumeEmitRestore();       // emit engines
    k.resume_hold_restore    = config_.networkResumeHoldRestore();       // the phase-bias hold
    k.resume_chain_restore   = config_.networkResumeChainRestore();      // the chain memory section
    k.resume_station_memory_restore = config_.networkResumeStationMemoryRestore();   // the station memory section
    k.resume_park_restore    = config_.networkResumeParkRestore();       // the parked carries (DP lines)
    k.resume_station_restore = config_.networkResumeStationRestore();    // station layer
    k.resume_station_rxcb    = config_.networkResumeStationRestoreRxCb();
    k.resume_signal_canon_restore = config_.networkResumeSignalCanonRestore();  // signal latch
    k.resume_border_restore  = config_.networkResumeBorderRestore();     // border covariance
    k.resume_rxcb_lin_restore = config_.networkResumeRxCbLinRestore();   // rx-CB x_lin
    k.resume_pb_seam_mark    = config_.networkResumePbSeamMark();       // PB seam mark
    k.resume_slip_warmup_ep  = config_.networkResumeSlipWarmupEp();      // MW/LLI warm-up
    k.resume_d5_warmup_ep    = config_.networkResumeD5WarmupEp();        // warm-up of the fine-slip innovation gate
    k.readmit_seed_horizon_s = config_.networkReadmitSeedHorizonS();     // seed-first re-admission
    k.readmit_marg_ep        = config_.networkReadmitCouplingMargEp();   // block/row re-coupling edge
    k.readmit_seed_cb        = config_.networkReadmitSeedCodeBias();     // seed the code biases too (or clock only)
    k.readmit_seed_mirrors   = config_.networkReadmitSeedMirrors();      // monitor and census take a folded seed
    k.second_band_admission  = config_.networkSecondBandAdmission();     // a constellation enters a station on two modelled bands only
    k.second_band_scope      = config_.networkSecondBandScope();         // what the rule tests: the constellation or each satellite
    k.second_band_min_sats   = config_.networkSecondBandMinSats();       // station scope threshold
    // Z-row capture is unconditional: a run with a snapshot path records and harvests the
    // per-station ZWD posterior, so every snapshot carries Z rows.  The capture is read-only
    // with respect to the solve (no inject).
    k.zwd_capture = !nc.state_snapshot_path.empty();
    // Slant iono in the local block; loader guarantees phase_leveling + pl_local_block +
    // carry_cpl_cond and !carry_invariant.
    k.iono_blk = config_.networkCarryIonoInBlock();
    k.iono_blk_q_m2 = config_.networkCarryIonoInBlockQM2();
    k.iono_blk_max_gap_s = config_.networkCarryIonoInBlockMaxGapS();
    // Receiver clock in the local block; loader guarantees phase_leveling + pl_local_block +
    // carry_cpl_cond, !carry_invariant, and a non-negative variance ladder.
    k.rxclk_blk        = config_.networkCarryRxClockInBlock();
    k.rxclk_q_m2       = config_.networkCarryRxClockQM2();
    k.rxclk_max_gap_s  = config_.networkCarryRxClockMaxGapS();
    k.rxclk_rate_var0  = config_.networkCarryRxClockRateVar0();
    k.rxclk_rate_q     = config_.networkCarryRxClockRateQ();
    k.rxclk_jump_k     = config_.networkCarryRxClockJumpK();
    k.rxclk_isb        = config_.networkCarryRxClockIsb();
    k.rx_cb_on = config_.networkCarryRxCodeBias();   // loader guarantees code_datum_time_linked
    k.rxcb_blk = config_.networkCarryRxCodeBiasInBlock();   // rx-CB in the local block; loader guarantees rx_cb_on + coupling + a local block
    // The live block predicates and the free-epoch consult, resolved once here for
    // networkPassB_ and the harvest.
    k.pl_blk_on       = k.pl_local_block && k.carry_cpl_cond;
    k.zwd_blk_on      = k.zwd_in_block && k.pl_blk_on;
    // The covariance identity reads the station block and the exact update's epoch.
    k.trace_cov_identity = nc.trace_covariance_identity && k.carry_cpl_exact && k.pl_blk_on;
    // The wet delay's event response belongs to the float vehicle's in-block route; the F3
    // lineage of the level vehicle keeps its behaviour.
    k.zwd_event_on    = k.zwd_blk_on && k.amb_float_kf;
    k.zwd_event_inflate_m = k.zwd_event_on ? nc.zwd_event_inflate_m : 0.0;
    k.zwd_birth_sigma_m = nc.zwd_birth_prior_sigma_m;
    k.zwd_birth_mean_m  = nc.zwd_birth_prior_mean_m;
    k.zwd_clim_alarm_m  = nc.zwd_climatology_alarm_m;
    // The station position prior rides the station block only (the loader refuses it without one).
    k.pos_prior_on  = nc.station_position_prior && k.pl_blk_on;
    k.pos_sigma_h_m = k.pos_prior_on ? nc.station_position_sigma_h_m : 0.0;
    k.pos_sigma_u_m = k.pos_prior_on ? nc.station_position_sigma_u_m : 0.0;
    k.pos_q_h       = k.pos_prior_on ? nc.station_position_q_h_m2_s : 0.0;
    k.pos_q_u       = k.pos_prior_on ? nc.station_position_q_u_m2_s : 0.0;
    k.pos_frame_nnt = k.pos_prior_on && nc.station_position_frame == "rate_nnt";
    if (k.pos_prior_on) k.pos_sigma_by_station = nc.station_position_sigma_by_station;
    k.pos_run_start_s = k.pos_prior_on ? run_start_s : -1.0;   // the week of the entries' start times
    k.iono_blk_on     = k.iono_blk && k.pl_blk_on;
    k.rxclk_blk_on    = k.rxclk_blk && k.pl_blk_on;
    k.rxcb_blk_on     = k.rxcb_blk && k.pl_blk_on && k.rx_cb_on;
    k.relevel_free_on = config_.networkCycleSlipRelevelFreeEpoch();
    k.rx_cb_datum = config_.networkRxCodeBiasDatum();
    k.rx_cb_datum_sigma = config_.networkRxCodeBiasDatumSigmaM();
    k.rx_gf_datum = k.rx_cb_datum ? config_.networkRxGfDatum() : NetworkRxGfDatum::PriorRefold;
    k.sta_prior_pre_pd = config_.getNetworkConfig().station_prior_before_pd;
    k.single_band_park = config_.getNetworkConfig().station_single_band_park;
    k.entry_cold = config_.getNetworkConfig().station_entry_cold;
    k.stop_windup_walk = config_.getNetworkConfig().stop_windup_walk;
    k.station_verdict = config_.getNetworkConfig().station_verdict;
    k.station_verdict_return = config_.getNetworkConfig().station_verdict_return;
    k.station_verdict_fraction = config_.getNetworkConfig().station_verdict_fraction;
    k.station_verdict_fraction_windows = config_.getNetworkConfig().station_verdict_fraction_windows;
    k.station_verdict_pull = config_.getNetworkConfig().station_verdict_pull;
    k.station_verdict_variance = config_.getNetworkConfig().station_verdict_variance;
    k.station_ask = stationAskFormOf(config_.getNetworkConfig().station_verdict_ask).value_or(StationAskForm::Off);
    // The question the return's proof answers shares the count, the giving back and the first link's test, by system.
    k.station_question = stationQuestionFormOf(config_.getNetworkConfig().station_verdict_question).value_or(StationQuestionForm::Off);
    if (k.station_question != StationQuestionForm::Off) k.station_ask = StationAskForm::BySystem;
    k.question_roles = k.station_question == StationQuestionForm::Off || config_.getNetworkConfig().station_verdict_question_roles;
    if (const auto& wb = config_.getNetworkConfig().station_way_back; wb && wb->armed()) {
        k.station_way_back = true;
        k.way_back_retry_s = wb->retry_s;
        k.way_back_every_s = wb->every_s;
        k.station_command_path = wb->commands;
    }
    if (const auto& sr = config_.getNetworkConfig().station_return; sr && k.station_verdict_return) {
        k.station_up_check = sr->up_check;
        k.station_up_bar_m = sr->up_bar_m;
        k.proof_extend_s   = sr->extend_s;
        k.station_place_test = sr->place_test;
    }
    {
        // The earthquake response opens positions the prior carries (the loader refuses it without the prior).
        const auto& so = config_.getNetworkConfig().station_open;
        if (so) {   // the misfit test and its level, with the response off too
            k.open_move_false_per_day = so->move_false_per_day;
            k.station_misfit_test = so->misfit_test;
        }
        k.station_open = so && so->armed() && k.pos_prior_on;
        if (k.station_open) {
            k.open_group_min   = so->group_min;
            k.open_prom_bar    = so->prominence_bar;
            k.open_screen_bar  = so->screen_bar;
            k.open_b_epochs    = so->route_b_epochs;
            k.open_sigma_h_m   = so->sigma_h_m;
            k.open_sigma_u_m   = so->sigma_u_m;
            k.open_frame_floor = so->frame_floor;
            k.open_c_since_event = so->route_c_since_event;
            k.open_c_scale = so->route_c_scale;
            k.open_move = so->move;
            k.open_move_block = so->move && so->move_block;
            k.open_move_field = so->move && so->move_field;
            k.open_field_place = k.open_move_field && so->field_place;
            k.open_place_share = so->field_place_share;
            k.open_place_sigmas = so->field_place_sigmas;
            for (const double minutes : so->field_place_judge_min) k.open_place_judge_s.push_back(60.0 * minutes);
            k.open_place_judge_margin = so->field_place_judge_margin;
            k.open_place_hold_one = so->field_place_hold_one;
        }
    }
    k.rx_cb_q = config_.networkRxCbCarryQ();
    k.rx_ebd_q = config_.networkRxExtraBandDelayQ();
    k.carry_vce = config_.networkCarryVce();
    k.vce_apply_on = config_.networkCarryVceApply();   // VCE apply; loader guarantees carry_vce
    k.ura_on = config_.networkEmitUra();
    k.ura_alpha = config_.networkUraEwmaAlpha();
    k.ura_retro = config_.networkUraRetroBump();
    k.mark_refsat_reset_disc = config_.networkMarkRefsatResetDisc();
    k.ura_refloat_inflate = config_.networkUraRefloatInflate();
    k.retro_feed = k.ura_retro || k.ura_refloat_inflate > 1.0;   // the retro-bump / URA-inflate feed
    k.raim_on = config_.networkRaim();
    k.raim_k = config_.networkRaimKSigma();
    k.raim_s0_floor = config_.networkRaimSigma0Floor();
    k.raim_min_sta = config_.networkRaimMinStations();
    k.raim_arc_persist = config_.networkRaimArcPersistEpochs();
    k.raim_maturity_gate = config_.networkRaimRefloatMaturityGate();
    k.raim_maturity_epochs = config_.networkRaimRefloatMaturityEpochs();
    k.raim_withhold = config_.networkRaimWithholdSigma0();
    k.wh_escalate = config_.networkRaimWithholdAdaptEscalate();
    k.wh_free_erase = config_.networkRaimWithholdFreeErase();
    k.raim_redun = config_.networkRaimRedundancyNormalize();
    k.raim_redun_trace = config_.getNetworkConfig().trace_raim_redundancy;
    k.staf_on = config_.networkRaimStationFactor();
    k.staf_tau_s = config_.networkRaimStationFactorTauS();
    k.staf_ratio = config_.networkRaimStationFactorRatio();
    k.rate_hygiene = config_.networkRaimRateHygiene();
    k.lvlauth_on = config_.networkLevelAuthorityCsgf();
    k.lvlauth_min_n = config_.networkLevelAuthorityMinN();
    k.lvlauth_min_los = config_.networkLevelAuthorityMinLos();
    k.lvlauth_los_dump = config_.networkLevelAuthorityLosDump();
    k.clk_mon_on = config_.networkClockMonitor();
    k.clk_mon_abs = config_.networkClockMonitorAbsMaxM();
    k.clk_mon_jump = config_.networkClockMonitorJumpMaxM();
    k.clk_mon_couple = k.clk_mon_on && config_.networkClockMonitorCoupleRaim();
    k.clk_mon_reinit_sig = config_.networkClockMonitorReinitSigmaM();
    k.clk_mon_reinit_var = k.clk_mon_reinit_sig * k.clk_mon_reinit_sig;
    k.pivot_vr_signal = config_.networkPivotVanishReturnSignal();
    k.emit_clock_disc = config_.networkEmitClockDisc();
    k.sticky_pivot = config_.networkStickyPivot();
    k.clock_sum_to_zero = config_.networkClockDatumSumToZero();
    k.clock_brdc_anchored = config_.networkClockDatumBroadcastAnchored();
    k.cb_time_linked = config_.networkCodeDatumTimeLinked();
    k.scoped_handover = config_.networkScopedHandoverResponse();
    k.handover_stransform = config_.networkHandoverStransform();
    k.handover_stransform_before_rows = config_.networkHandoverStransformBeforeRows();
    k.handover_stransform_dense = config_.networkHandoverStransformDense();
    k.rebase_complete = config_.networkCarryRebaseComplete();
    k.emit_gen_time = config_.networkEmitGenerationTime();
    k.emit_gen_id = config_.networkEmitGenerationId();
    k.ser_disc_ctrs = config_.networkSerializeDiscCounters();
    k.contract_rebroadcast_s = config_.networkContractRebroadcastS();
    k.clk_runaway_on = config_.networkClockRunawayCheck();
    k.clk_runaway_mag = config_.networkClockRunawayMagM();
    k.clk_runaway_rate = config_.networkClockRunawayRateMps();
    k.perconst_on = config_.networkPerConstWithhold();
    k.perconst_min_rows = config_.networkPerConstWithholdMinRows();
    k.emit_epoch_status = config_.networkEmitEpochStatusRecord();
    k.emit_link_iono = config_.getNetworkConfig().emit_link_iono;
    k.emit_zwd = config_.getNetworkConfig().emit_zwd;
    // Clock emission re-base knobs.  The engine (NetworkEmitEngines::clk_rebase) holds
    // per-satellite baselines and frame accumulators that outlive the epoch, and the run
    // setup configures it from these knobs (Run.cpp).
    k.clk_frame_hold = config_.networkEmitClockFrameHold();
    k.clk_jump_test  = config_.networkClockDiscJumpTest();
    // Emit-side phase-bias hold.  The held values and generations live in the entity
    // tables (ctx.entities) because they outlive the epoch; these are the knobs the
    // networkPbHold seam reads.
    k.emit_pb_hold           = config_.getNetworkConfig().emit_pb_hold;
    k.emit_pb_hold_max_gap_s = config_.getNetworkConfig().emit_pb_hold_max_gap_s;
    k.emit_pb_hold_trip_gen  = config_.getNetworkConfig().emit_pb_hold_trip_generation
                               && config_.getNetworkConfig().emit_pb_hold;
    k.emit_pb_hold_trip_clock_event_only = config_.getNetworkConfig().emit_pb_hold_trip_trigger
                                           == NetworkPbHoldTripTrigger::ClockEvent;
    k.emit_pb_hold_phase_clock = config_.getNetworkConfig().emit_pb_hold_phase_clock;
    k.emit_pb_hold_smoothed    = config_.getNetworkConfig().emit_pb_hold_smoothed;
    // Guarded temporal clock anchor.  `cta_on` is resolved against the clock_model
    // interlock here, so every downstream site reads one predicate.  Under the two-state
    // oscillator the clock is never stashed to the shared-parameter carry, so the anchor has nothing to
    // fold and reads as off (the loader reports an error on the combination).
    k.clk_model_on = config_.networkClockModel();
    k.cta_on             = config_.networkClockTemporalAnchor() && !k.clk_model_on;
    k.cta_datum_keep     = config_.networkClockAnchorDatumKeep() && k.cta_on;
    k.cta_step_move      = clockStepMoveOffReason(config_) == nullptr;
    k.clock_follow       = nc.clock_anchor_follow;
    if (k.clock_follow != ClockFollowForm::Off && !k.cta_step_move)
        throw std::runtime_error(std::string("network.clock_anchor_follow cannot act in this run: ") + clockStepMoveOffReason(config_));
    k.cta_q              = config_.networkClockAnchorQ();
    if (k.cta_on) k.cta_q_classes = nc.clock_anchor_q_classes;
    k.cta_var_floor      = config_.networkClockAnchorVarFloorM2();
    k.cta_max_gap_s      = config_.networkClockAnchorMaxGapS();
    k.cta_age_from_stash = config_.networkClockAnchorAgeFromStash() && k.cta_on;
    k.cta_k              = config_.networkClockAnchorK();
    k.cta_abs_m          = config_.networkClockAnchorAbsM();
    k.cta_sigma_floor_m  = config_.networkClockAnchorSigmaFloorM();
    k.cta_space          = config_.networkClockAnchorGuardSpace();
    k.cta_phi_floor_m    = config_.networkClockAnchorPhaseSigmaFloorM();
    k.cta_clock_k        = (k.cta_on && k.cta_space == 2) ? config_.networkClockAnchorClockK() : 0.0;
    k.cta_recouple_ep   = config_.networkClockAnchorRecoupleEpochs();
    k.cta_mark           = config_.networkClockAnchorMark();
    k.cta_resolve        = config_.networkClockAnchorResolve();
    k.cta_defer_coupled  = config_.networkClockAnchorDeferCoupled() && k.cta_resolve;
    k.cta_gauge_free     = config_.networkClockAnchorGaugeFree();
    // Broadcast satellite health on the network path.
    k.sat_health         = config_.networkSatHealth();
    // Clock pivot election by predicted station coverage.
    k.pivot_election           = config_.networkPivotElection();
    k.pivot_election_horizon_s = config_.networkPivotElectionHorizonS();
    k.pivot_election_step_s    = config_.networkPivotElectionStepS();
    // Gauge-free carry downdate: one resolved predicate that every fold, withdraw and
    // replay site reads.  It removes the datum's own direction from the carried
    // information, and is armed through `clock_anchor_gauge_free` with the temporal clock
    // anchor on.
    //
    // It is a single resolved field, not a predicate re-derived per site, because fold and
    // withdraw have to agree: the withdraw subtracts what the fold added, and a fold that
    // downdated paired with a withdraw that did not leaves a residue −ΛU(UᵀΛU)⁻¹UᵀΛ, which
    // is negative semidefinite.  The reduced normals then lose PSD along the gauge, and the
    // constrained solve either throws on its pivot guard (the epoch is skipped, every
    // epoch) or factorizes a saddle and returns a wrong x_s without an error.
    k.carry_gauge_free   = k.cta_on && k.cta_gauge_free;
    // The denominator of the anchor guard and its census is resolved here, once,
    // for the same reason `cta_on` resolves its interlock here: the guard and the
    // census have to standardize identically, or the census stops being a cross-check on
    // the guard, and a mapping derived separately at two call sites can drift apart.
    // `auto` follows the fold, which is the behavior before this knob existed, so `auto`
    // is byte-identical to it.
    {
        const auto stat = config_.networkClockAnchorGaugeFreeStat();
        k.cta_stat_proj_post  = (stat == NetworkClockAnchorStat::Post)
                             || (stat == NetworkClockAnchorStat::Proj)
                             // `auto` follows the gauge-free knob (with cta_on false the
                             // census still reads the same predicate, bit for bit).
                             || (stat == NetworkClockAnchorStat::Auto && k.cta_gauge_free);
        k.cta_stat_proj_prior = (stat == NetworkClockAnchorStat::Proj);
    }
    k.clk_model_q1 = config_.networkClockModelQ1();
    k.clk_model_q2 = config_.networkClockModelQ2();
    k.clk_model_k = config_.networkClockModelKSigma();
    k.clk_model_r = config_.networkClockModelMeasStdM() * config_.networkClockModelMeasStdM();
    k.clk_model_max_gap = config_.networkClockModelMaxGapS();
    k.start_offset_s = config_.networkStartOffsetHours() * 3600.0;
    k.trace_flag_rates = nc.trace_flag_rates;
    k.phase_datum_eq34 = config_.networkPhaseDatumEq34();
    k.carry_invariant = k.phase_datum_eq34 && config_.networkCarryInvariant();
    k.carry_invariant_pd_safe = k.carry_invariant && config_.networkCarryInvariantPdSafe();
    k.carry_aware_covariance = k.carry_invariant && config_.networkCarryAwareCovariance();
    // The search's suspect-corner mask has nothing to mask without the search.
    k.ar_suspect_epochs = nc.ambiguity_resolution.enable
                              ? std::max(0, nc.ambiguity_resolution.suspect_epochs) : 0;
    // RAIM pool re-host (network.raim_carry_invariant).  Resolved here, beside the other
    // carry_invariant-derived knobs rather than with the raim_* family, so that one bool
    // tells all three consumers whether the re-hosted census is live: the driver's
    // call-site gate, the assembly's census fill and the seam's pool selector.  They
    // cannot then disagree about whether qc_amb exists.
    //
    // The k.carry_invariant conjunct also includes phase_datum_eq34 (above).  That is
    // defensive redundancy, not a live discriminator: carry_invariant without eq34 is a
    // load error (the loader's "network.carry_invariant requires network.phase_datum_eq34"
    // check in GnssConfigLoadNetwork.cpp returns false), so no config that could exercise
    // the difference reaches this line.  It is kept because it matches how
    // carry_invariant_pd_safe and carry_aware_covariance resolve, and it stays correct if
    // that requirement is relaxed.
    k.raim_ci_on = k.raim_on && k.carry_invariant && config_.networkRaimCarryInvariant();
    // Gross line-of-sight screen.  Resolved
    // once here so the driver, the assembly, the seam and the teardown read one bool.  It has no interlock: the
    // screen owns its residual walk and its state, so it runs with no other tier armed, which matters because the
    // RAIM pools admit no code row (network.raim_we_code_iono and raim_postfit_code test them within the epoch).
    k.gl_on      = config_.getNetworkConfig().gross_los_screen;
    k.gl_deweight = k.gl_on ? config_.getNetworkConfig().gross_los_deweight : 1.0;
    // Satellite stand-down, gated on gl_on here so every downstream site
    // reads one bool.  The satellite rule sets the scope of the gross-LOS rule (it tallies
    // the same over-bar verdicts), so it has no meaning without the screen.
    k.gl2_on = k.gl_on && config_.getNetworkConfig().gross_los_sat_standdown;
    // The sub-rules, each gated on the screen for the same reason as the satellite
    // stand-down (the emit edges through the emit exclusion).
    k.gl_min_rows_available = k.gl_on
        && config_.getNetworkConfig().gross_los_min_rows_rule
               == NetworkGrossLosMinRowsRule::Available;
    k.gl_bound         = k.gl_on && config_.getNetworkConfig().gross_los_bound;
    k.gl_emit_exclude  = k.gl_on && config_.getNetworkConfig().gross_los_emit_exclude;
    k.gl_emit_edges    = k.gl_emit_exclude && config_.getNetworkConfig().gross_los_emit_edges;
    k.gl_tested_edges  = k.gl_on && config_.getNetworkConfig().gross_los_tested_edges;
    k.gl_station_tier  = k.gl_on && config_.getNetworkConfig().gross_los_station_tier;
    // The cold response, gated on the screen and refused under the hold (the hold would
    // keep the faulted level the cold response erases).  Not fingerprinted, like the
    // screen's other knobs.
    k.gl_cold_bound_m  = (k.gl_on && !k.gl_bound) ? config_.networkGrossLosColdBoundM() : 0.0;
    // The prior channel: the carried-prior rows tested on their own channel.
    // ANDed with raim_on (the loader already guarantees it and raim_attribution).
    k.raim_prior_channel = k.raim_on && config_.networkRaimPriorChannel();
    // The RAIM pools restricted to observation phase rows: by their own key, or by the prior
    // channel, which takes the carried-prior rows out of the pools.  ANDed with raim_on
    // (the loader already guarantees it), so both pool walks and the run-end lines read
    // one bool.  Not appended to the snapshot fingerprint (SnapshotFingerprint.cpp): a QC knob, like raim_*.
    k.raim_pool_data_rows_only =
        k.raim_on && (config_.networkRaimPoolDataRowsOnly() || k.raim_prior_channel);
    k.eq34_rpb_prior_sigma = config_.networkPhaseDatumEq34RpbPriorSigmaM();
    k.eq34_rpb_prior_w = (k.phase_datum_eq34 && k.eq34_rpb_prior_sigma > 0.0) ? 1.0 / (k.eq34_rpb_prior_sigma * k.eq34_rpb_prior_sigma) : 0.0;
    k.eq34_rpb_q = (k.phase_datum_eq34 && !k.carry_invariant) ? config_.networkPhaseDatumEq34RpbQ() : 0.0;
    // Birth-only needs both the floor and the time link it hands the bias over to.
    k.eq34_rpb_birth_only = k.eq34_rpb_prior_w > 0.0 && k.eq34_rpb_q > 0.0
                         && config_.networkPhaseDatumEq34RpbPriorBirthOnly();
    // The receiver phase bias inside the station block: the key, the live block predicate and
    // a carried bias (the chain with a positive q).
    k.rpb_blk    = config_.networkPhaseDatumEq34RpbInBlock();
    k.rpb_blk_on = k.rpb_blk && k.pl_blk_on && k.eq34_rpb_q > 0.0;
    k.eq34_shift_on = k.phase_datum_eq34 && config_.networkPhaseDatumEq34CarryShift() && !k.carry_invariant;
    k.eq34_longevity = k.phase_datum_eq34 && config_.networkPhaseDatumEq34LongevityElection();
    k.eq34_highest_first = k.phase_datum_eq34 && config_.networkPhaseDatumEq34HighestFirst();
    k.eq34_extend_only = k.phase_datum_eq34 && config_.networkPhaseDatumEq34ExtendOnly();
    k.eq34_slip_aware = k.phase_datum_eq34 && config_.networkPhaseDatumEq34SlipAwareElection();
    k.eq34_pair_family = k.phase_datum_eq34 && config_.networkPhaseDatumEq34PairFamily();
    k.eq34_row_kept = k.phase_datum_eq34 && config_.networkPhaseDatumEq34EventRowArmed("kept");
    k.eq34_row_returning = k.phase_datum_eq34 && config_.networkPhaseDatumEq34EventRowArmed("returning");
    k.eq34_row_rehost = k.phase_datum_eq34 && config_.networkPhaseDatumEq34EventRowArmed("rehost");
    k.eq34_row_root = k.phase_datum_eq34 && config_.networkPhaseDatumEq34EventRowArmed("root");
    k.eq34_row_slip = k.phase_datum_eq34 && config_.networkPhaseDatumEq34EventRowArmed("slip");
    k.eq34_row_merge_split = k.phase_datum_eq34 && config_.networkPhaseDatumEq34EventRowArmed("merge_split");
    k.eq34_seed_round = k.phase_datum_eq34 && config_.networkPhaseDatumEq34SeedRound();
    k.eq34_seed_round_rehost = k.eq34_seed_round
                            && config_.networkPhaseDatumEq34SeedRoundRehostFrame();
    k.trace_chain_datum = k.phase_datum_eq34 && nc.trace_chain_datum;
    k.trace_rpb_states  = k.phase_datum_eq34 && nc.trace_rpb_states;
    k.trace_pb_prehold  = nc.trace_pb_prehold;
    k.trace_windup_arcs = nc.trace_windup_arcs;
    k.trace_fast_solve = nc.trace_fast_solve;
    k.trace_hand_over = nc.trace_solve_hand_over;
    k.phase_datum_prioritized = config_.networkPhaseDatumPrioritized() || k.phase_datum_eq34;
    // Resolved once for the run: the datum-station slip path exists only under the legacy pivot datum.  A
    // no-pivot datum runs the slip loops from i_lo = 0, and station 0 has detectors of its own there: always under
    // the prioritized datum, under the eq34 chain only with network.cycle_slip.unpinned_station_detectors.
    k.datum_station_detect = config_.networkCycleSlipDatumStationDetect()
                             && !k.phase_datum_prioritized;
    // eq34 reattach hygiene.  The loader already disarms every increment outside an
    // anchored election; `anchored` here is a second guard, so a hand-built
    // NetworkConfig (tests) cannot arm the seam on a datum that elects no anchor.
    {
        const bool anchored = k.phase_datum_prioritized;
        k.eq34_min_arc_ep    = anchored ? std::max(0, nc.eq34_anchor_min_arc_ep) : 0;
        k.prior_realization_max_gap_s = nc.eq34_prior_realization_max_gap_s;
        k.pin_bridge_on      = anchored && nc.phase_datum_time_linked
                               && nc.phase_datum_bridge_sigma_m > 0.0
                               && nc.phase_datum_bridge_max_ep >= 1;
        k.pin_bridge_sigma   = k.pin_bridge_on ? nc.phase_datum_bridge_sigma_m : 0.0;
        k.pin_bridge_info    = k.pin_bridge_on
                               ? 1.0 / (k.pin_bridge_sigma * k.pin_bridge_sigma) : 0.0;
        k.pin_bridge_max_ep  = k.pin_bridge_on ? nc.phase_datum_bridge_max_ep : 0;
        // The pair family and the pin bridge exclude each other (the loader gives the family up
        // under the bridge): a configuration built by hand that has both reads as the bridge, as the
        // loader would have it, because a bridged satellite cannot be rooted in a tree shared by
        // two bands.
        if (k.pin_bridge_on) k.eq34_pair_family = false;
        // The configured pair families (network.phase_datum_eq34_family_pairs), by constellation, each pair in
        // signal-string order; empty unless the pair family is on.
        if (k.eq34_pair_family)
            for (const std::string& e : config_.networkPhaseDatumEq34FamilyPairs()) {
                std::string a = e.substr(2, 3), b = e.substr(6, 3);
                if (b < a) std::swap(a, b);
                k.eq34_family_pairs[systemFromLetter(e[0])].emplace_back(a, b);
            }
        const bool ramp_on   = anchored && nc.eq34_fresh_pin_sigma_scale > 1.0
                               && nc.eq34_fresh_pin_ramp_ep > 0;
        k.fresh_pin_scale    = ramp_on ? nc.eq34_fresh_pin_sigma_scale : 1.0;
        k.fresh_pin_ramp_ep  = ramp_on ? nc.eq34_fresh_pin_ramp_ep : 0;
        k.anchor_hygiene_on  = k.eq34_min_arc_ep > 0 || k.pin_bridge_on || ramp_on;
        // Two-edge continuous handover.  Resolved here, inside `anchored`, because it
        // applies only where an anchor pin exists to hand over.  `!phase_datum_eq34`
        // narrows it further: the chain datum owns its pin-target policy (pin-round /
        // seed-round), and the two would compete for the same target.  The loader already
        // disarms both cases; this is the same second guard as the block above, so a
        // hand-built NetworkConfig in a test cannot arm it on the wrong election.
        k.pd_handover_continuous = anchored && !k.phase_datum_eq34
                                   && config_.networkPhaseDatumHandoverContinuous();
        k.pd_handover_max_var = k.pd_handover_continuous
                                ? config_.networkPhaseDatumHandoverMaxVarM2() : 0.0;
        k.pd_handover_max_var_ratio = k.pd_handover_continuous
                                ? config_.networkPhaseDatumHandoverMaxVarRatio() : 0.0;
        // PHASE_ANCHOR carry re-reference, with the same placement and
        // the same second guard as the handover knob above: it applies only where an
        // anchor pin exists to hand over, and the eq34 chain has its own eq34_reref carry
        // hygiene.
        k.pa_carry_reref = anchored && !k.phase_datum_eq34
                           && config_.networkPhaseAnchorCarryReref();
        // The anchor-level hold: a row beside the anchor election's pins, so it
        // exists only where that election runs.  The loader refuses it elsewhere; this is
        // the same second guard as the handover knob above.
        k.pd_anchor_level_hold = anchored && !k.phase_datum_eq34
                                 && config_.networkPhaseDatumAnchorLevelHold();
        k.pd_anchor_level_hold_all = k.pd_anchor_level_hold
                                     && config_.networkPhaseDatumAnchorLevelHoldAllStations();
        // Cold anchor fallback.  Resolved against
        // pd_handover_continuous, not against `anchored`, because the pass screens
        // candidates with the handover ledger's usability predicate; without the ledger
        // it has nothing to read and would elect by coverage rank, as it does when off.
        // The loader warns about that inert case; this is the second guard a hand-built
        // NetworkConfig (tests) needs.
        k.pd_candidacy_usable = k.pd_handover_continuous
                                && config_.networkPhaseDatumCandidacyUsable();
        k.pd_candidacy_min_age_ep = k.pd_candidacy_usable
                                ? config_.networkPhaseDatumCandidacyMinAgeEp() : 0;
        // Satellite clause, resolved with its parent so every site reads one
        // bool and an A/B against the parent alone changes a single knob.
        k.pd_candidacy_satellite = k.pd_candidacy_usable
                                && config_.networkPhaseDatumCandidacySatellite();
    }
    // S-basis completion (network.sbasis_complete).  Resolved here so that the
    // pb_level_prev harvest and the solve-glue block read one predicate.  The completion's
    // continuity targets reuse that harvest, because under carry_invariant the shared
    // PhaseBias carry is not in prev_carry.
    k.sbasis_complete_on  = config_.networkSbasisComplete();
    k.sbasis_complete_max = config_.networkSbasisCompleteMax();
    // Flicker/gap signal integrity.  The loader already disarms every action when the
    // census master is off; resolving them here as well is a second guard, so a
    // hand-built NetworkConfig (tests) cannot arm a demotion behind a classifier that
    // never runs.  `sig_withhold` covers both spellings of the withhold disposition (the
    // explicit bool and "scale <= 0"), so downstream sites read one field.
    {
        const auto& si = nc.signal_integrity;
        k.sig_integrity_on    = si.census;
        k.sig_withhold        = si.census && (si.withhold_instead
                                              || si.unvetted_sigma_scale <= 0.0);
        k.sig_unvetted_scale  = (si.census && !k.sig_withhold
                                 && si.unvetted_sigma_scale > 1.0)
                                ? si.unvetted_sigma_scale : 1.0;
        k.sig_revet_ep        = si.census ? std::max(0, si.revet_ep) : 0;
        k.sig_flicker_max_ep  = si.census ? std::max(0, si.flicker_max_ep) : 0;
        k.sig_refloat_regain  = si.census && si.refloat_on_regain;
        // The resume warm-up has an effect only when there is a demotion to apply.
        k.sig_resume_warmup   = si.census && si.resume_warmup_vet
                                && (k.sig_withhold || k.sig_unvetted_scale > 1.0);
    }
    // The SH-deviation carry: live when a co-estimated SH field
    // (network.estimate_iono_sh) has a positive correlation time.  Reading the flag stands
    // in for testing the SH model (setup.sh_model): setup builds the model exactly when
    // the flag is set, and a run whose setup fails never reaches the epoch loop or the run
    // end.
    {
        const GlobalVtecShConfig& shc = config_.getGlobalVtecShConfig();
        k.sh_dev_tau     = config_.estimateNetworkIonoSh() ? shc.rep_error_tau_s : 0.0;
        k.sh_dev_on      = k.sh_dev_tau > 0.0;
        k.sh_dev_demean  = k.sh_dev_on && shc.rep_error_demean;    // anti-ratchet de-mean
        k.sh_dev_d5_keep = k.sh_dev_on && shc.rep_error_d5_keep;   // erase-policy split
    }
    // Redundancy / testability census.  Nothing to resolve against the estimation
    // configuration: the census reads the solved system and writes counters, so the two
    // arming knobs are the predicate.  The loader already clamps the thresholds.
    k.redun_census_on = nc.redundancy_census_stride > 0
                     || nc.redundancy_escalate_sigma > 0.0;
    // Baarda reliability numbers / MDB.  Nothing to resolve against the estimation
    // configuration either (MDB reads the (sigma_i, r_i) pairs the host loops already
    // hold and writes counters), but the two source flags are resolved here rather than
    // at the feed sites, for two reasons.  (1) The RAIM source needs its host tier live:
    // raim_redundancy_normalize alone computes no r_i, because networkPostFitRaim is not
    // called without network.raim.  (2) The run-end lines report which
    // feed was armed when a source contributed zero rows, since "the RAIM pool never ran
    // warm" and "no sweep completed" need different fixes.  Requiring a live source is a
    // second guard behind the loader's error, so a hand-built NetworkConfig (tests)
    // cannot arm a flush over wiring that never runs.
    k.mdb_from_raim   = config_.networkRaim() && config_.networkRaimRedundancyNormalize();
    k.mdb_from_census = k.redun_census_on;
    k.mdb_on          = nc.mdb && (k.mdb_from_raim || k.mdb_from_census);
    k.mdb_event_m     = std::max(0.0, nc.mdb_event_m);
    k.mdb_event_holdoff = static_cast<long long>(std::max(0, nc.mdb_event_holdoff_ep));
    // Per-class variance factor.  The rider rides the census sweep, so a live census is part of
    // the predicate (a second guard behind the loader's error, for hand-built configs).
    k.vcf_on    = config_.networkVcf() && k.redun_census_on;
    k.vcf_alpha = config_.networkVcfEwmaAlpha();
    k.vcf_apply = k.vcf_on && config_.networkVcfApply();
    k.vcf_apply_phase = k.vcf_apply && config_.networkVcfApplyPhase();
    // Prior-residual census.  Nothing to resolve against the estimation configuration:
    // the census reads the (prior mean, prior var, posterior var) triples the carry
    // harvests already hold and writes counters, so the master arm is the predicate.  The
    // family CSV is parsed once, here, into per-family bools, because the feed sites sit
    // in the serial carry harvest and test a bool per row instead of searching a vector.
    // `prires_on` requires the arm and a non-empty set of known families, so a census
    // armed with only unknown family names (the loader already warns) enters no feed site.
    {
        k.prires_on = false;
        if (nc.prior_residual_census) {
            for (const std::string& f :
                 NetworkCarryVce::parseComponents(nc.prior_residual_families)) {
                if      (f == "pl")   k.prires_pl   = true;
                else if (f == "pb")   k.prires_pb   = true;
                else if (f == "cb")   k.prires_cb   = true;
                else if (f == "zwd")  k.prires_zwd  = true;
                else if (f == "rxcb") k.prires_rxcb = true;
                else if (f == "clk")  k.prires_clk  = true;   // clock anchor
            }
            k.prires_on = k.prires_pl || k.prires_pb || k.prires_cb
                       || k.prires_zwd || k.prires_rxcb || k.prires_clk;
        }
        // The corroboration join is gated on the master again here rather than relying on
        // the loader's error, so a hand-built NetworkConfig (tests) cannot arm a join
        // behind a census that never runs.
        k.prires_corrob       = k.prires_on && nc.prior_residual_corroborate;
        k.prires_report_sigma = (nc.prior_residual_report_sigma > 0.0)
                                ? nc.prior_residual_report_sigma : 4.0;
        k.prires_event_holdoff = std::max(0, nc.prior_residual_event_holdoff_ep);
        // Constraint-aware global σ̂₀, gated on the master as the second guard above.
        k.prires_s0g       = k.prires_on && nc.prior_residual_global_sigma0;
    }
    // BlockFormal LOS block census.  The master is gated on a live host here rather than
    // relying on the loader's error, so a hand-built NetworkConfig (tests) cannot arm a
    // sweep behind a redundancy census that never runs.  The host predicate is the
    // census's own, redun_census_on, resolved above from its two arming keys; there is no
    // `network.redundancy_census` key to read.
    {
        k.bb_on     = nc.block_baarda && k.redun_census_on;
        k.bb_corrob = k.bb_on && nc.block_baarda_corroborate;
        k.bb_estimable = k.bb_on && nc.block_baarda_estimable;
        k.bb_estimable_eps = (nc.block_baarda_estimable_eps > 0.0
                              && nc.block_baarda_estimable_eps < 1.0)
                                 ? nc.block_baarda_estimable_eps : 0.05;
        k.bb_report_sigma = (nc.block_baarda_report_sigma > 0.0)
                            ? nc.block_baarda_report_sigma : 4.0;
        k.bb_event_holdoff =
            static_cast<long long>(std::max(0, nc.block_baarda_event_holdoff_ep));
    }
    // Station congruence screen.  Same host predicate and the same second guard as the
    // block census, for the same reason: a hand-built NetworkConfig (tests) cannot
    // arm a sweep behind a redundancy census that never runs.  `cg_on` also gates the
    // assembly's geometry retention, so resolving it here, once, before ctx.knobs
    // becomes const, keeps the producer and the assembly in agreement about whether
    // row_pos_enu exists.
    {
        k.cg_on = nc.congruence_screen && k.redun_census_on;
        k.cg_report_sigma = (nc.congruence_report_sigma > 0.0)
                            ? nc.congruence_report_sigma : 4.0;
        k.cg_event_holdoff =
            static_cast<long long>(std::max(0, nc.congruence_event_holdoff_ep));
    }
    // Prefit census, structural fuse, seed-birth tripwire, topology ledger and flight
    // recorder.  Nothing to resolve against the estimation configuration either: these
    // read the assembled row stacks and (the fuse) cap a weight, so the arming knobs are
    // the predicate, and the loader already clamps them.  `pc_walk_on` is the union of the
    // three mechanisms that ride the walk: the seed-birth tripwire and the topology ledger
    // need the classification pass whether or not the census columns are requested.
    k.pc_census_on     = nc.trace_prefit_census;
    k.pc_event_sigma   = std::max(0.0, nc.prefit_event_sigma);
    k.pc_event_mask    = parseDataClassMask(nc.prefit_event_classes);
    k.pc_event_holdoff = static_cast<long long>(std::max(0, nc.prefit_event_holdoff_ep));
    k.pc_fuse_sigma    = std::max(0.0, nc.prefit_fuse_sigma);
    k.pc_fuse_mask     = parseDataClassMask(nc.prefit_fuse_classes);
    k.pc_birth_sigma   = std::max(0.0, nc.seed_birth_check_sigma);
    k.pc_topo_on       = nc.trace_topology;
    k.pc_walk_on       = k.pc_census_on || k.pc_birth_sigma > 0.0 || k.pc_topo_on;
    // Census-fed H σ̂₀ (the epoch-status H record's σ̂₀ from the prefit census).  The loader has
    // already forced it off without trace_prefit_census (the born-cell deferral
    // reads the census walk's presence map) and without emit_epoch_status_record
    // (no H records to feed).
    k.h_sigma0_census      = config_.networkHSigma0PrefitCensus();
    k.h_sigma0_class_mask  = parseDataClassMask(config_.networkHSigma0Classes());
    k.rec_on           = nc.rhs_attrib_on_trip;
    // Datum graph census.  Nothing to resolve against the estimation configuration: the
    // census reads the epoch's registration sets and the admitted support and writes
    // nothing back, so the master arm is the predicate.  It is not gated on
    // `sbasis_complete`: without it the spectral side still supplies the
    // observed-vs-declared count, the reconciliation drops to count level and the trace
    // records it (`obs_src=count`).  Disarming the census there would hide the tier-1
    // fragmentation reading, which needs no spectrum.
    k.dg_on            = nc.datum_graph_census;
    k.dg_x_family      = config_.networkN3cChannelFamily();
    k.dg_event_holdoff = static_cast<long long>(std::max(0, nc.datum_graph_event_holdoff_ep));
    // Product-referenced measurement admission.  Nothing to resolve against the
    // estimation configuration either: the screen reads `observed` / `modeled` and removes
    // observables, so the arming knobs are the predicate, and the loader already clamps
    // the thresholds.  `adm_on` is the union of the response and the census because both
    // ride one pass; screening implies the census columns, so `adm_trace` is resolved as
    // the OR rather than copied.  The clamps are repeated here as a second guard, so a
    // hand-built NetworkConfig (tests) cannot arm a screen with a bound of zero and reject
    // the whole network.
    k.adm_screen   = nc.adm_screen;
    k.adm_trace    = nc.adm_trace || nc.adm_screen;
    k.adm_on       = k.adm_screen || k.adm_trace;
    k.adm_bound_m  = (nc.adm_bound_m > 0.0) ? nc.adm_bound_m : 1000.0;
    k.adm_min_sats = std::max(2, nc.adm_min_sats);
    k.adm_heal_ep  = std::max(1, nc.adm_heal_ep);
    k.adm_max_frac = (nc.adm_max_frac > 0.0 && nc.adm_max_frac < 1.0)
                     ? nc.adm_max_frac : 0.5;
    // Re-entry vet.  The `&& adm_screen` repeats the loader's inert guard at the
    // predicate instead of relying on load order: a vet is an admission verdict and the
    // measure-only arm makes none, so a census-only run that reaches here with
    // `adm_revet` set does not rewrite arc records.  Same second-guard reason as the
    // clamps above.
    k.adm_revet        = nc.adm_revet && nc.adm_screen;
    k.adm_revet_gap_ep = std::max(1, nc.adm_revet_gap_ep);
    k.adm_revet_ep     = std::max(0, nc.adm_revet_ep);
    k.adm_revet_census = nc.adm_revet_census;
    k.adm_revet_hold   = nc.adm_revet_hold;
    // Resolved to metres here, once, so the seam compares against a number rather than
    // forming a product per channel per epoch.  The clamp is repeated here (a hand-built
    // NetworkConfig in a test could carry a scale of 0 and refuse every re-entry in the
    // network).  A scale above 1 would make the tighter vet bound looser than the
    // admission bound itself, inverting the knob, so an out-of-range scale falls back to
    // 0.2.
    {
        const double s = (nc.adm_revet_bound_scale > 0.0
                          && nc.adm_revet_bound_scale <= 1.0)
                             ? nc.adm_revet_bound_scale : 0.2;
        k.adm_revet_bound_m = k.adm_bound_m * s;
    }
    // --- Invariant-carry gate and emit layers ---
    {
        // Estimation-side fine-slip innovation gate: the invariant-carry-native replacement
        // for the RAIM fine-slip layer that the invariant bypass empties.  Requires
        // carry_invariant (rejected at config load otherwise).
        k.carry_innov_gate = k.carry_invariant && config_.networkCarryInvariantInnovGate();
        // Emit-layer frame re-base, on by default when carry_invariant is
        // armed.
        k.emit_rebase_on = k.carry_invariant && config_.networkCarryInvariantEmitRebase();
    }
    // --- The epoch driver's configuration-derived values ---
    {
        k.sec_timers_on = nc.trace_section_timers;
        k.clk_anchor_sigma = config_.resolveNetworkAprioriClockAnchorSigmaM();
        const std::vector<std::string> vce_families =
            k.carry_vce ? NetworkCarryVce::parseComponents(config_.networkCarryVceComponents())
                        : std::vector<std::string>{};
        k.vce_wants_pb = std::find(vce_families.begin(), vce_families.end(),
                                   std::string("pb")) != vce_families.end();
        k.vce_wants_cb = std::find(vce_families.begin(), vce_families.end(),
                                   std::string("cb")) != vce_families.end();
        k.streaming_on = nc.streaming.enable;
        k.within_epoch_armed = config_.networkRaimWithinEpoch();
        k.postfit_slip       = config_.networkRaimPostfitSlip();
        k.postfit_code       = config_.networkRaimPostfitCode();
        k.pd_sticky          = config_.networkPhaseDatumSticky();
        k.anc_slip_handover  = config_.networkCycleSlipAnchorSlipHandover();
        k.pd_gate_drop_erase = config_.networkPhaseDatumGateDropErase();
        k.pd_min_stations    = config_.networkPhaseDatumMinStations();
        k.max_duration_s     = config_.getMaxDuration();
        k.epoch_decimation_n = static_cast<std::size_t>(std::max(1, nc.epoch_decimation_n));
        k.rhs_attrib_tow     = nc.rhs_attrib_tow;
        k.rhs_attrib_n_ep    = std::max(1, nc.rhs_attrib_n_ep);
        k.trace_postfit_on   = nc.trace_postfit_sigma0 || nc.trace_postfit_keyed
                               || nc.trace_postfit_rows;
        k.trace_sh_spectrum   = nc.trace_sh_spectrum;
        k.trace_station_block = nc.trace_station_block;
        k.amb_birth_floor_on   = k.amb_float_kf && k.amb_birth_var_floor > 0.0;
    }
    return k;
}

} // namespace GnssProcessor
