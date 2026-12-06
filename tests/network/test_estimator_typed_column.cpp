/**
 * @file test_estimator_typed_column.cpp
 * @brief The estimator's typed column lookup (@c NetworkEstimator::sharedColumnOf) gives the
 *        column of the text lookups (@c clockColumn, @c codeBiasColumn, @c phaseBiasColumn), and
 *        -1 exactly where they throw.
 *
 * The layout is registered as an epoch registers it: satellite clocks, code biases (one with an
 * empty signal), phase biases, SH-VTEC coefficients on two layers, clock clones (one registered
 * before its satellite's clock, one after, one whose satellite has no clock), bias clones (one of
 * a registered bias, one of a bias that is not registered) and shared-history columns.  For every
 * (kind, satellite, signal) of the table, registered or not, the typed lookup of
 * @c carryKeyOf(...) equals the text lookup; a clone or a history column never answers for its
 * original, whatever the order of registration; the index is empty after reset().
 *
 * Suite name @c EstimatorTypedColumn is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/carry/CouplingExact.hpp"   // carryKeyOf, CarryKey
#include "network/solve/Estimator.hpp"

#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace GnssProcessor;

namespace {

/// One (kind, satellite, signal) of the table.
struct Entry {
    SharedParamKind kind;
    std::string sat, signal;
};

/// The plain registrations of the epoch, in registration order (clones and history columns are
/// interleaved by registerLayout).
std::vector<Entry> plainRegistrations() {
    using K = SharedParamKind;
    return {{K::Clock, "G05", ""},         {K::Clock, "G07", ""},         {K::Clock, "G09", ""},
            {K::Clock, "E12", ""},         {K::CodeBias, "G05", "C1C"},   {K::CodeBias, "G05", "C2W"},
            {K::CodeBias, "E12", "C1C"},   {K::CodeBias, "C21", ""},      {K::PhaseBias, "G05", "L1C"},
            {K::PhaseBias, "G05", "L2W"},  {K::PhaseBias, "G07", "L1C"},  {K::PhaseBias, "E12", "L5Q"}};
}

/// Entries the epoch does not register: other satellites, other signals, the satellites of the
/// clone-only and history-only columns, and a signal on a clock (ignored by both lookups).
std::vector<Entry> unregistered() {
    using K = SharedParamKind;
    return {{K::Clock, "G11", ""},         {K::Clock, "E01", ""},         {K::Clock, "G05", "L1C"},
            {K::CodeBias, "G07", "C1C"},   {K::CodeBias, "G05", "C5Q"},   {K::CodeBias, "G05", ""},
            {K::CodeBias, "C21", "C2I"},   {K::PhaseBias, "G09", "L2W"},  {K::PhaseBias, "G05", "L5Q"},
            {K::PhaseBias, "E12", "L1C"},  {K::PhaseBias, "G07", "L2W"},  {K::PhaseBias, "G05", ""}};
}

/// Register the layout: clones and history columns before and after the plain columns of their
/// satellites, and SH-VTEC columns, as an epoch does.
void registerLayout(NetworkEstimator& est) {
    using K = SharedParamKind;
    est.registerClockClone("G07");                // before G07's clock
    est.registerHistoryColumn(0);
    est.registerVtecCoeff(0, 0, 'C', 0);
    const std::vector<Entry> plain = plainRegistrations();
    for (std::size_t i = 0; i < plain.size(); ++i) {
        const Entry& e = plain[i];
        switch (e.kind) {
            case K::Clock:     est.registerClock(e.sat); break;
            case K::CodeBias:  est.registerCodeBias(e.sat, e.signal); break;
            case K::PhaseBias: est.registerPhaseBias(e.sat, e.signal); break;
            case K::VtecSh:    break;
        }
        if (i == 2) est.registerClone(K::PhaseBias, "G07", "L2W");   // a bias that is not registered
    }
    est.registerClockClone("G09");                // after G09's clock
    est.registerClockClone("G11");                // a satellite with no clock
    est.registerClone(K::PhaseBias, "G05", "L1C");   // after its bias
    est.registerClone(K::CodeBias, "G05", "C1C");
    est.registerHistoryColumn(1);
    est.registerVtecCoeff(2, 1, 'S', 1);
}

/// The text lookup: the column, or -1 where it throws.
Eigen::Index textLookup(const NetworkEstimator& est, const Entry& e) {
    try {
        switch (e.kind) {
            case SharedParamKind::Clock:     return est.clockColumn(e.sat);
            case SharedParamKind::CodeBias:  return est.codeBiasColumn(e.sat, e.signal);
            case SharedParamKind::PhaseBias: return est.phaseBiasColumn(e.sat, e.signal);
            case SharedParamKind::VtecSh:    break;
        }
    } catch (const std::out_of_range&) {}
    return -1;
}

/// The typed lookup of the entry's key; -1 when the texts have no key.
Eigen::Index typedLookup(const NetworkEstimator& est, const Entry& e) {
    const std::optional<CarryKey> k = carryKeyOf(e.kind, e.sat, e.signal);
    return k ? est.sharedColumnOf(k->packed) : Eigen::Index{-1};
}

/// The distinct plain columns of a list of entries (a clock's signal is not part of its column).
std::size_t distinctColumns(const std::vector<Entry>& es) {
    std::set<std::tuple<int, std::string, std::string>> s;
    for (const Entry& e : es)
        s.emplace(static_cast<int>(e.kind), e.sat, e.kind == SharedParamKind::Clock ? std::string{} : e.signal);
    return s.size();
}

}  // namespace

TEST(EstimatorTypedColumn, EveryEntryGivesTheColumnOfTheTextLookup) {
    NetworkEstimator est;
    registerLayout(est);
    std::vector<Entry> table = plainRegistrations();
    for (const Entry& e : unregistered()) table.push_back(e);

    std::size_t found = 0, absent = 0;
    for (const Entry& e : table) {
        ASSERT_TRUE(carryKeyOf(e.kind, e.sat, e.signal).has_value()) << e.sat << " " << e.signal;
        const Eigen::Index t = textLookup(est, e);
        EXPECT_EQ(typedLookup(est, e), t) << static_cast<int>(e.kind) << " " << e.sat << " " << e.signal;
        if (t >= 0) {
            ++found;
            EXPECT_FALSE(est.isClockClone(t)) << e.sat;      // never a clone's column
            EXPECT_FALSE(est.isHistoryColumn(t)) << e.sat;   // never a history column
        } else {
            ++absent;
        }
    }
    // The counts from the table: every plain registration is found (the clock entry with a signal
    // finds its clock, so it counts among the found), every other entry is absent.
    std::size_t clocks_with_signal_registered = 0;
    const std::vector<Entry> plain = plainRegistrations();
    for (const Entry& e : unregistered())
        if (e.kind == SharedParamKind::Clock && !e.signal.empty())
            for (const Entry& p : plain)
                if (p.kind == SharedParamKind::Clock && p.sat == e.sat) ++clocks_with_signal_registered;
    EXPECT_EQ(found, plain.size() + clocks_with_signal_registered);
    EXPECT_EQ(absent, unregistered().size() - clocks_with_signal_registered);
    EXPECT_EQ(distinctColumns(plain), plain.size());   // the table registers each column once
}

TEST(EstimatorTypedColumn, ACloneOrAHistoryColumnNeverTakesTheKeyOfItsOriginal) {
    NetworkEstimator est;
    registerLayout(est);
    using K = SharedParamKind;
    // G07 and G09: the clock answers with the clock's column, not the clone's, whichever came first.
    for (const char* sat : {"G07", "G09"}) {
        const Eigen::Index clk = typedLookup(est, {K::Clock, sat, ""});
        EXPECT_EQ(clk, est.clockColumn(sat));
        EXPECT_NE(clk, est.clockCloneColumn(sat));
    }
    // G11 has only a clone: the clock is absent.
    EXPECT_EQ(typedLookup(est, {K::Clock, "G11", ""}), -1);
    // A bias clone of an unregistered bias: absent; of a registered bias: the bias's own column.
    EXPECT_EQ(typedLookup(est, {K::PhaseBias, "G07", "L2W"}), -1);
    EXPECT_EQ(typedLookup(est, {K::PhaseBias, "G05", "L1C"}), est.phaseBiasColumn("G05", "L1C"));
    EXPECT_NE(typedLookup(est, {K::PhaseBias, "G05", "L1C"}), est.cloneColumn(K::PhaseBias, "G05", "L1C"));
    EXPECT_NE(typedLookup(est, {K::CodeBias, "G05", "C1C"}), est.cloneColumn(K::CodeBias, "G05", "C1C"));
}

TEST(EstimatorTypedColumn, TheIndexIsEmptyAfterReset) {
    NetworkEstimator est;
    registerLayout(est);
    est.reset();
    for (const Entry& e : plainRegistrations()) {
        EXPECT_EQ(textLookup(est, e), -1);
        EXPECT_EQ(typedLookup(est, e), -1);
    }
    registerLayout(est);   // the next epoch's layout: the same answers again
    for (const Entry& e : plainRegistrations()) EXPECT_EQ(typedLookup(est, e), textLookup(est, e));
}
