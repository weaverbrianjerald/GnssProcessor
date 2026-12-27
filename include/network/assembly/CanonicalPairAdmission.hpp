/**
 * @file CanonicalPairAdmission.hpp
 * @brief Admit a (station, satellite) to the network path only while the station's
 *        canonical phase and code pair on bands 1 and 2 is held.
 *
 * ### Problem addressed
 *
 * A receiver tracks a satellite on its civil signals for a while before (and
 * after) it holds the semi-codeless pair that the station's canonical latch
 * selected.  Such a (station, satellite) epoch reaches the solve with one band
 * missing.  An emulation that removed these records from the RINEX files increased
 * the number of epochs below a decimetre on two field networks
 * (docs/record/refound/GRS_gap_reentry_per_signal_2026-09-20.md §5 and §6); this seam
 * applies the rule inside the producer.  It withholds the same records but does not
 * reproduce the gain, and on the dual-frequency field network it is worse than no rule:
 * the emulation had also moved the first-epoch signal latch of 13 stations, and that gave
 * the gain.  The key stays off (@c GnssConfig::networkCanonicalPairAdmission).
 *
 * ### The rule
 *
 * For every (station, satellite), the canonical pair is the station's canonical
 * phase and code signal on band 1 and on band 2, as decided by the producer's own
 * latch (@c PppModel::decideConstellationCanonicals, exported through
 * @c PppModel::exportCanonicalSignals).  Bands 1 and 2 are the RINEX band digit
 * of each latched signal code, which matches what the emulation meant by "band"
 * and defines the four slots without a second band-name table.  An epoch is good
 * for that (station, satellite) when all four canonical observables are present in
 * the epoch's raw data.  The satellite's observation at that station is admitted
 * when the epoch is good, or when the last good processed epoch is at most
 * @c network.canonical_pair_keep_epochs epochs back.  It is withheld before the
 * first good epoch (@c before_first) and beyond the tolerance (@c beyond_keep),
 * until the pair returns.
 *
 * A constellation for which the latch has decided no canonical pair (no code and
 * phase on both band digits) is left untouched: its observations pass unchanged.
 * This covers every constellation on its first processed epoch, and Galileo, which has no band-2
 * canonical, unless @c network.n3c_canonical_pair_traits takes its pair from the traits (1 and 5).  On the
 * GPS-only configurations this seam was measured on, the Galileo case does not arise.
 *
 * ### Where it acts, and why there
 *
 * At the top of the epoch body, on a per-epoch mutable copy of the @c SyncedEpoch,
 * after the event-harness injector and the station verdict's withhold, and therefore
 * upstream of @c PppModel::computeModels, every T0 detector,
 * @c networkComputeRawObservables and assembly.  It uses the same site
 * and the same scratch-buffer contract as @ref GnssProcessor::networkInjectEpoch "networkInjectEpoch", for the same
 * reason: everything downstream is derived from the @c RinexObservation, so
 * dropping the record here is equivalent to a missing RINEX record.  The row-level
 * gap re-entry tier then reads the satellite's return as a re-entry, which is what
 * the emulation relied on.
 *
 * Consequence of this ordering: the latch is decided inside @c computeModels, on
 * the first epoch a station reports the constellation, so on that epoch this seam
 * has no pair to screen against and leaves the station alone.  Screening the epoch
 * on which the latch is decided is not possible for a causal rule, and would
 * change the latch's own tally.
 *
 * The held-out closed-loop consumer is not touched: the seam walks the producer
 * roster, which never contains it.
 *
 * ### Byte-identity when off
 *
 * With @c network.canonical_pair_admission false,
 * @c NetworkCanonicalPairState::armed stays false.  The seam then returns a
 * reference to the caller's own @c SyncedEpoch (no copy, no roster walk, no
 * counter changed), so an off run is structurally byte-identical.
 *
 * ### Both edges are events (standing invariants 4 and 7)
 *
 * The decoupling edge (@c withhold) and the re-coupling edge (@c readmit) each
 * emit one @c ADMISSION / @c canonical_pair row on the transition only, never one
 * per withheld epoch, with the reason and the gap length in the detail.  The
 * run-end counters (records withheld per reason, distinct (station, satellite)
 * pairs affected, readmissions) are the on-path telemetry: an armed run that
 * withheld nothing is reported as ARMED AND INERT.
 */
#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "common/GnssTypes.hpp"   // System

namespace spdlog { class logger; }

namespace GnssProcessor {

    class GnssConfig;
    class NetworkRunTraces;
    struct NetStation;             // network/driver/RunTypes.hpp
    struct NetworkRunContext;
    struct SyncedEpoch;            // rinex/MultiRinexSync.hpp, namespace-level

    /**
     * @brief The four latched observables that make up one constellation's
     *        canonical pair at one station.
     *
     * Filled from @c PppModel::exportCanonicalSignals by band digit (@ref canonicalPairSlot): @c l1 / @c c1 are
     * the phase and code of digit '1', @c l2 / @c c2 those of digit '2'; with network.n3c_canonical_pair_traits, of
     * the traits' first two bands (Galileo '1' and '5').  A constellation whose latch supplies fewer than all four is
     * not screened (@ref decided is then false).
     */
    struct CanonicalPair {
        std::string l1;   ///< canonical phase on the pair's first band (e.g. "L1W").
        std::string c1;   ///< canonical code on the pair's first band (e.g. "C1W").
        std::string l2;   ///< canonical phase on the pair's second band (e.g. "L2W").
        std::string c2;   ///< canonical code on the pair's second band (e.g. "C2W").
        /**
         * @brief True when the latch supplied all four slots (the only case screened).
         * @return True when @c l1, @c c1, @c l2 and @c c2 are all non-empty; false when any slot is
         *         missing, in which case the constellation is not screened.
         */
        bool decided() const {
            return !l1.empty() && !c1.empty() && !l2.empty() && !c2.empty();
        }
    };

    /**
     * @brief Which slot of a constellation's canonical pair a band digit fills.
     *
     * By default the pair is the band digits '1' and '2' for every constellation, so a
     * constellation without a band 2 (Galileo) never has all four slots. With
     * @p traits_bands (@c network.n3c_canonical_pair_traits) the pair is the first two
     * bands of the constellation traits (GPS '1' and '2', Galileo '1' and '5').
     *
     * @param sys          The constellation.
     * @param band_digit   RINEX band digit of a latched signal.
     * @param traits_bands true to take the pair from the constellation traits.
     * @return 1 for the first band of the pair (@c l1 / @c c1), 2 for the second
     *         (@c l2 / @c c2), 0 for neither.
     */
    int canonicalPairSlot(System sys, char band_digit, bool traits_bands);

    /// @brief Decision of the state machine for one (station, satellite) epoch.
    enum class CanonicalPairAction {
        AdmitGood,            ///< the pair is held this epoch.
        AdmitWithinKeep,      ///< the pair is absent but the last good epoch is inside the tolerance.
        WithholdBeforeFirst,  ///< the pair has never been held. Reason @c before_first.
        WithholdBeyondKeep    ///< the pair was held once, longer ago than the tolerance. Reason @c beyond_keep.
    };

    /**
     * @brief Per (station, satellite) admission state: all the memory the rule needs.
     *
     * Lives in @c NetworkCarryState (the anti-regrowth rule for carried state); it
     * is neither a function local nor snapshotted.  A warm resume therefore starts
     * every pair at "never good", the same forward-only posture as the other
     * observer states on this path: the first good epoch after the resume seats it.
     */
    struct CanonicalPairTrack {
        long long last_good{ -1 };    ///< processed-epoch index of the last good epoch; -1 = never good.
        long long withheld_ep{ 0 };   ///< consecutive epochs withheld so far (0 = currently admitted).
    };

    /**
     * @brief One step of the state machine, and the two edges it may have crossed.
     */
    struct CanonicalPairStep {
        CanonicalPairAction action{ CanonicalPairAction::AdmitGood };  ///< the decision for this (station, satellite) epoch.
        bool      withhold_edge{ false }; ///< first withheld epoch of this run of withholds.
        bool      readmit_edge{ false };  ///< first admitted epoch after at least one withheld one.
        /// On a step that is not good (including a withhold edge): processed epochs
        /// since the last good one (0 when there has never been one).  On a good step
        /// (including a readmit edge): the number of epochs just withheld.
        long long gap_ep{ 0 };
    };

    /**
     * @brief Advance one (station, satellite)'s admission state by one processed epoch.
     *
     * The pure state machine of the admission, independent of the roster, the config and
     * the traces, so the unit suite can drive it directly.
     *
     * @param tr        [in/out] that pair's carried state.
     * @param good      all four canonical observables are present this epoch.
     * @param epoch_idx the monotonic processed-epoch index (must not decrease).
     * @param keep      @c network.canonical_pair_keep_epochs (already clamped at 0).
     * @return the verdict plus the edges crossed.
     */
    CanonicalPairStep canonicalPairStep(CanonicalPairTrack& tr, bool good,
                                        long long epoch_idx, int keep);

    /**
     * @brief True for the two @ref GnssProcessor::CanonicalPairAction "CanonicalPairAction" values that withhold.
     * @param a The action returned by the state machine.
     * @return True for @c WithholdBeforeFirst and @c WithholdBeyondKeep; false for @c AdmitGood and
     *         @c AdmitWithinKeep.
     */
    inline bool canonicalPairWithholds(CanonicalPairAction a) {
        return a == CanonicalPairAction::WithholdBeforeFirst
            || a == CanonicalPairAction::WithholdBeyondKeep;
    }

    /// @brief The event and counter reason string for a withholding action ("" otherwise).
    /// @param a The action returned by the state machine.
    /// @return @c "before_first" for @c WithholdBeforeFirst, @c "beyond_keep" for
    ///         @c WithholdBeyondKeep, and an empty string for either admit action. Points to a
    ///         string literal; never null.
    const char* canonicalPairReason(CanonicalPairAction a);

    /**
     * @brief Run-scope state of the rule: the arm, the epoch clock, the per-pair
     *        memory and the latched per-station canonical pairs.
     *
     * Not part of the warm-resume fingerprint and not snapshotted, like the other
     * forward-only observer states on this path.  With @c armed false only @c keep_ep and
     * @c traits_bands are set (at arming), and the seam returns its input at once.
     */
    struct NetworkCanonicalPairState {
        bool armed{ false };      ///< network.canonical_pair_admission.
        int  keep_ep{ 3 };        ///< network.canonical_pair_keep_epochs (clamped at 0).
        bool traits_bands{ false };  ///< network.n3c_canonical_pair_traits: the pair's bands come from the traits.
        long long epochs{ 0 };    ///< seam invocations: one per synced epoch past the start offset, before decimation.
        /// (station index, satellite) -> its admission state.
        std::map<std::pair<int, std::string>, CanonicalPairTrack> track;
        /// station index -> constellation -> its latched canonical pair.  Refreshed
        /// from the station's @c PppModel only while a constellation it reports is
        /// still missing here, because the latch is decided once and never revised.
        std::vector<std::map<std::string, CanonicalPair>> pairs;
        /// Distinct (station index, satellite) pairs this run has withheld at least once.
        std::set<std::pair<int, std::string>> affected;
    };

    /**
     * @brief Run-end counters: the on-path telemetry of the admission (invariant 4).
     *
     * Lives in @c NetworkServiceCounters.  Every disposition is counted against a
     * denominator, so a clean log is not mistaken for evidence that the rule acted:
     * @c withheld_total at zero on an armed run is reported by the teardown as
     * ARMED AND INERT.
     */
    struct NetworkCanonicalPairCounters {
        long long epochs{ 0 };               ///< epochs the seam ran (denominator).
        long long screened{ 0 };             ///< (station, satellite) records screened against a decided pair.
        long long unscreened{ 0 };           ///< records left alone: their constellation has no decided pair.
        long long withheld_before_first{ 0 };///< records withheld because the pair had never been held.
        long long withheld_beyond_keep{ 0 }; ///< records withheld because the last good epoch is past the tolerance.
        long long withheld_total{ 0 };       ///< sum of the two above (the headline).
        long long admit_within_keep{ 0 };    ///< records admitted by the tolerance alone (the knob's own effect).
        long long withhold_edges{ 0 };       ///< decoupling edges (invariant 7).
        long long readmit_edges{ 0 };        ///< re-coupling edges (invariant 7).
        long long max_gap_ep{ 0 };           ///< longest withheld run that ended in a readmission.
        long long epochs_copied{ 0 };        ///< epochs that took the scratch copy (something was withheld).
    };

    /**
     * @brief Arm the rule from config (once, at run start).
     *
     * @param ctx     Run context; @c ctx.carry.cpa is filled in.
     * @param config_ The run's config (reads the two @c network.canonical_pair_* knobs and n3c_canonical_pair_traits).
     * @param n_sta   Producer roster size (sizes the per-station latch cache).
     *
     * When disabled, @c armed stays false and nothing else in the admission is reachable.
     */
    void networkCanonicalPairArm(NetworkRunContext& ctx, const GnssConfig& config_,
                                 int n_sta);

    /**
     * @brief Apply the rule to this epoch's observations.
     *
     * @param ctx      Run context (state and counters).
     * @param log      Producer logger (the first withhold is logged once, at debug).
     * @param traces   Trace bundle; one @c ADMISSION row per transition.
     * @param stations The producer roster: the screened set, and the source of each
     *                 station's canonical latch.  The held-out closed-loop consumer
     *                 is not on it and is therefore never screened.
     * @param se_in    The epoch as it reaches the seam (after the injector and the station verdict's withhold).
     * @param scratch  Caller-owned buffer that receives the pruned copy.
     * @return @p se_in itself when the rule is disarmed or withheld nothing this
     *         epoch (no copy is taken; the byte-identical path), otherwise a
     *         reference to @p scratch with the withheld records erased.
     *
     * @note @p scratch must outlive the returned reference for the whole epoch
     *       body; declare it immediately before the call.
     */
    const SyncedEpoch& networkCanonicalPairAdmission(NetworkRunContext& ctx,
                                                     const std::shared_ptr<spdlog::logger>& log,
                                                     NetworkRunTraces& traces,
                                                     const std::vector<NetStation>& stations,
                                                     const SyncedEpoch& se_in,
                                                     SyncedEpoch& scratch);

    /**
     * @brief Run-end readout: one line, or nothing when the rule is disarmed.
     *
     * @param ctx Run context (counters and state).
     * @param log Producer logger.
     */
    void networkCanonicalPairRunEnd(const NetworkRunContext& ctx,
                                    const std::shared_ptr<spdlog::logger>& log);

    // ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

    struct NetworkRunEndView;

    /**
     * @brief Run-end report: the canonical-pair admission.
     *
     * The table's row for the canonical-pair admission; the report is the
     * overload above.
     *
     * Gate: none of its own: the row calls the report above on every run, as the teardown
     * did, and that report applies its own.
     *
     * @param v The run at its end (network/runend/RunEnd.hpp).
     * @return 0 (this report does not set the exit code).
     */
    int networkCanonicalPairRunEnd(const NetworkRunEndView& v);

    // ---- End of the run-end reports ----

    /// @brief Run-scope counters of CanonicalPairAdmission, a base of NetworkServiceCounters (network/state/RunContext.hpp).
    struct CanonicalPairAdmissionCounters {

        /// --- Run-end telemetry of canonical-pair admission.
        /// The on-path readout of the rule (standing invariant 4): a `withheld_total` of
        /// zero on an armed run is dead wiring when nothing was screened, and otherwise a
        /// property of the data; the teardown line says which.  Untouched unless
        /// network.canonical_pair_admission.
        NetworkCanonicalPairCounters cpa;
    };

} // namespace GnssProcessor
