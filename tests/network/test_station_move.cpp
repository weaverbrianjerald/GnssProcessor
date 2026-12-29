/**
 * @file test_station_move.cpp
 * @brief A station's own move read from the IF-TD slip test (network/slip/StationMove.hpp) and route D of the
 *        earthquake response, which opens the station at that epoch with its integers kept (network.station_open_move).
 *
 * The fit on built station-epochs:
 *   - the numbers of an independent program (its own fit, F's tail and choice of rows) on the same rows, to nine digits:
 *     a move, a move with an arc, with the reference and with both slipped on top, a free chain, a quiet epoch, a burst;
 *   - a planted move of +12, -7 and +3 cm is given back and read; what it leaves is under every bar;
 *   - an arc that slipped on top is the only one over its bar, a reference that did is the only one left out;
 *   - not a move: a quiet epoch, a burst of four slips, a step of the reference satellite (its chain free or not);
 *   - few arcs of one constellation: the critical value asks for more by itself, and seven are enough for 14 cm;
 *   - two recorded epochs: URUM 2026 day 155 05:27:00 (a burst) and REYK 01:34:30 (the GPS reference -2.20 m, Galileo
 *     unmoved);
 *   - a satellite's further pair is corrected by the same displacement and takes no part in the fit;
 *   - the reference resets kept and added; the settling with the values without the satellites' steps.
 * The decision over the epoch's stations: the step-up (a move under the bar of one station alone is opened beside others,
 * a station that cannot be solved is not counted), the level by time and its share of two readings, and the tail against
 * closed forms.
 * The parts the reading uses: the detector's list of chains whose reference changed; the satellites' steps read without
 * the stations that moved.
 * The PASS A stages on real detectors (eight stations, GPS and Galileo), the slip test after them:
 *   - a moved station is opened and no arc is restarted; with the key off its arcs are;
 *   - a slip on top restarts its own arc, a slipped reference its own;
 *   - a move that makes the reference gate fire: the reset is dropped;
 *   - a station in its first seconds: today's answer, with the cause; a burst of slips: today's answer, and a move two
 *     epochs later is still taken;
 *   - a satellite's step at the same epoch, taken out of the slip test: no arc is restarted anywhere;
 *   - three stations open route B's window.
 * Route D alone: the variance step at the same epoch, once; a second move while open; the refusals; route A's group.
 * The loader: defaults, knobs, refusals.
 */

#include <gtest/gtest.h>

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "common/Constants.hpp"
#include "common/ParamRef.hpp"
#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/StationOpenConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/StudentT.hpp"
#include "math/TimeUtils.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/slip/PassASlipDrains.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/SatelliteStep.hpp"
#include "network/slip/StationMove.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "slip/IfPhaseSlipDetector.hpp"

#include <nlohmann/json.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

struct Sat {
    const char* id;
    double az_deg, el_deg;
};

/// One station's sky; the first of each constellation is its reference.
const std::vector<Sat> kGps = {{"G01", 40, 78},  {"G02", 110, 55}, {"G03", 200, 48}, {"G04", 290, 42}, {"G05", 330, 30},
                               {"G06", 75, 25},  {"G07", 150, 20}, {"G08", 250, 18}, {"G09", 10, 15}};
const std::vector<Sat> kGal = {{"E01", 220, 70}, {"E02", 20, 50},  {"E03", 95, 35},
                               {"E04", 170, 28}, {"E05", 265, 40}, {"E06", 310, 16}};

/// The unit vector to a satellite: east, north, up.
Eigen::Vector3d unitEnu(double az_deg, double el_deg) {
    const double a = az_deg * Constants::PI / 180.0, e = el_deg * Constants::PI / 180.0;
    return {std::cos(e) * std::sin(a), std::cos(e) * std::cos(a), std::sin(e)};
}

double sigmaAt(double el_deg) { return 0.004 / std::sin(el_deg * Constants::PI / 180.0); }
double barAt(double el_deg) { return std::max(6.0 * sigmaAt(el_deg), 0.0535); }

using Slips = std::map<std::string, double>;   ///< satellite -> the step of its phase (m)

double slipOf(const Slips& s, const std::string& sat) {
    const auto it = s.find(sat);
    return it == s.end() ? 0.0 : it->second;
}

/// A station-epoch: the values of the arcs of @p systems (a chain each) under a displacement @p d (east, north, up) and
/// @p slips, with a fixed scatter of up to 3 mm.
StationMoveInput sky(const std::vector<std::vector<Sat>>& systems, const Eigen::Vector3d& d, const Slips& slips) {
    static constexpr double w[7] = {0.0011, -0.0024, 0.0030, -0.0006, 0.0017, -0.0029, 0.0004};
    StationMoveInput in;
    int k = 0;
    for (const auto& sats : systems) {
        const Sat& ref = sats.front();
        StationMoveChain c;
        c.key         = ref.id[0] == 'G' ? "GPS" : "Galileo";
        c.ref_sat     = ref.id;
        c.pair        = ref.id[0] == 'G' ? "L1C_L2W" : "L1C_L5Q";
        c.ref_sigma_m = sigmaAt(ref.el_deg);
        c.ref_thr_m   = barAt(ref.el_deg);
        for (std::size_t j = 1; j < sats.size(); ++j, ++k) {
            StationMoveRow r;
            r.sat     = sats[j].id;
            r.pair    = c.pair;
            r.chain   = static_cast<int>(in.chains.size());
            r.design  = unitEnu(ref.az_deg, ref.el_deg) - unitEnu(sats[j].az_deg, sats[j].el_deg);
            r.y_m     = r.design.dot(d) + slipOf(slips, r.sat) - slipOf(slips, ref.id) + w[(3 * k) % 7];
            r.seen_m  = r.y_m;
            r.sigma_m = sigmaAt(sats[j].el_deg);
            r.thr_m   = barAt(sats[j].el_deg);
            if (std::abs(r.seen_m) > r.thr_m) ++in.over_bar;
            in.rows.push_back(r);
        }
        in.chains.push_back(c);
    }
    return in;
}

const Eigen::Vector3d kMove(0.12, -0.07, 0.03);
const Eigen::Vector3d kStill(0.0, 0.0, 0.0);

constexpr double kLevel = 1e-5;   ///< An epoch's level at 30 s with the key's default.

/// The decisions on the stations of one epoch.
std::vector<StationMoveDecision> decideAll(const std::vector<StationMoveInput>& in, double level = kLevel) {
    std::map<int, StationMoveReading> station;
    for (std::size_t i = 0; i < in.size(); ++i) station[static_cast<int>(i)].in = in[i];
    stationMoveDecide(station, level);
    std::vector<StationMoveDecision> out;
    for (const auto& [i, r] : station) out.push_back(r.say);
    return out;
}

/// The decision on one station alone.
StationMoveDecision decide(const StationMoveInput& in) { return decideAll({in}).front(); }

/// The satellites whose value left is over their bar.
std::set<std::string> overAfter(const StationMoveInput& in, const StationMoveFit& f) {
    std::set<std::string> out;
    for (std::size_t k = 0; k < in.rows.size(); ++k)
        if (std::abs(f.left_m[k]) > in.rows[k].thr_m) out.insert(in.rows[k].sat);
    return out;
}

std::set<std::string> arcsOut(const StationMoveInput& in, const StationMoveFit& f) {
    std::set<std::string> out;
    for (const int k : f.out.arcs) out.insert(in.rows[static_cast<std::size_t>(k)].sat);
    return out;
}

void expectClose(double got, double want, const std::string& what) {
    EXPECT_NEAR(got, want, 1e-9 * std::max(1.0, std::abs(want))) << what;
}

/// One recorded row: satellite, chain, the design's three numbers, value, scale, bar, the reference's scale and bar,
/// the chain free.
struct Recorded {
    const char* sat;
    int    chain;
    double a0, a1, a2, y, sig, thr, ref_sig, ref_thr;
    int    free;
};

StationMoveInput recorded(const std::vector<Recorded>& rows) {
    StationMoveInput in;
    for (const Recorded& r : rows) {
        if (r.chain == static_cast<int>(in.chains.size())) {
            StationMoveChain c;
            c.key         = std::string(1, r.sat[0]);
            c.ref_sat     = c.key + "99";
            c.ref_sigma_m = r.ref_sig;
            c.ref_thr_m   = r.ref_thr;
            c.free        = r.free != 0;
            in.chains.push_back(c);
        }
        StationMoveRow o;
        o.sat     = r.sat;
        o.chain   = r.chain;
        o.design  = {r.a0, r.a1, r.a2};
        o.y_m     = o.seen_m = r.y;
        o.sigma_m = r.sig;
        o.thr_m   = r.thr;
        if (std::abs(r.y) > r.thr) ++in.over_bar;
        in.rows.push_back(o);
    }
    return in;
}

}  // namespace

// ===========================================================================================
// The fit
// ===========================================================================================

TEST(StationMoveFit, EqualsAnIndependentProgram) {
    struct Want {
        std::string     name;
        Eigen::Vector3d move;
        Slips           slips;
        bool            gps_free;
        double          stat;   ///< -log10 of the probability, the choice of rows paid for
        Eigen::Vector3d d;
        double          s02, rms, worst;
        int             dof;
        double          left_g05;
        double          global_p;
    };
    const std::vector<Want> cases = {
        {"move", kMove, {}, false, 15.8235812357, {0.119685234508, -0.0699648655966, 0.0299444623314}, 0.070996800001,
         0.00201078486498, 0.0615910391954, 10, 0.002952420, 0.99996501},
        {"G05 on top", kMove, {{"G05", 0.107}}, false, 13.3018434547,
         {0.119365996643, -0.0692418095662, 0.0289199174878}, 0.0572711527718, 0.00190154264067, 0.0541913087173, 9,
         0.111216801, 0.99996532},
        {"G01 on top", kMove, {{"G01", 0.214}}, false, 13.014650361,
         {0.119648661396, -0.0700740313688, 0.0293286719332}, 0.0777648097936, 0.0020113856955, 0.0662868635065, 9,
         0.002859175, 0.999872532},
        {"G05 and G01 on top", kMove, {{"G05", 0.107}, {"G01", -0.321}}, false, 10.7760110713,
         {0.119355441203, -0.0692944067002, 0.0286874442598}, 0.0642337557658, 0.00190721772553, 0.0561555170455, 8,
         0.111163736, 0.99985202},
        {"GPS free", kMove, {}, true, 14.19074162, {0.119648661396, -0.0700740313688, 0.0293286719332},
         0.0777648097936, 0.0020113856955, 0.0662868635065, 9, 0.002859175, 0.999872532},
        {"quiet", kStill, {}, false, 0.0, {-0.000314765492121, 3.51344034386e-05, -5.55376685562e-05},
         0.070996800001, 0.00201078486498, 0.0615910391954, 10, 0.002952420, 0.99996501},
        {"burst", kStill, {{"G03", 0.484}, {"G05", -0.377}, {"G07", 0.107}, {"E04", 0.863}}, false, 0.845332186437,
         {-0.00973589933883, 0.384107935472, 0.187213431185}, 895.562793325, 0.205160994106, 7.75488515395, 10,
         -0.177787792, 0.0},
    };
    for (const Want& w : cases) {
        StationMoveInput in = sky({kGps, kGal}, w.move, w.slips);
        in.chains[0].free = w.gps_free;
        const StationMoveDecision s = decide(in);
        const StationMoveFit& f = s.fit;
        expectClose(s.stat, w.stat, w.name + " stat");
        EXPECT_NEAR(f.globalP(), w.global_p, 1e-7) << w.name;
        for (int a = 0; a < 3; ++a) expectClose(f.d(a), w.d(a), w.name + " d");
        expectClose(f.s02(), w.s02, w.name + " s02");
        expectClose(f.rms_m, w.rms, w.name + " rms");
        expectClose(f.worst, w.worst, w.name + " worst");
        EXPECT_EQ(f.dof, w.dof) << w.name;
        ASSERT_EQ(f.left_m.size(), 13u) << w.name;
        EXPECT_NEAR(f.left_m[3], w.left_g05, 2e-9) << w.name;   // the fourth row is G05
    }
}

TEST(StationMoveFit, APlantedMoveIsGivenBackAndRead) {
    const StationMoveInput in = sky({kGps, kGal}, kMove, {});
    EXPECT_GE(in.over_bar, kStationMoveTriggerArcs) << "read arc by arc it is a burst of slips";
    const StationMoveDecision s = decide(in);
    EXPECT_TRUE(s.moved());
    EXPECT_NEAR(s.bar, 5.0, 1e-12) << "one station: the level itself";
    EXPECT_LT((s.fit.d - kMove).norm(), 0.002);
    EXPECT_EQ(s.fit.out.size(), 0);
    EXPECT_TRUE(overAfter(in, s.fit).empty());
}

TEST(StationMoveFit, ASlipOnTopStaysOverItsBarAlone) {
    const StationMoveInput in = sky({kGps, kGal}, kMove, {{"G05", 0.107}});
    const StationMoveDecision s = decide(in);
    const StationMoveFit& f = s.fit;
    EXPECT_TRUE(s.moved());
    EXPECT_LT((f.d - kMove).norm(), 0.002);
    EXPECT_EQ(arcsOut(in, f), std::set<std::string>{"G05"});
    EXPECT_TRUE(f.out.refs.empty());
    EXPECT_EQ(overAfter(in, f), std::set<std::string>{"G05"});
}

TEST(StationMoveFit, ASlippedReferenceIsLeftOutAndItsArcsAreNot) {
    const StationMoveInput in = sky({kGps, kGal}, kMove, {{"G01", 0.214}});
    const StationMoveDecision s = decide(in);
    const StationMoveFit& f = s.fit;
    EXPECT_TRUE(s.moved());
    EXPECT_LT((f.d - kMove).norm(), 0.002);
    EXPECT_TRUE(f.out.arcs.empty());
    EXPECT_EQ(f.out.refs, std::set<std::string>{"G01"});
    EXPECT_TRUE(overAfter(in, f).empty());
}

TEST(StationMoveFit, WhatIsNotAMove) {
    EXPECT_EQ(decide(sky({kGps, kGal}, kStill, {})).cause, StationMoveCause::NoDisplacement) << "a quiet epoch";
    const StationMoveInput burst = sky({kGps, kGal}, kStill, {{"G03", 0.484}, {"G05", -0.377}, {"G07", 0.107}, {"E04", 0.863}});
    EXPECT_FALSE(decide(burst).moved()) << "a burst of slips";
    // Every value of one chain moved by its reference's step: no displacement, whether the chain's offset is tested
    // or free.
    StationMoveInput ref = sky({kGps, kGal}, kStill, {{"G01", 2.20}});
    EXPECT_EQ(ref.over_bar, 8);
    const StationMoveDecision s = decide(ref);
    EXPECT_EQ(s.cause, StationMoveCause::NoDisplacement);
    EXPECT_LT(s.stat, 1.0);
    ref.chains[0].free = true;
    EXPECT_FALSE(decide(ref).moved());
}

/// Four to six arcs of one constellation fit a move of 14 cm to millimetres and are too few to call it one: with so
/// little left over the critical value is large.  Seven are enough, and eight with one of them slipped.
TEST(StationMoveFit, FewArcsAreAskedForMoreByTheCriticalValueAlone) {
    const auto first = [](std::size_t n) { return std::vector<Sat>(kGps.begin(), kGps.begin() + 1 + static_cast<int>(n)); };
    const std::map<std::size_t, double> want = {
        {4, 2.58270280963}, {5, 2.9191483153}, {6, 4.68785981275}, {7, 6.4450428485}, {8, 8.22682465956}};
    for (const auto& [n, stat] : want) {
        const StationMoveDecision s = decide(sky({first(n)}, kMove, {}));
        EXPECT_EQ(s.fit.dof, static_cast<int>(n) - 3) << n;
        EXPECT_NEAR(s.stat, stat, 1e-6) << n;
        EXPECT_GT(s.fit.globalP(), 0.5) << n;
        EXPECT_EQ(s.cause, n >= 7 ? StationMoveCause::None : StationMoveCause::NoDisplacement) << n;
    }
    const StationMoveInput slipped = sky({first(8)}, kMove, {{"G05", 0.484}});
    const StationMoveDecision g = decide(slipped);
    EXPECT_EQ(arcsOut(slipped, g.fit), std::set<std::string>{"G05"});
    EXPECT_NEAR(g.stat, 5.56363054513, 1e-6);
    EXPECT_TRUE(g.moved());
    // Three arcs determine nothing.
    const StationMoveDecision three = decide(sky({first(3)}, kMove, {}));
    EXPECT_FALSE(three.fit.solved);
    EXPECT_EQ(three.stat, 0.0);
    EXPECT_EQ(three.cause, StationMoveCause::FewRows);
    EXPECT_EQ(three.fit.globalP(), 1.0);
}

TEST(StationMoveFit, TheRecordedBurstAndReferenceStepAreNotMoves) {
    // URUM, 2026 day 155 05:27:00, GPS and Galileo.
    const StationMoveInput urum = recorded({
        {"G11", 0, -0.804117, -0.307449, 0.391134, 0.302266, 0.014418, 0.115348, 0.008736, 0.106953, 0},
        {"G12", 0, 0.291059, 0.785753, 0.703565, -0.152270, 0.029998, 0.239958, 0.008736, 0.106953, 0},
        {"G20", 0, -0.492420, 0.667662, 0.580852, -0.343428, 0.021063, 0.168480, 0.008736, 0.106953, 0},
        {"G21", 0, -0.445793, -0.380186, 0.123071, 0.082284, 0.009976, 0.106953, 0.008736, 0.106953, 0},
        {"G25", 0, 0.701194, 0.361762, 0.504161, -0.067648, 0.017758, 0.142033, 0.008736, 0.106953, 0},
        {"G29", 0, 0.425407, -0.431254, 0.159111, 0.312458, 0.010410, 0.106953, 0.008736, 0.106953, 0},
        {"E05", 1, -0.776910, 0.679433, 0.512211, -0.001738, 0.009148, 0.108941, 0.004252, 0.108941, 0},
        {"E09", 1, -0.763323, -0.182850, 0.566888, -0.009823, 0.010431, 0.108941, 0.004252, 0.108941, 0},
        {"E15", 1, 0.823266, 0.213075, 0.355549, -0.006350, 0.006769, 0.108941, 0.004252, 0.108941, 0},
        {"E27", 1, 0.760751, -0.120559, 0.412560, 0.005596, 0.007474, 0.108941, 0.004252, 0.108941, 0},
        {"E30", 1, 0.626667, 0.721600, 0.284215, -0.007817, 0.006048, 0.108941, 0.004252, 0.108941, 0},
        {"E36", 1, -0.786832, -0.009725, 0.459834, 0.004428, 0.008187, 0.108941, 0.004252, 0.108941, 0},
    });
    EXPECT_EQ(urum.over_bar, kStationMoveTriggerArcs) << "three arcs over their bars ask for an explanation";
    const StationMoveDecision u = decide(urum);
    EXPECT_EQ(u.cause, StationMoveCause::NoDisplacement);
    EXPECT_LT(u.stat, 1.0);
    EXPECT_LT(u.fit.globalP(), 1e-6) << "what no displacement explains";
    // Its GPS arcs alone: with two rows left out the rest fit one displacement of 5 m, on one row over.
    StationMoveInput gps = urum;
    gps.rows.resize(6);
    gps.chains.resize(1);
    const StationMoveDecision g = decide(gps);
    EXPECT_EQ(g.cause, StationMoveCause::NoDisplacement);
    EXPECT_NEAR(g.stat, 0.563618952384, 1e-4);   // the rows above are rounded to a micrometre

    // REYK, 2026 day 155 01:34:30: the GPS reference stepped, its chain re-based by the detector.
    StationMoveInput reyk = recorded({
        {"G03", 0, -0.241518, -1.106643, 0.564648, -2.201249, 0.032263, 0.258123, 0.011826, 0.106953, 1},
        {"G12", 0, -0.904504, -0.055128, -0.052038, -2.194933, 0.010222, 0.106953, 0.011826, 0.106953, 1},
        {"G19", 0, -1.037016, -0.925852, 0.461870, -2.201075, 0.023729, 0.189871, 0.011826, 0.106953, 1},
        {"G24", 0, -1.358821, 0.199520, 0.526242, -2.194810, 0.028444, 0.227548, 0.011826, 0.106953, 1},
        {"G25", 0, -0.322993, 0.349414, 0.020829, -2.192003, 0.011117, 0.106953, 0.011826, 0.106953, 1},
        {"G28", 0, 0.346957, -0.224285, 0.310021, -2.194986, 0.017068, 0.136542, 0.011826, 0.106953, 1},
        {"E02", 1, -0.714038, -0.971525, 0.186053, 0.000198, 0.006343, 0.108941, 0.004840, 0.108941, 0},
        {"E10", 1, 0.162821, -1.553195, 0.460100, 0.001154, 0.011707, 0.108941, 0.004840, 0.108941, 0},
        {"E11", 1, -0.300433, -1.518189, 0.468472, -0.002027, 0.012018, 0.108941, 0.004840, 0.108941, 0},
        {"E27", 1, 0.411998, 0.170488, 0.326133, 0.004545, 0.008283, 0.108941, 0.004840, 0.108941, 0},
        {"E29", 1, 0.599464, -0.724736, -0.013817, 0.006404, 0.004756, 0.108941, 0.004840, 0.108941, 0},
        {"E30", 1, -0.204578, -0.251382, -0.120913, 0.001695, 0.004195, 0.108941, 0.004840, 0.108941, 0},
    });
    EXPECT_EQ(reyk.over_bar, 6);
    for (const bool free : {true, false}) {
        reyk.chains[0].free = free;
        const StationMoveDecision s = decide(reyk);
        EXPECT_EQ(s.cause, StationMoveCause::NoDisplacement) << free;
        EXPECT_LT(s.stat, 2.0) << free;
        EXPECT_LT(s.fit.d.norm(), 0.01) << free;
        if (!free) EXPECT_EQ(s.fit.out.refs, std::set<std::string>{"G99"});
    }
}

/// A satellite's further pair (its own chain, not read) loses the same displacement and its chain's own offset; a slip
/// on one of its bands stays in it.
TEST(StationMoveFit, AFurtherPairIsCorrectedAndNotFitted) {
    StationMoveInput in = sky({kGps, kGal}, kMove, {});
    const std::size_t n_first = in.rows.size();
    const StationMoveFit alone = stationMoveFit(in);
    StationMoveInput other = sky({kGps}, kMove, {{"G06", 0.40}});
    other.chains[0].key   = "GPS|L1C_L5Q";
    other.chains[0].pair  = "L1C_L5Q";
    other.chains[0].first = false;
    other.chains[0].free  = true;
    in.chains.push_back(other.chains[0]);
    for (StationMoveRow r : other.rows) {
        r.chain = 2;
        r.y_m += 0.75;   // its own reference's step
        in.rows.push_back(r);
    }
    const StationMoveFit f = stationMoveFit(in);
    EXPECT_EQ(f.move_sum, alone.move_sum);
    EXPECT_EQ(f.dof, alone.dof);
    ASSERT_EQ(f.left_m.size(), n_first + 8);
    double g06 = 0.0, rest = 0.0;
    for (std::size_t k = n_first; k < in.rows.size(); ++k) {
        if (in.rows[k].sat == "G06") g06 = f.left_m[k];
        else rest = std::max(rest, std::abs(f.left_m[k]));
    }
    // A free offset takes the weighted mean of its chain: G06's share of the weight is 7.5 %.
    EXPECT_NEAR(g06, 0.40, 0.05);
    EXPECT_LT(rest, 0.05);
}

// ===========================================================================================
// The decision over the epoch's stations
// ===========================================================================================

/// Ten stations.  A move of 1.4 cm is under the bar of one station in ten and over the bar of two or three together.
TEST(StationMoveDecide, TheStepUpOverTheEpochsStations) {
    const StationMoveInput still = sky({kGps, kGal}, kStill, {}), small = sky({kGps, kGal}, 0.1 * kMove, {}),
                           large = sky({kGps, kGal}, kMove, {});
    const auto epoch = [&](const std::vector<StationMoveInput>& moved) {
        std::vector<StationMoveInput> in(10, still);
        std::copy(moved.begin(), moved.end(), in.begin());
        return decideAll(in);
    };
    const auto count = [](const std::vector<StationMoveDecision>& s) {
        return std::count_if(s.begin(), s.end(), [](const StationMoveDecision& d) { return d.moved(); });
    };
    const std::vector<StationMoveDecision> one = epoch({small});
    EXPECT_NEAR(one[0].stat, 5.84550929495, 1e-8);
    EXPECT_NEAR(one[0].bar, 6.0, 1e-12);
    EXPECT_EQ(count(one), 0);
    const std::vector<StationMoveDecision> beside = epoch({small, large});
    EXPECT_NEAR(beside[0].bar, 6.0 - std::log10(2.0), 1e-12);
    EXPECT_TRUE(beside[0].moved() && beside[1].moved());
    EXPECT_EQ(count(beside), 2);
    const std::vector<StationMoveDecision> three = epoch({small, small, small});
    EXPECT_NEAR(three[0].bar, 6.0 - std::log10(3.0), 1e-12);
    EXPECT_EQ(count(three), 3);
    // Alone in its network it is over the bar.
    EXPECT_TRUE(decide(small).moved());
    // Stations whose fit cannot be solved are not among the epoch's n.
    std::vector<StationMoveInput> in = {large, still};
    in.resize(12, sky({std::vector<Sat>(kGps.begin(), kGps.begin() + 4)}, kStill, {}));
    const std::vector<StationMoveDecision> few = decideAll(in);
    EXPECT_NEAR(few[0].bar, 5.0 + std::log10(2.0), 1e-12);
    EXPECT_TRUE(few[0].moved());
    EXPECT_EQ(few[5].cause, StationMoveCause::FewRows);
    // No level, no station; and none at all.
    EXPECT_EQ(count(decideAll({large, still}, 0.0)), 0);
    EXPECT_TRUE(decideAll({}).empty());
}

TEST(StationMoveDecide, TheLevelFollowsTheTimeTheEpochCovers) {
    EXPECT_NEAR(stationMoveLevel(0.0288, 30.0, 1), 1e-5, 1e-18);
    EXPECT_NEAR(stationMoveLevel(0.0288, 1.0, 1), 1e-5 / 30.0, 1e-18);
    EXPECT_NEAR(86400.0 * stationMoveLevel(0.0288, 1.0, 1), 0.0288, 1e-12) << "a day of 1 s epochs adds up to the key";
    EXPECT_NEAR(stationMoveLevel(0.0288, 30.0, 2), 0.5e-5, 1e-18) << "two readings share it";
    EXPECT_EQ(stationMoveLevel(0.0288, 0.0, 1), 0.0) << "the first epoch";
    EXPECT_EQ(stationMoveLevel(0.0288, -30.0, 1), 0.0);
    EXPECT_EQ(stationMoveLevel(1e6, 86400.0, 1), 1.0);
}

/// ln I_x(a, b): with a = 1 it is 1 - (1 - x)^b, Student's tail is its case b = 1/2, and far out it stays finite.
TEST(StationMoveDecide, TheTailAgainstClosedForms) {
    for (const double x : {1e-9, 1e-3, 0.2, 0.5, 0.9, 0.999})
        EXPECT_NEAR(StudentT::logIncompleteBeta(1.0, 1.5, x), std::log(-std::expm1(1.5 * std::log1p(-x))), 1e-12) << x;
    for (const double nu : {1.0, 4.0, 9.0, 33.0})
        for (const double v : {0.1, 1.0, 5.0, 40.0})
            EXPECT_NEAR(StudentT::logIncompleteBeta(0.5 * nu, 0.5, nu / (nu + v * v)),
                        std::log(StudentT::twoSidedTail(v, nu)), 1e-10) << nu << " " << v;
    EXPECT_NEAR(StudentT::logIncompleteBeta(2.5, 1.5, 0.01), -10.804942179823, 1e-10);
    EXPECT_NEAR(StudentT::logIncompleteBeta(2.5, 1.5, 0.9), -0.10300844277506, 1e-10);
    EXPECT_NEAR(StudentT::logIncompleteBeta(30.0, 1.5, 1e-12), -827.09688972127, 1e-8);
    EXPECT_EQ(StudentT::logIncompleteBeta(2.5, 1.5, 1.0), 0.0);
    EXPECT_TRUE(std::isinf(StudentT::logIncompleteBeta(2.5, 1.5, 0.0)));
}

TEST(StationMoveResets, AnExplainedReferenceIsKeptASlippedOneReset) {
    StationMoveReading r;
    r.in = sky({kGps, kGal}, kMove, {});
    const std::string g = "G01_L1C_L2W", e = "E01_L1C_L5Q";
    std::vector<std::string> keys = {g, "G05_L1C_L2W"};
    EXPECT_EQ(stationMoveResets(r, keys), (std::pair<int, int>{1, 0}));
    EXPECT_EQ(keys, std::vector<std::string>{"G05_L1C_L2W"}) << "another satellite's key is not touched";
    // The fit left the reference out: its reset stays, or is added when the gate had not fired.
    r.say.fit.out.refs = {"G01"};
    keys = {g};
    EXPECT_EQ(stationMoveResets(r, keys), (std::pair<int, int>{0, 0}));
    EXPECT_EQ(keys, std::vector<std::string>{g});
    keys.clear();
    EXPECT_EQ(stationMoveResets(r, keys), (std::pair<int, int>{0, 1}));
    EXPECT_EQ(keys, std::vector<std::string>{g});
    // A free chain's reference is not tested: its reset stays.
    r.say.fit.out.refs.clear();
    r.in.chains[1].free = true;
    keys = {e};
    EXPECT_EQ(stationMoveResets(r, keys), (std::pair<int, int>{0, 0}));
    EXPECT_EQ(keys, std::vector<std::string>{e});
}

TEST(StationMoveSettle, TheReadingWithoutTheStepsIsTakenUnlessItLosesTheMove) {
    const auto reading = [](bool moved, bool steps_out) {
        StationMoveReading r;
        r.say.cause = moved ? StationMoveCause::None : StationMoveCause::NoDisplacement;
        r.steps_out = steps_out;
        return r;
    };
    StationMoveReadings first, second;
    first.median_m  = {{"L1C_L2W", 0.10}};
    second.median_m = {{"L1C_L2W", 0.01}};
    first.station  = {{0, reading(false, false)}, {1, reading(true, false)}, {2, reading(true, false)}, {3, reading(false, false)}};
    second.station = {{0, reading(false, true)},  {1, reading(true, true)},  {2, reading(false, true)}, {3, reading(true, true)}};
    stationMoveSettle(first, second);
    EXPECT_TRUE(first.station.at(0).steps_out);
    EXPECT_TRUE(first.station.at(1).steps_out && first.station.at(1).say.moved());
    EXPECT_FALSE(first.station.at(2).steps_out);
    EXPECT_TRUE(first.station.at(2).say.moved());
    EXPECT_TRUE(first.station.at(3).say.moved());
    EXPECT_EQ(first.median_m.at("L1C_L2W"), 0.01);
}

TEST(StationMoveValue, OnlyAnEntryReplacesTheSlipTestsValue) {
    bool taken = true;
    EXPECT_EQ(stationMoveValue(nullptr, 2, "G05", "L1C_L2W", 0.3, &taken), 0.3);
    EXPECT_FALSE(taken);
    StationMoveEpoch m;
    m.armed = true;
    EXPECT_EQ(stationMoveValue(&m, 2, "G05", "L1C_L2W", 0.3), 0.3);
    m.left_m[{2, "G05", "L1C_L2W"}] = 0.002;
    EXPECT_EQ(stationMoveValue(&m, 2, "G05", "L1C_L2W", 0.3, &taken), 0.002);
    EXPECT_TRUE(taken);
    EXPECT_EQ(stationMoveValue(&m, 2, "G05", "L1C_L5Q", 0.3, &taken), 0.3);
    EXPECT_FALSE(taken);
    EXPECT_EQ(stationMoveValue(&m, 1, "G05", "L1C_L2W", 0.3), 0.3);
}

// ===========================================================================================
// The satellites' steps read without the stations that moved
// ===========================================================================================

/// Twelve stations with two references; seven of them carry one common pattern, as stations that moved together do.
TEST(StationMoveSatelliteSteps, AStationLeftOutGivesNoStepAndStillLosesTheOnesRead) {
    std::vector<IfTdCentreSample> p;
    const auto step = [](int j) { return j == 4 ? 0.12 : 0.0; };
    for (int i = 0; i < 12; ++i)
        for (int j = 1; j <= 7; ++j) {
            const std::string sat = "G0" + std::to_string(j);
            const int ref = 1 + i % 2;
            const double pattern = i < 7 ? 0.30 * (j - ref) : 0.0;
            p.push_back({i, sat, j == ref ? 0.0 : step(j) - step(ref) + pattern, j == ref});
        }
    const std::set<int> moved = {0, 1, 2, 3, 4, 5, 6};
    const SatelliteStepFit all = satelliteStepFit(p, {});
    const SatelliteStepFit out = satelliteStepFit(p, {}, moved);
    double worst_all = 0.0;
    for (const IfTdCentreSample& s : p) {
        if (s.is_ref) continue;
        if (s.sta >= 7) {
            worst_all = std::max(worst_all, std::abs(satelliteStepTakenOut(all, s)));
            EXPECT_NEAR(satelliteStepTakenOut(out, s), 0.0, 1e-9) << s.sta << s.sat;
        } else {
            // The moved station keeps its own pattern and loses G04's step.
            const int j = s.sat[2] - '0', ref = 1 + s.sta % 2;
            EXPECT_NEAR(satelliteStepTakenOut(out, s), 0.30 * (j - ref), 1e-9) << s.sta << s.sat;
        }
    }
    EXPECT_GT(worst_all, 0.10) << "read with the moved stations, the still ones take a part of the pattern";
}

// ===========================================================================================
// The PASS A stages on real detectors
// ===========================================================================================

namespace {

using Edit = std::function<void(nlohmann::json&)>;

constexpr int    kWeek     = 2444;
constexpr double kTow0     = 345600.0;   // 2026 day 316 00:00 (GPS week 2444)
constexpr int    kStations = 8;
constexpr int    kMoved    = 2;          // the station of the cases

/// The simulator's reference file with the position prior, the earthquake response and @p edit; a refusal is false.
bool loadMove(const std::string& tag, const Edit& edit, GnssConfig& cfg, LogManager& log) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    nlohmann::json& n = j["network"];
    n["station_position_prior"]     = true;
    n["station_position_sigma_h_m"] = 0.003;
    n["station_position_sigma_u_m"] = 0.010;
    n["station_open_response"]      = true;
    n["station_open_move"]          = true;
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_station_move_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

const Edit kOn = [](nlohmann::json&) {};

Edit with(const std::string& key, const nlohmann::json& value) {
    return [key, value](nlohmann::json& j) { j["network"][key] = value; };
}

/// The slip test takes the satellites' own steps out of its values.
const Edit kStepsOut = [](nlohmann::json& j) { j["network"]["cycle_slip"]["if_phase_td_sat_centre"] = "satellite"; };

/// The detectors' reference gate as the network's set-up arms it from the configuration.
IfPhaseSlipDetector::RefGateParams refGateOf(const GnssConfig& cfg) {
    const SlipQcConfig& sq = cfg.getNetworkConfig().slip_qc;
    IfPhaseSlipDetector::RefGateParams g;
    g.enable          = sq.ref_gate;
    g.k               = sq.ref_k;
    g.min_n           = sq.ref_min_n;
    g.thin_widen      = sq.ref_thin_widen;
    g.coherence       = sq.ref_coherence;
    g.max_consecutive = sq.ref_max_consecutive;
    g.ewma_alpha      = sq.ref_ewma_alpha;
    g.shrink_kappa    = sq.ref_shrink_kappa;
    g.floor_frac      = sq.ref_floor_frac;
    g.warmup_abstain  = sq.ref_warmup_abstain;
    g.elev_norm       = sq.ref_elev_norm;
    g.elev_clamp_deg  = sq.ref_elev_clamp_deg;
    return g;
}

/// A satellite's azimuth and elevation (deg) at station @p i of the network below, every one over the file's mask.
std::pair<double, double> skyAt(const Sat& s, int i) { return {s.az_deg + 23.0 * i, s.el_deg + 4.0 - 0.4 * i}; }

using SatSet = std::set<std::string>;
using Moves  = std::map<int, Eigen::Vector3d>;                      ///< station -> a further displacement (east, north, up)
using Cycles = std::map<std::pair<int, std::string>, double>;       ///< (station, satellite) -> cycles slipped on band 1

/// Eight stations with real detectors on a sky of nine GPS and six Galileo satellites, their positions carried for an
/// hour, and the PASS A stages of the slip test in the scan's order.
struct MoveNet {
    LogManager                             log_manager;
    GnssConfig                             cfg;
    std::unique_ptr<NetworkTestRun>        fx;
    fs::path                               dir;
    std::vector<std::vector<PppObservation>> modeled{std::vector<std::vector<PppObservation>>(kStations)};
    std::vector<bool>                      present = std::vector<bool>(kStations, true);
    std::set<std::string>                  shared;
    std::set<std::pair<int, std::string>>  slipped;     ///< The arcs the slip test restarted at the last epoch.
    SlipQcChannel                          qc;
    EpochEvents                            events;
    FlagRate                               fr;
    std::vector<std::map<std::string, DropReason>> drops;
    std::shared_ptr<spdlog::logger>        log{std::make_shared<spdlog::logger>(
        "test_station_move", std::make_shared<spdlog::sinks::null_sink_mt>())};
    std::vector<Eigen::Vector3d>           at{std::vector<Eigen::Vector3d>(kStations, Eigen::Vector3d::Zero())};
    Cycles                                 cycles;
    std::map<std::string, double>          step;        ///< The satellites' own steps so far (m).
    std::set<std::pair<int, std::string>>  unseen;      ///< Satellites a station does not track.
    StationMoveEpoch                       moves;       ///< The last epoch's settled readings.
    std::vector<std::string>               gate_keys;   ///< The moved station's reference resets as the detector gave them.
    int                                    e{0};
    double                                 now_s{0.0};

    MoveNet(const std::string& tag, const Edit& edit) : dir(gnss_test::tempDir() / ("station_move_" + tag)) {
        fs::create_directories(dir);
        EXPECT_TRUE(loadMove(tag, edit, cfg, log_manager));
        EXPECT_TRUE(cfg.getNetworkConfig().slip_qc.ref_gate) << "the hardened gate, as in the reference files";
        fx = std::make_unique<NetworkTestRun>(cfg, log, dir);
        fx->traces().events_trace.open(fx->traces().events_trace_path);
        now_s = TimeUtils::continuousGpsSeconds(GnssTime{kWeek, kTow0});
        for (int i = 0; i < kStations; ++i) {
            fx->setup().stations.emplace_back();
            NetStation& st = fx->setup().stations.back();
            st.name = "STA" + std::to_string(i);
            const double lat = (-60.0 + 17.0 * i) * Constants::PI / 180.0, lon = 45.0 * i * Constants::PI / 180.0;
            st.ecef = 6378137.0 * Eigen::Vector3d(std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat));
            for (std::uint8_t a = 0; a < 3; ++a) {
                LocalSlot p;
                p.ref   = rxPositionRef(a);
                p.x_lin = st.ecef(static_cast<Eigen::Index>(a));
                EXPECT_TRUE(addParam(st.params, p));
            }
            for (const auto* sats : {&kGps, &kGal})
                for (const Sat& s : *sats)
                    for (const std::string& sig : signals(s.id)) {
                        LocalSlot p;
                        p.ref = ambiguityRef(*SatId::parse(s.id), *SignalId::fromObsCode(systemOf(s.id), sig));
                        EXPECT_TRUE(addParam(st.params, p));
                    }
            st.if_slip = std::make_unique<IfPhaseSlipDetector>(cfg, log_manager);
            st.if_slip->setDeferFlagging(true);
            st.if_slip->setRefGate(refGateOf(cfg));
            pos(i).first_s = now_s - 3600.0;
        }
    }
    ~MoveNet() {
        std::error_code ec;
        fx->traces().events_trace.close();
        fs::remove_all(dir, ec);
    }

    static System systemOf(const std::string& sat) { return sat[0] == 'G' ? System::GPS : System::Galileo; }
    static std::vector<std::string> signals(const std::string& sat) {
        return sat[0] == 'G' ? std::vector<std::string>{"L1C", "L2W"} : std::vector<std::string>{"L1C", "L5Q"};
    }
    net::StationPositionCarry& pos(int i) {
        return net::put(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos);
    }
    StationOpenState& response() { return fx->ctx().carry.station_open; }
    StationOpenCounters& count() { return response().counters; }

    /// Station @p i's rows at this epoch: each phase is a constant, a scatter of up to 0.6 mm, the satellite's step,
    /// the station's displacement and the cycles slipped on band 1.
    std::vector<PppObservation> observe(int i) const {
        static constexpr double w[8] = {0.0004, -0.0003, 0.0002, 0.0005, -0.0006, 0.0001, -0.0002, 0.0003};
        const NetStation& st = fx->setup().stations[static_cast<std::size_t>(i)];
        const Coordinates::Llh llh = Coordinates::ecefToLlh(st.ecef);
        const Eigen::Matrix3d R = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
        std::vector<PppObservation> out;
        int k = 0;
        for (const auto* sats : {&kGps, &kGal})
            for (const Sat& s : *sats) {
                if (unseen.count({i, s.id})) {
                    ++k;
                    continue;
                }
                const auto [az, el] = skyAt(s, i);
                const Eigen::Vector3d u = unitEnu(az, el);
                PppObservation o{};
                o.satellite = s.id;
                o.system    = systemOf(s.id);
                o.time      = GnssTime{kWeek, kTow0 + 30.0 * e};
                o.elevation = el;
                o.azimuth   = az;
                o.los       = R * u;
                o.sat_pos   = Eigen::Vector3d::Zero();
                o.rx_pos_linearization = Eigen::Vector3d::Zero();
                const auto sit = step.find(s.id);
                const auto cit = cycles.find({i, s.id});
                const double v = 0.05 * k + w[(3 * e + k + 5 * i) % 8] + (sit == step.end() ? 0.0 : sit->second)
                                 - u.dot(at[static_cast<std::size_t>(i)]);
                ++k;
                for (const std::string& sig : signals(s.id)) {
                    o.modeled[sig]  = 0.0;
                    o.observed[sig] = v + (sig == "L1C" && cit != cycles.end()
                                               ? cit->second * Constants::GPS_L1_WAVELENGTH : 0.0);
                }
                out.push_back(std::move(o));
            }
        return out;
    }

    /// One epoch: @p move the stations further, slip @p slips, step the satellites by @p steps, then run the stages.
    void epoch(const Moves& move = {}, const Cycles& slips = {}, const std::map<std::string, double>& steps = {}) {
        for (const auto& [i, d] : move) at[static_cast<std::size_t>(i)] += d;
        for (const auto& [arc, n] : slips) cycles[arc] += n;
        for (const auto& [sat, m] : steps) step[sat] += m;
        NetworkEpoch& ep = fx->newEpoch(GnssTime{kWeek, kTow0 + 30.0 * e});
        now_s = TimeUtils::continuousGpsSeconds(ep.se.time);
        ep.clock = EpochClock{30.0, now_s, true};
        ++fx->ctx().counters.n_loop_epochs;
        std::vector<NetStation>& stations = fx->setup().stations;
        PassABuffers pa(stations.size());
        for (int i = 0; i < kStations; ++i) {
            const std::size_t ui = static_cast<std::size_t>(i);
            for (std::size_t a = 0; a < 3; ++a) {
                LocalCarry lc;
                lc.value_abs   = 0.001;
                lc.var         = 1e-6;
                lc.last_seen_s = now_s - 30.0;
                pos(i).enu[a]  = lc;
            }
            modeled[ui] = observe(i);
            pa.sta_if_resets[ui] = stations[ui].if_slip->detect(modeled[ui]);
        }
        gate_keys = pa.sta_if_resets[kMoved];
        slipped.clear();
        const PassAView v{ep.se, fx->ctx(), fx->traces(), cfg, log, 30.0, now_s, /*carry_warm=*/false, stations, modeled,
                          present, shared, slipped, qc, events.slip, kStations, false, 1, true, /*carry_invariant=*/true,
                          false, false, fx->ctx().entities.arcs, fr, nullptr, /*i_lo=*/0, pa, false, drops};
        // The scan's own order (Application::networkPassASlipScan_).
        moves = passAStationMoveReadStage(v);
        const SatelliteStepEpoch sat_steps = passASatelliteStepStage(v, moves.displaced);
        const SlipQcConfig& sq = cfg.getNetworkConfig().slip_qc;
        const SatelliteStepEpoch* test_steps =
            sq.if_phase_td_sat_centre == SlipQcConfig::IfTdCentre::Satellite ? &sat_steps : nullptr;
        passAStationMoveSettleStage(v, test_steps, moves);
        const StationMoveEpoch* taken = moves.armed ? &moves : nullptr;
        CommonBandEpoch common_band;
        passACommonBandVerdict(v, common_band, test_steps, taken);
        IfTdSatCentreSink sink{sq.if_phase_td_sat_centre_min_stations, qc.counters, nullptr, test_steps};
        std::map<net::ArcTuple, RelevelPend> pend;
        passAIfTdStage(v, nullptr, pend, nullptr, nullptr, test_steps ? &sink : nullptr, taken);
        ++e;
    }

    /// The first epoch after an hour without one: the slip detectors start anew, as networkStopReturn leaves them, and the
    /// stage reads the moves from the copies.  @ref over_stop has the same readings, with and without the stop's rule.
    void stop(const Moves& move = {}, const Cycles& slips = {}) {
        for (const auto& [i, d] : move) at[static_cast<std::size_t>(i)] += d;
        for (const auto& [arc, n] : slips) cycles[arc] += n;
        e += 120;
        NetworkEpoch& ep = fx->newEpoch(GnssTime{kWeek, kTow0 + 30.0 * e});
        now_s = TimeUtils::continuousGpsSeconds(ep.se.time);
        ep.clock = EpochClock{3630.0, now_s, true};
        ++fx->ctx().counters.n_loop_epochs;
        std::vector<NetStation>& stations = fx->setup().stations;
        PassABuffers pa(stations.size());
        std::map<int, std::shared_ptr<IfPhaseSlipDetector>>& before = fx->ctx().carry.stop_return.detectors_before;
        std::vector<std::unique_ptr<IfPhaseSlipDetector>> own(stations.size());
        for (int i = 0; i < kStations; ++i) {
            const std::size_t ui = static_cast<std::size_t>(i);
            modeled[ui]  = observe(i);
            before[i]    = std::make_shared<IfPhaseSlipDetector>(*stations[ui].if_slip);
            own[ui]      = std::make_unique<IfPhaseSlipDetector>(cfg, log_manager);
            stations[ui].if_slip->detect(modeled[ui]);   // for the two readings below
        }
        for (const bool over : {false, true})
            over_stop[over] = stationMoveReadings(stations, present, modeled, /*i_lo=*/0, kStations, cfg, /*steps=*/nullptr,
                                                  stationMoveLevel(1e-5 * 86400.0 / 30.0, 30.0, 1), over);
        for (std::size_t i = 0; i < stations.size(); ++i) stations[i].if_slip = std::move(own[i]);
        slipped.clear();
        const PassAView v{ep.se, fx->ctx(), fx->traces(), cfg, log, 3630.0, now_s, /*carry_warm=*/false, stations, modeled,
                          present, shared, slipped, qc, events.slip, kStations, false, 1, true, /*carry_invariant=*/true,
                          false, false, fx->ctx().entities.arcs, fr, nullptr, /*i_lo=*/0, pa, false, drops};
        passAStopMoveStage(v);
        ++e;
    }
    std::map<bool, StationMoveReadings> over_stop;   ///< The last stop's readings, by whether the stop's rule was on.

    /// The satellites whose arcs the slip test restarted at station @p i.
    SatSet restarted(int i) const {
        SatSet out;
        for (const auto& [s, arc] : slipped)
            if (s == i) out.insert(arc.substr(0, 3));
        return out;
    }
    /// The event rows that hold every one of @p words.
    int rows(const std::vector<std::string>& words) {
        fx->traces().events_trace.flush();
        std::ifstream f(fx->traces().events_trace_path);
        std::string line;
        int n = 0;
        while (std::getline(f, line))
            n += std::all_of(words.begin(), words.end(),
                             [&](const std::string& w) { return line.find(w) != std::string::npos; });
        return n;
    }
};

const Eigen::Vector3d kBig(0.30, -0.20, 0.10);   ///< A move that puts most arcs over their bars of about 11 cm.

/// Two quiet epochs, then @p move at the station of the cases.
void quietThenMove(MoveNet& n, const Eigen::Vector3d& move, const Cycles& slips = {},
                   const std::map<std::string, double>& steps = {}) {
    n.epoch();
    n.epoch();
    n.epoch();
    EXPECT_TRUE(n.slipped.empty()) << "quiet epochs restart nothing";
    n.epoch({{kMoved, move}}, slips, steps);
}

}  // namespace

TEST(StationMoveStages, AMovedStationIsOpenedAndNoArcIsRestarted) {
    MoveNet on("on", kOn);
    quietThenMove(on, kBig);
    ASSERT_TRUE(on.pos(kMoved).opening.has_value());
    EXPECT_EQ(on.pos(kMoved).opening->route, 'D');
    EXPECT_EQ(on.pos(kMoved).opening->open_s, on.now_s);
    EXPECT_FALSE(on.pos(kMoved).opening->restart);
    EXPECT_FALSE(on.pos(kMoved).opening->since_event);
    EXPECT_TRUE(on.slipped.empty()) << on.slipped.size() << " arc(s) restarted";
    for (int i = 0; i < kStations; ++i)
        if (i != kMoved) EXPECT_FALSE(on.pos(i).opening.has_value()) << i;
    const StationMoveReading& r = on.moves.read.station.at(kMoved);
    const Coordinates::Llh llh = Coordinates::ecefToLlh(on.fx->setup().stations[kMoved].ecef);
    const Eigen::Vector3d enu = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad).transpose() * r.say.fit.d;
    EXPECT_LT((enu - kBig).norm(), 0.005);
    EXPECT_EQ(on.count().opened_d, 1);
    EXPECT_EQ(on.count().d_epochs, 4);
    EXPECT_NEAR(on.count().d_expected, 4e-5, 1e-15);
    EXPECT_NEAR(r.say.bar, std::log10(8.0 / 1e-5), 1e-12) << "one of eight stations";
    EXPECT_EQ(on.count().d_read, 1);
    EXPECT_TRUE(on.count().d_unexplained.empty());
    EXPECT_GE(on.count().d_arcs_kept, kStationMoveTriggerArcs);
    EXPECT_EQ(on.count().d_arcs_slipped, 0);
    EXPECT_EQ(on.rows({"STATION_OPEN", "station_move", "STA2", "arcs_slipped=0"}), 1);
    EXPECT_EQ(on.rows({"STATION_OPEN", "pos_open", "route=D", "STA2"}), 1);
    // The next epoch is quiet again: nothing read, nothing restarted, the opening stands.
    on.epoch();
    EXPECT_TRUE(on.slipped.empty());
    EXPECT_EQ(on.count().opened_d, 1);
    EXPECT_TRUE(on.pos(kMoved).opening->standsAt(on.now_s));

    MoveNet off("off", with("station_open_move", false));
    quietThenMove(off, kBig);
    EXPECT_FALSE(off.moves.armed);
    EXPECT_FALSE(off.pos(kMoved).opening.has_value());
    EXPECT_GE(off.restarted(kMoved).size(), 5u) << "today's answer: most arcs of the station restarted";
    EXPECT_EQ(off.slipped.size(), 2 * off.restarted(kMoved).size()) << "both bands, no other station";
    EXPECT_EQ(off.count().d_epochs, 0);
    EXPECT_EQ(off.rows({"STATION_OPEN"}), 0);
}

TEST(StationMoveStages, ASlipOnTopRestartsItsOwnArc) {
    MoveNet n("on_top", kOn);
    quietThenMove(n, kBig, {{{kMoved, "G05"}, 1.0}});
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
    EXPECT_EQ(n.slipped, (std::set<std::pair<int, std::string>>{{kMoved, "G05_L1C"}, {kMoved, "G05_L2W"}}));
    EXPECT_EQ(n.count().d_arcs_slipped, 1);
    EXPECT_EQ(n.rows({"station_move", "left_out=G05", "arcs_slipped=1"}), 1);
}

TEST(StationMoveStages, ASlippedReferenceRestartsItsOwnArc) {
    MoveNet n("ref_on_top", kOn);
    quietThenMove(n, kBig, {{{kMoved, "G01"}, 3.0}});
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
    EXPECT_EQ(n.restarted(kMoved), SatSet{"G01"});
    EXPECT_EQ(n.slipped.size(), 2u);
    EXPECT_EQ(n.count().d_refs_slipped, 1);
}

/// A move of a metre toward the GPS reference raises every value of the chain: the detector's gate reads a step of the
/// reference and asks for its reset, which the move explains.
TEST(StationMoveStages, AReferenceResetTheMoveExplainsIsDropped) {
    MoveNet n("gate", kOn);
    const auto [az, el] = skyAt(kGps.front(), kMoved);
    quietThenMove(n, unitEnu(az, el));
    ASSERT_FALSE(n.gate_keys.empty()) << "the gate fired";
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
    EXPECT_TRUE(n.slipped.empty()) << n.slipped.size() << " arc(s) restarted";
    EXPECT_EQ(n.count().d_refs_kept, static_cast<long long>(n.gate_keys.size()));
    EXPECT_EQ(n.count().d_refs_slipped, 0);
}

TEST(StationMoveStages, AStationInItsFirstSecondsKeepsTodaysAnswer) {
    MoveNet n("guard", kOn);
    n.pos(kMoved).first_s = n.now_s;
    quietThenMove(n, kBig);
    EXPECT_FALSE(n.pos(kMoved).opening.has_value());
    EXPECT_GE(n.restarted(kMoved).size(), 5u);
    EXPECT_TRUE(n.moves.left_m.empty());
    EXPECT_EQ(n.count().d_refused.at("guard"), 1);
    EXPECT_EQ(n.rows({"station_move_refused", "cause=guard", "STA2"}), 1);
}

/// Slips on four arcs that no displacement explains are answered as slips, and a move two epochs later is still taken.
TEST(StationMoveStages, ABurstOfSlipsIsAnsweredAsSlipsAndClosesNothing) {
    const Cycles burst = {{{kMoved, "G03"}, 1.0}, {{kMoved, "G05"}, -2.0}, {{kMoved, "G07"}, 3.0}, {{kMoved, "E04"}, 2.0}};
    MoveNet n("burst", kOn);
    for (int k = 0; k < 3; ++k) n.epoch();
    n.epoch({}, burst);
    EXPECT_EQ(n.restarted(kMoved), (SatSet{"E04", "G03", "G05", "G07"}));
    EXPECT_FALSE(n.pos(kMoved).opening.has_value());
    long long unexplained = 0;
    for (const auto& [why, m] : n.count().d_unexplained) unexplained += m;
    EXPECT_EQ(unexplained, 1);
    EXPECT_EQ(n.rows({"arcs_unexplained", "STA2"}), 1);
    n.epoch();
    n.epoch({{kMoved, kBig}});
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
    EXPECT_TRUE(n.slipped.empty()) << n.slipped.size() << " arc(s) restarted";
}

/// G04's clock steps by 50 cm at the epoch of the move, and the slip test takes the satellites' steps out.
TEST(StationMoveStages, ASatellitesStepAtTheSameEpochIsNoSlipAnywhere) {
    MoveNet n("sat_step", kStepsOut);
    quietThenMove(n, kBig, {}, {{"G04", 0.50}});
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
    EXPECT_TRUE(n.moves.read.station.at(kMoved).steps_out);
    EXPECT_NEAR(n.moves.read.station.at(kMoved).say.bar, std::log10(8.0 / 0.5e-5), 1e-12) << "two readings share the level";
    EXPECT_NEAR(n.count().d_expected, 4e-5, 1e-15);
    EXPECT_TRUE(n.slipped.empty()) << n.slipped.size() << " arc(s) restarted";
    EXPECT_EQ(n.count().opened_d, 1);
}

/// The station moves a metre toward its GPS reference while that satellite's clock steps by 20 cm, and the slip test takes
/// the satellites' steps out.  The gate reads one common step and takes it out of the chain; it goes back without the
/// clock's share, and the fit finds that the move explains it: G01 is not restarted.
TEST(StationMoveStages, AReferenceIsTestedWhenTheGateMovedItsChainAndTheStepsAreOut) {
    MoveNet n("gate_steps", kStepsOut);
    const auto [az, el] = skyAt(kGps.front(), kMoved);
    quietThenMove(n, unitEnu(az, el), {}, {{"G01", -0.20}});
    ASSERT_EQ(n.fx->setup().stations[kMoved].if_slip->getLastRefRebased(), std::set<std::string>{"G01_L1C_L2W"});
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
    EXPECT_TRUE(n.moves.read.station.at(kMoved).steps_out);
    EXPECT_TRUE(n.slipped.empty()) << n.slipped.size() << " arc(s) restarted";
    EXPECT_EQ(n.count().d_refs_kept, static_cast<long long>(n.gate_keys.size()));
    EXPECT_EQ(n.count().d_refs_slipped, 0);
}

/// The same with a slip of the reference on top: the move does not explain that, and G01 alone restarts.
TEST(StationMoveStages, AReferenceThatSlippedAsWellRestartsWhenTheGateMovedItsChainAndTheStepsAreOut) {
    for (const double cycles : {-1.0, 3.0}) {
        SCOPED_TRACE(cycles);
        MoveNet n("gate_steps_slip", kStepsOut);
        const auto [az, el] = skyAt(kGps.front(), kMoved);
        quietThenMove(n, unitEnu(az, el), {{{kMoved, "G01"}, cycles}}, {{"G01", -0.20}});
        ASSERT_EQ(n.fx->setup().stations[kMoved].if_slip->getLastRefRebased(), std::set<std::string>{"G01_L1C_L2W"});
        EXPECT_TRUE(n.pos(kMoved).opening.has_value());
        EXPECT_EQ(n.slipped, (std::set<std::pair<int, std::string>>{{kMoved, "G01_L1C"}, {kMoved, "G01_L2W"}}));
        EXPECT_EQ(n.count().d_refs_slipped, 1);
    }
}

/// The satellites' reading needs five stations for a satellite.  With four others that track G01 its own step is not
/// known: the offset of the chain the gate moved is free, G01 is not tested and keeps the gate's reset.  The station is
/// opened all the same and no other arc restarts.  With five G01 is tested and kept.
TEST(StationMoveStages, WithFewerThanFiveStationsTheReferenceOfAMovedChainKeepsItsReset) {
    for (const int others : {kSatelliteStepMinStations - 1, kSatelliteStepMinStations}) {
        SCOPED_TRACE(others);
        const bool read = others >= kSatelliteStepMinStations;
        MoveNet n("gate_steps_few", kStepsOut);
        for (int i = others + 1; i < kStations; ++i) n.unseen.insert({i, "G01"});   // kMoved is one of the first
        const auto [az, el] = skyAt(kGps.front(), kMoved);
        quietThenMove(n, unitEnu(az, el));
        ASSERT_EQ(n.fx->setup().stations[kMoved].if_slip->getLastRefRebased(), std::set<std::string>{"G01_L1C_L2W"});
        EXPECT_TRUE(n.pos(kMoved).opening.has_value());
        EXPECT_TRUE(n.moves.read.station.at(kMoved).steps_out);
        EXPECT_EQ(n.slipped.size(), read ? 0u : 2u);
        EXPECT_EQ(n.restarted(kMoved), read ? SatSet{} : SatSet{"G01"});
        EXPECT_EQ(n.count().d_refs_kept, static_cast<long long>(n.gate_keys.size()) - (read ? 0 : 1));
        EXPECT_EQ(n.count().d_refs_slipped, 0);
    }
}

TEST(StationMoveStages, ThreeStationsOpenRouteBsWindow) {
    MoveNet n("group", kOn);
    for (int k = 0; k < 3; ++k) n.epoch();
    n.epoch({{1, kBig}, {2, 0.8 * kBig}, {3, 0.6 * kBig}});
    EXPECT_EQ(n.count().opened_d, 3);
    EXPECT_TRUE(n.slipped.empty()) << n.slipped.size() << " arc(s) restarted";
    EXPECT_EQ(n.count().d_groups, 1);
    const long long ep = static_cast<long long>(n.fx->ctx().counters.n_loop_epochs);
    EXPECT_EQ(n.response().b_first_ep, ep);
    EXPECT_EQ(n.response().b_last_ep, ep + 2);
    EXPECT_EQ(n.response().a_event_s, n.now_s);
    EXPECT_EQ(n.response().a_group, (std::set<int>{1, 2, 3}));
}

// A reference that sets during a stop of the network

/// The chain of constellation @p letter in a reading.
const StationMoveChain& chainOf(const StationMoveReading& r, char letter) {
    for (const StationMoveChain& c : r.in.chains)
        if (c.ref_sat[0] == letter) return c;
    throw std::out_of_range("no such chain");
}

/// The largest distance of the rows of constellation @p letter from what a displacement of the station alone gives (m).
double farFromMove(const StationMoveReading& r, char letter, const Eigen::Vector3d& d_ecef) {
    double far = 0.0;
    for (const StationMoveRow& row : r.in.rows)
        if (row.sat[0] == letter) far = std::max(far, std::abs(row.y_m - row.design.dot(d_ecef)));
    return far;
}

/// The GPS reference sets during the stop and the station moves.  The values then are what the move alone gives, for the new
/// reference's own value is put back; without that they hold a common offset, and the fit loses a row to it.
TEST(StationMoveOverAStop, AReferenceThatSetCostsNoRow) {
    MoveNet n("stop_ref_set", kOn);
    for (int k = 0; k < 3; ++k) n.epoch();
    n.unseen.insert({kMoved, "G01"});
    n.stop({{kMoved, kBig}});
    const Coordinates::Llh llh = Coordinates::ecefToLlh(n.fx->setup().stations[kMoved].ecef);
    const Eigen::Vector3d d = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad) * kBig;
    const StationMoveReading &as_is = n.over_stop.at(false).station.at(kMoved), &put = n.over_stop.at(true).station.at(kMoved);
    EXPECT_EQ(chainOf(put, 'G').ref_sat, "G02");
    EXPECT_TRUE(chainOf(put, 'G').ref_known);
    EXPECT_FALSE(chainOf(put, 'G').free);
    EXPECT_FALSE(chainOf(put, 'E').ref_known) << "its reference did not change";
    EXPECT_TRUE(chainOf(as_is, 'G').free);
    EXPECT_FALSE(chainOf(as_is, 'G').ref_known);
    EXPECT_LT(farFromMove(put, 'G', d), 0.005);
    EXPECT_GT(farFromMove(as_is, 'G', d), 0.02) << "the case needs an offset to put back";
    EXPECT_LT(farFromMove(put, 'E', d), 0.005);
    ASSERT_TRUE(put.say.fit.solved && as_is.say.fit.solved);
    EXPECT_EQ(put.say.fit.dof, as_is.say.fit.dof + 1);
    EXPECT_GT(put.say.stat, as_is.say.stat);
    // The stage takes the reading with the row, and opens the station.
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
    EXPECT_EQ(n.count().d_read, 1);
    EXPECT_EQ(n.rows({"station_move", "STA2", "dof=" + std::to_string(put.say.fit.dof) + ";"}), 1);
    EXPECT_EQ(n.count().d_stop_chains, 2 * kStations);
    EXPECT_EQ(n.count().d_stop_refs_known, 1);
    EXPECT_EQ(n.count().d_stop_chains_free, 0);
    // A station whose references stayed has the same reading to the bit.
    for (int i = 0; i < kStations; ++i) {
        if (i == kMoved) continue;
        const StationMoveReading &a = n.over_stop.at(false).station.at(i), &b = n.over_stop.at(true).station.at(i);
        EXPECT_FALSE(b.say.moved()) << i;
        ASSERT_EQ(a.in.rows.size(), b.in.rows.size());
        for (std::size_t k = 0; k < a.in.rows.size(); ++k) EXPECT_EQ(a.in.rows[k].y_m, b.in.rows[k].y_m) << i;
        EXPECT_EQ(a.say.stat, b.say.stat) << i;
    }
}

/// The new reference rose during the stop: what the detector moved the chain by is not known, and the offset stays free.
TEST(StationMoveOverAStop, ANewReferenceThatWasNotThereBeforeLeavesTheOffsetFree) {
    MoveNet n("stop_ref_rose", kOn);
    n.unseen.insert({kMoved, "G02"});
    for (int k = 0; k < 3; ++k) n.epoch();
    n.unseen.erase({kMoved, "G02"});
    n.unseen.insert({kMoved, "G01"});
    n.stop({{kMoved, kBig}});
    const StationMoveReading &as_is = n.over_stop.at(false).station.at(kMoved), &put = n.over_stop.at(true).station.at(kMoved);
    ASSERT_EQ(chainOf(put, 'G').ref_sat, "G02");
    EXPECT_TRUE(chainOf(put, 'G').free);
    EXPECT_FALSE(chainOf(put, 'G').ref_known);
    EXPECT_EQ(put.say.stat, as_is.say.stat);
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
    EXPECT_EQ(n.count().d_stop_refs_known, 0);
    EXPECT_EQ(n.count().d_stop_chains_free, 1);
}

/// The new reference slipped by three cycles during the stop: it is tested like every other arc and left out.
TEST(StationMoveOverAStop, ANewReferenceThatSlippedIsLeftOut) {
    MoveNet n("stop_ref_slipped", kOn);
    for (int k = 0; k < 3; ++k) n.epoch();
    n.unseen.insert({kMoved, "G01"});
    n.stop({{kMoved, kBig}}, {{{kMoved, "G02"}, 3.0}});
    const StationMoveReading& r = n.over_stop.at(true).station.at(kMoved);
    EXPECT_EQ(r.say.fit.out.refs, SatSet{"G02"});
    EXPECT_TRUE(r.say.fit.out.arcs.empty());
    const Coordinates::Llh llh = Coordinates::ecefToLlh(n.fx->setup().stations[kMoved].ecef);
    const Eigen::Vector3d enu = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad).transpose() * r.say.fit.d;
    EXPECT_LT((enu - kBig).norm(), 0.01);
    EXPECT_TRUE(n.pos(kMoved).opening.has_value());
}

/// Nothing moved: a reference that set during the stop opens nobody.
TEST(StationMoveOverAStop, AStationAtRestWhoseReferenceSetIsNotOpened) {
    MoveNet n("stop_rest", kOn);
    for (int k = 0; k < 3; ++k) n.epoch();
    for (int i = 0; i < kStations; ++i) n.unseen.insert({i, "G01"});
    n.stop();
    EXPECT_EQ(n.count().d_stop_refs_known, kStations);
    EXPECT_EQ(n.count().d_read, 0);
    for (int i = 0; i < kStations; ++i) EXPECT_FALSE(n.pos(i).opening.has_value()) << i;
}

/// At an epoch with no stop before it the offset stays free, as it was.
TEST(StationMoveOverAStop, AnOrdinaryEpochKeepsTheFreeOffset) {
    MoveNet n("stop_none", kOn);
    for (int k = 0; k < 3; ++k) n.epoch();
    n.unseen.insert({kMoved, "G01"});
    n.epoch({{kMoved, kBig}});
    const StationMoveChain& c = chainOf(n.moves.read.station.at(kMoved), 'G');
    EXPECT_TRUE(c.free);
    EXPECT_FALSE(c.ref_known);
    EXPECT_EQ(n.count().d_stop_chains, 0);
}

/// The reference leaves the sky: its chain is listed at that epoch and at no other.
TEST(StationMoveDetector, AChainIsListedAtTheEpochItsReferenceChanges) {
    MoveNet n("ref_change", kOn);
    n.epoch();
    n.epoch();
    IfPhaseSlipDetector& det = *n.fx->setup().stations[0].if_slip;
    EXPECT_TRUE(det.getLastRefChanged().empty());
    std::vector<PppObservation> rows = n.observe(0);
    rows.erase(rows.begin());   // G01, the GPS reference
    det.detect(rows);
    EXPECT_EQ(det.getLastRefChanged(), std::set<std::string>{det.getLastIfJumps().at("G05").state_key});
    det.detect(rows);
    EXPECT_TRUE(det.getLastRefChanged().empty());
}

// ===========================================================================================
// Route D alone
// ===========================================================================================

TEST(StationOpenRouteD, TheVarianceStepIsInTheSameEpochsCarryAndOnce) {
    MoveNet n("var", kOn);
    n.epoch();
    const StationOpenDecision d = networkStationOpenRouteD(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(),
                                                           n.fx->ep().se.time, n.now_s, {{kMoved, 5000.0}});
    EXPECT_EQ(d.open, std::vector<int>{kMoved});
    const NetworkKnobs& k = n.fx->ctx().knobs;
    const net::StationPositionCarry& pc = n.pos(kMoved);
    ASSERT_TRUE(pc.opening.has_value());
    EXPECT_EQ(pc.opening->stat, 5000.0);
    for (int a = 0; a < 3; ++a) {
        EXPECT_NEAR(stationPositionOpeningVar(k, &pc, "STA2", a, n.now_s - 30.0, n.now_s), 0.04, 1e-12) << a;
        EXPECT_EQ(stationPositionOpeningVar(k, &pc, "STA2", a, n.now_s, n.now_s + 30.0), 0.0) << a;
    }
    EXPECT_TRUE(stationOpenShields(k, &pc, n.now_s));
}

TEST(StationOpenRouteD, ASecondMoveOpensAnOpenStationAgain) {
    MoveNet n("again", kOn);
    const auto routeD = [&] {
        return networkStationOpenRouteD(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(), n.fx->ep().se.time, n.now_s,
                                        {{kMoved, 500.0}});
    };
    n.epoch();
    routeD();
    const double first = n.now_s;
    n.epoch();
    EXPECT_EQ(routeD().open.size(), 1u);
    EXPECT_GT(n.pos(kMoved).opening->open_s, first);
    EXPECT_EQ(n.pos(kMoved).opening->count, 2);
    EXPECT_EQ(n.count().opened_d, 2);
    EXPECT_EQ(n.count().opened_d_again, 1);
}

TEST(StationOpenRouteD, TheRefusals) {
    MoveNet n("refusals", with("station_open_frame_floor", 0.9));   // eight in the frame: none may leave it
    n.epoch();
    n.pos(1).first_s = n.now_s - 100.0;
    net::put(n.fx->ctx().entities.stations, StationId{4}, &net::StationState::verdict).state =
        net::StationVerdictState::Out;
    const StationOpenDecision d = networkStationOpenRouteD(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(),
                                                           n.fx->ep().se.time, n.now_s, {{1, 300.0}, {2, 200.0}, {4, 400.0}});
    EXPECT_TRUE(d.open.empty());
    std::map<int, std::string> why;
    for (const auto& [s, r] : d.refused) why[s] = stationOpenRefusalName(r);
    EXPECT_EQ(why, (std::map<int, std::string>{{1, "guard"}, {2, "frame_floor"}, {4, "station_out"}}));
    EXPECT_EQ(n.count().opened_d, 0);
    EXPECT_EQ(n.response().b_first_ep, n.response().b_last_ep) << "no window";
}

/// Two stations opened by route D at an epoch count toward route A's group of three there, and only there.
TEST(StationOpenRouteD, ItsStationsCountTowardRouteAsGroupAtTheEpoch) {
    MoveNet n("with_a", kOn);
    n.epoch();
    EXPECT_FALSE(networkStationOpenRouteA(n.fx->run(), n.fx->ep(), {{5, 20.0}}).group);
    networkStationOpenRouteD(n.fx->ctx(), n.fx->setup().stations, n.fx->traces(), n.fx->ep().se.time, n.now_s,
                             {{1, 500.0}, {2, 400.0}});
    EXPECT_EQ(networkStationOpenRouteA(n.fx->run(), n.fx->ep(), {{5, 20.0}}).open, std::vector<int>{5});
    n.epoch();
    EXPECT_FALSE(networkStationOpenRouteA(n.fx->run(), n.fx->ep(), {{5, 20.0}}).group);
}

// ===========================================================================================
// The loader
// ===========================================================================================

TEST(StationMoveLoader, OffByDefaultAndTheKnobFollows) {
    LogManager log;
    GnssConfig cfg;
    ASSERT_TRUE(loadMove("defaults", [](nlohmann::json& j) { j["network"].erase("station_open_move"); }, cfg, log));
    EXPECT_FALSE(cfg.getNetworkConfig().station_open->move);
    EXPECT_FALSE(NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig()).open_move);
    GnssConfig on;
    ASSERT_TRUE(loadMove("on", kOn, on, log));
    EXPECT_TRUE(NetworkKnobs::snapshot(on, on.getNetworkConfig()).open_move);
    EXPECT_EQ(NetworkKnobs::snapshot(on, on.getNetworkConfig()).open_move_false_per_day, 0.0288);
    GnssConfig rate;
    ASSERT_TRUE(loadMove("rate", with("station_open_move_false_per_day", 0.5), rate, log));
    EXPECT_EQ(NetworkKnobs::snapshot(rate, rate.getNetworkConfig()).open_move_false_per_day, 0.5);
}

TEST(StationMoveLoader, Refused) {
    const auto refused = [](const std::string& tag, const Edit& edit) {
        LogManager log;
        GnssConfig cfg;
        return !loadMove("refused_" + tag, edit, cfg, log);
    };
    EXPECT_FALSE(refused("none", kOn));
    EXPECT_TRUE(refused("response", with("station_open_response", false)));
    EXPECT_TRUE(refused("rate_zero", with("station_open_move_false_per_day", 0.0)));
    EXPECT_TRUE(refused("rate_negative", with("station_open_move_false_per_day", -1.0)));
    EXPECT_TRUE(refused("td", [](nlohmann::json& j) { j["network"]["cycle_slip"]["if_phase_td"] = false; }));
    EXPECT_TRUE(refused("two_way", [](nlohmann::json& j) { j["network"]["cycle_slip"]["if_phase_td_sat_centre"] = true; }));
    EXPECT_FALSE(refused("satellite", [](nlohmann::json& j) { j["network"]["cycle_slip"]["if_phase_td_sat_centre"] = "satellite"; }));
}
