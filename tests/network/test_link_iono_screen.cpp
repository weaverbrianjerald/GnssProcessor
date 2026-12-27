/**
 * @file test_link_iono_screen.cpp
 * @brief The link ionosphere screen (network.ring_fix.link_iono_screen): the steps and the pair's move from the
 *        frequencies, the level from the rate, the one-epoch test on planted networks, and what the ring fix's decision
 *        step does with a named link.
 */
#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixHold.hpp"
#include "network/ar/RingFixScreen.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/qc/LinkIonoScreen.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/state/RunContext.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

using namespace GnssProcessor;

namespace fs = std::filesystem;

namespace {

constexpr double kC = Constants::SPEED_OF_LIGHT;
const double kL1 = kC / 1575.42e6;    ///< GPS L1 and Galileo E1.
const double kL2 = kC / 1227.60e6;    ///< GPS L2.
const double kE5a = kC / 1176.45e6;   ///< Galileo E5a.
constexpr double kGate = 0.20;        ///< The ring fix's bound on the fraction of N1.

/// The level 1.6 refusals a day give a 45-station network at 30 s with 560 links.
const double kAlpha = linkIonoLevel(1.6, 30.0, 560);

/// A planted network: stations on a grid about 45 N 121 W, every satellite seen from every station.
struct Planted {
    std::vector<Eigen::Vector3d> ecef;
    std::vector<LinkIonoRow> rows;
    std::vector<std::vector<double>> steps;

    /// The row of a station and satellite.
    LinkIonoRow& at(int station, int sat) {
        const auto it = std::find_if(rows.begin(), rows.end(),
                                     [&](const LinkIonoRow& r) { return r.station == station && r.sat == sat; });
        if (it == rows.end()) throw std::out_of_range("no such link");
        return *it;
    }
    /// Its reading.
    const LinkIonoReading& of(const LinkIonoScreen& s, int station, int sat) {
        return s.links[static_cast<std::size_t>(&at(station, sat) - rows.data())];
    }
    /// The screen at the default level.
    LinkIonoScreen read() const { return linkIonoScreen(rows, ecef, steps, kAlpha); }
};

/// @p nx by @p ny stations @p gap_km apart and @p sats satellites; the ionosphere a surface per satellite, an offset
/// per station and noise of @p noise_m at the zenith.
Planted plant(int nx, int ny, int sats, double gap_km, double noise_m, double lambda2, unsigned seed = 7) {
    Planted p;
    std::mt19937 gen(seed);
    std::normal_distribution<double> unit(0.0, 1.0);
    const double lat0 = 45.0 * Constants::PI / 180.0, lon0 = -121.0 * Constants::PI / 180.0, radius = 6371000.0;
    std::vector<double> east, north, offset;
    for (int iy = 0; iy < ny; ++iy)
        for (int ix = 0; ix < nx; ++ix) {
            // Off the grid by up to a quarter of its spacing: no exact symmetry.
            const double e = (ix - 0.5 * (nx - 1) + 0.25 * std::sin(3.0 * ix + 5.0 * iy)) * gap_km * 1000.0;
            const double n = (iy - 0.5 * (ny - 1) + 0.25 * std::cos(4.0 * ix + 2.0 * iy)) * gap_km * 1000.0;
            const double lat = lat0 + n / radius, lon = lon0 + e / (radius * std::cos(lat0));
            p.ecef.emplace_back(radius * std::cos(lat) * std::cos(lon), radius * std::cos(lat) * std::sin(lon),
                                radius * std::sin(lat));
            east.push_back(e);
            north.push_back(n);
            offset.push_back(3.0 * unit(gen));   // a receiver's own part is metres
        }
    for (int s = 0; s < sats; ++s) {
        const double level = 4.0 + 0.7 * s, ge = 0.4e-6 * (s % 3 - 1), gn = 0.3e-6 * (s % 4 - 1.5);
        const double elevation = 25.0 + 60.0 * s / std::max(1, sats - 1);
        for (std::size_t r = 0; r < p.ecef.size(); ++r) {
            const double sine = std::sin(elevation * Constants::PI / 180.0);
            p.rows.push_back({static_cast<int>(r), s, level + ge * east[r] + gn * north[r] + offset[r]
                                                          + noise_m / sine * unit(gen), elevation, 0});
        }
    }
    p.steps = {linkIonoSteps(kL1, lambda2, kL1, kGate)};
    return p;
}

/// The links a reading names.
std::size_t namedOf(const LinkIonoScreen& s) {
    return static_cast<std::size_t>(std::count_if(s.links.begin(), s.links.end(), [](const LinkIonoReading& r) {
        return r.state == LinkIonoState::Named;
    }));
}

/// The links in a state.
std::size_t countOf(const LinkIonoScreen& s, LinkIonoState state) {
    return static_cast<std::size_t>(
        std::count_if(s.links.begin(), s.links.end(), [state](const LinkIonoReading& r) { return r.state == state; }));
}

// ---- What the frequencies give ----

TEST(LinkIonoSteps, TheGalileoStepIsThreeAndFourCycles) {
    const std::vector<double> s = linkIonoSteps(kL1, kE5a, kL1, kGate);
    ASSERT_EQ(s.size(), 2u);
    EXPECT_NEAR(s[0], 0.5651, 5e-4);
    EXPECT_NEAR(s[1], 1.1303, 1e-3);
    EXPECT_NEAR(s[0], std::abs(linkIonoPairMove(kL1, kE5a, kL1, 3.0, 4.0)), 1e-12);
    EXPECT_NEAR(s[1], std::abs(linkIonoPairMove(kL1, kE5a, kL1, 6.0, 8.0)), 1e-12);
}

TEST(LinkIonoSteps, TheGpsStepsAreThreeFourFourFiveAndSevenNine) {
    const std::vector<double> s = linkIonoSteps(kL1, kL2, kL1, kGate);
    ASSERT_EQ(s.size(), 3u);
    EXPECT_NEAR(s[0], std::abs(linkIonoPairMove(kL1, kL2, kL1, 3.0, 4.0)), 1e-12);
    EXPECT_NEAR(s[1], std::abs(linkIonoPairMove(kL1, kL2, kL1, 4.0, 5.0)), 1e-12);
    EXPECT_NEAR(s[2], std::abs(linkIonoPairMove(kL1, kL2, kL1, 7.0, 9.0)), 1e-12);
    EXPECT_NEAR(s[0], 0.6276, 1e-3);
    EXPECT_NEAR(s[1], 0.7108, 1e-3);
    EXPECT_NEAR(s[2], 1.3383, 1e-3);
}

TEST(LinkIonoSteps, NoPairNoSteps) {
    EXPECT_TRUE(linkIonoSteps(kL2, kL1, kL1, kGate).empty());
    EXPECT_TRUE(linkIonoSteps(0.0, kL2, kL1, kGate).empty());
}

TEST(LinkIonoSteps, ThePairsMoveIsTheGeometryFreePhases) {
    // The geometry-free phase of a link does not know which pair is held: phase = (a2 - a1) I + l1 N1 - l2 N2.
    const double a2 = (kE5a / kL1) * (kE5a / kL1);
    const double iono = 5.25, f1 = -414.93, f2 = -274.86, n1 = -415.0, n2 = -275.0;
    const double phase = (a2 - 1.0) * iono + kL1 * f1 - kE5a * f2;
    const double moved = iono + linkIonoPairMove(kL1, kE5a, kL1, f1 - n1, f2 - n2);
    EXPECT_NEAR((a2 - 1.0) * moved + kL1 * n1 - kE5a * n2, phase, 1e-10);
}

// ---- The level ----

TEST(LinkIonoLevel, TheRateIsTheSameAtEveryIntervalAndSize) {
    // Refusals expected over a day, with nothing wrong: the rate, at 1 s, 30 s and 300 s, whatever the links.
    for (const double dt : {1.0, 30.0, 300.0})
        for (const std::size_t links : {std::size_t{50}, std::size_t{560}, std::size_t{6000}}) {
            const double alpha = linkIonoLevel(1.6, dt, links);
            EXPECT_NEAR(alpha * static_cast<double>(links) * 86400.0 / dt, 1.6, 1e-12);
        }
    EXPECT_NEAR(linkIonoLevel(1.6, 30.0, 560), 9.92e-7, 1e-9);   // one in a million at 30 s on 45 stations
}

TEST(LinkIonoLevel, NoTimeOrNoLinksIsNoTest) {
    EXPECT_EQ(linkIonoLevel(1.6, 0.0, 560), 0.0);
    EXPECT_EQ(linkIonoLevel(1.6, 30.0, 0), 0.0);
    EXPECT_LE(linkIonoLevel(1.6, 1.0e9, 10), 0.1);   // a gap of years: never above one an epoch
}

// ---- The test on planted networks ----

TEST(LinkIonoScreen, NothingPlantedNothingNamed) {
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    const LinkIonoScreen s = p.read();
    EXPECT_EQ(namedOf(s), 0u);
    EXPECT_EQ(countOf(s, LinkIonoState::Stands), p.rows.size());
    EXPECT_NEAR(s.scale_m, 0.010, 0.002);
    // 24 x 8 links, 8 surfaces of three, 24 offsets.  Three of these are shared: the offsets can carry a level, an east
    // and a north slope common to all satellites as well as the surfaces can.
    EXPECT_DOUBLE_EQ(s.nu, 192.0 - (8.0 * 3.0 + 24.0 - 3.0));
}

TEST(LinkIonoScreen, AGalileoPairOneWideLaneOffIsNamedAtItsEpoch) {
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    for (const double sign : {1.0, -1.0}) {
        Planted q = p;
        q.at(9, 3).iono_m += sign * p.steps[0][0];
        const LinkIonoScreen s = q.read();
        EXPECT_EQ(namedOf(s), 1u);
        const LinkIonoReading& r = q.of(s, 9, 3);
        EXPECT_EQ(r.state, LinkIonoState::Named);
        EXPECT_NEAR(r.step_m, sign * p.steps[0][0], 1e-12);
        EXPECT_NEAR(r.off_m, sign * p.steps[0][0], 0.06);
    }
}

TEST(LinkIonoScreen, EachGpsStepIsNamed) {
    Planted p = plant(6, 4, 8, 90.0, 0.010, kL2);
    ASSERT_EQ(p.steps[0].size(), 3u);
    for (const double step : p.steps[0]) {
        Planted q = p;
        q.at(14, 5).iono_m += step;
        const LinkIonoScreen s = q.read();
        EXPECT_EQ(namedOf(s), 1u) << step;
        EXPECT_NEAR(q.of(s, 14, 5).step_m, step, 1e-12);
    }
}

TEST(LinkIonoScreen, AGradientAcrossTheNetworkIsNotNamed) {
    // A steep but plain slope, 15 mm a kilometre, is the surface's own; a bend of 0.2 m over the network is not, and
    // it widens the scatter instead of naming a link.
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    for (LinkIonoRow& r : p.rows)
        if (r.sat == 2) r.iono_m += 15.0e-6 * p.ecef[static_cast<std::size_t>(r.station)].x();
    EXPECT_EQ(namedOf(p.read()), 0u);
    Planted q = plant(6, 4, 8, 90.0, 0.010, kE5a);
    for (LinkIonoRow& r : q.rows)
        if (r.sat == 2) {
            const double x = (r.station % 6) / 5.0 - 0.5;
            r.iono_m += 0.8 * x * x;
        }
    EXPECT_EQ(namedOf(q.read()), 0u);
}

TEST(LinkIonoScreen, OffByNoWholeStepIsTheIonospheresOwn) {
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    p.at(9, 3).iono_m += 0.30;   // far beyond the scatter, and between zero and a step
    const LinkIonoScreen s = p.read();
    EXPECT_EQ(s.refused, 1u);
    EXPECT_EQ(namedOf(s), 0u);
    EXPECT_EQ(p.of(s, 9, 3).state, LinkIonoState::Stands);
}

TEST(LinkIonoScreen, TwoWrongLinksAtOneEpochAreTakenOneAtATime) {
    // At two stations, at one station, and on one satellite.
    const int pairs[3][4] = {{9, 3, 17, 6}, {9, 3, 9, 6}, {9, 3, 17, 3}};
    for (const auto& w : pairs) {
        Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
        p.at(w[0], w[1]).iono_m += p.steps[0][0];
        p.at(w[2], w[3]).iono_m += p.steps[0][0];
        const LinkIonoScreen s = p.read();
        EXPECT_EQ(namedOf(s), 2u) << w[2] << " " << w[3];
        EXPECT_EQ(p.of(s, w[0], w[1]).state, LinkIonoState::Named);
        EXPECT_EQ(p.of(s, w[2], w[3]).state, LinkIonoState::Named);
    }
}

TEST(LinkIonoScreen, TooFewNeighboursIsNotTested) {
    // A satellite seen by three stations only, and a station with one satellite only.
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    p.rows.erase(std::remove_if(p.rows.begin(), p.rows.end(),
                                [](const LinkIonoRow& r) {
                                    return (r.sat == 7 && r.station > 2) || (r.station == 20 && r.sat != 1);
                                }),
                 p.rows.end());
    p.at(1, 7).iono_m += p.steps[0][0];
    p.at(20, 1).iono_m += p.steps[0][0];
    const LinkIonoScreen s = p.read();
    EXPECT_EQ(namedOf(s), 0u);
    EXPECT_EQ(countOf(s, LinkIonoState::FewLinks), 3u);
    EXPECT_EQ(p.of(s, 1, 7).state, LinkIonoState::FewLinks);
    EXPECT_EQ(countOf(s, LinkIonoState::LoneStation), 1u);
    EXPECT_EQ(p.of(s, 20, 1).state, LinkIonoState::LoneStation);
}

TEST(LinkIonoScreen, FourLinksOnASatelliteDoNotSayWhichIsWrong) {
    // One link too many for the surface: the four misfits are one number, so none of them can be named.
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    // Four stations at the network's corners.
    p.rows.erase(std::remove_if(p.rows.begin(), p.rows.end(),
                                [](const LinkIonoRow& r) {
                                    return r.sat == 7 && r.station != 0 && r.station != 5 && r.station != 18
                                           && r.station != 23;
                                }),
                 p.rows.end());
    p.at(5, 7).iono_m += p.steps[0][0];
    const LinkIonoScreen s = p.read();
    EXPECT_EQ(namedOf(s), 0u);
}

TEST(LinkIonoScreen, AStationSplitEvenlyIsNotNamed) {
    // Half the links of a station one step off: a receiver's own offset fits either half.
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    for (const int sat : {0, 2, 4, 6}) p.at(9, sat).iono_m += p.steps[0][0];
    const LinkIonoScreen s = p.read();
    EXPECT_EQ(namedOf(s), 0u);
    // Three of eight are named: five say which lane is the station's.
    Planted q = plant(6, 4, 8, 90.0, 0.010, kE5a);
    for (const int sat : {0, 2, 4}) q.at(9, sat).iono_m += q.steps[0][0];
    const LinkIonoScreen t = q.read();
    EXPECT_EQ(namedOf(t), 3u);
    for (const int sat : {0, 2, 4}) EXPECT_EQ(q.of(t, 9, sat).state, LinkIonoState::Named);
}

TEST(LinkIonoScreen, AStepSharedByAStationOrASatelliteIsNoFault) {
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    for (LinkIonoRow& r : p.rows)
        if (r.station == 9 || r.sat == 3) r.iono_m += p.steps[0][0];
    p.at(9, 3).iono_m += p.steps[0][0];   // the link they share carries both
    EXPECT_EQ(namedOf(p.read()), 0u);
    EXPECT_NEAR(p.read().scale_m, 0.010, 0.002);
}

TEST(LinkIonoScreen, StationsTooFarApartAreNotTested) {
    // The same arithmetic on scatter of 0.4 m, what a flat surface leaves over a wide network: a step cannot show.
    Planted p = plant(6, 4, 8, 90.0, 0.40, kE5a);
    p.at(9, 3).iono_m += p.steps[0][0];
    const LinkIonoScreen s = p.read();
    EXPECT_EQ(namedOf(s), 0u);
    EXPECT_EQ(countOf(s, LinkIonoState::WideScale), p.rows.size());
}

TEST(LinkIonoScreen, NoLevelOrNoLinksReadsNothing) {
    Planted p = plant(4, 4, 6, 90.0, 0.010, kE5a);
    p.at(9, 3).iono_m += p.steps[0][0];
    EXPECT_EQ(namedOf(linkIonoScreen(p.rows, p.ecef, p.steps, 0.0)), 0u);
    EXPECT_TRUE(linkIonoScreen({}, p.ecef, p.steps, kAlpha).links.empty());
}

TEST(LinkIonoScreen, TheRefusalsOfAQuietNetworkKeepTheLevel) {
    // Gaussian scatter, a level of one in a hundred a link.  One test of one link keeps the level; taking the links one
    // after another on a scale that each removal lowers gives about a third more (93 for 72 on the same networks in the
    // desk's twin of this test), so the bound is twice the level.
    std::size_t refused = 0, links = 0;
    for (unsigned seed = 1; seed <= 60; ++seed) {
        const Planted p = plant(5, 4, 6, 90.0, 0.010, kE5a, seed);
        const LinkIonoScreen s = linkIonoScreen(p.rows, p.ecef, p.steps, 0.01);
        refused += s.refused;
        links += p.rows.size();
        EXPECT_EQ(namedOf(s), 0u);
    }
    EXPECT_LT(static_cast<double>(refused), 2.0 * 0.01 * static_cast<double>(links));
    EXPECT_GT(refused, 0u);
}

// ---- The decision step ----

/// The ring fix's readings of the planted network at one epoch: every link a Galileo pair with a float at whole numbers.
struct Decision {
    NetworkRingFix rf;
    std::vector<RingFixDecideObs> links;
    RingFixScreenEpoch epoch;

    /// The epoch as the seam opens it, the ionosphere taken from @p p.
    void open(const Planted& p) {
        epoch = RingFixScreenEpoch{};
        epoch.on = true;
        epoch.false_per_day = 1.6;
        epoch.dt_s = 30.0;
        epoch.ecef = p.ecef;
        for (std::size_t i = 0; i < p.rows.size(); ++i)
            epoch.iono[{links[i].id.station, links[i].id.sat}] = {p.rows[i].iono_m, p.rows[i].elevation_deg};
    }
};

/// Every link of @p p a link of the ring fix; all but @p free held at (0, 0).
Decision decisionOf(const Planted& p, const std::vector<std::size_t>& free) {
    Decision d;
    d.rf.rule = RingFixRule::Gated;
    d.rf.gate_rule = RingFixGateRule::Odds;
    d.rf.order = RingFixOrder::Certain;
    d.rf.max_decisions_per_epoch = 0;
    d.rf.persist_epochs = 3;
    d.rf.link_iono_screen = true;
    for (std::size_t i = 0; i < p.rows.size(); ++i) {
        RingFixDecideObs o;
        o.id = {p.rows[i].station, "E0" + std::to_string(p.rows[i].sat + 1), "L1C", "L5Q"};
        o.lambda1 = kL1;
        o.lambda2 = kE5a;
        o.have_float = true;
        o.q11 = o.q22 = 1e-4;
        o.q12 = 0.0;
        o.candidate = true;
        o.carry_ok = true;
        d.links.push_back(o);
        RingFixLink& L = d.rf.links[o.id];
        L.chord_since_s = 0.0;
        L.last_chord_s = 9990.0;
        if (std::find(free.begin(), free.end(), i) == free.end()) L.held = true;
    }
    return d;
}

/// The index of a station and satellite in a planted network's rows.
std::size_t indexOf(Planted& p, int station, int sat) {
    return static_cast<std::size_t>(&p.at(station, sat) - p.rows.data());
}

TEST(LinkIonoScreenDecision, AWrongPairIsRefusedAndARightOneIsTaken) {
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    const std::size_t i = indexOf(p, 9, 3);
    // The float stands at (3, 4), three and four cycles off, and its ionosphere with it.
    Decision d = decisionOf(p, {i});
    Planted off = p;
    off.at(9, 3).iono_m -= linkIonoPairMove(kL1, kE5a, kL1, 3.0, 4.0);
    d.links[i].f1 = 3.02;
    d.links[i].f2 = 4.02;
    for (int k = 0; k < 3; ++k) {
        d.open(off);
        const std::vector<RingFixEvent> ev = ringFixDecideStep(d.rf, d.links, 10000.0 + 30.0 * k, nullptr, &d.epoch);
        ASSERT_EQ(ev.size(), 1u);
        EXPECT_EQ(ev[0].kind, RingFixEvent::Kind::Refuse);
        EXPECT_EQ(ev[0].refuse, k < 2 ? RingFixRefuse::Persist : RingFixRefuse::Neighbours);
    }
    EXPECT_FALSE(d.rf.links.at(d.links[i].id).held);
    EXPECT_EQ(d.rf.links.at(d.links[i].id).streak, 0);   // the count starts again
    EXPECT_EQ(d.rf.counters.refused[static_cast<std::size_t>(RingFixRefuse::Neighbours)], 1);
    // The code settles and the float comes to the right pair: decided after the same count, with no other wait.
    d.links[i].f1 = 0.02;
    d.links[i].f2 = 0.02;
    for (int k = 3; k < 6; ++k) {
        d.open(p);
        ringFixDecideStep(d.rf, d.links, 10000.0 + 30.0 * k, nullptr, &d.epoch);
    }
    EXPECT_TRUE(d.rf.links.at(d.links[i].id).held);
    EXPECT_EQ(d.rf.links.at(d.links[i].id).n1, 0);
}

TEST(LinkIonoScreenDecision, ARefusalStartsTheWindowTestsRunsAgain) {
    // The wide lane's window test (network.ring_fix.wl_window_test) counts the epochs in a row at which the other
    // tests passed, and those at which it passed with them.  Both runs stand beside the persistence count.
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    const std::size_t i = indexOf(p, 9, 3);
    Decision d = decisionOf(p, {i});
    d.rf.persist_epochs = 12;   // the windows need ten epochs
    d.rf.wl_window.mode = RingFixWlWindowMode::Count;
    d.rf.wl_window.min_log_odds = std::log(1000.0);
    Planted off = p;
    off.at(9, 3).iono_m -= linkIonoPairMove(kL1, kE5a, kL1, 3.0, 4.0);
    d.links[i].f1 = 3.02;
    d.links[i].f2 = 4.02;
    d.links[i].wl_epoch.ok = true;   // every epoch's own lane is the float's
    d.links[i].wl_epoch.lane = -1.0;
    d.links[i].wl_epoch.weight = 2.6;
    const RingFixLink& L = d.rf.links.at(d.links[i].id);
    for (int k = 0; k < 12; ++k) {
        d.open(off);
        const std::vector<RingFixEvent> ev = ringFixDecideStep(d.rf, d.links, 10000.0 + 30.0 * k, nullptr, &d.epoch);
        ASSERT_EQ(ev.size(), 1u);
        EXPECT_EQ(ev[0].refuse, k < 11 ? RingFixRefuse::Persist : RingFixRefuse::Neighbours);
        EXPECT_EQ(L.wl_due_run, k < 11 ? k + 1 : 0) << k;
        EXPECT_EQ(L.wl_pass_run, k < 9 || k == 11 ? 0 : k - 8) << k;
    }
    EXPECT_EQ(L.streak, 0);
    EXPECT_EQ(L.wl_sums.n, 12);   // the arc goes on, and its sums with it
}

TEST(LinkIonoScreenDecision, TheCandidateIsReadAtThePairItWouldTake) {
    // A float 0.17 cycle off on band 1 carries 4 cm of ionosphere; at its pair the link lies on the surface.
    Planted p = plant(6, 4, 8, 90.0, 0.002, kE5a);
    const std::size_t i = indexOf(p, 9, 3);
    Decision d = decisionOf(p, {i});
    d.open(p);
    RingFixDecideObs o = d.links[i];
    o.f1 = 0.17;
    o.f2 = 0.0;
    d.epoch.iono[{o.id.station, o.id.sat}].first -= linkIonoPairMove(kL1, kE5a, kL1, 0.17, 0.0);
    ringFixScreenAdd(d.epoch, o, RingFixScreenRole::Candidate, 0, 0);
    ASSERT_EQ(d.epoch.links.size(), 1u);
    EXPECT_NEAR(d.epoch.links[0].iono_m, p.rows[i].iono_m, 1e-12);
    // A held link is read as it is.
    ringFixScreenAdd(d.epoch, o, RingFixScreenRole::Held, 0, 0);
    EXPECT_NEAR(d.epoch.links[1].iono_m, p.rows[i].iono_m - linkIonoPairMove(kL1, kE5a, kL1, 0.17, 0.0), 1e-12);
    // Without an ionosphere state it is counted and left out.
    d.epoch.iono.clear();
    ringFixScreenAdd(d.epoch, o, RingFixScreenRole::Held, 0, 0);
    EXPECT_EQ(d.epoch.links.size(), 2u);
    EXPECT_EQ(d.epoch.without_iono, 1u);
}

TEST(LinkIonoScreenDecision, AWrongHoldAsksTheMonitorsPathForItsRelease) {
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    const std::size_t i = indexOf(p, 9, 3);
    p.at(9, 3).iono_m += p.steps[0][0];
    Decision d = decisionOf(p, {});
    d.open(p);
    ringFixDecideStep(d.rf, d.links, 10000.0, nullptr, &d.epoch);
    const RingFixLinkId id = d.links[i].id;
    EXPECT_TRUE(d.rf.links.at(id).held);   // to the next epoch's release step
    EXPECT_TRUE(d.rf.links.at(id).monitor_trip);
    EXPECT_EQ(d.rf.links.at(id).monitor_trigger, RingFixMonitorTrigger::Neighbours);
    EXPECT_STREQ(ringFixMonitorTriggerName(RingFixMonitorTrigger::Neighbours), "neighbours");
    std::map<RingFixLinkId, RingFixHoldObs> obs;
    RingFixHoldObs h;
    h.present = true;
    h.carry_ok = true;
    for (const RingFixDecideObs& o : d.links) {
        h.stamp1 = d.rf.links.at(o.id).stamp1;
        h.stamp2 = d.rf.links.at(o.id).stamp2;
        obs[o.id] = h;
    }
    const std::vector<RingFixEvent> ev = ringFixReleaseStep(d.rf, obs, 10030.0);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].release, RingFixRelease::Monitor);
    EXPECT_EQ(ev[0].trigger, RingFixMonitorTrigger::Neighbours);
    EXPECT_FALSE(ev[0].id < id || id < ev[0].id);
    EXPECT_FALSE(d.rf.links.at(id).held);
    EXPECT_EQ(d.rf.links.at(id).n1, 0);   // the pair is dropped, never moved
}

TEST(LinkIonoScreenDecision, WithoutTheScreenNothingChanges) {
    Planted p = plant(6, 4, 8, 90.0, 0.010, kE5a);
    p.at(9, 3).iono_m += p.steps[0][0];
    Decision a = decisionOf(p, {5}), b = decisionOf(p, {5});
    b.open(p);
    b.epoch.on = false;   // the first epoch, or the key off
    for (int k = 0; k < 3; ++k) {
        const std::vector<RingFixEvent> x = ringFixDecideStep(a.rf, a.links, 10000.0 + 30.0 * k);
        const std::vector<RingFixEvent> y = ringFixDecideStep(b.rf, b.links, 10000.0 + 30.0 * k, nullptr, &b.epoch);
        ASSERT_EQ(x.size(), y.size());
        for (std::size_t q = 0; q < x.size(); ++q) {
            EXPECT_EQ(x[q].kind, y[q].kind);
            EXPECT_EQ(x[q].refuse, y[q].refuse);
        }
    }
    for (const RingFixDecideObs& o : a.links) {
        EXPECT_EQ(a.rf.links.at(o.id).held, b.rf.links.at(o.id).held);
        EXPECT_FALSE(b.rf.links.at(o.id).monitor_trip);
    }
}

// ---- Beside the test after a stop of the network ----

/// A tree edge of station 0 as the screen names it.
RingFixScreenLink namedEdge(const std::string& sat) {
    RingFixScreenLink l;
    l.id = {0, sat, "L1C", "L5Q"};
    l.role = RingFixScreenRole::Tree;
    l.group = "E|L1C";
    l.lambda1 = kL1;
    l.lambda2 = kE5a;
    l.reading.state = LinkIonoState::Named;
    l.reading.off_m = l.reading.step_m = 0.565;
    return l;
}

// Both features ask the next election to unseat a tree edge, through one list of requests.  The test after a stop
// (network.ring_fix.network_stop_test_level) runs inside the solve, before the screen: an edge it asked for keeps its request
// and is answered in its own counters; an edge the screen alone names is answered in the screen's.
TEST(LinkIonoScreenAndStopTest, EachRequestIsAnsweredByTheOneThatAskedForIt) {
    NetworkTestRun fx;
    fx.setup().stations.resize(2);
    fx.setup().stations[0].name = "AAAA00SIM";
    fx.setup().stations[1].name = "BBBB00SIM";
    fx.ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    NetworkRingFix& rf = *fx.ctx().carry.ring_fix;
    rf.link_iono_screen = true;
    rf.network_stop_test_level = 0.001;
    const RingFixScreenTally& tally = fx.ctx().counters.link_screen;
    const net::ArcTuple stop_edge{0, "E05", "L1C"}, screen_edge{0, "E07", "L1C"};
    const auto epoch = [&fx](double tow) -> NetworkEpoch& {
        NetworkEpoch& e = fx.newEpoch(GnssTime{2444, tow});
        e.clock = EpochClock{30.0, TimeUtils::continuousGpsSeconds(e.se.time), true};
        return e;
    };
    const auto act = [&fx](const NetworkEpoch& e, const std::vector<std::string>& sats) {
        RingFixScreenEpoch s;
        s.on = true;
        s.dt_s = 30.0;
        for (const std::string& sat : sats) s.links.push_back(namedEdge(sat));
        networkRingFixScreenAct(fx.run(), e, s, {});
    };

    // The stop test has asked for E05's edge in this epoch's solve; the screen then names it and E07's.
    NetworkEpoch& e1 = epoch(345600.0);
    RingFixTreeEdgeCut asked;
    asked.group = "E|L1C";
    asked.sig2 = "L5Q";
    asked.request_s = e1.clock.pl_now_s;
    asked.stop_test = true;
    rf.tree_edge.requests[stop_edge] = asked;
    rf.stop_edges[stop_edge].sig2 = "L5Q";
    act(e1, {"E05", "E07"});
    ASSERT_EQ(rf.tree_edge.requests.size(), 2u);
    EXPECT_TRUE(rf.tree_edge.requests.at(stop_edge).stop_test);
    EXPECT_FALSE(rf.tree_edge.requests.at(stop_edge).screen);
    EXPECT_TRUE(rf.tree_edge.requests.at(screen_edge).screen);
    EXPECT_FALSE(rf.tree_edge.requests.at(screen_edge).stop_test);
    EXPECT_FALSE(rf.tree_edge.requests.at(screen_edge).have_bar);
    EXPECT_EQ(tally.named[static_cast<std::size_t>(RingFixScreenRole::Tree)], 2);
    EXPECT_EQ(tally.cut_requested, 1);

    // The election unseats both.
    NetworkEpoch& e2 = epoch(345630.0);
    auto chain = std::make_shared<ChainEpochObs>();
    chain->armed = true;
    for (const char* sat : {"E05", "E07"})
        for (const char* sig : {"L1C", "L5Q"}) {
            ChainDeseatObs d;
            d.group = std::string("E|") + sig;
            d.signal = sig;
            d.station = 0;
            d.sat = sat;
            d.child = std::string("S:") + sat;
            d.new_parent = "R:1";
            d.tree_edge_split = true;
            chain->deseats.push_back(d);
        }
    e2.events.phase_datum.chain = chain;
    networkRingFixHoldTreeEdgeCuts(fx.run(), e2, RingFixChainFacts{});
    EXPECT_TRUE(rf.tree_edge.requests.empty());
    EXPECT_EQ(rf.stop.edges_unseated, 1);
    EXPECT_EQ(tally.cut_deseated, 1);
    EXPECT_EQ(tally.cut_in_place + tally.cut_gone, 0);
    EXPECT_EQ(rf.tree_edge.cut.count(stop_edge), 0u);    // the stop test follows its edge itself
    ASSERT_EQ(rf.tree_edge.cut.count(screen_edge), 1u);
    EXPECT_EQ(rf.stop_edges.count(stop_edge), 1u);

    // Named again inside the event window, the screen's edge is counted and not cut twice; after it, it is asked for again.
    act(e2, {"E07"});
    EXPECT_TRUE(rf.tree_edge.requests.empty());
    EXPECT_EQ(tally.cut_waiting, 1);
    act(epoch(345630.0 + rf.window_s), {"E07"});
    EXPECT_EQ(rf.tree_edge.requests.count(screen_edge), 1u);
    EXPECT_EQ(tally.cut_requested, 2);
    EXPECT_EQ(rf.stop.edges_unseated, 1);
}

// ---- A named link's next decision ----

// Four links are refused and three of them decided later: E05 at other numbers and standing, E07 at other numbers and
// not testable, E09 at the numbers that were named and standing (a naming that was false).
TEST(LinkIonoScreenAgain, TheNextDecisionIsCountedByItsNumbersAndByTheTest) {
    NetworkTestRun fx;
    fx.setup().stations.resize(1);
    fx.setup().stations[0].name = "AAAA00SIM";
    fx.ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    fx.ctx().carry.ring_fix->link_iono_screen = true;
    const RingFixScreenTally& tally = fx.ctx().counters.link_screen;
    const auto act = [&fx](double tow, const std::vector<RingFixScreenLink>& links, bool decided) {
        NetworkEpoch& e = fx.newEpoch(GnssTime{2444, tow});
        e.clock = EpochClock{30.0, TimeUtils::continuousGpsSeconds(e.se.time), true};
        RingFixScreenEpoch s;
        s.on = true;
        s.dt_s = 30.0;
        s.links = links;
        std::vector<RingFixEvent> events;
        for (const RingFixScreenLink& l : links) {
            RingFixEvent ev;
            ev.kind = decided ? RingFixEvent::Kind::Hold : RingFixEvent::Kind::Refuse;
            ev.id = l.id;
            ev.gate.n1 = l.n1;
            ev.gate.n2 = l.n2;
            events.push_back(ev);
        }
        networkRingFixScreenAct(fx.run(), e, s, events);
    };
    const auto candidate = [](const std::string& sat, long long n1, long long n2, LinkIonoState state) {
        RingFixScreenLink l = namedEdge(sat);
        l.role = RingFixScreenRole::Candidate;
        l.n1 = n1;
        l.n2 = n2;
        l.reading.state = state;
        return l;
    };
    act(345600.0, {candidate("E05", -415, -275, LinkIonoState::Named), candidate("E07", 10, 8, LinkIonoState::Named),
                   candidate("E09", 4, 4, LinkIonoState::Named), candidate("E11", 1, 1, LinkIonoState::Named)}, false);
    EXPECT_EQ(tally.pending.size(), 4u);
    EXPECT_EQ(tally.again_same + tally.again_other + tally.again_stood, 0);
    act(346800.0, {candidate("E05", -418, -279, LinkIonoState::Stands),
                   candidate("E07", 13, 12, LinkIonoState::WideScale),
                   candidate("E09", 4, 4, LinkIonoState::Stands)}, true);
    EXPECT_EQ(tally.again_same, 1);
    EXPECT_EQ(tally.again_other, 2);
    EXPECT_EQ(tally.again_stood, 2);
    EXPECT_EQ(tally.pending.size(), 1u);
    const std::vector<std::string> out = ringFixScreenRunEndText(tally, {"AAAA00SIM"});
    ASSERT_GE(out.size(), 3u);
    EXPECT_NE(out[2].find("Decided again: 1 at the numbers named, 2 at others (another pair, or an arc numbered afresh "
                          "since); 2 of them stood the test, 1 could not be tested; 1 not since."), std::string::npos)
        << out[2];
}

// ---- The start and the run end ----

std::shared_ptr<spdlog::logger> captured(std::ostringstream& oss) {
    auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(oss);
    sink->set_pattern("%v");
    auto log = std::make_shared<spdlog::logger>("link_iono_screen_test", sink);
    log->set_level(spdlog::level::info);
    return log;
}

TEST(LinkIonoScreenStart, TheKeyNeedsTheCertainOrderAndTheSlipRow) {
    std::ostringstream oss;
    const auto log = captured(oss);
    NetworkConfig nc;
    NetworkRingFix rf;
    ringFixArmLinkIonoScreen(rf, nc, false, 45, log);
    EXPECT_FALSE(rf.link_iono_screen);
    EXPECT_TRUE(oss.str().empty());
    nc.ring_fix.link_iono_screen = true;
    nc.ring_fix.rule = "gated";
    nc.ring_fix.order = "ring";
    EXPECT_THROW(ringFixArmLinkIonoScreen(rf, nc, true, 45, log), std::runtime_error);
    nc.ring_fix.order = "certain";
    EXPECT_THROW(ringFixArmLinkIonoScreen(rf, nc, false, 45, log), std::runtime_error);
    nc.ring_fix.rule = "log";
    EXPECT_THROW(ringFixArmLinkIonoScreen(rf, nc, true, 45, log), std::runtime_error);
    nc.ring_fix.rule = "gated";
    ringFixArmLinkIonoScreen(rf, nc, true, 45, log);
    EXPECT_TRUE(rf.link_iono_screen);
    EXPECT_DOUBLE_EQ(rf.link_iono_screen_false_per_day, 1.6);
    EXPECT_NE(oss.str().find("LINK IONOSPHERE SCREEN"), std::string::npos);
    EXPECT_NE(oss.str().find("45 station(s)"), std::string::npos);
}

TEST(LinkIonoScreenRunEnd, ANetworkWithoutNeighboursSaysSo) {
    RingFixScreenTally t;
    t.epochs = 720;
    t.links[static_cast<std::size_t>(RingFixScreenRole::Held)] = 1000;
    t.states[static_cast<std::size_t>(LinkIonoState::WideScale)] = 1000;
    const std::vector<std::string> out = ringFixScreenRunEndText(t, {"AAAA", "BBBB"});
    ASSERT_EQ(out.size(), 2u);
    EXPECT_NE(out[0].find("Tested 0 (0.0 %)"), std::string::npos);
    EXPECT_NE(out[0].find("a scatter too wide for a step to show 1000"), std::string::npos);
    EXPECT_EQ(out[1], "0 of 2 station(s) ever had a link tested: no neighbours close enough for a step to show. Nothing "
                      "was refused, released or cut.");
}

TEST(LinkIonoScreenRunEnd, TheCountsAndTheNamesArePrinted) {
    RingFixScreenTally t;
    t.epochs = 2;
    t.links[static_cast<std::size_t>(RingFixScreenRole::Held)] = 8;
    t.links[static_cast<std::size_t>(RingFixScreenRole::Candidate)] = 2;
    t.states[static_cast<std::size_t>(LinkIonoState::Stands)] = 8;
    t.states[static_cast<std::size_t>(LinkIonoState::Named)] = 2;
    t.named[static_cast<std::size_t>(RingFixScreenRole::Candidate)] = 2;
    t.named_links[static_cast<std::size_t>(RingFixScreenRole::Candidate)].add({0, "E11", "L1C/L5Q", -1}, 2);
    t.refused = 3;
    t.expected = 0.001;
    t.stations_tested = {0};
    const std::vector<std::string> out = ringFixScreenRunEndText(t, {"ONAB", "YONC"});
    ASSERT_EQ(out.size(), 5u);
    EXPECT_NE(out[0].find("Tested 10 (100.0 %)"), std::string::npos);
    EXPECT_EQ(out[1], "1 of 2 station(s) had a link tested; never: YONC.");
    EXPECT_NE(out[2].find("2 decision(s) refused, 0 held link(s) released"), std::string::npos);
    EXPECT_NE(out[3].find("Refused at zero: 3 link-epoch(s)"), std::string::npos);
    EXPECT_NE(out[4].find("candidate: ONAB"), std::string::npos);
}

// ---- A decision refused as soon as zero is refused ----

/// The noise at which half a Galileo step cannot be told and zero can still be refused.  In the desk's twin 98.5 % of 200
/// networks read the planted step so, none names it, and none without a wrong link shows a step.
constexpr double kHidingNoise = 0.050;

TEST(LinkIonoScreenAtZero, AStepTheScatterHidesIsNotedAndNotNamed) {
    int noted = 0;
    for (unsigned seed = 1; seed <= 20; ++seed) {
        Planted p = plant(6, 4, 8, 90.0, kHidingNoise, kE5a, seed);
        for (const LinkIonoReading& r : p.read().links) EXPECT_EQ(r.wide_step_m, 0.0) << seed;
        p.at(9, 3).iono_m += p.steps[0][0];
        const LinkIonoScreen s = p.read();
        const LinkIonoReading& r = p.of(s, 9, 3);
        EXPECT_NE(r.state, LinkIonoState::Named) << seed;
        EXPECT_EQ(r.step_m, 0.0) << seed;
        if (r.wide_step_m == 0.0) continue;
        ++noted;
        EXPECT_EQ(r.state, LinkIonoState::WideScale) << seed;   // the state and its count are what they were
        EXPECT_DOUBLE_EQ(r.wide_step_m, p.steps[0][0]) << seed;
    }
    EXPECT_GE(noted, 17);
    // Where half a step can be told the link is named, and nothing is noted beside it.
    Planted q = plant(6, 4, 8, 90.0, 0.010, kE5a);
    q.at(9, 3).iono_m += q.steps[0][0];
    const LinkIonoScreen t = q.read();
    EXPECT_EQ(q.of(t, 9, 3).state, LinkIonoState::Named);
    EXPECT_EQ(q.of(t, 9, 3).wide_step_m, 0.0);
}

TEST(LinkIonoScreenAtZero, AsManyOfAStationsLinksOffAsStandRefuseNothing) {
    // Half of a station's links a hidden step off: which half is right is not known.  The noted links are counted with
    // the named ones, and as many as stand refuse nothing: never four of the eight.  A link that the scatter hides
    // altogether is not counted, as for the named ones, so three of a half can be noted.  In the desk's twin four are
    // noted in one network of five without the count, and in none with it.
    for (unsigned seed = 1; seed <= 60; ++seed) {
        Planted p = plant(6, 4, 8, 90.0, kHidingNoise, kE5a, seed);
        for (const int sat : {0, 2, 4, 6}) p.at(9, sat).iono_m += p.steps[0][0];
        const LinkIonoScreen s = p.read();
        int off = 0;
        for (int sat = 0; sat < 8; ++sat) {
            const LinkIonoReading& r = p.of(s, 9, sat);
            off += r.state == LinkIonoState::Named || r.wide_step_m != 0.0;
        }
        EXPECT_LT(off, 4) << seed;
    }
}

TEST(LinkIonoScreenAtZero, OnlyADecisionIsRefusedAndOnlyWithTheSetting) {
    Planted p = plant(6, 4, 8, 90.0, kHidingNoise, kE5a);
    const std::size_t i = indexOf(p, 9, 3);
    p.at(9, 3).iono_m -= linkIonoPairMove(kL1, kE5a, kL1, 3.0, 4.0);
    ASSERT_NE(p.of(p.read(), 9, 3).wide_step_m, 0.0);
    // About to be decided at the wrong pair: taken without the setting, refused with it.
    for (const bool at_zero : {false, true}) {
        Decision d = decisionOf(p, {i});
        d.links[i].f1 = 3.02;
        d.links[i].f2 = 4.02;
        std::vector<RingFixEvent> ev;
        for (int k = 0; k < 3; ++k) {
            d.open(p);
            d.epoch.refuse_at_zero = at_zero;
            ev = ringFixDecideStep(d.rf, d.links, 10000.0 + 30.0 * k, nullptr, &d.epoch);
        }
        ASSERT_EQ(ev.size(), 1u);
        EXPECT_EQ(d.rf.links.at(d.links[i].id).held, !at_zero);
        EXPECT_EQ(d.rf.counters.refused[static_cast<std::size_t>(RingFixRefuse::Neighbours)], at_zero ? 1 : 0);
        const auto l = std::find_if(d.epoch.links.begin(), d.epoch.links.end(), [](const RingFixScreenLink& x) {
            return x.role == RingFixScreenRole::Candidate;
        });
        ASSERT_NE(l, d.epoch.links.end());
        EXPECT_EQ(l->at_zero, at_zero);
        EXPECT_EQ(l->reading.state, at_zero ? LinkIonoState::Named : LinkIonoState::WideScale);
        EXPECT_EQ(l->reading.step_m != 0.0, at_zero);
    }
    // Held at it: left alone in both, since a release opens a link that may be right.
    for (const bool at_zero : {false, true}) {
        Decision d = decisionOf(p, {});
        d.open(p);
        d.epoch.refuse_at_zero = at_zero;
        ringFixDecideStep(d.rf, d.links, 10000.0, nullptr, &d.epoch);
        EXPECT_FALSE(d.rf.links.at(d.links[i].id).monitor_trip);
        for (const RingFixScreenLink& l : d.epoch.links) EXPECT_FALSE(l.at_zero);
    }
}

TEST(LinkIonoScreenAtZero, TheSettingIsArmedAndItsCountPrinted) {
    std::ostringstream oss;
    const auto log = captured(oss);
    NetworkConfig nc;
    nc.ring_fix.link_iono_screen = true;
    nc.ring_fix.rule = "gated";
    nc.ring_fix.order = "certain";
    NetworkRingFix rf;
    ringFixArmLinkIonoScreen(rf, nc, true, 45, log);
    EXPECT_FALSE(rf.link_iono_screen_refuse_at_zero);
    EXPECT_EQ(oss.str().find("as soon as zero is refused"), std::string::npos);
    nc.ring_fix.link_iono_screen_refuse_at_zero = true;
    ringFixArmLinkIonoScreen(rf, nc, true, 45, log);
    EXPECT_TRUE(rf.link_iono_screen_refuse_at_zero);
    EXPECT_NE(oss.str().find("as soon as zero is refused"), std::string::npos);

    RingFixScreenTally t;
    t.stations_tested = {0};
    const std::size_t lines = ringFixScreenRunEndText(t, {"ONAB"}).size();
    t.named_at_zero = 2;
    const std::vector<std::string> out = ringFixScreenRunEndText(t, {"ONAB"});
    EXPECT_EQ(out.size(), lines + 1);
    EXPECT_EQ(std::count_if(out.begin(), out.end(), [](const std::string& s) {
                  return s.find("Of the decisions refused, 2 because zero is refused") != std::string::npos;
              }), 1);
}

// ---- The keys ----

/// Loads a network configuration of two stations with @p ring_fix as its ring_fix block; false when it is refused.
bool load(const std::string& tag, const std::string& ring_fix, GnssConfig& out) {
    LogManager log;
    const fs::path path = gnss_test::tempDir() / ("link_iono_screen_cfg_" + tag + ".json");
    {
        std::ofstream f(path);
        f << "{ \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\" ],\n"
             "    \"signal_priorities\": { \"GPS\": \"WC\" } },\n"
             "  \"network\": { \"clock_datum_station\": \"AAAA\", \"ring_fix\": { " << ring_fix << " },\n"
             "    \"stations\": [\n"
             "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
             "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] } ] } }\n";
    }
    bool ok = false;
    try {
        ok = out.loadFromJson(path, log);
    } catch (const std::exception&) {
        ok = false;
    }
    std::error_code ec;
    fs::remove(path, ec);
    return ok;
}

TEST(LinkIonoScreenKeys, OffByDefaultAndTheRateAboveZero) {
    GnssConfig off;
    ASSERT_TRUE(load("off", "\"enable\": false", off));
    EXPECT_FALSE(off.getNetworkConfig().ring_fix.link_iono_screen);
    EXPECT_DOUBLE_EQ(off.getNetworkConfig().ring_fix.link_iono_screen_false_per_day, 1.6);
    EXPECT_FALSE(off.getNetworkConfig().ring_fix.link_iono_screen_refuse_at_zero);
    GnssConfig on;
    ASSERT_TRUE(load("on", "\"link_iono_screen\": true, \"link_iono_screen_false_per_day\": 0.5", on));
    EXPECT_TRUE(on.getNetworkConfig().ring_fix.link_iono_screen);
    EXPECT_DOUBLE_EQ(on.getNetworkConfig().ring_fix.link_iono_screen_false_per_day, 0.5);
    EXPECT_FALSE(on.getNetworkConfig().ring_fix.link_iono_screen_refuse_at_zero);
    GnssConfig zero;
    ASSERT_TRUE(load("at_zero", "\"link_iono_screen\": true, \"link_iono_screen_refuse_at_zero\": true", zero));
    EXPECT_TRUE(zero.getNetworkConfig().ring_fix.link_iono_screen_refuse_at_zero);
    GnssConfig bad;
    EXPECT_FALSE(load("zero", "\"link_iono_screen_false_per_day\": 0.0", bad));
    EXPECT_FALSE(load("negative", "\"link_iono_screen_false_per_day\": -1.0", bad));
}

}  // namespace
