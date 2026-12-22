/**
 * @file test_network_station_position_return.cpp
 * @brief The re-coupling edges of the station position prior (network.station_position_prior):
 *        the return of a station from a data gap and the re-birth at the station verdict's return
 *        (network/carry/StationPositionPrior.hpp).
 *
 * Cases:
 *  - The return test is the frame set's test: an axis whose carry missed the network's last
 *    harvest of a position returns.
 *  - A returning axis is not pushed into the station's block; it enters as the return row, at the
 *    offset it had and at most at the birth sigma (capped when its carried variance is wider).
 *  - The event of a station absent for one epoch (WIND00NAM, 2026 day 146): absent at one epoch,
 *    back at the next, its carry coupled to a shared column whose previous variance is large (a
 *    re-realization).  After the return's solve and harvest its sigma is at most its birth sigma
 *    and its offset is the one it had; the harvest counts the return.
 *  - An injected station_step (the event injector) moves the held coordinate and re-births
 *    nothing: the entries, their variances, their stamps and the frame set are as before, and the
 *    cold entry does nothing without a return.
 *  - The cold entry of a station the verdict returned (adopted, or at its held coordinate)
 *    re-births its position at 0 with the station-user's stated sigma from the record, out of the
 *    frame set; no other station's entry moves; the re-born station's change moves the others not
 *    at all.
 *  - With the prior off the cold entry touches no position entry.
 */

#include <gtest/gtest.h>

#include "../support/CarriedTerms.hpp"     // coupledShared: a carried term with its identity
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "common/ParamRef.hpp"
#include "config/GnssConfig.hpp"
#include "config/GnssConfigTypes.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/assembly/StationBuild.hpp"
#include "network/carry/Coupling.hpp"
#include "network/carry/Inject.hpp"
#include "network/carry/LocalCarryHarvest.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/solve/Estimator.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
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

const char* const kName[3] = {"AAAA", "BBBB", "CCCC"};
const Eigen::Vector3d kEcef[3] = {Eigen::Vector3d(-2493304.99, -4655214.79, 3565497.67),
                                  Eigen::Vector3d(-2281621.75, -1453585.08, 5756964.89),
                                  Eigen::Vector3d(4027893.70, 307045.80, 4919475.10)};

/// Continuous-GPS seconds of @p tow in the test week.
double nowOf(double tow) { return TimeUtils::continuousGpsSeconds(GnssTime{kWeek, tow}); }

/// The simulator's reference file with the prior on (and @p edit applied); a refusal returns false.
bool loadPrior(const std::function<void(nlohmann::json&)>& edit, GnssConfig& cfg, const std::string& tag,
               bool prior_on = true) {
    const fs::path src = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json";
    std::ifstream in(src);
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    if (prior_on) {
        j["network"]["station_position_prior"]      = true;
        j["network"]["station_position_sigma_h_m"]  = kSigH;
        j["network"]["station_position_sigma_u_m"]  = kSigU;
        j["network"]["station_position_q_h_m2_s"]   = kQH;
        j["network"]["station_position_q_u_m2_s"]   = kQU;
        j["network"]["station_position_frame"]      = "rate_nnt";
    }
    edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_spr_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// The verdict and its return on.
void verdictOn(nlohmann::json& j) {
    j["network"]["station_verdict"]        = true;
    j["network"]["station_verdict_return"] = true;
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

/// A carried axis as an earlier harvest left it, with one coupling term on a shared column whose
/// previous variance is @p p_prev.
LocalCarry carried(double value, double var, double last_seen_s, double p_prev = 0.0) {
    LocalCarry lc{};
    lc.value_abs   = value;
    lc.var         = var;
    lc.last_seen_s = last_seen_s;
    if (p_prev > 0.0)
        lc.coupling = {gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C', /*sh_layer=*/0,
                                                /*coeff=*/0.8, /*s_prev=*/1.5, p_prev)};
    return lc;
}

/// Three stations with the prior on, driven epoch by epoch: at each epoch the present stations
/// take the prior's rows (networkStationPositionRows) and one data row per axis, the network is
/// solved and the positions harvested (networkHarvestRxPosition).
struct ReturnBench {
    GnssConfig                           cfg;
    std::unique_ptr<NetworkTestRun>      fx;
    std::unique_ptr<GlobalIonosphereMap> gim;
    double                               now_s{0.0};

    ReturnBench(const std::string& tag, const std::function<void(nlohmann::json&)>& edit = [](nlohmann::json&) {}) {
        EXPECT_TRUE(loadPrior(edit, cfg, tag));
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

    /// A new epoch at @p tow (its clock set).
    NetworkEpoch& epoch(double tow) {
        NetworkEpoch& e = fx->newEpoch(GnssTime{kWeek, tow});
        now_s = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock = EpochClock{kEpochS, now_s, true};
        return e;
    }

    /// Station @p i's slot with its three coordinate slots as local columns 0 to 2.
    StationAssembly slotFor(int i) {
        StationAssembly slot;
        const NetStation& st = fx->setup().stations[static_cast<std::size_t>(i)];
        for (int a = 0; a < 3; ++a) slot.h2local[st.params.position[static_cast<std::size_t>(a)]] = a;
        slot.A_s = Eigen::MatrixXd::Zero(0, fx->est().numShared());
        slot.A_r = Eigen::MatrixXd::Zero(0, 3);
        slot.w.resize(0);
        slot.y.resize(0);
        return slot;
    }

    /// Station @p i's rows step on @p slot at the current epoch.
    void rows(int i, StationAssembly& slot) {
        NetworkEpoch& e = fx->ep();
        StationBuild b{fx->ctx(), fx->config(), fx->est(), fx->setup(), e.se, e.clock,
                       e.pass_a, e.events, gim, i, fx->setup().stations[static_cast<std::size_t>(i)], slot};
        networkStationPositionRows(b);
    }

    /// Station @p i's block step on @p slot at the current epoch (the carry injects).
    std::vector<LocalBlockCol> blockCols(int i, StationAssembly& slot) {
        NetworkEpoch& e = fx->ep();
        StationBuild b{fx->ctx(), fx->config(), fx->est(), fx->setup(), e.se, e.clock,
                       e.pass_a, e.events, gim, i, fx->setup().stations[static_cast<std::size_t>(i)], slot};
        const Eigen::VectorXd x_lin = Eigen::VectorXd::Zero(slot.A_r.cols());
        GlobalVtecShConfig shc{};
        net::SatSignalTable sat_signals;
        StationCarryFrame carry{b, /*legacy_local_inject=*/true, /*do_amb_carry=*/true, x_lin,
                                CouplingRowBuilder{fx->est(), shc, 0.0, 0.0, 0.0,
                                                   /*tu=*/false, /*gauge=*/false, /*reinit=*/false,
                                                   sat_signals, slot}};
        networkStationPositionBlockCols(carry);
        return carry.pos_bc;
    }

    /// One epoch at @p tow: station i present when @p data[i] is set, with one data row per axis
    /// at the offsets @p data[i] and weight @p w_data; the prior's rows, the solve, the harvest.
    /// Returns each present station's assembly.
    std::vector<StationAssembly> step(double tow, const std::vector<std::optional<Eigen::Vector3d>>& data,
                                      double w_data) {
        NetworkEstimator& est = fx->renewEstimator();
        est.beginEpoch();
        NetworkEpoch& e = epoch(tow);
        const std::size_t n = data.size();
        e.assembly.asm_res.assign(n, StationAssembly{});
        e.assembly.est_index_of.assign(n, -1);
        std::vector<StationHarvestBlock> blocks(n);
        for (std::size_t i = 0; i < n; ++i) {
            if (!data[i]) continue;
            StationAssembly R = slotFor(static_cast<int>(i));
            rows(static_cast<int>(i), R);
            const Eigen::Index m0 = R.A_r.rows();
            R.A_s.conservativeResize(m0 + 3, R.A_s.cols());
            R.A_r.conservativeResize(m0 + 3, 3);
            R.w.conservativeResize(m0 + 3);
            R.y.conservativeResize(m0 + 3);
            R.A_s.bottomRows(3).setZero();
            R.A_r.bottomRows(3) = Eigen::Matrix3d::Identity();
            R.w.tail(3).setConstant(w_data);
            R.y.tail(3) = *data[i];
            e.assembly.est_index_of[i] = static_cast<int>(est.addStation(R.A_s, R.A_r, R.w, R.y));
            e.assembly.asm_res[i] = R;
        }
        e.solve.x_s = est.solve(NetworkEstimator::Datum{});
        for (std::size_t i = 0; i < n; ++i) {
            if (!data[i]) continue;
            StationHarvestBlock& b = blocks[i];
            b.ok   = true;
            b.xr   = est.reconstructStation(static_cast<std::size_t>(e.assembly.est_index_of[i]), e.solve.x_s);
            b.cols = {0, 1, 2};
            b.span[static_cast<std::size_t>(BlockSegment::RxPosition)] = BlockSpan{0, 3};
        }
        HarvestBorder border;
        networkHarvestRxPosition(fx->run(), e, border, blocks);
        std::vector<StationAssembly> out = e.assembly.asm_res;
        networkStationPositionTally(fx->ctx(), out);
        return out;
    }

    const net::StationPositionCarry* pos(int i) {
        return net::get(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos);
    }
    void putCarry(int i, int axis, const LocalCarry& lc) {
        net::put(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos)
            .enu[static_cast<std::size_t>(axis)] = lc;
    }
    const StationPositionCounters& counters() { return fx->ctx().counters; }
};

}  // namespace

// ===========================================================================================
// The return from a gap

TEST(StationPositionReturn, TheReturnTestIsTheFrameSetsTest) {
    const double t = nowOf(kTow0);
    EXPECT_TRUE(stationPositionReturning(t - 60.0, t - 30.0));    // missed the last harvest
    EXPECT_FALSE(stationPositionReturning(t - 30.0, t - 30.0));   // stamped at it
    EXPECT_FALSE(stationPositionReturning(t - 30.0 - 5e-7, t - 30.0));   // within the stamp tolerance
    EXPECT_FALSE(stationPositionReturning(t - 60.0, -std::numeric_limits<double>::infinity()));   // no harvest yet
}

TEST(StationPositionReturn, AnAxisBackFromAGapIsNotPushedIntoTheBlock) {
    ReturnBench b("ret_block");
    const double t = b.now_s;
    for (int a = 0; a < 3; ++a) b.putCarry(1, a, carried(0.001, 1e-6, t - kEpochS));   // the network's last harvest
    // AAAA stamped at the last harvest: all three into the block.
    for (int a = 0; a < 3; ++a) b.putCarry(0, a, carried(0.004, 2e-6, t - kEpochS));
    StationAssembly R0 = b.slotFor(0);
    EXPECT_EQ(b.blockCols(0, R0).size(), 3u);
    // AAAA absent at the last harvest: none.
    for (int a = 0; a < 3; ++a) b.putCarry(0, a, carried(0.004, 2e-6, t - 2.0 * kEpochS));
    StationAssembly R1 = b.slotFor(0);
    EXPECT_TRUE(b.blockCols(0, R1).empty());
}

TEST(StationPositionReturn, TheReturnRowKeepsTheOffsetAtMostAtTheBirthSigma) {
    ReturnBench b("ret_rows");
    const double t = b.now_s;
    for (int a = 0; a < 3; ++a) b.putCarry(1, a, carried(0.001, 1e-6, t - kEpochS));
    // East learned tight, north and up carried wider than their birth sigmas (a widened carry).
    b.putCarry(0, 0, carried(0.004, 1e-6, t - 2.0 * kEpochS));
    b.putCarry(0, 1, carried(-0.006, 4.0 * kSigH * kSigH, t - 2.0 * kEpochS));
    b.putCarry(0, 2, carried(0.012, 9.0 * kSigU * kSigU, t - 2.0 * kEpochS));
    StationAssembly R = b.slotFor(0);
    b.rows(0, R);
    ASSERT_EQ(R.A_r.rows(), 3);
    EXPECT_NEAR(R.w(0), 1.0 / (1e-6 + kQH * 2.0 * kEpochS), 1e-3);   // tighter than its birth: kept
    EXPECT_NEAR(R.w(1), 1.0 / (kSigH * kSigH), 1e-6);                  // capped
    EXPECT_NEAR(R.w(2), 1.0 / (kSigU * kSigU), 1e-6);                  // capped
    EXPECT_EQ(R.y(0), 0.004);    // the offsets it had, never reset
    EXPECT_EQ(R.y(1), -0.006);
    EXPECT_EQ(R.y(2), 0.012);
    EXPECT_EQ(R.pos_backstop_rows, 3);
    EXPECT_EQ(R.pos_return_rows, 3);
    EXPECT_EQ(R.pos_return_capped, 2);
    EXPECT_EQ(R.pos_birth_rows, 0);
    // Not back from a gap: the backstop row at its own variance, no cap.
    for (int a = 0; a < 3; ++a) b.putCarry(0, a, carried(0.004, 4.0 * kSigH * kSigH, t - kEpochS));
    StationAssembly R2 = b.slotFor(0);
    b.rows(0, R2);
    EXPECT_NEAR(R2.w(1), 1.0 / (4.0 * kSigH * kSigH + kQH * kEpochS), 1e-6);
    EXPECT_EQ(R2.pos_return_rows, 0);
    EXPECT_EQ(R2.pos_return_capped, 0);
}

TEST(StationPositionReturn, OneEpochAbsentAcrossAReRealizationReturnsAtMostAtTheBirthSigma) {
    // WIND00NAM's event (2026 day 146): absent at one epoch, back at the next, its carry coupled to a
    // shared column whose previous variance is large (a re-realization of a column it is coupled to).
    ReturnBench b("ret_wind");
    const Eigen::Vector3d a0(0.004, -0.002, 0.006), b0(0.001, 0.002, -0.003), c0(-0.002, 0.001, 0.002);
    b.step(kTow0, {a0, b0, c0}, 1e8);   // learned: each axis at about 1e-4 m
    for (int a = 0; a < 3; ++a) {
        ASSERT_TRUE(b.pos(0)->enu[static_cast<std::size_t>(a)]);
        EXPECT_LT(std::sqrt(b.pos(0)->enu[static_cast<std::size_t>(a)]->var), 2e-4);
    }
    // A re-realization: the kept coupling term of AAAA reads a shared column of large previous
    // variance; and its east carry was widened ten times past its birth sigma.
    for (std::size_t a = 0; a < 3; ++a) {
        LocalCarry lc = *b.pos(0)->enu[a];
        lc.coupling = carried(0.0, 1.0, 0.0, /*p_prev=*/1e4).coupling;
        if (a == 0) lc.var = 100.0 * kSigH * kSigH;
        b.putCarry(0, static_cast<int>(a), lc);
    }
    const Eigen::Vector3d kept = Eigen::Vector3d(b.pos(0)->enu[0]->value_abs, b.pos(0)->enu[1]->value_abs,
                                                 b.pos(0)->enu[2]->value_abs);
    b.step(kTow0 + kEpochS, {std::nullopt, b0, c0}, 1e8);   // AAAA absent
    // At the return no axis of AAAA goes into the block, where the coupling term would be read.
    b.epoch(kTow0 + 2.0 * kEpochS);
    StationAssembly Rb = b.slotFor(0);
    EXPECT_TRUE(b.blockCols(0, Rb).empty());
    // AAAA returns with weak data (10 m sigma): its position comes back at the offset it had.
    const Eigen::Vector3d far(0.5, -0.5, 0.5);
    const std::vector<StationAssembly> asm2 = b.step(kTow0 + 2.0 * kEpochS, {far, b0, c0}, 1e-2);
    EXPECT_EQ(asm2[0].pos_return_rows, 3);
    EXPECT_EQ(asm2[0].pos_return_capped, 1);   // east
    for (std::size_t a = 0; a < 3; ++a) {
        const double sb = a < 2 ? kSigH : kSigU;
        ASSERT_TRUE(b.pos(0)->enu[a]);
        EXPECT_LE(std::sqrt(b.pos(0)->enu[a]->var), sb) << a;
        EXPECT_NEAR(b.pos(0)->enu[a]->value_abs, kept(static_cast<Eigen::Index>(a)), 1e-5) << a;
    }
    EXPECT_EQ(b.counters().n_pos_gap_returns, 1);
    EXPECT_GT(b.counters().pos_gap_return_ratio_max, 0.0);
    EXPECT_LE(b.counters().pos_gap_return_ratio_max, 1.0);
    EXPECT_EQ(b.counters().n_pos_return_rows, 3);
    // The next epoch, stamped at the last harvest: no return any more.
    const std::vector<StationAssembly> asm3 = b.step(kTow0 + 3.0 * kEpochS, {far, b0, c0}, 1e-2);
    EXPECT_EQ(asm3[0].pos_return_rows, 0);
    EXPECT_EQ(b.counters().n_pos_gap_returns, 1);
}

// ===========================================================================================
// The re-birth at the station verdict's return

TEST(StationPositionRebirth, TheBirthSigmaFollowsTheRecord) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json&) {}, cfg, "rb_sigma"));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    net::StationPositionCarry pc;
    pc.enu[0] = carried(0.01, 1e-6, 0.0);
    stationPositionRebirth(pc, {0.002, std::numeric_limits<double>::quiet_NaN(), 0.008}, 1234.0);
    EXPECT_FALSE(pc.enu[0]);
    EXPECT_EQ(pc.reborn_s, 1234.0);
    EXPECT_EQ(pc.reborns, 1);
    EXPECT_EQ(stationPositionStationBirthSigma(k, &pc, "AAAA", 0, 1234.0), 0.002);
    EXPECT_EQ(stationPositionStationBirthSigma(k, &pc, "AAAA", 1, 1234.0), kSigH);   // not finite: the network's
    EXPECT_EQ(stationPositionStationBirthSigma(k, &pc, "AAAA", 2, 1234.0), 0.008);
    EXPECT_EQ(stationPositionStationBirthSigma(k, nullptr, "AAAA", 2, 1234.0), kSigU);
}

TEST(StationPositionRebirth, AnInjectedStationStepRebirthsNothing) {
    nlohmann::json events = nlohmann::json::array();
    nlohmann::json step = nlohmann::json::object();
    step["kind"] = "station_step";
    step["tow"] = kTow0 + kEpochS;
    step["station"] = "BBBB";
    step["east_m"] = 0.20;
    step["up_m"] = -0.05;
    events.push_back(step);
    ReturnBench b("rb_inject", [&](nlohmann::json& j) {
        verdictOn(j);
        j["network"]["inject"] = nlohmann::json{{"events", events}};
    });
    const Eigen::Vector3d a0(0.004, -0.002, 0.006), b0(0.001, 0.002, -0.003), c0(-0.002, 0.001, 0.002);
    b.step(kTow0, {a0, b0, c0}, 1e8);
    const net::StationPositionCarry before = *b.pos(1);
    // The injector moves BBBB's held coordinate at its event's epoch.
    for (NetStation& st : b.fx->setup().stations) st.pstate.position = st.ecef;
    b.fx->setup().window_t0_s = static_cast<double>(kWeek) * 604800.0 + kTow0;
    LogManager lm;
    std::shared_ptr<spdlog::logger> log = lm.getLogger("main_log");
    networkInjectArm(b.fx->ctx(), b.cfg, lm, log, &b.fx->setup());
    SyncedEpoch se;
    se.time = GnssTime{kWeek, kTow0 + kEpochS};
    SyncedEpoch scratch;
    networkInjectEpoch(b.fx->ctx(), log, b.fx->traces(), se, scratch);
    ASSERT_EQ(b.fx->ctx().inject.n_station_steps, 1);
    EXPECT_GT((b.fx->setup().stations[1].ecef - kEcef[1]).norm(), 0.1);   // the step was applied
    // The cold entry without a return does nothing either.
    b.epoch(kTow0 + kEpochS);
    networkStationVerdictColdReturn(b.fx->run(), b.fx->ep());
    const net::StationPositionCarry& after = *b.pos(1);
    for (std::size_t a = 0; a < 3; ++a) {
        ASSERT_TRUE(after.enu[a]);
        EXPECT_EQ(after.enu[a]->value_abs, before.enu[a]->value_abs);
        EXPECT_EQ(after.enu[a]->var, before.enu[a]->var);
        EXPECT_EQ(after.enu[a]->last_seen_s, before.enu[a]->last_seen_s);
        EXPECT_EQ(after.reborn_sigma[a], 0.0);
    }
    EXPECT_LT(after.reborn_s, 0.0);
    EXPECT_EQ(after.reborns, 0);
    EXPECT_EQ(b.counters().n_pos_rebirths, 0);
    // BBBB stays in the frame set: a different change of BBBB moves AAAA.
    ReturnBench s("rb_inject_s", [](nlohmann::json& j) { verdictOn(j); });
    s.step(kTow0, {a0, b0, c0}, 1e8);
    b.step(kTow0 + kEpochS, {a0, b0 + Eigen::Vector3d(0.02, 0.0, 0.0), c0}, 1e8);
    s.step(kTow0 + kEpochS, {a0, b0, c0}, 1e8);
    double moved = 0.0;
    for (std::size_t a = 0; a < 3; ++a) moved += std::pow(b.pos(0)->enu[a]->value_abs - s.pos(0)->enu[a]->value_abs, 2);
    EXPECT_GT(std::sqrt(moved), 1e-3);
}

TEST(StationPositionRebirth, TheColdEntryOfAReturnedStationRebirthsItOutOfTheFrameSet) {
    ReturnBench b("rb_return", [](nlohmann::json& j) { verdictOn(j); });
    const Eigen::Vector3d a0(0.004, -0.002, 0.006), b0(0.001, 0.002, -0.003), c0(-0.002, 0.001, 0.002);
    b.step(kTow0, {a0, b0, c0}, 1e8);
    const net::StationPositionCarry a_before = *b.pos(0);
    // BBBB adopted at its station-user's settled position; CCCC returned at its held coordinate.
    NetStation& sb = b.fx->setup().stations[1];
    moveStationHeldCoordinate(sb, Eigen::Vector3d(0.15, -0.08, 0.05));
    {
        net::StationVerdictRecord& r = net::put(b.fx->ctx().entities.stations, StationId{1}, &net::StationState::verdict);
        ++r.adoptions;
        r.adopted_s = b.now_s;
        r.adopted_sigma_enu = {0.0021, 0.0019, 0.0074};
        r.return_sigma_enu = r.adopted_sigma_enu;
        stationVerdictReturned(r, b.now_s);
    }
    {
        net::StationVerdictRecord& r = net::put(b.fx->ctx().entities.stations, StationId{2}, &net::StationState::verdict);
        r.return_sigma_enu = {0.0015, 0.0016, 0.0052};
        stationVerdictReturned(r, b.now_s);
    }
    b.epoch(kTow0 + kEpochS);
    networkStationVerdictColdReturn(b.fx->run(), b.fx->ep());
    EXPECT_EQ(b.counters().n_pos_rebirths, 2);
    ASSERT_EQ(b.counters().pos_rebirth_events.size(), 2u);
    EXPECT_NE(b.counters().pos_rebirth_events[0].find("BBBB"), std::string::npos);
    const std::array<double, 3> want[3] = {{0.0, 0.0, 0.0}, {0.0021, 0.0019, 0.0074}, {0.0015, 0.0016, 0.0052}};
    for (int i = 1; i < 3; ++i) {
        const net::StationPositionCarry& pc = *b.pos(i);
        for (std::size_t a = 0; a < 3; ++a) {
            EXPECT_FALSE(pc.enu[a]) << i << " " << a;
            EXPECT_EQ(pc.reborn_sigma[a], want[i][a]) << i << " " << a;
        }
        EXPECT_EQ(pc.reborn_s, b.now_s);
        EXPECT_EQ(pc.reborns, 1);
    }
    // AAAA is untouched.
    for (std::size_t a = 0; a < 3; ++a) {
        ASSERT_TRUE(b.pos(0)->enu[a]);
        EXPECT_EQ(b.pos(0)->enu[a]->value_abs, a_before.enu[a]->value_abs);
        EXPECT_EQ(b.pos(0)->enu[a]->var, a_before.enu[a]->var);
    }
    EXPECT_LT(b.pos(0)->reborn_s, 0.0);
    // The cold entry runs once.
    networkStationVerdictColdReturn(b.fx->run(), b.fx->ep());
    EXPECT_EQ(b.counters().n_pos_rebirths, 2);
    // Born again at 0 about the coordinate it comes back at, at the stated sigma.
    StationAssembly R = b.slotFor(1);
    b.rows(1, R);
    ASSERT_EQ(R.A_r.rows(), 3);
    for (Eigen::Index a = 0; a < 3; ++a) {
        EXPECT_EQ(R.y(a), 0.0);
        EXPECT_NEAR(R.w(a), 1.0 / (want[1][static_cast<std::size_t>(a)] * want[1][static_cast<std::size_t>(a)]), 1e-3);
    }
    EXPECT_EQ(R.pos_birth_rows, 3);
}

TEST(StationPositionRebirth, AReBornStationsChangeMovesTheOthersNotAtAll) {
    const Eigen::Vector3d a0(0.004, -0.002, 0.006), b0(0.001, 0.002, -0.003), c0(-0.002, 0.001, 0.002);
    auto run = [&](const std::string& tag, const Eigen::Vector3d& b_late) {
        auto bench = std::make_unique<ReturnBench>(tag, [](nlohmann::json& j) { verdictOn(j); });
        bench->step(kTow0, {a0, b0, c0}, 1e8);
        net::StationVerdictRecord& r =
            net::put(bench->fx->ctx().entities.stations, StationId{1}, &net::StationState::verdict);
        r.return_sigma_enu = {0.002, 0.002, 0.006};
        stationVerdictReturned(r, bench->now_s);
        bench->epoch(kTow0 + kEpochS);
        networkStationVerdictColdReturn(bench->fx->run(), bench->fx->ep());
        bench->step(kTow0 + kEpochS, {a0, b0, c0}, 1e8);        // the re-born station's first harvest
        bench->step(kTow0 + 2.0 * kEpochS, {a0, b_late, c0}, 1e8);   // its change
        return bench;
    };
    auto small = run("rb_frame_s", b0 + Eigen::Vector3d(0.001, 0.0, 0.0));
    auto large = run("rb_frame_l", b0 + Eigen::Vector3d(0.050, -0.030, 0.020));
    for (int i : {0, 2})
        for (std::size_t a = 0; a < 3; ++a)
            EXPECT_DOUBLE_EQ(small->pos(i)->enu[a]->value_abs, large->pos(i)->enu[a]->value_abs) << i << " " << a;
    EXPECT_GE(large->pos(1)->reborn_s, 0.0);
}

TEST(StationPositionRebirth, NothingWithThePriorOff) {
    GnssConfig cfg;
    ASSERT_TRUE(loadPrior([](nlohmann::json& j) { verdictOn(j); }, cfg, "rb_off", /*prior_on=*/false));
    NetworkTestRun fx(cfg);
    for (int i = 0; i < 2; ++i) {
        fx.setup().stations.emplace_back();
        fx.setup().stations.back().name = kName[i];
    }
    net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::pos).enu[0] = carried(0.01, 1e-6, 0.0);
    net::StationVerdictRecord& r = net::put(fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    r.return_sigma_enu = {0.002, 0.002, 0.006};
    stationVerdictReturned(r, 1000.0);
    fx.newEpoch(GnssTime{kWeek, kTow0});
    networkStationVerdictColdReturn(fx.run(), fx.ep());
    EXPECT_EQ(fx.ctx().counters.sv_cold_returns, 1);   // the cold entry ran
    const net::StationPositionCarry* pc = net::get(fx.ctx().entities.stations, StationId{1}, &net::StationState::pos);
    ASSERT_NE(pc, nullptr);
    ASSERT_TRUE(pc->enu[0]);
    EXPECT_EQ(pc->enu[0]->value_abs, 0.01);
    EXPECT_LT(pc->reborn_s, 0.0);
    EXPECT_EQ(fx.ctx().counters.n_pos_rebirths, 0);
}
