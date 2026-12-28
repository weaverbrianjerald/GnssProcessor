/**
 * @file test_latch_bias_coverage.cpp
 * @brief Contract tests for `network.closed_loop.code_latch_bias_coverage`: the consumer's
 *        first-epoch signal latch counted on the stream's code and phase biases.
 *
 * Under the count rule a band's code goes to the code more satellites track.  At four starts of
 * the Oregon regional bed C2L wins band 2 by one satellite while the stream carries C2W code
 * biases only; the code-bias gap response then leaves every C2L row out and bars a new fix of
 * every GPS satellite for the whole run.  With the key, a code candidate counts only the
 * satellites whose code bias for it is on the stream at that epoch, and a band with no such
 * satellite on any code candidate keeps today's counts.
 *
 * The phase of a band is counted the same way.  At two starts of SCRZ one missing L2W phase let
 * L2S win band 2 (10 satellites to 9) while the stream carries L2W phase biases only; the rule for
 * satellites without a phase bias then left every GPS satellite out for the whole run.
 *
 * Covered here:
 *   (a) the pure re-count: a code without a stream bias leaves a ruled band, the others take
 *       their biased counts, the band's phase is judged apart and the priority order is kept;
 *   (b) a band with no biased code candidate falls back (today's counts), and is reported so;
 *   (c) the model: C2L 3 against C2W 2 with C2W biases only latches C2W, counted as moved, and
 *       a satellite tracking C2L without C2W is counted;
 *   (d) biases on both codes: the count rule's pick, nothing moved;
 *   (e) an empty coverage set: every band falls back, the latch equals the key off;
 *   (f) never handed a set (the key off): the counters stay unarmed and the latch is today's;
 *   (g) the loader: the key defaults to false and parses true;
 *   (h) the phase: the SCRZ epoch latches L2W, a stream without phase biases leaves the phase to
 *       its band's ruled code or, without one, to today's counts, a phase bias alone does not rule
 *       the band's code, and under the rule of preference the code follows the phase the stream corrects;
 *   (i) where a satellite without a phase bias is left out: a constellation without any phase bias
 *       on the stream is chosen epoch by epoch until it has one, and only then locked and counted;
 *       a band the stream corrects on phases the receiver does not have carries no phase, but
 *       never the last one; without that rule neither happens.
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
using Cell = PppModel::LatchCell;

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
    std::set<Cell> ruled, fallback;
    const auto out = PppModel::biasCoveredCandidates(in, { { "C2W", 10 } }, &ruled, &fallback);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0].signal, "C2W");
    EXPECT_EQ(out[0].count, 10);
    EXPECT_EQ(out[1].signal, "L2W");
    EXPECT_EQ(out[1].count, 11);
    EXPECT_EQ(ruled, (std::set<Cell>{ { "L2", 'C' } }));
    EXPECT_EQ(fallback, (std::set<Cell>{ { "L2", 'L' } }));   // no phase bias was counted
}

/// A band with no biased code candidate keeps today's counts, beside a ruled band.
TEST(LatchBiasCoverage, RecountKeepsABandWithoutAnyStreamCodeBias) {
    const std::vector<Cand> in{ { "C1C", "L1", 'C', 12 }, { "C5Q", "L5", 'C', 7 },
                                { "C5X", "L5", 'C', 3 } };
    std::set<Cell> ruled, fallback;
    const auto out = PppModel::biasCoveredCandidates(in, { { "C1C", 12 }, { "C5Q", 0 } },
                                                     &ruled, &fallback);
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[1].count, 7);
    EXPECT_EQ(out[2].count, 3);
    EXPECT_EQ(ruled, (std::set<Cell>{ { "L1", 'C' } }));
    EXPECT_EQ(fallback, (std::set<Cell>{ { "L5", 'C' } }));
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
    t.model->setLatchBiasCoverage(censusCoverage());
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
    t.model->setLatchBiasCoverage(cov);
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
    on.model->setLatchBiasCoverage({});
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
    t.model->setLatchBiasCoverage(censusCoverage());
    runEpoch(*t.model, censusEpoch());
    EXPECT_EQ(latch(*t.model).at("L2/C"), "C2L");
    EXPECT_EQ(t.model->latchBiasCoverageCounters().moved, 0);
}

// --------------------------------------------------------------------------
// (h) the phase
// --------------------------------------------------------------------------

namespace {

/// Band 2 as a receiver tracks it that reports two phases: L2W listed before L2S.
std::string twoPhaseText() {
    std::string s = configText();
    const std::string from = R"("C2W", "C2L", "L1C", "L1W", "L2W", "L2L")";
    const std::string to   = R"("C2W", "C2S", "L1C", "L1W", "L2W", "L2S")";
    s.replace(s.find(from), from.size(), to);
    return s;
}

/// SCRZ, 2026 day 145, 00:57:00, in miniature: three satellites with C2W, L2S on all three and
/// L2W on two, because one L2W phase is missing in this epoch.
std::vector<RinexObservation> scrzEpoch() {
    const std::vector<std::string> full{ "C1C", "C2W", "L1C", "L2W", "L2S" };
    return { sat("G16", full), sat("G26", full), sat("G31", { "C1C", "C2W", "L1C", "L2S" }) };
}

/// The stream of the record: C1C, C2W, L1C and L2W of every satellite, nothing for L2S.
std::set<std::pair<std::string, std::string>> scrzCoverage() {
    std::set<std::pair<std::string, std::string>> s;
    for (const char* id : { "G16", "G26" })
        for (const char* sig : { "C1C", "C2W", "L1C", "L2W" }) s.emplace(id, sig);
    for (const char* sig : { "C1C", "C2W", "L1C" }) s.emplace("G31", sig);
    return s;
}

}  // namespace

/// Without the rule L2S wins by one satellite; with it the phase the stream corrects is latched.
TEST(LatchBiasCoverage, OneMissingPhaseDoesNotLatchAPhaseTheStreamDoesNotCorrect) {
    ModelUnderTest off, on;
    ASSERT_TRUE(off.load(twoPhaseText()));
    ASSERT_TRUE(on.load(twoPhaseText()));
    on.model->setLatchBiasCoverage(scrzCoverage());
    runEpoch(*off.model, scrzEpoch());
    runEpoch(*on.model, scrzEpoch());
    EXPECT_EQ(latch(*off.model).at("L2/L"), "L2S");
    EXPECT_EQ(latch(*on.model).at("L2/L"), "L2W");
    EXPECT_EQ(latch(*on.model).at("L2/C"), "C2W");
    EXPECT_EQ(latch(*on.model).at("L1/L"), "L1C");
    const auto& c = on.model->latchBiasCoverageCounters();
    EXPECT_EQ(c.phase_ruled, 2);   // L1 and L2
    EXPECT_EQ(c.phase_moved, 1);
    EXPECT_EQ(c.phase_fallback, 0);
    EXPECT_EQ(c.sats_without_phase, 1);   // G31 has no L2W this epoch
    EXPECT_EQ(c.moved, 0);
}

/// A stream with code biases alone (no phase biases yet, or a float product): the codes are ruled, and each band's
/// phase follows its code, L2W beside C2W although one satellite more has L2S.
TEST(LatchBiasCoverage, WithoutPhaseBiasesOnTheStreamAPhaseFollowsItsBandsRuledCode) {
    ModelUnderTest t;
    ASSERT_TRUE(t.load(twoPhaseText()));
    std::set<std::pair<std::string, std::string>> codes;
    for (const auto& p : scrzCoverage())
        if (p.second[0] == 'C') codes.insert(p);
    t.model->setLatchBiasCoverage(codes);
    runEpoch(*t.model, scrzEpoch());
    EXPECT_EQ(latch(*t.model).at("L2/L"), "L2W");
    EXPECT_EQ(latch(*t.model).at("L2/C"), "C2W");
    EXPECT_EQ(latch(*t.model).at("L1/L"), "L1C");
    EXPECT_TRUE(t.model->canonicalDecided("GPS"));   // no rule leaves satellites out here: locked at once
    const auto& c = t.model->latchBiasCoverageCounters();
    EXPECT_EQ(c.phase_ruled, 0);
    EXPECT_EQ(c.phase_fallback, 2);
    EXPECT_EQ(c.phase_followed, 1);   // L1C stood already
    EXPECT_EQ(c.ruled, 2);
}

/// A phase follows only a code that the stream has ruled, and only to a phase that some satellite has.
TEST(LatchBiasCoverage, APhaseDoesNotFollowAnUnruledCodeNorToAPhaseNobodyHas) {
    ModelUnderTest unruled, absent;
    ASSERT_TRUE(unruled.load(twoPhaseText()));
    ASSERT_TRUE(absent.load(twoPhaseText()));
    unruled.model->setLatchBiasCoverage({});   // no bias of any kind
    runEpoch(*unruled.model, scrzEpoch());
    EXPECT_EQ(latch(*unruled.model).at("L2/L"), "L2S");
    EXPECT_EQ(unruled.model->latchBiasCoverageCounters().phase_followed, 0);

    const std::vector<std::string> noL2w{ "C1C", "C2W", "L1C", "L2S" };
    absent.model->setLatchBiasCoverage({ { "G16", "C2W" }, { "G26", "C2W" } });
    runEpoch(*absent.model, { sat("G16", noL2w), sat("G26", noL2w) });
    EXPECT_EQ(latch(*absent.model).at("L2/C"), "C2W");
    EXPECT_EQ(latch(*absent.model).at("L2/L"), "L2S");
    EXPECT_EQ(absent.model->latchBiasCoverageCounters().phase_followed, 0);
}

/// A band's code and phase are judged apart: a phase bias does not rule the code.
TEST(LatchBiasCoverage, RecountJudgesABandsCodeAndPhaseApart) {
    const std::vector<Cand> in{ { "C2W", "L2", 'C', 9 }, { "C2S", "L2", 'C', 10 },
                                { "L2W", "L2", 'L', 9 }, { "L2S", "L2", 'L', 10 } };
    std::set<Cell> ruled, fallback;
    const auto out = PppModel::biasCoveredCandidates(in, { { "L2W", 9 } }, &ruled, &fallback);
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].signal, "C2W");
    EXPECT_EQ(out[1].signal, "C2S");
    EXPECT_EQ(out[2].signal, "L2W");
    EXPECT_EQ(ruled, (std::set<Cell>{ { "L2", 'L' } }));
    EXPECT_EQ(fallback, (std::set<Cell>{ { "L2", 'C' } }));
}

/// Under the rule of preference the code follows the phase's attribute.  The civil signals stand first in this list and
/// have code biases, but the stream carries phase biases for L2W alone: the phase goes to L2W and takes the code along.
TEST(LatchBiasCoverage, UnderThePreferenceRuleTheCodeFollowsThePhaseTheStreamCorrects) {
    std::string text = twoPhaseText();
    const auto swap = [&text](const std::string& from, const std::string& to) {
        ASSERT_NE(text.find(from), std::string::npos) << from;
        text.replace(text.find(from), from.size(), to);
    };
    swap(R"("C2W", "C2S")", R"("C2S", "C2W")");
    swap(R"("L2W", "L2S")", R"("L2S", "L2W")");
    swap(R"("active_systems": ["GPS"],)", R"("active_systems": ["GPS"], "canonical_signal_rule": "priority",)");
    ModelUnderTest off, on;
    ASSERT_TRUE(off.load(text));
    ASSERT_TRUE(on.load(text));
    const std::vector<std::string> all{ "C1C", "C2S", "C2W", "L1C", "L2S", "L2W" };
    const std::vector<RinexObservation> epoch{ sat("G16", all), sat("G26", all), sat("G31", all) };
    std::set<std::pair<std::string, std::string>> stream;
    for (const char* id : { "G16", "G26", "G31" })
        for (const char* sig : { "C1C", "C2S", "C2W", "L1C", "L2W" }) stream.emplace(id, sig);
    on.model->setLatchBiasCoverage(stream);
    runEpoch(*off.model, epoch);
    runEpoch(*on.model, epoch);
    EXPECT_EQ(latch(*off.model).at("L2/L"), "L2S");
    EXPECT_EQ(latch(*off.model).at("L2/C"), "C2S");
    EXPECT_EQ(latch(*on.model).at("L2/L"), "L2W");
    EXPECT_EQ(latch(*on.model).at("L2/C"), "C2W");
    const auto& c = on.model->latchBiasCoverageCounters();
    EXPECT_EQ(c.phase_moved, 1);
    EXPECT_EQ(c.moved, 1);   // C2S has its biases; it moved with the phase
}

// --------------------------------------------------------------------------
// (i) where a satellite without a phase bias is left out
// --------------------------------------------------------------------------

namespace {

using Phases = std::set<std::pair<std::string, std::string>>;

/// The phases the stream of the record corrects.
const Phases kStreamPhases{ { "GPS", "L1C" }, { "GPS", "L2W" } };

}  // namespace

/// A live receiver that hears its satellites before the first correction: nothing is locked on the empty stream, and the
/// first epoch with phase biases decides as if it were the receiver's first.
TEST(LatchBiasCoverage, AnEmptyStreamKeepsTheChoiceOpenUntilItsFirstPhaseBias) {
    ModelUnderTest t, fresh;
    ASSERT_TRUE(t.load(twoPhaseText()));
    ASSERT_TRUE(fresh.load(twoPhaseText()));
    for (int k = 0; k < 3; ++k) {
        t.model->setLatchBiasCoverage({}, Phases{});
        runEpoch(*t.model, scrzEpoch());
        EXPECT_FALSE(t.model->canonicalDecided("GPS"));
        EXPECT_EQ(latch(*t.model).at("L2/L"), "L2S");   // this epoch's choice, by today's counts
    }
    EXPECT_EQ(t.model->latchesOpen().at("GPS"), 3);

    for (ModelUnderTest* m : { &t, &fresh }) {
        m->model->setLatchBiasCoverage(scrzCoverage(), kStreamPhases);
        runEpoch(*m->model, scrzEpoch());
        EXPECT_TRUE(m->model->canonicalDecided("GPS"));
        EXPECT_EQ(latch(*m->model).at("L2/L"), "L2W");
    }
    EXPECT_EQ(latch(*t.model), latch(*fresh.model));
    EXPECT_TRUE(t.model->latchesOpen().empty());
    const auto& c = t.model->latchBiasCoverageCounters();
    const auto& f = fresh.model->latchBiasCoverageCounters();
    EXPECT_EQ(c.open_epochs, 3);
    EXPECT_EQ(c.decided_late, 1);
    EXPECT_EQ(f.open_epochs + f.decided_late, 0);
    // The open epochs leave no other count behind.
    EXPECT_EQ(c.ruled, f.ruled);
    EXPECT_EQ(c.fallback, f.fallback);
    EXPECT_EQ(c.phase_ruled, f.phase_ruled);
    EXPECT_EQ(c.phase_moved, f.phase_moved);
    EXPECT_EQ(c.phase_fallback, f.phase_fallback);

    // Decided is decided: a stream that loses its biases later opens nothing.
    t.model->setLatchBiasCoverage({}, Phases{});
    runEpoch(*t.model, scrzEpoch());
    EXPECT_TRUE(t.model->canonicalDecided("GPS"));
    EXPECT_EQ(latch(*t.model).at("L2/L"), "L2W");
}

/// A choice that an open epoch made and the deciding one does not make leaves nothing behind.
TEST(LatchBiasCoverage, TheDecidingEpochReplacesTheOpenChoiceWhole) {
    ModelUnderTest t;
    ASSERT_TRUE(t.load(twoPhaseText()));
    t.model->setLatchBiasCoverage({}, Phases{});
    runEpoch(*t.model, scrzEpoch());
    ASSERT_EQ(latch(*t.model).count("L2/C"), 1u);
    const std::vector<std::string> l1{ "C1C", "L1C" };
    t.model->setLatchBiasCoverage({ { "G16", "C1C" }, { "G16", "L1C" } }, kStreamPhases);
    runEpoch(*t.model, { sat("G16", l1), sat("G26", l1) });
    EXPECT_EQ(latch(*t.model), (std::map<std::string, std::string>{ { "L1/C", "C1C" }, { "L1/L", "L1C" } }));
}

/// Satellites without any phase are not left out by the rule, so there the choice is locked at once.
TEST(LatchBiasCoverage, AReceiverWithCodeAloneIsDecidedAtOnce) {
    ModelUnderTest t;
    ASSERT_TRUE(t.load(twoPhaseText()));
    t.model->setLatchBiasCoverage({}, Phases{});
    runEpoch(*t.model, { sat("G16", { "C1C", "C2W" }), sat("G26", { "C1C", "C2S" }) });
    EXPECT_TRUE(t.model->canonicalDecided("GPS"));
    EXPECT_EQ(t.model->latchBiasCoverageCounters().open_epochs, 0);
}

/// A receiver without L2W: band 2 carries no phase, and the satellites keep L1C, which the stream corrects.
TEST(LatchBiasCoverage, ABandCorrectedOnlyOnPhasesTheReceiverLacksGivesUpItsPhase) {
    ModelUnderTest t, off;
    ASSERT_TRUE(t.load(twoPhaseText()));
    ASSERT_TRUE(off.load(twoPhaseText()));
    const std::vector<std::string> l2s{ "C1C", "C2S", "L1C", "L2S" };
    const std::vector<RinexObservation> epoch{ sat("G16", l2s), sat("G26", l2s) };
    const Phases have{ { "G16", "C1C" }, { "G16", "L1C" }, { "G26", "C1C" }, { "G26", "L1C" } };
    t.model->setLatchBiasCoverage(have, kStreamPhases);
    off.model->setLatchBiasCoverage(have);
    runEpoch(*t.model, epoch);
    runEpoch(*off.model, epoch);
    EXPECT_TRUE(t.model->canonicalDecided("GPS"));
    EXPECT_EQ(latch(*t.model).count("L2/L"), 0u);
    EXPECT_EQ(latch(*t.model).at("L1/L"), "L1C");
    EXPECT_EQ(latch(*t.model).at("L2/C"), "C2S");
    EXPECT_EQ(t.model->latchBiasCoverageCounters().phase_given_up, 1);
    EXPECT_EQ(latch(*off.model).at("L2/L"), "L2S");   // a float ambiguity takes the missing bias up: the phase stays
    EXPECT_EQ(off.model->latchBiasCoverageCounters().phase_given_up, 0);
}

/// The bands beyond reach: never one with a corrected phase here, never one the stream says nothing of, and never the
/// last phase of the constellation.
TEST(LatchBiasCoverage, WhichBandsAreBeyondReach) {
    using Names = std::set<std::string>;
    const std::map<std::string, std::set<std::string>> stream{ { "L1", { "L1C" } }, { "L2", { "L2W" } } };
    const Cand l1c{ "L1C", "L1", 'L', 9 }, l1w{ "L1W", "L1", 'L', 9 }, l2w{ "L2W", "L2", 'L', 1 },
        l2s{ "L2S", "L2", 'L', 9 }, l5q{ "L5Q", "L5", 'L', 5 }, c2w{ "C2W", "L2", 'C', 9 };
    EXPECT_EQ(PppModel::phaseBandsBeyondReach({ l1c, c2w, l2s }, stream), (Names{ "L2" }));
    EXPECT_EQ(PppModel::phaseBandsBeyondReach({ l1c, l2w, l2s }, stream), Names{});   // one satellite has L2W
    EXPECT_EQ(PppModel::phaseBandsBeyondReach({ l1c, l2w, l5q }, stream), Names{});   // nothing known of band 5
    EXPECT_EQ(PppModel::phaseBandsBeyondReach({ l1w, l2s }, stream), Names{});        // no band would be left
    EXPECT_EQ(PppModel::phaseBandsBeyondReach({ l1c, l2s }, {}), Names{});            // no phase bias on the stream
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
