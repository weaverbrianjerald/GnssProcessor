/**
 * @file test_station_open_response.cpp
 * @brief The earthquake response (network.station_open_response, network/qc/StationOpen.hpp): route A's second solve
 *        against a planted opening, the group rule, the guards, the rejoin's stability test, the 2-hour limit, the
 *        verdict's shield, route C's restart through the free-epoch latch and the loader.
 *
 * Cases (the build's own list, IDs of its section 19):
 *  - A1: the rows route A's re-solve takes for an opened station (its position block's diagonal at the opening's
 *    variance, whitened again, and its prior rows' weights) equal to the bit the rows a build with the same opening
 *    planted by configuration from that epoch makes, and so does the solve.  The frame set: an opened station leaves
 *    it from its opening.
 *  - A2: the opening's variance is added once (the next epoch does not add it again).
 *  - A5: the edit works on copies: the station's rows as built are untouched.
 *  - A3, C2, C3: one station at any statistic, two, or three with one under the bar make no group: nothing opened.
 *  - C1 (the rule): three at the bar in one reading make a group, all three opened.
 *  - Route C's size test: a station at the bar counts toward the group only with its horizontal offset past 2 cm
 *    (the up not read); one under the floor is counted apart and opened with a group that stands, after its
 *    members; route B reads the statistic alone and not route A's group.
 *  - A10: a station in its first 600 s does not count toward the group (seen, counted apart) and is not opened;
 *    with a group of three mature stations beside it, it is refused (guard).
 *  - A11: the frame floor: at least the floor's share of the frame's stations stays; the most prominent are opened.
 *  - A12, B (already open): an open station is refused (already open) and does not count toward a group; route B (a
 *    group of one) opens a held station beside it.
 *  - The rejoin: six earlier window ends within max(sigma, 1 mm) of the estimate now on every estimated axis.
 *  - The limit: an opening the stability test has not ended in 2 hours is closed, counted apart.
 *  - The week roll: the guard, the limit and the shield count continuous seconds across second 604,800.
 *  - The shield: for an hour from the start of the response's opening, open or not, no rule of the verdict takes the
 *    station out; an opening by configuration shields nothing.  Rule F's out edge is withheld and the station stays
 *    suspect (its bar goes on); run through the verdict, a shielded suspect station stays suspect, its shield counted
 *    once.  A plant outranks the shield: the station goes out and its opening is closed (cause plant), counted.
 *  - Route C's restart: every arc of the station enters the free-epoch latch under the cause station_open, is
 *    marked for its re-seed and goes into the slip funnel; the station's bridge pends are voided, another's kept.
 *  - L1 to L3: the loader's defaults, its parts and its refused values.
 */

#include <gtest/gtest.h>

#include "../support/CarriedTerms.hpp"     // coupledShared: a carried term with its identity
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "common/ParamRef.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/StationOpenConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/assembly/StationBuild.hpp"
#include "network/carry/Coupling.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/Congruence.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/slip/PassASlipDrains.hpp"
#include "network/solve/Estimator.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr int    kWeek   = 2444;
constexpr double kTow0   = 345600.0;   // 2026 day 316 00:00 (GPS week 2444)
constexpr double kEpochS = 30.0;
constexpr double kSigH   = 0.003;      // the prior's keys of these cases
constexpr double kSigU   = 0.010;
constexpr double kQH     = 1e-12;
constexpr double kQU     = 4e-12;
constexpr double kOpenH  = 0.20;       // the response's sigmas (its defaults)
constexpr double kOpenU  = 0.20;

const char* const kName[3] = {"AAAA", "BBBB", "CCCC"};
const Eigen::Vector3d kEcef[3] = {Eigen::Vector3d(-2493304.99, -4655214.79, 3565497.67),
                                  Eigen::Vector3d(-2281621.75, -1453585.08, 5756964.89),
                                  Eigen::Vector3d(4027893.70, 307045.80, 4919475.10)};

using Edit = std::function<void(nlohmann::json&)>;

/// Continuous-GPS seconds of @p tow in the test week.
double nowOf(double tow) { return TimeUtils::continuousGpsSeconds(GnssTime{kWeek, tow}); }

/// The simulator's reference file with the position prior on and @p edit applied; a refusal returns false.
bool loadOpen(const Edit& edit, GnssConfig& cfg, const std::string& tag) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    j["network"]["station_position_prior"]     = true;
    j["network"]["station_position_sigma_h_m"] = kSigH;
    j["network"]["station_position_sigma_u_m"] = kSigU;
    j["network"]["station_position_q_h_m2_s"]  = kQH;
    j["network"]["station_position_q_u_m2_s"]  = kQU;
    j["network"]["station_position_frame"]     = "rate_nnt";
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_sor_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The response on.
void responseOn(nlohmann::json& j) { j["network"]["station_open_response"] = true; }

/// The response on and station AAAA in network.stations (a copy of its first entry): a listed opening names a
/// station of that list.
void responseOnWithAAAA(nlohmann::json& j) {
    responseOn(j);
    nlohmann::json st = j["network"]["stations"][0];
    st["name"] = "AAAA";
    j["network"]["stations"].push_back(st);
}

/// The response on and station AAAA opened by configuration from second @p tow of the week, at the response's
/// sigmas (today's path: the planted opening).
Edit plantedAt(double tow) {
    return [tow](nlohmann::json& j) {
        responseOnWithAAAA(j);
        j["network"]["station_position_sigma_by_station"] = nlohmann::json::array(
            {{{"station", "AAAA"}, {"sigma_h_m", kOpenH}, {"sigma_u_m", kOpenU}, {"from_tow", tow}}});
    };
}

/// A station's parameter set: the three coordinate slots at @p ecef.
StationParams positionSet(const Eigen::Vector3d& ecef) {
    StationParams set;
    for (std::uint8_t a = 0; a < 3; ++a) {
        LocalSlot p;
        p.ref   = rxPositionRef(a);
        p.x_lin = ecef(static_cast<Eigen::Index>(a));
        EXPECT_TRUE(addParam(set, p));
    }
    return set;
}

/// A hand-built positive definite harvest block over @p diag with every pair at @p offdiag.
std::shared_ptr<PlHarvestBlock> harvestBlock(const std::vector<double>& diag, double offdiag) {
    auto blk = std::make_shared<PlHarvestBlock>();
    const Eigen::Index n = static_cast<Eigen::Index>(diag.size());
    blk->C = Eigen::MatrixXd::Constant(n, n, offdiag);
    for (Eigen::Index k = 0; k < n; ++k) blk->C(k, k) = diag[static_cast<std::size_t>(k)];
    blk->stamp_s = 1000.0;
    return blk;
}

/// A carried axis harvested at @p last_seen_s, at block index @p idx, with one coupling term on the G01 clock.
LocalCarry carriedAxis(double value, double var, double last_seen_s, const std::shared_ptr<PlHarvestBlock>& blk,
                       int idx) {
    LocalCarry lc;
    lc.value_abs   = value;
    lc.var         = var;
    lc.last_seen_s = last_seen_s;
    lc.coupling    = {gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', /*sh_layer=*/0,
                                               /*coeff=*/0.8, /*s_prev=*/1.5, /*p_prev=*/0.2)};
    lc.blk     = blk;
    lc.blk_idx = idx;
    return lc;
}

/// Three stations with the prior on: station AAAA's build at one epoch through the prior's own steps (the block
/// columns, the coupling block, the per-axis fold, the rows), then a solve with one data row per axis.
struct OpenBench {
    GnssConfig                           cfg;
    std::unique_ptr<NetworkTestRun>      fx;
    std::unique_ptr<GlobalIonosphereMap> gim;
    net::SatSignalTable                  sat_signals;
    GlobalVtecShConfig                   shc{};
    double                               now_s{0.0};

    OpenBench(const std::string& tag, const Edit& edit) {
        EXPECT_TRUE(loadOpen(edit, cfg, tag));
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < 3; ++i) {
            fx->setup().stations.emplace_back();
            NetStation& st = fx->setup().stations.back();
            st.name   = kName[i];
            st.ecef   = kEcef[i];
            st.params = positionSet(kEcef[i]);
        }
        epoch(kTow0);
    }

    /// A new epoch at @p tow (its clock set) over a fresh estimator with the G01 clock.
    NetworkEpoch& epoch(double tow) { return epochAt(kWeek, tow); }

    /// A new epoch at second @p tow of GPS week @p week.
    NetworkEpoch& epochAt(int week, double tow) {
        NetworkEstimator& est = fx->renewEstimator();
        est.registerClock("G01");
        est.beginEpoch();
        NetworkEpoch& e = fx->newEpoch(GnssTime{week, tow});
        now_s = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock = EpochClock{kEpochS, now_s, true};
        return e;
    }

    /// The carries of the cases: AAAA east and north in one harvest block stamped at the last harvest, up not
    /// carried (its birth row); BBBB stamped at the last harvest (the network's last harvest).
    void carries() {
        const double t = now_s - kEpochS;
        auto blk = harvestBlock({2e-6, 3e-6}, 4e-7);
        put(0, 0, carriedAxis(0.011, 2e-6, t, blk, 0));
        put(0, 1, carriedAxis(-0.007, 3e-6, t, blk, 1));
        for (int a = 0; a < 3; ++a) put(1, a, carriedAxis(0.001, 1e-6, t, nullptr, -1));
    }

    void put(int i, int axis, const LocalCarry& lc) {
        net::put(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos)
            .enu[static_cast<std::size_t>(axis)] = lc;
    }
    net::StationPositionCarry* pos(int i) {
        return net::get(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos);
    }

    /// Station AAAA's assembly at the current epoch, built by the prior's steps.
    StationAssembly build() {
        StationAssembly R;
        NetStation& st = fx->setup().stations[0];
        for (int a = 0; a < 3; ++a) R.h2local[st.params.position[static_cast<std::size_t>(a)]] = a;
        R.A_s = Eigen::MatrixXd::Zero(0, fx->est().numShared());
        R.A_r = Eigen::MatrixXd::Zero(0, 3);
        R.w.resize(0);
        R.y.resize(0);
        NetworkEpoch& e = fx->ep();
        StationBuild b{fx->ctx(), fx->config(), fx->est(), fx->setup(), e.se, e.clock,
                       e.pass_a, e.events, gim, 0, st, R};
        const Eigen::VectorXd x_lin = Eigen::VectorXd::Zero(3);
        StationCarryFrame carry{b, /*legacy_local_inject=*/true, /*do_amb_carry=*/true, x_lin,
                                CouplingRowBuilder{fx->est(), shc, 0.0, 0.0, 0.0,
                                                   /*tu=*/false, /*gauge=*/false, /*reinit=*/false,
                                                   sat_signals, R}};
        networkStationPositionBlockCols(carry);
        EXPECT_TRUE(carry.cb.buildLocalBlock(carry.pos_bc));
        for (const LocalBlockCol& pp : carry.pos_bc)
            if (std::find(R.pos_refused.begin(), R.pos_refused.end(), pp.col) == R.pos_refused.end())
                R.pl_pos_folded[static_cast<std::size_t>(pp.col)] = true;
        carry.cb.appendCouplingRows();
        networkStationPositionRows(b);
        return R;
    }

    /// The solve of AAAA's rows (weights @p w) with one data row per axis.
    Eigen::VectorXd solve(const StationAssembly& R, const Eigen::VectorXd& w) {
        Eigen::MatrixXd As = R.A_s, Ar = R.A_r;
        Eigen::VectorXd ww = w, y = R.y;
        networkGrowBlockRows(As, Ar, ww, y, 3);
        Ar.bottomRows(3) = Eigen::Matrix3d::Identity();
        ww.tail(3).setConstant(1e4);
        y.tail(3) << 0.31, -0.12, 0.05;   // a move of decimetres
        NetworkEstimator& est = fx->est();
        const std::size_t idx = est.addStation(As, Ar, ww, y);
        const Eigen::VectorXd xs = est.solve(NetworkEstimator::Datum{});
        return est.reconstructStation(idx, xs);
    }
};

/// Route A's rows for AAAA: the build's rows with the opening's edit (stationPositionOpenEdit, the block whitened
/// again as the in-epoch re-add does).
struct EditedRows {
    Eigen::MatrixXd A_s, A_r;
    Eigen::VectorXd w, y;
    int n_edited{0};
    bool blk_edited{false};
};

EditedRows routeAEdit(OpenBench& b, const StationAssembly& R) {
    EditedRows o{R.A_s, R.A_r, R.w, R.y};
    net::StationPositionCarry pc_open = *b.pos(0);
    net::StationPositionOpening rec;
    rec.open_s = b.now_s;
    rec.sigma_h_m = kOpenH;
    rec.sigma_u_m = kOpenU;
    pc_open.opening = rec;
    PlBlockRaw blk;
    o.n_edited = stationPositionOpenEdit(b.fx->ctx().knobs, pc_open, "AAAA", R, b.now_s,
                                         stationPositionLastHarvestS(b.fx->ctx()), blk, o.blk_edited, o.w);
    if (o.blk_edited) {
        Eigen::MatrixXd Hr, Hs;
        Eigen::VectorXd z;
        std::vector<Eigen::Index> kept;
        EXPECT_TRUE(whitenLocalBlock(blk, {}, R.A_r.cols(), R.A_s.cols(), Hr, Hs, z, kept));
        const Eigen::Index b0 = R.cpl_row_start + blk.row0;
        for (std::size_t k = 0; k < kept.size(); ++k) {
            const Eigen::Index slot = b0 + kept[k];
            const Eigen::Index kk = static_cast<Eigen::Index>(k);
            o.A_s.row(slot) = Hs.row(kk);
            o.A_r.row(slot) = Hr.row(kk);
            o.w(slot) = 1.0;
            o.y(slot) = z(kk);
        }
    }
    return o;
}

/// A candidate of the group rule.
StationOpenCandidate cand(int s, double stat, bool in_frame = true, bool guarded = false, bool open = false) {
    StationOpenCandidate c;
    c.station = s;
    c.stat = stat;
    c.in_frame = in_frame;
    c.guarded = guarded;
    c.open = open;
    return c;
}

}  // namespace

// ===========================================================================================
// A1, A2, A5: route A's rows against a planted opening
// ===========================================================================================

TEST(StationOpenRouteA, TheEditedRowsEqualAPlantedOpeningToTheBit) {
    OpenBench base("a1_base", responseOnWithAAAA);   // the same configuration but for the listed opening
    OpenBench planted("a1_planted", plantedAt(kTow0));
    base.carries();
    planted.carries();
    const StationAssembly Rb = base.build();
    const StationAssembly Rp = planted.build();
    // The build: east and north in the block (two whitened rows), up at its birth row.
    ASSERT_EQ(Rb.A_r.rows(), 3);
    ASSERT_EQ(Rp.A_r.rows(), 3);
    EXPECT_EQ(Rb.pl_blk_pos_cols, 2);
    EXPECT_EQ(Rb.pos_birth_rows, 1);
    EXPECT_EQ(Rb.pos_prior_row[2], 2);
    EXPECT_EQ(Rb.pos_prior_row[0], -1);
    ASSERT_EQ(Rb.pos_var_parts.size(), 2u);
    // The planted build differs from the base (the opening's variance is in it).
    EXPECT_NE(Rb.w(2), Rp.w(2));
    EXPECT_NE(Rb.pl_blk.Sigma(0, 0), Rp.pl_blk.Sigma(0, 0));
    const EditedRows e = routeAEdit(base, Rb);
    EXPECT_TRUE(e.blk_edited);
    EXPECT_EQ(e.n_edited, 3);   // two block rows and the birth row
    // Equal to the bit: the matrices, the weights, the right-hand sides.
    EXPECT_TRUE(e.A_s == Rp.A_s);
    EXPECT_TRUE(e.A_r == Rp.A_r);
    EXPECT_TRUE(e.w == Rp.w);
    EXPECT_TRUE(e.y == Rp.y);
    // And the solve.
    StationAssembly Re = Rb;
    Re.A_s = e.A_s;
    Re.A_r = e.A_r;
    Re.y = e.y;
    const Eigen::VectorXd x_edit = base.solve(Re, e.w);
    const Eigen::VectorXd x_plant = planted.solve(Rp, Rp.w);
    ASSERT_EQ(x_edit.size(), x_plant.size());
    EXPECT_TRUE(x_edit == x_plant) << (x_edit - x_plant).cwiseAbs().maxCoeff();
}

TEST(StationOpenRouteA, TheEditWorksOnCopies) {
    OpenBench b("a5_copies", responseOn);
    b.carries();
    const StationAssembly R = b.build();
    const StationAssembly before = R;
    (void)routeAEdit(b, R);
    EXPECT_TRUE(R.A_s == before.A_s);
    EXPECT_TRUE(R.A_r == before.A_r);
    EXPECT_TRUE(R.w == before.w);
    EXPECT_TRUE(R.y == before.y);
    EXPECT_TRUE(R.pl_blk.Sigma == before.pl_blk.Sigma);
    EXPECT_FALSE(b.pos(0)->opening.has_value());   // the record is not written by the edit
}

TEST(StationOpenRouteA, TheOpeningsVarianceIsAddedOnce) {
    OpenBench b("a2_once", responseOn);
    const NetworkKnobs& k = b.fx->ctx().knobs;
    net::StationPositionCarry pc;
    net::StationPositionOpening rec;
    rec.open_s = nowOf(kTow0);
    rec.sigma_h_m = kOpenH;
    rec.sigma_u_m = kOpenU;
    pc.opening = rec;
    // Route A: the opening at the epoch's time, the carry harvested one epoch before: added.
    EXPECT_EQ(stationPositionOpeningVar(k, &pc, "AAAA", 0, nowOf(kTow0 - kEpochS), nowOf(kTow0)), kOpenH * kOpenH);
    EXPECT_EQ(stationPositionOpeningVar(k, &pc, "AAAA", 2, nowOf(kTow0 - kEpochS), nowOf(kTow0)), kOpenU * kOpenU);
    // The next epoch: the carry harvested at the opening: not again.
    EXPECT_EQ(stationPositionOpeningVar(k, &pc, "AAAA", 0, nowOf(kTow0), nowOf(kTow0 + kEpochS)), 0.0);
    // Routes B and C: just after the epoch's time: nothing at the epoch, once at the next.
    pc.opening->open_s = nowOf(kTow0) + 1e-3;
    EXPECT_EQ(stationPositionOpeningVar(k, &pc, "AAAA", 0, nowOf(kTow0 - kEpochS), nowOf(kTow0)), 0.0);
    EXPECT_EQ(stationPositionOpeningVar(k, &pc, "AAAA", 0, nowOf(kTow0), nowOf(kTow0 + kEpochS)), kOpenH * kOpenH);
    EXPECT_EQ(stationPositionOpeningVar(k, &pc, "AAAA", 0, nowOf(kTow0 + kEpochS), nowOf(kTow0 + 2 * kEpochS)), 0.0);
    // No record: nothing.
    EXPECT_EQ(stationPositionOpeningVar(k, nullptr, "AAAA", 0, nowOf(kTow0 - kEpochS), nowOf(kTow0)), 0.0);
}

TEST(StationOpenRouteA, AnOpenedStationLeavesTheFrameSetAndRejoinsIt) {
    OpenBench b("a1_frame", responseOn);
    b.carries();
    for (int a = 0; a < 3; ++a) b.put(0, a, carriedAxis(0.002, 1e-6, b.now_s - kEpochS, nullptr, -1));
    const NetworkKnobs& k = b.fx->ctx().knobs;
    const double last_h = stationPositionLastHarvestS(b.fx->ctx());
    EXPECT_TRUE(stationPositionPull(k, b.pos(0), "AAAA", b.now_s, last_h).in_frame_set);
    net::StationPositionOpening rec;
    rec.open_s = b.now_s;
    rec.sigma_h_m = kOpenH;
    rec.sigma_u_m = kOpenU;
    b.pos(0)->opening = rec;
    const StationPositionPull open = stationPositionPull(k, b.pos(0), "AAAA", b.now_s, last_h);
    EXPECT_FALSE(open.in_frame_set);
    EXPECT_TRUE(open.opened);
    EXPECT_FALSE(open.readable);
    EXPECT_EQ(open.birth_sigma_enu[0], kOpenH);
    EXPECT_TRUE(stationPositionIsOpen(k, b.pos(0), "AAAA", b.now_s));
    // Rejoined at an offset: in the frame set again, at the network's sigmas, the pull read about that offset.
    b.pos(0)->opening->joined_s = b.now_s;
    b.pos(0)->opening->joined_enu = {0.002, 0.002, 0.002};
    const StationPositionPull back = stationPositionPull(k, b.pos(0), "AAAA", b.now_s, last_h);
    EXPECT_TRUE(back.in_frame_set);
    EXPECT_FALSE(back.opened);
    EXPECT_EQ(back.birth_sigma_enu[0], kSigH);
    EXPECT_EQ(back.pull, 0.0);
    EXPECT_EQ(back.since_birth_s, 0.0);
}

// ===========================================================================================
// The group rule (A3, A10, A11, A12, B, C1 to C3)
// ===========================================================================================

TEST(StationOpenDecide, ASingleStationAtAnyStatisticOpensNothing) {
    for (double s : {10.0, 100.0, 1e9}) {
        const StationOpenDecision d = stationOpenDecide({cand(4, s)}, 10.0, 3, 20, 0.5);
        EXPECT_EQ(d.held_at_bar, 1);
        EXPECT_FALSE(d.group);
        EXPECT_TRUE(d.open.empty());
        EXPECT_TRUE(d.refused.empty());
    }
}

TEST(StationOpenDecide, AGroupOfTwoOpensNothing) {
    const StationOpenDecision d = stationOpenDecide({cand(1, 50.0), cand(2, 40.0), cand(3, 3.0)}, 10.0, 3, 20, 0.5);
    EXPECT_EQ(d.held_at_bar, 2);
    EXPECT_FALSE(d.group);
    EXPECT_TRUE(d.open.empty());
}

TEST(StationOpenDecide, ThreeAtTheBarInOneReadingOpenThree) {
    // One under the bar: two at the bar, no group (route C's 9.9).
    const StationOpenDecision d2 = stationOpenDecide({cand(1, 10.0), cand(2, 12.0), cand(3, 9.9)}, 10.0, 3, 20, 0.5);
    EXPECT_FALSE(d2.group);
    EXPECT_TRUE(d2.open.empty());
    // Three at 10 or more: a group, the most prominent first.
    const StationOpenDecision d3 = stationOpenDecide({cand(1, 10.0), cand(2, 12.0), cand(3, 10.0)}, 10.0, 3, 20, 0.5);
    EXPECT_TRUE(d3.group);
    EXPECT_EQ(d3.held_at_bar, 3);
    EXPECT_EQ(d3.open, (std::vector<int>{2, 1, 3}));
    EXPECT_TRUE(d3.refused.empty());
}

TEST(StationOpenDecide, TheScreensOwnBarIsNotUsed) {
    const StationOpenDecision d = stationOpenDecide({cand(1, 4.0), cand(2, 5.5), cand(3, 7.0), cand(4, 8.2),
                                                     cand(5, 9.0)}, 10.0, 3, 20, 0.5);
    EXPECT_EQ(d.held_at_bar, 0);
    EXPECT_FALSE(d.group);
    EXPECT_TRUE(d.open.empty());
}

TEST(StationOpenDecide, AStationInItsFirstSecondsIsSeenAndNotCounted) {
    // Two mature stations and a cold one at the bar: no group, nothing opened or refused.
    const StationOpenDecision two = stationOpenDecide({cand(1, 20.0), cand(2, 15.0, true, /*guarded=*/true),
                                                       cand(3, 11.0)}, 10.0, 3, 20, 0.5);
    EXPECT_FALSE(two.group);
    EXPECT_EQ(two.held_at_bar, 2);
    EXPECT_EQ(two.cold, 1);
    EXPECT_TRUE(two.open.empty());
    EXPECT_TRUE(two.refused.empty());
    // Three cold stations at any statistic make no group.
    const StationOpenDecision cold = stationOpenDecide({cand(1, 12620.0, true, true), cand(2, 900.0, true, true),
                                                        cand(3, 105.0, true, true)}, 10.0, 3, 20, 0.5);
    EXPECT_FALSE(cold.group);
    EXPECT_EQ(cold.held_at_bar, 0);
    EXPECT_EQ(cold.cold, 3);
    EXPECT_TRUE(cold.open.empty());
    // Three mature stations make the group; the cold one beside them is refused (guard).
    const StationOpenDecision d = stationOpenDecide({cand(1, 20.0), cand(2, 15.0, true, /*guarded=*/true),
                                                     cand(3, 11.0), cand(4, 10.5)}, 10.0, 3, 20, 0.5);
    EXPECT_TRUE(d.group);
    EXPECT_EQ(d.held_at_bar, 3);
    EXPECT_EQ(d.cold, 1);
    EXPECT_EQ(d.open, (std::vector<int>{1, 3, 4}));
    ASSERT_EQ(d.refused.size(), 1u);
    EXPECT_EQ(d.refused[0].first, 2);
    EXPECT_EQ(d.refused[0].second, StationOpenRefusal::Guard);
}

TEST(StationOpenDecide, TheFrameFloorKeepsItsShareAndOpensTheMostProminent) {
    EXPECT_EQ(stationOpenFrameBudget(0, 0.5), 0);
    EXPECT_EQ(stationOpenFrameBudget(1, 0.5), 0);
    EXPECT_EQ(stationOpenFrameBudget(4, 0.5), 2);
    EXPECT_EQ(stationOpenFrameBudget(5, 0.5), 2);
    EXPECT_EQ(stationOpenFrameBudget(6, 0.5), 3);
    // Four in the frame at the bar, a frame of 5: two may leave.
    const StationOpenDecision d = stationOpenDecide({cand(1, 11.0), cand(2, 30.0), cand(3, 14.0), cand(4, 20.0)},
                                                    10.0, 3, 5, 0.5);
    EXPECT_EQ(d.open, (std::vector<int>{2, 4}));
    ASSERT_EQ(d.refused.size(), 2u);
    EXPECT_EQ(d.refused[0].first, 3);
    EXPECT_EQ(d.refused[0].second, StationOpenRefusal::FrameFloor);
    EXPECT_EQ(d.refused[1].first, 1);
    // A station out of the frame set takes nothing from the budget.
    const StationOpenDecision d2 = stationOpenDecide({cand(1, 11.0, /*in_frame=*/false), cand(2, 30.0), cand(3, 14.0),
                                                      cand(4, 20.0)}, 10.0, 3, 5, 0.5);
    EXPECT_EQ(d2.open, (std::vector<int>{2, 4, 1}));
}

TEST(StationOpenDecide, AnOpenStationIsNotOpenedAgainNorCounted) {
    // Two held and one open at the bar: no group (the open one is not counted).
    const StationOpenDecision d = stationOpenDecide({cand(1, 20.0), cand(2, 15.0), cand(3, 25.0, true, false, true)},
                                                    10.0, 3, 20, 0.5);
    EXPECT_EQ(d.held_at_bar, 2);
    EXPECT_FALSE(d.group);
    // Three held and one open: the group stands, the open one is refused.
    const StationOpenDecision d3 = stationOpenDecide({cand(1, 20.0), cand(2, 15.0), cand(4, 12.0),
                                                      cand(3, 25.0, true, false, true)}, 10.0, 3, 20, 0.5);
    EXPECT_TRUE(d3.group);
    EXPECT_EQ(d3.open, (std::vector<int>{1, 2, 4}));
    ASSERT_EQ(d3.refused.size(), 1u);
    EXPECT_EQ(d3.refused[0].second, StationOpenRefusal::AlreadyOpen);
    // Route B (a group of one): a held station beside an open one is opened; the open one alone opens nothing.
    const StationOpenDecision b = stationOpenDecide({cand(5, 12.0), cand(3, 25.0, true, false, true)}, 10.0, 0, 20,
                                                    0.5);
    EXPECT_TRUE(b.group);
    EXPECT_EQ(b.open, (std::vector<int>{5}));
    const StationOpenDecision b0 = stationOpenDecide({cand(3, 25.0, true, false, true)}, 10.0, 0, 20, 0.5);
    EXPECT_FALSE(b0.group);
    EXPECT_TRUE(b0.open.empty());
    EXPECT_TRUE(b0.refused.empty());
    // Route B's bar.
    const StationOpenDecision b1 = stationOpenDecide({cand(5, 9.9)}, 10.0, 0, 20, 0.5);
    EXPECT_FALSE(b1.group);
}

TEST(StationOpenDecide, RouteBsWindowIsAsEpochAndTheNextOnes) {
    StationOpenState s;
    EXPECT_FALSE(s.screenOnDemand(0));
    s.b_first_ep = 10;
    s.b_last_ep = 12;
    EXPECT_FALSE(s.screenOnDemand(9));
    EXPECT_TRUE(s.screenOnDemand(10));
    EXPECT_TRUE(s.screenOnDemand(12));
    EXPECT_FALSE(s.screenOnDemand(13));
}

// ===========================================================================================
// The rejoin
// ===========================================================================================

TEST(StationOpenRejoin, SixEarlierWindowEndsWithinTheTolerance) {
    const std::array<double, 3> now{0.300, -0.120, 0.050};
    const std::array<double, 3> sig{0.0004, 0.0004, 0.0012};
    std::vector<std::array<double, 3>> marks(5, now);
    EXPECT_FALSE(stationOpenRejoinStable(marks, now, sig, 3));   // five: not yet
    marks.push_back({0.3009, -0.1191, 0.0511});                  // within 1 mm (east, north) and sigma (up)
    EXPECT_TRUE(stationOpenRejoinStable(marks, now, sig, 3));
    marks.back()[0] = 0.3011;                                    // 1.1 mm off on east
    EXPECT_FALSE(stationOpenRejoinStable(marks, now, sig, 3));
    marks.back()[0] = 0.300;
    marks.back()[2] = 0.0525;                                    // 2.5 mm off on up, over its sigma
    EXPECT_FALSE(stationOpenRejoinStable(marks, now, sig, 3));
    EXPECT_TRUE(stationOpenRejoinStable(marks, now, sig, 2));    // up not estimated
    // Only the six most recent count.
    std::vector<std::array<double, 3>> seven(1, std::array<double, 3>{0.0, 0.0, 0.0});
    for (int k = 0; k < 6; ++k) seven.push_back(now);
    EXPECT_TRUE(stationOpenRejoinStable(seven, now, sig, 3));
}

// ===========================================================================================
// Route C's restart
// ===========================================================================================

namespace {

/// A station's parameter set with the phase arcs @p arcs ("G05_L1C" form) after its coordinates.
StationParams arcsSet(const std::vector<std::pair<std::string, std::string>>& arcs) {
    StationParams set = positionSet(kEcef[0]);
    for (const auto& [sat, obs] : arcs) {
        LocalSlot p;
        p.ref = ambiguityRef(*SatId::parse(sat), *SignalId::fromObsCode(System::GPS, obs));
        EXPECT_TRUE(addParam(set, p));
    }
    return set;
}

}  // namespace

TEST(StationOpenRestart, EveryArcEntersTheLatchUnderItsOwnCause) {
    StationParams set = arcsSet({{"G05", "L1C"}, {"G05", "L2W"}, {"G12", "L1C"}});
    ASSERT_EQ(set.amb.size(), 3u);
    std::set<std::pair<int, std::string>> funnel;
    RelevelEpochState relevel;
    relevel.free_cause[{2, "G05_L1C"}] = RelevelEpochState::kCauseMw;   // already latched by a detector
    std::map<net::ArcTuple, RelevelPend> pend;
    pend[net::ArcTuple{2, "G05", "L1C|L2W"}] = RelevelPend{};
    pend[net::ArcTuple{1, "G05", "L1C|L2W"}] = RelevelPend{};
    const int n = passAStationOpenLatch(2, set, /*carry_invariant=*/true, /*carry_warm=*/true, funnel, &relevel, &pend);
    EXPECT_EQ(n, 3);
    for (const char* k : {"G05_L1C", "G05_L2W", "G12_L1C"}) {
        EXPECT_TRUE(relevel.free_ambs.count({2, k})) << k;
        EXPECT_TRUE(relevel.free_cause.at({2, k}) & RelevelEpochState::kCauseStationOpen) << k;
        EXPECT_TRUE(funnel.count({2, k})) << k;
        EXPECT_TRUE(pendingReseed(set, std::string(k))) << k;
    }
    EXPECT_EQ(relevel.free_cause.at({2, "G05_L1C"}),
              RelevelEpochState::kCauseMw | RelevelEpochState::kCauseStationOpen);   // the detector's bit kept
    EXPECT_EQ(pend.size(), 1u);                  // the station's pend voided
    EXPECT_TRUE(pend.count(net::ArcTuple{1, "G05", "L1C|L2W"}));   // another station's kept
    EXPECT_EQ(static_cast<int>(RelevelEpochState::kCauseStationOpen), 256);
}

TEST(StationOpenRestart, ACarryNotWarmFeedsTheFunnelOnly) {
    StationParams set = arcsSet({{"G05", "L1C"}});
    std::set<std::pair<int, std::string>> funnel;
    RelevelEpochState relevel;
    std::map<net::ArcTuple, RelevelPend> pend;
    pend[net::ArcTuple{0, "G05", "L1C|L2W"}] = RelevelPend{};
    EXPECT_EQ(passAStationOpenLatch(0, set, true, /*carry_warm=*/false, funnel, &relevel, &pend), 1);
    EXPECT_TRUE(funnel.count({0, "G05_L1C"}));
    EXPECT_TRUE(relevel.free_ambs.empty());
    EXPECT_FALSE(pendingReseed(set, std::string("G05_L1C")));
    EXPECT_EQ(pend.size(), 1u);
    // The latch off (nullptr): marked for its re-seed, not latched.
    std::set<std::pair<int, std::string>> funnel2;
    EXPECT_EQ(passAStationOpenLatch(0, set, false, true, funnel2, nullptr, nullptr), 1);
    EXPECT_TRUE(funnel2.empty());
    EXPECT_TRUE(pendingReseed(set, std::string("G05_L1C")));
}

// ===========================================================================================
// The limit and the verdict's shield
// ===========================================================================================

TEST(StationOpenLimit, AnOpeningNotSettledInTwoHoursIsClosedAndCountedApart) {
    OpenBench b("limit", responseOn);
    b.carries();
    net::StationPositionOpening rec;
    rec.open_s = b.now_s - 7200.0 + kEpochS;
    rec.sigma_h_m = kOpenH;
    rec.sigma_u_m = kOpenU;
    rec.route = 'C';
    b.pos(0)->opening = rec;
    networkStationOpenAfterSolve(b.fx->run(), b.fx->ep());
    EXPECT_LT(b.pos(0)->opening->joined_s, 0.0);   // 1 h 59 min 30 s: it stands
    EXPECT_EQ(b.fx->ctx().carry.station_open.counters.closed_limit, 0);
    b.epoch(kTow0 + kEpochS);
    networkStationOpenAfterSolve(b.fx->run(), b.fx->ep());
    const net::StationPositionOpening& o = *b.pos(0)->opening;
    EXPECT_EQ(o.joined_s, b.now_s);
    EXPECT_TRUE(o.closed_by_limit);
    EXPECT_EQ(o.joined_enu[0], 0.011);   // about the offsets carried at the close
    EXPECT_EQ(o.joined_enu[1], -0.007);
    EXPECT_EQ(o.joined_sigma_enu[0], std::sqrt(2e-6));   // with their stated sigmas
    EXPECT_EQ(o.joined_sigma_enu[1], std::sqrt(3e-6));
    EXPECT_EQ(o.joined_sigma_enu[2], 0.0);               // up is not carried
    EXPECT_EQ(b.fx->ctx().carry.station_open.counters.closed_limit, 1);
    EXPECT_EQ(b.fx->ctx().carry.station_open.counters.rejoined, 0);
    // Closed: the station is in the frame set again.
    EXPECT_FALSE(stationPositionIsOpen(b.fx->ctx().knobs, b.pos(0), "AAAA", b.now_s));
}

// After an opening the pull is read about the point of its end until five stated sigmas are within the floor of moved.
TEST(StationOpenOrigin, AnAxisMovesOnOnceWhenItIsKnownWellEnough) {
    OpenBench b("origin", responseOn);
    const NetworkKnobs& k = b.fx->ctx().knobs;
    const double now = b.now_s;
    net::StationPositionCarry pc;
    const auto epoch = [&](const std::array<double, 3>& enu, const std::array<double, 3>& sigma) {   // one harvest, one step
        for (std::size_t a = 0; a < 3; ++a) pc.enu[a] = carriedAxis(enu[a], sigma[a] * sigma[a], now, nullptr, -1);
        stationOpenOriginStep(pc, stationPositionPull(k, &pc, "AAAA", now, now));
    };
    pc.opening = net::StationPositionOpening{};
    pc.opening->open_s   = now - 7200.0;
    pc.opening->joined_s = now - 3600.0;
    const std::array<double, 3> at_end{0.0216, -0.0505, -0.0316};
    pc.opening->joined_enu       = at_end;
    pc.opening->joined_sigma_enu = {0.0181, 0.0349, 0.0555};
    epoch({0.010, -0.020, 0.005}, {0.0041, 0.0100, 0.0300});
    EXPECT_EQ(pc.opening->joined_enu, at_end);
    // East under 4 mm: read about its own estimate from here on, the others not yet.
    epoch({0.002, -0.010, 0.005}, {0.0039, 0.0090, 0.0200});
    EXPECT_EQ(pc.opening->joined_enu[0], 0.002);
    EXPECT_NEAR(pc.opening->joined_sigma_enu[0], 0.0039, 1e-15);
    EXPECT_EQ(pc.opening->joined_enu[1], -0.0505);
    EXPECT_EQ(pc.opening->joined_enu[2], -0.0316);
    // Once: east stays where it was put, north and up follow when they are known.
    epoch({0.004, 0.001, 0.003}, {0.0015, 0.0030, 0.0070});
    EXPECT_EQ(pc.opening->joined_enu, (std::array<double, 3>{0.002, 0.001, 0.003}));
    // From there the station is seen moving as before any opening.
    for (std::size_t a = 0; a < 3; ++a) pc.enu[a]->value_abs += a == 0 ? 0.030 : 0.0;
    EXPECT_GT(stationPositionPull(k, &pc, "AAAA", now, now).pull, 5.0);
    // Without an opening, and at an epoch without a harvest, nothing is done.
    pc.opening->joined_enu       = at_end;
    pc.opening->joined_sigma_enu = {0.0181, 0.0349, 0.0555};
    stationOpenOriginStep(pc, stationPositionPull(k, &pc, "AAAA", now + kEpochS, now + kEpochS));
    EXPECT_EQ(pc.opening->joined_enu, at_end);
    pc.opening.reset();
    stationOpenOriginStep(pc, stationPositionPull(k, &pc, "AAAA", now, now));
    EXPECT_FALSE(pc.opening.has_value());
}

// A real jump of 12 cm just before the axis is known to 4 mm: the point stays, so that the verdict can name the station.
TEST(StationOpenOrigin, NoAxisMovesOnWhileThePullIsOverItsBar) {
    OpenBench b("origin_guard", responseOn);
    const NetworkKnobs& k = b.fx->ctx().knobs;
    const double now = b.now_s;
    net::StationPositionCarry pc;
    pc.opening = net::StationPositionOpening{};
    pc.opening->open_s           = now - 7200.0;
    pc.opening->joined_s         = now - 1500.0;
    pc.opening->joined_enu       = {0.010, 0.0, 0.0};
    pc.opening->joined_sigma_enu = {0.020, 0.0030, 0.0070};
    const auto step = [&](double east) {
        pc.enu[0] = carriedAxis(east, 0.0035 * 0.0035, now, nullptr, -1);
        pc.enu[1] = carriedAxis(0.0, 0.0030 * 0.0030, now, nullptr, -1);
        pc.enu[2] = carriedAxis(0.0, 0.0070 * 0.0070, now, nullptr, -1);
        const StationPositionPull p = stationPositionPull(k, &pc, "AAAA", now, now);
        stationOpenOriginStep(pc, p);
        return p.pull;
    };
    EXPECT_GT(step(0.130), 5.0);
    EXPECT_EQ(pc.opening->joined_enu[0], 0.010);
    EXPECT_GT(step(0.130), 5.0);   // the next epoch reads it still
    // 5 cm is within what the rejoin's own sigma allows: convergence, and the point moves on.
    EXPECT_LT(step(0.060), 5.0);
    EXPECT_EQ(pc.opening->joined_enu[0], 0.060);
}

TEST(StationOpenLimit, TheGuardTheLimitAndTheShieldCountAcrossTheWeekRoll) {
    OpenBench b("week_roll", responseOn);
    // Saturday 22:00:00: station AAAA opened by route C.
    b.epochAt(kWeek, 597600.0);
    b.carries();
    net::StationPositionOpening rec;
    rec.open_s = b.now_s;
    rec.sigma_h_m = kOpenH;
    rec.sigma_u_m = kOpenU;
    rec.route = 'C';
    b.pos(0)->opening = rec;
    // Every station's first position at Saturday 23:55:00, 5 minutes before the roll.
    for (int i = 0; i < 3; ++i)
        net::put(b.fx->ctx().entities.stations, StationId{i}, &net::StationState::pos).first_s =
            TimeUtils::continuousGpsSeconds(GnssTime{kWeek, 604500.0});
    // Saturday 23:59:30, 7,170 s after the opening: it stands.
    b.epochAt(kWeek, 604800.0 - kEpochS);
    networkStationOpenAfterSolve(b.fx->run(), b.fx->ep());
    EXPECT_LT(b.pos(0)->opening->joined_s, 0.0);
    // Sunday 00:00:00, 7,200 s: closed at its limit.  The three stations are 300 s from their first position: in their
    // guard, seen and not counted.
    b.epochAt(kWeek + 1, 0.0);
    networkStationOpenAfterSolve(b.fx->run(), b.fx->ep());
    EXPECT_EQ(b.pos(0)->opening->joined_s, b.now_s);
    EXPECT_TRUE(b.pos(0)->opening->closed_by_limit);
    const std::map<int, double> prom{{0, 20.0}, {1, 15.0}, {2, 12.0}};
    const StationOpenDecision cold = networkStationOpenRouteA(b.fx->run(), b.fx->ep(), prom);
    EXPECT_EQ(cold.cold, 3);
    EXPECT_EQ(cold.held_at_bar, 0);
    EXPECT_FALSE(cold.group);
    // Sunday 00:05:00, 600 s: past the guard, the three make a group.
    b.epochAt(kWeek + 1, 300.0);
    const StationOpenDecision warm = networkStationOpenRouteA(b.fx->run(), b.fx->ep(), prom);
    EXPECT_EQ(warm.cold, 0);
    EXPECT_EQ(warm.held_at_bar, 3);
    EXPECT_TRUE(warm.group);
    // The shield: an hour from the opening's start, whatever its state.  The opening of Saturday 22:00:00 shielded
    // its station to 23:00:00, its close at the limit adds nothing.
    const NetworkKnobs& k = b.fx->ctx().knobs;
    EXPECT_TRUE(stationOpenShields(k, b.pos(0), TimeUtils::continuousGpsSeconds(GnssTime{kWeek, 601170.0})));
    EXPECT_FALSE(stationOpenShields(k, b.pos(0), TimeUtils::continuousGpsSeconds(GnssTime{kWeek, 601200.0})));
    EXPECT_FALSE(stationOpenShields(k, b.pos(0), TimeUtils::continuousGpsSeconds(GnssTime{kWeek + 1, 30.0})));
    // One opened Saturday 23:40:00 shields to Sunday 00:40:00, across the roll.
    b.pos(1)->opening = rec;
    b.pos(1)->opening->open_s = TimeUtils::continuousGpsSeconds(GnssTime{kWeek, 603600.0});
    EXPECT_TRUE(stationOpenShields(k, b.pos(1), TimeUtils::continuousGpsSeconds(GnssTime{kWeek + 1, 2370.0})));
    EXPECT_FALSE(stationOpenShields(k, b.pos(1), TimeUtils::continuousGpsSeconds(GnssTime{kWeek + 1, 2400.0})));
}

TEST(StationOpenShield, TheVerdictLeavesAnOpenedStationAloneForAnHourFromItsStart) {
    OpenBench b("shield", responseOn);
    b.carries();
    const NetworkKnobs& k = b.fx->ctx().knobs;
    EXPECT_FALSE(stationOpenShields(k, nullptr, b.now_s));
    EXPECT_FALSE(stationOpenShields(k, b.pos(0), b.now_s));   // no opening
    net::StationPositionOpening rec;
    rec.open_s = b.now_s + 1e-3;   // written by route B or C at this epoch, taking effect at the next
    rec.sigma_h_m = kOpenH;
    rec.sigma_u_m = kOpenU;
    b.pos(0)->opening = rec;
    EXPECT_TRUE(stationOpenShields(k, b.pos(0), b.now_s));
    EXPECT_TRUE(stationOpenShields(k, b.pos(0), b.now_s + 3570.0));
    EXPECT_TRUE(stationOpenShields(k, b.pos(0), b.now_s + 3600.0));    // 3,599.999 s from the opening's start
    EXPECT_FALSE(stationOpenShields(k, b.pos(0), b.now_s + 3630.0));
    EXPECT_FALSE(stationOpenShields(k, b.pos(0), b.now_s + 5400.0));   // the opening stands: no shield
    // Whatever its state: a rejoin inside the hour does not end the shield, nor lengthen it.
    b.pos(0)->opening->joined_s = b.now_s + 2400.0;
    EXPECT_TRUE(stationOpenShields(k, b.pos(0), b.now_s + 3000.0));
    EXPECT_FALSE(stationOpenShields(k, b.pos(0), b.now_s + 3630.0));
    // Closed by the limit, the same.
    b.pos(0)->opening->joined_s = -1.0;
    b.pos(0)->opening->closed_by_limit = true;
    EXPECT_TRUE(stationOpenShields(k, b.pos(0), b.now_s + 3570.0));
    // Closed by a plant: none.
    b.pos(0)->opening->closed_by_plant = true;
    EXPECT_FALSE(stationOpenShields(k, b.pos(0), b.now_s + 60.0));
    // An opening written for a later epoch shields nothing yet.
    b.pos(1)->opening = rec;
    b.pos(1)->opening->open_s = b.now_s + 600.0;
    EXPECT_FALSE(stationOpenShields(k, b.pos(1), b.now_s));
}

namespace {

/// The verdict's bench: the response and the verdict on, with @p plants.
Edit verdictOn(const std::vector<std::string>& plants) {
    return [plants](nlohmann::json& j) {
        responseOn(j);
        j["network"]["station_verdict"] = true;
        if (!plants.empty()) j["network"]["station_verdict_plant"] = plants;
    };
}

/// AAAA's opening by the response from @p open_s.
void openAAAA(OpenBench& b, double open_s) {
    net::StationPositionOpening rec;
    rec.open_s = open_s;
    rec.sigma_h_m = kOpenH;
    rec.sigma_u_m = kOpenU;
    rec.route = 'C';
    b.pos(0)->opening = rec;
}

}  // namespace

TEST(StationOpenShield, RuleFsOutIsWithheldAndTheStationStaysSuspect) {
    // A suspect station read past its guard, named again and over t at this epoch: rule F takes it out.
    net::StationVerdictRecord base;
    base.state = net::StationVerdictState::Suspect;
    base.calibrated = true;
    base.first_swept_s = nowOf(kTow0) - 3600.0;
    base.suspect_since_s = nowOf(kTow0) - 600.0;
    base.last_named_s = nowOf(kTow0) - 30.0;
    StationVerdictInput in;
    in.now_s = nowOf(kTow0);
    in.prominence = 55.0;
    in.swept = true;
    in.calibrated = true;
    in.t = 6.5;
    net::StationVerdictRecord r = base;
    StationVerdictEdges e = stationVerdictStep(r, in);
    EXPECT_TRUE(e.out);
    EXPECT_TRUE(r.state == net::StationVerdictState::Out);
    // Shielded: the out is withheld, the station stays suspect (its bar on the datum roles goes on), the naming read.
    r = base;
    in.out_withheld = true;
    e = stationVerdictStep(r, in);
    EXPECT_FALSE(e.out);
    EXPECT_TRUE(e.out_withheld);
    EXPECT_TRUE(e.named);
    EXPECT_TRUE(r.state == net::StationVerdictState::Suspect);
    EXPECT_EQ(r.last_named_s, nowOf(kTow0));
    EXPECT_EQ(r.out_edges, 0);
    // A plant goes through the shield.
    r = base;
    in.planted = true;
    e = stationVerdictStep(r, in);
    EXPECT_TRUE(e.out);
    EXPECT_TRUE(r.planted);
    EXPECT_TRUE(r.state == net::StationVerdictState::Out);
}

TEST(StationOpenShield, AShieldedSuspectStationStaysSuspectItsShieldCountedOnce) {
    OpenBench b("shield_verdict", verdictOn({}));
    b.carries();
    openAAAA(b, b.now_s);
    net::StationTable& sta = b.fx->ctx().entities.stations;
    net::StationVerdictRecord& v0 = net::put(sta, StationId{0}, &net::StationState::verdict);
    v0.state = net::StationVerdictState::Suspect;
    v0.suspect_since_s = nowOf(kTow0) - 600.0;
    v0.last_named_s = nowOf(kTow0) - 30.0;
    const StationVerdictCounters& c = b.fx->ctx().counters;
    networkStationVerdict(b.fx->run(), b.fx->ep());
    const net::StationVerdictRecord* r0 = net::get(sta, StationId{0}, &net::StationState::verdict);
    ASSERT_NE(r0, nullptr);
    EXPECT_TRUE(r0->state == net::StationVerdictState::Suspect);   // not cleared by the shield
    EXPECT_EQ(r0->suspect_since_s, nowOf(kTow0) - 600.0);
    EXPECT_TRUE(r0->open_shielded);
    EXPECT_EQ(c.sv_open_shield_starts, 1);
    EXPECT_EQ(c.sv_open_shielded, 1);   // station AAAA only
    // The next epoch: still shielded, no second start.
    b.epoch(kTow0 + kEpochS);
    networkStationVerdict(b.fx->run(), b.fx->ep());
    EXPECT_EQ(c.sv_open_shield_starts, 1);
    EXPECT_EQ(c.sv_open_shielded, 2);
    // The opening ends at this epoch; the shield goes on to an hour from the opening's start, then is gone.
    b.pos(0)->opening->joined_s = b.now_s;
    b.epoch(kTow0 + 3570.0);
    networkStationVerdict(b.fx->run(), b.fx->ep());
    EXPECT_EQ(c.sv_open_shielded, 3);
    b.epoch(kTow0 + 3600.0);
    networkStationVerdict(b.fx->run(), b.fx->ep());
    EXPECT_EQ(c.sv_open_shielded, 3);
    EXPECT_FALSE(net::get(sta, StationId{0}, &net::StationState::verdict)->open_shielded);
    EXPECT_EQ(c.sv_open_withheld_f + c.sv_open_withheld_k + c.sv_open_withheld_p, 0);   // nothing named
}

TEST(StationOpenShield, ThePlantOutranksTheShieldAndClosesTheOpening) {
    OpenBench b("shield_plant", verdictOn({"AAAA@" + std::to_string(kTow0 + kEpochS)}));
    b.carries();
    openAAAA(b, b.now_s);
    const StationVerdictCounters& c = b.fx->ctx().counters;
    networkStationVerdict(b.fx->run(), b.fx->ep());
    EXPECT_EQ(c.sv_open_plant_closed, 0);
    // The plant's epoch: out, the opening closed about the offsets carried, counted and shielding nothing after.
    b.epoch(kTow0 + kEpochS);
    networkStationVerdict(b.fx->run(), b.fx->ep());
    net::StationTable& sta = b.fx->ctx().entities.stations;
    EXPECT_TRUE(net::get(sta, StationId{0}, &net::StationState::verdict)->state == net::StationVerdictState::Out);
    EXPECT_EQ(c.sv_open_plant_closed, 1);
    const net::StationPositionOpening& o = *b.pos(0)->opening;
    EXPECT_TRUE(o.closed_by_plant);
    EXPECT_EQ(o.joined_s, b.now_s);
    EXPECT_EQ(o.joined_enu[0], 0.011);
    EXPECT_EQ(b.fx->ctx().carry.station_open.counters.closed_plant, 1);
    EXPECT_FALSE(stationOpenShields(b.fx->ctx().knobs, b.pos(0), b.now_s));
    EXPECT_FALSE(stationOpenShields(b.fx->ctx().knobs, b.pos(0), b.now_s + 600.0));
    EXPECT_EQ(b.fx->ctx().carry.station_open.counters.closed_verdict, 0);
    EXPECT_FALSE(o.closed_by_verdict);
    // A second plant's close finds nothing standing.
    EXPECT_FALSE(stationOpenCloseByVerdict(b.fx->run(), b.fx->ep().se.time, 0, b.now_s, /*planted=*/true));
    EXPECT_EQ(b.fx->ctx().carry.station_open.counters.closed_plant, 1);
}

// ===========================================================================================
// Route C's size test, and route B on the statistic alone
// ===========================================================================================

namespace {

/// One station's sweep: its t and the screen's offset estimate (east, north, up; m).
CongruenceHit hitOf(int s, double t, const Eigen::Vector3d& delta, bool reported = true, bool null_geom = false) {
    CongruenceHit h;
    h.station = s;
    h.t = t;
    h.solve.delta = delta;
    h.reported = reported;
    h.null_geom = null_geom;
    return h;
}

}  // namespace

TEST(StationOpenScreen, RouteCCountsPastTheHorizontalFloorAndOpensTheRestKept) {
    EXPECT_FALSE(stationOpenPastFloor(Eigen::Vector3d(0.020, 0.0, 0.0)));    // at the floor: not over it
    EXPECT_TRUE(stationOpenPastFloor(Eigen::Vector3d(0.015, 0.014, 0.0)));   // 2.05 cm across
    EXPECT_FALSE(stationOpenPastFloor(Eigen::Vector3d(0.0, 0.0, -0.30)));    // up only: never
    EXPECT_FALSE(stationOpenPastFloor(Eigen::Vector3d(0.0199, 0.0, 0.0395)));
    // Day 145 01:45 of the eight observed days (no move): three stations at 10 or more, each under the floor.
    const std::vector<CongruenceHit> day145 = {hitOf(0, 12.89, {0.0110, 0.0068, 0.0100}),
                                               hitOf(1, 11.62, {0.0090, 0.0060, 0.0154}),
                                               hitOf(2, 10.35, {0.0100, 0.0059, 0.0035})};
    std::set<int> past;
    const std::map<int, double> s145 = stationOpenScreenStats(day145, {}, past);
    EXPECT_EQ(s145.size(), 3u);
    EXPECT_TRUE(past.empty());
    std::vector<StationOpenCandidate> c145;
    for (const auto& [s, v] : s145) {
        StationOpenCandidate k = cand(s, v);
        k.counts = past.count(s) > 0;
        c145.push_back(k);
    }
    const StationOpenDecision d145 = stationOpenDecide(c145, 10.0, 3, 10, 0.5);
    EXPECT_FALSE(d145.group);
    EXPECT_EQ(d145.held_at_bar, 0);
    EXPECT_EQ(d145.rest, 3);
    EXPECT_TRUE(d145.open.empty());
    // A move.
    std::vector<CongruenceHit> hits = {
        hitOf(0, 12.0, {0.021, 0.0, 0.0}),       // past the floor
        hitOf(1, 12.0, {0.016, 0.0, 0.025}),     // at the bar under the floor (proof 8's S43 at 25 percent)
        hitOf(2, 15.0, {0.0, 0.025, -0.041}),    // past the floor
        hitOf(3, 8.0, {0.001, 0.0, 0.0}),        // under the bar and the floor
        hitOf(4, 20.0, {0.30, 0.10, 0.05}),      // route A's group: not read by route B
        hitOf(5, 30.0, {0.30, 0.10, 0.05}, true, /*null_geom=*/true),
        hitOf(6, 30.0, {0.30, 0.10, 0.05}, /*reported=*/false),
        hitOf(7, 9.0, {0.05, 0.0, 0.0}),         // past the floor, under the bar
        hitOf(8, 11.0, {0.0, 0.0, 0.08})};       // loud, up only: under the floor
    const auto decideC = [&](const std::vector<CongruenceHit>& h) {
        std::set<int> pf;
        const std::map<int, double> st = stationOpenScreenStats(h, {}, pf);
        std::vector<StationOpenCandidate> cs;
        for (const auto& [s, v] : st) {
            StationOpenCandidate k = cand(s, v);
            k.counts = pf.count(s) > 0;
            cs.push_back(k);
        }
        return stationOpenDecide(cs, 10.0, 3, 20, 0.5);
    };
    StationOpenDecision d = decideC(hits);
    EXPECT_TRUE(d.group);    // three past the floor at the bar: 0, 2 and 4
    EXPECT_EQ(d.held_at_bar, 3);
    EXPECT_EQ(d.rest, 2);    // 1 and 8
    EXPECT_EQ(d.open, (std::vector<int>{4, 2, 0, 1, 8}));   // the members first, then the rest, each by statistic
    hits[4] = hitOf(4, 20.0, {0.0, 0.0, 0.05});   // up only: now under the floor
    d = decideC(hits);
    EXPECT_FALSE(d.group);
    EXPECT_EQ(d.held_at_bar, 2);
    EXPECT_EQ(d.rest, 3);    // 1, 4 and 8
    EXPECT_TRUE(d.open.empty());
    hits.push_back(hitOf(9, 13.0, {0.0, -0.03, 0.0}));   // a third past the floor: the group stands
    d = decideC(hits);
    EXPECT_TRUE(d.group);
    EXPECT_EQ(d.held_at_bar, 3);
    EXPECT_EQ(d.rest, 3);
    EXPECT_EQ(d.open, (std::vector<int>{2, 9, 0, 4, 1, 8}));
    // Route B: the statistic alone, route A's group not read, one station suffices.
    std::set<int> pb;
    const std::map<int, double> sb = stationOpenScreenStats(hits, {4}, pb);
    EXPECT_EQ(sb.count(4), 0u);
    std::vector<StationOpenCandidate> cb;
    for (const auto& [s, v] : sb) cb.push_back(cand(s, v));   // every one counts
    const StationOpenDecision db = stationOpenDecide(cb, 10.0, 0, 20, 0.5);
    EXPECT_TRUE(db.group);
    EXPECT_EQ(db.open, (std::vector<int>{2, 9, 0, 1, 8}));
}

namespace {

/// Station AAAA suspect, past its guard, named by RAIM and over rule F's t at this epoch.
void ruleFAtAAAA(OpenBench& b) {
    net::StationVerdictRecord& v0 = net::put(b.fx->ctx().entities.stations, StationId{0}, &net::StationState::verdict);
    v0.state = net::StationVerdictState::Suspect;
    v0.calibrated = true;
    v0.first_swept_s = b.now_s - 3600.0;
    v0.suspect_since_s = b.now_s - 600.0;
    v0.last_named_s = b.now_s - 30.0;
    NetworkEpoch& e = b.fx->ep();
    e.solve.handoff.station_prominence = {{0, 55.0}};
    e.events.census.cg_hits = {hitOf(0, 6.5, {0.05, 0.0, 0.0})};
}

/// The bench's three stations in the frame set: CCCC carried like BBBB (carries() leaves it out, and with two in the
/// frame its floor lets one station open), every first carried position an hour back (past the response's guard).
void pastTheGuard(OpenBench& b) {
    for (int a = 0; a < 3; ++a) b.put(2, a, carriedAxis(0.001, 1e-6, b.now_s - kEpochS, nullptr, -1));
    for (int i = 0; i < 3; ++i)
        net::put(b.fx->ctx().entities.stations, StationId{i}, &net::StationState::pos).first_s = b.now_s - 3600.0;
}

}  // namespace

TEST(StationOpenShield, AfterTheHourARulesOutClosesTheOpeningCauseVerdict) {
    // Inside the hour: rule F's out is withheld, the station stays suspect, the opening stands.
    OpenBench in_hour("close_in_hour", verdictOn({}));
    in_hour.carries();
    openAAAA(in_hour, in_hour.now_s - 3570.0);
    ruleFAtAAAA(in_hour);
    networkStationVerdict(in_hour.fx->run(), in_hour.fx->ep());
    EXPECT_EQ(in_hour.fx->ctx().counters.sv_open_withheld_f, 1);
    EXPECT_TRUE(net::get(in_hour.fx->ctx().entities.stations, StationId{0}, &net::StationState::verdict)->state
                == net::StationVerdictState::Suspect);
    EXPECT_LT(in_hour.pos(0)->opening->joined_s, 0.0);
    EXPECT_EQ(in_hour.fx->ctx().carry.station_open.counters.closed_verdict, 0);
    // An hour from the opening's start: the verdict acts as on any other station, the out closes the opening.
    OpenBench b("close_after_hour", verdictOn({}));
    b.carries();
    openAAAA(b, b.now_s - 3600.0);
    ruleFAtAAAA(b);
    networkStationVerdict(b.fx->run(), b.fx->ep());
    const net::StationVerdictRecord* r0 = net::get(b.fx->ctx().entities.stations, StationId{0},
                                                   &net::StationState::verdict);
    EXPECT_TRUE(r0->state == net::StationVerdictState::Out);
    EXPECT_FALSE(r0->planted);
    EXPECT_EQ(b.fx->ctx().counters.sv_open_withheld_f, 0);
    const net::StationPositionOpening& o = *b.pos(0)->opening;
    EXPECT_EQ(o.joined_s, b.now_s);
    EXPECT_TRUE(o.closed_by_verdict);
    EXPECT_FALSE(o.closed_by_plant);
    EXPECT_FALSE(o.closed_by_limit);
    EXPECT_EQ(o.joined_enu[0], 0.011);   // about the offsets carried at the close
    const StationOpenCounters& c = b.fx->ctx().carry.station_open.counters;
    EXPECT_EQ(c.closed_verdict, 1);
    EXPECT_EQ(c.closed_plant, 0);
    EXPECT_EQ(b.fx->ctx().counters.sv_open_plant_closed, 0);
    // Closed: in the frame set again, and the verdict's close finds nothing standing after it.
    EXPECT_FALSE(stationPositionIsOpen(b.fx->ctx().knobs, b.pos(0), "AAAA", b.now_s));
    EXPECT_FALSE(stationOpenCloseByVerdict(b.fx->run(), b.fx->ep().se.time, 0, b.now_s, false));
    EXPECT_EQ(c.closed_verdict, 1);
}

TEST(StationOpenSinceSeam, RouteCsFormAndRouteBsEventReachTheOpening) {
    const auto routeC = [](const std::string& form) {
        return [form](nlohmann::json& j) {
            responseOn(j);
            j["network"]["station_open_group_min"] = 2;
            j["network"]["station_open_frame_floor"] = 0.1;
            if (!form.empty()) j["network"]["station_open_route_c_form"] = form;
        };
    };
    for (const std::string form : {"", "since_event"}) {
        const bool since = form == "since_event";
        OpenBench b("since_c" + form, routeC(form));
        b.carries();
        pastTheGuard(b);
        b.pos(0)->screen_under_s = b.now_s - 300.0;   // the last regular sweep read AAAA under the bar
        b.fx->ep().events.census.cg_hits = {hitOf(0, 20.0, {0.05, 0.0, 0.0}), hitOf(1, 15.0, {0.0, 0.03, 0.0}),
                                            hitOf(2, 4.0, {0.0, 0.0, 0.0})};
        networkStationOpenAfterSolve(b.fx->run(), b.fx->ep());
        const StationOpenCounters& c = b.fx->ctx().carry.station_open.counters;
        ASSERT_TRUE(b.pos(0)->opening.has_value()) << form;
        ASSERT_TRUE(b.pos(1)->opening.has_value()) << form;
        EXPECT_FALSE(b.pos(2)->opening.has_value()) << form;
        for (int i = 0; i < 2; ++i) {
            const net::StationPositionOpening& o = *b.pos(i)->opening;
            EXPECT_EQ(o.route, 'C');
            EXPECT_EQ(o.restart, !since) << form << i;
            EXPECT_EQ(o.since_event, since) << form << i;
        }
        // AAAA's event: just after its last sweep under the bar.  BBBB's, never read under it: 300 s back.
        EXPECT_DOUBLE_EQ(b.pos(0)->opening->event_s, b.now_s - 300.0 + 1e-3);
        EXPECT_EQ(b.pos(1)->opening->event_s, b.now_s - 300.0);
        EXPECT_EQ(b.pos(2)->screen_under_s, b.now_s);   // read under the bar at this sweep
        EXPECT_EQ(b.pos(0)->screen_under_s, b.now_s - 300.0);   // at the bar: unchanged
        EXPECT_EQ(c.opened_c, since ? 0 : 2);
        EXPECT_EQ(c.opened_c_since, since ? 2 : 0);
        EXPECT_EQ(c.since_openings, since ? 2 : 0);
        EXPECT_EQ(c.since_holds, 0);
        EXPECT_EQ(c.refused_floor, 0);
    }
    // Route B: the event is route A's epoch, whatever the form; the rule is unconditional.
    OpenBench b("since_b", responseOn);
    b.carries();
    pastTheGuard(b);
    StationOpenDecision a;
    a.open = {0};
    a.held_at_bar = 3;
    networkStationOpenRouteALanded(b.fx->run(), b.fx->ep(), a, {{0, 25.0}});
    StationOpenState& sos = b.fx->ctx().carry.station_open;
    const double a_epoch = b.now_s;
    EXPECT_EQ(sos.a_event_s, a_epoch);
    EXPECT_EQ(b.pos(0)->opening->event_s, -1.0);   // route A: nothing to do
    EXPECT_FALSE(b.pos(0)->opening->since_event);
    b.fx->ep().events.census.cg_hits = {hitOf(1, 12.0, {0.0, 0.0, 0.004})};   // the statistic alone
    networkStationOpenAfterSolve(b.fx->run(), b.fx->ep());
    ASSERT_TRUE(b.pos(1)->opening.has_value());
    EXPECT_EQ(b.pos(1)->opening->route, 'B');
    EXPECT_TRUE(b.pos(1)->opening->since_event);
    EXPECT_FALSE(b.pos(1)->opening->restart);
    EXPECT_EQ(b.pos(1)->opening->event_s, a_epoch);
    EXPECT_EQ(sos.counters.since_openings, 1);
}

TEST(StationOpenShield, OffOrPlantedShieldsNothing) {
    OpenBench off("shield_off", [](nlohmann::json&) {});
    off.carries();
    net::StationPositionOpening rec;
    rec.open_s = off.now_s;
    off.pos(0)->opening = rec;
    EXPECT_FALSE(stationOpenShields(off.fx->ctx().knobs, off.pos(0), off.now_s));
    // A planted opening (by configuration) is not a record of the response.
    OpenBench planted("shield_planted", plantedAt(kTow0));
    planted.carries();
    EXPECT_FALSE(planted.pos(0)->opening.has_value());
    EXPECT_FALSE(stationOpenShields(planted.fx->ctx().knobs, planted.pos(0), planted.now_s));
}

// ===========================================================================================
// L1 to L3: the loader
// ===========================================================================================

TEST(StationOpenLoader, DefaultsAreOffAtTheStatedValues) {
    GnssConfig cfg;
    ASSERT_TRUE(loadOpen([](nlohmann::json&) {}, cfg, "l1_defaults"));
    const std::shared_ptr<const NetworkStationOpenConfig>& so = cfg.getNetworkConfig().station_open;
    ASSERT_NE(so, nullptr);
    EXPECT_FALSE(so->response);
    EXPECT_EQ(so->group_min, 3);
    EXPECT_EQ(so->prominence_bar, 10.0);
    EXPECT_EQ(so->screen_bar, 10.0);
    EXPECT_EQ(so->route_b_epochs, 3);
    EXPECT_EQ(so->sigma_h_m, 0.20);
    EXPECT_EQ(so->sigma_u_m, 0.20);
    EXPECT_EQ(so->frame_floor, 0.5);
    EXPECT_FALSE(so->route_c_since_event);   // "restart"
    EXPECT_FALSE(NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig()).station_open);
}

TEST(StationOpenLoader, OnTheKnobsFollow) {
    GnssConfig cfg;
    ASSERT_TRUE(loadOpen([](nlohmann::json& j) {
        responseOn(j);
        j["network"]["station_open_group_min"] = 4;
        j["network"]["station_open_screen_bar"] = 12.5;
        j["network"]["station_open_route_b_epochs"] = 2;
        j["network"]["station_open_sigma_h_m"] = 0.5;
        j["network"]["station_open_route_c_form"] = "since_event";
    }, cfg, "l1_on"));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    EXPECT_TRUE(k.station_open);
    EXPECT_EQ(k.open_group_min, 4);
    EXPECT_EQ(k.open_prom_bar, 10.0);
    EXPECT_EQ(k.open_screen_bar, 12.5);
    EXPECT_EQ(k.open_b_epochs, 2);
    EXPECT_EQ(k.open_sigma_h_m, 0.5);
    EXPECT_EQ(k.open_sigma_u_m, 0.20);
    EXPECT_EQ(k.open_frame_floor, 0.5);
    EXPECT_TRUE(k.open_c_since_event);
}

TEST(StationOpenLoader, RefusedWithoutItsParts) {
    GnssConfig a, b, c;
    EXPECT_FALSE(loadOpen([](nlohmann::json& j) {
        responseOn(j);
        j["network"]["station_position_prior"] = false;
    }, a, "l2_prior"));
    EXPECT_FALSE(loadOpen([](nlohmann::json& j) {
        responseOn(j);
        j["network"]["raim_within_epoch"] = false;
        j["network"]["raim_withhold_sigma0"] = 0.0;   // each of these two arms the in-epoch tier again
        j["network"]["raim_we_code_iono"] = false;
    }, b, "l2_within"));
    EXPECT_FALSE(loadOpen([](nlohmann::json& j) {
        responseOn(j);
        j["network"]["congruence_screen"] = false;
    }, c, "l2_screen"));
}

TEST(StationOpenLoader, RefusedValues) {
    const auto refused = [](const std::string& tag, const std::string& key, const nlohmann::json& v) {
        GnssConfig cfg;
        return !loadOpen([&](nlohmann::json& j) {
            responseOn(j);
            j["network"][key] = v;
        }, cfg, tag);
    };
    EXPECT_TRUE(refused("l3_group1", "station_open_group_min", 1));
    EXPECT_TRUE(refused("l3_prom0", "station_open_prominence_bar", 0.0));
    EXPECT_TRUE(refused("l3_screen_neg", "station_open_screen_bar", -1.0));
    EXPECT_TRUE(refused("l3_b0", "station_open_route_b_epochs", 0));
    EXPECT_TRUE(refused("l3_floor0", "station_open_frame_floor", 0.0));
    EXPECT_TRUE(refused("l3_floor1", "station_open_frame_floor", 1.0));
    EXPECT_TRUE(refused("l3_sigh0", "station_open_sigma_h_m", 0.0));
    EXPECT_TRUE(refused("l3_sigu0", "station_open_sigma_u_m", 0.0));   // up is carried by the prior of these cases
    EXPECT_TRUE(refused("l3_form", "station_open_route_c_form", "both"));
    GnssConfig ok;
    EXPECT_TRUE(loadOpen([](nlohmann::json& j) {
        responseOn(j);
        j["network"]["station_open_group_min"] = 2;
        j["network"]["station_open_route_b_epochs"] = 1;
        j["network"]["station_open_route_c_form"] = "restart";
    }, ok, "l3_ok"));
}
