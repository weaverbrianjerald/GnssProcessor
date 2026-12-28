/**
 * @file EpochAdmission.hpp
 * @brief Run state of the engine's admission gates (RealTimeEngineAdmit.cpp): the data-time cutoff, the wait for the
 *        corrections, the time step and its data gaps, the hold of an epoch that runs ahead of the SSR content.
 */
#pragma once

#include "math/TimeUtils.hpp"
#include "realtime/EpochCadence.hpp"
#include "rinex/RinexParser.hpp"
#include <cstdint>
#include <vector>

namespace GnssProcessor {

/// Run state of the admission gates.
struct EpochAdmissionState {
    // processing.max_duration_s data-time cutoff (0 = unlimited).  The window
    // is anchored on the first fully processed epoch (deferred warmup epochs
    // never reach the anchor site), so the budget covers real estimation time.
    bool      duration_anchored{ false }; ///< True once the cutoff window has been anchored.
    double    duration_anchor_s{ 0.0 };   ///< Continuous GPS seconds of the first processed epoch.
    bool      duration_reached{ false };  ///< Latched once the elapsed data-time span hits the limit.
    // Corrections-ready startup gate (estimation.defer_until_corrections_ready).
    // While armed and unsatisfied, processEpoch defers all estimation (no
    // predict/update) until the gate's floors on broadcast+SSR above-mask sats
    // are met or its optional timeout expires (see gateCorrectionsReady).
    bool      estimation_started{ false }; ///< Gate passed (ready or timed out); estimation has begun (latched).
    uint64_t  warmup_epochs{ 0 };          ///< Count of deferred epochs (throttled progress logging).
    GnssTime  warmup_start_time{ 0, 0.0 }; ///< First deferred epoch time (optional timeout fallback).
    // The time step and its data gaps (RealTimeEngine::stepTimeAndDetectGap).
    double    prev_tow{ 0.0 };             ///< GPS time of week of the last epoch that passed the time step (s).
    GnssTime  prev_epoch_time{ 0, 0.0 };   ///< Time of that epoch (a later gate may have deferred it).
    /// Spacings of the epochs accepted so far.  With @c processing.data_gap_tolerance_s
    /// at 0 the data-gap threshold is 1.5 times their median, at least 1 s.
    EpochCadence cadence;
    // The warning that the observations lag the wall clock (RealTimeEngine::admitBacklogAndSync).
    uint64_t  backlog_warn_ctr{ 0 };       ///< Throttle counter for the obs-backlog warning (every Nth lagging epoch).
    // The obs↔SSR hold (processing.enable_obs_ssr_sync).
    // A complete obs epoch deferred because it ran ahead of the SSR coverage
    // horizon (freshest SSR content epoch + ssr_max_age).  Keep-latest: a newer
    // held epoch overwrites the older one (skip-to-latest semantics).  Drained by
    // drainHeldObs() when an SSR push advances the horizon.  Empty on every
    // non-sync run, so the feature is fully inert unless enabled.
    std::vector<RinexObservation>   held_obs;
    GnssTime  held_epoch_time{ 0, 0.0 };   ///< Epoch time of held_obs (written only; nothing reads it).
    double    sync_hold_since_s{ 0.0 };    ///< Wall-clock GPS sec the current hold run began (0 = not holding).
    /// Latched once a hold exceeds the max-hold budget; cleared when SSR re-covers obs (degraded passthrough while
    /// set).
    bool      sync_outage{ false };
    /// True while draining a held epoch; bypasses skip-to-latest (the held epoch is the intended SSR-aligned target).
    bool      processing_synced_epoch{ false };
    /// True during flush(); bypasses both the obs↔SSR hold and skip-to-latest so the final epoch is never lost.
    bool      draining_final{ false };
    uint64_t  sync_hold_warn_ctr{ 0 };     ///< Throttle for the obs↔SSR hold debug line.
};

} // namespace GnssProcessor
