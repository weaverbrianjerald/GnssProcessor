/**
 * @file test_gross_row_test.cpp
 * @brief The consumer's pre-update gross-error test (realtime/GrossRowTest.hpp): the null's
 *        level, one band off on two and three bands, the single-band satellite, the
 *        abstention, the residual's centring across a common receiver code bias, the phase
 *        half and the episode closure.
 *
 * Every epoch is synthetic: a common receiver clock of 100 km on every code row (the
 * single-differenced user carries no clock state, so the prefits keep it), a per-satellite
 * slant ionosphere scaled by (f_1 / f_b)^2, white code noise at the stated sigma and,
 * where named, a receiver code bias per band common to every satellite.
 */

#include <gtest/gtest.h>

#include "realtime/GrossRowTest.hpp"

#include <cmath>
#include <random>
#include <string>
#include <vector>

namespace GnssProcessor {
namespace {

using gross_row::CodeBand;
using gross_row::SatInput;
using gross_row::evaluateGrossRows;

constexpr double kF1 = 1575.42e6;
constexpr double kF2 = 1227.6e6;
constexpr double kF5 = 1176.45e6;
constexpr double kMs = 299792.458;   // one millisecond of range (m)

double mu(double f) { return (kF1 / f) * (kF1 / f); }

/// The epoch builder: n satellites with the given bands, code sigma, clock and ionosphere.
struct Epoch {
    std::vector<SatInput> sats;

    static Epoch make(int n, const std::vector<std::pair<char, double>>& bands, std::mt19937& rng,
                      double code_sd = 0.5, const std::vector<double>& rx_bias = {}) {
        std::normal_distribution<double> noise(0.0, 1.0);
        std::uniform_real_distribution<double> iono(1.0, 15.0);
        Epoch e;
        for (int s = 0; s < n; ++s) {
            SatInput si;
            si.sat = "G" + std::to_string(10 + s);
            si.sys = System::GPS;
            si.elev_deg = 45.0;
            si.geom_var_m2 = 0.0;
            const double I = iono(rng);
            for (std::size_t b = 0; b < bands.size(); ++b) {
                const double bias = b < rx_bias.size() ? rx_bias[b] : 0.0;
                const double u = 1.0e5 + mu(bands[b].second) * I + bias + code_sd * noise(rng);
                si.code.push_back({ bands[b].first, bands[b].second, u, code_sd * code_sd });
            }
            e.sats.push_back(si);
        }
        return e;
    }

    /// Add @p d metres to band @p digit of satellite @p s.
    void bump(int s, char digit, double d) {
        for (auto& b : sats[static_cast<std::size_t>(s)].code)
            if (b.digit == digit) b.u_m += d;
    }
};

const std::vector<std::pair<char, double>> kL1L2{ { '1', kF1 }, { '2', kF2 } };
const std::vector<std::pair<char, double>> kL1L2L5{ { '1', kF1 }, { '2', kF2 }, { '5', kF5 } };

TEST(GrossRowTest, ModeParsesThreeValuesAndReadsAnythingElseAsOff) {
    EXPECT_EQ(parseGrossRowMode("off"), GrossRowMode::Off);
    EXPECT_EQ(parseGrossRowMode("measure"), GrossRowMode::Measure);
    EXPECT_EQ(parseGrossRowMode("act"), GrossRowMode::Act);
    EXPECT_EQ(parseGrossRowMode("observe"), GrossRowMode::Off);
    EXPECT_STREQ(grossRowModeName(GrossRowMode::Measure), "measure");
}

TEST(GrossRowTest, CriticalValuesAtAlphaOneInAMillion) {
    EXPECT_NEAR(gross_row::kNormalCrit * gross_row::kNormalCrit, gross_row::chiSquareCrit(1), 1e-4);
    EXPECT_NEAR(gross_row::chiSquareCrit(1), 23.928127, 1e-4);
    EXPECT_NEAR(gross_row::chiSquareCrit(2), 27.631021, 1e-4);
    EXPECT_NEAR(gross_row::chiSquareCrit(3), 30.664850, 1e-4);
    EXPECT_NEAR(gross_row::chiSquareCrit(4), 33.376842, 1e-4);
}

TEST(GrossRowTest, RangeEstimateCarriesOneBandErrorWithTheIonosphereFreeCoefficients) {
    SatInput two;
    two.code = { { '1', kF1, 0.0, 0.25 }, { '2', kF2, 0.0, 0.25 } };
    double r = 0.0, v = 0.0;
    two.code[0].u_m = 1.0;
    ASSERT_TRUE(gross_row::rangeEstimate(two, r, v));
    EXPECT_NEAR(r, 2.545728, 1e-5);
    two.code[0].u_m = 0.0;
    two.code[1].u_m = 1.0;
    ASSERT_TRUE(gross_row::rangeEstimate(two, r, v));
    EXPECT_NEAR(r, -1.545728, 1e-5);

    SatInput three;
    three.code = { { '1', kF1, 1.0, 0.25 }, { '2', kF2, 0.0, 0.25 }, { '5', kF5, 0.0, 0.25 } };
    ASSERT_TRUE(gross_row::rangeEstimate(three, r, v));
    EXPECT_NEAR(r, 2.326944, 1e-5);
    three.code[0].u_m = 0.0;
    three.code[1].u_m = 1.0;
    ASSERT_TRUE(gross_row::rangeEstimate(three, r, v));
    EXPECT_NEAR(r, -0.359646, 1e-5);
    three.code[1].u_m = 0.0;
    three.code[2].u_m = 1.0;
    ASSERT_TRUE(gross_row::rangeEstimate(three, r, v));
    EXPECT_NEAR(r, -0.967299, 1e-5);

    // The slant ionosphere does not enter.
    three.code = { { '1', kF1, 7.0, 0.25 }, { '2', kF2, 7.0 * mu(kF2), 0.25 }, { '5', kF5, 7.0 * mu(kF5), 0.25 } };
    ASSERT_TRUE(gross_row::rangeEstimate(three, r, v));
    EXPECT_NEAR(r, 0.0, 1e-9);
}

TEST(GrossRowTest, NullLevelOnCleanEpochsDeclaresNothing) {
    // 20,000 epochs of 10 two-band satellites and 20,000 of 10 three-band satellites with a
    // receiver code bias per band: 400,000 satellite-epochs at a nominal 1e-6 per test.
    std::mt19937 rng(20261204);
    long long declared = 0, over = 0, resid_over = 0, resid_tested = 0, n = 0;
    for (int ep = 0; ep < 20000; ++ep) {
        for (int kind = 0; kind < 2; ++kind) {
            Epoch e = kind == 0 ? Epoch::make(10, kL1L2, rng)
                                : Epoch::make(10, kL1L2L5, rng, 0.5, { 0.0, 3.0, -4.0 });
            const auto v = evaluateGrossRows(e.sats);
            for (const auto& s : v.sats) {
                ++n;
                declared += s.declared ? 1 : 0;
                over += s.over ? 1 : 0;
                resid_tested += s.resid_tested ? 1 : 0;
                resid_over += (s.resid_tested && s.resid_chi2 > s.resid_crit) ? 1 : 0;
            }
        }
    }
    EXPECT_EQ(n, 400000);
    EXPECT_EQ(resid_tested, 200000);
    EXPECT_LE(over, 4) << "the null's level";
    EXPECT_LE(resid_over, 4) << "the residual's level with a common receiver code bias per band";
    EXPECT_LE(declared, 4);
}

TEST(GrossRowTest, ResidualIsCentredAcrossACommonReceiverCodeBias) {
    // The reason for the centring: a 3 m / -4 m receiver bias moves every satellite's residual
    // by the same amount, many sigma for a 0.3 m code.  Centred, nothing is declared.
    std::mt19937 rng(7);
    Epoch e = Epoch::make(8, kL1L2L5, rng, 0.3, { 0.0, 3.0, -4.0 });
    const auto v = evaluateGrossRows(e.sats);
    for (const auto& s : v.sats) {
        EXPECT_TRUE(s.resid_tested);
        EXPECT_FALSE(s.declared) << s.sat;
    }
    ASSERT_EQ(v.cons.size(), 1u);
    EXPECT_FALSE(v.cons[0].abstained);
}

TEST(GrossRowTest, OneBandOffOnTwoBandsIsDeclaredAndOnlyIt) {
    std::mt19937 rng(11);
    Epoch e = Epoch::make(8, kL1L2, rng, 0.5);
    e.bump(3, '1', 30.0);
    const auto v = evaluateGrossRows(e.sats);
    for (std::size_t i = 0; i < v.sats.size(); ++i)
        EXPECT_EQ(v.sats[i].declared, i == 3) << v.sats[i].sat << " T " << v.sats[i].T;
    EXPECT_GT(v.sats[3].T, 20.0);
    EXPECT_FALSE(v.sats[3].resid_tested);   // two bands: no residual
}

TEST(GrossRowTest, OneBandOffOnThreeBandsTripsTheResidual) {
    std::mt19937 rng(13);
    Epoch e = Epoch::make(8, kL1L2L5, rng, 0.5, { 0.0, 2.0, -1.0 });
    e.bump(5, '2', 10.0);   // the band with the smallest range coefficient (-0.360)
    const auto v = evaluateGrossRows(e.sats);
    for (std::size_t i = 0; i < v.sats.size(); ++i)
        EXPECT_EQ(v.sats[i].declared, i == 5) << v.sats[i].sat;
    EXPECT_TRUE(v.sats[5].resid_tested);
    EXPECT_GT(v.sats[5].resid_chi2, v.sats[5].resid_crit);
}

TEST(GrossRowTest, AWholeMillisecondOnEveryBandIsDeclared) {
    std::mt19937 rng(17);
    Epoch e = Epoch::make(8, kL1L2, rng, 0.5);
    e.bump(0, '1', -2.0 * kMs);
    e.bump(0, '2', -2.0 * kMs);
    const auto v = evaluateGrossRows(e.sats);
    EXPECT_TRUE(v.sats[0].declared);
    for (std::size_t i = 1; i < v.sats.size(); ++i) EXPECT_FALSE(v.sats[i].declared);
}

TEST(GrossRowTest, SingleBandSatelliteUsesTheIonospherePriorAndIsDeclaredOnlyWhenGross) {
    std::mt19937 rng(19);
    Epoch e = Epoch::make(8, kL1L2, rng, 0.5);
    // Satellite 7 is L1 only at its arc's first epoch: no ionosphere state, a 12 m slant delay.
    auto& s7 = e.sats[7];
    s7.code.resize(1);
    s7.code[0].u_m = 1.0e5 + 12.0;
    s7.has_iono = false;
    s7.iono_prior_var_m2 = 25.0;
    auto v = evaluateGrossRows(e.sats);
    EXPECT_TRUE(v.sats[7].tested);
    EXPECT_EQ(v.sats[7].n_bands, 1);
    EXPECT_FALSE(v.sats[7].declared) << "T " << v.sats[7].T;
    // The field pattern: a whole number of milliseconds short.
    s7.code[0].u_m -= 2.0 * kMs;
    v = evaluateGrossRows(e.sats);
    EXPECT_TRUE(v.sats[7].declared);
    for (std::size_t i = 0; i < 7; ++i) EXPECT_FALSE(v.sats[i].declared);
}

TEST(GrossRowTest, ConstellationAbstainsAboveAQuarter) {
    std::mt19937 rng(23);
    Epoch e = Epoch::make(8, kL1L2, rng, 0.5);
    e.bump(1, '1', 100.0);
    e.bump(4, '1', 100.0);
    auto v = evaluateGrossRows(e.sats);   // 2 of 8: not above a quarter
    EXPECT_FALSE(v.cons[0].abstained);
    EXPECT_TRUE(v.sats[1].declared);
    EXPECT_TRUE(v.sats[4].declared);
    e.bump(6, '1', 100.0);                 // 3 of 8: above a quarter
    v = evaluateGrossRows(e.sats);
    EXPECT_TRUE(v.cons[0].abstained);
    EXPECT_EQ(v.cons[0].n_over, 3u);
    for (const auto& s : v.sats) EXPECT_FALSE(s.declared);
}

TEST(GrossRowTest, FewerThanFourSatellitesAreNotTested) {
    std::mt19937 rng(29);
    Epoch e = Epoch::make(3, kL1L2, rng, 0.5);
    e.bump(0, '1', 1000.0);
    const auto v = evaluateGrossRows(e.sats);
    EXPECT_FALSE(v.cons[0].tested);
    for (const auto& s : v.sats) { EXPECT_FALSE(s.tested); EXPECT_FALSE(s.declared); }
}

TEST(GrossRowTest, ConstellationsAreTestedApart) {
    std::mt19937 rng(31);
    Epoch g = Epoch::make(6, kL1L2, rng, 0.5);
    Epoch e = Epoch::make(6, { { '1', kF1 }, { '5', kF5 } }, rng, 0.5);
    for (auto& s : e.sats) {
        s.sys = System::Galileo;
        s.sat[0] = 'E';
        for (auto& b : s.code) b.u_m += 50.0;   // a different clock offset: Galileo's own centre
    }
    std::vector<SatInput> all = g.sats;
    all.insert(all.end(), e.sats.begin(), e.sats.end());
    const auto v = evaluateGrossRows(all);
    EXPECT_EQ(v.cons.size(), 2u);
    for (const auto& s : v.sats) EXPECT_FALSE(s.declared) << s.sat;
}

TEST(GrossRowTest, PhaseHalfMeasuresAWholeMillisecondPhase) {
    std::mt19937 rng(37);
    std::normal_distribution<double> noise(0.0, 0.01);
    Epoch e = Epoch::make(8, kL1L2, rng, 0.5);
    for (auto& s : e.sats) {
        s.phase_testable = true;
        s.phase_u_m = 3.21 + noise(rng);   // common receiver term
        s.phase_var_m2 = 0.02 * 0.02;
    }
    e.sats[2].phase_u_m -= 2.0 * kMs;
    const auto v = evaluateGrossRows(e.sats);
    EXPECT_TRUE(v.sats[2].phase_tested);
    EXPECT_TRUE(v.sats[2].phase_over);
    EXPECT_FALSE(v.sats[2].declared) << "the phase half never declares";
    for (std::size_t i = 0; i < v.sats.size(); ++i)
        if (i != 2) EXPECT_FALSE(v.sats[i].phase_over);
}

TEST(GrossRowTest, EpisodesCloseByReturnOrLossAndTheIdentityHolds) {
    gross_row::GrossRowEpisodes ep;
    gross_row::GrossRowCounters c;
    using Kind = gross_row::GrossRowEpisodes::Event::Kind;
    // Epoch 1: G01 and G02 declared.
    auto ev = ep.step({ "G01", "G02", "G03" }, { "G01", "G02" }, {}, c);
    ASSERT_EQ(ev.size(), 2u);
    EXPECT_EQ(ev[0].kind, Kind::Open);
    EXPECT_EQ(c.opened, 2);
    // Epoch 2: G01 still declared (no new edge), G02 below the bar.
    ev = ep.step({ "G01", "G02", "G03" }, { "G01" }, {}, c);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, Kind::Return);
    EXPECT_EQ(ev[0].sat, "G02");
    EXPECT_FALSE(ev[0].by_abstention);
    // Epoch 3: G01 leaves the set while out; G03 declared.
    ev = ep.step({ "G02", "G03" }, { "G03" }, {}, c);
    EXPECT_EQ(c.lost, 1);
    EXPECT_EQ(c.opened, 3);
    EXPECT_TRUE(ep.closureHolds(c));
    // Epoch 4: the constellation abstains: G03 returns by abstention.
    ev = ep.step({ "G02", "G03" }, {}, { "G02", "G03" }, c);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_TRUE(ev[0].by_abstention);
    EXPECT_EQ(c.returned, 2);
    EXPECT_EQ(c.returned_by_abstention, 1);
    // Epoch 5: G01 back and declared again: a new episode.
    ev = ep.step({ "G01" }, { "G01" }, {}, c);
    EXPECT_EQ(c.opened, 4);
    EXPECT_EQ(ep.open(), 1u);
    EXPECT_TRUE(ep.closureHolds(c));
    EXPECT_EQ(c.opened, c.returned + c.lost + static_cast<long long>(ep.open()));
}

}  // namespace
}  // namespace GnssProcessor
