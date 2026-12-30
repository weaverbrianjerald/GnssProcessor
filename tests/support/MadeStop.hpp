#pragma once
/**
 * @file MadeStop.hpp
 * @brief The values of a made-up stop: a grid of stations under seventeen satellites of two constellations.
 *
 * A value holds the station's move, an offset of station and constellation, a part of the satellite, wet growth and noise that grows
 * towards the horizon.  Used by tests/test_patch_scan.cpp and tests/test_field_read.cpp.
 */
#include "math/PatchModel.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <cstddef>
#include <map>
#include <random>
#include <set>
#include <utility>
#include <vector>

namespace gnss_test {
namespace made_stop {

using namespace GnssProcessor;

inline constexpr double kDeg = 3.14159265358979323846 / 180.0;

struct Made {
    int    side{6}, rows{5};             ///< Stations along and across.
    double step_m{80.0e3};
    double part_m{0.004}, noise_m{0.004}, growth_m{0.005};
    Eigen::Vector3d move{Eigen::Vector3d::Zero()};
    std::set<int>   moved;
    std::map<int, Eigen::Vector3d> moves;     ///< Further stations, each by its own displacement.
    std::vector<std::pair<int, int>> slips;   ///< (station, satellite), 48 cm each.
    int      stepped{-1};                ///< A satellite whose clock stepped by 60 cm.
    unsigned seed{7};
};

struct Sky { double az, el; int constellation; };
inline const std::vector<Sky> kSky = {{40, 78, 0},  {110, 55, 0}, {200, 48, 0}, {290, 42, 0}, {330, 30, 0}, {75, 25, 0},
                               {150, 21, 0}, {250, 19, 0}, {10, 17, 0},  {220, 70, 1}, {20, 50, 1},  {95, 35, 1},
                               {170, 28, 1}, {265, 40, 1}, {310, 18, 1}, {130, 62, 1}, {355, 24, 1}};

inline PatchInput make(const Made& w) {
    std::mt19937 rng(w.seed);
    std::normal_distribution<double> n(0.0, 1.0);
    PatchInput in;
    in.length_s = 3630.0;
    std::vector<double> part;
    for (std::size_t j = 0; j < kSky.size(); ++j) part.push_back(w.part_m * n(rng) + (static_cast<int>(j) == w.stepped ? 0.6 : 0.0));
    for (int s = 0; s < w.side * w.rows; ++s) {
        in.position.emplace_back(w.step_m * (s % w.side), w.step_m * (s / w.side), 0.0);
        const double offset[2] = {n(rng), n(rng)}, growth = w.growth_m * n(rng);
        for (std::size_t j = 0; j < kSky.size(); ++j) {
            const double az = (kSky[j].az + 0.8 * (s % w.side)) * kDeg, el = (kSky[j].el + 0.7 * (s / w.side)) * kDeg;
            PatchArc a;
            a.station = s;
            a.satellite = static_cast<int>(j);
            a.constellation = kSky[j].constellation;
            a.design = -Eigen::Vector3d(std::cos(el) * std::sin(az), std::cos(el) * std::cos(az), std::sin(el));
            a.mapping = 1.0 / std::sin(el);
            a.sigma_m = w.noise_m / std::sin(el);
            a.value_m = offset[a.constellation] + part[j] + growth * a.mapping + a.sigma_m * n(rng);
            if (w.moved.count(s)) a.value_m += a.design.dot(w.move);
            if (const auto it = w.moves.find(s); it != w.moves.end()) a.value_m += a.design.dot(it->second);
            for (const auto& [at, sat] : w.slips)
                if (at == s && sat == static_cast<int>(j)) a.value_m += 0.48;
            in.arcs.push_back(a);
        }
    }
    return in;
}

/// The stations of the grid within @p k rings of the corner, and their complement.
inline std::set<int> corner(const Made& w, int along, int across) {
    std::set<int> out;
    for (int s = 0; s < w.side * w.rows; ++s)
        if (s % w.side < along && s / w.side < across) out.insert(s);
    return out;
}
inline std::set<int> without(const Made& w, const std::set<int>& a) {
    std::set<int> out;
    for (int s = 0; s < w.side * w.rows; ++s)
        if (!a.count(s)) out.insert(s);
    return out;
}

}  // namespace made_stop
}  // namespace gnss_test
