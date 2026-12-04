#pragma once

/**
 * @file PostFitEventLog.hpp
 * @brief The post-fit test's phase-row events for the run's default log: every reset or exclusion of a satellite's
 *        phase rows (with the rule that acted), the rows' return, and the identification and code re-seed lines.
 *
 * The filter's own log file (`kalman_filter`) is off in user runs, so its warnings never reach a reader of the
 * default log.  This value type collects the lines the default log needs; the filter fills it during an epoch and
 * the real-time engine drains it into `rt_engine` after the epoch's update passes.  Both edges of an event are
 * written: the reset or exclusion, and the first later epoch whose update carries the satellite's phase row on that
 * signal again.  Counters by rule feed one run-end line.  It writes nothing into the solution.
 */

#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// The rule of the post-fit test that reset or left out a satellite's phase rows.
enum class PostFitRule {
    Identification,      ///< The satellite the innovations name (estimation.innovation_identification): reset.
    IdentificationPair,  ///< Two candidates not separable (iteration key): both reset.
    PivotHandover,       ///< A named pivot: forced pivot handover requested (pivot-handover key); its rows stay.
    OldPivot,            ///< The old pivot of such a handover, reset on a later pass.
    WorstRow,            ///< The worst post-fit row: its ambiguity re-seeded from code.
    WorstRowCorrelated,  ///< Another phase row of the worst row's satellite over the threshold: re-seeded.
    Floor,               ///< A worst or correlated row under the sub-cycle floor: left out, state kept.
    HeldLeftOut,         ///< A held row the worst-row rule left out instead of a code re-seed (iteration key).
    CoherentPivot,       ///< The coherent pivot detector: the pivot handed over, its constellation's rows on the
                         ///< signal left out for the pass.
    NonPivotSlip,        ///< The non-pivot multi-band slip detector: the satellite's ambiguities reset.
};

/// Number of @ref PostFitRule values.
inline constexpr std::size_t kPostFitRuleCount = 10;

/// The rule's name as the default log writes it.
const char* postFitRuleName(PostFitRule rule);

/// Lines and counters of the post-fit phase-row events of one run.
struct PostFitEventLog {
    /// Lines for the default log, in order, until the owner takes them (@ref take).
    std::vector<std::string> lines;
    /// Phase rows out and not yet back: key "<sat>_<signal>" -> the rule that took them out.
    std::map<std::string, PostFitRule> out;
    /// Events by rule: resets (the ambiguity state reset or the pivot moved) and exclusions without a reset.
    std::array<long long, kPostFitRuleCount> resets{};
    std::array<long long, kPostFitRuleCount> exclusions{};
    /// Returns written: a later epoch's update carried the row again.
    long long returns{ 0 };

    /**
     * @brief Records one event: a satellite's phase rows reset or left out by @p rule.
     *
     * Writes one line ("Post-fit phase <reset|exclusion> by the <rule> rule: <sat> <signals>; <detail>") and keys
     * every signal as out, awaiting its return.
     *
     * @param rule    The rule that acted.
     * @param reset   true when the ambiguity state was reset (or the pivot moved), false for an exclusion only.
     * @param sat     The satellite (e.g. "G09").
     * @param signals Its phase signals concerned (e.g. "L1C", "L2W"); may be empty (a pivot handover).
     * @param detail  The statistic against its bound and the slip estimate, as text.
     */
    void note(PostFitRule rule, bool reset, const std::string& sat, const std::vector<std::string>& signals,
              const std::string& detail);

    /**
     * @brief Writes the return of every out row that the epoch's first update carries again.
     *
     * Call once per epoch, on its first update pass, with that pass's phase rows (satellite and signal; for a
     * between-satellite difference "<sat>-<pivot>", either end counts).  A row still absent stays out.
     *
     * @param row_sats    The phase rows' satellite identifiers.
     * @param row_signals Their signals (same length).
     */
    void noteReturns(const std::vector<std::string>& row_sats, const std::vector<std::string>& row_signals);

    /// Appends one plain line (an identification or code re-seed line) for the default log.
    void line(std::string text) { lines.push_back(std::move(text)); }

    /// Hands over the pending lines and clears them.
    std::vector<std::string> take();

    /// The run-end line: resets and exclusions by rule, returns, rows still out.
    std::string runEndLine() const;
};

} // namespace GnssProcessor
