#pragma once
/**
 * @file LocalCarryHarvest.hpp
 * @brief The station-local carries' post-solve harvest: its table of contents and the
 *        machinery its kinds share.
 *
 * After the epoch's solve, networkLeveling (network/diag/Leveling.cpp) calls
 * networkHarvestLocalCarries, which reads each station's posterior out of the solved normal
 * equations and refreshes the carried maps that the next epoch's PASS B folds as priors.
 * The orchestrator is a list of calls, one per carried kind, in a fixed order; each kind's
 * harvest lives in the file of its carry:
 *
 *   carried state (its entity field)    harvest                                  file
 *   anchor handover ledger              networkHarvestHandoverLedger             network/carry/LevelingCarry
 *   ambiguities (amb)                   networkHarvestAmbiguityStation,          network/carry/LevelingCarry
 *                                       networkAmbiguityMonitorFeeds, networkPruneAmbiguities
 *   ionosphere-free variance trace      networkAmbIfTraceStation                 network/diag/AmbStateTrace
 *   phase colour (pc)                   networkHarvestPhaseColourStation,        network/carry/PhaseColourCarry
 *                                       networkPrunePhaseColour
 *   slant ionosphere (iono_blk)         networkHarvestSlantIonoBlock             network/carry/SlantIonoCarry
 *   receiver clock (rx_clk, its rate)   networkHarvestRxClock                    network/carry/RxClockCarry
 *   receiver code bias (rx_cb)          networkHarvestRxCbBlock,                 network/carry/RxCodeBiasCarry
 *                                       networkRxCbDatumGaugeCensus,
 *                                       networkHarvestRxCbCarry
 *   eq34 receiver phase bias, in block  networkHarvestRxPbBlock                  network/carry/RxPhaseBiasCarry
 *   station position (pos)              networkHarvestRxPosition                 network/carry/StationPositionPrior
 *   zenith wet delay (zwd)              networkHarvestZwd, networkZwdSeamWindowStep  network/carry/ZwdCarry
 *   an absent station's ZWD and rx-CB   networkCouplingAbsentUpdate              network/carry/CouplingAbsent
 *   eq34 receiver phase bias (rpb)      networkHarvestRxPhaseBias                network/solve/ChainDatum
 *   the first post-resume harvest       networkResumeCouplingCensusRow,          network/state/WarmResume
 *                                       networkResumeFirstEpochRetire
 *
 * The order is load-bearing (scripts/nom_hv1_verify.py checked it at the cut; it reads the files' former places):
 *   1. The handover ledger reads each arc's first-stash variance from the previous epoch's
 *      carry, so it runs before the ambiguity stash rewrites it.
 *   2. Per station: the block layout (every station's first, when network.parallel_carry_harvest acts), the
 *      ambiguity rows, the ionosphere-free trace (it reads the rows just written), then phase colour.  The
 *      shared-history notes therefore run ambiguities then phase colour per station, then kind by kind (every
 *      station's ionosphere, then receiver clock, receiver code bias, receiver phase bias and ZWD); the shared
 *      history's compression is sensitive to that order.
 *   3. The ambiguity rows read the pending-reseed mark before they clear it; RAIM and the response half
 *      of the gross line-of-sight screen run after the harvest because they set new marks.
 *   4. The leveling clock pl_prev_now_s is advanced after every station (the stash's trace age
 *      reads the previous stamp) and before the prunes.
 *   5. Every writer of an F3 block row runs before networkHarvestBorderEnd (the clone end and
 *      the shared-history compression read the finished blocks).
 *   6. networkResumeFirstEpochRetire runs last: it closes the latch both census rows read.
 *   7. The receiver code-bias census and carry run outside the warm bracket: the carry must
 *      work on the carry_invariant lineage without phase leveling.
 *
 * network.parallel_carry_harvest computes the costly kernels ahead of this walk, in parallel: the
 * handover ledger's back-substitutions and variances, and every carried column's regression and
 * coupling row (networkHarvestColumnsAhead, read through networkHarvestColumn).  The kernels read
 * only the solved normal equations and the border, so none of the constraints above moves: every
 * write to the carried tables, counters, traces and marks stays in this walk, in its order.
 *
 * Each function opens with generated bindings (scripts/nom_hv1_cut.py): the run, epoch and
 * harvest values it reads, under the names the code below them uses.
 */
#include "network/carry/ClockClone.hpp"      // ClockCloneHarvest
#include "network/carry/SharedHistory.hpp"   // SharedHistoryHarvest
#include "network/driver/RunTypes.hpp"        // CoupledShared, PlHarvestBlock
#include <Eigen/Core>
#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct EpochEvents;   // network/driver/Epoch.hpp

struct NetworkRun;
struct NetworkEpoch;
class NetworkNormalEquations;   // network/solve/NormalEquations.hpp

/// One carried column's harvest computed ahead of the serial walk
/// (network.parallel_carry_harvest): what networkHarvestColumn would compute for it.
struct HarvestColumnAhead {
    bool   ready{false};       ///< Computed and not read yet; a column left false is computed by the walk.
    bool   with_cross{false};  ///< Computed with the station's block columns (@c cross holds their terms).
    double cond_var{-1.0};     ///< The pure conditional variance (N_rr^-1)_cc.
    std::vector<CoupledShared> coupling;  ///< The sparsified, identity-keyed regression on the border.
    Eigen::VectorXd cross;     ///< (N_rr^-1)_{c c_j} over the station's block columns.
};

/// The shared border every carried column of one warm epoch regresses on (formerly four
/// locals of networkHarvestLocalCarries).  Built by networkHarvestBorderBegin, read by
/// networkHarvestColumn for every carried column, closed by networkHarvestBorderEnd after the
/// last row.  Empty on the legacy diagonal path (no network.carry_conditional_coupling).
struct HarvestBorder {
    std::map<Eigen::Index, CoupledShared> col2desc;  ///< Shared column -> its identity (clock, phase bias, code bias, SH coefficient).
    std::vector<const CoupledShared*> desc_of_col;   ///< The same identities by shared column (null: not in the enumerated set); the row walk's constant-time lookup into @c col2desc.
    Eigen::MatrixXd      cov_df;  ///< The shared covariance in the datum frame: datum-pinned and ensemble-gauge columns zeroed.
    ClockCloneHarvest    ccl_h;   ///< Clock clones: the clones' posterior regression on the rest of the border.
    SharedHistoryHarvest shx_h;   ///< Shared history: where each harvested row's entry was written.
    /// The columns computed ahead of the walk, by estimator slot then local column; empty unless
    /// network.parallel_carry_harvest acts this epoch (networkHarvestColumnsAhead).
    std::vector<std::vector<HarvestColumnAhead>> ahead;
};

/// The segments of a station's F3 harvest block, in the order their columns are appended.
/// The ZWD is last, so its row is the block's last (the B9-in-block invariant).  PASS B's
/// block build (the carry steps of network/assembly/StationBuild.hpp) must
/// open a block on the same station-epochs; it pairs entries by block identity and row
/// index, not by this order.
enum class BlockSegment : int { Amb, Iono, RxClock, RxCodeBias, RxPhaseBias, PhaseColour, RxPosition, Zwd };
/// Number of @ref BlockSegment values (array sizing of the per-segment spans).
inline constexpr std::size_t kBlockSegmentCount = 8;

/// One segment's rows of the block: its first row and its column count (0: absent).
/// @c row0 is the segment's first block row; @c n is its column (row) count.
struct BlockSpan { Eigen::Index row0{0}; /**< First block row of the segment. */ Eigen::Index n{0}; /**< Column (row) count of the segment; 0 when the segment is absent. */ };

/**
 * @brief The segment spans of one station's block, from the station layout's row offsets
 *        (the one place the layout arithmetic lives; tests/network/test_network_harvest_layout.cpp).
 * @param iono_row0   First row of the ionosphere segment (= the ambiguity count).
 * @param rxclk_row0  First row of the receiver-clock segment.
 * @param rxcb_row0   First row of the receiver code-bias segment.
 * @param rxpb_row0   First row of the receiver phase-bias segment.
 * @param pc_row0     First row of the phase-colour segment.
 * @param pos_row0    First row of the station position segment (network.station_position_prior).
 * @param n_cols      The block's column count, the ZWD column included.
 * @param zwd_in_cols The ZWD column is the block's last.
 * @return Each segment's {first row, column count}, in BlockSegment order.
 */
std::array<BlockSpan, kBlockSegmentCount> harvestBlockSpans(
    Eigen::Index iono_row0, Eigen::Index rxclk_row0, Eigen::Index rxcb_row0,
    Eigen::Index rxpb_row0, Eigen::Index pc_row0, Eigen::Index pos_row0, Eigen::Index n_cols,
    bool zwd_in_cols);

/**
 * @brief The run's observed spacing between two carry stamps, in seconds, or 0 when it is not a
 *        plausible epoch spacing.
 *
 * The carries' process noise is per epoch while their ages are in seconds, so each converts a
 * gap with the run's own epoch length instead of a nominal rate. The spacing is implausible on
 * the first epoch (no earlier stamp), when the stamps do not increase, and when it exceeds the
 * carry's longest gap; the caller then counts a gap as one epoch.
 *
 * @param now_s     This epoch's stamp.
 * @param prev_s    The earlier stamp the spacing is measured from.
 * @param max_gap_s The carry's longest gap that still counts as an epoch spacing.
 * @return @p now_s minus @p prev_s, or 0.0 when that is not finite, not positive, or above
 *         @p max_gap_s.
 */
double networkEpochSpacingS(double now_s, double prev_s, double max_gap_s);

/// One station's harvest layout for this epoch (replaces the eleven per-station hand-forward
/// vectors).  Written by networkHarvestStationBlock, read by every kind that writes a row of
/// the station's block.  A station the loop head skips keeps ok false and no block.
struct StationHarvestBlock {
    bool                      ok{false};  ///< The station is harvested this epoch.
    std::vector<Eigen::Index> cols;       ///< The block's local columns, segment by segment.
    std::array<BlockSpan, kBlockSegmentCount> span{};  ///< Each segment's rows.
    Eigen::VectorXd           xr;         ///< The station's back-substituted locals (reconstructStation).
    Eigen::VectorXd           vard;       ///< The legacy diagonal variances (empty under the coupling carry).
    std::shared_ptr<PlHarvestBlock> blk;  ///< The F3 block; null without one this station-epoch.

    /// @brief The block a segment's rows go to: blk when the segment has columns, else null.
    /// @param s The segment.
    /// @return The shared F3 block when the segment holds at least one column; null for an absent segment.
    std::shared_ptr<PlHarvestBlock> segmentBlock(BlockSegment s) const {
        return span[static_cast<std::size_t>(s)].n > 0 ? blk : nullptr;
    }
    /// @brief The segment's first block row.
    /// @param s The segment.
    /// @return Zero-based index of the segment's first row in the block; for an absent segment
    ///         (no columns) the row where it would start.
    Eigen::Index rowOf(BlockSegment s) const { return span[static_cast<std::size_t>(s)].row0; }
};

/**
 * @brief Harvest, stash and prune the station-local carries from this epoch's solve.
 *
 * The table of contents above, in its order.  Writes run state (the carried states, the service counters, the
 * stations' reseed marks and @c l5b tallies, the VCE and prior-residual engines), event rows and @p events.harvest;
 * reads the epoch's solution, assembly, columns, clock and earlier events.
 * Called by networkLeveling at the SB_LEVELING spine line.
 *
 * @param run The run: its context (carry, counters, knobs), setup (stations), engines and traces.
 * @param ep  This epoch after the solve: se.time, solve.x_s, solve.plan, assembly, columns, clock (carry_warm,
 *            pl_now_s, dt), pass_a.shared_phase_keys and events (slip, phase_datum, code_datum) are read.
 * @param events The epoch's events; writes harvest.
 */
void networkHarvestLocalCarries(NetworkRun& run, const NetworkEpoch& ep, EpochEvents& events);

/**
 * @brief The warm epoch's shared border: column identities, the datum-frame covariance and
 *        the clone and shared-history begin (inert pieces stay empty when their knobs are off).
 * @param run The run (the estimator, the context).
 * @param ep  This epoch (the plan's datum, the registered shared columns).
 * @return The border every carried column of this epoch regresses on.
 */
HarvestBorder networkHarvestBorderBegin(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief One carried column's pure conditional variance and its sparsified, identity-keyed
 *        regression on the free shared border (formerly the harvestCoupling lambda).
 * @param run        The run (the estimator, the context's clone counters).
 * @param ep         This epoch (solve.x_s: the shared estimates each kept term records).
 * @param border     This harvest's border (identities, datum-frame covariance, clone rows).
 * @param est_idx    The station's estimator slot.
 * @param col        The local column.
 * @param cross_cols With F3: the station's other block columns, gathered by the same solve; else null.
 * @param cross      With F3: receives (N_rr^-1)_{c c_j} over @p cross_cols; else null.
 * @return {cond_var, coupling}; cond_var <= 0 when the regression failed (the caller skips).
 */
std::pair<double, std::vector<CoupledShared>> networkHarvestColumn(
    NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border, std::size_t est_idx,
    Eigen::Index col, const std::vector<Eigen::Index>* cross_cols, Eigen::VectorXd* cross);

/**
 * @brief Station @p i's layout: whether it is harvested, its block columns in BlockSegment
 *        order, its back-substituted locals and its F3 block (registered with the clone
 *        harvest).
 * @param run    The run (the estimator, the stations, the knobs).
 * @param ep     This epoch (the solution, the assembly, the clock).
 * @param border This harvest's border (the clone harvest the block is registered with).
 * @param i      The station index.
 * @return The layout; ok false when the station is not harvested this epoch.
 */
StationHarvestBlock networkHarvestStationBlock(NetworkRun& run, const NetworkEpoch& ep,
                                               HarvestBorder& border, std::size_t i);

/**
 * @brief A carried column's regression row as the carried coupling: the entries above the
 *        sparsification threshold of the row's largest entry, identity-keyed, with the shared
 *        estimate and the datum-frame variance of each kept column.
 * @param row    The regression row over the shared border.
 * @param border This harvest's border (identities, datum-frame covariance); only read.
 * @param x_s    The shared estimates.
 * @return The kept terms, in column order.
 */
std::vector<CoupledShared> networkHarvestCouplingRow(const Eigen::VectorXd& row,
                                                     const HarvestBorder& border,
                                                     const Eigen::VectorXd& x_s);

/**
 * @brief Whether the harvest's kernels are computed ahead of its walk: the key
 *        (network.parallel_carry_harvest) with the per-station parallel path active and Eigen
 *        pinned to one thread (the epoch loop's pin, so no kernel nests threads).
 * @param run The run (the configuration, the setup's thread count).
 * @return True when the regions of this stage may run.
 */
bool networkHarvestParallel(const NetworkRun& run);

/**
 * @brief One station's block columns computed into their slots, serially.  Reads only its
 *        arguments and catches everything: a column that fails stays unset and the walk computes
 *        it, as it computes any column left out.  The parallel region's iteration, and a unit
 *        test's reference.
 * @param kernel  The solved normal equations.
 * @param border  This harvest's border; only read.
 * @param x_s     The shared estimates.
 * @param est_idx The station's estimator slot.
 * @param sb      The station's layout (the columns, the block).
 * @param slots   The station's slots, indexed by local column.
 */
void networkHarvestStationColumnsAhead(const NetworkNormalEquations& kernel,
                                       const HarvestBorder& border, const Eigen::VectorXd& x_s,
                                       std::size_t est_idx, const StationHarvestBlock& sb,
                                       std::vector<HarvestColumnAhead>& slots) noexcept;

/**
 * @brief Compute every station's block columns ahead of the serial walk, each into its own slot
 *        of @c border.ahead, in parallel over stations (network.parallel_carry_harvest).  The walk
 *        reads each slot once through networkHarvestColumn, in its own order, so every write to
 *        the carried tables stays serial and in station order.
 * @param run    The run (the kernel, the thread count, the counters).
 * @param ep     This epoch (solve.x_s, assembly.est_index_of).
 * @param blocks Every station's layout (networkHarvestStationBlock).
 * @param border This harvest's border; @c ahead is written.
 */
void networkHarvestColumnsAhead(NetworkRun& run, const NetworkEpoch& ep,
                                const std::vector<StationHarvestBlock>& blocks,
                                HarvestBorder& border);

/**
 * @brief Close the border: the clones' within-station covariance into the F3 blocks, then the
 *        shared-history compression (both no-ops when their knobs are off).
 * @param run    The run (the context).
 * @param ep     This epoch (clock.pl_now_s, the harvest's stamp for the shared-history compression).
 * @param border This harvest's border, after the last carried row.
 */
void networkHarvestBorderEnd(NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border);

} // namespace GnssProcessor
