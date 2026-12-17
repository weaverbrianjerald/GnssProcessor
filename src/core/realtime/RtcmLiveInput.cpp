/**
 * @file RtcmLiveInput.cpp
 * @brief The live user's RTCM input besides its epochs (see realtime/RtcmLiveInput.hpp).
 */
#include "realtime/RtcmLiveInput.hpp"

#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"

#include <fmt/format.h>

#include <cmath>
#include <sstream>

namespace GnssProcessor {

void markLockTimeLosses(LockTimeTracker& tracker, std::vector<RinexObservation>& obs, LockLossCounts& counts) {
    for (RinexObservation& o : obs) {
        const double t_s = TimeUtils::continuousGpsSeconds(o.time);
        for (const auto& [code, lock_ms] : o.lock_time_ms) {
            ++counts.values;
            switch (tracker.updateTimed("", o.satellite, code, lock_ms, t_s)) {
                case LockLoss::None: continue;
                case LockLoss::Decreased: ++counts.decreased; break;
                case LockLoss::ZeroTwice: ++counts.zero_twice; break;
                case LockLoss::ShorterThanInterval: ++counts.shorter_than_interval; break;
            }
            o.lli_flags[code] |= 0x1;
        }
    }
}

std::string lockLossLine(const LockLossCounts& c) {
    return fmt::format("loss of lock from the MSM lock times: {} lock time(s) read, the bit set {} time(s): {} lock "
                       "time(s) decreased, {} zero twice, {} shorter than the time since the signal's previous epoch",
                       c.values, c.decreased + c.zero_twice + c.shorter_than_interval, c.decreased, c.zero_twice,
                       c.shorter_than_interval);
}

std::string antennaTypeWords(const std::string& type) {
    std::istringstream in(type);
    std::string model, radome;
    in >> model >> radome;
    if (model.empty()) return {};
    return model + " " + (radome.empty() ? std::string("NONE") : radome);
}

std::optional<std::string> stationCheck1033(StationStreamCheck& c, const RtcmReceiverAntennaDescriptor& d) {
    ++c.n_1033;
    const std::string sent = antennaTypeWords(d.antenna_descriptor);
    if (sent == c.antenna) return std::nullopt;
    ++c.antenna_differs;
    if (sent == c.last_antenna) return std::nullopt;
    c.last_antenna = sent;
    return fmt::format("the receiver's RTCM 1033 names the antenna '{}' (descriptor '{}', receiver '{}'), the station "
                       "entry '{}': the entry's is used; check the antenna of the station", sent,
                       d.antenna_descriptor, d.receiver_type, c.antenna);
}

std::optional<std::string> stationCheck1006(StationStreamCheck& c, const RtcmStationCoords& s) {
    ++c.n_1006;
    const double d_arp = (s.arp_ecef - c.arp).norm();
    const bool arp_off = d_arp > kStationArpToleranceM;
    const bool height_off = s.has_height && std::abs(s.antenna_height - c.height_m) > kStationHeightToleranceM;
    if (!arp_off && !height_off) return std::nullopt;
    ++c.position_differs;
    const bool same_arp = c.last_arp && (s.arp_ecef - *c.last_arp).norm() <= 1e-3;
    const bool same_height = !s.has_height || (c.last_height_m && std::abs(s.antenna_height - *c.last_height_m) <= 1e-4);
    if (same_arp && same_height) return std::nullopt;
    c.last_arp = s.arp_ecef;
    if (s.has_height) c.last_height_m = s.antenna_height;
    const Eigen::Vector3d enu = Coordinates::ecefToEnu(s.arp_ecef - c.arp, Coordinates::ecefToLlh(c.arp));
    return fmt::format("the receiver's RTCM {} puts the antenna reference point {:.3f} m from the station entry's "
                       "(east {:.3f}, north {:.3f}, up {:.3f} m){}: the entry's a priori and delta H are used; check "
                       "the receiver's reference position and antenna height", s.has_height ? 1006 : 1005, d_arp,
                       enu.x(), enu.y(), enu.z(),
                       s.has_height ? fmt::format(", antenna height {:.4f} m against delta H {:.4f} m",
                                                  s.antenna_height, c.height_m)
                                    : std::string());
}

std::string stationCheckLine(const StationStreamCheck& c) {
    return fmt::format("the receiver's station messages: {} RTCM 1033, {} naming another antenna than '{}'; {} RTCM "
                       "1005/1006, {} more than {:g} m (or a height more than {:g} m) from the station entry; neither "
                       "is applied", c.n_1033, c.antenna_differs, c.antenna, c.n_1006, c.position_differs,
                       kStationArpToleranceM, kStationHeightToleranceM);
}

}  // namespace GnssProcessor
