/**
 * @file test_clock_index_sorted_runs.cpp
 * @brief The shared clock index's build (GnssCorrections::sharedClockIndex): the satellite looked up once per run of
 *        equal satellites, and the sort skipped for a satellite whose samples are already strictly increasing.
 *
 * Two cases:
 *  - a mirror: the build at 39d3899 (carried verbatim below as @c referenceIndex) and the build with the two rules
 *    (@c runIndex, the same text as GnssCorrections.cpp) over a table of products, compared satellite by satellite
 *    as sequences of record addresses, and in the map's iteration order.  The table holds the parser's order
 *    (satellite by satellite, time increasing), the time-major order, each satellite reversed, shuffled orders,
 *    two samples at one time, a NaN time, a satellite that returns in a later run, single samples and the empty
 *    product.  Where equal times reach std::sort, both builds hand it the same input;
 *  - through GnssCorrections itself (Linear mode, no configuration): one set of records in the parser's order, in
 *    time-major order and with each satellite reversed (the skip and the sort path of the real build) gives the
 *    same interpolated clock at every query time;
 *  - through GnssCorrections itself, samples at one time: a satellite whose samples are non-decreasing but not
 *    strictly increasing (n samples at one time, then one later sample, n from 2 to 200) must reach std::sort as in
 *    the build at 39d3899.  A query on that time returns the first of them in the index's order (Linear mode's exact
 *    match takes the lower bound), which is compared with the first of them in @c referenceIndex.  Where std::sort
 *    moves another sample to the front, a build that skipped the sort for a non-decreasing vector would differ.
 *
 * Suite ClockIndexSortedRuns is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "corrections/GnssCorrections.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "products/ProductTypes.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

using namespace GnssProcessor;

namespace {

using BySat = std::unordered_map<std::string, std::vector<const ClockData*>>;

/// The build at 39d3899, verbatim from sharedClockIndex (the index's by_sat only).
BySat referenceIndex(const std::vector<ClockData>& clocks) {
    BySat by_sat;
    by_sat.reserve(300);
    for (const auto& c : clocks)
        by_sat[c.satellite].push_back(&c);
    for (auto& [sat, vec] : by_sat) {
        std::sort(vec.begin(), vec.end(),
            [](const ClockData* a, const ClockData* b) {
                return (a->time.week * TimeUtils::SECONDS_IN_WEEK + a->time.tow) <
                    (b->time.week * TimeUtils::SECONDS_IN_WEEK + b->time.tow);
            });
    }
    return by_sat;
}

/// The build with the two rules, the same text as sharedClockIndex.
BySat runIndex(const std::vector<ClockData>& clocks) {
    BySat by_sat;
    by_sat.reserve(300);
    std::vector<const ClockData*>* run = nullptr;
    const std::string* run_sat = nullptr;
    for (const auto& c : clocks) {
        if (run == nullptr || c.satellite != *run_sat) {
            run = &by_sat[c.satellite];
            run_sat = &c.satellite;
        }
        run->push_back(&c);
    }
    const auto earlier = [](const ClockData* a, const ClockData* b) {
        return (a->time.week * TimeUtils::SECONDS_IN_WEEK + a->time.tow) <
            (b->time.week * TimeUtils::SECONDS_IN_WEEK + b->time.tow);
    };
    for (auto& [sat, vec] : by_sat) {
        bool strictly_increasing = true;
        for (std::size_t i = 1; i < vec.size() && strictly_increasing; ++i)
            strictly_increasing = earlier(vec[i - 1], vec[i]);
        if (!strictly_increasing) std::sort(vec.begin(), vec.end(), earlier);
    }
    return by_sat;
}

/// One clock record.
ClockData record(const std::string& sat, int week, double tow, double bias) {
    ClockData c;
    c.satellite = sat;
    c.time = GnssTime{ week, tow };
    c.start_time = c.time;
    c.end_time = GnssTime{ week, tow + 30.0 };
    c.clock_bias = bias;
    return c;
}

/// A product in the parser's order: satellite by satellite (text order), 30 s samples from 23:00 of week 2420 across
/// the week boundary.
std::vector<ClockData> parserOrder(int n_sat, int n_epoch) {
    std::vector<std::string> sats;
    for (int s = 1; s <= n_sat; ++s) sats.push_back((s % 3 == 0 ? "E" : "G") + std::string(s < 10 ? "0" : "") +
                                                    std::to_string(s));
    std::sort(sats.begin(), sats.end());
    std::vector<ClockData> out;
    for (std::size_t s = 0; s < sats.size(); ++s)
        for (int k = 0; k < n_epoch; ++k) {
            double tow = 604800.0 - 3600.0 + 30.0 * k;
            int week = 2420;
            if (tow >= 604800.0) { tow -= 604800.0; ++week; }
            out.push_back(record(sats[s], week, tow, 1.0e-4 * static_cast<double>(s + 1) + 1.0e-11 * k));
        }
    return out;
}

/// The same records in time-major order (each epoch lists every satellite).
std::vector<ClockData> timeMajor(const std::vector<ClockData>& p) {
    std::vector<ClockData> out = p;
    std::stable_sort(out.begin(), out.end(), [](const ClockData& a, const ClockData& b) {
        return TimeUtils::continuousGpsSeconds(a.time) < TimeUtils::continuousGpsSeconds(b.time);
    });
    return out;
}

/// The same records with each satellite's run reversed.
std::vector<ClockData> eachReversed(const std::vector<ClockData>& p) {
    std::vector<ClockData> out = p;
    auto b = out.begin();
    while (b != out.end()) {
        auto e = std::find_if(b, out.end(), [&](const ClockData& c) { return c.satellite != b->satellite; });
        std::reverse(b, e);
        b = e;
    }
    return out;
}

/// The same records shuffled by a fixed linear congruential sequence.
std::vector<ClockData> shuffled(const std::vector<ClockData>& p, std::uint64_t seed) {
    std::vector<ClockData> out = p;
    for (std::size_t i = out.size(); i > 1; --i) {
        seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
        std::swap(out[i - 1], out[static_cast<std::size_t>((seed >> 33) % i)]);
    }
    return out;
}

/// Expect the two indexes equal: the same satellites in the same iteration order, and per satellite the same
/// record addresses in the same order.
void expectSameIndex(const BySat& want, const BySat& got, const std::string& what) {
    ASSERT_EQ(want.size(), got.size()) << what;
    std::vector<std::string> want_keys, got_keys;
    for (const auto& kv : want) want_keys.push_back(kv.first);
    for (const auto& kv : got) got_keys.push_back(kv.first);
    EXPECT_EQ(want_keys, got_keys) << what;
    for (const auto& [sat, vec] : want) {
        const auto it = got.find(sat);
        ASSERT_NE(it, got.end()) << what << " " << sat;
        EXPECT_EQ(vec, it->second) << what << " " << sat;
    }
}

}  // namespace

TEST(ClockIndexSortedRuns, MirrorEqualsTheBuildAt39d3899OnEveryOrder) {
    const std::vector<ClockData> base = parserOrder(32, 150);   // crosses the week boundary at sample 120

    std::vector<std::pair<std::string, std::vector<ClockData>>> table = {
        { "parser order", base },
        { "time-major", timeMajor(base) },
        { "each satellite reversed", eachReversed(base) },
        { "shuffled 1", shuffled(base, 1u) },
        { "shuffled 2", shuffled(base, 20261206u) },
        { "empty", {} },
        { "single sample", { record("G01", 2420, 0.0, 1e-4) } },
    };

    // Two samples at one time: the parser's order with a second sample at the same time (another value) next to it,
    // in both orders, and shuffled (equal times reach the same std::sort with the same input).
    {
        std::vector<ClockData> dup = base;
        dup.insert(dup.begin() + 10, record(dup[10].satellite, dup[10].time.week, dup[10].time.tow, -7.0));
        table.push_back({ "two samples at one time", dup });
        std::vector<ClockData> dup_rev = dup;
        std::swap(dup_rev[10], dup_rev[11]);
        table.push_back({ "two samples at one time, swapped", dup_rev });
        table.push_back({ "two samples at one time, shuffled", shuffled(dup, 7u) });
        std::vector<ClockData> all_equal;
        for (int k = 0; k < 40; ++k) all_equal.push_back(record("G05", 2420, 1000.0, 1e-6 * k));
        table.push_back({ "forty samples at one time", all_equal });
    }
    // A NaN time inside a run: no strict increase, so the sort runs as before (on the same input).
    {
        std::vector<ClockData> nan = base;
        nan[20].time.tow = std::numeric_limits<double>::quiet_NaN();
        table.push_back({ "NaN time", nan });
    }
    // A satellite that returns in a later run: its second run joins the same vector after the first.
    {
        std::vector<ClockData> back;
        for (int k = 0; k < 5; ++k) back.push_back(record("G01", 2420, 30.0 * k, 1e-4));
        for (int k = 0; k < 5; ++k) back.push_back(record("G02", 2420, 30.0 * k, 2e-4));
        for (int k = 5; k < 10; ++k) back.push_back(record("G01", 2420, 30.0 * k, 1e-4));   // increasing overall
        for (int k = 0; k < 3; ++k) back.push_back(record("G02", 2420, 30.0 * k, 3e-4));     // repeats G02's times
        table.push_back({ "satellite returning", back });
    }

    for (const auto& [what, product] : table)
        expectSameIndex(referenceIndex(product), runIndex(product), what);
}

TEST(ClockIndexSortedRuns, InterpolatedClocksAreTheSameForEveryRecordOrder) {
    LogManager log;
    const std::vector<ClockData> base = parserOrder(12, 150);
    const std::vector<ClockData> tm = timeMajor(base);
    const std::vector<ClockData> rev = eachReversed(base);
    const GnssCorrections c_base(log, base, std::vector<ErpData>{});   // every satellite skips the sort
    const GnssCorrections c_tm(log, tm, std::vector<ErpData>{});       // runs of one sample; already increasing
    const GnssCorrections c_rev(log, rev, std::vector<ErpData>{});     // every satellite sorted
    std::vector<std::string> sats;
    for (const auto& c : base)
        if (sats.empty() || sats.back() != c.satellite) sats.push_back(c.satellite);
    std::size_t queries = 0;
    for (const std::string& sat : sats) {
        for (int k = -2; k < 2 * 150 + 2; ++k) {
            double tow = 604800.0 - 3600.0 + 15.0 * k + 0.25;
            int week = 2420;
            if (tow >= 604800.0) { tow -= 604800.0; ++week; }
            const GnssTime t{ week, tow };
            const double want = c_base.interpolateClock(sat, t, base);
            EXPECT_EQ(c_tm.interpolateClock(sat, t, tm), want) << sat << " " << k;
            EXPECT_EQ(c_rev.interpolateClock(sat, t, rev), want) << sat << " " << k;
            ++queries;
        }
    }
    EXPECT_EQ(queries, sats.size() * 304u);
}

TEST(ClockIndexSortedRuns, SamplesAtOneTimeReachTheSortThroughGnssCorrections) {
    LogManager log;
    const int week = 2420;
    const double t0 = 1000.0;
    int witnesses = 0;   // sizes at which the build at 39d3899 puts another sample first
    for (int n = 2; n <= 200; ++n) {
        // n samples at t0 with distinct biases, in the product's order, then one sample 30 s later: non-decreasing,
        // not strictly increasing.
        std::vector<ClockData> product;
        for (int i = 0; i < n; ++i) product.push_back(record("G01", week, t0, 1.0e-6 * (i + 1)));
        product.push_back(record("G01", week, t0 + 30.0, 5.0e-4));
        const BySat want_index = referenceIndex(product);
        const double want = want_index.at("G01").front()->clock_bias;
        if (want != product.front().clock_bias) ++witnesses;
        const GnssCorrections corrections(log, product, std::vector<ErpData>{});
        EXPECT_EQ(corrections.interpolateClock("G01", GnssTime{ week, t0 }, product), want) << "n " << n;
    }
    // Where std::sort keeps every equal-time run in the product's order, the case passes for a build that skips the
    // sort too and proves nothing about it; it says so instead of passing silently.
    RecordProperty("witness_sizes", witnesses);
    if (witnesses == 0)
        GTEST_SKIP() << "std::sort kept the product's order at every size from 2 to 200: no size can tell a build "
                        "that skips the sort for a non-decreasing vector from the build at 39d3899";
}
