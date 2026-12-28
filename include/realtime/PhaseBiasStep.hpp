/**
 * @file PhaseBiasStep.hpp
 * @brief Run state of the user's reactions to a step of the network's phase biases (RealTimeEnginePhaseBiasStep.cpp).
 *
 * Three of the reactions decide and count in a ledger of their own: the carry of a declared step
 * (PbDiscCarryLedger.hpp), the translation of every step (PbStepTranslateLedger.hpp) and the held phase bias
 * (PbHoldLedger.hpp).  The reset, the default, has none: it reads the engine's ssr_phase_bias_applied_ and the state
 * manager's discontinuity counters.
 */
#pragma once

#include "realtime/PbDiscCarryLedger.hpp"
#include "realtime/PbHoldLedger.hpp"
#include "realtime/PbStepTranslateLedger.hpp"

namespace GnssProcessor {

/// Run state of the reactions to a phase-bias step: a ledger each for the carry, the translation and the hold.
struct PhaseBiasStepState {
    /// Per-(sat|signal) applied-bias ledger + carry counters.  Only
    /// touched by carryOnPhaseBiasDisc_ (the knob-on twin of the reset reaction).
    /// Not part of the RT snapshot, whose v1 format is unchanged: an event at a key's
    /// first epoch after a restore takes the reset (see RtStateSnapshot.hpp).
    PbDiscCarryLedger carry;
    /// Per-(sat|signal) applied-bias ledger + translation counters.
    /// Only touched by translatePhaseBiasStep_ (the knob-on replacement for the
    /// reset / carry reactions).  Not part of the RT snapshot, whose v1 format is
    /// unchanged: the first cell per key after a restore has no (k−1, k) pair, so
    /// a declared one takes the reset and an undeclared one is a no-op.
    PbStepTranslateLedger translate;
    /// Per-(sat|signal) hold-generation memory + the ignore-vs-refloat decision +
    /// counters.  Only touched by reactToPbHold_, and only for entries
    /// carrying a nonzero generation, so an unheld product never reaches it.  Not
    /// part of the RT snapshot, whose v1 format is unchanged: a restored
    /// consumer's first held entry per key is a first sighting, which re-seats the
    /// memory without a reset, and the producer's own hold state cold-starts on
    /// its own resume.
    PbHoldLedger hold;
    /// Presence edges of held keys, counted and answered only with processing.ssr_pb_hold_presence_flip armed.
    PbHoldPresenceCounters hold_presence;
};

} // namespace GnssProcessor
