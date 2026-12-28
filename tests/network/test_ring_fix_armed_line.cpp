/**
 * @file test_ring_fix_armed_line.cpp
 * @brief The ring fix's line at the start of a run names the order, the gate and the veto in force.
 */
#include "network/ar/RingFix.hpp"
#include "../support/NetworkTestRun.hpp"
#include "ConfigLoadCapture.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <memory>
#include <sstream>
#include <string>

using namespace GnssProcessor;
using TestSupport::contains;
using TestSupport::loadNetworkConfigCapturing;

namespace {

/// What networkRingFixArm logs for a chain network whose ring_fix block holds @p keys beside "enable", with the
/// network members @p more.
std::string armedText(const std::string& tag, const std::string& keys, const std::string& more = "") {
    const auto c = loadNetworkConfigCapturing(
        "rfline_" + tag, "    \"phase_leveling\": true,\n    \"shared_carry_full_cov\": true,\n"
                         "    \"carry_conditional_coupling\": true,\n    \"ambiguity_vehicle\": \"float_kf\",\n"
                         "    \"phase_datum_eq34\": true,\n"
                         "    \"ring_fix\": { " + keys + "\"enable\": true },\n" + more);
    EXPECT_TRUE(c.ok) << c.text;
    std::ostringstream text;
    const auto log = std::make_shared<spdlog::logger>("ring_fix_armed_line",
                                                      std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
    NetworkTestRun run(c.config, log);
    networkRingFixArm(run.run());
    log->flush();
    return text.str();
}

} // namespace

TEST(RingFixArmedLine, NamesTheOrderAndTheGateOfTheDefaults) {
    const std::string t = armedText("default", "");
    EXPECT_TRUE(contains(t, "decided ring by ring from the chain's root (gate: sigma at most 0.10 cycle and fraction "
                            "at most 0.20 of the ionosphere-free N1")) << t;
    EXPECT_FALSE(contains(t, "the lattice vetoes")) << t;   // no lattice on this run
}

TEST(RingFixArmedLine, NamesTheVetoOnARunWithALattice) {
    const std::string ar =
        "    \"ambiguity_resolution\": { \"enable\": true, \"tree_basis\": true, "
        "\"decorrelated_partial\": true, \"block_search\": true, \"cycle_basis\": true, \"trace_lattice\": true },\n";
    const std::string t = armedText("lattice", "", ar);
    EXPECT_TRUE(contains(t, "epochs of the same integers; the lattice vetoes), held by a prior row")) << t;
}

TEST(RingFixArmedLine, NamesTheOrderAndTheGateOfTheReferenceFiles) {
    const std::string t = armedText("reference", "\"order\": \"certain\", \"gate\": \"odds\", ");
    EXPECT_TRUE(contains(t, "decided in the order of certainty (gate: the odds test of the line below and fraction at "
                            "most 0.20 of the ionosphere-free N1")) << t;
    EXPECT_TRUE(contains(t, "gate ODDS: in place of the sigma bound")) << t;   // the line below
}
