/**
 * @file ApplicationClosedLoopLive.cpp
 * @brief Implementation of Application::runClosedLoopLive: the live user of a network-mode file
 *        (network.closed_loop.live).
 *
 * The live user is the replay's user (app/ClosedLoopUser.hpp) on the receiver's primary stream (SBF or RTCM) and on
 * the product file as the producer writes it.
 */

#include "app/Application.hpp"
#include "app/ClosedLoopUser.hpp"
#include "app/StopRequest.hpp"
#include "common/PppUtils.hpp"        // system names (the admission by processing.active_systems)
#include "config/NetworkConfigTypes.hpp"
#include "logging/HostForLog.hpp"
#include "math/TimeUtils.hpp"
#include "products/NetworkProductIO.hpp"
#include "realtime/ObsEpochAssembly.hpp"   // the SBF blocks (RTCM messages) of one epoch joined
#include "realtime/PaceClock.hpp"     // the shared clock of a live rehearsal (network.pace.*)
#include "realtime/PacedFrames.hpp"   // the stored stream's frames passed on at the clock
#include "realtime/RealTimeEngine.hpp"
#include "realtime/RealtimeStream.hpp"
#include "realtime/RtcmLiveInput.hpp"      // the live user's lock times and station messages of an RTCM stream
#include "realtime/RtcmStreamReader.hpp"
#include "sbf/SbfStreamReader.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// Wait for the product file's first complete record(s), up to 15 minutes.  Empty when a look finds none and the time
/// is out or a stop is requested; @p waited_s then holds the seconds waited.
std::vector<NetworkProductRecord> waitForHead(NetworkProductTail& tail, const std::string& path,
                                              const std::shared_ptr<spdlog::logger>& log, double& waited_s) {
    constexpr double kHeadWaitS = 900.0;
    const auto t0 = std::chrono::steady_clock::now();
    auto last_note = t0;
    for (;;) {
        std::vector<NetworkProductRecord> first = tail.poll();
        if (!first.empty()) return first;
        const auto now = std::chrono::steady_clock::now();
        if (g_stop_requested.load(std::memory_order_relaxed)
            || std::chrono::duration<double>(now - t0).count() > kHeadWaitS) {
            waited_s = std::chrono::duration<double>(now - t0).count();
            return {};
        }
        if (std::chrono::duration<double>(now - last_note).count() >= 30.0) {
            last_note = now;
            log->info("Live user: waiting for the first record of '{}'.", path);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}

/// The receiver side of the live user: how the blocks of its stream become the user's epochs, and what was counted.
struct LiveUserInput {
    ClosedLoopUser&                 user;
    const PaceClock&                pace;
    std::shared_ptr<spdlog::logger> log;
    std::set<std::string>           active;        ///< processing.active_systems
    ObsEpochAssembly                assembly;      ///< The blocks of one time, joined
    std::chrono::steady_clock::time_point close_wall0;   ///< Start of the wall clock that closes an epoch
    std::size_t                     n_inactive{0};       ///< Observations of inactive systems removed
    bool                            window_open{true};   ///< False once the user's window has ended
    // An RTCM stream only.
    LockTimeTracker                 lock_tracker;
    LockLossCounts                  lock_counts;
    StationStreamCheck              station_check;
    long long                       n_msm6{0};
    long long                       n_navigation{0};
};

/// The clock an epoch's time-out is measured on: the shared clock's data time when paced, else the wall.
double closeClock(const LiveUserInput& in) {
    if (in.pace.armed()) return in.pace.dataAt(paceWallNow());
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - in.close_wall0).count();
}

/// Remove the observations of inactive systems (the replay's admission by processing.active_systems).
void dropInactive(LiveUserInput& in, std::vector<RinexObservation>& obs) {
    const auto keep_end = std::remove_if(obs.begin(), obs.end(), [&](const RinexObservation& o) {
        return in.active.count(PppUtils::getSystemString(o.system)) == 0;
    });
    in.n_inactive += static_cast<std::size_t>(obs.end() - keep_end);
    obs.erase(keep_end, obs.end());
}

/// One joined epoch to the user, which runs the window, the handover and the filter.
void epochToUser(LiveUserInput& in, ObsEpoch ep) {
    dropInactive(in, ep.obs);
    ClosedLoopUserEpoch epoch;
    epoch.time = ep.time;
    epoch.obs = std::move(ep.obs);
    in.window_open = closedLoopUserEpoch(in.user, std::move(epoch));
}

/// One SBF block.
void takeSbfBlock(LiveUserInput& in, const std::vector<uint8_t>& f) {
    if (!in.window_open) return;
    const int kind = sbfBlockNumber(f);
    if (kind == kSbfEndOfMeas) {   // the receiver's mark that the blocks of its epoch are all sent
        double t = 0.0;
        if (sbfBlockSeconds(f, t))
            if (auto done = obsEpochEndBlock(in.assembly, t)) epochToUser(in, std::move(*done));
        return;
    }
    std::vector<RinexObservation> obs = in.user.engine->decodeSbfFrame(f);
    if (obs.empty()) return;
    for (ObsEpoch& done : obsEpochAdd(in.assembly, std::move(obs), kind, closeClock(in)))
        if (in.window_open) epochToUser(in, std::move(done));
}

/// One RTCM message: the loss-of-lock bits from the lock times (always), the receiver's station messages compared
/// with the header (never applied), MSM6 refused aloud, the inactive systems' observations removed before the
/// epochs are joined (a system on another time base would split an epoch) while their end-of-epoch mark counts.
void takeRtcmMessage(LiveUserInput& in, const std::vector<uint8_t>& f) {
    if (!in.window_open) return;
    const auto& log = in.log;
    RtcmLiveFrame fr = in.user.engine->decodeRtcmFrame(f);
    in.n_navigation += static_cast<long long>(fr.navigation);
    for (const RtcmReceiverAntennaDescriptor& d : fr.descriptors)
        if (auto line = stationCheck1033(in.station_check, d)) log->warn("Live user: {}.", *line);
    for (const RtcmStationCoords& s : fr.station_coords)
        if (auto line = stationCheck1006(in.station_check, s)) log->warn("Live user: {}.", *line);
    if (isRtcmMsm6Type(fr.msg_type)) {
        if (in.n_msm6++ == 0)
            log->error("Live user: RTCM {} is an MSM6, which this user does not decode: its observations are "
                       "refused (set the receiver to send MSM7, or MSM5).", fr.msg_type);
        return;
    }
    if (!fr.msm) return;
    dropInactive(in, fr.obs);
    markLockTimeLosses(in.lock_tracker, fr.obs, in.lock_counts);
    if (!fr.obs.empty())
        for (ObsEpoch& done : obsEpochAdd(in.assembly, std::move(fr.obs), fr.msg_type, closeClock(in)))
            if (in.window_open) epochToUser(in, std::move(done));
    if (!fr.msm->multi_message && in.window_open)
        if (auto done = obsEpochEndBlock(in.assembly, TimeUtils::continuousGpsSeconds(fr.msm->epoch_time)))
            epochToUser(in, std::move(*done));
}

/// The run-end lines of the stream: the epochs joined, the frames, and an RTCM stream's checks.
void logLiveInput(const LiveUserInput& in, bool rtcm, std::chrono::steady_clock::time_point wall_start,
                  const RtcmStreamReader& rtcm_framer, const SbfStreamReader& sbf_framer) {
    const auto& log = in.log;
    log->info("Live user: {} {} with observations joined into {} epoch(s): {} block(s) of an epoch already "
              "open adding {} observable(s), {} observable(s) held by two blocks (the first value kept, the flags "
              "OR-ed), {} late block(s) dropped; observations of inactive systems removed: {}; {} ms wall, primary "
              "frames {}, bytes discarded {}.", in.assembly.blocks, rtcm ? "RTCM MSM message(s)" : "SBF block(s)",
              in.assembly.epochs, in.assembly.joined_blocks,
              in.assembly.joined_values, in.assembly.repeated_values, in.assembly.late_blocks, in.n_inactive,
              std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - wall_start)
                  .count(),
              rtcm ? rtcm_framer.framesExtracted() : sbf_framer.framesExtracted(),
              rtcm ? rtcm_framer.bytesDiscarded() : sbf_framer.bytesDiscarded());
    log->info("Live user: {}.", obsEpochClosingLine(in.assembly));
    if (rtcm) {
        log->info("Live user: {}.", lockLossLine(in.lock_counts));
        log->info("Live user: {}; {} broadcast record(s) put into the live store; {} MSM6 message(s) refused.",
                  stationCheckLine(in.station_check), in.n_navigation, in.n_msm6);
    }
}

} // namespace

int Application::runClosedLoopLive() {
    auto log = log_manager_.getLogger("main_log");
    const auto& nc = config_.getNetworkConfig();
    const ClosedLoopConfig& cl = nc.closed_loop;
    const auto& rt = config_.getRealTimeConfig();
    const std::string where = rt.input_type == "file" ? rt.input_path
                            : rt.input_type == "tcp"  ? fmt::format("{}:{}", hostForLog(rt.tcp_host), rt.tcp_port)
                                                      : fmt::format("{}:{}/{}", hostForLog(rt.ntrip_host), rt.ntrip_port,
                                                                    rt.ntrip_mountpoint);
    log->info("=== Live user (network.closed_loop.live): '{}' from the {} {} '{}', network records from '{}' as the "
              "producer writes them ===", cl.station.name, rt.input_format, rt.input_type, where,
              cl.replay_products_path);

    if (const std::string why = closedLoopUserStationProblem(cl, /*live=*/true); !why.empty()) {
        log->error("Live user: {}", why);
        return 1;
    }
    if (rt.input_format != "sbf" && rt.input_format != "rtcm") {
        log->error("Live user: realtime.input_format \"{}\": the live user reads an SBF or an RTCM stream (\"sbf\", "
                   "\"rtcm\").", rt.input_format);
        return 1;
    }
    const bool rtcm = (rt.input_format == "rtcm");
    if (rt.corrections.enabled || rt.ephemeris.enabled)
        log->warn("Live user: the corrections and ephemeris streams of the realtime section are not read (the "
                  "user's corrections are the network's records, its broadcast ephemeris the receiver's).");
    if (const std::string note = closedLoopUserInertIonoNote(cl, "the live user"); !note.empty())
        log->warn("Live user: {}", note);
    if (!resolveData())
        log->warn("Live user: resolveData() failed; relying on explicit product / navigation paths in the config.");
    // A live rehearsal (network.pace.*): the SBF file's blocks are passed on when the shared clock reaches their time.
    const PaceClock pace = paceClockOf(nc.pace.get());
    if (pace.armed() && rt.input_type != "file") {
        log->error("Live user: network.pace paces a file input only (realtime.input_type \"file\").");
        return 1;
    }

    g_stop_requested.store(false, std::memory_order_relaxed);
    installStopHandler();

    // --- The product file's head: its S line and first record ----------------------------------------------------
    NetworkProductTail tail(cl.replay_products_path);
    tail.keepStatuses();
    double waited_s = 0.0;
    std::vector<NetworkProductRecord> first = waitForHead(tail, cl.replay_products_path, log, waited_s);
    if (first.empty()) {
        removeStopHandler();
        log->error("Live user: no complete record in '{}' after {:.0f} s.", cl.replay_products_path, waited_s);
        return 1;
    }
    const std::vector<NetworkProducerStatus> first_statuses = tail.takeStatuses();
    const SbasisContract contract = tail.contract();
    log->info("Live user: {} record(s) and {} heartbeat(s) in the product file at the start, tow {:.1f} -> {:.1f} "
              "(week {}).", first.size(), first_statuses.size(), first.front().epoch.epoch_time.tow,
              first.back().epoch.epoch_time.tow, first.front().epoch.epoch_time.week);
    if (!closedLoopUserCheckContract(config_, contract, cl.replay_products_path, "Live user", *log)) {
        removeStopHandler();
        return 1;
    }

    // --- The user: the replay's ----------------------------------------------------------------------------------
    ClosedLoopUserWire wire;
    wire.contract = contract;
    wire.head.push_back(first.front());
    const std::unique_ptr<ClosedLoopUser> user =
        closedLoopUserOpen(config_, wire, log_dir_, log_manager_, "Live user", "end of the live run");
    if (!user) {
        removeStopHandler();
        return 1;
    }
    closedLoopUserAppend(*user, std::move(first), first_statuses);
    if (pace.armed()) user->engine->armOutputAge(pace);
    // An RTCM stream's epochs carry the time of week only: the first record's time gives the parser its week.
    if (rtcm) user->engine->seedRtcmTimeAnchor(user->first_record_s);

    const std::filesystem::path& netrc_path = config_.getDownloadConfig().netrc_path;
    auto primary = openPrimary(rt, netrc_path, log_manager_);
    if (!primary) {
        removeStopHandler();
        return 1;
    }

    // --- The epochs ----------------------------------------------------------------------------------------------
    // Each block is decoded by the user's engine (its navigation into the live store), the blocks of one time are
    // joined into one epoch, the observations of inactive systems leave it (the replay's admission by
    // processing.active_systems), and the epoch goes to the user, which runs the window, the handover and the filter.
    const std::vector<std::string>& active_list = config_.getActiveSystems();
    LiveUserInput in{*user, pace, log, std::set<std::string>(active_list.begin(), active_list.end())};
    // An epoch closes on the receiver's last block of its time (realtime/ObsEpochAssembly.hpp), with a time-out when
    // a block is lost: on the shared clock's data time when paced, on the wall on a live stream; the blocks of an
    // unpaced file are not timed and have none.
    in.assembly.timeout_s = (pace.armed() || rt.input_type != "file") ? kObsEpochCloseTimeoutS : 0.0;
    if (rtcm) in.assembly.end_block_name = "end-of-epoch mark (an MSM with the multiple-message bit, DF393, clear)";
    in.close_wall0 = std::chrono::steady_clock::now();
    in.station_check.antenna = antennaTypeWords(user->engine->receiverAntennaType());
    in.station_check.arp = user->engine->headerArpPosition();
    in.station_check.height_m = user->engine->headerAntennaDeltaHen().x();
    const auto on_frame = [&](const std::vector<uint8_t>& f) {
        if (rtcm) takeRtcmMessage(in, f);
        else takeSbfBlock(in, f);
    };
    const auto poll_tail = [&]() -> std::size_t {
        std::vector<NetworkProductRecord> recs = tail.poll();
        const std::vector<NetworkProducerStatus> sts = tail.takeStatuses();
        const std::size_t n = recs.size() + sts.size();
        if (n > 0) closedLoopUserAppend(*user, std::move(recs), sts);
        return n;
    };

    SbfStreamReader sbf_framer;
    RtcmStreamReader rtcm_framer;
    std::vector<uint8_t> scratch;
    PacedFrames paced;
    if (rtcm) paced.unit = "RTCM messages";
    const auto pump = [&](auto&& feed, int timeout_ms) -> std::size_t {
        return rtcm ? pumpFrames(*primary, rtcm_framer, feed, scratch, timeout_ms)
                    : pumpFrames(*primary, sbf_framer, feed, scratch, timeout_ms);
    };
    const auto hold_frame = [&](const std::vector<uint8_t>& f) {
        if (!rtcm) {
            pacedHold(paced, f);
            return;
        }
        double t = 0.0;   // an MSM's epoch; the week nearest the clock
        const bool timed = rtcmMsmEpochSeconds(f, pace.dataAt(paceWallNow()), t);
        pacedHoldAt(paced, f, timed, t);
    };
    auto last_tail_poll = std::chrono::steady_clock::now();
    const auto wall_start = std::chrono::steady_clock::now();
    log->info("Live user: running; Ctrl+C stops it.");
    while (!g_stop_requested.load(std::memory_order_relaxed) && in.window_open
           && (primary->active() || !paced.held.empty())) {
        std::size_t produced = 0;
        if (pace.armed()) {
            // Read ahead only a little beyond the clock; pass on what the clock has reached.
            if (primary->active() && pacedWantsMore(paced, pace.dataAt(paceWallNow())))
                produced += pump(hold_frame, 0);
            produced += pacedRelease(paced, pace.dataAt(paceWallNow()), on_frame);
        } else {
            const int timeout_ms = (rt.input_type == "file") ? 0 : 50;
            produced += pump(on_frame, timeout_ms);
        }
        // An epoch whose last block was lost closes at the time-out: one late epoch, not a stuck one.
        if (in.window_open)
            if (auto due = obsEpochDue(in.assembly, closeClock(in))) {
                epochToUser(in, std::move(*due));
                ++produced;
            }
        // The product file's tail, about 5 times a second: its records and heartbeats in file order.
        const auto now = std::chrono::steady_clock::now();
        if (now - last_tail_poll >= std::chrono::milliseconds(200)) {
            last_tail_poll = now;
            produced += poll_tail();
        }
        if (produced == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    removeStopHandler();
    if (g_stop_requested.load(std::memory_order_relaxed))
        log->info("Live user: stop requested (Ctrl+C); ending cleanly.");
    if (in.window_open)
        if (auto last = obsEpochFlush(in.assembly)) epochToUser(in, std::move(*last));
    poll_tail();   // the records written meanwhile
    primary->stop();

    logLiveInput(in, rtcm, wall_start, rtcm_framer, sbf_framer);
    const int rc = closedLoopUserEnd(*user);
    user->engine->logOutputAgeSummary();
    if (pace.armed()) log->info("{}", pacedRunEndLine(paced, pace.speed));
    return rc;
}

} // namespace GnssProcessor
