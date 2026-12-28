/**
 * @file RealtimeStream.cpp
 * @brief Opening the streams of a streaming run (see realtime/RealtimeStream.hpp).
 */

#include "realtime/RealtimeStream.hpp"
#include "logging/HostForLog.hpp"

#include <fmt/format.h>

namespace GnssProcessor {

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
                  cfg.use_tls ? "https" : "http", hostForLog(cfg.host), cfg.port, cfg.mountpoint);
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
        log->info("Realtime primary: TCP {}:{}", hostForLog(cfg.host), cfg.port);
        auto s = RealtimeStream::openTcp("primary", cfg, lm);
        if (!s) log->error("Failed to start primary TCP client");
        return s;
    }
    log->error("Unsupported real-time input_type: '{}'", rt.input_type);
    return nullptr;
}

std::unique_ptr<RealtimeStream> openAuxRtcmStream(
    const char* label, const RealTimeConfig::Corrections& cc, const std::filesystem::path& netrc_path,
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
                  cfg.use_tls ? "https" : "http", hostForLog(cfg.host), cfg.port, cfg.mountpoint);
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
        log->info("Realtime {}: TCP {}:{}", label, hostForLog(cfg.host), cfg.port);
        auto s = RealtimeStream::openTcp(label, cfg, lm);
        if (!s) log->error("Failed to start {} TCP client", label);
        return s;
    }
    log->error("Unsupported {} input_type: '{}'", label, cc.input_type);
    return nullptr;
}

} // namespace GnssProcessor
