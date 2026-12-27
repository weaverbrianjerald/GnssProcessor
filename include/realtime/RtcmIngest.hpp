/**
 * @file RtcmIngest.hpp
 * @brief Run state of the engine's RTCM input (RealTimeEngine::feedRtcmFrame): the parser, the lock times and the epoch
 *        being put together from the frames.
 */
#pragma once

#include "math/TimeUtils.hpp"
#include "rinex/RinexParser.hpp"
#include "rtcm/LockTimeTracker.hpp"
#include "rtcm/RtcmParser.hpp"
#include <chrono>
#include <vector>

namespace GnssProcessor {

/// Run state of the RTCM input.
struct RtcmIngestState {
    /// Persistent RTCM parser (RTB-1(a)): one per engine, reused for every
    /// frame from every stream (primary / corrections / ephemeris share the
    /// GPS timeline).  Persistence keeps the parser's stream-time tracker
    /// continuous, so mod-week epoch fields are promoted by nearest continuation
    /// to the last decoded epoch instead of re-anchoring on the host clock every
    /// frame.  clear() runs at the top of feedRtcmFrame (outputs are per-frame; the tracker survives).
    RtcmParser                      parser;
    /// MSM lock-time history for the LLI 0x1 derivation at epoch assembly
    /// (RTB-3; armed by realtime.msm_lli_from_locktime).  Station key "": this
    /// engine serves one rover; the multi-station front-end
    /// (NetworkStreamFrontEnd) keys its own tracker per station.
    LockTimeTracker                 lock_times;
    // Observation buffer for epoch assembly from streaming frames.
    GnssTime                        pending_epoch_time{ 0, 0.0 };
    std::vector<RinexObservation>   pending_obs;
    // Receipt stamps for receive→process latency accounting (RTB-1(b)).
    // pending_* tracks the first frame that contributed observations to the
    // epoch being assembled; processing_* is copied for the epoch handed to
    // processEpoch (valid only on the RTCM assembly path; direct feeds and
    // held-epoch re-drains have no stamp).  Diagnostics only.
    std::chrono::steady_clock::time_point pending_epoch_receipt{};
    bool                            pending_epoch_receipt_valid{ false };
    std::chrono::steady_clock::time_point processing_epoch_receipt{};
    bool                            processing_epoch_receipt_valid{ false };
};

} // namespace GnssProcessor
