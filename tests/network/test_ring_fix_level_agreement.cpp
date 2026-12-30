/**
 * @file test_ring_fix_level_agreement.cpp
 * @brief The level agreement of the ring fix (network.ring_fix.level_agreement): a satellite whose free links agree on one
 *        fraction of a cycle has its tie moved onto one of them by a known step.
 *
 * RingFixLevelVerdict: the rule on one satellite's links.  RingFixLevelSide: what hangs below a satellite, and which branches a
 * held link ties to the rest.  RingFixLevelClock: the standing time, a break, the hold-off.  RingFixLevelMemory: the snapshot's
 * lines.  RingFixLevelElection: the chain's election takes a move (the pin, the known step on every carried value, the branch
 * that stays, the branch that follows, the mark for receivers) or leaves the tree as it was and names the cause.
 * RingFixLevelHold: the epoch of the move before PASS B: a held link the step took off its integer is released, the old tie
 * keeps no integer.  RingFixLevelSeam: the decision seam asks once, after ten minutes.  RingFixLevelHost: it asks no station
 * that the election would refuse as a host, and passes none over that it allows; a missed move is written with its cause.
 * RingFixLevelKey: the loader.
 */
#include "common/GnssIdentity.hpp"
#include "common/GnssTypes.hpp"
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "math/TimeUtils.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixDecide.hpp"
#include "network/ar/RingFixHold.hpp"
#include "network/ar/RingFixLevelAgreement.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/AnchorHygiene.hpp"
#include "network/solve/ChainDatum.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "../support/NetworkTestRun.hpp"
#include "ConfigLoadCapture.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

const double kLam1 = nominalWavelengthOfDigitM(System::GPS, '1');
const double kLam2 = nominalWavelengthOfDigitM(System::GPS, '2');

/// @p n free links at the fraction @p f, alternating by +-@p dev, each with the sigma @p sigma.
std::vector<RingFixLevelLink> links(std::size_t n, double f, double dev = 0.0, double sigma = 0.05) {
    std::vector<RingFixLevelLink> v;
    for (std::size_t k = 0; k < n; ++k) {
        double x = f + (k % 2 == 0 ? dev : -dev);
        x -= std::round(x);
        v.push_back({static_cast<int>(k), x, 0.01, sigma, 100 + static_cast<long long>(k), 90, true});
    }
    return v;
}

ChainEdgeObs edge(int station, const std::string& sat, bool sat_is_child, const std::string& signal = "L1C") {
    ChainEdgeObs e;
    e.station = station;
    e.sat = sat;
    e.signal = signal;
    e.sat_is_child = sat_is_child;
    return e;
}

std::vector<std::string> fieldsOf(const std::string& line) {
    std::vector<std::string> f;
    std::stringstream ss(line);
    for (std::string x; std::getline(ss, x, ',');) f.push_back(x);
    return f;
}

std::shared_ptr<spdlog::logger> quiet() {
    return std::make_shared<spdlog::logger>("level_quiet", std::make_shared<spdlog::sinks::null_sink_mt>());
}

/// The chain on the pair family with the reference files' event rows.
const char* const kChainPair =
    "    \"phase_leveling\": true,\n    \"shared_carry_full_cov\": true,\n    \"carry_conditional_coupling\": true,\n"
    "    \"ambiguity_vehicle\": \"float_kf\",\n    \"phase_datum_eq34\": true,\n    \"phase_datum_eq34_receiver\": \"AAAA\",\n"
    "    \"phase_datum_eq34_family\": \"pair\",\n    \"phase_datum_eq34_carry_shift\": true,\n"
    "    \"phase_datum_eq34_event_rows\": [\"kept\", \"returning\", \"rehost\", \"root\", \"slip\", \"merge_split\"],\n";

/// The station verdict and a question that bars; @p roles: its bar takes the station's datum roles too.
std::string questionKeys(bool roles) {
    return std::string("    \"raim\": true,\n    \"raim_attribution\": true,\n    \"congruence_screen\": true,\n    \"redundancy_census_stride\": 20,\n"
                       "    \"station_verdict\": true,\n    \"station_verdict_return\": true,\n    \"station_verdict_fraction\": true,\n"
                       "    \"station_verdict_question\": \"closing\",\n    \"ring_fix\": { \"enable\": true, \"order\": \"certain\" },\n"
                       "    \"closed_loop\": { \"consume_network_products\": true },\n    \"station_verdict_question_roles\": ")
           + (roles ? "true,\n" : "false,\n");
}

using Arcs = std::vector<std::pair<int, std::string>>;

/// Five stations and the carried state of one hand-built network over two epochs.  A (the root) sees G01 and G02; B hangs
/// on G01 and carries G03; C hangs on G02; D hangs below G03 and carries G04; E hangs on G02.
struct LevelBed {
    TestSupport::LoadedConfig          loaded;
    std::unique_ptr<NetworkRunContext> ctx;
    std::vector<std::string>           names{"AAAA", "BBBB", "CCCC", "DDDD", "EEEE"};
    std::vector<NetStation>            stations;
    EpochEvents                        events;

    explicit LevelBed(const std::string& tag, const std::string& keys = "")
        : loaded(TestSupport::loadNetworkConfigCapturing("rfla_" + tag, kChainPair + keys)) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        ctx = std::make_unique<NetworkRunContext>(loaded.config, loaded.config.getNetworkConfig());
        ctx->entities.names.assign(names);
        ctx->carry.ring_fix = std::make_unique<NetworkRingFix>();
        rf().held_first = true;
        rf().rehost_keep_carry = true;
        rf().level.on = true;
        elect(first());
    }
    NetworkRingFix& rf() { return *ctx->carry.ring_fix; }
    static Arcs first() {
        return {{0, "G01"}, {0, "G02"}, {1, "G01"}, {1, "G03"}, {2, "G02"}, {4, "G02"}, {3, "G03"}, {3, "G04"}};
    }
    /// The first epoch's arcs and the chords C-G03, E-G03 and D-G01.
    static Arcs second() {
        Arcs a = first();
        a.insert(a.end(), {{2, "G03"}, {4, "G03"}, {3, "G01"}});
        return a;
    }
    void elect(const Arcs& arcs, const std::set<std::pair<int, std::string>>& freed = {}) {
        PhaseDatumCandidates cnd;
        cnd.sat_el.resize(names.size());
        cnd.usable_keys.resize(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) cnd.cover['G'][i] = 1;
        for (const auto& [i, sat] : arcs)
            for (const char* sig : {"L1C", "L2W"}) {
                const std::string amb = StateKeys::makeAmbiguityKey(sat, sig);
                cnd.sat_el[static_cast<std::size_t>(i)][sat] = 45.0;
                cnd.usable_keys[static_cast<std::size_t>(i)][amb] = StateKeys::makeSatPhaseBiasKey(sat, sig);
                cnd.union_keys[amb] = StateKeys::makeSatPhaseBiasKey(sat, sig);
            }
        stations.clear();
        stations.resize(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) stations[i].name = names[i];
        events = EpochEvents{};
        events.slip.relevel.free_ambs = freed;
        std::set<std::string> shared;
        networkElectChainDatum(*ctx, loaded.config, quiet(), stations, std::vector<bool>(names.size(), true), cnd, AnchorHygiene{},
                               {}, shared, events, 0.0);
    }
    void carry(int sta, const std::string& sat, double cyc1, double cyc2) {
        for (const auto& [sig, v] : {std::pair<const char*, double>{"L1C", cyc1 * kLam1}, {"L2W", cyc2 * kLam2}}) {
            LocalCarry lc{};
            lc.value_abs = v;
            lc.var = 1e-4;
            net::putArc(ctx->entities, std::make_tuple(sta, sat, std::string(sig)), &net::ArcState::amb) = lc;
        }
    }
    double carried(int sta, const std::string& sat, const char* sig = "L1C") {
        const LocalCarry* lc = net::getArc(ctx->entities.arcs, std::make_tuple(sta, sat, std::string(sig)), &net::ArcState::amb);
        return lc == nullptr ? std::nan("") : lc->value_abs / (std::string(sig) == "L1C" ? kLam1 : kLam2);
    }
    void phaseBias(const std::string& sat, const char* sig, double v) {
        CarryPrior p;
        p.kind = SharedParamKind::PhaseBias;
        p.sat = sat;
        p.signal = sig;
        p.value = v;
        p.var = 1e-6;
        ctx->carry.prev_carry.push_back(p);
    }
    double phaseBiasOf(const std::string& sat, const char* sig) {
        for (const CarryPrior& p : ctx->carry.prev_carry)
            if (p.kind == SharedParamKind::PhaseBias && p.sat == sat && p.signal == sig) return p.value;
        return std::nan("");
    }
    void hold(int sta, const std::string& sat, long long n1, long long n2) {
        RingFixLink& L = rf().links[RingFixLinkId{sta, sat, "L1C", "L2W"}];
        L.lambda1 = kLam1;
        L.lambda2 = kLam2;
        L.held = true;
        L.n1 = n1;
        L.n2 = n2;
        carry(sta, sat, static_cast<double>(n1), static_cast<double>(n2));
    }
    /// The carried state of the second epoch and the move of G03 onto C, whose floats stand 0.30 cycle off (5, -7).
    void prepare(const std::set<int>& unseat) {
        carry(2, "G03", 5.30, -6.70);
        carry(4, "G03", 9.28, 2.33);
        carry(3, "G01", 3.0, 2.0);
        for (const char* sig : {"L1C", "L2W"})
            for (const char* sat : {"G01", "G03", "G04"}) phaseBias(sat, sig, 1.0);
        RingFixLevelMove m;
        m.family = "G:L1C/L2W";
        m.sig1 = "L1C";
        m.sig2 = "L2W";
        m.station = 2;
        m.n1 = 5;
        m.n2 = -7;
        m.common_if = 0.30;
        m.unseat = unseat;
        rf().level.moves["G03"] = m;
    }
    const ChainEdgeObs* edgeOf(int sta, const std::string& sat, const char* sig = "L1C") const {
        for (const ChainEdgeObs& e : events.phase_datum.chain->edges)
            if (e.station == sta && e.sat == sat && e.signal == sig) return &e;
        return nullptr;
    }
};

}  // namespace

// ---- The rule on one satellite ----

TEST(RingFixLevelVerdict, FreeLinksThatAgreeOffTheIntegersAskForTheNearestLink) {
    // E30 at S05 on the simulator, 01:00: fourteen free links at 0.294 cycle, spread 0.046, sigma 0.070, one held link.
    std::vector<RingFixLevelLink> v = links(14, 0.294, 0.046, 0.070);
    v[5].frac_if = 0.290;
    const RingFixLevelVerdict r = ringFixLevelVerdict(v, 1);
    EXPECT_EQ(r.cause, RingFixLevelCause::Agree);
    EXPECT_EQ(r.host, 5);
    EXPECT_NEAR(r.common_if, 0.294, 0.005);
    EXPECT_LT(r.spread_if, 0.05);
    EXPECT_EQ(r.n_free, 14u);
    EXPECT_EQ(r.n_held, 1u);
}

TEST(RingFixLevelVerdict, BothSidesOfHalfACycleAreOneFraction) {
    const RingFixLevelVerdict r = ringFixLevelVerdict(links(8, 0.49, 0.03), 0);   // +0.46 and -0.48
    EXPECT_EQ(r.cause, RingFixLevelCause::Agree);
    EXPECT_NEAR(std::abs(r.common_if), 0.49, 0.005);
}

TEST(RingFixLevelVerdict, TooFewLinksOrTooFewBesideTheHeldOnesAskForNothing) {
    EXPECT_EQ(ringFixLevelVerdict(links(4, 0.3), 0).cause, RingFixLevelCause::Few);
    EXPECT_EQ(ringFixLevelVerdict(links(5, 0.3), 0).cause, RingFixLevelCause::Agree);
    EXPECT_EQ(ringFixLevelVerdict(links(5, 0.3), 1).cause, RingFixLevelCause::Agree);
    EXPECT_EQ(ringFixLevelVerdict(links(5, 0.3), 2).cause, RingFixLevelCause::Few);    // 5 beside 2
    EXPECT_EQ(ringFixLevelVerdict(links(6, 0.3), 2).cause, RingFixLevelCause::Agree);
}

TEST(RingFixLevelVerdict, DisagreementAConvergingLevelAndAWideLaneOffAreLeftAlone) {
    EXPECT_EQ(ringFixLevelVerdict(links(8, 0.3, 0.12), 0).cause, RingFixLevelCause::Spread);
    EXPECT_EQ(ringFixLevelVerdict(links(8, 0.14), 0).cause, RingFixLevelCause::Small);               // within the bound
    EXPECT_EQ(ringFixLevelVerdict(links(8, 0.30, 0.0, 0.11), 0).cause, RingFixLevelCause::Small);    // under three sigmas
    std::vector<RingFixLevelLink> wl = links(8, 0.3);
    for (RingFixLevelLink& l : wl) l.frac_wl = 0.30;
    EXPECT_EQ(ringFixLevelVerdict(wl, 0).cause, RingFixLevelCause::WideLane);
    for (RingFixLevelLink& l : wl) l.frac_wl = -0.18;   // G04 on 2026 day 146
    EXPECT_EQ(ringFixLevelVerdict(wl, 0).cause, RingFixLevelCause::Agree);
}

TEST(RingFixLevelVerdict, TheHostIsAmongTheBetterHalfAndMayHost) {
    std::vector<RingFixLevelLink> v = links(6, 0.30);
    for (std::size_t k = 0; k < v.size(); ++k) v[k].frac_if = 0.30 + 0.01 * static_cast<double>(k);   // the mean is 0.325
    v[2].sigma_if = 0.09;    // nearest to the mean (0.32), above the median sigma
    v[3].may_host = false;   // the other nearest one (0.33), at a barred station
    v[4].frac_if = 0.345;    // so that 0.31 is nearer than it
    EXPECT_EQ(ringFixLevelVerdict(v, 0).host, 1);
    v[4].frac_if = 0.34;     // 0.31 and 0.34 equally near the mean (0.325), but for rounding: the lower index
    EXPECT_EQ(ringFixLevelVerdict(v, 0).host, 1);
    for (RingFixLevelLink& l : v) l.may_host = false;
    const RingFixLevelVerdict none = ringFixLevelVerdict(v, 0);
    EXPECT_EQ(none.cause, RingFixLevelCause::NoHost);
    EXPECT_EQ(none.host, -1);
}

// ---- What hangs below a satellite ----

TEST(RingFixLevelSide, TheBranchesBelowASatelliteAndTheHeldLinksThatTieThem) {
    // G01 - 1 - G03; below G03 the stations 3 (which carries G04, and G04 the station 5) and 6.
    const std::vector<ChainEdgeObs> edges{edge(1, "G01", false), edge(1, "G03", true), edge(3, "G03", false), edge(6, "G03", false),
                                          edge(3, "G04", true),  edge(5, "G04", false), edge(3, "G04", true, "L2W")};
    const RingFixLevelSide s = ringFixLevelSideOf(edges, "G03", "L1C");
    EXPECT_EQ(s.station_branch, (std::map<int, int>{{3, 3}, {5, 3}, {6, 6}}));
    EXPECT_EQ(s.sat_branch, (std::map<std::string, int>{{"G04", 3}}));
    EXPECT_TRUE(ringFixLevelUnseat(s, "G03", {}).empty());
    EXPECT_TRUE(ringFixLevelUnseat(s, "G03", {{1, "G03"}, {7, "G01"}, {5, "G03"}}).empty());   // on the satellite, or outside
    EXPECT_EQ(ringFixLevelUnseat(s, "G03", {{5, "G01"}}), (std::set<int>{3}));                 // a station deep in the branch
    EXPECT_EQ(ringFixLevelUnseat(s, "G03", {{8, "G04"}}), (std::set<int>{3}));                 // a satellite of the branch
    EXPECT_TRUE(ringFixLevelUnseat(s, "G03", {{6, "G04"}}).empty());                           // between two branches: both follow
    EXPECT_EQ(ringFixLevelUnseat(s, "G03", {{6, "G04"}, {5, "G01"}}), (std::set<int>{3, 6}));  // ... unless one of them is tied
}

// ---- The clock ----

TEST(RingFixLevelClock, AsksAfterTenMinutesOnceAndABreakBeginsAgain) {
    RingFixLevelAgreement s;
    const std::pair<std::string, std::string> key{"E:L1C/L5Q", "E30"};
    bool began = false, ended = false;
    double t = 1000.0;
    EXPECT_FALSE(ringFixLevelClock(s, key, true, t, began, ended));
    EXPECT_TRUE(began);
    for (int k = 0; k < 10; ++k) EXPECT_FALSE(ringFixLevelClock(s, key, true, t += 30.0, began, ended));
    EXPECT_FALSE(ringFixLevelClock(s, key, false, t += 30.0, began, ended));   // a break after five minutes
    EXPECT_TRUE(ended);
    EXPECT_TRUE(s.agree_s.empty());
    const double t0 = t += 30.0;
    int asked = 0;
    for (; t < t0 + 7200.0; t += 30.0)
        if (ringFixLevelClock(s, key, true, t, began, ended)) {
            EXPECT_EQ(t - t0, asked == 0 ? kRingFixLevelStandS : kRingFixLevelStandS + kRingFixLevelHoldoffS);
            ++asked;
        }
    EXPECT_EQ(asked, 2);
    EXPECT_GT(s.counters.held_off, 0);
}

TEST(RingFixLevelClock, ALastingCauseIsAskedForOnceInTenMinutesAndNotAtEveryEpoch) {
    RingFixLevelAgreement s;
    RingFixLevelMove m;
    m.family = "E:L1C/L5Q";
    const std::pair<std::string, std::string> key{m.family, "E30"};
    bool began = false, ended = false;
    std::vector<double> asked;
    for (double t = 0.0; t < kRingFixLevelHoldoffS; t += 30.0)
        if (ringFixLevelClock(s, key, true, t, began, ended)) {
            asked.push_back(t);
            ringFixLevelGiveBack(s, m, "E30");   // turned down every time
        }
    ASSERT_EQ(asked.size(), 8u);   // in the ninety minutes that one missed move used to cost
    for (std::size_t k = 1; k < asked.size(); ++k) EXPECT_EQ(asked[k] - asked[k - 1], kRingFixLevelStandS + 30.0);
    EXPECT_EQ(s.counters.held_off, 0);
    EXPECT_EQ(s.counters.given_back, 8);
}

TEST(RingFixLevelClock, ATimeWithoutAReadingBreaksTheAgreement) {
    RingFixLevelAgreement s;
    const std::pair<std::string, std::string> key{"E:L1C/L5Q", "E30"};
    bool began = false, ended = false;
    ringFixLevelClock(s, key, true, 0.0, began, ended);
    EXPECT_FALSE(ringFixLevelClock(s, key, true, 60.0, began, ended));    // one withheld epoch does not break it
    EXPECT_FALSE(began);
    EXPECT_FALSE(ringFixLevelClock(s, key, true, 700.0, began, ended));   // more than two minutes do
    EXPECT_TRUE(began && ended);
    EXPECT_EQ(s.agree_s.at(key).first, 700.0);
}

// ---- The snapshot's lines ----

TEST(RingFixLevelMemory, TheClocksAndARequestRoundTripAndARunWithoutTheRuleDropsThem) {
    NetworkRingFix a;
    a.level.on = true;
    a.level.agree_s[{"E:L1C/L5Q", "E30"}] = {1399167000.25, 1399167570.0};
    a.level.last_move_s[{"G:L1C/L2W", "G04"}] = 1399160000.0;
    RingFixLevelMove m;
    m.family = "E:L1C/L5Q";
    m.sig1 = "L1C";
    m.sig2 = "L5Q";
    m.station = 17;
    m.n1 = 109;
    m.n2 = -142;
    m.common_if = 0.28700000000000003;
    m.unseat = {3, 38};
    a.level.moves["E30"] = m;
    std::ostringstream os, os2;
    ringFixWriteMemory(a, os);
    NetworkRingFix b, off;
    b.level.on = true;
    std::istringstream in(os.str());
    int n = 0;
    for (std::string line; std::getline(in, line);) {
        EXPECT_TRUE(ringFixReadMemoryLine(b, fieldsOf(line))) << line;
        EXPECT_TRUE(ringFixReadMemoryLine(off, fieldsOf(line))) << line;
        n += line.rfind("RA", 0) == 0 ? 1 : 0;
    }
    EXPECT_EQ(n, 5);
    ringFixWriteMemory(b, os2);
    EXPECT_EQ(os.str(), os2.str());
    EXPECT_EQ(b.level.moves.at("E30").unseat, m.unseat);
    EXPECT_TRUE(off.level.agree_s.empty() && off.level.last_move_s.empty() && off.level.moves.empty());
    std::ostringstream none;
    ringFixWriteLevelMemory(NetworkRingFix{}.level, none);
    EXPECT_TRUE(none.str().empty());
    EXPECT_FALSE(ringFixReadMemoryLine(b, fieldsOf("RAL,E:L1C/L5Q,E30,x")));
}

// ---- The election ----

TEST(RingFixLevelElection, TheSatelliteHangsOnTheChosenLinkAndEveryCarriedValueTakesTheKnownStep) {
    LevelBed bed("move");
    ASSERT_NE(bed.edgeOf(1, "G03"), nullptr);   // before: G03 hangs on B, and D below G03
    ASSERT_NE(bed.edgeOf(3, "G03"), nullptr);
    bed.prepare({3});
    bed.hold(3, "G01", 3, 2);                   // a held link ties D to the rest
    bed.elect(LevelBed::second());
    for (const char* sig : {"L1C", "L2W"}) {
        const double lam = std::string(sig) == "L1C" ? kLam1 : kLam2;
        const ChainEdgeObs* e = bed.edgeOf(2, "G03", sig);
        ASSERT_NE(e, nullptr) << sig;
        EXPECT_TRUE(e->sat_is_child && e->known && e->row_armed) << sig;
        EXPECT_NEAR(e->target_m / lam, std::string(sig) == "L1C" ? 5.0 : -7.0, 1e-9) << sig;
        EXPECT_EQ(bed.edgeOf(1, "G03", sig), nullptr) << sig;        // the old tie is a chord
        EXPECT_EQ(bed.edgeOf(3, "G03", sig), nullptr) << sig;        // D gave up its edge to G03 ...
        const ChainEdgeObs* d = bed.edgeOf(3, "G01", sig);
        ASSERT_NE(d, nullptr) << sig;                                // ... and hangs on its held link,
        EXPECT_TRUE(d->known) << sig;
        EXPECT_NEAR(d->pinmove_m, 0.0, 1e-12) << sig;                // where nothing steps
        EXPECT_NEAR(bed.phaseBiasOf("G03", sig), 1.0 + 0.30 * lam, 1e-9) << sig;
        EXPECT_EQ(bed.phaseBiasOf("G01", sig), 1.0) << sig;
        EXPECT_EQ(bed.phaseBiasOf("G04", sig), 1.0) << sig;          // carried by D, which stayed
    }
    EXPECT_NEAR(bed.carried(2, "G03"), 5.0, 1e-9);
    EXPECT_NEAR(bed.carried(4, "G03"), 8.98, 1e-9);                  // a free link: 0.28 off before, 0.02 after
    EXPECT_NEAR(bed.carried(4, "G03", "L2W"), 2.03, 1e-9);
    EXPECT_NEAR(bed.carried(3, "G01"), 3.0, 1e-9);
    EXPECT_TRUE(bed.events.phase_datum.eq34_reref.empty());          // nothing is re-referenced, nothing erased
    const RingFixLevelAgreement& L = bed.rf().level;
    EXPECT_TRUE(L.moves.empty());
    ASSERT_EQ(L.outcomes.size(), 2u);
    EXPECT_TRUE(L.movedNow("G03", "L1C") && L.movedNow("G03", "L2W"));
    EXPECT_EQ(L.counters.applied, 2);
    EXPECT_EQ(L.counters.unseated, 1);
    // The mark for receivers, on the moved satellite alone.
    EXPECT_EQ(bed.ctx->carry.chain_release_keys, (std::set<std::pair<std::string, std::string>>{{"G03", "L1C"}, {"G03", "L2W"}}));
    // The next election is an ordinary one: the new tie is kept and nothing moves again.
    bed.ctx->carry.chain_release_keys.clear();
    bed.elect(LevelBed::second());
    ASSERT_NE(bed.edgeOf(2, "G03"), nullptr);
    EXPECT_NEAR(bed.phaseBiasOf("G03", "L1C"), 1.0 + 0.30 * kLam1, 1e-9);
    EXPECT_TRUE(L.outcomes.empty());
    EXPECT_TRUE(bed.ctx->carry.chain_release_keys.empty());
}

TEST(RingFixLevelElection, ABranchWithoutAHeldLinkFollowsItsSatellite) {
    LevelBed bed("follow");
    bed.prepare({});
    bed.elect(LevelBed::second());
    ASSERT_NE(bed.edgeOf(2, "G03"), nullptr);
    ASSERT_NE(bed.edgeOf(3, "G03"), nullptr);                        // D still hangs below G03
    EXPECT_NEAR(bed.phaseBiasOf("G03", "L1C"), 1.0 + 0.30 * kLam1, 1e-9);
    EXPECT_NEAR(bed.phaseBiasOf("G04", "L1C"), 1.0 + 0.30 * kLam1, 1e-9);   // and carried G04 along
    EXPECT_NEAR(bed.carried(3, "G01"), 3.30, 1e-9);                  // its float to the outside takes D's step, 0.30 back
    EXPECT_EQ(bed.ctx->carry.chain_release_keys.size(), 4u);         // G03 and G04, both bands
}

TEST(RingFixLevelElection, AMoveThatCannotBeTakenLeavesTheTreeAndNamesItsCause) {
    const auto expectMissed = [](LevelBed& bed, const std::string& cause) {
        EXPECT_NE(bed.edgeOf(1, "G03"), nullptr) << cause;
        EXPECT_NE(bed.edgeOf(3, "G03"), nullptr) << cause;
        EXPECT_EQ(bed.phaseBiasOf("G03", "L1C"), 1.0) << cause;
        const RingFixLevelAgreement& L = bed.rf().level;
        ASSERT_EQ(L.outcomes.size(), 2u) << cause;
        EXPECT_FALSE(L.outcomes[0].applied) << cause;
        EXPECT_EQ(L.outcomes[0].cause, cause);
        EXPECT_EQ(L.counters.missed, 2) << cause;
        EXPECT_TRUE(L.moves.empty()) << cause;
        EXPECT_TRUE(bed.ctx->carry.chain_release_keys.empty()) << cause;
    };
    LevelBed absent("absent");
    absent.prepare({3});
    absent.elect(LevelBed::first());   // the chosen link is not seen this epoch
    expectMissed(absent, "no_arc");
    LevelBed freed("freed");
    freed.prepare({3});
    freed.elect(LevelBed::second(), {{2, StateKeys::makeAmbiguityKey("G03", "L2W")}});   // slipped on one band
    expectMissed(freed, "slipped");   // the slip row reads the latch as a slip
    LevelBed cold("cold");
    cold.prepare({3});
    net::dropArc(cold.ctx->entities.arcs, std::make_tuple(2, std::string("G03"), std::string("L2W")), &net::ArcState::amb);
    cold.elect(LevelBed::second());
    expectMissed(cold, "no_carry");
}

TEST(RingFixLevelElection, ARequestThatMovedNothingGivesTheHoldOffBackAndAMoveKeepsIt) {
    const std::pair<std::string, std::string> key{"G:L1C/L2W", "G03"}, other{"G:L1C/L2W", "G04"};
    LevelBed missed("given_back");
    missed.prepare({3});
    missed.rf().level.last_move_s = {{key, 1000.0}, {other, 1000.0}};
    missed.elect(LevelBed::first());   // no_arc
    EXPECT_EQ(missed.rf().level.last_move_s.count(key), 0u);
    EXPECT_EQ(missed.rf().level.last_move_s.count(other), 1u);
    EXPECT_EQ(missed.rf().level.counters.given_back, 1);
    LevelBed moved("kept");
    moved.prepare({3});
    moved.rf().level.last_move_s = {{key, 1000.0}};
    moved.elect(LevelBed::second());
    ASSERT_TRUE(moved.rf().level.movedNow("G03", "L1C"));
    EXPECT_EQ(moved.rf().level.last_move_s.count(key), 1u);
    EXPECT_EQ(moved.rf().level.counters.given_back, 0);
}

TEST(RingFixLevelElection, WithTheRuleOffARequestIsNotRead) {
    LevelBed bed("off");
    bed.prepare({3});
    bed.rf().level.on = false;
    bed.elect(LevelBed::second());
    EXPECT_NE(bed.edgeOf(1, "G03"), nullptr);
    EXPECT_EQ(bed.phaseBiasOf("G03", "L1C"), 1.0);
    EXPECT_EQ(bed.rf().level.moves.size(), 1u);
    EXPECT_TRUE(bed.rf().level.outcomes.empty());
}

// ---- The epoch of the move, before PASS B ----

namespace {

/// A run with the ring fix, five stations and one epoch whose chain record says that G03 stepped by 0.30 cycle.
struct LevelHoldRun {
    TestSupport::LoadedConfig       loaded;
    std::unique_ptr<NetworkTestRun> fx;
    NetworkEpoch*                   ep{nullptr};
    double                          now_s{0.0};

    /// @p trace_dir: the event table is opened there; empty: no table is.
    explicit LevelHoldRun(const std::string& tag, const std::string& keys = "", const std::filesystem::path& trace_dir = {})
        : loaded(TestSupport::loadNetworkConfigCapturing("rflh_" + tag, kChainPair + keys)) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        fx = std::make_unique<NetworkTestRun>(loaded.config, quiet(), trace_dir);
        if (!trace_dir.empty())
            fx->traces().openAll(loaded.config, loaded.config.getNetworkConfig(), loaded.config.getGlobalVtecShConfig(),
                                 /*sh_model=*/nullptr, /*cl_trace_armed=*/false, quiet());
        fx->setup().stations.resize(5);
        for (std::size_t i = 0; i < 5; ++i) fx->setup().stations[i].name = std::string(4, static_cast<char>('A' + i)) + "00SIM";
        fx->ctx().carry.ring_fix = std::make_unique<NetworkRingFix>();
        rf().level.on = true;
        epoch(259230.0);
    }
    NetworkRingFix& rf() { return *fx->ctx().carry.ring_fix; }
    void epoch(double tow) {
        ep = &fx->newEpoch(GnssTime{2313, tow});
        now_s = TimeUtils::continuousGpsSeconds(ep->se.time);
        ep->clock = EpochClock{30.0, now_s, true};
        ep->events.phase_datum.chain = std::make_shared<ChainEpochObs>();
        ep->events.phase_datum.chain->armed = true;
    }
    RingFixLink& hold(int sta, const std::string& sat, long long n1, long long n2) {
        RingFixLink& L = rf().links[RingFixLinkId{sta, sat, "L1C", "L2W"}];
        L.lambda1 = kLam1;
        L.lambda2 = kLam2;
        L.held = true;
        L.n1 = n1;
        L.n2 = n2;
        L.decided_s = now_s - 3000.0;
        for (const char* sig : {"L1C", "L2W"}) {
            LocalCarry lc{};
            lc.value_abs = 1.0;
            lc.var = 1e-8;
            lc.var_first = lc.var_birth = 9.0;
            net::putArc(fx->ctx().entities, std::make_tuple(sta, sat, std::string(sig)), &net::ArcState::amb) = lc;
        }
        return L;
    }
    double varOf(int sta, const std::string& sat) {
        return net::getArc(fx->ctx().entities.arcs, std::make_tuple(sta, sat, std::string("L1C")), &net::ArcState::amb)->var;
    }
    /// G03 moved from station 1 to station 2 in both bands, by 0.30 cycle; station 3 below it took the step with it.
    void moved() {
        ChainEpochObs& o = *ep->events.phase_datum.chain;
        for (const auto& [sig, lam] : {std::pair<const char*, double>{"L1C", kLam1}, {"L2W", kLam2}}) {
            o.shift_sat[{"G03", sig}] = 0.30 * lam;
            o.shift_rpb[{3, StateKeys::makeReceiverPhaseBiasKey(systemName(System::GPS), sig)}] = -0.30 * lam;
            o.edges.push_back(edge(2, "G03", true, sig));
            o.edges.push_back(edge(3, "G03", false, sig));
            rf().level.outcomes.push_back({"G:L1C/L2W", "G03", sig, 2, true, 0.30 * lam, ""});
        }
    }
};

}  // namespace

TEST(RingFixLevelHold, AHeldLinkTheStepTookOffItsIntegerIsReleasedAndTheOthersStand) {
    LevelHoldRun r("release");
    r.hold(4, "G03", 9, 2);    // on the moved satellite, from outside: off by 0.30
    r.hold(3, "G03", 1, 1);    // from a station that took the same step: stands
    r.hold(4, "G01", 3, 2);    // another satellite: stands
    r.moved();
    networkRingFixHoldLevelMoves(r.fx->run(), *r.ep);
    EXPECT_FALSE(r.rf().links.at(RingFixLinkId{4, "G03", "L1C", "L2W"}).held);
    EXPECT_TRUE(r.rf().links.at(RingFixLinkId{3, "G03", "L1C", "L2W"}).held);
    EXPECT_TRUE(r.rf().links.at(RingFixLinkId{4, "G01", "L1C", "L2W"}).held);
    EXPECT_GE(r.varOf(4, "G03"), kRingFixReleaseFloorM2);   // its float is open: the integer is decided anew
    EXPECT_LT(r.varOf(4, "G01"), 1e-6);
    EXPECT_EQ(r.rf().level.counters.released, 1);
}

TEST(RingFixLevelHold, WithoutAMoveNothingIsReleased) {
    LevelHoldRun r("nomove");
    r.hold(4, "G03", 9, 2);
    r.moved();
    r.rf().level.outcomes.clear();   // the same steps, by another row
    networkRingFixHoldLevelMoves(r.fx->run(), *r.ep);
    EXPECT_TRUE(r.rf().links.at(RingFixLinkId{4, "G03", "L1C", "L2W"}).held);
}

TEST(RingFixLevelHold, TheOldTieKeepsNoInteger) {
    for (const bool moved : {false, true}) {
        LevelHoldRun r(moved ? "tie_moved" : "tie_kept");
        r.hold(1, "G03", 0, 0).held = false;   // station 1 carried G03 at the pins (0, 0) until this election
        r.rf().prev_targets[{1, "G03", "L1C"}] = 0.0;
        r.rf().prev_targets[{1, "G03", "L2W"}] = 0.0;
        r.moved();
        if (!moved) r.rf().level.outcomes.clear();
        ChainEpochObs& o = *r.ep->events.phase_datum.chain;
        for (const char* sig : {"L1C", "L2W"}) {
            ChainChordCycle c;
            c.station = 1;
            c.sat = "G03";
            c.signal = sig;
            o.chords.push_back(c);
        }
        const RingFixChainFacts facts = ringFixChainFacts(&o);
        networkRingFixHoldInherit(r.fx->run(), *r.ep, facts, {}, {});
        EXPECT_EQ(r.rf().level.counters.not_inherited, moved ? 1 : 0);
        if (moved) EXPECT_FALSE(r.rf().links.at(RingFixLinkId{1, "G03", "L1C", "L2W"}).held);
        if (moved) EXPECT_GE(r.varOf(1, "G03"), kRingFixReleaseFloorM2);
    }
}

// ---- The decision seam ----

TEST(RingFixLevelSeam, AsksOnceAfterTenMinutesOfAgreementAndNamesTheBranchThatStays) {
    LevelHoldRun r("seam");
    r.rf().pairs = {{"G", "L1C", "L2W"}};
    r.fx->setup().stations.resize(12);
    for (std::size_t i = 5; i < 12; ++i) r.fx->setup().stations[i].name = std::string(4, static_cast<char>('A' + i)) + "00SIM";
    r.hold(3, "G01", 3, 2);   // station 3 hangs below G03 and is tied by this link
    int asked_at = -1;
    for (int k = 0; k <= 24; ++k) {
        r.epoch(259230.0 + 30.0 * k);
        for (const char* sig : {"L1C", "L2W"}) {
            r.ep->events.phase_datum.chain->edges.push_back(edge(1, "G03", true, sig));
            r.ep->events.phase_datum.chain->edges.push_back(edge(3, "G03", false, sig));
        }
        RingFixDecideReadings readings;
        for (int s : {3, 5, 6, 7, 8, 9, 10}) {   // six free links at +0.30, and one at another fraction from below G03
            RingFixDecideObs o;
            o.id = RingFixLinkId{s, "G03", "L1C", "L2W"};
            o.have_float = true;
            o.f1 = 5.0 + s;
            o.f2 = -7.0;
            RingFixGate g;
            g.valid = true;
            g.wl = 12 + s;
            g.n1 = 5 + s;
            g.n_if = static_cast<double>(g.n1) + (s == 3 ? -0.4 : 0.30 + 0.001 * (s - 7));
            g.sigma_if = 0.05;
            r.rf().links[o.id];
            readings.gate_of[o.id] = g;
            readings.links.push_back(o);
        }
        networkRingFixLevelAgreement(r.fx->run(), *r.ep, readings);
        if (!r.rf().level.moves.empty() && asked_at < 0) {
            asked_at = k;
            const RingFixLevelMove& m = r.rf().level.moves.at("G03");
            EXPECT_EQ(m.station, 7);   // 0.300, nearest the common fraction of the six (0.3005)
            EXPECT_EQ(m.n1, 12);
            EXPECT_EQ(m.n2, -7);
            EXPECT_NEAR(m.common_if, 0.3005, 1e-6);
            EXPECT_EQ(m.unseat, (std::set<int>{3}));
        }
        r.rf().level.moves.clear();   // the election takes them
    }
    EXPECT_EQ(asked_at, 20);   // ten minutes
    EXPECT_EQ(r.rf().level.counters.requested, 1);
    EXPECT_EQ(r.rf().level.counters.moves_of.at("G03"), 1);
}

// ---- The host: what the seam asks for and what the election allows ----

namespace {

using VerdictState = net::StationVerdictState;

/// A station's record, and whether it may host a GPS and a Galileo satellite where a question's bar takes the datum roles.
struct HostCase {
    const char*  what;
    VerdictState state;
    double       barred_s;
    double       easing_s;
    const char*  bar_of;
    bool         hosts_gps;
    bool         hosts_galileo;
};
const HostCase kHostCases[] = {
    {"no question", VerdictState::In, -1.0, -1.0, "", true, true},
    {"barred for GPS alone", VerdictState::In, 1.0, -1.0, "G", false, true},
    {"barred for Galileo alone", VerdictState::In, 1.0, -1.0, "E", true, false},
    {"barred", VerdictState::In, 1.0, -1.0, "", false, false},
    {"easing for GPS alone", VerdictState::In, -1.0, 1.0, "G", false, true},
    {"easing for Galileo alone", VerdictState::In, -1.0, 1.0, "E", true, false},
    {"easing", VerdictState::In, -1.0, 1.0, "", false, false},
    {"suspect", VerdictState::Suspect, -1.0, -1.0, "", false, false},
    {"out", VerdictState::Out, -1.0, -1.0, "", false, false},
};

void setVerdict(NetworkRunContext& ctx, int station, const HostCase& c) {
    net::StationVerdictRecord& v = net::put(ctx.entities.stations, StationId{station}, &net::StationState::verdict);
    v.state = c.state;
    v.ask.barred_s = c.barred_s;
    v.ask.easing_s = c.easing_s;
    v.ask.bar_of = c.bar_of;
}

/// The host the seam asks for: six free links (stations 5 to 10) of a satellite that hangs on station 1 agree for ten
/// minutes, and station 7's is the nearest to their common fraction.  @p c is station 7's record.
int hostAskedFor(const HostCase& c, bool roles, const std::string& ck) {
    const std::string sat = ck + "03", s2 = ck == "G" ? "L2W" : "L5Q";
    LevelHoldRun r("host", questionKeys(roles));
    r.rf().pairs = {{ck, "L1C", s2}};
    r.fx->setup().stations.resize(12);
    for (std::size_t i = 5; i < 12; ++i) r.fx->setup().stations[i].name = std::string(4, static_cast<char>('A' + i)) + "00SIM";
    setVerdict(r.fx->ctx(), 7, c);
    for (int k = 0; k <= 20; ++k) {
        r.epoch(259230.0 + 30.0 * k);
        for (const std::string& sig : {std::string("L1C"), s2})
            r.ep->events.phase_datum.chain->edges.push_back(edge(1, sat, true, sig));
        RingFixDecideReadings readings;
        for (int s = 5; s <= 10; ++s) {
            RingFixDecideObs o;
            o.id = RingFixLinkId{s, sat, "L1C", s2};
            o.have_float = true;
            o.f1 = 5.0 + s;
            o.f2 = -7.0;
            RingFixGate g;
            g.valid = true;
            g.wl = 12 + s;
            g.n1 = 5 + s;
            g.n_if = static_cast<double>(g.n1) + 0.30 + 0.001 * (s - 7);
            g.sigma_if = 0.05;
            r.rf().links[o.id];
            readings.gate_of[o.id] = g;
            readings.links.push_back(o);
        }
        networkRingFixLevelAgreement(r.fx->run(), *r.ep, readings);
        if (!r.rf().level.moves.empty()) return r.rf().level.moves.begin()->second.station;
    }
    return -1;
}

/// The rows of @p dir's event table that hold every one of @p parts.
int eventRows(const std::filesystem::path& dir, const std::vector<std::string>& parts) {
    std::ifstream f(dir / "network_events.csv");
    int n = 0;
    for (std::string line; std::getline(f, line);) {
        bool all = true;
        for (const std::string& p : parts) all = all && line.find(p) != std::string::npos;
        n += all ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST(RingFixLevelHost, AStationBarredForGpsAloneIsAskedAsHostOfAGalileoSatellite) {
    const HostCase& c = kHostCases[1];
    EXPECT_EQ(hostAskedFor(c, true, "E"), 7);
    EXPECT_EQ(hostAskedFor(c, true, "G"), 8);   // the next nearest
}

TEST(RingFixLevelHost, AStationWhoseBarIsEasingIsNotAskedForSinceTheElectionRefusesIt) {
    const HostCase& c = kHostCases[6];
    EXPECT_EQ(hostAskedFor(c, true, "G"), 8);
    EXPECT_EQ(hostAskedFor(c, true, "E"), 8);
    // Asked for all the same, the move is missed: the tree stays and the cause is named.
    LevelBed bed("easing", questionKeys(true));
    bed.prepare({3});
    setVerdict(*bed.ctx, 2, c);
    bed.elect(LevelBed::second());
    EXPECT_NE(bed.edgeOf(1, "G03"), nullptr);
    EXPECT_EQ(bed.phaseBiasOf("G03", "L1C"), 1.0);
    const RingFixLevelAgreement& L = bed.rf().level;
    ASSERT_EQ(L.outcomes.size(), 2u);
    EXPECT_FALSE(L.outcomes[0].applied || L.outcomes[1].applied);
    EXPECT_EQ(L.outcomes[0].cause, "station_barred");
    EXPECT_EQ(L.counters.missed, 2);
}

TEST(RingFixLevelHost, TheSeamAsksWhatTheElectionAsks) {
    for (const bool roles : {true, false})
        for (const HostCase& c : kHostCases) {
            SCOPED_TRACE(std::string(c.what) + (roles ? ", the datum roles given up" : ", the datum roles kept"));
            // A bar that leaves the datum roles bars no host: the verdict's own states alone do.
            const bool gps = roles ? c.hosts_gps : c.state == VerdictState::In;
            const bool galileo = roles ? c.hosts_galileo : c.state == VerdictState::In;
            EXPECT_EQ(hostAskedFor(c, roles, "G"), gps ? 7 : 8);
            EXPECT_EQ(hostAskedFor(c, roles, "E"), galileo ? 7 : 8);
            LevelBed bed("table", questionKeys(roles));
            bed.prepare({3});
            setVerdict(*bed.ctx, 2, c);
            bed.elect(LevelBed::second());
            const std::vector<RingFixLevelOutcome>& out = bed.rf().level.outcomes;
            ASSERT_EQ(out.size(), 2u);
            EXPECT_EQ(out[0].applied, gps);
            EXPECT_EQ(out[0].cause, gps ? "" : "station_barred");
        }
}

TEST(RingFixLevelHost, AMissedMoveIsWrittenWithItsCause) {
    const std::filesystem::path dir = gnss_test::tempDir() / "rfl_missed";
    std::filesystem::create_directories(dir);
    {
        LevelHoldRun r("missed", "    \"trace_events\": true,\n", dir);
        for (const char* sig : {"L1C", "L2W"}) r.rf().level.outcomes.push_back({"G:L1C/L2W", "G03", sig, 2, false, 0.0, "station_barred"});
        networkRingFixHoldLevelMoves(r.fx->run(), *r.ep);
        RingFixLevelMove m;   // asked for, and its family was not elected
        m.family = "G:L1C/L2W";
        m.sig1 = "L1C";
        m.sig2 = "L2W";
        m.station = 4;
        r.rf().level.moves["G05"] = m;
        r.rf().level.last_move_s[{m.family, "G05"}] = 259200.0;
        networkRingFixLevelAgreement(r.fx->run(), *r.ep, RingFixDecideReadings{});
        EXPECT_TRUE(r.rf().level.moves.empty());
        EXPECT_TRUE(r.rf().level.last_move_s.empty());   // and gives its hold-off back
        EXPECT_EQ(r.rf().level.counters.missed, 2);
        r.fx->traces().closeAll();
        EXPECT_EQ(eventRows(dir, {"RINGFIX", "level_missed", "G03", "CCCC00SIM", "cause=station_barred"}), 2);
        EXPECT_EQ(eventRows(dir, {"RINGFIX", "level_missed", "G05", "EEEE00SIM", "cause=not_elected"}), 1);
        EXPECT_EQ(eventRows(dir, {"RINGFIX", "level_applied"}), 0);
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

// ---- The key ----

TEST(RingFixLevelKey, LoadsAndRefusesWhatItCannotWorkWith) {
    const auto load = [](const std::string& tag, const std::string& chain, const std::string& ring, bool steps = true) {
        return TestSupport::loadNetworkConfigCapturing(
            "rflk_" + tag, chain + (steps ? "    \"disc_step_class_pairs\": [\"G:L1C/L2W\"],\n" : "") + "    \"ring_fix\": { " + ring + " },\n");
    };
    const TestSupport::LoadedConfig on = load("on", kChainPair, "\"enable\": true, \"level_agreement\": true");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(on.config.getNetworkConfig().ring_fix.level_agreement);
    const TestSupport::LoadedConfig off = load("off", kChainPair, "\"enable\": true");
    ASSERT_TRUE(off.ok) << off.text;
    EXPECT_FALSE(off.config.getNetworkConfig().ring_fix.level_agreement);
    EXPECT_FALSE(load("both", kChainPair, "\"enable\": true, \"settled_flags\": true, \"reattach\": true, \"level_agreement\": true").ok);
    EXPECT_FALSE(load("steps", kChainPair, "\"enable\": true, \"level_agreement\": true", false).ok);
    std::string signal = kChainPair;
    signal.replace(signal.find("\"pair\""), 6, "\"signal\"");
    EXPECT_FALSE(load("signal", signal, "\"enable\": true, \"level_agreement\": true").ok);
}
