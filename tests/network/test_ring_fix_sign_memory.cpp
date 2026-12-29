/**
 * @file test_ring_fix_sign_memory.cpp
 * @brief The sign statistic of the held links in the saved state (network/ar/RingFixSignMemory.hpp).
 *
 * Cases:
 *  - a monitor written and read back in the middle of a contradicted hold gives, epoch by epoch, the readings of the one that went on, to
 *    the last bit, and releases the hold at the same epoch; one that begins anew does not;
 *  - a gap in a link's rows and a link that is not held any more come back;
 *  - a link's bar, marks, trigger and decision fraction come back, and only links that have one are written;
 *  - without the key nothing is written, and the lines are read and dropped;
 *  - a damaged line costs its link alone.
 */

#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixSignMemory.hpp"
#include "network/ar/RingFixWindow.hpp"

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr double kT0 = 1.4e9;   // a continuous GPS time of the usual size

RingFixLinkId linkOf(int station) { return {station, "G05", "L1C", "L2W"}; }

/// Six held links at 40 degrees: link 0 is off by 4 mm, the others by small amounts that vary with the epoch.
std::vector<RingFixSignObs> epochOf(int k, bool with_fifth = true) {
    std::vector<RingFixSignObs> v;
    for (int s = 0; s < 6; ++s) {
        if (s == 5 && !with_fifth) continue;
        RingFixSignObs o;
        o.id     = linkOf(s);
        o.n1     = 10;
        o.n2     = 7;
        o.hold_s = kT0;
        o.frac   = 0.1 + 0.01 * s;
        o.sigma  = 0.1 / 3.0;
        o.have_b = !(s == 2 && k >= 30 && k < 34);   // a gap in one link's rows
        o.b_m    = s == 0 ? 0.004 + 1.0e-5 / 7.0 * k : (s % 2 == 0 ? 1.0 : -1.0) * (4.0e-4 + 1.0e-5 * ((k * (s + 3)) % 11) / 3.0);
        o.elev_deg = 40.0 + 0.01 * k / 3.0;
        v.push_back(o);
    }
    return v;
}

struct Trace {
    std::vector<RingFixSignReading> readings;
    std::vector<int>                episodes;   ///< The epochs at which one opened.
};

void run(NetworkRingFix& rf, int from, int to, Trace& t, bool with_fifth = true) {
    for (int k = from; k < to; ++k)
        for (std::size_t e = ringFixSignStep(rf.window.sign, epochOf(k, with_fifth), kT0 + 30.0 * k, 0.0, &t.readings).size(); e > 0; --e) t.episodes.push_back(k);
}

std::string written(const NetworkRingFix& rf) {
    std::ostringstream os;
    ringFixWriteSignMemory(rf, os);
    return os.str();
}

std::vector<std::string> fieldsOf(const std::string& line) {
    std::vector<std::string> f;
    std::istringstream       is(line + ",");
    for (std::string x; std::getline(is, x, ',');) f.push_back(x);
    return f;
}

/// Reads the text's lines; returns how many were refused.
int read(NetworkRingFix& rf, const std::string& text) {
    int                refused = 0;
    std::istringstream is(text);
    for (std::string line; std::getline(is, line);) refused += ringFixReadMemoryLine(rf, fieldsOf(line)) ? 0 : 1;
    ringFixSignMemoryDone(rf);
    return refused;
}

void expectSame(const std::vector<RingFixSignReading>& a, const std::vector<RingFixSignReading>& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t k = 0; k < a.size(); ++k) {
        EXPECT_EQ(a[k].formed, b[k].formed) << k;
        EXPECT_EQ(a[k].mean_m, b[k].mean_m) << k;
        EXPECT_EQ(a[k].elev_deg, b[k].elev_deg) << k;
        EXPECT_EQ(a[k].have_z, b[k].have_z) << k;
        EXPECT_EQ(a[k].z, b[k].z) << k;
        EXPECT_EQ(a[k].scale_n, b[k].scale_n) << k;
        EXPECT_EQ(a[k].run, b[k].run) << k;
    }
}

}  // namespace

TEST(RingFixSignMemory, TheStatisticGoesOnToTheLastBit) {
    NetworkRingFix whole, first, second, anew;
    for (NetworkRingFix* rf : {&whole, &first, &second, &anew}) rf->sign_release = true;
    Trace w, before, after, cold;
    run(whole, 0, 60, before);   // the mean stands from the 48th row on; the run is under way, not yet at its 20th epoch
    EXPECT_TRUE(before.episodes.empty());
    run(whole, 60, 200, w);
    run(first, 0, 60, before);
    const std::string text = written(first);
    EXPECT_EQ(read(second, text), 0);
    EXPECT_EQ(written(second), text);
    run(second, 60, 200, after);
    expectSame(after.readings, w.readings);
    ASSERT_EQ(w.episodes.size(), 1u);
    EXPECT_EQ(after.episodes, w.episodes);
    run(anew, 60, 200, cold);
    ASSERT_EQ(cold.episodes.size(), 1u);
    EXPECT_GT(cold.episodes[0], w.episodes[0] + 40);   // what a start did before: the hold stays for its half hour and more
}

TEST(RingFixSignMemory, ALinkNoLongerHeldComesBackWithItsEntries) {
    NetworkRingFix whole, second;
    whole.sign_release = second.sign_release = true;
    Trace before, w, after;
    run(whole, 0, 80, before);
    run(whole, 80, 90, before, false);   // link 5 is let go: its entries stay in the band's hour
    EXPECT_EQ(read(second, written(whole)), 0);
    run(whole, 90, 260, w, false);       // past the hour, so its entries leave the buffer
    run(second, 90, 260, after, false);
    expectSame(after.readings, w.readings);
}

TEST(RingFixSignMemory, ALinksBarAndMarksComeBack) {
    NetworkRingFix a, b;
    a.sign_release = b.sign_release = true;
    a.links[linkOf(1)];   // nothing beside its RL line
    RingFixLink& L = a.links[linkOf(3)];
    L.barred_until_s = kT0 + 1800.0; L.barred_n1 = -12; L.barred_n2 = 9; L.monitor_trigger = RingFixMonitorTrigger::Sign;
    L.decided_frac = 1.0 / 7.0; L.decided_sigma = 0.1 / 3.0; L.sign_bar = true; L.sign_pending = true;
    a.links[linkOf(4)].sign_physical = true;
    a.links[linkOf(4)].physical_stamp1 = kT0 + 1.0; a.links[linkOf(4)].physical_stamp2 = kT0 + 2.0;
    std::ostringstream os;
    ringFixWriteMemory(a, os);
    EXPECT_EQ(os.str().find("RSB,1,"), std::string::npos);
    EXPECT_EQ(read(b, os.str()), 0);
    std::ostringstream again;
    ringFixWriteMemory(b, again);
    EXPECT_EQ(again.str(), os.str());
    const RingFixLink& r = b.links.at(linkOf(3));
    EXPECT_EQ(r.barred_until_s, L.barred_until_s);
    EXPECT_EQ(r.barred_n1, -12);
    EXPECT_EQ(r.barred_n2, 9);
    EXPECT_EQ(r.monitor_trigger, RingFixMonitorTrigger::Sign);
    EXPECT_EQ(r.decided_frac, L.decided_frac);
    EXPECT_EQ(r.decided_sigma, L.decided_sigma);
    EXPECT_TRUE(r.sign_bar);
    EXPECT_TRUE(r.sign_pending);
    EXPECT_FALSE(r.sign_physical);
    EXPECT_TRUE(b.links.at(linkOf(4)).sign_physical);
    EXPECT_EQ(b.links.at(linkOf(4)).physical_stamp2, kT0 + 2.0);
}

TEST(RingFixSignMemory, WithoutTheKeyNothingIsWrittenOrTaken) {
    NetworkRingFix on, off;
    on.sign_release = true;
    Trace t;
    run(on, 0, 60, t);
    on.links[linkOf(3)].sign_bar = true;
    std::ostringstream os;
    ringFixWriteMemory(on, os);
    EXPECT_EQ(read(off, os.str()), 0);
    EXPECT_TRUE(off.window.sign.links.empty());
    EXPECT_FALSE(off.links.at(linkOf(3)).sign_bar);
    off.links[linkOf(3)].sign_bar = true;
    EXPECT_TRUE(written(off).empty());
}

TEST(RingFixSignMemory, ADamagedLineCostsItsLinkAlone) {
    NetworkRingFix a;
    a.sign_release = true;
    Trace t;
    run(a, 0, 60, t);
    const std::string good = written(a);
    const std::string line = good.substr(0, good.find('\n'));
    const std::vector<std::string> f = fieldsOf(line);
    ASSERT_EQ(f.size(), 16u);
    const auto with = [&](std::size_t k, const std::string& by) {
        std::vector<std::string> g = f;
        g[k] = by;
        std::string out;
        for (const std::string& x : g) out += (out.empty() ? "" : ",") + x;
        return out + good.substr(good.find('\n'));
    };
    const struct { const char* what; std::string text; } cases[] = {
        { "cut short", line.substr(0, line.rfind(',')) + good.substr(good.find('\n')) },
        { "a time without its step", with(10, "1400000000:60") },
        { "a number of times that no hour has", with(10, "1400000000:30:99999999999") },
        { "fewer values than times", with(11, "") },
        { "a band that is not there", with(14, std::string(f[14].size(), '9')) },
        { "a value that is not packed", with(15, "AAA") },
        { "a hold that is no number", with(5, "x") },
    };
    for (const auto& c : cases) {
        NetworkRingFix b;
        b.sign_release = true;
        EXPECT_EQ(read(b, c.text), 1) << c.what;
        EXPECT_EQ(b.window.sign.links.count(linkOf(0)), 0u) << c.what;
        EXPECT_EQ(b.window.sign.links.size(), 5u) << c.what;
    }
    EXPECT_FALSE(ringFixReadSignLine(a, fieldsOf(line)));   // a link's second line
}
