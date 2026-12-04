/**
 * @file PhaseBiasQClass.cpp
 * @brief The satellite phase bias's process-noise classes by (block, band): the setup resolution of the blocks and
 *        the per-column rate (see network/carry/PhaseBiasQClass.hpp).
 */

#include "network/carry/PhaseBiasQClass.hpp"

#include "common/GnssIdentity.hpp"   // systemFromLetter
#include "model/Antenna.hpp"         // Antenna::selectSatelliteEntry
#include "model/SatAttitude.hpp"     // SatAttitude::blockAttitudeLaw (the block label of an antenna entry)
#include "network/driver/Run.hpp"
#include "network/state/RunContext.hpp"
#include "products/ProductCache.hpp"
#include "config/NetworkConfigTypes.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <utility>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

namespace GnssProcessor {

namespace {

/// A block name as compared: spaces removed, upper case ("BLOCK IIF" and the antenna label "BLOCKIIF" match).
std::string blockKey(const std::string& b) {
    std::string out;
    for (char ch : b)
        if (ch != ' ') out += static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return out;
}

}  // namespace

double networkPhaseBiasQ(const std::vector<NetworkPbQClass>& classes, const net::SatTable& sats,
                         const std::string& sat, const std::string& signal, double q_default) {
    if (sat.empty() || signal.size() < 2) return q_default;
    // The in-run band-5 drift (network/carry/PhaseBiasDrift.hpp): a drifting satellite's band-5 column takes its
    // measured rate, before any class.  Absent (unarmed, or the satellite never tested): no change.
    if (signal[1] == '5')
        if (const PbDriftSat* d = net::getSat(sats, sat, &net::SatelliteState::pb_drift); d != nullptr && d->drifting)
            return std::max(q_default, d->q_m2ps);
    if (classes.empty()) return q_default;
    const std::string* block = net::getSat(sats, sat, &net::SatelliteState::block);
    if (block == nullptr) return q_default;
    for (const NetworkPbQClass& c : classes)
        if (c.system == sat[0] && c.band == signal[1] && blockKey(c.block) == blockKey(*block)) return c.q_m2ps;
    return q_default;
}

void networkPhaseBiasQClassArm(NetworkRun& run) {
    NetworkRunContext& ctx = run.ctx;
    const std::vector<NetworkPbQClass>& classes = ctx.knobs.pb_q_classes;
    const double window_t0_s = run.setup.window_t0_s;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    net::NetworkEntities& entities = ctx.entities;   // written: sats
    // ---- End of the bindings ----
    if (classes.empty()) return;
    const std::vector<AntennaData>& antennas = ProductCache::getInstance().getAntennas();
    const int week = static_cast<int>(std::floor(window_t0_s / 604800.0));
    const GnssTime t0{week, window_t0_s - 604800.0 * week};
    std::map<char, bool> done;
    for (const NetworkPbQClass& c : classes) {
        if (done[c.system]) continue;
        done[c.system] = true;
        for (int prn = 1; prn <= 63; ++prn) {
            const std::string sat = fmt::format("{}{:02d}", c.system, prn);
            const AntennaData* e = Antenna::selectSatelliteEntry(antennas, sat, t0, nullptr, nullptr);
            // The entry's block label ("BLOCKIIF" from "G08_BLOCKIIF_G048"), as the attitude law reads it.
            if (e == nullptr || e->type.empty()) continue;
            const std::string label = SatAttitude::blockAttitudeLaw(systemFromLetter(c.system), e->type).block;
            if (!label.empty()) net::putSat(entities, sat, &net::SatelliteState::block) = label;
        }
    }
    for (const NetworkPbQClass& c : classes) {
        std::string members;
        int n = 0;
        for (int prn = 1; prn <= 63; ++prn) {
            const std::string sat = fmt::format("{}{:02d}", c.system, prn);
            const std::string* b = net::getSat(std::as_const(entities.sats), sat, &net::SatelliteState::block);
            if (b != nullptr && blockKey(*b) == blockKey(c.block)) {
                members += (members.empty() ? "" : " ") + sat;
                ++n;
            }
        }
        if (n == 0)
            log->warn("Network (phase-bias q classes): the class {} '{}' band {} covers NO satellite: the antenna "
                      "file names no satellite of that block at the run's start, so every column keeps "
                      "filter.process_noise.sat_phase_bias_q {:.3g} m^2/s.",
                      c.system, c.block, c.band, ctx.knobs.q_pb);
        else
            log->info("Network (phase-bias q classes): {} '{}' band {}: q {:.3g} m^2/s (others {:.3g}) on {} "
                      "satellite(s): {}", c.system, c.block, c.band, c.q_m2ps, ctx.knobs.q_pb, n, members);
    }
}

}  // namespace GnssProcessor
