/**
 * @file test_network_arc_life.cpp
 * @brief Unit tests of the arc life stamp and the search's track of a life (step
 *        AGT-5; include/network/ar/ArcLife.hpp).
 *
 * Suite @c NetworkArcLife:
 *  - the stamp read from its three sources (the arc ledger's admitted side, the leveling carry,
 *    the held-basis flag map), on its own and through the run context;
 *  - the change mask and the field names;
 *  - the gate of the arc-graph design, section 4: exactly one life edge per ledger birth or re-entry, and per
 *    carry erase, drop, re-level or flag, on an epoch loop that runs the owners in the
 *    producer's order (the ledger opens the epoch, the pre-search writers act, the search reads,
 *    then the roster audit admits the rows, the leveling harvest stashes and RAIM acts);
 *  - the echo rule's limits: an erase, a drop or a flag is never an echo;
 *  - the run start: one date a run, also when the epoch after a return is withheld.
 *
 * Suite name owned by this file alone (suite-hygiene rule in CLAUDE.md).
 */

#include <gtest/gtest.h>

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/state/ArcLedger.hpp"
#include "network/ar/ArcLife.hpp"
#include "network/driver/RunTypes.hpp"
#include "filter/StateKeySchema.hpp"
#include "logging/LogManager.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

namespace GnssProcessor {
namespace {

namespace fs = std::filesystem;

constexpr double kDt = 30.0;   // the producer's epoch interval

ArcId arcOf(int sta, const char* sat, const char* sig) {
    return ArcId{StationId{sta}, *SatId::parse(sat), *SignalId::fromObsCode(System::GPS, sig)};
}

// ------------------------------------------------------------------ the stamp

TEST(NetworkArcLife, AnAbsentSourceReadsAsItsDefault) {
    const ArcLifeStamp s = arcLifeStampOf(nullptr, nullptr, nullptr);
    EXPECT_EQ(s.adm_generation, 0);
    EXPECT_EQ(s.adm_run_start, -1);
    EXPECT_FALSE(s.has_carry);
    EXPECT_EQ(s.flag_ep, -1);
    EXPECT_EQ(s, ArcLifeStamp{});
}

TEST(NetworkArcLife, TheRunStartChangesOncePerRun) {
    ArcRecord r;
    r.adm_generation       = 1;
    r.adm_state            = ArcState::Tracking;
    r.ep_adm_state_changed = 7;   // born at 7
    r.ep_adm_run_start     = 7;
    EXPECT_EQ(arcLifeStampOf(&r, nullptr, nullptr).adm_run_start, 7);
    r.adm_state            = ArcState::Gap;
    r.ep_adm_state_changed = 12;
    EXPECT_EQ(arcLifeStampOf(&r, nullptr, nullptr).adm_run_start, -1);   // not live
    r.adm_state            = ArcState::Reentered;
    r.ep_adm_state_changed = 15;  // back at 15 ...
    r.ep_adm_run_start     = 16;
    EXPECT_EQ(arcLifeStampOf(&r, nullptr, nullptr).adm_run_start, 16);
    r.adm_state            = ArcState::Tracking;
    r.ep_adm_state_changed = 16;  // ... and Tracking one epoch later, silently: the same run
    EXPECT_EQ(arcLifeStampOf(&r, nullptr, nullptr).adm_run_start, 16);
    r.ep_adm_state_changed = 17;  // or later, when the ledger does not see the epoch after the return: the same run
    EXPECT_EQ(arcLifeStampOf(&r, nullptr, nullptr).adm_run_start, 16);
    EXPECT_EQ(arcLifeStampOf(&r, nullptr, nullptr).adm_generation, 1);
}

/// One arc (station 0, G05, L1C) and a companion that keeps the station present, through the ledger's own machine.  A
/// withheld epoch opens and never reaches the audit pass that admits its rows.
struct RunStartLedger {
    std::unique_ptr<net::NetworkEntities> ents{std::make_unique<net::NetworkEntities>()};
    ArcLedger                             ledger{*ents};
    const ArcLedger::Key                  subject{0, "G05", "L1C"};
    const ArcLedger::Key                  companion{0, "G07", "L1C"};

    /// The stamp an election at @p e reads, before the audit of @p e.
    ArcLifeStamp open(long long e) {
        ledger.beginEpoch(e, static_cast<double>(e) * kDt);
        return arcLifeStampOf(ledger.find(subject), nullptr, nullptr);
    }
    /// The run's start as the date of the ledger's state gives it, the way the stamp read it before.
    long long fromTheState() const {
        const ArcRecord* r = ledger.find(subject);
        if (r != nullptr && r->adm_state == ArcState::Tracking) return r->ep_adm_state_changed;
        if (r != nullptr && r->adm_state == ArcState::Reentered) return r->ep_adm_state_changed + 1;
        return -1;
    }
    void audit(bool in_pool) {
        std::set<ArcLedger::Key> admitted{companion};
        if (in_pool) admitted.insert(subject);
        std::vector<std::pair<ArcLedger::Key, ArcStep>> out;
        ledger.admitEpoch(admitted, out);
    }
    /// An accepted epoch without a row of the arc's station: the audit leaves the station's arcs as they are.
    void auditWithoutTheStation() {
        std::vector<std::pair<ArcLedger::Key, ArcStep>> out;
        ledger.admitEpoch({ArcLedger::Key{1, "G07", "L1C"}}, out);
    }
};

TEST(NetworkArcLife, AnEpochWithoutTheStationRightAfterTheReturnDoesNotEndTheLife) {
    // Tracked from 1, away at 4 and 5, back at 6; at 7 the station itself has no row.
    RunStartLedger L;
    std::map<long long, ArcLifeStamp> at;
    std::map<long long, long long> state_date;
    for (long long e = 1; e <= 10; ++e) {
        at[e] = L.open(e);
        state_date[e] = L.fromTheState();
        if (e == 7) L.auditWithoutTheStation();
        else L.audit(!(e == 4 || e == 5));
    }
    for (long long e = 7; e <= 10; ++e) EXPECT_EQ(at[e].adm_run_start, 7) << e;
    EXPECT_EQ(state_date[8], 7);
    EXPECT_EQ(state_date[9], 8);   // what the stamp read before
    for (long long e = 8; e <= 10; ++e) EXPECT_TRUE(arcPinnedLifeContinues(at[e - 1], at[e])) << e;
}

TEST(NetworkArcLife, AnEpochWithheldRightAfterTheReturnDoesNotEndTheLife) {
    // Tracked from 1, away at 4 and 5, back at 6; epoch 7 is withheld.
    RunStartLedger L;
    std::map<long long, ArcLifeStamp> at;
    std::map<long long, long long> state_date;
    for (long long e = 1; e <= 10; ++e) {
        at[e] = L.open(e);
        state_date[e] = L.fromTheState();
        const ArcRecord* r = L.ledger.find(L.subject);
        // The state's second date is named at the one election that follows it.
        EXPECT_EQ(r != nullptr && arcRunDatedAgain(*r), e == 9) << e;
        if (e != 7) L.audit(!(e == 4 || e == 5));
    }
    EXPECT_EQ(at[2].adm_run_start, 1);    // the birth
    EXPECT_EQ(at[6].adm_run_start, -1);   // in the gap until the audit of 6
    EXPECT_EQ(at[7].adm_run_start, 7);    // the epoch after the return
    EXPECT_EQ(at[8].adm_run_start, 7);    // 7 was withheld: still Reentered
    EXPECT_EQ(at[9].adm_run_start, 7);    // Tracking since 8: the same run
    EXPECT_EQ(at[10].adm_run_start, 7);
    EXPECT_EQ(at[10].adm_generation, 1);
    EXPECT_EQ(state_date[8], 7);
    EXPECT_EQ(state_date[9], 8);          // what the stamp read before: a second date for one run
    // The pinned life of a tree edge, from one election to the next.
    for (long long e = 7; e <= 10; ++e) EXPECT_TRUE(arcPinnedLifeContinues(at[e - 1], at[e])) << e;
    ArcLifeStamp dated_again = at[9];
    dated_again.adm_run_start = state_date[9];
    EXPECT_FALSE(arcPinnedLifeContinues(at[8], dated_again));
    // The gap itself ends it.
    EXPECT_FALSE(arcPinnedLifeContinues(at[4], at[5]));
    EXPECT_FALSE(arcPinnedLifeContinues(at[4], at[8]));
}

TEST(NetworkArcLife, TheRunStartIsOneDateARunWhateverIsWithheld) {
    // Random presence, random withheld epochs and random epochs without the station against a model of the run: a birth
    // dates it with its own epoch, a return from a gap with the next one, and nothing else does.  The date of the
    // ledger's state agrees with it except in a run whose first epoch after the return the ledger did not see.
    std::mt19937 rng(20261222u);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    long long n_returns = 0, n_births = 0, n_withheld = 0, n_without = 0, n_dated_again = 0;
    for (int run = 0; run < 200; ++run) {
        const bool withholds = run % 2 == 1;
        const std::string what = "run " + std::to_string(run);
        RunStartLedger L;
        L.ledger.configure(6 * kDt, 20);   // deaths and rebirths as well
        bool in_pool = true, dated_again = false;
        long long start = -1;   // the model: the run's start, -1 while the arc is not live
        for (long long e = 1; e <= 120; ++e) {
            if (u(rng) < (in_pool ? 0.10 : 0.35)) in_pool = !in_pool;
            ASSERT_EQ(L.open(e).adm_run_start, start) << what << " " << e;
            ASSERT_EQ(L.fromTheState() == start, !dated_again) << what << " " << e;
            const ArcRecord* r = L.ledger.find(L.subject);
            if (withholds && u(rng) < 0.2) { ++n_withheld; continue; }
            if (withholds && u(rng) < 0.1) { ++n_without; L.auditWithoutTheStation(); continue; }
            const ArcState before = r == nullptr ? ArcState::Absent : r->adm_state;
            L.audit(in_pool);
            r = L.ledger.find(L.subject);
            const ArcState after = r == nullptr ? ArcState::Absent : r->adm_state;
            const bool live = after == ArcState::Tracking || after == ArcState::Reentered;
            if (!live) {
                start = -1;
                dated_again = false;
            } else if (before == ArcState::Gap) {
                start = e + 1;
                ++n_returns;
            } else if (before == ArcState::Absent || before == ArcState::Dead) {
                start = e;
                ++n_births;
            } else if (before == ArcState::Reentered) {
                dated_again = e != start;
                n_dated_again += dated_again ? 1 : 0;
                ASSERT_EQ(arcRunDatedAgain(*r), dated_again) << what << " " << e;
            }
        }
    }
    EXPECT_GT(n_returns, 800);
    EXPECT_GT(n_births, 250);
    EXPECT_GT(n_withheld, 2000);
    EXPECT_GT(n_without, 700);
    EXPECT_GT(n_dated_again, 60);
}

TEST(NetworkArcLife, TheCarryFieldsAreReadThroughTheOneReader) {
    LocalCarry lc{};
    lc.birth_ep   = 3;
    lc.birth_s    = 90.0;
    lc.dropped_ep = 8;
    lc.relevel_s  = 240.0;
    const CarryLife life = carryLifeOf(lc);
    EXPECT_EQ(life.birth_ep, 3);
    EXPECT_EQ(life.birth_s, 90.0);
    EXPECT_EQ(life.dropped_ep, 8);
    EXPECT_EQ(life.relevel_s, 240.0);
    const long long flag = 11;
    const ArcLifeStamp s = arcLifeStampOf(nullptr, &lc, &flag);
    EXPECT_TRUE(s.has_carry);
    EXPECT_EQ(s.birth_ep, 3);
    EXPECT_EQ(s.dropped_ep, 8);
    EXPECT_EQ(s.relevel_s, 240.0);
    EXPECT_EQ(s.flag_ep, 11);
}

TEST(NetworkArcLife, TheChangeMaskHasOneBitPerField) {
    const ArcLifeStamp a;
    std::vector<ArcLifeStamp> b(kArcLifeFieldCount, a);
    b[0].adm_generation = 1;
    b[1].adm_run_start  = 4;
    b[2].has_carry      = true;
    b[3].birth_ep       = 2;
    b[4].dropped_ep     = 5;
    b[5].relevel_s      = 1.5;
    b[6].flag_ep        = 9;
    for (int k = 0; k < kArcLifeFieldCount; ++k) {
        EXPECT_EQ(arcLifeChange(a, b[static_cast<std::size_t>(k)]), 1u << k) << arcLifeFieldName(k);
        EXPECT_NE(a, b[static_cast<std::size_t>(k)]);
    }
    EXPECT_EQ(arcLifeChange(a, a), 0u);
    EXPECT_STREQ(arcLifeFieldName(0), "adm_generation");
    EXPECT_STREQ(arcLifeFieldName(6), "flag_ep");
    EXPECT_STREQ(arcLifeFieldName(7), "?");
}

std::string ctxConfig() {
    return "{\n"
           "  \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\" ],\n"
           "                    \"signal_priorities\": { \"GPS\": \"WC\" } },\n"
           "  \"network\": {\n"
           "    \"clock_datum_station\": \"AAAA\",\n"
           "    \"stations\": [\n"
           "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
           "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
           "    ]\n"
           "  }\n"
           "}\n";
}

TEST(NetworkArcLife, TheRunContextIsReadByStationSatelliteAndPhaseCode) {
    LogManager log;
    GnssConfig cfg;
    const fs::path p = gnss_test::tempDir() / "arc_life_ctx.json";
    { std::ofstream f(p); f << ctxConfig(); }
    ASSERT_TRUE(cfg.loadFromJson(p, log));
    std::error_code ec; fs::remove(p, ec);
    NetworkRunContext ctx(cfg, cfg.getNetworkConfig());

    const ArcId arc = arcOf(1, "G05", "L2W");
    // The ledger admits (1, G05, L2W) at epoch 4.
    ctx.arc_ledger.beginEpoch(4, 4 * kDt);
    std::vector<std::pair<ArcLedger::Key, ArcStep>> out;
    ctx.arc_ledger.admitEpoch({ArcLedger::Key{1, "G05", "L2W"}}, out);
    LocalCarry lc{};
    lc.birth_ep  = 4;
    lc.relevel_s = 4 * kDt;
    net::putArc(ctx.entities, std::make_tuple(1, std::string("G05"), std::string("L2W")), &net::ArcState::amb) = lc;
    net::putAmbFlagEp(ctx.entities, 1, StateKeys::makeAmbiguityKey("G05", "L2W")) = 3;
    // Another band and another station are other arcs.
    net::putArc(ctx.entities, std::make_tuple(1, std::string("G05"), std::string("L1C")), &net::ArcState::amb) = LocalCarry{};
    net::putAmbFlagEp(ctx.entities, 0, StateKeys::makeAmbiguityKey("G05", "L2W")) = 9;

    const ArcLifeStamp s = arcLifeStamp(ctx, arc);
    EXPECT_EQ(s.adm_generation, 1);
    EXPECT_EQ(s.adm_run_start, 4);
    EXPECT_TRUE(s.has_carry);
    EXPECT_EQ(s.birth_ep, 4);
    EXPECT_EQ(s.relevel_s, 4 * kDt);
    EXPECT_EQ(s.flag_ep, 3);
    const ArcLifeStamp other = arcLifeStamp(ctx, arcOf(0, "G05", "L2W"));
    EXPECT_EQ(other.adm_generation, 0);
    EXPECT_FALSE(other.has_carry);
    EXPECT_EQ(other.flag_ep, 9);
}

// ------------------------------------------------------------------ one life edge per event

/// What happens to the subject arc at one epoch.
struct EpochPlan {
    bool withheld{false};        ///< The epoch is withheld: neither the search nor the audit runs.
    bool in_pool{true};          ///< Its row is admitted and the search meets it.
    bool free_pre{false};        ///< The free-epoch latch holds it (pre-search; the float vehicle drops it and the held basis flags it).
    bool drop_pre{false};        ///< A pre-search drop alone (the stale-gap drop).
    bool relevel_harvest{false}; ///< The harvest re-levels it with nothing else (the re-level safety net's writer).
    bool raim_erase{false};      ///< RAIM T4 erases its carry (post-search).
    bool raim_drop{false};       ///< RAIM drops it (post-search).
    bool raim_flag{false};       ///< RAIM T4 flags it under the held basis (post-search).
};

/// The producer's owners of an arc's life, run in epoch order for one subject arc (station 0,
/// G05, L1C) and one companion (station 0, G07, L1C) that keeps the station present.
struct LifeLoop {
    /// The ledger's records (step N4f2), on the heap so a returned loop keeps the ledger's
    /// binding valid (the ledger holds a pointer to them).
    std::unique_ptr<net::NetworkEntities>                         ents{std::make_unique<net::NetworkEntities>()};
    ArcLedger                                                     ledger{*ents};
    std::map<std::tuple<int, std::string, std::string>, LocalCarry> carry;
    std::map<std::pair<int, std::string>, long long>              flags;
    std::optional<ArcLifeTrack> last;
    long long                   last_search_ep{0};
    std::vector<ArcLifeStep>    steps;   ///< One per search that met the subject.
    std::vector<long long>      step_ep;

    const ArcLedger::Key subject{0, "G05", "L1C"};
    const ArcLedger::Key companion{0, "G07", "L1C"};

    LocalCarry* subjectCarry() {
        const auto it = carry.find(subject);
        return it == carry.end() ? nullptr : &it->second;
    }

    void epoch(long long e, const EpochPlan& plan) {
        const double t = static_cast<double>(e) * kDt;
        ledger.beginEpoch(e, t);
        if (plan.withheld) return;
        // Pre-search writers (PASS A, SB_PREASM).
        if (plan.free_pre) flags[{0, "G05_L1C"}] = e;
        if (plan.free_pre || plan.drop_pre)
            if (LocalCarry* lc = subjectCarry()) { lc->dropped_ep = e; lc->relevel_s = t; }
        // The search (SB_NETAR).
        if (plan.in_pool) {
            const auto fl = flags.find({0, "G05_L1C"});
            const ArcLifeStamp s = arcLifeStampOf(ledger.find(subject), subjectCarry(),
                                                  fl == flags.end() ? nullptr : &fl->second);
            const ArcLifeStep st = arcLifeStep(last ? &*last : nullptr, last_search_ep, s, plan.free_pre, e);
            steps.push_back(st);
            step_ep.push_back(e);
            last = st.track;
        } else {
            last.reset();   // the memory holds only the last search's arcs
        }
        last_search_ep = e;
        // The roster audit admits the epoch's rows.
        std::set<ArcLedger::Key> admitted{companion};
        if (plan.in_pool) admitted.insert(subject);
        std::vector<std::pair<ArcLedger::Key, ArcStep>> out;
        ledger.admitEpoch(admitted, out);
        // The leveling harvest (SB_LEVELING): a first stash, or the latched arc's re-stash.
        if (plan.in_pool) {
            LocalCarry* lc = subjectCarry();
            if (!lc) {
                LocalCarry fresh{};
                fresh.birth_ep  = e;
                fresh.birth_s   = t;
                fresh.relevel_s = t;
                carry[subject] = fresh;
            } else if (plan.free_pre || plan.relevel_harvest) {
                lc->relevel_s = t;
            }
        }
        // RAIM (SB_RAIM).
        if (plan.raim_erase) carry.erase(subject);
        if (plan.raim_drop)
            if (LocalCarry* lc = subjectCarry()) { lc->dropped_ep = e; lc->relevel_s = t; }
        if (plan.raim_flag) flags[{0, "G05_L1C"}] = e;
    }

    /// New lives the search began after epoch @p after.
    int newLivesAfter(long long after) const {
        int n = 0;
        for (std::size_t i = 0; i < steps.size(); ++i)
            if (step_ep[i] > after && steps[i].newLife()) ++n;
        return n;
    }

    ArcLifeEdge edgeAt(long long e) const {
        for (std::size_t i = 0; i < steps.size(); ++i)
            if (step_ep[i] == e) return steps[i].edge;
        return ArcLifeEdge::None;
    }
};

/// Run epochs 1..n with the subject quiet except where @p plan_of says otherwise.
template <class PlanOf>
LifeLoop runLoop(long long n, PlanOf plan_of) {
    LifeLoop L;
    for (long long e = 1; e <= n; ++e) L.epoch(e, plan_of(e));
    return L;
}

TEST(NetworkArcLife, AQuietArcHasOneLifeFromItsFirstSearch) {
    const LifeLoop L = runLoop(12, [](long long) { return EpochPlan{}; });
    EXPECT_EQ(L.edgeAt(1), ArcLifeEdge::FirstSeen);
    // Epoch 2 reads the audit's admission and the harvest's first stash: the echo.
    EXPECT_EQ(L.edgeAt(2), ArcLifeEdge::Echo);
    EXPECT_EQ(L.newLivesAfter(1), 0);
    EXPECT_EQ(L.steps.back().track.life_start, 1);
}

TEST(NetworkArcLife, ALedgerBirthIsOneLifeEdge) {
    const LifeLoop L = runLoop(12, [](long long e) {
        EpochPlan p;
        p.in_pool = e >= 4;   // first admitted and searched at 4
        return p;
    });
    EXPECT_EQ(L.edgeAt(4), ArcLifeEdge::FirstSeen);
    EXPECT_EQ(L.edgeAt(5), ArcLifeEdge::Echo);
    EXPECT_EQ(L.newLivesAfter(0), 1);
}

TEST(NetworkArcLife, ALedgerReentryBeforeAWithheldEpochIsOneLifeEdge) {
    const LifeLoop L = runLoop(14, [](long long e) {
        EpochPlan p;
        p.in_pool = !(e == 6 || e == 7);   // a two-epoch gap, back at 8 ...
        p.withheld = e == 9;               // ... and the epoch after the return withheld
        return p;
    });
    EXPECT_EQ(L.edgeAt(8), ArcLifeEdge::FirstSeen);
    EXPECT_EQ(L.newLivesAfter(1), 1);   // no second life when the ledger sees the arc again
}

TEST(NetworkArcLife, ALedgerReentryIsOneLifeEdge) {
    const LifeLoop L = runLoop(14, [](long long e) {
        EpochPlan p;
        p.in_pool = !(e == 6 || e == 7);   // a two-epoch gap, back at 8
        return p;
    });
    EXPECT_EQ(L.edgeAt(8), ArcLifeEdge::FirstSeen);
    EXPECT_EQ(L.edgeAt(9), ArcLifeEdge::Echo);   // the ledger's Reentered catches up
    EXPECT_EQ(L.newLivesAfter(1), 1);
    // The ledger saw the re-entry, and the run start is the same through Reentered and Tracking.
    const ArcRecord* r = L.ledger.find(L.subject);
    ASSERT_NE(r, nullptr);
    EXPECT_EQ(r->adm_generation, 1);
    EXPECT_EQ(arcLifeStampOf(r, nullptr, nullptr).adm_run_start, 9);
}

TEST(NetworkArcLife, ACarryEraseIsOneLifeEdge) {
    const LifeLoop L = runLoop(12, [](long long e) {
        EpochPlan p;
        p.raim_erase = (e == 5);   // RAIM T4 erases after the search of 5
        return p;
    });
    EXPECT_EQ(L.edgeAt(6), ArcLifeEdge::StampChange);   // the carry is gone
    EXPECT_EQ(L.edgeAt(7), ArcLifeEdge::Echo);          // the harvest of 6 re-created it
    EXPECT_EQ(L.newLivesAfter(1), 1);
}

TEST(NetworkArcLife, ADropIsOneLifeEdgeBeforeOrAfterTheSearch) {
    const LifeLoop pre = runLoop(12, [](long long e) {
        EpochPlan p;
        p.drop_pre = (e == 5);
        return p;
    });
    EXPECT_EQ(pre.edgeAt(5), ArcLifeEdge::StampChange);
    EXPECT_EQ(pre.newLivesAfter(1), 1);
    const LifeLoop post = runLoop(12, [](long long e) {
        EpochPlan p;
        p.raim_drop = (e == 5);
        return p;
    });
    EXPECT_EQ(post.edgeAt(6), ArcLifeEdge::StampChange);
    EXPECT_EQ(post.newLivesAfter(1), 1);
}

TEST(NetworkArcLife, AReLevelIsOneLifeEdge) {
    // The latch frees the arc (its drop and its held-basis flag land in the same epoch, before
    // the search) and the harvest re-stashes it after the search, stamped with the same epoch
    // second: one edge.
    const LifeLoop latch = runLoop(12, [](long long e) {
        EpochPlan p;
        p.free_pre = (e == 5);
        return p;
    });
    EXPECT_EQ(latch.edgeAt(5), ArcLifeEdge::Freed);
    EXPECT_NE(latch.edgeAt(6), ArcLifeEdge::StampChange);
    EXPECT_EQ(latch.newLivesAfter(1), 1);
    // A re-level nothing else explains: one edge at the next search.
    const LifeLoop alone = runLoop(12, [](long long e) {
        EpochPlan p;
        p.relevel_harvest = (e == 5);
        return p;
    });
    EXPECT_EQ(alone.edgeAt(6), ArcLifeEdge::StampChange);
    EXPECT_EQ(alone.newLivesAfter(1), 1);
}

TEST(NetworkArcLife, AFlagIsOneLifeEdge) {
    const LifeLoop L = runLoop(12, [](long long e) {
        EpochPlan p;
        p.raim_flag = (e == 5);
        return p;
    });
    EXPECT_EQ(L.edgeAt(6), ArcLifeEdge::StampChange);
    EXPECT_EQ(L.newLivesAfter(1), 1);
}

TEST(NetworkArcLife, AnEraseDropOrFlagRightAfterALifeBeganIsNotAnEcho) {
    // A RAIM erase after the search of an epoch whose latch freed the arc.
    const LifeLoop E = runLoop(12, [](long long e) {
        EpochPlan p;
        p.free_pre   = (e == 5);
        p.raim_erase = (e == 5);
        return p;
    });
    EXPECT_EQ(E.edgeAt(5), ArcLifeEdge::Freed);
    EXPECT_EQ(E.edgeAt(6), ArcLifeEdge::StampChange);
    EXPECT_EQ(E.newLivesAfter(1), 2);
    // A RAIM drop or flag after the search that read a re-level (a life begun at 5).  (The
    // latch's own drop and flag carry its epoch, so a RAIM drop or flag in that same epoch
    // writes the same stamp and is part of the latch's edge.)
    for (int which = 0; which < 2; ++which) {
        const LifeLoop L = runLoop(12, [which](long long e) {
            EpochPlan p;
            p.relevel_harvest = (e == 4);
            p.raim_drop       = (e == 5 && which == 0);
            p.raim_flag       = (e == 5 && which == 1);
            return p;
        });
        EXPECT_EQ(L.edgeAt(5), ArcLifeEdge::StampChange) << which;
        EXPECT_EQ(L.edgeAt(6), ArcLifeEdge::StampChange) << which;
        EXPECT_EQ(L.newLivesAfter(1), 2) << which;
    }
}

TEST(NetworkArcLife, ANewLifeRestartsTheDurabilityAndAnEchoKeepsIt) {
    ArcLifeTrack t;
    t.life_start = 2;
    ArcLifeStamp s;
    s.has_carry = true;
    t.stamp = s;
    // Unchanged: the life continues from epoch 2.
    ArcLifeStep st = arcLifeStep(&t, 9, s, false, 10);
    EXPECT_EQ(st.edge, ArcLifeEdge::None);
    EXPECT_EQ(st.track.life_start, 2);
    EXPECT_FALSE(st.slipped());
    // A drop: a new life at 10, slipped.
    ArcLifeStamp d = s;
    d.dropped_ep = 10;
    st = arcLifeStep(&t, 9, d, false, 10);
    EXPECT_EQ(st.edge, ArcLifeEdge::StampChange);
    EXPECT_TRUE(st.slipped());
    EXPECT_EQ(st.track.life_start, 10);
    EXPECT_EQ(st.change, static_cast<unsigned>(kArcLifeDroppedEp));
    // A re-level read one search after the life began: the echo, not slipped.
    t.life_start = 9;
    ArcLifeStamp r = s;
    r.relevel_s = 270.0;
    st = arcLifeStep(&t, 9, r, false, 10);
    EXPECT_EQ(st.edge, ArcLifeEdge::Echo);
    EXPECT_FALSE(st.slipped());
    EXPECT_FALSE(st.newLife());
    EXPECT_EQ(st.track.life_start, 9);
    EXPECT_EQ(st.track.stamp, r);
    // The same re-level two searches later is a new life.
    st = arcLifeStep(&t, 8, r, false, 10);
    EXPECT_EQ(st.edge, ArcLifeEdge::StampChange);
    // Freed wins over everything, and the first sighting is not slipped.
    EXPECT_EQ(arcLifeStep(&t, 9, s, true, 10).edge, ArcLifeEdge::Freed);
    const ArcLifeStep first = arcLifeStep(nullptr, 9, s, false, 10);
    EXPECT_EQ(first.edge, ArcLifeEdge::FirstSeen);
    EXPECT_FALSE(first.slipped());
    EXPECT_TRUE(first.newLife());
}

// ------------------------------------------------------------------ the pinned life

/// A stamp with the ledger fields and the flag set and every carry field at its default.
ArcLifeStamp pinnedStamp(int generation, long long run_start, long long flag_ep = -1) {
    ArcLifeStamp s;
    s.adm_generation = generation;
    s.adm_run_start  = run_start;
    s.flag_ep        = flag_ep;
    return s;
}

TEST(NetworkArcLife, APinnedLifeContinuesWhileTheLedgerFieldsAndTheFlagAreUnchanged) {
    EXPECT_TRUE(arcPinnedLifeContinues(pinnedStamp(2, 17), pinnedStamp(2, 17)));
    EXPECT_TRUE(arcPinnedLifeContinues(pinnedStamp(0, -1), pinnedStamp(0, -1)));   // never admitted, still not
    EXPECT_TRUE(arcPinnedLifeContinues(pinnedStamp(4, 30, 25), pinnedStamp(4, 30, 25)));   // flagged long ago
    EXPECT_TRUE(arcPinnedLifeContinues(ArcLifeStamp{}, ArcLifeStamp{}));
}

TEST(NetworkArcLife, TheFirstAdmissionAfterThePinContinuesItsLife) {
    // The election pinned the arc before the roster audit admitted it: (0, -1) at the pin, the
    // admitted run (generation 1, starting at the pin's epoch or later) now.
    EXPECT_TRUE(arcPinnedLifeContinues(pinnedStamp(0, -1), pinnedStamp(1, 7)));
    EXPECT_TRUE(arcPinnedLifeContinues(pinnedStamp(0, -1), pinnedStamp(1, 0)));   // a run start of epoch 0 is live
    // The admission echo holds one election later too, with the same kind of arc.
    EXPECT_TRUE(arcPinnedLifeContinues(pinnedStamp(1, 7), pinnedStamp(1, 7)));
}

TEST(NetworkArcLife, ABridgedReentryEchoContinuesTheLifeThePinBegan) {
    // The arc came back after a gap the ledger bridged: at the pin it was in the gap (generation g,
    // run start -1), now it is live again in the same generation.
    EXPECT_TRUE(arcPinnedLifeContinues(pinnedStamp(3, -1), pinnedStamp(3, 12)));
    // A generation above the pin's is still the admission of the life the pin began.
    EXPECT_TRUE(arcPinnedLifeContinues(pinnedStamp(3, -1), pinnedStamp(4, 12)));
    // A generation below it is a different history.
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(3, -1), pinnedStamp(2, 12)));
    // Still not live: nothing was admitted, but the fields changed.
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(3, -1), pinnedStamp(4, -1)));
}

TEST(NetworkArcLife, ARebirthEndsAPinnedLife) {
    // Live at the pin (generation 2, run start 5), reborn since (generation 3, run start 8).
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5), pinnedStamp(3, 8)));
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5), pinnedStamp(3, 5)));   // the generation alone
    // Gone from the ledger's live set (dead, or in a gap): the life is not the pinned one.
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5), pinnedStamp(2, -1)));
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5), pinnedStamp(3, -1)));
}

TEST(NetworkArcLife, ANewRunEndsAPinnedLife) {
    // The run start moved with the generation unchanged: the arc left and came back as a new run.
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5), pinnedStamp(2, 9)));
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5), pinnedStamp(2, 6)));
}

TEST(NetworkArcLife, AScreenFlagEndsAPinnedLifeEvenWithoutAChangeOfTheLedger) {
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5, -1), pinnedStamp(2, 5, 40)));   // flagged since
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5, 40), pinnedStamp(2, 5, 41)));   // flagged again
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(2, 5, 40), pinnedStamp(2, 5, -1)));
    // A flag also ends the life an admission echo would have continued.
    EXPECT_FALSE(arcPinnedLifeContinues(pinnedStamp(0, -1, -1), pinnedStamp(1, 7, 6)));
}

TEST(NetworkArcLife, TheCarryFieldsOfAPinnedLifeAreNotRead) {
    // A pinned arc is never harvested, so the carry it holds is a stale chord carry: its
    // appearance, prune, drop and re-level say nothing about the pinned phase.
    const auto withCarry = [](ArcLifeStamp s, bool has, long long birth, long long dropped, double relevel_s) {
        s.has_carry  = has;
        s.birth_ep   = birth;
        s.dropped_ep = dropped;
        s.relevel_s  = relevel_s;
        return s;
    };
    const ArcLifeStamp base = pinnedStamp(2, 5);
    EXPECT_TRUE(arcPinnedLifeContinues(withCarry(base, false, 0, 0, 0.0), withCarry(base, true, 12, 0, 360.0)));   // appears
    EXPECT_TRUE(arcPinnedLifeContinues(withCarry(base, true, 12, 0, 360.0), withCarry(base, false, 0, 0, 0.0)));   // pruned
    EXPECT_TRUE(arcPinnedLifeContinues(withCarry(base, true, 12, 0, 360.0), withCarry(base, true, 40, 33, 900.0)));  // erased, reborn, dropped, re-levelled
    // The echo with carry fields that differ.
    EXPECT_TRUE(arcPinnedLifeContinues(withCarry(pinnedStamp(0, -1), false, 0, 0, 0.0),
                                       withCarry(pinnedStamp(1, 7), true, 7, 0, 210.0)));
    // And a rebirth ends it however the carry looks.
    EXPECT_FALSE(arcPinnedLifeContinues(withCarry(base, true, 12, 0, 360.0), withCarry(pinnedStamp(3, 8), true, 12, 0, 360.0)));
}

}  // namespace
}  // namespace GnssProcessor
