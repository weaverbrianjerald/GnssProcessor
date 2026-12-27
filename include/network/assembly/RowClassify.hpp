#pragma once
/**
 * @file RowClassify.hpp
 * @brief The shared row classifier for every assembled network row, read from the row's
 *        declared contribution kind, and the shared-column family pass.
 *
 * `classifyRow` and the shared-column family/label pass live here so that the
 * attribution (`src/core/network/qc/RhsAttrib.cpp`), the prefit instrument
 * (`network/qc/PrefitCensus.hpp`: census, structural fuse, seed-birth tripwire,
 * topology ledger), the redundancy census and the other row readers all use one verdict
 * about what a row is.
 *
 * ## Where a row's class comes from
 *
 * Every row of a station block carries a @ref GnssProcessor::RowTag "RowTag", appended by the site that built
 * the row (network/assembly/Contributions.hpp).  The class is a function
 * of the tag's kind (@ref GnssProcessor::rowClassOfKind "rowClassOfKind"), read in one place.  It is not inferred from
 * the row's coefficients, which filed the phase and code rows of a station-unique
 * (satellite, signal) as @c obs_other.
 *
 * ## What a class means
 *
 *  - @c obs_code / @c obs_phase: observation rows, by their declared observation type
 *    (the code and phase kinds of the split, the companion code and second phase
 *    channels included).
 *  - @c obs_other: UNCLASSIFIED.  A row with no tag, an unset kind, or a kind that is
 *    not a station row (a diagonal prior or a shared kind tagged onto a row).  The
 *    contributions table counts these rows on its own integrity line (expected 0); a
 *    reader keeps them out of the code and phase pools.  The class keeps its index and
 *    its name because both are trace contracts (the census columns, the event text).
 *  - @c iono_sh_row: the SH-VTEC to slant-ionosphere tie rows.  A data class, but it
 *    carries no receiver clock, so the census does not common-mode-centre it.
 *  - @c pivot_pin / @c local_pin_row: the station constraint rows (ambiguity and eq34 pins, the anchor-level hold,
 *    GLONASS anchors, GIM and zero-ionosphere rows, SD-EWL rows) and the prior rows of the gradients, the phase
 *    colour, the wet delay and the position: a hard gauge pin when the row's weight is at least
 *    @ref GnssProcessor::kNetPivotPinWeight "kNetPivotPinWeight", a soft local prior or anchor row otherwise.
 *  - @c cpl_row: the coupling rows and the whitened carried-prior block rows
 *    (@ref GnssProcessor::contributionInCouplingRegion "contributionInCouplingRegion"); they are statements about the carry, not data.
 *
 * Only the four data classes feed the census and the fuse (@ref GnssProcessor::isDataRowClass "isDataRowClass").  A
 * healthy pivot pin has a standardized deviation of about 1e7 by design and would
 * dominate any statistic it entered.
 *
 * ## The RAIM pool's admission rule
 *
 * The carried-phase RAIM pools (the post-fit pass, Raim.cpp, and the within-epoch
 * assess, RaimWithinEpoch.cpp) admit a row to the pool of an ambiguity column when its
 * coefficient on the column exceeds 0.5 and its kind is one @ref GnssProcessor::raimPoolAdmitsKind "raimPoolAdmitsKind"
 * declares: the observation phase rows, the coupling and block carried-prior rows, and the
 * SD-EWL constraint rows.
 * Every admission is counted per kind (@c RaimPoolAdmissionTally, network/qc/Raim.hpp), and a
 * row of any other kind that clears 0.5 is counted as refused (expected 0).
 *
 * Either of the keys @c network.raim_pool_data_rows_only and @c network.raim_prior_channel (both default off,
 * the second on in the reference files) replaces the rule in both pools by the second setting of
 * @ref GnssProcessor::raimPoolAdmitsRow "raimPoolAdmitsRow": the observation phase rows only, each to the pool of the
 * column its tag names.  The refused counts then hold the carried-prior and SD-EWL rows that cleared 0.5; the
 * prior channel tests the carried-prior rows on their own (network/qc/RaimPriorChannel.hpp).
 */

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <Eigen/Dense>

#include "network/assembly/Contributions.hpp"   // RowTag, ContributionKind

namespace GnssProcessor {

class NetworkEstimator;
struct StationAssembly;

/// Family tag of a shared column, read once per epoch from the estimator's column
/// identity (@ref GnssProcessor::sharedColumnFamily "sharedColumnFamily").  The families match the label prefixes of
/// NetworkEstimator::sharedColumnLabel ("SH" / "PB:" / "CB:" / "CLK:"); a clone of any
/// kind (a clock clone "CLKC:"; a bias clone "PBC:" or "CBC:") and a
/// shared-history column ("HIST:") are @c Other.
enum class NetColFam : char { Sh, Pb, Cb, Clk, Other };

/**
 * @brief The family of one shared column, and its satellite, from the estimator's
 *        column identity (@c NetworkEstimator::sharedColumnIdentity).
 *
 * A satellite column (clock, code bias, phase bias) gives @c Clk, @c Cb or @c Pb and
 * its satellite.  A column with no satellite identity is an SH-VTEC coefficient
 * (@c Sh, either shell) unless it is a clone (a clock clone, or a phase- or
 * code-bias clone) or a shared-history column, which are
 * @c Other, as is a column out of range.  A bias clone is not a bias of its family: its
 * label ("PBC:", "CBC:") does not match the "PB:" and "CB:" prefixes, and its column
 * identity is withheld (@c sharedColumnIdentity is false).
 *
 * @param est The estimator whose current epoch layout is being classified.
 * @param col The shared column.
 * @param sat Optional out: the column's satellite, written for @c Clk, @c Cb and
 *            @c Pb only.  Pass nullptr to skip.
 * @return The family.
 */
NetColFam sharedColumnFamily(const NetworkEstimator& est, Eigen::Index col,
                             std::string* sat = nullptr);

/// Row class.  The enumerator order of the four data classes is the census's
/// column order (@ref GnssProcessor::dataClassIndex "dataClassIndex"); reordering them changes the trace header.
enum class NetRowClass : unsigned char {
    ObsCode = 0,     ///< @c obs_code
    ObsPhase = 1,    ///< @c obs_phase
    ObsOther = 2,    ///< @c obs_other: unclassified (no tag, an unset kind, or a kind that is not a station row)
    IonoShRow = 3,   ///< @c iono_sh_row
    PivotPin = 4,    ///< @c pivot_pin
    LocalPinRow = 5, ///< @c local_pin_row
    CplRow = 6       ///< @c cpl_row
};

/// Number of data classes (the census/fuse domain).
inline constexpr int kNetDataClasses = 4;

/// The weight at and above which a station constraint row is a hard gauge pin
/// (@c pivot_pin) rather than a soft local prior row (@c local_pin_row).  The ambiguity
/// and eq34 pins fold at 1e10.
inline constexpr double kNetPivotPinWeight = 1e9;

/**
 * @brief Is a row class one of the four data classes of the census (@c kNetDataClasses)?
 * @param c The row class.
 * @return Whether @p c is a data class: an observation equation, an unclassified row
 *         or an SH↔slant tie row.  Pins and coupling rows are excluded.
 */
inline constexpr bool isDataRowClass(NetRowClass c) {
    return static_cast<unsigned char>(c) < static_cast<unsigned char>(kNetDataClasses);
}

/**
 * @brief Census column of a data class.
 * @param c The row class.
 * @return Census column index of a data class (0..3), or −1 for pins/coupling.
 */
inline constexpr int dataClassIndex(NetRowClass c) {
    return isDataRowClass(c) ? static_cast<int>(c) : -1;
}

/// @brief The stable wire name of a row class: @c obs_code, @c obs_phase, @c obs_other,
///        @c iono_sh_row, @c pivot_pin, @c local_pin_row or @c cpl_row.
/// @param c The row class.
/// @return The class's stable wire name (the string the attribution dumps and
///         the census events have always used).  Never null.
const char* rowClassName(NetRowClass c);

/**
 * @brief Is a kind an observation code row: @c DataCode (the latched code signal) or
 *        @c DataCodeCompanion (the second code channel's companion and fallback rows)?
 * @param k The kind.
 * @return True for those two kinds.
 */
bool isCodeObservationKind(ContributionKind k);

/**
 * @brief Is a kind an observation phase row: @c DataPhase (the latched phase signal) or
 *        @c DataPhaseSecond (a second phase channel)?
 * @param k The kind.
 * @return True for those two kinds.
 */
bool isPhaseObservationKind(ContributionKind k);

/**
 * @brief The class every reader files a row of a declared kind under: the one map from
 *        contribution kind to row class.
 *
 * | kinds | class |
 * | --- | --- |
 * | @c DataCode, @c DataCodeCompanion | @c obs_code |
 * | @c DataPhase, @c DataPhaseSecond | @c obs_phase |
 * | @c ShIonoTie | @c iono_sh_row |
 * | @c AmbiguityPin, the three eq34 rows, @c AnchorLevelHold, both GLONASS anchors, @c SimZeroIono, @c TropoGradientPrior, @c GimIono, @c SdEwl, @c PhaseColourBirth, @c PhaseColourBackstop, @c ZwdBirth, @c RxPositionPrior | @c pivot_pin when @p w >= @c kNetPivotPinWeight, else @c local_pin_row |
 * | @c CouplingScalar, the eight @c Block*Carry kinds | @c cpl_row |
 * | every other kind (a diagonal prior or a shared kind, which no row should carry), and @c Unset | @c obs_other (unclassified) |
 *
 * @param k The row's kind.
 * @param w The row's information weight (read for the constraint rows only).
 * @return The class.
 */
NetRowClass rowClassOfKind(ContributionKind k, double w);

/**
 * @brief The tag of one row of a station block.
 * @param R   The station's assembly.
 * @param row Row index into @c R.A_s / @c R.A_r.
 * @return @c R.row_tags[row], or a default tag (@c Unset, no satellite, no signal) when
 *         the block has no tag for the row (counted by the contributions table's
 *         "station rows without a tag" line).
 */
const RowTag& rowTagAt(const StationAssembly& R, Eigen::Index row);

/**
 * @brief The observation code of an observation row, from its tag ("C1W", "L1C").
 * @param t The row's tag.
 * @return The code of the tag's signal under the kind's observation type; empty for a
 *         kind that is not an observation or a tag without a signal.
 */
std::string rowObservationCode(const RowTag& t);

/**
 * @brief Classify one assembled row of one station from its tag.
 *
 * @param R       The station's assembled block.
 * @param row     Row index into @c R.A_s / @c R.A_r / @c R.w / @c R.y.  A row
 *                beyond @c R.w is treated as weight 1.
 * @param row_sat Optional out: the satellite the row's tag names (its line of sight;
 *                for a whitened row, its primary row's), written only while still empty
 *                and only when the tag names one, so a caller may pre-seed it.  Pass
 *                nullptr to skip.
 * @return @ref GnssProcessor::rowClassOfKind "rowClassOfKind" of the row's tag (@ref GnssProcessor::rowTagAt "rowTagAt") and weight.
 */
NetRowClass classifyRow(const StationAssembly& R, Eigen::Index row, std::string* row_sat);

/**
 * @brief The carried-phase RAIM pools' declared admission rule: may a row of this kind
 *        enter the pool of an ambiguity column whose coefficient on it exceeds 0.5?
 *
 * Admitted: the observation phase rows (@c DataPhase, @c DataPhaseSecond, which carry
 * exactly +1 on their ambiguity column), the carried-prior rows of the coupling region
 * (@c CouplingScalar and the eight @c Block*Carry kinds: a whitened block
 * row is one row of L⁻¹ and touches the ambiguity columns pushed before its own), and the
 * SD-EWL constraint rows (@c SdEwl: whitened between-satellite rows on the ambiguity
 * columns, which were measured clearing 0.5).  The rule
 * reproduces the population the coefficient test alone admits.  It is in force only with
 * network.raim_pool_data_rows_only and network.raim_prior_channel both off (@ref raimPoolAdmitsRow).
 *
 * @param k The row's kind.
 * @return True for the twelve admitted kinds.
 */
bool raimPoolAdmitsKind(ContributionKind k);

/**
 * @brief The subject of a carried ambiguity column of a RAIM pool: its satellite and
 *        signal as a tag, for @ref GnssProcessor::raimPoolAdmitsRow "raimPoolAdmitsRow".
 *
 * @param sat    The pool entry's RINEX satellite id (@c PlAmb::sat, "G05").
 * @param signal The pool entry's signal (@c PlAmb::signal, the ambiguity key's signal,
 *               "L1W").
 * @return A tag of kind @c DataPhase naming that satellite and signal; a satellite or a
 *         signal that does not parse leaves that field default, and then no row's tag
 *         names the column.
 */
RowTag raimPoolColumnSubject(std::string_view sat, std::string_view signal);

/**
 * @brief Does a row's tag name a column's satellite and signal?
 *
 * @param row    The row's tag.
 * @param column The column's subject (@ref GnssProcessor::raimPoolColumnSubject "raimPoolColumnSubject").
 * @return True when both tags name the same valid satellite and the same signal.  A
 *         default (unparsed) satellite or signal names nothing.
 */
bool rowTagNamesColumn(const RowTag& row, const RowTag& column);

/**
 * @brief The carried-phase RAIM pools' admission of one row to the pool of one ambiguity
 *        column, with the run's knob off or on (network.raim_pool_data_rows_only or network.raim_prior_channel).
 *
 *  - **Off** (neither key on): the row's coefficient on the column exceeds 0.5 and
 *    @ref GnssProcessor::raimPoolAdmitsKind "raimPoolAdmitsKind" admits its kind, so a whitened carried-prior row enters the
 *    pool of every column it clears.
 *  - **On**: the row is an observation phase row (@ref GnssProcessor::isPhaseObservationKind "isPhaseObservationKind") whose tag
 *    names the column's satellite and signal (@ref GnssProcessor::rowTagNamesColumn "rowTagNamesColumn").  The coefficient
 *    is not read: an observation phase row carries +1 on its own ambiguity column and
 *    nothing on any other, and the pools count, per phase row, every column on which the
 *    coefficient test and the tag disagree (@c RaimPoolAdmissionTally::noteOwnColumn,
 *    0 expected).  The carried-prior rows and the SD-EWL rows enter no pool.
 *
 * @param row            The row's tag.
 * @param clears         Whether the row's coefficient on the column exceeds 0.5 in
 *                       magnitude (read with the knob off only).
 * @param column         The column's subject (@ref GnssProcessor::raimPoolColumnSubject "raimPoolColumnSubject"; read with the
 *                       knob on only).
 * @param data_rows_only The knob, as resolved for the run (@c NetworkKnobs).
 * @return Whether the row enters the column's pool.
 */
bool raimPoolAdmitsRow(const RowTag& row, bool clears, const RowTag& column,
                       bool data_rows_only);

/**
 * @brief One epoch's shared-column labels, families, per-column satellite, and
 *        the two SH mean columns, built once per epoch for the readers that need a
 *        column's identity (the attribution's per-family norms and its target columns,
 *        the topology ledger's column events).
 *
 * The shared layout is rebuilt every epoch, so this map is not valid across
 * epochs.  A label lookup that throws falls back to @c "col<index>" instead of aborting
 * the walk, so a diagnostic degrades instead of stopping the run.  A row's class does
 * not read it (@ref classifyRow reads the tag).
 */
struct SharedColumnMap {
    Eigen::Index             n{0};        ///< number of shared columns.
    std::vector<std::string> label;       ///< per-column label (size @ref n).
    std::vector<NetColFam>   fam;         ///< per-column family (size @ref n).
    std::vector<std::string> col_sat;     ///< per-column satellite id (CLK / CB / PB columns), empty for SH / unparsed.
    Eigen::Index             c00_l1{-1};  ///< column of @c SH:C:0:0  (−1 = absent).
    Eigen::Index             c00_l2{-1};  ///< column of @c SH2:C:0:0 (−1 = absent).
};

/**
 * @brief Build the epoch's shared-column map from the estimator's labels (kept for the
 *        traces) and column identities (the families, the satellites and the two SH
 *        mean columns).
 * @param est The estimator whose current epoch layout is being classified.
 * @param n   Shared-column count (@c est.numShared()); a non-positive value
 *            yields an empty map.
 * @return The map for this epoch's layout: labels, families, satellites and the two SH mean
 *         columns, all sized @p n; a default (empty, @c n = 0) map when @p n is not positive.
 */
SharedColumnMap buildSharedColumnMap(const NetworkEstimator& est, Eigen::Index n);

} // namespace GnssProcessor
