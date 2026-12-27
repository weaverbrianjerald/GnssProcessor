/**
 * @file test_latch_bias_coverage.cpp
 * @brief Contract tests for `network.closed_loop.code_latch_bias_coverage`: the consumer's
 *        first-epoch code latch counted on the stream's code biases.
 *
 * Under the count rule a band's code goes to the code more satellites track.  At four starts of
 * the Oregon regional bed C2L wins band 2 by one satellite while the stream carries C2W code
 * biases only; the code-bias gap response then leaves every C2L row out and bars a new fix of
 * every GPS satellite for the whole run.  With the key, a code candidate counts only the
 * satellites whose code bias for it is on the stream at that epoch, and a band with no such
 * satellite on any code candidate keeps today's counts.
 *
 * Covered here:
 *   (a) the pure re-count: a code without a stream bias leaves a ruled band, the others take
 *       their biased counts, phase candidates and the priority order are untouched;
 *   (b) a band with no biased code candidate falls back (today's counts), and is reported so;
 *   (c) the model: C2L 3 against C2W 2 with C2W biases only latches C2W, counted as moved, and
 *       a satellite tracking C2L without C2W is counted;
 *   (d) biases on both codes: the count rule's pick, nothing moved;
 *   (e) an empty coverage set: every band falls back, the latch equals the key off;
 *   (f) never handed a set (the key off): the counters stay unarmed and the latch is today's;
 *   (g) the loader: the key defaults to false and parses true.
 */
#include <gtest/gtest.h>

#include "common/GnssTypes.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "model/PppModel.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <system_error>
#include <vector>

using namespace GnssProcessor;

namespace {

using Cand = PppModel::CanonicalCandidate;

/// A PPP-RTK configuration with the GPS list of the census (C2W listed before C2L).
std::string configText() {
    return R"({
        "processing": {
            "mode": "ppp-rtk",
            "active_systems": ["GPS"],
            "signal_priorities": {
                "GPS": ["C1C", "C1W", "C2W", "C2L", "L1C", "L1W", "L2W", "L2L"]
            }
        },
        "estimation": {
            "estimate_velocity": false,
            "estimate_phase_clock": false,
            "estimate_ifb": false,
            "estimate_sat_biases": false,
            "ambiguity_resolution": {"mode": 0},
            "between_satellite_sd": {"enabled": false}
        },
        "filter": {"initial_std": {
            "position": 1.0, "clock": 1.0, "troposphere": 0.1,
            "ionosphere": 1.0, "ambiguity": 100.0
        }}
    })";
}

/// The configuration, the parsers and the PPP model, built in the order the filter builds them.
struct ModelUnderTest {
    LogManager log;
    GnssConfig cfg;
    std::unique_ptr<ProductParser> products;
    std::unique_ptr<RinexParser> rinex;
    std::unique_ptr<PppModel> model;

    bool load(const std::string& text) {
        const std::filesystem::path path = gnss_test::tempDir() / "latch_bias_coverage.json";
        {
            std::ofstream out(path);
            out << text;
        }
        const bool ok = cfg.loadFromJson(path, log);
        std::error_code ec;
        std::filesystem::remove(path, ec);
        if (!ok) return false;
        products = std::make_unique<ProductParser>(cfg, log);
        rinex = std::make_unique<RinexParser>(cfg, log, *products);
        model = std::make_unique<PppModel>(cfg, *products, log, *rinex);
        return true;
    }
};

/// One satellite reporting the given signals (values are placeholders: only presence counts).
RinexObservation sat(const std::string& id, const std::vector<std::string>& signals) {
    RinexObservation o;
    o.satellite = id;
    o.system = System::GPS;
    o.time = GnssTime{2444, 367200.0};
    double v = 2.0e7;
    for (const auto& s : signals) o.measurements[s] = (v += 1.0);
    return o;
}

/// Runs one epoch through computeModels with a zero receiver position: the latch is decided,
/// then every satellite is rejected before geometry reads any product.
void runEpoch(PppModel& m, const std::vector<RinexObservation>& epoch) {
    PppState state;
    state.position.setZero();
    std::vector<PppObservation> rows;
    m.computeModels(epoch, state, rows);
    ASSERT_TRUE(rows.empty()) << "the latch-only harness modelled a row; its premise broke";
}

/// The GPS latch as "band/type" -> signal.
std::map<std::string, std::string> latch(const PppModel& m) {
    std::map<std::string, std::string> out;
    for (const auto& row : m.exportCanonicalSignals())
        if (row.constellation == "GPS")
            out[row.band + "/" + std::string(1, row.obs_type)] = row.signal;
    return out;
}

/// The census epoch in miniature: three satellites, C2L on all three, C2W and L2W on two; the
/// third tracks C2L and no L2W, as at the C2L starts.
std::vector<RinexObservation> censusEpoch() {
    const std::vector<std::string> full{ "C1C", "C1W", "C2W", "C2L", "L1C", "L2W" };
    return { sat("G05", full), sat("G11", full), sat("G12", { "C1C", "C2L", "L1C" }) };
}

/// The stream's code biases of the census: C1C, C1W and C2W on the satellites that track them.
std::set<std::pair<std::string, std::string>> censusCoverage() {
    std::set<std::pair<std::string, std::string>> s;
    for (const char* id : { "G05", "G11", "G12" }) {
        s.emplace(id, "C1C");
        if (std::string(id) != "G12") {
            s.emplace(id, "C1W");
            s.emplace(id, "C2W");
        }
    }
    return s;
}

}  // namespace

// --------------------------------------------------------------------------
// (a), (b) the pure re-count
// --------------------------------------------------------------------------

/// A ruled band: the code without a stream bias leaves, the other takes its biased count; the
/// phase candidate and the order are unchanged.
TEST(LatchBiasCoverage, RecountDropsTheUncorrectedCodeOfARuledBand) {
    const std::vector<Cand> in{ { "C2W", "L2", 'C', 11 }, { "C2L", "L2", 'C', 12 },
                                { "L2W", "L2", 'L', 11 } };
    std::set<std::string> ruled, fallback;
    const auto out = PppModel::biasCoveredCandidates(in, { { "C2W", 10 } }, &ruled, &fallback);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].signal, "C2W");
    EXPECT_EQ(out[0].count, 10);
    EXPECT_EQ(out[1].signal, "L2W");
    EXPECT_EQ(out[1].count, 11);
    EXPECT_EQ(ruled, (std::set<std::string>{ "L2" }));
    EXPECT_TRUE(fallback.empty());
}

/// A band with no biased code candidate keeps today's counts, beside a ruled band.
TEST(LatchBiasCoverage, RecountKeepsABandWithoutAnyStreamCodeBias) {
    const std::vector<Cand> in{ { "C1C", "L1", 'C', 12 }, { "C5Q", "L5", 'C', 7 },
                                { "C5X", "L5", 'C', 3 } };
    std::set<std::string> ruled, fallback;
    const auto out = PppModel::biasCoveredCandidates(in, { { "C1C", 12 }, { "C5Q", 0 } },
                                                     &ruled, &fallback);
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[1].count, 7);
    EXPECT_EQ(out[2].count, 3);
    EXPECT_EQ(ruled, (std::set<std::string>{ "L1" }));
    EXPECT_EQ(fallback, (std::set<std::string>{ "L5" }));
}

/// The count rule on the re-counted candidates latches the corrected code.
TEST(LatchBiasCoverage, CountRuleOnTheRecountLatchesTheCorrectedCode) {
    const std::vector<Cand> in{ { "C2W", "L2", 'C', 11 }, { "C2L", "L2", 'C', 12 } };
    const auto plain = PppModel::decideCanonicalPicks(in, CanonicalSignalRule::Count, 0.5);
    const auto ruled = PppModel::decideCanonicalPicks(
        PppModel::biasCoveredCandidates(in, { { "C2W", 11 } }), CanonicalSignalRule::Count, 0.5);
    EXPECT_EQ(plain.at({ "L2", 'C' }).signal, "C2L");
    EXPECT_EQ(ruled.at({ "L2", 'C' }).signal, "C2W");
}

// --------------------------------------------------------------------------
// (c) to (f) the model
// --------------------------------------------------------------------------

/// The census case: C2W latched, one cell moved, one satellite without the moved latch's code.
TEST(LatchBiasCoverage, CensusCaseLatchesC2wAndCountsTheMove) {
    ModelUnderTest t;
    ASSERT_TRUE(t.load(configText()));
    t.model->setLatchCodeBiasCoverage(censusCoverage());
    runEpoch(*t.model, censusEpoch());
    const auto got = latch(*t.model);
    EXPECT_EQ(got.at("L2/C"), "C2W");
    EXPECT_EQ(got.at("L2/L"), "L2W");
    EXPECT_EQ(got.at("L1/C"), "C1C");
    const auto& c = t.model->latchBiasCoverageCounters();
    EXPECT_TRUE(c.armed);
    EXPECT_EQ(c.ruled, 2);   // L1 and L2 code cells
    EXPECT_EQ(c.moved, 1);
    EXPECT_EQ(c.fallback, 0);
    EXPECT_EQ(c.sats_without_code, 1);   // G12 tracks C2L and not C2W
}

/// Biases on both band-2 codes: the count rule's pick, nothing moved.
TEST(LatchBiasCoverage, BothCodesCorrectedKeepsTheCountRulePick) {
    ModelUnderTest t;
    ASSERT_TRUE(t.load(configText()));
    auto cov = censusCoverage();
    for (const char* id : { "G05", "G11", "G12" }) cov.emplace(id, "C2L");
    t.model->setLatchCodeBiasCoverage(cov);
    runEpoch(*t.model, censusEpoch());
    EXPECT_EQ(latch(*t.model).at("L2/C"), "C2L");
    EXPECT_EQ(t.model->latchBiasCoverageCounters().moved, 0);
}

/// An empty set (a stream without B records at the first epoch): every band falls back and
/// the latch equals the key off.
TEST(LatchBiasCoverage, EmptyCoverageFallsBackOnEveryBand) {
    ModelUnderTest off, on;
    ASSERT_TRUE(off.load(configText()));
    ASSERT_TRUE(on.load(configText()));
    on.model->setLatchCodeBiasCoverage({});
    runEpoch(*off.model, censusEpoch());
    runEpoch(*on.model, censusEpoch());
    EXPECT_EQ(latch(*on.model), latch(*off.model));
    const auto& c = on.model->latchBiasCoverageCounters();
    EXPECT_EQ(c.ruled, 0);
    EXPECT_EQ(c.fallback, 2);
    EXPECT_EQ(c.moved, 0);
}

/// Never handed a set: unarmed counters and today's latch (C2L by one satellite).
TEST(LatchBiasCoverage, NeverArmedLeavesTodaysLatch) {
    ModelUnderTest t;
    ASSERT_TRUE(t.load(configText()));
    runEpoch(*t.model, censusEpoch());
    EXPECT_EQ(latch(*t.model).at("L2/C"), "C2L");
    const auto& c = t.model->latchBiasCoverageCounters();
    EXPECT_FALSE(c.armed);
    EXPECT_EQ(c.ruled + c.fallback + c.moved, 0);
}

/// A set handed after the constellation is decided changes nothing.
TEST(LatchBiasCoverage, LateCoverageNeverMovesADecidedLatch) {
    ModelUnderTest t;
    ASSERT_TRUE(t.load(configText()));
    runEpoch(*t.model, censusEpoch());
    ASSERT_TRUE(t.model->canonicalDecided("GPS"));
    t.model->setLatchCodeBiasCoverage(censusCoverage());
    runEpoch(*t.model, censusEpoch());
    EXPECT_EQ(latch(*t.model).at("L2/C"), "C2L");
    EXPECT_EQ(t.model->latchBiasCoverageCounters().moved, 0);
}

// --------------------------------------------------------------------------
// (g) the loader
// --------------------------------------------------------------------------

/// A network producer config with the given closed_loop object body (the loader's minimum).
std::string networkText(const std::string& closed_loop_body) {
    return R"({
      "processing": { "mode": "ppp-rtk-network", "active_systems": ["GPS"],
                      "signal_priorities": { "GPS": "WC" } },
      "network": {
        "clock_datum_station": "AAAA",
        "closed_loop": { )" + closed_loop_body + R"( },
        "stations": [
          { "name": "AAAA", "position_ecef": [ -2493304.99, -4655214.79, 3565497.67 ] },
          { "name": "BBBB", "position_ecef": [ -2281621.75, -1453585.08, 5756964.89 ] }
        ]
      }
    })";
}

TEST(LatchBiasCoverage, KeyDefaultsOffAndParsesOn) {
    ModelUnderTest off, on;
    ASSERT_TRUE(off.load(networkText("")));
    ASSERT_TRUE(on.load(networkText(R"("code_latch_bias_coverage": true)")));
    EXPECT_FALSE(off.cfg.getNetworkConfig().closed_loop.code_latch_bias_coverage);
    EXPECT_TRUE(on.cfg.getNetworkConfig().closed_loop.code_latch_bias_coverage);
}
