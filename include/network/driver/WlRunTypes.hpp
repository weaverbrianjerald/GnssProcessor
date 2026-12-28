#pragma once
/**
 * @file WlRunTypes.hpp
 * @brief Run-loop-local helper types taken out of Application::runNetwork so that the
 *        epoch function, networkInstallCarry (network/carry/InstallCarry.cpp) and the run-timing
 *        report can name them: the Eigen-thread-pin RAII (CarryEigenScope) and the D0b
 *        section-timer types (SubBlockTimer, the SubBlock enum and kSubBlockNames).  The
 *        definitions are field-for-field the former runNetwork() ones (INC-9b).
 *
 * The file name is historical: it also held the types of the retired MW/WL lane layer,
 * which were deleted with that layer.
 */

#include <Eigen/Core>                    // CarryEigenScope: nbThreads / setNbThreads

#include <cstddef>

namespace GnssProcessor {

/// @brief RAII scope that applies an Eigen thread count and restores the previous count on exit.
struct CarryEigenScope {
    bool active;  ///< The scope changed Eigen's thread count and will restore it.
    int  saved;   ///< Eigen's thread count at construction, restored on destruction.
    /**
     * @brief Optionally set Eigen's thread count for the lifetime of the scope.
     * @param on       True to apply @p nthreads; false leaves the thread count untouched.
     * @param nthreads Eigen thread count to apply when @p on is true.
     */
    CarryEigenScope(bool on, int nthreads) : active(on), saved(Eigen::nbThreads()) {
        if (active) Eigen::setNbThreads(nthreads);
    }
    /** @brief Restores the thread count saved at construction (when the scope was active). */
    ~CarryEigenScope() { if (active) Eigen::setNbThreads(saved); }
    /** @brief Deleted: the scope owns a thread-count restore and must not be duplicated. */
    CarryEigenScope(const CarryEigenScope&) = delete;
    /** @brief Deleted: the scope is not copy-assignable.
     *  @return Not applicable: the operator is deleted. */
    CarryEigenScope& operator=(const CarryEigenScope&) = delete;
};


// SubBlockTimer: per-sub-block timing accumulator (run-cumulative wall against timed
// sections), D0b.  Kept here, like CarryEigenScope, as a former runNetwork()-local type
// that the run-timing report (networkRunTimingRunEnd) needs; the run totals are
// NetworkRunTiming::sub_blocks (network/driver/RunGroups.hpp).
/// @brief Run-cumulative timing of one D0b sub-block: driver wall time against the estimator's timed sections.
struct SubBlockTimer {
    double      wall_ms{0.0};    ///< driver wall time bracketing the block (run cumulative)
    double      timed_ms{0.0};   ///< Δ(reduce+solve+cov-inv+cov-consumers) inside it (subtract for net)
    double      covcon_ms{0.0};  ///< cov-consumers share of timed_ms, reported separately (item D1)
    std::size_t covcalls{0};     ///< cov-consumer calls inside it
    double      cpu_ms{0.0};     ///< processor time of all threads over the block's wall, its timed sections included (network/driver/ProcessTime.hpp)
};

/// The D0b sub-blocks of the epoch loop (network.trace_section_timers): the disjoint
/// brackets the epoch function opens and closes with networkSubBegin / networkSubEnd (runNetwork's subBegin /
/// subEnd closures until the epoch function replaced them).  The roster's first bracket, the slip scans and the
/// pre-assembly lie before the assembly wall, the others after it, and some stages in none.  The value indexes
/// NetworkRunTiming::sub_blocks and @ref GnssProcessor::kSubBlockNames "kSubBlockNames".  Moved here from runNetwork with
/// its names so the driver's per-epoch line and the run-end ranking
/// read one table.
enum SubBlock {
    SB_SLIP = 0,     // block 1: PASS-A slip scans (MW refloat + IF-TD jumps), pre-assembly
    SB_PREASM,       //          pre-assembly measurement build (post-slip → assembly wall)
    SB_GAUGEBUILD,   //          the block ahead of the DD build (until the epoch function replaced the closures,
                     //          also the carry-driver closure's set-up)
    SB_DDBUILD,      //          networkBuildCarryDdPriors: eq34 arc graph + carry_driver.buildDdPriors
                     //          (W·Pᶻ·Wᵀ dense DD-cov projection over K carried chords)
    SB_SOLVEGLUE,    //          pre-solve prep + clock predict + solve + within-epoch re-solve
                     //          (net removes the internal solve/reduce)
    SB_INSTALL,      //          carry_driver.installPosterior (DD posterior mean/cov readback)
    SB_NETAR,        //          producer-side network AR, phase 2 (log-only; off in the tier)
    SB_SOLPREP,      //          gross-LOS decision, fixed cycles, ring-fix decisions, toSolutionEpoch + discontinuities
    SB_EMITSTORE,    // block 7: emit re-base + store push + solution CSV
    SB_IONODIAG,     // block 4: iono / ZWD / anchor-info viz traces (per-station recon sweeps)
    SB_DDFRAC,       // block 6: cross-station DD fractional-residual (B5) trace
    SB_SHDEV_VTEC,   // block 4: T5 SH-deviation carry KF + co-estimated VTEC coeff trace
    SB_T1A,          // block 3: T1a SH-field health probe
    SB_LEVELING,     // block 5: harvest, stash and prune of the station-local carries
    SB_RAIM,         // block 2: post-fit network RAIM pass-1/2 + median-polish attribution, gross line-of-sight screen
    SB_CLOCKUPD,     // block 8: two-state clock update + fault QC + retro-flag feed
    SB_FRAMEDIAG,    // frame diagnostics and censuses (the FrameDiag observer slot), each off by default
    SB_STASH_STATUS, // block 5/8: D2/C1/SH carry re-stash + VCE fold + epoch-status QC
    SB_ROSTER,       // signal-roster build and arc-ledger advance at the top of the
                     //       epoch, and the disagreement pass after the clock update
                     //       with the RosterTail observers.  Both brackets accumulate into one
                     //       entry: they are the same observatory, and the cost of
                     //       interest is what the signal roster adds to an epoch.
    SB_COUNT
};

/// The printed name of each @ref GnssProcessor::SubBlock "SubBlock", in enum order: the driver's per-epoch D0b line
/// and the run-end D0b ranking.
inline constexpr const char* kSubBlockNames[SB_COUNT] = {
    "slip-scans", "pre-asm", "gauge-build", "dd-build", "solve-glue", "install-post",
    "netar", "sol-prep", "emit-store", "iono-diag", "dd-frac", "shdev-vtec",
    "t1a-health", "leveling", "raim", "clock-upd", "frame-diag", "stash-status",
    "roster"
};
} // namespace GnssProcessor
