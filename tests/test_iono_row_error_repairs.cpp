/**
 * @file test_iono_row_error_repairs.cpp
 * @brief Unit tests of the two repairs of the plane rows' error state (card IOG section 6): the correlation time primed
 *        from the network file's preceding hour, and the frame kept across a change of the plane reference.
 *
 * The cases:
 *   - priming equals the offline reader: a synthetic hour of network epochs before the start gives, at the user's first
 *     epoch, the correlation time of gates/iono_sigma/unit_case_prime.py; a file holding ten epochs gives none (the
 *     rule of today), and the epochs are counted;
 *   - the held plane reference stays while it is usable at six sites or more, and is chosen anew below; without the
 *     error state nothing is held;
 *   - a held reference left with sites on one side of the user is chosen anew, and the other satellites keep their rows;
 *   - across a change of the plane reference with equal site sets, a filter on the rows equals, in estimate and stated
 *     covariance, a filter that never changed reference;
 *   - a satellite whose site set differs restarts, counted; a new reference without an error state restarts every pass
 *     with it as the frame, counted.
 *
 * Suite @c IonoRowErrorRepairs is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "realtime/NetworkIonoConstraint.hpp"
#include "realtime/NetworkIonoFile.hpp"
#include "realtime/NetworkIonoRowError.hpp"
#include "realtime/NetworkIonoSameEpoch.hpp"

#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

const std::vector<std::string> kRx = { "R1", "R1b", "R2", "R3", "R4", "R5", "R6", "R7" };
const IonoFileOffsets kOff = { { "R1", { 150.0, 40.0 } },  { "R1b", { 150.3, 40.2 } }, { "R2", { -120.0, 160.0 } },
                               { "R3", { -60.0, -200.0 } }, { "R4", { 220.0, -150.0 } }, { "R5", { 10.0, 260.0 } },
                               { "R6", { -250.0, -40.0 } }, { "R7", { 80.0, -290.0 } } };
const std::map<std::string, double> kTerm = { { "R1", 0.31 }, { "R1b", -0.42 }, { "R2", 1.05 }, { "R3", -0.77 },
                                              { "R4", 0.12 },  { "R5", 0.66 },  { "R6", -0.25 }, { "R7", 0.48 } };
const std::map<std::string, std::array<double, 3>> kField = { { "G01", { 3.0, 0.004, -0.002 } },
                                                              { "G02", { 2.2, -0.003, 0.001 } },
                                                              { "G03", { 4.1, 0.001, 0.003 } },
                                                              { "G04", { 5.0, 0.006, -0.004 } },
                                                              { "G05", { 6.3, -0.002, -0.005 } } };

/// unit_case_prime.py's value at receiver j, satellite s, epoch k.
double value(std::size_t j, const std::string& s, int k) {
    const auto& f = kField.at(s);
    const auto& en = kOff.at(kRx[j]);
    const double sn = std::stod(s.substr(1));
    return kTerm.at(kRx[j]) + f[0] + f[1] * en[0] + f[2] * en[1] +
           0.004 * std::sin(0.05 * k + 1.7 * static_cast<double>(j) + sn) +
           0.002 * std::cos(0.31 * k + 0.9 * static_cast<double>(j) * sn);
}

NetworkIonoLink link(double iono) {
    NetworkIonoLink l;
    l.iono_m = iono;
    l.elevation_deg = 45.0;
    l.integer = true;
    return l;
}

IonoFileSettings planeSettings(bool error_state) {
    IonoFileSettings s;
    s.combine = IonoFileCombine::Plane;
    s.sigma_form = IonoFileSigmaForm::Epoch;
    s.stations = kRx;
    s.min_elev_deg = 30.0;
    s.error_state = error_state;
    return s;
}

/// The engine's handling of the error states and the rows, on a small state of its own (user slant states, then error
/// states): prune, birth, propagate, then the rows of ionoFileRowSystem with error columns as one Kalman update.
struct MiniFilter {
    Eigen::VectorXd x;
    Eigen::MatrixXd P;
    std::map<std::string, Eigen::Index> col;   // user slant states
    std::map<std::string, Eigen::Index> err;   // error states

    explicit MiniFilter(const std::vector<std::string>& sats) {
        x = Eigen::VectorXd::Zero(static_cast<Eigen::Index>(sats.size()));
        P = Eigen::MatrixXd::Identity(x.size(), x.size());
        for (std::size_t i = 0; i < sats.size(); ++i) col[sats[i]] = static_cast<Eigen::Index>(i);
    }
    void remove(Eigen::Index i) {
        const Eigen::Index n = x.size();
        Eigen::VectorXd x2(n - 1);
        Eigen::MatrixXd P2(n - 1, n - 1);
        for (Eigen::Index a = 0, ra = 0; a < n; ++a) {
            if (a == i) continue;
            x2(ra) = x(a);
            for (Eigen::Index b = 0, rb = 0; b < n; ++b) {
                if (b == i) continue;
                P2(ra, rb++) = P(a, b);
            }
            ++ra;
        }
        x = x2;
        P = P2;
        for (auto& [s, c] : err)
            if (c > i) --c;
    }
    void birth(const std::string& sat, double var) {
        if (err.count(sat)) {
            remove(err.at(sat));
            err.erase(sat);
        }
        const Eigen::Index n = x.size();
        x.conservativeResize(n + 1);
        x(n) = 0.0;
        Eigen::MatrixXd P2 = Eigen::MatrixXd::Zero(n + 1, n + 1);
        P2.topLeftCorner(n, n) = P;
        P2(n, n) = var;
        P = P2;
        err[sat] = n;
    }
    void steps(const std::vector<IonoRowErrorStep>& st) {
        std::set<std::string> keep;
        for (const auto& s : st) keep.insert(s.sat);
        std::vector<std::string> drop;
        for (const auto& [s, c] : err)
            if (!keep.count(s)) drop.push_back(s);
        for (const auto& s : drop) {
            remove(err.at(s));
            err.erase(s);
        }
        for (const auto& s : st) {
            if (s.start != IonoPassStart::None || !err.count(s.sat)) birth(s.sat, s.birth_var_m2);
            else if (s.propagate) {
                const Eigen::Index i = err.at(s.sat);
                x(i) *= s.phi;
                P.row(i) *= s.phi;
                P.col(i) *= s.phi;
                P(i, i) += s.q_m2;
            }
        }
    }
    void update(const IonoFileRows& rows, const std::map<std::string, double>& value,
                const std::map<std::string, double>& sigma, const std::set<std::string>& withheld) {
        IonoFileRows r = rows;
        r.sats.erase(std::remove_if(r.sats.begin(), r.sats.end(), [&](const std::string& s) { return withheld.count(s) > 0; }),
                     r.sats.end());
        if (r.sats.empty()) return;
        const IonoFileRowSystem sys = ionoFileRowSystem({ r }, value, sigma, col, x, &err);
        const Eigen::MatrixXd S = sys.H * P * sys.H.transpose() + sys.R;
        const Eigen::MatrixXd K = P * sys.H.transpose() * S.inverse();
        x += K * sys.z;
        P = (Eigen::MatrixXd::Identity(x.size(), x.size()) - K * sys.H) * P;
        P = (0.5 * (P + P.transpose())).eval();
    }
};

/// A satellite's correction at epoch k in the frame of G01 (G01 zero).
double corr(const std::string& s, int k) {
    if (s == "G01") return 0.0;
    const double sn = std::stod(s.substr(1));
    return 0.3 * sn + 0.01 * std::sin(0.2 * k + sn) + 0.004 * k;
}

/// One epoch of the change scenario through the passes and the filter: frame G01; from epoch @p k_change on, the plane
/// reference is @p new_ref (corrections re-expressed in its frame) when @p change is set.
void runEpoch(IonoRowPasses& passes, MiniFilter& f, int k, bool change, int k_change, const std::string& new_ref,
              const std::map<std::string, std::string>& sites_after) {
    const std::vector<std::string> sats = { "G01", "G02", "G03", "G04" };
    const std::map<std::string, double> sig = { { "G01", 0.025 }, { "G02", 0.030 }, { "G03", 0.040 }, { "G04", 0.035 } };
    const bool after = change && k >= k_change;
    const std::string plane_ref = after ? new_ref : "G01";
    std::map<std::string, double> value, sigma;
    std::vector<IonoRowSigma> rows_sigma;
    for (const auto& s : sats) {
        value[s] = corr(s, k) - (after ? corr(new_ref, k) : 0.0);
        sigma[s] = s == plane_ref ? 0.0 : sig.at(s);
        const std::string sites = after && sites_after.count(s) ? sites_after.at(s) : "S";
        rows_sigma.push_back({ s, sigma[s], s == plane_ref ? std::string() : sites });
    }
    const auto st = passes.step(1000.0 + 30.0 * k, plane_ref, rows_sigma, 1200.0);
    f.steps(st);
    std::set<std::string> withheld;
    for (const auto& s : st)
        if (!s.apply) withheld.insert(s.sat);
    IonoFileRows rows;
    rows.reference = "G04";   // the highest active satellite throughout
    rows.sats = { "G01", "G02", "G03" };
    f.update(rows, value, sigma, withheld);
}

}  // namespace

TEST(IonoRowErrorRepairs, PrimeEqualsOffline) {
    const double start = 100000.0;
    NetworkIonoFile file;
    for (int k = 0; k < 120; ++k)
        for (std::size_t j = 0; j < kRx.size(); ++j)
            for (const auto& [s, f] : kField) file.addLink(start - 3600.0 + 30.0 * k, kRx[j], s, link(value(j, s, k)));
    NetworkIonoConstraint owner;
    owner.setSettings(planeSettings(true));
    owner.primeRowError(file, start, kOff);
    ASSERT_TRUE(owner.rowError().tau('G').has_value());
    EXPECT_NEAR(*owner.rowError().tau('G'), 4143.526010595736, 1e-9 * 4143.5);
    EXPECT_EQ(owner.rowError().counters().at('G').primed_epochs, 120);
    owner.primeRowError(file, start, kOff);   // once only
    EXPECT_EQ(owner.rowError().counters().at('G').primed_epochs, 120);

    // A file holding ten epochs before the start: no correlation time (fewer than 200 pairs), the rule of today.
    NetworkIonoFile short_file;
    for (int k = 110; k < 120; ++k)
        for (std::size_t j = 0; j < kRx.size(); ++j)
            for (const auto& [s, f] : kField) short_file.addLink(start - 3600.0 + 30.0 * k, kRx[j], s, link(value(j, s, k)));
    NetworkIonoConstraint owner2;
    owner2.setSettings(planeSettings(true));
    owner2.primeRowError(short_file, start, kOff);
    EXPECT_FALSE(owner2.rowError().tau('G').has_value());
    EXPECT_EQ(owner2.rowError().counters().at('G').primed_epochs, 10);

    // Off: nothing primed.
    NetworkIonoConstraint off;
    off.setSettings(planeSettings(false));
    off.primeRowError(file, start, kOff);
    EXPECT_TRUE(off.rowError().counters().empty());
}

TEST(IonoRowErrorRepairs, HeldReferenceWhileItQualifies) {
    NetworkIonoEpoch epoch;
    for (std::size_t j = 0; j < kRx.size(); ++j)
        for (const auto& [s, f] : kField) epoch[kRx[j]][s] = link(value(j, s, 0));
    const std::vector<IonoFileUserSat> sats = { { "G01", 70.0 }, { "G02", 55.0 }, { "G03", 45.0 }, { "G04", 38.0 },
                                                { "G05", 33.0 } };
    const std::vector<std::size_t> idx = { 0, 1, 2, 3, 4 };
    const auto run = [&](const NetworkIonoEpoch& ep, bool error_state, IonoSameEpochPools& pools) {
        std::vector<IonoFileCorrection> out(5);
        for (std::size_t i = 0; i < 5; ++i) out[i].sat = sats[i].sat;
        ionoSameEpochCorrections(planeSettings(error_state), ep, idx, sats, kOff, 0.0, pools, out);
        return out[0].reference;
    };
    IonoSameEpochPools pools;
    pools.plane_ref['G'] = "G03";
    EXPECT_EQ(run(epoch, true, pools), "G03");      // held: usable at seven sites
    EXPECT_EQ(pools.plane_ref['G'], "G03");
    NetworkIonoEpoch fewer = epoch;                 // G03 at five sites: no longer qualifies
    fewer["R2"].erase("G03");
    fewer["R3"].erase("G03");
    EXPECT_EQ(run(fewer, true, pools), "G01");
    EXPECT_EQ(pools.plane_ref['G'], "G01");
    IonoSameEpochPools off;
    off.plane_ref['G'] = "G03";
    EXPECT_EQ(run(epoch, false, off), "G01");       // without the error state nothing is held
    EXPECT_EQ(off.plane_ref['G'], "G03");
}

TEST(IonoRowErrorRepairs, HeldReferenceLeavesWithTheHullOfItsSites) {
    // Six sites from north through east to south of the user, and R6 alone in the west.
    IonoFileOffsets off = kOff;
    off["R2"] = { 120.0, 160.0 };
    off["R3"] = { 60.0, -200.0 };
    NetworkIonoEpoch epoch;
    for (std::size_t j = 0; j < kRx.size(); ++j)
        for (const auto& [s, f] : kField) epoch[kRx[j]][s] = link(value(j, s, 0));
    const std::vector<IonoFileUserSat> sats = { { "G01", 70.0 }, { "G02", 55.0 }, { "G03", 45.0 }, { "G04", 38.0 },
                                                { "G05", 33.0 } };
    const std::vector<std::size_t> idx = { 0, 1, 2, 3, 4 };
    IonoSameEpochPools pools;
    pools.plane_ref['G'] = "G03";
    const auto validRows = [&](const NetworkIonoEpoch& ep) {
        std::vector<IonoFileCorrection> out(5);
        for (std::size_t i = 0; i < 5; ++i) out[i].sat = sats[i].sat;
        ionoSameEpochCorrections(planeSettings(true), ep, idx, sats, off, 0.0, pools, out);
        return std::count_if(out.begin(), out.end(), [](const IonoFileCorrection& c) { return c.valid; });
    };
    EXPECT_EQ(validRows(epoch), 5);
    EXPECT_EQ(pools.plane_ref['G'], "G03");   // held: its sites surround the user
    NetworkIonoEpoch setting = epoch;         // G03 has set in the west: six sites are left, all on one side
    setting["R6"].erase("G03");
    EXPECT_EQ(validRows(setting), 4);         // every satellite but G03 itself, which has no plane around the user
    EXPECT_EQ(pools.plane_ref['G'], "G01");
    EXPECT_EQ(validRows(epoch), 5);           // the new reference is held when the old one is back
    EXPECT_EQ(pools.plane_ref['G'], "G01");
}

TEST(IonoRowErrorRepairs, ChangeWithEqualSitesEqualsNeverChanged) {
    const std::vector<std::string> sats = { "G01", "G02", "G03", "G04" };
    IonoRowPasses pa, pb;
    MiniFilter fa(sats), fb(sats);
    for (int k = 0; k < 12; ++k) {
        runEpoch(pa, fa, k, true, 5, "G02", {});
        runEpoch(pb, fb, k, false, 5, "G02", {});
    }
    ASSERT_EQ(fa.x.size(), fb.x.size());
    EXPECT_LT((fa.x - fb.x).cwiseAbs().maxCoeff(), 1e-12);
    EXPECT_LT((fa.P - fb.P).cwiseAbs().maxCoeff(), 1e-12);
    EXPECT_EQ(pa.frame(), "G01");
    EXPECT_EQ(pa.counters().reference_changes, 1);
    EXPECT_EQ(pa.counters().carried, 3);   // G02 (the new reference), G03, G04
    EXPECT_EQ(pa.counters().ends_reference, 0);
    EXPECT_EQ(pa.counters().starts_reference, 0);
}

TEST(IonoRowErrorRepairs, DifferentSitesRestartAndNewFrame) {
    const std::vector<std::string> sats = { "G01", "G02", "G03", "G04" };
    IonoRowPasses p;
    MiniFilter f(sats);
    for (int k = 0; k < 6; ++k) runEpoch(p, f, k, true, 5, "G02", { { "G03", "S2" } });
    EXPECT_EQ(p.counters().carried, 2);        // G02 and G04
    EXPECT_EQ(p.counters().ends_sites, 1);     // G03
    EXPECT_EQ(p.counters().starts_reference, 1);
    EXPECT_EQ(p.frame(), "G01");

    // A new reference without an error state: every pass restarts with it as the frame.
    IonoRowPasses q;
    const auto rows = [](const std::string& ref) {
        std::vector<IonoRowSigma> r;
        for (const std::string s : { "G01", "G02", "G03", "G05" })
            r.push_back({ s, s == ref ? 0.0 : 0.03, s == ref ? std::string() : std::string("S") });
        return r;
    };
    auto st = q.step(0.0, "G01", { { "G01", 0.0, "" }, { "G02", 0.03, "S" }, { "G03", 0.03, "S" } }, 1200.0);
    EXPECT_EQ(st.size(), 2u);
    st = q.step(30.0, "G05", rows("G05"), 1200.0);
    EXPECT_EQ(q.frame(), "G05");
    EXPECT_EQ(q.counters().frame_restarts, 1);
    ASSERT_EQ(st.size(), 3u);   // G01, G02, G03 (G05 the frame)
    for (const auto& s : st) EXPECT_NE(s.start, IonoPassStart::None) << s.sat;
    EXPECT_EQ(q.counters().ends_reference, 2);
}
