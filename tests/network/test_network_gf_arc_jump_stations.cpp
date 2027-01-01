/**
 * @file test_network_gf_arc_jump_stations.cpp
 * @brief The decisions of the geometry-free jump drain station by station in parallel (gfDecideStations): the same
 *        bytes as on one thread, and every station's counts added once.
 *
 * A made-up network of fourteen stations, GPS and Galileo, holds in its last epoch every kind of term and decision of
 * the hybrid form: warm terms, cold terms (a station that came three epochs ago), absent terms (a station without
 * ionosphere-free samples, one with three satellites), an own scale of nothings that is refused, a (4, 5) slip that is
 * flagged, a step no integer pair fits, and an absent station.  The history is built once on one thread; the last two
 * epochs then run on a copy at each thread count.  Doubles are compared as bytes.  A probe shows that more than one
 * thread really ran where more than one is asked; without OpenMP, or on one processor, the comparisons are skipped.
 */

#include <gtest/gtest.h>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "config/GnssConfig.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/slip/GfArcJump.hpp"
#include "network/slip/GfArcJumpStages.hpp"
#include "network/slip/SlipQc.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "../support/StationParamsBuilder.hpp"   // bornAmbiguity
#include "../support/TestTempDir.hpp"

using namespace GnssProcessor;

namespace {

constexpr double kC      = 299792458.0;
constexpr double kF1     = 1575.42e6;
constexpr double kF2     = 1227.60e6;    // GPS L2
constexpr double kF5     = 1176.45e6;    // Galileo E5a
constexpr double kLam1   = kC / kF1;
constexpr double kLam2   = kC / kF2;
constexpr double kLamWl  = kC / (kF1 - kF2);

constexpr int kStations   = 14;
constexpr int kM          = 4;    ///< The values of an own scale, as armed.
constexpr int kLast       = 21;   ///< The last epoch, the one that holds every case.
constexpr int kNoIf       = 3;    ///< The station without ionosphere-free samples.
constexpr int kFew        = 4;    ///< The station with three satellites.
constexpr int kNew        = 5;    ///< The station that came three epochs ago.
constexpr int kNothings   = 6;    ///< Its G14 kept four ionosphere-free nothings.
constexpr int kSlip       = 7;    ///< Its G14 slips by (4, 5).
constexpr int kHalf       = 8;    ///< Its G14 steps by 0.45 of a (1, 1) slip.
constexpr int kAbsent     = 9;    ///< Not present in the last epoch.
constexpr const char* kTarget = "G14";

double ifStep(int n1, int n2) {
    const double g1 = kF1 * kF1 / (kF1 * kF1 - kF2 * kF2), g2 = kF2 * kF2 / (kF1 * kF1 - kF2 * kF2);
    return g1 * kLam1 * n1 - g2 * kLam2 * n2;
}

double nowS(int e) { return 2420.0 * 604800.0 + 172800.0 + 30.0 * e; }

std::vector<bool> presentAt(int e) {
    std::vector<bool> present(kStations, true);
    present[kNew]    = e >= kLast - 3;
    present[kAbsent] = e != kLast;
    return present;
}

/// Fill epoch @p e: every value is a closed form of the epoch, the station and the satellite.
void fillEpoch(SlipQcChannel& qc, int e) {
    static const std::vector<std::string> sats{"G02", "G05", kTarget, "G09", "G13", "G21", "E07", "E11"};
    qc.epoch_idx = e;
    qc.epoch.reset(kStations);
    const std::vector<bool> present = presentAt(e);
    for (int i = 0; i < kStations; ++i) {
        if (!present[static_cast<std::size_t>(i)]) continue;
        const int n_sat = i == kFew ? 3 : static_cast<int>(sats.size());
        for (int j = 0; j < n_sat; ++j) {
            const std::string& sat = sats[static_cast<std::size_t>(j)];
            const bool gps    = sat[0] == 'G';
            const bool target = sat == kTarget;
            const double a = 0.7 * j + 1.3 * i;
            double gf  = -3.0 + 0.1 * j + 0.004 * std::sin(0.8 * e + a) + 0.001 * std::sin(2.1 * e + 1.9 * a);
            double mw  = -20.0 + j + 0.05 * std::sin(0.9 * e + 1.7 * a) + 0.03 * std::sin(2.7 * e + a);
            double ifv = 0.002 * std::sin(1.1 * e + 2.3 * a) + 0.001 * std::sin(2.9 * e + a);
            if (target && i == kNothings && e >= kLast - 4) ifv = e == kLast ? -0.004935 : e == kLast - 4 ? -4.0e-6 : 0.0;
            if (target && i == kSlip && e == kLast) {
                gf += 4 * kLam1 - 5 * kLam2;
                mw += kLamWl * (4 - 5);
                ifv += ifStep(4, 5);
            }
            if (target && i == kHalf && e == kLast) {
                gf += 0.45 * (kLam1 - kLam2);
                ifv += 0.45 * ifStep(1, 1);
            }
            RawSlipObs row;
            row.satellite   = sat;
            row.sig1        = "L1C";
            row.sig2        = gps ? "L2W" : "L5Q";
            row.dual        = true;
            row.gf_m        = gf;
            row.mw_m        = mw;
            row.f1_hz       = kF1;
            row.f2_hz       = gps ? kF2 : kF5;
            row.lambda_wl_m = kC / (row.f1_hz - row.f2_hz);
            row.elev_deg    = 20.0 + 8.0 * j;
            qc.epoch.rows[static_cast<std::size_t>(i)].push_back(row);
            if (i != kNoIf) qc.epoch.if_td_sample[{i, sat, row.sig1 + "_" + row.sig2}] = {ifv, 0.004};
        }
    }
    qc.epoch.computed = true;
}

/// The stages of one epoch, and what they left.
struct Decided {
    std::vector<GfStationStep> steps;
    std::vector<std::vector<GfHybridLink>> hyb;
    GfHybridFit fit;
    std::vector<GfJointDecisions> decisions;
};

Decided runStages(SlipQcChannel& qc, int e, bool parallel_on, int n_threads) {
    fillEpoch(qc, e);
    Decided r;
    r.steps = gfStepStations(qc, presentAt(e), kStations, nowS(e), parallel_on, n_threads);
    GfHybridPool pool;
    const bool hybrid = qc.params.gf_jump.hybrid_m > 0;
    r.hyb = hybrid ? gfHybridTerms(qc, r.steps, pool, parallel_on, n_threads)
                   : std::vector<std::vector<GfHybridLink>>(r.steps.size());
    if (hybrid) r.fit = gfFitHybridTerms(qc, pool);
    r.decisions = gfDecideStations(qc, r.steps, r.hyb, r.fit, parallel_on, n_threads);
    return r;
}

GfArcJumpParams hybridParams() {
    GfArcJumpParams p;
    p.armed           = true;
    p.k               = 6.0;
    p.hybrid_m        = kM;
    p.own_scale_check = true;
    return p;
}

GfArcJumpParams jointParams() {
    GfArcJumpParams p;
    p.armed     = true;
    p.k         = 6.0;
    p.joint_bar = 34.8;
    return p;
}

/// The network's history before its last two epochs, built on one thread.
void warmUp(SlipQcChannel& qc, const GfArcJumpParams& p) {
    qc.params.gf_jump = p;
    qc.hist.resize(kStations);
    for (int e = 0; e < kLast - 1; ++e) runStages(qc, e, false, 1);
}

/// The channel is not copyable by design; the parts the jump test keeps are.
void copyHistory(const SlipQcChannel& from, SlipQcChannel& to) {
    to.params.gf_jump   = from.params.gf_jump;
    to.counters.gf_jump = from.counters.gf_jump;
    to.hist             = from.hist;
    to.epoch_idx        = from.epoch_idx;
}

template <class T> void put(std::string& out, const T& v) {
    static_assert(std::is_arithmetic_v<T>);
    out.append(reinterpret_cast<const char*>(&v), sizeof v);
}
void put(std::string& out, const std::deque<double>& v) {
    put(out, v.size());
    for (const double x : v) put(out, x);
}

/// Every byte the decisions wrote: the entries, the verdicts, the settled arcs, the trailing scales.
std::string bytesOf(const Decided& r, const SlipQcChannel& qc) {
    std::string out;
    for (std::size_t i = 0; i < r.decisions.size(); ++i) {
        const GfJointDecisions& d = r.decisions[i];
        put(out, d.t.size());
        for (std::size_t k = 0; k < d.t.size(); ++k) {
            put(out, d.t[k]);
            put(out, d.p[k]);
            put(out, d.has_if[k]);
            put(out, d.present[k]);
            put(out, d.pair[k].first);
            put(out, d.pair[k].second);
        }
        for (const long long n : {d.counts.terms_none, d.counts.terms_warm, d.counts.terms_cold,
                                  d.counts.own_refused, d.counts.rejects_no_pair}) put(out, n);
        put(out, static_cast<char>(d.error ? 1 : 0));
        for (const auto& [row, v] : r.steps[i].stepped) {
            put(out, v.tested);
            put(out, v.flagged);
            put(out, v.reseeded);
        }
    }
    for (const RawSlipHistory& h : qc.hist) {
        for (const auto& [sat, a] : h.gf_arcs) {
            out += sat + a.sig1 + a.sig2;
            put(out, a.last_epoch);
            put(out, a.last_t_s);
            put(out, a.gf_m);
            put(out, a.has_ref);
            put(out, a.ref_step_m);
            put(out, a.ref_span_s);
            put(out, a.flag_run);
            put(out, a.prev_step_m);
            put(out, a.has_prev_step);
            put(out, a.hyb_last_mw_m);
            put(out, a.hyb_last_mw_epoch);
            for (const std::deque<double>* q : {&a.clean_r, &a.steps, &a.mw, &a.mw_joint, &a.hyb_gf, &a.hyb_mw, &a.hyb_if})
                put(out, *q);
        }
        put(out, h.gf_joint_sta_scales);
    }
    return out;
}

/// The bytes of the last two epochs from the same history at @p n_threads.
std::string lastTwo(const SlipQcChannel& history, bool parallel_on, int n_threads) {
    SlipQcChannel qc;
    copyHistory(history, qc);
    std::string out;
    for (int e = kLast - 1; e <= kLast; ++e) {
        const Decided r = runStages(qc, e, parallel_on, n_threads);
        out += bytesOf(r, qc);
    }
    return out;
}

/// The five counts of one epoch, formed here from the terms and the decisions and not from the stations' own counts.
GfDecisionCounts countsFromTerms(const Decided& r) {
    GfDecisionCounts n;
    for (std::size_t i = 0; i < r.steps.size(); ++i)
        for (std::size_t k = 0; k < r.steps[i].stepped.size(); ++k) {
            if (!r.steps[i].stepped[k].second.tested) continue;
            const GfHybridLink& L = r.hyb[i][k];
            for (int t = 0; t < 3; ++t) {
                const bool value = std::isfinite(L.raw[t]);
                const bool own   = value && L.s_own[t] > 0.0;
                const bool cold  = value && L.s_cs[t] > 0.0 && std::isfinite(r.fit.nu[t]);
                const bool refused = t == 2 && own && cold && r.fit.least_own > 0.0
                    && L.s_own[t] < r.fit.least_own * std::min(L.unit[t] * L.s_cs[t] * r.fit.k[t],
                                                               L.unit[t] * r.fit.network_if * r.fit.k[t]);
                n.own_refused += refused ? 1 : 0;
                ++(own && !refused ? n.terms_warm : cold ? n.terms_cold : n.terms_none);
            }
            const GfJointDecisions& d = r.decisions[i];
            if (d.p[k] < kGfArcJumpHybridAlpha && d.t[k] <= 0.0) ++n.rejects_no_pair;
        }
    return n;
}

/// Why threads cannot be compared here; empty where they can.
std::string noThreadsHere() {
#ifdef _OPENMP
    return omp_get_num_procs() > 1 ? "" : "one processor: a team of more than one thread cannot be shown";
#else
    return "built without OpenMP: the stations decide on one thread";
#endif
}

/// The threads a parallel region gets when it asks for @p n_threads as gfDecideStations does.
int teamSize(int n_threads) {
    int team = 0;
    #pragma omp parallel num_threads(n_threads) reduction(+ : team)
    team += 1;
    return team;
}

std::size_t flagsAt(const Decided& r, int station) {
    const auto& stepped = r.steps[static_cast<std::size_t>(station)].stepped;
    return static_cast<std::size_t>(std::count_if(stepped.begin(), stepped.end(),
                                                  [](const auto& s) { return s.second.flagged; }));
}

}  // namespace

// The made-up network holds what the other cases compare: without this a missing kind of term would pass unseen.
TEST(GfArcJumpStations, TheLastEpochHoldsEveryKindOfTermAndDecision) {
    SlipQcChannel qc;
    warmUp(qc, hybridParams());
    runStages(qc, kLast - 1, false, 1);
    const Decided r = runStages(qc, kLast, false, 1);
    ASSERT_EQ(r.decisions.size(), static_cast<std::size_t>(kStations));
    EXPECT_GT(r.decisions[0].counts.terms_warm, 0);
    EXPECT_GT(r.decisions[kNoIf].counts.terms_none, 0);
    EXPECT_GT(r.decisions[kNew].counts.terms_cold, 0);
    EXPECT_EQ(r.decisions[kNew].counts.terms_warm, 0);
    EXPECT_EQ(r.decisions[kNothings].counts.own_refused, 1);
    EXPECT_EQ(r.decisions[kHalf].counts.rejects_no_pair, 1);
    EXPECT_EQ(flagsAt(r, kSlip), 1u);
    EXPECT_EQ(flagsAt(r, kHalf), 0u);
    EXPECT_TRUE(r.decisions[kAbsent].t.empty());
}

TEST(GfArcJumpStations, TheHybridDecisionsAreTheSameBytesAtAnyThreadCount) {
    if (const std::string why = noThreadsHere(); !why.empty()) GTEST_SKIP() << why;
    SlipQcChannel history;
    warmUp(history, hybridParams());
    const std::string serial = lastTwo(history, false, 1);
    ASSERT_GT(serial.size(), 10000u);
    for (const int n_threads : {1, 2, 4, 10}) {
        if (n_threads > 1) ASSERT_GT(teamSize(n_threads), 1) << n_threads << " threads asked, one ran";
        for (int run = 0; run < 5; ++run)
            ASSERT_TRUE(lastTwo(history, true, n_threads) == serial) << n_threads << " threads, run " << run;
    }
}

TEST(GfArcJumpStations, TheJointDecisionsAreTheSameBytesAtAnyThreadCount) {
    if (const std::string why = noThreadsHere(); !why.empty()) GTEST_SKIP() << why;
    SlipQcChannel history;
    warmUp(history, jointParams());
    {
        SlipQcChannel qc;
        copyHistory(history, qc);
        runStages(qc, kLast - 1, false, 1);
        const Decided r = runStages(qc, kLast, false, 1);
        EXPECT_GE(flagsAt(r, kSlip), 1u);
        EXPECT_FALSE(qc.hist[0].gf_joint_sta_scales.empty());
    }
    const std::string serial = lastTwo(history, false, 1);
    for (const int n_threads : {1, 2, 4, 10}) {
        if (n_threads > 1) ASSERT_GT(teamSize(n_threads), 1) << n_threads << " threads asked, one ran";
        for (int run = 0; run < 5; ++run)
            ASSERT_TRUE(lastTwo(history, true, n_threads) == serial) << n_threads << " threads, run " << run;
    }
}

// The whole drain adds each station's counts to the run's exactly once: they are formed a second time from the terms.
TEST(GfArcJumpStations, TheDrainAddsEveryStationsCountsOnce) {
    SlipQcChannel history;
    warmUp(history, hybridParams());
    runStages(history, kLast - 1, false, 1);

    SlipQcChannel own;
    copyHistory(history, own);
    const GfDecisionCounts want = countsFromTerms(runStages(own, kLast, false, 1));
    ASSERT_GT(want.terms_none, 0);
    ASSERT_GT(want.terms_warm, 0);
    ASSERT_GT(want.terms_cold, 0);
    ASSERT_GT(want.own_refused, 0);
    ASSERT_GT(want.rejects_no_pair, 0);

    GnssConfig config;
    for (const int n_threads : {1, 2, 4, 10}) {
        SlipQcChannel qc;
        copyHistory(history, qc);
        const GfArcJumpCounters before = qc.counters.gf_jump;
        fillEpoch(qc, kLast);
        std::vector<NetStation> stations(kStations);
        for (int i = 0; i < kStations; ++i) {
            NetStation& st = stations[static_cast<std::size_t>(i)];
            st.name   = "STA" + std::to_string(i);
            st.params = startStationParams(config, Eigen::Vector3d::Zero());
            gnss_test::bornAmbiguity(st.params, kTarget, "L1C");
            gnss_test::bornAmbiguity(st.params, kTarget, "L2W");
        }
        std::set<std::pair<int, std::string>> carry_slipped;
        RelevelEpochState relevel;
        std::map<std::tuple<int, std::string, std::string>, RelevelPend> pends;
        SyncedEpoch se;
        se.time = GnssTime{2420, 172800.0 + 30.0 * kLast};
        NetworkRunTraces traces{gnss_test::tempDir() / "gnss_gf_stations_test_unused"};
        const auto log = std::make_shared<spdlog::logger>("test_gf_stations", std::make_shared<spdlog::sinks::null_sink_mt>());
        networkSlipDrainGfArcJump(qc, stations, presentAt(kLast), /*i_lo=*/0, kStations, /*carry_invariant=*/false,
                                  /*carry_warm=*/true, carry_slipped, se, traces, log, &relevel, &pends,
                                  /*common_band=*/nullptr, /*parallel_on=*/true, n_threads);
        const GfArcJumpCounters& after = qc.counters.gf_jump;
        EXPECT_EQ(after.hybrid_terms_none - before.hybrid_terms_none, want.terms_none) << n_threads;
        EXPECT_EQ(after.hybrid_terms_warm - before.hybrid_terms_warm, want.terms_warm) << n_threads;
        EXPECT_EQ(after.hybrid_terms_cold - before.hybrid_terms_cold, want.terms_cold) << n_threads;
        EXPECT_EQ(after.hybrid_own_refused - before.hybrid_own_refused, want.own_refused) << n_threads;
        EXPECT_EQ(after.hybrid_rejects_no_pair - before.hybrid_rejects_no_pair, want.rejects_no_pair) << n_threads;
        EXPECT_EQ(relevel.free_ambs.size(), 2u) << n_threads;   // the slipped pair, at its station alone
        EXPECT_EQ(relevel.free_ambs.count({kSlip, std::string(kTarget) + "_L1C"}), 1u) << n_threads;
    }
}
