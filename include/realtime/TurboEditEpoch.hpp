/**
 * @file TurboEditEpoch.hpp
 * @brief What the user's TurboEdit step decided at one epoch: turboEditStep_ (RealTimeEngineTurboEdit.cpp) writes it,
 *        the default ambiguity resets (RealTimeEngineSlipQc.cpp) read it.
 */
#pragma once

#include <map>
#include <set>
#include <string>

namespace GnssProcessor {

/// What the TurboEdit step decided at one epoch, read by the default resets.  Empty with the step off.
struct TurboEditEpoch {
    /// Satellites whose soft-LLI-held ambiguities the bridge integer-repaired this epoch
    /// (snapshot + dN·λ).  Both the repairs and the default resets skip them.
    std::set<std::string> soft_lli_repaired;
    /// Satellites the step handled; the default resets skip their pair slips.
    std::set<std::string> handled_sats;
    /// MW-only code-domain events (GF positively stable): per-satellite phase
    /// signals the resolver adjudicated clean.  The default resets
    /// skip a non-LLI MW mandate when the mandate's own signal (the amb_key
    /// suffix) is adjudicated clean.  The test is per mandate signal, the same
    /// rule as the post-processing CycleSlipManager, so a mandate on a pair
    /// outside the GF solve (arc in warm-up, per-signal dropout) still resets
    /// its unadjudicated signal.
    std::map<std::string, std::set<std::string>> code_clean_signals;
    /// Satellites with a WL-settle deferral pending (bridged adjudication
    /// waiting on the post-restart MW mean): mandates suppressed, holds
    /// kept alive.
    std::set<std::string> pending_sats;
};

} // namespace GnssProcessor
