/**
 * @file test_network_solve_hand_over.cpp
 * @brief Unit tests of what one finished network solve hands on (network/solve/SolveHandOver.hpp): a reader who holds
 *        the values finds the solve's clocks, a young arc is unsure and an old one sure, and each arc's start, its
 *        release and the pairs at whole numbers come from their owners.
 */
#include <gtest/gtest.h>

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/ar/RingFix.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/SolveHandOver.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceConfigCache.hpp"
#include "../support/StationParamsBuilder.hpp"
#include "../support/TestTempDir.hpp"

#include <Eigen/Dense>

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

/// The simulator's reference configuration with the instrument on, loaded once.
const GnssConfig& tracedConfig() {
    static const GnssConfig cfg = [] {
        nlohmann::json j = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_sim_refound.json");
        j["network"]["trace_solve_hand_over"] = true;
        const fs::path p = gnss_test::tempDir() / "solve_hand_over_config.json";
        { std::ofstream f(p); f << j.dump(); }
        LogManager log;
        GnssConfig c;
        EXPECT_TRUE(c.loadFromJson(p, log));
        return c;
    }();
    return cfg;
}

constexpr std::array<const char*, 2> kSats{"G05", "G12"};
constexpr double kGamma = (77.0 * 77.0) / (60.0 * 60.0);   // L1 over L2, squared
constexpr double kCode = 0.3, kPhase = 0.003;

SatId sat(int s) { return *SatId::parse(kSats[static_cast<std::size_t>(s)]); }
SignalId sig(int b) { return *SignalId::fromObsCode(System::GPS, b == 0 ? "L1C" : "L2W"); }

/**
 * Two stations, two satellites, two bands, one solved epoch.  Station 0 fixes the frame (its clock and its ambiguities
 * are pinned).  Station 1 tracks G05 on an old arc (a carried prior of 1 mm on each ambiguity) and G12 on an arc born
 * at this epoch.
 */
class SolveHandOverTest : public ::testing::Test {
protected:
    static constexpr int kLocals = 10;   // clock, wet delay, then per satellite: ionosphere, two ambiguities, colour
    static int iono(int s) { return 2 + 4 * s; }
    static int amb(int s, int b) { return 3 + 4 * s + b; }
    static int colour(int s) { return 5 + 4 * s; }

    NetworkTestRun fx{tracedConfig()};
    NetworkEpoch* ep{nullptr};
    std::array<Eigen::Index, 2> clk{};
    std::array<std::array<Eigen::Index, 2>, 2> pb{};
    double t_s{0.0};

    void SetUp() override {
        ep = &fx.newEpoch(GnssTime{2419, 86400.0});
        t_s = TimeUtils::continuousGpsSeconds(ep->se.time);
        ep->clock = EpochClock{30.0, t_s, true, 300.0};
        fx.setup().stations.resize(2);
        NetworkEstimator& est = fx.est();
        for (int s = 0; s < 2; ++s) clk[static_cast<std::size_t>(s)] = est.registerClock(kSats[static_cast<std::size_t>(s)]);
        for (int s = 0; s < 2; ++s)
            for (int b = 0; b < 2; ++b)
                pb[static_cast<std::size_t>(s)][static_cast<std::size_t>(b)] =
                    est.registerPhaseBias(kSats[static_cast<std::size_t>(s)], b == 0 ? "L1C" : "L2W");
        est.beginEpoch();
        ep->assembly.asm_res.resize(2);
        ep->assembly.est_index_of = {-1, -1};
        for (int i = 0; i < 2; ++i) station(i);
        ep->solve.x_s = est.solve(NetworkEstimator::Datum{});
        ep->solve.sigma0_adapt = 1.2;
    }

    void station(int i) {
        const std::size_t si = static_cast<std::size_t>(i);
        StationParams& set = fx.setup().stations[si].params;
        StationAssembly& R = ep->assembly.asm_res[si];
        const auto born = [&](const ParamRef& r, int col, double x_lin) { R.h2local.emplace(gnss_test::bornParam(set, r, x_lin), col); };
        born(rxClockRef(), 0, 10.0 * i);
        born(zwdRef(), 1, 0.1);
        for (int s = 0; s < 2; ++s) {
            born(slantIonoRef(sat(s)), iono(s), 2.0);
            for (int b = 0; b < 2; ++b) born(ambiguityRef(sat(s), sig(b)), amb(s, b), 5.0 + s + 0.25 * b);
            born(phaseColourRef(sat(s)), colour(s), 0.0);
        }
        const int extra = i == 0 ? 8 : 5;
        R.A_s = Eigen::MatrixXd::Zero(8 + extra, fx.est().numShared());
        R.A_r = Eigen::MatrixXd::Zero(8 + extra, kLocals);
        R.w = Eigen::VectorXd::Zero(8 + extra);
        R.y = Eigen::VectorXd::Zero(8 + extra);
        int r = 0;
        for (int s = 0; s < 2; ++s)
            for (int b = 0; b < 2; ++b)
                for (const bool phase : {false, true}) {
                    const double mu = b == 0 ? 1.0 : kGamma;
                    R.A_s(r, clk[static_cast<std::size_t>(s)]) = -1.0;
                    R.A_r(r, 0) = 1.0;
                    R.A_r(r, 1) = 1.3 + 0.9 * s;
                    R.A_r(r, iono(s)) = phase ? -mu : mu;
                    if (phase) {
                        R.A_s(r, pb[static_cast<std::size_t>(s)][static_cast<std::size_t>(b)]) = 1.0;
                        R.A_r(r, amb(s, b)) = R.A_r(r, colour(s)) = 1.0;
                    }
                    const double sigma = phase ? kPhase : kCode;
                    R.w(r) = 1.0 / (sigma * sigma);
                    R.y(r) = (phase ? 0.02 : 0.4) * std::sin(1.0 + 3.0 * r + 7.0 * i);   // any numbers will do
                    const std::string code = std::string(phase ? "L" : "C") + (b == 0 ? "1C" : "2W");
                    R.row_tags.push_back(makeRowTag(phase ? ContributionKind::DataPhase : ContributionKind::DataCode,
                                                    kSats[static_cast<std::size_t>(s)], code));
                    ++r;
                }
        R.n_data_rows = r;
        const auto prior = [&](int col, double sigma) {
            R.A_r(r, col) = 1.0;
            R.w(r++) = 1.0 / (sigma * sigma);
        };
        prior(1, 0.02);
        for (int s = 0; s < 2; ++s) prior(colour(s), 0.005);
        if (i == 0) {
            prior(0, 1e-4);
            for (int s = 0; s < 2; ++s)
                for (int b = 0; b < 2; ++b) prior(amb(s, b), 1e-4);
        } else {
            for (int b = 0; b < 2; ++b) prior(amb(0, b), 1e-3);
        }
        ASSERT_EQ(r, R.A_r.rows());
        R.ok = true;
        ep->assembly.est_index_of[si] = static_cast<int>(fx.est().addStation(R.A_s, R.A_r, R.w, R.y));
    }

    LocalCarry& carry(int s, int b) {
        net::ArcTable& rows = fx.ctx().entities.arcs;
        std::optional<LocalCarry>& c = rows[ArcId{StationId{1}, sat(s), sig(b)}].amb;
        if (!c) c = LocalCarry{};
        return *c;
    }

    /// Pins an arc of station 1 as an edge of the phase datum's tree, admitted by the ledger since @p since_s.
    void pin(int s, int b, double since_s) {
        fx.setup().stations[1].pinned_amb_targets[net::ambKey(SatSignalId{sat(s), sig(b)})] = 5.0;
        ArcRecord r;
        r.adm_state = GnssProcessor::ArcState::Tracking;
        r.t_adm_run_start_s = since_s;
        fx.ctx().entities.arcs[ArcId{StationId{1}, sat(s), sig(b)}].ledger = r;
    }

    /// The slip tests of the epoch at @p at_s free the arcs of station 1 in @p arcs; the epoch gets no further than that.
    void freedAt(double at_s, const std::vector<std::pair<int, int>>& arcs) {
        const double now_s = ep->clock.pl_now_s;
        ep->clock.pl_now_s = at_s;
        ep->events.slip.relevel.free_ambs.clear();
        for (const auto& [s, b] : arcs) ep->events.slip.relevel.free_ambs.insert({1, net::ambKey(SatSignalId{sat(s), sig(b)})});
        networkSolveHandOverNote(fx.run(), *ep);
        ep->events.slip.relevel.free_ambs.clear();
        ep->clock.pl_now_s = now_s;
    }

    static HandOverArc arcOf(const SolveHandOver& H, int s, int b) {
        for (const HandOverArc& a : H.sights[1].at(sat(s)).arcs)
            if (a.signal == sig(b)) return a;
        ADD_FAILURE() << "no arc";
        return HandOverArc{};
    }

    SolveHandOver taken() {
        SolveHandOver H;
        handOverValues(fx.run(), *ep, H);
        handOverSights(fx.run(), *ep, H);
        return H;
    }
};

}  // namespace

TEST_F(SolveHandOverTest, AReaderWhoHoldsTheValuesFindsTheSolvesClocks) {
    const SolveHandOver H = taken();
    ASSERT_TRUE(H.valid && H.complete);
    EXPECT_EQ(H.t_s, t_s);
    EXPECT_EQ(H.sigma0, 1.2);
    // The reader's unknowns: two satellite clocks, two receiver clocks, four ionospheres.  Everything else by name.
    Eigen::MatrixXd N = Eigen::MatrixXd::Zero(8, 8);
    Eigen::VectorXd u = Eigen::VectorXd::Zero(8);
    for (int i = 0; i < 2; ++i) {
        const std::size_t si = static_cast<std::size_t>(i);
        const StationAssembly& R = ep->assembly.asm_res[si];
        const auto& held = H.local[si];
        ASSERT_EQ(held.size(), 7u);   // the wet delay, four ambiguities, two colours
        EXPECT_EQ(held.count(rxClockRef()), 0u);
        for (Eigen::Index r = 0; r < R.A_r.rows(); ++r) {
            Eigen::VectorXd a = Eigen::VectorXd::Zero(8);
            double y = R.y(r);
            for (int s = 0; s < 2; ++s) {
                const std::size_t ss = static_cast<std::size_t>(s);
                a(s) = R.A_s(r, clk[ss]);
                a(4 + 2 * i + s) = R.A_r(r, iono(s));
                for (int b = 0; b < 2; ++b) {
                    const std::string label = std::string("PB:") + kSats[ss] + (b == 0 ? ":L1C" : ":L2W");
                    y -= R.A_s(r, pb[ss][static_cast<std::size_t>(b)]) * H.shared_value[static_cast<std::size_t>(H.shared_place.at(label))];
                    const HandOverValue& v = held.at(ambiguityRef(sat(s), sig(b)));
                    y -= R.A_r(r, amb(s, b)) * (v.value - v.x_lin);
                }
                y -= R.A_r(r, colour(s)) * held.at(phaseColourRef(sat(s))).value;
            }
            a(2 + i) = R.A_r(r, 0);
            const HandOverValue& wet = held.at(zwdRef());
            y -= R.A_r(r, 1) * (wet.value - wet.x_lin);
            N += R.w(r) * a * a.transpose();
            u += R.w(r) * y * a;
        }
    }
    const Eigen::VectorXd x = N.ldlt().solve(u);
    for (int s = 0; s < 2; ++s) EXPECT_NEAR(x(s), ep->solve.x_s(clk[static_cast<std::size_t>(s)]), 1e-7) << kSats[static_cast<std::size_t>(s)];
    for (int i = 0; i < 2; ++i) {
        const Eigen::VectorXd x_r = fx.est().reconstructStation(static_cast<std::size_t>(ep->assembly.est_index_of[static_cast<std::size_t>(i)]), ep->solve.x_s);
        EXPECT_NEAR(x(2 + i), x_r(0), 1e-7) << "receiver clock " << i;
        for (int s = 0; s < 2; ++s) EXPECT_NEAR(x(4 + 2 * i + s), x_r(iono(s)), 1e-7);
    }
}

TEST_F(SolveHandOverTest, TheHandOverOwnsItsValues) {
    const SolveHandOver H = taken();
    const double value = H.local[1].at(zwdRef()).value;
    const std::shared_ptr<const NetworkSolutionEpoch> sol = H.sol;
    ep->solve.x_s.setZero();   // the engine goes on
    ep->assembly.asm_res.clear();
    fx.setup().stations[1].params = StationParams{};
    EXPECT_EQ(H.local[1].at(zwdRef()).value, value);
    EXPECT_EQ(H.sights[1].at(sat(0)).cov.rows(), 3);
    EXPECT_TRUE(sol != nullptr);
}

TEST_F(SolveHandOverTest, AYoungArcIsUnsureAndAnOldOneSure) {
    const SolveHandOver H = taken();
    const StationAssembly& R = ep->assembly.asm_res[1];
    for (int s = 0; s < 2; ++s) {
        const HandOverSight& sight = H.sights[1].at(sat(s));
        ASSERT_EQ(sight.ref.size(), 3u);
        ASSERT_EQ(sight.cov.rows(), 3);
        // By another way: the rows' own normal equations of the four states, everything else known.
        std::vector<int> col;
        for (const ParamRef& r : sight.ref) col.push_back(r == phaseColourRef(sat(s)) ? colour(s) : amb(s, r.signal == sig(0) ? 0 : 1));
        col.push_back(iono(s));
        Eigen::Matrix4d N = Eigen::Matrix4d::Zero();
        for (Eigen::Index r = 0; r < R.A_r.rows(); ++r) {
            Eigen::Vector4d a;
            for (int k = 0; k < 4; ++k) a(k) = R.A_r(r, col[static_cast<std::size_t>(k)]);
            N += R.w(r) * a * a.transpose();
        }
        const Eigen::Matrix4d C = N.inverse();
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b) EXPECT_NEAR(sight.cov(a, b), C(a, b), 1e-9 + 1e-6 * std::abs(C(a, b)));
        EXPECT_NEAR(H.local[1].at(ambiguityRef(sat(s), sig(0))).sigma,
                    std::sqrt(C(sight.ref[0] == ambiguityRef(sat(s), sig(0)) ? 0 : sight.ref[1] == ambiguityRef(sat(s), sig(0)) ? 1 : 2,
                                sight.ref[0] == ambiguityRef(sat(s), sig(0)) ? 0 : sight.ref[1] == ambiguityRef(sat(s), sig(0)) ? 1 : 2)), 1e-6);
    }
    // The young arc: each ambiguity as unsure as the code leaves the ionosphere, the ionosphere-free pair as sure as one
    // epoch of phase.  Its deviations alone would call it worthless, so the covariance is handed on whole.
    const double noise = kPhase * std::hypot(kGamma, 1.0) / (kGamma - 1.0);
    EXPECT_GT(H.local[1].at(ambiguityRef(sat(1), sig(0))).sigma, 0.1);
    EXPECT_NEAR(handOverIonoFreeSigma(H.sights[1].at(sat(1)), sig(0), sig(1), kGamma), noise, 1e-4);
    EXPECT_LT(handOverIonoFreeSigma(H.sights[1].at(sat(0)), sig(0), sig(1), kGamma), 0.7 * noise);
    EXPECT_EQ(handOverIonoFreeSigma(H.sights[1].at(sat(0)), sig(0), *SignalId::fromObsCode(System::GPS, "L5Q"), kGamma), -1.0);
    // The wet delay: the satellites' values known, at most its prior.
    EXPECT_GT(H.local[1].at(zwdRef()).sigma, 0.0);
    EXPECT_LE(H.local[1].at(zwdRef()).sigma, 0.02);
}

TEST_F(SolveHandOverTest, StartsReleasesSignalsAndWholeNumbersComeFromTheirOwners) {
    carry(0, 0).relevel_s = t_s - 600.0;                          // let go ten minutes ago
    carry(0, 1).birth_s = LocalCarry::kBirthSRestored;            // carried in by a warm resume
    carry(1, 0).relevel_s = t_s;                                  // born at this epoch
    carry(1, 1).birth_s = carry(1, 1).relevel_s = t_s - 30.0;     // and let go by a screen after the solve
    markPendingReseed(fx.setup().stations[1].params, SatSignalId{sat(1), sig(1)});
    fx.ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    RingFixLink held;
    held.held = true;
    held.n1 = 7;
    held.n2 = -3;
    held.decided_s = t_s - 300.0;
    fx.ctx().carry.ring_fix->links[RingFixLinkId{1, "G05", "L1C", "L2W"}] = held;
    fx.ctx().carry.ring_fix->links[RingFixLinkId{1, "G12", "L1C", "L2W"}] = RingFixLink{};

    const SolveHandOver H = taken();
    const auto arc = [&](int s, int b) {
        for (const HandOverArc& a : H.sights[1].at(sat(s)).arcs)
            if (a.signal == sig(b)) return a;
        ADD_FAILURE() << "no arc";
        return HandOverArc{};
    };
    EXPECT_EQ(arc(0, 0).start_s, t_s - 600.0);
    EXPECT_FALSE(arc(0, 0).released);
    EXPECT_EQ(arc(0, 1).start_s, -1.0);
    EXPECT_FALSE(arc(0, 1).released);
    EXPECT_EQ(arc(1, 0).start_s, t_s);
    EXPECT_FALSE(arc(1, 0).released);
    EXPECT_TRUE(arc(1, 1).released);
    for (const HandOverArc& a : H.sights[0].at(sat(0)).arcs) EXPECT_TRUE(a.released);   // station 0 carries nothing on
    const HandOverSight& sight = H.sights[1].at(sat(0));
    EXPECT_EQ(sight.phase, (std::vector<SignalId>{sig(0), sig(1)}));
    ASSERT_EQ(sight.code.size(), 2u);
    EXPECT_EQ(sight.code[0], *SignalId::fromObsCode(System::GPS, "C1C"));
    EXPECT_EQ(sight.windup_s, -1.0);   // the fixture has no observation model
    ASSERT_EQ(H.links.size(), 1u);
    EXPECT_EQ(H.links[0].station, 1);
    EXPECT_EQ(H.links[0].sat, sat(0));
    EXPECT_EQ(H.links[0].n1, 7);
    EXPECT_EQ(H.links[0].n2, -3);
    EXPECT_EQ(H.links[0].decided_s, t_s - 300.0);
}

TEST_F(SolveHandOverTest, ABandsSecondCodeAndPhaseAreAmongItsSignals) {
    std::vector<RowTag>& tags = ep->assembly.asm_res[1].row_tags;   // G05: C1C, L1C, C2W, L2W, then G12
    tags[0] = makeRowTag(ContributionKind::DataCodeCompanion, "G05", "C1W");
    tags[1] = makeRowTag(ContributionKind::DataPhaseSecond, "G05", "L1W");
    const SolveHandOver H = taken();
    const HandOverSight& sight = H.sights[1].at(sat(0));
    EXPECT_EQ(sight.code, (std::vector<SignalId>{*SignalId::fromObsCode(System::GPS, "C1W"), *SignalId::fromObsCode(System::GPS, "C2W")}));
    EXPECT_EQ(sight.phase, (std::vector<SignalId>{*SignalId::fromObsCode(System::GPS, "L1W"), *SignalId::fromObsCode(System::GPS, "L2W")}));
}

// ---- An arc pinned as an edge of the phase datum's tree: never harvested, and the best known of all ----

TEST_F(SolveHandOverTest, APinnedArcWithoutACarriedEntryIsHeld) {
    pin(0, 0, t_s - 900.0);
    const SolveHandOver H = taken();
    EXPECT_FALSE(arcOf(H, 0, 0).released);
    EXPECT_EQ(arcOf(H, 0, 0).start_s, t_s - 900.0);   // the arc ledger's admitted run
    EXPECT_TRUE(arcOf(H, 0, 1).released);             // its other band is not pinned and nothing carries it on
}

TEST_F(SolveHandOverTest, APinnedArcsOldCarriedEntryIsNotRead) {
    pin(0, 0, t_s - 900.0);
    carry(0, 0).relevel_s = t_s - 60.0;   // left from its time as a chord
    EXPECT_EQ(arcOf(taken(), 0, 0).start_s, t_s - 900.0);
}

TEST_F(SolveHandOverTest, APinnedArcAScreenDoubtsIsReleased) {
    pin(0, 0, t_s - 900.0);
    markPendingReseed(fx.setup().stations[1].params, SatSignalId{sat(0), sig(0)});
    EXPECT_TRUE(arcOf(taken(), 0, 0).released);
}

TEST_F(SolveHandOverTest, ASlipWithoutAGapStartsAPinnedArcAnew) {
    pin(0, 0, t_s - 900.0);
    pin(0, 1, t_s - 900.0);
    freedAt(t_s, {{0, 0}});
    const SolveHandOver H = taken();
    EXPECT_EQ(arcOf(H, 0, 0).start_s, t_s);   // the ledger saw no gap; the slip test did free it
    EXPECT_FALSE(arcOf(H, 0, 0).released);
    EXPECT_EQ(arcOf(H, 0, 1).start_s, t_s - 900.0);
}

TEST_F(SolveHandOverTest, ASlipAtAnEpochWithoutASolveIsNotLost) {
    pin(0, 0, t_s - 900.0);
    carry(1, 0).relevel_s = t_s - 600.0;
    freedAt(t_s - 30.0, {{0, 0}, {1, 0}});   // that epoch's solve is withheld: nothing after the slip tests runs
    freedAt(t_s, {});
    const SolveHandOver H = taken();
    EXPECT_EQ(arcOf(H, 0, 0).start_s, t_s - 30.0);
    EXPECT_EQ(arcOf(H, 1, 0).start_s, t_s - 30.0);
}

TEST_F(SolveHandOverTest, AfterAWarmStartTheFirstEpochOfTheLedgerIsNoStart) {
    fx.ctx().carry.resume.adm = true;   // this run was resumed: its ledger began empty at its first epoch
    freedAt(t_s - 60.0, {});            // the first epoch the note sees
    pin(0, 0, t_s - 60.0);
    pin(0, 1, t_s - 30.0);              // back after a gap, later
    const SolveHandOver H = taken();
    EXPECT_EQ(arcOf(H, 0, 0).start_s, -1.0);
    EXPECT_EQ(arcOf(H, 0, 1).start_s, t_s - 30.0);
}

TEST_F(SolveHandOverTest, TheSecondStepTakesOnlyItsOwnEpoch) {
    SolveHandOver H;
    handOverValues(fx.run(), *ep, H);
    ep->clock.pl_now_s += 30.0;
    handOverSights(fx.run(), *ep, H);
    EXPECT_TRUE(H.valid);
    EXPECT_FALSE(H.complete);
    ep->clock.pl_now_s -= 30.0;
    ep->solve.x_s.conservativeResize(3);   // a solution that does not fit the columns
    handOverValues(fx.run(), *ep, H);
    EXPECT_FALSE(H.valid);
}

TEST_F(SolveHandOverTest, TheInstrumentPutsTheValuesBackIntoTheRows) {
    ASSERT_TRUE(fx.ctx().knobs.trace_hand_over);
    networkSolveHandOverCheck(fx.run(), *ep);
    const SolveHandOverCounters& c = fx.ctx().counters;
    EXPECT_EQ(c.sho_taken, 1);
    EXPECT_EQ(c.sho_values, 14);
    EXPECT_EQ(c.sho_sights, 4);
    EXPECT_EQ(c.sho_sights_no_cov, 0);
    EXPECT_EQ(c.sho_arcs, 8);
    EXPECT_EQ(c.sho_arcs_released, 8);   // no arc has a carried entry here
    EXPECT_EQ(c.sho_rows, 16);
    EXPECT_LT(c.sho_max_row_m, 1e-10);
    EXPECT_EQ(c.sho_if_sigma_m.size(), 4u);
}
