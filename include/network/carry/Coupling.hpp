#pragma once
/**
 * @file Coupling.hpp
 * @brief Conditional local-carry coupling-row builder for the PPP-RTK network
 *        producer: the per-station assembly of the pseudo-observation rows that
 *        couple each carried local column (ambiguity, wet delay, receiver biases, phase colour, position offsets and
 *        the optional ionosphere and receiver clock) to the free shared border (Odijk S-conditional carry).
 *
 * The legacy phase-leveling carry folds an independent diagonal prior on each
 * carried local.  The conditional carry (network.carry_conditional_coupling)
 * instead injects one row per carried column, @f$A_r{:}{+}1@f$ / @f$A_s{:}M_{rj}@f$, with
 * @f$y=(\hat r_{\text{prev}}-r_{\text{lin}})+\sum_{\text{present}}M_{rj}\hat s_{\text{prev},j}@f$
 * and @f$\sigma^2=\text{var\_eff}+\sum_{\text{departed}}M_{rj}^2 P_{\text{prev},jj}@f$.
 * This removes the double count of shared information, so the recursion equals the
 * batch solve.  The time update (carry_coupling_time_update) shrinks each present column by
 * @f$\kappa_j=P_{\text{prev}}/(P_{\text{prev}}+q_j\Delta t)@f$ and re-projects the
 * shrink gauge-orthogonally (@ref GnssProcessor::CouplingRowBuilder::tuGaugeRestore "CouplingRowBuilder::tuGaugeRestore").  The gauge projection
 * (carry_coupling_gauge_project) extends the same re-projection to the truncated
 * columns, whose deletion breaks the row's gauge invariance.
 *
 * @ref GnssProcessor::CouplingRowBuilder "CouplingRowBuilder" is constructed fresh per station inside the PASS-B OpenMP
 * produce loop (and once per epoch for the absent stations, network/carry/CouplingAbsent.hpp).  It holds the scratch
 * (the pending rows @c crows and @c block) and owns no cross-epoch state.  The coupling type vocabulary
 * (@ref GnssProcessor::CoupledShared "CoupledShared", @ref GnssProcessor::CplRowRaw "CplRowRaw", @ref GnssProcessor::kCouplingSparsifyRelThresh "kCouplingSparsifyRelThresh") and the
 * per-station slot @ref GnssProcessor::StationAssembly "StationAssembly" are defined in network/driver/RunTypes.hpp,
 * which this header @c \#includes.
 */

#include "network/driver/RunTypes.hpp"   // CoupledShared / CplRowRaw / LocalCarry / StationAssembly / SharedParamKind (via Estimator.hpp)
#include "network/carry/CouplingExact.hpp"  // CouplingExactEpoch / CouplingExactRow
#include "network/state/Entities.hpp"   // net::SatSignalTable (the reinit history)
#include "config/NetworkConfigTypes.hpp"

#include <Eigen/Dense>

#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include <cstdint>

namespace spdlog { class logger; }

namespace GnssProcessor {

struct GlobalVtecShConfig;   // config/GnssConfigTypes.hpp; reference member only (q_per_degree read in the .cpp)
struct SharedHistoryState;   // network/carry/SharedHistory.hpp; pointer member only

/// One pending conditional coupling row of the scalar path, with a single +1 at its local column: the present
/// shared terms are kept as ordinary @f$A_s@f$ coefficients, and the departed terms are already
/// marginalized into @c w.  Buffered per station in @ref CouplingRowBuilder and batch-appended by
/// @ref CouplingRowBuilder::appendCouplingRows.  The rows of a whitened block are a @ref PendCplBlock.
struct PendCplRow {
    Eigen::Index local_col{0};  ///< A_r column of the carried local state the row constrains.
    std::vector<std::pair<Eigen::Index, double>> shared;  ///< (present free shared col, M_rj)
    double y{0.0};  ///< Row right-hand side: (r̂_prev − r_lin) + Σ_present M_rj ŝ_prev,j (m).
    double w{0.0};  ///< Row weight: 1/σ².
    /// The row's contribution tag: @c CouplingScalar with its column's identity.
    /// @ref CouplingRowBuilder::appendCouplingRows appends it to @c StationAssembly::row_tags
    /// in lockstep with the row.  Default @c Unset: a row no builder tagged is caught by
    /// the tag check (@c checkStationTags).
    RowTag tag{};
};

/// The pending rows of a station's whitened block (@ref CouplingRowBuilder::buildLocalBlock):
/// @f$L^{-1}[I\,|\,M\,|\,y]@f$ at unit weight.  Row k is a row of @f$L^{-1}@f$, dense over the block's local
/// columns; its primary column and its tag are those of @c StationAssembly::pl_blk.rows[k].  Appended behind the first @c pl_blk.row0 scalar rows.
struct PendCplBlock {
    Eigen::MatrixXd Hr;   ///< Local coefficients (rows by the station's local columns); 0 rows: no block.
    Eigen::MatrixXd Hs;   ///< Shared coefficients (rows by shared columns).
    Eigen::VectorXd z;    ///< Right-hand sides.
};

/// One injectable carried column of a station as collected by the PASS-B inject pre-pass of a station
/// block (the float vehicle, or network.phase_leveling_local_block); the input of
/// @ref CouplingRowBuilder::buildLocalBlock.  Every admission predicate (gauge pin, pending reseed, free-epoch
/// latch, finite x_lin, live carry, gap ≤ max) has already run, so a column absent from this list is marginalized out.
/// (The float vehicle lists a freed or past-gap ambiguity at birth strength, except one from before a tested stop.)
struct LocalBlockCol {
    Eigen::Index      col;      ///< A_r column of the carried local state
    double            x_lin;    ///< this epoch's linearization point of that state (m)
    const LocalCarry* lc;       ///< the carry entry (value_abs, regression, harvest block + index)
    double            var_eff;  ///< prior variance (m²), by the family's rule (ambiguity: var + q·gap, floored, × VCE)
    double            gap;      ///< clamped inter-epoch gap (s); the Δt of the κ time update
    double            vce_fac;  ///< an ambiguity's VCE factor α² already in @c var_eff (1 when off or another family); cross terms scale by √(α_i²·α_j²)
    /// The entry is the station's carried tropospheric ZWD column, not an ambiguity
    /// (@c network.carry_zwd_in_block).  The builder's algebra never reads the flag: it splits
    /// @c pl_blk_zwd_cols / @c pl_blk_zwd_missing_cross out of the ambiguity population and names the
    /// row's kind (@ref localBlockColKind), by which the RAIM prior channel picks its response.
    /// Default false, so an existing 6-element brace-init keeps its meaning.
    bool              is_zwd{false};
    /// The entry is one of the station's carried per-LOS slant-iono columns, not an
    /// ambiguity (@c network.carry_iono_in_block).  Like @c is_zwd it is
    /// telemetry only (the builder's algebra never reads it); it splits
    /// @c pl_blk_iono_cols / @c pl_blk_iono_missing_cross out of the ambiguity
    /// population.  Default false, so an existing 6- or 7-element brace-init keeps its
    /// meaning.
    bool              is_iono{false};
    /// The entry is one of the station's carried receiver-clock-family columns: the
    /// primary clock, or an ISB under @c network.carry_rx_clock_isb
    /// (@c network.carry_rx_clock_in_block).  Like @c is_zwd / @c is_iono it is telemetry
    /// only (the builder's algebra never reads it); it splits @c pl_blk_rxclk_cols /
    /// @c pl_blk_rxclk_missing_cross out of the ambiguity population.  The clock's
    /// carried mean is the drift-extrapolated prediction; the injector supplies it by
    /// pointing @c lc at a predicted copy of the carry entry, so the builder needs no
    /// special case.  Default false, so an existing brace-init keeps its meaning.
    bool              is_rx_clk{false};
    /// With @c is_rx_clk set: the clock-family entry is one of the station's per-system
    /// ISB columns rather than its primary receiver clock.  Telemetry
    /// only (read by @c pl_blk_rxclk_isb_cols alone).  The algebraic difference lives in
    /// the injector (an ISB is carried as a pure random walk, the clock about a carried
    /// drift), not here.
    bool              is_rx_isb{false};
    /// The entry is one of the station's carried receiver code-bias columns
    /// (@c network.carry_rx_code_bias_in_block).  Not read by the algebra, like @c is_rx_clk: it splits
    /// @c pl_blk_rxcb_cols / @c pl_blk_rxcb_missing_cross out of the ambiguity population, records a refused
    /// column in @c R.rxcb_refused and names the row's kind (@ref localBlockColKind), by which the RAIM
    /// prior channel picks its response.  Default false, so an existing brace-init keeps its meaning.
    bool              is_rx_cb{false};
    /// The column's Gauss-Markov transition coefficient (the phase-colour
    /// state): the injector passes a predicted copy of the carry entry (value and border
    /// coefficients already times phi) and the transitioned variance, and the builder
    /// scales the column's harvested cross covariances by phi as well
    /// (cov(phi x, y) = phi cov(x, y)).  1 (default) leaves every existing column
    /// unchanged: the scaling is skipped, so an existing brace-init keeps its meaning.
    double            phi{1.0};
    /// The entry is a phase-colour column.  Not read by the algebra: the flag names the row's kind, and a
    /// refused column is recorded in @c R.pc_refused, so it gets the backstop birth row.
    bool              is_pc{false};
    /// The column's satellite, where it has one (an ambiguity, a slant ionosphere, a phase
    /// colour): the identity of the block row whose primary column this is.
    /// The row's kind follows from the flags above (@ref localBlockColKind).
    SatId             sat{};
    /// The column's signal, where it has one (an ambiguity's phase signal, a receiver code
    /// bias's code signal, a receiver phase bias's phase signal).
    SignalId          signal{};
    /// The entry is one of the station's carried eq34 receiver phase-bias columns
    /// (@c network.phase_datum_eq34_rpb_in_block).  Telemetry only, like @c is_rx_cb: it
    /// splits @c pl_blk_rxpb_cols / @c pl_blk_rxpb_missing_cross out of the ambiguity
    /// population and names the row's kind.  Default false, so every existing brace-init keeps
    /// its meaning.
    bool              is_rx_pb{false};
    /// The entry is one of the station's carried position offsets, east, north or up
    /// (@c network.station_position_prior).  Not read by the algebra, like @c is_pc: a refused column is
    /// recorded in @c R.pos_refused so the station gets the backstop row, a kept one's variance parts go to
    /// @c R.pos_var_parts (an opening's re-solve reads them), and the flag names the row's kind.  Last
    /// member and default false, so every existing brace-init keeps its meaning.
    bool              is_rx_pos{false};
};

/**
 * @brief The contribution kind of the whitened block row whose primary column is @p c
 *        (from the column's family flags, the ones the builder's telemetry
 *        already reads).
 * @param c The block column.
 * @return @c BlockZwdCarry, @c BlockIonoCarry, @c BlockRxClockCarry (an ISB included),
 *         @c BlockRxCbCarry, @c BlockRxPbCarry, @c BlockPhaseColourCarry, @c BlockRxPositionCarry, or
 *         @c BlockAmbiguityCarry for a column with no flag.
 */
ContributionKind localBlockColKind(const LocalBlockCol& c);

/// One buffered present-column term of a scalar-route coupling row, under the border time update or
/// the gauge projection.  The coefficient (κ-shrunk under the time update) is held back so that the
/// row can be gauge-re-projected before it is finalized.
struct TuEnt {
    Eigen::Index c;   ///< shared column
    double m_shr;     ///< κ-shrunk coefficient (post-restore = final)
    double m_un;      ///< unshrunk harvested coefficient
    double s_prev;    ///< last epoch's solved value (RHS term)
    char   cc;        ///< constellation letter ('\0' = none/SH)
    SharedParamKind kind{SharedParamKind::Clock};  ///< coupling kind
};

/// Per-station conditional coupling-row builder.  Constructed fresh for each present carry-eligible
/// station inside the PASS-B OpenMP produce loop: fresh construction is the per-station scratch reset.
/// (The absent update builds one, serially, for all absent stations and calls only @ref exactRowIngredients,
/// which buffers no row.)  It holds the pending rows (@c crows, @c block), the slot @c R and the const inputs
/// of the member functions.  @ref buildLocalBlock builds a station's block; @ref buildCplRow a column outside it, and
/// the ambiguity, wet-delay, phase-colour and position columns of a block that did not factorize;
/// @ref appendCouplingRows then batch-appends the rows into @c R.A_s / @c R.A_r / @c R.w / @c R.y.
///
/// An aggregate (no user-declared constructor): the 10 leading const, value and
/// reference members (@c est through @c R) are set by brace-init at the construction
/// site; the scratch container @c crows default-initializes empty, and @c sats / @c loop_ep
/// (re-admission window), @c cxu / @c cxu_cross / @c shx (exact update) and @c pb_q_classes /
/// @c pb_q_sats (phase-bias rates) are assigned after construction when armed.
/// Owns no cross-epoch state: the reinit history it reads (@c sat_signals) lives in
/// the run's entity tables and is passed by const reference.
struct CouplingRowBuilder {
    const NetworkEstimator&    est;               ///< column layout (const queries only)
    const GlobalVtecShConfig&  shc;               ///< SH q ladder (couplingQ)
    double                     q_clock;           ///< Clock process noise (m²/s)
    double                     q_cb;              ///< CodeBias process noise
    double                     q_pb;              ///< PhaseBias process noise
    bool                       carry_cpl_tu;      ///< border time update, κ shrink
    /// Hold each (constellation, kind) coefficient sum at its harvest value when the row
    /// is truncated, instead of at the surviving-present value (knob
    /// network.carry_coupling_gauge_project).  See @ref CouplingRowBuilder::tuGaugeRestore.
    bool                       carry_cpl_gauge;
    /// Consult the reinit history (@c tu_reinit) even with the κ time update off, and probe the
    /// (kind, sat, signal) key as well as the sat-wide wildcard (knob
    /// network.carry_coupling_reinit_sources).  See @ref CouplingRowBuilder::tuReinitSince.
    bool                       carry_cpl_reinit;
    /// The satellite signals, for their reinit history (see
    /// @c net::SatSignalState::tu_reinit): kind → content time of the last reinit fold;
    /// read-only here (uncounted lookups, safe in the parallel produce).  The
    /// satellite-wide @c SignalId{} is the wildcard: the clock-QC and datum-slip feeds
    /// mark a whole satellite, and the realization-step feeds mark one (sat, signal)
    /// family.
    const net::SatSignalTable& sat_signals;
    StationAssembly&           R;                 ///< the station's PASS-B slot (asm_res[i]); absent update: a scratch

    std::vector<PendCplRow>    crows{};    ///< pending scalar-path rows
    PendCplBlock               block{};    ///< pending rows of the station's whitened block
    /// Re-admission re-coupling edge (network.readmit_coupling_marg_ep): satellite →
    /// loop-epoch index at which its post-re-admission marginalization expires.  While
    /// @c loop_ep < expiry, a coupling term on that satellite's shared columns takes the departed
    /// route (σ² += M²·P_prev, coefficient dropped), so the row is not conditioned on a column still
    /// settling from its cold re-registration.  On the exact route a term with a dense row never takes it.
    /// (The network-wide DD episodes after eclipse returns, once attributed to this edge, were the DD
    /// trace's reference satellite returning.)  The windows are @c net::SatelliteState::readmit_marg
    /// of this table (uncounted lookups, safe in the parallel produce).  Null = off.
    const net::SatTable* sats{nullptr};
    long long                                loop_ep{0};   ///< this epoch's n_loop_epochs (the expiry basis)
    /// The exact conditional time update (network.carry_coupling_exact_update):
    /// this epoch's inputs, built serially before the produce loop.  Null = off (the plain
    /// time-update route, byte-identical).  A row takes the exact route when the epoch is @c ok and
    /// the row was harvested at the stash the epoch's dense block belongs to.
    const CouplingExactEpoch*                cxu{nullptr};
    /// network.carry_coupling_exact_cross: with @c cxu, add the exact update's
    /// bracket between two rows of a station's local block (@ref buildLocalBlock).  False
    /// = the per-row form (byte-identical).
    bool                                     cxu_cross{false};
    /// network.carry_coupling_shared_history: the held compression and this
    /// epoch's history columns (network/carry/SharedHistory.hpp), read-only here.  A row on the
    /// exact route emits its history terms on the registered columns; every other row
    /// (the time-update route, a stale generation) marginalizes them into its variance.  Null =
    /// off (byte-identical).
    const SharedHistoryState*                shx{nullptr};
    /// network.sat_phase_bias_q_classes or network.sat_phase_bias_drift: the phase-bias classes (empty with the
    /// drift alone) and the satellite table their blocks and drifts are read from (network/carry/PhaseBiasQClass.hpp).
    /// Null = both off: every phase-bias term takes @c q_pb (byte-identical).
    const std::vector<NetworkPbQClass>*      pb_q_classes{nullptr};
    const net::SatTable*                     pb_q_sats{nullptr};   ///< The satellite table of @c pb_q_classes.

    /// @brief Whether a coupling term takes the departed route because its satellite was re-admitted recently.
    /// @param cs The carried coupling term (a SH term or one with no satellite is never diverted).
    /// @return True (and counted) when @p cs sits on a satellite inside its re-admission window.
    ///         False when @c sats is null, the window has expired, or the term does not qualify.
    bool readmitDiverted(const CoupledShared& cs);
    /// @brief Resolve @p cs to its shared-border column this epoch, or −1 if it has departed.
    /// @param cs The carried coupling term (its kind, satellite and signal, or SH indices, name the parameter).
    /// @return Column index of the shared parameter in this epoch's estimator layout; -1 when the
    ///         parameter is not registered this epoch.
    Eigen::Index resolveSharedCol(const CoupledShared& cs) const;
    /// @brief Per-kind border process noise: the registry's rate (m²/s; a clock's is filter.process_noise.sat_clock_q,
    /// also while the clock anchor folds that clock at its own rate), and the per-degree SH value (TECU²/s).
    /// @param cs The carried coupling term (its kind selects the rate; SH terms also use degree and layer).
    /// @return Rate of the term's shared parameter: @c q_clock, @c q_cb, or for a phase bias its drift or class rate,
    ///         else @c q_pb; for an SH coefficient of degree n the layer's per-degree value, divided by n² for n > 0.
    double couplingQ(const CoupledShared& cs) const;
    /// @brief Gauge re-projection: hold each (constellation, kind) coefficient
    /// sum at the value the harvest regression had, so that the row observes the datum
    /// gauge exactly as much as its @f$A_r=+1@f$ local requires, and no more.
    ///
    /// The harvest identity is @f$M^{\mathsf T}g_s=-g_r(c)@f$, not @f$M^{\mathsf T}g_s=0@f$
    /// (a Galileo ambiguity row measures @f$\Sigma_E=-1@f$ exactly, because the E gauge
    /// moves E ambiguities by +1).  The target is
    /// therefore the harvested sum; forcing the sum to zero would itself inject a gauge
    /// observation on every row whose local carries gauge weight.
    ///
    /// @param ents      buffered present terms; @c m_shr is updated in place.
    /// @param trunc_sum per (constellation, kind) sum of the coefficients of the
    ///        truncated columns (departed, or forced onto the departed route by a reinit
    ///        or a re-admission window).  @c nullptr reproduces the plain time-update behaviour
    ///        byte-for-byte: the deficit is then the κ shrink alone, which is correct
    ///        only when nothing was truncated.
    ///
    /// The time update restores @f$\Sigma_{\text{present}}(m_{un}-m_{shr})@f$, which does not see a
    /// departed column: deleting its coefficient leaves @f$\Sigma_{\text{family}}M=-M_{dep}@f$,
    /// and the row becomes a high-weight observation of the current gauge pinned at the
    /// old realization.  The null-space gate then reads the system as over-specified and
    /// withholds.  Folding the truncated coefficients into the same deficit corrects
    /// departures and the κ shrink in one expression, and reduces exactly to the plain time update
    /// when nothing departed.  A family with truncated mass and no present recipient is
    /// counted (@c R.cpl_gauge_orphan) and left uncorrected.
    void tuGaugeRestore(std::vector<TuEnt>& ents,
                        const std::map<std::pair<char, int>, double>* trunc_sum) const;
    /// @brief Whether a coupling term's shared column was re-realized after the row was harvested.
    /// @param cs      The carried coupling term (its kind, satellite and signal select the history key).
    /// @param since_s Content time (s) at which the row was last seen; only reinit marks later than this count.
    /// @return True when the (kind, sat[, signal]) column was reinit-folded after @p since_s
    ///         (q = ∞, marginalize).  Always false with both @c carry_cpl_tu and
    ///         @c carry_cpl_reinit off.
    bool tuReinitSince(const CoupledShared& cs, double since_s) const;
    /// @brief Build one coupling row for carried local column @p col (buffered, not yet appended).
    ///
    /// @p sat and @p signal name the column (the row's tag carries them, with
    /// the kind @c CouplingScalar, which the builder sets); the defaults name none (a column
    /// with no satellite, the wet delay).
    /// @param col       A_r column of the carried local state the row constrains.
    /// @param x_lin_val This epoch's linearization point of that state (m).
    /// @param lc        The carry entry (carried absolute value, coupling terms, last-seen time).
    /// @param var_eff   Final prior variance (m²), by the family's rule (an ambiguity: var + q·gap, floored, × VCE).
    /// @param gap       Clamped inter-epoch gap (s); the Δt of the κ time update.
    /// @param sat       The column's satellite for the row's tag (default: none).
    /// @param signal    The column's signal for the row's tag (default: none).
    /// @param[out] parts When non-null and the row is built, receives the row's variance parts
    ///        (its variance is rowVarSigma2(var_eff, parts)); untouched otherwise.
    void buildCplRow(Eigen::Index col, double x_lin_val,
                     const LocalCarry& lc, double var_eff, double gap,
                     const SatId& sat = SatId{}, const SignalId& signal = SignalId{},
                     RowVarParts* parts = nullptr);
    /// @brief Scalar-path ingredients of one coupling row: the loop body of
    /// @ref buildCplRow's scalar path, factored out so that the local-block path shares the
    /// same predicate chain.  Fills @p row's @c local_col / @c shared / @c y and returns
    /// through @p sigma2 the row's σ² = var_eff + Σ_departed M²P_prev + Σ_present M²κqΔt.
    /// Returns false when σ² ≤ 0 or the RHS is non-finite (the row is not emitted).
    /// @c row.w is not set: the scalar caller writes 1/σ², and the block caller puts σ²
    /// on Σ's diagonal.  Increments the same @c R.cpl_terms_* counters in both cases.
    ///
    /// The row takes the exact route (@ref exactRowIngredients) when it can (@ref takesExactRoute), and the
    /// time update's otherwise (@ref timeUpdateRowIngredients).
    /// @param col       A_r column of the carried local state the row constrains.
    /// @param x_lin_val This epoch's linearization point of that state (m).
    /// @param lc        The carry entry (carried absolute value, coupling terms, last-seen time).
    /// @param var_eff   Final prior variance (m²), by the family's rule (an ambiguity: var + q·gap, floored, × VCE).
    /// @param gap       Clamped inter-epoch gap (s); the Δt of the κ time update.
    /// @param[out] row  The pending row to fill: @c local_col, @c shared and @c y (not @c w).
    /// @param[out] sigma2 The row's variance σ² (m²) on success.
    /// @param[out] parts When non-null, receives the parts of σ² besides @p var_eff on success
    ///        (σ² = rowVarSigma2(var_eff, parts), on either route).
    /// @return True when the row was built.  False when σ² ≤ 0 or the RHS is non-finite
    ///         (the row is not emitted).
    bool scalarRowIngredients(Eigen::Index col, double x_lin_val,
                              const LocalCarry& lc, double var_eff, double gap,
                              PendCplRow& row, double& sigma2, RowVarParts* parts = nullptr);
    /// @brief Whether a row takes the exact route: @c cxu armed and @c ok, and the row harvested at the stash the
    ///        epoch's dense block belongs to.  With @c cxu armed, a row that cannot is counted
    ///        (@c R.cxu.rows_unfactored, @c rows_stale), so call it once per row.
    /// @param lc The carry entry.
    /// @return True for the exact route, false for the time update's.
    bool takesExactRoute(const LocalCarry& lc);
    /// @brief The time update's route of one row (the κ shrink with the gauge restore), for a row that does not take
    ///        the exact one.  Same parameters, return and counters as @ref scalarRowIngredients.
    bool timeUpdateRowIngredients(Eigen::Index col, double x_lin_val, const LocalCarry& lc, double var_eff, double gap,
                                  PendCplRow& row, double& sigma2, RowVarParts* parts);
    /// @brief The exact route of one row.  Terms on a stashed dense key go
    /// through @ref couplingExactRow (S updated, D re-attributed through P); a datum-pinned
    /// term (@c p_prev = 0) is kept as harvested; a present term with no dense row takes the time
    /// update's kappa at the fold's own inflation (@c cxu->q_outside); a departed, re-realized or recently
    /// re-admitted term with no dense row is marginalized; SH terms keep the plain time-update treatment.
    /// The clock-family deficit goes to the constellation's pinned pivot, or over its present clocks when the
    /// pivot has no column.  σ² = var_eff + Σ_departed M²P_prev + Σ_scalar M²κqΔt + M'BM, the per-row form
    /// (the time-update covariance between rows is added only by @ref buildLocalBlock).  Same return and counter
    /// contract as @ref scalarRowIngredients.  The rows of a block take the same two halves
    /// (@ref exactRowGather, @ref exactRowEmit) around one update of all of them.
    /// @param col       A_r column of the carried local state the row constrains.
    /// @param x_lin_val This epoch's linearization point of that state (m).
    /// @param lc        The carry entry (carried absolute value, coupling terms, last-seen time).
    /// @param var_eff   Final prior variance (m²), by the family's rule (an ambiguity: var + q·gap, floored, × VCE).
    /// @param gap       Clamped inter-epoch gap (s); the Δt of the κ time update.
    /// @param[out] row  The pending row to fill: @c local_col, @c shared and @c y (not @c w).
    /// @param[out] sigma2 The row's variance σ² (m²) on success.
    /// @param[out] parts When non-null, receives the parts of σ² besides @p var_eff on success.
    /// @return True when the row was built.  False when the update or the RHS is non-finite or σ² ≤ 0
    ///         (the row is not emitted; a non-finite update also counts in @c rows_unfactored).
    bool exactRowIngredients(Eigen::Index col, double x_lin_val, const LocalCarry& lc,
                             double var_eff, double gap, PendCplRow& row, double& sigma2, RowVarParts* parts = nullptr);
    struct ExactRowGather;   ///< What the walk over a row's carried terms leaves for its emission (Coupling.cpp).
    struct BlockRow;         ///< One column of the block while it is built (Coupling.cpp).
    /// @brief First half of the exact route: the walk over one row's carried terms.
    /// @param x_lin_val This epoch's linearization point of the row's local state (m).
    /// @param lc        The carry entry.
    /// @param gap       Clamped inter-epoch gap (s).
    /// @param[out] w      What the terms without a dense row come to (written whole).
    /// @param[out] pterms The terms on a stashed dense key: (row of the stashed block, coefficient); written whole.
    void exactRowGather(double x_lin_val, const LocalCarry& lc, double gap, ExactRowGather& w,
                        std::vector<std::pair<int, double>>& pterms);
    /// @brief Second half: the updated row onto the epoch's shared columns.
    /// @param lc      The carry entry (its shared-history terms).
    /// @param var_eff Final prior variance (m²).
    /// @param w       What the first half gathered.
    /// @param xr      The row's update.
    /// @param[in,out] coeffs The row's coefficient per shared column of the epoch, all 0 on entry; what it holds
    ///                after a refusal has no meaning.
    /// @param[out] y      The right-hand side.
    /// @param[out] sigma2 The row's variance σ² (m²) on success.
    /// @param[out] parts  When non-null, receives the parts of σ² besides @p var_eff on success.
    /// @return As @ref exactRowIngredients.
    bool exactRowEmit(const LocalCarry& lc, double var_eff, const ExactRowGather& w, const CouplingExactRow& xr,
                      Eigen::Ref<Eigen::VectorXd> coeffs, double& y, double& sigma2, RowVarParts* parts);
    /// @brief Step 1 of @ref buildLocalBlock: every column's row before the whitening, those on the exact route
    ///        updated together.  A column the screen refuses is left out and counted.
    /// @param cols   The station's injectable carried columns.
    /// @param keep_update Keep each exact row's update (the pair term reads it).
    /// @param[out] rows   The rows kept, in the order of @p cols.
    /// @param[out] shared Their coefficients: a matrix column per row, a matrix row per shared column.
    void blockRows(const std::vector<LocalBlockCol>& cols, bool keep_update, std::vector<BlockRow>& rows,
                   Eigen::MatrixXd& shared);
    /// @brief Build this station's injectable carried columns as one jointly whitened local
    /// block instead of independent rows (the float vehicle, or network.phase_leveling_local_block).
    ///
    /// Per column, the scalar-path ingredients
    /// (@ref scalarRowIngredients) supply the +1 local, the present-shared regressor
    /// row, the RHS and σ² (the diagonal of Σ).  The off-diagonals are the harvested
    /// conditional cross covariances (N_rr⁻¹)_{c_i c_j}, read from the two entries'
    /// shared @ref PlHarvestBlock and scaled by the VCE factor; a pair harvested at
    /// different epochs gets 0 and is counted.  With Σ = LLᵀ, the n rows
    /// L⁻¹·[I | M | y] are kept in @c block at unit weight (appended by @ref appendCouplingRows), and the
    /// pre-whitening ingredients are retained in @c R.pl_blk for the within-epoch RAIM
    /// refloat re-whiten.  The result is exact in every local-local direction given the
    /// border: the per-LOS iono direction, and also the station-common rx clock, ZWD
    /// and rx-DCB directions.
    /// Returns false when the factor is non-SPD after the ridge retry; nothing is then
    /// buffered, and the caller falls back to per-column rows and counts the fallback.
    /// Returns true with nothing buffered when no column survives.  Columns refused by
    /// the scalar screen are dropped from the block and counted.
    /// A builder holds one block: call it at most once with success (scalar rows may come before and after it).
    /// @param cols The station's injectable carried columns (every admission predicate already
    ///             applied; a column absent here is marginalized out of the block).
    /// @return True when the block was built, or when no column survived (nothing buffered).
    ///         False when the factor is non-SPD after the ridge retry (nothing buffered; the
    ///         caller falls back to per-column rows).
    bool buildLocalBlock(const std::vector<LocalBlockCol>& cols);
    /// @brief Batch-append the buffered rows into @c R (scalar per-row rows and whitened block rows).
    void appendCouplingRows();
};

struct NetworkRunContext;   // network/state/RunContext.hpp

/**
 * @brief Arm a coupling-row builder with this epoch's inputs of the rows: the re-admission
 *        windows (network.readmit_coupling_marg_ep), the exact update's epoch, its within-station
 *        bracket and shared history (network.carry_coupling_exact_update and its companions), and
 *        the phase-bias process-noise rates (network.sat_phase_bias_q_classes, network.sat_phase_bias_drift).
 *
 * The one owner of these assignments: PASS B's station carry (networkStationCarriedPriors) and the
 * absent update of an absent station's rows (networkCouplingAbsentUpdate) build their rows on the
 * same inputs.  Each input stays null (the builder's default, byte-identical) when its knob is off.
 * @param[in,out] cb  The builder, freshly constructed.
 * @param ctx The run context (knobs, entity tables and the epoch's exact-update inputs; read-only).
 */
void couplingRowBuilderArm(CouplingRowBuilder& cb, const NetworkRunContext& ctx);

/// @brief Serial post-produce coupling observability, called once per epoch after the
/// PASS-B produce loop, unconditionally (the @c carry_cpl_cond guards are internal).
/// (1) Fold each station's @c cpl_terms_* and gauge/diversion counts into the run
/// totals; log one line per epoch that has gauge-projection orphans, naming the
/// (constellation, kind) families, and add them to @p cpl_orphan_fam_total when it is
/// non-null.  (2) The time-update debug dump of the first @c n_cpl_row_dump assembled
/// coupling rows of the run (weight, RHS, A_s sparsity, gauge sums: what
/// @c addStation receives, for A/B-arm comparison); the budget is decremented across
/// epochs.  Log-only; reads @c est and @c asm_res without modifying them.
/// @param carry_cpl_cond  The conditional-coupling knob (@c network.carry_conditional_coupling);
///                        false skips both the totals and the dump.
/// @param asm_res         The stations' assembled blocks of this epoch (per-station counters and
///                        coupling rows), read.
/// @param est             The estimator, read: its shared column lookups label the columns of the dump.
/// @param registered_clock_sats  Satellites (ids) with a registered clock column this epoch.
/// @param shared_phase_keys      Registered satellite phase-bias state keys this epoch.
/// @param registered_code_keys   Registered (satellite, signal) code-bias columns this epoch.
/// @param tow             Epoch GPS time of week (s), printed in the log lines.
/// @param log             The network logger.
/// @param[in,out] n_cpl_terms_present   Run total of coupling terms kept as present terms (added to).
/// @param[in,out] n_cpl_terms_departed  Run total of terms marginalized as departed (added to).
/// @param[in,out] n_cpl_terms_shrunk    Run total of present terms kappa-shrunk by the border time update (added to).
/// @param[in,out] n_cpl_gauge_held      Run total of (constellation, kind) families restored to
///                                      their harvest coefficient sum (added to).
/// @param[in,out] n_cpl_gauge_orphan    Run total of families with truncated mass and no present
///                                      recipient (added to).
/// @param[in,out] n_cpl_reinit_diverted Run total of terms diverted to the departed route by the
///                                      widened reinit-sources probe (added to).
/// @param[in,out] n_cpl_readmit_diverted  Run total of terms diverted to the departed route by the
///                                      post-re-admission marginalization window (added to).
/// @param[in,out] n_cpl_row_dump        Remaining budget of assembled coupling rows to dump for the
///                                      run; decremented by each row dumped.
/// @param[in,out] cpl_orphan_fam_total  Optional run total of the orphan attribution, by
///                                      (constellation letter, @c SharedParamKind as int): orphan
///                                      count and summed |truncated mass| (coefficient mass,
///                                      dimensionless).  Null skips it.
void foldAndDumpCouplingRows(bool carry_cpl_cond,
                             const std::vector<StationAssembly>& asm_res,
                             const NetworkEstimator& est,
                             const std::vector<std::string>& registered_clock_sats,
                             const std::set<std::string>& shared_phase_keys,
                             const std::vector<std::pair<std::string, std::string>>& registered_code_keys,
                             double tow,
                             const std::shared_ptr<spdlog::logger>& log,
                             long long& n_cpl_terms_present,
                             long long& n_cpl_terms_departed,
                             long long& n_cpl_terms_shrunk,
                             long long& n_cpl_gauge_held,
                             long long& n_cpl_gauge_orphan,
                             long long& n_cpl_reinit_diverted,
                             long long& n_cpl_readmit_diverted,
                             int& n_cpl_row_dump,
                             std::map<std::pair<char,int>, std::pair<long long,double>>*
                                 cpl_orphan_fam_total = nullptr);

/// @brief The step a satellite phase-bias shift applies to one carried reference of the column
/// (sat, signal): its carried value or a coupling term's @c s_prev (the eq34 chain datum,
/// combined with the coupling carry, and the float vehicle's declared anchor
/// handover).  @c CoupledShared::s_prev and @c CarryPrior::value are the same number for the
/// same identity (both are @f$x_s(j)@f$ at harvest), so a shift that moves the carried value
/// must move the matching coupling @c s_prev by the same amount; otherwise the row's two
/// carried references are in different frames and the coupling row injects the frame step
/// as row bias (the row's functional @f$u = r + M^\top s@f$ is frame-consistent only if all
/// carried references move together).  The one rule of both phase-bias shifts, applied to
/// every reference they move through the traversal of carried references.
/// @param shift_sat the shift set, (sat, signal) -> shift (m).
/// @param sat       the reference's satellite.
/// @param sig       the reference's signal.
/// @return the step (m); 0 when the column is not in the set or its shift is zero or not
///         finite (the reference does not move).
double phaseBiasShiftOf(const std::map<std::pair<std::string, std::string>, double>& shift_sat,
                        const std::string& sat, const std::string& sig);

// ---- Run-end reports ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the coupling carry, reinit sources and gauge projection.
 *
 * The subsystem's one row of kNetworkRunEndReports.  Its sections, defined
 * beside it in Coupling.cpp, print in this order, each gated on its own knob:
 *   - networkCouplingCarryRunEnd: the coupling carry.
 *   - networkCouplingProjectionRunEnd: coupling reinit sources and gauge projection.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0, or the last non-zero verdict of its sections.
 */
int networkCouplingRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp
struct EpochPassA;              // network/driver/Epoch.hpp
struct EpochAssembly;           // network/driver/Epoch.hpp

// ---- PASS B serial stages, declarations ----

/**
 * @brief Records this epoch's reinit-history entries the coupling rows marginalize on.
 *
 * The inflate-q stash flags and the clock refloats (with the border time update or the reinit
 * sources armed), and with network.carry_coupling_reinit_sources the anchor handovers, the phase biases
 * left out after a network stop (network.ring_fix.network_stop_test_level), the eq34 re-references and the
 * datum-slip re-realizations. Serial, before PASS B's parallel produce; called by networkPassB_.
 *
 * @param run The run (network/driver/Run.hpp). Bindings: run.ctx (ctx).
 * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.clock.pl_now_s
 *           (pl_now_s), ep.events.phase_datum.eq34_reref (eq34_reref).
 */
void networkCouplingReinitHistory(NetworkRun& run, const NetworkEpoch& ep);

// ---- End of the PASS B serial stages, declarations ----

// ---- PASS B station steps, declarations ----

struct StationBuild;                       // network/assembly/StationBuild.hpp
struct StationCarryFrame;                  // network/assembly/StationBuild.hpp
enum class StationStep : std::uint8_t;     // network/assembly/StationBuild.hpp

/**
 * @brief The station's local carry block over the collected columns, or its per-column
 *        fallback.
 *
 * Step `local_block` of kStationCarrySteps (network/assembly/StationBuild.hpp); its kinds:
 * BlockAmbiguityCarry, BlockZwdCarry, BlockIonoCarry, BlockRxClockCarry, BlockRxCbCarry,
 * BlockRxPbCarry, BlockPhaseColourCarry, BlockRxPositionCarry, CouplingScalar. It returns at once unless
 * legacy_local_inject && do_amb_carry. Records: pl_blk_*, pl_zwd*, pl_cb_injected, pc_folded,
 * pc_*_folds, pl_pos_folded, pos_fallback_rows, pos_var_parts; st.l5b.blk_folds.
 * @param carry The station's carry frame (the build, the priors, the coupling builder, the
 *              block columns).
 */
void networkStationLocalBlock(StationCarryFrame& carry);

/**
 * @brief Appends the station's pending coupling rows and block rows (the coupling region).
 *
 * Step `coupling_region` of kStationCarrySteps (network/assembly/StationBuild.hpp); its kinds:
 * CouplingScalar, BlockAmbiguityCarry, BlockZwdCarry, BlockIonoCarry, BlockRxClockCarry,
 * BlockRxCbCarry, BlockRxPbCarry, BlockPhaseColourCarry, BlockRxPositionCarry. It returns at once unless
 * `carry_cpl_cond`. Records: cpl_row_start, cpl_row_local_cols, row_tags.
 * @param carry The station's carry frame (the build, the priors, the coupling builder, the
 *              block columns).
 */
void networkCouplingRegionRows(StationCarryFrame& carry);

// ---- End of the PASS B station steps, declarations ----

/// @brief Run-scope counters of Coupling, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct CouplingCounters {
    /// Run totals of coupling terms by route: kept as present terms, marginalized as departed, and
    /// κ-shrunk by the border time update.
    long long n_cpl_terms_present = 0, n_cpl_terms_departed = 0, /**< Run total of coupling terms marginalized as departed. */ n_cpl_terms_shrunk = 0;   /**< Run total of coupling terms shrunk by the border time update. */
    // On-path telemetry for the departed-column gauge defect.  `held` counts
    // (constellation, kind) families whose coefficient sum was restored to its harvest
    // value against a truncated column; `orphan` counts families whose truncated mass
    // had no present recipient, i.e. the rows the projection could not make
    // gauge-invariant.  Only rows off the exact route count here (an exact row's clock deficit is in
    // cxu.gauge_*): armed with both at 0 means that no such row was truncated, not that no row was.
    /// Run totals of the gauge projection: (constellation, kind) families restored to the harvest
    /// sum (held), and families with truncated mass but no present recipient (orphan).
    long long n_cpl_gauge_held = 0, n_cpl_gauge_orphan = 0;   /**< Run total of families with truncated mass but no present recipient (the rows the projection could not make gauge-invariant). */
    /// Orphan attribution: run totals per (constellation, SharedParamKind), as the
    /// orphan count and the summed |truncated mass| left gauge-dirty.  Structurally a
    /// channel of two or more constellations (a row's minority family can lose all its
    /// present columns while the majority family survives); GPS-only arms measure 0.
    /// Fed by foldAndDumpCouplingRows, read at teardown.
    std::map<std::pair<char,int>, std::pair<long long,double>> cpl_orphan_fam_total;
    /// The denominator of the reinit-sources probe: terms diverted to the departed route by the widened
    /// (kind, sat, signal) probe specifically.  A term on a dense key of an exact row never asks it (its re-reference
    /// is counted in cxu.terms_d), and a satellite-wide datum-slip mark is not counted: 0 does not prove inert.
    long long n_cpl_reinit_diverted = 0;
};

struct SyncedEpoch;   // rinex/MultiRinexSync.hpp

/**
 * @brief Folds the stations' local-block telemetry (block counts and sizes, the per-family
 *        admitted, unfolded and missing-cross columns, the dimension histogram) into the run
 *        counters.
 *
 * Serial, after the parallel produce. Keyed on the resolved block knob (the float vehicle, or
 * network.phase_leveling_local_block), not on whether a block was built, so an armed but inert posture
 * still prints its zeros at run end. Does nothing when neither is armed.
 *
 * @param ctx     The run context: the counters are written.
 * @param asm_res The stations' assembled blocks, read.
 */
void networkLocalBlockTally(NetworkRunContext& ctx,
                            const std::vector<StationAssembly>& asm_res);

/**
 * @brief Folds the stations' coupling-term counts into the run totals and dumps the first
 *        assembled coupling rows (foldAndDumpCouplingRows), then latches the first warm
 *        epoch's present and departed split for the resume census.
 *
 * Serial, after the parallel produce. The census value is a difference of the two run totals
 * bracketing the fold, because the fold updates them in place and returns nothing.
 *
 * @param ctx                   The run context: the coupling totals and the resume census.
 * @param est                   The estimator (its column layout is read by the dump).
 * @param asm_res               The stations' assembled blocks, read.
 * @param registered_clock_sats The epoch's registered clock satellites.
 * @param shared_phase_keys     The epoch's shared phase-bias keys.
 * @param registered_code_keys  The epoch's registered code-bias (satellite, signal) pairs.
 * @param se                    The epoch (its time of week stamps the dump).
 * @param log                   The run logger.
 */
void networkCouplingTermTally(NetworkRunContext& ctx, const NetworkEstimator& est,
                              const std::vector<StationAssembly>& asm_res,
                              const std::vector<std::string>& registered_clock_sats,
                              const std::set<std::string>& shared_phase_keys,
                              const std::vector<std::pair<std::string, std::string>>& registered_code_keys,
                              const SyncedEpoch& se,
                              const std::shared_ptr<spdlog::logger>& log);

} // namespace GnssProcessor
