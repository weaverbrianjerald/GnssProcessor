#pragma once
/**
 * @file CouplingExact.hpp
 * @brief The exact conditional time update of the carried coupling rows (
 *        docs/record/refound/CTU_coupling_time_update_2026-09-28.md, sections 4 and 9.1).
 *
 * A carried local (a float ambiguity, a ZWD, a slant ionosphere) is stashed at the
 * harvest as a conditional row on the shared border s, @f$l = r + M^\top s + e@f$ with
 * @f$e\sim N(0,C)@f$.  The border then moves, @f$s^+ = s + w@f$,
 * @f$w\sim N(0,Q)@f$.  With @f$P@f$ the stashed border posterior, the row's regression
 * on the moved border is
 *
 * @f[ l \mid s^+:\quad M_{new,S} = (P_{SS}+Q_S)^{-1}P_{S,K}M_K,\qquad
 *     \mathrm{Var}\,e' = C + M_K^\top\big[P_{KK} - P_{K,S}(P_{SS}+Q_S)^{-1}P_{S,K}\big]M_K @f]
 *
 * over the row's stashed columns @f$K = S\cup D@f$: @f$S@f$ the columns present this
 * epoch that the border fold carries with a finite inflation @f$Q_S@f$, @f$D@f$ the
 * columns the fold does not carry (departed, decoupled, re-realized or skipped).  The
 * coefficients of @f$D@f$ are re-attributed to @f$S@f$ through @f$P@f$, which is the
 * difference between this rule and the scalar kappa shrink: a clock
 * coefficient re-attributed to the correlated phase-bias columns keeps the row's
 * co-movement with the satellite's level instead of stating it at the row's precision.
 * With @f$D@f$ empty and @f$P@f$ diagonal the rule is the scalar kappa shrink exactly.
 *
 * Both halves are evaluated in forms free of cancellation (with
 * @f$F=(P_{SS}+Q_S)^{-1}@f$, @f$g=Q_SM_S@f$, @f$u=P_{S,D}M_D@f$, @f$z=Fu@f$): the
 * coefficients as @f$m_{new} = M_S - Fg + z@f$ (from @f$FP_{SS} = I - FQ_S@f$, so a small
 * inflation moves the row by a small, accurately computed correction, and @f$Q=0@f$
 * returns the harvested row exactly), and the variance as
 * @f$M^\top BM = m_{new}^\top g + g^\top z + (M_D^\top P_{DD}M_D - u^\top z)@f$, using
 * @f$P_{SS}-P_{SS}FP_{SS} = P_{SS}FQ_S@f$.  The producer applies the per-row form (the design note above,
 * section 9.1 item 3): each row gets its own @f$M^\top BM@f$, and the time-update
 * covariance between rows is dropped, across stations always and within a station unless
 * network.carry_coupling_exact_cross adds it (default off).  The same split gives that covariance
 * (@ref GnssProcessor::couplingExactCross "couplingExactCross"); the unit gate uses it for its joint reference
 * recursion, which equals the batch.  Added inside the station blocks it first drove a level drift through the S-basis
 * completion (sim bed, 2026-09-28); why it stays off in every golden file is in its row of the config ledger.
 *
 * The update's own functions (factor, row, cross term, keys) are pure (no run context), so the unit gate
 * (tests/network/test_coupling_exact_update.cpp) drives the same code as the producer.
 */

#include "common/GnssIdentity.hpp"   // SatId, ObservableId: the typed key

namespace spdlog { class logger; }

#include <Eigen/Dense>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace GnssProcessor {

enum class SharedParamKind;   // network/solve/Estimator.hpp (Clock, CodeBias, PhaseBias, VtecSh)
struct CouplingExactRunCounters;   // below

/**
 * @brief Typed identity of a dense-carried shared parameter: the key of
 *        @ref CouplingExactEpoch::p_of_key and @ref CouplingExactEpoch::q_outside.
 *
 * The same identity as the string of @c sharedCarryKey (network/driver/RunTypes.hpp), "sat|CLK",
 * "sat|CB|signal" or "sat|PB|signal", held as one 64-bit value: the carried kind, the satellite
 * and, for a code or phase bias, the observable (a clock carries no signal, as its string
 * carries none).  Built by @ref carryKeyOf from the typed identities, or from the strings at the
 * boundary where a caller holds only strings.
 *
 * Packing (bit 0 the lowest): 0 to 7 the observable's tracking attribute, 8 to 15 its frequency
 * digit, 16 to 23 its observation type character, 24 set when there is an observable, 32 to 39
 * the PRN (1 to 99), 40 to 47 the constellation (@c System, below 256), 48 to 49 the kind plus 1
 * (Clock 1, CodeBias 2, PhaseBias 3).  Every field fits its bits, so two different identities
 * never share a value.
 */
struct CarryKey {
    std::uint64_t packed{0};   ///< the packed identity (0 is no identity)

    /// @brief Equality of two keys.
    /// @param a First key.
    /// @param b Second key.
    /// @return True when the packed identities are equal.
    friend bool operator==(CarryKey a, CarryKey b) { return a.packed == b.packed; }
    /// @brief Inequality of two keys.
    /// @param a First key.
    /// @param b Second key.
    /// @return @c !(a == b).
    friend bool operator!=(CarryKey a, CarryKey b) { return a.packed != b.packed; }
};

/**
 * @brief Hash of a @ref CarryKey, for the unordered key maps: one multiply in place of the
 *        byte-wise @c std::hash of the packed value.
 *
 * The packed value is folded (its high half, kind, constellation and PRN, onto its low half,
 * the observable), multiplied by an odd constant and folded again, so the low bits a bucket
 * index reads depend on every field; a clock key, whose low half is zero, would otherwise land
 * in one bucket with every other clock.  Each of the three steps is invertible on 64 bits, so two
 * different keys never share a hash value.  The maps that take this hash are looked up only
 * (@ref CouplingExactEpoch::p_of_key, @ref CouplingExactEpoch::q_outside): their bucket order is
 * never read, so the hash changes no output.
 */
struct CarryKeyHash {
    /// @brief The hash.
    /// @param k The key.
    /// @return The mixed packed value (a bijection of @c k.packed on 64-bit @c std::size_t).
    std::size_t operator()(CarryKey k) const noexcept {
        std::uint64_t x = k.packed ^ (k.packed >> 32);
        x *= 0x9E3779B97F4A7C15ull;
        return static_cast<std::size_t>(x ^ (x >> 32));
    }
};

/**
 * @brief The key of a dense-carried shared parameter from its typed identity.
 * @param kind   Clock, CodeBias or PhaseBias.
 * @param sat    The satellite.
 * @param signal The observable of a code or phase bias; ignored for a clock (its key carries no
 *               signal); @c std::nullopt for a bias whose signal is empty.
 * @return The key; @c std::nullopt for another kind (SH-VTEC never enters the dense block) or
 *         an invalid satellite.
 */
std::optional<CarryKey> carryKeyOf(SharedParamKind kind, const SatId& sat,
                                   const std::optional<ObservableId>& signal);

/**
 * @brief The key from the strings @c sharedCarryKey reads, at the boundary where a caller holds
 *        only strings (for example a @c CarryPrior; a @c CoupledShared holds typed parts).
 *
 * The satellite is parsed with @c SatId::parse and the signal with @c ObservableId::parse, and
 * each is taken only when its canonical rendering is the text itself ("G05", "L1C"), so two
 * different strings never give one key: the strings the network writes are renderings of typed
 * identities ("G05" from @c SatId, "C1W" and "L1C" from @c SignalId::obsCode).  The signal is
 * read for a code or phase bias only, as @c sharedCarryKey reads it; an empty signal there is
 * no observable, as the string "sat|CB|" names it.
 *
 * @param kind   Clock, CodeBias or PhaseBias.
 * @param sat    Satellite id, e.g. "G05".
 * @param signal Observation code, e.g. "L1C" (read for CodeBias and PhaseBias only).
 * @return The key; @c std::nullopt for another kind or for a text that is not a canonical
 *         rendering.
 */
std::optional<CarryKey> carryKeyOf(SharedParamKind kind, std::string_view sat, std::string_view signal);

/**
 * @brief The typed satellite and signal of a carried regression term (@c CoupledShared), in
 *        place of the two strings the term held.
 *
 * Each part is either present, the typed identity whose canonical rendering is the text the
 * network writes ("G05" from @c SatId, "L1C" or "C1W" from @c ObservableId), or absent, which
 * is the empty text: no satellite (an SH-VTEC term) or no signal (a clock, a bias whose signal
 * is empty, an SH-VTEC term).  The renderings give back the texts byte for byte, so every file
 * that writes them (the warm-resume snapshot) is unchanged.  A plain
 * value: trivially copyable and destructible, so a vector of terms is freed in one step.
 */
struct CarriedId {
    std::optional<SatId>        sat;      ///< the satellite; absent for no satellite
    std::optional<ObservableId> signal;   ///< the observable; absent for no signal

    /// @brief The satellite's text: its canonical rendering ("G05"), or "" when absent.
    /// @return The text.
    std::string satText() const;
    /// @brief The signal's text: its canonical rendering ("L1C"), or "" when absent.
    /// @return The text.
    std::string signalText() const;

    /// @brief Equality of the two parts.
    /// @param a First identity.
    /// @param b Second identity.
    /// @return True when both parts are equal (absent equals absent).
    friend bool operator==(const CarriedId& a, const CarriedId& b) {
        return a.sat == b.sat && a.signal == b.signal;
    }
    /// @brief Inequality of the two parts.
    /// @param a First identity.
    /// @param b Second identity.
    /// @return @c !(a == b).
    friend bool operator!=(const CarriedId& a, const CarriedId& b) { return !(a == b); }
};

/**
 * @brief The typed identity of a term's two texts, by the rule of the string @ref carryKeyOf.
 *
 * An empty text is an absent part.  A non-empty satellite is parsed with @c SatId::parse and a
 * non-empty signal with @c ObservableId::parse (in the satellite's constellation), each taken
 * only when its canonical rendering is the text itself, so @ref CarriedId::satText and
 * @ref CarriedId::signalText give the texts back byte for byte.
 *
 * @param sat    Satellite text, e.g. "G05", or "".
 * @param signal Signal text, e.g. "L1C", or "".
 * @return The identity; @c std::nullopt when a non-empty text is not a canonical rendering, or
 *         a signal is given without a satellite.
 */
std::optional<CarriedId> carriedIdOf(std::string_view sat, std::string_view signal);

/**
 * @brief The key of a dense-carried shared parameter from a term's typed identity: the typed
 *        @ref carryKeyOf, with no parse.
 * @param kind Clock, CodeBias or PhaseBias.
 * @param id   The term's identity.
 * @return The key; @c std::nullopt for another kind or an absent satellite.  For an identity
 *         built by @ref carriedIdOf it equals the string @ref carryKeyOf of the same texts.
 */
std::optional<CarryKey> carryKeyOf(SharedParamKind kind, const CarriedId& id);

/// Why a stashed border column is outside @c S this epoch (section 9.1 item 5).
enum class CouplingExactDRoute : int {
    Present   = 0,   ///< in S: present and folded with a finite inflation
    Departed  = 1,   ///< absent from this epoch's layout
    Reinit    = 2,   ///< decorrelated by the fold (a clock-monitor reinit, inflate_q)
    Reref     = 3,   ///< skipped by the fold for a frame re-reference (phase-anchor or eq34 handover, network stop)
    Skipped   = 4,   ///< skipped by the fold for another rule (no prior entry, clock model, var_eff <= 0)
};

/// Number of @ref CouplingExactDRoute values (array sizing of the route counters).
inline constexpr int kCouplingExactRoutes = 5;

/// Per-station (and, summed, per-run) telemetry of the exact update (standing invariant 4).
struct CouplingExactCounters {
    long long rows_exact{0};         ///< rows updated by the one rule
    long long rows_stale{0};         ///< rows harvested before the stash that P belongs to: scalar-kappa route
    long long rows_unfactored{0};    ///< rows on an epoch with no factor (scalar-kappa route) or of a non-finite update
    long long terms_s{0};            ///< harvested terms on an S column, updated exactly
    long long terms_d[kCouplingExactRoutes]{};   ///< harvested terms on a D column, re-attributed, by route
    long long terms_pinned{0};       ///< datum-pinned terms kept outside S and D with their coefficient
    long long terms_out_scalar{0};   ///< present terms with no dense row: scalar kappa at the fold's inflation
    long long terms_out_departed{0}; ///< terms with no dense row whose column departed or was re-realized: marginalized
    long long terms_out_sh{0};       ///< SH-VTEC terms (never in the dense block): the scalar-kappa treatment
    long long terms_emitted{0};      ///< coefficients written to the rows (the dense spread over S included)
    long long gauge_held{0};         ///< clock-family deficits moved onto the constellation's pinned pivot
    long long gauge_orphan{0};       ///< clock-family deficits with no known pivot and no present clock of the constellation (the row stays gauge-dirty)
    long long gauge_spread{0};       ///< clock-family deficits whose pivot left the layout, spread over the constellation's present clocks
    long long sprev_mismatch{0};     ///< S terms whose stashed s_prev differs from the carried mean by > 1e-9 m
    long long var_negative{0};       ///< rows whose bracket term came out below 0 (rounding) and was clamped
    double    var_add_sum{0.0};      ///< summed per-row inflation M'BM (m^2), the mass the per-row form adds
    double    shrink_abs_sum{0.0};   ///< summed |M_S - m_new| over the S terms (how much of each row moved)
    // Within-station cross term (network.carry_coupling_exact_cross): the within-station bracket M_i'BM_k.
    static constexpr int kCrossRhoBins = 8;   ///< |rho| bins: 0.01, 0.03, 0.1, 0.2, 0.3, 0.5, 0.8, above
    long long cross_blocks{0};       ///< local blocks that took the term
    long long cross_pairs{0};        ///< row pairs that took the term
    long long cross_pairs_skipped{0};///< row pairs with a member off the exact route (no term)
    /// |rho| of the added term against the pair's diagonal, by class: [0] a pair without a receiver
    /// code-bias row (any two of the other columns), [1] a pair with one.
    long long cross_rho_hist[2][kCrossRhoBins]{};
    double    cross_rho_max[2]{};    ///< largest |rho| seen per class, indexed as @c cross_rho_hist
    double    cross_abs_sum{0.0};    ///< summed |M_i'BM_k| over the pairs (m^2)
    // Clock clones (network.carry_coupling_clock_clone): the rows' terms on the clock clones.
    long long rows_clone{0};         ///< exact rows with at least one term on a clock clone
    long long terms_clone{0};        ///< coefficients written onto clock clone columns
    // Shared history (network.carry_coupling_shared_history): the rows' terms on the history.
    long long rows_hist{0};          ///< exact rows with at least one term on a shared-history column
    long long terms_hist{0};         ///< coefficients written onto shared-history columns
    long long rows_hist_marg{0};     ///< rows whose history terms were marginalized (stale generation, scalar-kappa route, column absent)
    long long terms_hist_marg{0};    ///< history coefficients marginalized
    double    hist_marg_var{0.0};    ///< their summed squares (m^2), added to the rows' variance

    /**
     * @brief The |rho| bin of the within-station cross-term histogram.
     * @param r |rho| of the added cross term against the pair's diagonal (non-negative).
     * @return Bin index in 0 to @c kCrossRhoBins - 1: the number of bin edges (0.01, 0.03, 0.1, 0.2,
     *         0.3, 0.5, 0.8) at or below @p r, so 0 is below 0.01 and the last bin is 0.8 and above.
     */
    static int crossRhoBin(double r) {
        static constexpr double kEdges[kCrossRhoBins - 1] = {0.01, 0.03, 0.1, 0.2, 0.3, 0.5, 0.8};
        int b = 0;
        while (b < kCrossRhoBins - 1 && r >= kEdges[b]) ++b;
        return b;
    }

    /**
     * @brief Fold another set of counters into this one (the per-station to per-run sum).
     *
     * Counts and sums add; the per-class maxima @c cross_rho_max take the larger value.
     *
     * @param o The counters to add (typically one station's).
     */
    void add(const CouplingExactCounters& o) {
        rows_exact += o.rows_exact; rows_stale += o.rows_stale;
        rows_unfactored += o.rows_unfactored; terms_s += o.terms_s;
        for (int k = 0; k < kCouplingExactRoutes; ++k) terms_d[k] += o.terms_d[k];
        terms_pinned += o.terms_pinned; terms_out_scalar += o.terms_out_scalar;
        terms_out_departed += o.terms_out_departed; terms_out_sh += o.terms_out_sh;
        terms_emitted += o.terms_emitted; gauge_held += o.gauge_held;
        gauge_orphan += o.gauge_orphan; gauge_spread += o.gauge_spread;
        sprev_mismatch += o.sprev_mismatch;
        var_negative += o.var_negative;
        var_add_sum += o.var_add_sum; shrink_abs_sum += o.shrink_abs_sum;
        cross_blocks += o.cross_blocks; cross_pairs += o.cross_pairs;
        cross_pairs_skipped += o.cross_pairs_skipped; cross_abs_sum += o.cross_abs_sum;
        rows_clone += o.rows_clone; terms_clone += o.terms_clone;
        rows_hist += o.rows_hist; terms_hist += o.terms_hist;
        rows_hist_marg += o.rows_hist_marg; terms_hist_marg += o.terms_hist_marg;
        hist_marg_var += o.hist_marg_var;
        for (int c = 0; c < 2; ++c) {
            for (int b = 0; b < kCrossRhoBins; ++b) cross_rho_hist[c][b] += o.cross_rho_hist[c][b];
            if (o.cross_rho_max[c] > cross_rho_max[c]) cross_rho_max[c] = o.cross_rho_max[c];
        }
    }
};

/// The per-epoch inputs of the exact update: built serially once per epoch, before the
/// parallel PASS-B produce, and read-only inside it (the rows only multiply by the inverse @c F).
///
/// The index space "P row" is the stashed dense border block (@c prev_carry_cov, the
/// clock, phase-bias and code-bias entries of the previous kept epoch, in the datum frame
/// of that epoch); "S index" is the subset carried into this epoch with a finite
/// inflation.  A default-constructed epoch has @c ok false, and every row then takes the
/// scalar-kappa route.
struct CouplingExactEpoch {
    bool   ok{false};                    ///< built and factored this epoch
    bool   inverse_split{false};         ///< the factor's inverse took the column split (@ref ldltInverseColumns)
    double stash_s{0.0};                 ///< content time (continuous GPS s) of the stash @c P belongs to
    Eigen::MatrixXd P;                   ///< the stashed border posterior (m^2)
    /// Carried identity (@ref CarryKey) -> P row.  Looked up only (find, operator[], erase, clear):
    /// no reader iterates it, so its order is not output.
    std::unordered_map<CarryKey, int, CarryKeyHash> p_of_key;
    std::vector<int>  s_of_p;            ///< P row -> S index, or -1 (D)
    std::vector<int>  route_p;           ///< P row -> CouplingExactDRoute (as int)
    std::vector<char> clk_p;             ///< P row -> 1 for a satellite-clock key
    std::vector<char> cc_p;              ///< P row -> constellation letter ('\0' if none)
    std::vector<int>  p_of_s;            ///< S index -> P row
    std::vector<Eigen::Index> col_of_s;  ///< S index -> this epoch's shared column
    Eigen::VectorXd   q_s;               ///< S index -> Q_j, the fold's inflation of that key this epoch (m^2)
    Eigen::VectorXd   shat_s;            ///< S index -> the carried mean the fold centres its prior on (m)
    /// @f$F=(P_{SS}+Q_S)^{-1}@f$, formed once per epoch through an LDLT factor in
    /// correlation scaling.  Held explicitly (not as a factor object) because it is only
    /// ever applied to the small corrections @f$Q_SM_S@f$ and @f$P_{S,D}M_D@f$, and so
    /// that this header, which every network translation unit includes, instantiates no
    /// decomposition template.
    Eigen::MatrixXd   F;
    /// The values of @c F cut into tiles, for the sums of many rows together (@ref couplingExactRows); written with
    /// @c F by @ref couplingExactFactor, read only by the update.
    std::vector<double> f_tiles;
    /// Pinned clock per constellation in the stash's datum (the clock pivot): its column
    /// this epoch and its pinned value.  The pivot takes each row's clock-family deficit,
    /// which keeps the row's identity along the declared clock gauge (the only null
    /// direction the rank gate declares on this posture); see @ref couplingExactRow.
    std::map<char, std::pair<Eigen::Index, double>> pivot;
    /// The fold's inflation of carried keys that have no dense row (they fold through the
    /// diagonal leftovers), keyed like @c p_of_key: the scalar fallback of those terms.
    /// Looked up only, as @c p_of_key.
    std::unordered_map<CarryKey, double, CarryKeyHash> q_outside;
    /// Off-diagonal process noise between S columns, (S index, S index, m^2), both orders
    /// listed: a switch-on seam's level noise (V u u' over a satellite's clock and phase-bias columns) and, with
    /// network.clock_pivot_frame_q, the pivot's walk that two clocks of a constellation share; both have their
    /// diagonal in @c q_s.  Empty on every other epoch, which leaves Q_S diagonal as before.
    std::vector<std::tuple<int, int, double>> q_off;
    /// Clones (network.carry_coupling_clock_clone, also of the biases with its companions): S index -> 1 when the
    /// column is a clone (the rows' copy puts a cloned key there at Q = 0).  Empty on the exact update's own epoch and
    /// with the knob off.  Read by the counters, the noise-pair drop, the clock anchor's guard and the smoothed hold.
    std::vector<char> clone_s;

    /**
     * @brief Number of S columns.
     * @return Count of stashed border columns carried into this epoch with a finite inflation
     *         (0 for an empty or default-constructed epoch).
     */
    Eigen::Index nS() const { return static_cast<Eigen::Index>(p_of_s.size()); }
};

/// @brief Factor @f$P_{SS}+Q_S@f$ of an epoch whose index maps, @c q_s and @c P are filled, in
/// correlation scaling (as the dense fold does, @c NetworkEstimator::addSharedPriorDense),
/// and set @c ok.  An empty S is a valid epoch (every stashed column re-attributes or
/// departs).
/// @param[in,out] ep  The epoch: its index maps, @c q_s, @c shat_s and @c P are read; @c F,
///         @c ok and @c inverse_split are written.  An epoch whose per-S vectors are not
///         all of length @c nS() is refused (@c ok false).  @c f_tiles is written with @c F.
/// @param solve_threads Threads for the inverse's column blocks (network.parallel_coupling_prepare,
///         @ref GnssProcessor::ldltInverseColumns "ldltInverseColumns"); 1 takes the whole solve.  Sets @c inverse_split.
/// @return false (and @c ok false) when the scaled matrix is not positive definite or a
///         diagonal is not positive.
bool couplingExactFactor(CouplingExactEpoch& ep, int solve_threads = 1);

/**
 * @brief The inverse @c f.solve(Identity) with its columns split over blocks, one thread per block,
 *        bit for bit the whole solve.
 *
 * Each column of the triangular solves is computed independently of the others.  Its arithmetic in
 * Eigen's blocked kernel depends on the depth panels (@c kc), the row panels (@c mc) and the 4-column
 * tile it falls in; it does not depend on which block of columns holds it.  The blocks therefore have
 * a width that is a multiple of 4, every block is at least 8 wide (a one-column right-hand side takes
 * the vector path), and the split is taken only where Eigen's own heuristic gives the blocks the same
 * panels as the whole solve; otherwise, and inside a parallel region or with Eigen on more than one
 * thread, this is the whole solve.
 *
 * @param f         The factorization.
 * @param n         Its order.
 * @param n_threads Threads to split over; 1 or less takes the whole solve.
 * @param split     Receives whether the split was taken; may be null.
 * @return The inverse (n x n).
 */
Eigen::MatrixXd ldltInverseColumns(const Eigen::LDLT<Eigen::MatrixXd>& f, Eigen::Index n,
                                   int n_threads, bool* split = nullptr);

/// The exact update of one row's stashed terms (the one rule of the exact coupling update).
struct CouplingExactRow {
    bool ok{false};                           ///< the update was computed and every output is finite
    Eigen::VectorXd m_new;                    ///< new coefficients over S
    Eigen::VectorXd z;                        ///< F P_{S,D} M_D (the re-attributed part of m_new)
    Eigen::VectorXd u_d;                      ///< P_{S,D} M_D
    Eigen::VectorXd m_s;                      ///< the harvested coefficients over S (dense)
    Eigen::VectorXd g;                        ///< Q_S M_S over S (0 where the row has no term or Q_j is 0)
    std::vector<std::pair<int, double>> m_d;  ///< (P row, M_j) over the row's D terms
    double var_add{0.0};                      ///< M'BM, the row's inflation (m^2), clamped at 0
    double var_raw{0.0};                      ///< the same before the clamp (telemetry)
    /// Per constellation: the harvested clock coefficients over the row's stashed clock
    /// terms (S and D) minus the new clock coefficients over S.  Adding it to the
    /// constellation's pinned pivot keeps the clock-family sum at its harvest value.
    std::map<char, double> clk_deficit;
    int n_s{0};                               ///< the row's stashed terms in S
    int n_d_route[kCouplingExactRoutes]{};    ///< the row's stashed terms in D, by route
};

/// @brief Update one row.  @p terms are (P row, harvested coefficient) pairs, one per stashed
/// term of the row (a repeated P row is summed).  @p ep must be @c ok.
/// @param ep     The factored epoch of this solve (read only).
/// @param terms  The row's stashed terms: (row of the stashed block @c P, harvested coefficient).
///               A row index out of range, a zero or a non-finite coefficient is skipped.
/// @return The row's update.  @c ok is false when @p ep is not @c ok (@c m_new is then empty and the
///         other vectors zero) or an output is not finite; otherwise @c m_new holds the new coefficients over
///         S and @c var_add the inflation @f$M^\top B M@f$ (m^2, clamped at 0).
CouplingExactRow couplingExactRow(const CouplingExactEpoch& ep,
                                  const std::vector<std::pair<int, double>>& terms);

/// @brief Update one row into @p r, reusing its storage: the same update as the form above (the
/// same values in the same order, every field), for a caller that updates many rows and keeps one
/// @c CouplingExactRow as scratch.  Every field of @p r is reset at the start, so nothing of an
/// earlier row (one that failed or was left early by its caller) can be read.
/// @param ep    The factored epoch of this solve (read only).
/// @param terms The row's stashed terms, as above.
/// @param r     The row's update (written whole; its vectors keep their capacity).
void couplingExactRow(const CouplingExactEpoch& ep, const std::vector<std::pair<int, double>>& terms,
                      CouplingExactRow& r);

/**
 * @brief Update many rows together: the values of @ref couplingExactRow of each row, bit for bit.
 *
 * Nearly all of an update is the sum @f$M_S - Fg@f$.  Here it is formed for four rows at a time over tiles of
 * @c F (@c CouplingExactEpoch::f_tiles), which keeps a few values of each row in registers (twelve under AVX2, six
 * under SSE2).  Every value takes the same subtractions in the same order (the columns of @c F ascending) whatever
 * rows share the call, so neither the number of rows nor their order in @p rows changes a result.  A column where
 * @f$g@f$ is 0 is subtracted like the others, which changes nothing: @c F is finite, and no value is -0.0 (each is a
 * sum begun at +0.0).  The form for one row is this one with one row.
 *
 * @param ep    The factored epoch of this solve (read only).
 * @param terms Per row its stashed terms, as above; at least @p n of them.
 * @param rows  The rows' updates, the first @p n written whole (their vectors keep their capacity); at least @p n.
 * @param n     Number of rows.
 */
void couplingExactRows(const CouplingExactEpoch& ep, const std::vector<std::vector<std::pair<int, double>>>& terms,
                       std::vector<CouplingExactRow>& rows, std::size_t n);

/// @brief The time-update covariance @f$M_a^\top B M_b@f$ of two rows updated against the same
/// epoch.  Equals @c a.var_raw for @p a == @p b.  The producer's per-row form drops it;
/// @c network.carry_coupling_exact_cross adds it between two rows of a
/// station's local block, and the unit gate's joint reference recursion uses it.
/// @param ep  The epoch both rows were updated against (read only).
/// @param a   The first row's update.
/// @param b   The second row's update.
/// @return The covariance (m^2); 0 when either row's update is not @c ok.
double couplingExactCross(const CouplingExactEpoch& ep, const CouplingExactRow& a,
                          const CouplingExactRow& b);

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the exact coupling time update.
 *
 * First, whatever the knobs, the warning on coupling terms without a typed identity (if there are
 * any).  The rest returns 0 at once unless `ctx.knobs.carry_cpl_exact`: the exact coupling time
 * update with the within-station bracket, the absent update (network.coupling_absent_update),
 * the station returns (network.trace_station_return), and the clock-clone and shared-history
 * reports.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkCouplingExactRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

/// @brief Run-scope counters of CouplingExact, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct CouplingExactRunCounters {
    // Exact-update run totals (invariant 4): the per-station row and term counts folded
    // serially after PASS B, and the entries and terms whose texts had no typed identity.
    // The epoch builds, the keys by route and what the fold changed after the rows were built
    // (keys in S that a clock-pivot handover re-expressed or retired) are the cxu_* members of
    // BorderCounters (network/state/BorderCounters.hpp).
    CouplingExactCounters cxu{};   ///< the exact update's run totals, summed over the stations
    /// Carried entries (one per entry and epoch) whose satellite or signal text is not a typed identity
    /// (@ref carryKeyOf gave no key): left out of @c p_of_key and @c q_outside, so the exact update
    /// treated them as not stashed.  0 on every run whose carry holds renderings only.
    long long cxu_keys_no_identity{0};
    bool cxu_keys_no_identity_warned{false};   ///< the run's one warning was written
    /// Coupling terms built from texts (@ref carriedIdCounted: the harvest's shared-column descriptors,
    /// one per descriptor and epoch, and the warm-resume restore, one per restored term) whose satellite
    /// or signal text is not a canonical rendering: kept with no identity (no key, no column: a departed
    /// term).  0 on every run whose texts are renderings only.
    long long cpl_terms_no_identity{0};
    bool cpl_terms_no_identity_warned{false};   ///< the run's one warning of the term builders was written
};

/**
 * @brief The key of a carried entry at a writer of the key maps, counting an entry that has none.
 *
 * @ref carryKeyOf of the strings; when it gives no key, @c cxu_keys_no_identity is raised and, the
 * first time in the run, one warning names the kind, the satellite text and the signal text.
 *
 * @param kind   The entry's kind.
 * @param sat    Its satellite text.
 * @param signal Its signal text.
 * @param c      The run's counters (the count and the warning latch are written).
 * @param log    Logger for the one warning; may be null (no warning, the count still rises).
 * @return The key, or @c std::nullopt (counted) when the text is not an identity.
 */
std::optional<CarryKey> carryKeyCounted(SharedParamKind kind, std::string_view sat, std::string_view signal,
                                        CouplingExactRunCounters& c, spdlog::logger* log);

/**
 * @brief A term's typed identity from its texts, counting texts that have none: @ref carriedIdOf,
 *        and on failure the count @c cpl_terms_no_identity and its one warning.
 *
 * Used where a term is built from texts (the harvest's shared-column descriptors, the warm-resume
 * restore of the snapshot's coupling dictionary).  A text that is not a canonical rendering
 * raises @c cpl_terms_no_identity and, the first time in the run, writes the warning; the term
 * then has no identity (both parts absent): no key, no estimator column, a departed term.
 *
 * @param kind   The term's kind (for the warning).
 * @param sat    Satellite text.
 * @param signal Signal text.
 * @param c      The run's counters (the count and the warning latch are written).
 * @param log    Logger for the one warning; may be null (no warning, the count still rises).
 * @return The identity, or an identity with both parts absent (counted).
 */
CarriedId carriedIdCounted(SharedParamKind kind, std::string_view sat, std::string_view signal,
                           CouplingExactRunCounters& c, spdlog::logger* log);

struct NetworkRunContext;   // network/state/RunContext.hpp
struct StationAssembly;     // network/driver/RunTypes.hpp

/**
 * @brief Folds the stations' exact coupling-update counts into the run totals.
 *
 * Serial, after the parallel produce. Does nothing unless the exact update is armed.
 *
 * @param ctx     The run context: the exact-update totals are written.
 * @param asm_res The stations' assembled blocks, read.
 */
void networkCouplingExactTally(NetworkRunContext& ctx,
                               const std::vector<StationAssembly>& asm_res);

}  // namespace GnssProcessor
