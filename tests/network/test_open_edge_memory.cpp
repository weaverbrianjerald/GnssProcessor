/**
 * @file test_open_edge_memory.cpp
 * @brief The edges open at the end of an epoch, across a stop (network/state/OpenEdgeMemory.hpp).
 *
 * Cases:
 *  - a pinned pair with one leg, a station away and the band history of a line of sight come back to the last digit, by the stations' names, and the
 *    second write is the first;
 *  - a station the resumed run does not have is left out;
 *  - a damaged line costs itself alone: a pin whose signals are not its pair's, an absence without an epoch, a list longer than its line.
 */

#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/Entities.hpp"
#include "network/state/OpenEdgeMemory.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

bool load(GnssConfig& cfg) {
    LogManager log;
    try { return cfg.loadFromJson(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json", log); } catch (const std::exception&) { return false; }
}

struct Bed {
    NetworkTestRun fx;
    Bed(const GnssConfig& cfg, const std::vector<std::string>& names) : fx(cfg) {
        for (const std::string& n : names) fx.setup().stations.emplace_back().name = n;
    }
    net::NetworkEntities& e() { return fx.ctx().entities; }
    std::string write() { long long n = 0; return networkStationMemoryWrite(fx.run(), n); }
    std::string lines() {
        std::ostringstream os;
        openEdgeMemoryWrite(fx.run(), os);
        return os.str();
    }
    void restore(const std::string& section) {
        fx.ctx().carry.resume.station_memory = section;
        networkStationMemoryRestore(fx.run());
    }
};

void fill(Bed& b) {
    NetworkSbasis::CodePinLegEdge pin;
    pin.surviving = "C1C"; pin.parked = "C5Q"; pin.held_m = -1.0 / 3.0; pin.parked_m = -2.1279451234567891; pin.pair = {"C1C", "C5Q"};
    net::putSat(b.e(), "E18", &net::SatelliteState::code_pin_leg_edge) = pin;
    net::StationAbsentCarry away;
    away.present_s = 1.4e9 + 0.1; away.epochs = 7;
    b.e().stations[StationId{1}].coupling_absent = away;
    SignalIntegrityArc a;
    a.ref_bands = {"L1C", "L2W"}; a.bands = {"L1C"}; a.missing_since = {{"L2W", 361}}; a.last_seen_ep = 363; a.vet = 2;
    a.ever_dual = true; a.ever_stable = true; a.degraded_open = true;
    net::putLos(b.e(), 0, "G13", &net::LosState::si_arc) = a;
}

auto of(const NetworkSbasis::CodePinLegEdge& p) { return std::tie(p.surviving, p.parked, p.held_m, p.parked_m, p.pair); }
auto of(const SignalIntegrityArc& a) { return std::tie(a.ref_bands, a.bands, a.missing_since, a.last_seen_ep, a.vet, a.ever_dual, a.ever_stable, a.sf_counted, a.degraded_open); }

}  // namespace

TEST(OpenEdgeMemory, TheOpenEdgesComeBack) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg));
    Bed writer(cfg, {"AAAA", "BBBB"}), leg(cfg, {"BBBB", "AAAA"}), same(cfg, {"AAAA", "BBBB"});
    fill(writer);
    ASSERT_TRUE(writer.fx.ctx().knobs.coupling_absent);
    const std::string section = writer.write();
    leg.restore(section);

    const auto pins = net::satMap(leg.e().sats, &net::SatelliteState::code_pin_leg_edge);
    ASSERT_EQ(pins.size(), 1u);
    EXPECT_EQ(of(pins.at("E18")), of(net::satMap(writer.e().sats, &net::SatelliteState::code_pin_leg_edge).at("E18")));
    ASSERT_TRUE(leg.e().stations[StationId{0}].coupling_absent);   // BBBB stands first in the resumed run
    EXPECT_FALSE(leg.e().stations[StationId{1}].coupling_absent);
    EXPECT_EQ(leg.e().stations[StationId{0}].coupling_absent->present_s, 1.4e9 + 0.1);
    EXPECT_EQ(leg.e().stations[StationId{0}].coupling_absent->epochs, 7);
    const SignalIntegrityArc* a = net::getLos(leg.e().los, 1, "G13", &net::LosState::si_arc);
    ASSERT_NE(a, nullptr);
    EXPECT_EQ(of(*a), of(*net::getLos(writer.e().los, 0, "G13", &net::LosState::si_arc)));

    same.restore(section);
    EXPECT_EQ(same.lines(), writer.lines());
}

TEST(OpenEdgeMemory, AStationThatIsNotThereIsLeftOut) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg));
    Bed writer(cfg, {"AAAA", "BBBB"}), leg(cfg, {"CCCC"});
    fill(writer);
    leg.restore(writer.write());
    EXPECT_EQ(leg.lines(), writer.lines().substr(0, writer.lines().find('\n') + 1));   // the satellite's edge alone
}

TEST(OpenEdgeMemory, ADamagedLineCostsItselfAlone) {
    OpenEdgeMemory m;
    EXPECT_TRUE(openEdgeMemoryRead({"OP", "E18", "C5Q", "C1C", "1.5", "-2", "C1C", "C5Q"}, m));    // the second leg may be the one that is left
    EXPECT_FALSE(openEdgeMemoryRead({"OP", "E19", "C1C", "C7Q", "1.5", "-2", "C1C", "C5Q"}, m));   // a signal that is not the pair's
    EXPECT_FALSE(openEdgeMemoryRead({"OA", "AAAA", "1400000000", "0"}, m));
    EXPECT_FALSE(openEdgeMemoryRead({"OB", "AAAA", "G13", "363", "2", "1", "1", "0", "1", "9", "L1C", "0", "0"}, m));
    EXPECT_TRUE(openEdgeMemoryRead({"OB", "AAAA", "G13", "363", "2", "1", "1", "0", "1", "1", "L1C", "0", "0"}, m));
    EXPECT_EQ(m.pin_legs.size(), 1u);
    EXPECT_TRUE(m.absent.empty());
    EXPECT_EQ(m.bands.size(), 1u);
}
