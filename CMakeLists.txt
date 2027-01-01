cmake_minimum_required(VERSION 3.15)
# vcpkg stays in CLASSIC mode (packages under C:/vcpkg/installed, shared by both
# build trees and the IDE).  The repo-root vcpkg.json only pins the versions for the
# one-time per-machine install (docs/onboarding/01_setup.md); without this line its
# mere presence would flip the toolchain to manifest mode and rebuild every
# dependency inside each build tree.  Must precede project().
set(VCPKG_MANIFEST_MODE OFF CACHE BOOL "vcpkg classic mode; vcpkg.json is an install list only")
# C is REQUIRED (not optional): the vendored IAU SOFA library (third_party/sofa,
# used by the CIO frame transform — see the sofa target below) is ANSI C and
# will not build without the C language enabled.  Do not revert to "CXX" only.
project(GNSSProcessor CXX C)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The Python bindings module (gnss_processor_module) is built on Windows only: its
# suffix, import library and copy step are Windows forms.  The executables do not
# need Python on any platform.
if(WIN32)
    set(GNSS_PYTHON_MODULE ON)
else()
    set(GNSS_PYTHON_MODULE OFF)
endif()

# Third-party packages.  Windows takes them from the vcpkg tree at a fixed path;
# elsewhere cmake/UnixDependencies.cmake finds them through CMAKE_PREFIX_PATH.
if(WIN32)
    # Python 3.13 paths
    set(Python_EXECUTABLE "C:/Python313/python.exe")
    set(Python_INCLUDE_DIRS "C:/Python313/include")
    set(Python_LIBRARY_DIRS "C:/Python313/libs")
    set(Python_LIBRARIES "C:/Python313/libs/python313.lib")
    set(Python_ROOT_DIR "C:/Python313")
    set(PYBIND11_FINDPYTHON ON)
    set(Python_FIND_STRATEGY LOCATION)
    set(Python_FIND_REGISTRY NEVER)

    set(CMAKE_TOOLCHAIN_FILE "C:/vcpkg/scripts/buildsystems/vcpkg.cmake")

    find_package(Python REQUIRED)
    find_package(Eigen3 REQUIRED)
    find_package(spdlog REQUIRED)
    find_package(pybind11 CONFIG REQUIRED)
    find_package(GTest REQUIRED)
    find_package(netCDF REQUIRED)
    find_package(CURL REQUIRED)
    find_package(ZLIB REQUIRED)
else()
    include(cmake/UnixDependencies.cmake)
endif()

# OpenMP for Eigen matmul / solve parallelism.  Eigen detects the
# _OPENMP macro automatically and threads its dense BLAS-equivalent
# kernels.  Optional — linked only when the toolchain provides it.
find_package(OpenMP)

include_directories(${CMAKE_SOURCE_DIR}/include ${Python_INCLUDE_DIRS})

# Ensure optimized builds also emit debug info/PDBs for profiling
# Put near the top of your top-level CMakeLists.txt
if(MSVC)
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} /O2 /Zi")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2 /Zi")
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} /DEBUG")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /DEBUG")
else()
    # GCC and Clang.  -O2 as on Windows, not CMake's -O3.  -ffp-contract=off: GCC
    # otherwise fuses a*b+c into one rounding wherever it can, which the Windows
    # build does not do outside Eigen's own kernels.  -g1 keeps the line numbers for
    # stack traces and profiles; with full debug information the engine library alone is
    # 9 GB, and every program that links it waits on that.  Debug takes -g1 for the same reason.
    set(CMAKE_CXX_FLAGS_RELEASE "-O2 -g1 -DNDEBUG")
    set(CMAKE_CXX_FLAGS_DEBUG "-g1")
    add_compile_options(-ffp-contract=off)
endif()

# Instruction set.  AVX2 is the default build since 2026-11-07 (card AV2): the
# network loop is about 16 to 21 % shorter, and outputs move by the size of a
# neutral perturbation of the network (card NSP), so a baseline is valid only for
# the build it was made with.  Every machine that runs the binaries needs AVX2.
# GNSS_ARCH=SSE2 restores the compiler's default (the build before that date).
set(GNSS_ARCH "AVX2" CACHE STRING "Target instruction set: AVX2 (default) or SSE2")
set_property(CACHE GNSS_ARCH PROPERTY STRINGS AVX2 SSE2)
if(GNSS_ARCH STREQUAL "AVX2")
    if(MSVC)
        add_compile_options(/arch:AVX2)
    else()
        # /arch:AVX2 implies FMA, which Eigen's kernels then use; GCC needs it named.
        add_compile_options(-mavx2 -mfma)
    endif()
elseif(NOT GNSS_ARCH STREQUAL "SSE2")
    message(FATAL_ERROR "GNSS_ARCH must be AVX2 or SSE2, got '${GNSS_ARCH}'")
endif()
message(STATUS "GNSS_ARCH: ${GNSS_ARCH}")

# Eigen cuts a large matrix product into blocks that fit the processor's cache, and it
# reads the cache sizes when the program starts.  Other blocks add in another order, so
# a processor with a 48 KB first-level cache (AMD EPYC 9005; many Intel ones since 2021)
# gave other last bits than one with 32 KB.  Fixed sizes make every machine cut alike;
# these are the sizes of the machine on which the reference runs are made.
add_compile_definitions(
    EIGEN_NO_CPUID
    EIGEN_DEFAULT_L1_CACHE_SIZE=32768
    EIGEN_DEFAULT_L2_CACHE_SIZE=1048576
    EIGEN_DEFAULT_L3_CACHE_SIZE=17301504)

# Core library
add_library(gnss_core STATIC
    src/core/atmosphere/Troposphere.cpp
    src/core/atmosphere/Gpt3.cpp
    src/core/atmosphere/Vmf3.cpp
    src/core/atmosphere/Ionosphere.cpp
    src/core/atmosphere/IonexParser.cpp
    src/core/atmosphere/GlobalIonosphereMap.cpp
    src/core/atmosphere/SphericalHarmonicIonosphere.cpp
    src/core/atmosphere/MagneticField.cpp
    src/core/atmosphere/HigherOrderIonosphere.cpp
    src/core/config/GnssConfig.cpp
    src/core/config/NetworkConfigTypes.cpp
    src/core/config/GnssConfigLoad.cpp
    src/core/config/GnssConfigLoadNetwork.cpp
    src/core/config/GnssConfigNetworkPosture.cpp
    src/core/config/GnssConfigCombinations.cpp
    src/core/config/KnownConfigKeys.cpp
    src/core/config/SettingsInEffect.cpp
    src/core/config/RetiredConfigKeys.cpp
    src/core/logging/LogManager.cpp
    src/core/logging/GatedSink.cpp
    src/core/logging/CsvRotator.cpp
    src/core/logging/TraceFile.cpp
    src/core/network/diag/RunTraces.cpp
    src/core/products/ProductManager.cpp
    src/core/products/ProductParser.cpp
    src/core/products/RinexNavParser.cpp
    src/core/products/ProductCache.cpp
    src/core/products/ProductDiskCache.cpp
    src/core/math/TimeUtils.cpp
    src/core/math/StudentT.cpp
    src/core/math/PatchModel.cpp
    src/core/math/FieldRead.cpp
    src/core/math/PatchScan.cpp
    src/core/logging/KalmanFilterLogger.cpp
    src/core/logging/WlsLogger.cpp
	src/core/math/WlsEstimator.cpp
    src/core/common/PppUtils.cpp
	src/core/logging/TraceLogger.cpp
    src/core/corrections/GnssCorrections.cpp
    src/core/corrections/OceanTideModel.cpp
    src/core/corrections/OceanTideSource.cpp
    src/core/corrections/WindUpGapBridge.cpp
    src/core/filter/KalmanFilter.cpp
    src/core/filter/CovarianceAudit.cpp
    src/core/filter/CovarianceRounding.cpp
    src/core/filter/KalmanKernels.cpp
    src/core/filter/KalmanResidualQc.cpp
    src/core/filter/KalmanPostFitQc.cpp
    src/core/filter/KalmanOutlierResponse.cpp
    src/core/filter/Smoother.cpp
    src/core/filter/StateManager.cpp
    src/core/filter/StateManagerProcessNoise.cpp
    src/core/filter/StateManagerLayout.cpp
    src/core/filter/StateManagerFamilies.cpp
    src/core/filter/StateManagerIonoRowError.cpp
    src/core/filter/RxSatCodeBiasStore.cpp
    src/core/filter/RxSatCodeBiasLearning.cpp
    src/core/filter/ImuIntegrator.cpp
    src/core/filter/AmbiguityResolver.cpp
    src/core/filter/AmbiguityResolverWideLane.cpp
    src/core/filter/AmbiguityResolverSetup.cpp
    src/core/filter/WlReceiverScale.cpp
    src/core/filter/HeldMemory.cpp
    src/core/filter/FixingGateForms.cpp
    src/core/filter/InnovationIdentification.cpp
    src/core/filter/PostFitEventLog.cpp
    src/core/filter/PostFitScreenTrace.cpp
    src/core/filter/IlsCore.cpp
    src/core/filter/ResidualHistoryTracker.cpp
    src/core/measurement/MeasurementModel.cpp
    src/core/measurement/MeasurementModelStates.cpp
    src/core/measurement/MeasurementModelSeeds.cpp
    src/core/measurement/MeasurementModelRow.cpp
    src/core/measurement/ObservationEquation.cpp
    src/core/measurement/RowTrace.cpp
    src/core/measurement/UserParamView.cpp
    src/core/measurement/Seeds.cpp
    src/core/measurement/MeasurementModelVariance.cpp
    src/core/measurement/MeasurementModelDd.cpp
    src/core/measurement/MeasurementBuilder.cpp
    src/core/measurement/StateInitializer.cpp
    src/core/measurement/ReceiverBias.cpp
    src/core/measurement/BssdTransform.cpp
    src/core/measurement/BrsdTransform.cpp
    src/core/model/PppModel.cpp
    src/core/model/PppModelSignalSelection.cpp
    src/core/model/PppModelCanonicalSignals.cpp
    src/core/model/PppModelObservableForming.cpp
    src/core/model/StochasticModel.cpp
    src/core/model/Antenna.cpp
    src/core/model/SatAttitude.cpp
    src/core/rinex/RinexParser.cpp
    src/core/rinex/MultiRinexSync.cpp
    src/core/rtcm/RtcmParser.cpp
    src/core/rtcm/RtcmSsrDecoder.cpp
    src/core/rtcm/RtcmSignalMap.cpp
    src/core/rtcm/RtcmMsmDecoder.cpp
    src/core/rtcm/RtcmNavDecoder.cpp
    src/core/rtcm/LockTimeTracker.cpp
    src/core/common/CurlGlobalGuard.cpp
    src/core/sbf/SbfSignalMap.cpp
    src/core/sbf/SbfStreamReader.cpp
    src/core/sbf/SbfParser.cpp
    src/core/sbf/Meas3Decoder.cpp
    src/core/sbf/SubframeAssembler.cpp
    src/core/model/ModelGeometry.cpp
    src/core/model/Planetary.cpp
    src/core/app/Application.cpp
    src/core/app/PppSetup.cpp
    src/core/app/PppEpochSteps.cpp
    src/core/app/PppEpochUpdate.cpp
    src/core/app/PppEpochRecords.cpp
    src/core/app/PppRunEnd.cpp
    src/core/app/ApplicationBaseline.cpp
    src/core/app/ApplicationRealtime.cpp
    src/core/app/StopRequest.cpp
    src/core/app/ApplicationClosedLoopLive.cpp
    src/core/network/driver/ApplicationNetwork.cpp
    src/core/network/driver/ApplicationNetworkEpoch.cpp
    src/core/network/driver/Run.cpp
    src/core/network/driver/ProcessTime.cpp
    src/core/network/driver/EpochAdmission.cpp
    src/core/network/driver/EpochSchedule.cpp
    src/core/network/driver/ApplicationNetworkSetup.cpp
    src/core/network/driver/SetupIngest.cpp
    src/core/network/driver/SetupProducts.cpp
    src/core/network/driver/SetupStations.cpp
    src/core/network/driver/SetupProductSink.cpp
    src/core/network/driver/SetupUser.cpp
    src/core/app/ApplicationConsumerReplay.cpp
    src/core/app/ApplicationVirtualStation.cpp
    src/sim/RinexObsWriter.cpp
    src/core/app/ClosedLoopUser.cpp
    src/core/network/driver/ApplicationNetworkAssembly.cpp
    src/core/network/driver/Knobs.cpp
    src/core/network/driver/TimeWindows.cpp
    src/core/network/state/SnapshotFingerprint.cpp
    src/core/network/state/WarmResume.cpp
    src/core/network/state/Entities.cpp
    src/core/network/state/RunFields.cpp
    src/core/network/state/StateSnapshotWrite.cpp
    src/core/network/state/CouplingSnapshotTerm.cpp
    src/core/network/state/ChainMemory.cpp
    src/core/network/state/ClockStepMemory.cpp
    src/core/network/state/StationPositionMemory.cpp
    src/core/network/state/WideLaneMemory.cpp
    src/core/network/state/VerdictWindowMemory.cpp
    src/core/network/state/ProductMemory.cpp
    src/core/network/state/ScreenMemory.cpp
    src/core/network/state/OpenEdgeMemory.cpp
    src/core/network/state/StationJointMemory.cpp
    src/core/network/state/StationMemory.cpp
    src/core/network/state/BorderPrior.cpp
    src/core/network/state/BorderStash.cpp
    src/core/network/carry/LocalCarryHarvest.cpp
    src/core/network/assembly/SignalRoster.cpp
    src/core/network/assembly/SignalRosterSites.cpp
    src/core/app/EpochUpdateSupport.cpp
	src/core/slip/MwSlipDetector.cpp
	src/core/slip/MwSlipDetectorEpoch.cpp
	src/core/slip/MwSlipDetectorSample.cpp
	src/core/slip/MwSlipDetectorPairs.cpp
	src/core/slip/MwSlipDetectorStats.cpp
	src/core/slip/MwSlipDetectorQuery.cpp
	src/core/slip/MwSlipDetectorReset.cpp
	src/core/slip/MwSlipDetectorTrace.cpp
	src/core/slip/MwSlipDetectorZd.cpp
	# STAGED (not abandoned) — see header banners in include/slip/.
	#   IfPhaseSlipDetector: DD IF-phase pre-fit residuals; only valid for
	#     static sites with a precise a priori position — the NETWORK producer regime.
	#   GfSlipDetector: 2nd-order time-differenced GF; intended for high-rate
	#     (>=1 Hz) real-time slip *repair* alongside the MW detector, where
	#     ionospheric residual contamination of GF is small enough. Not yet
	#     wired in; the MW detector currently covers slip detection.
	# GfSlipDetector.cpp stays excluded until finished; IfPhaseSlipDetector.cpp is built (network).
	src/core/slip/IfPhaseSlipDetector.cpp
	src/core/slip/IfPhaseStagedUserPath.cpp
	#src/core/slip/GfSlipDetector.cpp
	src/core/slip/GraphicSlipDetector.cpp
	src/core/slip/EwlSlipDetector.cpp
	src/core/slip/SlipDetectorRegistry.cpp
	src/core/slip/CycleSlipManager.cpp
	src/core/slip/CycleSlipDetection.cpp
	src/core/slip/CycleSlipAdjudication.cpp
	src/core/slip/CycleSlipPivot.cpp
	src/core/slip/CycleSlipNonMwPasses.cpp
	src/core/slip/CycleSlipRepair.cpp
	src/core/slip/CycleSlipCounters.cpp
	src/core/slip/IonoVariabilityMonitor.cpp
	src/core/slip/TurboEditResolver.cpp
	src/core/slip/TurboEditChain.cpp
	src/core/slip/TurboEditAdjudication.cpp
	src/core/slip/TurboEditBridge.cpp
	src/core/slip/SoftLliBridge.cpp
	src/core/slip/JumpGapFitter.cpp
	src/core/slip/GfJumpWitness.cpp
	src/core/slip/PairStepDetector.cpp
	src/core/slip/SlipResetWatch.cpp
	src/core/slip/SlipBridgeKernel.cpp
	src/core/network/slip/RawObservables.cpp
	src/core/network/slip/SlipQc.cpp
	src/core/network/slip/GapResumeCensus.cpp
	src/core/network/slip/SlipOracle.cpp
	src/core/network/slip/CommonBandScope.cpp
	src/core/network/slip/GfArcJump.cpp
	src/core/network/slip/SatelliteStep.cpp
	src/core/network/slip/StationMove.cpp
	src/core/network/slip/HeldSide.cpp
	src/core/network/slip/StationMoveBlock.cpp
	src/core/network/slip/StationMoveField.cpp
	src/core/network/slip/StationMovePlace.cpp
	src/core/network/slip/StopReturn.cpp
	src/core/network/slip/ThreeCarrier.cpp
	src/core/network/slip/PassASlipScan.cpp
	src/core/network/slip/PassASlipDrains.cpp
    src/core/aiding/AidingSourceRegistry.cpp
    src/core/aiding/ImuAidingSource.cpp
    src/core/aiding/ZuptAidingSource.cpp
    src/core/aiding/AidingSourceManager.cpp
    src/core/products/DataDownloader.cpp
    src/core/products/NetrcFile.cpp
    src/core/products/ProductResolver.cpp
    src/core/products/PathResolver.cpp
    src/core/products/StationInfoFile.cpp
    src/core/products/StationCoordinates.cpp
    src/core/products/SsrCorrectionStore.cpp
    src/core/products/SignalDeclaration.cpp
    src/core/products/NetworkProductEmitter.cpp
    src/core/products/NetworkProductEmitterPrepass.cpp
    src/core/products/NetworkProductEmitterState.cpp
    src/core/products/PhaseVisibleStepTest.cpp
    src/core/products/PhaseStepClassTest.cpp
    src/core/products/WanderTerm.cpp
    src/core/products/ContractRunningCheck.cpp
    src/core/network/emit/EmitRebase.cpp
    src/core/network/emit/ClockEmitRebase.cpp
    src/core/products/NetworkProductIO.cpp
    src/core/products/NetworkStateSnapshot.cpp
    src/core/products/StateText.cpp
    src/core/products/LiveEphemerisStore.cpp
    src/core/products/BrdcClockApriori.cpp
    src/core/realtime/NtripClient.cpp
    src/core/realtime/NtripCredentials.cpp
    src/core/realtime/TcpClient.cpp
    src/core/realtime/RtcmStreamReader.cpp
    src/core/realtime/RealtimeStream.cpp
    src/core/network/driver/StreamAligner.cpp
    src/core/network/driver/StreamFrontEnd.cpp
    src/core/network/driver/Pace.cpp
    src/core/realtime/RealTimeEngine.cpp
    src/core/realtime/RealTimeEngineAdmit.cpp
    src/core/realtime/RealTimeEngineSsrDiag.cpp
    src/core/realtime/RealTimeEngineCovariance.cpp
    src/core/realtime/RealTimeEnginePredict.cpp
    src/core/realtime/RealTimeEnginePrepare.cpp
    src/core/realtime/RealTimeEngineUnrecorded.cpp
    src/core/realtime/RealTimeEngineGrossRows.cpp
    src/core/realtime/RealTimeEngineSlipQc.cpp
    src/core/realtime/RealTimeEngineTurboEdit.cpp
    src/core/realtime/RealTimeEngineThreeCarrier.cpp
    src/core/realtime/RealTimeEngineGfJump.cpp
    src/core/realtime/RealTimeEngineWindUpRestart.cpp
    src/core/realtime/RealTimeEngineSsrBreaks.cpp
    src/core/realtime/RealTimeEngineKeepHolds.cpp
    src/core/realtime/RealTimeEnginePhaseBiasStep.cpp
    src/core/realtime/RealTimeEngineEstimate.cpp
    src/core/realtime/RealTimeEngineNetworkAtmosphere.cpp
    src/core/realtime/RealTimeEngineDetachedHold.cpp
    src/core/realtime/RealTimeEngineAmbLevel.cpp
    src/core/realtime/RealTimeEngineRunEnd.cpp
    src/core/realtime/RealTimeEngineInit.cpp
    src/core/realtime/RealTimeEngineIngest.cpp
    src/core/realtime/RealTimeEngineStateSnap.cpp
    src/core/realtime/RtStateSnapshot.cpp
    src/core/realtime/PbDiscCarryLedger.cpp
    src/core/realtime/PbStepTranslateLedger.cpp
    src/core/realtime/DatumHold.cpp
    src/core/realtime/WindUpRestartResponse.cpp
    src/core/realtime/MarkKeep.cpp
    src/core/realtime/UnsettledFloat.cpp
    src/core/realtime/UserReadClock.cpp
    src/core/realtime/EphemerisJumpLedger.cpp
    src/core/realtime/AmbLevelCheck.cpp
    src/core/realtime/InnovationScreen.cpp
    src/core/realtime/GrossRowTest.cpp
    src/core/realtime/UnrecordedSatGate.cpp
    src/core/realtime/CodeBiasGap.cpp
    src/core/realtime/ThirdSignal.cpp
    src/core/realtime/RealTimeEngineCodeBiasGap.cpp
    src/core/realtime/RealTimeEngineScreen.cpp
    src/core/realtime/RealTimeEngineCarry.cpp
    src/core/realtime/ObsEpochBuffer.cpp
    src/core/realtime/PhaseCarry.cpp
    src/core/realtime/CarryClock.cpp
    src/core/realtime/RealTimeEngineArObserve.cpp
    src/core/realtime/ArObserve.cpp
    src/core/realtime/ConsumerSatTrace.cpp
    src/core/realtime/ConsumerTrace.cpp
    src/core/realtime/FloatPhaseScale.cpp
    src/core/realtime/NetworkIonoConstraint.cpp
    src/core/realtime/NetworkIonoFile.cpp
    src/core/realtime/NetworkZwdPrior.cpp
    src/core/realtime/VirtualStationRules.cpp
    src/core/realtime/NetworkRegionalWire.cpp
    src/core/realtime/NetworkEpochHandover.cpp
    src/core/realtime/PaceClock.cpp
    src/core/realtime/PacedFrames.cpp
    src/core/realtime/OutputAge.cpp
    src/core/realtime/ObsEpochAssembly.cpp
    src/core/realtime/RtcmLiveInput.cpp
    src/core/realtime/NetworkIonoSameEpoch.cpp
    src/core/realtime/NetworkIonoRowError.cpp
    src/core/realtime/NetworkIonoLocal.cpp
    src/core/filter/PivotManager.cpp
    src/core/filter/DdPivotManager.cpp
    src/core/filter/CovarianceReReference.cpp
    src/core/network/solve/NormalEquations.cpp
    src/core/network/solve/CovarianceProducts.cpp
    src/core/network/solve/OrderedProduct.cpp
    src/core/network/solve/NormalEquationsDetached.cpp
    src/core/network/solve/Estimator.cpp
    src/core/network/carry/InvariantCarryDriver.cpp
    src/core/network/solve/Sbasis.cpp
    src/core/network/solve/SolveHandOver.cpp
    src/core/network/solve/SolveHandOverFile.cpp
    src/core/network/solve/PivotElection.cpp
    src/core/network/assembly/ExtraBandScope.cpp
    src/core/network/assembly/SecondCodeScope.cpp
    src/core/network/assembly/SecondPhaseScope.cpp
    src/core/network/assembly/ChannelAll.cpp
    src/core/network/assembly/MultiGnss.cpp
    src/core/network/solve/PhaseDatum.cpp
    src/core/network/solve/PhaseAnchorEpoch.cpp
    src/core/network/solve/AnchorLevelHold.cpp
    src/core/network/slip/SlipFunnel.cpp
    src/core/network/solve/ChainDatum.cpp
    src/core/network/solve/ChainFrame.cpp
    src/core/network/solve/ChainChordTable.cpp
    src/core/network/solve/AnchorHygiene.cpp
    src/core/network/assembly/AprioriClockTrack.cpp
    src/core/network/assembly/SignalIntegrity.cpp
    src/core/network/assembly/MeasurementAdmission.cpp
    src/core/network/qc/Raim.cpp
    src/core/network/qc/RaimPriorChannel.cpp
    src/core/network/qc/ClockQc.cpp
    src/core/network/solve/ClockAnchor.cpp
    src/core/network/solve/ClockAnchorQClass.cpp
    src/core/network/solve/ClockStepMove.cpp
    src/core/network/solve/ClockFollow.cpp
    src/core/network/state/CarryDisposition.cpp
    src/core/network/state/CarrySites.cpp
    src/core/network/assembly/Responses.cpp
    src/core/network/solve/ClockLevel.cpp
    src/core/network/diag/FrameDiag.cpp
    src/core/network/qc/GrossLos.cpp
    src/core/network/diag/StationBlock.cpp
    src/core/network/solve/HandoverStransform.cpp
    src/core/network/assembly/RowClassify.cpp
    src/core/network/qc/RhsAttrib.cpp
    src/core/network/qc/PrefitCensus.cpp
    src/core/network/qc/RedundancyCensus.cpp
    src/core/network/qc/Mdb.cpp
    src/core/network/qc/Vcf.cpp
    src/core/network/solve/DatumGraph.cpp
    src/core/network/qc/BlockBaarda.cpp
    src/core/network/qc/Congruence.cpp
    src/core/network/qc/StationVerdict.cpp
    src/core/network/qc/StationAsk.cpp
    src/core/network/qc/StationQuestion.cpp
    src/core/network/qc/StationSecondProof.cpp
    src/core/network/qc/StationBar.cpp
    src/core/network/qc/StationReturn.cpp
    src/core/network/qc/StationReturnChecks.cpp
    src/core/network/qc/StationPlaceTest.cpp
    src/core/network/qc/StationWayBack.cpp
    src/core/network/qc/StationCommands.cpp
    src/core/network/qc/StationOpen.cpp
    src/core/network/qc/CongruenceSetup.cpp
    src/core/network/qc/PriorResidual.cpp
    src/core/network/emit/SolPrep.cpp
    src/core/network/emit/EmitStore.cpp
    src/core/network/emit/FastProduct.cpp
    src/core/network/emit/LinkIono.cpp
    src/core/network/emit/PbHold.cpp
    src/core/network/emit/BrdcWire.cpp
    src/core/network/emit/PhaseFrameHold.cpp
    src/core/network/emit/LedgerEmit.cpp
    src/core/network/diag/IonoDiag.cpp
    src/core/network/diag/DdFrac.cpp
    src/core/network/ar/SdEwlAr.cpp
    src/core/network/ar/SdEwlRows.cpp
    src/core/network/diag/ShDevVtec.cpp
    src/core/network/solve/StationEntry.cpp
    src/core/network/solve/SolveStations.cpp
    src/core/network/assembly/StationBuild.cpp
    src/core/network/assembly/IonoConstraintRows.cpp
    src/core/network/carry/LevelingCarry.cpp
    src/core/network/carry/PhaseColourCarry.cpp
    src/core/network/carry/RxClockCarry.cpp
    src/core/network/carry/RxCodeBiasCarry.cpp
    src/core/network/carry/RxPhaseBiasCarry.cpp
    src/core/network/carry/SlantIonoCarry.cpp
    src/core/network/assembly/StationAnchors.cpp
    src/core/network/assembly/StationCarry.cpp
    src/core/network/assembly/StationSplit.cpp
    src/core/network/assembly/StationRows.cpp
    src/core/network/assembly/LocalBirth.cpp
    src/core/network/assembly/SharedAdmission.cpp
    src/core/network/carry/ZwdCarry.cpp
    src/core/network/carry/ZwdBirthPrior.cpp
    src/core/network/carry/StationPositionPrior.cpp
    src/core/network/carry/ZwdEdge.cpp
    src/core/network/diag/ShHealth.cpp
    src/core/network/diag/Leveling.cpp
    src/core/network/diag/LiveRecord.cpp
    src/core/network/diag/StashStatus.cpp
    src/core/network/ar/ProducerAr.cpp
    src/core/network/ar/RingFix.cpp
    src/core/network/ar/RingFixSeams.cpp
    src/core/network/ar/RingFixHold.cpp
    src/core/network/ar/RingFixWindow.cpp
    src/core/network/ar/RingFixSignMemory.cpp
    src/core/network/ar/RingFixLock.cpp
    src/core/network/ar/RingFixLevelAgreement.cpp
    src/core/network/ar/RingFixLevelGuard.cpp
    src/core/network/ar/RingFixOpenLevel.cpp
    src/core/network/ar/RingFixScreen.cpp
    src/core/network/ar/RingFixStop.cpp
    src/core/network/ar/RingFixStopTest.cpp
    src/core/network/ar/RingFixStopStation.cpp
    src/core/network/ar/RingFixTreeEdge.cpp
    src/core/network/ar/RingFixTruthTree.cpp
    src/core/network/ar/RingFixDecide.cpp
    src/core/network/ar/RingFixWideLaneWindows.cpp
    src/core/network/ar/RingFixPostfit.cpp
    src/core/network/ar/ArSuspect.cpp
    src/core/network/ar/ArcGraph.cpp
    src/core/network/ar/ArcLife.cpp
    src/core/network/ar/ArCycleBasis.cpp
    src/core/network/ar/ArLattice.cpp
    src/core/network/ar/FixedCycles.cpp
    src/core/network/carry/InstallCarry.cpp
    src/core/network/carry/DdPriorBuild.cpp
    src/core/network/solve/SolveGlue.cpp
    src/core/network/solve/HeldStationSolutions.cpp
    src/core/network/solve/InverseColumns.cpp
    src/core/network/solve/StationResiduals.cpp
    src/core/network/solve/CodeBiasDatum.cpp
    src/core/network/solve/ClockDatum.cpp
    src/core/network/solve/RankGate.cpp
    src/core/network/solve/SbasisCompletion.cpp
    src/core/network/qc/RaimWithinEpoch.cpp
    src/core/network/qc/PostFitSlip.cpp
    src/core/network/qc/CrossSectionTest.cpp
    src/core/network/qc/LinkIonoScreen.cpp
    src/core/network/qc/PostFitCode.cpp
    src/core/network/qc/WithinEpochCulprits.cpp
    src/core/network/carry/LevelAuthority.cpp
    src/core/network/qc/Relevel.cpp
    src/core/network/runend/Teardown.cpp
    src/core/network/runend/RunTimingRunEnd.cpp
    src/core/network/runend/RunArtifactsRunEnd.cpp
    src/core/network/runend/SolveStationsRunEnd.cpp
    src/core/network/runend/ResumeRunEnd.cpp
    src/core/network/runend/ReadmitRunEnd.cpp
    src/core/network/runend/ClosedLoopRunEnd.cpp
    src/core/network/carry/LevelingCarryRunEnd.cpp
    src/core/network/carry/RxCodeBiasCarryRunEnd.cpp
    src/core/network/carry/CarryVceRunEnd.cpp
    src/core/network/carry/CarryVceApply.cpp
    src/core/network/slip/SlipQcRunEnd.cpp
    src/core/network/runend/RunEnd.cpp
    src/core/network/driver/EpochObservers.cpp
    src/core/network/carry/Inject.cpp
    src/core/network/assembly/CanonicalPairAdmission.cpp
    src/core/network/assembly/SecondBandAdmission.cpp
    src/core/network/assembly/BandIdentity.cpp
    src/core/network/assembly/BandIdentityThird.cpp
    src/core/network/state/ArcLedger.cpp
    src/core/network/state/StationParams.cpp
    src/core/network/solve/AnchorReentry.cpp
    src/core/network/slip/OraclePin.cpp
    src/core/network/slip/OraclePinSetup.cpp
    src/core/network/carry/Coupling.cpp
    src/core/network/carry/PhaseBiasQClass.cpp
    src/core/network/carry/PhaseBiasDrift.cpp
    src/core/network/carry/CouplingExact.cpp
    src/core/network/carry/CouplingAbsent.cpp
    src/core/network/carry/ClockClone.cpp
    src/core/network/carry/SharedHistory.cpp
    src/core/network/diag/PhaseVisibleDiag.cpp
    src/core/network/diag/CovarianceIdentity.cpp
    src/core/network/emit/PbHoldClone.cpp
    src/core/network/assembly/ParamRegistry.cpp
    src/core/network/assembly/ParamInventory.cpp
    src/core/network/assembly/Contributions.cpp
    src/core/network/diag/AmbStateTrace.cpp
    src/core/network/diag/WindupArcs.cpp
    src/core/network/diag/FastSolveShadow.cpp
    src/core/network/solve/FastSolve.cpp
    src/core/network/solve/FastEngine.cpp
    src/core/network/solve/FastRows.cpp
    src/core/network/ar/AmbFloat.cpp
    src/core/network/assembly/BiasAdmission.cpp
    src/core/filter/NeqAccumulator.cpp
    src/core/common/SignalBand.cpp
    src/core/common/GnssIdentity.cpp
    src/core/common/ParamRef.cpp
 "src/core/math/Coordinates.cpp" "src/core/math/Interpolate.cpp")
target_include_directories(gnss_core PUBLIC include)
# KalmanFilter.cpp emits more COFF sections than the default object format
# allows (template-heavy Eigen kernels); /bigobj raises the limit.  Side-effect
# free build flag (MSVC only).  ApplicationNetwork.cpp no longer needs it: the
# decomposition (INC-0..12) relocated the template-heavy epoch-loop body into the
# filter/Network* seams, shrinking the driver TU from ~14.7k to ~1.6k lines, back
# under the section limit.  ApplicationNetworkAssembly.cpp keeps it (the PASS-B
# per-station Eigen assembly still crosses the limit).  src/core/network/qc/RhsAttrib.cpp joined them when the
# attribution frame came to keep each station's LDLT factor and to take the epoch's station blocks by swap
# (C1128 in Debug, merge round 20 of int/2026-12-01).  src/core/filter/AmbiguityResolver.cpp joined them when the
# narrow-lane pair conditions took the covariance of the call (C1128 in Debug).
if(MSVC)
    set_source_files_properties(src/core/filter/KalmanFilter.cpp
        src/core/filter/AmbiguityResolver.cpp
        src/core/network/driver/ApplicationNetworkAssembly.cpp
        src/core/network/qc/RhsAttrib.cpp
        PROPERTIES COMPILE_FLAGS "/bigobj")
    # Every source of the library takes the flag, in a plain and in a unity build: two more came to 0.97 of the limit
    # in Debug.  The four entries above stay, because CMake leaves a source with this property out of the unity
    # batches: without them the batches of the engine would change.  A new source needs no entry.
    target_compile_options(gnss_core PRIVATE /bigobj)
endif()
target_link_libraries(gnss_core PUBLIC Eigen3::Eigen spdlog::spdlog netCDF::netcdf CURL::libcurl ZLIB::ZLIB)
if(WIN32)
    # ws2_32 is needed by the raw TCP client (winsock2).  No-op elsewhere.
    target_link_libraries(gnss_core PUBLIC ws2_32)
else()
    # On Windows nlohmann-json sits in vcpkg's one include directory and threads
    # need no library.
    target_link_libraries(gnss_core PUBLIC nlohmann_json::nlohmann_json Threads::Threads)
endif()
if(OpenMP_CXX_FOUND)
    target_link_libraries(gnss_core PUBLIC OpenMP::OpenMP_CXX)
    message(STATUS "OpenMP enabled — Eigen will parallelize dense matmul / solve.")
else()
    message(STATUS "OpenMP not found — Eigen kernels will run single-threaded.")
endif()

# ---------------------------------------------------------------------------
# Precompiled header (GNSS_PCH).  It holds only third-party and standard headers
# that most translation units include, and no project header, so a change to a
# project header (a new configuration key, say) never rebuilds it.  gnss_core
# builds it; the targets with gnss_core's compile definitions reuse it (the end
# of this file); gnss_tests builds its own with gtest.h added, because its
# definitions differ (GNSS_TEST_DATA_DIR and the GoogleTest import).  A source
# that compiles only with the option on is missing an include of its own.
# On by default since 2026-12-02: a full or configuration-header build takes 10 to
# 20 % less time, and the engine's outputs are byte-identical with it off and on.
# ---------------------------------------------------------------------------
option(GNSS_PCH "Precompile the third-party and standard headers (Eigen, spdlog, fmt, the standard library)" ON)
set(GNSS_PCH_HEADERS
    "<algorithm>" "<array>" "<chrono>" "<cmath>" "<cstddef>" "<cstdint>" "<cstdio>"
    "<cstdlib>" "<cstring>" "<deque>" "<filesystem>" "<fstream>" "<functional>"
    "<iomanip>" "<iterator>" "<limits>" "<map>" "<memory>" "<mutex>" "<numeric>"
    "<optional>" "<set>" "<sstream>" "<stdexcept>" "<string>" "<string_view>"
    "<tuple>" "<unordered_map>" "<utility>" "<vector>"
    "<Eigen/Dense>"
    "<fmt/format.h>"
    "<spdlog/spdlog.h>" "<spdlog/pattern_formatter.h>" "<spdlog/sinks/rotating_file_sink.h>"
    "<nlohmann/json_fwd.hpp>")
if(GNSS_PCH)
    target_precompile_headers(gnss_core PRIVATE ${GNSS_PCH_HEADERS})
endif()
message(STATUS "GNSS_PCH: ${GNSS_PCH}")

# ---------------------------------------------------------------------------
# Unity build of gnss_core (GNSS_UNITY, off by default).  CMake joins the sources,
# in their listed order, into batches of GNSS_UNITY_BATCH_SIZE, each compiled as one
# translation unit: the shared headers and the templates they instantiate are
# compiled once a batch instead of once a source.  A source whose internal names
# (an unnamed namespace, static, namespace-scope constants) collide with another
# source of its batch, or whose macros leak into the sources after it, is compiled
# on its own: those of GNSS_UNITY_EXCLUDE, and those scripts/unity_scan.py finds when a
# unity tree is configured, so that a new collision does not stop the build.  CMake also
# leaves out on its own the sources with a COMPILE_FLAGS property (the four /bigobj files
# above); the batches need /bigobj, which the whole library has.
# ---------------------------------------------------------------------------
option(GNSS_UNITY "Compile gnss_core as unity batches (one translation unit per batch)" OFF)
set(GNSS_UNITY_BATCH_SIZE 16 CACHE STRING "Sources per unity batch of gnss_core (GNSS_UNITY)")
set(GNSS_UNITY_EXCLUDE
    # BEGIN unity exclusions
    # windows.h (directly, or through curl/curl.h or winsock2.h): its macros leak
    src/core/app/ApplicationRealtime.cpp
    src/core/app/StopRequest.cpp
    src/core/realtime/TcpClient.cpp
    src/core/common/CurlGlobalGuard.cpp
    src/core/products/DataDownloader.cpp
    src/core/realtime/NtripClient.cpp
    # compiled again by the executables that link gnss_core: the library's copy stays
    # an object of its own, which the linker leaves out, as without unity batches
    src/core/math/Coordinates.cpp
    src/core/math/Interpolate.cpp
    # internal names that another source of the same batch also declares
    src/core/atmosphere/HigherOrderIonosphere.cpp
    src/core/logging/WlsLogger.cpp
    src/core/sbf/Meas3Decoder.cpp
    src/core/sbf/SubframeAssembler.cpp
    src/core/network/state/StationMemory.cpp
    src/core/products/PathResolver.cpp
    src/core/products/NetworkStateSnapshot.cpp
    src/core/products/BrdcClockApriori.cpp
    src/core/network/carry/InvariantCarryDriver.cpp
    src/core/network/assembly/Responses.cpp
    src/core/network/qc/Vcf.cpp
    src/core/network/solve/DatumGraph.cpp
    src/core/network/qc/Congruence.cpp
    src/core/network/qc/PriorResidual.cpp
    src/core/network/ar/RingFixPostfit.cpp
    src/core/network/ar/ArLattice.cpp
    src/core/network/ar/FixedCycles.cpp
    src/core/network/qc/PostFitCode.cpp
    src/core/network/assembly/Contributions.cpp
    # END unity exclusions
)
if(GNSS_UNITY)
    execute_process(
        COMMAND ${Python_EXECUTABLE} -B ${CMAKE_SOURCE_DIR}/scripts/unity_scan.py
                --root ${CMAKE_SOURCE_DIR} --batch ${GNSS_UNITY_BATCH_SIZE} --cmake --cache ${CMAKE_BINARY_DIR}/unity_scan.cache
        OUTPUT_VARIABLE GNSS_UNITY_FOUND OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE GNSS_UNITY_SCAN_RC)
    if(NOT GNSS_UNITY_SCAN_RC EQUAL 0)
        message(FATAL_ERROR "scripts/unity_scan.py failed (${GNSS_UNITY_SCAN_RC}): the unity batches are not checked")
    endif()
    foreach(unity_source IN LISTS GNSS_UNITY_FOUND)
        message(STATUS "GNSS_UNITY: compiled on its own, its internal names collide in its batch: ${unity_source}")
    endforeach()
    list(APPEND GNSS_UNITY_EXCLUDE ${GNSS_UNITY_FOUND})
    set_target_properties(gnss_core PROPERTIES UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE ${GNSS_UNITY_BATCH_SIZE})
    set_source_files_properties(${GNSS_UNITY_EXCLUDE} PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
endif()
message(STATUS "GNSS_UNITY: ${GNSS_UNITY} (batch ${GNSS_UNITY_BATCH_SIZE})")

# ---------------------------------------------------------------------------
# IAU SOFA (vendored, third_party/sofa) — standard ANSI-C astronomy library
# providing the CIO-based IAU 2000A/2006 celestial-to-terrestrial frame
# transform used by Planetary::celestialToTerrestrial (gated behind the
# estimation.enable_cio_frame flag).  This is the ONE sanctioned glob in this
# build: SOFA ships ~240 tiny .c files and gnss_core's own list stays explicit.
# Vendored verbatim so the build is self-contained (see third_party/sofa/README.md).
# Built as a separate static lib with warnings suppressed (third-party C).
# ---------------------------------------------------------------------------
file(GLOB SOFA_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sofa/*.c")
add_library(sofa STATIC ${SOFA_SOURCES})
target_include_directories(sofa PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sofa")
if(MSVC)
    target_compile_options(sofa PRIVATE /w)
else()
    target_compile_options(sofa PRIVATE -w)
endif()
target_link_libraries(gnss_core PUBLIC sofa)

# Bake the project root into the binary so PathResolver / GnssConfig
# can default files.internal_data_root to <project_root>/data without
# needing the user to set anything.  Public so dependents (gnss_tests,
# gnss_processor_module) inherit the same default.
target_compile_definitions(gnss_core PUBLIC GNSS_PROJECT_ROOT="${CMAKE_SOURCE_DIR}")

# Main executable (link against gnss_core only)
add_executable(gnss_processor src/main.cpp "src/core/math/Coordinates.cpp" "src/core/math/Interpolate.cpp")
target_link_libraries(gnss_processor PRIVATE gnss_core)
if(GNSS_PYTHON_MODULE)
    target_link_libraries(gnss_processor PRIVATE pybind11::pybind11)
endif()

# Standalone RTCM3 file diagnostic tool — decodes a captured dump and
# prints message-type counts, station coords, latest SSR per satellite,
# and MSM7 observation summary.  Useful for validating real Septentrio
# / IGS-RTS captures against the parser before going live.
add_executable(gnss_rtcm_diag src/tools/rtcm_diag.cpp)
target_link_libraries(gnss_rtcm_diag PRIVATE gnss_core)

# SBF capture inspector — block histogram + decoded MeasEpoch observation dump.
add_executable(gnss_sbf_diag src/tools/sbf_diag.cpp)
target_link_libraries(gnss_sbf_diag PRIVATE gnss_core)

# Meas3Ranges (4109) vs MeasEpoch (4027) cross-check on a dual-logged capture.
add_executable(gnss_meas3_xcheck src/tools/meas3_xcheck.cpp)
target_link_libraries(gnss_meas3_xcheck PRIVATE gnss_core)

# ATX coverage inspector — dump parsed PCO/PCV freq keys for a type pattern.
add_executable(gnss_atx_diag src/tools/atx_diag.cpp)
target_link_libraries(gnss_atx_diag PRIVATE gnss_core)

# Ocean tide loading inspector - SIF lookup, coefficient table and ENU displacement
# series from the production OceanTideModel (input of scripts/otl_compare/otl_gate.py).
add_executable(gnss_otl_diag src/tools/otl_diag.cpp)
target_link_libraries(gnss_otl_diag PRIVATE gnss_core)

# GNSS exam dataset simulator — synthesizes a multi-GNSS RINEX-3.04 observation
# file (+ truth answer key, in later milestones) for the GNSS/Geodesy qualifying
# exam, then verifies the processor recovers the injected truth.  Links
# gnss_core only; coupling to the verifier is out-of-process (writes RINEX, runs
# gnss_processor, diffs traces).  See C:/GnssSimulator/docs/DESIGN.md.
add_executable(gnss_simulator
    src/sim/main.cpp
    src/sim/SimConfig.cpp
    src/sim/SatClockError.cpp
    src/sim/ScriptedSlips.cpp
    src/sim/EphemerisProvider.cpp
    src/sim/TrajectoryGenerator.cpp
    src/sim/IonoDisturbance.cpp
    src/sim/OtlField.cpp
    src/sim/Verifier.cpp)
target_link_libraries(gnss_simulator PRIVATE gnss_core)

# Unit tests
enable_testing()
add_executable(gnss_tests
    tests/test_math_core.cpp
    tests/test_epoch_seek.cpp
    tests/test_leap_second_scale.cpp
    tests/test_atmosphere_models.cpp
    tests/test_gpt3_load_path.cpp
    tests/test_troposphere_mapping_label.cpp
    tests/test_site_displacement.cpp
    tests/test_phase_windup_sign.cpp
    tests/test_antenna_model.cpp
    tests/test_state_key_schema.cpp
    tests/test_covariance_rereference.cpp
    tests/network/test_network_emit.cpp
    tests/test_sh_ionosphere.cpp
    tests/network/test_network_product_io.cpp
    tests/network/test_support_solution_epoch_builder.cpp
    tests/network/test_stream_flag_roundtrip.cpp
    tests/network/test_stream_counter_roundtrip.cpp
    tests/network/test_stream_legend_tokens.cpp
    tests/network/test_stream_real_file_replay.cpp
    tests/network/test_stream_filed_counters.cpp
    tests/network/test_network_combined_sigma.cpp
    tests/test_rinex_nav_parser.cpp
    tests/test_brdc_clock_apriori.cpp
    tests/test_brdc_record_feed.cpp
    tests/test_brdc_wire_user.cpp
    tests/test_brdc_apriori_galileo.cpp
    tests/test_support_synthetic_nav.cpp
    tests/test_rinex_zero_sentinel.cpp
    tests/test_rinex_field_parse_identity.cpp
    tests/test_multi_rinex_sync_move.cpp
    tests/test_antenna_logger_once.cpp
    tests/test_antenna_coverage_index_identity.cpp
    tests/test_gpt3_parse_row_identity.cpp
    tests/test_rinex3_blank_prn.cpp
    tests/test_rinex3_event_record_skip.cpp
    tests/test_rinex3_phase_shift.cpp
    tests/test_rinex_header_seed_window.cpp
    tests/network/test_network_normal_equations.cpp
    tests/network/test_held_station_solutions.cpp
    tests/network/test_station_solution_kept.cpp
    tests/network/test_network_detached_fold.cpp
    tests/network/test_neq_station_prior_before_pd.cpp
    tests/network/test_neq_sparse_station_normals.cpp
    tests/network/test_network_conditional_variance_frame.cpp
    tests/network/test_neq_parallel_stages.cpp
    tests/network/test_covariance_products.cpp
    tests/network/test_census_sweep_once.cpp
    tests/network/test_ordered_product.cpp
    tests/network/test_harvest_coupling_parallel.cpp
    tests/network/test_shared_inverse_blocks.cpp
    tests/network/test_sbasis_bds_tgd1.cpp
    tests/network/test_sbasis_values_first.cpp
    tests/network/test_pd_safe_fold.cpp
    tests/network/test_carry_aware_covariance.cpp
    tests/test_w6_iono_constraint.cpp
    tests/network/test_sat_gf_extra_band_free.cpp
    tests/network/test_network_estimator.cpp
    tests/network/test_network_carry_vce.cpp
    tests/network/test_carry_vce_apply.cpp
    tests/test_residual_qc_wtest.cpp
    tests/network/test_pivot_frame_q.cpp
    tests/network/test_border_clone.cpp
    tests/network/test_network_zstore.cpp
    tests/network/test_network_arc_graph.cpp
    tests/network/test_network_arc_graph_oracles.cpp
    tests/network/test_network_arc_life.cpp
    tests/network/test_producer_ar_cycle_basis.cpp
    tests/network/test_ar_cycle_basis_config.cpp
    tests/network/test_network_ar_lattice.cpp
    tests/network/test_network_fixed_cycles.cpp
    tests/network/test_network_fixed_cycle_release.cpp
    tests/test_fixed_cycle_config.cpp
    tests/network/test_network_robust_stats.cpp
    tests/network/test_network_slip_qc.cpp
    tests/test_gap_reentry_relevel.cpp
    tests/network/test_gap_reentry_per_signal.cpp
    tests/test_gap_reentry_coresumed.cpp
    tests/test_tracker_modeled_first.cpp
    tests/network/test_signal_roster.cpp
    tests/network/test_signal_roster_plan.cpp
    tests/network/test_signal_roster_always_on.cpp
    tests/network/test_n3c_switches.cpp
    tests/network/test_net_small_defects.cpp
    tests/network/test_signal_roster_sites.cpp
    tests/network/test_arc_ledger.cpp
    tests/network/test_arc_ledger_typed_observe.cpp
    tests/network/test_ledger_anchor.cpp
    tests/test_ledger_reentry.cpp
    tests/test_ledger_emit.cpp
    tests/network/test_slip_oracle.cpp
    tests/test_if_phase_slip_detector.cpp
    tests/test_if_phase_wet_delay.cpp
    tests/test_patch_scan.cpp
    tests/test_field_read.cpp
    tests/test_if_phase_ref_gate_defaults.cpp
    tests/test_if_td_pair_width.cpp
    tests/test_if_td_reseed_on_flag.cpp
    tests/test_iftd_ref_arm_all.cpp
    tests/network/test_network_coupling.cpp
    tests/network/test_network_invariant_carry_driver.cpp
    tests/network/test_shdev_carry.cpp
    tests/network/test_rx_cb_carry.cpp
    tests/network/test_rx_pb_carry.cpp
    tests/network/test_ncq_rx_phase_bias_response.cpp
    tests/network/test_support_carried_family_states.cpp
    tests/network/test_ncq_code_bias_response.cpp
    tests/network/test_ncq_leveling_response.cpp
    tests/network/test_network_phase_datum.cpp
    tests/test_eq34_reattach_hygiene.cpp
    tests/test_signal_integrity.cpp
    tests/test_measurement_admission.cpp
    tests/test_measurement_model_prepass.cpp
    tests/test_sat_bias_seed_clock.cpp
    tests/network/test_redundancy_census.cpp
    tests/network/test_network_mdb.cpp
    tests/network/test_network_vcf.cpp
    tests/network/test_block_baarda.cpp
    tests/network/test_block_baarda_estimable.cpp
    tests/network/test_network_gross_los.cpp
    tests/network/test_network_gross_los_cold_bound.cpp
    tests/network/test_gross_los_emit_edges.cpp
    tests/network/test_gross_los_tested_edges.cpp
    tests/network/test_station_residuals_once.cpp
    tests/network/test_resolve_stations_parallel.cpp
    tests/network/test_station_congruence.cpp
    tests/network/test_prior_residual_census.cpp
    tests/network/test_producer_ar_trace.cpp
    tests/test_prefit_census.cpp
    tests/network/test_network_bias_admission.cpp
    tests/network/test_network_rank_gate.cpp
    tests/network/test_network_raim_maturity_gate.cpp
    tests/network/test_network_sbasis_complete.cpp
    tests/network/test_pivot_election.cpp
    tests/test_datum_graph_census.cpp
    tests/network/test_station_block_audit.cpp
    tests/network/test_run_traces_open_set.cpp
    tests/test_card4_emit_rebase.cpp
    tests/network/test_clock_emit_rebase.cpp
    tests/network/test_clock_anchor.cpp
    tests/network/test_clock_anchor_q_class.cpp
    tests/network/test_network_zwd_birth_prior.cpp
    tests/network/test_network_station_position.cpp
    tests/network/test_network_station_position_return.cpp
    tests/network/test_station_position_memory.cpp
    tests/network/test_wide_lane_memory.cpp
    tests/network/test_verdict_window_memory.cpp
    tests/network/test_product_memory.cpp
    tests/network/test_screen_memory.cpp
    tests/network/test_open_edge_memory.cpp
    tests/network/test_saved_state_verdicts.cpp
    tests/network/test_station_joint_memory.cpp
    tests/network/test_network_station_verdict_back.cpp
    tests/network/test_network_station_verdict_week_roll.cpp
    tests/network/test_network_station_position_pull.cpp
    tests/network/test_clock_anchor_slip_clk.cpp
    tests/network/test_clock_follow.cpp
    tests/network/test_clock_step_move.cpp
    tests/network/test_clock_step_reading.cpp
    tests/network/test_sbasis_targets.cpp
    tests/network/test_clock_anchor_stop.cpp
    tests/network/test_clock_anchor_clock_share.cpp
    tests/network/test_clock_anchor_coupled_resolve.cpp
    tests/network/test_network_solprep_disc.cpp
    tests/test_eq34_consumer_integer.cpp
    tests/network/test_glonass_network_config.cpp
    tests/network/test_codebias_network_config.cpp
    tests/network/test_combined_sigma_scope_warning.cpp
    tests/network/test_rx_cb_datum_gauge.cpp
    tests/test_raim_carry_invariant_pool.cpp
    tests/test_phase_datum_handover.cpp
    tests/test_datum_station_slip_config.cpp
    tests/test_d5_corroborate_autoarm.cpp
    tests/test_h_heartbeat_rider.cpp
    tests/test_bia_receiver_records.cpp
    tests/network/test_iono_carry_config.cpp
    tests/network/test_network_process_noise_config.cpp
    tests/test_withhold_release_config.cpp
    tests/network/test_station_factor_config.cpp
    tests/network/test_level_authority.cpp
    tests/test_config_extends.cpp
    tests/test_config_combinations.cpp
    tests/test_known_config_keys.cpp
    tests/test_settings_in_effect.cpp
    tests/test_config_member_dump.cpp
    tests/test_config_signal_priorities.cpp
    tests/test_ambiguity_initial_std.cpp
    tests/test_retired_config_keys.cpp
    tests/test_sd_ewl_prereduce.cpp
    tests/network/test_sd_ewl_integer.cpp
    tests/network/test_sd_ewl_station_params.cpp
    tests/test_ssr_store_injection.cpp
    tests/test_corrections_clock_gap.cpp
    tests/test_support_ssr_store_fixture.cpp
    tests/test_realtime_seams.cpp
    tests/test_consumer_disc_carry.cpp
    tests/test_pb_step_translate.cpp
    tests/test_datum_change_hold.cpp
    tests/test_windup_restart_response.cpp
    tests/test_mark_keep.cpp
    tests/test_mark_keep_iono_free.cpp
    tests/test_unsettled_float.cpp
    tests/test_applied_correction.cpp
    tests/test_user_read_clock.cpp
    tests/test_ephemeris_jump.cpp
    tests/test_realtime_reaction_level_ephemeris.cpp
    tests/test_pb_emit_hold.cpp
    tests/test_pb_hold_phase_clock.cpp
    tests/network/test_pb_hold_trip_generation.cpp
    tests/test_pb_hold_smoothed.cpp
    tests/test_pb_hold_block.cpp
    tests/network/test_wsx_within_station_cross.cpp
    tests/test_phase_visible_monitor.cpp
    tests/test_pb_hold_presence.cpp
    tests/test_realtime_reaction_generation.cpp
    tests/test_realtime_reaction_records.cpp
    tests/test_pb_translation_premise.cpp
    tests/test_amb_level_check.cpp
    tests/test_amb_level_arc.cpp
    tests/test_amb_level_statistics.cpp
    tests/test_amb_level_band_scope.cpp
    tests/test_innovation_screen.cpp
    tests/test_gross_row_test.cpp
    tests/test_innovation_screen_engine.cpp
    tests/test_three_carrier_user_engine.cpp
    tests/test_gf_jump_user_engine.cpp
    tests/test_gf_jump_witness.cpp
    tests/test_gf_jump_witness_engine.cpp
    tests/test_pair_step_detector.cpp
    tests/test_pair_step_engine.cpp
    tests/test_slip_reset_watch.cpp
    tests/test_unrecorded_sat_gate.cpp
    tests/test_unrecorded_sat_gate_edges.cpp
    tests/test_code_bias_gap.cpp
    tests/test_code_bias_gap_antenna.cpp
    tests/test_receiver_trace_files.cpp
    tests/test_receiver_products_in_memory.cpp
    tests/test_disc_mark_scope.cpp
    tests/test_phase_visible_step_test.cpp
    tests/test_phase_step_class_test.cpp
    tests/test_unsettled_steps.cpp
    tests/test_continuity_guard.cpp
    tests/test_exact_epoch_time.cpp
    tests/test_consumer_sat_trace.cpp
    tests/test_consumer_sat_trace_one_buffer.cpp
    tests/test_ar_observe_search.cpp
    tests/test_ar_observe_trace.cpp
    tests/test_ar_observe_engine.cpp
    tests/test_ar_observe_config.cpp
    tests/test_ambiguity_resolver_setup.cpp
    tests/test_network_product_chain_token.cpp
    tests/test_network_product_reader_fields.cpp
    tests/test_consumer_trace.cpp
    tests/test_transforms.cpp
    tests/test_pivot_avoided_satellites.cpp
    tests/test_pivot_column_resolver.cpp
    tests/test_pivot_needs_state.cpp
    tests/test_pivot_keeps_held_pairs.cpp
    tests/test_covariance_guard.cpp
    tests/test_filter_core.cpp
    tests/test_rtcm.cpp
    tests/test_rtcm_ssr_phase_bias.cpp
    tests/test_ssr_reference_time.cpp
    tests/test_ssr_clock_orbit_pairing.cpp
    tests/test_ssr_orbit_clock_parts.cpp
    tests/test_ssr_bias_coverage.cpp
    tests/test_rtcm_stream_dating.cpp
    tests/test_epoch_cadence.cpp
    tests/test_realtime_defects.cpp
    tests/test_tcp_client_silence.cpp
    tests/test_ntrip_credentials.cpp
    tests/test_login_in_address.cpp
    tests/network/test_network_streaming.cpp
    tests/network/test_network_epoch_schedule.cpp
    tests/test_rtcm_logger_lifetime.cpp
    tests/test_safe_logger.cpp
    tests/test_trace_file.cpp
    tests/test_trace_logger_state.cpp
    tests/test_sbf.cpp
    tests/test_sbf_galileo_bgd.cpp
    tests/test_estimation_core.cpp
    tests/test_ils_core.cpp
    tests/test_ar_ils_core.cpp
    tests/test_ar_fixable_subset.cpp
    tests/test_ils_decorrelated_partial.cpp
    tests/test_wl_only_ffr.cpp
    tests/test_nl_search_row.cpp
    tests/test_ar_float_widelane.cpp
    tests/test_ar_wl_branch.cpp
    tests/test_ar_wl_newcomer_settle.cpp
    tests/test_ar_wl_fallback.cpp
    tests/test_ar_wl_receiver_scale.cpp
    tests/test_ar_wl_rounding.cpp
    tests/test_ar_wl_rounding_adds.cpp
    tests/test_ar_wl_rounding_alpha.cpp
    tests/test_ar_wl_rounding_scope.cpp
    tests/test_ar_wl_rounding_settle.cpp
    tests/test_ar_search_covariance_log.cpp
    tests/test_fixing_gate_forms.cpp
    tests/test_third_signal.cpp
    tests/test_third_signal_restart_scope.cpp
    tests/test_user_phase_colour.cpp
    tests/test_user_colour_column_gate.cpp
    tests/test_user_colour_dose.cpp
    tests/test_epoch_update_support.cpp
    tests/test_iono_pierce_point.cpp
    tests/test_iono_pivot_anchor.cpp
    tests/test_receiver_bias_stand_in.cpp
    tests/test_ewl_first.cpp
    tests/test_pair_conditions.cpp
    tests/test_pair_pivot_groups.cpp
    tests/test_small_call_scope.cpp
    tests/test_common_fraction_scope.cpp
    tests/test_pair_held_through_reference.cpp
    tests/test_pair_test_floor.cpp
    tests/test_innovation_identification.cpp
    tests/test_innovation_pivot_handover.cpp
    tests/test_innovation_iterate.cpp
    tests/test_innovation_unprompted.cpp
    tests/test_post_fit_event_log.cpp
    tests/test_postfit_screen_trace.cpp
    tests/test_ar_wl_branch_reasons.cpp
    tests/test_ar_wl_week_roll.cpp
    tests/test_ar_wl_arc_success_rate.cpp
    tests/test_ar_extra_signals.cpp
    tests/test_ar_hold_release.cpp
    tests/test_ar_arc_age.cpp
    tests/test_ar_search_pivot.cpp
    tests/test_held_memory.cpp
    tests/test_ar_hold_misfit.cpp
    tests/test_ar_qb_condition.cpp
    tests/test_ar_wlc_stage_table.cpp
    tests/test_ar_stage_group_pairs.cpp
    tests/test_ar_stage_report_fix.cpp
    tests/test_ar_stage_held_pairs_wide_lane.cpp
    tests/test_ar_fix_quality.cpp
    tests/test_ar_unheld_search.cpp
    tests/test_ar_fix_by_constellation.cpp
    tests/test_fixing_readout.cpp
    tests/test_float_phase_scale.cpp
    tests/test_network_iono_file.cpp
    tests/test_network_iono_file_read_edges.cpp
    tests/test_network_iono_file_typed_links.cpp
    tests/test_network_zwd_prior.cpp
    tests/test_user_carry.cpp
    tests/test_carry_clock.cpp
    tests/test_user_run_end_report.cpp
    tests/test_wander_term.cpp
    tests/test_contract_running_check.cpp
    tests/test_brdc_records_wire.cpp
    tests/test_network_zwd_file_block_read.cpp
    tests/test_virtual_station_rules.cpp
    tests/test_network_iono_wire.cpp
    tests/test_network_regional_wire.cpp
    tests/test_network_epoch_handover.cpp
    tests/test_long_skip_reaction.cpp
    tests/test_live_rehearsal_pace.cpp
    tests/test_closed_loop_live_user.cpp
    tests/test_obs_epoch_close.cpp
    tests/test_rtcm_live_user.cpp
    tests/test_network_iono_same_epoch.cpp
    tests/test_network_iono_nearest.cpp
    tests/test_network_iono_row_error.cpp
    tests/test_network_iono_local.cpp
    tests/test_iono_row_error_wiring.cpp
    tests/test_iono_row_error_repairs.cpp
    tests/test_kf_pseudo_update_repeat.cpp
    tests/test_fix_and_hold.cpp
    tests/test_signal_math.cpp
    tests/test_geometry.cpp
    tests/test_geometry_sat_pv_table.cpp
    tests/test_geometry_orbit_table_shared.cpp
    tests/test_stochastic_model.cpp
    tests/test_dd_innovation_state.cpp
    tests/test_dd_wet_delay_state.cpp
    tests/test_turbo_edit_resolver.cpp
    tests/test_soft_lli_bridge.cpp
    tests/test_cycle_slip_counters.cpp
    tests/test_aiding_source.cpp
    tests/test_smoother_frame.cpp
    tests/test_jump_gap_fitter.cpp
    tests/test_slip_bridge_kernel.cpp
    tests/network/test_relevel_bridge_v3.cpp
    tests/network/test_relevel_delta_bridge.cpp
    tests/test_planetary_cio.cpp
    tests/test_planetary_sun_frame.cpp
    tests/test_orbit_enhancements.cpp
    tests/test_noon_turn_attitude.cpp
    tests/test_eclipse_attitude.cpp
    tests/test_neq_accumulator.cpp
    tests/test_station_info.cpp
    tests/test_station_info_guards.cpp
    tests/test_station_info_psd.cpp
    tests/test_station_info_seasonal.cpp
    tests/test_station_info_lazy.cpp
    tests/test_station_info_scan_reuse.cpp
    tests/test_station_info_fast_scan.cpp
    tests/test_otl_sif_source.cpp
    tests/test_otl_translation.cpp
    tests/test_otl_grid_translation.cpp
    tests/test_otl_grid_check.cpp
    tests/test_eot20_phase_convention.cpp
    tests/test_corrections_pole_tide.cpp
    tests/test_antenna_radome_fallback.cpp
    tests/test_antenna_miss_warning.cpp
    tests/test_antenna_eccentricity.cpp
    tests/test_station_marker_to_arp.cpp
    tests/test_sif_apriori_arp.cpp
    tests/test_log_manager_init.cpp
    tests/test_gps_scale_stamp.cpp
    tests/test_product_cache_load_failure.cpp
    tests/test_product_file_letter_case.cpp
    tests/test_product_disk_cache.cpp
    tests/test_product_disk_cache_bulk_read.cpp
    tests/test_product_disk_cache_loads.cpp
    tests/test_product_cache_parse_options.cpp
    tests/test_sp3_duplicate_epochs.cpp
    tests/test_sp3_header_end.cpp
    tests/test_clk_header_end.cpp
    tests/test_klobuchar_header_only.cpp
    tests/test_antenna_satellite_index.cpp
    tests/test_satellite_pcv_azimuth.cpp
    tests/test_path_resolver_bias_file.cpp
    tests/test_ocean_grid_path.cpp
    tests/test_windup_census_config.cpp
    tests/test_windup_gap_bridge.cpp
    tests/test_windup_restart_response_config.cpp
    tests/test_windup_restart_targets.cpp
    tests/test_corrections_windup_continuity.cpp
    tests/network/test_network_param_registry.cpp
    tests/test_gnss_identity.cpp
    tests/test_param_ref.cpp
    tests/test_observation_equation.cpp
    tests/test_row_trace.cpp
    tests/test_seeds.cpp
    tests/test_gnss_identity_user.cpp
    tests/network/test_network_param_inventory.cpp
    tests/network/test_station_params.cpp
    tests/network/test_station_births.cpp
    tests/network/test_network_rx_extra_band_delay.cpp
    tests/network/test_network_contributions.cpp
    tests/network/test_service_mode_clock_refusals.cpp
    tests/network/test_loader_message_conditions.cpp
    tests/network/test_posture_user_colour_state.cpp
    tests/network/test_posture_phase_families.cpp
    tests/network/test_config_asked_vs_in_effect_network.cpp
    tests/network/test_config_asked_vs_in_effect_derived.cpp
    tests/network/test_run_manifest_toggles.cpp
    tests/network/test_network_knobs_lane_emit.cpp
    tests/network/test_network_knobs_epoch_driver.cpp
    tests/network/test_network_knobs_station_assembly.cpp
    tests/network/test_network_time_windows.cpp
    tests/network/test_network_layout_flags.cpp
    tests/network/test_network_epoch_contract.cpp
    tests/network/test_setup_nav_records.cpp
    tests/network/test_network_station_build.cpp
    tests/network/test_network_anchor_level_hold.cpp
    tests/network/test_network_harvest_layout.cpp
    tests/network/test_network_engine_spec.cpp
    tests/network/test_network_row_classify.cpp
    tests/network/test_raim_pool_data_rows_only.cpp
    tests/network/test_raim_prior_channel.cpp
    tests/network/test_station_residual_trace_row.cpp
    tests/network/test_network_rhs_attrib.cpp
    tests/network/test_network_rhs_attrib_refill.cpp
    tests/network/test_network_chord_float_reuse.cpp
    tests/network/test_process_time.cpp
    tests/network/test_ring_fix_readings_ahead.cpp
    tests/network/test_network_chain_trace_row_text.cpp
    tests/test_rhs_attrib_columns.cpp
    tests/test_rhs_attrib_local.cpp
    tests/test_phase_colour_state.cpp
    tests/network/test_exl_switch_on_resume.cpp
    tests/network/test_carry_disposition.cpp
    tests/network/test_carry_sites.cpp
    tests/network/test_loss_of_lock_digit.cpp
    tests/test_param_responses.cpp
    tests/test_zwd_seam_reseed_config.cpp
    tests/network/test_zwd_seam_reseed_q.cpp
    tests/network/test_carry_zwd_in_block.cpp
    tests/network/test_zwd_time_link_float_vehicle.cpp
    tests/network/test_zwd_couple_edge.cpp
    tests/network/test_ncq_zwd_response.cpp
    tests/network/test_bad_epoch_response.cpp
    tests/network/test_band_step_by_signal.cpp
    tests/network/test_band_own_step.cpp
    tests/network/test_unmeasured_return.cpp
    tests/network/test_third_signal_after_gap.cpp
    tests/network/test_carry_iono_in_block.cpp
    tests/network/test_carry_rx_clock_in_block.cpp
    tests/network/test_ncq_rx_clock_isb_response.cpp
    tests/test_resume_frame_restore.cpp
    tests/test_resume_pb_seam_mark.cpp
    tests/test_resume_border_restore.cpp
    tests/test_resume_coupling_restore.cpp
    tests/test_resume_datum_restore.cpp
    tests/test_rt_state_snapshot.cpp
    tests/test_rt_state_snapshot_latches.cpp
    tests/test_rt_state_snapshot_unrecorded.cpp
    tests/test_state_family.cpp
    tests/test_state_manager_process_noise.cpp
    tests/test_state_manager_families.cpp
    tests/test_rx_sat_code_bias_family.cpp
    tests/test_rx_sat_code_bias_key.cpp
    tests/test_rx_sat_code_bias_ref.cpp
    tests/test_rx_sat_code_bias_equation.cpp
    tests/test_rx_sat_code_bias_difference.cpp
    tests/test_rx_sat_code_bias_store.cpp
    tests/test_rx_sat_code_bias_learning.cpp
    tests/test_rx_sat_code_bias_config.cpp
    tests/test_rx_sat_code_bias_builtin_user.cpp
    tests/test_slant_ionosphere_presence.cpp
    tests/test_covariance_audit.cpp
    tests/test_symmetrize.cpp
    tests/test_kalman_complete_reset.cpp
    tests/test_kalman_pivot_detectors.cpp
    tests/test_kalman_qc_counters.cpp
    tests/test_ppp_epoch_work.cpp
    tests/test_ppp_week_roll.cpp
    tests/network/test_network_inject.cpp
    tests/network/test_network_inject_scenarios.cpp
    tests/network/test_network_inject_station_faults.cpp
    tests/network/test_network_inject_antenna_move.cpp
    tests/network/test_network_run_end.cpp
    tests/network/test_network_entities_records.cpp
    tests/network/test_network_epoch_observers.cpp
    tests/network/test_network_fast_solve.cpp
    tests/network/test_network_fast_engine.cpp
    tests/network/test_network_fast_product.cpp
    tests/network/test_network_fast_rows.cpp
    tests/network/test_network_solve_hand_over.cpp
    tests/network/test_network_solve_hand_over_file.cpp
    tests/network/test_slip_after_restart.cpp
    tests/network/test_network_live_record.cpp
    tests/network/test_network_sat_clock_event.cpp
    tests/network/test_network_iftd_sat_centre.cpp
    tests/network/test_satellite_step.cpp
    tests/network/test_station_move.cpp
    tests/network/test_held_side.cpp
    tests/network/test_station_move_block.cpp
    tests/network/test_station_move_field.cpp
    tests/network/test_station_move_place.cpp
    tests/network/test_if_slip_trace_row.cpp
    tests/network/test_network_apriori_clock_track.cpp
    tests/network/test_brdc_clock_no_hold.cpp
    tests/network/test_network_apriori_track_phase_clock_hold.cpp
    tests/network/test_network_phase_frame_hold.cpp
    tests/network/test_network_phase_frame_level_vote.cpp
    tests/network/test_network_phase_frame_quorum.cpp
    tests/network/test_network_chain_frame.cpp
    tests/network/test_network_solve_skip.cpp
    tests/network/test_network_we_choice.cpp
    tests/network/test_network_within_epoch_culprits.cpp
    tests/network/test_canonical_pair_admission.cpp
    tests/network/test_second_band_admission.cpp
    tests/network/test_band_identity_config.cpp
    tests/network/test_network_band_identity.cpp
    tests/network/test_band_identity_third.cpp
    tests/network/test_ring_fix_forget.cpp
    tests/network/test_inject_doppler_scale.cpp
    tests/network/test_oracle_pin.cpp
    tests/network/test_oracle_pin_frame.cpp
    tests/network/test_chain_arc_families.cpp
    tests/network/test_ring_fix.cpp
    tests/network/test_ring_fix_cascade.cpp
    tests/network/test_ring_fix_reattach.cpp
    tests/network/test_ring_fix_nn_guard.cpp
    tests/network/test_ring_fix_entry_revalidate.cpp
    tests/network/test_ring_fix_windup_parse.cpp
    tests/network/test_chain_memory.cpp
    tests/network/test_resume_station_memory_gate.cpp
    tests/network/test_station_entry.cpp
    tests/network/test_station_pd_rank_floor.cpp
    tests/network/test_network_station_verdict.cpp
    tests/network/test_network_station_return.cpp
    tests/network/test_network_station_return_variance.cpp
    tests/network/test_network_station_return_checks.cpp
    tests/network/test_network_station_place_test.cpp
    tests/network/test_network_station_ask.cpp
    tests/network/test_network_station_question.cpp
    tests/network/test_network_station_second_proof.cpp
    tests/network/test_network_station_bar.cpp
    tests/network/test_network_station_verdict_fraction.cpp
    tests/network/test_network_station_verdict_pull.cpp
    tests/network/test_network_station_verdict_restart.cpp
    tests/network/test_network_station_verdict_misfit.cpp
    tests/network/test_network_station_verdict_variance.cpp
    tests/network/test_network_station_way_back.cpp
    tests/network/test_network_station_commands.cpp
    tests/network/test_network_station_misfit.cpp
    tests/network/test_station_open_response.cpp
    tests/network/test_station_open_misfit.cpp
    tests/network/test_station_open_route_c_scale.cpp
    tests/network/test_station_open_since_event.cpp
    tests/network/test_station_memory.cpp
    tests/network/test_station_signal_lines.cpp
    tests/network/test_snapshot_fingerprint_pins.cpp
    tests/network/test_phase_family.cpp
    tests/network/test_ring_fix_nn_monitor.cpp
    tests/network/test_link_iono_screen.cpp
    tests/network/test_chain_named_rows.cpp
    tests/network/test_run_end_counts.cpp
    tests/network/test_ring_fix_resume.cpp
    tests/network/test_ring_fix_armed_line.cpp
    tests/network/test_ring_fix_hold_stages.cpp
    tests/network/test_ring_fix_nn_families.cpp
    tests/network/test_ring_fix_plant.cpp
    tests/network/test_ring_fix_sign_release.cpp
    tests/network/test_ring_fix_sign_memory.cpp
    tests/network/test_ring_fix_sign_class.cpp
    tests/network/test_ring_fix_frac_bound.cpp
    tests/network/test_ring_fix_window.cpp
    tests/network/test_network_ring_fix_lock.cpp
    tests/network/test_ring_fix_level_agreement.cpp
    tests/network/test_ring_fix_level_guard.cpp
    tests/network/test_ring_fix_open_level.cpp
    tests/network/test_network_ring_fix_stop.cpp
    tests/network/test_network_stop_return.cpp
    tests/network/test_ring_fix_stop_test.cpp
    tests/network/test_ring_fix_stop_station.cpp
    tests/network/test_ring_fix_tree_edge.cpp
    tests/network/test_ring_fix_truth_tree.cpp
    tests/network/test_ring_fix_time_keys.cpp
    tests/network/test_ring_fix_withheld_epoch.cpp
    tests/network/test_held_first_by_life.cpp
    tests/network/test_phase_family_codes.cpp
    tests/network/test_phase_family_v2.cpp
    tests/network/test_rx_extra_band_delay_q.cpp
    tests/network/test_rx_gf_datum.cpp
    tests/network/test_rx_code_bias_stand_in_network.cpp
    tests/network/test_phase_bias_q_class.cpp
    tests/network/test_phase_bias_drift.cpp
    tests/network/test_cascade_cut_certify.cpp
    tests/network/test_ring_fix_window_family.cpp
    tests/network/test_ring_fix_trace_row.cpp
    tests/network/test_ring_fix_cascade_tests.cpp
    tests/network/test_chain_forest_lead.cpp
    tests/network/test_chain_forest_highest.cpp
    tests/test_warm_resume_require.cpp
    tests/test_anchor_slip_handover.cpp
    tests/network/test_phase_gate_drop_edge.cpp
    tests/network/test_handover_stransform.cpp
    tests/network/test_handover_stransform_dense.cpp
    tests/test_mw_evidence_refloat.cpp
    tests/test_mw_pivot_reset.cpp
    tests/network/test_network_gf_arc_jump.cpp
    tests/network/test_network_gf_arc_jump_witness.cpp
    tests/network/test_network_gf_arc_jump_joint.cpp
    tests/network/test_network_gf_arc_jump_hybrid.cpp
    tests/network/test_network_gf_arc_jump_exact.cpp
    tests/network/test_network_gf_arc_jump_stations.cpp
    tests/network/test_network_slip_scan_stations.cpp
    tests/network/test_network_gf_slip_steps.cpp
    tests/network/test_network_gf_jump_satellite_step.cpp
    tests/network/test_gf_exact_norm_identity.cpp
    tests/network/test_network_three_carrier.cpp
    tests/network/test_network_postfit_slip.cpp
    tests/network/test_ring_fix_postfit_monitor.cpp
    tests/network/test_cross_section_test.cpp
    tests/network/test_cross_section_small.cpp
    tests/network/test_ring_fix_settle.cpp
    tests/network/test_ring_fix_wl_windows.cpp
    tests/network/test_network_postfit_code.cpp
    tests/network/test_network_ar_suspect.cpp
    tests/network/test_common_band_scope.cpp
    tests/network/test_network_mw_reflag.cpp
    tests/test_candidacy_usable.cpp
    tests/test_restored_arc_age.cpp
    tests/network/test_resume_carry_rebase.cpp
    tests/test_resume_emit_restore.cpp
    tests/test_resume_hold_restore.cpp
    tests/test_resume_station_restore.cpp
    tests/test_resume_signal_canon_restore.cpp
    tests/test_resume_rxcb_lin_restore.cpp
    tests/network/test_amb_float_vehicle.cpp
    tests/test_phase_held_basis.cpp
    tests/test_canonical_signal_latch.cpp
    tests/test_ppp_model_signal_selection.cpp
    tests/test_ppp_model_band_map.cpp
    tests/test_canonical_signal_station_scope.cpp
    tests/test_canonical_signal_code_follow.cpp
    tests/test_latch_bias_coverage.cpp
    tests/network/test_mw_detect_pair_scope.cpp
    tests/test_mw_detector_steps.cpp
    tests/test_mw_lli_slip_mask.cpp
    tests/test_mw_taken_lock_loss.cpp
    tests/test_mw_one_band_lock_loss.cpp
    tests/test_mw_zero_slip.cpp
    tests/test_pair_odds_gate.cpp
    tests/network/test_extra_band_code_sigma.cpp
    tests/network/test_extra_band_phase_sigma.cpp
    tests/network/test_network_second_code_scope.cpp
    tests/network/test_second_code_system_aware.cpp
    tests/network/test_second_phase_channel.cpp
    tests/network/test_channel_mode_all.cpp
    tests/network/test_galileo_network.cpp
    tests/test_code_datum_family.cpp
    tests/network/test_network_code_pin_single_leg.cpp
    tests/network/test_code_disc_skip_set_change.cpp
    tests/test_clock_level_carry.cpp
    tests/test_clock_index_sorted_runs.cpp
    tests/network/test_coupling_exact_update.cpp
    tests/network/test_network_covariance_identity.cpp
    tests/network/test_network_coupling_absent.cpp
    tests/network/test_coupling_row_flat_sums.cpp
    tests/network/test_carry_key.cpp
    tests/network/test_carry_key_hash.cpp
    tests/network/test_carried_id.cpp
    tests/network/test_coupling_snapshot_term.cpp
    tests/network/test_estimator_typed_column.cpp
    tests/network/test_coupling_exact_row_scratch.cpp
    tests/network/test_coupling_exact_rows_together.cpp
    tests/network/test_coupling_long_horizon.cpp
    tests/network/test_carry_recursion_oracle.cpp
    tests/network/test_network_clock_clone.cpp
    tests/network/test_network_shared_history.cpp
    tests/network/test_shared_history_refusal.cpp
    tests/network/test_network_column_family.cpp
    tests/network/test_ctu_level_guard.cpp
    tests/test_owd_wire_contract.cpp
    tests/test_product_contract_gaps.cpp
    tests/test_data_downloader_content.cpp
    tests/test_reinflate_never_shrinks.cpp
    tests/test_active_system_admission.cpp
    tests/test_group_delay_latch.cpp
    tests/test_group_delay_latch_start.cpp
    tests/test_residual_history_tracker.cpp
    tests/test_sat_health.cpp
    tests/test_clock_level_batch2.cpp
    tests/test_graphic_slip_detector.cpp
    tests/test_minor_defect_fixes.cpp
    "src/core/math/Coordinates.cpp"
    "src/core/math/Interpolate.cpp")
target_link_libraries(gnss_tests PRIVATE GTest::GTest GTest::Main gnss_core)
# Every source of the test programs takes /bigobj.  An ordinary object file holds 65,279 sections; in Debug the
# headers of the network run and its fixture bring a test file near that number, so a header that grows stops the
# build (C1128) at a test file nobody changed.  The larger format adds two bytes a symbol to the object file.
if(MSVC)
    target_compile_options(gnss_tests PRIVATE /bigobj)
endif()
# The test files in batches, each compiled as one translation unit (GNSS_UNITY_TESTS, on in a Debug tree with GNSS_UNITY,
# the one that builds the tests; OFF in place of ON below switches it off everywhere).  scripts/unity_tests.py chooses
# the batches, so that no file meets a name of its neighbours; a file it gives no batch compiles on its own.  Most
# batches need /bigobj.
set(GNSS_UNITY_TESTS_DEFAULT OFF)
if(GNSS_UNITY AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(GNSS_UNITY_TESTS_DEFAULT ON)
endif()
option(GNSS_UNITY_TESTS "Compile the test files of gnss_tests in batches" ${GNSS_UNITY_TESTS_DEFAULT})
if(GNSS_UNITY_TESTS)
    execute_process(COMMAND ${Python_EXECUTABLE} -B ${CMAKE_SOURCE_DIR}/scripts/unity_tests.py --cmake
            --cache ${CMAKE_BINARY_DIR}/unity_tests.cache
        OUTPUT_VARIABLE GNSS_TEST_BATCHES OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    foreach(test_batch IN LISTS GNSS_TEST_BATCHES)
        string(REPLACE "|" ";" test_batch "${test_batch}")
        list(POP_FRONT test_batch test_batch_name)
        set_source_files_properties(${test_batch} PROPERTIES UNITY_GROUP ${test_batch_name})
    endforeach()
    set_target_properties(gnss_tests PROPERTIES UNITY_BUILD ON UNITY_BUILD_MODE GROUP)
endif()
message(STATUS "GNSS_UNITY_TESTS: ${GNSS_UNITY_TESTS}")
# Inject the absolute path to the data/ tree so fixture-backed tests can
# locate real product files (SP3, RINEX, etc.) without hard-coded paths.
target_compile_definitions(gnss_tests PRIVATE
    GNSS_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/data")

# gnss_simulator self-consistency battery (DESIGN §10.6, product-/processor-free
# subset; the end-to-end loop is exercised by harness/gnss_verify_loop.ps1).
# Compiles the standalone sim sources it needs directly (they are not in gnss_core).
add_executable(gnss_simulator_selftest
    tests/sim/test_sim_selfconsistency.cpp
    tests/sim/test_sim_network_fixture.cpp
    tests/sim/test_sim_ambiguity_regime.cpp
    tests/sim/test_sim_phase_colour.cpp
    tests/sim/test_sim_beidou.cpp
    tests/sim/test_sim_extra_signals.cpp
    src/sim/IonoDisturbance.cpp
    src/sim/SimConfig.cpp
    src/sim/SatClockError.cpp
    src/sim/ScriptedSlips.cpp
    src/sim/TrajectoryGenerator.cpp
    src/sim/OtlField.cpp
    src/sim/Verifier.cpp
    "src/core/math/Coordinates.cpp"
    "src/core/math/Interpolate.cpp")
target_link_libraries(gnss_simulator_selftest PRIVATE GTest::GTest GTest::Main gnss_core)
if(MSVC)
    target_compile_options(gnss_simulator_selftest PRIVATE /bigobj)
endif()
add_test(NAME gnss_simulator_selftest COMMAND gnss_simulator_selftest)

# The precompiled header's users (GNSS_PCH, defined beside gnss_core).  The tools and the
# simulator share gnss_core's compile definitions and reuse its header; gnss_tests adds
# definitions of its own, so it builds its own header from the same list plus gtest.h.
# gnss_simulator_selftest and gnss_processor_module compile without one (few sources).
if(GNSS_PCH)
    foreach(pch_user gnss_processor gnss_rtcm_diag gnss_sbf_diag gnss_meas3_xcheck gnss_atx_diag
                     gnss_otl_diag gnss_simulator)
        target_precompile_headers(${pch_user} REUSE_FROM gnss_core)
    endforeach()
    target_precompile_headers(gnss_tests PRIVATE ${GNSS_PCH_HEADERS} "<gtest/gtest.h>")
endif()

# gnss_tests_named: the test files named in GNSS_TEST_FILES only (a semicolon list of
# paths under tests/), so a Debug check of a few cases compiles those files and
# gnss_core, not every test file.  Empty (the default): no such target.
set(GNSS_TEST_FILES "" CACHE STRING "Test sources of gnss_tests_named (semicolon list, relative to the source root)")
if(GNSS_TEST_FILES)
    add_executable(gnss_tests_named ${GNSS_TEST_FILES}
        "src/core/math/Coordinates.cpp" "src/core/math/Interpolate.cpp")
    target_link_libraries(gnss_tests_named PRIVATE GTest::GTest GTest::Main gnss_core)
    if(MSVC)
        target_compile_options(gnss_tests_named PRIVATE /bigobj)
    endif()
    target_compile_definitions(gnss_tests_named PRIVATE GNSS_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/data")
    if(MSVC)
        target_link_options(gnss_tests_named PRIVATE /MANIFEST:NO)
    endif()
    if(GNSS_PCH)
        # its own header: reusing gnss_tests' would make every test file build first
        target_precompile_headers(gnss_tests_named PRIVATE ${GNSS_PCH_HEADERS} "<gtest/gtest.h>")
    endif()
endif()

# Python bindings module (only bindings source; link core)
if(GNSS_PYTHON_MODULE)
    add_library(gnss_processor_module MODULE
        src/bindings/gnss_module.cpp
        "src/core/math/Coordinates.cpp" "src/core/math/Interpolate.cpp")
    target_include_directories(gnss_processor_module PRIVATE ${CMAKE_SOURCE_DIR}/include ${Python_INCLUDE_DIRS})
    target_link_directories(gnss_processor_module PRIVATE ${Python_LIBRARY_DIRS})
    target_link_libraries(gnss_processor_module PRIVATE gnss_core pybind11::embed pybind11::module ${Python_LIBRARIES})
    set_target_properties(gnss_processor_module PROPERTIES
        PREFIX ""
        SUFFIX ".pyd"
    )

    add_custom_command(TARGET gnss_processor_module POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
                $<TARGET_FILE:gnss_processor_module>
                ${CMAKE_SOURCE_DIR}/python/gnss_processor.pyd
    )
endif()

add_custom_command(TARGET gnss_processor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/config
            ${CMAKE_BINARY_DIR}/config
)

# Disable manifests globally for MSVC (Windows 11 fix)
if(MSVC)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /MANIFEST:NO")
    set(CMAKE_MODULE_LINKER_FLAGS "${CMAKE_MODULE_LINKER_FLAGS} /MANIFEST:NO")
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} /MANIFEST:NO")
endif()

# For specific targets (e.g., gnss_processor)
if(MSVC)
    target_link_options(gnss_processor PRIVATE /MANIFEST:NO)
    target_link_options(gnss_tests PRIVATE /MANIFEST:NO)
    target_link_options(gnss_processor_module PRIVATE /MANIFEST:NO)
endif()

# Doxygen
#   Request the optional `dot` component so doxygen_add_docs() can wire up
#   Graphviz-rendered structure graphs when Graphviz is installed.
find_package(Doxygen OPTIONAL_COMPONENTS dot)
if(DOXYGEN_FOUND)
    set(DOXYGEN_PROJECT_NAME "GNSS Processor")
    set(DOXYGEN_PROJECT_BRIEF "A GNSS processing application for PPP and PPP-RTK.")
    set(DOXYGEN_GENERATE_HTML YES)
    set(DOXYGEN_GENERATE_LATEX NO)
    # The doxygen-awesome theme ships in the repository (docs/css), so the HTML is
    # styled on every machine.  The front page is the repository README.
    set(DOXYGEN_HTML_EXTRA_STYLESHEET
        "${CMAKE_SOURCE_DIR}/docs/css/doxygen-awesome.css"
        "${CMAKE_SOURCE_DIR}/docs/css/doxygen-awesome-sidebar-only.css"
    )
    set(DOXYGEN_USE_MDFILE_AS_MAINPAGE "${CMAKE_SOURCE_DIR}/README.md")

    # The formulas of the comments use commands of amsmath and mathtools (\text,
    # \operatorname, \tfrac, psmallmatrix).  Doxygen typesets all formulas in one
    # LaTeX run, and one LaTeX error leaves every formula without its image.
    set(DOXYGEN_EXTRA_PACKAGES amsmath mathtools)

    # --- Tier 1: auto-generated structure graphs (Graphviz / dot) ------------
    # These are *structure* graphs (class collaboration, include/dir trees,
    # inheritance) — a navigation aid, NOT the curated *process* diagrams that
    # live in docs/report.  They require Graphviz `dot`; if it is absent we log
    # a hint and ship the docs without graphs rather than emit broken output.
    # The verbose per-function call/caller graphs are opt-in: they are accurate
    # but turn into hairballs on a state-heavy estimator.
    option(GNSS_DOXYGEN_CALL_GRAPHS
           "Add per-function call/caller graphs to Doxygen output (slow, verbose)" OFF)

    # Doxygen_dot_FOUND is the result of the dot component.  The older variable
    # of the same meaning is set only when find_package() names no component.
    if(Doxygen_dot_FOUND)
        set(DOXYGEN_HAVE_DOT            YES)
        set(DOXYGEN_DOT_IMAGE_FORMAT    svg)   # zoomable, crisp at any scale
        set(DOXYGEN_INTERACTIVE_SVG     YES)
        set(DOXYGEN_DOT_MULTI_TARGETS   YES)
        set(DOXYGEN_DOT_GRAPH_MAX_NODES 100)   # default 50 truncates our graphs
        set(DOXYGEN_MAX_DOT_GRAPH_DEPTH 0)     # 0 = unlimited depth

        # Structural graphs — cheap, high value for onboarding/navigation.
        set(DOXYGEN_CLASS_GRAPH         YES)
        set(DOXYGEN_COLLABORATION_GRAPH YES)
        set(DOXYGEN_GROUP_GRAPHS        YES)
        set(DOXYGEN_INCLUDE_GRAPH       YES)
        set(DOXYGEN_INCLUDED_BY_GRAPH   YES)
        set(DOXYGEN_GRAPHICAL_HIERARCHY YES)
        set(DOXYGEN_DIRECTORY_GRAPH     YES)

        # Call / caller graphs — opt in with -DGNSS_DOXYGEN_CALL_GRAPHS=ON.
        if(GNSS_DOXYGEN_CALL_GRAPHS)
            set(DOXYGEN_CALL_GRAPH   YES)
            set(DOXYGEN_CALLER_GRAPH YES)
        endif()

        message(STATUS
            "Doxygen: Graphviz dot found (${DOXYGEN_DOT_EXECUTABLE}); structure graphs enabled.")
    else()
        message(STATUS
            "Doxygen: Graphviz 'dot' not found -- structure graphs disabled. "
            "Install Graphviz (https://graphviz.org/download/), ensure dot is on "
            "PATH, and re-run CMake to enable class/include/collaboration diagrams.")
    endif()

    doxygen_add_docs(docs
        ${CMAKE_SOURCE_DIR}/README.md
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
        COMMENT "Generating Doxygen documentation for GNSS Processor"
    )
endif()
