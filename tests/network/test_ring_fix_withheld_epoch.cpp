/**
 * @file test_ring_fix_withheld_epoch.cpp
 * @brief What the ring fix notes of an epoch that ends without a stored solution (card WEP, entry W3).
 *
 * The decision keeps for each link the time since which it has been a chord with a float, and a pause above
 * 45 s ends that run.  It does not run at an epoch that the rank gate or the sigma0 ceiling withholds, so at a
 * 30 s interval one such epoch would end the run of every link, and no link would be decided for the event window.
 *
 *  - The step: a link present at the withheld epoch is decided at the epoch it would have been decided at anyway,
 *    less one count of the persistence; without the note it waits for a whole window; a link that was absent waits too.
 *  - The seam: the links of the epoch's rows keep their run, a link with one band only or on the tree does not, the
 *    tree's links are stamped, and an unarmed chain record leaves everything as it was.
 *
 * Suite name @c RingFixWithheldEpoch is owned solely by this file.
 */
#include <gtest/gtest.h>

#include "network/ar/RingFix.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "math/TimeUtils.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"
#include "ConfigLoadCapture.hpp"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <memory>
#include <string>

namespace GnssProcessor {
namespace {

constexpr double kStepS = 30.0;
const RingFixLinkId kLink{0, "G05", "L1C", "L2W"};

/// A clean float at the integers 10 and 7 that passes every test of the gate.
RingFixDecideObs cleanObs() {
    RingFixDecideObs o;
    o.id = kLink;
    o.lambda1 = 0.19029367279836487;
    o.lambda2 = 0.24421021342456825;
    o.have_float = true;
    o.f1 = 10.0;
    o.f2 = 7.0;
    o.q11 = 1e-5;
    o.q12 = 0.9e-5;
    o.q22 = 1e-5;
    o.ring = 2;
    o.candidate = true;
    o.root = "S30000SIM";
    o.carry_ok = true;
    o.relevel1_s = 1000.0;
    o.relevel2_s = 1000.0;
    return o;
}

enum class AtWithheld { Present, Absent, NotAsked };

/// Epochs from the link's first float to its hold; epoch @p withheld ends without a solution (-1: none).
int epochsToHold(int withheld, AtWithheld how) {
    NetworkRingFix rf;
    for (int k = 0; k < 200; ++k) {
        const double now = 100000.0 + kStepS * k;
        if (k == withheld) {
            if (how != AtWithheld::NotAsked)
                ringFixPresentAtWithheldEpoch(rf, now, [&](const RingFixLinkId&) { return how == AtWithheld::Present; });
            continue;
        }
        ringFixDecideStep(rf, {cleanObs()}, now);
        if (rf.links.at(kLink).held) return k;
    }
    return -1;
}

}  // namespace

TEST(RingFixWithheldEpoch, ALinkPresentAtItKeepsItsRun) {
    const int plain = epochsToHold(-1, AtWithheld::Present);
    ASSERT_GT(plain, 20) << "the window's 600 s, then the persistence";
    // Inside the window the withheld epoch costs nothing; inside the persistence it costs its own count.
    EXPECT_EQ(epochsToHold(10, AtWithheld::Present), plain);
    EXPECT_EQ(epochsToHold(plain - 3, AtWithheld::Present), plain + 1);
    // Not noted, or absent: the run starts again and the link waits for a whole window more.
    EXPECT_EQ(epochsToHold(plain - 3, AtWithheld::NotAsked), plain - 2 + plain);
    EXPECT_EQ(epochsToHold(plain - 3, AtWithheld::Absent), plain - 2 + plain);
}

TEST(RingFixWithheldEpoch, ARunThatHadEndedBeforeItIsNotTakenUpAgain) {
    NetworkRingFix rf;
    rf.links[kLink].chord_since_s = 1000.0;
    rf.links[kLink].last_chord_s = 1000.0;
    EXPECT_EQ(ringFixPresentAtWithheldEpoch(rf, 1000.0 + 90.0, [](const RingFixLinkId&) { return true; }), 0);
    EXPECT_EQ(rf.links.at(kLink).last_chord_s, 1000.0);
}

TEST(RingFixWithheldEpoch, TheSeamReadsTheEpochsRowsAndItsTree) {
    TestSupport::LoadedConfig loaded = TestSupport::loadNetworkConfigCapturing("rfwe", "");
    ASSERT_TRUE(loaded.ok) << loaded.text;
    NetworkTestRun fx(loaded.config,
                      std::make_shared<spdlog::logger>("rfwe", std::make_shared<spdlog::sinks::null_sink_mt>()),
                      gnss_test::tempDir());
    NetworkEpoch& ep = fx.newEpoch(GnssTime{2313, 259230.0});
    const double now = TimeUtils::continuousGpsSeconds(ep.se.time);
    ep.clock = EpochClock{kStepS, now, true};
    fx.ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
    NetworkRingFix& rf = *fx.ctx().carry.ring_fix;

    // Station 0: G05 on both bands, G07 on band 1 only, G09 on both bands and on the tree.
    ep.assembly.asm_res.resize(1);
    const auto amb = [&](const char* sat, const char* signal) {
        PlAmb a{};
        a.col = static_cast<Eigen::Index>(ep.assembly.asm_res[0].pl_amb.size());
        a.sat = sat;
        a.signal = signal;
        ep.assembly.asm_res[0].pl_amb.push_back(a);
    };
    amb("G05", "L1C"); amb("G05", "L2W"); amb("G07", "L1C"); amb("G09", "L1C"); amb("G09", "L2W");
    for (const char* sat : {"G05", "G07", "G09"}) {
        RingFixLink& L = rf.links[{0, sat, "L1C", "L2W"}];
        L.chord_since_s = now - 900.0;
        L.last_chord_s = now - kStepS;
    }
    auto rec = std::make_shared<ChainEpochObs>();
    ChainEdgeObs edge;
    edge.station = 0;
    edge.sat = "G09";
    edge.sys = "G";
    edge.signal = "L1C";
    rec->edges.push_back(edge);
    ep.events.phase_datum.chain = rec;

    networkRingFixWithheldEpoch(fx.run(), ep);
    EXPECT_EQ(rf.counters.withheld_links_kept, 0) << "the chain record is not armed";
    EXPECT_TRUE(rf.last_tree_s.empty());

    rec->armed = true;
    networkRingFixWithheldEpoch(fx.run(), ep);
    EXPECT_EQ(rf.counters.withheld_links_kept, 1);
    EXPECT_EQ(rf.links.at({0, "G05", "L1C", "L2W"}).last_chord_s, now);
    EXPECT_EQ(rf.links.at({0, "G07", "L1C", "L2W"}).last_chord_s, now - kStepS);
    EXPECT_EQ(rf.links.at({0, "G09", "L1C", "L2W"}).last_chord_s, now - kStepS);
    EXPECT_EQ(rf.last_tree_s.size(), rf.signalOfConsideredPair("G", "L1C") ? 1u : 0u);
}

}  // namespace GnssProcessor
