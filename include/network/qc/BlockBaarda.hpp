#pragma once
/**
 * @file BlockBaarda.hpp
 * @brief BlockFormal: the outlier census over (station, satellite) LOS blocks, and its
 *        accumulator (docs/record/SPEC_redundancy_census.md; "SPEC §n": docs/record/attic/SPEC_block_baarda.md).
 *
 * Measure-only, off by default, fingerprint-safe; with it off, the output is
 * byte-identical.  Nothing here changes a weight, a state or a decision.  SPEC §9
 * row 1 assigns any response to a loud block to a different mechanism.
 *
 * ## Purpose of a block tier
 *
 * LASER Guide v2.7 slide 5-98: there is "not necessarily a one-to-one
 * correspondence between large residuals and outliers".  One physical fault on one
 * line of sight (multipath, a wet radome lobe, an unflagged slip) enters the code
 * and phase rows of every band at once, and the adjustment then spreads it across
 * all of them.  RAIM's attribution and the gross line-of-sight screen name a line of sight too, but
 * judge its rows one at a time (the largest standardized phase residual; each code row against its
 * bar), so a fault spread below those bars over the rows of one line of sight escapes both.
 *
 * The primitive is @ref GnssProcessor::NetworkNormalEquations::blockResidualCofactor "NetworkNormalEquations::blockResidualCofactor" (INC-0), the
 * @f$b\times b@f$ residual cofactor @f$Q_{\tilde e,B}@f$ with its off-diagonals
 * kept.  This class computes the statistic and keeps its bookkeeping:
 * @f[
 *   T_B = \frac{\tilde e_B^\top Q_{\tilde e,B}^{-1} \tilde e_B}{b},
 *   \qquad t_B = \frac{T_B}{\hat\sigma_{0,f}^2}.
 * @f]
 * @f$T_B b@f$ is Baarda's multi-dimensional test statistic for the alternative
 * "an arbitrary bias vector on block B": with a diagonal weight matrix, the
 * @f$W_B@f$ factors of the general DIA form @f$\tilde e^\top Q_y^{-1}C(C^\top
 * Q_y^{-1}Q_{\tilde e} Q_y^{-1}C)^{-1}C^\top Q_y^{-1}\tilde e@f$ cancel.  For
 * @f$b=1@f$ it reduces to the scalar w-test, so the block tier generalizes the row
 * tier rather than running beside it.
 *
 * ## Reading the ladder: @f$t_B@f$ is a variance ratio, not a sigma
 *
 * The rungs are shared with the prior-residual census (@c
 * NetworkPriorResidual::ladder, SPEC §4's "census bins"), so both files name their rung
 * columns alike (n_gt_1 to n_gt_200).  The unit differs.  In that census @f$|t|@f$ is a
 * standardized residual, and rung 4 means four sigma.  Here @f$T_B@f$ includes the
 * @f$1/b@f$, so @f$E[t_B]=1@f$ under @f$H_0@f$ for every block size, and rung 4
 * means the block carries four times the variance the model assigns it.  A
 * @c block_baarda rung-4 occupancy and a @c prior_residual rung-4 occupancy are
 * different quantities; the run-end log line states this too.
 *
 * ## Two corrections to SPEC §3's recipe
 *
 * SPEC §3 defines @f$\hat\sigma_{0,f}@f$ as a @ref GnssProcessor::NetworkCarryVce "NetworkCarryVce" instance fed
 * @f$T_B@f$ per family with unit variance, following the D5 v2 pattern.  Taken
 * literally, that recipe is wrong in two ways, and each would produce a plausible
 * but mis-scaled ladder with no visible error:
 *
 * 1. **@ref GnssProcessor::NetworkCarryVce "NetworkCarryVce" assumes one degree of freedom.**
 *    @c estimate() returns @c geo_mean(e^2)/kChi2GeoMean with
 *    @c kChi2GeoMean = 0.2807297418 = @f$2e^{\psi(1/2)}@f$, the geometric mean of
 *    a @f$\chi^2_1@f$ variate (CarryVce.hpp, @c kChi2GeoMean).  Under
 *    @f$H_0@f$, @f$T_B b \sim \sigma_0^2\chi^2_b@f$, and @f$2e^{\psi(b/2)}/b@f$ is
 *    0.281, 0.561, 0.763, 0.878 for @f$b=1,2,4,8@f$.  Feeding @f$\sqrt{T_B}@f$
 *    from a population of mixed @f$b@f$ therefore biases @f$\hat\sigma_0^2@f$ by
 *    up to about 3x, and the bias changes with the constellation's band plan.
 *    The correction is one factor: feed
 *    @f[ u_B = \sqrt{\;T_B\,b\;\frac{2e^{\psi(1/2)}}{2e^{\psi(b/2)}}\;} @f]
 *    (@ref GnssProcessor::blockChi2GeoMean "blockChi2GeoMean"), which is @f$\chi^2_1@f$-equivalent by construction,
 *    so @c robust_floor reads back as @f$\hat\sigma_0^2@f$ for any mix of block
 *    sizes.  At @f$b=1@f$ the D5 call stays byte-identical.
 * 2. **@c seed_floor_m2 is passed as 1.0 explicitly.**  NetworkCarryVce replaces a
 *    non-positive seed floor, including the constructor's default 0.0, with
 *    @c kSeedFloorFallback = 1e-6 m² (CarryVce.hpp), a @f$\hat\sigma_0@f$ of @f$10^{-3}@f$ that
 *    would inflate every @f$t_B@f$ by @f$10^6@f$ if it were read.  @c beginEpoch does not read it:
 *    below the warm-up bar, or with no block folded, it takes @f$\hat\sigma_0 = 1@f$ whatever the
 *    seed.  The prior-residual census passes 1.0 too.
 *
 * The rest of the D5 v2 contract holds unchanged.  Predict, then update:
 * @c beginEpoch freezes each family's @f$\hat\sigma_0@f$ through the previous
 * epoch before decaying the accumulator, so no block is standardized by a
 * calibration it contributed to.  No censoring: every checkable block feeds the
 * calibration before any threshold is consulted; feeding the above-threshold
 * blocks into @f$\hat\sigma_0@f$ is required, not merely harmless.
 * @f$\hat\sigma_0@f$ is not clamped.  D5 clamps because it acts on the value; a
 * measure-only census that clamped would report a family calibrated optimistically
 * as if it were calibrated.
 *
 * ## Uncheckable blocks
 *
 * @ref GnssProcessor::NetworkNormalEquations::blockResidualCofactor "NetworkNormalEquations::blockResidualCofactor" does not clamp, so a
 * fully-leveraged block comes back singular (the block analogue of
 * @f$r<\varepsilon@f$).  Such a block is counted under its family and label, its station and
 * satellite not kept, and never inverted.  SPEC §3 allows a pseudo-inverse or a drop, counted either
 * way; this class drops: a pseudo-inverted @f$T_B@f$ has an
 * unknown effective number of degrees of freedom, so its rung would mean nothing,
 * and it would bias @f$\hat\sigma_0@f$ for every checkable block in its family.
 *
 * @warning On an unconverged run the uncheckable population is large and
 *          structural.  A free ambiguity absorbs its own arc's phase misfit
 *          exactly, so those post-fit phase residuals are identically zero and
 *          their rows have @f$r_i\approx 0@f$ (see RedundancyCensus.hpp).
 *          A block dominated by such rows is uncheckable by construction, not
 *          because of data quality.  SPEC §8's converged-warm-window rule
 *          addresses this.
 *
 * ## The estimable form (network.block_baarda_estimable)
 *
 * The whole-block test also refuses every block on a converged run of the float
 * vehicle, for a different reason.  A line of sight's slant ionosphere is a free
 * column that no row outside the block touches, so it absorbs one direction of the
 * block exactly: the cofactor has a null direction however well the data are
 * conditioned, and all of the block's other directions stay testable.  Refusing
 * the block throws those away.
 *
 * The estimable form tests what the data can test.  Whiten the cofactor with the
 * row weights, @f$\tilde Q=W^{1/2}Q_{\tilde e,B}W^{1/2}=I-H_{BB}@f$, whose
 * eigenvalues are redundancy numbers in @f$[0,1]@f$ (the row census's @f$r_i@f$ for
 * a single row).  Keep the directions with eigenvalue at least @c eps (network.block_baarda_estimable_eps, 0.05 by
 * default, a key of its own beside the row census's network.redundancy_eps), and read the quadratic form on them:
 * @f[
 *   \tilde e^\top Q^{+}\tilde e=\sum_{\lambda_k\ge\varepsilon}
 *   \frac{(v_k^\top W^{1/2}\tilde e)^2}{\lambda_k},\qquad
 *   T_B=\frac{\tilde e^\top Q^{+}\tilde e}{m},\quad m=\#\{\lambda_k\ge\varepsilon\}.
 * @f]
 * Under the null this is @f$\sigma_0^2\chi^2_m@f$ with the kept count @f$m@f$ as its
 * degrees of freedom, which is what a plain pseudo-inverse lacks.  The scale
 * correction of @ref GnssProcessor::blockChi2GeoMean "blockChi2GeoMean" is then taken at @f$m@f$.  When nothing is
 * dropped the statistic is the whole-block one.  A fault that lies wholly in a
 * dropped direction (an additive slant-ionosphere change is the example) is
 * absorbed by the column that makes the direction null; no test of the block can
 * see it, and this one does not claim to.
 *
 * The row tier of the @c block_only comparison reads only the rows whose own
 * redundancy number is at least @c eps, which are the rows a row test can test.
 *
 * ## Isolation and testing
 *
 * A pure numeric leaf, like @ref GnssProcessor::NetworkCarryVce "NetworkCarryVce" and @ref GnssProcessor::NetworkPriorResidual "NetworkPriorResidual":
 * header-only, with no ApplicationNetwork coupling, no station state and no I/O.
 * It takes @c Input blocks and returns ladders; @c tests/network/test_block_baarda.cpp
 * drives it directly with synthetic blocks of known truth.  The per-epoch trace,
 * event and aggregate emission is in @c network/qc/BlockBaarda.cpp, the only
 * translation unit of this census that touches traces.
 */

#include "common/GnssIdentity.hpp"       // systemOfSat, constellationKey: a satellite's family
#include "network/carry/CarryVce.hpp"
#include "network/qc/Mdb.hpp"           // nothing of it is used here: the family is read with constellationKey
#include "network/qc/PriorResidual.hpp" // ladder rungs and the label / corroboration enums reused per SPEC §4
#include "network/assembly/RowClassify.hpp"
#include "config/GnssConfig.hpp"
#include "network/driver/RunTypes.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <Eigen/Dense>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace GnssProcessor {

class NetworkNormalEquations;
class PackedRightFactor;   // network/solve/CovarianceProducts.hpp

/// Geometric mean of a @f$\chi^2_1@f$ variate: the constant hard-coded in
/// @ref GnssProcessor::NetworkCarryVce "NetworkCarryVce", repeated here so the rescaling in
/// @ref GnssProcessor::NetworkBlockBaarda::addBlock "NetworkBlockBaarda::addBlock" cancels exactly at @f$b=1@f$ (keeping the D5
/// call byte-identical) rather than to nine digits.
inline constexpr double kBlockChi2GeoMean1 = 0.2807297418;

/**
 * @brief Geometric mean of a @f$\chi^2_b@f$ variate, @f$2e^{\psi(b/2)}@f$.
 *
 * The scale correction that lets a population of mixed block sizes feed a
 * @ref GnssProcessor::NetworkCarryVce "NetworkCarryVce", whose own constant is the @f$b=1@f$ case.  Computed with
 * the recurrence @f$\psi(x+1)=\psi(x)+1/x@f$ from the closed forms
 * @f$\psi(1)=-\gamma@f$ and @f$\psi(1/2)=-\gamma-2\ln 2@f$, so it is exact for
 * every integer @p b; there is no table that could clamp.
 *
 * @param b Degrees of freedom (block size); @c b<=1 returns @ref GnssProcessor::kBlockChi2GeoMean1 "kBlockChi2GeoMean1".
 * @return @f$2e^{\psi(b/2)}@f$, dimensionless and positive; 0.2807 at @c b=1, 1.123 at @c b=2.
 */
inline double blockChi2GeoMean(int b) {
    if (b <= 1) return kBlockChi2GeoMean1;                 // 2 exp(psi(1/2))
    double psi = (b % 2 == 1) ? -1.9635100260214235        // psi(1/2) = -gamma - 2 ln 2
                              : -0.5772156649015329;       // psi(1)   = -gamma
    double x   = (b % 2 == 1) ? 0.5 : 1.0;
    const double target = 0.5 * static_cast<double>(b);
    while (x + 1.0 <= target + 1e-9) { psi += 1.0 / x; x += 1.0; }
    return 2.0 * std::exp(psi);
}

/// Largest block size counted individually in the size histogram; larger blocks
/// go to the overflow bucket.  SPEC §5 bounds a LOS block at b <= 8 (code and
/// phase times bands); the headroom makes a violation of that bound visible
/// instead of merging it into the b=8 cell.
inline constexpr int kBlockBaardaMaxB = 12;

/**
 * @brief Outlier census over (station, satellite) LOS blocks of the swept rows.
 *
 * One instance per producer run.  Unlike @ref NetworkPriorResidual (an engine the run owns,
 * run.engines.prires), it lives in @c NetworkCarryState (@c ctx.carry.bb): the redundancy census
 * seam, which feeds it, formerly took @c ctx and not the run.  See the "Snapshot: exempt" note at
 * its declaration (network/state/RunContext.hpp).
 */
class NetworkBlockBaarda {
public:
    /// Ladder rungs, shared with the prior-residual census (SPEC §4's "census
    /// bins") so both files name their rung columns alike.  The unit differs;
    /// see the file banner before comparing occupancies.
    static constexpr int kLadderBins   = NetworkPriorResidual::kLadderBins;
    /// Index of the rung at 4 (@c ladder()[3]), which is also the value of the default report threshold.
    static constexpr int kLadder4Sigma = NetworkPriorResidual::kLadder4Sigma;
    /**
     * @brief The fixed exceedance rungs, the same table as the prior-residual census.
     *
     * Rung @c k counts blocks whose @f$t_B@f$ (a variance ratio, see the file banner)
     * exceeds @c ladder()[k].
     *
     * @return Reference to the process-wide rung table: @c kLadderBins ascending,
     *         dimensionless thresholds on @f$t_B@f$.
     */
    static const std::array<double, kLadderBins>& ladder() {
        return NetworkPriorResidual::ladder();
    }

    /// Calibration entries a family needs before its @f$\hat\sigma_0@f$ is trusted
    /// (here one entry per block).  Same value as D5, so the warm-up of D5, the
    /// prior-residual census and this census is one number.
    static constexpr double kWarmupRows = 200.0;

    /// One (family x label) exceedance ladder over @f$t_B@f$.  O(1) per block.
    struct Ladder {
        long long n_blocks      = 0;  ///< blocks folded into this ladder, uncheckable ones included.
        long long n_rows        = 0;  ///< data rows they span (the b-weighted denominator).
        long long n_uncheckable = 0;  ///< blocks whose @f$Q_{\tilde e,B}@f$ was singular or non-finite; counted, never inverted.
        long long n_raw_formal  = 0;  ///< blocks scaled with @f$\hat\sigma_0=1@f$ because the family had not warmed up, so @f$t_B \equiv T_B@f$.  Counted, not hidden.
        long long n_reported    = 0;  ///< blocks with @f$t_B >@f$ the report threshold.
        long long n_block_only  = 0;  ///< of those, blocks whose every row was individually below the same threshold: the population no existing tier sees (INC-3).
        std::array<long long, kLadderBins> bins{};  ///< cumulative exceedance: bins[k] = number of blocks with t_B > ladder()[k].
        double    sum_log_t    = 0.0; ///< sum of the log of the calibrated chi-square-1 equivalent (see @ref geoT), not of t_B.
        long long n_geo        = 0;   ///< blocks in @ref sum_log_t.
        /// Corroboration contingency (INC-2): row [0] = @f$t_B>@f$ threshold,
        /// row [1] = below; columns follow @ref PriorResidualCorrob.  All zero
        /// unless corroboration is armed.  The b-cell (row 0, Flat), loud blocks
        /// whose raw observables are flat, is the headline number.
        std::array<std::array<long long, kPriorResidualCorrobs>, 2> contingency{};

        // --- full identity of the worst block (invariant #4: a finding carries a name)
        double      max_t     = 0.0;  ///< largest @f$t_B@f$ seen.
        double      max_T     = 0.0;  ///< its raw @f$T_B@f$ (before @f$\hat\sigma_0@f$).
        double      max_row_t = 0.0;  ///< its loudest single row's @f$t_i@f$ (the row tier's view of the same block).
        int         max_b     = 0;    ///< its block size.
        int         max_station = -1; ///< its station index.
        std::string max_sat;          ///< its satellite.
        double      max_tow   = -1.0; ///< its TOW.
        bool        max_block_only = false;  ///< whether the worst block was invisible per row.

        /// @brief Fraction of blocks above ladder rung @p k (0 when empty).
        /// @param k Rung index into @c ladder(), 0 to @c kLadderBins-1; any other value returns 0.
        /// @return @c bins[k] divided by @c n_blocks, in [0,1]; uncheckable blocks stay in the
        ///         denominator and never in a bin.
        double frac(int k) const {
            if (n_blocks <= 0 || k < 0 || k >= kLadderBins) return 0.0;
            return static_cast<double>(bins[static_cast<std::size_t>(k)])
                 / static_cast<double>(n_blocks);
        }
        /// @brief Tail-robust calibration indicator: the geometric mean of the
        /// @f$\chi^2_1@f$-equivalent standardized block statistic.  A value of 1.0
        /// means the scale has converged, for any mix of block sizes.
        ///
        /// It is not the geometric mean of @f$t_B@f$ itself.  Under @f$H_0@f$,
        /// @f$E_{geo}[t_B] = 2e^{\psi(b/2)}/b@f$, which is 0.281 at @f$b=1@f$,
        /// 0.763 at @f$b=4@f$ and 0.878 at @f$b=8@f$, so a raw geometric mean over
        /// a mixed LOS population would move with the constellation's band plan and
        /// has no fixed reference.  Dividing the calibrated @f$\chi^2_1@f$
        /// equivalent by @ref kBlockChi2GeoMean1 removes that dependence, which
        /// makes this column comparable across families, runs and block sizes.  It
        /// plays the role of @c NetworkPriorResidual::Ladder::geoT2.
        ///
        /// @return Dimensionless geometric-mean ratio (1.0 when the scale has converged);
        ///         0 when no block has been folded into the geometric channel (@c n_geo = 0).
        double geoT() const {
            if (n_geo <= 0) return 0.0;
            return std::exp(sum_log_t / static_cast<double>(n_geo)) / kBlockChi2GeoMean1;
        }
        /// @brief Fraction of reported blocks that no row-level test flags.
        ///
        /// block_only / blocks_flagged, the headline number of INC-3.  Per SPEC
        /// §8.4, this number decides whether a response is worth writing.
        ///
        /// @return @c n_block_only divided by @c n_reported, in [0,1]; 0 when no block was reported.
        double blockOnlyFraction() const {
            if (n_reported <= 0) return 0.0;
            return static_cast<double>(n_block_only) / static_cast<double>(n_reported);
        }
        /// @brief Clear every counter and the worst-block identity to a default-constructed ladder.
        void reset() { *this = Ladder{}; }
    };

    /// One block as the feed site presents it.  Every value is raw (no
    /// @f$\hat\sigma_0@f$ applied): scaling is this class's job, so the feed site
    /// cannot standardize against the current epoch by mistake.
    struct Input {
        int              station = -1;    ///< station index (identity only).
        std::string_view sat;             ///< satellite, e.g. "G07": the second half of the block key and the source of the family.
        int              b = 0;           ///< block size (rows in the block).
        int              dof = 0;         ///< degrees of freedom of @ref T, set by the estimable form (@ref b when it dropped none); 0 (whole-block form): @ref b.
        double           T = 0.0;         ///< @f$T_B = \tilde e_B^\top Q^{-1}\tilde e_B / \mathrm{dof}@f$ (@c dof = @c b for the whole-block form).
        double           max_row_T = 0.0; ///< @f$\max_i \tilde e_i^2/Q_{ii}@f$ over the block's rows: the row tier's statistic on the same rows, in the same units as @ref T (the @f$b=1@f$ case), so the INC-3 comparison uses one scale.
        bool             uncheckable = false;  ///< @f$Q_{\tilde e,B}@f$ was singular or non-finite: count it, never invert it.
        int              n_code = 0;      ///< code rows in the block (composition, for the run-end readout).
        int              n_phase = 0;     ///< phase rows in the block.
        PriorResidualLabel label = PriorResidualLabel::Clean;  ///< assigned at the feed site; this class never labels.
        /// The whitened cofactor's eigenvalues, ascending, for the rank statistics of the
        /// estimable form (the first @ref n_lambda entries; 0 entries for the whole-block form).
        std::array<double, kBlockBaardaMaxB> lambda{};
        int              n_lambda = 0;    ///< entries of @ref lambda that are set.
    };

    /// Outcome of @ref addBlock, for the caller's per-epoch counters and events.
    struct BlockStat {
        bool   accepted   = false;  ///< entered a ladder (family live, inputs finite).
        bool   uncheckable = false; ///< counted as uncheckable; @ref t is meaningless.
        bool   raw_formal = false;  ///< the family had not warmed up: @f$\hat\sigma_0=1@f$.
        bool   reported   = false;  ///< @f$t_B@f$ cleared the report threshold.
        bool   block_only = false;  ///< reported, and every row individually quiet (INC-3).
        double t          = 0.0;    ///< @f$t_B@f$.
        double row_t      = 0.0;    ///< the loudest row's @f$t_i@f$.
        double sigma0     = 1.0;    ///< the frozen @f$\hat\sigma_0@f$ this block was scaled by.
        int    family     = -1;     ///< family index (constellation bin), -1 if not live.
        PriorResidualCorrob corrob = PriorResidualCorrob::NoEvidence;  ///< raw-observable verdict joined to the block; NoEvidence unless corroboration is armed and a resolver is installed.
    };

    /**
     * @brief Construct the block census for a set of constellation families.
     *
     * @param families      Family names: constellation letters ("G", "E", ...).
     *                      SPEC §4 asks for ladders "per (family x label)".  The
     *                      prior-residual census's families are carry families
     *                      and have no meaning for a line of sight, so the
     *                      partition here is the constellation, the only axis that
     *                      labels a whole block (a block spans code and phase rows
     *                      by construction, so a row-class family would have no
     *                      single value).
     * @param window_epochs @f$\hat\sigma_0@f$ forgetting window.
     * @param min_rows      Warm-up bar (blocks, not rows) before a family's
     *                      @f$\hat\sigma_0@f$ is trusted.
     * @param report_sigma  @c network.block_baarda_report_sigma: the trace and event
     *                      threshold on @f$t_B@f$.  Affects reporting only.
     * @param corroborate   Join the slip-QC raw-observable verdict (INC-2).
     * @param estimable_eps Floor on the redundancy number of a kept direction when the
     *                      sweep tests the estimable part of each block (see the file
     *                      banner); 0 selects the whole-block form.
     */
    NetworkBlockBaarda(std::vector<std::string> families, double window_epochs,
                       double min_rows = kWarmupRows, double report_sigma = 4.0,
                       bool corroborate = false, double estimable_eps = 0.0)
        : families_(std::move(families)),
          // >= 0, not > 0: min_rows = 0 is a valid request for no warm-up bar
          // (calibrate from the first block), and the loader clamps the knob to
          // >= 0 for that reason.  Only a negative value is replaced by the
          // default.
          min_rows_(min_rows >= 0.0 ? min_rows : kWarmupRows),
          report_sigma_(report_sigma > 0.0 ? report_sigma : 4.0),
          corroborate_(corroborate),
          estimable_eps_(estimable_eps > 0.0 ? estimable_eps : 0.0),
          // The sigma0 accumulator.  split_by_const = false because the family
          // already is the constellation; a second split in NetworkCarryVce would
          // key every bucket "G|G" and change only the name.
          // seed_floor_m2 = 1.0 (0.0 would become 1e-6).  beginEpoch sets sigma0 = 1 for an
          // unwarmed family whatever the seed; see the file banner, correction 2.
          inflation_(families_, window_epochs, /*split_by_const=*/false,
                     /*seed_floor_m2=*/1.0, /*seed_rate_m2ps=*/0.0),
          state_(families_.size()) {}

    /// @brief Whether the census is armed.
    /// @return Whether any family is live (an unarmed instance is inert).
    bool enabled() const { return !families_.empty(); }
    /** @brief Family names, indexed by family index. @return The list given at construction; empty when inert. */
    const std::vector<std::string>& families() const { return families_; }
    /** @brief Report threshold on @f$t_B@f$. @return Dimensionless variance ratio; positive (4.0 when unset). */
    double reportSigma() const { return report_sigma_; }
    /** @brief Whether the raw-observable corroboration join is armed. @return True when corroboration was requested. */
    bool   corroborating() const { return corroborate_; }
    /// @brief Whether the estimable form of the block test is selected.
    /// @return Whether the sweep tests the estimable part of each block (the file banner).
    bool   estimable() const { return estimable_eps_ > 0.0; }
    /// @brief Redundancy-number floor of the estimable form.
    /// @return The floor on a kept direction's redundancy number; 0 when not estimable.
    double estimableEps() const { return estimable_eps_; }

    /// @brief Family index of a satellite's constellation.
    /// @param sat Satellite id such as "G07"; an empty view maps to -1.
    /// @return Family index for @p sat, or -1 when its constellation was not
    ///         requested.  A family is named by its constellation's one-letter key
    ///         ("G", "E", ...).
    int familyIndex(std::string_view sat) const {
        if (sat.empty()) return -1;
        const std::string sys = constellationKey(systemOfSat(sat));
        for (std::size_t i = 0; i < families_.size(); ++i)
            if (families_[i] == sys) return static_cast<int>(i);
        return -1;
    }

    /// @brief Install the raw-observable verdict resolver (INC-2).
    ///
    /// Injected rather than
    /// passed through the call chain, as in the prior-residual census: the slip-QC
    /// channel is an engine of the run (run.engines.slip_qc) that this class does not
    /// know, and networkBlockBaardaArm installs the resolver at the run's start.
    ///
    /// @param fn Resolver from (station index, satellite id) to the block's
    ///           @ref PriorResidualCorrob verdict; called once per checkable block (an uncheckable
    ///           one is accepted without a call), and only while corroboration is armed.
    void setCorroborator(std::function<PriorResidualCorrob(int, std::string_view)> fn) {
        corroborator_ = std::move(fn);
    }

    /**
     * @brief Predict step: freeze this epoch's @f$\hat\sigma_0@f$ and clear the
     *        per-epoch ladders.
     *
     * The order is the contract: every family's estimate is read (through the
     * previous epoch) before @ref NetworkCarryVce::beginEpoch decays the
     * accumulator, so a block is never standardized by a calibration it
     * contributed to.  @c clean is always true: a datum-changed epoch is a FRAME
     * population to measure, not one to drop (the prior-residual census passes
     * true for the same reason).
     *
     * @param content_time_s Epoch content time (continuous GPS s); the accumulator only stores it.
     *                       Each call forgets by one fixed step, whatever time has passed.
     * @param tow            Epoch GPS time of week (s); stamps the worst-block identity.
     */
    void beginEpoch(double content_time_s, double tow) {
        if (!enabled()) return;
        last_tow_ = tow;
        ++n_epochs_;
        for (std::size_t f = 0; f < state_.size(); ++f) {
            FamilyState& st = state_[f];
            const NetworkCarryVce::Estimate e =
                inflation_.estimate(families_[f], std::string());
            // Test n_eff, not robust_floor > 0: an empty bucket returns seed_floor_,
            // so robust_floor does not indicate whether data exists.  The explicit
            // n_eff > 0 keeps a min_rows = 0 family from reading warm before any
            // block has been folded (0 >= 0 is true), so a family with no
            // calibration data never reports itself calibrated.
            if (e.n_eff > 0.0 && e.n_eff >= min_rows_ && e.robust_floor > 0.0
                && std::isfinite(e.robust_floor)) {
                st.sigma0 = std::sqrt(e.robust_floor);
                st.warm   = true;
            } else {
                st.sigma0 = 1.0;      // raw-formal: t_B == T_B, and each block is flagged so
                st.warm   = false;
            }
            st.n_eff = e.n_eff;
            for (auto& l : st.epoch) l.reset();
        }
        ep_blocks_ = ep_uncheckable_ = ep_reported_ = ep_block_only_ = 0;
        ep_max_t_ = 0.0;
        inflation_.beginEpoch(content_time_s, /*clean=*/true);
    }

    /**
     * @brief Update step: fold one (station, satellite) block.
     *
     * @param in One block as the feed site presents it, every value raw (no
     *           @f$\hat\sigma_0@f$ applied); scaling by the frozen family sigma0 happens here.
     * @return The outcome, for the caller's events and counters.
     */
    BlockStat addBlock(const Input& in) {
        BlockStat out;
        if (!enabled()) return out;
        const int f = familyIndex(in.sat);
        if (f < 0) return out;                    // constellation not requested
        out.family = f;
        FamilyState& st = state_[static_cast<std::size_t>(f)];

        // Composition and size histogram come before any usability screen.  "Every
        // block had one row" and "the block tier found nothing" are different
        // findings, and invariant #4 requires that a reader can tell them apart.
        if (in.b > 0) {
            const std::size_t bi = static_cast<std::size_t>(
                std::min(in.b, kBlockBaardaMaxB + 1) - 1);
            ++b_hist_[bi];
            if (in.n_code > 0 && in.n_phase > 0) ++n_mixed_;
            else if (in.n_code > 0)              ++n_code_only_;
            else if (in.n_phase > 0)             ++n_phase_only_;
            if (estimable()) noteRank(in);
        }

        Ladder& L = st.epoch[static_cast<std::size_t>(in.label)];
        Ladder& R = st.run[static_cast<std::size_t>(in.label)];

        if (in.uncheckable) {
            ++L.n_uncheckable; ++R.n_uncheckable;
            ++L.n_blocks;      ++R.n_blocks;
            L.n_rows += in.b;  R.n_rows += in.b;
            ++ep_blocks_; ++ep_uncheckable_;
            out.accepted = true; out.uncheckable = true;
            return out;                            // never inverted, never calibrated
        }
        if (!(in.T >= 0.0) || !std::isfinite(in.T) || in.b <= 0) return out;

        // --- no censoring ----------------------------------------------------
        // The calibration is fed before any threshold is consulted, with a
        // chi-square-b to chi-square-1 rescaling so a mixed-b population is not
        // mis-scaled (file banner, correction 1).
        const int dof = (in.dof > 0) ? in.dof : in.b;   // the tested directions, all b rows unless the estimable form dropped some
        const double u2 = in.T * static_cast<double>(dof)
                        * (kBlockChi2GeoMean1 / blockChi2GeoMean(dof));
        if (u2 > 0.0 && std::isfinite(u2))
            inflation_.addRow(families_[static_cast<std::size_t>(f)], std::string(),
                              std::sqrt(u2), /*gap_s=*/0.0, /*post_var=*/0.0,
                              /*fold_var=*/1.0);

        const double s2 = st.sigma0 * st.sigma0;
        out.sigma0     = st.sigma0;
        out.raw_formal = !st.warm;
        out.t          = (s2 > 0.0) ? in.T / s2 : in.T;
        out.row_t      = (s2 > 0.0) ? in.max_row_T / s2 : in.max_row_T;
        out.accepted   = true;

        ++L.n_blocks;      ++R.n_blocks;
        L.n_rows += in.b;  R.n_rows += in.b;
        if (out.raw_formal) { ++L.n_raw_formal; ++R.n_raw_formal; }

        const auto& lad = ladder();
        for (int k = 0; k < kLadderBins; ++k) {
            if (!(out.t > lad[static_cast<std::size_t>(k)])) break;  // ascends: first miss ends it
            ++L.bins[static_cast<std::size_t>(k)];
            ++R.bins[static_cast<std::size_t>(k)];
        }
        // The geo channel takes the calibrated chi-square-1 equivalent, not t_B.
        // A raw geometric mean of t_B depends on b and cannot be read on a mixed
        // LOS population; see Ladder::geoT.
        const double un = (s2 > 0.0) ? u2 / s2 : u2;
        if (un > 0.0 && std::isfinite(un)) {
            const double lu = std::log(un);
            L.sum_log_t += lu; ++L.n_geo;
            R.sum_log_t += lu; ++R.n_geo;
        }

        out.reported = out.t > report_sigma_;
        // A block is block_only when it is loud and every one of its rows was
        // individually quiet at the same threshold in the same units.  No existing
        // tier sees that population, and SPEC §8.4 makes its fraction the number
        // that decides whether a response is worth writing (INC-3, the
        // census's distinct output).
        out.block_only = out.reported && !(out.row_t > report_sigma_);
        if (out.reported) {
            ++L.n_reported; ++R.n_reported;
            ++ep_reported_;
            if (out.block_only) { ++L.n_block_only; ++R.n_block_only; ++ep_block_only_; }
        }

        if (corroborate_ && corroborator_) {
            out.corrob = corroborator_(in.station, in.sat);
            const std::size_t row = out.reported ? 0u : 1u;
            const std::size_t col = static_cast<std::size_t>(out.corrob);
            ++L.contingency[row][col];
            ++R.contingency[row][col];
        }

        auto keepMax = [&](Ladder& lg) {
            if (!(out.t > lg.max_t)) return;
            lg.max_t = out.t;   lg.max_T = in.T;   lg.max_row_t = out.row_t;
            lg.max_b = in.b;    lg.max_station = in.station;
            lg.max_sat.assign(in.sat.begin(), in.sat.end());
            lg.max_tow = last_tow_;
            lg.max_block_only = out.block_only;
        };
        keepMax(L);
        keepMax(R);

        ++ep_blocks_;
        if (out.t > ep_max_t_) ep_max_t_ = out.t;
        return out;
    }

    // --- readout ----------------------------------------------------------
    /**
     * @brief This epoch's ladder for one (family, label).
     * @param f Family index from @ref familyIndex, 0 to @c families().size()-1; not range-checked.
     * @param l Label the feed site assigned to the blocks.
     * @return Reference to the live ladder, whose counters beginEpoch() clears each epoch.
     */
    const Ladder& epochLadder(int f, PriorResidualLabel l) const {
        return state_[static_cast<std::size_t>(f)].epoch[static_cast<std::size_t>(l)];
    }
    /**
     * @brief The run-cumulative ladder for one (family, label).
     * @param f Family index from @ref familyIndex, 0 to @c families().size()-1; not range-checked.
     * @param l Label the feed site assigned to the blocks.
     * @return Reference to the live ladder, accumulated since construction.
     */
    const Ladder& runLadder(int f, PriorResidualLabel l) const {
        return state_[static_cast<std::size_t>(f)].run[static_cast<std::size_t>(l)];
    }
    /**
     * @brief The family's @f$\hat\sigma_0@f$ frozen for this epoch.
     * @param f Family index; not range-checked.
     * @return Dimensionless scale that standardizes @f$T_B@f$ into @f$t_B@f$; 1.0 while the
     *         family is below warm-up.
     */
    double    sigma0(int f) const     { return state_[static_cast<std::size_t>(f)].sigma0; }
    /**
     * @brief Whether the family's sigma0 is a calibration or the warm-up fallback.
     * @param f Family index; not range-checked.
     * @return True when enough blocks have been folded for @ref sigma0 to be trusted; false when
     *         it is the raw-formal value 1.0.
     */
    bool      sigma0Warm(int f) const { return state_[static_cast<std::size_t>(f)].warm; }
    /**
     * @brief Forgetting-weighted block count behind the family's calibration.
     * @param f Family index; not range-checked.
     * @return Effective number of blocks (not rows) in the sigma0 accumulator at the last beginEpoch().
     */
    double    sigma0Neff(int f) const { return state_[static_cast<std::size_t>(f)].n_eff; }
    /** @brief Epochs beginEpoch() has advanced. @return Count since construction (the seam-ran denominator); 0 when inert. */
    long long epochs() const          { return n_epochs_; }
    /** @brief Blocks folded this epoch. @return Count including uncheckable blocks, over all families. */
    long long epochBlocks() const     { return ep_blocks_; }
    /** @brief Uncheckable blocks this epoch. @return Count of blocks whose cofactor was singular or non-finite. */
    long long epochUncheckable() const{ return ep_uncheckable_; }
    /** @brief Blocks over the report threshold this epoch. @return Count with @f$t_B@f$ above @ref reportSigma. */
    long long epochReported() const   { return ep_reported_; }
    /** @brief Block-only blocks this epoch. @return Count of reported blocks whose every row was individually quiet. */
    long long epochBlockOnly() const  { return ep_block_only_; }
    /** @brief Worst checkable block this epoch. @return Largest @f$t_B@f$ (dimensionless); 0 when no checkable block was folded. */
    double    epochMaxT() const       { return ep_max_t_; }
    /** @brief Time of the latest epoch. @return GPS time of week (s) given to beginEpoch(); -1 before the first call. */
    double    lastTow() const         { return last_tow_; }

    /// @brief Run-cumulative block-size histogram; index k counts blocks with b = k+1,
    /// and the last cell is the "> kBlockBaardaMaxB" overflow.
    /// @return Reference to the @c kBlockBaardaMaxB+1 cell array of block counts; all zero before the first block.
    const std::array<long long, kBlockBaardaMaxB + 1>& sizeHistogram() const {
        return b_hist_;
    }
    /** @brief Blocks mixing code and phase rows. @return Run-cumulative count of blocks with both kinds of row. */
    long long runMixedBlocks() const     { return n_mixed_; }
    /** @brief Blocks made only of code rows. @return Run-cumulative count. */
    long long runCodeOnlyBlocks() const  { return n_code_only_; }
    /** @brief Blocks made only of phase rows. @return Run-cumulative count. */
    long long runPhaseOnlyBlocks() const { return n_phase_only_; }

    /// @brief Run-cumulative count of blocks of @p b rows (the overflow cell for @p b above
    /// @ref kBlockBaardaMaxB) that kept @p dof directions.  Filled only by the estimable
    /// form; 0 for a whole-block run and for any index out of range.
    /// @param b   Block size in rows, at least 1; larger than @c kBlockBaardaMaxB selects the overflow cell.
    /// @param dof Directions kept by the estimable form, 0 to @c kBlockBaardaMaxB.
    /// @return Number of blocks in that (rows, kept directions) cell.
    long long rankHistogram(int b, int dof) const {
        if (b < 1 || dof < 0 || dof > kBlockBaardaMaxB) return 0;
        return rank_hist_[static_cast<std::size_t>(std::min(b, kBlockBaardaMaxB + 1) - 1)]
                         [static_cast<std::size_t>(dof)];
    }
    /// @brief Blocks of @p b rows whose whitened-cofactor spectrum was recorded.
    /// @param b Block size in rows, at least 1; larger than @c kBlockBaardaMaxB selects the overflow cell.
    /// @return Number of recorded spectra (estimable form only); 0 for @p b below 1.
    long long spectrumCount(int b) const {
        if (b < 1) return 0;
        return spectrum_n_[static_cast<std::size_t>(std::min(b, kBlockBaardaMaxB + 1) - 1)];
    }
    /// @brief Mean of the @p k-th smallest redundancy number (0-based) over the blocks of @p b
    /// rows: the typical shape of the cofactor's spectrum, absorbed directions first.
    /// @param b Block size in rows, at least 1; larger than @c kBlockBaardaMaxB selects the overflow cell.
    /// @param k Zero-based position in the ascending eigenvalue list, 0 to @c kBlockBaardaMaxB-1.
    /// @return Mean eigenvalue of the whitened cofactor (a redundancy number in [0,1]); 0 when
    ///         no spectrum was recorded for @p b or @p k is out of range.
    double spectrumMean(int b, int k) const {
        const long long n = spectrumCount(b);
        if (n <= 0 || k < 0 || k >= kBlockBaardaMaxB) return 0.0;
        return spectrum_sum_[static_cast<std::size_t>(std::min(b, kBlockBaardaMaxB + 1) - 1)]
                            [static_cast<std::size_t>(k)] / static_cast<double>(n);
    }

    /// @brief Blocks over the whole run in one family, all labels.
    /// @param f Family index from @ref familyIndex; not range-checked.
    /// @return Run-cumulative block count of the family, uncheckable blocks included.
    long long runBlocks(int f) const {
        long long n = 0;
        for (int l = 0; l < kPriorResidualLabels; ++l)
            n += runLadder(f, static_cast<PriorResidualLabel>(l)).n_blocks;
        return n;
    }
    /** @brief Blocks over the whole run in every family and label. @return Run-cumulative block count. */
    long long runBlocksTotal() const {
        long long n = 0;
        for (std::size_t f = 0; f < families_.size(); ++f) n += runBlocks(static_cast<int>(f));
        return n;
    }

private:
    struct FamilyState {
        std::array<Ladder, kPriorResidualLabels> epoch{};
        std::array<Ladder, kPriorResidualLabels> run{};
        double    sigma0 = 1.0;   ///< frozen at beginEpoch (through the previous epoch).
        bool      warm   = false;
        double    n_eff  = 0.0;
    };

    std::vector<std::string> families_;
    double                   min_rows_;
    double                   report_sigma_;
    bool                     corroborate_;
    double                   estimable_eps_;   ///< floor on a kept direction's redundancy number; 0 = whole-block form.
    NetworkCarryVce          inflation_;
    std::vector<FamilyState> state_;
    std::function<PriorResidualCorrob(int, std::string_view)> corroborator_;

    double    last_tow_ = -1.0;
    long long n_epochs_ = 0;
    long long ep_blocks_ = 0, ep_uncheckable_ = 0, ep_reported_ = 0, ep_block_only_ = 0;
    double    ep_max_t_ = 0.0;
    std::array<long long, kBlockBaardaMaxB + 1> b_hist_{};
    long long n_mixed_ = 0, n_code_only_ = 0, n_phase_only_ = 0;

    /// Rank statistics of the estimable form: blocks by (row count, kept directions) and the
    /// summed eigenvalue spectrum by row count.  Same row-count cells as @c b_hist_.
    std::array<std::array<long long, kBlockBaardaMaxB + 1>, kBlockBaardaMaxB + 1> rank_hist_{};
    std::array<std::array<double, kBlockBaardaMaxB>, kBlockBaardaMaxB + 1> spectrum_sum_{};
    std::array<long long, kBlockBaardaMaxB + 1> spectrum_n_{};

    /// Record one block's kept directions and spectrum (estimable form only).
    void noteRank(const Input& in) {
        const std::size_t bi = static_cast<std::size_t>(
            std::min(in.b, kBlockBaardaMaxB + 1) - 1);
        ++rank_hist_[bi][static_cast<std::size_t>(std::clamp(in.dof, 0, kBlockBaardaMaxB))];
        if (in.n_lambda <= 0) return;
        const int n = std::min(in.n_lambda, kBlockBaardaMaxB);
        for (int k = 0; k < n; ++k)
            spectrum_sum_[bi][static_cast<std::size_t>(k)] += in.lambda[static_cast<std::size_t>(k)];
        ++spectrum_n_[bi];
    }
};

// ===========================================================================
//  Sweep and emission (network/qc/BlockBaarda.cpp)
// ===========================================================================

/// One reportable block, held until the emission seam writes its event row.  The
/// identity is what makes the finding usable (invariant #4): a ladder occupancy
/// without a name cannot be acted on or refuted.
struct BlockBaardaHit {
    int                 station = -1;  ///< station index (roster index, not a name).
    std::string         sat;           ///< satellite id, e.g. "G07".
    int                 b = 0;         ///< block size (rows in the block).
    int                 dof = 0;       ///< directions tested, set by the estimable form; 0 = whole-block form.
    double              t = 0.0;       ///< @f$t_B@f$.
    double              row_t = 0.0;   ///< the loudest single row's @f$t_i@f$ (the row tier's view).
    double              T = 0.0;       ///< raw @f$T_B@f$ (before @f$\hat\sigma_0@f$).
    double              sigma0 = 1.0;  ///< the frozen family @f$\hat\sigma_0@f$ the block was scaled by (1.0 when raw formal).
    int                 n_code = 0,   ///< code rows in the block.
                        n_phase = 0;  ///< phase rows in the block.
    bool                block_only = false;  ///< loud block, every row individually quiet (INC-3).
    bool                raw_formal = false;  ///< family had not warmed up.
    PriorResidualLabel  label  = PriorResidualLabel::Clean;  ///< label assigned at the feed site.
    PriorResidualCorrob corrob = PriorResidualCorrob::NoEvidence;  ///< raw-observable verdict joined to the block (NoEvidence unless corroboration is armed).
};

/// Run-total tallies (standing invariant #4, statistical form).  Without
/// denominators, "the sweep ran and found nothing" cannot be told apart from "the
/// sweep never ran", so passes, station sweeps, blocks and the size histogram are
/// reported before any finding.  A run whose blocks were all @f$b=1@f$ produces a
/// ladder identical to the scalar w-test and an INC-3 fraction of 0 by
/// construction; @ref NetworkBlockBaarda::sizeHistogram distinguishes that case
/// from a real null result.
struct NetworkBlockBaardaTallies {
    long long passes         = 0;  ///< emission-seam invocations (whether the wiring executed at all).
    long long epochs         = 0;  ///< of those, passes whose epoch carried at least one block.
    long long station_sweeps = 0;  ///< per-station block sweeps performed.
    long long blocks         = 0;  ///< blocks enumerated.
    long long rows           = 0;  ///< data rows they spanned.
    long long unnamed_rows   = 0;  ///< swept data rows whose satellite could not be named, so they joined no block (an iono_sh_row is the usual cause); also incremented once per block whose post-fit residual is non-finite, which is then skipped.
    long long uncheckable    = 0;  ///< blocks that gave no statistic; counted, their identity is not kept.
    long long singular       = 0;  ///< of those: no direction reached the floor (estimable form); a bad pivot or quadratic form (whole-block).
    long long nonfinite      = 0;  ///< of those: a non-finite entry, or (estimable form) a weight not above 0.
    long long reported       = 0;  ///< blocks over the report threshold.
    long long block_only     = 0;  ///< of those, the population no row-level tier sees (INC-3).
    long long events         = 0;  ///< event rows emitted (rate-limited).
    long long no_resid       = 0;  ///< stations skipped because the post-fit residual could not be formed.
    double    wall_ms        = 0.0;///< run-total wall time inside the sweep and the emission.
    double    max_t          = 0.0;///< worst @f$t_B@f$ of the run.
    std::string max_id;            ///< its identity, "#STATION_INDEX/SAT b=… @tow …" (roster index, not name).
};

/// The part of one LOS block the data can test: the output of @ref blockEstimableForm.
struct BlockEstimableForm {
    int    dof = 0;            ///< Directions kept: whitened-cofactor eigenvalues at or above the floor.
    int    rows_testable = 0;  ///< Rows whose own redundancy number @f$w_iQ_{ii}@f$ is at or above the floor.
    double quad = 0.0;         ///< @f$\tilde e^\top Q^{+}\tilde e@f$ over the kept directions (a sum of squares; @f$\sigma_0^2\chi^2_{dof}@f$ under the null).
    double max_row_T = 0.0;    ///< @f$\max_i \tilde e_i^2/Q_{ii}@f$ over the testable rows; 0 when there are none.
    bool   nonfinite = false;  ///< A non-finite entry, a non-positive weight or a shape mismatch: no statistic.
    int    n_lambda = 0;       ///< Entries of @ref lambda that are set (the block size, capped at @ref kBlockBaardaMaxB).
    std::array<double, kBlockBaardaMaxB> lambda{};  ///< The whitened cofactor's eigenvalues, ascending.
};

/**
 * @brief The estimable form of one LOS block's quadratic form (see the file banner).
 *
 * Whitens the cofactor with the row weights, eigen-decomposes it, keeps the directions
 * whose eigenvalue (a redundancy number in [0,1]) is at least @p eps and sums their
 * squared standardized components.  A pure function of its arguments, so the unit
 * tests drive it with cofactors of known spectrum.
 *
 * @param Q    The @f$b\times b@f$ residual cofactor (@ref GnssProcessor::NetworkNormalEquations::blockResidualCofactor "NetworkNormalEquations::blockResidualCofactor").
 * @param w    The block's row information weights, @f$1/\sigma_i^2@f$.
 * @param e    The block's post-fit residuals.
 * @param eps  Floor on a kept direction's redundancy number (in a run, network.block_baarda_estimable_eps).
 * @return The form; @c nonfinite when the inputs cannot give one.  @c dof = 0 means the
 *         block has no direction above the floor and is uncheckable.
 */
BlockEstimableForm blockEstimableForm(const Eigen::MatrixXd& Q, const Eigen::VectorXd& w,
                                      const Eigen::VectorXd& e, double eps);

struct NetworkRunContext;   // network/state/RunContext.hpp, included in the .cpp only
struct NetworkRunTraces;    // network/diag/RunTraces.hpp, included in the .cpp only

/// One block's residual cofactor, computed ahead of the sweep (@ref networkBlockBaardaCofactors).
struct BlockBaardaCofactor {
    std::string     sat;        ///< the block's satellite
    bool            ok{false};  ///< false: the cofactor call threw (the sweep skips the block)
    Eigen::MatrixXd Q;          ///< the cofactor @c blockResidualCofactor returned
};

/**
 * @brief Sweep one station's (station, satellite) blocks: the costly tier of INC-1.
 *
 * Called from the redundancy census's swept branch (never from its free tier), so
 * it inherits the census's stride, targeted-escalation and trip schedule and adds
 * no scheduler of its own (SPEC §4).  Everything it needs is already in scope at
 * that site: the kernel, the station's slot, the hoisted datum-frame covariance,
 * the row classes and the per-row satellite produced by the census's classifier.
 *
 * Rows are grouped by satellite over data rows only.  Pins and coupling rows are
 * excluded because, on a within-epoch re-solve, the assembly's coupling rows are
 * re-whitened in a copy and no longer describe the system that was solved.
 *
 * @param acc             The run accumulator (@ref GnssProcessor::NetworkBlockBaarda::beginEpoch "NetworkBlockBaarda::beginEpoch" already called).
 * @param kernel          Solved arrowhead kernel (@ref GnssProcessor::NetworkNormalEquations::blockResidualCofactor "NetworkNormalEquations::blockResidualCofactor").
 * @param slot            This station's kernel slot (@c est_index_of, never the roster index).
 * @param station_index   Roster index, for identity only.
 * @param R               The station assembly (row stack).
 * @param cls             Per-row classes from the census's classifier.
 * @param sat             Per-row satellite from the same classifier ("" = unnamed).
 * @param resid           Post-fit residuals @f$y - A_s x_s - A_r x_r@f$, in @c R.y's row order.
 * @param cov_free        Datum-frame shared covariance, built once by the census.
 * @param responded_sats  Satellites at this station on which the estimator has
 *                        already responded this epoch (a pending-reseed
 *                        ambiguity).  This is an estimator-side signal on purpose:
 *                        the INC-2 corroboration is the raw-observable side, and
 *                        if the label and the corroboration came from one source,
 *                        SPEC §8.2's positive control would be circular.
 * @param datum_changed   This epoch re-realized the datum, so the label is FRAME
 *                        unless the block is already RESPONDED.  RESPONDED takes
 *                        precedence, per SPEC §4's "union of its rows' labels" rule.
 * @param tallies         [in/out] run totals.
 * @param hits            [out] reportable blocks, appended.
 * @param cofactors       The station's cofactors from @ref GnssProcessor::networkBlockBaardaCofactors "networkBlockBaardaCofactors", or null
 *                        (the default) to compute each block's cofactor here.
 */
void networkBlockBaardaSweepStation(NetworkBlockBaarda& acc,
                                    const NetworkNormalEquations& kernel,
                                    std::size_t slot, int station_index,
                                    const StationAssembly& R,
                                    const std::vector<NetRowClass>& cls,
                                    const std::vector<std::string>& sat,
                                    const Eigen::VectorXd& resid,
                                    const Eigen::MatrixXd& cov_free,
                                    const std::set<std::string>& responded_sats,
                                    bool datum_changed,
                                    NetworkBlockBaardaTallies& tallies,
                                    std::vector<BlockBaardaHit>& hits,
                                    const std::vector<BlockBaardaCofactor>* cofactors = nullptr);

/**
 * @brief The residual cofactors @ref GnssProcessor::networkBlockBaardaSweepStation "networkBlockBaardaSweepStation" needs for one station,
 *        computed ahead of the sweep (@c network.parallel_redundancy_census).
 *
 * The same blocks, in the same order, and the same @c blockResidualCofactor call the sweep makes:
 * a block the sweep would skip before its cofactor (no requested family, a non-finite residual)
 * gets no entry, and a call that throws gets an entry with @c ok false.  Reads only its arguments
 * (@p acc through const queries), so the census can compute several stations at once; the sweep
 * then reads the list through its @p cofactors argument and is otherwise unchanged.
 *
 * @param acc       The run accumulator, read through const queries (whether it is armed and
 *                  which families are requested).
 * @param kernel    Solved arrowhead kernel (@ref GnssProcessor::NetworkNormalEquations::blockResidualCofactor "NetworkNormalEquations::blockResidualCofactor").
 * @param slot      This station's kernel slot (@c est_index_of, never the roster index).
 * @param R         The station assembly (row stack).
 * @param cls       Per-row classes from the census's classifier.
 * @param sat       Per-row satellite from the same classifier ("" = unnamed).
 * @param resid     Post-fit residuals @f$y - A_s x_s - A_r x_r@f$, in @c R.y's row order.
 * @param cov_free  Datum-frame shared covariance, built once by the census.
 * @param cov_packed @p cov_free packed for many products, or null (the same bits either way).
 * @return One entry per tested block, in the sweep's block order.  Empty when the accumulator is
 *         not armed or the residual, class or satellite vectors do not cover the rows.
 */
std::vector<BlockBaardaCofactor> networkBlockBaardaCofactors(const NetworkBlockBaarda& acc,
                                                             const NetworkNormalEquations& kernel,
                                                             std::size_t slot,
                                                             const StationAssembly& R,
                                                             const std::vector<NetRowClass>& cls,
                                                             const std::vector<std::string>& sat,
                                                             const Eigen::VectorXd& resid,
                                                             const Eigen::MatrixXd& cov_free,
                                                             const PackedRightFactor* cov_packed = nullptr);

/**
 * @brief Whether a block's residual cofactor is safe to invert.
 *
 * The uncheckable test of SPEC §3, exposed so the unit tests can drive it
 * directly.  @ref GnssProcessor::NetworkNormalEquations::blockResidualCofactor "NetworkNormalEquations::blockResidualCofactor" does not clamp, so
 * a fully-leveraged block arrives singular and is counted rather than inverted.
 *
 * @param Q          The @f$b\times b@f$ residual cofactor.
 * @param rcond_eps  Relative conditioning floor on the LDLᵀ pivots.
 * @param singular   [out] set when the conditioning test rejected it.
 * @param nonfinite  [out] set when an entry was not finite.
 * @return true when the cofactor is square, finite and every LDLᵀ pivot is positive with the
 *         smallest above @p rcond_eps times the largest; false when it is singular, ill
 *         conditioned or not finite (@p singular or @p nonfinite then say which).
 */
bool blockCofactorIsCheckable(const Eigen::MatrixXd& Q, double rcond_eps,
                              bool* singular, bool* nonfinite);

/// Relative pivot floor for @ref GnssProcessor::blockCofactorIsCheckable "blockCofactorIsCheckable".  A block whose smallest
/// LDLᵀ pivot is more than 10 decades below its largest is numerically
/// rank-deficient at double precision, and its @f$T_B@f$ would be dominated by
/// round-off in the direction the data does not constrain.
inline constexpr double kBlockCofactorRcondEps = 1e-10;

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp

/**
 * @brief Per-epoch emission: trace rows, event rows, epoch-status scalars.
 *
 * A row of kNetworkEpochObservers (slot FrameDiag, inside SB_FRAMEDIAG) after @c networkRedundancyCensus,
 * which fed the accumulator this epoch.  It is called on every accepted epoch and returns at once unless
 * @c ctx.knobs.bb_on.
 *
 * Epoch form (generated by scripts/nom_ep1_cut.py): the run and the epoch
 * replace the explicit parameters; the definition binds each former parameter in its preamble,
 * under its former name.
 *
 * @param run The run (network/driver/Run.hpp). Written through non-const bindings: run.ctx (ctx),
 *            run.traces (traces). Read: run.config (config_), run.log (log),
 *            run.setup.stations (stations).
 * @param ep The epoch, read only. Bindings: ep.se (se), ep.events.census.bb_hits (bb_hits).
 *
 * The former parameters, by binding:
 *   - @p ctx = run.ctx.
 *   - @p config_ = run.config.
 *   - @p log = run.log.
 *   - @p traces = run.traces.
 *   - @p se = ep.se.
 *   - @p stations = run.setup.stations.
 */
void networkBlockBaardaEmit(NetworkRun& run, const NetworkEpoch& ep);

/// @brief Run-end readout (invariant #4): denominators first, then the ladders, then the
/// INC-3 fraction, which SPEC §8.4 makes the number that decides whether a response
/// is worth writing.
/// @param ctx       The run context: the block-Baarda accumulator and tallies are read.
/// @param log       The network logger the readout is written to.
/// @param stations  The station roster, read only to name the station of the largest block
///                  statistic.
void networkBlockBaardaRunEnd(const NetworkRunContext& ctx,
                              const std::shared_ptr<spdlog::logger>& log,
                              const std::vector<NetStation>& stations);

/**
 * @brief The predict half of the block-Baarda census (BLOCKFORMAL): each family's sigma0
 *        through the previous epoch is frozen and the per-epoch ladders cleared before the
 *        census's rider feeds this epoch's blocks.
 *
 * Under network block-Baarda (ctx.knobs.bb_on), its first line.  The body is the frozen driver
 * text, moved by scripts/nom_ep2_cut.py.
 *
 * @param run The run: ctx.carry.bb (written).
 * @param ep  The epoch, read: clock.pl_now_s, se.time.tow.
 */
void networkBlockBaardaPredict(NetworkRun& run, const NetworkEpoch& ep);
// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the BlockFormal LOS-block census.
 *
 * The table's row for the BlockFormal LOS-block census; the report is the overload
 * above.
 *
 * Gate: prints under `ctx.knobs.bb_on`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkBlockBaardaRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

struct NetworkRun;

/**
 * @brief Seats the block-Baarda census and its corroboration resolver when the census is armed.
 *
 * A census arm.  An unarmed run keeps the default-constructed empty-family instance.  Setup
 * builder: called once from Application::runNetwork, in the order
 * scripts/nom3_designs/EP4_design.md section 2 states.
 *
 * @param run The network run; fills run.ctx.carry.bb.
 */
void networkBlockBaardaArm(NetworkRun& run);

/// @brief Run-scope counters of BlockBaarda, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct BlockBaardaCounters {

    /// BlockFormal LOS block census tallies.  Named `bb`, not `block`:
    /// `ctx.counters.bb` is the run-total POD and `ctx.carry.bb` is the accumulator that
    /// produced it, two different objects spelled the same on purpose so a reader does
    /// not have to remember which mechanism owns which prefix.  It is not the redundancy
    /// census's `redun_*` block: that one counts rows, this one counts blocks, and their
    /// denominators are not interchangeable.
    NetworkBlockBaardaTallies bb;
};

}  // namespace GnssProcessor
