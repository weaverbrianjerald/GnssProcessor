#pragma once
/**
 * @file RealtimeStream.hpp
 * @brief The byte sources of a streaming run (dump file, NTRIP, TCP), how the configuration opens them, and the pump
 *        that turns their bytes into frames.
 *
 * Used by @c Application::runRealTime and @c Application::runClosedLoopLive.
 */
#include "config/GnssConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "realtime/NtripClient.hpp"
#include "realtime/TcpClient.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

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
                                            LogManager& lm);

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

} // namespace GnssProcessor
