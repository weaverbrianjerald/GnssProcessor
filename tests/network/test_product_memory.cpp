/**
 * @file test_product_memory.cpp
 * @brief What the product states beside its corrections, across a stop: the clocks' accuracy scale and the scope of a datum change.
 *
 * Cases:
 *  - the residual classes' running scales and the census's phase come back (network/state/ProductMemory.hpp), and the next sweep falls where
 *    it falls without a stop; the second write is the first;
 *  - a state without the lines begins both anew, as before; a damaged class line costs its class alone, a damaged network's line all;
 *  - a run without the census writes nothing;
 *  - the marks still owed to a satellite come back, whatever their cause, beside those the records hold; a line with an unknown cause is refused;
 *  - a datum change in the first epoch after a stop marks the clocks alone, as without the stop, where the emitter has its last two clocks back; from a
 *    state without them it marks every channel.
 */

#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceWithoutStationKeys.hpp"
#include "../support/TestTempDir.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/qc/RedundancyCensus.hpp"
#include "network/qc/Vcf.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationMemory.hpp"
#include "network/state/ProductMemory.hpp"
#include "products/NetworkProductEmitter.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "products/StateText.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

bool load(GnssConfig& cfg, const std::string& tag, int stride = 10) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    gnss_test::withoutStationKeys(j);
    j["network"]["redundancy_census_stride"] = stride;
    if (stride == 0) {   // the census off, and with it what the loader refuses without its sweeps
        j["network"]["redundancy_escalate_sigma"] = 0.0;
        for (const char* reader : {"mdb", "vcf", "vcf_apply", "block_baarda", "block_baarda_corroborate", "block_baarda_estimable", "congruence_screen"}) j["network"][reader] = false;
    }
    const fs::path p = gnss_test::tempDir() / ("gnss_pm_" + tag + ".json");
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
    explicit Bed(const GnssConfig& cfg) : fx(cfg) { fx.setup().stations.emplace_back().name = "AAAA"; }
    NetworkVcfState& vcf() { return fx.ctx().carry.vcf; }
    long long& passes() { return fx.ctx().counters.redun_epochs; }
    std::string write() { long long n = 0; return networkStationMemoryWrite(fx.run(), n); }
    void restore(const std::string& section) {
        fx.ctx().carry.resume.station_memory = section;
        networkStationMemoryRestore(fx.run());
    }
};

NetworkVcfClassState scale(VcfKind kind, char sys, const std::string& signal, double g, long long sweeps) {
    NetworkVcfClassState c;
    c.kind = kind; c.sys = sys; c.signal = signal; c.ewma_f = 1.1 * g; c.ewma_g = g; c.sweeps = sweeps; c.rho_last = 2.0 / 3.0; c.identifiable_last = true;
    return c;
}

void fill(Bed& b) {
    b.passes()            = 363;
    b.vcf().first_sweep_s = 1.4e9 + 30.0;
    b.vcf().classes["code"]  = scale(VcfKind::Code, '*', "", 0.1 / 3.0, 37);
    b.vcf().classes["phase"] = scale(VcfKind::Phase, '*', "", 0.7, 37);
    b.vcf().classes["G L1C"] = scale(VcfKind::Phase, 'G', "L1C", 0.6, 36);
}

auto of(const NetworkVcfClassState& c) { return std::tie(c.kind, c.sys, c.signal, c.ewma_f, c.ewma_g, c.sweeps, c.rho_last, c.identifiable_last); }

std::string without(const std::string& section, const std::string& tag) {
    std::string        out;
    std::istringstream is(section);
    for (std::string line; std::getline(is, line);)
        if (line.rfind(tag, 0) != 0) out += line + '\n';
    return out;
}

std::string cut(const std::string& section, const std::string& start) {
    const std::size_t at = section.find("\n" + start) + 1, end = section.find('\n', at);
    return section.substr(0, section.rfind(',', end)) + section.substr(end);
}

/// Five satellites whose clocks drift, one epoch each 30 s; @p step moves all clocks at once.
NetworkSolutionEpoch epochAt(int k, double step = 0.0) {
    NetworkSolutionEpoch sol;
    sol.epoch_time = GnssTime{2313, 276060.0 + 30.0 * k};
    sol.iod_ssr = 3; sol.provider_id = 42; sol.solution_id = 1;
    int i = 0;
    for (const char* s : {"G10", "G12", "G15", "G23", "G24"}) {
        NetworkSatSolution ns;
        ns.sat = s; ns.has_clock = true; ns.clock_c0_m = 1.0 + 0.1 * i + 0.002 * (i + 1) * k + step;
        ns.code_bias_m["C1C"] = 0.2 + 0.01 * i;
        ns.phase_bias["L1C"]  = NetworkPhaseBias{0.10 + 0.01 * i, true, 1};
        sol.sats.push_back(ns);
        ++i;
    }
    return sol;
}

/// The satellites that keep their phase bias's mark, and those reported, of a common step at epoch 3.
std::pair<int, int> clockOnlyOf(NetworkProductEmitter& e) {
    SsrCorrectionStore store;
    e.markDatumChange(std::set<char>{'G'});
    e.emitToStore(epochAt(3, 0.25), store);
    int n = 0;
    for (const auto& ev : e.datumScopeEvents()) n += ev.clock_only ? 1 : 0;
    return {n, static_cast<int>(e.datumScopeEvents().size())};
}

}  // namespace

TEST(ProductMemory, TheScalesAndTheCensusGoOn) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "round"));
    Bed writer(cfg);
    fill(writer);
    const std::string section = writer.write();
    Bed leg(cfg);
    leg.restore(section);
    EXPECT_EQ(leg.passes(), 363);
    EXPECT_FALSE(censusSweepsThisEpoch(leg.passes(), 10, false));       // the first epoch after the stop
    EXPECT_TRUE(censusSweepsThisEpoch(leg.passes() + 7, 10, false));    // where the run without a stop sweeps
    EXPECT_EQ(leg.vcf().first_sweep_s, 1.4e9 + 30.0);
    ASSERT_EQ(leg.vcf().classes.size(), 3u);
    for (const auto& [key, c] : writer.vcf().classes) EXPECT_EQ(of(leg.vcf().classes.at(key)), of(c)) << key;
    EXPECT_EQ(networkVcfApplyScale(leg.vcf(), VcfKind::Code), networkVcfApplyScale(writer.vcf(), VcfKind::Code));
    EXPECT_LT(networkVcfApplyScale(leg.vcf(), VcfKind::Code), 0.2);
    EXPECT_EQ(leg.write(), section);
}

TEST(ProductMemory, WithoutTheLinesTheScalesBeginAnew) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "older"));
    Bed writer(cfg);
    fill(writer);
    Bed leg(cfg);
    leg.restore(without(without(writer.write(), "VF,"), "VC,"));
    EXPECT_EQ(leg.passes(), 0);
    EXPECT_EQ(networkVcfApplyScale(leg.vcf(), VcfKind::Code), 1.0);
}

TEST(ProductMemory, ADamagedLineCostsWhatItHolds) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "damage"));
    Bed writer(cfg);
    fill(writer);
    const std::string good = writer.write();
    Bed one(cfg);
    one.restore(cut(good, "VC,G L1C"));
    EXPECT_EQ(one.vcf().classes.size(), 2u);
    EXPECT_EQ(one.fx.ctx().counters.station_memory_refused_malformed, 1);
    EXPECT_EQ(one.passes(), 363);
    Bed all(cfg);
    all.restore(cut(good, "VF,"));
    EXPECT_TRUE(all.vcf().classes.empty());
    EXPECT_EQ(all.passes(), 0);
}

TEST(ProductMemory, NothingWithoutTheCensus) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "off", 0));
    Bed writer(cfg);
    ASSERT_FALSE(writer.fx.ctx().knobs.redun_census_on);
    fill(writer);
    const std::string section = writer.write();
    EXPECT_EQ(section.find("\nVF,"), std::string::npos);
    EXPECT_EQ(section.find("\nVC,"), std::string::npos);
}

TEST(ProductMemory, TheMarksStillOwedComeBack) {
    GnssConfig cfg;
    ASSERT_TRUE(load(cfg, "marks"));
    Bed writer(cfg);
    net::NetworkEntities& w = writer.fx.ctx().entities;
    net::markSat(w, "G05", net::Disc::ClockAnchor);
    net::markSat(w, "G05", net::Disc::CbReseed);
    net::markSat(w, "E11", &net::SatelliteState::gl_mark_owed);
    const std::string section = writer.write();
    Bed leg(cfg);
    leg.restore(section);
    net::NetworkEntities& e = leg.fx.ctx().entities;
    EXPECT_TRUE(net::hasSat(e.sats, "G05", net::Disc::ClockAnchor));
    EXPECT_TRUE(net::hasSat(e.sats, "G05", net::Disc::CbReseed));
    EXPECT_FALSE(net::hasSat(e.sats, "G05", net::Disc::UraRetro));
    EXPECT_FALSE(net::hasSat(e.sats, "E11", net::Disc::ClockAnchor));
    EXPECT_EQ(net::satSet(e.sats, &net::SatelliteState::gl_mark_owed), std::set<std::string>{"E11"});
    EXPECT_EQ(leg.write(), section);
    Bed bad(cfg);
    bad.restore(section.substr(0, section.find("\nDP,G05")) + "\nDP,G05,64,0" + section.substr(section.find('\n', section.find("\nDP,G05") + 1)));
    EXPECT_FALSE(net::hasSat(bad.fx.ctx().entities.sats, "G05", net::Disc::ClockAnchor));
    EXPECT_EQ(bad.fx.ctx().counters.station_memory_refused_malformed, 1);
}

TEST(ProductMemory, ADatumChangeInTheFirstEpochMarksTheClocksAlone) {
    SsrCorrectionStore    store;
    NetworkProductEmitter whole(0.05, true);
    whole.setDatumMarkClockScope(true);
    for (int k = 0; k < 3; ++k) whole.emitToStore(epochAt(k), store);
    std::ostringstream stream, held;
    whole.serializeState(stream);
    whole.writeHeldValueState(held);
    const auto start = [&](bool with_clocks) {
        NetworkProductEmitter e(0.05, true);
        e.setDatumMarkClockScope(true);
        std::istringstream is(stream.str());
        EXPECT_TRUE(e.restoreState(is));
        std::istringstream lines(held.str());
        for (std::string line; std::getline(lines, line);)
            if (with_clocks || line.rfind("EDH,", 0) != 0) EXPECT_TRUE(e.readHeldValueStateLine(state_text::splitCsv(line))) << line;
        return e;
    };
    NetworkProductEmitter with = start(true), older = start(false);
    std::ostringstream again;
    with.writeHeldValueState(again);
    EXPECT_EQ(again.str(), held.str());
    EXPECT_EQ(clockOnlyOf(whole), std::make_pair(5, 5));
    EXPECT_EQ(clockOnlyOf(with), std::make_pair(5, 5));
    EXPECT_EQ(clockOnlyOf(older), std::make_pair(0, 5));
}
