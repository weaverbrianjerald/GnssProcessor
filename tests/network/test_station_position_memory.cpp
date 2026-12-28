/**
 * @file test_station_position_memory.cpp
 * @brief The stations' learned positions in the saved state (network/state/StationPositionMemory.hpp).
 *
 * Cases:
 *  - offsets, variances, regressions, re-birth and opening come back exactly, by the station's name, and the second write is the first;
 *  - the state file keeps the section line for line, and a file cut inside it does not parse;
 *  - a station whose configured coordinate was corrected between the runs keeps its antenna's place;
 *  - a station whose held coordinate the run itself moves again (a planted step) keeps its offset as it was;
 *  - a station adopted at a new place comes back at that place with its verdict's state, whichever way it returned;
 *  - a damaged line costs its station alone, a damaged parameter or another version the whole section;
 *  - a run without the position prior writes nothing and reads nothing.
 */

#include <gtest/gtest.h>

#include "../support/CarriedTerms.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/carry/StationPositionPrior.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "network/state/StationPositionMemory.hpp"
#include "products/NetworkStateSnapshot.hpp"

#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <array>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kSeen = 1.0e9;
const Eigen::Vector3d kA(-2493304.99, -4655214.79, 3565497.67);
const Eigen::Vector3d kB(-2281621.75, -1453585.08, 5756964.89);

bool load(GnssConfig& cfg, const std::string& tag, const std::function<void(nlohmann::json&)>& edit = {}, bool prior_on = true) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);   // the cases write the state of the station keys themselves
    if (prior_on) {
        j["network"]["station_position_prior"]     = true;
        j["network"]["station_position_sigma_h_m"] = 0.001;
        j["network"]["station_position_sigma_u_m"] = 0.002;
        j["network"]["station_position_frame"]     = "rate_nnt";
    }
    if (edit) edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_psm_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

/// A run with the named stations at their coordinates.
struct Bed {
    NetworkTestRun fx;
    Bed(const GnssConfig& cfg, const std::vector<std::pair<std::string, Eigen::Vector3d>>& stations) : fx(cfg) {
        for (const auto& [name, x] : stations) {
            NetStation& st = fx.setup().stations.emplace_back();
            st.name = name;
            st.ecef = x;
            st.pstate.position = x;
        }
    }
    net::StationPositionCarry& put(int i) { return net::put(fx.ctx().entities.stations, StationId{i}, &net::StationState::pos); }
    const net::StationPositionCarry* pos(int i) { return net::get(fx.ctx().entities.stations, StationId{i}, &net::StationState::pos); }
    std::string write() {
        long long n = 0;
        return networkStationPositionMemoryWrite(fx.run(), n);
    }
    void restore(const std::string& section) {
        fx.ctx().carry.resume.station_positions = section;
        networkStationPositionMemoryRestore(fx.run());
        EXPECT_TRUE(fx.ctx().carry.resume.station_positions.empty());
    }
};

LocalCarry carried(double value, double var, const std::vector<double>& coeff = {}) {
    LocalCarry lc{value, var, kSeen};
    lc.var_first = 9.0e-6;
    const char* sats[] = {"G01", "E11", "G07"};
    for (std::size_t k = 0; k < coeff.size(); ++k)
        lc.coupling.push_back(gnss_test::coupledShared(k == 1 ? SharedParamKind::PhaseBias : SharedParamKind::Clock, sats[k], k == 1 ? "L1C" : "", 0, 0,
                                                       'C', 0, coeff[k], 0.1 * static_cast<double>(k) + 1.0 / 3.0, k == 2 ? 0.0 : 1.0e-4 / 7.0));
    return lc;
}

/// A station that moved by 44 cm, was opened and has joined the frame again; its up is not carried.
void fillMoved(net::StationPositionCarry& p) {
    p.enu[0] = carried(0.4412345678901234, 2.56e-6 / 3.0, {0.25, -1.0 / 7.0, 1.0e-9});
    p.enu[1] = carried(-0.2398, 2.9e-6, {1.0 / 3.0});
    p.first_s = kSeen - 9000.0;
    p.screen_under_s = kSeen - 5000.0;
    net::StationPositionOpening& o = p.opening.emplace();
    o.open_s = kSeen - 4900.0; o.sigma_h_m = 1.0; o.sigma_u_m = 2.0; o.joined_s = kSeen - 300.0;
    o.joined_enu = {0.44, -0.24, -0.127}; o.joined_sigma_enu = {0.0016, 0.0017, 0.0086};
    o.since_event = true; o.closed_by_limit = true; o.route = 'C'; o.group = 20; o.stat = 41.5; o.count = 2; o.event_s = kSeen - 4930.0;
    o.window_end_s = kSeen - 310.0; o.marks = {{0.1, 0.2, 0.3}, {0.4, 0.5, 1.0 / 3.0}};
}

void expectSame(const net::StationPositionCarry& got, const net::StationPositionCarry& want) {
    for (std::size_t a = 0; a < 3; ++a) {
        ASSERT_EQ(got.enu[a].has_value(), want.enu[a].has_value()) << a;
        if (!want.enu[a]) continue;
        const LocalCarry &g = *got.enu[a], &w = *want.enu[a];
        EXPECT_EQ(g.value_abs, w.value_abs) << a;
        EXPECT_EQ(g.var, w.var) << a;
        EXPECT_EQ(g.last_seen_s, w.last_seen_s) << a;
        EXPECT_EQ(g.var_first, w.var_first) << a;
        EXPECT_EQ(g.birth_ep, LocalCarry::kBirthEpRestored) << a;   // never a newborn
        ASSERT_EQ(g.coupling.size(), w.coupling.size()) << a;
        for (std::size_t k = 0; k < w.coupling.size(); ++k) {
            EXPECT_EQ(g.coupling[k].kind, w.coupling[k].kind) << a << k;
            EXPECT_EQ(g.coupling[k].id.satText(), w.coupling[k].id.satText()) << a << k;
            EXPECT_EQ(g.coupling[k].id.signalText(), w.coupling[k].id.signalText()) << a << k;
            EXPECT_EQ(g.coupling[k].coeff, w.coupling[k].coeff) << a << k;
            EXPECT_EQ(g.coupling[k].s_prev, w.coupling[k].s_prev) << a << k;
            EXPECT_EQ(g.coupling[k].p_prev, w.coupling[k].p_prev) << a << k;
        }
        EXPECT_EQ(got.reborn_sigma[a], want.reborn_sigma[a]) << a;
    }
    EXPECT_EQ(got.reborn_s, want.reborn_s);
    EXPECT_EQ(got.reborns, want.reborns);
    EXPECT_EQ(got.first_s, want.first_s);
    EXPECT_EQ(got.screen_under_s, want.screen_under_s);
    ASSERT_EQ(got.opening.has_value(), want.opening.has_value());
    if (!want.opening) return;
    const net::StationPositionOpening &g = *got.opening, &w = *want.opening;
    EXPECT_EQ(std::tie(g.open_s, g.sigma_h_m, g.sigma_u_m, g.joined_s, g.joined_enu, g.joined_sigma_enu, g.restart, g.closed_by_limit, g.closed_by_plant),
              std::tie(w.open_s, w.sigma_h_m, w.sigma_u_m, w.joined_s, w.joined_enu, w.joined_sigma_enu, w.restart, w.closed_by_limit, w.closed_by_plant));
    EXPECT_EQ(std::tie(g.closed_by_verdict, g.event_s, g.since_event, g.route, g.group, g.stat, g.count, g.window_end_s, g.marks),
              std::tie(w.closed_by_verdict, w.event_s, w.since_event, w.route, w.group, w.stat, w.count, w.window_end_s, w.marks));
}

}  // namespace

TEST(StationPositionMemory, TheStationsGoOnWhereTheyWereByName) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "round"));
    Bed writer(cfg, {{"AAAA", kA}, {"BBBB", kB}, {"CCCC", kA}});
    fillMoved(writer.put(0));
    net::StationPositionCarry& reborn = writer.put(1);   // back from the verdict: a wider birth sigma, out of the frame set
    reborn.enu[2] = carried(-0.0004, 4.0e-6);
    reborn.reborn_s = kSeen - 600.0; reborn.reborns = 1; reborn.reborn_sigma = {0.0019, 0.002, 0.01};
    writer.put(2).enu[0] = carried(0.001, 1.0e-6, {0.5});
    const std::string section = writer.write();
    Bed leg(cfg, {{"BBBB", kB}, {"AAAA", kA}, {"DDDD", kB}});   // another order, one station gone, one new
    leg.restore(section);
    ASSERT_NE(leg.pos(0), nullptr);
    ASSERT_NE(leg.pos(1), nullptr);
    expectSame(*leg.pos(1), *writer.pos(0));
    expectSame(*leg.pos(0), *writer.pos(1));
    EXPECT_EQ(leg.pos(2), nullptr);
    EXPECT_EQ(leg.fx.ctx().counters.station_positions_restored, 2);
    EXPECT_EQ(leg.fx.ctx().counters.station_positions_moved_held, 0);
    EXPECT_EQ(leg.fx.ctx().counters.station_positions_damaged, 0);
    Bed same(cfg, {{"AAAA", kA}, {"BBBB", kB}, {"CCCC", kA}});
    same.restore(section);
    EXPECT_EQ(same.write(), section);
}

TEST(StationPositionMemory, TheStateFileKeepsTheSection) {
    NetworkStateSnapshot saved;
    saved.station_positions = "PSMEM,v1\nPS,AAAA,1,2,3,-1,0,5,-1,0,0,0\nPSEND\n";
    std::ostringstream os;
    NetworkStateSnapshotIO::serialize(os, saved);
    const std::string file = os.str();
    NetworkStateSnapshot read;
    std::string why;
    std::istringstream whole(file);
    ASSERT_TRUE(NetworkStateSnapshotIO::parse(whole, read, &why)) << why;
    EXPECT_EQ(read.station_positions, saved.station_positions);
    std::istringstream cut(file.substr(0, file.find("PSEND")));
    EXPECT_FALSE(NetworkStateSnapshotIO::parse(cut, read, &why));
}

// An operator corrects the configured coordinate to where the station has moved and restarts: the antenna stays where it is.
TEST(StationPositionMemory, ACorrectedCoordinateLeavesTheAntennaInItsPlace) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "corrected"));
    Bed writer(cfg, {{"AAAA", kA}});
    fillMoved(writer.put(0));
    writer.put(0).enu[2] = carried(-0.127, 7.0e-5);
    // The configured coordinate now lies where the station stood 1 cm short of the learned east offset.
    const Eigen::Vector3d ex = stationPositionEnuOf(Eigen::Vector3d::UnitX(), kA), ey = stationPositionEnuOf(Eigen::Vector3d::UnitY(), kA),
                          ez = stationPositionEnuOf(Eigen::Vector3d::UnitZ(), kA);
    Eigen::Matrix3d to_enu;
    to_enu << ex, ey, ez;
    const Eigen::Vector3d move_enu(0.4312345678901234, -0.2398, -0.127);
    Bed leg(cfg, {{"AAAA", kA + to_enu.transpose() * move_enu}});
    leg.restore(writer.write());
    ASSERT_NE(leg.pos(0), nullptr);
    EXPECT_NEAR(leg.pos(0)->enu[0]->value_abs, 0.01, 1.0e-7);
    EXPECT_NEAR(leg.pos(0)->enu[1]->value_abs, 0.0, 1.0e-7);
    EXPECT_NEAR(leg.pos(0)->enu[2]->value_abs, 0.0, 1.0e-7);
    EXPECT_EQ(leg.pos(0)->enu[0]->var, writer.pos(0)->enu[0]->var);
    EXPECT_NEAR(leg.pos(0)->opening->joined_enu[0], 0.44 - move_enu(0), 1.0e-7);
    EXPECT_NEAR(leg.pos(0)->opening->marks[1][2], 1.0 / 3.0 - move_enu(2), 1.0e-7);
    EXPECT_EQ(leg.fx.ctx().counters.station_positions_moved_held, 1);
}

// The run that plants the step of the held coordinate plants it again at its first epoch.
TEST(StationPositionMemory, APlantedStepOfTheHeldCoordinateIsNotTakenTwice) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "planted", [](nlohmann::json& j) {
        j["network"]["inject"] = {{"enable", true}, {"events", {{{"kind", "station_step"}, {"station", "AAAA"}, {"tow", 1000.0}, {"east_m", 0.2}}}}};
    }));
    Bed writer(cfg, {{"AAAA", kA + Eigen::Vector3d(0.1, 0.1, 0.1)}, {"BBBB", kB + Eigen::Vector3d(0.0, 0.0, 0.1)}});
    writer.put(0).enu[0] = carried(-0.2, 1.0e-6);
    writer.put(1).enu[0] = carried(-0.2, 1.0e-6);
    Bed leg(cfg, {{"AAAA", kA}, {"BBBB", kB}});
    leg.restore(writer.write());
    EXPECT_EQ(leg.pos(0)->enu[0]->value_abs, -0.2);
    EXPECT_EQ(leg.fx.ctx().counters.station_positions_moved_held, 1);   // the other station's coordinate did change
}

// A station held at a wrong coordinate and adopted at the one it settled at: the station memory moves it there, the offset is about that place.
TEST(StationPositionMemory, AnAdoptedStationComesBackAtItsNewPlace) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "adopted", [](nlohmann::json& j) {
        j["network"]["station_verdict"] = true;
        j["network"]["station_verdict_return"] = true;
    }));
    const Eigen::Vector3d adopted = kB + Eigen::Vector3d(0.1234567891, -0.0456789012, 0.0789012345);
    Bed writer(cfg, {{"AAAA", kA}, {"BBBB", adopted}});
    net::StationVerdictRecord r;
    r.adoptions = 1; r.out_edges = 1; r.returned_s = kSeen - 1200.0;
    net::put(writer.fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict) = r;
    net::StationPositionCarry& p = writer.put(1);
    p.enu[0] = carried(0.0007, 1.5e-6, {0.1}); p.enu[1] = carried(-0.0002, 1.5e-6); p.enu[2] = carried(0.0031, 2.0e-5);
    p.reborn_s = kSeen - 1200.0; p.reborns = 1; p.reborn_sigma = {0.0019, 0.002, 0.01};
    writer.put(0).enu[0] = carried(0.0001, 1.0e-6);
    long long n = 0;
    const std::string stations = networkStationMemoryWrite(writer.fx.run(), n), positions = writer.write();
    Bed leg(cfg, {{"AAAA", kA}, {"BBBB", kB}});   // the configured coordinate is still the wrong one
    leg.fx.ctx().carry.resume.station_memory = stations;
    networkStationMemoryRestore(leg.fx.run());
    leg.restore(positions);
    EXPECT_LT((leg.fx.setup().stations[1].ecef - adopted).norm(), 1.0e-8);
    const auto* v = net::get(leg.fx.ctx().entities.stations, StationId{1}, &net::StationState::verdict);
    ASSERT_NE(v, nullptr);
    EXPECT_EQ(v->adoptions, 1);
    expectSame(*leg.pos(1), *writer.pos(1));
    EXPECT_EQ(leg.fx.ctx().counters.station_positions_moved_held, 0);
    // Without the station memory the station is held at the wrong coordinate again; the antenna stays where it is.
    Bed alone(cfg, {{"AAAA", kA}, {"BBBB", kB}});
    alone.restore(positions);
    const Eigen::Vector3d off = stationPositionEnuOf(adopted - kB, kB);
    EXPECT_NEAR(alone.pos(1)->enu[0]->value_abs, off.x() + 0.0007, 1.0e-7);
    EXPECT_NEAR(alone.pos(1)->enu[2]->value_abs, off.z() + 0.0031, 1.0e-7);
}

TEST(StationPositionMemory, ADamagedLineCostsItsStationAlone) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "damage"));
    Bed writer(cfg, {{"AAAA", kA}, {"BBBB", kB}});
    fillMoved(writer.put(0));
    writer.put(1).enu[0] = carried(0.002, 1.0e-6, {0.5, 0.25});
    const std::string good = writer.write();
    const auto lineOf = [&](const std::string& start) {
        const std::size_t at = good.find("\n" + start) + 1;
        return good.substr(at, good.find('\n', at) - at);
    };
    const auto with = [&](const std::string& line, const std::string& by) { std::string s = good; return s.replace(s.find(line), line.size(), by); };
    const std::string pa = lineOf("PA,AAAA,0"), ps = lineOf("PS,AAAA"), po = lineOf("PO,AAAA");
    const struct { const char* what; std::string section; long long restored, damaged, refused; } cases[] = {
        { "whole", good, 2, 0, 0 },
        { "a coefficient too few", with(pa, pa.substr(0, pa.rfind(','))), 1, 1, 0 },
        { "a parameter that is not there", with(pa, pa.substr(0, pa.rfind(',', pa.rfind(',') - 1)) + ",99,0.5"), 1, 1, 0 },
        { "no variance", with(pa, "PA,AAAA,0,0.44,0,1000000000,0,0"), 1, 1, 0 },
        { "a fourth axis", with(pa, "PA,AAAA,3,0.44,1e-06,1000000000,0,0"), 1, 1, 0 },
        { "no coordinate", with(ps, "PA,AAAA,2,0.1,1e-06,1000000000,0,0"), 1, 1, 0 },
        { "a coordinate too few", with(ps, ps.substr(0, ps.rfind(','))), 1, 1, 0 },
        { "an opening cut short", with(po, po.substr(0, po.rfind(','))), 1, 1, 0 },
        { "a parameter's line", with(lineOf("PQ,"), "PQ,0,G01"), 0, 0, 1 },
        { "another version", with("PSMEM,v1", "PSMEM,v9"), 0, 0, 1 },
    };
    for (const auto& c : cases) {
        Bed leg(cfg, {{"AAAA", kA}, {"BBBB", kB}});
        leg.restore(c.section);
        EXPECT_EQ(leg.fx.ctx().counters.station_positions_restored, c.restored) << c.what;
        EXPECT_EQ(leg.fx.ctx().counters.station_positions_damaged, c.damaged) << c.what;
        EXPECT_EQ(leg.fx.ctx().counters.station_positions_refused, c.refused) << c.what;
        EXPECT_EQ(leg.pos(0) != nullptr, c.restored == 2) << c.what;
        EXPECT_EQ(leg.pos(1) != nullptr, c.restored >= 1) << c.what;
    }
}

TEST(StationPositionMemory, NothingWithoutThePrior) {
    GnssConfig on, off;
    ASSERT_TRUE(load(on, "on"));
    ASSERT_TRUE(load(off, "off", [](nlohmann::json& j) { j["network"]["station_position_prior"] = false; }, false));
    Bed writer(on, {{"AAAA", kA}});
    fillMoved(writer.put(0));
    Bed leg(off, {{"AAAA", kA}});
    leg.restore(writer.write());
    EXPECT_EQ(leg.pos(0), nullptr);
    leg.put(0).enu[0] = carried(0.1, 1.0e-6);
    EXPECT_TRUE(leg.write().empty());
}
