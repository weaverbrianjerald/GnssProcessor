#pragma once
/**
 * @file StateSnapshotCounters.hpp
 * @brief Run-scope counters of StateSnapshot, a base of NetworkServiceCounters (network/state/RunContext.hpp).
 *
 * The writing file declares its functions in RunContext.hpp, so the counters have a header of their own.
 */

#include <cstddef>

namespace GnssProcessor {

/// @brief Run-scope counters of StateSnapshot, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct StateSnapshotCounters {
    /// The closed-loop consumer's snapshot written beside each network history copy
    /// (`<state_snapshot_path>.consumer.epNNNN`).  A seed
    /// with `closed_loop.state_snapshot` armed and `cl_snap_written == 0` has no
    /// consumer warm start to offer a leg, however clean the log reads.
    long long cl_snap_written = 0;       ///< consumer snapshots written with the network copy's tow
    long long cl_snap_skipped = 0;       ///< not written: tow not processed, layout not serializable, or a failed write

    double prev_tow = -1.0;    ///< GPS time of week (s) of the previous processed epoch; -1 before the first (the step is then 0)
    int    prev_week = -1;     ///< GPS week of the previous processed epoch; -1 before the first
    double stash_tow = -1.0;   ///< GPS time of week (s) of the last epoch that stored its solution; -1 before the first
    int    stash_week = -1;    ///< GPS week of that epoch; -1 before the first
    int    iod = 0;            ///< running IOD stamp handed to each solution epoch built for emission, incremented after each
    size_t n_emitted = 0,          ///< epochs emitted to the product
           n_skipped = 0,          ///< epochs skipped without an emission (the sigma0 withhold ceiling's skips are a subset)
           n_gate_withheld = 0,    ///< epochs withheld by the rank gate
           n_runaway_epochs = 0;   ///< epochs on which the clock-runaway check pruned at least one constellation from the emission
    // Operator health-record state (network.health_interval_s > 0).
    double last_health_write_s = -1.0;   ///< content time of the last health row (s)
    double last_emit_content_s = -1.0;   ///< content time of the last emitted epoch (s)
    size_t n_sigma0_withheld = 0;   ///< epochs skipped specifically by the σ̂0 withhold ceiling (subset of n_skipped)
    long long n_snap_parked_excluded  = 0;  ///< parked entries kept out of the D rows (also those the DP rows hold)

    // State-snapshot writer telemetry; the path stays in NetworkCarryState.
    // The carry blob is about 99 % of
    // the snapshot, so its size and shape are the only readout that shows
    // network.state_snapshot_carry_diagonal took effect: a diagonal run otherwise looks
    // like a dense one in every log line and counter.
    long long snap_writes             = 0;      ///< snapshots written this run
    long long snap_carry_bytes_last   = 0;      ///< bytes of the last serialized carry blob
    bool      snap_carry_diagonal     = false;  ///< that blob was diagonal-only (v3)
    // Coupling-regressor capture (network.state_snapshot_coupling_capture): the
    // QS/QL/QZ payload is about 37x the rest of the file, so the counts of rows, terms
    // and shared columns are the only readout that shows the capture took effect.
    // rows_dropped reports a writer-side numerical problem that is otherwise invisible:
    // a row with a non-finite field is omitted whole, never in part, because a partial
    // coefficient vector breaks the gauge identity.
    long long snap_cpl_dict_last     = 0;   ///< shared columns in the last snapshot's QS dictionary
    long long snap_cpl_rows_last     = 0;   ///< QL rows in the last snapshot
    long long snap_cpl_zrows_last    = 0;   ///< QZ rows in the last snapshot
    long long snap_cpl_terms_last    = 0;   ///< regressor entries in the last snapshot
    long long snap_cpl_rows_dropped  = 0;   ///< rows omitted whole for a non-finite/negative field, run total
    long long snap_datum_rows_last   = 0;   ///< EQ*/CB* datum rows in the last snapshot; 0 under an armed capture on an eq34/time-linked-CB run means the capture is inert
    long long snap_emit_rows_last    = 0;   ///< ER emit-layer rows in the last snapshot; 0 under an armed capture with the re-base running means the capture is inert
    long long snap_hold_rows_last    = 0;   ///< PH/PHM/PHC/PHF hold rows in the last snapshot; 0 under an armed capture with the hold armed and keys held means the capture is inert
    long long snap_station_rows_last = 0;   ///< RC/SD station-layer rows in the last snapshot; 0 under an armed capture on a run that arms carry_rx_code_bias or the SH deviation carry means the capture is inert
    long long snap_canon_rows_last   = 0;   ///< CN canonical-signal rows in the last snapshot; 0 under an armed capture means no station had decided a latch yet, which on a network run past epoch 1 means the capture is inert
    long long snap_rxcb_lin_rows_last = 0;  ///< RL code-bias linearization-point rows in the last snapshot; 0 under an armed capture means the capture is inert: no RC row has a finite code-bias state to pair with (for example estimate_ifb is off)
    // The chain memory section (network.state_snapshot_chain_capture, network.resume_chain_restore;
    // network/state/ChainMemory.hpp).  A warm resume under the restore ends in one of three outcomes; the reason of a
    // refusal is in the restore's log line.
    long long snap_chain_lines_last  = 0;   ///< lines of the last snapshot's chain memory section
    long long chain_restore_restored = 0;   ///< warm resumes under the restore that restored the section
    long long chain_restore_refused  = 0;   ///< warm resumes under the restore that refused it (fingerprint mismatch, or another build's section)
    long long chain_restore_absent   = 0;   ///< warm resumes under the restore whose snapshot carries no section
    long long chain_restore_lines    = 0;   ///< lines of the restored section that an owner read
    long long chain_restore_unread   = 0;   ///< lines of the restored section that no owner read
    // The station memory section (network.state_snapshot_station_memory_capture, network.resume_station_memory_restore;
    // network/state/StationMemory.hpp).  The loader arms the restore only under accumulated wind-up, where an absent or
    // refused section refuses the whole resume (station_memory_cold_starts): _refused and _absent below then stay 0.
    long long snap_station_memory_records_last  = 0;   ///< records of every kind in the last station memory section
    long long station_memory_restored           = 0;   ///< warm resumes under the restore that restored the section
    long long station_memory_refused            = 0;   ///< warm resumes under the restore that refused it whole (fingerprint mismatch, or another build's section)
    long long station_memory_absent             = 0;   ///< warm resumes under the restore whose snapshot carries no section
    long long station_memory_records_restored   = 0;   ///< wind-up records put back into a station's model
    long long station_memory_gf_arcs_restored   = 0;   ///< GF arc-jump arcs put back into the slip channel
    long long station_memory_if_chains_restored = 0;   ///< Gradient chains put back into the stations' ionosphere-free slip detectors
    long long station_memory_wide_lane_arcs_restored = 0;   ///< arcs put back into the stations' wide-lane slip detectors
    long long station_memory_warmup_left_out    = 0;   ///< warm resumes whose signal check needs no warm-up, for the slip tests have their memory back
    long long station_memory_parked_restored = 0;      ///< Constellations that stay parked by the band identity check
    long long station_memory_raw_lines_restored = 0;   ///< raw slip history lines (scales, previous rows, per-signal records) put back
    long long station_memory_gross_los_restored = 0;   ///< gross line-of-sight states (per line of sight and per station) put back
    long long station_memory_verdicts_restored = 0;    ///< station verdict states (network.station_verdict) put back
    long long station_memory_adoptions_restored = 0;   ///< adopted held coordinates (network.station_verdict_return) put back
    long long station_memory_refused_station    = 0;   ///< records refused: a station this run does not hold
    long long station_memory_refused_malformed  = 0;   ///< lines refused: malformed
    long long station_memory_cold_starts        = 0;   ///< warm resumes refused whole for the station memory (absent or refused section under accumulated wind-up): the run started cold
    long long station_memory_cold_why           = 0;   ///< 0 none; the section 1 refused, 2 absent
    long long station_memory_cold_events_written = 0;  ///< seam events written for it
    long long station_memory_refused_fractional = 0;   ///< records refused: a station whose model keeps no accumulator
    // The parked carries (network.state_snapshot_park_capture, network.resume_park_restore).
    long long snap_parked_written_last = 0;   ///< parked carries the last snapshot wrote (DP lines)
    long long resume_parked_restored   = 0;   ///< parked carries put back at the resume, with their park stamps
    long long resume_parked_sats       = 0;   ///< satellites whose re-admission memory the resume set from them

    // The satellite clocks' measured steps in the state (network/state/ClockStepMemory.hpp).
    long long snap_clock_step_records_last      = 0;   ///< lines of the clocks' steps in the last state written
    long long clock_step_records_restored       = 0;   ///< lines of the clocks' steps put back at the start
    long long clock_step_records_malformed      = 0;   ///< such lines that could not be read
    long long clock_steps_refused               = 0;   ///< resumes refused for a reference clock the run cannot stand on
    // The stations' learned positions in the state (network/state/StationPositionMemory.hpp).
    long long snap_station_positions_last       = 0;   ///< stations in the last state written
    long long station_positions_restored        = 0;   ///< stations that went on at their learned position at the start
    long long station_positions_moved_held      = 0;   ///< of those, stations held at another coordinate than when the state was written
    long long station_positions_damaged         = 0;   ///< stations with a damaged line: begun anew
    long long station_positions_refused         = 0;   ///< sections not read: another version, or a damaged line of the parameters
    // The stations' joint covariances in the state (network/state/StationJointMemory.hpp).
    long long snap_station_joint_last           = 0;   ///< matrices, places and values in the last state written
    long long snap_station_joint_untied_last    = 0;   ///< of those values, without their place in a matrix: a regression that cannot be written
    long long station_joint_matrices            = 0;   ///< matrices put back at the start
    long long station_joint_places              = 0;   ///< values that have their place in one again
    long long station_joint_whole               = 0;   ///< receiver biases and phase colours put back whole
    long long station_joint_left_out            = 0;   ///< values left out: no such station or kind in this run, or not of the matrix's epoch
    long long station_joint_refused             = 0;   ///< sections left whole: another version, a damaged line, or no regressions
};

} // namespace GnssProcessor
