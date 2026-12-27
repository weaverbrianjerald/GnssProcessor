/**
 * @file EpochObservers.cpp
 * @brief The observer table, kNetworkEpochObservers: every measure-only per-epoch instrument
 *        of the network producer in spine order, with its slot, what it measures and its home
 *        file.  network/driver/EpochObservers.hpp states how to add a row,
 *        the slots and the order constraints.
 *
 * Each row's seam is declared in the header of its home file; a seam with a key tests it before
 * any work.
 */

#include "network/driver/EpochObservers.hpp"
#include "network/state/StationMemory.hpp"
#include "network/driver/EpochSchedule.hpp"   // networkEpochScheduleEdges
#include "network/ar/RingFix.hpp"   // networkRingFixNearNullMonitor

#include "network/state/Entities.hpp"
#include "network/diag/AmbStateTrace.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/qc/BlockBaarda.hpp"
#include "network/assembly/ChannelAll.hpp"
#include "network/qc/Congruence.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/solve/DatumGraph.hpp"
#include "network/diag/FrameDiag.hpp"
#include "network/emit/LedgerEmit.hpp"
#include "network/diag/LiveRecord.hpp"
#include "network/carry/LevelAuthority.hpp"
#include "network/qc/Mdb.hpp"
#include "network/qc/Vcf.hpp"
#include "network/assembly/MultiGnss.hpp"
#include "network/assembly/ParamInventory.hpp"
#include "network/diag/CovarianceIdentity.hpp"   // networkCovarianceIdentity
#include "network/diag/PhaseVisibleDiag.hpp"
#include "network/qc/PrefitCensus.hpp"
#include "network/qc/RedundancyCensus.hpp"
#include "network/qc/RhsAttrib.hpp"
#include "network/assembly/SecondPhaseScope.hpp"
#include "network/diag/StationBlock.hpp"
#include "network/diag/WindupArcs.hpp"
#include "network/diag/FastSolveShadow.hpp"   // networkFastSolveShadow
#include "network/solve/SolveHandOver.hpp"   // networkSolveHandOverCheck
#include "network/carry/ZwdBirthPrior.hpp"   // networkZwdClimatologyAlarm
#include "network/carry/StationPositionPrior.hpp"   // networkStationPositionTrace

namespace GnssProcessor {

using Slot = NetworkObserverSlot;

const std::array<NetworkEpochObserverRow, kNetworkEpochObserverCount> kNetworkEpochObservers = {{
    // ---- Admitted: after the admission ----
    {"networkParamInventoryNoteSatellites", "satellite ids of no modelled constellation, and SBAS",
     "network/assembly/ParamInventory.cpp", Slot::Admitted, &networkParamInventoryNoteSatellites},
    {"networkStationMemoryColdStartEvent", "a resume refused for the station memory: the cold start's seam event",
     "network/state/StationMemory.cpp", Slot::Admitted, &networkStationMemoryColdStartEvent},
    {"networkEpochScheduleEdges", "the union schedule's epochs without the clock datum station: both edges",
     "network/driver/EpochSchedule.cpp", Slot::Admitted, &networkEpochScheduleEdges},
    // ---- BeforeColumns: after PASS A and the receiver phase-bias allocation ----
    {"networkLevelAuthorityCensus", "level-authority census (LV-6)",
     "network/carry/LevelAuthority.cpp", Slot::BeforeColumns, &networkLevelAuthorityCensus},
    {"networkSolveHandOverNote", "the arcs the slip tests freed, for the hand-over's arc starts",
     "network/solve/SolveHandOver.cpp", Slot::BeforeColumns, &networkSolveHandOverNote},
    // ---- AfterClockQc: after the epoch's last re-solve ----
    {"networkPhaseVisibleMonitor", "phase-visible consistency",
     "network/diag/PhaseVisibleDiag.cpp", Slot::AfterClockQc, &networkPhaseVisibleMonitor},
    {"networkCovarianceIdentity", "the wet delay's variance against one honest step from the last epoch",
     "network/diag/CovarianceIdentity.cpp", Slot::AfterClockQc, &networkCovarianceIdentity},
    // ---- RosterTail: after the roster audit ----
    {"networkLedgerEmitFold", "ledger emit, fold half",
     "network/emit/LedgerEmit.cpp", Slot::RosterTail, &networkLedgerEmitFold},
    {"networkSecondPhaseEpochTail", "second phase channel, epoch tail",
     "network/assembly/SecondPhaseScope.cpp", Slot::RosterTail, &networkSecondPhaseEpochTail},
    {"networkChannelAllEpoch", "all-channel census, epoch tail",
     "network/assembly/ChannelAll.cpp", Slot::RosterTail, &networkChannelAllEpoch},
    {"networkMultiGnssEpoch", "second-constellation census",
     "network/assembly/MultiGnss.cpp", Slot::RosterTail, &networkMultiGnssEpoch},
    {"networkParamInventoryEpochTail", "parameters as armed, once",
     "network/assembly/ParamInventory.cpp", Slot::RosterTail, &networkParamInventoryEpochTail},
    {"networkContributionsEpochTail", "contributions as armed, once",
     "network/assembly/Contributions.cpp", Slot::RosterTail, &networkContributionsEpochTail},
    {"networkRingFixNearNullMonitor", "near-null signature of the held chords (measure-only)",
     "network/ar/RingFixSeams.cpp", Slot::RosterTail, &networkRingFixNearNullMonitor},
    // ---- FrameDiag: after the two predict halves, before the stash ----
    {"networkPostfitSigma0", "post-fit sigma0 and the residual traces (P1-3/P1-4)",
     "network/diag/FrameDiag.cpp", Slot::FrameDiag, &networkPostfitSigma0},
    {"networkShSpectrum", "reduced shared-normal spectrum",
     "network/diag/FrameDiag.cpp", Slot::FrameDiag, &networkShSpectrum},
    {"networkStationBlock", "per-station local-block audit",
     "network/diag/StationBlock.cpp", Slot::FrameDiag, &networkStationBlock},
    {"networkPrefitCensus", "prefit census, seed-birth tripwire, topology ledger",
     "network/qc/PrefitCensus.cpp", Slot::FrameDiag, nullptr, &networkPrefitCensus},
    {"networkRedundancyCensus", "redundancy / testability census",
     "network/qc/RedundancyCensus.cpp", Slot::FrameDiag, nullptr, &networkRedundancyCensus},
    {"networkBlockBaardaEmit", "block-Baarda drain",
     "network/qc/BlockBaarda.cpp", Slot::FrameDiag, &networkBlockBaardaEmit},
    {"networkCongruenceEmit", "station-congruence drain",
     "network/qc/Congruence.cpp", Slot::FrameDiag, &networkCongruenceEmit},
    {"networkMdbFlush", "MDB drain",
     "network/qc/Mdb.cpp", Slot::FrameDiag, &networkMdbFlush},
    {"networkVcfFlush", "per-class variance factor drain",
     "network/qc/Vcf.cpp", Slot::FrameDiag, &networkVcfFlush},
    {"networkDatumGraphCensus", "structural S-basis dimension census",
     "network/solve/DatumGraph.cpp", Slot::FrameDiag, &networkDatumGraphCensus},
    {"networkRhsAttribution", "reduced-RHS attribution window",
     "network/qc/RhsAttrib.cpp", Slot::FrameDiag, &networkRhsAttribution},
    {"networkRhsAttribTrip", "flight recorder (INC-5)",
     "network/qc/RhsAttrib.cpp", Slot::FrameDiag, &networkRhsAttribTrip},
    // ---- StashTail: after every carry-state row source ----
    {"networkAmbStateTrace", "carry-state trace drain (RF-1 7.4)",
     "network/diag/AmbStateTrace.cpp", Slot::StashTail, &networkAmbStateTrace},
    {"networkChainFrameObserve", "eq34 chain-frame observatory and receiver phase-bias trace",
     "network/solve/ChainFrame.cpp", Slot::StashTail, &networkChainFrameObserve},
    {"networkEntitiesReachSample", "the entity tables' reach sampler",
     "network/state/Entities.cpp", Slot::StashTail, &net::networkEntitiesReachSample},
    {"networkWindupArcsTrace", "the stations' wind-up accumulators per arc",
     "network/diag/WindupArcs.cpp", Slot::StashTail, &networkWindupArcsTrace},
    {"networkFastSolveShadow", "the satellite clocks solved alone on held values, against the network's",
     "network/diag/FastSolveShadow.cpp", Slot::StashTail, &networkFastSolveShadow},
    {"networkZwdClimatologyAlarm", "the wet delay against its climatology (median, largest, time beyond)",
     "network/carry/ZwdBirthPrior.cpp", Slot::StashTail, &networkZwdClimatologyAlarm},
    {"networkStationPositionTrace", "the carried station position offsets, every 10 epochs",
     "network/carry/StationPositionPrior.cpp", Slot::StashTail, &networkStationPositionTrace},
    {"networkSolveHandOverCheck", "what the solve hands on, taken and put back into its rows",
     "network/solve/SolveHandOver.cpp", Slot::StashTail, &networkSolveHandOverCheck},
    {"networkLiveRecord", "the live monitor's record, one line per epoch (last: every note is in)",
     "network/diag/LiveRecord.cpp", Slot::StashTail, &networkLiveRecord},
}};

void networkObserveEpoch(NetworkRun& run, const NetworkEpoch& ep, NetworkObserverSlot slot, EpochEvents& events) {
    for (const NetworkEpochObserverRow& row : kNetworkEpochObservers)
        if (row.slot == slot) {
            if (row.record) row.record(run, ep, events);
            else            row.observe(run, ep);
        }
}

} // namespace GnssProcessor
