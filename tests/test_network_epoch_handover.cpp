/**
 * @file test_network_epoch_handover.cpp
 * @brief The live wire and the handover of network epochs (card RGW version 2): the Z record, the queue's five states,
 *        the handover's order and its "no later record" rule, the equality of a delayed product at the network's
 *        epochs, the regional pair's growing tables and the loader.
 *
 * Cases:
 *  - the Z record ends an epoch: its text is the E line's week and time, the S line carries zend=1 and the legend
 *    declares Z only when armed, the reader keeps every epoch, and a live tail delivers an epoch at its Z without
 *    waiting for the next epoch;
 *  - a Z naming another epoch than the one under assembly flags the stream;
 *  - the queue's states: complete at a visible record of t_n, waiting before, withheld at a visible withheld heartbeat,
 *    between off the network's grid, missed past the wait or when a later epoch is visible;
 *  - the handover passes every record and heartbeat at or before t_n in file order and none after, even when a later
 *    one is visible; a record of a missed epoch handed over later is counted late; one older than one already handed
 *    over (an out-of-order file) is dropped and counted, never passed; the end of the observations gives no wait;
 *  - the decision: a missed or withheld epoch is skipped however long the network stays away (an outage is a long
 *    skip, the managing session's ruling of 2026-12-17) and the complete epoch after it is a resume, counted with the
 *    longest step; one epoch removed, four in a row and four after a withheld one, at 30 s and 1 s; R8 (eight epochs,
 *    a step of 270 s) and R20 (twenty, 630 s) at 1 s with the records on time and 20 s late: no epoch of the gap runs,
 *    the first complete epoch runs at its own second (or when its record comes in) with its own record only;
 *  - an epoch off the network's grid never runs: a 1 s user through a 5 minute outage runs no epoch in it; nothing
 *    runs before the first complete epoch, so a 1 s user that starts before the product runs none; before two records
 *    are known the grid is the interval the user is told, and without one no epoch is on it;
 *  - a product delayed by 30 s or 60 s gives the same handovers, epoch for epoch and record for record, as no delay
 *    (the unit form of test 8.2), and the drain at the end of the observations decides every epoch;
 *  - with no wait every epoch is complete at once and no counter moves (the path before version 2);
 *  - the growing tables of the regional pair: the head check refuses a product without liono=1 or zwd=1, and the
 *    head followed by every record equals the whole fill (counts, stations, rows);
 *  - the loader reads the three keys with their defaults and refuses a negative wait, a delay above the wait and a
 *    wait with processing.enable_obs_ssr_sync.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/NetworkEpochHandover.hpp"
#include "realtime/NetworkIonoFile.hpp"
#include "realtime/NetworkRegionalWire.hpp"
#include "realtime/NetworkZwdPrior.hpp"
#include "support/TestTempDir.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr int kWeek = 2420;
constexpr double kTow0 = 97200.0;
constexpr double kStep = 30.0;
constexpr double kTol = 0.5;

fs::path freshDir(const std::string& tag) {
    const fs::path dir = gnss_test::tempDir() / ("epoch_handover_test_" + tag);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

std::vector<std::string> linesOf(const fs::path& path) {
    std::vector<std::string> out;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) out.push_back(line);
    return out;
}

SbasisContract contractOf(bool epoch_end, bool link_iono = false, bool zwd = false) {
    SbasisContract c;
    c.decl.reference_receiver_id = "S0100XXX0";
    c.decl.clock_pivot_sat["G"] = "G01";
    c.link_iono = link_iono;
    c.zwd = zwd;
    if (zwd) c.tropo = "gpt3/nmf/off";
    c.epoch_end = epoch_end;
    c.present = true;
    return c;
}

NetworkSolutionEpoch epochAt(double tow) {
    NetworkSolutionEpoch sol;
    sol.epoch_time = GnssTime{ kWeek, tow };
    NetworkSatSolution s;
    s.sat = "G05";
    s.has_clock = true;
    s.clock_c0_m = 1.25;
    sol.sats.push_back(s);
    return sol;
}

double sec(double tow) { return kWeek * 604800.0 + tow; }

/// Records at the given times of week (one satellite each), as the reader returns them.
std::vector<NetworkProductRecord> recordsAt(const std::vector<double>& tows) {
    std::vector<NetworkProductRecord> out;
    for (double t : tows) {
        NetworkProductRecord r;
        r.epoch = epochAt(t);
        out.push_back(r);
    }
    return out;
}

NetworkProducerStatus statusAt(double tow, NetworkProducerStatus::State state) {
    NetworkProducerStatus st;
    st.time = GnssTime{ kWeek, tow };
    st.state = state;
    return st;
}

/// One epoch the user ran: its time, the times of the records handed over, and the receiver second it was decided
/// at (not compared: a 1 s user decides at other seconds than a 30 s one).
struct Handed {
    double t_n;
    std::vector<double> records;
    double decided{ 0.0 };
    bool operator==(const Handed& o) const { return t_n == o.t_n && records == o.records; }
};

/// The replay's drain over observation epochs every @p obs_step seconds from @p first to @p last (times of week):
/// what each epoch run handed over, and the queue's counters.
std::vector<Handed> drainAll(const std::vector<NetworkProductRecord>& recs,
                             const std::vector<NetworkProducerStatus>& sts, double wait, double latency,
                             double first, double last, double obs_step, NetworkHandoverCounters* counters = nullptr) {
    NetworkEpochQueue q(wait, latency, kTol);
    q.stage(recs, sts);
    std::vector<Handed> out;
    std::deque<double> pending;
    const auto run = [&](double t_n, double decided) {
        Handed h{ t_n, {}, decided };
        q.handOver(t_n, [&](const NetworkProductRecord& r) { h.records.push_back(r.epoch.epoch_time.tow); },
                   [](const NetworkProducerStatus&) {});
        out.push_back(h);
    };
    const auto drain = [&](double newest) {
        while (!pending.empty()) {
            const double t_n = pending.front();
            const NetworkEpochState s = q.state(t_n, newest);
            if (s == NetworkEpochState::Waiting) return;
            pending.pop_front();
            const NetworkEpochAction a = q.decide(t_n, s, newest);
            if (a == NetworkEpochAction::Run) run(t_n, newest);
        }
    };
    for (double t = first; t <= last + 1e-9; t += obs_step) {
        if (!q.waits()) {
            run(sec(t), sec(t));
            continue;
        }
        pending.push_back(sec(t));
        drain(sec(t));
    }
    if (q.waits()) drain(std::numeric_limits<double>::infinity());
    if (counters) *counters = q.counters();
    return out;
}

}  // namespace

TEST(NetworkEpochHandover, TheZRecordEndsAnEpochAndIsDeclaredOnlyWhenArmed) {
    const fs::path dir = freshDir("z");
    const fs::path on = dir / "on.txt";
    const fs::path off = dir / "off.txt";
    {
        NetworkProductWriter w(on.string(), contractOf(true));
        ASSERT_TRUE(w.good());
        for (int k = 0; k < 3; ++k) {
            w.write(epochAt(kTow0 + k * kStep + 0.25));
            w.writeEpochEnd(kWeek, kTow0 + k * kStep + 0.25);
        }
    }
    { NetworkProductWriter w(off.string(), contractOf(false)); ASSERT_TRUE(w.good()); w.write(epochAt(kTow0)); }
    bool s_token = false, legend = false;
    std::vector<std::string> e_lines, z_lines;
    for (const std::string& line : linesOf(on)) {
        if (line.rfind("S,", 0) == 0) s_token = line.find(",zend=1") != std::string::npos;
        if (line.rfind("# Z,", 0) == 0) legend = true;
        if (line.rfind("E,", 0) == 0) e_lines.push_back(line);
        if (line.rfind("Z,", 0) == 0) z_lines.push_back(line);
    }
    EXPECT_TRUE(s_token);
    EXPECT_TRUE(legend);
    ASSERT_EQ(e_lines.size(), 3u);
    ASSERT_EQ(z_lines.size(), 3u);
    for (std::size_t k = 0; k < 3; ++k) {   // Z carries the E line's own week and time text
        const std::string& e = e_lines[k];
        const std::size_t c2 = e.find(',', 2);
        const std::size_t c3 = e.find(',', c2 + 1);
        EXPECT_EQ(z_lines[k], "Z," + e.substr(2, c3 - 2));
    }
    for (const std::string& line : linesOf(off)) {
        EXPECT_EQ(line.find("zend"), std::string::npos);
        EXPECT_NE(line.rfind("# Z,", 0), 0u);
        EXPECT_NE(line.rfind("Z,", 0), 0u);
    }
    SbasisContract c;
    bool ok = false;
    const auto records = NetworkProductReader::read(on.string(), &c, &ok);
    EXPECT_TRUE(ok);
    EXPECT_TRUE(c.epoch_end);
    ASSERT_EQ(records.size(), 3u);
    EXPECT_EQ(records[2].epoch.epoch_time.tow, kTow0 + 2 * kStep + 0.25);
}

TEST(NetworkEpochHandover, ALiveTailDeliversAnEpochAtItsZ) {
    const fs::path dir = freshDir("tail");
    const fs::path path = dir / "live.txt";
    NetworkProductWriter w(path.string(), contractOf(true));
    ASSERT_TRUE(w.good());
    NetworkProductTail tail(path.string());
    w.write(epochAt(kTow0));
    w.flush();
    EXPECT_TRUE(tail.poll().empty());   // without Z the epoch waits for the next one
    w.writeEpochEnd(kWeek, kTow0);
    w.flush();
    const auto got = tail.poll();
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].epoch.epoch_time.tow, kTow0);
    EXPECT_TRUE(tail.healthy());
    w.write(epochAt(kTow0 + kStep));
    w.writeEpochEnd(kWeek, kTow0 + kStep);
    w.flush();
    const auto next = tail.poll();
    ASSERT_EQ(next.size(), 1u);
    EXPECT_EQ(next[0].epoch.epoch_time.tow, kTow0 + kStep);
}

TEST(NetworkEpochHandover, AZNamingAnotherEpochFlagsTheStream) {
    const fs::path dir = freshDir("zbad");
    const fs::path path = dir / "bad.txt";
    {
        NetworkProductWriter w(path.string(), contractOf(true));
        w.write(epochAt(kTow0));
        w.writeEpochEnd(kWeek, kTow0 + kStep);   // the next epoch's time
    }
    bool ok = true;
    NetworkProductReader::read(path.string(), nullptr, &ok);
    EXPECT_FALSE(ok);
}

TEST(NetworkEpochHandover, TheQueueStatesFollowVisibilityTheGridAndTheWait) {
    using S = NetworkEpochState;
    // Records at 0, 30, 60 and 150 s; none at 90; 120 withheld by the producer.
    const auto recs = recordsAt({ kTow0, kTow0 + 30, kTow0 + 60, kTow0 + 150 });
    const std::vector<NetworkProducerStatus> sts = { statusAt(kTow0 + 120, NetworkProducerStatus::State::WithheldSigma0) };
    NetworkEpochQueue q(45.0, 30.0, kTol);
    q.stage(recs, sts);
    EXPECT_EQ(q.networkInterval(), 30.0);
    EXPECT_EQ(q.state(sec(kTow0), sec(kTow0)), S::Waiting);         // not visible before 30 s of delay
    EXPECT_EQ(q.state(sec(kTow0), sec(kTow0 + 29)), S::Waiting);
    EXPECT_EQ(q.state(sec(kTow0), sec(kTow0 + 30)), S::Complete);
    EXPECT_EQ(q.state(sec(kTow0 + 15), sec(kTow0 + 15)), S::Between);   // off the grid
    EXPECT_EQ(q.state(sec(kTow0 + 90), sec(kTow0 + 120)), S::Waiting);
    EXPECT_EQ(q.state(sec(kTow0 + 90), sec(kTow0 + 136)), S::Missed);   // past the wait
    EXPECT_EQ(q.state(sec(kTow0 + 120), sec(kTow0 + 140)), S::Waiting);
    EXPECT_EQ(q.state(sec(kTow0 + 120), sec(kTow0 + 150)), S::Withheld);
    // A later epoch visible before the wait ends: the producer moved on.
    NetworkEpochQueue fast(300.0, 0.0, kTol);
    fast.stage(recs, {});
    EXPECT_EQ(fast.state(sec(kTow0 + 90), sec(kTow0 + 100)), S::Waiting);
    EXPECT_EQ(fast.state(sec(kTow0 + 90), sec(kTow0 + 150)), S::Missed);
    // Complete is tested before missed: an epoch complete exactly at the bound is complete.
    NetworkEpochQueue edge(30.0, 30.0, kTol);
    edge.stage(recs, {});
    EXPECT_EQ(edge.state(sec(kTow0), sec(kTow0 + 30)), S::Complete);
}

TEST(NetworkEpochHandover, TheHandoverPassesNothingAfterTheEpochAndCountsALateRecord) {
    const auto recs = recordsAt({ kTow0, kTow0 + 30, kTow0 + 60 });
    const std::vector<NetworkProducerStatus> sts = { statusAt(kTow0, NetworkProducerStatus::State::Ok),
                                                     statusAt(kTow0 + 60, NetworkProducerStatus::State::Ok) };
    NetworkEpochQueue q(90.0, 0.0, kTol);
    q.stage(recs, sts);
    std::vector<double> seen, seen_h;
    const auto on_rec = [&](const NetworkProductRecord& r) { seen.push_back(r.epoch.epoch_time.tow); };
    const auto on_st = [&](const NetworkProducerStatus& s) { seen_h.push_back(s.time.tow); };
    EXPECT_EQ(q.decide(sec(kTow0), NetworkEpochState::Complete, sec(kTow0 + 60)), NetworkEpochAction::Run);
    EXPECT_EQ(q.handOver(sec(kTow0), on_rec, on_st), 1u);   // 30 and 60 are visible, not passed
    EXPECT_EQ(seen, (std::vector<double>{ kTow0 }));
    EXPECT_EQ(seen_h, (std::vector<double>{ kTow0 }));
    EXPECT_EQ(q.decide(sec(kTow0 + 30), NetworkEpochState::Missed, sec(kTow0 + 60)), NetworkEpochAction::Skip);
    EXPECT_EQ(q.decide(sec(kTow0 + 60), NetworkEpochState::Complete, sec(kTow0 + 60)), NetworkEpochAction::Run);
    EXPECT_EQ(q.handOver(sec(kTow0 + 60), on_rec, on_st), 2u);   // 30 (late) then 60, in order
    EXPECT_EQ(seen, (std::vector<double>{ kTow0, kTow0 + 30, kTow0 + 60 }));
    EXPECT_EQ(seen_h, (std::vector<double>{ kTow0, kTow0 + 60 }));
    EXPECT_EQ(q.counters().late, 1);
    EXPECT_EQ(q.counters().skipped_missed, 1);
    EXPECT_EQ(q.counters().complete, 2);
    EXPECT_EQ(q.counters().resumes, 1);
    EXPECT_EQ(q.counters().longest_skip_s, 60.0);
    EXPECT_EQ(q.recordsHandedOver(), 3u);
    EXPECT_NE(q.runEndLine().find("0 withheld, 1 missed"), std::string::npos);
}

TEST(NetworkEpochHandover, ADelayedProductGivesTheSameHandoversAsNoDelay) {
    // An hour of 30 s records with gaps: none at 300 s, a withheld epoch at 600 s.
    std::vector<double> tows;
    for (int k = 0; k <= 120; ++k)
        if (k != 10 && k != 20) tows.push_back(kTow0 + k * kStep);
    const auto recs = recordsAt(tows);
    const std::vector<NetworkProducerStatus> sts = { statusAt(kTow0 + 600, NetworkProducerStatus::State::WithheldGate) };
    NetworkHandoverCounters c0, c30, c60;
    const auto h0 = drainAll(recs, sts, 90.0, 0.0, kTow0, kTow0 + 3600, kStep, &c0);
    const auto h30 = drainAll(recs, sts, 90.0, 30.0, kTow0, kTow0 + 3600, kStep, &c30);
    const auto h60 = drainAll(recs, sts, 90.0, 60.0, kTow0, kTow0 + 3600, kStep, &c60);
    ASSERT_EQ(h0.size(), 119u);
    EXPECT_TRUE(h0 == h30);
    EXPECT_TRUE(h0 == h60);
    for (const auto* c : { &c0, &c30, &c60 }) {
        EXPECT_EQ(c->complete, 119);
        EXPECT_EQ(c->skipped_missed, 1);
        EXPECT_EQ(c->skipped_withheld, 1);
        EXPECT_EQ(c->resumes, 2);
        EXPECT_EQ(c->late, 0);
        EXPECT_EQ(c->out_of_order, 0);
    }
    // The waits are the latency; the epochs still waiting when the observations end give none.
    EXPECT_EQ(c0.decided_at_end, 0);
    EXPECT_EQ(c30.decided_at_end, 1);
    EXPECT_EQ(c60.decided_at_end, 2);
    for (const auto& [c, lat] : { std::pair{ &c0, 0.0 }, std::pair{ &c30, 30.0 }, std::pair{ &c60, 60.0 } }) {
        EXPECT_EQ(static_cast<long long>(c->waits_s.size()) + c->decided_at_end, c->complete);
        for (double w : c->waits_s) EXPECT_EQ(w, lat);
    }
    // Each complete epoch hands over exactly its own record, never a later one.
    for (const Handed& h : h30) {
        ASSERT_FALSE(h.records.empty());
        EXPECT_EQ(sec(h.records.back()), h.t_n);
    }
    // The same at 1 s observations: the epochs between network epochs are counted, never run.
    NetworkHandoverCounters c1;
    const auto h1 = drainAll(recs, sts, 90.0, 30.0, kTow0, kTow0 + 3600, 1.0, &c1);
    EXPECT_TRUE(h1 == h0);
    EXPECT_EQ(c1.skipped_between, 3600 - 120);
}

TEST(NetworkEpochHandover, ARecordOlderThanOneHandedOverIsDroppedNeverRead) {
    // An out-of-order file: the record of 30 s written after the record of 60 s (a producer writes in order).
    const auto recs = recordsAt({ kTow0, kTow0 + 60, kTow0 + 30, kTow0 + 90 });
    const std::vector<NetworkProducerStatus> sts = { statusAt(kTow0, NetworkProducerStatus::State::Ok),
                                                     statusAt(kTow0 + 60, NetworkProducerStatus::State::Ok),
                                                     statusAt(kTow0 + 30, NetworkProducerStatus::State::Ok),
                                                     statusAt(kTow0 + 90, NetworkProducerStatus::State::Ok) };
    NetworkHandoverCounters c;
    const auto h = drainAll(recs, sts, 90.0, 0.0, kTow0, kTow0 + 90, kStep, &c);
    // 30 s is missed (a later epoch is visible and 30 s has none before it); 60 s hands over its own record only.
    ASSERT_EQ(h.size(), 3u);
    EXPECT_EQ(h[1].t_n, sec(kTow0 + 60));
    EXPECT_EQ(h[1].records, (std::vector<double>{ kTow0 + 60 }));
    EXPECT_EQ(h[2].records, (std::vector<double>{ kTow0 + 90 }));
    EXPECT_EQ(c.skipped_missed, 1);
    EXPECT_EQ(c.out_of_order, 1);
    EXPECT_EQ(c.statuses_out_of_order, 1);
    EXPECT_EQ(c.late, 0);   // dropped, so never handed over late
    EXPECT_EQ(c.records, 3);
    EXPECT_NE(std::string(NetworkEpochQueue(90.0, 0.0, kTol).runEndLine()).find("out of order"), std::string::npos);
}

TEST(NetworkEpochHandover, WithoutAWaitEveryEpochIsCompleteAtOnce) {
    const auto recs = recordsAt({ kTow0, kTow0 + 30, kTow0 + 90 });
    NetworkEpochQueue q(0.0, 0.0, kTol);
    q.stage(recs, {});
    EXPECT_FALSE(q.waits());
    EXPECT_EQ(q.state(sec(kTow0 + 60), sec(kTow0 + 60)), NetworkEpochState::Complete);   // no record of 60: still
    NetworkHandoverCounters c;
    const auto h = drainAll(recs, {}, 0.0, 0.0, kTow0, kTow0 + 120, kStep, &c);
    ASSERT_EQ(h.size(), 5u);
    EXPECT_TRUE(h[2].records.empty());   // 60: nothing new, as the loop before version 2
    EXPECT_EQ(c.complete, 0);
    EXPECT_EQ(c.skipped_missed, 0);
    EXPECT_TRUE(c.waits_s.empty());
}

TEST(NetworkEpochHandover, OneMissedEpochAndFourInARowAreSkippedAndTheFilterResumesOverTheGap) {
    // Half an hour of 30 s records: 300 s removed (one epoch), 600 to 690 s removed (four in a row), 900 s withheld
    // and 930 to 990 s removed (a gap that begins on a withheld epoch).  An outage is a long skip: nothing runs in it.
    std::vector<double> tows;
    for (int k = 0; k <= 60; ++k)
        if (k != 10 && !(k >= 20 && k <= 23) && !(k >= 30 && k <= 33)) tows.push_back(kTow0 + k * kStep);
    const auto recs = recordsAt(tows);
    const std::vector<NetworkProducerStatus> sts = { statusAt(kTow0 + 900, NetworkProducerStatus::State::WithheldGate) };
    NetworkHandoverCounters c;
    const auto h = drainAll(recs, sts, 45.0, 0.0, kTow0, kTow0 + 1800, kStep, &c);
    EXPECT_EQ(c.complete, 61 - 9);
    EXPECT_EQ(c.skipped_missed, 1 + 4 + 3);       // 300; 600 to 690; 930 to 990
    EXPECT_EQ(c.skipped_withheld, 1);             // 900
    EXPECT_EQ(c.resumes, 3);                      // at 330, 720 and 1020
    EXPECT_EQ(c.longest_skip_s, 150.0);           // 870 to 1020
    // Only complete epochs run, each with its own record and nothing of the gap before it.
    ASSERT_EQ(h.size(), 52u);
    for (const Handed& e : h) EXPECT_EQ(e.records, (std::vector<double>{ e.t_n - sec(0.0) })) << e.t_n - sec(kTow0);
    // A withheld epoch long after the last complete one is skipped too; so is an epoch off the grid.
    NetworkEpochQueue q(45.0, 0.0, kTol);
    q.stage(recs, sts);
    EXPECT_EQ(q.decide(sec(kTow0 + 840), NetworkEpochState::Complete, sec(kTow0 + 840)), NetworkEpochAction::Run);
    EXPECT_EQ(q.decide(sec(kTow0 + 929), NetworkEpochState::Between, sec(kTow0 + 929)), NetworkEpochAction::Skip);
    EXPECT_EQ(q.decide(sec(kTow0 + 3600), NetworkEpochState::Withheld, sec(kTow0 + 3600)), NetworkEpochAction::Skip);
    EXPECT_EQ(q.counters().skipped_withheld, 1);
    EXPECT_EQ(q.decide(sec(kTow0 + 3601), NetworkEpochState::Between, sec(kTow0 + 3601)), NetworkEpochAction::Skip);
    EXPECT_EQ(q.counters().skipped_between, 2);
    EXPECT_EQ(q.decide(sec(kTow0 + 3630), NetworkEpochState::Complete, sec(kTow0 + 3630)), NetworkEpochAction::Run);
    EXPECT_EQ(q.counters().resumes, 1);
    EXPECT_EQ(q.counters().longest_skip_s, 3630.0 - 840.0);
    // Before the first complete epoch there is nothing to carry and nothing to fix: skipped, and no resume after it.
    NetworkEpochQueue fresh(45.0, 0.0, kTol);
    fresh.stage(recs, sts);
    EXPECT_EQ(fresh.decide(sec(kTow0), NetworkEpochState::Missed, sec(kTow0 + 60)), NetworkEpochAction::Skip);
    EXPECT_EQ(fresh.decide(sec(kTow0 + 30), NetworkEpochState::Complete, sec(kTow0 + 30)), NetworkEpochAction::Run);
    EXPECT_EQ(fresh.counters().skipped_before_first, 1);
    EXPECT_EQ(fresh.counters().resumes, 0);
    // At 1 s the same network epochs run; every second off the grid is skipped.
    NetworkHandoverCounters c1;
    const auto h1 = drainAll(recs, sts, 45.0, 0.0, kTow0, kTow0 + 1800, 1.0, &c1);
    EXPECT_TRUE(h1 == h);
    EXPECT_EQ(c1.complete, c.complete);
    EXPECT_EQ(c1.skipped_missed, c.skipped_missed);
    EXPECT_EQ(c1.skipped_withheld, c.skipped_withheld);
    EXPECT_EQ(c1.resumes, c.resumes);
    EXPECT_EQ(c1.skipped_between, 1801 - 61);
}

TEST(NetworkEpochHandover, AOneSecondUserThroughAFiveMinuteOutageRunsNoEpochInIt) {
    // 30 s records to 900 s; 270 to 600 s missing (12 epochs): all twelve are skipped, 630 resumes over 390 s.  The
    // user observes every second.
    std::vector<double> tows;
    for (int k = 0; k <= 30; ++k)
        if (k < 9 || k > 20) tows.push_back(kTow0 + k * kStep);
    const auto recs = recordsAt(tows);
    NetworkHandoverCounters c;
    const auto h = drainAll(recs, {}, 45.0, 0.0, kTow0, kTow0 + 900, 1.0, &c);
    for (const Handed& e : h) {
        const double t = e.t_n - sec(kTow0);
        EXPECT_EQ(std::fmod(t, kStep), 0.0) << "an epoch off the grid ran at " << t;
        EXPECT_FALSE(t >= 270.0 && t <= 600.0) << "an epoch of the outage ran at " << t;
    }
    EXPECT_EQ(h.size(), 19u);
    EXPECT_EQ(c.complete, 19);
    EXPECT_EQ(c.skipped_missed, 12);
    EXPECT_EQ(c.resumes, 1);
    EXPECT_EQ(c.longest_skip_s, 630.0 - 240.0);
    EXPECT_EQ(c.skipped_between, 901 - 31);
    const std::string line = NetworkEpochQueue(45.0, 0.0, kTol).runEndLine();
    EXPECT_NE(line.find("never run: 0 between network epochs"), std::string::npos);
    EXPECT_NE(line.find("skipped (never run, however long)"), std::string::npos);
    EXPECT_EQ(line.find("without the pair"), std::string::npos);
}

TEST(NetworkEpochHandover, R8AndR20AreSkippedWholeAndTheFirstCompleteEpochRunsOverTheGap) {
    // The events of the data runs: 30 s records to 1500 s, the last complete epoch at 270 s, then 8 epochs (300 to
    // 510 s, a step of 270 s) or 20 epochs (300 to 870 s, a step of 630 s) removed.  Wait 90 s, a 1 s user, the
    // records on time and 20 s late: no epoch of the gap runs, the first complete epoch runs over the whole step with
    // its own record only, at its own second (or when its record comes in).
    for (const int n : { 8, 20 }) {
        std::vector<double> tows;
        for (int k = 0; k <= 50; ++k)
            if (k < 10 || k >= 10 + n) tows.push_back(kTow0 + k * kStep);
        const auto recs = recordsAt(tows);
        const double resume = 270.0 + 30.0 * (n + 1);
        for (const double latency : { 0.0, 20.0 }) {
            NetworkHandoverCounters c;
            const auto h = drainAll(recs, {}, 90.0, latency, kTow0, kTow0 + 1500, 1.0, &c);
            std::vector<double> ran;
            for (const Handed& e : h) ran.push_back(e.t_n - sec(kTow0));
            ASSERT_EQ(ran.size(), 51u - static_cast<std::size_t>(n)) << n << " " << latency;
            for (const double t : ran) EXPECT_FALSE(t > 270.0 && t < resume) << n << ": " << t << " ran in the gap";
            const auto it = std::find(ran.begin(), ran.end(), resume);
            ASSERT_NE(it, ran.end()) << n << " " << latency;
            const Handed& first = h[static_cast<std::size_t>(it - ran.begin())];
            EXPECT_EQ(first.records, (std::vector<double>{ kTow0 + resume }));
            EXPECT_EQ(first.decided, sec(kTow0 + resume + latency));
            EXPECT_EQ(c.skipped_missed, n);
            EXPECT_EQ(c.resumes, 1);
            EXPECT_EQ(c.longest_skip_s, resume - 270.0);
            EXPECT_EQ(c.late, 0);
            EXPECT_EQ(c.skipped_between, 1501 - 51);
        }
    }
}

TEST(NetworkEpochHandover, AOneSecondUserThatStartsBeforeTheProductRunsNone) {
    // The product starts at 300 s; the user observes every second from 0 s.  Nothing runs before 300 s.
    std::vector<double> tows;
    for (int k = 10; k <= 30; ++k) tows.push_back(kTow0 + k * kStep);
    const auto recs = recordsAt(tows);
    NetworkHandoverCounters c;
    const auto h = drainAll(recs, {}, 45.0, 0.0, kTow0, kTow0 + 900, 1.0, &c);
    ASSERT_FALSE(h.empty());
    EXPECT_EQ(h.front().t_n, sec(kTow0 + 300));
    EXPECT_EQ(h.size(), 21u);
    EXPECT_EQ(c.complete, 21);
    EXPECT_EQ(c.skipped_before_first, 10);   // 0 to 270 s, on the records' grid before the first record
    EXPECT_EQ(c.resumes, 0);
    EXPECT_EQ(c.skipped_between, 901 - 31);
}

TEST(NetworkEpochHandover, BeforeTwoRecordsTheGridIsTheIntervalTheUserIsTold) {
    using S = NetworkEpochState;
    // No record yet (a live tail before the product): without a told interval no epoch is on the grid.
    NetworkEpochQueue none(45.0, 0.0, kTol);
    EXPECT_EQ(none.networkInterval(), 0.0);
    EXPECT_EQ(none.state(sec(kTow0), sec(kTow0 + 100)), S::Between);
    EXPECT_EQ(none.state(sec(kTow0 + 15), sec(kTow0 + 100)), S::Between);
    // Told 30 s: the grid from the start of GPS time; an epoch on it past the wait is missed, then skipped.
    NetworkEpochQueue told(45.0, 0.0, kTol, 30.0);
    EXPECT_EQ(told.networkInterval(), 30.0);
    EXPECT_EQ(told.state(sec(kTow0), sec(kTow0 + 100)), S::Missed);
    EXPECT_EQ(told.state(sec(kTow0 + 15), sec(kTow0 + 100)), S::Between);
    EXPECT_EQ(told.decide(sec(kTow0), S::Missed, sec(kTow0 + 100)), NetworkEpochAction::Skip);
    EXPECT_EQ(told.counters().skipped_before_first, 1);
    // One record known: the told grid from that record; without a told interval only the record's own epoch runs.
    const auto one = recordsAt({ kTow0 + 10 });
    NetworkEpochQueue told1(45.0, 0.0, kTol, 30.0);
    told1.append(one.front());
    EXPECT_EQ(told1.state(sec(kTow0 + 10), sec(kTow0 + 10)), S::Complete);
    EXPECT_EQ(told1.state(sec(kTow0 + 40), sec(kTow0 + 100)), S::Missed);
    EXPECT_EQ(told1.state(sec(kTow0 + 30), sec(kTow0 + 100)), S::Between);
    NetworkEpochQueue none1(45.0, 0.0, kTol);
    none1.append(one.front());
    EXPECT_EQ(none1.state(sec(kTow0 + 10), sec(kTow0 + 10)), S::Complete);
    EXPECT_EQ(none1.state(sec(kTow0 + 40), sec(kTow0 + 100)), S::Between);
    // Two records: their spacing rules, the told interval aside.
    none1.append(recordsAt({ kTow0 + 70 }).front());
    EXPECT_EQ(none1.networkInterval(), 60.0);
    EXPECT_EQ(none1.state(sec(kTow0 + 40), sec(kTow0 + 100)), S::Between);
    EXPECT_EQ(none1.state(sec(kTow0 + 130), sec(kTow0 + 200)), S::Missed);
}

TEST(NetworkEpochHandover, TheGrowingTablesTakeTheHeadThenEqualTheWholeFill) {
    const fs::path dir = freshDir("grow");
    const fs::path path = dir / "pair.txt";
    const std::vector<std::pair<std::string, std::array<double, 3>>> st = {
        { "S0100XXX0", { -2448355.876412, -3843148.906833, 4447958.280719 } },
        { "S0200XXX0", { -2421219.052211, -3856503.008944, 4451801.477133 } },
        { "S0300XXX0", { -2461896.516422, -3817888.022311, 4462262.685977 } },
    };
    {
        NetworkProductWriter w(path.string(), contractOf(true, true, true));
        for (int k = 0; k < 4; ++k) {
            w.write(epochAt(kTow0 + k * kStep));
            std::vector<NetworkProductSite> sites;
            if (k == 0 || k == 2)   // the first block, and again after a re-broadcast
                for (const auto& [n, p] : st) sites.push_back({ n, p });
            std::vector<NetworkProductLinkIono> links;
            std::vector<NetworkProductZwd> rows;
            for (const auto& [n, p] : st) {
                links.push_back({ n, "G05", 40.0 + k, 1.5 + 0.01 * k, k > 1 });
                rows.push_back({ n, 0.1 + 0.001 * k, 0.005 });
            }
            w.writeLinkIono(sites, links);
            w.writeZwd(rows);
            w.writeEpochEnd(kWeek, kTow0 + k * kStep);
        }
    }
    bool ok = false;
    const auto recs = NetworkProductReader::read(path.string(), nullptr, &ok);
    ASSERT_TRUE(ok);
    ASSERT_EQ(recs.size(), 4u);

    const auto fillOf = [&](NetworkIonoFile& iono, NetworkZwdFile& zwd, bool growing, RegionalWireFill& fill) {
        fill.iono = &iono;
        fill.iono_stations = { "S0100XXX0", "S0200XXX0" };
        fill.zwd = &zwd;
        fill.zwd_exclude = "S0300XXX0";
        if (growing) regionalAddHead(recs.front(), fill);
        for (const auto& r : recs) regionalAddEpoch(r, fill);
    };
    NetworkIonoFile i_whole, i_grow;
    NetworkZwdFile z_whole, z_grow;
    RegionalWireFill whole, grow;
    fillOf(i_whole, z_whole, false, whole);
    fillOf(i_grow, z_grow, true, grow);
    EXPECT_EQ(grow.zwd_counts.k_blocks, whole.zwd_counts.k_blocks);
    EXPECT_EQ(grow.zwd_counts.k_blocks, 2u);
    EXPECT_EQ(grow.zwd_counts.stations, whole.zwd_counts.stations);
    EXPECT_EQ(grow.zwd_counts.rows, whole.zwd_counts.rows);
    EXPECT_EQ(grow.zwd_counts.records, whole.zwd_counts.records);
    EXPECT_EQ(grow.iono_counts.rows, whole.iono_counts.rows);
    EXPECT_EQ(grow.iono_counts.rows_integer, whole.iono_counts.rows_integer);
    EXPECT_EQ(grow.iono_with_site, whole.iono_with_site);
    EXPECT_EQ(grow.events.tropo, "gpt3/nmf/off");
    EXPECT_EQ(grow.events.posture_changes, 0);
    EXPECT_EQ(z_grow.stationNames(), z_whole.stationNames());
    const auto a = z_grow.epochsBetween(0.0, sec(kTow0 + 200));
    const auto b = z_whole.epochsBetween(0.0, sec(kTow0 + 200));
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t k = 0; k < a.size(); ++k) EXPECT_EQ(a[k].second->size(), b[k].second->size());
    std::string error;
    regionalCheckIonoHead(grow, error);
    EXPECT_TRUE(error.empty()) << error;
    regionalCheckZwdHead(grow, error);
    EXPECT_TRUE(error.empty()) << error;
    EXPECT_NE(regionalGrowingRunEndLine(grow).find("listed receivers without an L record: -"), std::string::npos);

    // The head checks refuse a product without the declarations.
    RegionalWireFill bare;
    NetworkIonoFile i_bare;
    NetworkZwdFile z_bare;
    bare.iono = &i_bare;
    bare.iono_stations = { "S0100XXX0" };
    bare.zwd = &z_bare;
    NetworkProductRecord r0 = recs.front();
    r0.contract_refresh.link_iono = false;
    r0.contract_refresh.zwd = false;
    regionalAddHead(r0, bare);
    regionalCheckIonoHead(bare, error);
    EXPECT_NE(error.find("liono=1"), std::string::npos);
    regionalCheckZwdHead(bare, error);
    EXPECT_NE(error.find("zwd=1"), std::string::npos);
}

namespace {

/// Load a network file whose closed_loop carries @p closed_loop_extra and whose processing section carries
/// @p processing_extra; the three keys come back through the out-parameters.
bool loadsHandoverKeys(const std::string& closed_loop_extra, const std::string& processing_extra,
                       const std::string& network_extra, double& wait, double& latency, bool& epoch_end) {
    LogManager log;
    GnssConfig config;
    const fs::path p = gnss_test::tempDir() / "epoch_handover_loader.json";
    {
        std::ofstream f(p);
        f << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                                 "signal_priorities": {"GPS": "WC"})" << processing_extra << R"(},
                 "network": {"clock_datum_station": "AAAA")" << network_extra << R"(,
                             "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                                          {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}],
                             "closed_loop": {"enable": false)" << closed_loop_extra << R"(}}})";
    }
    bool ok = false;
    try {
        ok = config.loadFromJson(p, log);
    } catch (const std::exception&) {
        ok = false;
    }
    std::error_code ec;
    fs::remove(p, ec);
    if (ok) {
        wait = config.getNetworkConfig().closed_loop.epoch_wait_s;
        latency = config.getNetworkConfig().closed_loop.replay_latency_s;
        epoch_end = config.getNetworkConfig().emit_epoch_end;
    }
    return ok;
}

}  // namespace

TEST(NetworkEpochHandover, TheLoaderReadsTheKeysAndRefusesTheirConflicts) {
    double wait = -1.0, latency = -1.0;
    bool epoch_end = true;
    ASSERT_TRUE(loadsHandoverKeys("", "", "", wait, latency, epoch_end));
    EXPECT_EQ(wait, 0.0);
    EXPECT_EQ(latency, 0.0);
    EXPECT_FALSE(epoch_end);
    ASSERT_TRUE(loadsHandoverKeys(R"(, "epoch_wait_s": 90, "replay_latency_s": 30)", "", R"(, "emit_epoch_end": true)",
                                  wait, latency, epoch_end));
    EXPECT_EQ(wait, 90.0);
    EXPECT_EQ(latency, 30.0);
    EXPECT_TRUE(epoch_end);
    EXPECT_FALSE(loadsHandoverKeys(R"(, "epoch_wait_s": -1)", "", "", wait, latency, epoch_end));
    EXPECT_FALSE(loadsHandoverKeys(R"(, "epoch_wait_s": 20, "replay_latency_s": 30)", "", "", wait, latency,
                                   epoch_end));
    EXPECT_FALSE(loadsHandoverKeys(R"(, "replay_latency_s": 30)", "", "", wait, latency, epoch_end));
    EXPECT_FALSE(loadsHandoverKeys(R"(, "epoch_wait_s": 45)", R"(, "enable_obs_ssr_sync": true)", "", wait, latency,
                                   epoch_end));
    EXPECT_TRUE(loadsHandoverKeys("", R"(, "enable_obs_ssr_sync": true)", "", wait, latency, epoch_end));
}
