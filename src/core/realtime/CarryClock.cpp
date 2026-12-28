#include "realtime/CarryClock.hpp"

#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"   // ssrReferenceTime
#include "rtcm/RtcmTypes.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace GnssProcessor {

namespace {

/// Two epochs within this are one (s).
constexpr double kSameEpochS = 1e-3;

bool sameEpoch(double a_s, double b_s) { return std::abs(a_s - b_s) < kSameEpochS; }

double median(std::vector<double> v) {
    const std::size_t mid = v.size() / 2;
    std::sort(v.begin(), v.end());
    return v.size() % 2 == 1 ? v[mid] : 0.5 * (v[mid - 1] + v[mid]);
}

}  // namespace

double CarryClock::at(double t_s) const {
    const double dt = t_s - t0_s;
    return c0_m + c1_m_s * dt + c2_m_s2 * dt * dt;
}

CarryClock carryClockOf(const SsrClockCorrection& rec) {
    CarryClock c;
    c.c0_m = rec.c0;
    c.c1_m_s = rec.c1;
    c.c2_m_s2 = rec.c2;
    c.t0_s = TimeUtils::continuousGpsSeconds(ssrReferenceTime(rec.epoch_time, rec.update_interval_s));
    c.record_s = TimeUtils::continuousGpsSeconds(rec.epoch_time);
    c.solve_s = rec.solve_time.week != 0 ? TimeUtils::continuousGpsSeconds(rec.solve_time) : c.record_s;
    c.disc = rec.disc_counter;
    c.iode = rec.iode;
    return c;
}

CarryClockMoves carryClockMoves(const std::map<std::string, CarryClock>& at_anchor, const std::map<std::string, CarryClock>& now,
                                const std::map<std::string, char>& letters, double anchor_t_s) {
    struct System {
        std::vector<std::string> sats;
        double newest_s{ -std::numeric_limits<double>::infinity() };
        std::vector<double> own;
    };
    std::map<char, System> systems;
    for (const auto& [sat, letter] : letters) {
        System& s = systems[letter];
        s.sats.push_back(sat);
        if (const auto n = now.find(sat); n != now.end()) s.newest_s = std::max(s.newest_s, n->second.record_s);
    }
    CarryClockMoves out;
    for (auto& [letter, s] : systems) {
        std::map<std::string, double> own;
        for (const std::string& sat : s.sats) {
            const auto n = now.find(sat);
            const auto a = at_anchor.find(sat);
            if (n == now.end() || a == at_anchor.end() || !sameEpoch(n->second.record_s, s.newest_s)) continue;
            if (!sameEpoch(n->second.solve_s, a->second.solve_s) || n->second.disc != a->second.disc || n->second.iode != a->second.iode) continue;
            const double shift = n->second.at(anchor_t_s) - a->second.at(anchor_t_s);
            if (std::isfinite(shift)) own[sat] = shift;
        }
        if (own.empty() || 2 * own.size() < s.sats.size()) continue;
        for (const auto& [sat, shift] : own) s.own.push_back(shift);
        const double common = median(s.own);
        for (const std::string& sat : s.sats) {
            const auto o = own.find(sat);
            out.shift_m[sat] = o != own.end() ? o->second : common;
            if (o == own.end()) continue;
            out.own.insert(sat);
            out.largest_m = std::max(out.largest_m, std::abs(o->second - common));
        }
    }
    return out;
}

}  // namespace GnssProcessor
