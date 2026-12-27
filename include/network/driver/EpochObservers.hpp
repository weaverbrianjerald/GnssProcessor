#pragma once
/**
 * @file EpochObservers.hpp
 * @brief The network producer's measure-only per-epoch instruments as a declared table, the epoch's
 *        companion of network/runend/RunEnd.hpp.
 *
 * An observer is a seam of the observer form (network/driver/Epoch.hpp):
 *
 *     void networkXxx(NetworkRun& run, const NetworkEpoch& ep);
 *
 * It reads the run and the epoch and writes only its own instrument state (counters, trace rows, events,
 * run-manifest records, its own carried accumulators): nothing this epoch's solve or wire reads.  The epoch-status
 * row (networkStashStatus) prints what the FrameDiag rows fill: the post-fit sigma0 (networkPostfitSigma0) and the
 * census group (the two recorder rows below).  Under their own keys later steps also act on those rows' results, from
 * the next epoch on: the station verdict and the earthquake response (the congruence sweep, the variance ratio's
 * windows), the admission's re-entry vet (the prefit code flags), the URA and RAIM (the variance factors).
 *
 * A recorder is an observer that also writes the census group of the epoch's events
 * (EpochEvents::Census, network/driver/Epoch.hpp), and has the recorder form
 *
 *     void networkXxx(NetworkRun& run, const NetworkEpoch& ep, EpochEvents& events);
 *
 * Its row sets `record` and leaves `observe` null: networkPrefitCensus and
 * networkRedundancyCensus.  An observer with a key tests it before any work, so an unarmed one returns at once;
 * some rows have no key and run every epoch (the satellite ids, the contributions, the entity reach sampler).
 *
 * The spine (Application::networkProcessEpoch_, network/driver/ApplicationNetworkEpoch.cpp) calls
 * @ref GnssProcessor::networkObserveEpoch "networkObserveEpoch" at each spine point, a @ref GnssProcessor::NetworkObserverSlot "NetworkObserverSlot", and that walks
 * the rows of @ref GnssProcessor::kNetworkEpochObservers "kNetworkEpochObservers" in that slot in table order.  The table in
 * network/driver/EpochObservers.cpp lists every row with what it measures and its home file,
 * in spine order, so it reads as the epoch's table of instruments.
 *
 * Adding an observer:
 *   1. Write the seam in the observer form in the subsystem's .cpp, gate it on its first
 *      line after the bindings, and declare it with its Doxygen in the subsystem's header.
 *   2. Add one row to kNetworkEpochObservers in the slot where its inputs are final (below),
 *      at the position within the slot its order constraints allow, and raise
 *      kNetworkEpochObserverCount by one.
 *   3. Add its line to tests/network/test_network_epoch_observers.cpp (which pins every row) and
 *      its observer-form line to tests/network/test_network_epoch_contract.cpp.
 * A seam that writes any group of the epoch but the census, or anything this epoch's solve or wire reads, is not an
 * observer: it is an explicit spine call.  Not rows (step EP2's observer-form seams, kept as
 * explicit spine calls): networkGapResumeCensus, networkBufferedTraceDrains.
 *
 * The slots, in spine order, and why each observer sits there:
 *   - Admitted: after networkAdmitEpoch, before the section-timer baseline.  The satellite
 *     ids of no modelled constellation, and of SBAS, are counted on every processed epoch
 *     before any model reads its observations.
 *   - BeforeColumns: after networkReceiverPhaseBiasAllocation, before
 *     networkAssemblyRegisterColumns_.  The level-authority census runs after PASS A's
 *     CS-GF advance, before the registration's SkipEpoch (an empty-system epoch still gets its
 *     census row) and upstream of every withhold decision (it measures through withhold eras).
 *   - AfterClockQc: after SB_CLOCKUPD closes, before SB_ROSTER opens.  The phase-visible
 *     instrument runs after the epoch's last re-solve: it reads the fold capture of the epoch's workspace
 *     (the prior, kept to the epoch's end) and the solved border.  The covariance identity
 *     runs there too: the assembled rows are the ones the last solve took, and the exact coupling
 *     epoch still holds the border the last epoch left.
 *   - RosterTail: inside SB_ROSTER, after networkSignalRosterAudit.  The ledger emit's fold
 *     half needs the ledger's admitted machine the audit has just advanced (an admitted arc
 *     birth at this epoch does not exist before the audit).  The second phase channel's tail
 *     needs relevel.free_cause, which the PASS A drains have filled (no later tier writes it),
 *     and the elected phase-datum anchors.  The all-channel and multi-GNSS censuses need
 *     `present`, final here.  The parameters-as-armed and contributions-as-armed tables are
 *     written once, after the first emitted epoch.
 *   - FrameDiag: inside SB_FRAMEDIAG, after networkBlockBaardaPredict and
 *     networkCongruencePredict, before SB_STASH_STATUS.  Predict-then-update: each family's
 *     and station's sigma0 through the previous epoch is frozen before the census's rider
 *     feeds this epoch, so a block cannot standardize itself away.  The stash's epoch-status
 *     row reads the post-fit sigma0 and the prefit-census scalars these rows fill in.
 *   - StashTail: inside SB_STASH_STATUS, after networkClockLevelMonitor, before
 *     networkBufferedTraceDrains.  The carry-state drain is the first point after every row
 *     source has run: the leveling harvest and the gap prune (SB_LEVELING), the T4 / T3
 *     refloats (SB_RAIM) and the phase-anchor carry re-reference (the datum block).  The
 *     wind-up arc trace reads the accumulators the epoch's models advanced; it shares no state.
 *     The fast solve's shadow (networkFastSolveShadow) takes the solve's hand-over, which needs the harvest's and the
 *     post-fit screens' last word on every arc.
 *     The wet-delay alarm (networkZwdClimatologyAlarm) reads the wet delay the leveling harvest
 *     stashed and sits before the live record, which prints its reading.
 *     The live record (networkLiveRecord) is the slot's last row: every disposition note and
 *     every event of the epoch, the other rows' included, has been noted when it writes the
 *     epoch's line.
 *
 * The order constraints within a slot (the table is walked top to bottom):
 *   - RosterTail: the parameters-as-armed table before the contributions-as-armed table
 *     (their log tables and run-manifest records are read in that order).  The other five
 *     share no state; their counters, lines and ARC events keep the table's interleaving.
 *   - FrameDiag:
 *     - networkPostfitSigma0 before networkMdbFlush: the MDB's scaled variant needs this
 *       epoch's per-family sigma0 (read earlier it applies the previous epoch's inflation).
 *     - networkShSpectrum and networkStationBlock: the reduced shared-normal spectrum
 *       and its station-side companion, kept beside the post-fit pass.
 *     - networkPrefitCensus before networkRedundancyCensus: the prefit walk is the free tier
 *       the redundancy census escalates from, and it writes the epoch-status scalars.
 *     - networkRedundancyCensus before networkBlockBaardaEmit, networkCongruenceEmit,
 *       networkMdbFlush and networkVcfFlush (it feeds their accumulators, which they drain;
 *       the variance factor's rows come only from its sweep; the MDB join compares
 *       its per-epoch row counts), and before networkRhsAttribution (a flight-recorder trip
 *       forces a full sweep, and the trip predicate is the attribution's own unconsumed
 *       window test, read before the attribution advances rhs_attrib_done).
 *     - networkBlockBaardaEmit and networkCongruenceEmit: free relative to each other (the
 *       separability join was resolved at the sweep site); kept.
 *     - networkDatumGraphCensus: free within the slot (no shared accumulator); kept last
 *       among the censuses, ahead of the attribution rows that consume the trip predicate.
 *     - networkRhsAttribution, then networkRhsAttribTrip last: the flight recorder consumes a
 *       trip raised anywhere earlier this epoch and retains this epoch as the next trip's
 *       "before" frame, so a trip dump sees the kernel state every other row just read.
 * Every observer's output is byte-identical to the explicit calls it replaced,
 * so a row moves only with a gate of its own.
 */

#include <array>
#include <cstddef>
#include <cstdint>

#include "network/driver/Epoch.hpp"   // NetworkEpochObserver

namespace GnssProcessor {

struct NetworkRun;

/// A spine point at which observers run (spine order; see the file comment for each).
enum class NetworkObserverSlot : std::uint8_t {
    Admitted,       ///< After the admission, before the section-timer baseline.
    BeforeColumns,  ///< After the receiver phase-bias allocation, before the column registration.
    AfterClockQc,   ///< After SB_CLOCKUPD closes, before SB_ROSTER opens.
    RosterTail,     ///< Inside SB_ROSTER, after the roster audit.
    FrameDiag,      ///< Inside SB_FRAMEDIAG, after the block-Baarda and congruence predict halves.
    StashTail,      ///< Inside SB_STASH_STATUS, after the clock-level monitor, before the buffered drains.
};

/// One row of the observer table.
struct NetworkEpochObserverRow {
    const char*          name;     ///< The seam's function name.
    const char*          what;     ///< What it measures, in a few words.
    const char*          home;     ///< The file the seam lives in (under src/core/).
    NetworkObserverSlot  slot;     ///< The spine point it runs at.
    NetworkEpochObserver observe;  ///< The seam (null for a recorder row).
    NetworkEpochRecorder record{nullptr};  ///< The recorder seam, or null.
};

/// The number of rows of @ref kNetworkEpochObservers.
inline constexpr std::size_t kNetworkEpochObserverCount = 34;

/// The observers in spine order (defined in network/driver/EpochObservers.cpp).
extern const std::array<NetworkEpochObserverRow, kNetworkEpochObserverCount> kNetworkEpochObservers;

/**
 * @brief Runs, in table order, every observer of @p slot.
 * @param run   The run (the observers write their own instrument state in it).
 * @param ep    The epoch, read only.
 * @param slot  The spine point the caller stands at.
 * @param[in,out] events The epoch's events; written: census, through the recorder rows.
 */
void networkObserveEpoch(NetworkRun& run, const NetworkEpoch& ep, NetworkObserverSlot slot, EpochEvents& events);

} // namespace GnssProcessor
