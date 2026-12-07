/**
 * @file test_ar_wl_receiver_scale.cpp
 * @brief The receiver's scale of the wide-lane error (@c estimation.ambiguity_resolution.wl_rounding_receiver_scale).
 *
 * First the scale as a function of numbers: the worked example (the residuals of one start of the two-system reference
 * user, and the numbers an independent program gets from them), then each case of the rule.  Then the resolver: the rows
 * handed over, the pairs that count, and what the scale does to the rounding test.  Last the key.
 */

#include <gtest/gtest.h>

#include "common/Constants.hpp"
#include "common/EpochMeasurement.hpp"
#include "config/GnssConfig.hpp"
#include "filter/AmbiguityResolver.hpp"
#include "filter/AmbiguityResolverSetup.hpp"
#include "filter/FixingGateForms.hpp"
#include "filter/WlReceiverScale.hpp"
#include "logging/LogManager.hpp"
#include "support/ArPairScene.hpp"
#include "support/TestTempDir.hpp"

#include <fmt/format.h>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
using gnss_test::ArScene;
using gnss_test::ArStageRig;
using gnss_test::contains;
using gnss_test::kFL1;
using gnss_test::kFL2;
using gnss_test::kFL5;
namespace fs = std::filesystem;

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

/// One satellite's post-fit residuals at one epoch, against E21 or G10 [m]; one stated sigma for both code rows.
struct Row {
    double      tow;
    const char* sat;
    double      code_hi, code_lo, phase_hi, phase_lo, sigma;
};

/// SCRZ, 2026 day 145, 03:05:00 to 03:06:30: the first four epochs at which the resolver ran.
const std::vector<Row> kScrz{
    { 97500, "E07", -0.353925, -0.094405, -0.001291, 0.000709, 0.825402 },
    { 97500, "E13", -0.34587, -0.540623, 0.00038, -0.000245, 0.669798 },
    { 97500, "E23", -0.689405, -0.008793, 0.000732, -0.000425, 0.566946 },
    { 97500, "E26", -0.000618, -0.579703, -0.001182, 0.000633, 0.512706 },
    { 97500, "E27", -0.5496, 0.143437, 0.00115, -0.000649, 0.763617 },
    { 97500, "E33", -0.459529, -0.685638, -0.002967, 0.001614, 0.924326 },
    { 97500, "G16", 1.40201, -0.691151, 0.000271, -0.000156, 0.478575 },
    { 97500, "G18", 0.642636, 0.195096, -0.002411, 0.001491, 0.904323 },
    { 97500, "G23", 0.150643, 0.11102, -0.000181, 0.000119, 0.509007 },
    { 97500, "G26", 0.902977, -0.142149, -0.000294, 0.000197, 0.473919 },
    { 97500, "G27", 0.589826, -0.666723, 0.002321, -0.001422, 0.663932 },
    { 97500, "G32", 0.418809, -0.100349, -0.000388, 0.000245, 0.805415 },
    { 97530, "E07", -0.106494, -0.074784, 0.000361, -0.000204, 0.822485 },
    { 97530, "E13", -0.570154, -0.1651, -8.5e-05, 2.7e-05, 0.67152 },
    { 97530, "E23", -0.598984, -0.629868, 0.000114, -0.000105, 0.566086 },
    { 97530, "E26", 0.179343, -0.471083, -0.000954, 0.000516, 0.513137 },
    { 97530, "E27", -0.039693, 0.293332, -0.000799, 0.000458, 0.767825 },
    { 97530, "E33", -0.187561, -1.059044, 0.000592, -0.00038, 0.92264 },
    { 97530, "G16", 1.151047, 0.328343, -0.000248, 0.000197, 0.478258 },
    { 97530, "G18", 0.685101, -0.09043, 9.8e-05, -4.3e-05, 0.908209 },
    { 97530, "G23", 0.451551, 0.469564, -0.001397, 0.000882, 0.510297 },
    { 97530, "G26", 1.079322, 0.043508, -0.001535, 0.000964, 0.474503 },
    { 97530, "G27", 0.754459, -0.335306, 0.000376, -0.000222, 0.661242 },
    { 97530, "G32", 0.311143, 0.307978, -0.000987, 0.000624, 0.800955 },
    { 97560, "E07", 0.163552, -0.091248, -0.000696, 0.000391, 0.819602 },
    { 97560, "E13", 0.030691, 0.384141, -0.000839, 0.000486, 0.67325 },
    { 97560, "E23", -0.533015, -0.889198, 0.000424, -0.000288, 0.565243 },
    { 97560, "E26", 0.242087, -0.260189, -0.000412, 0.000225, 0.513573 },
    { 97560, "E27", 0.211112, 0.553451, -0.001044, 0.000612, 0.772093 },
    { 97560, "E33", -0.63399, -0.766849, -0.003348, 0.001819, 0.920976 },
    { 97560, "G16", 0.713986, 1.166607, 0.001723, -0.000974, 0.477953 },
    { 97560, "G18", 0.437992, -0.193264, 0.000236, -0.000139, 0.912128 },
    { 97560, "G23", 0.78223, 0.848112, -0.000753, 0.000517, 0.511608 },
    { 97560, "G26", 1.20418, 0.341215, -0.001125, 0.000732, 0.475099 },
    { 97560, "G27", 0.889428, 0.296723, 0.00014, -4.6e-05, 0.658583 },
    { 97560, "G32", 0.130666, 0.619647, 0.001434, -0.000837, 0.796556 },
    { 97590, "E07", 0.270542, -0.290301, -0.001211, 0.000673, 0.816752 },
    { 97590, "E13", 0.427449, 0.804001, -0.0011, 0.00066, 0.674988 },
    { 97590, "E23", -0.519816, -0.739839, -0.00115, 0.000597, 0.564416 },
    { 97590, "E26", 0.238584, 0.060054, 0.000845, -0.000461, 0.514013 },
    { 97590, "E27", -0.068496, 1.093218, -0.001482, 0.000873, 0.776422 },
    { 97590, "E33", -0.059129, -0.188461, -0.003246, 0.001803, 0.919332 },
    { 97590, "G16", 0.73572, 0.964878, 0.001775, -0.001014, 0.477661 },
    { 97590, "G18", 0.320404, -0.584772, -0.001825, 0.001093, 0.916079 },
    { 97590, "G23", 1.181744, 0.857131, 0.000237, -7.3e-05, 0.512938 },
    { 97590, "G26", 1.220107, 0.438265, -0.000634, 0.000438, 0.475708 },
    { 97590, "G27", 0.702975, 0.399809, 0.001049, -0.000599, 0.655957 },
    { 97590, "G32", 0.025833, 0.618859, 0.002878, -0.001717, 0.792216 } };

/// What an independent program gets from them (gates/rule3_1207/spec_check.py).
struct Want {
    double    tow, scale, rms, rho;
    long long values, pairs;
};
const std::vector<Want> kScrzWant{ { 97500, 1.0, 0.807522, kNaN, 12, 0 },
                                   { 97530, 1.0, 0.983348, kNaN, 24, 12 },
                                   { 97560, 5.649781, 1.155194, 0.919742, 36, 24 },
                                   { 97590, 6.608630, 1.250469, 0.930869, 48, 36 } };

bool isGps(const std::string& sat) { return sat[0] == 'G'; }

std::map<std::string, double> scrzValues(double tow) {
    std::map<std::string, double> out;
    for (const Row& r : kScrz)
        if (r.tow == tow)
            out[std::string(r.sat) + (isGps(r.sat) ? "|G10" : "|E21")] =
                wlScaleValue(kFL1, isGps(r.sat) ? kFL2 : kFL5,
                             { r.code_hi, r.code_lo, r.phase_hi, r.phase_lo, r.sigma, r.sigma }).value();
    return out;
}

/// @p n pairs of one constellation, all at @p value.
std::map<std::string, double> same(int n, double value, char system = 'G', const std::string& ref = "G10") {
    std::map<std::string, double> out;
    for (int k = 0; k < n; ++k) out[fmt::format("{}{:02d}|{}", system, 11 + k, ref)] = value;
    return out;
}

constexpr double kT = 1e9;   ///< An epoch [continuous GPS seconds].

} // namespace

// ---------------------------------------------------------------------------
// The scale as a function of numbers
// ---------------------------------------------------------------------------

TEST(ArWlScaleWindow, TheWorkedExample) {
    EXPECT_NEAR(scrzValues(97500).at("E07|E21"), 0.399813, 1e-6);
    EXPECT_NEAR(scrzValues(97500).at("G16|G10"), -1.417949, 1e-6);
    WlScaleWindow window;
    for (const Want& w : kScrzWant) {
        SCOPED_TRACE(w.tow);
        const WlReceiverScale s = window.step(w.tow, scrzValues(w.tow));
        EXPECT_NEAR(s.scale, w.scale, 1e-5);
        EXPECT_NEAR(s.rms, w.rms, 1e-6);
        EXPECT_EQ(std::isnan(s.rho), std::isnan(w.rho));
        if (!std::isnan(w.rho)) EXPECT_NEAR(s.rho, w.rho, 1e-6);
        EXPECT_EQ(s.values, w.values);
        EXPECT_EQ(s.pairs, w.pairs);
    }
}

TEST(ArWlScaleWindow, AValueIsTheWideLaneResidualOverTheCodesSigma) {
    const double sd = 0.5 * std::sqrt(kFL1 * kFL1 + kFL2 * kFL2) / (kFL1 + kFL2);   // both code rows at 0.5 m
    EXPECT_NEAR(*wlScaleValue(kFL1, kFL2, { 0.3, 0.3, 0, 0, 0.5, 0.5 }), -0.3 / sd, 1e-12);
    EXPECT_NEAR(*wlScaleValue(kFL1, kFL2, { 0, 0, 0.01, 0.01, 0.5, 0.5 }), 0.01 / sd, 1e-12);
    // an ionospheric error of the model, with its two signs and the square of the frequency ratio, is no wide-lane residual
    const double g = kFL1 * kFL1 / (kFL2 * kFL2);
    EXPECT_NEAR(*wlScaleValue(kFL1, kFL2, { 0.2, 0.2 * g, -0.2, -0.2 * g, 0.5, 0.5 }), 0.0, 1e-12);
    // nor is an error common to the four rows
    EXPECT_NEAR(*wlScaleValue(kFL1, kFL2, { 0.2, 0.2, 0.2, 0.2, 0.5, 0.5 }), 0.0, 1e-12);
}

TEST(ArWlScaleWindow, WithoutAFiniteResidualOrASigmaThereIsNoValue) {
    EXPECT_FALSE(wlScaleValue(kFL1, kFL2, { kNaN, 0.1, 0, 0, 0.5, 0.5 }));
    EXPECT_FALSE(wlScaleValue(kFL1, kFL2, { 0.1, 0.1, 0, kNaN, 0.5, 0.5 }));
    EXPECT_FALSE(wlScaleValue(kFL1, kFL2, { 0.1, 0.1, 0, 0, 0, 0 }));
    EXPECT_FALSE(wlScaleValue(kFL1, kFL2, { 0.1, 0.1, 0, 0, kNaN, 0.5 }));
}

TEST(ArWlScaleWindow, FewerThan21PairsOfValuesGiveOne) {
    for (const int n : { kWlScaleMinPairs - 1, kWlScaleMinPairs }) {
        WlScaleWindow window;
        window.step(kT, same(n, 2.0));
        const WlReceiverScale s = window.step(kT + 30, same(n, -2.0));
        EXPECT_EQ(s.pairs, n);
        EXPECT_NEAR(s.rms, 2.0, 1e-12);
        EXPECT_NEAR(s.scale, n < 21 ? 1.0 : 2.0, 1e-12);
        EXPECT_EQ(std::isnan(s.rho), n < 21);
    }
}

TEST(ArWlScaleWindow, RhoIsCutAtBothEnds) {
    WlScaleWindow lasting, alternating;
    lasting.step(kT, same(30, 1.5));
    const WlReceiverScale a = lasting.step(kT + 30, same(30, 1.5));
    EXPECT_NEAR(a.rho, 1.0, 1e-12);
    EXPECT_NEAR(a.scale, 1.5 * std::sqrt(1.98 / 0.02), 1e-9);
    alternating.step(kT, same(30, 1.5));
    const WlReceiverScale b = alternating.step(kT + 30, same(30, -1.5));
    EXPECT_NEAR(b.rho, -1.0, 1e-12);
    EXPECT_NEAR(b.scale, 1.5, 1e-12);
}

TEST(ArWlScaleWindow, AScaleUnderOneIsUsedAsOne) {
    WlScaleWindow window;
    window.step(kT, same(30, 0.4));
    const WlReceiverScale s = window.step(kT + 30, same(30, -0.4));
    EXPECT_NEAR(s.scale, 0.4, 1e-12);
    EXPECT_EQ(s.factor(), 1.0);
    EXPECT_EQ(WlReceiverScale{}.factor(), 1.0);
    EXPECT_NEAR((WlReceiverScale{ 2.5 }.factor()), 2.5, 1e-12);
}

TEST(ArWlScaleWindow, AGapLosesOnlyThePairsOfValuesAcrossIt) {
    for (const double gap : { 45.0, 46.0 }) {
        SCOPED_TRACE(gap);
        WlScaleWindow window;
        window.step(kT, same(12, 1.0));
        window.step(kT + 30, same(12, 1.0));
        const WlReceiverScale s = window.step(kT + 30 + gap, same(12, 1.0));
        EXPECT_EQ(s.values, 36);
        EXPECT_EQ(s.pairs, gap > 45.0 ? 12 : 24);
        EXPECT_EQ(window.step(kT + 60 + gap, same(12, 1.0)).pairs, gap > 45.0 ? 24 : 36);
    }
}

TEST(ArWlScaleWindow, AValueLeavesTheWindowAtTwentyMinutes) {
    WlScaleWindow window;
    window.step(kT, same(30, 3.0));
    window.step(kT + 30, same(30, 3.0));
    EXPECT_EQ(window.step(kT + 1199, same(1, 1.0)).values, 61);   // ages 1199 and 1169
    WlReceiverScale s = window.step(kT + 1200, same(1, 1.0));
    EXPECT_EQ(s.values, 32);    // the 30 of age 1200 are gone
    EXPECT_EQ(s.pairs, 31);     // theirs formed pairs at the next epoch: of age 1170, they stay
    s = window.step(kT + 1230, same(1, 1.0));
    EXPECT_EQ(s.values, 3);
    EXPECT_EQ(s.pairs, 2);
}

TEST(ArWlScaleWindow, AfterTwentyMinutesWithoutAnEpochItIsOne) {
    WlScaleWindow window;
    window.step(kT, same(30, 3.0));
    EXPECT_GT(window.step(kT + 30, same(30, 3.0)).scale, 1.0);
    const WlReceiverScale s = window.step(kT + 30 + 1200, same(30, 3.0));
    EXPECT_EQ(s.values, 30);
    EXPECT_EQ(s.pairs, 0);
    EXPECT_EQ(s.scale, 1.0);
}

TEST(ArWlScaleWindow, AtANewReferenceThatConstellationAddsNoPairOfValuesForOneEpoch) {
    const auto both = [](const std::string& galileo_ref) {
        auto out = same(8, 1.0);
        out.merge(same(6, 1.0, 'E', galileo_ref));
        return out;
    };
    WlScaleWindow window;
    window.step(kT, both("E21"));
    EXPECT_EQ(window.step(kT + 30, both("E21")).pairs, 14);
    EXPECT_EQ(window.step(kT + 60, both("E07")).pairs, 14 + 8);
    EXPECT_EQ(window.step(kT + 90, both("E07")).pairs, 14 + 8 + 14);
}

TEST(ArWlScaleWindow, OnlyTheEpochBeforeFormsPairsOfValues) {
    WlScaleWindow window;
    window.step(kT, same(12, 1.0));
    window.step(kT + 1, {});
    const WlReceiverScale s = window.step(kT + 2, same(12, 1.0));
    EXPECT_EQ(s.values, 24);
    EXPECT_EQ(s.pairs, 0);
}

TEST(ArWlScaleWindow, TimeThatDoesNotAdvanceStartsItAnew) {
    for (const double t : { kT + 30, kT }) {
        WlScaleWindow window;
        window.step(kT, same(30, 3.0));
        window.step(kT + 30, same(30, 3.0));
        const WlReceiverScale s = window.step(t, same(30, 3.0));
        EXPECT_EQ(s.values, 30);
        EXPECT_EQ(s.pairs, 0);
        EXPECT_EQ(s.scale, 1.0);
    }
}

TEST(ArWlScaleWindow, TheCensusOfARun) {
    WlScaleCensus c;
    EXPECT_TRUE(std::isnan(c.at(0.5)));
    for (const double s : { 1.0, 5.65, 0.95, 2.0, 1.0 }) c.add(s);
    EXPECT_EQ(c.epochs, 5);
    EXPECT_EQ(c.over_one, 2);
    EXPECT_NEAR(c.at(0.0), 0.95, 1e-12);
    EXPECT_NEAR(c.at(0.5), 1.0, 1e-12);
    EXPECT_NEAR(c.at(1.0), 5.65, 1e-12);
}

// ---------------------------------------------------------------------------
// Through the resolver
// ---------------------------------------------------------------------------

namespace {

/// The wide-lane rules of the two-system reference user, with the rounding test.
AmbiguityResolverConfig scaleConfig(bool receiver_scale, bool branch_check = true) {
    AmbiguityResolverConfig c;
    c.ar_mode                    = 3;
    c.wl_from_float              = true;
    c.nl_iono_free_row           = true;
    c.wl_branch_check            = branch_check;
    c.wl_branch_persist_s        = 120.0;
    c.wl_max_frac                = 0.40;
    c.nl_sigma_floor_cyc         = 0.04;
    c.wl_admit_rounding_test     = true;
    c.wl_rounding_alpha          = 1e-6;
    c.wl_rounding_receiver_scale = receiver_scale;
    return c;
}

/// The satellites of one constellation against its reference, each wide lane at @p w cycles with the stated @p sigma_w.
ArScene floats(System sys, const std::vector<std::string>& sats, double tow, double w = 3.0, double sigma_w = 1.0) {
    const bool   gps = sys == System::GPS;
    const double f2  = gps ? kFL2 : kFL5;
    const double l1 = Constants::SPEED_OF_LIGHT / kFL1, l2 = Constants::SPEED_OF_LIGHT / f2;
    std::vector<gnss_test::ArSceneSat> list;
    for (const auto& sat : sats) list.push_back({ sat, 100.0 + w, 100.0 });
    ArScene s(gps ? "G10" : "E21", list, sys, "L1C", gps ? "L2W" : "L5Q", kFL1, f2,
              sigma_w * sigma_w / (1.0 / (l1 * l1) + 1.0 / (l2 * l2)), tow);
    s.P(0, 0) = s.P(1, 1) = 1e-12;   // the reference's two signals
    return s;
}

const std::vector<std::string> kSeven{ "G11", "G12", "G13", "G14", "G15", "G16", "G17" };

/// The four rows of one pair: label, signal, residual [m], stated sigma [m].
struct UpdateRow {
    std::string label, signal;
    double      residual, sigma;
};

/// An update with these rows (the pairs of satellites of a differenced user), its variances in R_full or in R_v.
EpochMeasurement update(const std::vector<UpdateRow>& rows, bool full = true) {
    EpochMeasurement m;
    const auto n = static_cast<Eigen::Index>(rows.size());
    m.residuals = Eigen::VectorXd::Zero(n);
    Eigen::VectorXd var(n);
    for (Eigen::Index i = 0; i < n; ++i) {
        const UpdateRow& r = rows[static_cast<std::size_t>(i)];
        m.satellite_ids.push_back(r.label);
        m.signal_types.push_back(r.signal);
        m.residuals(i) = r.residual;
        var(i)         = r.sigma * r.sigma;
    }
    if (full) m.R_full = var.asDiagonal();
    else      m.R_v = var;
    return m;
}

/// Rows that give every pair of @p s the value @p value: the code residuals alone, stated at 1 m.
std::vector<UpdateRow> rowsOf(const ArScene& s, double value) {
    std::vector<UpdateRow> out;
    for (const auto& p : s.pairs) {
        const double f2 = isGps(p.sat_i) ? kFL2 : kFL5;
        const double sd = std::sqrt(kFL1 * kFL1 + f2 * f2) / (kFL1 + f2);
        out.push_back({ p.sat_i + "-" + p.sat_ref, p.signal, 0.0, 0.01 });
        out.push_back({ p.sat_i + "-" + p.sat_ref, "C" + p.signal.substr(1), -value * sd, 1.0 });
    }
    return out;
}

/// The last line of @p text that has @p word.
std::string lineOf(const std::string& text, const std::string& word) {
    std::istringstream in(text);
    std::string out;
    for (std::string line; std::getline(in, line);)
        if (contains(line, word)) out = line;
    return out;
}

/// The WLSCALE line of one epoch: its rows handed over, then the search.
std::string scaleLine(ArStageRig& rig, const ArScene& s, const std::vector<UpdateRow>& rows, bool full = true) {
    rig.text.str("");
    rig.resolver->readPostFitRows(update(rows, full));
    gnss_test::resolve(rig, s);
    return lineOf(rig.logText(), "WLSCALE");
}

/// Four epochs of seven satellites whose values alternate at @p scale: 21 pairs of values, so the scale is @p scale.
void learn(ArStageRig& rig, double scale, double tow) {
    for (int k = 0; k < 4; ++k) {
        const ArScene s = floats(System::GPS, kSeven, tow + 30.0 * k);
        scaleLine(rig, s, rowsOf(s, k % 2 ? -scale : scale));
    }
}

} // namespace

TEST(ArWlScaleResolver, TheWorkedExampleFromTheRowsOfTheUpdate) {
    for (const bool full : { true, false }) {
        ArStageRig rig(scaleConfig(true));
        for (const Want& w : kScrzWant) {
            std::vector<std::string> gps, galileo;
            std::vector<UpdateRow> rows;
            for (const Row& r : kScrz) {
                if (r.tow != w.tow) continue;
                const bool g = isGps(r.sat);
                (g ? gps : galileo).push_back(r.sat);
                const std::string label = std::string(r.sat) + (g ? "-G10" : "-E21");
                rows.push_back({ label, "C1C", r.code_hi, r.sigma });
                rows.push_back({ label, g ? "C2W" : "C5Q", r.code_lo, r.sigma });
                rows.push_back({ label, "L1C", r.phase_hi, 0.01 });
                rows.push_back({ label, g ? "L2W" : "L5Q", r.phase_lo, 0.01 });
            }
            const std::string line = scaleLine(rig, gnss_test::joined(floats(System::GPS, gps, w.tow),
                                                                      floats(System::Galileo, galileo, w.tow)), rows, full);
            EXPECT_TRUE(contains(line, fmt::format("tow={:.1f} scale={:.4f} rms={:.4f} rho={:.4f} values={} pairs={}", w.tow,
                                                   w.scale, w.rms, w.rho, w.values, w.pairs))) << line;
        }
        EXPECT_TRUE(contains(rig.resolver->wlRoundingRunEndLine(),
                             "the receiver's scale (wl_rounding_receiver_scale): 4 epochs, 2 of them over 1, smallest 1.00, "
                             "median 1.00, largest 6.61; satellite-epochs (satellites) whose odds pass without it and fail "
                             "with it 0 (0)"))
            << rig.resolver->wlRoundingRunEndLine();
    }
}

TEST(ArWlScaleResolver, APairThatLacksARowIsLeftOut) {
    const std::vector<std::string> two{ "G11", "G12" };
    const ArScene s = floats(System::GPS, two, 1000.0);
    for (const std::string signal : { "C1C", "C2W", "L1C", "L2W" }) {
        SCOPED_TRACE(signal);
        ArStageRig rig(scaleConfig(true));
        std::vector<UpdateRow> rows;
        for (const UpdateRow& r : rowsOf(s, 1.0))
            if (!(r.label == "G11-G10" && r.signal == signal)) rows.push_back(r);
        EXPECT_TRUE(contains(scaleLine(rig, s, rows), "values=1 "));
    }
    ArStageRig rig(scaleConfig(true));
    EXPECT_TRUE(contains(scaleLine(rig, s, rowsOf(s, 1.0)), "values=2 "));
}

TEST(ArWlScaleResolver, APairWhoseRowsAreAgainstAnotherSatelliteIsLeftOut) {
    const ArScene s = floats(System::GPS, { "G11", "G12" }, 1000.0);
    const struct { const char *from, *to; } cases[] = {
        { "G11-G10", "G11-G12" },   // another pivot
        { "G11-G10", "G11" } };     // an undifferenced row
    for (const auto& c : cases) {
        SCOPED_TRACE(c.to);
        ArStageRig rig(scaleConfig(true));
        std::vector<UpdateRow> rows = rowsOf(s, 1.0);
        for (UpdateRow& r : rows)
            if (r.label == c.from) r.label = c.to;
        EXPECT_TRUE(contains(scaleLine(rig, s, rows), "values=1 "));
    }
}

TEST(ArWlScaleResolver, ASatelliteThatSitsOutIsLeftOut) {
    ArStageRig rig(scaleConfig(true));
    const ArScene s = floats(System::GPS, { "G11", "G12", "G13" }, 1000.0);
    ArWlcStageTestAccess::sitOut(*rig.resolver, { "G12" });
    EXPECT_TRUE(contains(scaleLine(rig, s, rowsOf(s, 1.0)), "values=2 "));
    ArWlcStageTestAccess::sitOut(*rig.resolver, { "G10" });   // the reference: none is left
    EXPECT_TRUE(contains(scaleLine(rig, floats(System::GPS, { "G11", "G12", "G13" }, 1030.0), rowsOf(s, 1.0)), "values=2 "));
}

TEST(ArWlScaleResolver, TheRowsServeOneEpoch) {
    ArStageRig rig(scaleConfig(true));
    const ArScene s = floats(System::GPS, kSeven, 1000.0);
    EXPECT_TRUE(contains(scaleLine(rig, s, rowsOf(s, 1.0)), "values=7 pairs=0"));
    rig.text.str("");
    gnss_test::resolve(rig, floats(System::GPS, kSeven, 1030.0));   // no update was handed over
    EXPECT_TRUE(contains(lineOf(rig.logText(), "WLSCALE"), "values=7 pairs=0"));
}

TEST(ArWlScaleResolver, ASlipAHoldOrAReleaseClearsNothing) {
    ArStageRig rig(scaleConfig(true));
    ArScene s = floats(System::GPS, kSeven, 1000.0);
    scaleLine(rig, s, rowsOf(s, 1.0));
    ArWlcStageTestAccess::restartArc(*rig.resolver, "G11", "L1C");
    ArWlcStageTestAccess::restartArc(*rig.resolver, "G10", "L2W");
    s = floats(System::GPS, kSeven, 1030.0);
    EXPECT_TRUE(contains(scaleLine(rig, s, rowsOf(s, 1.0)), "values=14 pairs=7"));
    s = floats(System::GPS, kSeven, 1060.0, 3.0, 0.002);   // held
    EXPECT_TRUE(contains(scaleLine(rig, s, rowsOf(s, 1.0)), "values=21 pairs=14"));
    s = floats(System::GPS, kSeven, 1090.0);               // and released
    EXPECT_TRUE(contains(scaleLine(rig, s, rowsOf(s, 1.0)), "values=28 pairs=21"));
}

TEST(ArWlScaleResolver, TheScaleIsThatOfThisEpochForEveryPair) {
    // Seven values at each epoch: at the fourth the 21st pair of values is in, and every pair of that epoch reads it.
    for (const bool branch_check : { false, true }) {
        ArStageRig rig(scaleConfig(true, branch_check));
        for (int k = 0; k < 4; ++k) {
            const ArScene s = floats(System::GPS, kSeven, 1000.0 + 30.0 * k, 3.0, 0.1);
            scaleLine(rig, s, rowsOf(s, k % 2 ? -2.0 : 2.0));
            std::istringstream in(rig.logText());
            int n = 0;
            for (std::string line; std::getline(in, line);) {
                if (!contains(line, "WLROUND")) continue;
                ++n;
                EXPECT_TRUE(contains(line, k < 3 ? " scale=1.0000 " : " scale=2.0000 ")) << line;
            }
            EXPECT_EQ(n, 7);
        }
    }
}

TEST(ArWlScaleResolver, TheOddsAreReadAtTheEnlargedSigma) {
    const double w = 3.1, sigma = 0.12;
    ASSERT_LE(wlRoundingFailureProbability(w, sigma), 1e-6);
    ASSERT_GT(wlRoundingFailureProbability(w, 2.0 * sigma), 1e-6);
    for (const bool branch_check : { false, true }) {
        SCOPED_TRACE(branch_check ? "branch check" : "plain");
        ArStageRig rig(scaleConfig(true, branch_check));
        learn(rig, 2.0, 1000.0);
        const ArScene s = floats(System::GPS, { "G11" }, 1120.0, w, sigma);
        scaleLine(rig, s, {});
        const std::string line = lineOf(rig.logText(), "WLROUND");
        EXPECT_TRUE(contains(line, fmt::format("sigma_w={:.4f} p_wrong={:.3e} ", sigma,
                                               wlRoundingFailureProbability(w, 2.0 * sigma)))) << line;
        EXPECT_TRUE(contains(line, "code=refuse")) << line;
        EXPECT_TRUE(contains(line, " scale=2.0000 ")) << line;
        const WlRoundingCounters& c = rig.resolver->wlRoundingCounters();
        EXPECT_EQ(c.refused_by_scale.epochs, 1);
        EXPECT_EQ(c.refused_by_scale.satellites, std::set<std::string>{ "G11" });
        EXPECT_EQ(c.passed, 0);
        EXPECT_TRUE(contains(rig.resolver->wlRoundingRunEndLine(), "whose odds pass without it and fail with it 1 (1)"))
            << rig.resolver->wlRoundingRunEndLine();
    }
}

TEST(ArWlScaleResolver, AQuietReceiverIsReadAtTheStatedSigma) {
    for (const bool branch_check : { false, true }) {
        ArStageRig rig(scaleConfig(true, branch_check));
        learn(rig, 0.4, 1000.0);
        scaleLine(rig, floats(System::GPS, { "G11" }, 1120.0, 3.1, 0.12), {});
        const std::string line = lineOf(rig.logText(), "WLROUND");
        EXPECT_TRUE(contains(line, fmt::format("p_wrong={:.3e} ", wlRoundingFailureProbability(3.1, 0.12)))) << line;
        EXPECT_TRUE(contains(line, "code=admit")) << line;
        EXPECT_TRUE(contains(line, " scale=0.4000 ")) << line;
        EXPECT_EQ(rig.resolver->wlRoundingCounters().refused_by_scale.epochs, 0);
    }
}

TEST(ArWlScaleResolver, TheSettleTestReadsTheStatedSigma) {
    AmbiguityResolverConfig c = scaleConfig(true);
    c.wl_rounding_settle_test = true;
    ArStageRig rig(c);
    learn(rig, 2.0, 1000.0);
    scaleLine(rig, floats(System::GPS, { "G27" }, 1120.0, 9.0, 0.5), {});
    scaleLine(rig, floats(System::GPS, { "G27" }, 1150.0, 3.0, 0.1), {});
    const std::string line = lineOf(rig.logText(), "WLROUND");
    EXPECT_TRUE(contains(line, fmt::format("settle={:.2f}", 6.0 / std::sqrt(0.25 - 0.01)))) << line;
}

TEST(ArWlScaleResolver, BesideTheRuleInForceTheScaleHoldsBackTheRoundingTestAlone) {
    for (const bool branch_check : { false, true }) {
        AmbiguityResolverConfig c = scaleConfig(true, branch_check);
        c.wl_rounding_adds = true;
        ArStageRig rig(c);
        learn(rig, 2.5, 1000.0);
        for (int k = 0; k < 6; ++k)   // |d| + 3 sigma = 0.37: the cap admits; the odds pass at 0.12 and fail at 0.30
            scaleLine(rig, floats(System::GPS, { "G11" }, 1120.0 + 30.0 * k, 3.01, 0.12), {});
        EXPECT_TRUE(contains(lineOf(rig.logText(), "WLFLOAT"), "admitted=1")) << rig.logText();
        const WlRoundingCounters& n = rig.resolver->wlRoundingCounters();
        EXPECT_EQ(n.by_rule.epochs, 6);
        EXPECT_EQ(n.by_rounding.epochs + n.by_both.epochs + n.unripe.epochs, 0);
        EXPECT_EQ(n.refused_by_scale.epochs, 6);
    }
}

TEST(ArWlScaleResolver, OffNothingIsReadOrSaid) {
    for (const bool branch_check : { false, true }) {
        ArStageRig on(scaleConfig(true, branch_check)), off(scaleConfig(false, branch_check));
        EXPECT_TRUE(on.resolver->wlReceiverScaleActive());
        EXPECT_FALSE(off.resolver->wlReceiverScaleActive());
        learn(off, 2.0, 1000.0);
        const ArScene s = floats(System::GPS, { "G11" }, 1120.0, 3.1, 0.12);
        EXPECT_TRUE(scaleLine(off, s, rowsOf(s, 2.0)).empty());
        EXPECT_FALSE(contains(off.logText(), "scale="));
        EXPECT_TRUE(contains(lineOf(off.logText(), "WLROUND"), "code=admit"));
        EXPECT_EQ(off.resolver->wlRoundingCounters().scale.epochs, 0);
        EXPECT_FALSE(contains(off.resolver->wlRoundingRunEndLine(), "scale")) << off.resolver->wlRoundingRunEndLine();
    }
}

TEST(ArWlScaleResolver, WithoutTheRoundingTestOrTheFloatWideLaneItIsNotInForce) {
    AmbiguityResolverConfig c = scaleConfig(true);
    c.wl_admit_rounding_test = false;
    EXPECT_FALSE(ArStageRig(c).resolver->wlReceiverScaleActive());
    c = scaleConfig(true, false);
    c.wl_from_float = false;
    EXPECT_FALSE(ArStageRig(c).resolver->wlReceiverScaleActive());
}

// ---------------------------------------------------------------------------
// The key
// ---------------------------------------------------------------------------

namespace {

struct Loaded {
    GnssConfig  cfg;
    std::string log_text;
    bool        ok{ false };
};

Loaded load(const std::string& ar_body) {
    Loaded out;
    const fs::path dir = gnss_test::tempDir() / "ar_wl_receiver_scale_cfg";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    LogManager log;
    spdlog::drop("gnss_config");
    log.initialize(dir, LogLevel::Info);
    std::ostringstream text;
    log.getLogger("gnss_config")->sinks().push_back(std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
    const fs::path file = dir / "config.json";
    {
        std::ofstream f(file);
        f << R"({ "processing": { "mode": "ppp-rtk", "active_systems": ["GPS", "Galileo"] },
                  "estimation": { "ambiguity_resolution": { "mode": 3, "wl_from_float": true )" << ar_body << R"( } } })";
    }
    out.ok = out.cfg.loadFromJson(file, log);
    log.getLogger("gnss_config")->flush();
    out.log_text = text.str();
    spdlog::drop("gnss_config");
    return out;
}

} // namespace

TEST(ArWlScaleConfig, TheDefaultIsOffAndSaysNothing) {
    EXPECT_FALSE(GnssConfig{}.getArWlRoundingReceiverScale());
    EXPECT_FALSE(AmbiguityResolverConfig{}.wl_rounding_receiver_scale);
    for (const char* body : { "", R"(, "wl_admit_rounding_test": true)",
                              R"(, "wl_admit_rounding_test": true, "wl_rounding_receiver_scale": false)" }) {
        const Loaded l = load(body);
        ASSERT_TRUE(l.ok);
        EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_receiver_scale);
        EXPECT_FALSE(contains(l.log_text, "wl_rounding_receiver_scale")) << l.log_text;
    }
}

TEST(ArWlScaleConfig, WithTheRoundingTestItIsOnAndTheLoaderSaysSo) {
    const Loaded l = load(R"(, "wl_admit_rounding_test": true, "wl_rounding_receiver_scale": true)");
    ASSERT_TRUE(l.ok);
    EXPECT_TRUE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_receiver_scale);
    EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_adds);
    EXPECT_TRUE(contains(l.log_text, "post-fit residuals of the last 1200 s")) << l.log_text;
}

TEST(ArWlScaleConfig, WithoutTheRoundingTestItWarnsAndIsInert) {
    const Loaded l = load(R"(, "wl_rounding_receiver_scale": true)");
    ASSERT_TRUE(l.ok);
    EXPECT_FALSE(makeAmbiguityResolverConfig(l.cfg).wl_rounding_receiver_scale);
    EXPECT_TRUE(contains(l.log_text, "wl_rounding_receiver_scale is INERT without")) << l.log_text;
}
