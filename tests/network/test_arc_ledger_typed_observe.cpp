/**
 * @file test_arc_ledger_typed_observe.cpp
 * @brief The roster's typed observation of an arc (ArcLedger::arcOfKey, ArcLedger::observe(const ArcId&)) against
 *        the text call ArcLedger::observe(const Key&) it replaces.
 *
 * The roster parses an observation's satellite once (net::satIdKey), converts each phase key with
 * ArcLedger::arcOfKey and observes the arc by its identity; a key that does not convert takes the text call.  The
 * suite drives a table of keys, converting and not, through that path on one ledger and through the text call on
 * another, over epochs that give births, gaps, re-entries and deaths.
 *
 * Locked here:
 *  1. arcOfKey returns what net::arcKey returns for the same key, for every key of the table.
 *  2. Every step, every edge of endEpoch, every eventAllowed answer, every row with its record and lifecycle, and
 *     the Converter::Arc failure count are equal on the two ledgers.
 */

#include <gtest/gtest.h>

#include "network/state/ArcLedger.hpp"
#include "network/state/Entities.hpp"

#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {
namespace {

constexpr double kDt = 30.0;

using Key = ArcLedger::Key;

/// The keys: the first ten convert to an arc, the rest do not (net::arcKey refuses them).
const std::vector<Key>& keys() {
    static const std::vector<Key> k = {
        { 0, "G01", "L1C" }, { 0, "G01", "L2W" }, { 0, "E12", "L5Q" }, { 1, "R05", "L1C" },
        { 0, "C19", "L2I" }, { 0, "J02", "L1C" }, { 0, "S27", "L1C" }, { 0, "G01", "L0" },
        { 0, "G01", "LZZ" }, { 1, "", "L1C" },
        { 0, "G1", "L1C" }, { 0, "G 1", "L1C" }, { 0, "g01", "L1C" }, { 0, "I05", "L1C" },
        { 0, "G00", "L1C" }, { 0, "G100", "L1C" }, { 0, "G01", "L1CX" }, { 0, "G01", "C1C" },
        { 0, "G01", "L" }, { 0, "G01", std::string("L1\0", 3) }, { 1, "R05", std::string("L\0", 2) },
    };
    return k;
}

/// The roster's path: the satellite parsed, the arc by its identity, else the text call.
ArcStep observeTyped(ArcLedger& led, const Key& k) {
    const std::optional<SatId> sat = net::satIdKey(std::get<1>(k));
    const std::optional<ArcId> id = sat ? ArcLedger::arcOfKey(std::get<0>(k), *sat, std::get<2>(k)) : std::nullopt;
    return id ? led.observe(*id, true) : led.observe(k, true);
}

void expectSameStep(const ArcStep& a, const ArcStep& b, const std::string& tag) {
    EXPECT_EQ(a.transition, b.transition) << tag;
    EXPECT_EQ(a.from, b.from) << tag;
    EXPECT_EQ(a.to, b.to) << tag;
    EXPECT_EQ(a.gap_len_ep, b.gap_len_ep) << tag;
    EXPECT_EQ(a.generation, b.generation) << tag;
    EXPECT_EQ(a.prev_generation, b.prev_generation) << tag;
    EXPECT_EQ(a.reason_mask, b.reason_mask) << tag;
    EXPECT_EQ(a.adm_state, b.adm_state) << tag;
    EXPECT_EQ(a.adm_gap_len_ep, b.adm_gap_len_ep) << tag;
    EXPECT_EQ(a.adm_generation, b.adm_generation) << tag;
    EXPECT_EQ(a.state_recreated, b.state_recreated) << tag;
}

void expectSameRecord(const ArcRecord& a, const ArcRecord& b, const std::string& tag) {
    EXPECT_EQ(a.state, b.state) << tag;
    EXPECT_EQ(a.ep_first_seen, b.ep_first_seen) << tag;
    EXPECT_EQ(a.ep_last_seen, b.ep_last_seen) << tag;
    EXPECT_EQ(a.ep_state_changed, b.ep_state_changed) << tag;
    EXPECT_EQ(a.ep_gap_started, b.ep_gap_started) << tag;
    EXPECT_EQ(a.t_last_seen_s, b.t_last_seen_s) << tag;
    EXPECT_EQ(a.gap_len_ep, b.gap_len_ep) << tag;
    EXPECT_EQ(a.generation, b.generation) << tag;
    EXPECT_EQ(a.modelled, b.modelled) << tag;
    EXPECT_EQ(a.reason_mask, b.reason_mask) << tag;
    EXPECT_EQ(a.adm_state, b.adm_state) << tag;
    EXPECT_EQ(a.ep_first_admitted, b.ep_first_admitted) << tag;
    EXPECT_EQ(a.ep_last_admitted, b.ep_last_admitted) << tag;
    EXPECT_EQ(a.ep_adm_state_changed, b.ep_adm_state_changed) << tag;
    EXPECT_EQ(a.state_pruned, b.state_pruned) << tag;
}

std::string tagOf(const Key& k) {
    return std::to_string(std::get<0>(k)) + "/[" + std::get<1>(k) + "]/[" + std::get<2>(k) + "] ("
         + std::to_string(std::get<2>(k).size()) + " chars)";
}

}  // namespace

TEST(ArcLedgerTypedObserve, ArcOfKeyIsTheArcOfTheTextKey) {
    std::size_t converting = 0;
    for (const Key& k : keys()) {
        const std::optional<ArcId> want = net::arcKey(k);
        const std::optional<SatId> sat = net::satIdKey(std::get<1>(k));
        const std::optional<ArcId> got =
            sat ? ArcLedger::arcOfKey(std::get<0>(k), *sat, std::get<2>(k)) : std::nullopt;
        ASSERT_EQ(got.has_value(), want.has_value()) << tagOf(k);
        if (!want) continue;
        ++converting;
        EXPECT_EQ(got->station.index, want->station.index) << tagOf(k);
        EXPECT_EQ(got->sat, want->sat) << tagOf(k);
        EXPECT_EQ(got->signal, want->signal) << tagOf(k);
    }
    EXPECT_EQ(converting, 10u);   // the table's split, so both branches are driven
    // The satellite-wide signal: the empty text.
    const SatId g01{ System::GPS, 1 };
    const std::optional<ArcId> wide = ArcLedger::arcOfKey(0, g01, "");
    ASSERT_TRUE(wide.has_value());
    EXPECT_EQ(wide->signal, SignalId{});
    EXPECT_EQ(net::arcKey(Key{ 0, "G01", "" })->signal, SignalId{});
}

TEST(ArcLedgerTypedObserve, TheTypedPathGivesTheTextCallsStepsRowsEventsAndFailures) {
    net::NetworkEntities text_ents, typed_ents;
    ArcLedger text{ text_ents }, typed{ typed_ents };
    text.configure(/*horizon_s=*/90.0, /*forget_ep=*/4);
    typed.configure(90.0, 4);

    // Which keys report at each epoch: births, steady tracking, a short gap and a
    // re-entry, a gap past the horizon (a death), a return after the death, and the
    // forget window passing for the keys that never return.
    const std::size_t n = keys().size();
    auto all = [&] { return std::vector<bool>(n, true); };
    auto none = [&] { return std::vector<bool>(n, false); };
    auto half = [&](bool even) {
        std::vector<bool> v(n);
        for (std::size_t j = 0; j < n; ++j) v[j] = ((j % 2) == 0) == even;
        return v;
    };
    const std::vector<std::vector<bool>> plan = {
        all(), all(), half(true), half(true), all(), all(), half(false), half(false),
        half(false), half(false), half(false), all(), none(), all(), all(), half(true),
        half(true), half(true), half(true), half(true), half(true), half(true), all(),
    };

    long long events_text = 0, events_typed = 0;
    for (std::size_t ep = 0; ep < plan.size(); ++ep) {
        const long long e = static_cast<long long>(ep);
        text.beginEpoch(e, static_cast<double>(e) * kDt);
        typed.beginEpoch(e, static_cast<double>(e) * kDt);
        std::set<int> present;
        for (std::size_t j = 0; j < n; ++j) {
            if (!plan[ep][j]) continue;
            const Key& k = keys()[j];
            present.insert(std::get<0>(k));
            const ArcStep a = text.observe(k, true);
            const ArcStep b = observeTyped(typed, k);
            const std::string tag = "epoch " + std::to_string(ep) + " " + tagOf(k);
            expectSameStep(a, b, tag);
            if (a.transition != ArcTransition::None) {
                const bool ea = text.eventAllowed(std::get<0>(k), a.transition);
                const bool eb = typed.eventAllowed(std::get<0>(k), b.transition);
                EXPECT_EQ(ea, eb) << tag;
                events_text += ea;
                events_typed += eb;
            }
        }
        present.insert(0);
        present.insert(1);
        std::vector<std::pair<Key, ArcStep>> ea, eb;
        text.endEpoch(present, ea);
        typed.endEpoch(present, eb);
        ASSERT_EQ(ea.size(), eb.size()) << "epoch " << ep;
        for (std::size_t m = 0; m < ea.size(); ++m) {
            EXPECT_EQ(ea[m].first, eb[m].first) << "epoch " << ep;
            expectSameStep(ea[m].second, eb[m].second, "edge, epoch " + std::to_string(ep));
            const bool va = text.eventAllowed(std::get<0>(ea[m].first), ea[m].second.transition);
            const bool vb = typed.eventAllowed(std::get<0>(eb[m].first), eb[m].second.transition);
            EXPECT_EQ(va, vb) << "edge event, epoch " << ep;
        }
    }
    EXPECT_EQ(events_text, events_typed);
    EXPECT_GT(events_text, 0);

    // The tables: the same rows, records and lifecycles.
    ASSERT_EQ(text_ents.arcs.size(), typed_ents.arcs.size());
    EXPECT_EQ(text_ents.arcs.size(), 10u);   // only the converting keys hold rows
    for (auto i = text_ents.arcs.begin(), j = typed_ents.arcs.begin(); i != text_ents.arcs.end(); ++i, ++j) {
        EXPECT_EQ(i->first.station.index, j->first.station.index);
        EXPECT_EQ(i->first.sat, j->first.sat);
        EXPECT_EQ(i->first.signal, j->first.signal);
        const std::string tag = net::satKey(i->first.sat) + " " + net::signalKey(i->first.signal);
        ASSERT_EQ(i->second.ledger.has_value(), j->second.ledger.has_value()) << tag;
        if (i->second.ledger) expectSameRecord(*i->second.ledger, *j->second.ledger, tag);
        EXPECT_EQ(i->second.seen.life, j->second.seen.life) << tag;
        EXPECT_EQ(i->second.seen.ep_first, j->second.seen.ep_first) << tag;
        EXPECT_EQ(i->second.seen.ep_last, j->second.seen.ep_last) << tag;
    }

    // The failure count: once per text call of a key that does not convert, on both.
    const auto arc = static_cast<std::size_t>(net::Converter::Arc);
    EXPECT_EQ(text_ents.reach.failures[arc], typed_ents.reach.failures[arc]);
    EXPECT_GT(text_ents.reach.failures[arc], 0);
    for (std::size_t c = 0; c < text_ents.reach.failures.size(); ++c)
        EXPECT_EQ(text_ents.reach.failures[c], typed_ents.reach.failures[c]) << "converter " << c;
}

}  // namespace GnssProcessor
