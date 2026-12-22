/**
 * @file test_run_end_counts.cpp
 * @brief Run-end lines name what they counted, and say so when nothing was counted.
 *
 * One case per line: the causes of the free-epoch latch in words, each cause bit under its own word; the common-band
 * report's split-referenced satellites on a run without an anchor election; the anchor-slip handovers that found no
 * successor; the held S-basis with the erase one of its keys keeps on purpose; the second phase channel's slips.
 */
#include "network/assembly/LatchCauses.hpp"
#include "network/assembly/SecondPhaseScope.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/slip/CommonBandScope.hpp"
#include "network/slip/SlipQcRunEnd.hpp"
#include "network/solve/PhaseDatum.hpp"
#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "../support/NetworkTestRun.hpp"
#include "ConfigLoadCapture.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <numeric>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace GnssProcessor;
using GnssProcessor::TestSupport::contains;
using GnssProcessor::TestSupport::loadNetworkConfigCapturing;

namespace {

/// The prerequisites of the float vehicle on the prioritized datum (the loader checks them first).
const std::string kFloatVehicle =
    "    \"ambiguity_vehicle\": \"float_kf\",\n"
    "    \"phase_leveling\": true,\n"
    "    \"shared_carry_full_cov\": true,\n"
    "    \"carry_conditional_coupling\": true,\n"
    "    \"phase_datum_prioritized\": true,\n";
const std::string kHeldBasis = "    \"phase_datum_held_basis\": true,\n";

/// A run whose reports write into @c text.
struct ReportBed {
    std::ostringstream              text;
    std::shared_ptr<spdlog::logger> log;
    std::unique_ptr<NetworkTestRun> run;

    explicit ReportBed(const std::string& name, const GnssConfig& config = GnssConfig{})
        : log(std::make_shared<spdlog::logger>(name, std::make_shared<spdlog::sinks::ostream_sink_mt>(text))),
          run(std::make_unique<NetworkTestRun>(config, log)) {
        log->set_level(spdlog::level::info);
    }

    /// The first line @p report prints that contains @p tag ("" when none does); each call prints afresh.
    std::string line(int (*report)(const NetworkRunEndView&), const std::string& tag) {
        text.str("");
        NetworkRun& r = run->run();
        const NetworkRunEndInputs inputs{r.engines, r.emit, r.timing, r.closed_loop};
        const NetworkRunEndView view{run->ctx(), run->config(), log, run->traces(), run->setup(), inputs, 0.0};
        EXPECT_EQ(report(view), 0);
        log->flush();
        std::istringstream in(text.str());
        for (std::string l; std::getline(in, l);)
            if (contains(l, tag)) return l;
        return {};
    }
};

}  // namespace

// ---- The latch's causes ----

TEST(RunEndCounts, EveryCauseOfTheLatchHasItsRowAndItsBit) {
    using L = RelevelEpochState;
    // The bits stand as numbers in traces and in kept runs, so a cause keeps its value.
    const std::vector<std::tuple<std::uint16_t, int, std::string>> causes = {
        {L::kCauseMw, 1, "mw"},
        {L::kCauseLli, 2, "lli"},
        {L::kCauseIfTd, 4, "if_td"},
        {L::kCauseT4Attrib, 8, "t4_attrib"},
        {L::kCauseT4Consens, 16, "t3_consensus"},
        {L::kCauseWindup, 32, "windup"},
        {L::kCauseGap, 64, "gap_reentry"},
        {L::kCauseGfJump, 128, "gf_jump"},
        {L::kCauseStationOpen, 256, "station_open"}};
    ASSERT_EQ(static_cast<int>(causes.size()), kLatchCauses - 1);
    // A bit written as a number would compile and stand in no count: every constant names its row.
    std::ifstream in(std::filesystem::path(GNSS_PROJECT_ROOT) / "include/network/driver/RunTypes.hpp");
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::regex constant(R"(\bkCause\w+\s*=\s*(latchCauseBit\(\"\w+\"\)|[^;]*);)");
    std::size_t found = 0;
    for (std::sregex_iterator it(text.begin(), text.end(), constant), end; it != end; ++it, ++found)
        EXPECT_EQ((*it)[1].str().rfind("latchCauseBit(", 0), 0u) << (*it)[0].str();
    EXPECT_EQ(found, causes.size());
    unsigned seen = 0;
    for (const auto& [bit, value, name] : causes) {
        EXPECT_EQ(bit, value) << name;
        EXPECT_EQ(bit, 1u << latchCausePlace(name)) << name;
        EXPECT_STREQ(latchCauseName(latchCausePlace(name)), name.c_str());
        EXPECT_EQ(seen & bit, 0u) << name;
        seen |= bit;
    }
    EXPECT_STREQ(latchCauseName(kLatchCauses - 1), "none");
    EXPECT_STREQ(latchCauseName(kLatchCauses), "?");
    EXPECT_STREQ(latchCauseName(-1), "?");
    // A name without a row: a constant that asks for it does not compile, a call says so.
    EXPECT_THROW(latchCauseBit("no_such_cause"), std::logic_error);
}

TEST(RunEndCounts, EveryCauseBitOfTheLatchCountsUnderItsOwnWord) {
    using L = RelevelEpochState;
    const std::vector<std::pair<std::uint16_t, std::string>> causes = {
        {L::kCauseMw, "MW"},
        {L::kCauseLli, "LLI"},
        {L::kCauseIfTd, "IF-TD"},
        {L::kCauseT4Attrib, "injected by a test event"},
        {L::kCauseT4Consens, "RAIM consensus"},
        {L::kCauseWindup, "wind-up restart"},
        {L::kCauseGap, "gap re-entry"},
        {L::kCauseGfJump, "GF jump"},
        {L::kCauseStationOpen, "earthquake response"}};
    ASSERT_EQ(causes.size(), LatchCauseCounts{}.size());
    for (const auto& [bit, word] : causes) {
        LatchCauseCounts n{};
        latchCauseCount(bit, n);
        EXPECT_EQ(std::accumulate(n.begin(), n.end(), 0LL), 1) << word;
        const std::string words = ", " + latchCauseWords(n) + ",";
        EXPECT_TRUE(contains(words, ", " + word + " 1,")) << words;
    }
}

TEST(RunEndCounts, AnArcWithTwoCausesCountsUnderBothAndZerosArePrinted) {
    LatchCauseCounts n{};
    latchCauseCount(static_cast<std::uint16_t>(RelevelEpochState::kCauseMw | RelevelEpochState::kCauseStationOpen), n);
    latchCauseCount(RelevelEpochState::kCauseMw, n);
    latchCauseCount(0, n);   // latched without a recorded cause: under none
    // Nothing sets RAIM's consensus bit, so its zero is not printed.
    EXPECT_EQ(latchCauseWords(n), "MW 2, LLI 0, IF-TD 0, injected by a test event 0, wind-up restart 0, gap re-entry 0, "
                                  "GF jump 0, earthquake response 1");
}

// ---- The split-referenced satellites ----

TEST(RunEndCounts, TheSplitReferencesAreAMeanOnlyWhenAnAnchorElectionRan) {
    ReportBed bed("rec_split");
    const std::string none = bed.line(networkCommonBandScopeRunEnd, "common-band scope");
    EXPECT_TRUE(contains(none, "weak silences 0; split-referenced satellites not counted, no anchor election ran "
                               "[knob off")) << none;
    auto& c = bed.run->ctx().counters;
    c.n_cb_split_epochs    = 4;
    c.n_cb_split_sats_sum  = 6;
    c.n_cb_split_sats_max  = 3;
    c.n_cb_split_multi_sum = 30;
    const std::string some = bed.line(networkCommonBandScopeRunEnd, "common-band scope");
    EXPECT_TRUE(contains(some, "weak silences 0; split-referenced satellites mean 1.5 / max 3 of 7.5 anchored "
                               "[knob off")) << some;
}

// ---- The anchor-slip handovers ----

TEST(RunEndCounts, AHandoverWithoutASuccessorIsNoDeadWiring) {
    const auto loaded = loadNetworkConfigCapturing(
        "rec_anchor", "    \"phase_datum_prioritized\": true,\n"
                      "    \"cycle_slip\": { \"anchor_slip_handover\": true },\n");
    ASSERT_TRUE(loaded.ok) << loaded.text;
    ASSERT_TRUE(loaded.config.networkCycleSlipAnchorSlipHandover());
    ReportBed bed("rec_anchor", loaded.config);
    auto& c = bed.run->ctx().counters;
    c.n_anc_slip_staged       = 3;
    c.n_anc_slip_epochs       = 2;
    c.n_anc_slip_no_successor = 1;
    c.n_anc_slip_inert        = 2;
    const std::string line = bed.line(networkSlipQcRunEnd, "family(ies) staged over");
    EXPECT_TRUE(contains(line, "3 family(ies) staged over 2 epoch(s)")) << line;
    EXPECT_TRUE(contains(line, "1 with NO successor")) << line;
    EXPECT_TRUE(contains(line, "2 inert")) << line;
    // The ban met the election: it left one family without a candidate.
    EXPECT_EQ(bed.line(networkSlipQcRunEnd, "(anchor-slip handovers): DEAD WIRING"), "");
    c.n_anc_slip_no_successor = 0;
    c.n_anc_slip_inert        = 3;
    EXPECT_NE(bed.line(networkSlipQcRunEnd, "(anchor-slip handovers): DEAD WIRING"), "");
}

// ---- The held S-basis ----

TEST(RunEndCounts, TheHeldBasisIsAnErrorOnlyWhenItWasNotHeld) {
    for (const bool keeps_erase : {false, true}) {
        SCOPED_TRACE(keeps_erase);
        const auto loaded = loadNetworkConfigCapturing(
            keeps_erase ? "rec_held_erase" : "rec_held",
            kFloatVehicle + kHeldBasis + (keeps_erase ? "    \"phase_datum_held_cold_release\": true,\n" : ""));
        ASSERT_TRUE(loaded.ok) << loaded.text;
        ReportBed bed(keeps_erase ? "rec_held_erase" : "rec_held", loaded.config);
        ASSERT_TRUE(bed.run->ctx().knobs.pd_held_basis);
        ASSERT_EQ(bed.run->ctx().knobs.pd_held_cold_release, keeps_erase);
        auto& c = bed.run->ctx().counters;
        EXPECT_TRUE(contains(bed.line(networkPhaseDatumRunEnd, "held S-basis"), "[info]"));
        c.pa_reref_erase_total = 5;
        const std::string erased = bed.line(networkPhaseDatumRunEnd, "held S-basis");
        if (keeps_erase) {
            EXPECT_TRUE(contains(erased, "[info]")) << erased;
            EXPECT_TRUE(contains(erased, "Carried ambiguities erased at an anchor re-reference: 5 "
                                         "(network.phase_datum_held_cold_release keeps the erase")) << erased;
            EXPECT_FALSE(contains(erased, "RETIRED")) << erased;
        } else {
            EXPECT_TRUE(contains(erased, "[error]")) << erased;
            EXPECT_TRUE(contains(erased, "Network-wide anchor-reref ERASES: 5 (RETIRED")) << erased;
        }
        c.pa_reref_erase_total   = 0;
        c.n_pb_basis_value_drift = 1;   // the held property's own alarm, whatever the erase
        EXPECT_TRUE(contains(bed.line(networkPhaseDatumRunEnd, "held S-basis"), "[error]"));
    }
}

// ---- The second phase channel ----

TEST(RunEndCounts, TheSecondPhasesSlipsAreCountedByCause) {
    const auto loaded = loadNetworkConfigCapturing(
        "rec_second", "    \"second_phase_channel\": true,\n" + kFloatVehicle + kHeldBasis);
    ASSERT_TRUE(loaded.ok) << loaded.text;
    ASSERT_TRUE(loaded.config.networkSecondPhaseRowsActive());
    ReportBed bed("rec_second", loaded.config);
    NetworkTestRun& run = *bed.run;
    run.setup().stations.resize(2);
    run.setup().stations[0].name = "AAAA";
    run.setup().stations[1].name = "BBBB";
    run.setup().stations[1].spc_cells.insert(StateKeys::makeSatPhaseBiasKey("G05", "L1W"));
    using L = RelevelEpochState;
    auto& freed = run.ep().events.slip.relevel.free_cause;
    const std::string second = StateKeys::makeAmbiguityKey("G05", "L1W");
    const std::string latched = StateKeys::makeAmbiguityKey("G05", "L1C");
    freed[{1, second}]  = static_cast<std::uint16_t>(L::kCauseGap | L::kCauseStationOpen);
    freed[{1, latched}] = L::kCauseMw;   // the latched arc: not a second phase
    freed[{0, second}]  = L::kCauseMw;   // no such cell at this station
    networkSecondPhaseEpochTail(run.run(), run.ep());
    auto& c = run.ctx().counters.second_phase;
    EXPECT_EQ(c.slip_arcs, 1);
    c.cells = 1;   // a run with a second phase prints the census
    const std::string line = bed.line(networkSecondPhaseScopeRunEnd, "slip census on second-phase arcs");
    EXPECT_TRUE(contains(line, "1 arc-epoch(s) in the free-epoch latch: MW 0, LLI 0, IF-TD 0, injected by a test "
                               "event 0, wind-up restart 0, gap re-entry 1, GF jump 0, earthquake response 1.")) << line;
    EXPECT_FALSE(contains(line, "consensus")) << line;
    EXPECT_TRUE(contains(line, "(network.cycle_slip.gap_reentry_relevel, NOT armed)")) << line;
    EXPECT_TRUE(contains(line, "(network.cycle_slip.gap_reentry_per_signal, NOT armed)")) << line;
    EXPECT_EQ(bed.line(networkSecondPhaseScopeRunEnd, "NONE was ever in the free-epoch latch"), "");
    c.slip_arcs = 0;
    EXPECT_NE(bed.line(networkSecondPhaseScopeRunEnd, "NONE was ever in the free-epoch latch"), "");
}
