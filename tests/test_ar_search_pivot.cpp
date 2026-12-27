/**
 * @file test_ar_search_pivot.cpp
 * @brief Unit tests for @c estimation.ambiguity_resolution.search_includes_pivot: the frozen BSSD pivot as the
 *        search reference, the re-key of the held-pair memory at a change of the search reference, and the
 *        release redirect that never refloats a frozen pivot.
 *
 * The re-key is exact integer algebra on synthetic held pairs: (i - r_old) - (r_new - r_old) = (i - r_new), the
 * bridge negated, entries without a bridge dropped, other groups untouched.  The pair builder is checked on a real
 * StateManager with one frozen pivot, key off (the pivot is left out, the highest remaining satellite is the
 * reference) and key on (the pivot is the reference when it passes the mask, and only then).
 *
 * Suite name @c ArSearchPivotTest is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "filter/AmbiguityResolver.hpp"
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "logging/LogManager.hpp"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// Test seam for the private pair builder (friend in AmbiguityResolver.hpp).
struct ArSearchPivotTestAccess {
    using DdPair = AmbiguityResolver::DdPair;
    static std::vector<DdPair> pairs(const AmbiguityResolver& r, const StateManager& sm,
                                     const std::vector<PppObservation>& obs) {
        return r.buildDdPairs(sm, obs);
    }
};

namespace {

using Fix   = AmbiguityResolution::HeldPairFix;
using Extra = AmbiguityResolution::HeldExtraFix;
using Held  = std::map<std::string, Fix>;

Fix fix(const std::string& i, const std::string& r, int n1, int wl,
        const std::string& hi = "L1C", const std::string& lo = "L2W") {
    Fix h;
    h.sat_i = i;  h.sat_ref = r;  h.sig_hi = hi;  h.sig_lo = lo;
    h.n1 = n1;    h.wl = wl;
    return h;
}

void put(Held& held, const Fix& h) {
    held[h.sat_i + "|" + h.sat_ref + "|" + h.sig_hi + "|" + h.sig_lo] = h;
}

const Fix* heldAt(const Held& held, const std::string& i, const std::string& r,
                const std::string& hi = "L1C", const std::string& lo = "L2W") {
    const auto it = held.find(i + "|" + r + "|" + hi + "|" + lo);
    return it == held.end() ? nullptr : &it->second;
}

PppObservation obsAt(const std::string& sat, double elev_deg) {
    PppObservation o;
    o.satellite = sat;
    o.elevation = elev_deg;
    return o;
}

AmbiguityResolverConfig arConfig(bool search_includes_pivot) {
    AmbiguityResolverConfig c;
    c.elevation_mask_ar     = 20.0;
    c.search_includes_pivot = search_includes_pivot;
    return c;
}

/// Four GPS satellites on L1C: G01 is the frozen BSSD pivot (value 0, zero row and column), G02 to G04 float.
void buildState(StateManager& sm) {
    for (const char* sat : { "G01", "G02", "G03", "G04" })
        sm.addAmbiguity(StateKeys::makeAmbiguityKey(sat, "L1C"), std::string(sat) == "G01" ? 0.0 : 1.5, 0.5);
    const int piv = sm.getAmbiguityIndex(StateKeys::makeAmbiguityKey("G01", "L1C"));
    Eigen::MatrixXd P = sm.getCovariance();
    P.row(piv).setZero();
    P.col(piv).setZero();
    sm.setCovariance(P);
    sm.setFrozenPivotSatellites({ "G01" });
}

} // namespace

// ---------------------------------------------------------------------------
// The re-key of the held-pair memory
// ---------------------------------------------------------------------------

TEST(ArSearchPivotTest, RekeyWithABridgeDifferencesEarnedIntegers) {
    Held held;
    put(held, fix("G05", "G02", 7, 3));    // (G05 - G02)
    put(held, fix("G09", "G02", -4, 1));   // (G09 - G02)
    put(held, fix("G12", "G02", 2, -2));   // (G12 - G02): the bridge, G12 the new reference
    const auto r = rekeyHeldPairsToReference(held, 'G', "L1C", "G02", "G12");
    EXPECT_EQ(r.rekeyed, 3);
    EXPECT_EQ(r.dropped, 0);
    ASSERT_EQ(held.size(), 3u);
    const Fix* a = heldAt(held, "G05", "G12");
    const Fix* b = heldAt(held, "G09", "G12");
    const Fix* c = heldAt(held, "G02", "G12");
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(a->n1, 5);   EXPECT_EQ(a->wl, 5);    // 7 - 2, 3 - (-2)
    EXPECT_EQ(b->n1, -6);  EXPECT_EQ(b->wl, 3);    // -4 - 2, 1 - (-2)
    EXPECT_EQ(c->n1, -2);  EXPECT_EQ(c->wl, 2);    // the bridge negated
    EXPECT_EQ(heldAt(held, "G12", "G02"), nullptr);
}

TEST(ArSearchPivotTest, RekeyWithoutABridgeDropsTheGroup) {
    Held held;
    put(held, fix("G05", "G02", 7, 3));
    put(held, fix("G09", "G02", -4, 1));
    const auto r = rekeyHeldPairsToReference(held, 'G', "L1C", "G02", "G12");
    EXPECT_EQ(r.rekeyed, 0);
    EXPECT_EQ(r.dropped, 2);
    EXPECT_TRUE(held.empty());
}

TEST(ArSearchPivotTest, RekeyLeavesOtherGroupsAndReferencesUntouched) {
    Held held;
    put(held, fix("G05", "G02", 7, 3));
    put(held, fix("E11", "E02", 1, 1));               // other constellation
    put(held, fix("G07", "G03", 4, 0));               // same constellation, other reference
    put(held, fix("G08", "G02", 6, 2, "L1C", "L5Q")); // same reference, other lower signal (no bridge there)
    put(held, fix("G12", "G02", 2, -2));              // bridge on L2W only
    const auto r = rekeyHeldPairsToReference(held, 'G', "L1C", "G02", "G12");
    EXPECT_EQ(r.rekeyed, 2);
    EXPECT_EQ(r.dropped, 1);                           // G08 on L5Q: no L5Q bridge
    ASSERT_NE(heldAt(held, "E11", "E02"), nullptr);
    ASSERT_NE(heldAt(held, "G07", "G03"), nullptr);
    EXPECT_EQ(heldAt(held, "E11", "E02")->n1, 1);
    EXPECT_EQ(heldAt(held, "G07", "G03")->n1, 4);
    EXPECT_EQ(heldAt(held, "G08", "G02", "L1C", "L5Q"), nullptr);
    EXPECT_EQ(heldAt(held, "G08", "G12", "L1C", "L5Q"), nullptr);
}

TEST(ArSearchPivotTest, RekeyCarriesOnlyTheExtrasTheBridgeHas) {
    Held held;
    Fix a = fix("G05", "G02", 7, 3);
    a.extras = { Extra{ "L5Q", 0.255, 2, 5 }, Extra{ "L1W", 0.19, 1, 6 } };
    Fix br = fix("G12", "G02", 2, -2);
    br.extras = { Extra{ "L5Q", 0.255, -1, 4 } };
    put(held, a);
    put(held, br);
    rekeyHeldPairsToReference(held, 'G', "L1C", "G02", "G12");
    const Fix* ra = heldAt(held, "G05", "G12");
    const Fix* rb = heldAt(held, "G02", "G12");
    ASSERT_NE(ra, nullptr);
    ASSERT_NE(rb, nullptr);
    ASSERT_EQ(ra->extras.size(), 1u);
    EXPECT_EQ(ra->extras[0].signal, "L5Q");
    EXPECT_EQ(ra->extras[0].ewl, 3);    // 2 - (-1)
    EXPECT_EQ(ra->extras[0].n, 1);      // 5 - 4
    ASSERT_EQ(rb->extras.size(), 1u);
    EXPECT_EQ(rb->extras[0].ewl, 1);    // negated
    EXPECT_EQ(rb->extras[0].n, -4);
}

TEST(ArSearchPivotTest, RekeyToTheSameReferenceIsANoOp) {
    Held held;
    put(held, fix("G05", "G02", 7, 3));
    const auto r = rekeyHeldPairsToReference(held, 'G', "L1C", "G02", "G02");
    EXPECT_EQ(r.rekeyed, 0);
    EXPECT_EQ(r.dropped, 0);
    ASSERT_NE(heldAt(held, "G05", "G02"), nullptr);
    EXPECT_EQ(heldAt(held, "G05", "G02")->n1, 7);
}

// ---------------------------------------------------------------------------
// The release redirect
// ---------------------------------------------------------------------------

TEST(ArSearchPivotTest, RedirectReplacesAFrozenPivotByItsContradictedPartners) {
    const std::vector<std::pair<std::string, std::string>> bad = { { "G05", "G01" }, { "G09", "G01" }, { "G07", "G03" } };
    const auto out = redirectPivotRelease({ "G01" }, bad, { "G01" });
    EXPECT_EQ(out, (std::vector<std::string>{ "G05", "G09" }));
}

TEST(ArSearchPivotTest, RedirectKeepsSatellitesThatAreNotFrozen) {
    const std::vector<std::pair<std::string, std::string>> bad = { { "G05", "G02" } };
    EXPECT_EQ(redirectPivotRelease({ "G02", "G05" }, bad, { "G01" }), (std::vector<std::string>{ "G02", "G05" }));
    EXPECT_TRUE(redirectPivotRelease({}, bad, { "G01" }).empty());
}

// ---------------------------------------------------------------------------
// The pair builder
// ---------------------------------------------------------------------------

TEST(ArSearchPivotTest, KeyOffLeavesThePivotOutAndTakesTheHighestRemaining) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    buildState(sm);
    AmbiguityResolver resolver(arConfig(false), log);
    const std::vector<PppObservation> obs = { obsAt("G01", 80.0), obsAt("G02", 60.0), obsAt("G03", 40.0),
                                              obsAt("G04", 30.0) };
    const auto pairs = ArSearchPivotTestAccess::pairs(resolver, sm, obs);
    ASSERT_EQ(pairs.size(), 2u);   // used above the mask (4) minus 2
    for (const auto& p : pairs) {
        EXPECT_EQ(p.sat_ref, "G02");
        EXPECT_NE(p.sat_i, "G01");
    }
}

TEST(ArSearchPivotTest, KeyOnMakesThePivotTheReferenceAndAddsOnePair) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    buildState(sm);
    AmbiguityResolver resolver(arConfig(true), log);
    // The pivot is not the highest satellite: it is the reference all the same.
    const std::vector<PppObservation> obs = { obsAt("G01", 35.0), obsAt("G02", 60.0), obsAt("G03", 40.0),
                                              obsAt("G04", 30.0) };
    const auto pairs = ArSearchPivotTestAccess::pairs(resolver, sm, obs);
    ASSERT_EQ(pairs.size(), 3u);   // used above the mask (4) minus 1
    std::set<std::string> others;
    const int piv = sm.getAmbiguityIndex(StateKeys::makeAmbiguityKey("G01", "L1C"));
    for (const auto& p : pairs) {
        EXPECT_EQ(p.sat_ref, "G01");
        EXPECT_EQ(p.state_idx_ref, piv);
        others.insert(p.sat_i);
    }
    EXPECT_EQ(others, (std::set<std::string>{ "G02", "G03", "G04" }));
}

TEST(ArSearchPivotTest, KeyOnPivotBelowTheMaskLeavesTheRuleAsKeyOff) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    buildState(sm);
    AmbiguityResolver resolver(arConfig(true), log);
    const std::vector<PppObservation> obs = { obsAt("G01", 12.0), obsAt("G02", 60.0), obsAt("G03", 40.0),
                                              obsAt("G04", 30.0) };
    const auto pairs = ArSearchPivotTestAccess::pairs(resolver, sm, obs);
    ASSERT_EQ(pairs.size(), 2u);
    for (const auto& p : pairs) {
        EXPECT_EQ(p.sat_ref, "G02");
        EXPECT_NE(p.sat_i, "G01");
    }
}

TEST(ArSearchPivotTest, KeyOnIgnoresAZeroVarianceStateThatIsNotAFrozenPivot) {
    GnssConfig cfg;
    LogManager log;
    StateManager sm{ 5, log, cfg };
    buildState(sm);
    sm.setFrozenPivotSatellites({});   // zero variance but not declared frozen: left out as with the key off
    AmbiguityResolver resolver(arConfig(true), log);
    const std::vector<PppObservation> obs = { obsAt("G01", 80.0), obsAt("G02", 60.0), obsAt("G03", 40.0),
                                              obsAt("G04", 30.0) };
    const auto pairs = ArSearchPivotTestAccess::pairs(resolver, sm, obs);
    ASSERT_EQ(pairs.size(), 2u);
    for (const auto& p : pairs) EXPECT_EQ(p.sat_ref, "G02");
}

} // namespace GnssProcessor
