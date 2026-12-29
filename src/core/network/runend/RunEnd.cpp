/**
 * @file RunEnd.cpp
 * @brief The run-end table, kNetworkRunEndReports: every run-end report of the network
 *        producer in print order, with what it reports and its home file,
 *        one row per subsystem, and the walk's two helpers.
 *        network/runend/RunEnd.hpp states how to add a row and the order constraints.
 *
 * The rows were written by scripts/nom_td_cut.py (TD1b) and regrouped by subsystem by
 * scripts/nom_td2_cut.py (TD2, proved by scripts/nom_td2_verify.py); since TD2 the table is
 * edited by hand under the rules of the header.  Each row's report is declared in the header of its home file, except
 * three: RingFix.hpp (RingFixSeams.cpp), SignalRoster.hpp (SignalRosterSites.cpp), SetupResult.hpp (SetupStations.cpp).
 */

#include "network/runend/RunEnd.hpp"

#include <spdlog/details/log_msg_buffer.h>
#include <spdlog/sinks/sink.h>
#include <spdlog/spdlog.h>

#include <string>
#include <vector>

// ---- The table (TD1b's generated region, regrouped by TD2; edited by hand since) ----

#include "network/runend/ClosedLoopRunEnd.hpp"
#include "network/runend/ReadmitRunEnd.hpp"
#include "network/runend/ResumeRunEnd.hpp"
#include "network/runend/RunArtifactsRunEnd.hpp"
#include "network/runend/RunTimingRunEnd.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/SolveStationsRunEnd.hpp"
#include "network/driver/EpochSchedule.hpp"   // networkEpochScheduleRunEnd
#include "network/assembly/SignalRoster.hpp"
#include "network/ar/AmbFloat.hpp"
#include "network/diag/AmbStateTrace.hpp"
#include "network/solve/AnchorHygiene.hpp"
#include "network/ar/ArLattice.hpp"
#include "network/ar/ArSuspect.hpp"
#include "network/assembly/BiasAdmission.hpp"
#include "network/qc/BlockBaarda.hpp"
#include "network/emit/BrdcWire.hpp"
#include "network/emit/PhaseFrameHold.hpp"
#include "network/assembly/CanonicalPairAdmission.hpp"
#include "network/assembly/SecondBandAdmission.hpp"
#include "network/assembly/BandIdentity.hpp"
#include "network/state/CarryDisposition.hpp"
#include "network/state/CarrySites.hpp"
#include "network/carry/CarryVceRunEnd.hpp"
#include "network/solve/ChainDatum.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/assembly/ChannelAll.hpp"
#include "network/solve/ClockAnchor.hpp"
#include "network/solve/ClockFollow.hpp"
#include "network/solve/ClockLevel.hpp"
#include "network/qc/ClockQc.hpp"
#include "network/qc/Congruence.hpp"
#include "network/qc/StationVerdict.hpp"
#include "network/qc/StationAsk.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/qc/StationReturn.hpp"
#include "network/qc/StationWayBack.hpp"
#include "network/qc/StationQuestion.hpp"
#include "network/qc/StationReturnChecks.hpp"
#include "network/qc/StationCommands.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/carry/Coupling.hpp"
#include "network/carry/CouplingExact.hpp"
#include "network/solve/DatumGraph.hpp"
#include "network/diag/DdFrac.hpp"
#include "network/emit/EmitStore.hpp"
#include "network/emit/LinkIono.hpp"
#include "network/solve/Estimator.hpp"
#include "network/assembly/ExtraBandScope.hpp"
#include "network/ar/FixedCycles.hpp"
#include "network/diag/FrameDiag.hpp"
#include "network/qc/GrossLos.hpp"
#include "network/solve/HandoverStransform.hpp"
#include "network/carry/Inject.hpp"
#include "network/carry/PhaseBiasDrift.hpp"   // networkPhaseBiasDriftRunEnd
#include "network/carry/InvariantCarryDriver.hpp"
#include "network/emit/LedgerEmit.hpp"
#include "network/carry/LevelAuthority.hpp"
#include "network/carry/LevelingCarryRunEnd.hpp"
#include "network/qc/Mdb.hpp"
#include "network/qc/Vcf.hpp"
#include "network/assembly/MeasurementAdmission.hpp"
#include "network/assembly/MultiGnss.hpp"
#include "network/slip/OraclePin.hpp"
#include "network/solve/SolveHandOver.hpp"
#include "network/ar/RingFix.hpp"
#include "network/ar/RingFixScreen.hpp"   // networkRingFixScreenRunEnd
#include "network/assembly/ParamInventory.hpp"
#include "network/assembly/ParamRegistry.hpp"
#include "network/carry/PhaseColourCarry.hpp"
#include "network/carry/ZwdBirthPrior.hpp"   // networkZwdBirthPriorRunEnd
#include "network/carry/StationPositionPrior.hpp"   // networkStationPositionRunEnd
#include "network/solve/PhaseDatum.hpp"
#include "network/solve/AnchorLevelHold.hpp"
#include "network/diag/CovarianceIdentity.hpp"   // networkCovarianceIdentityRunEnd
#include "network/diag/PhaseVisibleDiag.hpp"
#include "network/qc/PrefitCensus.hpp"
#include "network/qc/PriorResidual.hpp"
#include "network/ar/ProducerAr.hpp"
#include "network/qc/Raim.hpp"
#include "network/qc/RaimWithinEpoch.hpp"
#include "network/solve/RankGate.hpp"
#include "network/qc/RedundancyCensus.hpp"
#include "network/assembly/Responses.hpp"
#include "network/carry/RxClockCarry.hpp"
#include "network/carry/RxCodeBiasCarryRunEnd.hpp"
#include "network/solve/Sbasis.hpp"
#include "network/solve/SbasisCompletion.hpp"
#include "network/ar/SdEwlAr.hpp"
#include "network/assembly/SecondCodeScope.hpp"
#include "network/assembly/SecondPhaseScope.hpp"
#include "network/diag/ShDevVtec.hpp"
#include "network/assembly/SignalIntegrity.hpp"
#include "network/emit/SolPrep.hpp"
#include "network/diag/StationBlock.hpp"
#include "network/qc/WithinEpochCulprits.hpp"
#include "network/carry/ZwdCarry.hpp"
#include "network/emit/ClockEmitRebase.hpp"
#include "network/emit/EmitRebase.hpp"
#include "network/diag/FastSolveShadow.hpp"
#include "network/emit/FastProduct.hpp"
#include "network/solve/FastEngine.hpp"
#include "network/slip/CommonBandScope.hpp"
#include "network/state/Entities.hpp"
#include "network/slip/GfArcJump.hpp"
#include "network/slip/ThreeCarrier.hpp"
#include "network/slip/SlipOracle.hpp"
#include "network/slip/SlipQcRunEnd.hpp"
#include "network/slip/StopReturn.hpp"

namespace GnssProcessor {

// The reports in print order: {what it reports, its home file, the function}.
const std::array<NetworkRunEndRow, kNetworkRunEndReportCount> kNetworkRunEndReports = {{
    {"trace close: the estimability RUN row, then every trace stream closed",
     "network/runend/RunArtifactsRunEnd.cpp", networkTraceCloseRunEnd},
    {"run timing: the epoch-loop wall, the D0 and D0b section timers",
     "network/runend/RunTimingRunEnd.cpp", networkRunTimingRunEnd},
    {"the emit store: epochs emitted, skipped and withheld; heartbeats of a writer that never opened; "
     "the product contract round trip (B6); the steps the emitter declared, its continuity guard and its wander term",
     "network/emit/EmitStore.cpp", networkEmitStoreRunEnd},
    {"the link-ionosphere records: stations, epochs, links and the integer share by source (card NIW)",
     "network/emit/LinkIono.cpp", networkLinkIonoRunEnd},
    {"stations in the solve and the addStation PD rejections",
     "network/runend/SolveStationsRunEnd.cpp", networkSolveStationsRunEnd},
    {"the epoch schedule: the union's epochs, those without the clock datum station, their spans and returns",
     "network/driver/EpochSchedule.cpp", networkEpochScheduleRunEnd},
    {"the stops of the whole network: the wind-up accumulators walked through them, the arcs that ended",
     "network/slip/StopReturn.cpp", networkStopReturnRunEnd},
    {"the observability rank gate and the datum-direction ratio",
     "network/solve/RankGate.cpp", networkRankGateRunEnd},
    {"S-basis completion (SBC)",
     "network/solve/SbasisCompletion.cpp", networkSbasisCompletionRunEnd},
    {"the datum graph census",
     "network/solve/DatumGraph.cpp", networkDatumGraphRunEnd},
    {"within-epoch RAIM: the WE-CI screen and the T2 responses",
     "network/qc/RaimWithinEpoch.cpp", networkWithinEpochRaimRunEnd},
    {"the T2 culprit withhold on the DD carry: both ends of the hand-off",
     "network/qc/WithinEpochCulprits.cpp", networkWithinEpochCulpritWithholdRunEnd},
    {"the KP prior and the CB-ADM code-pair admission",
     "network/assembly/BiasAdmission.cpp", networkBiasAdmissionRunEnd},
    {"phase-anchor hygiene: handover, cold fallback, the anchor re-reference, eq34",
     "network/solve/AnchorHygiene.cpp", networkAnchorHygieneRunEnd},
    {"RAIM: the carried-phase pools and the re-host, the withhold era, the R2 station factor, the R4 rate hygiene, the isolated-arc refloat maturity gate",
     "network/qc/Raim.cpp", networkRaimRunEnd},
    {"the gross line-of-sight screen and its cold-start bound",
     "network/qc/GrossLos.cpp", networkGrossLosRunEnd},
    {"the flicker and gap signal integrity",
     "network/assembly/SignalIntegrity.cpp", networkSignalIntegrityRunEnd},
    {"the prior-residual census",
     "network/qc/PriorResidual.cpp", networkPriorResidualRunEnd},
    {"the redundancy and testability census",
     "network/qc/RedundancyCensus.cpp", networkRedundancyCensusRunEnd},
    {"Baarda MDB reliability",
     "network/qc/Mdb.cpp", networkMdbRunEnd},
    {"the per-class variance factor",
     "network/qc/Vcf.cpp", networkVcfRunEnd},
    {"the BlockFormal LOS-block census",
     "network/qc/BlockBaarda.cpp", networkBlockBaardaRunEnd},
    {"the station congruence screen",
     "network/qc/Congruence.cpp", networkCongruenceRunEnd},
    {"the station verdict: namings read and guarded, suspect, cleared and out edges, the withhold, the datum roles, rule K",
     "network/qc/StationVerdict.cpp", networkStationVerdictRunEnd},
    {"the station verdict's question: the count, the questions opened, their answers",
     "network/qc/StationAsk.cpp", networkStationAskRunEnd},
    {"the station verdict's question answered by the return's proof: the count, the questions, how their proofs ended",
     "network/qc/StationQuestion.cpp", networkStationQuestionRunEnd},
    {"the station verdict's return: station-users, settled, adopted, returned, unsettled, unstable, cold entries",
     "network/qc/StationReturn.cpp", networkStationReturnRunEnd},
    {"the return's three additions: up differences reported, operator's coordinates refused, proofs extended, place tests",
     "network/qc/StationReturnChecks.cpp", networkStationReturnChecksRunEnd},
    {"the way back of a station out for good: final edges, waits, retries, proven and abandoned stations",
     "network/qc/StationWayBack.cpp", networkStationWayBackRunEnd},
    {"the operator's commands to the station verdict: applied, refused, waiting",
     "network/qc/StationCommands.cpp", networkStationCommandsRunEnd},
    {"the earthquake response: groups, openings by route, refusals, re-solves, restarts, rejoins, the prominence check",
     "network/qc/StationOpen.cpp", networkStationOpenRunEnd},
    {"the prefit tier: census, fuse, seed births, topology, recorder, attribution",
     "network/qc/PrefitCensus.cpp", networkPrefitCensusRunEnd},
    {"the product-referenced admission of measurements",
     "network/assembly/MeasurementAdmission.cpp", networkMeasurementAdmissionRunEnd},
    {"the second-band admission",
     "network/assembly/SecondBandAdmission.cpp", networkSecondBandAdmissionRunEnd},
    {"the band identity check",
     "network/assembly/BandIdentity.cpp", networkBandIdentityRunEnd},
    {"the invariant carry driver: the PD-safe DD fold, the invariant carry, the D5 gate and its map misses",
     "network/carry/InvariantCarryDriver.cpp", networkInvariantCarryDriverRunEnd},
    {"the producer ambiguity-resolution search",
     "network/ar/ProducerAr.cpp", networkProducerArRunEnd},
    {"the producer AR search's suspect-corner mask",
     "network/ar/ArSuspect.cpp", networkArSuspectRunEnd},
    {"the producer AR search's lattice observatory",
     "network/ar/ArLattice.cpp", networkArLatticeRunEnd},
    {"the fixed-cycle fold",
     "network/ar/FixedCycles.cpp", networkFixedCyclesRunEnd},
    {"the carry-aware covariance mode",
     "network/solve/Estimator.cpp", networkCarryAwareCovarianceRunEnd},
    {"the SD pre-reduce EWL rows and integer fix",
     "network/ar/SdEwlAr.cpp", networkSdEwlRunEnd},
    {"slip QC: MW and LLI detections, re-level, wind-up, anchor-slip handovers, MW admission, IF-TD pairs and re-seed, datum stations, gaps, re-entry and the IF-TD reference gate",
     "network/slip/SlipQcRunEnd.cpp", networkSlipQcRunEnd},
    {"the phase-leveling carry: retirement families [A] to [D], the F3 local block, the response",
     "network/carry/LevelingCarryRunEnd.cpp", networkLevelingCarryRunEnd},
    {"the receiver-clock carry's jump gate (F3 block)",
     "network/carry/RxClockCarry.cpp", networkRxClockCarryRunEnd},
    {"warm resume: restores (frame, coupling regressors, dense border), then the resume and state-capture events (RTB-7, RS-2 to RS-9, the coupling capture)",
     "network/runend/ResumeRunEnd.cpp", networkResumeRunEnd},
    {"re-admission continuity",
     "network/runend/ReadmitRunEnd.cpp", networkReadmitRunEnd},
    {"the DD fractional-cycle trace's reference identity",
     "network/diag/DdFrac.cpp", networkDdFracReferenceRunEnd},
    {"the seam-scoped ZWD re-seed",
     "network/carry/ZwdCarry.cpp", networkZwdSeamRunEnd},
    {"the extra-band code deweight",
     "network/assembly/ExtraBandScope.cpp", networkExtraBandScopeRunEnd},
    {"the second code channel",
     "network/assembly/SecondCodeScope.cpp", networkSecondCodeScopeRunEnd},
    {"the second phase channel",
     "network/assembly/SecondPhaseScope.cpp", networkSecondPhaseScopeRunEnd},
    {"the common-band scope verdicts",
     "network/slip/CommonBandScope.cpp", networkCommonBandScopeRunEnd},
    {"slip QC: the arc-scoped GF jump trigger",
     "network/slip/GfArcJump.cpp", networkGfArcJumpRunEnd},
    {"slip QC: the three-carrier test",
     "network/slip/ThreeCarrier.cpp", networkThreeCarrierRunEnd},
    {"the LV-6 level-authority census",
     "network/carry/LevelAuthority.cpp", networkLevelAuthorityRunEnd},
    {"the sim-only oracle ambiguity pin",
     "network/slip/OraclePin.cpp", networkOraclePinRunEnd},
    {"the ring fix: decisions, holds, releases and the audit",
     "network/ar/RingFixSeams.cpp", networkRingFixRunEnd},
    {"the ring fix: the link ionosphere screen",
     "network/ar/RingFixScreen.cpp", networkRingFixScreenRunEnd},
    {"the in-run band-5 phase-bias drift",
     "network/carry/PhaseBiasDrift.cpp", networkPhaseBiasDriftRunEnd},
    {"the sim-only oracle slip response",
     "network/slip/SlipOracle.cpp", networkSlipOracleRunEnd},
    {"the eq34 chain datum: re-references, pin audit, seed round, slip-aware election",
     "network/solve/ChainDatum.cpp", networkChainDatumRunEnd},
    {"the eq34 chain frame: events by table row, certification, pin identity",
     "network/solve/ChainFrame.cpp", networkChainFrameRunEnd},
    {"the Iono-2 SH deviation carry",
     "network/diag/ShDevVtec.cpp", networkShDevCarryRunEnd},
    {"the carried receiver code biases and their family",
     "network/carry/RxCodeBiasCarryRunEnd.cpp", networkRxCodeBiasCarryRunEnd},
    {"the eq34 receiver phase bias carried in the station block",
     "network/carry/RxPhaseBiasCarry.cpp", networkRxPhaseBiasCarryRunEnd},
    {"the S-basis datum arms and the code-datum family arms",
     "network/solve/Sbasis.cpp", networkSbasisRunEnd},
    {"the CB-excursion guard (Phase 2.1)",
     "network/qc/ClockQc.cpp", networkCbExcursionRunEnd},
    {"frame diagnostics: the post-fit sigma0 and rows, the shared-normal spectrum trace",
     "network/diag/FrameDiag.cpp", networkFrameDiagRunEnd},
    {"the ZP station-block trace",
     "network/diag/StationBlock.cpp", networkStationBlockRunEnd},
    {"the fast solve's satellite clocks against the network's, by the age of the held values",
     "network/diag/FastSolveShadow.cpp", networkFastSolveShadowRunEnd},
    {"the fast process: the hand-overs it read and its satellite clocks against the network's",
     "network/solve/FastEngine.cpp", networkFastEngineRunEnd},
    {"the one product of two processes: the epochs the fast process wrote",
     "network/emit/FastProduct.cpp", networkFastProductRunEnd},
    {"the ambiguity vehicle and the joint-block PD-fallback bar",
     "network/ar/AmbFloat.cpp", networkAmbVehicleRunEnd},
    {"the phase datum: the held S-basis (RF-2), the prioritized drop and heal, the anchored-union gate and its drop edge",
     "network/solve/PhaseDatum.cpp", networkPhaseDatumRunEnd},
    {"the anchor-level hold of the phase datum (card ALD)",
     "network/solve/AnchorLevelHold.cpp", networkAnchorLevelHoldRunEnd},
    {"the ambiguity-state trace",
     "network/diag/AmbStateTrace.cpp", networkAmbStateTraceRunEnd},
    {"what each solve hands on, put back into its rows",
     "network/solve/SolveHandOver.cpp", networkSolveHandOverRunEnd},
    {"the emit-layer frame re-base",
     "network/emit/EmitRebase.cpp", networkEmitRebaseRunEnd},
    {"the clock emission re-base and frame hold",
     "network/emit/ClockEmitRebase.cpp", networkClockEmitRebaseRunEnd},
    {"satellite health (HLT) and clock-pivot handovers with their S-transform",
     "network/solve/HandoverStransform.cpp", networkHandoverStransformRunEnd},
    {"the Q3 guarded temporal anchor of the clock level",
     "network/solve/ClockAnchor.cpp", networkClockAnchorRunEnd},
    {"the held clocks that follow their measured steps",
     "network/solve/ClockFollow.cpp", networkClockFollowRunEnd},
    {"solution prep: the clock-runaway quarantine (RT0-5), the per-constellation sigma0 carve-out (RTA-10)"
     ", the per-signal wire fill",
     "network/emit/SolPrep.cpp", networkSolPrepRunEnd},
    {"the coupling carry, reinit sources (1g) and gauge projection (1f)",
     "network/carry/Coupling.cpp", networkCouplingRunEnd},
    {"the CTU level monitor",
     "network/solve/ClockLevel.cpp", networkClockLevelMonitorRunEnd},
    {"the native broadcast clock a priori (NBP)",
     "network/emit/BrdcWire.cpp", networkBrdcWireRunEnd},
    {"the phase-visible frame hold (ICL)",
     "network/emit/PhaseFrameHold.cpp", networkPhaseFrameHoldRunEnd},
    {"the phase-visible consistency (PVN)",
     "network/diag/PhaseVisibleDiag.cpp", networkPhaseVisibleRunEnd},
    {"the covariance identity between two epochs",
     "network/diag/CovarianceIdentity.cpp", networkCovarianceIdentityRunEnd},
    {"the exact coupling time update (CTU, WSX, SCL, SCL2)",
     "network/carry/CouplingExact.cpp", networkCouplingExactRunEnd},
    {"the LS-VCE carry-variance monitor and factor",
     "network/carry/CarryVceRunEnd.cpp", networkCarryVceRunEnd},
    {"the stations as set up: marker to ARP roster reduction (UPO) and ocean tide loading sources",
     "network/driver/SetupStations.cpp", networkStationSetupRunEnd},
    {"the parameter model as armed",
     "network/assembly/ParamRegistry.cpp", networkParamModelRunEnd},
    {"the receiver extra-band code delay, the troposphere gradients and parameters as armed (NOM N1)",
     "network/assembly/ParamInventory.cpp", networkParamInventoryRunEnd},
    {"contributions as armed (NOM N2a)",
     "network/assembly/Contributions.cpp", networkContributionsRunEnd},
    {"the signal roster: signals as planned (NOM N3a), the roster and the arc ledger (SID phase 1)",
     "network/assembly/SignalRoster.cpp", networkSignalRosterRunEnd},
    {"the roster's site census (NOM N3b)",
     "network/assembly/SignalRosterSites.cpp", networkSignalRosterSitesRunEnd},
    {"the pivot-frame clock noise (PFQ) and the fold's dispositions of the carried border (PRM 1b)",
     "network/state/CarryDisposition.cpp", networkCarryDispositionRunEnd},
    {"the carried references per site (PRM 2)",
     "network/state/CarrySites.cpp", networkCarrySitesRunEnd},
    {"the declared responses of the carried instances (PRM 3a)",
     "network/assembly/Responses.cpp", networkResponsesRunEnd},
    {"the phase-colour state (LGM)",
     "network/carry/PhaseColourCarry.cpp", networkPhaseColourRunEnd},
    {"the wet delay's birth row and its climatology alarm",
     "network/carry/ZwdBirthPrior.cpp", networkZwdBirthPriorRunEnd},
    {"the station position prior: rows, learned offsets, frame condition",
     "network/carry/StationPositionPrior.cpp", networkStationPositionRunEnd},
    {"the run manifest's complete record",
     "network/runend/RunArtifactsRunEnd.cpp", networkRunManifestCompleteRunEnd},
    {"flag rates, the run summary and the shared-product line",
     "network/runend/RunArtifactsRunEnd.cpp", networkRunSummaryRunEnd},
    {"the closed-loop integer-recovery harness",
     "network/runend/ClosedLoopRunEnd.cpp", networkClosedLoopRunEnd},
    {"entities as carried: the reach table of the entity tables",
     "network/state/Entities.cpp", net::networkEntitiesRunEnd},
    {"the event harness (fault injection)",
     "network/carry/Inject.cpp", networkInjectRunEnd},
    {"the canonical-pair admission (CPA)",
     "network/assembly/CanonicalPairAdmission.cpp", networkCanonicalPairRunEnd},
    {"the all-channel census (SID phase 6b)",
     "network/assembly/ChannelAll.cpp", networkChannelAllRunEnd},
    {"the second constellation (GAL)",
     "network/assembly/MultiGnss.cpp", networkMultiGnssRunEnd},
    {"the ledger-driven emission (SID phase 5a)",
     "network/emit/LedgerEmit.cpp", networkLedgerEmitRunEnd},
}};

} // namespace GnssProcessor

// ---- End of the table ----

namespace GnssProcessor {

int networkRunEndSections(const NetworkRunEndView& v,
                          std::initializer_list<NetworkRunEndReport> sections) {
    int verdict = 0;
    for (NetworkRunEndReport section : sections) {
        const int rc = section(v);
        if (rc != 0) verdict = rc;
    }
    return verdict;
}

namespace {

/// Holds the main-log messages one report writes, whole (time, thread, level, text), so
/// the walk can put the report's heading line ahead of them and then write each to the
/// logger's own sinks exactly as the logger would have.
class HeldRunEndLines final : public spdlog::sinks::sink {
public:
    void log(const spdlog::details::log_msg& msg) override { held.emplace_back(msg); }
    void flush() override {}
    void set_pattern(const std::string&) override {}
    void set_formatter(std::unique_ptr<spdlog::formatter>) override {}

    std::vector<spdlog::details::log_msg_buffer> held;
};

/// Writes one message to the logger's sinks, as spdlog::logger::sink_it_ does (the level
/// test of each sink, then the logger's flush policy).
void writeToSinks(const spdlog::logger& lg, const spdlog::details::log_msg& msg) {
    for (const spdlog::sink_ptr& sink : lg.sinks())
        if (sink->should_log(msg.level)) sink->log(msg);
    if (msg.level != spdlog::level::off && msg.level >= lg.flush_level())
        for (const spdlog::sink_ptr& sink : lg.sinks()) sink->flush();
}

/// The held lines, after the heading when the logger prints at info.
void writeHeld(const spdlog::logger& lg, const char* name,
               const std::vector<spdlog::details::log_msg_buffer>& held) {
    if (held.empty()) return;
    if (lg.should_log(spdlog::level::info)) {
        const std::string text = std::string("Network[run-end] ") + name;
        spdlog::details::log_msg heading(lg.name(), spdlog::level::info, text);
        heading.time = held.front().time;
        heading.thread_id = held.front().thread_id;
        writeToSinks(lg, heading);
    }
    for (const spdlog::details::log_msg_buffer& msg : held) writeToSinks(lg, msg);
}

} // namespace

int networkRunEndWithHeading(spdlog::logger& lg, const char* name,
                             const std::function<int()>& report) {
    auto holder = std::make_shared<HeldRunEndLines>();
    std::vector<spdlog::sink_ptr> sinks{holder};
    lg.sinks().swap(sinks);                  // the report writes to the holder
    int rc = 0;
    try {
        rc = report();
    } catch (...) {
        lg.sinks().swap(sinks);              // the logger's own sinks again
        writeHeld(lg, name, holder->held);
        throw;
    }
    lg.sinks().swap(sinks);
    writeHeld(lg, name, holder->held);
    return rc;
}

int networkRunEndCallRow(const NetworkRunEndRow& row, const NetworkRunEndView& v) {
    return networkRunEndWithHeading(*v.log, row.name, [&] { return row.report(v); });
}

} // namespace GnssProcessor
