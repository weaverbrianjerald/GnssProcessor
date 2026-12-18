/**
 * @file ApplicationRealtime.cpp
 * @brief Implementation of Application::runRealTime (NTRIP / streaming pipeline).
 *
 * Multi-stream realtime: the primary stream feeds rover observations
 * (file replay, NTRIP or TCP; RTCM3 or SBF), an optional corrections stream
 * feeds RTCM SSR (typically an IGS-RTS NTRIP mountpoint), and an optional
 * ephemeris stream feeds RTCM broadcast navigation.  All decode through the
 * same engine: observations buffer until an epoch boundary, SSR records push
 * into @c SsrCorrectionStore.  Socket streams are polled with a short timeout
 * and the sparse streams are serviced every iteration, so no stream starves
 * another.  A network-product file tail can feed an owned store in addition.
 * The loop exits when every configured stream is inactive (file EOF reached or
 * client stopped), when the engine's maximum duration is reached, or on a stop
 * request (Ctrl+C).
 *
 * Also Application::runClosedLoopLive: the live user of a network-mode file
 * (network.closed_loop.live), which is the replay's user (app/ClosedLoopUser.hpp)
 * on the primary SBF stream and the product file as the producer writes it.
 */

#include "app/Application.hpp"
#include "math/TimeUtils.hpp"
#include "products/ProductCache.hpp"
#include "math/Coordinates.hpp"
#include "products/ProductResolver.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/NtripClient.hpp"
#include "realtime/TcpClient.hpp"
#include "realtime/RtcmStreamReader.hpp"
#include "sbf/SbfStreamReader.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "model/ModelGeometry.hpp"
#include "products/ProductCache.hpp"
#include "slip/MwSlipDetector.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "realtime/PaceClock.hpp"     // the shared clock of a live rehearsal (network.pace.*)
#include "realtime/PacedFrames.hpp"   // the SBF file's blocks passed on at the clock
#include "app/ClosedLoopUser.hpp"     // the live user of a network-mode file (network.closed_loop.live)
#include "products/LiveEphemerisStore.hpp"   // the wire's stamped broadcast records (A records)
#include "common/PppUtils.hpp"        // system names (the admission by processing.active_systems)
#include "realtime/ObsEpochAssembly.hpp"   // the SBF blocks (RTCM messages) of one epoch joined
#include "realtime/RtcmLiveInput.hpp"      // the live user's lock times and station messages of an RTCM stream
#include <algorithm>
#include <set>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>
#include <vector>
#include <fmt/format.h>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX            // keep windows.h from clobbering std::min/std::max (Eigen)
#  endif
#  include <windows.h>
#else
#  include <csignal>
#endif

namespace GnssProcessor {

namespace {

// Cooperative stop flag for the real-time poll loop.  A live TCP/NTRIP stream
// never reaches EOF, so an interrupt is the only way to end the session; this
// flag lets Ctrl+C unwind the loop normally (flush the final epoch, close trace
// files, shut down logging) instead of killing the process.  It is set from an
// async handler, so it must remain a plain atomic and nothing more.
std::atomic<bool> g_stop_requested{ false };

#ifdef _WIN32
// Console control handler (runs on its own OS-spawned thread).  Catches Ctrl+C,
// Ctrl+Break, and console-window close, logoff and shutdown.  std::signal does
// not see the close case, a common way to stop a console app, which would lose
// the trace tail.  Returning TRUE marks the event handled so the default
// terminator does not fire; a second Ctrl+C/Break (flag already set) returns
// FALSE so the default handler kills the process, the usual escalation.
BOOL WINAPI realtimeConsoleHandler(DWORD ctrl_type) {
    switch (ctrl_type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        return g_stop_requested.exchange(true) ? FALSE : TRUE;
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        g_stop_requested.store(true, std::memory_order_relaxed);
        return TRUE;
    default:
        return FALSE;
    }
}
#else
// POSIX: the handler performs one action, the atomic store, which is async-signal-safe.
void realtimeSignalHandler(int /*sig*/) {
    g_stop_requested.store(true, std::memory_order_relaxed);
}
#endif

// Install/remove the cooperative-stop handler around the poll loop.
void installStopHandler() {
#ifdef _WIN32
    SetConsoleCtrlHandler(realtimeConsoleHandler, TRUE);
#else
    std::signal(SIGINT,  realtimeSignalHandler);
    std::signal(SIGTERM, realtimeSignalHandler);
#endif
}
void removeStopHandler() {
#ifdef _WIN32
    SetConsoleCtrlHandler(realtimeConsoleHandler, FALSE);
#else
    std::signal(SIGINT,  SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);
#endif
}

/**
 * @brief Uniform byte-stream source backing an RTCM3 or SBF framer.
 *
 * Wraps an @c std::ifstream (binary dump replay), an @c NtripClient or a
 * @c TcpClient.  The realtime loop holds one of these per logical stream
 * (rover obs, optional SSR corrections, optional broadcast ephemeris) and
 * polls them round-robin without blocking on a single source.
 */
class RealtimeStream {
public:
    static std::unique_ptr<RealtimeStream> openFile(
        const std::string& label, const std::string& path) {
        auto s = std::unique_ptr<RealtimeStream>(new RealtimeStream(Kind::File, label));
        s->file_.open(path, std::ios::binary);
        s->path_ = path;
        if (!s->file_.is_open()) return nullptr;
        return s;
    }

    static std::unique_ptr<RealtimeStream> openNtrip(
        const std::string& label, const NtripConfig& cfg, LogManager& lm) {
        auto s = std::unique_ptr<RealtimeStream>(new RealtimeStream(Kind::Ntrip, label));
        s->ntrip_ = std::make_unique<NtripClient>(cfg, lm);
        if (!s->ntrip_->start()) return nullptr;
        return s;
    }

    static std::unique_ptr<RealtimeStream> openTcp(
        const std::string& label, const TcpConfig& cfg, LogManager& lm) {
        auto s = std::unique_ptr<RealtimeStream>(new RealtimeStream(Kind::Tcp, label));
        s->tcp_ = std::make_unique<TcpClient>(cfg, lm);
        if (!s->tcp_->start()) return nullptr;
        return s;
    }

    /// True while the source might still produce bytes.
    bool active() const {
        switch (kind_) {
        case Kind::File:  return !file_eof_;
        // A socket source is active while its client is running, whether or
        // not it is connected at the moment: the client reconnects internally,
        // and at startup isConnected() is false until the background thread
        // dials in.  Gating on isConnected() would let the poll loop exit
        // before the first byte (0 epochs) or on any transient drop.
        case Kind::Ntrip: return ntrip_ && ntrip_->isRunning();
        case Kind::Tcp:   return tcp_   && tcp_->isRunning();
        }
        return false;
    }

    /// Read up to @p max_bytes; @p timeout_ms applies only to socket sources.
    std::size_t read(std::vector<uint8_t>& out, std::size_t max_bytes, int timeout_ms) {
        switch (kind_) {
        case Kind::File: {
            out.resize(max_bytes);
            file_.read(reinterpret_cast<char*>(out.data()), max_bytes);
            const auto n = static_cast<std::size_t>(file_.gcount());
            out.resize(n);
            if (n == 0 || file_.eof()) file_eof_ = true;
            return n;
        }
        case Kind::Ntrip:
            return ntrip_ ? ntrip_->tryRead(out, max_bytes, timeout_ms) : 0;
        case Kind::Tcp:
            return tcp_   ? tcp_->tryRead(out, max_bytes, timeout_ms)   : 0;
        }
        return 0;
    }

    void stop() {
        if (ntrip_) ntrip_->stop();
        if (tcp_)   tcp_->stop();
        if (file_.is_open()) file_.close();
    }

    const std::string& label() const { return label_; }

private:
    enum class Kind { File, Ntrip, Tcp };
    explicit RealtimeStream(Kind k, std::string label)
        : kind_(k), label_(std::move(label)) {}

    Kind                          kind_;
    std::string                   label_;
    std::string                   path_;
    std::ifstream                 file_;
    bool                          file_eof_{false};
    std::unique_ptr<NtripClient>  ntrip_;
    std::unique_ptr<TcpClient>    tcp_;
};

/// Build the primary observation stream from RealTimeConfig.  @p netrc_path is the
/// configured netrc file (@c data_download.netrc_path) that supplies the NTRIP login when
/// the config has no password.
std::unique_ptr<RealtimeStream> openPrimary(const RealTimeConfig& rt,
                                            const std::filesystem::path& netrc_path,
                                            LogManager& lm) {
    auto log = lm.getLogger("main_log");
    if (rt.input_type == "file") {
        log->info("Realtime primary: file replay from {}", rt.input_path);
        auto s = RealtimeStream::openFile("primary", rt.input_path);
        if (!s) log->error("Failed to open RTCM replay file: {}", rt.input_path);
        return s;
    }
    if (rt.input_type == "ntrip") {
        NtripConfig cfg;
        cfg.host              = rt.ntrip_host;
        cfg.port              = rt.ntrip_port;
        cfg.mountpoint        = rt.ntrip_mountpoint;
        cfg.username          = rt.ntrip_user;
        cfg.password          = rt.ntrip_password;
        cfg.netrc_path        = netrc_path;
        cfg.nmea_gga          = rt.nmea_gga;
        cfg.reconnect_delay_s = rt.reconnect_delay_s;
        cfg.use_tls           = rt.ntrip_use_tls;
        cfg.tls_insecure      = rt.ntrip_tls_insecure;
        log->info("Realtime primary: NTRIP {}://{}:{}/{}",
                  cfg.use_tls ? "https" : "http", cfg.host, cfg.port, cfg.mountpoint);
        auto s = RealtimeStream::openNtrip("primary", cfg, lm);
        if (!s) log->error("Failed to start primary NTRIP client");
        return s;
    }
    if (rt.input_type == "tcp") {
        TcpConfig cfg;
        cfg.host              = rt.tcp_host;
        cfg.port              = rt.tcp_port;
        cfg.reconnect_delay_s = rt.reconnect_delay_s;
        cfg.silent_timeout_s  = rt.tcp_silent_timeout_s;
        log->info("Realtime primary: TCP {}:{}", cfg.host, cfg.port);
        auto s = RealtimeStream::openTcp("primary", cfg, lm);
        if (!s) log->error("Failed to start primary TCP client");
        return s;
    }
    log->error("Unsupported real-time input_type: '{}'", rt.input_type);
    return nullptr;
}

/// Build an optional auxiliary RTCM stream (SSR corrections or broadcast
/// ephemeris).  Both share the @c RealTimeConfig::Corrections transport
/// descriptor and route to @c feedRtcmFrame; only the @p label (used for the
/// stream tag and log lines) distinguishes them.  Templated on the config so
/// the @c Ephemeris alias resolves without an extra overload.  @p netrc_path is as for
/// @c openPrimary.
template <typename AuxCfg>
std::unique_ptr<RealtimeStream> openAuxRtcmStream(
    const char* label, const AuxCfg& cc, const std::filesystem::path& netrc_path,
    LogManager& lm) {
    auto log = lm.getLogger("main_log");
    if (cc.input_type == "file") {
        log->info("Realtime {}: file replay from {}", label, cc.input_path);
        auto s = RealtimeStream::openFile(label, cc.input_path);
        if (!s) log->error("Failed to open {} RTCM file: {}", label, cc.input_path);
        return s;
    }
    if (cc.input_type == "ntrip") {
        NtripConfig cfg;
        cfg.host              = cc.ntrip_host;
        cfg.port              = cc.ntrip_port;
        cfg.mountpoint        = cc.ntrip_mountpoint;
        cfg.username          = cc.ntrip_user;
        cfg.password          = cc.ntrip_password;
        cfg.netrc_path        = netrc_path;
        cfg.nmea_gga          = cc.nmea_gga;
        cfg.reconnect_delay_s = cc.reconnect_delay_s;
        cfg.use_tls           = cc.ntrip_use_tls;
        cfg.tls_insecure      = cc.ntrip_tls_insecure;
        log->info("Realtime {}: NTRIP {}://{}:{}/{}", label,
                  cfg.use_tls ? "https" : "http", cfg.host, cfg.port, cfg.mountpoint);
        auto s = RealtimeStream::openNtrip(label, cfg, lm);
        if (!s) log->error("Failed to start {} NTRIP client", label);
        return s;
    }
    if (cc.input_type == "tcp") {
        TcpConfig cfg;
        cfg.host              = cc.tcp_host;
        cfg.port              = cc.tcp_port;
        cfg.reconnect_delay_s = cc.reconnect_delay_s;
        cfg.silent_timeout_s  = cc.tcp_silent_timeout_s;
        log->info("Realtime {}: TCP {}:{}", label, cfg.host, cfg.port);
        auto s = RealtimeStream::openTcp(label, cfg, lm);
        if (!s) log->error("Failed to start {} TCP client", label);
        return s;
    }
    log->error("Unsupported {} input_type: '{}'", label, cc.input_type);
    return nullptr;
}

/// Drain a stream chunk into its framer, then dispatch every complete frame
/// to @p feed.  Generic over the framer (RtcmStreamReader / SbfStreamReader),
/// which share the feed()/nextFrame() contract, and over the per-frame sink so
/// the primary stream can route to feedRtcmFrame or feedSbfFrame by format.
template <typename Framer, typename FeedFn>
std::size_t pumpFrames(RealtimeStream& src, Framer& framer, FeedFn&& feed,
                       std::vector<uint8_t>& scratch, int timeout_ms,
                       std::size_t max_drain_bytes = (1u << 20)) {
    // Bounded drain: read whatever is already buffered this iteration, not a
    // single 4 KB chunk, so a high-rate obs stream cannot build a backlog faster
    // than it is consumed (a backlog makes live observations lag the corrections).
    // The first read honours the caller's timeout; later reads use timeout 0 and
    // take only what is present, so the poll loop does not stall.
    // max_drain_bytes caps one burst so the obs drain cannot occupy the whole
    // iteration and starve the sparse SSR/nav streams.
    constexpr std::size_t kChunk = 4096;
    std::size_t handled = 0, drained = 0;
    int to = timeout_ms;
    for (;;) {
        const std::size_t n = src.read(scratch, kChunk, to);
        if (n == 0) break;
        framer.feed(scratch.data(), n);
        while (auto frame = framer.nextFrame()) {
            feed(*frame);
            ++handled;
        }
        drained += n;
        if (n < kChunk || drained >= max_drain_bytes) break;  // buffer drained, or budget hit
        to = 0;
    }
    return handled;
}

} // namespace

int Application::runRealTime() {
    auto log = log_manager_.getLogger("main_log");
    log->info("Starting real-time processing mode");

    // The live user of a network-mode file runs from that file as the replay does (network.closed_loop.live,
    // runClosedLoopLive); app_mode real_time is the live path of a user-mode file.
    if (config_.isNetworkMode() && config_.getNetworkConfig().closed_loop.live) {
        log->error("network.closed_loop.live runs from the network-mode file as the replay does (app_mode post); "
                   "app_mode real_time is the live path of a user-mode file.");
        return 1;
    }

    if (!resolveData()) return 1;

    const auto& rt_config = config_.getRealTimeConfig();

    // --- Standalone network-product consumer (RTA-6/RTA-7) --------------------
    // A non-empty realtime.network_products_path arms a live product-file tail
    // feeding an SsrCorrectionStore owned here and injected into the engine.  The
    // processing.network_consumer profile applies the shared consumer couplings
    // (the same source as the closed-loop harness) before the engine is
    // constructed, so they shape the state vector.  Both default off; without
    // them the realtime path is byte-identical.
    const std::string& net_products_path = rt_config.network_products_path;
    const auto& ncc = config_.getNetworkConsumerConfig();
    const bool consumer_profile_on = ncc.enable && !net_products_path.empty();
    if (ncc.enable && net_products_path.empty())
        log->warn("processing.network_consumer.enable is set but "
                  "realtime.network_products_path is empty — no product source; "
                  "the profile is NOT applied.");
    if (consumer_profile_on)
        config_.applyNetworkConsumerProfile(log_manager_);

    // One-time warnings for a file-tail consumer profile: some correction channels
    // reach the wire only conditionally (σ) or not at all (in-process iono).  (T3d)
    if (consumer_profile_on) {
        if (config_.networkConsumePhaseBiasSigma())
            log->warn("Consumer: network.consume_phase_bias_sigma is on — the per-phase-bias σ "
                      "is received ONLY if the tailed producer emitted network.emit_phase_bias_sigma "
                      "(the P-record sigma= token, T3d); without it the σ is absent and the "
                      "R-inflation is inert.");
        if (config_.getNetworkConfig().closed_loop.consume_network_iono)
            log->warn("Consumer: consume_network_iono is on with a file-tail source — the SH-VTEC "
                      "slant iono is an IN-PROCESS supply (pushSlantIono) with NO product wire "
                      "record, so a file-tail consumer cannot receive it (the setting is inert here).");
    }

    // Declared before the engine so they outlive it (the engine holds a
    // non-owning pointer to the store via setSsrStore).
    std::unique_ptr<SsrCorrectionStore> network_store;
    std::unique_ptr<NetworkProductTail> product_tail;

    RealTimeEngine engine(config_, log_manager_);
    if (!engine.initialize()) {
        log->error("Failed to initialize real-time engine");
        return 1;
    }

    if (!net_products_path.empty()) {
        // The handover of network epochs (network.closed_loop.epoch_wait_s, card RGW version 2) runs on the replay
        // path; the live path needs the user's observation buffer first, so a wait is refused here.
        if (config_.getNetworkConfig().closed_loop.epoch_wait_s > 0.0)
            throw std::runtime_error("network.closed_loop.epoch_wait_s on the live path: the handover of network "
                                     "epochs needs the user's observation buffer, not yet built (the replay path "
                                     "runs it)");
        network_store = std::make_unique<SsrCorrectionStore>();
        // Opt-in: arm the code-domain band-wise bias fallback on the owned store
        // (RealTimeEngine::initialize arms it on the singleton).  (RTA-13)
        if (config_.ssrBiasBandFallback())
            network_store->setCodeBiasBandFallback(true);
        // Opt-in: arm the orbit/clock coherence skew budget on the owned store.
        // The network clock records this store serves carry the producer's orbit
        // echo, so the withhold policy is applied here.
        if (const double skew = ncc.orbit_clock_max_skew_s; skew > 0.0)
            network_store->setOrbitEchoMaxSkew(skew);
        // Start-of-file join: replaying the whole file so far reconstructs every
        // discontinuity counter exactly (as for a fresh consumer start); a
        // producer restart mid-session is handled by the tail's rotation reopen.
        product_tail  = std::make_unique<NetworkProductTail>(net_products_path);
        const bool consume_clock = consumer_profile_on ? ncc.clock : true;
        const bool consume_bias  = consumer_profile_on ? ncc.bias  : true;
        // Orbit-overlay routing (RTA-8(a)).  Without the profile the legacy
        // coupled routing is kept (orbit follows the clock; byte-identical).  With
        // the profile, orbit_source selects: "external" (default) pins the orbit
        // overlay on the singleton, which the external RTS corrections stream
        // fills, while clocks/biases come from the owned store; "network" points
        // it at the owned store (for a future orbit-bearing product).
        RealTimeEngine::SsrOrbitSource orbit_source =
            RealTimeEngine::SsrOrbitSource::FollowClock;
        if (consumer_profile_on)
            orbit_source = (ncc.orbit_source == "network")
                               ? RealTimeEngine::SsrOrbitSource::Network
                               : RealTimeEngine::SsrOrbitSource::External;
        engine.setSsrStore(network_store.get(), consume_clock, consume_bias, orbit_source);
        log->info("Realtime network products (RTA-6): tailing '{}' into an owned store "
                  "(consume clock {}, bias {}; orbit overlay {}; profile {}).",
                  net_products_path, consume_clock ? "on" : "off",
                  consume_bias ? "on" : "off",
                  orbit_source == RealTimeEngine::SsrOrbitSource::FollowClock
                      ? "coupled to clock (legacy)"
                      : (orbit_source == RealTimeEngine::SsrOrbitSource::Network
                             ? "owned store (network)"
                             : "singleton (external RTS)"),
                  consumer_profile_on ? "network_consumer" : "default flags");
        // Misconfiguration check (RTA-8(c)): network clocks are consumed while an
        // unfiltered external corrections stream still pushes clock content into
        // the singleton.  The singleton's clocks then shadow the network product
        // wherever the singleton is consulted (bias-only clock mode, the obs↔SSR
        // sync horizon, coverage census).  The remedy is to filter the stream.
        if (consumer_profile_on && ncc.orbit_source == "external"
            && rt_config.corrections.enabled && rt_config.corrections.accept == "all") {
            log->warn("Network-consumer profile is on with orbit_source=external, but the "
                      "external corrections stream has corrections_accept=\"all\" — its "
                      "1060/1066 clock content lands in the singleton store and may shadow "
                      "the network clock.  Set realtime.corrections.corrections_accept="
                      "\"orbit_only\" to ingest orbits (and URA) only.");
        }
    }
    // Effective AR MW-WL suppression: the profile resolution when active
    // (explicit override, else the closed-loop-equivalent derivation), otherwise
    // the standalone processing.ar_ignore_mw_wl key (default false: no change).
    engine.setArIgnoreMwWl(consumer_profile_on ? config_.networkConsumerArIgnoreMwWl()
                                               : config_.arIgnoreMwWl());

    // An NTRIP stream with no password in the config reads its login from this netrc file
    // (empty: ~/.netrc, then ~/_netrc), the file the CDDIS downloads use.
    const std::filesystem::path& netrc_path = config_.getDownloadConfig().netrc_path;

    auto primary = openPrimary(rt_config, netrc_path, log_manager_);
    if (!primary) return 1;

    std::unique_ptr<RealtimeStream> corrections;
    if (rt_config.corrections.enabled) {
        corrections = openAuxRtcmStream("corrections", rt_config.corrections, netrc_path,
                                        log_manager_);
        if (!corrections) {
            log->warn("Corrections stream failed to start; continuing with obs-only mode");
        }
    }

    // Optional third stream: dedicated broadcast ephemeris (nav) for an
    // obs-only station that carries no 1019/1020/etc.  It routes to
    // feedRtcmFrame like corrections, and decoded nav lands in LiveEphemerisStore.
    // Without it, an obs-only primary yields 0 epochs (no orbit/clock baseline
    // for SSR).
    std::unique_ptr<RealtimeStream> ephemeris;
    if (rt_config.ephemeris.enabled) {
        ephemeris = openAuxRtcmStream("ephemeris", rt_config.ephemeris, netrc_path,
                                      log_manager_);
        if (!ephemeris) {
            log->warn("Ephemeris stream failed to start; broadcast orbits/clocks "
                      "will be unavailable unless the primary carries nav");
        }
    }

    // Primary stream wire format: RTCM3 (default) or Septentrio SBF.  The
    // corrections (IGS-SSR) and ephemeris (nav) streams are always RTCM.
    const bool primary_sbf = (rt_config.input_format == "sbf");
    log->info("Real-time primary format: {}", primary_sbf ? "SBF" : "RTCM3");

    // A live rehearsal (network.pace.*): the primary SBF file's blocks are passed on when the shared clock reaches
    // their time, so the observations arrive at the producer's pace.  Off, nothing is held and nothing is read from
    // the clock.
    const PaceClock pace = paceClockOf(config_.getNetworkConfig().pace.get());
    if (pace.armed() && !(primary_sbf && rt_config.input_type == "file"))
        throw std::runtime_error("network.pace on the live path paces an SBF file input only (realtime.input_type "
                                 "\"file\", input_format \"sbf\")");
    PacedFrames paced;
    if (pace.armed()) engine.armOutputAge(pace);

    RtcmStreamReader   primary_rtcm;
    SbfStreamReader    primary_sbf_framer;
    RtcmStreamReader   corr_framer;
    RtcmStreamReader   eph_framer;
    std::vector<uint8_t> scratch;

    // Per-stream SSR ingest policies (RTA-8(b)), parsed and validated at config
    // load; the parse helper only translates the vetted string.  The primary
    // stream is not filtered: it carries obs/nav, and any SSR embedded in it
    // keeps the legacy unfiltered behaviour.
    const auto corr_policy =
        RealTimeEngine::parseSsrAcceptPolicy(rt_config.corrections.accept);
    const auto eph_policy =
        RealTimeEngine::parseSsrAcceptPolicy(rt_config.ephemeris.accept);

    // --- Startup / per-change S-contract check (RTA-7(c)) ---------------------
    // When the tail sees a contract (v2 header S line, or an RTA-5 re-broadcast
    // after a mid-file join), it is cross-checked against the consumer's declared
    // expectation.  A mismatch logs a warning and never aborts.  The check runs
    // once per contract change, keyed on the contract fields in contractFp; the
    // clock pivot is excluded, because a pivot-only refresh is a routine
    // handover.  The expectation is pivot-less (like the closed-loop per-receipt
    // check): the first received contract seeds it, overlaid with the profile's
    // optional expect_* pins, so a declared pin mismatches even on first
    // receipt.  The check runs on every consuming posture, with or without the
    // network_consumer profile: the legacy default-flags tail (profile off)
    // consumes clocks and biases as well, and the wind-up model-revision pin
    // below is a property of the binary, not of the operator profile, so a
    // pre-fix product must trip it on either path.
    SbasisContract contract_expectation;
    bool           have_contract_expectation = false;
    bool           warned_contract_absent    = false;
    std::string    last_contract_fp;
    // The wire carries the network's stamped broadcast records (S line brdcrec=1 on a "sp3+brdc:" wire): they are
    // this path's broadcast records, the receiver's own GPS, Galileo and BeiDou records are not inserted.
    bool           wire_brdc_records         = false;
    long long      wire_brdc_inserted        = 0;
    auto contractFp = [](const SbasisContract& c) {
        // The identity fields (frame/cepoch/atx/oref) are part of the key, so a
        // producer restart with a different frame or ATX counts as a contract
        // change and re-runs the check.  (RTA-12)
        // The code-jump and set-change channel flags and the wind-up mode are compared
        // by checkContract, so a receipt that changes only one of them must count as a
        // contract change as well.
        return fmt::format("{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}",
                           c.decl.reference_receiver_id, c.decl.bias_sign,
                           c.decl.windup_yaw_model_id,
                           static_cast<int>(c.decl.amb_datum),
                           static_cast<int>(c.decl.isb_datum),
                           c.decl.emit_code_bias,
                           static_cast<int>(c.decl.code_bias_datum),
                           c.disc_threshold_m, c.emit_clock_disc,
                           c.apriori_product_id, c.staleness_horizon_s,
                           c.generation_id,
                           c.frame_id, c.coord_epoch, c.atx_id, c.orbit_ref,
                           c.code_bias_jump_test, c.clock_disc_on_set_change,
                           c.windup_mode);
    };
    auto checkConsumerContract = [&](const SbasisContract& file_contract) {
        const std::string fp = contractFp(file_contract);
        if (fp == last_contract_fp) return;   // once per contract change
        last_contract_fp = fp;
        // A broadcast-referenced wire ("brdc:<nav>", a network on the broadcast orbit and clock): every correction
        // refers to the network's own broadcast records, which this live path does not receive (its records come
        // from the receiver or a caster, in another order and possibly another Galileo message).  It is refused
        // rather than run on records the corrections do not refer to.
        if (file_contract.apriori_product_id.rfind(kBrdcAprioriPrefix, 0) == 0) {
            log->error("Network products: the S line declares a broadcast orbit and clock a priori ('{}'{}); the live "
                       "path has no feed of the network's broadcast records, so the corrections cannot be applied. "
                       "Stopping.", file_contract.apriori_product_id,
                       file_contract.galileo_source.empty() ? std::string()
                                                            : ", Galileo " + file_contract.galileo_source);
            g_stop_requested.store(true, std::memory_order_relaxed);
            return;
        }
        // A native broadcast clock wire ("sp3+brdc:"): every clock record refers to the stamped broadcast record
        // (iode=), so a satellite whose stamped record the store does not hold is left out of the epoch
        // (RealTimeEngine::dropUnheldStamped); with the records on the wire (brdcrec=1) the store holds the
        // network's records only.
        if (isNbpAprioriId(file_contract.apriori_product_id)) {
            network_store->setStampedClockWire(true);
            if (file_contract.brdc_records && !wire_brdc_records) {
                wire_brdc_records = true;
                LiveEphemerisStore::getInstance().setReceiverRecords(false);
                log->info("Network products: native broadcast clock wire '{}' with its stamped records (brdcrec=1): "
                          "the broadcast records are the wire's, the receiver's own GPS, Galileo and BeiDou records "
                          "are not inserted.", file_contract.apriori_product_id);
            } else if (!file_contract.brdc_records) {
                log->warn("Network products: native broadcast clock wire '{}' without its stamped records: the "
                          "broadcast records are the receiver's, and a satellite whose stamped record the store does "
                          "not hold is left out.", file_contract.apriori_product_id);
            }
        }
        if (!have_contract_expectation) {
            contract_expectation = file_contract;              // adopt the first receipt...
            contract_expectation.decl.clock_pivot_sat.clear(); // ...pivot-less (pivots evolve)
            if (!ncc.expect_reference_receiver.empty())
                contract_expectation.decl.reference_receiver_id = ncc.expect_reference_receiver;
            if (!ncc.expect_apriori_product_id.empty())
                contract_expectation.apriori_product_id = ncc.expect_apriori_product_id;
            // Identity pins (RTA-12): a declared expectation overrides the adopted
            // first receipt, so a pinned frame/ATX/orbit-ref mismatches even on
            // the first contract (checkContract compares each only when the
            // expectation is non-empty).
            if (!ncc.expect_frame_id.empty())
                contract_expectation.frame_id = ncc.expect_frame_id;
            if (!ncc.expect_atx_id.empty())
                contract_expectation.atx_id = ncc.expect_atx_id;
            if (!ncc.expect_orbit_ref.empty())
                contract_expectation.orbit_ref = ncc.expect_orbit_ref;
            // Wind-up model: pinned to what this binary implements, not to the
            // adopted receipt.  Every other field above is a config pin that
            // falls back to the file's own value, so checkContract compares that
            // value with itself.  That is adequate for conventions the operator
            // chooses and gives no check for one the code fixes.  A pre-fix
            // product (windup_id "nominal") absorbed +2*phi_wu into its satellite
            // clocks and phase biases; consuming it with the corrected model is a
            // phase-frame mismatch with no other symptom, and this pin is the only
            // check that reports it.  See docs/record/SPEC_phase_windup_sign.md section 8
            // item 2.
            contract_expectation.decl.windup_yaw_model_id = kWindUpYawModelId;
            // The wind-up mode is pinned the same way, to the mode this consumer runs:
            // the construction id above says which formula, the mode says how it is
            // applied (off, wrapped per epoch, or accumulated), and a consumer on
            // another mode than the producer is in a different phase frame by whole
            // cycles, which its ambiguities absorb without a trace.  A producer that
            // does not declare a mode is accepted, since it cannot be verified.
            contract_expectation.windup_mode = windUpModeOf(config_);
            have_contract_expectation = true;
        }
        std::vector<std::string> mismatches;
        if (NetworkProductReader::checkContract(file_contract, contract_expectation,
                                                &mismatches)) {
            log->info("Network products: S-basis contract verified (ref rx '{}', "
                      "a-priori '{}', gid {}, wind-up mode {}).",
                      file_contract.decl.reference_receiver_id,
                      file_contract.apriori_product_id, file_contract.generation_id,
                      file_contract.windup_mode.empty()
                          ? "undeclared by the producer, unverified; this consumer runs '" +
                                contract_expectation.windup_mode + "'"
                          : "'" + file_contract.windup_mode + "'");
        } else {
            std::string joined;
            for (const auto& m : mismatches) {
                if (!joined.empty()) joined += "; ";
                joined += m;
            }
            log->warn("Network products: S-basis contract MISMATCH against the consumer "
                      "expectation — products may be in an incompatible frame (integer "
                      "recovery / counter replay compromised).  Continuing anyway.  {}",
                      joined);
        }
    };

    // Install the Ctrl+C / termination handler so a live stream can be ended
    // cleanly.  The flag is reset first in case runRealTime is re-entered.
    g_stop_requested.store(false, std::memory_order_relaxed);
    installStopHandler();
    log->info("Real-time session running — press Ctrl+C to stop");

    const auto wall_start = std::chrono::high_resolution_clock::now();
    // Last product-tail poll instant; throttles the file stat to ~5 Hz.  (RTA-6)
    auto last_tail_poll = std::chrono::steady_clock::now() - std::chrono::seconds(1);
    // Content-epoch key (week·604800+tow) of the last producer heartbeat pushed
    // into the owned store, so each H record is forwarded once (-1 = none yet).
    // (RTA-10)
    double last_status_pushed_s = -1.0;

    // Single-threaded multi-source poll loop.  Each iteration drains each
    // active source (the primary up to pumpFrames' byte budget, the
    // corrections and ephemeris streams one 4 KB chunk), frames the bytes, and
    // dispatches the frames to the engine, then polls the product tail.  When
    // no frame and no product record was handled this iteration, the loop
    // sleeps 1 ms to avoid a busy spin (file replay: streams are exhausted;
    // NTRIP/TCP: tryRead has already waited internally).  A stop request
    // (Ctrl+C) or the engine's maximum duration ends the loop so the flush/stop
    // below runs.
    while (!g_stop_requested.load(std::memory_order_relaxed)
           && !engine.maxDurationReached()
           && (primary->active() || (corrections && corrections->active())
                                 || (ephemeris   && ephemeris->active()) || !paced.held.empty())) {
        std::size_t produced = 0;

        if (pace.armed()) {
            // Read ahead only a little beyond the clock; pass on what the clock has reached.
            if (primary->active() && pacedWantsMore(paced, pace.dataAt(paceWallNow())))
                produced += pumpFrames(*primary, primary_sbf_framer,
                    [&](const std::vector<uint8_t>& f) { pacedHold(paced, f); }, scratch, 0);
            produced += pacedRelease(paced, pace.dataAt(paceWallNow()),
                                     [&](const std::vector<uint8_t>& f) { engine.feedSbfFrame(f); });
        } else if (primary->active()) {
            // File replay polls with no extra delay (read returns
            // immediately on EOF); sockets poll with a short timeout (50 ms)
            // so the other streams get serviced.
            const int timeout_ms = (rt_config.input_type == "file") ? 0 : 50;
            if (primary_sbf) {
                produced += pumpFrames(*primary, primary_sbf_framer,
                    [&](const std::vector<uint8_t>& f) { engine.feedSbfFrame(f); },
                    scratch, timeout_ms);
            } else {
                // Forward the framer-boundary receipt stamp so the engine can
                // account sub-second receive→process latency.  (RTB-1(b))
                produced += pumpFrames(*primary, primary_rtcm,
                    [&](const std::vector<uint8_t>& f) {
                        engine.feedRtcmFrame(f, RealTimeEngine::SsrAcceptPolicy::All,
                                             primary_rtcm.lastFrameReceipt());
                    },
                    scratch, timeout_ms);
            }
        }
        if (corrections && corrections->active()) {
            const int timeout_ms = (rt_config.corrections.input_type == "file") ? 0 : 50;
            // Single chunk (max_drain_bytes=4096): SSR is sparse but required;
            // it is serviced every iteration and not throttled by the obs drain.
            // Frames from this stream carry its ingest accept policy (RTA-8(b))
            // and the framer-boundary receipt stamp (RTB-1(b)).
            produced += pumpFrames(*corrections, corr_framer,
                [&](const std::vector<uint8_t>& f) {
                    engine.feedRtcmFrame(f, corr_policy, corr_framer.lastFrameReceipt());
                },
                scratch, timeout_ms, 4096);
        }
        if (ephemeris && ephemeris->active()) {
            const int timeout_ms = (rt_config.ephemeris.input_type == "file") ? 0 : 50;
            // Single chunk, as for corrections: broadcast nav is sparse and is
            // serviced every iteration so the obs drain cannot starve it.
            produced += pumpFrames(*ephemeris, eph_framer,
                [&](const std::vector<uint8_t>& f) {
                    engine.feedRtcmFrame(f, eph_policy, eph_framer.lastFrameReceipt());
                },
                scratch, timeout_ms, 4096);
        }
        // Poll the live network-product tail (RTA-6), throttled to ~5 Hz (200 ms):
        // the product cadence is seconds, and a fast file-replay loop would
        // otherwise stat the file thousands of times a second.  New epochs go
        // into the owned store, then the engine's obs↔SSR hold buffer is woken
        // as an RTCM SSR push would wake it (notifyProductsAdvanced ->
        // drainHeldObs).
        if (product_tail) {
            const auto now = std::chrono::steady_clock::now();
            if (now - last_tail_poll >= std::chrono::milliseconds(200)) {
                last_tail_poll = now;
                const auto new_products = product_tail->pollInto(*network_store);
                if (!new_products.empty()) {
                    produced += new_products.size();
                    log->debug("Network products: {} new epoch(s) from tail "
                               "(store size {}).",
                               new_products.size(), network_store->size());
                    engine.notifyProductsAdvanced();   // product-arrival wake (RTA-6(d))
                    for (const auto& rec : new_products) {
                        if (rec.contract_refresh.present)
                            checkConsumerContract(rec.contract_refresh);
                        // The network's stamped broadcast records of this epoch (A records), in file order.
                        if (wire_brdc_records)
                            for (const auto& eph : rec.brdc_records) {
                                LiveEphemerisStore::getInstance().insertTransmitted(eph);
                                ++wire_brdc_inserted;
                            }
                    }
                    // A v1 / S-less wire never reaches checkConsumerContract, so
                    // its conventions, the wind-up model revision in particular,
                    // are never checked.  One warning is logged: a pre-fix
                    // product (windup_id "nominal", +2*phi_wu absorbed into its
                    // clocks and phase biases) cannot be told apart on such a
                    // wire.  See docs/record/SPEC_phase_windup_sign.md §8.
                    if (last_contract_fp.empty() && !warned_contract_absent) {
                        warned_contract_absent = true;
                        log->warn("Network products: stream carries no S-basis "
                                  "contract (v1 wire) — conventions are "
                                  "UNVERIFIABLE, including the carrier-phase "
                                  "wind-up model revision (this binary: '{}'). "
                                  "A pre-fix product is indistinguishable here; "
                                  "re-emit with a v2 producer to make the frame "
                                  "checkable.", kWindUpYawModelId);
                    }
                }
                // Forward the producer's epoch-status heartbeat (H record) into the
                // owned store (RTA-10).  The tail's latest-status surface is read
                // rather than the per-record field, because the H of a fully withheld
                // epoch completes no product record: new_products can be empty while
                // the producer is withholding, which is when the consumer needs the
                // status.  Keyed on the heartbeat's content epoch so each H is pushed
                // once; the engine logs one line per status transition from the store.
                if (const auto hst = product_tail->lastStatus()) {
                    const double hkey = hst->time.week * 604800.0 + hst->time.tow;
                    if (hkey != last_status_pushed_s) {
                        last_status_pushed_s = hkey;
                        network_store->setProducerStatus(*hst);
                    }
                }
            }
        }
        if (produced == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // Every stream went inactive (file EOF / client stopped), the maximum
    // duration was reached, or a stop was requested.  Restore the default signal
    // disposition (a second Ctrl+C during teardown then kills the process) and
    // submit the final buffered epoch before teardown so the last observations
    // and trace rows are kept.
    removeStopHandler();
    if (g_stop_requested.load(std::memory_order_relaxed))
        log->info("Stop requested (Ctrl+C) — flushing and shutting down cleanly");
    else if (engine.maxDurationReached())
        log->info("Max processing duration reached — flushing and shutting down cleanly");

    engine.flush();
    if (pace.armed()) log->info("{}", pacedRunEndLine(paced, pace.speed));

    primary->stop();
    if (corrections) corrections->stop();
    if (ephemeris)   ephemeris->stop();

    const auto wall_end = std::chrono::high_resolution_clock::now();
    const auto dur_ms   = std::chrono::duration_cast<std::chrono::milliseconds>(
                            wall_end - wall_start).count();
    const uint64_t pframes    = primary_sbf ? primary_sbf_framer.framesExtracted()
                                            : primary_rtcm.framesExtracted();
    const uint64_t pdiscarded = primary_sbf ? primary_sbf_framer.bytesDiscarded()
                                            : primary_rtcm.bytesDiscarded();
    log->info("Real-time session ended: {} epochs, {} ms wall, primary frames={}/discarded={}, "
              "corrections frames={}/discarded={}, ephemeris frames={}/discarded={}",
              engine.epochCount(), dur_ms,
              pframes, pdiscarded,
              corr_framer.framesExtracted(), corr_framer.bytesDiscarded(),
              eph_framer.framesExtracted(),  eph_framer.bytesDiscarded());
    if (wire_brdc_records)
        log->info("Network products: {} broadcast record(s) from the wire inserted into the store; {} receiver "
                  "record(s) ignored.", wire_brdc_inserted,
                  LiveEphemerisStore::getInstance().receiverRecordsIgnored());

    return 0;
}

int Application::runClosedLoopLive() {
    auto log = log_manager_.getLogger("main_log");
    const auto& nc = config_.getNetworkConfig();
    const ClosedLoopConfig& cl = nc.closed_loop;
    const auto& rt = config_.getRealTimeConfig();
    const std::string where = rt.input_type == "file" ? rt.input_path
                            : rt.input_type == "tcp"  ? fmt::format("{}:{}", rt.tcp_host, rt.tcp_port)
                                                      : fmt::format("{}:{}/{}", rt.ntrip_host, rt.ntrip_port,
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
    std::vector<NetworkProductRecord> first;
    {
        constexpr double kHeadWaitS = 900.0;
        const auto t0 = std::chrono::steady_clock::now();
        auto last_note = t0;
        for (;;) {
            first = tail.poll();
            if (!first.empty()) break;
            const auto now = std::chrono::steady_clock::now();
            if (g_stop_requested.load(std::memory_order_relaxed)
                || std::chrono::duration<double>(now - t0).count() > kHeadWaitS) {
                removeStopHandler();
                log->error("Live user: no complete record in '{}' after {:.0f} s.", cl.replay_products_path,
                           std::chrono::duration<double>(now - t0).count());
                return 1;
            }
            if (std::chrono::duration<double>(now - last_note).count() >= 30.0) {
                last_note = now;
                log->info("Live user: waiting for the first record of '{}'.", cl.replay_products_path);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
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
    const std::set<std::string> active(active_list.begin(), active_list.end());
    // An epoch closes on the receiver's last block of its time (realtime/ObsEpochAssembly.hpp), with a time-out when
    // a block is lost: on the shared clock's data time when paced, on the wall on a live stream; the blocks of an
    // unpaced file are not timed and have none.
    ObsEpochAssembly assembly;
    assembly.timeout_s = (pace.armed() || rt.input_type != "file") ? kObsEpochCloseTimeoutS : 0.0;
    if (rtcm) assembly.end_block_name = "end-of-epoch mark (an MSM with the multiple-message bit, DF393, clear)";
    const auto close_wall0 = std::chrono::steady_clock::now();
    const auto close_clock = [&]() -> double {
        if (pace.armed()) return pace.dataAt(paceWallNow());
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - close_wall0).count();
    };
    std::size_t n_inactive = 0;
    bool window_open = true;
    const auto to_user = [&](ObsEpoch ep) {
        std::vector<RinexObservation>& obs = ep.obs;
        const auto keep_end = std::remove_if(obs.begin(), obs.end(), [&](const RinexObservation& o) {
            return active.count(PppUtils::getSystemString(o.system)) == 0;
        });
        n_inactive += static_cast<std::size_t>(obs.end() - keep_end);
        obs.erase(keep_end, obs.end());
        ClosedLoopUserEpoch epoch;
        epoch.time = ep.time;
        epoch.obs = std::move(obs);
        window_open = closedLoopUserEpoch(*user, std::move(epoch));
    };
    const auto on_block = [&](const std::vector<uint8_t>& f) {
        if (!window_open) return;
        const int kind = sbfBlockNumber(f);
        if (kind == kSbfEndOfMeas) {   // the receiver's mark that the blocks of its epoch are all sent
            double t = 0.0;
            if (sbfBlockSeconds(f, t))
                if (auto done = obsEpochEndBlock(assembly, t)) to_user(std::move(*done));
            return;
        }
        std::vector<RinexObservation> obs = user->engine->decodeSbfFrame(f);
        if (obs.empty()) return;
        for (ObsEpoch& done : obsEpochAdd(assembly, std::move(obs), kind, close_clock()))
            if (window_open) to_user(std::move(done));
    };
    // An RTCM stream: the loss-of-lock bits from the lock times (always), the receiver's station messages compared
    // with the header (never applied), MSM6 refused aloud, the inactive systems' observations removed before the
    // epochs are joined (a system on another time base would split an epoch) while their end-of-epoch mark counts.
    LockTimeTracker lock_tracker;
    LockLossCounts lock_counts;
    StationStreamCheck station_check;
    station_check.antenna = antennaTypeWords(user->engine->receiverAntennaType());
    station_check.arp = user->engine->headerArpPosition();
    station_check.height_m = user->engine->headerAntennaDeltaHen().x();
    long long n_msm6 = 0, n_navigation = 0;
    const auto on_rtcm = [&](const std::vector<uint8_t>& f) {
        if (!window_open) return;
        RtcmLiveFrame fr = user->engine->decodeRtcmFrame(f);
        n_navigation += static_cast<long long>(fr.navigation);
        for (const RtcmReceiverAntennaDescriptor& d : fr.descriptors)
            if (auto line = stationCheck1033(station_check, d)) log->warn("Live user: {}.", *line);
        for (const RtcmStationCoords& s : fr.station_coords)
            if (auto line = stationCheck1006(station_check, s)) log->warn("Live user: {}.", *line);
        if (isRtcmMsm6Type(fr.msg_type)) {
            if (n_msm6++ == 0)
                log->error("Live user: RTCM {} is an MSM6, which this user does not decode: its observations are "
                           "refused (set the receiver to send MSM7, or MSM5).", fr.msg_type);
            return;
        }
        if (!fr.msm) return;
        const auto keep_end = std::remove_if(fr.obs.begin(), fr.obs.end(), [&](const RinexObservation& o) {
            return active.count(PppUtils::getSystemString(o.system)) == 0;
        });
        n_inactive += static_cast<std::size_t>(fr.obs.end() - keep_end);
        fr.obs.erase(keep_end, fr.obs.end());
        markLockTimeLosses(lock_tracker, fr.obs, lock_counts);
        if (!fr.obs.empty())
            for (ObsEpoch& done : obsEpochAdd(assembly, std::move(fr.obs), fr.msg_type, close_clock()))
                if (window_open) to_user(std::move(done));
        if (!fr.msm->multi_message && window_open)
            if (auto done = obsEpochEndBlock(assembly, TimeUtils::continuousGpsSeconds(fr.msm->epoch_time)))
                to_user(std::move(*done));
    };
    const auto on_frame = [&](const std::vector<uint8_t>& f) {
        if (rtcm) on_rtcm(f);
        else on_block(f);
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
    while (!g_stop_requested.load(std::memory_order_relaxed) && window_open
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
        if (window_open)
            if (auto due = obsEpochDue(assembly, close_clock())) {
                to_user(std::move(*due));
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
    if (window_open)
        if (auto last = obsEpochFlush(assembly)) to_user(std::move(*last));
    poll_tail();   // the records written meanwhile
    primary->stop();

    log->info("Live user: {} {} with observations joined into {} epoch(s): {} block(s) of an epoch already "
              "open adding {} observable(s), {} observable(s) held by two blocks (the first value kept, the flags "
              "OR-ed), {} late block(s) dropped; observations of inactive systems removed: {}; {} ms wall, primary "
              "frames {}, bytes discarded {}.", assembly.blocks, rtcm ? "RTCM MSM message(s)" : "SBF block(s)",
              assembly.epochs, assembly.joined_blocks,
              assembly.joined_values, assembly.repeated_values, assembly.late_blocks, n_inactive,
              std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - wall_start)
                  .count(),
              rtcm ? rtcm_framer.framesExtracted() : sbf_framer.framesExtracted(),
              rtcm ? rtcm_framer.bytesDiscarded() : sbf_framer.bytesDiscarded());
    log->info("Live user: {}.", obsEpochClosingLine(assembly));
    if (rtcm) {
        log->info("Live user: {}.", lockLossLine(lock_counts));
        log->info("Live user: {}; {} broadcast record(s) put into the live store; {} MSM6 message(s) refused.",
                  stationCheckLine(station_check), n_navigation, n_msm6);
    }
    const int rc = closedLoopUserEnd(*user);
    user->engine->logOutputAgeSummary();
    if (pace.armed()) log->info("{}", pacedRunEndLine(paced, pace.speed));
    return rc;
}

} // namespace GnssProcessor
