/**
 * @file test_network_station_position.cpp
 * @brief The stochastic constraint on the station positions (network.station_position_prior):
 *        the loader, the split's position columns, the station steps, the block, the harvest
 *        with the frame condition, the registry and the inventory
 *        (network/carry/StationPositionPrior.hpp).
 *
 * Cases, numbered as the specification's unit cases (gates/station_position_2026-12-17/
 * POSITION_PRIOR_SPEC.md, section 6.3):
 *  1. Off: the split pins the three coordinate slots, the station steps add nothing, the
 *     registry and the inventory state the held coordinate.
 *  2. On: the three coordinate slots are local columns; with the up sigma at 0, east and north
 *     only, up pinned; a station without a coordinate keeps all three pinned.
 *  3. Rotation: each position column is the rows' ECEF partials times the station's
 *     ENU-to-ECEF rotation; stationPositionEnuOf is its transpose.
 *  4. Birth rows: weights 1/sigma_h^2, 1/sigma_h^2, 1/sigma_u^2 at target 0 where no carry
 *     exists; the backstop row at the carried offset and var + q gap where a carry exists but
 *     did not fold; nothing on a folded axis.
 *  5. The block: the block step pushes each carried axis at var + q gap with linearization
 *     point 0; a position column joins the whitened block with its harvested cross terms, is
 *     counted and tagged as a position row; a refused column is recorded for the backstop.
 *  6. The frame condition: after a harvest the mean change of the frame set is 0; a station
 *     joining or leaving moves the others not at all; the removed mean is counted.
 *  8. The loader: both birth sigmas required, sigma_u 0 accepted, negative rates and an unknown
 *     frame refused, the station-block interlock.
 *
 * Also: the stations at their own sigmas (network.station_position_sigma_by_station, the
 * per-station override of round 42): the loader's grammar, the birth rows at the station's own
 * sigmas, the station out of the frame set, the registry's note.  And the entry's start time
 * ("from_tow"): read and refused, the birth sigma before and after it, the carried variance grown
 * once by the own sigma squared in the block column and the backstop row, and the station in
 * the frame set until it and out of it from then on.
 *
 * Not here: case 7 (the snapshot record; the entry is a cold start in this step), cases 9 and
 * 10 (the station verdict's responses and the innovation test, later steps), and the two-epoch
 * batch equality of case 5, which needs a solved run of two epochs.
 */

#include <gtest/gtest.h>

#include "../support/CarriedTerms.hpp"     // coupledShared: a carried term with its identity
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "common/ParamRef.hpp"
#include "config/GnssConfig.hpp"
#include "config/GnssConfigTypes.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/assembly/ParamInventory.hpp"
#include "network/assembly/ParamRegistry.hpp"
#include "network/assembly/StationBuild.hpp"
#include "network/assembly/StationRows.hpp"
#include "network/assembly/StationSplit.hpp"
#include "network/carry/Coupling.hpp"
#include "network/carry/LocalCarryHarvest.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/Estimator.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "../support/PendingCouplingRows.hpp"

#include <Eigen/Dense>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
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

using CK = ContributionKind;
using PD = ParamDisposition;

constexpr int    kWeek   = 2444;
constexpr double kTow0   = 345600.0;   // 2026 day 316 00:00 (GPS week 2444)
constexpr double kEpochS = 30.0;
constexpr double kSigH   = 0.05;       // the keys of onPosture()
constexpr double kSigU   = 0.10;
constexpr double kQH     = 1e-9;
constexpr double kQU     = 4e-9;

const char* const kName[3] = {"AAAA", "BBBB", "CCCC"};
const Eigen::Vector3d kEcef[3] = {Eigen::Vector3d(-2493304.99, -4655214.79, 3565497.67),
                                  Eigen::Vector3d(-2281621.75, -1453585.08, 5756964.89),
                                  Eigen::Vector3d(4027893.70, 307045.80, 4919475.10)};

/// A minimal network configuration of the three stations; @p extra is spliced into the network block.
std::string networkConfig(const std::string& extra) {
    return std::string("{\n")
        + "  \"processing\": {\n"
          "    \"mode\": \"ppp-rtk-network\",\n"
          "    \"active_systems\": [ \"GPS\" ],\n"
          "    \"signal_priorities\": { \"GPS\": \"WC\" }\n"
          "  },\n"
          "  \"network\": {\n"
          "    \"clock_datum_station\": \"AAAA\",\n"
        + extra +
          "    \"stations\": [\n"
          "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
          "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] },\n"
          "      { \"name\": \"CCCC\", \"position_ecef\": [ 4027893.70, 307045.80, 4919475.10 ] }\n"
          "    ]\n"
          "  }\n"
          "}\n";
}

/// The station block of the reference files, reduced to the keys the interlock reads: the
/// float vehicle on the leveling carry with the conditional coupling.
const char* const kBlockPosture =
    "    \"phase_leveling\": true,\n"
    "    \"carry_invariant\": false,\n"
    "    \"carry_conditional_coupling\": true,\n"
    "    \"shared_carry_full_cov\": true,\n"
    "    \"ambiguity_vehicle\": \"float_kf\",\n";

/// The prior's keys with the up sigma and the frame given.
std::string priorKeys(const std::string& sigma_u, const std::string& frame) {
    return std::string("    \"station_position_prior\": true,\n"
                       "    \"station_position_sigma_h_m\": 0.05,\n"
                       "    \"station_position_sigma_u_m\": ") + sigma_u + ",\n"
         + "    \"station_position_q_h_m2_s\": 1e-9,\n"
           "    \"station_position_q_u_m2_s\": 4e-9,\n"
           "    \"station_position_frame\": \"" + frame + "\",\n";
}

/// The station block with the prior on.
std::string onPosture(const std::string& sigma_u = "0.10", const std::string& frame = "rate_nnt") {
    return std::string(kBlockPosture) + priorKeys(sigma_u, frame);
}

/// Write @p body to a temporary file and load it into @p cfg.
bool loadInto(const std::string& tag, const std::string& body, GnssConfig& cfg) {
    LogManager log;
    const fs::path p = gnss_test::tempDir() / ("station_position_cfg_" + tag + ".json");
    {
        std::ofstream f(p);
        f << body;
    }
    const bool ok = cfg.loadFromJson(p, log);
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// Continuous-GPS seconds of @p tow in the test week.
double nowOf(double tow) { return TimeUtils::continuousGpsSeconds(GnssTime{kWeek, tow}); }

/// The ENU-to-ECEF rotation at station @p i, from the coordinate helpers.
Eigen::Matrix3d enuToEcef(int i) {
    const Coordinates::Llh llh = Coordinates::ecefToLlh(kEcef[i]);
    return Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
}

/// A station's parameter set: the three coordinate slots at @p ecef, then the receiver clock
/// when @p with_clock.
StationParams positionSet(const Eigen::Vector3d& ecef, bool with_clock) {
    StationParams set;
    for (std::uint8_t a = 0; a < 3; ++a) {
        LocalSlot p;
        p.ref   = rxPositionRef(a);
        p.x_lin = ecef(static_cast<Eigen::Index>(a));
        EXPECT_TRUE(addParam(set, p));
    }
    if (with_clock) {
        LocalSlot clk;
        clk.ref = rxClockRef();
        EXPECT_TRUE(addParam(set, clk));
    }
    return set;
}

// --- The split --------------------------------------------------------------------------

/// One station of the split cases: five code rows, each reading the three coordinate slots
/// (the rows' ECEF partials @c G) and the receiver clock.
struct SplitStation {
    NetStation       st;
    StationDataRows  rows;
    NetworkEstimator est;
    Eigen::MatrixXd  G;

    explicit SplitStation(const Eigen::Vector3d& ecef) {
        st.name   = "AAAA";
        st.ecef   = ecef;
        st.params = positionSet(kEcef[0], /*with_clock=*/true);
        est.beginEpoch();
        G.resize(5, 3);
        G << -0.30,  0.50, -0.81,
              0.62, -0.10, -0.78,
             -0.71, -0.45, -0.54,
              0.15,  0.88, -0.45,
             -0.05, -0.20, -0.98;
        const Eigen::Index m = G.rows();
        rows.n_slots     = st.params.slots.size();
        rows.innovations = Eigen::VectorXd::Zero(m);
        rows.R_v         = Eigen::VectorXd::Constant(m, 1.0);
        for (Eigen::Index r = 0; r < m; ++r) {
            rows.satellite_ids.push_back("G0" + std::to_string(r + 1));
            rows.signal_types.push_back("C1C");
            for (std::size_t a = 0; a < 3; ++a)
                rows.partials.push_back(RowPartial{st.params.position[a], G(r, static_cast<Eigen::Index>(a))});
            rows.partials.push_back(RowPartial{st.params.clock, 1.0});
            rows.row_start.push_back(rows.partials.size());
        }
    }

    struct Out {
        Eigen::MatrixXd         A_s, A_r;
        Eigen::VectorXd         w, y;
        std::map<int, int>      h2local;
        std::vector<PD>         disp;
        std::vector<RowTag>     tags;
    };

    Out split(const GnssConfig& cfg) {
        Out o;
        networkSplitStation(cfg, st, est, rows, RxIfbRule{}, o.A_s, o.A_r, o.w, o.y, o.h2local,
                            o.disp, o.tags);
        return o;
    }

    int pos(std::size_t a) const { return st.params.position[a]; }
};

// --- The station steps -------------------------------------------------------------------

/// A run of the three stations over a loaded configuration; every station has the three
/// coordinate slots, and the cases drive station AAAA's steps.
struct PriorRun {
    GnssConfig                           cfg;
    std::unique_ptr<NetworkTestRun>      fx;
    std::unique_ptr<GlobalIonosphereMap> gim;   // no map: the steps do not read it
    net::SatSignalTable                  sat_signals;
    GlobalVtecShConfig                   shc{};
    double                               now_s{0.0};

    PriorRun(const std::string& tag, const std::string& network_extra) {
        EXPECT_TRUE(loadInto(tag, networkConfig(network_extra), cfg));
        fx = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < 3; ++i) {
            fx->setup().stations.emplace_back();
            NetStation& st = fx->setup().stations.back();
            st.name   = kName[i];
            st.ecef   = kEcef[i];
            st.params = positionSet(kEcef[i], /*with_clock=*/false);
        }
        epoch(kTow0);
    }

    void epoch(double tow) {
        NetworkEpoch& e = fx->newEpoch(GnssTime{kWeek, tow});
        now_s = TimeUtils::continuousGpsSeconds(e.se.time);
        e.clock = EpochClock{kEpochS, now_s, true};
    }

    /// Station AAAA's slot with its first @p n_axes coordinate slots as local columns 0 to n-1.
    StationAssembly slotFor(int n_axes) {
        StationAssembly slot;
        const NetStation& st = fx->setup().stations[0];
        for (int a = 0; a < n_axes; ++a) slot.h2local[st.params.position[static_cast<std::size_t>(a)]] = a;
        slot.A_s = Eigen::MatrixXd::Zero(0, fx->est().numShared());
        slot.A_r = Eigen::MatrixXd::Zero(0, n_axes);
        slot.w.resize(0);
        slot.y.resize(0);
        return slot;
    }

    /// Station AAAA's birth and backstop step on @p slot.
    void rows(StationAssembly& slot) {
        NetworkEpoch& e = fx->ep();
        StationBuild b{fx->ctx(), fx->config(), fx->est(), fx->setup(), e.se, e.clock,
                       e.pass_a, e.events, gim, 0, fx->setup().stations[0], slot};
        networkStationPositionRows(b);
    }

    /// Station AAAA's block step on @p slot; @p inject is the leveling carry's injection flag.
    std::vector<LocalBlockCol> blockCols(StationAssembly& slot, bool inject) {
        NetworkEpoch& e = fx->ep();
        StationBuild b{fx->ctx(), fx->config(), fx->est(), fx->setup(), e.se, e.clock,
                       e.pass_a, e.events, gim, 0, fx->setup().stations[0], slot};
        const Eigen::VectorXd x_lin = Eigen::VectorXd::Zero(slot.A_r.cols());
        StationCarryFrame carry{b, inject, /*do_amb_carry=*/true, x_lin,
                                CouplingRowBuilder{fx->est(), shc, 0.0, 0.0, 0.0,
                                                   /*tu=*/false, /*gauge=*/false, /*reinit=*/false,
                                                   sat_signals, slot}};
        networkStationPositionBlockCols(carry);
        return carry.pos_bc;
    }

    /// Station @p i's carried offset on @p axis, as an earlier harvest left it.
    void carry(int i, int axis, double value, double var, double last_seen_s) {
        LocalCarry lc{};
        lc.value_abs   = value;
        lc.var         = var;
        lc.last_seen_s = last_seen_s;
        net::put(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos)
            .enu[static_cast<std::size_t>(axis)] = lc;
    }
};

// --- The block -----------------------------------------------------------------------------

/// One registered satellite clock and phase bias, layout frozen (the pattern of
/// test_carry_zwd_in_block.cpp, a local copy so that each file owns its suite).
struct PosBlockFixture {
    NetworkEstimator    est;
    GlobalVtecShConfig  shc{};
    net::SatSignalTable tu_reinit_hist;
    StationAssembly     R;
    Eigen::Index        clk_col{-1};

    PosBlockFixture() {
        clk_col = est.registerClock("G01");
        est.registerPhaseBias("G01", "L1C");
        est.beginEpoch();
        R.A_s = Eigen::MatrixXd::Zero(0, est.numShared());
        R.A_r = Eigen::MatrixXd::Zero(0, 8);
        R.w.resize(0);
        R.y.resize(0);
    }

    CouplingRowBuilder make() {
        return CouplingRowBuilder{est, shc, /*q_clock=*/1e-4, /*q_cb=*/1e-4, /*q_pb=*/1e-4,
                                  /*tu=*/false, /*gauge=*/false, /*reinit=*/false,
                                  tu_reinit_hist, R};
    }
};

/// A hand-built positive definite harvest block over @p diag with every pair at @p offdiag.
std::shared_ptr<PlHarvestBlock> makeHarvestBlock(const std::vector<double>& diag, double offdiag) {
    auto blk = std::make_shared<PlHarvestBlock>();
    const Eigen::Index n = static_cast<Eigen::Index>(diag.size());
    blk->C = Eigen::MatrixXd::Constant(n, n, offdiag);
    for (Eigen::Index k = 0; k < n; ++k) blk->C(k, k) = diag[static_cast<std::size_t>(k)];
    blk->stamp_s = 1000.0;
    return blk;
}

/// A carried local column at @p blk index @p idx with one coupling term on the G01 clock.
LocalCarry makeCarry(double value_abs, double var, const std::shared_ptr<PlHarvestBlock>& blk, int idx) {
    LocalCarry lc;
    lc.value_abs   = value_abs;
    lc.var         = var;
    lc.last_seen_s = 0.0;
    lc.coupling    = {gnss_test::coupledShared(SharedParamKind::Clock, "G01", "", 0, 0, 'C',
                                               /*sh_layer=*/0, /*coeff=*/0.8, /*s_prev=*/1.5,
                                               /*p_prev=*/0.2)};
    lc.blk     = blk;
    lc.blk_idx = idx;
    return lc;
}

/// A position block column (is_rx_pos), linearized at 0.
LocalBlockCol positionCol(Eigen::Index col, const LocalCarry* lc, double var_eff) {
    LocalBlockCol c{col, /*x_lin=*/0.0, lc, var_eff, /*gap=*/30.0, /*vce_fac=*/1.0};
    c.is_rx_pos = true;
    return c;
}

// --- The harvest ---------------------------------------------------------------------------

/// The three stations with the prior on and their harvests driven epoch by epoch.  Each
/// station's three offsets are the local columns of one estimator station with no shared
/// column, each determined by one row of weight 1e6, so every harvested variance is 1e-6 m^2.
struct FrameBench {
    GnssConfig                      cfg;
    std::unique_ptr<NetworkTestRun> run;

    FrameBench(const std::string& tag, const std::string& frame, const std::string& extra = "") {
        EXPECT_TRUE(loadInto(tag, networkConfig(onPosture("0.10", frame) + extra), cfg));
        run = std::make_unique<NetworkTestRun>(cfg);
        for (int i = 0; i < 3; ++i) {
            run->setup().stations.emplace_back();
            NetStation& st = run->setup().stations.back();
            st.name = kName[i];
            st.ecef = kEcef[i];
        }
    }

    const StationPositionCounters& counters() { return run->ctx().counters; }

    /// One harvest at @p tow: station i's solved offsets (east, north, up) are @p xr[i]; a
    /// station whose entry is empty is not harvested.
    void harvest(double tow, const std::vector<std::optional<Eigen::Vector3d>>& xr) {
        NetworkEstimator& est = run->renewEstimator();
        est.beginEpoch();
        NetworkEpoch& e = run->newEpoch(GnssTime{kWeek, tow});
        e.clock = EpochClock{kEpochS, nowOf(tow), true};
        const std::size_t n = xr.size();
        e.assembly.asm_res.resize(n);
        e.assembly.est_index_of.assign(n, -1);
        std::vector<StationHarvestBlock> blocks(n);
        for (std::size_t i = 0; i < n; ++i) {
            if (!xr[i]) continue;
            const Eigen::MatrixXd A_s = Eigen::MatrixXd::Zero(3, est.numShared());
            const Eigen::MatrixXd A_r = Eigen::MatrixXd::Identity(3, 3);
            const Eigen::VectorXd w   = Eigen::VectorXd::Constant(3, 1e6);
            const Eigen::VectorXd y   = *xr[i];
            e.assembly.est_index_of[i] = static_cast<int>(est.addStation(A_s, A_r, w, y));
            StationAssembly& R = e.assembly.asm_res[i];
            R.pl_pos         = {{0, 1, 2}};
            R.pl_pos_present = true;
            StationHarvestBlock& b = blocks[i];
            b.ok   = true;
            b.xr   = *xr[i];
            b.cols = {0, 1, 2};
            b.span[static_cast<std::size_t>(BlockSegment::RxPosition)] = BlockSpan{0, 3};
        }
        e.solve.x_s = est.solve(NetworkEstimator::Datum{});
        HarvestBorder border;
        networkHarvestRxPosition(run->run(), e, border, blocks);
    }

    /// Station @p i's carried offsets (NaN where an axis has no entry).
    Eigen::Vector3d offset(int i) {
        Eigen::Vector3d v = Eigen::Vector3d::Constant(std::numeric_limits<double>::quiet_NaN());
        const net::StationPositionCarry* pc =
            net::get(run->ctx().entities.stations, StationId{i}, &net::StationState::pos);
        if (pc == nullptr) return v;
        for (std::size_t a = 0; a < 3; ++a)
            if (pc->enu[a]) v(static_cast<Eigen::Index>(a)) = pc->enu[a]->value_abs;
        return v;
    }

    /// Station @p i's carried variance on @p axis (NaN without an entry).
    double variance(int i, std::size_t axis) {
        const net::StationPositionCarry* pc =
            net::get(run->ctx().entities.stations, StationId{i}, &net::StationState::pos);
        if (pc == nullptr || !pc->enu[axis]) return std::numeric_limits<double>::quiet_NaN();
        return pc->enu[axis]->var;
    }
};

// --- The inventory -------------------------------------------------------------------------

/// A slot whose three position records have disposition @p d, beside a local receiver clock.
StationParamSlot positionSlot(int station, PD d) {
    StationParamSlot s;
    s.filled = true;
    for (std::uint8_t a = 0; a < 3; ++a) s.records.push_back({paramInstanceOf(rxPositionRef(a)), d});
    s.records.push_back({paramInstanceOf(rxClockRef()), PD::EstimatedLocal});
    for (auto& r : s.records) r.id.station = StationId{station};
    return s;
}

/// The inventory table's receiver position line over two stations of @p d.
std::string positionLine(PD d) {
    ParamInventoryTally t;
    for (int sta = 0; sta < 2; ++sta) t.addStation(sta, positionSlot(sta, d));
    t.epochs     = 1;
    t.week_first = t.week_last = kWeek;
    t.tow_first  = t.tow_last  = kTow0;
    const std::vector<std::string> lines = paramInventoryTable(t, RxIfbRule{}, "first emitted epoch");
    for (const std::string& l : lines)
        if (l.find("receiver position") != std::string::npos) return l;
    return std::string();
}

}  // namespace

// ===========================================================================================
// 8. The loader
// ===========================================================================================

TEST(StationPositionLoader, DefaultsAreOffWithNoSigma) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("default", networkConfig(kBlockPosture), cfg));
    const NetworkConfig& nc = cfg.getNetworkConfig();
    EXPECT_FALSE(nc.station_position_prior);
    EXPECT_EQ(nc.station_position_sigma_h_m, 0.0);
    EXPECT_EQ(nc.station_position_sigma_u_m, 0.0);
    EXPECT_EQ(nc.station_position_q_h_m2_s, 0.0);
    EXPECT_EQ(nc.station_position_q_u_m2_s, 0.0);
    EXPECT_EQ(nc.station_position_frame, "rate_nnt");
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, nc);
    EXPECT_FALSE(k.pos_prior_on);
    EXPECT_FALSE(k.pos_frame_nnt);
}

TEST(StationPositionLoader, KeysAreReadAndTheKnobsFollow) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("on", networkConfig(onPosture()), cfg));
    const NetworkConfig& nc = cfg.getNetworkConfig();
    EXPECT_TRUE(nc.station_position_prior);
    EXPECT_EQ(nc.station_position_sigma_h_m, kSigH);
    EXPECT_EQ(nc.station_position_sigma_u_m, kSigU);
    EXPECT_EQ(nc.station_position_q_h_m2_s, kQH);
    EXPECT_EQ(nc.station_position_q_u_m2_s, kQU);
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, nc);
    ASSERT_TRUE(k.pl_blk_on);
    EXPECT_TRUE(k.pos_prior_on);
    EXPECT_EQ(k.pos_sigma_h_m, kSigH);
    EXPECT_EQ(k.pos_sigma_u_m, kSigU);
    EXPECT_EQ(k.pos_q_h, kQH);
    EXPECT_EQ(k.pos_q_u, kQU);
    EXPECT_TRUE(k.pos_frame_nnt);
}

TEST(StationPositionLoader, BothBirthSigmasAreRequired) {
    const std::string common = std::string(kBlockPosture) + "    \"station_position_prior\": true,\n";
    GnssConfig no_h;
    EXPECT_FALSE(loadInto("no_h", networkConfig(common + "    \"station_position_sigma_u_m\": 0.10,\n"), no_h));
    GnssConfig no_u;
    EXPECT_FALSE(loadInto("no_u", networkConfig(common + "    \"station_position_sigma_h_m\": 0.05,\n"), no_u));
    GnssConfig zero_h;
    EXPECT_FALSE(loadInto("zero_h", networkConfig(common + "    \"station_position_sigma_h_m\": 0.0,\n"
                                                           "    \"station_position_sigma_u_m\": 0.10,\n"), zero_h));
    GnssConfig neg_u;
    EXPECT_FALSE(loadInto("neg_u", networkConfig(onPosture("-0.10")), neg_u));
}

TEST(StationPositionLoader, AnUpSigmaOfZeroHoldsUp) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("up0", networkConfig(onPosture("0.0")), cfg));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    EXPECT_TRUE(k.pos_prior_on);
    EXPECT_EQ(k.pos_sigma_u_m, 0.0);
}

TEST(StationPositionLoader, NegativeRatesAndAnUnknownFrameAreRefused) {
    GnssConfig neg_q;
    EXPECT_FALSE(loadInto("neg_q", networkConfig(std::string(kBlockPosture)
                                                 + "    \"station_position_q_h_m2_s\": -1e-9,\n"), neg_q));
    GnssConfig neg_qu;
    EXPECT_FALSE(loadInto("neg_qu", networkConfig(std::string(kBlockPosture)
                                                  + "    \"station_position_q_u_m2_s\": -1e-9,\n"), neg_qu));
    GnssConfig bad_frame;
    EXPECT_FALSE(loadInto("bad_frame", networkConfig(onPosture("0.10", "absolute")), bad_frame));
    GnssConfig none;
    ASSERT_TRUE(loadInto("frame_none", networkConfig(onPosture("0.10", "none")), none));
    const NetworkKnobs k = NetworkKnobs::snapshot(none, none.getNetworkConfig());
    EXPECT_TRUE(k.pos_prior_on);
    EXPECT_FALSE(k.pos_frame_nnt);
}

TEST(StationPositionLoader, RefusedWithoutTheStationBlock) {
    // The leveling carry with the coupling but neither the float vehicle nor the F3 block:
    // no block is built, so the prior could never act.
    const std::string no_block =
        "    \"phase_leveling\": true,\n"
        "    \"carry_invariant\": false,\n"
        "    \"carry_conditional_coupling\": true,\n"
        "    \"shared_carry_full_cov\": true,\n";
    GnssConfig base;
    ASSERT_TRUE(loadInto("no_block_off", networkConfig(no_block), base));
    GnssConfig cfg;
    EXPECT_FALSE(loadInto("no_block_on", networkConfig(no_block + priorKeys("0.10", "rate_nnt")), cfg));
}

TEST(StationPositionLoader, OffIgnoresTheSigmas) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("off_sig", networkConfig(std::string(kBlockPosture)
                                                  + "    \"station_position_sigma_h_m\": 0.05,\n"
                                                    "    \"station_position_sigma_u_m\": 0.10,\n"), cfg));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    EXPECT_FALSE(k.pos_prior_on);
    EXPECT_EQ(k.pos_sigma_h_m, 0.0);
    EXPECT_EQ(k.pos_sigma_u_m, 0.0);
    EXPECT_EQ(k.pos_q_h, 0.0);
}

// ===========================================================================================
// 1 to 3. The split: disposition and rotation
// ===========================================================================================

TEST(StationPositionSplit, OffPinsTheCoordinate) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("split_off", networkConfig(kBlockPosture), cfg));
    SplitStation s(kEcef[0]);
    const SplitStation::Out o = s.split(cfg);
    for (std::size_t a = 0; a < 3; ++a) {
        EXPECT_EQ(o.disp[static_cast<std::size_t>(s.pos(a))], PD::Pinned) << a;
        EXPECT_EQ(o.h2local.count(s.pos(a)), 0u) << a;
    }
    EXPECT_EQ(o.disp[static_cast<std::size_t>(s.st.params.clock)], PD::EstimatedLocal);
    EXPECT_EQ(o.A_r.cols(), 1);
}

TEST(StationPositionSplit, OnGivesThreeLocalColumnsRotatedToEastNorthUp) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("split_on", networkConfig(onPosture()), cfg));
    SplitStation s(kEcef[0]);
    const SplitStation::Out o = s.split(cfg);
    ASSERT_EQ(o.A_r.cols(), 4);
    const Eigen::Matrix3d R = enuToEcef(0);
    const Eigen::MatrixXd G_enu = s.G * R;
    for (std::size_t a = 0; a < 3; ++a) {
        EXPECT_EQ(o.disp[static_cast<std::size_t>(s.pos(a))], PD::EstimatedLocal) << a;
        ASSERT_EQ(o.h2local.count(s.pos(a)), 1u) << a;
        const Eigen::Index col = o.h2local.at(s.pos(a));
        EXPECT_LT((o.A_r.col(col) - G_enu.col(static_cast<Eigen::Index>(a))).cwiseAbs().maxCoeff(), 1e-14)
            << a;
    }
    // The clock column is untouched.
    const Eigen::Index clk = o.h2local.at(s.st.params.clock);
    EXPECT_LT((o.A_r.col(clk) - Eigen::VectorXd::Ones(s.G.rows())).cwiseAbs().maxCoeff(), 1e-15);
    // An east, north, up offset predicts what the same offset in ECEF predicts.
    const Eigen::Vector3d d_enu(0.012, -0.021, 0.034);
    EXPECT_LT((G_enu * d_enu - s.G * (R * d_enu)).cwiseAbs().maxCoeff(), 1e-15);
}

TEST(StationPositionSplit, AnUpSigmaOfZeroKeepsUpPinned) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("split_up0", networkConfig(onPosture("0.0")), cfg));
    SplitStation s(kEcef[0]);
    const SplitStation::Out o = s.split(cfg);
    ASSERT_EQ(o.A_r.cols(), 3);   // east, north, clock
    EXPECT_EQ(o.disp[static_cast<std::size_t>(s.pos(0))], PD::EstimatedLocal);
    EXPECT_EQ(o.disp[static_cast<std::size_t>(s.pos(1))], PD::EstimatedLocal);
    EXPECT_EQ(o.disp[static_cast<std::size_t>(s.pos(2))], PD::Pinned);
    EXPECT_EQ(o.h2local.count(s.pos(2)), 0u);
    const Eigen::MatrixXd G_enu = s.G * enuToEcef(0);
    for (std::size_t a = 0; a < 2; ++a)
        EXPECT_LT((o.A_r.col(o.h2local.at(s.pos(a))) - G_enu.col(static_cast<Eigen::Index>(a)))
                      .cwiseAbs().maxCoeff(), 1e-14) << a;
}

TEST(StationPositionSplit, AStationWithoutACoordinateStaysPinned) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("split_noxyz", networkConfig(onPosture()), cfg));
    SplitStation s(Eigen::Vector3d::Zero());
    const SplitStation::Out o = s.split(cfg);
    for (std::size_t a = 0; a < 3; ++a)
        EXPECT_EQ(o.disp[static_cast<std::size_t>(s.pos(a))], PD::Pinned) << a;
    EXPECT_EQ(o.A_r.cols(), 1);
}

TEST(StationPositionRotation, EnuOfIsTheTransposeOfTheRotation) {
    for (int i = 0; i < 3; ++i) {
        const Eigen::Matrix3d R = enuToEcef(i);
        EXPECT_LT((R.transpose() * R - Eigen::Matrix3d::Identity()).cwiseAbs().maxCoeff(), 1e-12) << i;
        const Eigen::Vector3d d_enu(0.010, -0.020, 0.030);
        EXPECT_LT((stationPositionEnuOf(R * d_enu, kEcef[i]) - d_enu).cwiseAbs().maxCoeff(), 1e-15) << i;
        // Up is the ellipsoid normal at the station's latitude and longitude.
        const Coordinates::Llh llh = Coordinates::ecefToLlh(kEcef[i]);
        const Eigen::Vector3d normal(std::cos(llh.lat_rad) * std::cos(llh.lon_rad),
                                     std::cos(llh.lat_rad) * std::sin(llh.lon_rad),
                                     std::sin(llh.lat_rad));
        EXPECT_NEAR(stationPositionEnuOf(normal, kEcef[i])(2), 1.0, 1e-12) << i;
    }
}

TEST(StationPositionRotation, FrameMeanNeedsTwoStations) {
    EXPECT_EQ(stationPositionFrameMean({}).norm(), 0.0);
    EXPECT_EQ(stationPositionFrameMean({Eigen::Vector3d(1.0, 2.0, 3.0)}).norm(), 0.0);
    const Eigen::Vector3d m = stationPositionFrameMean(
        {Eigen::Vector3d(0.003, 0.0, -0.006), Eigen::Vector3d(0.0, 0.006, 0.0), Eigen::Vector3d(0.0, 0.0, 0.003)});
    EXPECT_NEAR(m(0), 0.001, 1e-15);
    EXPECT_NEAR(m(1), 0.002, 1e-15);
    EXPECT_NEAR(m(2), -0.001, 1e-15);
}

// ===========================================================================================
// 4. The birth and backstop rows
// ===========================================================================================

TEST(StationPositionRows, BirthRowsAtZeroWithTheBirthSigmas) {
    PriorRun run("birth", onPosture());
    StationAssembly R = run.slotFor(3);
    run.rows(R);
    ASSERT_EQ(R.A_r.rows(), 3);
    const double want_w[3] = {1.0 / (kSigH * kSigH), 1.0 / (kSigH * kSigH), 1.0 / (kSigU * kSigU)};
    for (Eigen::Index k = 0; k < 3; ++k) {
        EXPECT_EQ(R.A_r(k, k), 1.0) << k;
        EXPECT_EQ(R.A_r.row(k).cwiseAbs().sum(), 1.0) << k;
        EXPECT_NEAR(R.w(k), want_w[k], 1e-9) << k;
        EXPECT_EQ(R.y(k), 0.0) << k;
    }
    ASSERT_EQ(R.row_tags.size(), 3u);
    for (const RowTag& t : R.row_tags) EXPECT_EQ(t.kind, CK::RxPositionPrior);
    EXPECT_EQ(R.pos_birth_rows, 3);
    EXPECT_EQ(R.pos_backstop_rows, 0);
    EXPECT_TRUE(R.pl_pos_present);
    EXPECT_EQ(R.pl_pos[0], 0);
    EXPECT_EQ(R.pl_pos[1], 1);
    EXPECT_EQ(R.pl_pos[2], 2);
}

TEST(StationPositionRows, WithUpHeldTwoRows) {
    PriorRun run("birth_up0", onPosture("0.0"));
    StationAssembly R = run.slotFor(2);   // the split gives up no column
    run.rows(R);
    ASSERT_EQ(R.A_r.rows(), 2);
    EXPECT_NEAR(R.w(0), 1.0 / (kSigH * kSigH), 1e-9);
    EXPECT_NEAR(R.w(1), 1.0 / (kSigH * kSigH), 1e-9);
    EXPECT_EQ(R.pos_birth_rows, 2);
    EXPECT_EQ(R.pl_pos[2], -1);
}

TEST(StationPositionRows, BackstopAtTheCarriedOffsetWhereTheCarryDidNotFold) {
    PriorRun run("backstop", onPosture());
    run.carry(0, /*axis=*/0, 0.012, 1e-6, run.now_s - 60.0);   // east carried, 60 s old
    StationAssembly R = run.slotFor(3);
    run.rows(R);
    ASSERT_EQ(R.A_r.rows(), 3);
    EXPECT_NEAR(R.w(0), 1.0 / (1e-6 + kQH * 60.0), 1e-6);
    EXPECT_EQ(R.y(0), 0.012);   // kept, never reset to the roster
    EXPECT_EQ(R.y(1), 0.0);
    EXPECT_EQ(R.y(2), 0.0);
    EXPECT_EQ(R.pos_backstop_rows, 1);
    EXPECT_EQ(R.pos_birth_rows, 2);
}

TEST(StationPositionRows, NothingOnAFoldedAxis) {
    PriorRun run("folded", onPosture());
    for (int a = 0; a < 3; ++a) run.carry(0, a, 0.01, 1e-6, run.now_s - 30.0);
    StationAssembly R = run.slotFor(3);
    R.pl_pos_folded = {{true, true, false}};
    run.rows(R);
    ASSERT_EQ(R.A_r.rows(), 1);   // up only, as its backstop
    EXPECT_EQ(R.A_r(0, 2), 1.0);
    EXPECT_EQ(R.pos_backstop_rows, 1);
    EXPECT_EQ(R.pos_birth_rows, 0);
    EXPECT_TRUE(R.pl_pos_present);   // the harvest still takes all three
}

TEST(StationPositionRows, NothingWithThePriorOff) {
    PriorRun run("rows_off", kBlockPosture);
    StationAssembly R = run.slotFor(3);
    run.rows(R);
    EXPECT_EQ(R.A_r.rows(), 0);
    EXPECT_TRUE(R.row_tags.empty());
    EXPECT_FALSE(R.pl_pos_present);
    EXPECT_EQ(R.pos_birth_rows, 0);
}

// ===========================================================================================
// 5. The block
// ===========================================================================================

TEST(StationPositionBlock, TheStepPushesEachCarriedAxisAtVarPlusQGap) {
    PriorRun run("blockcols", onPosture());
    run.carry(0, 0, 0.011, 2e-6, run.now_s - 90.0);
    run.carry(0, 1, -0.007, 3e-6, run.now_s - 90.0);
    run.carry(0, 2, 0.025, 5e-6, run.now_s - 90.0);
    StationAssembly R = run.slotFor(3);
    const std::vector<LocalBlockCol> bc = run.blockCols(R, /*inject=*/true);
    ASSERT_EQ(bc.size(), 3u);
    const double var[3] = {2e-6 + kQH * 90.0, 3e-6 + kQH * 90.0, 5e-6 + kQU * 90.0};
    const double val[3] = {0.011, -0.007, 0.025};
    for (std::size_t a = 0; a < 3; ++a) {
        EXPECT_EQ(bc[a].col, static_cast<Eigen::Index>(a));
        EXPECT_EQ(bc[a].x_lin, 0.0);   // the column is the offset itself
        EXPECT_NEAR(bc[a].var_eff, var[a], 1e-18) << a;
        EXPECT_EQ(bc[a].gap, 90.0);
        EXPECT_TRUE(bc[a].is_rx_pos);
        ASSERT_NE(bc[a].lc, nullptr);
        EXPECT_EQ(bc[a].lc->value_abs, val[a]);
        EXPECT_EQ(localBlockColKind(bc[a]), CK::BlockRxPositionCarry);
    }
}

TEST(StationPositionBlock, NoColumnWithoutACarryOrWithoutTheInjection) {
    PriorRun run("blockcols_none", onPosture());
    StationAssembly R = run.slotFor(3);
    EXPECT_TRUE(run.blockCols(R, /*inject=*/true).empty());   // no carry yet: birth rows
    for (int a = 0; a < 3; ++a) run.carry(0, a, 0.01, 1e-6, run.now_s - 30.0);
    StationAssembly R2 = run.slotFor(3);
    EXPECT_TRUE(run.blockCols(R2, /*inject=*/false).empty());  // no block here: backstop rows
    PriorRun off("blockcols_off", kBlockPosture);
    for (int a = 0; a < 3; ++a) off.carry(0, a, 0.01, 1e-6, off.now_s - 30.0);
    StationAssembly R3 = off.slotFor(3);
    EXPECT_TRUE(off.blockCols(R3, /*inject=*/true).empty());
}

TEST(StationPositionBlock, APositionColumnJoinsTheWhitenedBlockWithItsCrossTerms) {
    PosBlockFixture f;
    // Two ambiguity columns, then east, north and up at block indices 2 to 4.
    const std::vector<double> cdiag = {0.040, 0.030, 1e-4, 1e-4, 4e-4};
    const double cross = 2e-5;
    auto blk = makeHarvestBlock(cdiag, cross);
    LocalCarry a0 = makeCarry(2.00, cdiag[0], blk, 0);
    LocalCarry a1 = makeCarry(2.25, cdiag[1], blk, 1);
    LocalCarry pe = makeCarry(0.011, cdiag[2], blk, 2);
    LocalCarry pn = makeCarry(-0.007, cdiag[3], blk, 3);
    LocalCarry pu = makeCarry(0.025, cdiag[4], blk, 4);
    const std::vector<LocalBlockCol> bc = {
        LocalBlockCol{0, 0.5, &a0, cdiag[0], 30.0, 1.0},
        LocalBlockCol{1, -0.25, &a1, cdiag[1], 30.0, 1.0},
        positionCol(2, &pe, cdiag[2]), positionCol(3, &pn, cdiag[3]), positionCol(4, &pu, cdiag[4])};
    auto cb = f.make();
    ASSERT_TRUE(cb.buildLocalBlock(bc));
    ASSERT_EQ(pendingRows(cb).size(), 5u);
    EXPECT_EQ(f.R.pl_blk_pos_cols, 3);
    EXPECT_TRUE(f.R.pos_refused.empty());
    for (std::size_t k = 0; k < 5; ++k)
        EXPECT_EQ(pendingRows(cb)[k].tag.kind, k < 2 ? CK::BlockAmbiguityCarry : CK::BlockRxPositionCarry) << k;
    // Sigma carries the harvested cross terms between the offsets and the ambiguities.
    const Eigen::MatrixXd& S = f.R.pl_blk.Sigma;
    ASSERT_EQ(S.rows(), 5);
    for (int k = 0; k < 5; ++k) EXPECT_DOUBLE_EQ(S(k, k), cdiag[static_cast<std::size_t>(k)]);
    for (int k = 0; k < 2; ++k)
        for (int p = 2; p < 5; ++p) {
            EXPECT_DOUBLE_EQ(S(p, k), cross);
            EXPECT_DOUBLE_EQ(S(k, p), cross);
        }
    // The emitted rows are L^-1 [I | M | y] for this Sigma, with y = value - 0 on an offset.
    const Eigen::MatrixXd L = Eigen::LLT<Eigen::MatrixXd>(S).matrixL();
    Eigen::MatrixXd Hr = Eigen::MatrixXd::Zero(5, f.R.A_r.cols());
    Eigen::MatrixXd Hs = Eigen::MatrixXd::Zero(5, f.R.A_s.cols());
    Eigen::VectorXd z(5);
    const std::vector<PendingRow> pending = pendingRows(cb);
    for (int k = 0; k < 5; ++k) {
        for (const auto& lc : pending[static_cast<std::size_t>(k)].local) Hr(k, lc.first) = lc.second;
        for (const auto& sc : pending[static_cast<std::size_t>(k)].shared) Hs(k, sc.first) = sc.second;
        z(k) = pending[static_cast<std::size_t>(k)].y;
    }
    Eigen::MatrixXd Hr_raw = Eigen::MatrixXd::Zero(5, f.R.A_r.cols());
    Eigen::MatrixXd Hs_raw = Eigen::MatrixXd::Zero(5, f.R.A_s.cols());
    Eigen::VectorXd z_raw(5);
    for (int k = 0; k < 5; ++k) {
        const LocalBlockCol& c = bc[static_cast<std::size_t>(k)];
        Hr_raw(k, c.col) = 1.0;
        Hs_raw(k, f.clk_col) = 0.8;
        z_raw(k) = (c.lc->value_abs - c.x_lin) + 0.8 * 1.5;
    }
    EXPECT_LT((L * Hr - Hr_raw).cwiseAbs().maxCoeff(), 1e-12);
    EXPECT_LT((L * Hs - Hs_raw).cwiseAbs().maxCoeff(), 1e-12);
    EXPECT_LT((L * z - z_raw).cwiseAbs().maxCoeff(), 1e-12);
}

TEST(StationPositionBlock, ARefusedColumnIsRecordedForTheBackstop) {
    PosBlockFixture f;
    const std::vector<double> cdiag = {0.040, 0.030, 1e-4};
    auto blk = makeHarvestBlock(cdiag, 1e-5);
    LocalCarry a0 = makeCarry(2.00, cdiag[0], blk, 0);
    LocalCarry a1 = makeCarry(2.25, cdiag[1], blk, 1);
    LocalCarry pe = makeCarry(std::numeric_limits<double>::quiet_NaN(), cdiag[2], blk, 2);
    auto cb = f.make();
    ASSERT_TRUE(cb.buildLocalBlock({LocalBlockCol{0, 0.5, &a0, cdiag[0], 30.0, 1.0},
                                    LocalBlockCol{1, -0.25, &a1, cdiag[1], 30.0, 1.0},
                                    positionCol(2, &pe, cdiag[2])}));
    ASSERT_EQ(f.R.pos_refused.size(), 1u);
    EXPECT_EQ(f.R.pos_refused[0], 2);
    EXPECT_EQ(f.R.pl_blk_pos_cols, 0);
    EXPECT_EQ(pendingRows(cb).size(), 2u);   // the ambiguities' rows only
}

// ===========================================================================================
// 6. The harvest and the frame condition
// ===========================================================================================

TEST(StationPositionFrame, TheFrameSetsMeanChangeIsRemoved) {
    FrameBench b("nnt", "rate_nnt");
    const Eigen::Vector3d a0(0.010, -0.004, 0.020), b0(-0.006, 0.012, -0.015);
    b.harvest(kTow0, {a0, b0, std::nullopt});
    // The first harvest: no station was stamped before it, so no frame set.
    EXPECT_EQ(b.counters().n_pos_frame_epochs, 0);
    EXPECT_EQ(b.counters().n_pos_stash, 6);
    EXPECT_LT((b.offset(0) - a0).cwiseAbs().maxCoeff(), 1e-15);
    EXPECT_LT((b.offset(1) - b0).cwiseAbs().maxCoeff(), 1e-15);
    EXPECT_NEAR(b.variance(0, 0), 1e-6, 1e-12);

    const Eigen::Vector3d a1(0.013, -0.001, 0.026), b1(-0.002, 0.015, -0.011), c1(0.030, 0.0, -0.050);
    b.harvest(kTow0 + kEpochS, {a1, b1, c1});
    ASSERT_EQ(b.counters().n_pos_frame_epochs, 1);
    // The frame set (AAAA and BBBB) has no mean change left, in ECEF.
    const Eigen::Vector3d dA = enuToEcef(0) * (b.offset(0) - a0);
    const Eigen::Vector3d dB = enuToEcef(1) * (b.offset(1) - b0);
    EXPECT_LT((dA + dB).cwiseAbs().maxCoeff(), 1e-12);
    // The removed mean: the mean of the raw changes.
    const Eigen::Vector3d m = 0.5 * (enuToEcef(0) * (a1 - a0) + enuToEcef(1) * (b1 - b0));
    ASSERT_EQ(b.counters().pos_frame_removed_m.size(), 1u);
    EXPECT_NEAR(b.counters().pos_frame_removed_m[0], m.norm(), 1e-12);
    EXPECT_NEAR(b.counters().pos_frame_max_m, m.norm(), 1e-12);
    EXPECT_EQ(b.counters().n_pos_frame_over_01mm, m.norm() > 1e-4 ? 1 : 0);
    // The joining station CCCC is harvested now, so the same mean is removed from it.
    EXPECT_LT((b.offset(2) - (c1 - stationPositionEnuOf(m, kEcef[2]))).cwiseAbs().maxCoeff(), 1e-12);
}

TEST(StationPositionFrame, AJoiningStationMovesTheOthersNotAtAll) {
    const Eigen::Vector3d a0(0.010, -0.004, 0.020), b0(-0.006, 0.012, -0.015);
    const Eigen::Vector3d a1(0.013, -0.001, 0.026), b1(-0.002, 0.015, -0.011);
    FrameBench small("join_small", "rate_nnt");
    FrameBench large("join_large", "rate_nnt");
    for (FrameBench* b : {&small, &large}) b->harvest(kTow0, {a0, b0, std::nullopt});
    small.harvest(kTow0 + kEpochS, {a1, b1, Eigen::Vector3d(0.001, 0.001, 0.001)});
    large.harvest(kTow0 + kEpochS, {a1, b1, Eigen::Vector3d(5.0, -5.0, 9.0)});
    for (int i = 0; i < 2; ++i)
        for (Eigen::Index a = 0; a < 3; ++a)
            EXPECT_DOUBLE_EQ(small.offset(i)(a), large.offset(i)(a)) << i << " " << a;
}

TEST(StationPositionFrame, ALeavingStationKeepsItsEntryAndMovesNothing) {
    FrameBench b("leave", "rate_nnt");
    const Eigen::Vector3d a0(0.010, -0.004, 0.020), b0(-0.006, 0.012, -0.015), c0(0.002, 0.003, -0.004);
    b.harvest(kTow0, {a0, b0, c0});
    b.harvest(kTow0 + kEpochS, {a0 + Eigen::Vector3d(0.001, 0.0, 0.0), b0, c0});
    const Eigen::Vector3d A1 = b.offset(0), B1 = b.offset(1), C1 = b.offset(2);
    // BBBB leaves: its entry is kept as it was; AAAA and CCCC are the frame set.
    const Eigen::Vector3d a2(0.004, 0.006, 0.011), c2(-0.003, 0.009, 0.001);
    b.harvest(kTow0 + 2.0 * kEpochS, {a2, std::nullopt, c2});
    EXPECT_EQ(b.counters().n_pos_frame_epochs, 2);
    for (Eigen::Index a = 0; a < 3; ++a) EXPECT_EQ(b.offset(1)(a), B1(a)) << a;
    const Eigen::Vector3d dA = enuToEcef(0) * (b.offset(0) - A1);
    const Eigen::Vector3d dC = enuToEcef(2) * (b.offset(2) - C1);
    EXPECT_LT((dA + dC).cwiseAbs().maxCoeff(), 1e-12);
}

TEST(StationPositionFrame, NoneRemovesNothing) {
    FrameBench b("none", "none");
    const Eigen::Vector3d a0(0.010, -0.004, 0.020), b0(-0.006, 0.012, -0.015);
    const Eigen::Vector3d a1(0.013, -0.001, 0.026), b1(-0.002, 0.015, -0.011);
    b.harvest(kTow0, {a0, b0, std::nullopt});
    b.harvest(kTow0 + kEpochS, {a1, b1, std::nullopt});
    EXPECT_EQ(b.counters().n_pos_frame_epochs, 0);
    EXPECT_TRUE(b.counters().pos_frame_removed_m.empty());
    EXPECT_LT((b.offset(0) - a1).cwiseAbs().maxCoeff(), 1e-15);
    EXPECT_LT((b.offset(1) - b1).cwiseAbs().maxCoeff(), 1e-15);
}

// ===========================================================================================
// 1 and 2. The registry and the inventory
// ===========================================================================================

TEST(StationPositionRegistry, OffHeldOnCarriedInTheBlock) {
    GnssConfig off;
    ASSERT_TRUE(loadInto("reg_off", networkConfig(kBlockPosture), off));
    const NetworkKnobs koff = NetworkKnobs::snapshot(off, off.getNetworkConfig());
    const NetworkParamRegistry roff = NetworkParamRegistry::build(koff, off);
    const ParamSpec& p0 = roff.spec(NetworkParamKind::RxPosition);
    EXPECT_FALSE(p0.estimated);
    EXPECT_FALSE(p0.carried);
    EXPECT_EQ(p0.q_rule, ParamQRule::None);
    EXPECT_EQ(p0.route, ParamRoute::NotCarried);

    GnssConfig on;
    ASSERT_TRUE(loadInto("reg_on", networkConfig(onPosture()), on));
    const NetworkKnobs kon = NetworkKnobs::snapshot(on, on.getNetworkConfig());
    const NetworkParamRegistry ron = NetworkParamRegistry::build(kon, on);
    const ParamSpec& p1 = ron.spec(NetworkParamKind::RxPosition);
    EXPECT_TRUE(p1.estimated);
    EXPECT_TRUE(p1.carried);
    EXPECT_EQ(p1.q, kQH);
    EXPECT_EQ(p1.q_rule, ParamQRule::RandomWalk);
    EXPECT_NEAR(p1.birth_var_m2, kSigH * kSigH, 1e-15);
    EXPECT_TRUE(std::isinf(p1.gap_horizon_s));   // a position outlives a data gap
    EXPECT_EQ(p1.route, ParamRoute::LocalBlock);
}

TEST(StationPositionInventory, TheNoteFollowsTheDisposition) {
    const std::string pinned = positionLine(PD::Pinned);
    ASSERT_FALSE(pinned.empty());
    EXPECT_NE(pinned.find("pinned: held at the roster coordinate"), std::string::npos) << pinned;
    const std::string carried = positionLine(PD::EstimatedLocal);
    ASSERT_FALSE(carried.empty());
    EXPECT_NE(carried.find("carried in the station block"), std::string::npos) << carried;
    EXPECT_NE(carried.find("network.station_position_prior"), std::string::npos) << carried;
}

// ===========================================================================================
// The stations at their own sigmas (network.station_position_sigma_by_station)
// ===========================================================================================

namespace {

/// The list entry of one station at its own sigmas.
std::string ownSigmaEntry(const std::string& station, const std::string& sigma_h, const std::string& sigma_u) {
    return "{ \"station\": \"" + station + "\", \"sigma_h_m\": " + sigma_h + ", \"sigma_u_m\": " + sigma_u + " }";
}

/// The key with @p entries (already formatted, comma separated).
std::string ownSigmaKey(const std::string& entries) {
    return "    \"station_position_sigma_by_station\": [ " + entries + " ],\n";
}

constexpr double kOwnH = 0.20;   // the own sigmas of the cases
constexpr double kOwnU = 0.30;

}  // namespace

TEST(StationPositionOwnSigma, TheListIsReadAndTheKnobsFollow) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("own_on", networkConfig(onPosture() + ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "0.30"))),
                         cfg));
    const NetworkConfig& nc = cfg.getNetworkConfig();
    ASSERT_EQ(nc.station_position_sigma_by_station.size(), 1u);
    EXPECT_EQ(nc.station_position_sigma_by_station[0].station, "BBBB");
    EXPECT_EQ(nc.station_position_sigma_by_station[0].sigma_h_m, kOwnH);
    EXPECT_EQ(nc.station_position_sigma_by_station[0].sigma_u_m, kOwnU);
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, nc);
    ASSERT_EQ(k.pos_sigma_by_station.size(), 1u);
    ASSERT_NE(stationPositionOwnSigma(k, "BBBB"), nullptr);
    EXPECT_EQ(stationPositionOwnSigma(k, "AAAA"), nullptr);
    const double now = nowOf(kTow0);
    EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 0, now), kOwnH);
    EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 1, now), kOwnH);
    EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 2, now), kOwnU);
    EXPECT_EQ(stationPositionBirthSigma(k, "AAAA", 0, now), kSigH);
    EXPECT_EQ(stationPositionBirthSigma(k, "AAAA", 2, now), kSigU);
    // Without a start time the station is open from the first epoch and never takes an opening step.
    EXPECT_NE(stationPositionOpened(k, "BBBB", now), nullptr);
    EXPECT_EQ(stationPositionOpeningVar(k, "BBBB", 0, now - 30.0, now), 0.0);
}

TEST(StationPositionOwnSigma, EmptyByDefaultAndIgnoredWithThePriorOff) {
    GnssConfig on;
    ASSERT_TRUE(loadInto("own_default", networkConfig(onPosture()), on));
    EXPECT_TRUE(on.getNetworkConfig().station_position_sigma_by_station.empty());
    EXPECT_TRUE(NetworkKnobs::snapshot(on, on.getNetworkConfig()).pos_sigma_by_station.empty());
    GnssConfig off;
    ASSERT_TRUE(loadInto("own_off", networkConfig(std::string(kBlockPosture)
                                                  + ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "0.30"))), off));
    EXPECT_TRUE(off.getNetworkConfig().station_position_sigma_by_station.empty());
    EXPECT_TRUE(NetworkKnobs::snapshot(off, off.getNetworkConfig()).pos_sigma_by_station.empty());
}

TEST(StationPositionOwnSigma, MalformedEntriesAreRefused) {
    const std::string on = onPosture();
    auto refused = [&](const std::string& tag, const std::string& key) {
        GnssConfig cfg;
        return !loadInto(tag, networkConfig(on + key), cfg);
    };
    EXPECT_TRUE(refused("own_obj", "    \"station_position_sigma_by_station\": { \"station\": \"BBBB\" },\n"));
    EXPECT_TRUE(refused("own_noh", ownSigmaKey("{ \"station\": \"BBBB\", \"sigma_u_m\": 0.3 }")));
    EXPECT_TRUE(refused("own_extra", ownSigmaKey("{ \"station\": \"BBBB\", \"sigma_h_m\": 0.2, \"sigma_u_m\": 0.3, "
                                                 "\"q\": 1 }")));
    EXPECT_TRUE(refused("own_h0", ownSigmaKey(ownSigmaEntry("BBBB", "0.0", "0.30"))));
    EXPECT_TRUE(refused("own_uneg", ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "-0.1"))));
    EXPECT_TRUE(refused("own_u0", ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "0.0"))));   // the network carries up
    EXPECT_TRUE(refused("own_unknown", ownSigmaKey(ownSigmaEntry("ZZZZ", "0.20", "0.30"))));
    EXPECT_TRUE(refused("own_twice", ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "0.30") + ", "
                                                 + ownSigmaEntry("BBBB", "0.10", "0.30"))));
    // With up held for the network, a listed station holds it too.
    GnssConfig held;
    EXPECT_FALSE(loadInto("own_upheld_bad",
                          networkConfig(onPosture("0.0") + ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "0.30"))), held));
    GnssConfig held_ok;
    EXPECT_TRUE(loadInto("own_upheld_ok",
                         networkConfig(onPosture("0.0") + ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "0.0"))), held_ok));
}

TEST(StationPositionOwnSigma, BirthRowsAtTheStationsOwnSigmas) {
    PriorRun run("own_birth", onPosture() + ownSigmaKey(ownSigmaEntry("AAAA", "0.20", "0.30")));
    StationAssembly R = run.slotFor(3);
    run.rows(R);
    ASSERT_EQ(R.A_r.rows(), 3);
    const double want_w[3] = {1.0 / (kOwnH * kOwnH), 1.0 / (kOwnH * kOwnH), 1.0 / (kOwnU * kOwnU)};
    for (Eigen::Index k = 0; k < 3; ++k) {
        EXPECT_NEAR(R.w(k), want_w[k], 1e-9) << k;
        EXPECT_EQ(R.y(k), 0.0) << k;
    }
    EXPECT_EQ(R.pos_birth_rows, 3);
    EXPECT_EQ(R.pos_own_birth_rows, 3);
}

TEST(StationPositionOwnSigma, AnUnlistedStationKeepsTheNetworksSigmas) {
    PriorRun run("own_other", onPosture() + ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "0.30")));
    StationAssembly R = run.slotFor(3);
    run.rows(R);   // station AAAA
    ASSERT_EQ(R.A_r.rows(), 3);
    EXPECT_NEAR(R.w(0), 1.0 / (kSigH * kSigH), 1e-9);
    EXPECT_NEAR(R.w(2), 1.0 / (kSigU * kSigU), 1e-9);
    EXPECT_EQ(R.pos_birth_rows, 3);
    EXPECT_EQ(R.pos_own_birth_rows, 0);
}

TEST(StationPositionOwnSigma, AListedStationIsOutOfTheFrameSet) {
    const std::string own = ownSigmaKey(ownSigmaEntry("CCCC", "0.20", "0.30"));
    const Eigen::Vector3d a0(0.010, -0.004, 0.020), b0(-0.006, 0.012, -0.015), c0(0.002, 0.003, -0.004);
    const Eigen::Vector3d a1(0.013, -0.001, 0.026), b1(-0.002, 0.015, -0.011);
    FrameBench small("own_frame_small", "rate_nnt", own);
    FrameBench large("own_frame_large", "rate_nnt", own);
    for (FrameBench* b : {&small, &large}) b->harvest(kTow0, {a0, b0, c0});
    const Eigen::Vector3d c1_small = c0 + Eigen::Vector3d(0.001, 0.001, 0.001);
    const Eigen::Vector3d c1_large = c0 + Eigen::Vector3d(0.050, -0.030, 0.080);
    small.harvest(kTow0 + kEpochS, {a1, b1, c1_small});
    large.harvest(kTow0 + kEpochS, {a1, b1, c1_large});
    // CCCC was carried before, yet its learning moves AAAA and BBBB not at all.
    for (int i = 0; i < 2; ++i)
        for (Eigen::Index a = 0; a < 3; ++a)
            EXPECT_DOUBLE_EQ(small.offset(i)(a), large.offset(i)(a)) << i << " " << a;
    // The frame set is AAAA and BBBB: no mean change left there.
    const Eigen::Vector3d dA = enuToEcef(0) * (large.offset(0) - a0);
    const Eigen::Vector3d dB = enuToEcef(1) * (large.offset(1) - b0);
    EXPECT_LT((dA + dB).cwiseAbs().maxCoeff(), 1e-12);
    // The frame set's mean is still removed from CCCC.
    const Eigen::Vector3d m = 0.5 * (enuToEcef(0) * (a1 - a0) + enuToEcef(1) * (b1 - b0));
    EXPECT_LT((large.offset(2) - (c1_large - stationPositionEnuOf(m, kEcef[2]))).cwiseAbs().maxCoeff(), 1e-12);
}

TEST(StationPositionOwnSigma, TheRegistryNamesTheListedStations) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("own_reg", networkConfig(onPosture() + ownSigmaKey(ownSigmaEntry("BBBB", "0.20", "0.30"))),
                         cfg));
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
    const NetworkParamRegistry r = NetworkParamRegistry::build(k, cfg);
    const ParamSpec& p = r.spec(NetworkParamKind::RxPosition);
    EXPECT_NEAR(p.birth_var_m2, kSigH * kSigH, 1e-15);   // the network's, as stated for every station
    EXPECT_NE(p.source.find("own birth sigmas at 1 station(s)"), std::string::npos) << p.source;
    EXPECT_NE(p.source.find("network.station_position_sigma_by_station"), std::string::npos) << p.source;
}

// ===========================================================================================
// The start time of a station opened during the run (the entry's "from_tow")
// ===========================================================================================

namespace {

/// The list entry of one station opened at second @p from of the week.
std::string openFromEntry(const std::string& station, const std::string& sigma_h, const std::string& sigma_u,
                          const std::string& from) {
    return "{ \"station\": \"" + station + "\", \"sigma_h_m\": " + sigma_h + ", \"sigma_u_m\": " + sigma_u
           + ", \"from_tow\": " + from + " }";
}

/// The knobs of a configuration with @p entries in the list.
NetworkKnobs openFromKnobs(const std::string& tag, const std::string& entries) {
    GnssConfig cfg;
    EXPECT_TRUE(loadInto(tag, networkConfig(onPosture() + ownSigmaKey(entries)), cfg));
    return NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig());
}

}  // namespace

TEST(StationPositionOpenFrom, TheStartTimeIsReadAndOptional) {
    GnssConfig cfg;
    ASSERT_TRUE(loadInto("open_from_read",
                         networkConfig(onPosture() + ownSigmaKey(openFromEntry("BBBB", "0.20", "0.30", "352860")
                                                                 + ", " + ownSigmaEntry("CCCC", "0.20", "0.30"))),
                         cfg));
    const NetworkConfig& nc = cfg.getNetworkConfig();
    ASSERT_EQ(nc.station_position_sigma_by_station.size(), 2u);
    EXPECT_EQ(nc.station_position_sigma_by_station[0].from_tow_s, 352860.0);
    EXPECT_LT(nc.station_position_sigma_by_station[1].from_tow_s, 0.0);   // absent: from the first epoch
    const NetworkKnobs k = NetworkKnobs::snapshot(cfg, nc);
    ASSERT_EQ(k.pos_sigma_by_station.size(), 2u);
    EXPECT_EQ(k.pos_sigma_by_station[0].from_tow_s, 352860.0);
}

TEST(StationPositionOpenFrom, MalformedStartTimesAreRefused) {
    const std::string on = onPosture();
    auto refused = [&](const std::string& tag, const std::string& entry) {
        GnssConfig cfg;
        return !loadInto(tag, networkConfig(on + ownSigmaKey(entry)), cfg);
    };
    EXPECT_TRUE(refused("open_from_neg", openFromEntry("BBBB", "0.20", "0.30", "-1")));
    EXPECT_TRUE(refused("open_from_week", openFromEntry("BBBB", "0.20", "0.30", "604800")));
    EXPECT_TRUE(refused("open_from_text", openFromEntry("BBBB", "0.20", "0.30", "\"02:00\"")));
    EXPECT_TRUE(refused("open_from_extra", "{ \"station\": \"BBBB\", \"sigma_h_m\": 0.2, \"sigma_u_m\": 0.3, "
                                           "\"from_tow\": 352860, \"q\": 1 }"));
    GnssConfig ok;
    EXPECT_TRUE(loadInto("open_from_zero", networkConfig(on + ownSigmaKey(openFromEntry("BBBB", "0.20", "0.30", "0"))),
                         ok));
}

TEST(StationPositionOpenFrom, TheNetworksSigmasUntilTheStartAndTheOwnFromIt) {
    const double t_open = kTow0 + 2.0 * kEpochS;
    const NetworkKnobs k = openFromKnobs("open_from_sigma",
                                         openFromEntry("BBBB", "0.20", "0.30", std::to_string(t_open)));
    for (double tow : {kTow0, kTow0 + kEpochS}) {
        EXPECT_EQ(stationPositionOpened(k, "BBBB", nowOf(tow)), nullptr) << tow;
        EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 0, nowOf(tow)), kSigH) << tow;
        EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 2, nowOf(tow)), kSigU) << tow;
    }
    for (double tow : {t_open, t_open + kEpochS, t_open - 0.1}) {   // within the quarter-second tolerance too
        EXPECT_NE(stationPositionOpened(k, "BBBB", nowOf(tow)), nullptr) << tow;
        EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 0, nowOf(tow)), kOwnH) << tow;
        EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 2, nowOf(tow)), kOwnU) << tow;
    }
    EXPECT_EQ(stationPositionBirthSigma(k, "AAAA", 0, nowOf(t_open)), kSigH);   // an unlisted station
    EXPECT_NEAR(stationPositionOpenTimeS(k, k.pos_sigma_by_station[0], nowOf(kTow0)), nowOf(t_open), 1e-9);
}

TEST(StationPositionOpenFrom, TheOpeningStepIsTakenOnceWhenTheStartFallsInTheGap) {
    const double t_open = kTow0 + 2.0 * kEpochS;
    const NetworkKnobs k = openFromKnobs("open_from_once",
                                         openFromEntry("BBBB", "0.20", "0.30", std::to_string(t_open)));
    const double before = nowOf(kTow0 + kEpochS), at = nowOf(t_open), after = nowOf(t_open + kEpochS);
    EXPECT_EQ(stationPositionOpeningVar(k, "BBBB", 0, nowOf(kTow0), before), 0.0);        // not reached
    EXPECT_NEAR(stationPositionOpeningVar(k, "BBBB", 0, before, at), kOwnH * kOwnH, 1e-15);   // crossed now
    EXPECT_NEAR(stationPositionOpeningVar(k, "BBBB", 1, before, at), kOwnH * kOwnH, 1e-15);
    EXPECT_NEAR(stationPositionOpeningVar(k, "BBBB", 2, before, at), kOwnU * kOwnU, 1e-15);
    EXPECT_EQ(stationPositionOpeningVar(k, "BBBB", 0, at, after), 0.0);                   // taken already
    EXPECT_NEAR(stationPositionOpeningVar(k, "BBBB", 0, nowOf(kTow0), after), kOwnH * kOwnH, 1e-15);   // after a gap
    EXPECT_EQ(stationPositionOpeningVar(k, "AAAA", 0, before, at), 0.0);                  // an unlisted station
}

TEST(StationPositionOpenFrom, TheBlockColumnTakesTheOpeningStep) {
    const double t_open = kTow0 + kEpochS;
    PriorRun run("open_from_block", onPosture() + ownSigmaKey(openFromEntry("AAAA", "0.20", "0.30",
                                                                            std::to_string(t_open))));
    // At kTow0, before the start: var plus q times the gap.
    run.carry(0, 0, 0.011, 2e-6, run.now_s - kEpochS);
    run.carry(0, 2, 0.025, 5e-6, run.now_s - kEpochS);
    StationAssembly R0 = run.slotFor(3);
    std::vector<LocalBlockCol> bc = run.blockCols(R0, /*inject=*/true);
    ASSERT_EQ(bc.size(), 2u);
    EXPECT_NEAR(bc[0].var_eff, 2e-6 + kQH * kEpochS, 1e-18);
    EXPECT_NEAR(bc[1].var_eff, 5e-6 + kQU * kEpochS, 1e-18);
    // At the start, the carry last harvested before it: plus the own sigma squared.
    const double last = run.now_s;
    run.epoch(t_open);
    run.carry(0, 0, 0.011, 2e-6, last);
    run.carry(0, 2, 0.025, 5e-6, last);
    StationAssembly R1 = run.slotFor(3);
    bc = run.blockCols(R1, /*inject=*/true);
    ASSERT_EQ(bc.size(), 2u);
    EXPECT_NEAR(bc[0].var_eff, 2e-6 + kQH * kEpochS + kOwnH * kOwnH, 1e-15);
    EXPECT_NEAR(bc[1].var_eff, 5e-6 + kQU * kEpochS + kOwnU * kOwnU, 1e-15);
    EXPECT_EQ(bc[0].lc->value_abs, 0.011);   // the learned offset is kept
    // An epoch later, the carry stamped at the start: the step is not taken again.
    const double last2 = run.now_s;
    run.epoch(t_open + kEpochS);
    run.carry(0, 0, 0.011, 2e-6, last2);
    run.carry(0, 2, 0.025, 5e-6, last2);
    StationAssembly R2 = run.slotFor(3);
    bc = run.blockCols(R2, /*inject=*/true);
    ASSERT_EQ(bc.size(), 2u);
    EXPECT_NEAR(bc[0].var_eff, 2e-6 + kQH * kEpochS, 1e-18);
    EXPECT_NEAR(bc[1].var_eff, 5e-6 + kQU * kEpochS, 1e-18);
}

TEST(StationPositionOpenFrom, TheBackstopRowTakesTheOpeningStepAndBirthsFollowTheStart) {
    const double t_open = kTow0 + kEpochS;
    PriorRun run("open_from_backstop", onPosture() + ownSigmaKey(openFromEntry("AAAA", "0.20", "0.30",
                                                                               std::to_string(t_open))));
    // Before the start: births at the network's sigmas, none at the own.
    StationAssembly R0 = run.slotFor(3);
    run.rows(R0);
    ASSERT_EQ(R0.A_r.rows(), 3);
    EXPECT_NEAR(R0.w(0), 1.0 / (kSigH * kSigH), 1e-9);
    EXPECT_NEAR(R0.w(2), 1.0 / (kSigU * kSigU), 1e-9);
    EXPECT_EQ(R0.pos_own_birth_rows, 0);
    // At the start: east carried (backstop, grown by the own sigma squared), north and up born at the own sigmas.
    const double last = run.now_s;
    run.epoch(t_open);
    run.carry(0, 0, 0.012, 1e-6, last);
    StationAssembly R1 = run.slotFor(3);
    run.rows(R1);
    ASSERT_EQ(R1.A_r.rows(), 3);
    EXPECT_NEAR(R1.w(0), 1.0 / (1e-6 + kQH * kEpochS + kOwnH * kOwnH), 1e-9);
    EXPECT_EQ(R1.y(0), 0.012);
    EXPECT_NEAR(R1.w(1), 1.0 / (kOwnH * kOwnH), 1e-9);
    EXPECT_NEAR(R1.w(2), 1.0 / (kOwnU * kOwnU), 1e-9);
    EXPECT_EQ(R1.pos_backstop_rows, 1);
    EXPECT_EQ(R1.pos_birth_rows, 2);
    EXPECT_EQ(R1.pos_own_birth_rows, 2);
}

TEST(StationPositionOpenFrom, TheStationIsInTheFrameSetUntilItsStartAndOutFromIt) {
    const double t_open = kTow0 + 2.0 * kEpochS;
    const std::string own = ownSigmaKey(openFromEntry("CCCC", "0.20", "0.30", std::to_string(t_open)));
    const Eigen::Vector3d a0(0.010, -0.004, 0.020), b0(-0.006, 0.012, -0.015), c0(0.002, 0.003, -0.004);
    const Eigen::Vector3d a1(0.013, -0.001, 0.026), b1(-0.002, 0.015, -0.011);
    const Eigen::Vector3d a2(0.015, 0.001, 0.027), b2(-0.001, 0.016, -0.010);
    const Eigen::Vector3d c1 = c0 + Eigen::Vector3d(0.001, 0.001, 0.001);
    const Eigen::Vector3d c_small = c1 + Eigen::Vector3d(0.001, -0.001, 0.002);
    const Eigen::Vector3d c_large = c1 + Eigen::Vector3d(0.050, -0.030, 0.080);
    // Before the start, CCCC is in the frame set: a different change of CCCC moves AAAA.
    FrameBench in_s("open_from_in_s", "rate_nnt", own), in_l("open_from_in_l", "rate_nnt", own);
    for (FrameBench* b : {&in_s, &in_l}) b->harvest(kTow0, {a0, b0, c0});
    in_s.harvest(kTow0 + kEpochS, {a1, b1, c_small});
    in_l.harvest(kTow0 + kEpochS, {a1, b1, c_large});
    EXPECT_GT((in_s.offset(0) - in_l.offset(0)).cwiseAbs().maxCoeff(), 1e-3);
    EXPECT_EQ(in_l.counters().n_pos_open_axes, 0);
    // From the start, CCCC is out: a different change of CCCC moves AAAA and BBBB not at all.
    FrameBench out_s("open_from_out_s", "rate_nnt", own), out_l("open_from_out_l", "rate_nnt", own);
    for (FrameBench* b : {&out_s, &out_l}) {
        b->harvest(kTow0, {a0, b0, c0});
        b->harvest(kTow0 + kEpochS, {a1, b1, c1});
    }
    out_s.harvest(t_open, {a2, b2, c_small});
    out_l.harvest(t_open, {a2, b2, c_large});
    for (int i = 0; i < 2; ++i)
        for (Eigen::Index a = 0; a < 3; ++a)
            EXPECT_DOUBLE_EQ(out_s.offset(i)(a), out_l.offset(i)(a)) << i << " " << a;
    // The opening is counted once, with the station's line for the run end.
    EXPECT_EQ(out_l.counters().n_pos_open_axes, 3);
    ASSERT_EQ(out_l.counters().pos_open_events.size(), 1u);
    EXPECT_NE(out_l.counters().pos_open_events[0].find("CCCC"), std::string::npos);
    out_l.harvest(t_open + kEpochS, {a2, b2, c_large});
    EXPECT_EQ(out_l.counters().n_pos_open_axes, 3);
}

namespace {

/// The knobs of a configuration with @p entries in the list, the run's first epoch at @p run_start_s.
NetworkKnobs openFromKnobsAt(const std::string& tag, const std::string& entries, double run_start_s) {
    GnssConfig cfg;
    EXPECT_TRUE(loadInto(tag, networkConfig(onPosture() + ownSigmaKey(entries)), cfg));
    return NetworkKnobs::snapshot(cfg, cfg.getNetworkConfig(), run_start_s);
}

}  // namespace

TEST(StationPositionOpenWeekRoll, TheStartTimeIsASecondOfTheRunsFirstWeekAndStaysOpenAcrossTheRoll) {
    // The run starts on the week's last day (day 6, 21:00) and runs across the roll; BBBB opens at 22:00.
    const double start_tow = 6.0 * 86400.0 + 21.0 * 3600.0;
    const double t_open = start_tow + 3600.0;
    const NetworkKnobs k = openFromKnobsAt("open_roll", openFromEntry("BBBB", "0.20", "0.30", std::to_string(t_open)),
                                           nowOf(start_tow));
    EXPECT_NEAR(stationPositionOpenTimeS(k, k.pos_sigma_by_station[0], nowOf(start_tow)), nowOf(t_open), 1e-9);
    EXPECT_EQ(stationPositionOpened(k, "BBBB", nowOf(start_tow)), nullptr);
    EXPECT_NE(stationPositionOpened(k, "BBBB", nowOf(t_open)), nullptr);
    // After the roll: the same opening time, still open (the week of the epoch would put it a week later).
    const double after_roll = TimeUtils::continuousGpsSeconds(GnssTime{kWeek + 1, 1800.0});
    EXPECT_NEAR(stationPositionOpenTimeS(k, k.pos_sigma_by_station[0], after_roll), nowOf(t_open), 1e-9);
    EXPECT_NE(stationPositionOpened(k, "BBBB", after_roll), nullptr);
    EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 0, after_roll), kOwnH);
    EXPECT_EQ(stationPositionOpeningVar(k, "BBBB", 0, nowOf(t_open + kEpochS), after_roll), 0.0)
        << "the opening step is taken once, not again after the roll";
}

TEST(StationPositionOpenWeekRoll, AStartTimeBeforeTheRunsFirstEpochOpensTheStationFromTheStart) {
    // BBBB's start time is an hour before the run's first epoch in its week: open from the start, no opening step.
    const NetworkKnobs k = openFromKnobsAt("open_before",
                                           openFromEntry("BBBB", "0.20", "0.30", std::to_string(kTow0 - 3600.0)),
                                           nowOf(kTow0));
    EXPECT_EQ(stationPositionOpenTimeS(k, k.pos_sigma_by_station[0], nowOf(kTow0)),
              -std::numeric_limits<double>::infinity());
    EXPECT_NE(stationPositionOpened(k, "BBBB", nowOf(kTow0)), nullptr);
    EXPECT_EQ(stationPositionBirthSigma(k, "BBBB", 0, nowOf(kTow0)), kOwnH);
    EXPECT_EQ(stationPositionOpeningVar(k, "BBBB", 0, nowOf(kTow0), nowOf(kTow0 + kEpochS)), 0.0);
    // A start time after the run's first epoch is not changed by the anchor.
    const NetworkKnobs later = openFromKnobsAt("open_after",
                                               openFromEntry("BBBB", "0.20", "0.30", std::to_string(kTow0 + 60.0)),
                                               nowOf(kTow0));
    EXPECT_NEAR(stationPositionOpenTimeS(later, later.pos_sigma_by_station[0], nowOf(kTow0)), nowOf(kTow0 + 60.0),
                1e-9);
}
