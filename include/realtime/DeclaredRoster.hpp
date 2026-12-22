/**
 * @file DeclaredRoster.hpp
 * @brief The user's side of the producer's declared signal roster (RealTimeEngineSsrBreaks.cpp): the census of the
 *        declaration and of the freshness flips read against it.
 */
#pragma once

#include "products/SignalDeclaration.hpp"

namespace GnssProcessor {

/**
 * @struct RosterConsumerCounters
 * @brief The consumer's half of the declared signal roster, one named counter per class.
 *
 * Every class carries a denominator so that a zero can be interpreted:
 * @c epochs_declared at 0 means no declaration ever reached the store, which
 * reads as an inert knob, not as agreement with anything.
 */
struct RosterConsumerCounters {
    long long epochs{ 0 };            ///< epochs the refresh ran (denominator).
    long long epochs_declared{ 0 };   ///< of those, with a declaration in the store.
    long long decl_changes{ 0 };      ///< times the declaration in the store changed.

    // --- Freshness flips, with identity (E3) ----------------------------
    long long flips{ 0 };             ///< freshness flips seen (denominator).
    long long flips_phase{ 0 };       ///< of those, on carrier phase biases.
    long long flips_code{ 0 };        ///< of those, on code biases.
    long long flip_to_stale{ 0 };     ///< of those, fresh -> stale.
    long long flip_to_fresh{ 0 };     ///< of those, stale -> fresh.
    /// The three-way attribution of a flip, in the order the split is read:
    long long flip_undeclared{ 0 };   ///< the declaration names no family for this signal (structurally absent).
    long long flip_off_wire{ 0 };     ///< it does, but the store holds no record for this satellite (the family is absent here).
    long long flip_stale{ 0 };        ///< a record exists and the gate refused it on age: a genuine staleness.
    long long flip_no_decl{ 0 };      ///< no declaration was held, so the flip cannot be attributed at all.
    long long flip_events{ 0 };       ///< ARC rows written for the flips (up to a per-run cap; the rest count in flip_events_suppressed).
    long long flip_events_suppressed{ 0 };  ///< flips whose ARC row was not written because the per-run cap was reached.
    // --- Responses the declaration changed (C2) --------------------------
    long long flip_suppressed{ 0 };   ///< flips whose reset / re-inflation was withheld by the declared roster.
};

/// Run state of the user's side of the declared roster.
struct DeclaredRosterState {
    /// The producer's declared signal roster as this consumer last read it out
    /// of the SSR store (RealTimeEngine::refreshDeclaredRoster_).
    /// @c present is false on every wire that carries none, which leaves every
    /// use site inert and the engine byte-identical.
    NetworkSignalDeclaration declaration;
    bool logged{ false };              ///< one-shot arming / inert line.
    RosterConsumerCounters counters;   ///< The consumer census.
};

} // namespace GnssProcessor
