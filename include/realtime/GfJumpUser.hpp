#pragma once
/**
 * @file GfJumpUser.hpp
 * @brief The two-carrier geometry-free jump test at the user (@c estimation.cycle_slip.gf_jump_m; card GFU):
 *        the per-satellite result of one epoch and the run counters.
 *
 * The test is the network's hybrid jump test (network/slip/GfArcJump.hpp, "The hybrid form"; card GFI2) at one
 * receiver, on GPS L1/L2, with two of its three terms:
 *   - geometry-free: r = d(t) - d(t_c), d the one-epoch step of GF = lambda1 L1 - lambda2 L2 and t_c the arc's last
 *     clean step (the network's arc, continuity and re-seed rules: @ref GnssProcessor::gfArcJumpAdvance and
 *     @ref GnssProcessor::gfArcJumpSettle);
 *   - wide lane: the one-epoch step of the Melbourne-Wubbena combination of the same two bands with their codes;
 *   - the ionosphere-free term is absent (the user has no ionosphere-free time-difference detector).
 * Each term is scaled by the satellite's own mean square over its last m unflagged values (r over the thin-shell
 * slant factor, then times today's factor; Student t with m degrees of freedom), or, before it has them, by the
 * receiver's small cross-section (network/qc/CrossSectionTest.hpp, @c crossSectionSmallTest: the term against the
 * mean of the receiver's other satellites, scaled by their pooled spread with the tested satellite left out).  The
 * decision is the network's: the union-bound p-value of the joint statistic T over the integer pairs nearest no slip
 * (@ref GnssProcessor::gfArcJumpHybridPValue), a flag at p < @ref GnssProcessor::kGfArcJumpHybridAlpha with T > 0.
 *
 * The engine's stages live in src/core/realtime/RealTimeEngineSlipQc.cpp (@c gfJumpTest_, @c gfJumpRespond_); the
 * arc state is the network's @ref GnssProcessor::GfArcJumpArc.
 */

#include <array>
#include <limits>
#include <map>
#include <string>

namespace GnssProcessor {

/// The test's terms at the user: geometry-free (0) and wide lane (1).
inline constexpr int kGfJumpUserTerms = 2;

/// What the test found for one satellite at one epoch.
struct GfJumpUserLinkEpoch {
    std::string sig1;                 ///< The L1 phase signal the GF was formed on.
    std::string sig2;                 ///< The L2 phase signal.
    double el{std::numeric_limits<double>::quiet_NaN()};  ///< Elevation (deg).
    bool   lli{false};                ///< Loss of lock on either band: the arc restarted, not tested.
    bool   tested{false};             ///< A p-value was formed (at least one term scaled).
    bool   flag{false};               ///< p < alpha and T > 0.
    bool   reject_no_pair{false};     ///< p < alpha but no integer pair explains the step better than no slip.
    double r_m{std::numeric_limits<double>::quiet_NaN()};        ///< The geometry-free step against the last clean step (m).
    double mw_step_m{std::numeric_limits<double>::quiet_NaN()};  ///< The one-epoch Melbourne-Wubbena step (m).
    /// Per term: the value about its centre (m), its scale (m) and degrees of freedom; NaN where absent.
    double y[kGfJumpUserTerms]{std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    double s[kGfJumpUserTerms]{std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    double nu[kGfJumpUserTerms]{std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    /// Per term: 'w' the satellite's own variance, 'F' that variance raised to the floor of the user's
    /// stochastic model (the MW term only: one in the model unit), 'c' the receiver's cross-section, '-' absent.
    char   form[kGfJumpUserTerms]{'-', '-'};
    /// The p-value: the exact null probability of the joint statistic's acceptance region below
    /// @ref kGfArcJumpExactGate (gfArcJumpExactPValue), the union bound above it.
    double p{std::numeric_limits<double>::quiet_NaN()};
    double t{std::numeric_limits<double>::quiet_NaN()};  ///< The joint statistic T.
    int    n1{0};                     ///< L1 cycles of the integer pair that explains the step best.
    int    n2{0};                     ///< L2 cycles of that pair.
};

/// Run counters of the test and its response (standing invariant 4: armed with @ref tests at 0 is dead wiring).
struct GfJumpUserCounters {
    long long sats_seen{0};      ///< GPS satellite-epochs with phase on L1 and L2.
    long long restarts{0};       ///< Arc restarts (gap, pair change, span change, a non-finite sample).
    long long lli_restarts{0};   ///< Arcs restarted for a loss of lock on either band (the LLI mandate answers).
    long long untested{0};       ///< Steps against a clean reference with no term scaled.
    long long tests{0};          ///< Steps tested (a p-value formed).
    long long terms_warm[kGfJumpUserTerms]{0, 0};  ///< Terms in the satellite's own variance.
    long long terms_floored[kGfJumpUserTerms]{0, 0};  ///< Of @ref terms_warm, those raised to the model's floor (MW only).
    long long terms_cold[kGfJumpUserTerms]{0, 0};  ///< Terms in the receiver's cross-section.
    long long terms_none[kGfJumpUserTerms]{0, 0};  ///< Terms absent in a test (no value, or neither scale formed).
    long long flags{0};          ///< Tests flagged.
    long long rejects_no_pair{0};///< p < alpha with no integer pair better than no slip (not flagged).
    long long flags_held{0};     ///< Flags on a satellite held at the previous census (its holds leave).
    long long flags_reference{0};///< Flags on a reference satellite of a held pair of the last accepted fix.
    long long flags_pivot{0};    ///< Flags on the between-satellite pivot.
    long long flags_mw{0};       ///< Flags on a satellite with an MW or LLI mandate this epoch (reset twice, counted once here).
    long long bands_reset{0};    ///< Ambiguities reset by a flag.
    long long responses_no_arc{0};  ///< Flags that found no live ambiguity of the pair.
    /// Satellites that were held at a flag epoch's census, were not flagged and were no longer held at the next
    /// census: after flags on satellites that were not held (@c others_left_float) or that were (@c others_left_held).
    long long others_left_float{0};
    long long others_left_held{0};
    long long reheld{0};         ///< Held satellites reset by the test that joined the held set again.
    long long reheld_epochs{0};  ///< Epochs those took, summed (their mean at the run end).
    /// Per 10-degree elevation band (its lower edge in degrees): {tests, flags}.
    std::map<int, std::array<long long, 2>> by_elevation;
    double      min_p{1.0};      ///< Smallest p over the tests.
    std::string min_p_id;        ///< "<satellite>@<epoch index>" of it.
};

}  // namespace GnssProcessor
