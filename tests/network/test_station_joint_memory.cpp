/**
 * @file test_station_joint_memory.cpp
 * @brief The stations' joint covariances in the saved state (network/state/StationJointMemory.hpp).
 *
 * Cases:
 *  - packed numbers come back bit for bit, and a field that is none is refused;
 *  - a station with two matrices (an arc of a satellite that has set refers to an older one): each comes back as one object that its values
 *    share, every cross term is the writer's, and none appears between the two;
 *  - receiver biases and phase colours come back whole, and what an entry counts in the run's own epochs begins anew;
 *  - a kind the run does not carry, a station it does not have, a value of another epoch and one without its regression are left out, counted;
 *  - another version, a damaged line or a run without the regressions leaves the section whole;
 *  - the state file keeps the section line for line, and a file cut inside it does not parse.
 */

#include <gtest/gtest.h>

#include "../support/CarriedTerms.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/Entities.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationJointMemory.hpp"
#include "products/NetworkStateSnapshot.hpp"

#include <nlohmann/json.hpp>

#include <Eigen/Dense>

#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

constexpr double kNow = 1.0e9, kThen = 1.0e9 - 900.0;   // the last harvest, and the one an arc that has set was last in

bool load(GnssConfig& cfg, const std::string& tag, const std::function<void(nlohmann::json&)>& edit = {}) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    auto& n = j["network"];
    n["station_position_prior"]     = true;
    n["station_position_sigma_h_m"] = 0.001;
    n["station_position_sigma_u_m"] = 0.002;
    n["station_position_frame"]     = "rate_nnt";
    n["state_snapshot_path"]             = "joint_memory.snap";
    n["state_snapshot_frame_capture"]    = true;
    n["state_snapshot_coupling_capture"] = true;
    n["resume_frame_restore"]            = true;
    n["resume_coupling_restore"]         = true;
    if (edit) edit(j);
    const fs::path p = gnss_test::tempDir() / ("gnss_jcm_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    LogManager log;
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

struct Bed {
    NetworkTestRun fx;
    Bed(const GnssConfig& cfg, const std::vector<std::string>& names) : fx(cfg) {
        for (const std::string& name : names) fx.setup().stations.emplace_back().name = name;
    }
    net::NetworkEntities& e() { return fx.ctx().entities; }
    const auto& counters() { return fx.ctx().counters; }
    std::string write() {
        long long n = 0;
        return networkStationJointMemoryWrite(fx.run(), n);
    }
    void restore(const std::string& section) {
        fx.ctx().carry.resume.station_joint = section;
        networkStationJointMemoryRestore(fx.run());
        EXPECT_TRUE(fx.ctx().carry.resume.station_joint.empty());
    }
    LocalCarry* amb(int station, const char* sat, const char* signal) {
        return net::getArc(e().arcs, net::ArcTuple{station, sat, signal}, &net::ArcState::amb);
    }
};

LocalCarry value(double x, double seen_s, double coeff = 0.25) {
    LocalCarry lc{x, 1.0e-4 / 3.0, seen_s};
    lc.var_first = 0.5;
    lc.coupling.push_back(gnss_test::coupledShared(SharedParamKind::Clock, "G05", "", 0, 0, 'C', 0, coeff, 1.0 / 3.0, 0.0));
    lc.coupling.push_back(gnss_test::coupledShared(SharedParamKind::PhaseBias, "G05", "L1C", 0, 0, 'C', 0, -coeff / 7.0, 0.1, 1.0e-3));
    return lc;
}

/// The values that other parts of a state hold: the station's ambiguities, one of them of a satellite that has set, the wet delay and east.
void fillHeldElsewhere(net::NetworkEntities& e, int station) {
    net::putArc(e, net::ArcTuple{station, "G05", "L1C"}, &net::ArcState::amb) = value(10.0, kNow);
    net::putArc(e, net::ArcTuple{station, "G05", "L2W"}, &net::ArcState::amb) = value(11.0, kNow);
    net::putArc(e, net::ArcTuple{station, "G09", "L1C"}, &net::ArcState::amb) = value(12.0, kThen);
    net::putArc(e, net::ArcTuple{station, "G09", "L2W"}, &net::ArcState::amb) = value(13.0, kThen);
    net::put(e.stations, StationId{station}, &net::StationState::zwd) = value(0.1, kNow);
    net::put(e.stations, StationId{station}, &net::StationState::pos).enu[0] = value(0.44, kNow);
}

/// Every value of the station in the order the bed names it, with its place.
std::vector<LocalCarry*> placed(net::NetworkEntities& e, int station) {
    const StationId id{station};
    return { net::getArc(e.arcs, net::ArcTuple{station, "G05", "L1C"}, &net::ArcState::amb),
             net::getArc(e.arcs, net::ArcTuple{station, "G05", "L2W"}, &net::ArcState::amb),
             net::get(e.stations, id, &net::StationState::zwd),
             &*net::get(e.stations, id, &net::StationState::pos)->enu[0],
             net::get(e.stations, id, &net::StationState::signals, "GPS_CB_C1C", &net::StationSignalState::rx_cb),
             net::get(e.stations, id, &net::StationState::signals, "GPS_RPB_L1C", &net::StationSignalState::rpb),
             net::getLos(e.los, station, "G05", &net::LosState::pc),
             net::getArc(e.arcs, net::ArcTuple{station, "G09", "L1C"}, &net::ArcState::amb),
             net::getArc(e.arcs, net::ArcTuple{station, "G09", "L2W"}, &net::ArcState::amb) };
}

/// A matrix of @p n rows, the two halves apart in the last digits as the harvest leaves them.
std::shared_ptr<PlHarvestBlock> matrix(int n, double stamp_s) {
    auto b = std::make_shared<PlHarvestBlock>();
    b->stamp_s = stamp_s;
    b->C = Eigen::MatrixXd(n, n);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) b->C(i, j) = 1.0 / (3.0 + i + j) + (i > j ? 1.0e-17 : 0.0) + stamp_s * 1.0e-12;
    return b;
}

/// The writer's station: seven values of the last harvest in a matrix of twelve rows, two of an earlier one in another.
void fillWriter(net::NetworkEntities& e, int station) {
    fillHeldElsewhere(e, station);
    net::put(e.stations, StationId{station}, &net::StationState::signals, "GPS_CB_C1C", &net::StationSignalState::rx_cb) = value(1.5, kNow, 0.125);
    net::put(e.stations, StationId{station}, &net::StationState::signals, "GPS_RPB_L1C", &net::StationSignalState::rpb) = value(-0.02, kNow, 1.0e-9);
    net::putLos(e, station, "G05", &net::LosState::pc) = value(0.003, kNow, 3.0);
    const auto now = matrix(12, kNow), then = matrix(4, kThen);
    now->C(3, 7) = std::numeric_limits<double>::quiet_NaN();   // a column whose harvest failed
    const std::vector<LocalCarry*> v = placed(e, station);
    const int rows[] = {0, 1, 11, 9, 5, 7, 3, 2, 0};
    for (std::size_t k = 0; k < v.size(); ++k) {
        v[k]->blk        = k < 7 ? now : then;
        v[k]->blk_idx    = rows[k];
        v[k]->var_birth  = 0.01 * static_cast<double>(k + 1);
        v[k]->dropped_ep = 41;
        v[k]->birth_ep   = 7;
    }
}

bool sameBits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

}  // namespace

TEST(StationJointMemory, PackedNumbersComeBackBitForBit) {
    using namespace memory_lines;
    const std::vector<double> all{0.0, -0.0, 1.0 / 3.0, -1.0e-310, std::numeric_limits<double>::max(), std::numeric_limits<double>::quiet_NaN(), -7.25};
    for (std::size_t n = 0; n <= all.size(); ++n) {
        const std::vector<double> v(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(n));
        std::vector<double> back{9.0};
        ASSERT_TRUE(parsePacked(packed(v), back)) << n;
        ASSERT_EQ(back.size(), n);
        for (std::size_t k = 0; k < n; ++k) EXPECT_TRUE(sameBits(back[k], v[k])) << n << " " << k;
    }
    EXPECT_EQ(packed({1.0}), "AAAAAAAA8D8=");   // the bytes 00 00 00 00 00 00 f0 3f
    std::vector<double> back;
    for (const char* bad : {"AAA", "AAAA", "AAAAAAAA8D8", "AAAAAAAA8D8==", "AAAAAAAA8D8*", "AAAA=AAA8D8=", "========"}) EXPECT_FALSE(parsePacked(bad, back)) << bad;
}

TEST(StationJointMemory, AStationWithTwoMatricesComesBackWithBothApart) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "two"));
    Bed writer(cfg, {"AAAA", "BBBB"});
    ASSERT_TRUE(writer.fx.ctx().knobs.pl_blk_on);
    fillWriter(writer.e(), 0);
    fillWriter(writer.e(), 1);
    const std::string section = writer.write();
    Bed leg(cfg, {"BBBB", "CCCC", "AAAA"});   // another order, and one station more
    fillHeldElsewhere(leg.e(), 0);
    fillHeldElsewhere(leg.e(), 2);
    leg.restore(section);
    EXPECT_EQ(leg.counters().station_joint_refused, 0);
    EXPECT_EQ(leg.counters().station_joint_matrices, 4);
    EXPECT_EQ(leg.counters().station_joint_places, 18);
    EXPECT_EQ(leg.counters().station_joint_whole, 6);
    EXPECT_EQ(leg.counters().station_joint_left_out, 0);
    const std::vector<LocalCarry*> want = placed(writer.e(), 0), got = placed(leg.e(), 2), other = placed(leg.e(), 0);
    for (std::size_t i = 0; i < want.size(); ++i) {
        ASSERT_NE(got[i], nullptr) << i;
        ASSERT_NE(got[i]->blk, nullptr) << i;
        EXPECT_EQ(got[i]->blk->stamp_s, want[i]->blk->stamp_s) << i;
        EXPECT_EQ(got[i]->value_abs, want[i]->value_abs) << i;
        EXPECT_EQ(got[i]->var, want[i]->var) << i;
        EXPECT_EQ(got[i]->last_seen_s, want[i]->last_seen_s) << i;
        EXPECT_EQ(got[i]->var_first, want[i]->var_first) << i;
        EXPECT_EQ(got[i]->var_birth, want[i]->var_birth) << i;
        EXPECT_EQ(got[i]->dropped_ep, 0) << i;   // it counts the run's own epochs
        ASSERT_EQ(got[i]->coupling.size(), want[i]->coupling.size()) << i;
        for (std::size_t k = 0; k < want[i]->coupling.size(); ++k) {
            EXPECT_EQ(got[i]->coupling[k].coeff, want[i]->coupling[k].coeff) << i << k;
            EXPECT_EQ(got[i]->coupling[k].s_prev, want[i]->coupling[k].s_prev) << i << k;
            EXPECT_EQ(got[i]->coupling[k].p_prev, want[i]->coupling[k].p_prev) << i << k;
            EXPECT_EQ(got[i]->coupling[k].id.satText(), want[i]->coupling[k].id.satText()) << i << k;
        }
        EXPECT_NE(got[i]->blk, other[i]->blk) << i;   // the other station's matrix is another
        for (std::size_t j = 0; j < want.size(); ++j) {
            EXPECT_EQ(got[i]->blk == got[j]->blk, want[i]->blk == want[j]->blk) << i << j;   // shared exactly where the writer's was
            if (want[i]->blk == want[j]->blk)
                EXPECT_TRUE(sameBits(got[i]->blk->C(got[i]->blk_idx, got[j]->blk_idx), want[i]->blk->C(want[i]->blk_idx, want[j]->blk_idx))) << i << j;
        }
    }
    EXPECT_EQ(got[0]->blk->C.rows(), 7);   // cut to the values that refer to it
    EXPECT_EQ(got[4]->birth_ep, LocalCarry::kBirthEpRestored);
    Bed again(cfg, {"AAAA", "BBBB"});
    fillHeldElsewhere(again.e(), 0);
    fillHeldElsewhere(again.e(), 1);
    again.restore(section);
    EXPECT_EQ(again.write(), section);
}

TEST(StationJointMemory, WhatDoesNotFitIsLeftOutAndCounted) {
    GnssConfig cfg, no_colour;
    ASSERT_TRUE(load(cfg, "fit"));
    ASSERT_TRUE(load(no_colour, "colour", [](nlohmann::json& j) { j["network"]["phase_colour_state"] = false; }));
    Bed writer(cfg, {"AAAA", "BBBB"});
    fillWriter(writer.e(), 0);
    fillWriter(writer.e(), 1);
    const std::string section = writer.write();
    Bed leg(no_colour, {"AAAA"});   // no BBBB, no phase colours
    ASSERT_FALSE(leg.fx.ctx().knobs.pc_on);
    fillHeldElsewhere(leg.e(), 0);
    leg.amb(0, "G05", "L1C")->last_seen_s = kNow - 30.0;   // not the matrix's epoch
    leg.amb(0, "G05", "L2W")->coupling.clear();            // its regression did not come back
    net::dropArc(leg.e().arcs, net::ArcTuple{0, "G09", "L1C"}, &net::ArcState::amb);
    leg.restore(section);
    EXPECT_EQ(leg.counters().station_joint_refused, 0);
    EXPECT_EQ(leg.counters().station_joint_left_out, 9 + 1 + 3);
    EXPECT_EQ(leg.counters().station_joint_places, 5);   // wet delay, east, code bias, phase bias and G09 L2W
    EXPECT_EQ(leg.amb(0, "G05", "L1C")->blk, nullptr);
    EXPECT_EQ(leg.amb(0, "G05", "L2W")->blk, nullptr);
    EXPECT_NE(leg.amb(0, "G09", "L2W")->blk, nullptr);
    EXPECT_EQ(net::getLos(leg.e().los, 0, "G05", &net::LosState::pc), nullptr);
}

// The matrix is conditional on the parameters of a value's regression: a value that loses the one has no place in the other.
TEST(StationJointMemory, AValueWhoseRegressionCannotBeWrittenLosesItsPlaceToo) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "untied"));
    Bed writer(cfg, {"AAAA"});
    fillWriter(writer.e(), 0);
    LocalCarry& pc = *net::getLos(writer.e().los, 0, "G05", &net::LosState::pc);
    pc.coupling[1].coeff = std::numeric_limits<double>::infinity();
    long long n = 0, untied = 0;
    const std::string section = networkStationJointMemoryWrite(writer.fx.run(), n, &untied);
    EXPECT_EQ(untied, 1);
    Bed leg(cfg, {"AAAA"});
    fillHeldElsewhere(leg.e(), 0);
    leg.restore(section);
    const LocalCarry* back = net::getLos(leg.e().los, 0, "G05", &net::LosState::pc);
    ASSERT_NE(back, nullptr);
    EXPECT_EQ(back->value_abs, pc.value_abs);
    EXPECT_TRUE(back->coupling.empty());
    EXPECT_EQ(back->blk, nullptr);
    const LocalCarry* bias = net::get(leg.e().stations, StationId{0}, &net::StationState::signals, "GPS_CB_C1C", &net::StationSignalState::rx_cb);
    ASSERT_NE(bias, nullptr);
    EXPECT_NE(bias->blk, nullptr);   // the others keep theirs
}

TEST(StationJointMemory, ADamagedSectionIsLeftWhole) {
    GnssConfig cfg, no_regressions;
    ASSERT_TRUE(load(cfg, "damage"));
    ASSERT_TRUE(load(no_regressions, "regressions", [](nlohmann::json& j) { j["network"]["resume_coupling_restore"] = false; }));
    Bed writer(cfg, {"AAAA"});
    fillWriter(writer.e(), 0);
    const std::string good = writer.write();
    const auto lineOf = [&](const std::string& start) {
        const std::size_t at = good.find("\n" + start) + 1;
        return good.substr(at, good.find('\n', at) - at);
    };
    const auto with = [&](const std::string& line, const std::string& by) { std::string s = good; return s.replace(s.find(line), line.size(), by); };
    const std::string jm = lineOf("JM,0"), je = lineOf("JE,H"), jp = lineOf("JP,Z");
    const struct { const char* what; std::string section; const GnssConfig* cfg; } cases[] = {
        { "another version", with("JCMEM,v1", "JCMEM,v2"), &cfg },
        { "a matrix short of numbers", with(jm, jm.substr(0, jm.size() - 32)), &cfg },
        { "a matrix twice", with(jm, jm + "\n" + jm), &cfg },
        { "a place in no matrix", with(jp, "JP,Z,AAAA,,,0.03,9,0"), &cfg },
        { "a place past the end", with(jp, "JP,Z,AAAA,,,0.03,0,7"), &cfg },
        { "a value given as a place", with(jp, "JP,H,AAAA,G05,,0.03,0,1"), &cfg },
        { "a coefficient too few", with(je, je.substr(0, je.rfind(',') + 1) + "AAAAAAAA8D8="), &cfg },
        { "a parameter that is not there", with(je, [&] { std::string l = je; return l.replace(l.find(",0-1,"), 5, ",0-9,"); }()), &cfg },
        { "a line of no kind", with(jp, "JX,Z,AAAA"), &cfg },
        { "no regressions in this run", good, &no_regressions },
    };
    for (const auto& c : cases) {
        Bed leg(*c.cfg, {"AAAA"});
        fillHeldElsewhere(leg.e(), 0);
        leg.restore(c.section);
        EXPECT_EQ(leg.counters().station_joint_refused, 1) << c.what;
        EXPECT_EQ(leg.counters().station_joint_places, 0) << c.what;
        EXPECT_EQ(leg.amb(0, "G05", "L1C")->blk, nullptr) << c.what;
        EXPECT_EQ(net::getLos(leg.e().los, 0, "G05", &net::LosState::pc), nullptr) << c.what;
    }
    Bed none(GnssConfig{}, {"AAAA"});   // a run whose stations carry no block
    ASSERT_FALSE(none.fx.ctx().knobs.pl_blk_on);
    fillHeldElsewhere(none.e(), 0);
    EXPECT_TRUE(none.write().empty());
    none.restore(good);
    EXPECT_EQ(none.counters().station_joint_refused + none.counters().station_joint_places, 0);
}

TEST(StationJointMemory, TheStateFileKeepsTheSection) {
    NetworkStateSnapshot saved;
    saved.station_joint = "JCMEM,v1\nJM,0,AAAA,1000000000,1,AAAAAAAA8D8=\nJP,Z,AAAA,,,0,0,0\nJCEND\n";
    std::ostringstream os;
    NetworkStateSnapshotIO::serialize(os, saved);
    const std::string file = os.str();
    NetworkStateSnapshot read;
    std::string why;
    std::istringstream whole(file);
    ASSERT_TRUE(NetworkStateSnapshotIO::parse(whole, read, &why)) << why;
    EXPECT_EQ(read.station_joint, saved.station_joint);
    std::istringstream cut(file.substr(0, file.find("JCEND")));
    EXPECT_FALSE(NetworkStateSnapshotIO::parse(cut, read, &why));
}
