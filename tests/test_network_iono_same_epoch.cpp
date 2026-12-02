/**
 * @file test_network_iono_same_epoch.cpp
 * @brief Unit tests of the same-epoch sigma of the user's file ionosphere (realtime/NetworkIonoSameEpoch.hpp, card IOS
 *        section 6.9) and of its use by the event owner (realtime/NetworkIonoConstraint.hpp).
 *
 * The cases:
 *   - the elevation bands (the cut, then 20, 35 and 50 degrees above it) and the hull test;
 *   - plane: the engine equals the offline reader of card IOS on a fixed epoch (six receivers, two of them one site;
 *     prediction, user's leverage, scale, sigma, sites and nu; the expected values come from
 *     gates/iono_sigma/unit_case.py, which runs the reader's own formulas);
 *   - plane scope: a user outside the hull of the sites, a satellite with three sites and one whose sites suffice
 *     only without the reference are named, carry no correction and are counted at run end by cause;
 *   - pair: no correction until the pool holds 20 values; then the sigma is the pool's MAD in t units; a satellite the
 *     two receivers disagree on is named; epochs older than 300 s leave the pool;
 *   - the user test in the same-epoch form: bound = t(nu; 1 - alpha / 2) sqrt(scale^2 + P + V_m);
 *   - the table form is unchanged through the owner's corrections().
 *
 * Suite name @c NetworkIonoSameEpoch is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "math/StudentT.hpp"
#include "realtime/NetworkIonoConstraint.hpp"
#include "realtime/NetworkIonoSameEpoch.hpp"

#include <array>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

const IonoFileCorrection& corrOf(const std::vector<IonoFileCorrection>& c, const std::string& sat) {
    for (const auto& x : c)
        if (x.sat == sat) return x;
    throw std::runtime_error("no correction for " + sat);
}

NetworkIonoLink link(double iono, double elevation = 45.0, bool integer = true) {
    NetworkIonoLink l;
    l.iono_m = iono;
    l.elevation_deg = elevation;
    l.integer = integer;
    return l;
}

/// The fixed epoch of gates/iono_sigma/unit_case.py.
struct UnitCase {
    std::vector<std::string> rx = { "R1", "R1b", "R2", "R3", "R4", "R5" };
    IonoFileOffsets off = { { "R1", { 150.0, 40.0 } },  { "R1b", { 150.3, 40.2 } }, { "R2", { -120.0, 160.0 } },
                            { "R3", { -60.0, -200.0 } }, { "R4", { 220.0, -150.0 } }, { "R5", { 10.0, 260.0 } } };
    std::vector<IonoFileUserSat> sats = { { "G01", 70.0 }, { "G02", 55.0 }, { "G03", 45.0 }, { "G04", 38.0 },
                                          { "G05", 33.0 } };
    NetworkIonoEpoch epoch;

    UnitCase() {
        const std::map<std::string, std::array<double, 4>> field = {
            { "G01", { 3.0, 0.004, -0.002, 0.5 } },  { "G02", { 2.2, -0.003, 0.001, -1.0 } },
            { "G03", { 4.1, 0.001, 0.003, 2.0 } },   { "G04", { 5.0, 0.006, -0.004, -0.7 } },
            { "G05", { 6.3, -0.002, -0.005, 1.3 } } };
        const std::map<std::string, double> term = { { "R1", 0.31 }, { "R1b", -0.42 }, { "R2", 1.05 },
                                                     { "R3", -0.77 }, { "R4", 0.12 },  { "R5", 0.66 } };
        for (std::size_t k = 0; k < rx.size(); ++k) {
            const double e = off.at(rx[k])[0], n = off.at(rx[k])[1];
            for (const auto& [sat, f] : field) {
                const double noise = 0.004 * std::sin(1.7 * static_cast<double>(k) + 0.3 * 3.0 + sat[2]);
                epoch[rx[k]][sat] = link(term.at(rx[k]) + f[0] + f[1] * e + f[2] * n + f[3] * e * n * 1e-7 + noise);
            }
        }
    }

    IonoFileSettings settings() const {
        IonoFileSettings s;
        s.combine = IonoFileCombine::Plane;
        s.sigma_form = IonoFileSigmaForm::Epoch;
        s.stations = rx;
        s.min_elev_deg = 30.0;
        return s;
    }
};

}  // namespace

TEST(NetworkIonoSameEpoch, BandsAndHull) {
    EXPECT_EQ(ionoSameEpochBand(30.0, 30.0), 0);
    EXPECT_EQ(ionoSameEpochBand(34.9, 30.0), 0);
    EXPECT_EQ(ionoSameEpochBand(35.0, 30.0), 1);
    EXPECT_EQ(ionoSameEpochBand(50.0, 30.0), 2);
    EXPECT_EQ(ionoSameEpochBand(15.0, 15.0), 0);
    EXPECT_EQ(ionoSameEpochBand(20.0, 15.0), 1);
    EXPECT_EQ(ionoSameEpochBand(49.0, 15.0), 2);
    EXPECT_EQ(ionoSameEpochBand(80.0, 15.0), 3);
    const std::vector<std::array<double, 2>> square = { { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
    EXPECT_TRUE(ionoInsideHull({ 0, 0 }, square));
    EXPECT_FALSE(ionoInsideHull({ 3, 0 }, square));
    EXPECT_FALSE(ionoInsideHull({ 0, 0 }, { { 1, 1 }, { -1, 1 } }));
}

TEST(NetworkIonoSameEpoch, PlaneEqualsOfflineReader) {
    const UnitCase uc;
    NetworkIonoConstraint owner;
    owner.setSettings(uc.settings());
    const auto c = owner.corrections(&uc.epoch, uc.sats, uc.off, 0.0);
    // Expected: gates/iono_sigma/unit_case.py (the offline reader's formulas). R1 and R1b are one site.
    struct Expect { const char* sat; double value, leverage, scale, sigma; int sites; };
    const Expect ex[] = {
        { "G02", -0.799532580595633, 2.311461711327303e-01, 3.931079145007276e-03, 6.808828807727024e-03, 5 },
        { "G03", 1.099565158541075, 2.311461711327303e-01, 3.931079145007276e-03, 6.808828807727024e-03, 5 },
        { "G04", 2.001246887824390, 2.311461711327303e-01, 3.931079145007276e-03, 6.808828807727024e-03, 5 },
        { "G05", 3.300361852449312, 2.311461711327303e-01, 3.931079145007276e-03, 6.808828807727024e-03, 5 } };
    for (const auto& e : ex) {
        const IonoFileCorrection& k = corrOf(c, e.sat);
        ASSERT_TRUE(k.valid) << e.sat << " " << ionoFileCauseName(k.cause);
        EXPECT_NEAR(k.value_m, e.value, 1e-9) << e.sat;
        EXPECT_NEAR(k.leverage_u, e.leverage, 1e-9) << e.sat;
        EXPECT_NEAR(k.scale_m, e.scale, 1e-9) << e.sat;
        EXPECT_NEAR(k.sigma_m, e.sigma, 1e-9) << e.sat;
        EXPECT_EQ(k.n_sites, e.sites) << e.sat;
        EXPECT_DOUBLE_EQ(k.nu, 3.0);   // 20 pooled values, fewer than 100
        EXPECT_NEAR(k.mad_m, 0.002709925074112, 1e-12);
        EXPECT_NEAR(k.t_crit, 12.923978636685206, 1e-6);
        EXPECT_TRUE(k.inside);
        EXPECT_EQ(k.reference, "G01");
    }
    const IonoFileCorrection& r = corrOf(c, "G01");   // the plane reference: zero, with zero sigma
    EXPECT_TRUE(r.valid);
    EXPECT_DOUBLE_EQ(r.value_m, 0.0);
    EXPECT_DOUBLE_EQ(r.sigma_m, 0.0);
    EXPECT_EQ(owner.counters().at('G').corrections, 5);
}

TEST(NetworkIonoSameEpoch, PlaneScopeIsNamedAndCounted) {
    // Fewer than four sites: G04 loses its links at R2 and R3 (sites R1, R4, R5 remain); the others stay valid.
    UnitCase few;
    few.epoch["R2"].erase("G04");
    few.epoch["R3"].erase("G04");
    NetworkIonoConstraint owner;
    owner.setSettings(few.settings());
    const auto c = owner.corrections(&few.epoch, few.sats, few.off, 0.0);
    EXPECT_EQ(corrOf(c, "G04").cause, IonoFileCause::FewSites);
    EXPECT_FALSE(corrOf(c, "G04").valid);
    EXPECT_TRUE(corrOf(c, "G05").valid);
    // The reference's integers: G01 (the reference, five receivers) is not integer at R3; G05 is held at R2 to R5
    // only, four sites of its own but three shared with G01.
    UnitCase ref;
    ref.sats = { { "G01", 70.0 }, { "G03", 45.0 }, { "G05", 33.0 } };
    ref.epoch["R3"]["G01"].integer = false;
    ref.epoch["R3"]["G03"].integer = false;
    ref.epoch["R1"]["G05"].integer = false;
    ref.epoch["R1b"]["G05"].integer = false;
    NetworkIonoConstraint owner_r;
    owner_r.setSettings(ref.settings());
    const auto cr = owner_r.corrections(&ref.epoch, ref.sats, ref.off, 0.0);
    EXPECT_EQ(corrOf(cr, "G05").reference, "G01");
    EXPECT_EQ(corrOf(cr, "G05").cause, IonoFileCause::ReferenceNotInteger);
    // A user outside the hull: move every receiver east of the user.
    UnitCase far;
    for (auto& [name, en] : far.off) en[0] += 400.0;
    NetworkIonoConstraint owner2;
    owner2.setSettings(far.settings());
    const auto c2 = owner2.corrections(&far.epoch, far.sats, far.off, 0.0);
    for (const char* sat : { "G02", "G03", "G04", "G05" }) {
        EXPECT_EQ(corrOf(c2, sat).cause, IonoFileCause::OutsideHull) << sat;
        EXPECT_FALSE(corrOf(c2, sat).valid) << sat;
        EXPECT_GT(corrOf(c2, sat).sigma_m, 0.0) << sat;   // the numbers stay in the trace
    }
    EXPECT_EQ(owner2.counters().at('G').withheld[static_cast<std::size_t>(IonoFileCause::OutsideHull)], 4);
    EXPECT_NE(owner2.runEndLine().find("outside hull 4"), std::string::npos);
    EXPECT_NE(owner2.runEndLine().find("same-epoch sigma"), std::string::npos);
}

TEST(NetworkIonoSameEpoch, PairPoolsFiveMinutes) {
    IonoFileSettings s;
    s.combine = IonoFileCombine::Pair;
    s.sigma_form = IonoFileSigmaForm::Epoch;
    s.stations = { "A", "B" };
    NetworkIonoConstraint owner;
    owner.setSettings(s);
    std::vector<IonoFileUserSat> sats;
    for (int k = 1; k <= 7; ++k) sats.push_back({ "G0" + std::to_string(k), 50.0 });
    const auto epochAt = [](int t, double outlier) {
        NetworkIonoEpoch e;
        for (int k = 1; k <= 7; ++k) {
            const std::string sat = "G0" + std::to_string(k);
            const double d = 0.002 * std::sin(1.3 * k + 0.7 * t) + (k == 7 ? outlier : 0.0);
            e["A"][sat] = link(5.0 + 0.1 * k + 0.6 + d);   // receiver term 0.6 between A and B
            e["B"][sat] = link(5.0 + 0.1 * k);
        }
        return e;
    };
    // Epoch 0: six others, fewer than 20 values: no correction yet. Epochs 1 and 2: 13 and 20 values.
    auto e0 = epochAt(0, 0.0);
    auto c = owner.corrections(&e0, sats, {}, 0.0);
    EXPECT_EQ(corrOf(c, "G01").cause, IonoFileCause::TooFew);
    auto e1 = epochAt(1, 0.0);
    c = owner.corrections(&e1, sats, {}, 30.0);
    EXPECT_EQ(corrOf(c, "G01").cause, IonoFileCause::TooFew);
    auto e2 = epochAt(2, 0.0);
    c = owner.corrections(&e2, sats, {}, 60.0);
    ASSERT_TRUE(corrOf(c, "G01").valid);
    const IonoFileCorrection& k = corrOf(c, "G01");
    EXPECT_EQ(k.n_sites, 20);   // 2 previous epochs of 7 and this epoch's 6 others
    EXPECT_DOUBLE_EQ(k.nu, 3.0);
    EXPECT_NEAR(k.sigma_m, k.mad_m / StudentT::twoSidedQuantile(0.5, 3.0) * std::sqrt(3.0), 1e-15);
    EXPECT_NEAR(k.value_m, e2["A"]["G01"].iono_m, 0.003);   // the mean of the two, at A's level (median aligned)
    // A satellite the receivers disagree on (5 cm against a 2 mm pool) is named.
    auto e3 = epochAt(3, 0.05);
    c = owner.corrections(&e3, sats, {}, 90.0);
    EXPECT_EQ(corrOf(c, "G07").cause, IonoFileCause::Disagree);
    EXPECT_TRUE(corrOf(c, "G01").valid);
    // After a gap longer than 300 s the pool restarts from this epoch alone: too few again.
    auto e4 = epochAt(4, 0.0);
    c = owner.corrections(&e4, sats, {}, 500.0);
    EXPECT_EQ(corrOf(c, "G01").cause, IonoFileCause::TooFew);
    EXPECT_GE(owner.counters().at('G').withheld[static_cast<std::size_t>(IonoFileCause::Disagree)], 1);
}

TEST(NetworkIonoSameEpoch, UserTestUsesTheTScale) {
    IonoFileSettings s;
    s.combine = IonoFileCombine::Plane;
    s.sigma_form = IonoFileSigmaForm::Epoch;
    s.stations = { "R1", "R2", "R3", "R4" };
    NetworkIonoConstraint owner;
    owner.setSettings(s);
    // Three non-pivot satellites, u = c - x of 0, 0 and 0.10 m; scale 2 cm, t_crit 12.92, P 1e-4 m^2.
    std::vector<IonoFileCorrection> corr;
    std::map<std::string, IonoFileUserState> state;
    std::map<std::string, double> elev;
    const std::map<std::string, double> u = { { "G02", 0.0 }, { "G03", 0.0 }, { "G04", 0.10 } };
    for (const auto& [sat, uu] : u) {
        IonoFileCorrection c;
        c.sat = sat;
        c.valid = true;
        c.value_m = uu;
        c.scale_m = 0.02;
        c.sigma_m = 0.02 * std::sqrt(3.0);
        c.t_crit = 12.923978636685206;
        c.nu = 3.0;
        corr.push_back(c);
        IonoFileUserState st;
        st.var_m2 = 1e-4;
        state[sat] = st;
        elev[sat] = 45.0;
    }
    const IonoFileDecision d = owner.decide(corr, state, elev);
    const double var = 0.02 * 0.02 + 1e-4;
    const double v_m = 1.5707963267948966 / 3.0 * var;
    for (const auto& r : d.sats) EXPECT_NEAR(r.bound_m, 12.923978636685206 * std::sqrt(var + v_m), 1e-12) << r.sat;
    EXPECT_TRUE(d.refloat.empty());   // 0.10 m is inside 12.9 x 0.027 m
}

TEST(NetworkIonoSameEpoch, TableFormUnchangedThroughOwner) {
    UnitCase uc;
    IonoFileSettings s = uc.settings();
    s.sigma_form = IonoFileSigmaForm::Table;
    s.sigma_elev_deg = { 15.0, 30.0 };
    s.sigma_m = { 0.01, 0.005 };
    NetworkIonoConstraint owner;
    owner.setSettings(s);
    const auto a = owner.corrections(&uc.epoch, uc.sats, uc.off, 0.0);
    const auto b = ionoFileCorrections(s, &uc.epoch, uc.sats, uc.off);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].valid, b[i].valid);
        EXPECT_EQ(a[i].value_m, b[i].value_m);
        EXPECT_EQ(a[i].sigma_m, b[i].sigma_m);
        EXPECT_EQ(a[i].scale_m, 0.0);
    }
    EXPECT_EQ(owner.runEndLine().find("outside hull"), std::string::npos);
    EXPECT_EQ(owner.runEndLine().find("same-epoch"), std::string::npos);
}
