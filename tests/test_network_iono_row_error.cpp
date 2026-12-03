/**
 * @file test_network_iono_row_error.cpp
 * @brief Unit tests of the time-correlated error model of the user's plane ionosphere rows
 *        (realtime/NetworkIonoRowError.hpp, card IOS section 9, form 4).
 *
 * The cases:
 *   - the Gauss-Markov transition: phi = exp(-dt / tau), q = sbar^2 (1 - phi^2);
 *   - the correlation time equals the offline routine (ios_forms.py causal_tau) on a synthetic residual set: no
 *     estimate below 200 pairs, then the same tau at the epochs checked, across a series' gap and with the window
 *     full;
 *   - the engine equals the offline filter on a mirrored pass (day 145, G15 against G24, 43 epochs of S1 rows with
 *     the offline causal tau): the passes' steps drive a two-state filter (level, error) whose estimate and sd equal
 *     ios_forms.py's gm_filter at every epoch; and with no tau at epochs 1 to 3 (rows withheld, nothing propagated);
 *   - the passes' events at both edges: first rows, a change of the plane reference (every pass ends and restarts),
 *     a satellite leaving and returning; the pass index and its running sigma restart with the pass;
 *   - the model composes the estimate and the passes per constellation, and its run-end line.
 * Expected values: gates/iono_sigma/unit_case_gm.py (unit_case_gm.txt).
 *
 * Suite name @c NetworkIonoRowError is owned solely by this file.
 */

#include <gtest/gtest.h>

#include <Eigen/Dense>

#include "realtime/NetworkIonoRowError.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

double resVal(int i, int j, int k) {
    return 0.01 * std::sin(0.021 * k + 0.7 * i + 1.3 * j) + 0.004 * std::cos(0.29 * k + 0.5 * i * j) +
           0.002 * std::sin(1.7 * k + i - j);
}

/// The synthetic set of unit_case_gm.py part A at epoch k: 3 sites x 2 satellites against G01, (S1, G02) missing at
/// epochs 70 to 74.
std::vector<IonoSiteResidual> synthetic(int k) {
    std::vector<IonoSiteResidual> r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 2; ++j) {
            if (i == 1 && j == 0 && k >= 70 && k <= 74) continue;
            r.push_back({ "S" + std::to_string(i), "G0" + std::to_string(j + 2), "G01", resVal(i, j, k) });
        }
    return r;
}

// unit_case_gm.py part B: the mirrored pass.
const std::vector<double> kE = { -0.028315252138808866, -0.03441637147948867, -0.03962964697848065, -0.04712516536276795, -0.05368557575057653, -0.05698033176591111, -0.06218594271662403, -0.06430694438770901, -0.06883971556672214, -0.06988470521336515, -0.07201810004060916, -0.07417563682259476, -0.07734967336406606, -0.07545239814435806, -0.07670656176636009, -0.07630725134055427, -0.07718079908135789, -0.07443379841215492, -0.07465310523035174, -0.07480853349169214, -0.07463662894474332, -0.0741131678324265, -0.07351980815834092, -0.070038620032293, -0.06845748883823177, -0.0684432890508524, -0.06665666691400574, -0.06445656559655, -0.06353493498752816, -0.06031615479083441, -0.05764626096287229, -0.0554386541996269, -0.05411243535224375, -0.05054104364088574, -0.048485655088853497, -0.048688182907020594, -0.044917266676109624, -0.04298501521804643, -0.039485983561401095, -0.038202416472721046, -0.03499933118173992, -0.03115877177894999, -0.02908209967163311 };
const std::vector<double> kS = { 0.028424894219567596, 0.028216839335869017, 0.02775369829022944, 0.026498681426807492, 0.028410843661565197, 0.02924116677776365, 0.02950983940430259, 0.030492216897738622, 0.03247636153636179, 0.03243778924155915, 0.0332390735848738, 0.03356145502943063, 0.0345055419993501, 0.033929097965166945, 0.03360300415472773, 0.032150248719837515, 0.030188646986484054, 0.030577298441231807, 0.028508039874588477, 0.02729574188463103, 0.025840956737372443, 0.023669329679731628, 0.020695877724631044, 0.01799065397516474, 0.016268186303970485, 0.012561918330487361, 0.010734910392066213, 0.009085988809134029, 0.008878406715139479, 0.01129071298203695, 0.012742587294546172, 0.015461219220678862, 0.016804099929253677, 0.018297348298403536, 0.02143028032358456, 0.024169615665334418, 0.028576235117466157, 0.03081963673635682, 0.034259461220378866, 0.03631418830181812, 0.038084935833753275, 0.040080524894851845, 0.04179741090108824 };
const std::vector<double> kTau = { 1622.0202002454153, 1619.5819648831227, 1619.5555402317336, 1619.6066292551425, 1620.6598025251733, 1622.1386781111264, 1625.7429510646448, 1630.8610712903067, 1644.130070734017, 1652.6758815481983, 1662.354745554034, 1670.8464051367039, 1670.8464051367039, 1670.8464051367039, 1670.8464051367039, 1670.8464051367039, 1670.8464051367039, 1670.8464051367039, 1670.8464051367039, 1670.8464051367039, 1665.014002633746, 1660.567094226933, 1657.5115375615703, 1659.2730052915863, 1667.5953751746126, 1675.7859923901606, 1685.510233976241, 1696.091137463871, 1707.0380291608833, 1717.246133330268, 1729.0398441212112, 1741.4039249698394, 1750.114058251379, 1759.5628858954865, 1768.703886412964, 1779.0958309311432, 1788.7467599296108, 1797.773154441283, 1806.09729892807, 1814.6678062462204, 1822.6375206611197, 1829.248322849035, 1833.52939918725 };
const std::vector<double> kEst = { -0.02831525211593058, -0.03138800024228849, -0.03405232594653831, -0.03796784085405931, -0.04137004397425615, -0.043105394794503184, -0.045733075710759644, -0.046866266037823595, -0.049045416263777994, -0.049655731017977385, -0.050706860535283185, -0.05174442029337834, -0.05316129096341662, -0.052593923283467535, -0.053224090514081626, -0.05323122980706259, -0.053711168924193795, -0.05284533448358432, -0.053069727903382116, -0.05327145888441172, -0.05335158577558261, -0.05329739878717776, -0.05321223859481139, -0.05198169039755734, -0.05147375144083626, -0.051592167800683875, -0.05096170052388966, -0.05012610543859945, -0.049827215165741616, -0.04847560158736877, -0.04733762951741555, -0.046388200862164095, -0.04583470059424288, -0.04420454425759551, -0.04327741335438623, -0.04341401661126848, -0.041696477410342894, -0.04083604240287586, -0.03929247963773086, -0.038738338565927816, -0.037394567157079533, -0.03582820950328474, -0.03499096770314453 };
const std::vector<double> kSd = { 0.028425070196502682, 0.028293309308589185, 0.02816171904443821, 0.0280282137487724, 0.02789794964927944, 0.027771706814828104, 0.02764921994048751, 0.027531066849095395, 0.027418943790564716, 0.027311389966736092, 0.027208295791625602, 0.027109100220997728, 0.0270132798260464, 0.02692005889383791, 0.026828979696145342, 0.02673926862021413, 0.02665018054658383, 0.02656185737282283, 0.026473710293200777, 0.02638548993384538, 0.02629662411965952, 0.02620681059691117, 0.026115661864799387, 0.026023113869444375, 0.02592940947352882, 0.02583420192661281, 0.025737518061652462, 0.025639384114155277, 0.02553992446160929, 0.025439437429838046, 0.025338288412132585, 0.025236966045210776, 0.02513554463543315, 0.025034380062179697, 0.02493405854135294, 0.024835197985458614, 0.02473865696644755, 0.02464478029592647, 0.02455413279773691, 0.024466923933530674, 0.024383203511829713, 0.02430299618118283, 0.024226193198050038 };
const std::vector<double> kEstNoTau = { -0.02831525211593058, -0.02831525211593058, -0.02831525211593058, -0.02831525211593058, -0.04150500126521091, -0.04329090097772255, -0.045989758885407774, -0.04715184299809844, -0.049387997259414944, -0.050012056374622624, -0.05108862518317305, -0.0521509567343213, -0.05360233278012874, -0.05301695624545842, -0.053660615192317254, -0.05366494940994956, -0.05415426716727627, -0.0532633182673198, -0.05349056238435904, -0.05369450368627216, -0.053773718823706414, -0.05371523584303904, -0.053625002450240565, -0.052361335230330805, -0.0518382566276141, -0.05195679288678205, -0.05130844573700597, -0.05045030424366744, -0.050141802358725056, -0.04875607124917158, -0.04758944159060933, -0.046616127236743236, -0.046048135112672625, -0.0443793571163059, -0.043429999685577314, -0.043568407919839805, -0.04181173214199939, -0.040931559138151566, -0.039353725286645304, -0.03878718172015346, -0.03741427209098863, -0.03581443996272699, -0.03495957977572211 };
const std::vector<double> kSdNoTau = { 0.028425070196502682, 0.028425070196502682, 0.028425070196502682, 0.028425070196502682, 0.028289137015688727, 0.028157533965786772, 0.028029894368098114, 0.02790681542483262, 0.027790058177766728, 0.027678095696121886, 0.02757080922769302, 0.027467610778133096, 0.027367952340670333, 0.027271024384068084, 0.02717634885075567, 0.02708312002448678, 0.026990562662957705, 0.026898823541315283, 0.026807290618236418, 0.026715704813100337, 0.026623472319479913, 0.02653027997425441, 0.026435726516818168, 0.02633974650575977, 0.02624259274963232, 0.026143906722685947, 0.026043717367119648, 0.02594205298523959, 0.025839043488583246, 0.025734998734772214, 0.02563029765435271, 0.025525446274928233, 0.025420521478282075, 0.025315891239470763, 0.02521216126057316, 0.02510996935537602, 0.025010201352142093, 0.024913211478532545, 0.02481958090133262, 0.024729523392913573, 0.024643087826269977, 0.024560297179038442, 0.024481036879076497 };

/// The two-state filter of ios_forms.py (gm_filter) driven by the passes' steps.
struct TwoState {
    Eigen::Vector2d x = Eigen::Vector2d::Zero();
    Eigen::Matrix2d P = Eigen::Matrix2d::Zero();
    void run(const IonoRowErrorStep& st, double e) {
        const Eigen::RowVector2d H(1.0, 1.0);
        if (st.start != IonoPassStart::None) {
            x.setZero();
            P = Eigen::Vector2d(1e6, st.birth_var_m2).asDiagonal();
        }
        if (!st.apply) return;
        if (st.propagate) {
            Eigen::Matrix2d F = Eigen::Matrix2d::Identity();
            F(1, 1) = st.phi;
            x = F * x;
            P = F * P * F.transpose();
            P(1, 1) += st.q_m2;
        }
        const double S = (H * P * H.transpose()).value() + 1e-8;
        const double inn = e - (H * x).value();
        const Eigen::Vector2d K = P * H.transpose() / S;
        x += K * inn;
        P -= K * (H * P);
        P = 0.5 * (P + P.transpose()).eval();
    }
    double sd() const { return std::sqrt(std::max(P(0, 0), 0.0)); }
};

}  // namespace

TEST(NetworkIonoRowError, TransitionNumbers) {
    const auto [phi, q] = ionoRowErrorTransition(30.0, 1200.0, 0.04);
    EXPECT_DOUBLE_EQ(phi, std::exp(-30.0 / 1200.0));
    EXPECT_DOUBLE_EQ(q, 0.04 * 0.04 * (1.0 - phi * phi));
}

TEST(NetworkIonoRowError, CorrelationTimeEqualsOffline) {
    IonoCorrelationTime est;
    const std::map<int, std::pair<double, std::size_t>> expected = {
        { 53, { 4474.225423399905, 204 } },  { 72, { 4226.691144725471, 315 } },  { 75, { 4160.462991424601, 331 } },
        { 100, { 3771.838479391412, 476 } }, { 121, { 3648.605584217025, 596 } }, { 159, { 3590.8031829397237, 596 } } };
    for (int k = 0; k < 160; ++k) {
        est.add(1000.0 + 30.0 * k, synthetic(k));
        if (k == 52) {
            EXPECT_FALSE(est.tau().has_value());
            EXPECT_EQ(est.pairs(), 198u);
        }
        const auto it = expected.find(k);
        if (it == expected.end()) continue;
        ASSERT_TRUE(est.tau().has_value()) << "epoch " << k;
        EXPECT_NEAR(*est.tau(), it->second.first, 1e-9 * it->second.first) << "epoch " << k;
        EXPECT_EQ(est.pairs(), it->second.second) << "epoch " << k;
    }
}

TEST(NetworkIonoRowError, PassFilterEqualsOffline) {
    for (const bool gap : { false, true }) {
        IonoRowPasses passes;
        TwoState f;
        const auto& est = gap ? kEstNoTau : kEst;
        const auto& sd = gap ? kSdNoTau : kSd;
        for (std::size_t k = 0; k < kE.size(); ++k) {
            std::optional<double> tau = kTau[k];
            if (gap && k >= 1 && k <= 3) tau.reset();
            const auto steps = passes.step(171510.0 + 30.0 * k, "G24", { { "G15", kS[k] } }, tau);
            ASSERT_EQ(steps.size(), 1u);
            const IonoRowErrorStep& st = steps[0];
            EXPECT_EQ(st.start, k == 0 ? IonoPassStart::First : IonoPassStart::None);
            EXPECT_EQ(st.k, static_cast<int>(k));
            EXPECT_EQ(st.apply, !(gap && k >= 1 && k <= 3));
            f.run(st, kE[k]);
            EXPECT_NEAR(f.x(0), est[k], 1e-12) << (gap ? "no tau, " : "") << "epoch " << k;
            EXPECT_NEAR(f.sd(), sd[k], 1e-12) << (gap ? "no tau, " : "") << "epoch " << k;
        }
        EXPECT_EQ(passes.counters().rows_without_tau, gap ? 3 : 0);
        EXPECT_EQ(passes.counters().rows_applied, static_cast<long>(kE.size()) - (gap ? 3 : 0));
    }
}

TEST(NetworkIonoRowError, PassEventsAtBothEdges) {
    IonoRowPasses p;
    const double tau = 1200.0;
    auto st = p.step(0.0, "G01", { { "G02", 0.03 }, { "G03", 0.04 } }, tau);
    EXPECT_EQ(st[0].start, IonoPassStart::First);
    EXPECT_EQ(st[1].start, IonoPassStart::First);
    EXPECT_DOUBLE_EQ(st[1].birth_var_m2, 0.04 * 0.04);
    EXPECT_FALSE(st[0].propagate);
    st = p.step(30.0, "G01", { { "G02", 0.05 }, { "G03", 0.04 } }, tau);
    EXPECT_EQ(st[0].start, IonoPassStart::None);
    EXPECT_EQ(st[0].k, 1);
    EXPECT_DOUBLE_EQ(st[0].sbar_m, std::sqrt((0.03 * 0.03 + 0.05 * 0.05) / 2.0));
    EXPECT_TRUE(st[0].propagate);
    EXPECT_DOUBLE_EQ(st[0].phi, std::exp(-30.0 / tau));
    // G03 leaves (its pass ends); G02 continues.
    st = p.step(60.0, "G01", { { "G02", 0.05 } }, tau);
    EXPECT_EQ(p.counters().ends_left, 1);
    EXPECT_EQ(st[0].k, 2);
    // G03 returns: a new pass, its index and running sigma restart.
    st = p.step(90.0, "G01", { { "G02", 0.05 }, { "G03", 0.02 } }, tau);
    EXPECT_EQ(st[1].start, IonoPassStart::Return);
    EXPECT_EQ(st[1].k, 0);
    EXPECT_DOUBLE_EQ(st[1].sbar_m, 0.02);
    EXPECT_EQ(p.counters().starts_return, 1);
    // The plane reference changes: every open pass ends and restarts; a satellite new to the run is a first.
    st = p.step(120.0, "G05", { { "G02", 0.05 }, { "G03", 0.02 }, { "G04", 0.03 } }, tau);
    EXPECT_EQ(st[0].start, IonoPassStart::ReferenceChange);
    EXPECT_EQ(st[1].start, IonoPassStart::ReferenceChange);
    EXPECT_EQ(st[2].start, IonoPassStart::First);
    EXPECT_EQ(p.counters().ends_reference, 2);
    EXPECT_EQ(p.counters().starts_reference, 2);
    EXPECT_EQ(p.counters().starts_first, 3);
    // A skipped epoch of the constellation: the satellites present again return (a pass continues only from the
    // previous epoch).
    st = p.step(180.0, "G05", { { "G02", 0.05 } }, tau);
    EXPECT_EQ(st[0].start, IonoPassStart::None);
    st = p.step(240.0, "G05", { { "G02", 0.05 } }, tau);
    EXPECT_EQ(st[0].start, IonoPassStart::None);
    EXPECT_DOUBLE_EQ(st[0].phi, std::exp(-60.0 / tau));
    EXPECT_EQ(p.counters().ends_left, 3);   // G03 and G04 left at 180
}

TEST(NetworkIonoRowError, ModelComposesEstimateAndPasses) {
    IonoRowErrorModel m;
    for (int k = 0; k < 60; ++k) {
        const auto st = m.step(1000.0 + 30.0 * k, 'G', "G01", synthetic(k), { { "G02", 0.03 } });
        ASSERT_EQ(st.size(), 1u);
        EXPECT_EQ(st[0].apply, k == 0 || k >= 53) << "epoch " << k;
    }
    EXPECT_TRUE(m.tau('G').has_value());
    EXPECT_FALSE(m.tau('E').has_value());
    const auto n = m.counters().at('G');
    EXPECT_EQ(n.rows_without_tau, 52);
    EXPECT_EQ(n.rows_applied, 8);
    EXPECT_EQ(n.epochs_without_tau, 53);
    EXPECT_EQ(n.epochs_with_tau, 7);
    const std::string line = m.runEndLine();
    EXPECT_NE(line.find("passes started 1 (first 1, return 0, at a reference event 0)"), std::string::npos) << line;
    EXPECT_NE(line.find("withheld before a correlation time 52"), std::string::npos) << line;
}
