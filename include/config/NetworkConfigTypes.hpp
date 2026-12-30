#pragma once
/**
 * @file NetworkConfigTypes.hpp
 * @brief The network section of the configuration (the `network.*` keys): its structs and enums.
 *
 * Held apart from config/GnssConfigTypes.hpp so that a new network key recompiles the sources that read
 * the network section and no other. GnssConfig holds the section behind NetworkConfigHolder and returns
 * it from GnssConfig::getNetworkConfig(); a source that reads a member includes this header.
 */
#include "config/GnssConfigTypes.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

    struct UserZwdPriorConfig;   // config/UserZwdPriorConfig.hpp (network.closed_loop.zwd_prior*)
    struct UserCarryConfig;      // config/UserCarryConfig.hpp (network.closed_loop.cadence, carry.*)
    struct NetworkBandIdentityConfig;   // config/BandIdentityConfig.hpp (network.band_identity.*)
    struct NetworkPaceConfig;   // config/PaceConfig.hpp (network.pace.*)
    struct NetworkStationOpenConfig;   // config/StationOpenConfig.hpp (network.station_open_*)
    struct NetworkStationWayBackConfig;   // config/StationWayBackConfig.hpp (network.station_verdict_retry*)
    struct NetworkStationReturnConfig;   // config/StationReturnConfig.hpp (network.station_verdict_up_check, network.station_verdict_extend_s, network.station_verdict_place_test)

    /// The virtual reference station (@c network.closed_loop.virtual_station).
    struct VirtualStationConfig {
        std::string output;           ///< The RINEX file written.
        double wait_s{ 780.0 };       ///< Time both phases of a satellite must have been integers before it is written (s).
        double max_leverage{ 0.2 };   ///< Largest leverage of the network's ionosphere surface at the place.
    };

    /**
     * @brief Closed-loop integer-recovery harness configuration (held-out consumer).
     *
     * Closed-loop acceptance test for the network producer.  A held-out station,
     * not one of the @c NetworkConfig::stations in the joint solve, consumes the
     * network's SSR products (satellite clock and phase bias) epoch by epoch as
     * they are emitted, through the user-side PPP-RTK and ambiguity-resolution
     * pipeline.  The products reach it through a @c SsrCorrectionStore owned by
     * the harness, never the process-wide singleton.  The test passes when the
     * project's own user engine recovers integers from the project's own products
     * at an independent station.  The consumer's coordinates are held as truth
     * for scoring the recovered position; integer recovery (WL fix rate and
     * count) is the primary metric.
     */
    struct ClosedLoopConfig {
        bool          enable{ false };   ///< Run the held-out consumer after each network solve epoch.
        StationConfig station;           ///< Held-out consumer station (not in the network solve); needs rinex_path and a known ECEF position (truth).
        int           ar_mode{ 1 };      ///< Consumer AR mode (0 float, 1 continuous, 2 instantaneous, 3 fix-and-hold).  Producer is float; the consumer enables AR.
        bool          ar_wl_only{ true };///< WL-only AR, matching the float-only producer (validates wide-lane recovery; full NL fixing waits on the NL-LAMBDA validation, which is not scheduled).
        std::vector<std::string> ar_active_systems;  ///< Constellations eligible for consumer AR (empty => inherit the base config's AR active systems).
        bool          consume_network_products{ true }; ///< Inject the harness-owned network store into the consumer.  False gives the A/B baseline: the consumer then runs on precise SP3/CLK and .BIA only (an ordinary PPP-RTK user), which separates the network product's contribution to integer recovery and position from the consumer's own modeling.
        bool          consume_network_clock{ true };    ///< When consuming products, also consume the network clock.  False keeps precise SP3/CLK for the clock and consumes only the network phase bias: the cleanest integer-recovery test, since it isolates the phase-bias product, which integer recovery needs, from the clock product, which is marginal on a thin network.
        bool          consume_network_iono{ false };     ///< Consume the network's co-estimated SH-VTEC ionosphere.  The producer evaluates its VTEC field at the consumer's pierce points and supplies an undifferenced per-satellite slant-iono value (metres on L1); the consumer applies it as a tight, quality-scaled BLUP (ionosphere-weighted) prior on its slant-iono states instead of floating them at ionosphere_q.  This is the ionosphere-corrected user model that Odijk (2012) and TK-2015 identify as the enabler of fast AR.  Default off; off is byte-identical (the producer pushes nothing and the consumer applies nothing).
        bool          consume_combined_sigma{ false };   ///< Use the network product's per-key combined-correction σ (age-inflated) as the measurement variance of a network-corrected observation, in place of the RSS of URA and phase-bias σ.  A reconverging satellite can have cm-level clock and bias σ while its combined correction is good to mm; the RSS would deweight it by a factor of 10–100.  Falls back per key to the v1 weighting when the sigc/sigcc tokens are absent, so mixed streams are safe.  Default off; off is byte-identical (M4, contract v2).
        bool          consumer_undifferenced{ false };   ///< Consumer user model.  false: BSSD (the between-satellite single-difference S-transform in the filter).  true: the undifferenced, uncombined PPP-RTK user (the target model): no observation-space differencing; the network satellite phase biases are applied directly to the raw float, and per-band ambiguities are fixed individually through the resolver's internal-SD LAMBDA (no WL/NL cascade, no pivot-handover machinery).  Dropping the MW WL removes the conflict between the network bias frame and the .BIA frame.
        /**
         * @brief Carry the consumer's float ambiguity across a declared phase-bias
         *        step instead of resetting it (part A).
         *
         * Key @c network.closed_loop.pb_disc_carry, default false (byte-identical).
         * @c deriveClosedLoopConsumerConfig copies it into the consumer engine's
         * config as @c processing.ssr_phase_bias_disc_carry
         * (@c GnssConfig::ssrPhaseBiasDiscCarry); a standalone real-time consumer
         * sets that @c processing key directly.  The mechanism and its refusal
         * branches are in @c RealTimeEngine::carryOnPhaseBiasDisc_
         * (RealTimeEngineSsrBreaks.cpp).
         */
        bool          pb_disc_carry{ false };
        /**
         * @brief Leave out of the consumer's solution every satellite the stream holds no clock
         *        record for.
         *
         * Key @c network.closed_loop.drop_unrecorded, default false (byte-identical).
         * @c deriveClosedLoopConsumerConfig copies it into the consumer engine's config as
         * @c processing.ssr_drop_unrecorded (@c GnssConfig::ssrDropUnrecorded); a standalone
         * consumer sets that @c processing key directly.  The rule and its edges are in
         * @c UnrecordedSatGate and @c RealTimeEngine::dropUnrecorded (RealTimeEnginePrepare.cpp).
         * It never reaches the producer's solve or its resume fingerprint.
         */
        bool          drop_unrecorded{ false };
        /**
         * @brief Leave out of the consumer's solution, besides every satellite without a clock
         *        record, every satellite without a phase-bias record for a phase signal the
         *        receiver uses for it.
         *
         * Key @c network.closed_loop.drop_unrecorded_phase_bias, default false (byte-identical).
         * @c deriveClosedLoopConsumerConfig copies it into the consumer engine's config as
         * @c processing.ssr_drop_unrecorded_phase_bias (@c GnssConfig::ssrDropUnrecordedPhaseBias);
         * a standalone consumer sets that @c processing key directly.  It includes the clock rule
         * of @ref drop_unrecorded, which keeps its own meaning when this key is off.  The whole
         * satellite is left out when one of its signals lacks the record; a missing code bias is
         * no reason.  The rule and its edges are in @c UnrecordedSatGate and
         * @c RealTimeEngine::dropUnrecorded (RealTimeEnginePrepare.cpp).  It never reaches the
         * producer's solve or its resume fingerprint.
         */
        bool          drop_unrecorded_phase_bias{ false };
        /**
         * @brief Answer a presence edge of a held phase bias.
         *
         * Key @c network.closed_loop.pb_hold_presence_flip, default false
         * (byte-identical).  @c deriveClosedLoopConsumerConfig copies it into the
         * consumer engine's config as @c processing.ssr_pb_hold_presence_flip
         * (@c GnssConfig::ssrPbHoldPresenceFlip); a standalone real-time consumer sets
         * that @c processing key directly.  Under the producer's hold a held
         * bias that appears on, or leaves, a phase row the consumer already uses steps
         * the applied correction by the whole bias, and the phase-bias-hold dispatch answers
         * neither edge.  Armed, both edges take the A5 reaction of an unheld key.  It
         * never reaches the producer's solve or its resume fingerprint.
         */
        bool          pb_hold_presence_flip{ false };
        /**
         * @brief Channel mode of the consumer itself
         *        (@c network.closed_loop.channel_mode, "single" (default) or "all")
         *        (phase 6b).
         *
         * The producer's `processing.channel_mode` acts on the producer: it sets how
         * many rows each network station contributes and therefore what the wire
         * carries.  The held-out consumer is one station with no signal family to
         * support, and widening it together with the producer would change two
         * things at once.  This key sets the consumer's widening independently;
         * @c deriveClosedLoopConsumerConfig copies it onto the consumer engine's
         * `processing.channel_mode`.
         *
         * The default "single" keeps the consumer at one tracking attribute per
         * band whatever the producer's setting.
         */
        std::string   channel_mode{ "single" };
        /**
         * @brief The consumer's band latch and its freshness response follow the
         *        producer's declared roster
         *        (@c network.closed_loop.roster_latch, default false, inert)
         *        (phase 5b).
         *
         * @c deriveClosedLoopConsumerConfig copies it into the consumer engine's
         * config as @c GnssConfig::consumerRosterLatch.  When armed, the consumer
         * takes its canonical signal per band from the declaration wherever it
         * tracks a declared signal (in the declaration's own order, which is the
         * producer's station-support order), and a fresh-to-stale flip on a signal
         * the declaration does not name is not treated as a staleness event.
         *
         * Inert, with one log line, when the wire carries no declaration, which is
         * the case for every producer that does not arm @c network.ledger_emit.  It
         * never reaches the producer's solve or its resume fingerprint.
         */
        bool          roster_latch{ false };
        /**
         * @brief The consumer translates every phase-bias product step into its own
         *        ambiguities, declared or not (part A).
         *
         * Key @c network.closed_loop.pb_step_translate, default false (byte-identical).
         * @c deriveClosedLoopConsumerConfig copies it into the consumer engine's
         * config as @c processing.ssr_phase_bias_step_translate
         * (@c GnssConfig::ssrPhaseBiasStepTranslate); a standalone real-time consumer
         * sets that @c processing key directly.  The mechanism, the applied-value
         * guard and the refusal branches are in
         * @c RealTimeEngine::translatePhaseBiasStep_ (RealTimeEngineSsrBreaks.cpp).
         * It replaces both the reset reaction and @ref pb_disc_carry, so a declared
         * step is translated exactly once even with both knobs armed.
         */
        bool          pb_step_translate{ false };
        /**
         * @brief Dead band of @ref pb_step_translate in metres
         *        (@c network.closed_loop.pb_step_translate_eps_m, default 0.005)
         *        (part A).
         *
         * At or below it nothing is written to the ambiguity state and the filter
         * absorbs the move as noise.  For the same reason an empty declaration (a
         * generation bump with no product motion) costs nothing.
         */
        double        pb_step_translate_eps_m{ 0.005 };
        /**
         * @brief The between-satellite differenced user keeps its holds through a datum
         *        change of the network (@c network.closed_loop.datum_change_keep_holds,
         *        default false, byte-identical; card DHH).
         *
         * @c deriveClosedLoopConsumerConfig copies it into the consumer engine
         * (@c GnssConfig::ssrDatumChangeKeepHolds).  The reaction is
         * @c RealTimeEngine::reactToDatumChange_ (RealTimeEngineSsrBreaks.cpp): at a clock
         * counter step whose phase counter did not step (a datum change under
         * @c network.datum_change_mark_scope "clock"), each satellite of the step is checked
         * (drift-corrected step of its applied clock plus phase bias against the median of
         * the stepped satellites, bound 0.03 m) and kept or reset; the hold release rule then
         * re-validates the kept holds for 20 epochs, and the run end counts both edges.  An
         * undifferenced user logs that the key is inert.
         */
        bool          datum_change_keep_holds{ false };
        /**
         * @brief The between-satellite differenced user keeps a satellite's ambiguities at a
         *        single-satellite mark whose products did not step
         *        (@c network.closed_loop.mark_keep_unstepped, default false, byte-identical;
         *        card SMK).
         *
         * @c deriveClosedLoopConsumerConfig copies it into the consumer engine
         * (@c GnssConfig::ssrMarkKeepUnstepped).  The reaction is
         * @c RealTimeEngine::keepUnsteppedMarks_ (RealTimeEngineSsrBreaks.cpp), ahead of the
         * phase-bias reset: a satellite whose phase counter stepped, when fewer than half of
         * the epoch's satellites did, is kept when its integer flags were set at both epochs and
         * the drift-corrected step of its applied clock plus phase bias lies within 0.05 cycle
         * of the median of the unmarked satellites (at least 4 per constellation and signal);
         * a kept satellite's counter steps are consumed, a refused one is reset as before.  The
         * hold release rule's releases in the next 20 epochs are counted.  An undifferenced user,
         * or one with the phase-bias carry or step translation armed, logs that it is inert.
         */
        bool          mark_keep_unstepped{ false };
        /**
         * @brief What the two keep tests above read (@c network.closed_loop.keep_test_form:
         *        "clock_plus_bias" (default, byte-identical), "applied" or "applied_iono_free").
         *
         * The row applies the phase bias less the clock correction c0; @ref datum_change_keep_holds
         * and @ref mark_keep_unstepped were built on their sum ("clock_plus_bias"), so they refuse a
         * harmless move of clock and bias together and can pass a step in which the two move
         * oppositely.  "applied" reads the bias less the clock in both, per signal.
         * "applied_iono_free" tests a marked satellite's signal pair on the ionosphere-free step of
         * the applied correction, with a floor from the row's own sigma, and on its wide-lane step;
         * the datum test reads it as "applied" (realtime/AppliedCorrection.hpp, realtime/MarkKeep.hpp).
         * Any other value is refused.  Read by the consumer engine through
         * @c getNetworkConfig().closed_loop, never by the producer; without effect unless one of the
         * two keys is armed.
         */
        std::string   keep_test_form{ "clock_plus_bias" };
        /**
         * @brief The user keeps a float through a satellite's unsettled time
         *        (@c network.closed_loop.unsettled_float: "off" (default, byte-identical),
         *        "step_variance" or "fixed_variance").
         *
         * Read by the consumer engine through @c getNetworkConfig().closed_loop (no derived
         * processing key).  The reaction is @c RealTimeEngine::keepUnsettledFloat_
         * (RealTimeEngineSsrBreaks.cpp), between the mark keep and the phase-bias reset: a pair
         * whose phase counter stepped while its two integer flags are not both up (or rose this
         * epoch) keeps the ionosphere-free combination of its two ambiguities as a float and
         * re-floats only the null direction, with process noise on the ionosphere-free functional:
         * the variance of each step ("step_variance") or a fixed 1.1 mm an epoch with a 10 mm bound
         * ("fixed_variance"); see realtime/UnsettledFloat.hpp.  An undifferenced user, one without
         * @c network.require_signal_integer_for_ar, or one with the phase-bias carry or step
         * translation armed logs that it is inert.  A pair with a held ambiguity is reset, as with
         * the key off.  Any other value is refused by the loader.
         */
        std::string   unsettled_float{ "off" };
        /**
         * @brief The consumer answers a declared code-level step by raising its
         *        variance along the stepped satellite's phase-blind ionosphere-ambiguity
         *        direction (@c network.closed_loop.level_step_inflate, default false ⇒
         *        byte-identical).
         *
         * A declared step is the C record's lvl= token (the satellite clock level, which
         * moves every code row of the satellite and no phase row) and the B record's lvl=
         * token (a free code-bias column's own step).  Derived into the consumer engine's
         * config as @c processing.ssr_level_step_inflate
         * (@c GnssConfig::ssrLevelStepInflate) by @c deriveClosedLoopConsumerConfig; a
         * STANDALONE consumer sets that key directly.  See
         * @c RealTimeEngine::reactToDeclaredLevelSteps_ (RealTimeEngineSsrBreaks.cpp).
         */
        bool          level_step_inflate{ false };
        /// The inflation's standard deviation over the declared code step
        /// (@c network.closed_loop.level_step_inflate_k, default 1).
        double        level_step_inflate_k{ 1.0 };
        /**
         * @brief The consumer re-validates each float ambiguity against its own code
         *        level and refloats the ones the code rejects.
         *
         * Key @c network.closed_loop.amb_level_check, default false (byte-identical).
         * This is the re-coupling edge (invariant #7) for the consumer's declared-step carry and the translated carry: a carried
         * or translated ambiguity is continuous, which does not make it correct.
         * @c deriveClosedLoopConsumerConfig copies it into the consumer engine's
         * config as @c processing.amb_level_check (@c GnssConfig::ambLevelCheck); a
         * standalone real-time consumer sets that @c processing key directly.  See
         * @c RealTimeEngine::checkAmbiguityLevel_ (RealTimeEngineEstimate.cpp) and
         * @ref AmbLevelCheck.
         */
        bool          amb_level_check{ false };
        /// Samples per satellite before the test may run
        /// (@c amb_level_check_window_ep, default 20 = 10 min at 30 s).
        int           amb_level_check_window_ep{ 20 };
        /// Trip threshold: |state − level| > k · σ_level
        /// (@c amb_level_check_k, default 4.0).
        double        amb_level_check_k{ 4.0 };
        /// Action on a trip: @c "act" (refloat both bands through the existing reset
        /// path) or @c "observe" (count only, no state written).
        std::string   amb_level_check_mode{ "act" };
        /**
         * @brief Screen the consumer's innovations against the predicted state before
         *        each measurement update.
         *
         * Key @c network.closed_loop.innovation_screen, default false (byte-identical).
         * Each undifferenced code and phase row is tested before the update by its
         * conditional normalized innovation (the row's innovation against what the other
         * rows imply for it, in units of its predicted standard deviation); a row above
         * the threshold is held out of that epoch's update as an event with counters,
         * every epoch re-tests the excluded rows, and a phase row flagged on several
         * consecutive epochs has its ambiguity re-floated.  A single gross row (a 92 m
         * phase step) otherwise moves the first update pass by hundreds of metres and the
         * post-fit peel resets innocent satellites.
         * @c deriveClosedLoopConsumerConfig copies it and the seven parameters below into
         * the consumer engine's config as @c processing.innovation_screen*
         * (@c GnssConfig::innovationScreen); a standalone real-time consumer sets those
         * @c processing keys directly.  It never reaches the producer's solve or its
         * resume fingerprint.  See @c RealTimeEngine::screenInnovations_
         * (RealTimeEngineScreen.cpp) and @ref InnovationScreen.
         */
        bool          innovation_screen{ false };
        /// Flag threshold on the conditional normalized innovation |w|
        /// (@c innovation_screen_k, default 6.0).
        double        innovation_screen_k{ 6.0 };
        /// Action on a flagged row: @c "act" (exclude, re-float a persistent phase row)
        /// or @c "observe" (count only, nothing written) (@c innovation_screen_mode).
        std::string   innovation_screen_mode{ "act" };
        /// Rows that may be excluded: @c "all", @c "phase" or @c "code"
        /// (@c innovation_screen_rows, default @c "all").
        std::string   innovation_screen_rows{ "all" };
        /// The screen abstains when more than this fraction of an epoch's rows is flagged
        /// (@c innovation_screen_max_fraction, default 0.25).
        double        innovation_screen_max_fraction{ 0.25 };
        /// Consecutive flagged epochs after which a phase row's ambiguity is re-floated
        /// (@c innovation_screen_refloat_ep, default 3).
        int           innovation_screen_refloat_ep{ 3 };
        /// Model-error floor added to the carrier-phase rows' noise in the screen's
        /// innovation covariance, metres (@c innovation_screen_phase_floor_m, default 0.3).
        double        innovation_screen_phase_floor_m{ 0.3 };
        /// The same floor for the code rows, metres (@c innovation_screen_code_floor_m,
        /// default 1.0).
        double        innovation_screen_code_floor_m{ 1.0 };
        /**
         * @brief The consumer's gross-error test of each satellite's code before the seed, the
         *        slip detectors and the measurement update (key
         *        @c network.closed_loop.gross_row_test: "off", the default and byte-identical,
         *        "measure" or "act"; realtime/GrossRowTest.hpp).
         *
         * @c deriveClosedLoopConsumerConfig copies "measure" and "act" into the consumer
         * engine's config as @c processing.gross_row_test (@c GnssConfig::getGrossRowTest); any
         * other value reads as off.  It never reaches the producer's solve or its resume
         * fingerprint.  See @c RealTimeEngine::testGrossRows_ (RealTimeEnginePrepare.cpp).
         */
        std::string   gross_row_test{ "off" };
        /**
         * @brief The consumer's response to a code signal whose satellite code bias is missing
         *        from the stream (key @c network.closed_loop.code_bias_gap_response: "off", the
         *        default and byte-identical, "revalidate" or "full"; realtime/CodeBiasGap.hpp).
         *
         * Derived into the consumer engine as @c processing.ssr_code_bias_gap_response with its
         * two lengths; it never reaches the producer's solve or its resume fingerprint.
         */
        std::string   code_bias_gap_response{ "off" };
        /// Clean held epochs behind a re-validation verdict
        /// (@c code_bias_gap_revalidate_ep, default 20).
        int           code_bias_gap_revalidate_ep{ 20 };
        /// Epochs after the return in which a hold of the satellite is tested
        /// (@c code_bias_gap_window_ep, default 120).
        int           code_bias_gap_window_ep{ 120 };
        /// The test of a hold after the return takes the model's antenna corrections of each band
        /// (@c network.closed_loop.code_bias_gap_antenna, default false and byte-identical), derived
        /// into the consumer engine as @c processing.ssr_code_bias_gap_antenna.
        bool          code_bias_gap_antenna{ false };
        /**
         * @brief The consumer's signal latch counted on the stream's biases (key
         *        @c network.closed_loop.code_latch_bias_coverage, default false and byte-identical).
         *
         * At a constellation's first epoch the consumer decides each band's code and phase signal by
         * count (@c PppModel::decideConstellationCanonicals).  With this key, a candidate counts only
         * the satellites whose bias for that signal is on the stream at that epoch, so a band
         * whose most-tracked signal the stream does not correct (C2L or L2S where the stream carries
         * C2W and L2W) latches the corrected one; a band's code for which no candidate has a stream
         * bias keeps today's counts, and so does its phase, unless the band's code was ruled: the phase
         * then takes the code's attribute.  The phase matters as much as the code: with
         * @c drop_unrecorded_phase_bias every satellite of a constellation that latched a phase
         * without a stream bias is left out for the whole run.  Under that rule, too, a constellation is
         * not decided before the stream has a phase bias for it.
         * Read by the consumer engine from this struct
         * (@c RealTimeEngine::refreshLatchBiasCoverage_); it never reaches the producer's solve or
         * its resume fingerprint.
         */
        bool          code_latch_bias_coverage{ false };
        /**
         * @brief How the consumer chooses each band's signal (key @c network.closed_loop.signal_rule):
         *        "count", the default, or "priority" (@c CanonicalSignalRule).
         *
         * @c deriveClosedLoopConsumerConfig sets the consumer engine's @c processing.canonical_signal_rule
         * from it, so the file's own @c processing.canonical_signal_rule moves the network's stations
         * only.  "count" takes the signal of the most satellites, "priority" the first of the file's
         * signal priorities that enough satellites carry; the code follows the phase's channel under
         * "priority".  A receiver run on its own has its own file and takes that file's rule.  It never
         * reaches the producer's solve or its resume fingerprint.
         */
        std::string   signal_rule{ "count" };
        /**
         * @brief At a user, only @c estimation.phase_colour_state arms a phase-colour column (key
         *        @c network.closed_loop.user_colour_own_key_only, default false and byte-identical).
         *
         * Off (default): a user (the built-in user of a network run and the replay user) carries a
         * phase-colour column when @c network.phase_colour_state is true, even with
         * @c estimation.phase_colour_state off: one constant column per satellite on every phase
         * row, born at (@c network.phase_colour_sigma_zen_m)^2 with no decay and no process noise.
         * On: the user carries a column only under @c estimation.phase_colour_state (the user's
         * Gauss-Markov state); the network key then acts on the producer's own stations only.
         * @c deriveClosedLoopConsumerConfig sets the consumer-only mark read by
         * @c GnssConfig::phaseColourColumnArmed; both users take their configuration from that
         * call (@c ApplicationNetworkSetup and @c Application::runConsumerReplay).  Never read by
         * the producer's solve or its resume fingerprint.
         */
        bool          user_colour_own_key_only{ false };
        /**
         * @brief The user's phase-colour dose: zenith sigma of the user's Gauss-Markov state, m (key
         *        @c network.closed_loop.user_colour_sigma_zen_m; unset = @c network.phase_colour_sigma_zen_m).
         *
         * The user's state (@c estimation.phase_colour_state) has the stationary sigma
         * sigma(e) = sigma_zen / sin(max(e, floor)) and the correlation time tau.  Without these three
         * keys a user reads them from the network's own colour keys, so a reference file cannot give
         * its built-in user a dose of its own without changing the network's products.  Each key,
         * when set, replaces the network key's value at the users only (the built-in user of a network
         * run and the replay user, both through @c GnssConfig::deriveClosedLoopConsumerConfig); unset
         * (the stored value is negative, the default) the user reads the network key, byte-identical.
         * The network key's constant column at a user (@c network.phase_colour_state without
         * @c estimation.phase_colour_state) keeps the network key's birth sigma.  Never read by the
         * producer's solve or its resume fingerprint.  Set: finite and > 0.
         */
        double        user_colour_sigma_zen_m{ -1.0 };
        /**
         * @brief The user's phase-colour correlation time, s (key @c network.closed_loop.user_colour_tau_s;
         *        unset = @c network.phase_colour_tau_s).  Set: finite and > 0.  See @ref user_colour_sigma_zen_m.
         */
        double        user_colour_tau_s{ -1.0 };
        /**
         * @brief The user's phase-colour elevation floor of sigma(e), deg (key
         *        @c network.closed_loop.user_colour_elev_floor_deg; unset = @c network.phase_colour_elev_floor_deg).
         *        Set: in [0, 90).  See @ref user_colour_sigma_zen_m.
         */
        double        user_colour_elev_floor_deg{ -1.0 };
        /**
         * @brief The user's elevation mask, deg (key @c network.closed_loop.elevation_mask_deg; unset =
         *        @c processing.elevation_mask_deg).
         *
         * One setting, @c processing.elevation_mask_deg, masks the network's stations and its user.  This key,
         * when set, replaces it at the users only (the built-in user of a network run, the replay user and the live
         * user, through @c GnssConfig::deriveClosedLoopConsumerConfig); unset (the stored value is negative, the
         * default) the user has the file's mask, byte-identical.  Never read by the producer's solve or its resume
         * fingerprint, nor by the still user that proves a station's return (@c GnssConfig::deriveStationUserConfig).
         * Set: in [0, 90).
         */
        double        elevation_mask_deg{ -1.0 };
        /**
         * @brief The user's frequency bands (key @c network.closed_loop.frequency_mode; unset =
         *        @c processing.frequency_mode).
         *
         * One setting, @c processing.frequency_mode, gives the bands to the network's stations and to its user.
         * "dual" here keeps every user on the two primary bands while the network estimates more: the built-in user
         * of a network run, the replay user, the live user, and the still user that proves a station's return (all
         * through @c GnssConfig::deriveClosedLoopConsumerConfig).  Their signal lists
         * (@c processing.signal_priorities) are cut to those bands, and the wide-lane slip test follows
         * (@c processing.mw_frequency_mode mirror).  The two bands are those of the value "dual" of
         * @c processing.frequency_mode (GPS L1/L2, Galileo E1/E5a, BeiDou B1I/B3I), not
         * @c estimation.ambiguity_resolution.primary_bands.  The key holds the user's settings on two bands, not the
         * network's product, which still carries the biases and counters of the other bands; a user reacts to the
         * counters of the signals it models only.  Unset (empty, the default) the user has the file's bands,
         * byte-identical.  No other value is accepted.  Never read by the producer's solve or its resume fingerprint.
         */
        std::string   frequency_mode{};
        /**
         * @brief The receiver-satellite code-bias family (card RSCB) in the built-in user (key
         *        @c network.closed_loop.rx_sat_code_bias, default false and byte-identical).
         *
         * @c deriveClosedLoopConsumerConfig arms the family's existing flag and the consumer-only
         * mark @c GnssConfig::userRxSatCodeBiasArmed on the derived consumer config; the producer's
         * configuration never carries either, so its solve, wire and resume fingerprint are
         * untouched.  The family's own keys (systems, prior, random walk) are read as configured.
         */
        bool          rx_sat_code_bias{ false };
        /**
         * @brief Warm start of the closed-loop consumer in the event harness
         *        (@c network.closed_loop.state_snapshot, default false; false is
         *        byte-identical and writes no file) (part B).
         *
         * When true and the producer writes a network history snapshot copy
         * (@c state_snapshot_keep_history: @c \<state_snapshot_path\>.epNNNN), the
         * consumer engine's RtStateSnapshot is written beside it as
         * @c \<state_snapshot_path\>.consumer.epNNNN, with the same @c n_emitted suffix
         * and the same epoch tow (asserted at the write site; a consumer that did not
         * process that epoch writes nothing, and the skip is counted).
         * @c scripts/event_leg.py copies that file into a resume leg and points
         * @c realtime.state_snapshot_path at it, so the leg's consumer resumes at
         * the seam instead of cold-starting.  Consumer side only: the producer's
         * solve, its products and its own snapshot are untouched (not fingerprinted).
         */
        bool          state_snapshot{ false };

        /**
         * @brief Path to an already-written network product file to consume instead
         *        of running the producer (@c network.closed_loop.replay_products_path)
         *        (Q5 replay).
         *
         * When non-empty, @c Application::runNetwork hands off to
         * @c Application::runConsumerReplay before any producer setup: no joint
         * solve, no station roster, no emit.  The held-out consumer station is
         * driven epoch by epoch from its own RINEX while this file's records are
         * replayed into an owned @c SsrCorrectionStore through the same
         * @c NetworkProductReader::replay path the live harness uses, so the
         * consumer sees a byte-faithful reconstruction of the recorded stream
         * (including every discontinuity counter).
         *
         * This gives the position-domain arm of a correction-domain investigation
         * in minutes per arm instead of a producer day.  Empty (default) = off; the
         * producer path is untouched (the key is not in the resume fingerprint,
         * since it never reaches the producer).
         */
        std::string   replay_products_path;
        /**
         * @brief The replay writes the observations of a base station at the user's place instead of running the user
         *        (@c network.closed_loop.virtual_station); empty: the user runs.
         *
         * An RTK rover that cannot read the network's corrections takes such a file as its base
         * (app/ApplicationVirtualStation.cpp).  Needs @ref replay_products_path, @c iono_file and @c zwd_prior; the
         * station entry gives the place and no observation file.
         */
        std::optional<VirtualStationConfig> virtual_station;
        /**
         * @brief The longest wait for a network epoch, on the receiver's own clock
         *        (@c network.closed_loop.epoch_wait_s, default 0, card RGW version 2).
         *
         * Above 0 the user's epoch t_n reaches the filter only through the handover of
         * realtime/NetworkEpochHandover.hpp: when network epoch t_n is complete, it is handed over with every network
         * record at or before it; when the producer withheld it, or when the newest observation is more than this
         * many seconds past t_n without it, the update of t_n is skipped and counted.  The network rows therefore
         * always enter at age 0.  0 (default): every epoch is handed over at once, as before (byte-identical).
         * Read by a user that takes the network from a product file; the built-in user, which takes each epoch in the
         * run itself, leaves it alone, so a reference file may state it.
         */
        double        epoch_wait_s{ 0.0 };
        /**
         * @brief A test delay of the network product on the replay path
         *        (@c network.closed_loop.replay_latency_s, default 0, card RGW version 2).
         *
         * Above 0 a network epoch t_n becomes visible to the user only when its newest observation reaches
         * t_n + this many seconds, as a live user would see a product arriving late; needs @ref epoch_wait_s at least
         * as large.  With the handover the result at the network's epochs equals latency 0 to the byte: the test of
         * card RGW version 2.  0 (default): no delay.
         */
        double        replay_latency_s{ 0.0 };
        /**
         * @brief The running check of the product's S line (@c network.closed_loop.contract_check_running, default
         *        false).
         *
         * Every S line the user reads after the first (each producer start writes one; @c contract_rebroadcast_s
         * repeats it) is compared, token by token, with the one it started on (products/ContractRunningCheck.hpp), at
         * the handover of the record it precedes.  A contract token that differs bars fixing: every hold is released,
         * no epoch searches, the trace's @c ar_gate reads @c contract_refused and the 1 s rows carry the mark
         * @c contract, until an S line that matches arrives (fixing resumes from the float).  A new generation id is
         * counted (the engine resets on it); a new producer run alone is counted, with one information line.  A
         * run-end line gives the counts.  False (default): the S line is checked once, at the start, as before.
         */
        bool          contract_check_running{ false };
        /**
         * @brief The held-out station's user runs live (@c network.closed_loop.live, default false).
         *
         * The user of this network-mode file reads its observations from the receiver stream of the @c realtime
         * section (@c realtime.input_type, @c input_format "sbf", @c input_path) and its network records from the
         * product file named by @ref replay_products_path as the producer writes it, instead of the station's RINEX
         * file and the finished product file (@c Application::runClosedLoopLive).  Everything else is the replay's
         * user (app/ClosedLoopUser.hpp): the configuration of @c GnssConfig::deriveClosedLoopConsumerConfig, the
         * engine and its wiring, the handover of the network records, the window, the trace files and the run end.
         * The station's RINEX file still gives the header (antenna, eccentricity, approximate position).  Needs
         * @ref replay_products_path; @c network.pace paces it in a rehearsal.  False (default): the replay,
         * unchanged.  A user-mode file never reads this key: its live path is unchanged.
         */
        bool          live{ false };
        /**
         * @brief A test lag of the receiver's broadcast records on the replay of a broadcast-referenced wire
         *        (@c network.closed_loop.brdc_receiver_lag_s, default 0).
         *
         * Read only when the product's S line names the transmission feed (@c brdcfeed=transmission): the replay then
         * feeds each broadcast record into the user's store this many seconds after its transmission time, as a
         * receiver that hears its records late.  Below the network's switch delay (@c brdcswitch=) the user holds every
         * record the network stamps; above it the stamped-record rule leaves a satellite out until its record arrives.
         * Refused when negative, or above 0 on a product fed by toc.  A test key, never for a live user.
         */
        double        brdc_receiver_lag_s{ 0.0 };
        /**
         * @brief Apply the network's slant ionosphere, read from a network run's traces, to the consumer
         *        (@c network.closed_loop.iono_file, default false, byte-identical when off).
         *
         * Stage 1 of the user's network ionosphere: the consumer reads @c network_ionosphere.csv
         * (@c iono_total_m, the slant delay on GPS L1) of the network run whose logs folder is
         * @ref iono_file_logs, for the receivers @ref iono_file_stations, and keeps only the links whose
         * integers the network holds at that epoch (held or decided by the ring fix, @c network_ring_fix.csv,
         * or pinned on two bands by the chain, @c network_chain_edges.csv).  The receivers' values combine per
         * @ref iono_file_combine into one correction per satellite, applied as between-satellite
         * pseudo-observations on the consumer's slant states after the measurement update and before the
         * integer search (@c RealTimeEngine::applyNetworkIonoFile_, @c realtime/NetworkIonoConstraint.hpp).
         * The receiver terms cancel in the differences, so no state is added.  Each satellite's use is an
         * event at both edges: released on a missing or non-integer link, a disagreement of the two site
         * receivers, too few satellites or receivers, a drop below the sigma table, or an innovation beyond
         * @ref iono_file_test_k sigma (which also resets its slant variance); a released satellite returns after
         * @ref iono_file_return_ep passing epochs.  Counters in the run-end line "Network iono file".  An
         * incomplete setting is refused at load.  Consumer side only: it never reaches the producer's solve or
         * its resume fingerprint.  The product record that would carry the values to a user anywhere is not
         * built (stage 2).
         */
        bool          iono_file{ false };
        /// Logs folder of the network run whose traces the consumer reads (@c network.closed_loop.iono_file_logs).
        std::string   iono_file_logs;
        /// Network receivers read (@c network.closed_loop.iono_file_stations): two for @c pair, one for
        /// @c single, four or more for @c plane.
        std::vector<std::string> iono_file_stations;
        /// How the receivers' values become one correction per satellite (@c network.closed_loop.iono_file_combine,
        /// default "pair"): @c pair (two receivers at the user's site: their mean aligned by the median of their
        /// difference; a satellite they disagree on beyond @ref iono_file_test_k sigma is not used), @c plane (a plane
        /// in east and north over the receivers' between-satellite differences, evaluated at the consumer's a
        /// priori position) or @c single (one receiver); @c nearest is the plane over only the
        /// @ref iono_file_nearest_sites sites nearest that position (same-epoch form only).
        std::string   iono_file_combine{ "pair" };
        /// The sites the @c nearest combination fits its plane over (@c network.closed_loop.iono_file_nearest_sites,
        /// default 6, the fewest whose same-epoch weight is finite): the sites nearest the consumer's a priori
        /// position.  Read with @ref iono_file_combine "nearest" only, where below 6 is refused.
        int           iono_file_nearest_sites{ 6 };
        /// Lower edges (degrees, increasing) of the elevation bins of the correction's sigma
        /// (@c network.closed_loop.iono_file_sigma_elev_deg); a satellite below the first edge gets no correction.
        std::vector<double> iono_file_sigma_elev_deg;
        /// Sigma (metres) of one satellite's correction per bin (@c network.closed_loop.iono_file_sigma_m), measured
        /// on the network's own traces; the rows' covariance is D diag(sigma^2) D^T.
        std::vector<double> iono_file_sigma_m;
        /// Bound in sigma of the receivers' agreement test and the row innovation test
        /// (@c network.closed_loop.iono_file_test_k, default 4).
        double        iono_file_test_k{ 4.0 };
        /// Consecutive passing epochs before a released satellite's correction is applied again
        /// (@c network.closed_loop.iono_file_return_ep, default 4).
        int           iono_file_return_ep{ 4 };
        /// Elevation cut (degrees) at the network receiver a correction comes from
        /// (@c network.closed_loop.iono_file_min_elev_deg, default 30): links below it are not used, and the
        /// consumer's satellites without a correction keep a free ionosphere (the consumer keeps its own mask).
        double        iono_file_min_elev_deg{ 30.0 };
        /// Measure only (@c network.closed_loop.iono_file_measure_only, default false): the corrections, the rows'
        /// innovations and the per-satellite events are formed, counted and written to @c logs/iono_file_trace.csv,
        /// and nothing is applied (no pseudo-observation, no variance reset), so the consumer's solution equals the
        /// run without the file.
        bool          iono_file_measure_only{ false };
        /// Sigma tables per constellation (@c network.closed_loop.iono_file_sigma_m_by_system, default empty): a
        /// constellation letter ("G", "E", ...) and its own sigma per bin of @ref iono_file_sigma_elev_deg, metres; a
        /// constellation without one takes @ref iono_file_sigma_m.  Measured at the user (the untrimmed RMS of the held
        /// non-pivot closure, card IOF), the table of a day from the other four days.
        std::map<std::string, std::vector<double>> iono_file_sigma_m_by_system;
        /// Where a correction's sigma comes from (@c network.closed_loop.iono_file_sigma_form, default "table"):
        /// @c table (the tables @ref iono_file_sigma_m, measured on other days, card IOF) or @c epoch (formed from the
        /// network epoch itself, card IOS section 7, @c realtime/NetworkIonoSameEpoch.hpp: for @c plane, stations
        /// within 1 km merged into one site, a plane per satellite over six or more sites, the satellite's own
        /// prediction interval (residual scale, Student's t with n_sites - 3 degrees of freedom), a test at alpha
        /// 1e-3 and no correction for a user outside the hull of the sites; for @c pair, the receivers' difference
        /// pooled over 5 minutes).  The tables are not read in the @c epoch form; @c single
        /// has no measured form and is refused with it.
        std::string   iono_file_sigma_form{ "table" };
        /// The rows anchored to the user's pivot (@c network.closed_loop.iono_file_pivot_anchor, default false): each
        /// active satellite against the pivot through its frozen slant value, covariance sigma_s^2 I + sigma_p^2 11^T,
        /// after a cross-section screen of the pivot's correction (alpha 1e-3); a missing or failing pivot falls back to
        /// the rows against the highest active satellite for that epoch.  Without it the rows carry n - 2 of the n - 1
        /// differences and the common shift against the pivot is free (card GL5U2).  False: byte-identical.
        bool          iono_file_pivot_anchor{ false };
        /// The plane rows' error at the user as a state (@c network.closed_loop.iono_file_error_state, default false):
        /// each satellite's correction error is a first-order Gauss-Markov state (realtime/NetworkIonoRowError),
        /// born at the row's variance at the start of its pass (first row, return, change of the plane reference),
        /// propagated with phi = exp(-dt / tau) and q = sbar^2 (1 - phi^2) (sbar the pass's running RMS sigma), tau
        /// estimated in the run from the sites' plane residuals over the preceding hour; a row after a pass's first
        /// is withheld until the run has a tau.  The rows then carry the error states and a floor covariance.  Needs
        /// @ref iono_file_combine "plane" and @ref iono_file_sigma_form "epoch".  False: byte-identical (card IOG).
        bool          iono_file_error_state{ false };
        /// The local ionosphere term on the plane rows (@c network.closed_loop.iono_file_local, default false,
        /// realtime/NetworkIonoLocal.hpp): each valid plane correction is moved by the collocated residual of its
        /// sites, a' = a + c^T K^-1 e, with the exact error variance of that prediction under a covariance fitted in
        /// the run from the sites' plane residuals over the preceding window, scaled by an amplitude factor; the row's
        /// test is normal at alpha 1e-3.  Its edges (on, off by cause, sites in and out, and under
        /// @ref iono_file_error_state a pass restart at each switch) are counted.  Needs
        /// @ref iono_file_combine "plane" and @ref iono_file_sigma_form "epoch".  False: byte-identical.
        bool          iono_file_local{ false };
        /// local: the correlation shape, "gauss" (exp(-(d / L)^2), default) or "exp" (exp(-d / L)).
        std::string   iono_file_local_shape{ "gauss" };
        /// local: the nugget sn^2 over the window's mean squared site residual (default 0.20).
        double        iono_file_local_nugget_share{ 0.20 };
        /// local: the signal s_l^2 over the same (default 0.80).
        double        iono_file_local_signal_share{ 0.80 };
        /// local: the covariance window, the preceding this many seconds (default 3600).
        double        iono_file_local_window_s{ 3600.0 };
        /// local: the fit is refreshed every this many seconds (default 600).
        double        iono_file_local_refit_s{ 600.0 };
        /// local: amplitude term, the epoch's own plane scale over the window's mean (default true).
        bool          iono_file_local_amp_epoch{ true };
        /// local: amplitude term, the mean plane scale over the preceding this many seconds over the window's mean
        /// (default 0: off).
        double        iono_file_local_amp_recent_s{ 0.0 };
        /// local: amplitude floor; the factor is the largest of the terms enabled (default 0: none; 1 bounds the
        /// variance below by the window's level).
        double        iono_file_local_amp_min{ 0.0 };
        /// Where the consumer's network ionosphere comes from (@c network.closed_loop.iono_source, default "file",
        /// card NIW): @c file reads the four traces of the network run in @ref iono_file_logs; @c wire reads the same
        /// values from the product file the consumer replays (the @c K and @c L records of
        /// @c network.emit_link_iono), so @ref iono_file_logs is not needed.  Both fill one table, so the
        /// constraint, its sigma and its error state are the same code either way.
        std::string   iono_source{ "file" };
        /// The user's wet-delay seed from a network run's station wet delays (@c network.closed_loop.zwd_prior*;
        /// the fields and their defaults are in config/UserZwdPriorConfig.hpp, held apart so that a change to them
        /// recompiles only their readers).  Null when the closed_loop object is absent; mode "off" by default.
        std::shared_ptr<const UserZwdPriorConfig> zwd_prior;
        /// The user's cadence and its 1 s carry (@c network.closed_loop.cadence, @c network_interval_s,
        /// @c outage_after_s, @c carry.*; the fields and their defaults are in config/UserCarryConfig.hpp, held apart
        /// like @ref zwd_prior).  Null when the closed_loop object is absent; cadence "every_epoch" by default.
        std::shared_ptr<const UserCarryConfig> carry;
        /**
         * @brief Run the observe-mode integer search on the consumer's float
         *        (@c network.closed_loop.ar_observe, default false, byte-identical).
         *
         * Each epoch with an applied measurement update the consumer forms the
         * between-satellite single-difference ambiguities of its own state, searches them
         * for integers and records what the search finds.  It writes nothing back: no
         * state, covariance, hold, counter of the legacy resolver or pre-existing trace
         * column changes, whatever @ref ar_mode says, so an arm with it on and
         * @ref ar_mode 0 is the float consumer plus an instrument.
         * @c deriveClosedLoopConsumerConfig copies it and the two parameters below onto
         * the consumer engine's config (@c GnssConfig::arObserve).  It never reaches the
         * producer's solve or its resume fingerprint.  With
         * @c network.require_signal_integer_for_ar on, the search admits only ambiguities
         * whose phase bias is integer-grade on a chain wire (S line amb_datum 2) that
         * carries a @c cmp= component, and pairs them within equal components.  See
         * @c RealTimeEngine::observeIntegerSearch_ (RealTimeEngineArObserve.cpp) and
         * @c ArObserve.hpp.
         */
        bool          ar_observe{ false };
        /// Search of the observe mode (@c network.closed_loop.ar_search): @c "full"
        /// (default; one joint integer search over every single difference, the accepted
        /// fix conditions the position) or @c "decorrelated_partial" (fix in the
        /// decorrelated space and report the single-signal integers the fixed
        /// combinations determine).  Anything else is a load error.
        std::string   ar_search{ "full" };
        /// Conditional sigma (cycles) at or below which an integer counts as determined
        /// in the observe mode (@c network.closed_loop.ar_determined_sigma_cyc, default
        /// 0.05).  Read by the decorrelated search and by the wide-lane rows of both.
        double        ar_determined_sigma_cyc{ 0.05 };
        /// Write @c logs/closed_loop_ar_fixes.csv and @c logs/closed_loop_ar_epoch.csv
        /// (@c network.closed_loop.trace_ar_fixes, default false).  Armed without
        /// @ref ar_observe the loader warns and nothing is opened.
        bool          trace_ar_fixes{ false };
    };

    /// SD pre-reduce EWL constraint.  The between-satellite single-differenced
    /// extra-wide-lane MW statistic is folded as a pseudo-observation row into each
    /// station's own pre-reduce block, so it reaches the shared satellite phase and
    /// code bias columns directly instead of through a DD chord.  Most DD chords
    /// (80.7 %) are eq34 tree pins, and folding the EWL rows as chords
    /// (the retired @c mw_wl.ewl_fold_rows study shape) moved the soft-end eigenvalue of reduced_N_ss by only
    /// 0.6 % and mass_pb/span_pb not at all.  Folded before the reduction, the row
    /// composes exactly with the post-reduce DD fold of the invariant carry
    /// (@c DdPriorBlock in NormalEquations.hpp), unlike two post-reduce
    /// Woodbury folds over coupled local columns, which drop the cross term.
    ///
    /// The row must be between-satellite: the eq34 gauge is per (constellation,
    /// signal), so an undifferenced cross-signal bias difference is not estimable
    /// (the per-component constants c_b1 − c_b2 are free).  The between-satellite SD
    /// cancels them and leaves exactly the EWL integer lattice {lam_b1*m − lam_b2*n}.
    /// See docs/record/SPEC_sd_ewl_prereduce.md §2.
    ///
    /// Increment 1 folds float rows.  Increments 2a and 2b (@ref fix_enable below)
    /// decide and fold the integer; the zero-q hold (increment 2c) is not built.  The
    /// network producer is float-only by design, because a wrongly fixed integer
    /// corrupts the emitted product for every consumer.
    struct SdEwlConfig {
        bool   enable{ false };               ///< Master switch.  Off appends zero rows (byte-identical).
        int    min_arc_epochs{ 10 };          ///< Minimum lagged Welford count on both arcs of a row.
        double sigma_floor_m{ 0.05 };         ///< Per-arc sigma floor (m) applied to var_of_mean before the R assembly: arcZdMean's variance of the mean shrinks as 1/n, so a long quiet arc would otherwise dominate the shared border.
        double max_abs_z_m{ 0.0 };            ///< Reject a row whose |z_SD| exceeds this (m).  0 = disabled.  Guards against the cold-clock x_lin seed at station 1, which ill-conditions correction-frame rows.
        int    max_rows_per_station{ 0 };     ///< 0 = unlimited; else keep the lowest-variance rows first (drops counted).
        bool   trace{ false };                ///< Log-only per-row CSV (logs/network_sd_ewl.csv).  Does not change the solve.

        // --- Increments 2a and 2b: fix the EWL integer (docs/record/SPEC_sd_ewl_prereduce.md
        // §8, as amended by docs/record/SPEC_sd_ewl_prereduce.md §10).  Increment 2c (the
        // zero-q hold) is not built, by design: the decision is re-derived every epoch,
        // so there is no stiff cross-epoch carry that would need a slip response.
        /// Master switch for the integer path.  On: @ref networkSdEwlAr decides this
        /// epoch's SD EWL integers by Route B (between-station DD, which needs no
        /// a-priori satellite bias and so cannot inherit an error from one), and the
        /// row builder folds the fixed value, removing the local ambiguity degree of
        /// freedom instead of estimating it.  This is where increment 2 adds value: a
        /// float MW row adds no new rank (measured: +0.51 % of ev1 at a realistic
        /// sigma), because integrality is the only content the normal equations do
        /// not already hold.  Off: no integer is decided and every row takes the
        /// increment-1 float path (byte-identical).  Requires @ref enable.
        bool   fix_enable{ false };
        /// Minimum rounding success probability (FFR, not ADOP, per the standing AR
        /// criterion) for a DD integer to be usable: @f$\mathrm{erf}(0.5/(\sigma\sqrt2))@f$
        /// with sigma the DD's own formed sigma in cycles.  0.999 is decisive on the
        /// EWL lanes at lambda 5.861 / 9.768 m and still rejects a 2-sample arc.
        double fix_min_ffr{ 0.999 };
        /// Reject a DD whose |fractional residue| exceeds this (cycles).  0.15 mirrors
        /// the MW detector's own confident-integer-jump gate, and the measured EWL DD
        /// fractional spread is 0.019-0.029 cyc (circR 0.96-0.98), so the gate is loose
        /// by design: it screens gross mis-pairings, not noise.
        double fix_max_frac_cyc{ 0.15 };
        /// Per-sample MW noise scale (m) (amendment A1).  One knob serves two
        /// quantities that both derive from the per-sample noise:
        ///  * Decision: the per-arc variance of the mean is floored at
        ///    @f$\sigma^2/n@f$, because @c arcZdMean serves a variance that shrinks as
        ///    1/n and measured 13-60x optimistic against the rows' own residual spread
        ///    (median 1.02 m); an optimistic sigma inflates FFR and admits wrong fixes.
        ///  * Fixed row: the row sigma is floored at this value flat (per sample, not
        ///    per mean).  @c arcZdMean is arc-cumulative, so consecutive-epoch rows
        ///    share n-1 of n samples (rho ~ 1 - 1/2n); refolding a variance of the mean
        ///    as white every epoch over-claims information as sqrt(k), and the
        ///    over-claim grows as the fixed-row residuals drop to code-noise scale.
        ///    Folding the current mean at per-sample weight adds about one sample of
        ///    information per epoch instead: asymptotically consistent, with no
        ///    detector change.  1.0 m is the point the increment-1 ladder measured as
        ///    consistent with the residuals.
        double fix_sigma_floor_m{ 1.0 };
    };

    /**
     * @brief Slip-QC hardening knobs (docs/record/SPEC_slip_qc_hardening.md).
     *
     * Three independent mechanisms, each off by default, that qualify existing slip
     * decisions.  They never drop a station, satellite or observation (project
     * rule 5), and every gate derives from the observable stream itself, never
     * from the stochastic model (rule 4).  All keys live under
     * @c network.cycle_slip.*, beside the detector arms they harden.
     *
     *  - The IF-TD reference-satellite slip gate (@c if_phase_td_ref_*)
     *    becomes scale-aware, coherence-discriminated, widened on thin families
     *    and persistence-capped.  See IfPhaseSlipDetector::RefGateParams.
     *  - LLI corroboration (@c mw_lli_*): at a station whose LLI behaviour
     *    is demonstrably not credible, an LLI assertion must be corroborated by an
     *    empirical MW/GF step; elsewhere LLI stays decisive.
     *  - Gap instrumentation (@c gap_instrument), counters only: arcs that
     *    resume across a tracking break with a shifted raw level, and whether they
     *    re-entered with bridged carry state.
     *
     * With all three masters off, the producer is byte-identical.
     */
    struct SlipQcConfig {
        /// What the pooled IF-TD slip test takes out of its values
        /// (@c network.cycle_slip.if_phase_td_sat_centre; see @ref if_phase_td_sat_centre).
        enum class IfTdCentre {
            None,                 ///< (default, @c false) one network median per signal pair.
            StationAndSatellite,  ///< @c true: the station's and the satellite's part of the station x satellite fit.
            Satellite             ///< @c "satellite": the satellite's part only, with its reference satellite's put back.
        };
        // --- Hardened IF-TD reference-satellite gate --------------
        bool   ref_gate{ false };            ///< Master arm (network.cycle_slip.if_phase_td_ref_gate).
        /// Run the reference arm on the additional gradient chains of
        /// `if_phase_td_pairs = all` as well
        /// (`network.cycle_slip.if_phase_td_ref_arm_all`) (REF-FAN,
        /// SPEC_event_harness §22.6).  Without it the arm runs on the first chain
        /// only (§14.10.4).  A slip on an additional chain's reference, whose own
        /// double difference is identically 0 by construction, is then never
        /// attributed; it spreads across every other satellite of that chain as
        /// false IF-TD refloats and can re-realize the network-wide phase-bias
        /// datum.  On: a reference the chain elected itself is tested on that chain
        /// through the empirical gate with the chain's own dispersion state; an
        /// adopted one inherits the first chain's verdict.  Requires
        /// `if_phase_td_pairs = all` and @ref GnssProcessor::SlipQcConfig::ref_gate "ref_gate": the legacy candidate
        /// condition |median| > 0.5·λ_IF is met by noise on the wide combinations
        /// and must not gate one again (§14.10.3).  Otherwise the loader warns and
        /// disarms the knob, and the detector refuses it a second time.  Default
        /// false (byte-identical).
        bool   ref_arm_all{ false };
        double ref_k{ 6.0 };                 ///< Empirical multiplier on the effective DD-dispersion scale.
        int    ref_min_n{ 4 };               ///< Minimum non-reference DDs before the median is trusted.
        double ref_thin_widen{ 3.0 };        ///< Physical-floor multiplier below @ref ref_min_n.
        double ref_coherence{ 0.5 };         ///< Max MAD(non-ref DDs)/|median| for a common step (separates a step from drift).
        /// Consecutive fires on one reference before escalating to re-selection.
        /// Default 1, the literal reading of spec R2 ("a genuine ref slip fires
        /// once"): a real one-epoch common step never fires twice in a row, so the
        /// cap costs it nothing, while a persistent drift is escalated on its second
        /// epoch instead of its third.  On the audit config, 2 left a drift family
        /// re-qualifying in fire-fire-escalate cycles; 1 halves that.
        int    ref_max_consecutive{ 1 };
        double ref_ewma_alpha{ 0.15 };       ///< EWMA weight for the dispersion scale.
        double ref_shrink_kappa{ 20.0 };     ///< Empirical-Bayes shrinkage constant (samples).
        double ref_floor_frac{ 0.5 };        ///< Physical floor in units of λ_IF (0.5 = the legacy fixed gate).
        /// Abstain while the empirical scale holds fewer than @ref ref_shrink_kappa
        /// samples (network.cycle_slip.if_phase_td_ref_warmup_abstain).  Without it
        /// the cold prior makes the hardened gate revert to the legacy fixed bar for
        /// its first few epochs, where every fire is only `diagnostic`: carry_warm is
        /// false and a cold detection cannot act.  §6.14.6 item 1.
        bool   ref_warmup_abstain{ false };
        /// Elevation-normalize the empirical scale and rebuild the bar as the sigma of
        /// the median (network.cycle_slip.if_phase_td_ref_elev_norm): the EWMA stores
        /// disp·⟨sin el⟩ and the test forms hypot(s_z/sin(el_ref), 1.2533·s_raw/√n).
        /// The flat k·s_eff form ignores both el_ref and n, and its state outlives the
        /// reference satellite it describes.  §6.14.6 item 2.
        bool   ref_elev_norm{ false };
        double ref_elev_clamp_deg{ 5.0 };    ///< Elevation clamp for @ref ref_elev_norm (matches the pool arm's).

        // --- LLI corroboration in the MW drain --------------------
        bool   lli_corroborate{ false };     ///< Master arm (network.cycle_slip.mw_lli_corroborate).
        double lli_chatter_frac_hi{ 0.6 };   ///< LLI-set-fraction EWMA above which a station is demoted to corroboration-required.
        double lli_chatter_frac_lo{ 0.3 };   ///< …and below which it is promoted back (hysteresis band).
        int    lli_min_epochs{ 1 };          ///< EWMA history before the two-state verdict may move.
        double lli_ewma_alpha{ 0.4 };        ///< EWMA weight of the current epoch's LLI-set fraction.
        double lli_k_mw{ 5.0 };              ///< MW corroboration gate = max(k·scale, floor_cyc·λ_WL).
        double lli_k_gf{ 5.0 };              ///< GF corroboration gate = max(k·scale, floor_m).
        double lli_mw_floor_cyc{ 0.5 };      ///< Physical MW floor in wide-lane cycles (the audit's support test).
        double lli_gf_floor_m{ 0.04 };       ///< Physical GF floor in metres (the audit's support test).
        double lli_step_alpha{ 0.15 };       ///< EWMA weight for the per-station raw-step scales.

        // --- Gap-coincident slip instrumentation ------------------
        bool   gap_instrument{ false };      ///< Master arm (network.cycle_slip.gap_instrument).  Counters and trace rows only.

        // --- Gap re-entry response: mark a slipped re-entry at the re-entry ---
        /**
         * @brief Master arm (@c network.cycle_slip.gap_reentry_relevel) for the gap
         *        re-entry slip response (docs/record/SPEC_slip_qc_hardening.md §G3/W1, the
         *        follow-up that the earlier decision rule called for).
         *
         * Solve-affecting, unlike @c gap_instrument: it marks ambiguities slipped,
         * which frees the zero-q phase-leveling level for one epoch.  Default off
         * (byte-identical).
         *
         * An arc that reappears within @c network.phase_leveling_max_gap_s has no
         * detector covering its return epoch (MW needs an immediately adjacent
         * predecessor, IF-TD needs three consecutive epochs, and project rules bar
         * the GF integer path at 30 s).  Its pre-gap leveling carry is therefore
         * re-folded at converged weight across a break that, according to the raw
         * MW/GF level or the receiver's own LLI, it did not survive, and the
         * station's other states (ZWD among them) absorb the tension.  Standing
         * invariant #1.
         *
         * Arms the arc-resumption collection by itself (it does not require
         * @ref gap_instrument) and interlocks with @c cycle_slip.relevel_free_epoch
         * on the leveling vehicle: without that latch, the PASS-B pre-pass consumes
         * the pending-reseed mark before the inject reads it, so the loader warns
         * and the drain counts the arcs it would have freed instead of doing
         * nothing unnoticed.
         */
        bool   gap_reentry{ false };
        /// Sub-gate (@c network.cycle_slip.gap_reentry_relevel_lli, default on): a
        /// RINEX LLI assertion on either band of the primary pair at the return epoch
        /// counts as slipped even when the raw level did not clear the empirical
        /// gate.  LLI is the receiver's own loss-of-lock verdict and the only
        /// evidence an unmeasurable re-entry can carry; the measured field case
        /// asserted it on both bands.
        bool   gap_reentry_lli{ true };
        /// Sub-gate (@c network.cycle_slip.gap_reentry_relevel_unmeasurable,
        /// default off): treat a re-entry with no pre-gap dual-band level and no
        /// LLI as slipped.  Off by default because absence of evidence is not
        /// evidence of a slip; on, it is the conservative-reset posture (the
        /// unmeasurable bridged population measured 24 arcs, against 88 shifted).
        bool   gap_reentry_unmeasurable{ false };

        // --- Re-entry keyed on the signal -----------------------
        /**
         * @brief Per-signal rider (@c network.cycle_slip.gap_reentry_per_signal) of
         *        @ref gap_reentry (docs/record/refound/GRS_gap_reentry_per_signal_2026-09-20.md).
         *
         * The row-level response reacts to a raw row that went absent, and the row
         * is rebuilt each epoch from whichever phase signals have a matching code.
         * A receiver that loses lock on the semi-codeless L1/L2 phases while a civil
         * signal keeps tracking therefore keeps its row, returns with an adjacent
         * predecessor and never counts as a re-entry: no detector covers the return
         * epoch, and the returning phases' carried ambiguities fold across the
         * break.  @c raw_observed carries band 5 even on a dual-frequency run, so
         * this blind spot is not confined to the triple posture.
         *
         * Solve-affecting; default off (byte-identical).  Armed without
         * @ref gap_reentry, the loader warns and this tier stays inert: it
         * de-duplicates against the row-level resumption list, which is not
         * collected then, so the two tiers could count one break twice.
         */
        bool   gap_reentry_per_signal{ false };
        /// Sub-gate (@c network.cycle_slip.gap_reentry_per_signal_unmeasurable,
        /// default on): free a per-signal re-entry that has no usable partner to
        /// difference the level against.  The default is the opposite of
        /// @ref gap_reentry_unmeasurable on purpose: a partial dropout with no
        /// witness is the measured failure case, and unlike after a whole-satellite
        /// gap, the carry of a satellite that never left is certain to be folded.
        bool   gap_reentry_per_signal_unmeasurable{ true };
        /**
         * @brief Co-resumed share (@c network.cycle_slip.gap_reentry_coresumed_share)
         *        of the per-signal tier @ref gap_reentry_per_signal.
         *
         * The per-signal tier judges each returning signal on its own, by its
         * geometry-free level against a partner that tracked through the gap.  That
         * test is blind to a step common to the candidate and its partner.  Measured
         * case (field, three-band GPS, MAJU00MHL G08 at TOW 260040): L1C and L2W
         * dropped for one or two epochs while L5Q tracked through; at the return
         * L1C and L5Q stepped together by about 7.5 m in code and phase (a channel
         * delay change at re-acquisition), so L1C read clean against L5Q (d_gf
         * 0.026 m) and its carry was bridged, while L2W read shifted (d_gf 11.98 m)
         * and was freed.  The bridged L1C carry then held the pre-gap level against
         * the step, and the station's receiver code states moved 7 to 13 m in one
         * epoch.
         *
         * Armed, the signals of one (station, satellite) that resumed from a gap at
         * the same epoch are treated as one re-acquisition: when any of them has a
         * verdict (shifted; LLI under @ref gap_reentry_lli; unmeasurable under
         * @ref gap_reentry_per_signal_unmeasurable), every other co-resumed signal
         * of that (station, satellite) is freed through the same response, with the
         * cause `shared` and the triggering signal named in its event.  A signal
         * that tracked through the gap is not co-resumed and is never freed by the
         * share; a co-resumed group with no verdict is bridged as without the knob.
         * Under @c network.ledger_reentry a shared verdict is a verdict on that
         * ledger arc.  A signal an earlier drain of the same epoch already freed (the
         * MW drain, for instance) is not freed a second time.
         *
         * Scope, wider than the measured mechanism: the trigger may be any signal of
         * the per-signal resumption list, which holds every phase with a matching
         * code whether the station models it or not (an L5Q or L2L return on an
         * L1/L2 posture can free a co-resumed modelled L1C), and an LLI or
         * unmeasurable verdict triggers like a level shift, while the measured case
         * was a shifted trigger.  The run end splits the shared frees by the
         * trigger's primary cause and counts the lines of sight whose trigger had no
         * leveling carry, so a field arm can see which part of this scope acted.
         *
         * Solve-affecting; default off (byte-identical).  A rider of
         * @ref gap_reentry_per_signal, which is itself a rider of @c gap_reentry:
         * armed without either, the loader warns and the share stays inert.
         */
        bool   gap_reentry_coresumed_share{ false };

        // --- The tracker's signal per band, keyed on the model --
        /**
         * @brief Arm (@c network.cycle_slip.tracker_modeled_first) for the
         *        arc-level tracker's per-band signal choice
         *        (docs/record/refound/GRK_gap_reentry_key_mismatch_2026-09-22.md).
         *
         * Unarmed, the arc-level tracker builds its primary pair from
         * @c raw_observed as the lexically lowest phase per band that has a
         * matching code, so a station reporting L1C and L1W tracks band 1 as L1C.
         * The station's carried ambiguity is keyed on its canonical band-1 signal,
         * which under @c processing.canonical_signal_rule = priority is L1W at the
         * stations that report both.  The gap re-entry response then looks the
         * carry up under the tracker's key, finds nothing, counts @c no_carry and
         * returns, and the stale band-1 level folds across the break.
         *
         * Armed, the tracker prefers on each band the phase signal the station
         * latched for that band (@c PppModel::latchedCanonicalPhaseOnBandDigit),
         * and falls back to the lexically lowest raw phase with a matching code
         * only where the latch names none or the latched phase is not reported
         * this epoch (band 5 on a dual posture).  The tracker, the carry and the
         * response then agree by construction.
         *
         * The tracker reads the latch rather than the epoch's admitted row set
         * because the admission and readmit machinery can withhold a returning
         * arc's phase from the admitted set for its first epochs, and the re-entry
         * epoch is the one the tracker has to name correctly.
         *
         * Solve-affecting through the detections and the response it enables;
         * default off, so an unarmed run is byte-identical.  Not fingerprinted: the
         * choice is forward-only and no carried quantity changes meaning across a
         * flip.  The per-signal tier of the gap re-entry response is unaffected (it keys on the
         * signal itself).
         */
        bool   tracker_modeled_first{ false };

        // --- Arc-scoped geometry-free jump trigger ---------------
        /**
         * @brief Master arm (@c network.cycle_slip.gf_arc_jump) for the arc-scoped GF
         *        jump trigger (include/network/slip/GfArcJump.hpp; slip-ladder
         *        defect 1).
         *
         * A pre-solve slip test per (station, satellite) dual-frequency arc on the
         * raw geometry-free phase: r = d(t) - d(last clean step), with d the one-epoch
         * GF step, flagged when |r| exceeds max(@ref gf_arc_jump_m,
         * @ref gf_arc_jump_k times the arc's robust scale).  It is the one pre-fit
         * witness of the slips MW and the IF-phase TD both miss: the equal count
         * (1,1), the 60/77 family ((4,5) and its kin), and a slip repeated in the
         * epoch after an IF-TD flag.  A flag frees the pair's two bands as the IF-TD
         * pair refloat does, under the cause bit
         * @c RelevelEpochState::kCauseGfJump.
         *
         * Solve-affecting; default off (byte-identical).  Not fingerprinted: a
         * forward-only slip response, like relevel_free_epoch, whose per-arc state is
         * never serialized.  The free epoch needs @c relevel_free_epoch on the
         * leveling vehicle (the loader warns otherwise).
         */
        bool   gf_arc_jump{ false };
        /// Physical floor on |r| in metres (@c network.cycle_slip.gf_arc_jump_m).
        /// 0.04 sits below the (1,1) GF step, 0.0539 m, and above the largest clean
        /// |r| of the sim control, 0.0343 m (115 901 samples).
        double gf_arc_jump_m{ 0.04 };
        /// Multiplier on the arc's robust scale, 1.4826 times the MAD of its recent
        /// clean r (@c network.cycle_slip.gf_arc_jump_k).  0 (the default) turns the
        /// scale term off, so the bar is the floor alone.
        double gf_arc_jump_k{ 0.0 };
        /// Clean r values kept per arc for the scale
        /// (@c network.cycle_slip.gf_arc_jump_window; 20 epochs = 10 min at 30 s).
        int    gf_arc_jump_window{ 20 };
        /// Clean values an arc must hold before the scale term applies
        /// (@c network.cycle_slip.gf_arc_jump_min_count); clamped to the window.
        int    gf_arc_jump_min_count{ 10 };
        /// The witness rule of the GF jump trigger (@c network.cycle_slip.gf_arc_jump_witness_k;
        /// card GFB).  0 (the default): off, byte-identical.  k > 0: a flag whose |r| is at
        /// most k times the station's ionospheric scale at that epoch (the median over the
        /// station's tested arcs of 1.4826 times the MAD of each arc's last 20 GF steps) is
        /// kept only with a second witness on that line of sight at that epoch: an IF-TD
        /// deviation above half its threshold, a loss-of-lock flag on either band, or the
        /// Melbourne-Wubbena combination more than half a wide-lane cycle from the median of
        /// its last 10 epochs.  An unwitnessed flag frees nothing and is written as its own
        /// event (@c gf_jump_unwitnessed).  In [0, 100]; read only with @ref gf_arc_jump.
        double gf_arc_jump_witness_k{ 0.0 };
        /// The joint form of the GF jump trigger (@c network.cycle_slip.gf_arc_jump_joint_bar; card GFI).
        /// 0 (the default): off, byte-identical.  A bar > 0 on the log-likelihood ratio between "a slip
        /// (n1, n2)" and "no slip" over the geometry-free step in the station's disturbance scale, the
        /// wide-lane step in the arc's scale and the IF-TD centred sample in its own scale decides every
        /// flag in place of the floor and the multiplier.  The bar is the (1 - alpha) quantile of the
        /// statistic on clean data at a stated false-trip rate alpha (34.8: alpha = 1e-3 on day 144 of
        /// 2026, card GFI).  Read only with @ref gf_arc_jump.
        double gf_arc_jump_joint_bar{ 0.0 };
        /// The hybrid form of the GF jump trigger (@c network.cycle_slip.gf_arc_jump_hybrid_m; card GFI2).
        /// 0 (the default): off, byte-identical.  m > 0: every flag is decided by the joint statistic's
        /// p-value at alpha 1e-3, each term in the line of sight's own variance (the mean square of its
        /// last m unflagged values: Student t with m degrees of freedom) once it holds m values, and before
        /// that in the station's same-epoch cross-section (leave-one-out median and MAD, Student t fitted on
        /// the network's pool); the bar @ref gf_arc_jump_joint_bar, the floor and the multiplier are not
        /// read.  In [0, 1000]; read only with @ref gf_arc_jump.
        int gf_arc_jump_hybrid_m{ 0 };
        /// The hybrid form's ionosphere-free term does not believe an own scale that the station's other lines of sight call
        /// impossible (@c network.cycle_slip.gf_arc_jump_own_scale_check; network/slip/GfArcJump.hpp, "The hybrid form").
        /// The value is the remainder of a fit by medians, which leaves the middle line of sight nothing; m nothings in a row
        /// make a scale of micrometres, and the next ordinary step frees a healthy arc, about one a network in six hours.
        /// False (the default): byte-identical.  Read only with @ref gf_arc_jump_hybrid_m.  Changes the solve through the
        /// flags; not fingerprinted.
        bool gf_arc_jump_own_scale_check{ false };
        /// The three-carrier slip test (@c network.cycle_slip.three_carrier_m; card L5T,
        /// network/slip/ThreeCarrier.hpp).  0 (the default): off, byte-identical.  m > 0: on GPS arcs with code and
        /// phase on bands 1, 2 and 5, the one-epoch step of IF(L1,L2) - IF(L1,L5) (free of geometry and of the
        /// first-order ionosphere) is tested at alpha 1e-3 against the station's leave-one-out centre, in the arc's
        /// own variance over its last m unflagged values (Student t, m degrees of freedom) and, before it holds them,
        /// in the station's same-epoch cross-section (Student t fitted on the network's pool).  Its response refloats
        /// the bands the identification table names (L5 alone, or L1, L2 and L5).  m = 4 is the value derived on 2026
        /// day 144 (the smallest m detecting a one-cycle L1 slip at power 0.8 with the spike rate at alpha).
        /// In [0, 1000].
        int three_carrier_m{ 0 };

        // --- IF-TD post-flag re-seed ------------------------------
        /**
         * @brief Arm (@c network.cycle_slip.if_phase_td_reseed_on_flag) for keeping
         *        a flagged satellite's IF-TD gradient instead of restarting its chain
         *        (slip-ladder defect 2).
         *
         * Unarmed, a pooled IF-TD flag erases the satellite's stored gradient
         * (IfPhaseSlipDetector::resetSatellite), so the epoch after the flag has no
         * double difference for it, and a second slip in that epoch passes every
         * pre-fit tier (rung S7, repetition 2).  Armed, the driver calls
         * IfPhaseSlipDetector::reseedSatellite instead: the flag epoch's own
         * gradient, which already contains the step, is the next epoch's origin, so
         * that epoch is evaluated like any other.  Response, band scope and event
         * rows of a flag are unchanged; a flag in the post-flag epoch carries the
         * detail token @c post_flag.
         *
         * Solve-affecting only through what the restored evaluation flags; default
         * off (byte-identical).  Not fingerprinted: the detector's gradient chains
         * are never serialized.  Inert without @c network.cycle_slip.if_phase_td.
         */
        bool   if_phase_td_reseed_on_flag{ false };

        // --- The wet delay in the IF-TD values ------------------------------
        /**
         * @brief Arm (@c network.cycle_slip.if_phase_td_wet_delay) for taking the change of the station's slant wet delay
         *        out of the IF-TD values (IfPhaseSlipDetector::setWetDelay).
         *
         * The modelled phases hold no wet delay.  Between two epochs 30 s apart its change is some millimetres at low
         * elevation; over an hour without data it is decimetres, so arcs that did not slip pass their bars, and route D of
         * the earthquake response reads a westward displacement common to all stations.  Armed, the zenith wet delay the
         * network carries for the station (net::StationState::zwd) times the change of the mapping function is taken out
         * of every value that spans missed epochs, route D's reading over a stop included; between neighbouring epochs
         * nothing changes.  What is not known of it goes into the value's bar, and a value not known better than its own
         * size stays in.  A station whose carried value was pruned in an absence is
         * corrected with the last one; one that never had any is as before.
         *
         * Solve-affecting through the flags and through what reads the values (the satellites' steps, the stations' moves);
         * default off (byte-identical).  Not fingerprinted: the detector's gradient chains are never serialized.  Inert
         * without @c network.cycle_slip.if_phase_td or without @c network.carry_zwd.
         */
        bool   if_phase_td_wet_delay{ false };

        // --- IF-TD satellite clock event ---------------------------
        /**
         * @brief Arm (@c network.cycle_slip.if_phase_td_sat_clock_event) for reading a
         *        coherent satellite-wide IF-TD flag set as a satellite clock step
         *        instead of a cycle slip at every station.
         *
         * A satellite clock step enters the between-epoch IF phase difference of the
         * satellite at every station that does not take it as the chain's reference,
         * with one magnitude everywhere; a cycle slip is station-local and its IF
         * magnitude depends on the integers on each band.  Per (signal pair kind,
         * satellite), the pooled flags are a clock event when at least
         * @ref if_phase_td_sat_clock_min_stations stations flag, at least
         * @ref if_phase_td_sat_clock_min_fraction of the stations that track the
         * satellite flag, and the flagged residuals agree: 1.4826 times their median
         * absolute deviation is at most @ref if_phase_td_sat_clock_coherence times the
         * absolute median.  A flagged sample of an event satellite that lies within its
         * own threshold of the common step keeps its arc (no detector reset, no
         * refloat, no bridge pend); a sample beyond it is a slip as well and takes the
         * ordinary path.  The reference gate's reset of an event satellite keeps its
         * arcs too.  The event satellites and their steps are an epoch event read by
         * the clock anchor guard, which decouples an anchored event satellite in the
         * same epoch.
         *
         * The rule only removes flags; it never adds one.  Solve-affecting; default
         * off (no classification runs and every branch is the pre-knob one).  Not
         * fingerprinted: it acts only on an event.  Inert without
         * @c network.cycle_slip.if_phase_td.
         */
        bool   if_phase_td_sat_clock_event{ false };
        /// Fewest stations that must flag one satellite for a clock event
        /// (@c network.cycle_slip.if_phase_td_sat_clock_min_stations; at least 2).
        int    if_phase_td_sat_clock_min_stations{ 4 };
        /// Smallest fraction of the stations tracking the satellite that must flag it
        /// for a clock event (@c network.cycle_slip.if_phase_td_sat_clock_min_fraction;
        /// in (0, 1]).
        double if_phase_td_sat_clock_min_fraction{ 0.75 };
        /// Largest ratio of the flagged residuals' robust spread to the absolute
        /// median step for a clock event
        /// (@c network.cycle_slip.if_phase_td_sat_clock_coherence; positive).
        double if_phase_td_sat_clock_coherence{ 0.25 };

        // --- IF-TD two-way centring (satellite-common increment removed) ---------
        /**
         * @brief Arm (@c network.cycle_slip.if_phase_td_sat_centre) for centring the pooled
         *        IF-TD test on each station's and each satellite's common between-epoch change
         *        instead of on one network median per signal pair.
         *
         * The between-epoch IF phase double difference of satellite s at station i carries
         * the increment of the a priori clock error of s and of the station's reference
         * satellite: dd_i(s) = de_s - de_ref(i) + slip + noise.  With a precise a priori
         * clock (the COD product) both increments are about a millimetre; with the broadcast
         * clock (@c network.apriori_source @c sp3_brdc_clock) they are the broadcast
         * polynomial's misfit to the real clock, a few centimetres at times, and one network
         * median cannot remove them: every station that sees the satellite then flags it, and
         * the reference gate fires at every station whose reference moved.  Armed, each signal
         * pair's samples are median-polished as a station x satellite table (Tukey, reference
         * samples excluded; a satellite's column is fitted only with at least
         * @ref if_phase_td_sat_centre_min_stations non-reference samples), and the pooled
         * test thresholds the residual dd - overall - row - column.  A reference-gate reset is
         * re-tested with the reference satellite's own column: kept when the station's step
         * less the clock part (median of the station's columns minus the reference's column)
         * is within the gate's physical floor, refloated otherwise.  The common-band scope's
         * flag preview centres the same way.
         *
         * The value above is @c true.  It takes the station's part out as well, and with it a slip
         * of the station's reference satellite that the reference gate did not catch.  The value
         * @c "satellite" does not: a value loses its satellite's part and gets its
         * reference satellite's part back, so what remains is the station's.  It reads the
         * satellites with 5 or more stations and the ones that are only ever a reference
         * (network/slip/SatelliteStep.hpp), and re-tests a reset the same way.
         *
         * Solve-affecting (it decides which arcs refloat); default off (every branch is the
         * pre-knob one, byte-identical).  Not fingerprinted: no carried state changes meaning.
         * Inert without @c network.cycle_slip.if_phase_td.
         */
        IfTdCentre if_phase_td_sat_centre{ IfTdCentre::None };
        /// Fewest non-reference samples a satellite needs for its column to be fitted
        /// (@c network.cycle_slip.if_phase_td_sat_centre_min_stations; at least 3).  A thinner
        /// satellite keeps the station centring only.  Read by the value @c true; the value
        /// @c "satellite" uses 5.
        int    if_phase_td_sat_centre_min_stations{ 4 };

        // --- Oracle slip response, simulation only (the level-preserving ceiling) ---
        /**
         * @brief Master arm (@c network.cycle_slip.oracle_relevel) for the
         *        truth-fed oracle slip response (include/network/slip/SlipOracle.hpp).
         *
         * When a detector actuates a refloat on a carried arc, the oracle looks up
         * the true integer jump(s) in the fixture's `truth_slips.csv` and shifts the
         * carried level by exactly the sum d*lambda instead of freeing the arc.
         * This measures the ceiling of a level-preserving re-level before an
         * engineering build (EWL / WL-MW integer estimation) is attempted.  The
         * truth-graded census showed that the standard response injects about 2.5×
         * the bed's ambient DD error, takes about 20 min to walk back, and feeds the
         * metre-class ZWD plateau.
         *
         * Solve-affecting; default off (byte-identical).  Simulation only, and inert
         * on field data by construction: without a readable @ref oracle_truth_root
         * the loader fails with an error, and setup fails on any roster station
         * missing its truth file.  A diagnostic: not for promotion and never in a
         * golden config.
         *
         * Interlocks: requires @c network.phase_leveling (the carry vehicle it acts
         * on is @c LocalCarry::value_abs), and is disabled under
         * @c network.carry_invariant (that vehicle has no LocalCarry).
         */
        bool        oracle_relevel{ false };
        /// Fixture root (@c network.cycle_slip.oracle_truth_root): the directory
        /// holding `<STATION>/truth_slips.csv` for every roster station, e.g. the
        /// `simnet60_campaign_wu93` fixture directory.  A hard error when
        /// @ref oracle_relevel is on and the directory does not exist; that error is
        /// what keeps the oracle inert on field data.
        std::string oracle_truth_root{};
        /// Simulation only: the chain-frame target file of the oracle pin
        /// (@c network.cycle_slip.oracle_pin_frame_file, default empty).  When it names a file, every armed
        /// @c oracle_pin event holds every link the file lists that the chain does not pin at lambda times its
        /// integer in the chain's frame (columns station, sat, signal, frame_int, role), and checks every listed
        /// link the chain pins at that integer, in place of the anchor-frame fit; empty keeps the fit.  The loader
        /// refuses it without an armed @c oracle_pin event or when the file does not exist.
        std::string oracle_pin_frame_file{};
        /// 1-sigma (cycles) of a deterministic zero-mean Gaussian added to each
        /// applied sum d (@c network.cycle_slip.oracle_noise_cyc, default 0 = the
        /// exact ceiling).  Seeded from (station, satellite, signal, epoch), so a
        /// re-run reproduces every draw.  This is the knob of a precision ladder:
        /// how good the integer estimate has to be.
        double      oracle_noise_cyc{ 0.0 };
        /// Action when a detector fires on a carried arc with no truth slip in the
        /// window (@c network.cycle_slip.oracle_false_alarm): `"keep"` (default)
        /// leaves the carry untouched, which is the ceiling (an oracle knows the fire
        /// was a false alarm); `"free"` falls through to the standard response, so
        /// the arm measures the repair alone and keeps the false-alarm cost.  Any
        /// other value is a loader error.
        std::string oracle_false_alarm{ "keep" };
        /// Action when a detector fires on a carried arc and truth does place a slip
        /// in the window (@c network.cycle_slip.oracle_true_slip): `"repair"`
        /// (default) is the ceiling, shifting the carried level by the true sum
        /// d*lambda; `"free"` declines the arc, so the caller runs the ordinary
        /// free/re-level response for it.
        ///
        /// `"free"` isolates the false-alarm cost.  Paired with
        /// @ref oracle_false_alarm `"keep"`, the only difference from the base arm is
        /// that actuations with no truth slip in the window keep their level, while
        /// every real slip still takes the standard response.  The arm thus shows
        /// whether the detector's false alarms are a material injection source or
        /// whether the true-slip re-level accounts for the whole effect, without
        /// confounding the two.  Any other value is a loader error.
        ///
        /// `"free"` makes @c applied 0 by construction, so under that policy the
        /// run-end armed-and-inert check reads @c fa_kept instead.  `"free"` together
        /// with @ref oracle_false_alarm `"free"` is a pure no-op arm (both halves
        /// decline); the loader warns about it rather than refusing it, because it
        /// is a legitimate byte-identity control.
        std::string oracle_true_slip{ "repair" };
        /**
         * @brief Detector-latency window in seconds
         *        (@c network.cycle_slip.oracle_window_s, default 90 = three 30 s
         *        epochs, the latency the truth census counts as detected).
         *
         * The oracle's truth-slip window is
         * `(max(last_applied_s, carry.birth_s, now_s − oracle_window_s), now_s]`.
         * This term makes a late detection repairable: a detector normally fires
         * 1–3 epochs after the slip, and the intervening solves do not re-set a
         * zero-q carried level (the stiff prior barely moves), so the jump is still
         * unabsorbed even though @c LocalCarry::last_seen_s has advanced past it.
         * Bounding the window at the latency, rather than at the carry's last
         * stash, separates a late detection from a real false alarm.  Without it,
         * the census labels most of the normal population as false alarms, and the
         * ceiling it reports is a strongly biased lower bound.
         *
         * Clamped to >= 0 by the loader.  0 is a degenerate setting, not "same
         * epoch only": the lower bound is exclusive, so a window of 0 collapses to
         * `(now_s, now_s]` and admits nothing.  Every actuation then reports a false
         * alarm, and the run-end line issues its armed-and-inert warning.  A
         * same-epoch-only arm needs a value in (0, one epoch]; the default 90 s
         * admits the three 30 s stamps `now`, `now − 30` and `now − 60`.
         */
        double      oracle_window_s{ 90.0 };
    };

    /**
     * @brief Flicker / gap signal-integrity knobs
     *        (docs/record/SPEC_flicker_gap_integrity.md).
     *
     * ## Rationale
     *
     * Across any loss of lock the slip magnitude is unbounded and cannot be known:
     * the phase counter is arbitrary at re-acquisition, and a proportional L1/L2
     * counter reset is invisible to both the geometry-free and the Melbourne-Wübbena
     * combinations.  Recovery is safe only if every path treats a re-entry as fresh
     * and anchored to code, and if the first epochs after recovery, where no
     * time-difference detector can operate at all, never carry full phase weight.
     * That blind window is structural, not a tuning problem: MW needs Welford
     * history, IF-TD needs three consecutive epochs, LLI is at the receiver's
     * discretion, and project rules bar GF at 30 s.
     *
     * Measured case, G21 at a JAVAD TRE_3 DELTA station within ten minutes of raw
     * RINEX: a mid-arc GF step with no receiver flag; L2W missing for one epoch; a
     * re-entry with LLI=1 on both bands; then a further unflagged step.  Both
     * unflagged slips fell where MW and IF-TD were structurally blind (arc 0-1
     * epochs old).  Scale: about 1.7 (station, satellite) re-entries per epoch over
     * 24 h at 63 stations, so this is routine, not a corner case.
     *
     * ## What the block does (four increments, one master arm)
     *
     *  - INC-0, `census`: the master.  Classifies every present
     *    (station, satellite) line of sight each epoch and counts the behaviour:
     *    re-entries by outage length, band losses and regains, DEGRADED
     *    continuations (a dual-born arc still contributing with fewer bands), and
     *    standing single-frequency arcs.  Diagnostics only.
     *  - INC-1: the band-state classifier itself (STABLE / NEW / REENTRY /
     *    FLICKER-REGAIN / DEGRADED), which feeds INC-2 and INC-3.
     *  - INC-2, `unvetted_sigma_scale` / `withhold_instead`: while a LOS is not
     *    STABLE, its phase rows fold at an inflated σ (fallback in preference to
     *    exclusion, `feedback_prefer_fallback_over_drop`).  Code rows are
     *    untouched: they are immune to slips, and they re-anchor the float.
     *  - INC-3, `refloat_on_regain` / `revet_ep`: a band that returns without a
     *    producer-registered gap refloats the LOS's ambiguities on all bands
     *    through the existing slip funnel (reset rather than repair,
     *    `feedback_reset_over_repair_biasless`), and STABLE is re-earned only after
     *    @ref revet_ep consecutive full-band epochs.
     *
     * With @ref census false the whole block is inert: no map is allocated, no row
     * weight changes, no observable is touched, and the producer is byte-identical.
     * Deliberately not part of the warm-resume fingerprint: it is a forward-only
     * weight and refloat policy that changes no serialized state's meaning (as with
     * the eq34 hygiene), which keeps a shared-snapshot A/B valid.
     */
    struct SignalIntegrityConfig {
        /// Master arm (@c network.signal_integrity.census).  On: the classifier
        /// runs and every counter below is live.  INC-2 and INC-3 require it, since
        /// they act on the band state it tracks; otherwise the loader warns and
        /// disarms them.
        bool   census{ false };
        /// σ multiplier on the phase rows of a LOS that is not STABLE
        /// (weight /= scale²).  <= 1 disables the demotion; that is how the spec's
        /// §6C census-only leg is expressed (`census: true`,
        /// `unvetted_sigma_scale: 1.0`, `refloat_on_regain: false`).  <= 0 is an
        /// alternative spelling of @ref withhold_instead.
        double unvetted_sigma_scale{ 10.0 };
        /// Consecutive full-band epochs a LOS must accumulate after any transition
        /// before its phase returns to full weight (INC-3(b)).  Default 3, so that
        /// MW (2 time-difference samples) and IF-TD (3 epochs) are both live for at
        /// least one epoch before the vet ends: the vet ends exactly when
        /// monitoring begins.
        int    revet_ep{ 3 };
        /// A reference band absent for at most this many consecutive epochs while
        /// the LOS itself stayed present is a flicker; its return is a
        /// FLICKER-REGAIN (refloat).  Beyond that the band is treated as gone and the
        /// LOS re-vets on the reduced reference set, so a permanently
        /// single-frequency arc is not demoted forever (spec §7 defers that policy
        /// until after the census).
        int    flicker_max_ep{ 5 };
        /// On a FLICKER-REGAIN, refloat the LOS's ambiguities on all bands through
        /// the slip funnel (INC-3(a)).  Default true when the block is armed: the
        /// G21 case shows that a flicker window can slip both bands and that nothing
        /// bounds the slip sizes, so reset rather than repair is the only safe
        /// response.
        bool   refloat_on_regain{ true };
        /// Alternative INC-2 disposition: instead of deweighting, remove the
        /// unvetted LOS's phase observables for the epoch (code rows remain).
        /// Available but not the default: withholding a phase row can also remove
        /// the only support of an elected datum pin, leaving the rank gate as the
        /// backstop.  Arm only once the W5 gate is graded.
        bool   withhold_instead{ false };
        /**
         * @brief Vet every arc for @ref revet_ep epochs after a warm resume (spec
         *        addendum).  Default true when the block is armed.
         *
         * A warm resume is the network-wide analogue of the flicker case.  The
         * snapshot restores tight carries.  Without the slip tests' memory those tests
         * re-converge from scratch: the first `revet_ep` epochs of such a run have fully
         * warm state and no time-difference coverage, which is the flicker hazard at
         * network scale.
         *
         * Left out, without a setting, where the saved state brings the slip tests' memory
         * back (the station memory section, written under the same slip settings and at the
         * same epoch interval): the tests then judge the first epoch as the run that did
         * not stop does.
         *
         * Trade-off to note when grading: this perturbs the first K epochs of a
         * replay leg relative to the continuous run (a branch-faithfulness cost).
         * That is acceptable for event-replay legs seeded >= K epochs before the
         * event; a byte-grade resume A/B must arm or disarm it identically on both
         * legs.
         */
        bool   resume_warmup_vet{ true };
    };

    /**
     * @brief Where the producer AR search's fixed integer cycles go (
     *        @c network.ambiguity_resolution.fixed_cycles.fold).
     *
     * The fold is a second solve of the shared parameters, beside the float solve of the
     * same epoch, built from a copy of the float solve's reduced normals with the fixed
     * L1/L2 pairs held (network/ar/FixedCycles.hpp).  The estimator, the carry, the
     * search, the DD trace and post-fit QC stay float in every mode.
     */
    enum class FixedCycleFold {
        Off,      ///< (default) Nothing runs; byte-identical.
        Observe,  ///< The held solve runs beside the float one, traced and counted; nothing is emitted from it and nothing is carried.
        Emit      ///< As Observe, and solution prep and the emitter read the held shared estimate; every other reader keeps the float.
    };

    /**
     * @brief Which fixed integer cycles the fold holds (
     *        @c network.ambiguity_resolution.fixed_cycles.source).
     */
    enum class FixedCycleSource {
        Unset,    ///< Not named: refused whenever the fold is not off (the source is always named).
        Epoch,    ///< This epoch's determined L1/L2 pairs only: no memory, nothing to release (the FCF-2 probe).
        Lattice   ///< The L1/L2 pairs the ledger of fixed cycles implies (the hold, step FCF-3; network/ar/ArLattice.hpp), re-validated every epoch against the search's float.  Observe only: Emit with it is refused (decision D1 failed, and the author's ruling is not quoted).
    };

    /**
     * @brief Producer-side network ambiguity-resolution gates.
     *
     * Controls integer fixing of the network's own between-station,
     * between-satellite double-difference ambiguities, so that the emitted
     * satellite phase biases are integer-leveled (the integer part referred to a
     * stable network datum, the fractional part the satellite UPD).  Disabled by
     * default; the float product is bit-identical until @c enable is set.  The
     * gates are stricter than on the single-station user path because a wrong
     * network fix corrupts the product for every downstream user (see
     * @c docs/record/network_ambiguity_resolution_design.md §5).
     */
    struct NetworkArConfig {
        bool   enable{ false };               ///< Master switch; off leaves the float product unchanged.
        double min_success_rate{ 0.9999 };    ///< FFR bootstrap acceptance gate (stricter than the user's 0.999).
        double ratio_threshold{ 3.0 };        ///< LAMBDA ratio-test backstop.
        double ratio_upper_bound{ 1e4 };      ///< Reject ratios above this (degenerate covariance).
        double nl_max_per_pair_frac{ 0.10 };  ///< Max per-DD |float − fixed| (cycles).
        bool   enable_partial_ar{ true };     ///< Fix the decisively-fixable subset; leave the rest float.
        /// Fix in the decorrelated space (ils::ilsFixDecorrelatedPartial) instead of
        /// the entry-by-entry partial fix: the trailing decorrelated components whose bootstrap
        /// success rate clears min_success_rate are searched, and a single-signal DD is reported
        /// fixed when the fixed components determine it.  Off (default) = the existing search.
        bool   decorrelated_partial{ false };
        /// Conditional sigma (cycles) at or below which a single-signal DD counts as determined
        /// by the fixed decorrelated components (decorrelated_partial only).
        double decorrelated_determined_sigma_cyc{ 0.05 };
        /// Build the search's DD basis as a greedy spanning tree of station baselines
        /// (each new station attached to the in-tree station it shares the most satellites with;
        /// one DD per common satellite against the first common one) instead of the star (one
        /// reference station and satellite), which reaches only the reference station's sky.
        /// Off (default) = the star.
        bool   tree_basis{ false };
        /// With decorrelated_partial, fix each baseline's block (its L1 and L2 DDs)
        /// separately (netar::blockDecorrelatedFix), each with its own bootstrap and ratio
        /// test, instead of one joint search.  Off (default) = one joint search.
        bool   block_search{ false };
        /// Keep out of the integer search every DD with a
        /// corner (station, satellite) that was freed (the free-epoch latch, any cause),
        /// re-levelled or dropped (the LocalCarry @c relevel_s / @c dropped_ep stamps),
        /// dropped or erased by RAIM T4 / T3, had an MW verdict dropped as an unknown
        /// integer, or was flagged by the arc GF jump trigger (network/ar/ArSuspect.hpp).
        /// Each such event masks exactly @c suspect_epochs searches, starting with the first
        /// search that can act on it (a post-search RAIM event starts at the next epoch's).
        /// The DD stays in the basis and the trace (in_subset 0, with the armed-only columns
        /// suspect_bits and reentry); the epoch's log line counts the masked DDs by cause and
        /// the corners released.  The release is TIME-ONLY: when the window expires the DD
        /// returns to the search with nothing re-validated, and the integers it gets there are
        /// counted, not checked.  The mask therefore bounds the exposure to an undetected slip
        /// by the window and does not end it, which makes it FIELD-BLOCKING as the guard of a
        /// solve-affecting search.  Today's search is log-only, so the products are
        /// byte-identical either way.  0 (default) = off.
        int    suspect_epochs{ 0 };
        /// Search a sticky, L1/L2-consistent, full-coverage short-cycle
        /// basis (network/ar/ArCycleBasis.hpp) instead of the per-signal tree_basis.  Per
        /// constellation the two signals with the most arcs share one graph (each further
        /// signal its own); a baseline forest kept from search to search (the incumbent links)
        /// is closed into one double difference per chord of every band, against the link
        /// parent or an earlier station sharing the most satellites, so the search covers the
        /// whole cycle lattice (E - V + C per band; a chord no double difference can close is
        /// counted as a fundamental fallback and not searched).  One search block per station
        /// (cons|sta_r).  Requires @ref tree_basis, @ref decorrelated_partial and
        /// @ref block_search; otherwise the loader forces it off with a warning.  Log-only, so
        /// fingerprint-safe; the trace gains the columns cycle_kind, band_only, basis_age_ep
        /// and map_state.  Off (default) = tree_basis unchanged.
        bool   cycle_basis{ false };
        /// Control arm: keep the cycle basis's incumbent links from one search to the
        /// next (true, default); false rebuilds the forest from scratch every search.  Inert
        /// without @ref cycle_basis.
        bool   cycle_basis_sticky{ true };
        /// The ledger of fixed cycles
        /// (network/ar/ArLattice.hpp), stepped in the fixed-cycle seam at SB_SOLPREP.  Each
        /// search epoch it releases what ended (a skipped epoch; arcs vanished, first seen,
        /// freed, with a stamp change, or named by the landed within-epoch replay or the gross-LOS
        /// Decide; a fix that contradicts it), then offers the fixes that persisted
        /// @ref fixed_cycle_persist_ep epochs (added, confirmed or not primitive);
        /// logs/network_ar_lattice.csv (one row per epoch), logs/network_ar_lattice_events.csv
        /// (one row per release and per offer that is not a confirmation) and a run-end report.
        /// Requires @ref cycle_basis; otherwise the loader forces it off with a warning.  Nothing
        /// the solve reads is written.  Off (default).
        bool   trace_lattice{ false };
        /// @c fixed_cycles.fold: fold the search's fixed L1/L2 pairs into a detached
        /// held solve of the shared parameters (network/ar/FixedCycles.hpp).  Off (default)
        /// is byte-identical; Observe traces and counts the held solve; Emit hands it to
        /// solution prep and the emitter only.  The loader refuses a fold that is not off
        /// unless .enable and @ref cycle_basis are on, @c network.ambiguity_vehicle is
        /// float_kf and @c network.phase_datum_held_basis is on, and refuses it with
        /// @c network.carry_invariant, @c phase_datum_eq34,
        /// @c cycle_slip.turbo_edit, @c cycle_slip.relevel_delta_bridge or
        /// @c sd_ewl.fix_enable.  Emit also refuses @c emit_pb_hold_smoothed and a
        /// @c network.state_snapshot_path, and requires the slip fixes
        /// (the per-unit test cannot see a slip no detector flags).
        /// Until the author's ruling on the producer-AR record is quoted in the fixed-cycle record, Emit
        /// requires @ref fixed_cycle_source Epoch, @ref fixed_cycle_emit_measurement_only and
        /// a sim fixture behind every station (the D1 measurement arms).
        FixedCycleFold   fixed_cycle_fold{ FixedCycleFold::Off };
        /// @c fixed_cycles.source: epoch or lattice; refused unset whenever the fold
        /// is not off.  Lattice runs under Observe only (Emit with it is refused: decision D1
        /// failed, and the author's ruling is not quoted).
        FixedCycleSource fixed_cycle_source{ FixedCycleSource::Unset };
        /// @c fixed_cycles.sigma_cyc: hold sigma per folded row, in cycles of its
        /// band; the row's variance is @f$P^z=(\sigma\lambda)^2>0@f$, so @f$P^z+B@f$ is positive
        /// definite.  Default 0.003.
        double fixed_cycle_sigma_cyc{ 0.003 };
        /// @c fixed_cycles.unit_alpha: false-refusal probability per unit-epoch of the
        /// per-unit test, T = v' Sigma_pair^-1 v against chi-square with 2 degrees of freedom.
        double fixed_cycle_unit_alpha{ 1e-6 };
        /// @c fixed_cycles.gate_alpha: probability of each block's acceptance test on
        /// the held solve, its own statistic against chi-square with K degrees of freedom.
        double fixed_cycle_gate_alpha{ 1e-4 };
        /// @c fixed_cycles.max_iter: drop-the-worst-unit-and-refold passes before a
        /// block that still fails acceptance stays float for the epoch.
        int    fixed_cycle_max_iter{ 3 };
        /// @c fixed_cycles.max_shift_m: a held shared estimate further than this
        /// from the float on any column is refused for the epoch (m).
        double fixed_cycle_max_shift_m{ 0.5 };
        /// @c fixed_cycles.persist_ep: consecutive epochs a fix must keep
        /// one integer, with no new life on its four arcs, before the ledger of fixed cycles
        /// admits it (@ref trace_lattice and @c source lattice alike).  At least 1; default 10.
        int    fixed_cycle_persist_ep{ 10 };
        /// @c fixed_cycles.lapse_ep:
        /// under source lattice, a unit the ledger implies is not folded once the search has
        /// not determined its pair for this many consecutive epochs (its rows stay; the count
        /// resets at an epoch the search determines it).  0 (default) is off; at least 0.
        int    fixed_cycle_lapse_ep{ 0 };
        /// @c fixed_cycles.trace: write logs/network_fixed_cycles.csv (one row per
        /// unit-epoch) and logs/network_fixed_cycle_shift.csv (held minus float per emitted
        /// clock, code bias, phase bias and phase-visible correction), and under source lattice
        /// logs/network_fixed_cycle_events.csv (the fold's edges).  Requires the fold.
        bool   fixed_cycle_trace{ false };
        /// @c fixed_cycles.emit_measurement_only: the acknowledgement that a
        /// @c fold: emit run is a sim measurement arm of decision D1.  Its
        /// only effect is to let the loader accept Emit before the author's ruling; the loader
        /// checks it (every station's RINEX file lies in a sim fixture) rather than trusting it.
        bool   fixed_cycle_emit_measurement_only{ false };
        int    min_epochs{ 10 };              ///< Let the network float converge before fixing.
        int    ils_max_dim{ 0 };              ///< Cap on the ILS (MLAMBDA) search dimension: when > 0, only the
                                              ///< @c ils_max_dim lowest-formal-σ DDs enter the integer search
                                              ///< (ascending @f$Q_{aa}@f$, the standard partial-AR subset), and
                                              ///< the rest stay float.  0 (default) = uncapped legacy behaviour.
                                              ///< Required at scale: the uncapped ~2500-dimensional basis at
                                              ///< 305 stations does not return; about 100 is a reasonable value.
        /**
         * @brief Per-DD trace of the Phase-2 search (@c logs/network_producer_ar.csv).
         *
         * Without it, the Phase-2 diagnostic writes one spdlog line per epoch with a
         * fix count, which is not a grade (docs/record/network_ambiguity_resolution_design.md,
         * 2026-09-10 note §4.1).  With it, every DD in the basis gets a row with its
         * identity (constellation / signal / sat_j / ref_sat / sta_r / ref_sta), its
         * float value and formal σ in cycles, whether it entered the ils_max_dim
         * search subset, and, for the DDs the ILS returned, the fixed integer, so the
         * search can be joined to truth offline (scripts/simnet_producer_ar_grade.py).
         * Requires @ref enable (the search produces the rows); the file is not opened
         * without it.  Read-only: the emitted product is byte-identical with it on
         * or off.
         */
        bool   trace{ false };
    };

    /**
     * @brief Which satellite @c network_dd_fractional.csv differences every chord against.
     *
     * The DD trace forms, per (constellation, signal), one between-satellite SD against a single
     * reference satellite, so every graded chord inherits that satellite's own between-station
     * ambiguity error (SPEC_amb_iono_split_overcount §6.12).  Under the lexically-lowest rule a
     * satellite such as G01 or E02 can remain the reference all day, and its eclipse return then
     * re-references the entire trace to legs that were just reborn at every station; this is the
     * "post-eclipse network-wide DD episode" of §6.11.
     *
     * Trace only: this changes which chords appear in one diagnostic CSV and nothing else.  No
     * solve input, state or product is affected, so it is fingerprint-safe and legal on a warm
     * resume.
     */
    enum class NetworkDdFracRef {
        Lowest, ///< (default) the lexically-lowest satellite present at >= 2 stations: the original rule, byte-identical.
        Oldest  ///< The satellite with the longest continuous presence at >= 2 stations (ties go to the lexically lowest).  A settled leg makes a quieter reference whose returns do not re-reference the trace, but the trace is still not reference-free (the chosen reference carries its own slip and re-level history), so grading still uses `scripts/simnet_dd_reref.py` / `--ref-free`.
    };

    /**
     * @brief Hard per-satellite geometry-free code-bias datum
     *        (@c network.sat_gf_datum) (
     *        docs/record/refound/RF-0b_dcb_datum_2026-09-15.md, last section).
     *
     * RF-0b measured the gap this closes.  Under @c NetworkW6IonoConstraint::None each
     * satellite keeps one geometry-free direction (Odijk et al. 2016 rank deficiency 3b:
     * @f$I_r^s \to I_r^s + \beta^s@f$ compensated by @f$d^s_j \to d^s_j - \mu_j\beta^s@f$)
     * that nothing self-contained closes: the ionosphere-free pin is invariant under it
     * by construction, and the per-(constellation, signal) sum-to-zero rows change by
     * @f$-\mu_j\sum_s\beta^s@f$ and so see only the constellation-wide shift.  With 32 GPS
     * satellites that is 31 open directions.  The loose 3 m diagonal
     * @c network.cb_kaula_prior then becomes their datum without any report (with the
     * prior off, the gate sees the near-zero directions and the run emits nothing).
     *
     * A datum is the correct answer here, not a prior.  The satellite geometry-free code
     * bias is not separately estimable from the slant ionosphere under two frequencies, so
     * the S-basis fixes it and the estimable ionosphere absorbs the true value (their
     * Table 8: @f$\tilde\iota = \iota + d_{r,GF} - d^s_{GF}@f$).  That is consistent for
     * any consumer that floats its own per-satellite slant ionosphere, as the project's
     * consumer does.
     *
     * Zero (@c GnssProcessor::Zero) pins the combination at 0, an arbitrary but legal S-basis choice (the
     * retired slant-posture pin, @c network.code_bias_gf_datum, built the identical row
     * but was refused under @c frequency_mode = dual; RF-0c reaches the row at dual
     * because it is armed independently of that gate).  BroadcastTgd (@c GnssProcessor::BroadcastTgd) pins it at the
     * value the navigation message already asserts: the broadcast clock is referenced to
     * the L1/L2 ionosphere-free combination, and the single-frequency user corrections
     * @f$\Delta t_{L1} = \Delta t_{SV} - T_{GD}@f$, @f$\Delta t_{L2} = \Delta t_{SV} -
     * \gamma T_{GD}@f$ imply @f$d^s_1 = c\,T_{GD}@f$ and @f$d^s_2 = c\,\gamma\,T_{GD}@f$
     * (IS-GPS-200 §20.3.3.3.3.2).  These satisfy the ionosphere-free pin exactly
     * (@f$a_1 + a_2\gamma = 0@f$ by the definition of the weights), and their geometry-free
     * combination is exactly @f$c\,T_{GD}@f$, so the two pins compose without conflict,
     * and the emitted ionosphere is referenced to the broadcast DCB convention rather
     * than to an arbitrary zero.  Signal in space only: no external product is read.
     *
     * Default NoneMode (@c GnssProcessor::NoneMode) is byte-identical (no row is built).  Solve-affecting
     * otherwise.  Requires @c network.w6_iono_constraint = "none": an ionosphere
     * constraint already determines this direction, and two datums for one deficiency
     * over-constrain it.
     */
    enum class NetworkSatGfDatum {
        NoneMode,     ///< (default) no geometry-free datum row: the original producer, byte-identical.  Under `w6_iono_constraint: "none"` the between-satellite geometry-free split is then left to whatever loose prior sits on the OSB columns (RF-0b's finding).
        Zero,         ///< One hard pin row per satellite on `(d_2 - d_1)/(mu_2 - mu_1)` at 0, over the ionosphere-free pin's own signal pair.  The arbitrary-but-legal S-basis choice; the geometry-free lump moves into the slant ionosphere.
        BroadcastTgd  ///< The same row pinned at `c * T_GD` from the navigation message (GPS Tgd / the first group delay), run-latched per satellite so the datum cannot churn mid-run.  A satellite whose ionosphere-free pin pair is not an L1/L2 pair, or that has no navigation record, falls back to 0 and is counted.
    };

    /**
     * @brief Which navigation records the broadcast group delay of the geometry-free pin is
     *        latched from (@c network.sat_gf_latch; read only with
     *        @c network.sat_gf_datum = broadcast_tgd).
     *
     * Either rule gives one value per satellite for the producer's life, so the datum cannot
     * churn within a run.  @c Window, the default, takes the low median of the satellite's
     * healthy records whose clock epoch lies in the processing window (the start plus
     * @c processing.max_duration_s): the pin of a satellite whose broadcast value changes later
     * in the window then depends on how long the run is.  @c Start takes only what a producer
     * started live holds at its start: the record in force among those already transmitted
     * (the transmission time, else the clock epoch), and for a satellite with no record by
     * then its first record.  A resume with the chain-memory restore keeps the writer's values
     * under either rule.
     */
    enum class NetworkSatGfLatch {
        Window,   ///< (default) the low median of the healthy records in the processing window
        Start     ///< the record in force at the start among those transmitted by then, else the first record
    };

    /**
     * @brief Ionosphere constraint of the W6 satellite code-bias slice
     *        (@c network.w6_iono_constraint) (
     *        docs/record/refound/RF-0_baseline_2026-09-14.md).
     *
     * The satellite DCB (the geometry-free part of the satellite code bias) is collinear
     * with each station's free per-(receiver, satellite) slant ionosphere: shifting
     * @f$I_r^s \to I_r^s + \beta^s@f$ at every station is exactly compensated by
     * @f$d^s_j \to d^s_j - \mu_j \beta^s@f$ (Odijk et al. 2016, J Geod 90:15-44, rank
     * deficiency 3b).  Something has to close that per-satellite direction.  The other
     * answer is a single-layer constraint (the co-estimated SH-VTEC field, or the
     * external IONEX GIM).
     *
     * Without this option, GPS-only dual-frequency processing has no posture that works
     * without external ionosphere data: the loader forces
     * @c estimation.ionosphere_weighting on, and the run fails without a `.INX` (RF-0
     * finding 2).  This option adds a second answer: no ionosphere constraint at all,
     * with the satellite code-bias datum carried by the rows the tree already folds
     * every epoch (@ref GnssProcessor::NetworkSbasis::buildCodeBiasDatumRows "NetworkSbasis::buildCodeBiasDatumRows": the per-satellite
     * ionosphere-free pin plus the per-(constellation, signal) sum-to-zero rows, i.e.
     * the IGS @f$\sum_s DCB^s = 0@f$ convention).  The slant ionosphere then absorbs the
     * geometry-free lump, so a consumer must apply the emitted ionosphere and the
     * emitted code biases as a pair.
     *
     * @warning Read §5 of docs/record/refound/RF-0b_dcb_datum_2026-09-15.md before grading a product from this posture.  The
     *          sum-to-zero rows close exactly one direction per (constellation, signal),
     *          the constellation-wide level, and cannot see the n_sat-1
     *          between-satellite directions that the GIM's common-mode-free R closes
     *          when a GIM is used.  Whatever loose prior sits on the OSB columns
     *          (@c network.cb_kaula_prior) therefore becomes the operative datum for
     *          that split.  The run-end @c W6-IONO-NONE line reports the epochs
     *          folded; the null-space gate reports whether any direction is left open.
     *
     * Default Auto (@c GnssProcessor::Auto) reproduces the original selection exactly (byte-identical,
     * standing invariant #6).  Solve-affecting when set to @c None.
     */
    enum class NetworkW6IonoConstraint {
        Auto, ///< (default) the original selection: the co-estimated SH-VTEC field if `network.estimate_iono_sh`, else the external IONEX GIM (hard error without a `.INX`).  Byte-identical to the producer before this knob.
        None  ///< No ionosphere constraint: free per-LOS slant ionosphere, no GIM loaded, `estimation.ionosphere_weighting` forced off, and the satellite code-bias datum left to the IF pin and the per-(constellation, signal) sum-to-zero rows.  Refuses `network.estimate_iono_sh` (a different answer to the same rank deficiency); inert without `network.estimate_sat_code_bias`.
    };

    /**
     * @brief Which vehicle carries a network ambiguity between epochs
     *        (@c network.ambiguity_vehicle, docs/record/refound/RF-1_float_ambiguities_design.md §7.1).
     *
     * The re-founding program names the ambiguity's carry as the first mechanism to
     * replace.  Under @c Level an ambiguity is a per-epoch free parameter made
     * time-linked by a zero-process-noise scalar prior that carries the previous
     * epoch's marginal variance: it is born with no prior at all, from one epoch of data,
     * at a variance the model reports rather than the one the value merits, and any of
     * four uninstrumented reset paths returns it to that state (design §1.8).
     * @c FloatKf makes it a float state of the station's local block whose carried joint
     * covariance is folded as a proper prior, with a recorded and floored birth prior and
     * a slip response that drops the prior back to that birth prior instead of skipping
     * one inject or erasing the entry (design §3).
     *
     * Selecting @c FloatKf arms the joint local block (RF-1 step 3) and the bounded drop
     * as the slip response.  The birth-variance floor (step 4, @c var_birth) and the
     * declared anchor S-transform (step 5) are armed by their own knobs on top of this
     * enum.  The run manifest records which vehicle a product was made on.
     *
     * Solve-affecting, hence fingerprint-relevant: a warm resume requires the vehicle in
     * the datum-relevant config fingerprint and @ref GnssProcessor::LocalCarry::var_birth "LocalCarry::var_birth" in the
     * snapshot record, since without var_birth a restored arc cannot be dropped
     * correctly (design §6.1).
     */
    enum class NetworkAmbiguityVehicle {
        Level,  ///< (default) the zero-q phase-leveling scalar carry: the original vehicle, byte-identical.
        FloatKf ///< The float state with a carried joint covariance, a floored birth prior sized to the value, and a bounded drop as the slip response (RF-1 steps 3–5).
    };

    /**
     * @brief How the float vehicle's drop answers a band that returns after a tracking gap
     *        (@c network.amb_float_drop_gap_cover).
     *
     * The drop of a latched arc keeps the pre-break value with the arc's first variance.  A band that returns
     * after a gap with a shifted level then carries a prior at the old level, which the epoch's solve spreads
     * into the line of sight's ionosphere, the other band and the receiver's states.
     */
    enum class NetworkAmbGapCover {
        Off,   ///< (default) the drop as before: byte-identical.
        Step,  ///< The drop covers (network.amb_float_drop_jump_k times the band's phase-minus-code step across the gap) squared.
        Free   ///< A band whose return the gap instrument declares shifted is freed outright (a variance of 1e4 m^2).
    };

    /**
     * @brief How the gross-LOS screen reads @c network.gross_los_min_rows (RF-3b B1)
     *        (docs/record/refound/RF-3_code_row_qc_2026-09-22.md §4, requirement F1).
     *
     * The constant's rationale ("a gross line of sight is wrong on every code band at
     * once; one heavy-tailed row is one band's multipath") holds for a line of sight
     * that has several code rows and is false for one that has lost every signal but
     * a single band-1 code, where the bar cannot be met by construction.
     */
    enum class NetworkGrossLosMinRowsRule {
        Fixed,     ///< (default) at least @c gross_los_min_rows rows over the bar, whatever the line of sight has.
        Available  ///< The bar is @c min(gross_los_min_rows, the LOS's code rows this epoch): a one-row LOS can reach it, a three-row LOS still needs two.
    };

    /**
     * @brief Which declarations of the clock anchor guard open a phase-bias hold
     *        generation under @c network.emit_pb_hold_trip_generation
     *        (@c network.emit_pb_hold_trip_generation_trigger).
     *
     * The guard declares a satellite's clock moved for two kinds of cause.  A test trip
     * (the statistic, @c phi or @c nis, or the absolute backstop, @c abs) is the guard's own
     * reading of the clock against its carried prior; on quiet days it fires as a
     * constellation-wide decoupling with a common phase-space residual, which is a frame move
     * the hold's de-commoning already keeps on the clock.  A satellite clock event (@c slip_clk,
     * and its backstop @c slip_clk_late) is the IF-TD slip pools reading one satellite's code
     * and phase step together at every station: the clock moved and the held phase bias must
     * not absorb it.  Measured on the field golden: every injected 0.5 m step was a clock
     * event, every quiet-day trip a @c phi trip, and a generation on every trip degraded the
     * DOY 132 census (one site +50 mm).
     */
    /// How a held satellite clock answers the step that the network reads from its phases (@c network.clock_anchor_follow,
    /// network/solve/ClockFollow.hpp).
    enum class ClockFollowForm {
        Off,    ///< (default) Not at all: every clock keeps the anchor's one rate.
        Read,   ///< Formed, counted and traced; the solve is unchanged.
        Own,    ///< A restless clock's tie takes the noise of the clock's own motion; its value stays.
        Step    ///< A restless clock's value moves by its step, weighted by own motion and reading noise; its tie takes what is left.
    };

    enum class NetworkPbHoldTripTrigger {
        AnyTrip,    ///< (default) every satellite the guard declared moved: a test trip or a satellite clock event.  The original rule, byte-identical.
        ClockEvent  ///< Only a satellite clock event of the IF-TD pools (slip_clk, slip_clk_late); a test trip opens no generation.
    };

    /**
     * @brief The network producer's time-linked parameter classes: the key space
     *        of the @c network.process_noise table.
     *
     * One entry per network-owned state whose covariance is inflated by a
     * per-second driving-noise rate between epochs.  The network-owned scope is a
     * deliberate boundary: the per-station states (receiver clock, station
     * ZWD/gradients, per-sat slant iono, station ambiguities, receiver code
     * biases) are propagated by @c StateManager, which is shared unchanged with
     * the PPP and real-time paths, so they keep reading
     * @c filter.process_noise.*.  Routing those through a network-scoped table
     * would be a shared-path edit reaching two other estimators; the class list
     * in @ref GnssProcessor::NetworkProcessNoise "NetworkProcessNoise" points users to the per-station keys instead.
     *
     * The enumerator order is the index order of @ref GnssProcessor::kNetworkQClassTable "kNetworkQClassTable" and of
     * the @ref GnssProcessor::NetworkProcessNoise "NetworkProcessNoise" arrays: append only, never reorder.
     */
    enum class NetworkQClass : std::size_t {
        SatClock = 0,       ///< Satellite clock Δδtˢ random walk (the shared arrowhead column).
        SatPhaseBias,       ///< Satellite phase bias (OSB) random walk.
        SatCodeBias,        ///< Satellite code bias (OSB) random walk; W6.
        VtecSh,             ///< Global SH-VTEC layer-1 coefficient q, per degree (the n>0 terms take q/n²).
        VtecShLayer2,       ///< Global SH-VTEC layer-2 coefficient q, per degree (dual-layer / Iono-2).
        StationZwd,         ///< Station ZWD carry across the epoch seam.
        LevelingAmbiguity,  ///< Phase-leveling carried station ambiguity (the zero-q lock-in state).
        ChainDatumRpb,      ///< Eq-34 chain-datum per-receiver phase-bias split.
        DdCarry,            ///< Invariant DD carry (@c carry_invariant), z-store.
        SatClockWfm,        ///< Two-state satellite clock model, white-FM term (q1) on the bias.
        SatClockRwfm        ///< Two-state satellite clock model, random-walk-FM term (q2) on the rate.
    };

    /// Number of entries in @ref NetworkQClass / @ref kNetworkQClassTable.
    inline constexpr std::size_t kNetworkQClassCount = 11;

    /**
     * @brief Static descriptor for one @ref GnssProcessor::NetworkQClass "NetworkQClass": the single place that
     *        names a class, its legacy key, its fallback and its units.
     *
     * The loader, the toggle-summary log line and the run-manifest writer all iterate
     * @ref kNetworkQClassTable rather than repeating a per-class switch, so adding a
     * class is one row here plus one enumerator.
     */
    struct NetworkQDesc {
        const char* name;        ///< Key under @c network.process_noise (and the manifest field name).
        const char* legacy_path; ///< Dotted legacy key this class subsumes ("" if none).
        const char* legacy_flat; ///< Flat legacy alias accepted by @c jval ("" if none).
        double      fallback;    ///< Hard-coded default; must equal the legacy key's own default.
        const char* units;       ///< Physical units of the rate.
        const char* gate;        ///< Config toggle(s) that must be armed for this q to do anything.
    };

    /**
     * @brief The network process-noise class table.
     *
     * Every @c fallback below equals the loader's default for the legacy key beside
     * it (enforced by tests/network/test_network_process_noise_config.cpp).  That equality
     * lets the table be always on without changing any result: with no
     * @c network.process_noise block present, every class resolves to the value the
     * run would have used anyway, so a stock config is byte-identical and every
     * warm-resume fingerprint (which hashes the resolved q's) is unchanged.
     */
    inline constexpr std::array<NetworkQDesc, kNetworkQClassCount> kNetworkQClassTable{ {
        { "sat_clock",          "filter.process_noise.sat_clock_q",       "sat_clock_q",       1e-2,   "m^2/s",   "always (network producer)" },
        { "sat_phase_bias",     "filter.process_noise.sat_phase_bias_q",  "sat_phase_bias_q",  1e-12,  "m^2/s",   "always (network producer)" },
        { "sat_code_bias",      "filter.process_noise.sat_code_bias_q",   "sat_code_bias_q",   1e-10,  "m^2/s",   "network.estimate_sat_code_bias" },
        { "vtec_sh",            "estimation.global_vtec_sh.q_per_degree", "global_vtec_sh_q_per_degree", 1.0e-2, "TECU^2/s", "network.estimate_iono_sh" },
        { "vtec_sh_layer2",     "estimation.global_vtec_sh.layer2_q_per_degree", "global_vtec_sh_layer2_q_per_degree", 1.0e-2, "TECU^2/s", "network.estimate_iono_sh + layer2" },
        { "station_zwd",        "network.zwd_carry_q",                    "zwd_carry_q",       1e-9,   "m^2/s",   "network.zwd_carry" },
        { "leveling_ambiguity", "network.phase_leveling_q_amb",           "phase_leveling_q_amb", 0.0, "m^2/s",   "network.phase_leveling" },
        { "chain_datum_rpb",    "network.phase_datum_eq34_rpb_q_m2s",     "network_phase_datum_eq34_rpb_q_m2s", 3e-6, "m^2/s", "network.phase_datum_eq34 (INERT under carry_invariant)" },
        { "dd_carry",           "network.carry_invariant_qz",             "network_carry_invariant_qz", 0.0, "m^2/s", "network.carry_invariant" },
        { "sat_clock_wfm",      "network.clock_model_q1",                 "network_clock_model_q1", 0.0, "m^2/s",  "network.clock_model" },
        { "sat_clock_rwfm",     "network.clock_model_q2",                 "network_clock_model_q2", 1.5e-7, "m^2/s^3", "network.clock_model" },
    } };

    /**
     * @brief Resolved per-class process-noise rates for the network producer
     *        (@c network.process_noise).
     *
     * A scoped authoring surface for q values whose legacy keys are spread across
     * several config sections.  Always live, with no master enable, because it
     * changes nothing on its own: each class defaults to its legacy key's own
     * default (@ref kNetworkQClassTable), so an unmodified config resolves to the
     * same numbers exactly.
     *
     * Precedence per class, highest first:
     *  1. the legacy key when set explicitly, so existing configs behave
     *     identically and a delta config can override one class without
     *     restating the table;
     *  2. @c network.process_noise.\<name\>;
     *  3. @ref NetworkQDesc::fallback.
     *
     * Setting both is legal and logged as a warning, so a shadowed value is always
     * reported.  @ref source records which rung won, and the run manifest emits it
     * per class: a q that reads as @c Default when the operator believed it was set
     * is the inert-wiring failure that run-end telemetry exists to catch.
     *
     * Resolution happens once, in the network section loader, writing through to
     * the canonical config members the estimator already reads.  No apply site, no
     * @c NetworkKnobs field and no fingerprint input changes: this is an authoring
     * and provenance surface, not a second source of truth.
     *
     * Deliberately not in the table: two mechanisms are genuine covariance-growth
     * rates but not process noise on a network state.
     *  - @c estimation.global_vtec_sh.rep_error_tau_s: a Gauss-Markov time constant
     *    in seconds, not a rate; its covariance growth is set jointly with
     *    @c representation_sigma_tecu, which a q-keyed table cannot express.
     *
     * Per-station classes are absent for the scope reason given on
     * @ref GnssProcessor::NetworkQClass "NetworkQClass": @c StateManager propagates them, they are shared with the
     * PPP and real-time estimators, and they stay on @c filter.process_noise.*.
     *
     * @warning Apart from a wired event response, a process-noise rate is the only
     *          mechanism that lets a time-linked state move off a stale value after
     *          an event.  Lowering a class toward zero makes the corresponding
     *          carry stiff, and a stiff carry across an unmodelled jump distorts the
     *          whole solution rather than degrading gracefully (standing
     *          invariant 1).  Any class driven to 0 here needs a wired, tested
     *          slip/jump response on the state it governs before a field run with
     *          it on.
     */
    struct NetworkProcessNoise {
        /// Which precedence rung supplied a class's resolved value.
        enum class Source {
            Default,  ///< No key set anywhere; @ref NetworkQDesc::fallback.
            Legacy,   ///< The pre-existing scattered key, set explicitly.
            Table,    ///< @c network.process_noise.\<name\>.
            Derived   ///< Overwritten after resolution by another loader rule (a validity-restore, a clamp, or the service-mode bundle): the value is real but neither key chose it.
        };

        std::array<double, kNetworkQClassCount> q{};    ///< Resolved rate, indexed by @ref NetworkQClass.
        std::array<Source, kNetworkQClassCount> src{};  ///< Winning precedence rung, indexed by @ref NetworkQClass.

        /// Fill every class with its descriptor fallback (@c Source::Default).
        NetworkProcessNoise() {
            for (std::size_t i = 0; i < kNetworkQClassCount; ++i) {
                q[i]   = kNetworkQClassTable[i].fallback;
                src[i] = Source::Default;
            }
        }

        /// @brief Resolved rate for @p c.
        /// @param c Process-noise class to read.
        /// @return Resolved q for the class, in the unit of its @ref NetworkQDesc row (for
        ///         example m^2/s or TECU^2/s).
        double get(NetworkQClass c) const { return q[static_cast<std::size_t>(c)]; }
        /// @brief Winning precedence rung for @p c.
        /// @param c Process-noise class to read.
        /// @return The rung that supplied the class's value: Default, Legacy, Table or Derived.
        Source source(NetworkQClass c) const { return src[static_cast<std::size_t>(c)]; }

        /// @brief Record @p value for class @p c as having come from @p s.
        /// @param c     Process-noise class to write.
        /// @param value Resolved rate, in the unit of the class's @ref NetworkQDesc row.
        /// @param s     Precedence rung that supplied @p value.
        void set(NetworkQClass c, double value, Source s) {
            q[static_cast<std::size_t>(c)]   = value;
            src[static_cast<std::size_t>(c)] = s;
        }

        /// @brief Stable lowercase label for @p s (manifest field + log line).
        /// @param s Precedence rung to name.
        /// @return Static NUL-terminated string: "default", "legacy", "table" or "derived".
        static const char* sourceLabel(Source s) {
            switch (s) {
                case Source::Legacy:  return "legacy";
                case Source::Table:   return "table";
                case Source::Derived: return "derived";
                case Source::Default: break;
            }
            return "default";
        }
    };

    /**
     * @brief Multi-station streaming front-end (@c network.streaming) (RTF-3).
     *
     * When @c enable is set, @c runNetwork replaces its batch epoch source (the
     * pre-built @c MultiRinexSync synced vector) with live per-station streams: one
     * transport, framer and RTCM decoder lane per roster station that carries a
     * @c StationTransportConfig, a wait-budget aligner that dispatches each epoch at
     * T+@c wait_budget_s with the stations that have arrived, and a bounded solve
     * queue with epoch-granular drop-oldest backpressure.  Everything else (station
     * build, per-epoch body, teardown) runs the same code path.
     *
     * Constraint (documented in the front-end header): station construction still
     * reads each roster station's @c rinex_path for header metadata (receiver
     * antenna type, GLONASS FCN slots, first-epoch seed), so the files must exist
     * even though their observations are not the epoch source.  A header-free
     * StationMetadata factory is a planned follow-up of RTF-3.
     *
     * Default off: none of this is constructed, and the batch path is untouched.
     */
    struct NetworkStreamingConfig {
        bool   enable{ false };            ///< Master switch (default off: batch, byte-identical).
        /// Wait budget from an epoch's first arrival to dispatch (s).  The design
        /// range is 0.3-1 s; an epoch whose full expected station set arrives
        /// earlier dispatches immediately.
        double wait_budget_s{ 0.7 };
        /// Minimum stations present to dispatch an epoch (below => the epoch is
        /// dropped and counted, never solved).  2 is the estimability floor for
        /// any between-station content.
        int    min_stations{ 2 };
        /// Require the clock-datum station in a dispatched epoch.  The legacy
        /// pivot-first PASS A skips a pivot-less epoch anyway; gating here spends
        /// no queue slot on a known skip.  Prioritized/eq34 datums may relax this.
        bool   require_datum_station{ true };
        /// Bounded solve-queue depth in whole epochs.  Overflow drops the oldest
        /// queued epoch.  Backpressure is epoch-granular, never byte-granular, so the
        /// framer and decode state stay coherent; dropping bytes instead
        /// desynchronizes them (documented in the front-end header).
        int    queue_depth_epochs{ 8 };
        /// Nominal observation cadence (s) for bucketing arrivals into epochs.
        /// A uniform cadence across streams is required (IGS MSM standard: 1 s).
        double epoch_interval_s{ 1.0 };
        /// Aligner memory bound: pending (not yet dispatched) epoch buckets are
        /// capped at this many; the oldest stale bucket is dropped and counted.
        int    max_pending_epochs{ 16 };
        /// Derive LLI 0x1 from MSM lock-time regressions, tracked per
        /// (station, sat, signal) through one shared LockTimeTracker (reuses RTB-3).
        bool   msm_lli_from_locktime{ false };
        /// Front-end heartbeat cadence (s of wall clock) for the ingest summary
        /// log line (lanes up, epochs dispatched/dropped, queue depth).
        double log_interval_s{ 30.0 };
    };

    /**
     * @brief One scripted producer-side fault, from @c network.inject.events[].
     *
     * Event harness (docs/record/SPEC_event_harness.md): converge once into a state
     * snapshot, then resume for a few tens of epochs with exactly one of these
     * armed, so that a single event's response can be read against a null leg in
     * minutes instead of a day-long run.  Fields a @c kind does not use are
     * ignored, and rejected at load if they are the required field of another
     * kind, so a typo cannot arm a different event unnoticed.
     *
     * Every event is a deliberate corruption of the producer's own input or of a
     * decision it would otherwise make on the data.  None is a modelling option:
     * with @c network.inject absent (the default), no branch of the seam is
     * reachable and the run is byte-identical.
     */
    struct NetworkInjectEvent {
        /// @c slip | @c outage | @c anchor_handover | @c arc_erase | @c sat_clock_step
        /// | @c rx_clock_step | @c oracle_pin | @c fixed_cycle_plant (at the first
        /// epoch from @ref tow at which the ledger of fixed cycles holds the arc (@ref station,
        /// @ref sat, @ref signal), every row's integer is shifted by @ref delta_cycles times
        /// the row's coefficient on that arc, a planted wrong integer for the re-validation)
        /// | @c sat_health (the broadcast health of @ref sat flagged unhealthy from @ref tow,
        /// for @ref duration_s or to the run end, for the readers of @c network.sat_health)
        /// | @c station_step (the held coordinate of @ref station moved by @ref east_m,
        /// @ref north_m, @ref up_m from @ref tow, for @ref duration_s or to the run end)
        /// | @c ring_fix_plant (simulation only, needs @c network.ring_fix.enable and
        /// @c network.ring_fix.truth_root: at the first epoch from @ref tow at which the ring fix
        /// holds a link of (@ref station, @ref sat), both bands' held integers are shifted by
        /// @ref delta_cycles, a planted wrong hold for the residual monitors to find (band 2 by
        /// @ref delta2_cycles instead when that is non-zero); with @ref mode
        /// "to_tree", at the first epoch at which such a held link enters the chain's tree, its band-1
        /// held integer, carried entry and pin move by @ref delta_cycles, a wrong wide-lane integer kept
        /// as a tree edge, and @ref station may be "any" with @ref sat "any" or a system letter ("G"):
        /// the first held link (of that system) whose band-1 edge 12 or more chords cross; with @ref mode
        /// "chord", at the first epoch from @ref tow at which the link is held, both bands' held integers and
        /// carried entries move by @ref delta_cycles, a wrong hold the carry does not contradict, for the sign
        /// release)
        /// | @c code_step (@ref step_m metres added to every code observable of @ref sat at
        /// @ref station from @ref tow for @ref duration_s, phase untouched: a gross code error on
        /// one line of sight, the gross line-of-sight screen's input; card GLM.  @ref sat may also be
        /// "all" (every satellite of the station) or a constellation's letter ("G"), @ref signal one
        /// code observable ("C1C", the others untouched), and @ref duration_s 0 holds the step to the
        /// run end: a receiver code bias step on one signal, or, on every code signal, a receiver
        /// clock step seen by the code alone)
        /// | @c doppler_scale (the Doppler of the band @ref signal ("D5") of the constellation @ref sat
        /// (its letter, "E") at @ref station multiplied by @ref factor from @ref tow for @ref duration_s:
        /// a band that holds another band's measurements, the band identity check's input)
        /// | @c noise (white Gaussian noise of @ref code_sigma_m metres on every code observable and
        /// @ref phase_sigma_m metres on every phase observable of @ref station, drawn afresh at every
        /// epoch from @ref tow for @ref duration_s or, when 0, to the run end; @ref sat narrows it as
        /// for @c code_step and @ref signal to one code or phase observable: a receiver noisier than
        /// its weights say)
        /// | @c antenna_move (the observations of @ref station shifted by the range change of a moved antenna: every
        /// code observable by dr metres and every phase observable by dr cycles of its wavelength, dr the change of
        /// the geometric range to each satellite when the antenna moves by a displacement d(t) in the station's local
        /// East, North, Up; the held coordinate stays.  @ref mode "step" (the default: (@ref east_m, @ref north_m,
        /// @ref up_m) from @ref tow on), "ramp" (linear from 0 at @ref tow to that vector at @ref tow + @ref ramp_s,
        /// held after) or "table" (the rows of @ref table); @ref duration_s 0 holds the last displacement to the run
        /// end, a positive one puts the antenna back at @ref tow + @ref duration_s.  The honest form of a station that
        /// moves, where @c station_step moves the model instead)
        /// | @c withhold (the epoch ends without a stored or emitted solution, through the exit of the solve that
        /// @ref mode names: every epoch from @ref tow for @ref duration_s, or the one epoch at @ref tow when 0)
        /// | @c field_misread (at the first stop read as a smooth field from @ref tow on, network.station_open_move_field, what the
        /// reading says of @ref station is falsified: (@ref east_m, @ref north_m, @ref up_m) is added to its estimate, and a station
        /// that was not read, as where nothing moved, is taken as read and moved by that vector at the stated sigma @ref sigma_m.
        /// The data are not touched.  A wrong reading for the judge of network.station_open_field_place).
        std::string kind;
        /// GPS seconds-of-week at which the event starts.  The run's week is implied
        /// (a leg never spans a rollover); matched with a +/-0.25 s half-epoch guard.
        double      tow{ -1.0 };
        std::string station;        ///< Station name (slip, outage, arc_erase, rx_clock_step, fixed_cycle_plant, ring_fix_plant, station_step, code_step, doppler_scale, noise, antenna_move, field_misread).
        /// Satellite id, e.g. "G05" (every kind but a station-wide one); @c outage also
        /// takes "all", every satellite of the station (a whole-station outage).  @c code_step and
        /// @c noise take "all" or a constellation's letter ("G") as well; @c noise reads an empty
        /// one as "all".
        std::string sat;
        /// RINEX-3 phase code, e.g. "L1C" (slip, fixed_cycle_plant); "all" or a code
        /// (anchor_handover); for @c outage an optional ";"-separated list of phase codes, the
        /// signals that lose lock (each with its code, Doppler and strength observables of the
        /// same band and tracking attribute) while the satellite's other signals track; empty
        /// or "all" drops the whole record.  @c code_step: one code observable ("C1C"), or empty or
        /// "all" for every one; @c noise: one code or phase observable ("C1C", "L1C"), or empty or
        /// "all" for every one.
        std::string signal;
        /// slip: cycles added to the phase observable; fixed_cycle_plant: the integer shift of
        /// the arc (a non-zero integer); ring_fix_plant: the integer shift of both bands' held
        /// integers (a non-zero integer); outage: optional cycles added to every dropped phase
        /// observable from the end of the window on (the re-acquisition's new integer).
        double      delta_cycles{ 0.0 };
        /// @c ring_fix_plant only, not with @ref mode "to_tree": band 2's shift when non-zero (an integer), so the
        /// planted error can be a pair the ionosphere-free phase hardly sees, e.g. 13 and 16 on BeiDou B1I/B3I or
        /// 3 and 4 on Galileo E1/E5a; 0 (the default): band 2 moves by @ref delta_cycles like band 1.
        double      delta2_cycles{ 0.0 };
        /// slip: also raise LLI bit 0x1 on the onset epoch; outage: raise it on every
        /// dropped phase observable at the first epoch back.
        bool        flag_lli{ false };
        /// outage: window length (the return is a natural re-admission); sat_health,
        /// station_step, code_step and noise: how long the flag, the step or the noise holds, 0 for
        /// the rest of the run; antenna_move: when the antenna is put back (d = 0), 0 for never.
        double      duration_s{ 0.0 };
        /// @c anchor_handover: "cold" | "continuous".
        ///
        /// @c arc_erase: the diagnostic sub-knob (§9 study 1): "erase" (the default
        /// and the production T4 path) | "free_epoch" (act as a detector refloat
        /// instead: keep the @c LocalCarry entry, latch the free-epoch set, no iono
        /// co-erase) | "erase_no_reseed" (the production erase minus the reseed mark) |
        /// "erase_keep_iono" and "erase_no_funnel" (both now act as "erase": the
        /// diagonal iono carry the first kept and the C3c queue the second withheld
        /// belonged to retired mechanisms; see network/carry/Inject.hpp).
        /// Harness only: it changes what the injected event does, never what a real
        /// attribution does.
        ///
        /// @c ring_fix_plant: "" (default, at a held link) | "to_tree" (at the moment a held link
        /// enters the chain's tree, band 1 only; see @ref kind) | "chord" (at a held link, both bands
        /// with their carried entries).
        ///
        /// @c antenna_move: "step" (default) | "ramp" | "table", the shape of the displacement in time (see @ref kind).
        ///
        /// @c withhold: the exit, by its disposition in network_epoch_status.csv: "datum_failed" | "gate_withheld" |
        /// "solve_failed" | "we_restore_failed" | "sigma0_withheld".  The stages before that exit have run.
        std::string mode;
        /// Metres of non-dispersive range step.  @c sat_clock_step adds it to the
        /// a-priori satellite clock of @ref sat (at every station); @c rx_clock_step
        /// adds it to the receiver clock of @ref station (for every satellite), the
        /// exact dual.  In both cases the step persists from @ref tow on.  @c code_step adds it
        /// to the code observables only of @ref sat (one satellite, every one, or one
        /// constellation's) at @ref station, every code or the one code @ref signal, while it holds.
        double      step_m{ 0.0 };
        /// @c doppler_scale only: what the band's Doppler is multiplied by (the other band's frequency over
        /// this one's: Galileo E6 in the E5a columns, 1.08696).
        double      factor{ 1.0 };
        /// @c station_step: the step of the held coordinate in metres, along the local
        /// East, North and Up at the station (the observations are unchanged, so a step of
        /// +d in the held coordinate is the antenna moving by -d).  At least one is non-zero.
        /// @c antenna_move with @ref mode "step" or "ramp": the antenna's displacement (the held
        /// coordinate unchanged, so it is the antenna moving by +d).
        double      east_m{ 0.0 };
        double      north_m{ 0.0 };   ///< @c station_step, @c antenna_move: North component (m).
        double      up_m{ 0.0 };      ///< @c station_step, @c antenna_move: Up component (m).
        /// @c antenna_move with @ref mode "ramp" only: the ramp's length (s), positive: the displacement grows
        /// linearly from 0 at @ref tow to (@ref east_m, @ref north_m, @ref up_m) at @c tow + @c ramp_s and holds after.
        double      ramp_s{ 0.0 };
        /// @c antenna_move with @ref mode "table" only: rows [seconds after @ref tow, east (m), north (m), up (m)], the
        /// seconds not negative and not decreasing.  No displacement before the first row, linear between rows (two
        /// rows at one second make a jump), the last row held after.
        std::vector<std::array<double, 4>> table;
        /// @c noise only: the sigma (m) of the white noise added to each code observable, drawn
        /// afresh at every epoch, the same at every elevation.  0 leaves the code alone.
        double      code_sigma_m{ 0.0 };
        /// @c noise only: the sigma (m) of the white noise added to each phase observable (as
        /// cycles of its wavelength), the same at every elevation.  0 leaves the phase alone; one
        /// of the two is positive.
        double      phase_sigma_m{ 0.0 };
        /// @c oracle_pin only: which arcs are held at the fixture's true integers
        /// (include/network/slip/OraclePin.hpp, docs/record/SPEC_oracle_pin.md).  One of
        ///   - @c all                        : every carried non-anchor arc;
        ///   - @c band:\<sig\>[+\<sig\>…]        : e.g. `band:L1C+L2W`;
        ///   - @c station:\<name\>             : one roster station;
        ///   - @c sat:\<id\>                   : e.g. `sat:G08`;
        ///   - @c arc:\<station\>/\<sat\>/\<sig\>  : one exact arc.
        /// Anything else is refused by name at load: a scope that widened (or
        /// emptied) unnoticed would be graded as though it were the one the operator
        /// wrote.  Required for @c oracle_pin, ignored by every other kind.
        std::string scope;
        /// @c oracle_pin only: the pin prior's sigma in metres (default 1e-4 m
        /// ≈ 0.0005 cyc, weight 1e8).  Stiff, but two decades below the 1e10 datum
        /// pins, so the gauge stays with the anchors.  Must be > 0.
        /// @c field_misread: the sigma across (m) stated for a station that was not read, 0.001 or more.
        double      sigma_m{ 1.0e-4 };
    };

    /**
     * @brief @c network.inject: the producer-side fault injector (default off).
     *
     * @c enable defaults to true when an @c events array is present, so the
     * common case is one key.  An armed event that never fires is a hard run-end
     * error (the simulator's scripted-schedule rule), so a test fixture that did
     * not take effect cannot pass unnoticed.
     */
    struct NetworkInjectConfig {
        bool enable{ false };                    ///< Master switch; false => the seam is unreachable.
        std::vector<NetworkInjectEvent> events;  ///< Scripted events (the loader caps it at 4096, a guard against paste accidents).
    };

    /**
     * @brief Configuration for the PPP-RTK network producer (@c PPP_RTK_Network).
     *
     * A set of peer stations (no master/rover asymmetry) whose single-receiver
     * normal equations are reduced jointly onto a shared satellite-parameter
     * border (clock and code/phase bias) under an explicit minimum-constraint
     * S-basis.  Each station holds its coordinates fixed or tightly constrained.
     * The datum fields name the network time reference (a pivot receiver clock)
     * and, optionally, a reference satellite per constellation for the clock gauge.
     */
    /**
     * @brief Integer fixing in the network, ring by ring outward from the eq34 chain's root
     *        (@c network.ring_fix.*; include/network/ar/RingFix.hpp).  Default off.
     *
     * The rule's numbers are constants of include/network/ar/RingFix.hpp, frozen by the card
     * that pre-registered the mechanism; only the arming, the rule's name and the audit file
     * are keys.
     */
    struct NetworkRingFixConfig {
        /// @c network.ring_fix.enable: decide, hold, release and audit the chain's chord integers (default false).
        bool enable{ false };
        /// @c network.ring_fix.rule: "gated" (the frozen rule, default), "plain" (the negative
        /// control: every candidate with a float is rounded and held at once) or "log" (the frozen rule
        /// evaluated and traced, nothing held: the products are those of the key off).
        std::string rule{ "gated" };
        /// @c network.ring_fix.held_first: whenever the chain's tree must change, a held link that can
        /// re-attach the moved side is taken first, pinned at its held integer (default false).
        bool held_first{ false };
        /// @c network.ring_fix.order: "ring" (ring by ring, default) or "certain" (every chord with a float is a
        /// candidate; the most certain decided first, a few per epoch).
        std::string order{ "ring" };
        /// @c network.ring_fix.gate: "sigma" (the frozen gate, default) or "odds" (the log-odds of N1 and of the
        /// wide lane at least ln 1e6, the fraction bound kept).
        std::string gate{ "sigma" };
        /// @c network.ring_fix.truth_root: a simulator fixture whose truth audits every held integer in the frame of
        /// its epoch (simulation only; default empty).
        std::string truth_root{};
        /// @c network.ring_fix.oracle_until_s: an oracle phase of this many seconds from the first epoch, during which
        /// every chord with a true integer is held at it (simulation only, needs truth_root; default 0, none).
        double oracle_until_s{ 0.0 };
        /// @c network.ring_fix.audit_frame_file: a frame-target file (station,sat,signal,frame_int,...)
        /// against which every held integer is audited each epoch (simulation only; default empty).
        std::string audit_frame_file{};
        /// @c network.ring_fix.pairs: the pair families the ring fix considers, as "<constellation>:<signal>/<signal>"
        /// ("E:L1X/L5X"); a link of another family is never decided or held.  Empty (default): every family.
        std::vector<std::string> pairs{};
        /// @c network.ring_fix.wl_frac_max: a bound on the wide lane's fraction at the decision (cycles, in (0, 0.5));
        /// 0 (default): no bound.
        double wl_frac_max{ 0.0 };
        /// @c network.ring_fix.wl_window_test: a decision's wide lane is tested with the variance its own arc shows:
        /// five windows of the single-epoch lanes since the ambiguities were born (Student's t, four degrees of
        /// freedom), scored together with the ionosphere-free row; the pair must beat every other one by the odds of
        /// @c wl_window_level.  "count" forms and counts it beside the decision and changes nothing; "refuse" refuses
        /// what does not pass (cause wl_window) and asks again at the next epoch.  Needs rule "gated" or "log".
        /// "off" (default): not formed, byte-identical.
        std::string wl_window_test{ "off" };
        /// @c network.ring_fix.wl_window_level: the wrong lanes accepted in 1,000 decisions, in (0, 1000); the odds
        /// asked for are 1,000 over it.  Default 1.  Read only with @c wl_window_test on.
        double wl_window_level{ 1.0 };
        /// @c network.ring_fix.sigma_scale: the odds gate computes the log-odds of N1 and of the wide lane with this
        /// factor times their formal sigmas (in [1, 100]; needs gate "odds").  1 (default): the formal sigmas.
        double sigma_scale{ 1.0 };
        /// @c network.ring_fix.max_frac_cyc: the gate's bound on the fraction of the ionosphere-free N1 (cycles,
        /// default 0.20, the frozen value); in (0, 0.5].  0.5 is no bound: the odds (or the sigma bound) decide
        /// alone.  The default reproduces the frozen rule exactly (card RFB).
        double max_frac_cyc{ 0.20 };
        /// @c network.ring_fix.code_event_window_s: no decision on any link of a satellite within this many seconds
        /// after its code reference moves (the ionosphere-free pin pair is re-selected) or its code datum re-seeds.  The
        /// level that only code holds then re-converges, and a wide-lane decision taken on it can land one lane off
        /// while its float looks clean.  Links already held are kept: they were decided on the level before the move.
        /// 0 (default): no such window.
        double code_event_window_s{ 0.0 };
        /// @c network.ring_fix.event_window_s: the damage gate's event window (s, in [0, 86400]): no decision on a link
        /// whose carry was re-levelled, latched, released or a tree link within it, or that has not been a chord with a
        /// float for all of it; also the time a crossing record waits for re-validation.  600 (default): the value the
        /// rule was frozen with (the time-window row "ring fix event window").
        double event_window_s{ 600.0 };
        /// @c network.ring_fix.persist_epochs: consecutive candidate epochs at which a link must pass the gate with the
        /// same integers before it is decided (in [1, 1000]); also the agreements that re-validate a crossing record and
        /// the epochs a cascade's third integer must stand.  10 (default): the frozen value (the time-window row "ring
        /// fix persistence").
        int persist_epochs{ 10 };
        /// @c network.ring_fix.rehost_keep_carry: a chain re-host onto a link the ring fix holds, whose carry sits on
        /// the held integer (within 1e-4 cycle), keeps the moved side's carries: the new tree edge takes the held
        /// integer at a step of 0, and the moved side's carried arc entries, receiver phase biases and satellite phase
        /// biases stay as they are instead of being released.  A re-host onto an arc that is not held, held but
        /// latched or with its monitor tripped, or held with its carry off the integer (decided the epoch before), is
        /// released as before.  False (default): every re-host is released.
        bool rehost_keep_carry{ false };
        /// @c network.ring_fix.max_decisions_per_epoch: under the order certain, at most this many links are decided
        /// per epoch, the highest log-odds of N1 first; the others are refused with the cause cap and keep their
        /// persistence count.  0: no cap.  Default 3, the value set when a wrong decision was still expected.
        int max_decisions_per_epoch{ 3 };
        /// @c network.ring_fix.settled_flags: the stream says which satellite signals are settled.  On every emitted
        /// phase-bias record of a held family (a pair of network.ring_fix.pairs) signal_integer is 1 only while the
        /// satellite is reached from its tree's datum receiver through held links and tree edges that entered the
        /// tree as held links, and wide_lane_integer is 1; on a record of no held family both are 0.  False
        /// (default): the records carry the flags as before.
        bool settled_flags{ false };
        /// @c network.ring_fix.unsettled_steps: an unsettled signal declares itself at every emission.  For each held
        /// family and satellite, while the family's two signals are not both flagged settled, both signals' phase
        /// discontinuity counters step at every emission, and once more at the first emission at which both are
        /// flagged after one at which they were not; while both stay flagged only the other rules step them.  A level
        /// that is not tied to the network's integers is not continuous, and the stream then says so; a user that
        /// restarts an ambiguity at an increment needs no change.  Needs settled_flags.  False (default): no such steps.
        bool unsettled_steps{ false };
        /// @c network.ring_fix.unsettled_steps_unheld: the unsettled steps of the signals of no held family.  A phase
        /// signal that belongs to no family of network.ring_fix.pairs is never settled, so its phase discontinuity
        /// counter steps at every emission (with a baseline), as a held family's unsettled signals do.  Needs
        /// unsettled_steps.  False (default): such signals are stepped by the other rules only.
        bool unsettled_steps_unheld{ false };
        /// @c network.ring_fix.continuity_guard_cyc: the stream's continuity guard (card NRF part 10, section 89).
        /// Per held family and satellite the emitter forms the satellite's ionosphere-free level in narrow-lane cycles
        /// from its own records (clock, the two phase biases, the two code biases of the same bands) less the family's
        /// running median epoch-to-epoch step; while both signals stay flagged and neither counter steps, a level that
        /// moves from its value at the run's start by more than this many cycles lowers both flags for
        /// continuity_guard_hold emissions (the unsettled steps then step both counters).  A user that waits for the
        /// flags then never fixes on a level the stream calls continuous while it moves.  0 (default): off.  Needs
        /// unsettled_steps; in (0, 1].
        double continuity_guard_cyc{ 0.0 };
        /// @c network.ring_fix.continuity_guard_hold: emissions for which a tripped satellite's two flags stay lowered
        /// (default 20); in [1, 1000].  Read only with continuity_guard_cyc.
        int continuity_guard_hold{ 20 };
        /// @c network.ring_fix.continuity_guard_min_run: emissions of a run before the guard compares its level
        /// (default 4); in [1, 100].  Read only with continuity_guard_cyc.
        int continuity_guard_min_run{ 4 };
        /// @c network.ring_fix.settled_rule: which satellites the settled flags flag.  "root" (default): those
        /// reached from their tree's datum receiver through held links and tree edges that entered as held links.
        /// "largest": the largest set of a family's satellites mutually tied through those links, whatever receiver
        /// roots it, once it holds at least 4 satellites; the incumbent set is kept until another holds 2 more.  Needs
        /// settled_flags.
        std::string settled_rule{ "root" };
        /// @c network.ring_fix.settled_wait_emissions: the wait on the settled flag's raise.  A satellite the rule puts
        /// in a family's set is flagged only from its (N+1)-th consecutive emission in the set; the count restarts when
        /// it leaves the set or the family's tree is absent.  With network.ring_fix.unsettled_steps its signals step at
        /// every emission of the wait and take the settling step at the delayed raise.  The rule's own set (rule L's
        /// incumbent and hysteresis) is not changed.  Needs settled_flags when above 0.  0 (default): no wait.
        int settled_wait_emissions{ 0 };
        /// @c network.ring_fix.reattach: the re-attachment of untied satellites (card NRF part 12, section 102).
        /// After each epoch's settled flags, a satellite of a held family's tree that is not settled and holds no tie
        /// (no held chord, no certified tree edge) for 1 800 s, with at least 3 candidate links whose receivers are in
        /// the flagged piece (and not below the satellite in its tree), whose floats passed the decision's window with
        /// an ionosphere-free sigma of at most 0.10 cycle, and whose fractions agree (circular standard deviations at
        /// most 0.08 cycle ionosphere-free and 0.10 cycle wide lane) on a common offset of at least 0.10 cycle
        /// ionosphere-free or 0.15 cycle wide lane, has its tree edge moved at the next election onto the candidate
        /// nearest their medians, in every band of the family: an ordinary re-host (the new host link's rounded float,
        /// an unknown step); no integer is decided, and the satellite is not moved again for 3 600 s (section 102.2).
        /// Events and run-end counters at both edges.  Needs settled_flags.  False (default): off, byte-identical.
        bool reattach{ false };
        /// @c network.ring_fix.nn_guard: the near-null guard (card NRF section 108).  Each held Galileo E1/E5a chord
        /// keeps a moving average of the geometry-free and ionosphere-free combinations of its two post-fit code
        /// residuals; after each solve, centred on its satellite's family and then its receiver, a deviation within
        /// nn_guard_tol_gf_m of k near-null steps (k (4 lambda2 - 3 lambda1), about 0.448 m) with the ionosphere-free
        /// deviation within nn_guard_max_if_m moves the chord's pair by -k (3, 4) and re-opens its carried entries; a
        /// second flag during the same hold releases it.  Tree edges are not moved.  Events and run-end counters.
        /// False (default): off, byte-identical.
        bool nn_guard{ false };
        /// @c network.ring_fix.nn_guard_min_epochs: the guard's moving-average length and the epochs a chord is held
        /// before it is checked (default 60); in [10, 2880].  Read with nn_guard or entry_revalidate.
        int nn_guard_min_epochs{ 60 };
        /// @c network.ring_fix.nn_guard_tol_gf_m: the fit tolerance of the geometry-free deviation to k near-null steps
        /// (metres, default 0.12); in (0, 0.22).  Read only with nn_guard.
        double nn_guard_tol_gf_m{ 0.12 };
        /// @c network.ring_fix.nn_guard_max_if_m: the bound on the ionosphere-free deviation (metres, default 0.30);
        /// above 0.  Read with nn_guard or entry_revalidate.
        double nn_guard_max_if_m{ 0.30 };
        /// @c network.ring_fix.entry_revalidate: a held link that enters the tree is re-validated before its integer is
        /// taken as a known step across the cut (card NRF section 111; section 109's point 4).  One function owns the
        /// decision (@c ringFixEntryVerdict): an entry link whose arcs came back across a gap this epoch, or a returning
        /// satellite's, is a known step only when the gap re-entry test measured the link's own held pair across the gap
        /// and found no shift; a Galileo E1/E5a entry whose near-null signature (the moving averages of the guard's code
        /// residuals, centred) sits at a whole step with an ionosphere-free deviation within nn_guard_max_if_m is
        /// refused as well.  A refused entry's step is unknown, as the chain's returning row declares, and the held
        /// links crossing the cut are released.  Events and run-end counters.  False (default): off, byte-identical.
        bool entry_revalidate{ false };
        /// @c network.ring_fix.resume_response: the response of a held link to a tracking break of its own station and
        /// satellite (the gap resumption records of the slip layer, final after PASS A).  "off" (default): none, the
        /// release step's causes as before, byte-identical.  "release": a resumption whose level is shifted or not
        /// measured on the link's pair (or on one of its signals) releases the hold in its epoch, before PASS B, cause
        /// resume.  "revalidate": it suspends the hold (not held, carried entries re-opened, the integers kept) until
        /// the link's own float passes the gate at them for the persistence count (held again), passes at other
        /// integers, or a frozen number of decision epochs pass.  A clean measured resumption keeps the hold under
        /// both.  Events at both edges and run-end counters.
        std::string resume_response{ "off" };
        /// @c network.ring_fix.network_stop_s: a time without any epoch longer than this is a tracking gap for every
        /// held link (seconds; network/ar/RingFixStop.hpp).  The slip layer's resumption records need a missed processed
        /// epoch, and a stop of the whole network (a hole in the file that sets the epochs, a stopped stream, a restart)
        /// processes none, so resume_response alone does not see it.  At the first epoch after such a stop every held
        /// link takes the reading unmeasured and that response, before the election; the held cascade links are released
        /// with them, and no former tree edge is held at its old target.  Set it above the network's epoch interval; 300 s
        /// is where the wind-up accumulation restarts.  Needs resume_response.  In [60, 86400]; 0 (default): off,
        /// byte-identical.  Events and a run-end line.
        double network_stop_s{ 0.0 };
        /// @c network.ring_fix.network_stop_test_level: the second answer to such a stop, in place of the resume response
        /// (network/ar/RingFixStopTest.hpp): the held integers are kept, suspended at the first epoch back and tested together
        /// on their joint covariance in that epoch's solve.  One arc at a time is tested at this level (a chi-square of one
        /// degree of freedom per band): a named link is released, a named tree edge gives up its pins and is unseated by the next
        /// election while its links stay, and the accepted links are in the epoch's solution.  The carried satellite phase biases are left out of that epoch, and after a stop longer
        /// than the leveling carry's horizon the ionosphere-free slip detectors start anew (their difference would span the
        /// stop).  A satellite clock the stop alone made too old for the clock anchor is held again after its first in-band
        /// epoch, not after @c network.clock_anchor_recouple_epochs (ringFixStopReleasedClock).  At a station where an arc is
        /// named, a link on which a slip could have been missed (kRingFixStopProvenPower) is released with it.
        /// Needs @c network_stop_s, @c network.stop_windup_walk (accumulators that restart together put whole cycles
        /// on dozens of arcs, which the test cannot sort out), @c network.raim_within_epoch (its capture is what the epoch
        /// is solved again from) and the chain's slip row, which unseats the edge.  In (0, 0.1]; 0 (default): off, byte-identical.  Events, counters and a run-end line.
        double network_stop_test_level{ 0.0 };
        /// @c network.ring_fix.network_stop_test_stations: that test asks the stations as well whether they moved
        /// (network/ar/RingFixStopStation.hpp).  Without it an earthquake inside the stop is put down to slipped arcs and wrong
        /// links stand.  A displaced station is an alternative beside an arc that is off by whole cycles: chi-square over the
        /// directions in which the integers know its displacement within @c network.station_open_sigma_h_m, at the stop's part of
        /// @c network.station_open_move_false_per_day shared by the held stations.  A station named is opened in the epoch's last
        /// solve as route A of the earthquake response opens one.  It keeps its integers, unless an arc of its own is named as
        /// well, and gives up those on which a slip could have been missed with the displacement unknown.  Route A does not ask
        /// at such an epoch; route D (@c network.station_open_move) reads the moves over the stop before the solve, and the
        /// stations it opens are taken as moved.  No number of its own.  Needs
        /// @c network_stop_test_level above 0, @c network.station_open_response and @c network.station_open_sigma_u_m above 0.
        /// Default false: byte-identical.
        bool network_stop_test_stations{ false };
        /// @c network.ring_fix.window_monitor: the windowed residual monitor of held links, measure only (card NRF
        /// section 132): on every held link the scaled sums in the robust scale of the other links of its class over
        /// the trailing hour (station class and network receiver class), the fixed forms O2b, O1 and O2a beside them,
        /// and the station and satellite disturbance shares; network_ring_fix_window.csv and RINGFIX window_open /
        /// window_close events, counters at both edges.  Nothing is released and no product changes.  False
        /// (default): off, byte-identical.
        bool window_monitor{ false };
        /// @c network.ring_fix.lock_alarm: the lock alarm, measure only (network/ar/RingFixLock.hpp).  Every epoch,
        /// on the float (not held) links of the pair families: a satellite with at least 8 of them is LOCKED when the
        /// circular mean of their signed fractions n_if - n1 is 0.2 cycle or more from an integer, 80 % of them lie
        /// within 0.1 cycle of that mean and 80 % exceed 3 times their stated sigma: every float of the satellite
        /// off by one common fraction that its sigma calls impossible (a satellite level locked by the first holds of
        /// the others).  RINGFIX lock_on / lock_off events at both edges, the count and the satellites in the live
        /// record ("lock"), a run-end line.  Nothing is released and no product changes.  False (default): off,
        /// byte-identical.
        bool lock_alarm{ false };
        /// @c network.ring_fix.level_agreement: a satellite's level follows its free links when they agree
        /// (network/ar/RingFixLevelAgreement.hpp).  A satellite that one station ties to the network takes that
        /// station's error as its phase level and keeps it through a change of the tie.  When 5 or more of its free links,
        /// 3 times its held ones or more, agree within 0.10 cycle on a common fraction over 0.15 cycle and 3 stated sigmas
        /// for 10 minutes, the next election hangs it on the link nearest that fraction by a known step that its carried
        /// values take; its held links are decided again, its old tie keeps no integer, receivers get the discontinuity
        /// mark; not again within 90 minutes.  While a datum receiver is in question, votes that rest on it count neither
        /// for a move nor against one (network/ar/RingFixLevelGuard.hpp).  Needs @c network.phase_datum_eq34_family "pair",
        /// @c network.phase_datum_eq34_carry_shift, the rows "kept" and "rehost" and @c network.disc_step_class_pairs;
        /// refused together with @c reattach.  False (default): off, byte-identical.
        bool level_agreement{ false };
        /// @c network.ring_fix.open_level_unsettled: receivers are told of an open satellite level
        /// (network/ar/RingFixOpenLevel.hpp).  After a move of the level agreement the neighbours that still stand off
        /// keep their settled flags, and a receiver on them is drawn off by centimetres.  With this key such a satellite is
        /// not flagged settled: while the level agreement's guard has it on its open list, from the family's first move under
        /// that guard; where no guard stands, within the rule's 5,400 s after a move of the family, when at least five free
        /// links have stood for two minutes on a common fraction over 0.15 cycle, until that fraction is back.  The flag
        /// rises after network.ring_fix.settled_wait_emissions.  No level, no integer and no tie changes; the receivers that
        /// prove a station's place inside the network read the flag as well.  Events at both edges and a run-end line.  Needs level_agreement and settled_flags.  False (default): off, byte-identical.
        bool open_level_unsettled{ false };
        /// @c network.ring_fix.link_iono_screen: the link ionosphere screen (network/ar/RingFixScreen.hpp).  Every
        /// epoch, the slant ionosphere of every link with a whole pair (held, a tree edge, or about to be decided, at
        /// the pair it would take) against the surface of its neighbours on the same satellite, the link left out of the
        /// fit and of its scale: Student's t on the epoch alone.  A link is named when zero is refused and a whole step
        /// of its pair is not (Galileo E1/E5a 0.565 m, the pair (3, 4), which the ionosphere-free phase cannot see).  A
        /// named decision is refused, a named hold released by the monitor's path, a named tree edge cut at the next
        /// election; no pair is moved.  A link whose neighbours are too far for a step to show is not tested, so a
        /// global network is left as it is.  RINGFIX screen_refuse / screen_release / screen_cut events, a run-end
        /// report.  Needs rule "gated", order "certain" and the chain's slip row.  False (default): off, byte-identical.
        bool link_iono_screen{ false };
        /// @c network.ring_fix.link_iono_screen_false_per_day: the refusals of zero a day accepted over the whole
        /// network with nothing wrong.  An epoch's level is its share of the day by the seconds since the epoch before,
        /// divided among the links it tests, so the rate is the same at every epoch interval and network size.  Default
        /// 1.6: 1e-6 a link and epoch on 45 stations at 30 s.  Above 0.  Read only with link_iono_screen.
        double link_iono_screen_false_per_day{ 1.6 };
        /// @c network.ring_fix.link_iono_screen_refuse_at_zero: a pair about to be decided is refused as soon as zero is
        /// refused and a whole step of the pair fits, also where the epoch's scatter cannot tell half a step (there the
        /// screen leaves the link untested, and it is decided).  What else a named link has to pass stays: the same with
        /// any one other link of its station or satellite let go, and most of their links standing.  Held links and tree
        /// edges are named as without it.  Read only with link_iono_screen.  False (default): off, byte-identical.
        bool link_iono_screen_refuse_at_zero{ false };
        /// @c network.ring_fix.sign_release: the sign release of held links (card HLA).  The window monitor forms, on
        /// every held link, the narrow-lane projection of its two post-fit phase residuals, its trailing 30-minute
        /// mean within the hold and z against the robust scale of the other held links' means of its elevation band
        /// over the trailing hour; |z| above 5 at 20 consecutive held epochs, on a hold decided at
        /// sign_release_min_frac or more, sets the residual monitor's trip with the sign as trigger (release cause
        /// monitor, no new cause).  The released integers are refused for 60 minutes (refusal "barred"), followed
        /// through the chain's re-expressions; a new decision on them marks the link physical for the rest of its
        /// arc, where the sign no longer acts.  RINGFIX sign_open, release (form=sign), bar_end, hold (after_sign) and
        /// sign_physical events; run-end counters.  Runs without network.ring_fix.window_monitor (whose forms stay
        /// off).  False (default): off, byte-identical.
        bool sign_release{ false };
        /// @c network.ring_fix.postfit_monitor (card PSF): the held-link post-fit monitor in place of the fixed 30 mm
        /// for 4 epochs: two robust tests of a held link against the other held links of the same epoch (its
        /// ionosphere-free post-fit residual and its 10-epoch level; Student's t from the pooled cross-section), a
        /// level shared by a station named a station event.  Default false (the fixed monitor, byte-identical).
        bool postfit_monitor{ false };
        /// @c network.ring_fix.settle_test (card PSF, item a): a decision waits while its float is still moving: the
        /// float's change over the persistence run against what two nested estimates of a constant allow, tested
        /// against the same epoch's other candidates (Student's t from the pooled cross-section, alpha 1e-2).
        /// Default false (no wait, byte-identical).
        bool settle_test{ false };
        /// @c network.ring_fix.sign_release_min_frac: the least decision fraction (|n_if - n1| of the gate at the
        /// decision) on which the sign release acts (default 0.10; 0 acts on every hold); in [0, 0.5].  Read only with
        /// sign_release.
        double sign_release_min_frac{ 0.10 };
        /// @c network.ring_fix.trace_sign: the sign statistic's per-epoch trace, measure only
        /// (network_ring_fix_sign.csv).  Per held link and epoch: the narrow-lane projection b of its two post-fit
        /// phase residuals, its trailing 30-minute mean, the elevation-band scale and z that the sign release reads,
        /// and beside them the robust scales of the same means over the other held links of the station class and of
        /// the network receiver class (1.4826 times the median |mean| over the trailing hour, at least 3 other links,
        /// no floor).  Nothing is released by it and no product changes.  Read only with sign_release.  False
        /// (default): no file, byte-identical.
        bool trace_sign{ false };
        /// @c network.ring_fix.tree_edge_test: a tree edge of the chain scored against the float chords that
        /// cross it (card TET).  "off" (default): not run, byte-identical.  "flag": the score, the flag and its
        /// events, measure only.  "cut": the flagged edge with the largest n x s of its family is cut at the next
        /// election (cause tree_edge_split) and the link returns as a chord.
        std::string tree_edge_test{ "off" };
        /// @c network.ring_fix.nn_monitor: the near-null signature as a measure-only monitor (the queue's item N3 after
        /// card NRF section 108.2): every held Galileo E1/E5a chord's centred code signature (the guard's moving averages
        /// over nn_guard_min_epochs and its verdicts) is tallied where it sits at a whole near-null step with the
        /// ionosphere-free deviation within nn_guard_max_if_m; RINGFIX nn_monitor_on / nn_monitor_off events at each
        /// episode's edges and a run-end table; nothing is moved or released (products identical).  False (default):
        /// off, byte-identical.
        bool nn_monitor{ false };
        /// @c network.ring_fix.nn_families: the pair families, besides Galileo E1/E5a, whose held chords the near-null
        /// signature reads (the guard, the monitor and the entry re-validation), as "<constellation>:<signal>/<signal>"
        /// with the shorter wavelength first ("C:L2I/L6I").  A listed family's near-null pair (a, b) is the one of the
        /// smallest ionosphere-free phase error from its two wavelengths (BeiDou B1I/B3I: (13, 16), a code
        /// geometry-free step of 16 lambda2 - 13 lambda1, about 1.285 m), and the guard moves such a chord by -k (a, b);
        /// Galileo E1/E5a keeps (3, 4).  Read with nn_guard, nn_monitor or entry_revalidate.  Empty (default): Galileo
        /// E1/E5a only, byte-identical.
        std::vector<std::string> nn_families{};
        /// @c network.ring_fix.nn_guard_release: the release form of the guard (the queue's item N4, card NRF section
        /// 115): a chord the guard flags is released at its first flag (its hold dropped, its integer never moved),
        /// in place of the move by -k (3, 4).  Read only with nn_guard.  False (default): the move, byte-identical.
        bool nn_guard_release{ false };
        /// @c network.ring_fix.held_first_by_life: the held-first walk tries the held arcs by remaining life (the
        /// queue's item N2, card NRF section 116, after section 106.5): among the held arcs from the attached
        /// vertices to an unattached one, the arc of the most remaining life is taken (its satellite's elevation at
        /// the station, plus 90 degrees while rising; a slipped arc last; the walk's own order on a tie), so a setting
        /// satellite is re-hosted onto the held link it keeps longest.  Read only with held_first.  False (default):
        /// the first held arc in the walk's order, byte-identical.
        bool held_first_by_life{ false };
        /// @c network.ring_fix.form_configured_pairs: the chord table forms every family of network.ring_fix.pairs on
        /// an arc that tracks both its signals, beside the rule that pairs every band-1 signal with the arc's
        /// lowest-digit signal of another band, so that a family of a third band has chords.  Needs the pairs.  False
        /// (default): that rule alone.
        bool form_configured_pairs{ false };
        /// @c network.ring_fix.cascade: a third signal's integer from a held pair, as "<constellation>:<signal 1>/
        /// <signal 2>><signal 3>" ("G:L1C/L2W>L5Q", "E:L1C/L5Q>L7Q", "G:L1C/L2W>L1W").  On every link the pair
        /// holds, the third signal's integer is decided from the pair's integer of its reference (the pair's signal on
        /// the third's band, else the one nearest in frequency) and their float difference, then held as the pair's
        /// are; the third signal is decided by its cascade only, never by a pair.  With it the settled flags are kept
        /// per family.  Each entry's pair must be one of network.ring_fix.pairs, and its third signal in none of them.
        /// Empty (default): no cascade.
        std::vector<std::string> cascade{};
        /// @c network.ring_fix.cascade_tree: a cascade's third band grows its tree on its pair's forest.  The chain's
        /// walk of the third band takes first the arcs that are tree edges of both bands of the pair, then the links
        /// the pair holds (those already in the band's tree before the others), and only then the band's own
        /// incumbents and new edges, so that the band's tree paths close over arcs whose slant ionosphere the pair's
        /// integers fix and the cascade's float difference keeps its extra-wide-lane precision.  Needs
        /// network.ring_fix.cascade.  False (default): the third band's tree as built.
        bool cascade_tree{ false };
        /// @c network.ring_fix.cascade_log: the cascades decide and trace, never hold.  A link whose third-signal integer
        /// passes the gate for the persistence is traced as "would_hold" at every such epoch (with truth on the
        /// simulator) and never enters the hold table, so the third signal stays float.  For a read of the would-be
        /// decisions on observed data.  Needs network.ring_fix.cascade.  False (default): the cascades hold.
        bool cascade_log{ false };
        /// @c network.ring_fix.cascade_rehost_keep: a chain re-host of a cascade's third band onto a link the cascade
        /// holds, whose third-signal carry sits on the held integer, takes it at a step of 0 and keeps the moved side's
        /// carries, as network.ring_fix.rehost_keep_carry does for the pairs' held links; the held cascade links across
        /// it are not released.  Needs network.ring_fix.cascade.  False (default): every re-host of a third band is a
        /// cut release.
        bool cascade_rehost_keep{ false };
        /// @c network.ring_fix.cascade_cut_certify: a cut of a cascade's third band (a re-host of its tree that the
        /// chord table cannot certify, which releases every held cascade link crossing the moved side) is certified
        /// from those crossing links.  They are released at the cut as without the option (their carries re-open);
        /// after the epoch's solve each one's float difference departs from its held integers by
        /// d_i = (f_ref - f_3) - (n_ref - n_3) cycles.  Their weighted mean k (weights 1 / (sigma_i s)^2, with s =
        /// network.ring_fix.sigma_scale) is the moved side's step.  The cut is certified when at least two links are
        /// read, the step 0 against the nearest other integer passes the cascade gate's log-odds at the pair's level
        /// (ln 1e6) and the links agree (the chi-square of d_i - k at network.ring_fix.cascade_consistency_alpha).
        /// Certified: every link read is held again at once at its integers, with no persistence wait; otherwise they
        /// stay released.  Both edges are RINGFIX events naming the cut's links, k, its standard error and the
        /// statistics, counted at run end.  Needs network.ring_fix.cascade and cascade_consistency_alpha.  False
        /// (default): a cut releases the crossing links.
        bool cascade_cut_certify{ false };
        /// @c network.ring_fix.cascade_gate: the cascade's decision test.  "fraction" (default): the frozen gate, the
        /// float difference's fraction at most 0.10 cycle and its log-odds over the formal sigma at least ln 1e6.
        /// "odds": the log-odds alone, at the pair's level (ln 1e6), with no fraction bound (a large fraction with a
        /// small sigma is what the odds refuse).  Needs network.ring_fix.cascade.
        std::string cascade_gate{ "fraction" };
        /// @c network.ring_fix.cascade_settle_test: the settle test as the cascade's wait, on the cascade's links only:
        /// a cascade decision that reaches its persistence waits while its float difference's change over the run,
        /// against what two nested estimates of a constant allow, stands out of the same epoch's other cascade
        /// candidates (Student's t from the pooled cross-section, alpha kRingFixSettleAlpha, as the pair's
        /// network.ring_fix.settle_test).  The pair's links are untouched.  Needs network.ring_fix.cascade.  Default
        /// false (no wait, byte-identical).
        bool cascade_settle_test{ false };
        /// @c network.ring_fix.cascade_postfit_monitor: the held-link post-fit monitor in its t form as the cascade's
        /// release, on the cascade's links only: the held third signals' post-fit residuals and their levels against
        /// the epoch's other held third signals (ringFixPostfitTiers, the pair's network.ring_fix.postfit_monitor
        /// test), in place of the fixed 30 mm for 4 epochs, which stays the fallback when the cross-section is not
        /// usable.  The pair's links are untouched.  Needs network.ring_fix.cascade.  Default false (byte-identical).
        bool cascade_postfit_monitor{ false };
        /// @c network.ring_fix.cascade_consistency_alpha: the integer-consistency test on the cascade's links, its
        /// two-sided level.  A float difference whose fraction over its formal sigma (times sigma_scale) exceeds the
        /// standard normal's upper alpha/2 quantile is refused (cause consistency): under the gate's own model the
        /// fraction is N(0, sigma^2) about the true integer, so a larger one says the model does not explain the float.
        /// The formal sigma is known to be small on this engine, so the test also refuses right decisions; its counts
        /// say how many.  0 (default): no test (byte-identical).  Needs network.ring_fix.cascade.
        double cascade_consistency_alpha{ 0.0 };
        /// @c network.ring_fix.mask_slip_arc: simulation only (needs truth_root), "<station>:<satellite>": the
        /// producer's slip flags of that arc are masked at @c mask_slip_tow, so its phase steps under a hold with no
        /// latch (the residual monitor's path).  Empty (default): no mask.
        std::string mask_slip_arc{};
        /// @c network.ring_fix.mask_slip_tow: the GPS time of week (s) of the masked epoch (needs mask_slip_arc).
        double mask_slip_tow{ -1.0 };
        /// @c network.ring_fix.mask_slip_epochs: the number of epochs masked from @c mask_slip_tow (default 1).
        int mask_slip_epochs{ 1 };
    };

    /**
     * @brief One process-noise class of the satellite phase bias: the satellites of one block and one band
     *        take their own random-walk rate (@c network.sat_phase_bias_q_classes).
     *
     * A satellite belongs to the class when its constellation letter is @ref system and its antenna file's
     * block type at the run's start (the ATX entry, e.g. "BLOCK IIF") equals @ref block; a phase-bias column
     * belongs to it when its signal's band digit is @ref band.  Every other column keeps
     * @c filter.process_noise.sat_phase_bias_q.
     */
    struct NetworkPbQClass {
        char        system{ 'G' };   ///< Constellation letter ("G").
        std::string block{};         ///< ATX block type, exactly as the antenna file writes it ("BLOCK IIF").
        char        band{ '5' };     ///< RINEX band digit of the signal ('5').
        double      q_m2ps{ 0.0 };   ///< The class's random-walk rate (m^2/s), > 0.
    };

    /**
     * @brief One rate class of the satellite clock anchor: the satellites of one block, or the satellites named,
     *        take their own anchored random-walk rate (@c network.clock_anchor_q_classes).
     *
     * A class names either a block (@ref system and @ref block: every satellite of that constellation whose
     * antenna file's block type at the run's start matches, compared without spaces and in upper case) or a list
     * of satellites (@ref sats, e.g. "G27"), never both.  A satellite named in a list takes the first list naming
     * it; else the first block class whose block it has; else @c network.clock_anchor_q.  The rate replaces
     * @c network.clock_anchor_q wherever the anchor reads it for that satellite: the anchored fold, the pinned
     * pivot's walk in the pivot frame and the clock-level monitor's contrast.
     */
    struct NetworkClockQClass {
        char                     system{ 'G' };   ///< Constellation letter of a block class ('G'); unused for a list.
        std::string              block{};         ///< ATX block type of a block class ("BLOCK IIR-M"); empty for a list.
        std::vector<std::string> sats{};          ///< The satellites of a list class ("G27"); empty for a block class.
        double                   q_m2ps{ 0.0 };   ///< The class's anchored random-walk rate (m^2/s), > 0.
    };

    /**
     * @brief One station born at its own sigmas under the station position prior
     *        (@c network.station_position_sigma_by_station; network/carry/StationPositionPrior.hpp).
     *
     * The station's east, north and up offsets are born at 0 under these sigmas instead of the network's
     * (@c network.station_position_sigma_h_m and @c network.station_position_sigma_u_m): a station whose
     * coordinate is known to be wrong is opened so that the data can move it.  The station is out of the frame
     * condition's set: its change does not enter the mean that the condition removes, so its learning moves the
     * other stations not at all (the mean is still removed from it, so it stays in the network's frame).
     *
     * With a start time (@c from_tow_s at or above 0) the station is opened during the run: until then it is
     * carried as every other station (the network's sigmas, in the frame set); at the first epoch at or after
     * the start time each carried axis's variance grows once by the station's own sigma squared (a step of
     * unknown size, the cross terms kept) and the station leaves the frame set.  An axis born after the start
     * time is born at the own sigma.
     */
    struct NetworkStationPositionSigma {
        std::string station{};          ///< The station's name, as in @c network.stations.
        double      sigma_h_m{ 0.0 };   ///< Its birth sigma of the east and north offsets (m), each axis, > 0.
        double      sigma_u_m{ 0.0 };   ///< Its birth sigma of the up offset (m): > 0, or 0 when the network holds up.
        /// The second of the GPS week from which the station is opened (the entry's optional "from_tow",
        /// 0 to 604800, on the scale of network.inject's "tow"), in the week of the run's first epoch; a second
        /// before the run's first epoch in that week opens it from the start.  Below 0 (the field absent): opened
        /// from the run's first epoch.
        double      from_tow_s{ -1.0 };
    };

    /**
     * @brief The in-run estimate of each satellite's band-5 phase-bias drift (@c network.sat_phase_bias_drift.*;
     *        network/carry/PhaseBiasDrift.hpp).
     *
     * Per GPS satellite, from its own data: the change over @ref window_s of the three-carrier combination free
     * of geometry and first-order ionosphere, mean over the stations that see it continuously, tested against
     * white phase noise at the stated sigma (@c filter.measurement_noise.phase_std_m; the scatter over stations
     * replaces it when larger) at the two-sided @ref level.  A satellite that rejects enters the drifting
     * state: its band-5 phase-bias column takes the measured rate instead of the stiff
     * @c filter.process_noise.sat_phase_bias_q; a satellite that shows no drift keeps the stiff rate.  Off
     * (default): nothing is formed, byte-identical.
     */
    struct NetworkPbDriftConfig {
        bool   enable{ false };     ///< @c network.sat_phase_bias_drift.enable.
        /// @c network.sat_phase_bias_drift.window_s: the lag of the change (s), > 0.  Default 1800: the lag at which
        /// the Block IIF band-5 drift stands well above Block IIIA's floor in the network median of the
        /// combination (card L5T addendum 2: 14.4 against 5.6 mm at 30 min, 7.7 against 4.2 mm at 15 min).
        double window_s{ 1800.0 };
        /// @c network.sat_phase_bias_drift.level: two-sided level of each satellite's test at each epoch, in
        /// (0, 0.5).  Default 1e-6: about one false entry in ten days of 32 satellites at 30 s (an evaluation per
        /// satellite and epoch; the windows overlap, so fewer).
        double level{ 1.0e-6 };
    };

    /**
     * @brief Which epochs the network's file source schedules (@c network.epoch_schedule;
     *        network/driver/EpochSchedule.hpp, rinex/MultiRinexSync.hpp @c SyncSchedule).
     */
    enum class NetworkEpochSchedule {
        DatumStation, ///< (default) the clock datum station's epochs: an epoch its file lacks is not scheduled, whatever the other stations hold; the schedule before the key, byte-identical.
        Union         ///< The datum station's epochs, built as before, and the grid epochs it lacks that at least epoch_schedule_min_stations producer stations hold.
    };

    struct NetworkConfig {
        std::vector<StationConfig> stations;  ///< Peer stations (>=2); each needs a known ECEF (held fixed).
        NetworkInjectConfig inject;           ///< Event-harness fault injector (network.inject.*; absent => off, byte-identical; docs/record/SPEC_event_harness.md).
        std::string clock_datum_station;      ///< Pivot receiver whose clock defines network time ("" => first station).
        std::string clock_datum_satellite;    ///< Optional reference satellite pinned for the clock gauge ("" => auto: highest-elevation tracked, per constellation).
        double epoch_sync_tolerance_s{ 0.01 };///< Max time-tag difference when matching epochs across stations.
        /// @c network.epoch_schedule (@ref NetworkEpochSchedule): the file source's schedule.  Default
        /// @c DatumStation, the schedule before the key.  @c Union needs the eq34 chain or the prioritized
        /// phase datum (the loader refuses it otherwise: the legacy single-pivot datum skips an epoch without
        /// the datum station); under @c network.streaming it is inert (the live aligner's own rule is
        /// @c network.streaming.require_datum_station).
        NetworkEpochSchedule epoch_schedule{ NetworkEpochSchedule::DatumStation };
        /// @c network.epoch_schedule_min_stations: the union schedule's floor, the producer stations a grid epoch
        /// without the clock datum station needs to be scheduled (default 2, the streaming front end's floor);
        /// at least 1.  Read only under @c Union.
        int epoch_schedule_min_stations{ 2 };
        ClosedLoopConfig closed_loop;         ///< Optional closed-loop integer-recovery harness (held-out consumer).
        NetworkArConfig  ambiguity_resolution;///< Producer-side integer fixing (default off: float product).
        NetworkRingFixConfig ring_fix;        ///< Integer fixing ring by ring on the eq34 chain (network.ring_fix.*; default off).
        /// @c network.phase_families: the roster's phase-family table (card NRF section 109.1, amendment 1), entries
        /// "<constellation>:<member>><identity>" ("E:L1X>L1C", "E:L5X>L5Q"): on one band, the member phase signal's
        /// carrier phase shares the identity signal's satellite phase bias, receiver phase bias, chain group, ring-fix
        /// family and stream records, while its codes, code biases, ambiguities and slip checks stay its own.  Typed at
        /// run start by @c signalRosterPhaseFamilies.  Empty (default): every signal is its own family, byte-identical.
        std::vector<std::string> phase_families;
        /// @c network.phase_family_codes: the phase-family table's codes-shared form (card NRF section 118, after the
        /// trace of section 112.6): a member's CODES are read under the identity's names too ("C1X" as "C1C", "C5X" as
        /// "C5Q"), so both tracking kinds share one satellite code bias per band, the form section 110's run A tested
        /// by renaming the files; the stream carries each member's code-bias record as a copy of its identity's, with
        /// the identity's counter.  Read only with phase_families.  False (default): the codes keep their names,
        /// byte-identical.
        bool phase_family_codes{ false };
        SdEwlConfig      sd_ewl;              ///< SD pre-reduce EWL constraint (default off, byte-identical; docs/record/SPEC_sd_ewl_prereduce.md).
        SlipQcConfig     slip_qc;             ///< Slip-QC hardening (network.cycle_slip.*; every master default off, byte-identical; docs/record/SPEC_slip_qc_hardening.md).
        SignalIntegrityConfig signal_integrity; ///< Flicker/gap signal integrity: band-state classifier, degraded-phase demotion and re-vet (network.signal_integrity.*; default off, byte-identical; docs/record/SPEC_flicker_gap_integrity.md).
        NetworkStreamingConfig streaming;     ///< Multi-station streaming front-end (RTF-3; network.streaming.*; default off: batch epoch source, byte-identical).
        NetworkProcessNoise process_noise;    ///< Scoped per-parameter-class process-noise table (network.process_noise). Always live; every class defaults to its legacy key's default => byte-identical unless a value is edited.
        std::string product_output_path;      ///< Optional path: serialize each emitted NetworkSolutionEpoch (+ datum-change flag) here for replay (empty => disabled).  Used verbatim (absolute, or relative to the working directory).
        /// Flush the product file once per emitted epoch (after the epoch block,
        /// including any RTA-5 S re-broadcast preceding it), so that a live tail
        /// consumer (@c NetworkProductTail via realtime.network_products_path) sees
        /// each epoch as soon as it is written instead of at ofstream-buffer
        /// boundaries.  Flushing changes no bytes (the file is byte-identical either
        /// way), but a live tail requires it for bounded product latency.  Default
        /// false, following the default-off toggle convention.
        bool product_flush_per_epoch{false};
        /// Write the network's slant ionosphere into the product file (@c network.emit_link_iono, default false, card
        /// NIW): after each emitted epoch's records, one @c L record per (station, satellite) link the solve holds a
        /// slant column for (the station, the satellite, its elevation at the station, the absolute slant delay on
        /// GPS L1 @c iono_total_m = x_lin + x_r, and the link's integer flag: the ring fix holds or decides the link at
        /// this epoch, or the chain pins two of its bands), and once the @c K records of the stations (name and ECEF
        /// position).  The values carry the rounding of @c network_ionosphere.csv and @c network_stations.csv, so a
        /// user reading the wire reads the same numbers as a user reading those traces.  The S line carries
        /// @c liono=1 and the legend declares @c K and @c L.  Needs @c product_output_path.  A live tail of a build
        /// before this key flags the unknown records and turns unhealthy: a live stream gets this key only when every
        /// reader is of a build that knows them.  False: no record, no token, the product file byte-identical.
        bool emit_link_iono{false};
        /// Write the stations' wet delays into the product file (@c network.emit_zwd, default false, card RGW): after
        /// each emitted epoch's records (and its @c L records), one @c W record per station with a wet-delay row at
        /// that epoch (the station, @c zwd_m and @c std_m at the rounding of @c network_zwd.csv), and once the @c K
        /// records of the stations, as with @ref emit_link_iono.  The S line carries @c zwd=1 and
        /// @c tropo=<a priori>/<mapping>/<gradients> (the troposphere posture the user's seed must equal) and the
        /// legend declares @c K and @c W.  Needs @c product_output_path.  The same standing condition as
        /// @ref emit_link_iono: a live tail of a build before this key flags @c W and turns unhealthy.  False: no
        /// record, no token, the product file byte-identical.
        bool emit_zwd{false};
        /// The live wire (@c network.emit_epoch_end, default false, card RGW version 2): a @c Z record
        /// (@c Z,week,tow) after each emitted epoch's last record, so a live tail completes the epoch at once rather
        /// than when the next epoch begins; and, with @c network.contract_rebroadcast_s, the @c K records of the stations
        /// after each periodic contract re-broadcast (with @ref emit_link_iono or @ref emit_zwd), so a tail joined
        /// mid-file learns the stations.  The S line carries @c zend=1 and the legend declares @c Z.  Wants
        /// @c product_flush_per_epoch (warned without it).  A live tail of a build before this key flags @c Z and
        /// turns unhealthy, as with @ref emit_zwd.  False: no record, no token, the product file byte-identical.
        bool emit_epoch_end{false};
        /// The satellites' wander term on the wire (@c network.emit_wander_term, default false): each C record carries
        /// @c wnd=<m>, the rms over the trailing 30 minutes of the 30 s step of the satellite's level (the clock less
        /// the ionosphere-free combination of its pair's phase biases), read across a broadcast record change, without
        /// the steps the wire declares (datum changes, marks, changes of the integer flags or counters), the
        /// constellation's median taken out; 10 steps or more, else no token (products/WanderTerm.hpp).  The S line
        /// carries @c wnd=1 and the legend declares the token.  Computed after the emission from what the wire
        /// carries: the solve, its integers and every other record are unchanged.  Not carried across a warm resume
        /// (the term starts again, silently, for 5 minutes).  Read by the 1 s user's carry
        /// (@c network.closed_loop.carry.wander_term).  False: no token, the product file byte-identical.
        bool emit_wander_term{false};
        /// The stamped broadcast records on the wire (@c network.emit_brdc_records, default false; under
        /// @c network.apriori_source @c sp3_brdc_clock only): each broadcast record a C record is stamped with
        /// (@c iode=) is written as an @c A record before the first epoch block that stamps it, every record of the
        /// epoch again after each periodic contract re-broadcast (@c network.contract_rebroadcast_s), and every
        /// record of the first emitted epoch of a producer's run, so a user that joins late or after a restart of the
        /// producer finds the records in force without reading the file from its start.  The S line carries
        /// @c brdcrec=1 and the legend declares @c A.  The live user of a "sp3+brdc:" wire runs only on a wire that
        /// declares it: its store then holds the network's records (the receiver's own are not inserted).  The
        /// solve, the clocks and every other record are unchanged.  Inert under every other a priori (warned at
        /// setup).  A reader of a build before this key flags @c A and turns unhealthy, as with @ref emit_zwd.
        /// False: no record, no token, the product file byte-identical.
        bool emit_brdc_records{false};

        // --- Per-station compute parallelism (PASS A geometry + PASS B assembly) ---
        // The per-station geometry/measurement-model work is embarrassingly
        // parallel (each station owns an independent StateManager/PppModel/
        // MeasurementModel); only the shared-estimator scatter (est.addStation)
        // serializes.  When activated, PASS A/B compute runs one thread per
        // station and the scatter stays serial in deterministic station order, so
        // the float solution is bit-identical to a serial run regardless of thread
        // count.  Below the threshold the loop runs serially (no fork-join cost).
        bool parallel_stations{ true };   ///< Master enable for per-station threading (only takes effect above @ref parallel_min_stations).
        int  parallel_min_stations{ 10 }; ///< Parallelize only when the network has strictly more than this many stations.
        int  parallel_max_threads{ 0 };   ///< Optional worker-thread cap (0 => omp_get_max_threads()).

        /// @c network.phase_datum_eq34_highest_first: the eq34 chain's tree grows from the highest links.  Each new tree
        /// edge is the link of the highest satellite elevation among all that join the part already hung to the rest
        /// (Prim's rule, so long chains are allowed); edges kept from the last election and held links keep their
        /// precedence.  Off (default): breadth first by satellite and station order.  Inert unless
        /// @c network.phase_datum_eq34.  Read through @c GnssConfig::networkPhaseDatumEq34HighestFirst.
        bool phase_datum_eq34_highest_first{ false };

        // --- eq34 reattach hygiene ---------
        // The phase datum may be re-hosted only onto an arc whose ambiguity has
        // converged.  A one-epoch-old arc's float is code-seeded (± metres), so
        // realizing the gauge on it re-levels the whole component by an arbitrary
        // amount that discharges along the soft phase-bias directions (observed as a
        // PHASE_DATUM/eq34_reattach event followed by a lasting between-satellite
        // total_IF offset).  The three increments below (INC-1 to INC-3) are
        // default-off and, off, add no state and no rows: the election is structurally
        // unchanged.  Deliberately not in the warm-resume fingerprint: they are a
        // forward-only election and row policy and do not change the meaning of any
        // serialized state, which keeps a shared-snapshot A/B valid.
        int  eq34_anchor_min_arc_ep{ 0 };        ///< Minimum consecutive-present arc age (epochs) for a (station, ambiguity) arc to be an eligible anchor host on a reattach (INC-1).  0 = legacy (any host, byte-identical).  First-sighting keys (no incumbent) are never gated: this bounds re-hosting, not cold start.
        double eq34_prior_realization_max_gap_s{ 1800.0 };  ///< Warm conditioning of INC-1 (spec addendum): a cold host is dangerous only in proportion to the warm memory that contradicts it, so the block applies only while the key's last emitted datum realization is younger than this (s).  A network restart or cold start has no fresh realization, hence no blocking and the legacy convergence behaviour; an outage longer than this leaves nothing to disturb (the carried state has expired through its own staleness handling).  <= 0 disables the conditioning (always block on cold hosts).
        bool phase_datum_time_linked{ false };   ///< On a handover with no eligible host (or, with eq34_anchor_min_arc_ep = 0, on every handover), hold the key's shared phase bias at its last solved level with a soft pseudo-obs row instead of dropping or cold-pinning it (INC-2).  The phase-datum analogue of `code_datum_time_linked`.
        double phase_datum_bridge_sigma_m{ 0.05 };  ///< σ of the bridge row (m) (INC-2).  Loose relative to the phase data (which carries no information along the gauge direction the row realizes) but ≫ the rank-gate cutoff; a load-time K2-style margin check reports the actual margin in decades.
        int  phase_datum_bridge_max_ep{ 20 };    ///< Maximum consecutive epochs one bridge may be folded before it is dropped as stale (INC-2; standing invariant #1: a stiff time-linked quantity gets a bounded, event-responsive lifetime).
        double eq34_fresh_pin_sigma_scale{ 1.0 };   ///< σ multiplier applied to a datum row that had to be pinned on a host younger than eq34_anchor_min_arc_ep + eq34_fresh_pin_ramp_ep, decaying linearly over the ramp (INC-3).  1.0 = off (the exact 1e10 hard pin, byte-identical).
        int  eq34_fresh_pin_ramp_ep{ 0 };        ///< Length (epochs) of the fresh-pin deweight ramp above (INC-3).  0 = off.

        // Deterministic-parallel fan-out of the post-solve serial seam: the ~72 % of a
        // 305-station epoch that reduce/assembly parallelism does not cover (the DD
        // carry-fold of the invariant carry, @ref NetworkNormalEquations::foldReducedDdPriors,
        // and the D5 innovation-gate readouts in
        // @ref NetworkInvariantCarryDriver::installPosterior).  Unlike a reassociating
        // parallel reduction this preserves serial≡parallel byte-identity: the
        // independent per-(const,signal)-block algebra (G, M=(Pᶻ+B)⁻¹, GMGᵀ, the
        // posterior mean/cov and innovation GᵀΣG products) is computed into pre-sized
        // per-block slots, then accumulated and installed serially in a fixed
        // block-index order, so the floating-point summation order never changes and
        // the output is bit-identical to the serial fold regardless of thread count.
        // Acts only when @ref parallel_stations is active (the gain exists only at
        // scale, where Eigen is already pinned to one thread for the epoch; the
        // deterministic-parallel region reuses that pin).  Default off: the seam runs
        // its original serial path, with no new code on the off path.
        bool parallel_seam{ false };      ///< Run the post-solve carry-fold / D5-readout seam deterministically in parallel (byte-identical, opt-in; needs @ref parallel_stations).
        // Form each station's normal blocks (A_sᵀWA_s, A_sᵀWA_r, A_rᵀWA_r) from the nonzero
        // entries of its rows instead of dense products over the whole shared border, and add
        // the shared block to the border entry by entry.  The sum of every element is the one
        // Eigen's dense product makes, so the output is bit-identical (see
        // @ref NetworkNormalEquations::formStationNormalsSparse); a shape the proof does not
        // cover takes the dense path for that station.  The dense work grows with the square
        // of the shared columns (about 420 for GPS + Galileo on the field golden) and is the
        // largest part of the serial scatter.  Default off: the dense products.
        bool sparse_station_normals{ true };   ///< Form each station's normal blocks from the nonzero entries of its rows, bit-identical to the dense products (default on; false gives the dense products).
        // Card PES: three serial stages of the epoch run in parallel over stations, under the
        // contract of the PASS B station build (each iteration writes only its own slot; the
        // shared result is combined serially in the order the serial code uses, so every
        // floating-point sum keeps its association; no log or entity-table write inside a
        // region).  Each acts only when @ref parallel_stations is active (Eigen pinned to one
        // thread for the epoch) and is byte-identical to its serial path at any thread count.
        // Default off: the serial path, with no new code on it.
        bool parallel_station_normals{ false };   ///< Form every station's normal blocks (products, checks, LDLᵀ factor) in parallel ahead of the serial scatter, which then commits them in station order (@ref NetworkNormalEquations::formStations).
        bool parallel_redundancy_census{ false }; ///< Compute the redundancy census's per-station row redundancies and block residual cofactors in parallel ahead of its serial walk.
        bool parallel_schur_columns{ false };     ///< Split the Schur reduce's per-station subtraction over column blocks of the shared border, one thread per block, every element still summed over the stations in ascending order.
        bool parallel_coupling_prepare{ false };  ///< Split the inverse of the exact coupling update's preparation (the LDLT solve on the identity) over column blocks, one thread per block, every element computed as in the whole solve.
        bool parallel_iono_traces{ false };       ///< Form the iono diagnostics' per-station trace rows (slant ionosphere, ZWD, gradients, receiver states: back-substitution, conditional variances, formatting) in parallel, each station into its own buffer; the buffers are written in station order.
        bool sbasis_values_first{ false };        ///< The S-basis completion decides on the eigenvalues alone and computes eigenvectors only on an epoch whose near-null count exceeds the declared dimension; the rank gate then reads those eigenvalues instead of decomposing the same matrix again.
        bool parallel_carry_harvest{ false };     ///< Compute the carry harvest's kernels (the handover ledger's variances, every carried column's border regression and coupling row) in parallel ahead of its serial walk, which reads them in its own order and keeps every write.
        bool parallel_ring_fix_readings{ false }; ///< Compute every station's chord readings for the ring fix's decision (its chord rows, its reconstruction, its chord floats and their 2x2 conditional covariances) in parallel, each into its own slot, ahead of the readings loop, which reads the slots in station order and keeps every write (the chord-float record, the counters, the decisions' readings).
        // Thread the dense per-block linear algebra of the invariant carry across all
        // cores.  @ref parallel_seam parallelizes the carry only over the few
        // (const,signal) blocks (byte-identical) and leaves each block's O(K²–K³) dense
        // work single-threaded (Eigen is pinned to one thread for the epoch):
        // @ref NetworkInvariantCarryDriver::buildDdPriors (W·Pᶻ·Wᵀ), the per-station
        // reduction inside @ref NetworkNormalEquations::foldReducedDdPriors, and the
        // posterior-covariance readback of @ref NetworkInvariantCarryDriver::installPosterior.
        // With K ≈ 8k carried DD chords on a 305-station network that dense algebra is
        // ~80 % of the epoch (measured; see docs/record/SPEC_dev_tier_perf_cards.md).  When
        // armed, buildDdPriors and installPosterior thread their large dense GEMMs
        // through an Eigen un-pin, while foldReducedDdPriors (whose cost is the
        // per-station reduction with small inner-dimension matmuls and a serial LDLT,
        // which Eigen cannot thread) spreads that reduction across stations with OpenMP
        // (per-thread partials, ascending combine) with Eigen pinned, and
        // column-parallelizes the K×K middle inverse (byte-identical given Pᶻ+B).  This
        // reassociates the dense reduction, so a run with it on
        // is reproducible for a fixed thread count but not byte-identical to serial, and
        // not merely at the ULP level: through this ill-conditioned, stiff (near-zero
        // q_z) carry, the reassociation reached ~1e-4 at the solution level over a run
        // (physically null, sub-mm, but a real graded difference, not round-off).
        //
        // On the float vehicle (ambiguity_vehicle float_kf with carry_invariant off, as in
        // both goldens) the fold holds no block: the run-start "contributions as armed" table
        // reads dd_prior_block ... blocks 0, there is nothing to thread, and a run with this
        // knob off, or with parallel_max_threads anywhere from 6 to 20, wrote byte-identical
        // products and traces (measured on the field golden).  The rule below is for the
        // invariant carry.
        //
        // Usage rule: a run with parallel_carry on is for wall-clock A/Bs only.  No graded
        // or physics verdict comes from such a run until an on-versus-off dd-frac
        // equivalence grade has passed for that config; every graded conclusion comes
        // from an off (byte-identical) run.  This is a wall-clock mitigation, not a
        // structural fix: the fold is still O(K³) in the DD-chord count.  The
        // factored-Pᶻ restructure requested by INC-C2 is provably impossible for a
        // dense Σ_ss (§2 there), and INC-C0's census closed as case (a), so no
        // O(K·n_s²+n_s³) reduction is pending behind this knob.
        //
        // Acts only when @ref parallel_stations is active.  Default off: Eigen
        // stays pinned and the carry runs its @ref parallel_seam / serial path, byte for
        // byte as without this knob.
        bool parallel_carry{ false };     ///< Thread the invariant carry's dense per-block algebra (opt-in; with the invariant carry on it gives up serial≡parallel byte-identity, ~1e-4 at the solution level, so graded verdicts there come from off runs only, for ~2.4× wall-clock; on the float vehicle the fold holds no block and the key changes no output; needs @ref parallel_stations).

        // --- Visualization traces (consumed by the pyviz network viewers) ---
        bool trace_stations{ true };      ///< Emit a static @c network_stations.csv roster (station id, role, ECEF) once at startup.  Cheap (one tiny file); drives the worldmap viewer so it reflects the stations that actually loaded.
        bool trace_ionosphere{ false };   ///< Emit @c network_ionosphere.csv each emitted epoch, per station and satellite: the back-substituted slant-ionosphere correction x_r (column iono_m, relative to the state's seeded linearization point, not the absolute slant ionosphere), elevation/azimuth, the linearization point x_lin and the absolute value iono_total_m = x_lin + x_r (the column to grade).  O(stations x sats x epochs); off by default; enable for the iono viz.
        bool trace_estimability{ false }; ///< Emit the one-shot @c Network[estimability] warn dump on the first epoch that reaches the datum gate: the tail of the reduced shared-normal eigen-spectrum plus the shared parameters spanning each near-zero (unpinned-gauge) direction.  A full eigenvector decomposition of the reduced normals (O(n_shared³), about 1156³ at 305 stations), so it is off by default; enable only to debug an over- or under-specified datum.  The @ref NetworkSbasis rank gate itself is unaffected and always runs.
        int  trace_estimability_budget{ 6 };      ///< Number of gate evaluations the @ref trace_estimability eigen-census may spend (first-N latch; the default 6 equals the former hard-coded constant, so output is byte- and trace-identical) (RF-NS).  Seeded once into @c NetworkServiceCounters::spectrum_diag_budget by the @ref NetworkRunContext constructor and decremented at the dump site in @c NetworkSolveGlue.  Raise it to census a later deficit: with six dumps a field run's census falls entirely inside ignition, so a mid-run withhold stretch (such as the S-basis stretches of RF-2d) has no spectrum at all.  <= 0 disables the census (and the co-located one-shot W6-cb log) entirely.  Diagnostic only: the @ref NetworkSbasis rank gate and the solve are unaffected.
        bool trace_estimability_deficit_only{ false }; ///< Spend the @ref trace_estimability_budget only on epochs whose census shows a rank deficit (@c n_below > @c declared_dim) (RF-NS).  false (the default) spends it on the first N evaluations whatever they show, the original behaviour.  With it true the eigen-decomposition still runs on every budgeted epoch (it is the only way to know), but a clean epoch writes no rows and consumes no budget, so the budget lands on withheld epochs instead of on the first clean ones.  Trace only; no solve-affecting path reads it.
        bool trace_clock_full{ false };   ///< Append @c nis,mode columns to @c network_clock_monitor.csv (the exception to the append-only column rule: a trailing-column format break) and write every sat-epoch row (both mode filters replaced with @c true) instead of only near- or over-threshold rows (L4).  The file itself still opens only under @ref trace_slip_events && (@c clock_monitor || @c clock_model); this only widens and annotates what it records.  Off by default.
        bool trace_slip_events{ false };  ///< Emit the deep-investigation slip log: @c network_if_slip.csv (per-(station,sat,pair) between-epoch IF ΔΔφ and the elevation-normalized / per-station-EWMA threshold decision, every epoch) and @c network_raim.csv (per-(sat,station) post-fit standardized residual and cross-station consensus at any spike).  O(stations x sats x epochs) for the IF file; off by default; enable to debug IF-phase pre-detector and RAIM events.
        bool trace_slip_raw{ false };     ///< Emit @c network_slip_raw.csv: per-(station,sat) raw cycle-slip observables every epoch (Melbourne-Wübbena (m), geometry-free L1−L2 (m), first-signal phase-minus-code (m), and the per-band RINEX LLI flag) for the primary dual-frequency pair.  Computed directly from raw_observed and independent of whether any slip detector is enabled, so whether any satellite slipped at a station and epoch is always answerable (in particular through the receiver LLI, the loss-of-lock flag that no other network CSV reports).  Epoch-to-epoch differences are formed offline.  O(stations x sats x epochs); off by default.  Needs a wavelength provider (built lazily like the DD trace).
        bool trace_anchor_info{ false };  ///< Emit @c network_anchor_info.csv: the per-satellite information fraction of the a-priori clock anchor (anchor_info / reduced-normals total_info) each emitted epoch, so validation runs can confirm that the estimable clock is dominated by data rather than by the a-priori code-product anchor (B7).  Diagnostic only (anchor fold unchanged); off by default.  O(clock_sats x epochs).
        bool trace_dd_fractional{ false };///< Emit @c network_dd_fractional.csv: the per-epoch cross-station between-satellite double-differenced float ambiguity (from reconstructStation), keyed (constellation,signal), with its fractional-cycle residual; a sign-convention self-check and empirical evidence of < 0.1-cycle support for user AR (B5).  O(stations x sats x epochs); off by default.  An additional CSV only, no state mutation.
        int    trace_dd_fractional_max_pairs{ 0 };  ///< Cap on the DD pairs emitted (and covariance-propagated) per epoch across the whole @c network_dd_fractional.csv write: a deterministic seeded subsample keyed on the epoch (week,tow) (T2b).  0 = unlimited (the full-pair behaviour, which reproduces the benchmark).  Bounds the O(pairs) emit and the T2a @c jointConditionalCovariance request count (the dominant tracer cost at 305 stations).  Inert unless @ref trace_dd_fractional; diagnostic file only, no state change.
        /// Which satellite every chord of @c network_dd_fractional.csv is differenced against
        /// (§6.12.5).  @c Lowest reproduces the original trace byte for byte; @c Oldest ranks by
        /// continuous presence (see @ref NetworkDdFracRef).  Age is counted in traced epochs: the
        /// map advances inside the stride-gated emit block, so it costs nothing when the trace is
        /// off and is consistent with what the file contains.  Inert unless
        /// @ref trace_dd_fractional.  Trace only: never folded into the warm-resume fingerprint.
        NetworkDdFracRef trace_dd_fractional_ref{ NetworkDdFracRef::Lowest };
        /// Ionosphere constraint of the W6 satellite code-bias slice
        /// (@ref NetworkW6IonoConstraint) (RF-0b).  Default @c Auto reproduces the original
        /// three-way selection byte for byte; @c None runs the slice with no ionosphere
        /// constraint (no GIM, no SH field, @c estimation.ionosphere_weighting forced
        /// off), leaving the satellite code-bias datum to the IF pin and the
        /// per-(constellation, signal) sum-to-zero rows that
        /// @ref NetworkSbasis::buildCodeBiasDatumRows already folds.  Solve-affecting when
        /// set to @c None.
        NetworkW6IonoConstraint w6_iono_constraint{ NetworkW6IonoConstraint::Auto };
        /// Hard per-satellite geometry-free code-bias datum (@ref NetworkSatGfDatum)
        /// (RF-0c).  Default @c NoneMode builds no row and is byte-identical; @c Zero and
        /// @c BroadcastTgd each add one constraint row per satellite beside the
        /// ionosphere-free pin, folded before the gate at the same gauge weight, so
        /// @c Plan::declared_dimension is untouched.  Requires
        /// @c w6_iono_constraint = @c None.  Solve-affecting when armed.
        NetworkSatGfDatum sat_gf_datum{ NetworkSatGfDatum::NoneMode };
        /// Which navigation records the broadcast group delays are latched from
        /// (@ref NetworkSatGfLatch).  Default @c Window is the rule before the key, unchanged.
        /// Read only with @ref sat_gf_datum = @c BroadcastTgd.
        NetworkSatGfLatch sat_gf_latch{ NetworkSatGfLatch::Window };
        /// Time-link the RHS of the geometry-free rows: a change pin on the
        /// geometry-free combination that carries the previous kept epoch's solved
        /// value, with the absolute `c*T_GD` (or 0 under @c Zero) used only at first
        /// sighting (RF-0e, arm e2).
        ///
        /// The answer to the RF-0d regression: the geometry-free rows behave like every
        /// other datum row on a `code_datum_time_linked` lineage, so the absolute and the
        /// carried families stop pulling against each other.  (The other arm of that
        /// A/B, e1's absolute ionosphere-free level row, @c network.sat_if_level_datum,
        /// is retired.)
        ///
        /// Default off: the RF-0c/RF-0d absolute RHS, byte-identical.  Inert (with a
        /// warning) without @ref sat_gf_datum.
        bool sat_gf_datum_time_linked{ false };
        /// BeiDou's broadcast group delay TGD1 describes the (B1I, B3I) pin pair.
        /// The D1/D2 broadcast clock refers to B3I and TGD1 is the
        /// B1I group delay against it, so in this model's sign convention
        /// d_B1I = c*TGD1 and d_B3I = 0, and the pinned geometry-free combination of the
        /// pair (sig1, sig2) is (d_2 - d_1) / (mu_2 - 1), mu_2 = (f_sig1 / f_sig2)^2
        /// (@ref NetworkSbasis::satGfBroadcastTarget).  Unlike GPS T_GD, the
        /// ionosphere-free combination of those two delays is not zero; the
        /// geometry-free row does not see it (a common offset of both codes leaves the
        /// combination unchanged), so the ionosphere-free pin keeps its own target.
        /// With it on, a BeiDou pair other than (B1I, B3I) is not described, which
        /// refuses the (B1C, B1I) pair the band-digit rule names for BeiDou today.
        /// Default off: BeiDou keeps the band-digit (1, 2) rule, byte-identical.  Inert
        /// (with a warning) unless @ref sat_gf_datum is @c BroadcastTgd.
        bool sat_gf_bds_tgd1{ false };
        /// The broadcast T_GD pin applies only to the P-code pair (RF-0f).  A same-band
        /// companion on the pin's second band (GPS C2X beside C2W) is left unpinned, so
        /// its satellite code bias is `b(C2W) + ISC^s` with the inter-signal correction
        /// free.  This is exactly a reparameterization, since `b(C2X)` is already a
        /// per-(satellite, signal) shared column (registered through
        /// @c NetworkEstimator::registerCodeBias in ApplicationNetworkAssembly.cpp) and
        /// `ISC^s = b(C2X) - b(C2W)`.
        ///
        /// Why: pinning every cross-band companion at `c*T_GD` (RF-0d) asserts ISC = 0, a
        /// value RINEX navigation does not carry.  RF-0e measured the cost: the
        /// per-satellite dispersion of the ionosphere-free correction (the part a
        /// consumer's phase cannot absorb) rose from p90 0.55 to 1.53 m, and removing the
        /// channel outright gave the best field consumer then measured, except that the
        /// two stations carrying C2X as their only band-2 code were left without one.
        /// The ISC is a pure bias difference (no ionosphere, no clock), so it is
        /// estimable at any station tracking both signals of that satellite, and
        /// nothing needs to be asserted.
        ///
        /// Where it is not estimable: a satellite with no station tracking both signals
        /// has an unobservable ISC; its companion column is then pinned as under RF-0d
        /// (ISC = 0), counted, and its bias is not emitted (the wire carries `isc=obs`
        /// only on records whose ISC is observed).  The band-1 companion rule is
        /// unchanged, since that companion was already free; this is the band-2 half of
        /// the same principle.
        ///
        /// Default off: RF-0d's pin-everything behaviour, byte-identical.  Inert without
        /// @ref sat_gf_datum.
        bool sat_isc_state{ false };
        /// Leave an extra-band satellite code-bias column free where the data determine
        /// it, and let its (constellation, signal) channel carry the level with its
        /// sum-to-zero row (docs/record/refound/B5D_band5_code_datum_2026-09-20.md).
        ///
        /// Why: RF-0d pins every registered code column beyond the ionosphere-free pair
        /// through its geometry-free combination `(d_k - d_ref)/(mu_k - 1) = c*T_GD`, an
        /// identity under the broadcast convention `d_j = c*T_GD*mu_j`, so the row
        /// asserts an inter-signal correction of zero.  That rule was meant for the
        /// same-band companions (freed by RF-0f), where the correction is centimetres.
        /// On a third band it is metres: in the estimator-free triple-code combination
        /// the Block III satellites were found 4 to 5 m above the Block IIF ones,
        /// with the wire carrying only 0.43 m of a 2.97 m truth, the network pushing the
        /// rest into band 2, and a dual consumer replayed on the triple wire lagging by
        /// the same amount.
        ///
        /// Why it is estimable: with the slant ionosphere and the satellite clock fixed
        /// by the pinned pair, a cell carrying code on both of the pair's bands and on
        /// the extra signal determines `d_k` up to one constant per signal family, and
        /// that constant is exactly what the receiver's own extra-band code bias
        /// absorbs.  The channel's sum-to-zero row is the constant's datum: the same row
        /// RF-0d suppresses once every column of the channel is pinned, which re-enables
        /// by itself here because a freed column is not in the pinned set.
        ///
        /// Where it is not: a column the data do not determine this epoch never brings
        /// the absolute broadcast-frame target into a family that now stands in the
        /// sum-to-zero frame.  It is carried at its own previous solved geometry-free
        /// combination or, at a first sighting with nothing to carry, held by a single
        /// level row in the channel's own frame and withheld from the wire (as in RF-0f:
        /// a value no consumer can tell from an estimate is not emitted).  Both cases
        /// are counted.
        ///
        /// Default off: RF-0d's pin-everything behaviour, byte-identical.  Inert without
        /// @ref sat_gf_datum.
        bool sat_gf_extra_band_free{ false };
        /// Estimate the receiver's extra-band code delay (the receiver IFB of a band
        /// outside the constellation's clock-reference pair, state key
        /// "<system>_IFB<band>", e.g. "GPS_IFB5") as a column of the station's local
        /// block, instead of holding it at its first-epoch seed (step R-1b of
        /// the L5 return plan).
        ///
        /// Why: with @c network.estimate_sat_code_bias armed, the station split leaves
        /// every such column out of the local block under the declared rule
        /// @c RxIfbRule (network/assembly/ParamInventory.hpp).  The rule rests on a premise
        /// (the GIM ionosphere weighting leaves each station's ionosphere level free to
        /// absorb the delay) that the goldens do not satisfy: @c w6_iono_constraint none
        /// turns the weighting off.  The held value is then a constant in every
        /// extra-band code row, a mis-scaled one-epoch median, which was measured
        /// on the field as station-constant band-5 code misfits of metres.
        ///
        /// What it does: the rule stops dropping, and the columns take the ordinary
        /// path of the split (estimated in the local block unless no row informs them).
        /// An extra-band code row whose satellite code bias is not a shared column (held
        /// by fewer than two stations, or a CB-ADM sponge) carries that bias unmodelled and
        /// is excluded (zero weight); a local column left with no weighted row is left out
        /// of the block.  From there the columns pass through the receiver code-bias paths
        /// that key on the station's local columns rather than on the key form: the carry
        /// (in block or diagonal), its harvest and snapshot rows, and the receiver-state
        /// trace.  A family whose satellite sum-to-zero re-seeds has its carried receiver
        /// IFB entries erased at that harvest.
        ///
        /// The null direction it opens: per (constellation, extra-band code family) and
        /// per connected component of the family's station-satellite graph, a common
        /// shift of the receivers' extra-band delays against the satellites' extra-band
        /// code biases.  The satellite side closes it: the per-signal assertion rows of
        /// @ref sat_gf_datum when @ref sat_gf_extra_band_free is off, or the
        /// per-(constellation, signal) sum-to-zero rows when it is on or when
        /// @ref sat_gf_datum is none (one row per signal: a family whose graph splits
        /// leaves the extra components to the S-basis completion or the rank gate).
        /// Estimating the column also removes the closure the held value gave each
        /// station's geometry-free level direction (ionosphere level, receiver DCB,
        /// ambiguities), which then rests on @c network.rx_code_bias_datum alone.
        ///
        /// Default off: the drop, byte-identical (no log line, manifest field,
        /// fingerprint token or run-end line is written unless armed).  Effective only
        /// with @c network.estimate_sat_code_bias (otherwise nothing is dropped) and when
        /// some active CDMA constellation has more than two bands under
        /// @c processing.frequency_mode (on dual no constellation does), the one
        /// predicate @c rxExtraBandDelayEffective (network/assembly/ParamInventory.hpp);
        /// armed where it is not effective, the rule, the fingerprint and the outputs are
        /// the unarmed ones and the loader warns.  It also warns when
        /// @c network.rx_code_bias_datum or @c network.station_prior_before_pd is off.
        /// Fingerprinted when effective (the carried receiver code-bias set changes).
        bool estimate_rx_extra_band_code_delay{ false };
        /// @c network.sat_phase_bias_q_classes: process-noise classes of the satellite phase bias by (block, band),
        /// a list of objects {"system": "G", "block": "BLOCK IIF", "band": "5", "q": 6.0e-7}.  A phase-bias column of
        /// a satellite whose ATX block at the run's start matches and whose signal is on the band takes the class's
        /// random-walk rate in the shared carry's time update and in the coupling rows; every other column keeps
        /// filter.process_noise.sat_phase_bias_q.  The first entry is a measurement of the block, cited from its card
        /// (GPS Block IIF L5: card L5T addendum 2, the envelope of the measured variance against lag).  The blocks are
        /// resolved once at setup (network/carry/PhaseBiasQClass).  Fingerprinted when non-empty.  Empty (default):
        /// one rate for every column, byte-identical.
        std::vector<NetworkPbQClass> sat_phase_bias_q_classes{};
        /// @c network.sat_phase_bias_drift.*: the in-run band-5 phase-bias drift estimate (NetworkPbDriftConfig).
        /// Takes precedence over a class for a drifting satellite.  Fingerprinted when enabled.
        NetworkPbDriftConfig sat_phase_bias_drift{};
        /// @c network.clock_anchor_q_classes: the satellite clock anchor's rate classes, a list of objects
        /// {"system": "G", "block": "BLOCK IIR-M", "q": 6e-5} or {"sats": ["G27", "E19"], "q": 2e-5}
        /// (NetworkClockQClass).  An anchored satellite of a class folds at the class's rate instead of
        /// network.clock_anchor_q; the pinned pivot's walk in the pivot frame (network.clock_pivot_frame_q) and the
        /// clock-level monitor's contrast take the same rate.  Needs network.clock_temporal_anchor (refused
        /// without it).  The blocks are resolved once at setup (network/solve/ClockAnchorQClass).  Fingerprinted
        /// when non-empty.  Empty (default): one rate for every satellite, byte-identical.
        std::vector<NetworkClockQClass> clock_anchor_q_classes{};
        /// @c network.clock_anchor_step_release: release a satellite's clock anchor at the epoch the network's phase
        /// shows its clock step.  The step is the satellite's own part of the IF-TD pool's
        /// station x satellite fit about its constellation's median (network/slip/SatelliteStep.hpp); beyond the
        /// larger of @ref clock_anchor_step_release_floor_m and @ref clock_anchor_step_release_k times the satellite's
        /// own ordinary step the satellite enters @c EpochEvents::Slip::sat_clock_step, and the anchor answers as it
        /// answers a pooled clock event: the clock folds loose in that epoch, its value moved by the step first
        /// (network/solve/ClockStepMove.hpp), and the emitter reads across it.  In four cases the edge writes the clock
        /// mark instead: a step within its own noise there (few stations, or few earlier readings of the satellite), which
        /// moves no value, one that fewer than three quarters of the stations bear out, one that was read late after an
        /// outage, and a run that does not apply steps to its clocks (clockStepMoveOffReason).  The usual
        /// cause is a change of the a priori clock product at midnight.  Needs network.clock_temporal_anchor and
        /// network.cycle_slip.if_phase_td (refused without them).  Not seen: a step under the bar, a satellite with
        /// fewer than 5 readings, a step common to a constellation.  Changes the solve on a release only; not
        /// fingerprinted.  Default off: the steps are still read, and applied to
        /// the clock pivots and to a satellite that the pooled clock event rule names.
        bool   clock_anchor_step_release{false};
        /// @c network.clock_anchor_step_release_floor_m: smallest step that is released (m); above 0.
        double clock_anchor_step_release_floor_m{0.02};
        /// @c network.clock_anchor_step_release_k: the bar in ordinary steps of the satellite (1.4826 times the median
        /// size of its last 60, read once there are 10; the floor alone before); above 0.
        double clock_anchor_step_release_k{4.0};
        /// @c network.clock_anchor_follow (@c off, @c read, @c own, @c step): the held satellite clocks that move by more than the
        /// readings' own noise get a tie of their own size, and in the form @c step the value follows the step that the network reads
        /// from its phases at every epoch (network/solve/ClockFollow.hpp).  Quiet clocks keep the anchor's rate.  For a run whose
        /// a priori clock product does not hold the clocks' motion.  Needs what a measured step needs to move a clock
        /// (clockStepMoveOffReason) and network.shared_carry_full_cov; refused with network.clock_anchor_step_release, which answers
        /// the same step.  A saved state holds what it moved (network/state/ClockStepMemory.hpp).  Default off: byte-identical.
        ClockFollowForm clock_anchor_follow{ClockFollowForm::Off};
        /// @c network.zwd_birth_prior_sigma_m: the error of the wet-delay climatology for the whole network at
        /// once (m), e.g. 0.05.  When above 0, a station whose wet delay folds no carried value at an epoch (its
        /// first epochs, an erased carry, a gap past network.phase_leveling_max_gap_s) gets one row on its wet
        /// delay: mean = the GPT3 climatology at the station and the run's start (network/carry/ZwdBirthPrior),
        /// sigma = this value times the root of the number of stations, so the network's common wet delay is
        /// held to this value and each station alone is free.  The root of N makes the region's COMMON error this
        /// value and leaves a single station nearly free, so a station born again while the others are carried
        /// is hardly held by its row: on purpose, its neighbours hold it.  Fingerprinted when above 0.  0
        /// (default): off, byte-identical.
        double zwd_birth_prior_sigma_m{0.0};
        /// @c network.zwd_birth_prior_mean_m: the birth row's mean (m) at a station without a GPT3 value (no
        /// grid loaded).  Read only with network.zwd_birth_prior_sigma_m above 0.  Default 0.10.
        double zwd_birth_prior_mean_m{0.10};
        /// @c network.zwd_climatology_alarm_m: the bound (m) of the wet-delay alarm, a measure-only instrument.
        /// Every epoch it reads the stations' carried wet delay less the GPT3 climatology: its median and its
        /// largest absolute value, the minutes with the median beyond the bound and the first such epoch, in
        /// the live record and at run end.  Needs network.carry_zwd (the values it reads).  0 (default): off.
        double zwd_climatology_alarm_m{0.0};
        /// @c network.station_position_prior: carry each station's east, north and up offsets about its
        /// roster coordinate as three columns of the station's whitened block (network/carry/StationPositionPrior).
        /// The columns are born at zero under @ref station_position_sigma_h_m and @ref station_position_sigma_u_m,
        /// walk at @ref station_position_q_h_m2_s and @ref station_position_q_u_m2_s, and the network's common
        /// translation is held by @ref station_position_frame.  The geometry stays evaluated at the roster
        /// coordinate; only the offsets are estimated.  Needs the station block (network.ambiguity_vehicle
        /// float_kf, or network.phase_leveling_local_block with network.carry_conditional_coupling): the loader
        /// refuses it otherwise.  Fingerprinted when on.  False (default): every coordinate is held, byte-identical.
        bool station_position_prior{false};
        /// @c network.station_position_sigma_h_m: the birth sigma of the east and north offsets (m), each axis.
        /// No default: the loader refuses the prior without a value above 0.  The coordinate's own error, not
        /// the part every station shares (the frame condition holds that).
        double station_position_sigma_h_m{0.0};
        /// @c network.station_position_sigma_u_m: the birth sigma of the up offset (m).  No default: the loader
        /// refuses the prior without the key.  0 keeps up held at the coordinate (two columns, east and north).
        double station_position_sigma_u_m{0.0};
        /// @c network.station_position_q_h_m2_s: the random walk of the east and north offsets (m^2/s), each
        /// axis.  0 (default): a static unknown, learned and kept.
        double station_position_q_h_m2_s{0.0};
        /// @c network.station_position_q_u_m2_s: the random walk of the up offset (m^2/s).  0 (default): static.
        double station_position_q_u_m2_s{0.0};
        /// @c network.station_position_frame: how the network's common translation is held.  "rate_nnt"
        /// (default): after each harvest the mean change of the carried positions over the stations carried
        /// before it is removed from every harvested station (a no-net-translation condition on the rate), so
        /// the frame stays the roster's mean and a station leaving or joining steps nothing.  "none": the
        /// common translation is left to the data and the priors (a test of what the condition prevents).
        std::string station_position_frame{"rate_nnt"};
        /// @c network.station_position_sigma_by_station: stations born at their own sigmas, a list of objects
        /// {"station": "S48000SIM", "sigma_h_m": 0.05, "sigma_u_m": 0.10} (NetworkStationPositionSigma), each
        /// with an optional "from_tow" (the second of the GPS week from which the station is opened; absent:
        /// from the first epoch).  An opened station is out of the frame condition's set.  Each station at most
        /// once and named in
        /// @c network.stations; sigma_h_m above 0; sigma_u_m above 0, or 0 exactly when
        /// @c network.station_position_sigma_u_m is 0 (up is held or carried for every station alike).  Read
        /// only with @c network.station_position_prior; fingerprinted when non-empty.  Empty (default): every
        /// station at the network's sigmas, byte-identical.
        std::vector<NetworkStationPositionSigma> station_position_sigma_by_station{};
        /// A network station contributes, as code-only rows, every allow-listed band-1
        /// code it reports for a satellite besides the code its canonical latch selected
        /// (docs/record/refound/SCC_second_code_channel_2026-09-21.md, R1).
        ///
        /// Why: with one canonical code per station and band, a satellite's C1W code
        /// bias is supported only by the stations that latched C1W (under the
        /// `priority` latch, about a third of the roster), so the wire carries a C1W
        /// bias for fewer satellites per epoch than C1C and many satellite-epochs lack
        /// it.  A consumer whose code bias vanishes departs by tens of
        /// metres.  The two families do not compete for information but for
        /// the same stations; letting a station report both makes them share the
        /// stations.
        ///
        /// What it does not add: no second phase signal, no ambiguity, no phase-bias
        /// column (the exact-integer slip witness is a separate mechanism) and no datum
        /// change (R3): a same-band companion of the pin's first signal is already free,
        /// and the family's own time-linked sum-to-zero row closes the one null
        /// direction the new receiver state opens.
        ///
        /// Default off (byte-identical).  Under `processing.channel_mode: all` the knob
        /// is subsumed: it stays armed, the allow-list is ignored, and
        /// @ref second_code_sigma_scale applies to every non-canonical code row.
        /// Refused without @c network.carry_rx_code_bias (the new
        /// receiver state has to be restored across epochs like every other receiver
        /// code bias) and with fewer than two entries in the allow-list.  Fingerprinted
        /// only when armed.
        bool second_code_channel{ false };
        /// Explicit allow-list of band-1 code signals a station may contribute under
        /// @ref second_code_channel.  The loader refuses an entry that is not
        /// a 3-character code type starting with 'C', and any entry whose band digit is
        /// not '1' (band 2 is left to a follow-up: it would make the
        /// @ref sat_isc_state bridging roster non-empty for the first time).  C1X and
        /// C1L are admitted only if listed, never by default, and are unvalidated.
        std::vector<std::string> second_code_signals{ "C1C", "C1W" };
        /// Multiplier on the code sigma of the rows that R2 routes through the receiver
        /// inter-signal state: the companion rows and any fallback code.
        /// Under `processing.channel_mode: all` it applies to every non-canonical code
        /// row.  At least 1; the default 1.0 is never applied (byte-identical).  Values
        /// below 1 are refused rather than clamped, as for
        /// @ref GnssProcessor::NetworkConfig::extra_band_code_sigma_scale "extra_band_code_sigma_scale": a config that trusts a second code more
        /// than the canonical one asks for the opposite of this knob and is treated as a
        /// typo.
        double second_code_sigma_scale{ 1.0 };
        /// The station split's test for the rows that take @ref second_code_sigma_scale
        /// matches on the (constellation, signal) pair of the receiver inter-signal state
        /// instead of the observation code alone.
        ///
        /// Why: the receiver inter-signal states are per constellation
        /// (`<system>_ISC_<signal>`), but the unarmed test collects their observation codes
        /// without the constellation, so at a station whose GPS companion is C1C every
        /// Galileo C1C row (a canonical row that routes through no inter-signal state) is
        /// divided by the scale squared too, tagged as a companion and counted as a
        /// fallback row.  Armed, only the rows of the constellation that holds the state
        /// take the scale.
        ///
        /// Default off (byte-identical: the observation-code test is kept as it was).
        /// Inert unless the second code channel's rows exist (@ref second_code_channel or
        /// `processing.channel_mode: all`).  Fingerprinted only when armed.
        bool second_code_system_aware{ false };
        /// A network station contributes, as ordinary float-ambiguity phase rows, every
        /// allow-listed band-1 carrier phase it reports for a satellite besides the
        /// phase its canonical latch selected (see
        /// docs/record/refound/SID_signal_identity_2026-09-22.md §4; the phase counterpart of
        /// the second code channel).
        ///
        /// Why: with one phase per station and band, a satellite's L1W phase bias is
        /// supported only by the stations that latched L1W (18 of 58, a median of 4
        /// carried stations per column-epoch), and 23.6 % of satellite-epochs have a
        /// clock record but no L1W phase bias.  The same thinness causes the
        /// coverage-gate drop edges of the all-satellite clock decouple event, all on L1W keys.
        ///
        /// What it does not add: no receiver inter-signal phase state (a float
        /// ambiguity already absorbs an arbitrary constant per arc, so such a state
        /// would sit in the null space; the audit's risk 5), and no new datum row (the
        /// per-(satellite, signal) anchor election simply gains candidates).
        ///
        /// Default off (byte-identical).  Under `processing.channel_mode: all` the knob
        /// is subsumed: the allow-list is ignored and @ref second_phase_sigma_scale
        /// applies to every non-canonical phase row.  Otherwise
        /// refused unless the float vehicle runs with a held basis
        /// (@c network.ambiguity_vehicle = float_kf with
        /// @c network.phase_datum_held_basis), and with fewer than two entries in the
        /// allow-list.  Fingerprinted only when armed.
        bool second_phase_channel{ false };
        /// Explicit allow-list of band-1 phase signals a station may contribute under
        /// @ref second_phase_channel.  The loader refuses an entry
        /// that is not a 3-character phase type starting with 'L', and any entry whose
        /// band digit is not '1' (band 2 belongs to phase 6b, which lifts the interlock
        /// on `processing.channel_mode` instead).
        std::vector<std::string> second_phase_signals{ "L1C", "L1W" };
        /// Multiplier on the phase sigma of the second-phase rows.
        /// Under `processing.channel_mode: all` it applies to every non-canonical
        /// phase row.  At least 1; the default 1.0 is never applied (byte-identical).
        /// Values below 1 are refused rather than clamped, as for
        /// @ref second_code_sigma_scale.
        double second_phase_sigma_scale{ 1.0 };
        /// Derived at load, never read from JSON.  Set when the
        /// second phase channel is armed without
        /// `network.cycle_slip.gap_reentry_per_signal`, the only tier that can respond
        /// to a second-phase arc's re-entry.  This is a warning, not a refusal; the
        /// run-end readout restates it so the posture is clear from the log alone
        /// (standing invariant #1).
        bool second_phase_warn_no_per_signal{ false };
        /// Derived at load.  Set when the second phase channel is
        /// armed with the IF-phase time-difference tier on and `if_phase_td_pairs` not
        /// 'all': two band-1 phases share a frequency, so that tier's single pair is
        /// degenerate and produces no rows for such a satellite.
        bool second_phase_warn_iftd_pairs{ false };
        /// Which vehicle carries a network ambiguity between epochs
        /// (@ref NetworkAmbiguityVehicle) (RF-1 §7.1).  Default @c Level is the zero-q
        /// phase-leveling scalar carry, byte-identical.  @c FloatKf arms the joint local
        /// block (RF-1 step 3); the drop floor and the declared anchor S-transform
        /// (steps 4 and 5) are armed by their own knobs below and act only under it.
        NetworkAmbiguityVehicle ambiguity_vehicle{ NetworkAmbiguityVehicle::Level };
        /// Floor (m²) on the birth prior a dropped or newborn arc carries, applied as
        /// @c var_birth = max(var_first, amb_float_birth_var_m2) (RF-1 §3.3(b)).  0.0 =
        /// use the arc's own first-stash conditional variance unfloored (the original
        /// quantity).  The value is set empirically: it starts at the posture's
        /// code-noise scale (an a-priori (0.5 m)² at the reference elevation,
        /// elevation-mapped like the row weights) and is then set once per bed from the
        /// σ̂₀(pl) that RF-1 step 2's D4 read measures in the young arc-age bucket on the
        /// RF-0 posture.  It is not a tuning constant to be swept.  Applied only under
        /// @c FloatKf (on the level vehicle the loader warns that it is inert); recorded
        /// in the run manifest.
        double amb_float_birth_var_m2{ 0.0 };
        /// Floor (m²) applied at a drop only, so the restored prior is
        /// @c max(var_birth, var_first, amb_float_birth_var_m2, amb_float_drop_var_m2),
        /// elevation-mapped exactly as @ref amb_float_birth_var_m2 is (RF-3a,
        /// docs/record/refound/RF-3_code_row_qc_2026-09-22.md §4).  The birth stash is
        /// untouched, which is the reason for a separate knob: a birth floor of 4 m²
        /// removes the post-drop walk (post-fit code rows above 3 m at full weight fell
        /// from 404 to 101, and the settled consumer improved by about 1 cm in hours 3
        /// to 6) but costs every birth (hour 1 worse by about 0.1 m).  The defect is the
        /// re-coupling edge of the slip and gap re-entry response, not the birth, so
        /// the floor belongs at the drop.
        ///
        /// Mechanism (RF-1 §3.4): a refloat restores the arc's first-stash variance
        /// (0.036 m² in the measured case, from two hours earlier), so a level wrong by
        /// 40 m folds at 0.19 m and decays geometrically over 24 epochs while the code
        /// rows carry the misfit at the ionospheric band ratio.  A drop floor states
        /// what a re-determined level is worth.
        ///
        /// Solve-affecting when armed; 0.0 is the original behaviour, byte-identical.
        /// Not fingerprinted, for the same reason RF-1's drop is not: it is a
        /// forward-only variance at a response and changes no carried state's meaning.
        double amb_float_drop_var_m2{ 0.0 };
        /// @c network.amb_float_drop_jump_k (the response to a bad epoch): the drop of an arc latched by a slip takes
        /// at least (k times the band's phase-minus-code step across the epoch) squared as its variance, so a
        /// slip of tens of metres frees its band instead of leaving a prior at the pre-slip level with the
        /// birth variance, which the epoch's solve would spread into the line of sight's ionosphere, the other
        /// band and the receiver's states.  0 (default): the drop as before.  Read only on the float vehicle.
        double amb_float_drop_jump_k{ 0.0 };
        /// @c network.amb_float_drop_jump_by_signal: the step of @ref amb_float_drop_jump_k is also measured for a signal
        /// whose partner changed between the two epochs, or that stands alone, and a band the common-band scope
        /// (@c network.cycle_slip.common_band_scope) would keep beside a flagged one goes with it when its own step is
        /// 5 m or more (network/slip/CommonBandScope.hpp).  The pair of the raw row gives a step
        /// only when both epochs hold the same two signals; with this, every signal reported at both epochs has its
        /// own phase-minus-code step.  Without it, a receiver that loses its second band and falls back on another
        /// hides a slip of the first band, and the drop leaves a prior at the pre-slip level with the birth variance.
        /// It also gives up the old level at a return whose break nobody measured: one the receiver flags but no pair
        /// spans, one nobody flags (it implies @c network.cycle_slip.gap_reentry_relevel_unmeasurable), one whose pair of
        /// signals changed across the gap, one after more than @c network.phase_leveling_max_gap_s, and a band the input
        /// screen lets back (@c network.adm_screen).
        /// False (default): the pair's steps alone, and such a return as before.  Read only with @ref amb_float_drop_jump_k above 0, which the
        /// loader requires.
        bool amb_float_drop_jump_by_signal{ false };
        /// @c network.amb_float_drop_gap_cover ("off" | "step" | "free"): the drop of a band latched at its return
        /// after a tracking gap covers the band's measured step across the gap ("step", scaled by
        /// @ref amb_float_drop_jump_k, which must then be positive) or frees a band whose return the gap
        /// instrument declares shifted ("free").  The step is the band's own phase-minus-code change, never a GF
        /// change (a shift common to both bands cancels in GF).  Off (default): the drop as before.  Read only on
        /// the float vehicle.
        NetworkAmbGapCover amb_float_drop_gap_cover{ NetworkAmbGapCover::Off };
        /// @c network.amb_float_drop_declared_var_m2: a floor (m^2 at zenith, elevation-mapped like the birth floor)
        /// on the drop of a band latched by a declared break only: a slip detector (MW, loss of lock, the IF time
        /// difference, the GF jump) or the gap re-entry response.  A drop latched only by a RAIM refloat (T4 or
        /// T3), whose kept value is roughly right, and the other drop sites do not take it; the blanket floor on
        /// every drop is @ref amb_float_drop_var_m2.  0 (default): no floor.  Read only on the float vehicle.
        double amb_float_drop_declared_var_m2{ 0.0 };
        /// Warm-up gate on @ref amb_float_drop_var_m2 (RF-3c): the floor applies only to
        /// a drop taken at processed epoch >= this value; before it, a drop restores
        /// @c max(var_birth, var_first, amb_float_birth_var_m2).  0 (default) = no gate,
        /// which is RF-3a's behaviour.
        ///
        /// Measured motivation (RF-3a's gate G1): a drop-only floor does not leave hour
        /// 1 alone, because drops also happen during convergence.  The floor improved
        /// the settled hours it was aimed at and cost hour 1 (about 0.09 m at the
        /// reference station).  The gate separates the two populations by age: an arc
        /// dropped while the network is still finding its clocks is a convergence
        /// event, and the floor's statement about what a re-determined level is worth
        /// applies to a settled network.
        ///
        /// The clock is the producer's processed-epoch counter (@c n_loop_epochs), the
        /// same abscissa that @c network.gross_los_warmup_epochs and the phase-leveling
        /// warm-up read, so 120 is one hour at 30 s.  Solve-affecting when it changes an
        /// armed floor's reach; inert when @ref amb_float_drop_var_m2 is 0.
        int amb_float_drop_floor_after_ep{ 0 };
        /// Express a (satellite, signal) phase-anchor handover as the exact, declared
        /// carry S-transformation (RF-1 §3.6, step 5, its own arm): shift every
        /// station's carried @c value_abs of that family by the incoming anchor's own
        /// level, leave every variance untouched, and check that the incoming anchor's
        /// column then reads 0, instead of the network-wide erase of
        /// @c networkApplyPhaseAnchorCarryReref.  A state that is erased at every anchor
        /// handover does not persist as a state.  Solve-affecting when armed; default
        /// @c false is byte-identical.  Acts only under @c FloatKf.
        bool amb_float_declared_handover{ false };
        /// The per-line-of-sight phase nuisance state (
        /// docs/record/refound/LGM_los_phase_nuisance_2026-10-01.md section 4.1): one band-common,
        /// phase-only Gauss-Markov state per (station, satellite), +1 on every phase row
        /// of the line of sight and nothing on code rows, carried in the station's
        /// whitened local block with transition phi = exp(-gap / tau), born at
        /// N(0, sigma(e)^2) by a pseudo-observation row.  It models the stations'
        /// time-correlated phase error that the network otherwise states as
        /// white.  Requires the float vehicle, phase_leveling and the conditional
        /// coupling; refuses carry_invariant.  Default false is
        /// byte-identical.
        bool phase_colour_state{ false };
        /**
         * @brief The absent update of a station's carried rows (@c network.coupling_absent_update).
         *
         * A station out of the solve misses every harvest, so its carried rows reach its return on an
         * older stash and take the scalar time update.  With this key, at each epoch a station is
         * absent, its carried wet delay and receiver code bias rows that were harvested at the stash in
         * force take the exact route as for a present station with no observation, and are written back
         * as harvested at this epoch (value, conditional variance, coupling row); the random walk is
         * added each epoch.  A row the exact route cannot take on that stash (factor not formed, update
         * not finite) takes the fallback: its marginal variance on the stash plus q times the gap, its
         * coupling cleared.  A row off the stash is left as it is.  The family horizon is unchanged.
         * Requires @c network.carry_coupling_exact_update (the loader fails without it).  Default off:
         * byte-identical.
         */
        bool coupling_absent_update{ false };
        /**
         * @brief The returning station's carried rows by route, measure-only
         *        (@c network.trace_station_return).
         *
         * At each return of a station to the solve, one event TOPOLOGY sta_return_rows with
         * epochs_absent, the rows at the return, how many took the exact route, the scalar route
         * and the absent update's fallback, and the absent updates written; one run-end line in the
         * exact update's report.  Reads the path with @ref coupling_absent_update off too.  Default
         * off: byte-identical.
         */
        bool trace_station_return{ false };
        /**
         * @brief The covariance identity check, measure-only (@c network.trace_covariance_identity).
         *
         * What enters an epoch as prior must carry the joint covariance the last epoch left, plus the
         * stated noise.  Every kept epoch the check forms, beside the engine's normals, the normals of
         * one honest step from the last epoch's own posterior on the same data, and writes for every
         * station the ratio of the engine's wet-delay variance to the honest one (1 is honest, below 1 the
         * step invented information): @c network_covariance_identity.csv, an event for the lowest
         * ratios and run-end lines (network/diag/CovarianceIdentity.hpp).  Requires
         * @c network.carry_coupling_exact_update and the station's whitened block; refused with the clock
         * clone, whose border columns it does not read.  Default off: byte-identical.
         */
        bool trace_covariance_identity{ false };
        /// Estimate a north and an east troposphere gradient per station
        /// (network.estimate_tropo_gradients): two local columns of every station's block,
        /// born at 0 and estimated afresh every epoch (uncarried), with the partials
        /// mf_grad * cos(azimuth) and mf_grad * sin(azimuth) of the shared observation
        /// equation.  The station-side key; estimation.estimate_tropo_gradients sets the
        /// single-receiver filter's (in a network run, the consumer's) layout.  Default false
        /// is byte-identical apart from the declared run-start rows of the kind.
        bool estimate_tropo_gradients{ false };
        /// The zero-mean prior on each troposphere gradient column
        /// (network.tropo_gradient_prior_sigma_m, m): one row per column and epoch, +1 on the
        /// column and aimed at absolute zero, with weight 1/sigma^2.  One epoch of data
        /// determines a gradient to only 5 to 7 mm, several times its physical size, so the
        /// uncarried columns need this bound; the default 0.001 is that physical size (the
        /// single-receiver filter seeds its gradients with the same
        /// filter.initial_std.tropo_gradient).  0 removes the prior (unbounded columns); a
        /// negative or non-finite value is refused and reset to 0.001.  Read only with
        /// estimate_tropo_gradients.
        double tropo_gradient_prior_sigma_m{ 0.001 };
        /// Zenith sigma of the state's stationary prior (m); the elevation law is
        /// sigma(e) = sigma_zen / sin(max(e, phase_colour_elev_floor_deg)), the sim
        /// fixture's.  Must be > 0.
        double phase_colour_sigma_zen_m{ 0.005 };
        /// Time constant tau (s) of the Gauss-Markov transition.  Must be > 0.
        double phase_colour_tau_s{ 300.0 };
        /// Elevation (deg) below which sigma(e) stops growing.  In [0, 90).
        double phase_colour_elev_floor_deg{ 20.0 };
        /// A carried entry older than this (s) is not folded (the line of sight re-starts
        /// from its birth prior) and is pruned at the harvest.  Must be > 0.
        double phase_colour_max_gap_s{ 900.0 };
        /// Per-line-of-sight trace of the state (@c network_phase_colour.csv: epoch,
        /// station, satellite, elevation, estimate, its standard deviation, born or
        /// carried), written at the harvest.  Trace class; inert without the state.
        bool trace_phase_colour{ false };
        /// The ionosphere-free ambiguity information trace
        /// (@c network_amb_if.csv).  Per station-epoch, per line of sight whose two bands
        /// (the first two of its constellation's traits table: GPS L1/L2, Galileo E1/E5a;
        /// BeiDou is not traced) are both carried in the station's whitened block, the
        /// variance of the ionosphere-free ambiguity combination at the inject (from the
        /// block's prior covariance) and at the harvest (from the harvest block), both
        /// conditional on the border, in full and with the station's common mode over the
        /// lines of sight of the same constellation projected out.  Trace class: no solve
        /// effect.  Inert without the float vehicle's local block.
        bool trace_amb_if{ false };
        /// Per-arc carry-state trace (@c network.trace_amb_state) to
        /// @c network_amb_state.csv (RF-1 §7.4).  One row per carried (station,
        /// satellite, signal) per traced epoch, with what was carried (@c value_abs,
        /// @c var, @c var_first, @c var_birth), what was folded (@c fold_var,
        /// @c folded, @c route), the trajectory's abscissa (@c n_folds, @c age_ep,
        /// @c age_since_relevel_ep) and the arc's events (birth / drop / erase /
        /// stransform).  It gives the per-arc trajectory of the carry itself, which
        /// @c network_prior_residual.csv cannot (it is aggregated per (family, label)
        /// per epoch) and which a per-LOS code-residual statistic only approximates
        /// (design §7.3 step 2).  Measure-only: every value written is read off state
        /// the harvest / inject already computed.  Default off: no file, no rows,
        /// byte-identical.
        bool trace_amb_state{ false };
        /// Epoch stride of @c trace_amb_state: rows are written every N-th processed
        /// epoch (RF-1 §7.4).  1 (default) = every epoch, which the pre-registered D1/D2
        /// fold-trajectory reads need; raise it only to bound the file on a multi-hour,
        /// many-station run (with a stride > 1, @c n_folds and the consecutive-row prior
        /// residual are read on a subsample, so D1's fit abscissa stays @c n_folds,
        /// never the row index).  Event rows (birth / drop / erase) are written every
        /// epoch regardless of the stride, so the event inventory is complete.
        int trace_amb_state_every{ 1 };
        /// How many band pairs the IF-TD detector evaluates per satellite
        /// (@ref NetworkIfPhaseTdPairs) (§14.10).  Default @c First is the original
        /// single pair, byte-identical.  Solve-affecting when armed (new pairs can
        /// flag, and their flags refloat and veto), so it is fingerprinted like any
        /// other detection-shaping knob.  Inert without
        /// @c network.cycle_slip.if_phase_td.
        NetworkIfPhaseTdPairs cycle_slip_if_phase_td_pairs{ NetworkIfPhaseTdPairs::First };
        /// Which MW pairs the network forms (@ref NetworkMwDetectPairs).
        /// Default @c All is the original path, byte-identical.  Detection-shaping
        /// when armed (a pair that is not formed cannot flag, refloat or feed the
        /// common-band scope); inert on a two-band lineage and without
        /// @c network.cycle_slip.mw_detect.
        NetworkMwDetectPairs cycle_slip_mw_detect_pairs{ NetworkMwDetectPairs::All };
        /// Multiplier on the code sigma of an extra-band signal (one whose band is
        /// neither band of the constellation's ionosphere-free pin pair) in the
        /// network solve.  The default 1.0 is byte-identical: the scale is
        /// never applied at 1, so the row weight keeps the exact 1/sigma^2 value.
        /// Values below 1 are refused at load.  The closed-loop consumer is pinned to
        /// 1 in @c deriveClosedLoopConsumerConfig: this is a producer-side lever, and
        /// the consumer's own code weighting is a separate graded variable.
        double extra_band_code_sigma_scale{ 1.0 };
        /// Multiplier on the phase sigma of an extra-band signal in the network solve, the phase twin of
        /// @c extra_band_code_sigma_scale (a diagnostic lever: which of the third band's rows reach the shared
        /// states).  The default 1.0 is byte-identical (never applied); values below 1 are refused at load; the
        /// closed-loop consumer is pinned to 1.
        double extra_band_phase_sigma_scale{ 1.0 };
        /// Anchor-slip handover (docs/record/SPEC_event_harness.md §12.7): when a slip
        /// response frees the arc that anchors a (sat, signal) phase-bias family, stage
        /// the one-epoch candidacy ban so that the same epoch's election hands the
        /// family to a successor at the successor's own carried @c value_abs, instead
        /// of re-realizing the gauge from an arc whose level is about to be re-drawn
        /// from one epoch of code.  Default @c false is byte-identical.
        /// Solve-affecting when armed, but deliberately not fingerprinted: it is a
        /// forward-only response knob (the relevel_free_epoch exemption class), which
        /// changes what a run does after a slip, never the meaning of the state a
        /// snapshot restores.
        bool cycle_slip_anchor_slip_handover{ false };
        /// MW evidence refloat: admit a detect-only MW wide-lane flag to the PASS-A
        /// refloat path on the strength of the detection (how far above its own
        /// adaptive threshold the step stood, on a mature bias-free lane) rather than
        /// on the cleanliness of an integer the consumer never applies.  The legacy
        /// admission reuses the T0 repair gate (known integer, rounding residual
        /// <= turbo_edit_frac_max), which drops real slips: a -99 cycle L5 step
        /// flagged at 78x threshold with a 0.183 cycle residual (1.07 m on a 5.86 m
        /// lane, inside the lane's own 1 sigma) was refused.  Default @c false is
        /// byte-identical; the counters are collected either way, so a run with it
        /// off reports what the rule would have admitted.  Solve-affecting when armed,
        /// fingerprint-exempt (forward-only response knob, the relevel_free_epoch /
        /// anchor_slip_handover class).
        bool cycle_slip_mw_evidence_refloat{ false };
        /// Evidence gate: the flag's |deviation| / threshold must reach this.  3.0 is
        /// the value the false-alarm census was taken at: every mature bias-free
        /// detection at or above it on a quiet 240-epoch, 60-station leg was a real
        /// slip.
        double cycle_slip_mw_evidence_ratio_min{ 3.0 };
        /// Evidence gate: the arc's sample count at the flag must reach this.
        /// Young arcs have no established level, so their "deviation" is measured
        /// against a threshold that is itself still converging.
        int cycle_slip_mw_evidence_min_arc_epochs{ 10 };
        /// MW re-flag skip: an MW flag that re-detects a step the network has already
        /// answered does not free a band again when that band was re-levelled at or
        /// after the epoch the step entered the data (@c MwSlipResult::step_epoch_s).
        /// Without it, one slip is freed twice: the receiver's LLI frees the arc at its
        /// epoch, and the MW detector, whose arc statistics the uncombined LLI policy
        /// keeps, flags the same step one to four epochs later against its pre-slip
        /// level and frees the arc again, discarding the re-convergence in between.
        /// Default @c false is byte-identical; the census is collected either way.
        /// Solve-affecting when armed, fingerprint-exempt (forward-only response knob,
        /// the relevel_free_epoch / anchor_slip_handover class).
        bool cycle_slip_mw_reflag_skip{ false };
        /// Common-band scope (SPEC_event_harness.md §14): free only the band the
        /// evidence names.  A single-band slip on a triple-frequency arc moves every
        /// MW pair that contains the band (an L5 slip fires (1,5) and (2,5) and leaves
        /// (1,2) silent), and each firing pair's drain refloats both of its bands, so
        /// the per-epoch union is all three: the §9 all-band floor (0.45-0.65 cyc for
        /// 45 epochs at low elevation) paid for a slip that touched one band.  This
        /// knob forms one per-(station, satellite, epoch) verdict from positive
        /// exoneration (a silent, mature MW pair exonerates both of its bands), and
        /// every drain then frees only those of its bands that are implicated.
        /// Without exoneration the response is unchanged.  Deliberately not the
        /// retired study-3 band scope, which picked the band from the MW/GF
        /// decomposition and was falsified on the storm bed; this rule
        /// is set-theoretic and needs no decomposition.  Default @c false is
        /// byte-identical (no verdict object is consulted).  Solve-affecting when
        /// armed, fingerprint-exempt (forward-only response knob, the
        /// relevel_free_epoch / anchor_slip_handover class).
        bool cycle_slip_common_band_scope{ false };
        /// Exoneration maturity gate: a silent MW pair may exonerate its bands
        /// only when its arc has at least this many samples.  An immature arc could
        /// not have flagged at all, so its silence carries no information, and
        /// affirming cleanliness from it would keep a genuinely slipped band pinned.
        /// The detector's own affirmative-cleanliness set already requires 10
        /// samples, so the default is inert by construction; a larger value tightens
        /// it, and the counter @c cb_immature_pairs reports what it refused.
        int cycle_slip_common_band_min_arc_epochs{ 10 };
        /// Reference-arc clause of the common-band scope (§22).  The scope's IF-TD
        /// veto refuses a silent MW pair only when the pooled IF-TD test flagged it,
        /// and on the chain's reference satellite that test is structurally
        /// unavailable: its double difference is identically 0
        /// (@c IfJumpInfo::is_reference), so `|dd − med| > thr` is false however large
        /// the slip, and the pair lands in the silent set as if it had been cleared.
        /// Armed, such a pair is untested instead: refused as an exonerator, counted,
        /// and named `iftd(<pair>)=ref_arc` in the verdict basis.  An equal-count slip
        /// on a reference arc then falls back to the all-band response instead of
        /// narrowing to an innocent band (measured on field data, SPEC_event_harness
        /// §20.1/§22).  Applies to every chain's reference, the first chain included:
        /// the per-station reference gate is a separate instrument whose decision the
        /// preview never sees.  Cost: a genuine single-band slip on that arc also
        /// stops narrowing when its only silent pair is the untested one.  Requires
        /// @ref cycle_slip_common_band_scope (the loader disarms and warns without it).
        /// Default @c false is byte-identical: the untested set is never populated and
        /// the rule's branch is unreachable.  Solve-affecting when armed,
        /// fingerprint-exempt (forward-only response knob, the
        /// @ref cycle_slip_common_band_scope class).
        bool cycle_slip_common_band_ref_arc{ false };
        int    trace_dd_fractional_epoch_stride{ 1 };  ///< Write @c network_dd_fractional.csv only every Nth processed epoch (1 = every epoch) (T2e).  Fraction statistics do not need every epoch; combined with @ref trace_dd_fractional_max_pairs this makes a traced convergence run affordable.  Trace only (never folded into the warm-resume fingerprint).  Inert unless @ref trace_dd_fractional.
        /// Emit @c network_phase_anchor.csv (S1): per processed epoch, one row per
        /// gauge-pinned ambiguity as (week,tow,cons,signal,sat,anchor_sta), i.e. which
        /// station realizes the phase datum for each (constellation, signal,
        /// satellite) freedom.  This is the anchor-partition input of the lane-ladder
        /// spectrometer: the open datum hypothesis predicts that DD satellite pairs
        /// pinned at different stations are non-integer while same-anchor pairs stay
        /// clean, and that split cannot be tested without the map.  No other artifact
        /// provides it: @c network_anchor_info.csv is the a-priori clock anchor (no
        /// signal, no station) and @c network_dd_fractional.csv deliberately skips
        /// pinned ambiguities.  The row count is bounded by the number of gauge
        /// freedoms (satellites x signals), not by station pairs, so it is affordable
        /// even at 305 stations.  Trace only: read straight off the election that
        /// already ran, never folded into the warm-resume fingerprint; off is
        /// byte-identical.
        bool   trace_phase_anchor{ false };
        int    epoch_decimation_n{ 1 };  ///< Process only every Nth synced epoch in the network loop (1 = off = every epoch) (T2e).  N = 2 gives a 60 s effective rate and roughly halves convergence wall time; the convergence horizon is driven by physical time, so a coarser rate loses little.  Estimation-relevant (it changes the carried-state cadence and the process-noise dt), so it is folded into the warm-resume fingerprint when != 1 and a decimation mismatch invalidates a resume.  The physical-time start-offset and max-duration guards still evaluate on every raw epoch (no overshoot).
        bool   iono_supply_formal_sigma{ false };  ///< When supplying the co-estimated SH-VTEC slant iono to the closed-loop consumer (@c closed_loop.consume_network_iono), RSS the formal σ of the SH coefficients (√(aᵀ Q_sh a), mapped to slant metres) onto the per-LOS representativeness floor, enforce a floor after the scale, and skip the supply for satellites without fresh OSB (satellite code bias) coverage this epoch, since an under-observed field value is not reliable (T3f).  In-process supply only (no product bytes); off: the representativeness-floor-only σ (byte-identical consumer solution).
        bool trace_flag_rates{ false };   ///< Log a per-tier flag-rate summary at the end of the run (B8): for each RAIM/QC tier (IF-phase slip, within-epoch trigger, post-fit RAIM cell/consensus, clock-model NIS, clock monitor), accumulate {opportunities, flags} over the run and report the realized rate against the one-sided Gaussian α implied by the configured k.  Also writes @c network_flag_rates.csv and @c network_run_summary.csv (L3).  Measurement only, no threshold or decision change; off (default) is byte-identical.
        double rhs_attrib_tow{ -1.0 };    ///< Reduced-RHS class attribution (filter/NetworkRhsAttrib; diagnostics only, not fingerprinted): first target TOW at/after which the per-class attribution dump fires (< 0 = off, the default).  Dumps `logs/rhs_attrib/attrib_<tow>.csv` plus per-class full vectors, with an explicit closure check against the kernel's reduced RHS.
        int    rhs_attrib_n_ep{ 2 };      ///< Number of consecutive processed epochs to attribute starting at @ref rhs_attrib_tow (default 2: a pre-break/break pair).

        // --- Prefit census / structural fuse / topology ledger / flight recorder ---
        // docs/SPEC_prefit_census_observability.md.  All default-off, structurally
        // byte-identical when off, and none fingerprinted (forward-only observability,
        // as with the eq34 hygiene), so a shared-snapshot replay
        // leg with any of them armed stays a valid A/B against an unarmed control.  The
        // fuse is the one solve-affecting member of the family and has its own arm.
        bool   trace_prefit_census{ false };  ///< Per-data-class common-mode-removed prefit statistics into @c network_epoch_status.csv, plus PREFIT-tier `prefit_exceedance` events (INC-1).  Measure-only.  The metric is per station and row type, robust-centred (s = |y − median_t(y)|·√w), in effect a between-satellite single difference, so a whole-station receiver-clock step (ms-scale, |y| ≈ 3e5 m on every row) cancels while a single parked cell does not.  It is the one pre-solve screen that sees such a cell: post-fit σ̂0 absorbs it through the free ambiguities, and `raim_within_epoch` is gated on carry_warm.
        /**
         * @brief Event domain of INC-1: which data classes may raise a
         *        `prefit_exceedance` event (default @c "code,sh,other"; @c "all"
         *        includes phase).  The per-class columns always report all four.
         *
         * On a 63-station, 121-epoch replay at threshold 1e3, the four classes behave
         * very differently as tripwires:
         *
         *  - @c obs_code: 6 events, all on the injected fault cell and none elsewhere,
         *    with s growing as the fault intensified.  No false positives.
         *  - @c iono_sh_row: 51 events over 44 stations, clustered just over the
         *    threshold (s ≈ 1.2–2.4e3), with one outlier 40× higher on the epoch after
         *    the discharge.  Usable: the real event stands out from the floor.
         *  - @c obs_other: 0 events.
         *  - @c obs_phase: 608 events over 55 stations.  A phase row's prefit
         *    innovation is arc-specific (it contains that arc's ambiguity
         *    linearization point), so a station's phase rows are not a common-mode
         *    population: the station median can move by more than 100 km within one
         *    leg while individual rows sit over 100 km away from it.  The median is
         *    not a centre there, and the statistic carries no information: 91 % of
         *    all events, none of them findings.
         *
         * Phase events at that rate would bury the real ones, so phase is out of the
         * event domain by default and its suppression is counted
         * (`events_class_skipped`), never silent.  Tokens: @c code, @c phase,
         * @c other, @c sh, @c all, @c none.
         */
        std::string prefit_event_classes{ "code,sh,other" };
        double prefit_event_sigma{ 1000.0 }; ///< Event threshold on the standardized deviation (INC-1).  Deliberately a factor of about 25 above the storm-time level (~40σ): this instrument targets the wiring, seed and model-fault regime, not robustness tuning.
        int    prefit_event_holdoff_ep{ 20 };///< Per-(event, station, satellite, class) event rate limit, in processed epochs (INC-1/INC-2).  A parked cell keeps logging its identity (so its duration is readable) without writing 120 rows per hour.
        double prefit_fuse_sigma{ 0.0 };     ///< Structural fuse threshold (INC-2; 0 = off).  Solve-affecting: a data row whose common-mode-removed s exceeds this has its weight capped to w·(S/s)², a continuous, order-preserving cap rather than a drop (the prefer-fallback directive), so the row still carries sign information.  Skips rows with w ≥ 1e6 (pin/constraint regime) and rows whose station type-median was unavailable (n < 4).  Recommended value when armed: 1e3, a factor of about 260 below the measured fault cell (s ≈ 2.6e5) and about 25 above the storm-time level (~40σ).  It also bounds the discharge magnitude of any future release of a parked bad state, whatever the valve.
        /**
         * @brief Fuse domain of INC-2: the comma-separated data classes the cap may act
         *        on (default @c "code,sh"; @c "all" = every data class = the spec's §4
         *        form).
         *
         * Deviates from SPEC_prefit_census_observability §4 ("For DATA-class rows only")
         * on measured evidence.  A phase row's prefit innovation contains the arc's free
         * ambiguity linearization point, and the state initializer seeds a fresh arc so
         * that its innovation is ~0 while its converged peers carry the station's
         * residual phase level.  In steady state that level is ~1 m (against a code
         * median of ~20 m) and nothing is near the fuse; but on a warm-resume or
         * cold-start epoch every arc is re-seeded at once, and the pool's centre is
         * whatever the seeding produced (a phase median of −4248 m two epochs after a
         * resume gave s ≈ 3.8e5 on a fault-free row).  Capping those weights would slow the
         * re-convergence of every new arc for no fault: a row whose own free state
         * absorbs the offset exactly is a birth, not a fault.
         *
         * @c obs_code and @c iono_sh_row have no such free per-row absorber (the
         * receiver clock and code bias are shared across satellites, so a
         * single-satellite excursion survives the centring), which is why they form
         * the default domain; the fault class the fuse targets is an @c obs_code cell,
         * so the designed target is fully covered.  Widen to @c "all" deliberately, on
         * its own arm, if a phase-side fault is ever the thing being fused.
         *
         * Tokens: @c code, @c phase, @c other, @c sh, @c all, @c none.  Inert unless
         * @ref prefit_fuse_sigma > 0.
         */
        std::string prefit_fuse_classes{ "code,sh" };
        double seed_birth_check_sigma{ 0.0 };///< Seed-birth tripwire (INC-3; 0 = off).  Measure-only: applies the INC-1 statistic at this tighter threshold to the rows of a (station, satellite) whose per-LOS states were born this epoch.  A correctly self-seeded birth has s ≈ 0 by construction, so any fire localizes a seed-path defect to an exact epoch and site (recommended 100).  Makes the census walk run even with @ref trace_prefit_census off.
        bool   trace_topology{ false };      ///< Topology ledger (INC-4): TOPOLOGY-tier events for estimation-topology changes: per-station SH-tie row-count deltas, per-(station, satellite) row-kind changes while the satellite stays present, and shared-column registry deltas.  Measure-only; makes the census walk run.
        bool   rhs_attrib_on_trip{ false };  ///< Flight recorder (INC-5): arm the estimator's shared-info capture recorder every epoch and fire @ref networkRhsAttribution automatically at the first trip of a QC era (A4 σ̂0 withhold, clock runaway, a₀₀-band exit), instead of at a hand-picked @ref rhs_attrib_tow.  With this armed, the next discharge of any class is attributed to its source in the run where it first happens, without a separate investigation.
        bool   rhs_attrib_on_trip_prev{ true }; ///< Also dump the retained previous epoch on a trip (INC-5).  The pre-trip frame is the informative one: it shows the weight flip that the trip epoch alone shows only as its aftermath.  Costs one epoch of retained assemblies and kernel blocks (order 100 MB at 63 stations), so it disables itself above @ref rhs_attrib_prev_max_stations.
        int    rhs_attrib_prev_max_stations{ 128 }; ///< Network size above which previous-epoch retention is disabled, with a one-shot warning (INC-5).  A trip still dumps the current epoch.
        // --- Redundancy / testability census (docs/record/SPEC_redundancy_census.md;
        //     filter/NetworkRedundancyCensus) --------------------------------
        // Measure-only and not fingerprinted, like the rhs_attrib block above: a
        // shared-snapshot replay leg with only these armed stays a valid A/B against
        // an unarmed control.  Magnitude alone cannot separate a fault from an
        // extreme (a 1 ms receiver clock step is 3e5 m on every row of a station at
        // once); the discriminator is testability, and the alarm is the cross-flag
        // "uncheckable and large", never either half alone.
        int    redundancy_census_stride{ 0 };   ///< Row-redundancy and unobservable-local sweep every Nth processed epoch (0 = off, the default).  Recommended 10 when armed, one sweep per 5 min at 30 s cadence: a parked state persists for many epochs, so minutes of detection latency are acceptable for an alarm, and the 100-300 ms sweep cost is amortized.  A flight-recorder trip epoch (an armed @ref rhs_attrib_tow window) always forces a full sweep regardless of the stride phase.
        double redundancy_eps{ 0.05 };          ///< Local redundancy floor: a data row with @f$r_i < \varepsilon@f$ is uncheckable, since its misfit is invisible to every residual-based test (post-fit RAIM, sigma0, robust weighting) because Baarda's minimal detectable bias scales as @f$1/\sqrt{r_i}@f$.  Always counted; evented only in combination with @ref redundancy_hot_sigma.
        double redundancy_hot_sigma{ 1000.0 };  ///< Magnitude half of the cross-flag: the centred standardized prefit deviation above which an uncheckable row becomes a @c uncheckable_hot_cell event.  The measured parked fault cell sat at 2.6e5 and the storm-time level tops out near 40, so the default leaves a margin of a factor of about 260 and about 25 respectively.  An uncheckable row below this (for example a fault-free single-frequency rising satellite) is counted and never evented, per the prefer-fallback directive.
        double redundancy_pivot_eps{ 1e-8 };    ///< Unobservable-local floor (INC-2), relative to the station's median @f$N_{rr}@f$ LDLT pivot (the absolute scale is set by the measurement weights and varies by decades between an ambiguity column and a ZWD column).  A column below it carries essentially no information this epoch.
        double redundancy_escalate_sigma{ 0.0 };///< Free-tier escalation trigger (0 = off).  When > 0, the O(rows) centred prefit census runs on every station every epoch, and any station whose largest centred deviation exceeds this gets a targeted single-station redundancy sweep at the next epoch (~2-5 ms).  The free tier detects that something is large; the redundancy sweep tells whether it is checkable.  Works with @ref redundancy_census_stride = 0.
        int    redundancy_event_holdoff_ep{ 20 };///< Per-(station, satellite, class) event rate limit in sweep passes: a parked cell keeps logging its identity, but not 120 times per hour.
        // --- Baarda reliability numbers / MDB (docs/record/SPEC_redundancy_census.md;
        //     filter/NetworkMdb) ----------------------------------------------
        // Measure-only, default-off and not fingerprinted, like the two blocks
        // above.  A port of the quartet in KalmanFilter::computeResidualQc_, not a
        // new mechanism: wherever @f$r_i@f$ already exists, one division gives
        // @f$\mathrm{MDB}_i = \sigma_i\delta_0/\sqrt{r_i}@f$, the size in metres of a
        // fault that could hide in that row at this epoch.  It makes the census's
        // uncheckable flag quantitative and the RAIM thresholds interpretable; no
        // decision is wired to it.
        bool   mdb{ false };                    ///< Master switch.  Requires an @f$r_i@f$ source: @ref redundancy_census_stride / @ref redundancy_escalate_sigma, or network.raim_redundancy_normalize on a live network.raim.  The loader fails with an error when neither is armed: without a redundancy source there is nothing to divide by, and the run would report zero rows, indistinguishable from a genuine negative result.
        double mdb_event_m{ 1.0 };              ///< Reporting threshold in metres (0 = no events): a finite MDB above it emits an @c MDB / @c mdb_exceedance event.  Not a gate: no deweight, admission or withhold reads it.  Per (station x row class) the worst finite row is the one named; the full above-threshold population is in the trace's @c n_over column.
        int    mdb_event_holdoff_ep{ 20 };      ///< Per-(station, satellite, class) MDB event rate limit, in flush passes (the PREFIT/redundancy holdoff convention).  MDB moves slowly (it is geometry), so an unthrottled stream would repeat the same cell every epoch for hours.
        // --- Gross line-of-sight screen (docs/record/SPEC_event_harness.md §24.18;
        //     filter/NetworkGrossLos) ----------------------------------------
        // The one acting mechanism among these census blocks; everything else here is
        // measure-only.  Default off, byte-identical when off, not fingerprinted.
        //
        // Why it exists: every post-fit tier the producer owns pools carried-ambiguity
        // phase rows (the pool in Raim.cpp admits a row by
        // `|A_r(row, amb_col)| > 0.5`, which is +1 on a phase row and 0 on a code row),
        // so a code-only gross error on one line of sight is structurally invisible to
        // RAIM's consensus, to its median-polish attribution and to its σ̂₀.  MDB sees
        // the row, but its statistic is a reliability number (δ₀σ/√r; it never reads
        // the residual) and its action column is the literal `"observe"`
        // (Mdb.cpp:286).  Measured consequence: a line of sight 75 to 142 m off
        // on three code signals lived 31 epochs with `network_raim.csv` filing no rows,
        // and over 6 h such lines accumulate until a whole station's solution is
        // corrupted (code rms 54 m, ZWD 197 m).
        //
        // What it is: a per-(station, satellite) LOS state machine over the post-fit
        // code residuals, standardized by each row's own σ.  The pooled σ̂₀ is
        // deliberately not the denominator: on a corrupted hour the pool inflates and
        // would disarm the screen exactly when it is needed.  Both edges are events
        // with counters (standing invariants #4 and #7).
        bool   gross_los_screen{ false };       ///< Master arm.  Off: the seam returns on entry (the driver calls it every epoch), no state is allocated, no row weight moves and the assembly's code-deweight map is never populated (byte-identical).  On: per (station, satellite), when at least @ref gross_los_min_rows code rows have |v|·√w above @ref gross_los_k for @ref gross_los_epochs consecutive epochs, the LOS is declared gross: its carried ambiguity levels are erased, its per-LOS iono carry is erased (so the LOS re-draws its slant iono from the SH tie), its ambiguities are marked pending-reseed, and its code rows fold at σ × @ref gross_los_deweight until the residual returns under @ref gross_los_clear_sigma for @ref gross_los_clear_epochs epochs.  The epoch always emits (adapt-and-emit): the screen never withholds an epoch, although the GL-2 wire withhold and the emission exclusion can drop single satellites from an emission.
        double gross_los_k{ 8.0 };              ///< Declaration bar in units of the row's own σ (the statistic is @f$|v_i|\sqrt{w_i}@f$ with @f$w_i = 1/\sigma_i^2@f$, so the bar means that the code observation missed by k of its own sigmas).  8.0 is §24.18's pre-registered value: the motivating gross rows ran at ~150σ and the quiet code population's q99 is well under 8, so the bar sits between them with about a decade of margin on each side.  Report the |v|/σ distribution over all LOS before tuning this (§24.18's third frozen reading).
        int    gross_los_min_rows{ 2 };         ///< Minimum number of the LOS's own code rows that must clear @ref gross_los_k in the same epoch.  §24.18's "≥ 2 signals": a real gross line of sight is wrong on every code band at once (its error is a range error, not a dispersive one), while a single heavy-tailed row is one band's multipath.  Counted as rows rather than distinct signal labels on purpose: a code row of a posture whose satellite code biases are external, or of the W6 datum signal, carries no @c CB: column and therefore has an empty signal label, so a distinct-label test would under-count exactly there.  The distinct labels that were over the bar still go into the event's detail.
        int    gross_los_epochs{ 2 };           ///< Consecutive epochs of evidence before the declaration.  1 = act immediately.  Absence resets the streak (an unobserved epoch is not evidence either way), the same "rebuild the streak map from this epoch's flagged set" rule the RAIM isolated-arc persistence gate uses.
        double gross_los_clear_sigma{ 3.0 };    ///< Re-coupling bar, same units as @ref GnssProcessor::NetworkConfig::gross_los_k "gross_los_k": the LOS's worst code row must sit under this to count toward clearing.  Deliberately far below @ref GnssProcessor::NetworkConfig::gross_los_k "gross_los_k": the gap is hysteresis, so a line of sight hovering at the declaration bar cannot flap between the two edges every epoch.
        int    gross_los_clear_epochs{ 2 };     ///< Consecutive epochs under @ref gross_los_clear_sigma before the LOS is released.  The re-coupling edge of standing invariant #7: the response is lifted only after the data have re-validated the line of sight, and the lift is itself an event.
        double gross_los_deweight{ 100.0 };     ///< σ multiplier applied to a gross LOS's code rows while it is declared: the row folds at @f$w/f^2@f$ (σ × f), so the default 100 leaves the row contributing @f$10^{-4}@f$ of its nominal information.  A cap, not a drop (the prefer-fallback directive): the row keeps its sign and still re-anchors the float if everything else about the LOS goes away.  Phase rows are untouched (the phase side has its own responses: the erase and pending-reseed above).
        double gross_los_max_gap_s{ 900.0 };    ///< The absent-satellite edge of standing invariant #1.  A declared LOS not seen for longer than this expires (its own event) and its deweight lifts, because the next sighting is a new arc with a new ambiguity and the old evidence does not apply to it.  Without this, a deweight set once would carry over to a fresh arc unnoticed, the failure that the re-coupling edge of standing invariant #7 names.
        int    gross_los_warmup_epochs{ 120 }; ///< Maturity horizon: no declaration before this many emitted epochs (0 = act from epoch 1).  Measured, not chosen: without it, a 20-epoch smoke declared 39.5 % of LOS-epochs gross, the ×100 code deweight removed the information the cold solve needs to determine the receiver clocks, and the SH health gate then withheld 9 of 20 epochs.  A cold post-fit code residual reflects the unconverged station block, not a fault; every other acting tier here carries the same guard for the same reason (@c network.raim_maturity_gate / @c networkWarmupRampLifted, which suppress isolated arcs until the filter has settled, since before that they drive a self-sustaining warm-up churn).  120 epochs = 1 h at 30 s, the horizon over which the measured over-bar fraction settles.  The screen still screens during warm-up (its counters and its |v|/σ census are live); it only does not declare, so the run reports what it would have done.
        double gross_los_max_station_frac{ 0.5 }; ///< Whole-station stand-down: if more than this fraction of a station's screened lines of sight clear the bar in one epoch, the screen makes no new declaration at that station this epoch and reports this in its own event.  A gross line of sight is isolated by definition: when most of a station's lines of sight are over the bar, the fault is the station's (or with the estimator's own state for it, such as a 197 m ZWD, rather than ten bad measurements), and deweighting every code row of that station removes exactly the information that determines its clock and troposphere.  This screen cannot repair a station, so it stands down.  1.0 disables the guard.
        // --- Whole-satellite stand-down (GL-2, §24.19) ------------------------
        bool   gross_los_sat_standdown{ false }; ///< Master switch of GL-2.  Off: no satellite tally is built, no satellite state is allocated, and the run is byte-identical.  On: when the gross-LOS rule puts the same satellite over the bar at ≥ @ref gross_los_sat_min_stations stations in one epoch, that is a satellite fault, not N line-of-sight faults.  The per-LOS declarations for it are refused (and any standing one released), and the satellite is routed to the two responses the producer already has for a cross-station consensus fault: the per-satellite retro disc bump (`ura_retro_sats` → `NetworkSolPrep` → `markSatDiscontinuity`) and, under @ref gross_los_sat_wire_withhold, the per-satellite wire withhold (pruned from `sol.sats` as the RT0-5 runaway quarantine and the RTA-10 carve-out prune theirs).  Measured motivation: in one epoch the per-LOS screen declared ten lines of sight, all on one satellite at ten stations on four continents, and deweighting them all degraded the held-out consumer to 56 m for an hour.
        int    gross_los_sat_min_stations{ 3 }; ///< Number of stations that must have the same satellite over the bar in one epoch for the satellite stand-down to fire.  Deliberately the same number and meaning as @c network.raim_min_stations ("a satellite so flagged at >= 3 stations is refloated network-wide"): this is that rule's code-side counterpart, and the two must agree on what counts as a satellite fault.  The trigger is the over-bar count, not the declared count, so the satellite is caught on its first bad epoch rather than after the per-LOS persistence gate has spent two.
        bool   gross_los_sat_wire_withhold{ true }; ///< Whether a stood-down satellite is also pruned from the epoch's emission (a per-satellite wire withhold, never an epoch withhold: every other satellite still emits, and the epoch is still adapt-and-emit).  The consumer is informed by the retro disc bump, which lands with mark-==-land semantics at the satellite's next actual emission.  False arms the disc bump alone: the A/B that separates "the consumer needed the satellite dropped" from "the consumer needed to be told".
        int    gross_los_event_holdoff_ep{ 0 }; ///< Per-(station, satellite) rate limit on GROSSLOS events, in screened epochs.  0 = no limit, the right default here: unlike MDB/PREFIT this stream is edge-triggered (one declare and one clear per episode), so it limits itself, and every row of it is an identity the grade needs.
        // --- Completing the screen (RF-3b; docs/record/refound/RF-3_code_row_qc_2026-09-22.md
        //     §4, requirements F1 to F4 of runs/_msc/rf3_read_report_2026-09-22.md).
        //     Each of the four defaults to the original behaviour.
        /// How @ref gross_los_min_rows is read (RF-3b B1, F1).  @c Fixed (the original
        /// behaviour): at least that many of the LOS's code rows must clear the bar
        /// together, which a line of sight with fewer rows than the constant can never
        /// meet.  The RF-3 read found this to be why four of the six largest episodes
        /// were unreachable: those lines of sight had one code row, their stations having
        /// lost every other signal.  @c Available reads the bar as
        /// @c min(gross_los_min_rows, the LOS's code rows this epoch), so a one-row line
        /// of sight is reachable while a multi-row one keeps the multi-band
        /// corroboration the rationale above relies on.  A flat @c gross_los_min_rows = 1
        /// also reaches family S (gross rows at full weight 101 -> 33) but removes that
        /// corroboration everywhere; the rule keeps both.
        NetworkGrossLosMinRowsRule gross_los_min_rows_rule{ NetworkGrossLosMinRowsRule::Fixed };
        /// The decoupling edge of standing invariant #7 (RF-3b B2, F2).  Off (the
        /// original behaviour): a declaration erases the line of sight's carried level
        /// and per-LOS iono, and the freed states then re-determine themselves from an
        /// epoch whose only code row is folded at σ × @ref gross_los_deweight, an
        /// under-determined fit, after which the folded row's residual is a random walk
        /// rather than a measure of the fault.  Measured: two declared rows grew from
        /// about 110 and 195 m to over 400 m, and because the release test ("the worst
        /// row under @ref gross_los_clear_sigma") cannot fire on a runaway, both ended by
        /// expiry at the 900 s horizon rather than by release.  On: the freed states are
        /// held.  The line of sight's carried ambiguity levels and its iono carry are
        /// frozen at their pre-declaration values and variances with zero process noise,
        /// their border coupling and joint block cleared (the decoupling half), and
        /// re-applied after every harvest for as long as the declaration stands, so the
        /// phase rows fold against a fixed prior and the folded code row's residual stays
        /// a measure of the fault.  Release then becomes the normal exit and expiry the
        /// exception.  Solve-affecting; requires @ref gross_los_screen.
        bool   gross_los_bound{ false };
        /// Same-epoch emission exclusion (RF-3b B3, F3).  Off (the original behaviour):
        /// the screen runs after the epoch's emission, so a declaration first reaches the
        /// wire one epoch later, and the two largest rows of every episode are emitted
        /// before any response lands.  On: the screen's decision half (assessment, state
        /// machine, both edges, the deweight publish) moves ahead of the emission, and
        /// the declared line of sight is excluded from its satellite's contributor set for
        /// that epoch.  If the satellite's remaining contributing stations fall below
        /// @ref gross_los_sat_min_stations, its records are withheld for the epoch (a
        /// per-satellite withhold, never an epoch withhold: every other satellite still
        /// emits); otherwise the satellite is emitted with the producer's existing
        /// per-satellite discontinuity mark, so the consumer is told the contributor set
        /// changed.  The emitted clock and code bias are joint-solve shared states copied
        /// straight out of @c x_s, so there is no per-contributor decomposition to
        /// subtract: changing the value would require a second network solve of the
        /// epoch, which this knob does not do.  The carry response still runs after the
        /// harvest, where it must.  Solve-affecting (through the moved decision's
        /// one-epoch shift of the maturity horizon and the earlier deweight publish);
        /// requires @ref gross_los_screen.
        bool   gross_los_emit_exclude{ false };
        /// The emission exclusion's mark at the edges of a declaration only (card GLM).  Off (the
        /// original behaviour): under @ref gross_los_emit_exclude a satellite is marked
        /// discontinuous at every epoch in which any station holds a declared line of sight to it,
        /// so a standing declaration costs every user that satellite's phase continuity for as
        /// long as it stands.  On: the satellite is marked at an onset (the epoch at which the set
        /// of stations whose declared line of sight is out of its contributor set gains a station)
        /// and at a re-seeding release (the cold bound's declaration, refloat, release or expiry,
        /// which re-seed the carried ambiguity); the other epochs of a standing declaration are
        /// not marked and are counted.  An ordinary clear is not marked: the emitted values do
        /// not step there (card GLM, A0).  The withhold for want of contributors is unchanged.
        /// Read only under @ref gross_los_emit_exclude; changes the product's discontinuity marks
        /// and counters, never the solve.
        bool   gross_los_emit_edges{ false };
        /// The tested edges of a declaration (gates/gross_row_2026-12-18/GROSS_ROW_EDGES.md).  Off (the
        /// original behaviour): the declaring epoch is solved, emitted and harvested with the gross code rows
        /// at full weight (the response runs after the harvest), a release counts an epoch on which the line of
        /// sight's code cannot be tested (one band, or a residual of 0), and a line of sight released and
        /// declared again keeps the same short hold.  On, three parts: (a) the within-epoch tier leaves every
        /// code row of a line of sight the screen would declare out of the epoch and re-solves it before the
        /// emission and the harvest (requires network.raim_within_epoch and a warm carry; inert otherwise);
        /// (b) a release counts only epochs with code on two bands or more and a residual over 1 mm, and an
        /// untested epoch neither counts nor resets the streak; (c) a line of sight declared again within
        /// 1800 s of its last release needs @ref gross_los_clear_epochs x 2^n tested epochs to release (n its
        /// re-declarations in the window, at most 16 epochs).  Solve-affecting; requires @ref gross_los_screen.
        /// Not fingerprinted, like the screen's other keys.
        bool   gross_los_tested_edges{ false };
        /// Station-level tier of the whole-station guard (RF-3b B4, F4).  Off (the
        /// original behaviour): when the guard fires (@ref gross_los_max_station_frac) it
        /// only holds this epoch's declarations, and the next epoch declares the same
        /// lines of sight one by one on the same evidence, which turns a station fault
        /// into N line-of-sight faults.  On: the guard becomes a station-level verdict
        /// with its own two edges (@c station_declare / @c station_release), folding
        /// every one of the station's code rows at @ref gross_los_deweight and, under
        /// @ref gross_los_bound, holding its freed states as a per-LOS declaration does.
        /// Released when the station's over-bar fraction sits at or under the cap for
        /// @ref gross_los_clear_epochs consecutive screened epochs.  Solve-affecting;
        /// requires @ref gross_los_screen.
        bool   gross_los_station_tier{ false };
        /// Cold-start absolute bound, metres (see
        /// docs/record/refound/ICF_ignition_code_fault_2026-10-09.md section 3).  0 (the default)
        /// = off.  Before the maturity horizon (@ref gross_los_warmup_epochs) the screen
        /// makes no declaration on its σ-standardized bar, because a cold post-fit code
        /// residual measures the unconverged station block.  A residual of tens of metres
        /// is not that: on the two 2 h goldens the largest post-fit code |v| of any line
        /// of sight in the first 120 epochs is 6.70 m (field) and 4.88 m (sim), while the
        /// faulty L1 channel of BSHM00ISR G07 reaches 24.2 m at its first visible epoch
        /// and grows 40 to 50 m per epoch after it.  With a positive value, inside the
        /// maturity horizon a line of sight whose largest post-fit code |v| this epoch
        /// exceeds the bound is declared at once (one epoch, no persistence), with the
        /// screen's own response: its carried ambiguities are erased and marked
        /// pending-reseed, its per-LOS iono and phase-colour carries are erased, and its
        /// code rows fold at σ × @ref gross_los_deweight.  While that declaration stands,
        /// every epoch on which the bound is exceeded again re-applies the erase, so a
        /// re-stashed ambiguity cannot make the line of sight redundant again (with the
        /// ambiguity free, the phase rows carry nothing to the shared states).  The
        /// release is the screen's own test (@ref gross_los_clear_sigma for
        /// @ref gross_los_clear_epochs), and it erases the carry once more, so the line
        /// of sight reconnects on a fresh ambiguity rather than one that absorbed the
        /// fault.  A station with more than @ref gross_los_max_station_frac of its lines
        /// of sight over the bound declares none of them (a station fault).  Requires
        /// @ref gross_los_screen; inert under @ref gross_los_bound (the hold would keep
        /// the faulted level the response erases).  Solve-affecting; not fingerprinted,
        /// like the screen's other knobs (it changes which rows are trusted, not what a
        /// carried state means).
        double gross_los_cold_bound_m{ 0.0 };
        /// Test-only (the integer-ambiguity ladder): when > 0, PASS B appends
        /// one row per slant-ionosphere column tying it to absolute zero with this sigma
        /// (metres), so the estimator matches a fixture simulated without ionosphere
        /// (gnss_simulator: iono.background_source analytic, quiet_vtec_tecu 0,
        /// storm_scale 0).  Never meaningful on real data.  0 (the default) = off,
        /// byte-identical.  Solve-affecting; not fingerprinted.
        double sim_zero_iono_sigma_m{ 0.0 };
        // --- Datum graph census (docs/record/SPEC_datum_graph_census.md;
        //     filter/NetworkDatumGraph) ----------------------------------------
        // Measure-only, default-off and fingerprint-safe, like the blocks around it.
        // The S-basis dimension is detected spectrally (the null-space gate counts
        // near-zero eigenvalues; SBC derives the epoch's extras from the same
        // normals) but never explained.  LASER 5-62/5-63 gives the structural form
        // (rank deficiency = d.k over k disjoint components; "knowing the type of
        // observations involved could indicate the rank of A"), and the measured
        // GPS+Galileo extras were exactly a support-structure split (per-satellite
        // channel-family PB<->iono trades on the Galileo C/Q-versus-X station
        // partition).  This census predicts from topology and reconciles against the
        // spectrum; nothing consumes its output.
        bool   datum_graph_census{ false };     ///< Master arm.  Off: the seam is never entered, no file is opened, no counter moves.  On: per epoch, union-find over the admitted (station, satellite) support graph per constellation (tier 1) plus the (satellite x channel-family) code-support partition (tier 2), joined to the epoch's spectral observation into the predicted/observed contingency.  Never feeds the gate, SBC or @c Plan::declared_dimension; acting on a prediction is left to a successor.
        int    datum_graph_event_holdoff_ep{ 20 };///< Per-identity DATUMGRAPH event rate limit, in processed epochs (the PREFIT/MDB/block-Baarda convention).  Datum topology moves slowly, so an unthrottled stream would repeat the same (sat, family) every epoch for hours; the CSV rows are never rate-limited, only the individual identities.
        // --- Prior-residual census (docs/record/SPEC_prior_residual_census.md;
        //     filter/NetworkPriorResidual) -------------------------------------
        // Measure-only, default-off and not fingerprinted, like the two blocks above.
        // The response layer of standing invariant #1 is per mechanism (MW / LLI /
        // IF-TD on the observables, D5 on the DD chords, jump tests on the code
        // bias, eq34_reref on the pin displacement), and nothing identifies which of
        // the remaining stiff priors carries a stale value.  This census applies D5's
        // own statistic (LASER 5-74's residual of prior information and its
        // dispersion, algebraically the partial redundancy that
        // NetworkCarryVce::addRow already forms) to the carry families that have no
        // screen at all, and makes them comparable on one axis.
        //
        // It adds no gate, deweight, exclusion or refloat: the solve is
        // byte-identical with it armed, which is the acceptance criterion.  The
        // response question is a separate piece of work whose design input is this census's
        // per-family exceedance ladders.
        bool   prior_residual_census{ false };   ///< Master arm.  Off: the accumulator is inert, the seam is never entered, and no column, row or event exists.
        std::string prior_residual_families{ "pl,pb,cb" }; ///< Comma-separated carry families to census (parsed by @c NetworkCarryVce::parseComponents).  Known: @c pl (phase-leveling ambiguity carry, the origin of standing invariant #1 and the largest population by two orders of magnitude), @c pb / @c cb (satellite phase- / code-bias carry; @c cb carried the DOY-129 pivot code-bias ratchet), @c zwd (B9 ZWD carry) and @c rxcb (receiver code-bias carry).  A name with no hook in this build produces a warning at load.
        int    prior_residual_window_epochs{ 60 };///< sigma0 exponential-forgetting half-life in epochs; mirrors @c carry_vce_window_epochs.  <= 0 ⇒ whole-run accumulation.
        int    prior_residual_min_rows{ 200 };   ///< sigma0 warm-up in effective rows (D5 v2's value).  Below it the family reports the raw formal t == s and marks this in the output column, rather than standardizing by a seed without notice.
        double prior_residual_report_sigma{ 4.0 };///< Per-row trace/event threshold in sigma0 units.  A reporting threshold, not a gate: nothing in the solve reads it back.  The ladder, not this knob, is the deliverable.
        int    prior_residual_event_holdoff_ep{ 20 };///< Per-(family, station, satellite, signal) PRIORRES event rate limit in census epochs (rate-limited like the PREFIT events), so a persistently stale prior keeps logging its identity, but not 120 times per hour.  The ladder is never rate-limited; only the individual identities are.
        bool   prior_residual_corroborate{ false };///< Join every row to the raw-observable verdict the slip-QC pass already computes and emit the per-family contingency table (INC-3).  Auto-arms @c network.cycle_slip.gap_instrument (instrumentation only, verified byte-identical) with a warning; deliberately not @c mw_lli_corroborate, which is a decision mechanism and would perturb what is being measured.  Requires @ref prior_residual_census (hard error otherwise).
        // --- BlockFormal: (station, satellite) LOS block outlier census, riding on
        //     the redundancy census's swept stations -----------------------------
        // The middle tier.  A per-row w-test sits below the unit a physical fault
        // occupies and station-level median polish sits above it, so one fault on one
        // line of sight, spread by the adjustment across that LOS's 2-8 code and
        // phase rows, can be sub-threshold on every row while the block is jointly
        // large.  LASER 5-98: "not necessarily a one-to-one correspondence between
        // large residuals and outliers".  Measure-only: the solve is byte-identical
        // with this armed, and no response reads any of it.
        bool   block_baarda{ false };            ///< Master arm.  Off: the accumulator is inert, the sweep is never entered, and no column, row or event exists.  Requires a live @ref redundancy_census_stride / @ref GnssProcessor::NetworkConfig::redundancy_escalate_sigma "redundancy_escalate_sigma": that sweep is the host whose stride, targeted escalation and trip schedule this census uses instead of its own scheduler.  The loader fails with an error when neither is armed: with no host there would be nothing to sweep, and a clean zero-block run would be indistinguishable from a genuine negative result.
        std::string block_baarda_families{ "G,E,R,C" }; ///< Comma-separated constellation letters to census.  The prior-residual census's families are carry families and do not apply to a line of sight; the constellation is the only partition that can label a whole block, because a block spans code and phase rows by construction.  A letter with no satellites in this run reports zero blocks and states so at run end.
        int    block_baarda_window_epochs{ 60 }; ///< sigma0 exponential-forgetting half-life in epochs; mirrors @ref prior_residual_window_epochs.  <= 0 ⇒ whole-run accumulation.
        int    block_baarda_min_blocks{ 200 };   ///< sigma0 warm-up in effective blocks (D5 v2's value, in this census's unit).  Below it the family reports the raw formal t_B == T_B and marks this in the output column, rather than standardizing by a seed without notice.
        double block_baarda_report_sigma{ 4.0 }; ///< Trace/event threshold on @f$t_B@f$.  Reporting only: nothing in the solve reads it back.  Note the unit: @f$t_B@f$ carries the @f$1/b@f$, so it is a variance ratio with @f$E=1@f$ under @f$H_0@f$ for every block size; 4.0 means four times the variance the model allows, not four sigma.  The ladder, not this knob, is the deliverable (SPEC 2.1: empirical critical values, never tabular).
        int    block_baarda_event_holdoff_ep{ 20 };///< Per-(station, satellite) BLOCKBAARDA event rate limit in census epochs, so a persistently large LOS keeps logging its identity, but not 120 times per hour.  The ladder is never rate-limited; only the individual identities are.
        bool   block_baarda_corroborate{ false };///< Join every reported block to the raw-observable verdict the slip-QC pass already computes, and emit the per-family contingency table whose b-cell (large and raw-flat) is the number SPEC 8.3 grades (INC-2).  Auto-arms @c network.cycle_slip.gap_instrument with a warning, as @ref prior_residual_corroborate does.  Requires @ref block_baarda (hard error otherwise).
        bool   block_baarda_estimable{ false };  ///< Test the estimable part of each block instead of refusing a block whose cofactor is rank-deficient.  On the float vehicle a line of sight's free slant ionosphere absorbs one direction of the block exactly, so the whole-block test refuses every block; this form whitens the cofactor, keeps the directions whose redundancy number is at least @ref block_baarda_estimable_eps and reads the quadratic form on them with their count as the degrees of freedom.  Measure-only, like the census.  Requires @ref block_baarda (hard error otherwise).
        double block_baarda_estimable_eps{ 0.05 };///< Floor on the redundancy number of a direction the estimable form keeps; same unit and default as @ref redundancy_eps, whose uncheckable-row floor it extends to block directions.  Values outside (0, 1) are replaced by 0.05 with a warning.  Read only with @ref block_baarda_estimable.
        // --- Station congruence screen: coordinate-fault detection in position
        //     space, a second rider on the redundancy census's swept stations ----
        // The tier above the block census, and the one fault class no other armed
        // tier can see.  Station coordinates are held; a wrong held coordinate
        // (survey blunder, ARP/eccentricity mistake, monument motion) projects
        // coherently into every row of that station.  Median polish removes exactly
        // that common effect, per-row w-tests see only what remains after the
        // absorption, and the (station, satellite) block test pools one line of
        // sight.  A 6.10 cm ARP error at one station is the measured precedent; it
        // was detected by manual inspection, not by QC.  Caspary (2000) congruence
        // combined with the LASER guide's Baarda material (5-97..5-101);
        // multi-dimensional outlier form per Snow & Schaffrin (2003).
        // Measure-only: the solve is byte-identical with
        // this armed, and nothing moves or reweights a coordinate.  The per-station,
        // per-direction coordinate MDB is the census's service deliverable; on a
        // carry_invariant lineage the true Up answer may be "large", and the SPEC
        // forbids tuning that away.
        bool   congruence_screen{ false };       ///< Master arm.  Off: the accumulator is inert, StationAssembly::row_pos_enu is never populated, the sweep is never entered, and no column, row or event exists.  Requires a live @ref redundancy_census_stride / @ref GnssProcessor::NetworkConfig::redundancy_escalate_sigma "redundancy_escalate_sigma": that sweep is the host whose stride, targeted escalation and trip schedule this screen uses instead of its own scheduler.  The loader fails with an error when neither is armed: a clean zero-sweep run would be indistinguishable from a genuine negative.
        double congruence_report_sigma{ 4.0 };   ///< Trace/event threshold on @f$t_i@f$.  Reporting only: nothing in the solve reads it back.  Note the unit: @f$T_i@f$ carries the @f$1/q@f$, so it is a variance ratio with @f$E=1@f$ under @f$H_0@f$ for every observable dimension; 4.0 means four times the coordinate tension the model allows, not four sigma.  The per-station ladder and the MDB table, not this knob, are the deliverable.
        int    congruence_event_holdoff_ep{ 20 };///< Per-station CONGRUENCE event rate limit in census epochs, so a persistently offset station keeps logging its identity, but not 120 times per hour.  The per-station trace row is never rate-limited; only the individual events are.
        // --- Constraint-aware global variance component, a rider on the census
        //     accumulator above ------------------------------------------------
        // The network's within-epoch sigma0 is a robust median of standardized
        // data-row residuals.  That is the right statistic for RAIM attribution and
        // it stays untouched, but it cannot see tension absorbed by the carried
        // priors, the largest constraint population in the solve by orders of
        // magnitude (a parked cell absorbed through the free ambiguities leaves the
        // post-fit sigma0 clean).  LASER 5-74's global form puts the prior residuals
        // in the numerator and the constraints in the redundancy; slide 5-85 shows
        // why only the non-minimal stochastic rows need the correction (a datum pin's
        // contribution vanishes at both ends).  Two sums per side and one division,
        // and nothing consumes the result: the A4 raim_withhold_sigma0 guard, every
        // gate and every deweight stay on the median sigma0.
        bool   prior_residual_global_sigma0{ false };///< Master arm for the rider.  Requires @ref prior_residual_census (hard error otherwise).  Warns without @c network.raim_redundancy_normalize, whose per-row Baarda r_i is the only valid data-side redundancy; the r == 1 fallback is then taken and flagged in-band per epoch.  Measure-only: no gate, deweight or withhold reads it; the solve is byte-identical.
        // --- Product-referenced measurement admission
        //     (docs/record/SPEC_measurement_admission.md; filter/NetworkMeasurementAdmission)
        // The corrupt-channel screen: the first layer of a layered defense (this
        // screen -> prefit_fuse_sigma).  A receiver can
        // emit a channel offset by ~1e5 m against SP3+CLK
        // (measured: two satellites at one station, +198.2 km and +99.9 km).  Because
        // the offset rides both the code and the phase of the channel, it is invisible
        // to every differential check (TD, phase-minus-code, GF and MW all pass by
        // construction), and on a single-band line of sight the free slant state
        // absorbs it exactly, beyond the reach of any residual test.  Only an
        // absolute, product-referenced test can see this class.
        //
        // Like the two blocks above, and unlike an estimation knob: default-off,
        // structurally byte-identical when off, and not fingerprinted.  It is a
        // forward-only admission policy (RAIM-class), so a stored snapshot's state
        // means the same thing armed or not, and an off/on pair on one shared
        // snapshot stays a valid A/B.  @ref adm_screen is solve-affecting when armed;
        // @ref adm_trace alone is measure-only.
        bool   adm_screen{ false };      ///< Reject a (station, satellite, band) code channel whose common-mode-removed |z| exceeds @c adm_bound_m: at arc birth (never seeded), at a warm resume's first restored epoch (a restored corrupt arc is not a birth), and mid-arc (withhold and refloat) (INC-1/INC-2).  Solve-affecting.  The statistic is `observed - modeled` on code only, centred on the station median; `modeled` is the state-free deterministic model (range - c*dt^s - c*rel + ZHD*mf + antenna + bias + tides), so unlike a prefit innovation it does not vanish at a cell's birth, which is why the prefit census sees this class only after the fact.  Phase is deliberately not screened: a constant phase offset is indistinguishable from an ambiguity and is therefore gauge, not corruption.  Implies @ref adm_trace's columns.
        double adm_bound_m{ 1000.0 };    ///< |z| rejection bound (m).  Deliberately at least 10× above the worst legitimate |z| (low-elevation storm slant, tropo residual, multipath and ephemeris error, ~<= 100 m; eleven fault-free satellites at one station on the storm day measured -12.5…+19.1 m) and at least 100× below the observed corrupt class (1e5 m).  A bound sweep is a validation gate, not a tuning exercise.
        int    adm_min_sats{ 4 };        ///< Median-validity floor: the station's centre is trusted only when at least this many distinct satellites carry a finite term.  Below it the station-epoch is skipped and counted: a median of two or three values can be the very outlier it is meant to remove, and a screen that rejects against an untrusted centre is worse than no screen.
        int    adm_heal_ep{ 5 };         ///< Consecutive in-bound epochs a rejected channel must show before it is readmitted.  A rejected band is re-tested every epoch; readmission goes through the normal funnel with a fresh seed and never restores the old states.
        double adm_max_frac{ 0.5 };      ///< Station guard: if more than this fraction of a station's screened channels fail in one epoch, the median itself is untrusted (bad a-priori coordinates, a product outage, a receiver-wide fault) and no per-channel verdict derived from it is valid.  The response follows the IF-TD reference gate's incoherent-station precedent: act at the station's scope (hold its screened bands for the epoch, refloat the arcs behind the holes) and refuse every per-channel claim, leaving the admission records untouched so the next epoch re-tests from the evidence.
        bool   adm_trace{ false };       ///< Absolute-residual census (INC-3): two per-epoch |z| columns in @c network_epoch_status.csv (the median over stations of each station's worst, and the network maximum), plus ADMISSION-tier events naming every over-bound channel, rate-limited per cell.  Measure-only and armable without @c adm_screen: it is the scan that detects a corrupt channel which differential checks of the raw RINEX pass as clean.
        // --- Arc re-entry vet (INC-4) ---
        //
        // The admission record is keyed per (station, satellite, band) and kept for a
        // full day, so a channel that leaves the model set and returns hours later
        // still carries `admitted = true` from before the gap.  Without the vet, the
        // seam sends it down the established-arc path (INC-2 onset) instead of the
        // birth path, on a verdict inherited from a channel that is not necessarily
        // the one that returned.
        //
        // Measured on a 24 h, 63-station run: 16 of the 17 mid-arc `adm_onset` events
        // were preceded by a `T0_gap arc_resume` on the same cell within 5 minutes.
        // There were no genuine mid-arc onsets that day, only unscreened re-entries,
        // in two sub-classes:
        //
        //  * Twelve fired at the same epoch as the resume, after gaps of 3-2025
        //    epochs.  These were mislabelled: the response was already correct, but
        //    the label depended on how long the run had been going (a leg replay whose
        //    record map starts empty correctly calls the same channel
        //    `adm_reject_birth`).
        //  * Four were re-admitted and crossed the bound 2-8 epochs later, and those
        //    epochs were costly: a00 moved by 12 to 20 TECU inside the exposure window
        //    and recovered only once the withhold landed.  The birth rejections of the
        //    same day moved a00 by a median of -0.11 TECU.  Refusing at admission
        //    costs nothing; amputating an established arc does (standing invariant #7,
        //    both edges).
        //
        // The vet therefore stops inheriting the verdict: a return after a gap is
        // re-screened as a birth.  That alone handles the twelve at no cost (a clean
        // re-entry passes the bound and is admitted with no withhold, no funnel
        // insertion and no solve change).  The four need the second half: a vet
        // window in which the prefit census, which named each of them 1-4 epochs
        // before the bound did, is admitted as evidence.
        bool   adm_revet{ false };       ///< Re-screen an arc re-entry as a birth rather than inheriting the pre-gap `admitted` verdict, and vet it for @ref adm_revet_ep epochs afterwards (INC-4).  Requires @ref adm_screen (the vet is a verdict, and the census-only arm makes no verdicts).  Solve-affecting when it changes an admission, but inert on a clean re-entry by construction: a returning channel inside the bound is admitted on its return epoch as it would be without the vet, with no withhold and no refloat.
        int    adm_revet_gap_ep{ 1 };    ///< Screened epochs a channel must be absent before its return counts as a re-entry (1 = any missing epoch).  Absence is counted in epochs in which this seam screened the channel, so a station below @ref adm_min_sats or erased by the two-station observability gate reads as absent, the conservative direction (it re-screens).  Measured over a full day: 746 of 4657 `arc_resume` rows have gap 1, and the exposed sub-class spans gaps of 1-9, so a threshold above 1 would miss part of it.
        int    adm_revet_ep{ 8 };        ///< Screened epochs the vet window stays open after a re-entry (coverage runs from the return epoch through return + this - 1).  Sized from field data: the census cannot flag the return epoch itself (a re-entering arc's ambiguity is fresh, so the census defers it as a birth) and its flags are read one epoch late, so the first readable flag is at return + 2; the four exposed cells of the measured day were flagged at return + 1, +3, +4 and +1, i.e. readable at return + 2, +4, +5 and +2.  8 covers every measured case with two epochs to spare (the window closes after return + 7), and a window that is too long costs nothing on a clean channel (the census never flags it); the asymmetry is deliberate.  Re-armed to full by any refusal inside the window, and opened afresh by a readmission, which is a re-entry in effect.
        double adm_revet_bound_scale{ 0.2 }; ///< Fraction of @ref adm_bound_m that applies to a channel while it is re-entering or being vetted (1.0 = no tightening).  0.2 = 200 m at the default bound.  Measured, not chosen: over two legs (272 epochs, 63 stations, 49 `arc_resume` cells) with the census bound lowered to 50 m, no fault-free station's re-entry cell exceeded 50 m; the whole > 50 m re-entry population came from one faulty station, arriving at 670.3, 347.6 and 81.5 m on the return epoch.  The fault-free tail (tropical low-elevation satellites at a few stations) tops out at 61.9 m and is entirely steady-state.  200 m therefore sits 3.2× above the worst legitimate |z| in the sample and refuses the two large cells on arrival, which prevents the a00 excursion (+19.2 TECU) that the census trigger structurally cannot reach.  It deliberately does not reach the 81.5 m cell: 1.3× the fault-free maximum is not separable by any absolute bound, so that cell is left to the census trigger (@ref adm_revet_census).  The two mechanisms cover disjoint failure shapes (fast ramp and large on arrival, against slow ramp and small on arrival), and neither subsumes the other.  Not applied to the INC-3 census, whose domain is @ref adm_bound_m by definition.
        bool   adm_revet_census{ true }; ///< Inside a vet window, a PREFIT-census `obs_code` exceedance on the line of sight (@c network.trace_prefit_census, previous epoch) is also grounds for refusal: the census serves as the detection net named in §1 of the design, wired to the response.  The census statistic is standardized (@f$|y-m|\sqrt{w}@f$), so it sees a ramping corruption while it is still under the absolute metre bound (in the measured case, one epoch before the bound fired).  Ignored, and counted, when the census is not armed or its flags are stale; the vet then runs on the bound alone rather than becoming inert without notice.
        bool   adm_revet_hold{ false };  ///< Strict posture: withhold a re-entering channel until it re-earns admission through the normal readmission path (@ref adm_heal_ep) instead of admitting it provisionally for the vet window.  Default off, per the prefer-fallback directive and the flicker design's INC-3 deviation 9: acting on every re-entry would add ~1.6 funnel insertions per epoch (4657 re-entries over 2880 epochs in the measured day) to a channel on which the Iono-2 v3k erase policy is tuned.  Arm it only to bound a run where the census trigger is unavailable.
        int  neq_export_epoch{ -1 };      ///< One-shot full-arrowhead NEQ export: at the Nth processed epoch (1-based; <= 0 = off, the default), dump the assembled normal-equations system to @c logs/neq_export/: border @f$N_{ss}@f$ (raw and reduced) and RHS, and every station's @f$N_{sr}@f$ / @f$N_{rr}@f$ (rebuilt from its LDLᵀ) / @f$u_r@f$ as row-major little-endian double .bin files with a CSV station index, plus shared-column labels (@ref NetworkEstimator::sharedColumnLabel) and per-station local-column labels (the labels of the station's parameter set, which are the state manager's, via the assembly h2local map).  Enables exact offline spectral / weak-direction attribution of the full system (the @ref trace_estimability dump covers only the reduced border's near-zero tail).  Post-solve read-only dump: the solution is byte-identical; ~100-200 MB once at 305 stations.
        bool trace_epoch_status{ false }; ///< Emit @c network_epoch_status.csv (L1): one row per processed epoch (emitted or skipped) with the disposition (emitted / gate_withheld / sigma0_withheld / solve_failed / datum_failed / sync_skip), σ̂0, within-epoch adapt count, refloat/retro counts, datum-change flag, and the clock-Δ median, std and worst satellite (the median+std+worst convention, unlike the rms/max of @c network_trace.csv).  Makes per-epoch dispositions and σ̂0 level shifts checkable by script (V1/V3/V6).  O(epochs); off by default, and byte-identical when off (no new file).
        /**
         * @brief Event response for the satellite code-bias carry
         *        (@c network.cb_excursion_reinit) (SPEC_day129_frame_guards phase 2.1).
         *
         * Standing invariant #1 for the CB carry.  @c sat_code_bias_q = 1e-10 m²/s
         * makes the satellite code biases near-static (steady-state Kalman gain
         * K ≈ 2.2e-3/epoch, bleed time constant τ ≈ 3.8 h), and the clock datum pins
         * one satellite's clock to zero.  A network-wide one-sided clock excursion
         * therefore cannot be absorbed by the pivot's soft clock the way every other
         * satellite absorbs it; it ratchets into the pivot's near-static CB states and
         * bleeds out over hours.  On the reference day this left a +49 m error on one
         * satellite's IF(C1W,C2W) that persisted to the end of the day, with no emitted
         * discontinuity.  The C3c/D5 machinery guards the ambiguity carry; this knob
         * guards the code-bias carry.
         *
         * When armed, a per-epoch network-wide common-mode detector (the median over
         * satellites of |Δclock| against @ref cb_excursion_median_m) marks the
         * clock-pivot satellite's CB carry for reinitialization (the existing
         * @c CarryPrior::inflate_q path, folded next epoch at the loose
         * @c network.clock_monitor_reinit_sigma variance) instead of the stiff
         * near-static carry, and queues that satellite for a code-bias discontinuity
         * bump at the next emit (a value step must coincide with a
         * signalled discontinuity).  Reset rather than repair; no measurement is ever
         * dropped.
         *
         * Default off: the detector never runs, nothing is marked, nothing is bumped
         * (byte-identical).  Solve-determining when armed, so it is conditionally
         * appended to the warm-resume fingerprint: every existing (unarmed) snapshot
         * fingerprint is unchanged, and a resume may not cross a flip of this toggle.
         */
        bool cb_excursion_reinit{ false };
        /**
         * @brief Trip threshold on the per-epoch median |Δclock| over satellites (m).
         *
         * Derived empirically from the DOY-129 reference run per the MW-thresholds
         * directive (no stochastic-model σ).  Measured distribution of the statistic
         * over the 2159 inter-epoch deltas of the day:
         *
         *   median 0.123 m · 1.4826·MAD 0.071 m · q0.99 13.0 m · q0.999 611 m
         *
         * and at the three known events:
         *
         *   07:32 (tow 286320)  median    5.03 m, max  529 m  (max/med 105, two-sided,
         *                                                       no persistent damage)
         *   19:21 (tow 328920)  median   77.4  m, max  334 m  (max/med 4.3)
         *   20:47 (tow 334020)  median 4581.9  m, max 5624 m  (max/med 1.23, one-sided,
         *                                                       the +49 m persistent fault)
         *
         * The default 50.0 m sits ~400× the quiet median (~700 robust σ) and a factor of
         * about 90 below the damaging event, so the choice is not delicate: it trips on
         * 10 of 2159 epochs (0.46 %).  The median is the discriminator: it ignores the
         * two-sided 07:32 excursion (5.03 m, no trip) and is saturated by the one-sided
         * 20:47 one.  That is the common/differential discriminator the mechanism
         * analysis derives: only the one-sided projection reaches the pins.
         */
        double cb_excursion_median_m{ 50.0 };
        /**
         * @brief Reinitialize every satellite's CB carry on a trip, not only the clock
         *        pivot's (@c network.cb_excursion_reinit_all_sats) (D1b).
         *
         * Default false = pivot only, the minimal response to the measured mechanism
         * (the pivot is the only satellite whose clock↔code split is both exposed to
         * the data and stiffly carried).  True is the safer choice if a pivot handover
         * can move the vulnerable satellite mid-excursion, at the cost of a mass
         * discontinuity bump that makes every consumer reset every satellite's CB
         * state.  Either way the run-end telemetry reports how many non-pivot
         * satellites would have tripped a per-satellite rule, so the choice can be
         * revisited from data.
         */
        bool cb_excursion_reinit_all_sats{ false };
        /**
         * @brief Per-epoch spectrum of the reduced shared normals, split by parameter
         *        family (@c network.trace_sh_spectrum) (SPEC_day129_frame_guards P1-3).
         *
         * Writes @c network_sh_spectrum.csv: one row per emitted epoch with λ_min /
         * λ_max / condition number of @f$N_{ss}@f$ and, for each of the smallest few
         * directions, how its eigenvector mass partitions across the clock /
         * code-bias / phase-bias / SH-VTEC column families.  That partition directly
         * tests the "joint clock↔iono↔field near-null slide" hypothesis for the a00
         * collapses (REPORT §3.2): a slide needs a smallest mode that spans both the
         * clocks and the field, not one confined to either.
         *
         * Distinct from @ref trace_estimability, a one-shot text dump of the near-zero
         * tail for datum debugging; this is a per-epoch time series for locating a
         * trigger, and it writes no log lines (the estimability warning text stays
         * golden).  Cost: one @c SelfAdjointEigenSolver of @f$N_{ss}@f$ per emitted
         * epoch (O(n_shared³), ~800³ GPS-only at 305 stations, a few % of a 41 s
         * epoch).  Trace only: never folded into the warm-resume fingerprint.  Default
         * off: no file, no eigensolve, byte-identical.
         */
        bool trace_sh_spectrum{ false };
        /// Write the smallest mode's heaviest per-column participation entries
        /// (@c network_sh_spectrum_mode.csv) every Nth traced epoch (P1-3).  The
        /// per-family mass partition is written every epoch regardless; this is the
        /// detail that is expensive to read.  <= 0 disables the detail file.
        /// Inert unless @ref trace_sh_spectrum.
        int  trace_sh_spectrum_stride{ 60 };
        /**
         * @brief Measure-only post-fit variance factor on the emit path
         *        (@c network.trace_postfit_sigma0) (SPEC_day129_frame_guards P1-4).
         *
         * The @c sigma0 column of @c network_epoch_status.csv is @c sigma0_adapt, the
         * within-epoch RAIM's σ̂0, which is computed only inside
         * @c if(within_epoch_armed && carry_warm).  With @c network.raim_within_epoch
         * off, that statistic never runs, the column reads 0.0000 on every row, and the
         * emit path has no post-fit residual statistic at all: an epoch with a
         * kilometre-scale clock error cannot be told from a clean one.
         *
         * When this is on, a robust variance factor is computed over every station's
         * full post-fit residual vector (not only the carried-ambiguity phase rows the
         * RAIM pools), split into code and phase pools, and traced as appended
         * @c network_epoch_status.csv columns.  Measure-only: nothing reads it, no gate
         * consumes it, and the A4 ceiling keeps using @c sigma0_adapt.  Costs one extra
         * per-station reconstruct and residual pass per emitted epoch.  Default off:
         * blank columns, byte-identical.
         */
        bool trace_postfit_sigma0{ false };
        /**
         * @brief Keyed robust post-fit residual aggregates
         *        (@c network.trace_postfit_keyed) (SPEC_day129_frame_guards P1-4, RHS
         *        localization).
         *
         * Phase 1 located the collapse trigger on the right-hand side (the onset
         * epoch's misfit is global, 303/303 stations > 3σ, and the normal matrix does
         * not move), so the next question is where the misfit sits: which stations
         * (geography: iono front or global), which satellites (per-satellite
         * structure: orbit/clock input), which signals (dispersive split: iono or
         * clock).  When this is on, the P1-4 residual pass also pools
         * @f$|v_i|\sqrt{w_i}@f$ per station, per satellite and per signal
         * ({code, phase} pools each), and writes one @c network_pf_keyed.csv row per
         * key per emitted epoch (σ̂0 = 1.4826·median, rms, max, n).  Makes the P1-4
         * pass run even with @ref trace_postfit_sigma0 off.  Trace only: never folded
         * into the warm-resume fingerprint.  Default off: no file, byte-identical.
         */
        bool trace_postfit_keyed{ false };
        /**
         * @brief Signed per-row post-fit residual dump (@c network.trace_postfit_rows)
         *        (SPEC_event_harness §24.6, per-LOS code-residual attribution).
         *
         * The keyed pools above pool per station, per satellite and per signal
         * separately and drop the sign, and @c network_station_residuals.csv is a
         * per-cell RAIM maximum without sign or signal, so no other output gives a
         * signed per-(station, satellite, signal) residual with its kind.  When this
         * is on, the same P1-4 residual pass writes one @c network_pf_rows.csv line per
         * data row it visits and can attribute to a family (kind ∈ {code, phase}):
         * @c week,tow,station,sat,signal,kind,resid_m,w,elev_deg, with @c resid_m the
         * signed post-fit residual @f$v = y - A_s x_s - A_r x_r@f$ (observed −
         * predicted, metres, not standardized), @c w the row's information weight (the
         * pass standardizes @f$|v|\sqrt{w}@f$), and @c elev_deg the LOS elevation from
         * the station's modeled observation set (empty when unavailable).  Rows the
         * pass attributes to neither family (local-column-only pseudo-observations)
         * are counted on the run-end line, not written.  Makes the P1-4 pass run (like
         * the keyed rider).  ~2.5 k rows per emitted epoch at 61 stations, streamed
         * (never buffered).  Trace only: never folded into the warm-resume
         * fingerprint.  Default off: no file, byte-identical.
         */
        bool trace_postfit_rows{ false };
        /**
         * @brief Per-station local-block audit (@c network.trace_station_block) to
         *        @c network_station_block.csv (SPEC_event_harness §24.10).
         *
         * §24.9 measured a station whose own code rows fit to 0.3–0.55 m while its
         * reconstructed ZWD read −18 ± 4.5 m and 36 % of its rows carried zero
         * redundancy.  No output reported the object that explains both: the
         * station's local normal block
         * @f$N_{rr}=A_r^\top W A_r+\text{(folded station priors)}@f$, the matrix that
         * @ref NetworkEstimator::reconstructStation inverts with the shared states held
         * at their solved values @f$x_s@f$ (@f$x_r=N_{rr}^{-1}(u_r-N_{rs}x_s)@f$).
         * Armed, one row per station per traced epoch (the first 20 emitted epochs,
         * then every 60th) carries its numerical rank and condition number, its three
         * smallest eigenpairs with the local states that span them (clock / ZWD /
         * receiver code bias / per-LOS ionosphere / ambiguity), the ZWD column's
         * effective information after eliminating every other local state against its
         * raw @f$\sum w\,m_\text{wet}^2@f$, the reconstructed local correction's norm
         * and its ZWD element, and the count of zero-redundancy rows
         * (@f$r_i=1-w_i h_i^\top N_{rr}^{+}h_i<10^{-6}@f$) by kind.
         *
         * Measure-only: the sweep runs in the trigger-instrumentation group after the
         * solve and reads @ref NetworkEstimator through const accessors only; no
         * @c x, no @c N and no order of operations changes, on or off.  Cost: one
         * symmetric eigen-decomposition of a ~60–100-dimensional block per station on
         * the traced epochs only.  Trace only: never folded into the warm-resume
         * fingerprint.  Default off: no file, byte-identical.
         */
        bool trace_station_block{ false };
        /**
         * @brief Name the null local column behind every @c addStation PD rejection
         *        (@c network.trace_station_pd_null), as @c TOPOLOGY /
         *        @c sta_pd_dropped rows in @c network_events.csv.
         *
         * @c NetworkNormalEquations::addStation rejects a station whose local block
         * @f$N_{rr}^r@f$ fails the relative PD test, and the driver drops it for the
         * epoch (@c present[i]=false) while @c network_epoch_status.csv still reports
         * the station as present.  On the RF-0g field posture this dropped a median of
         * 31 of 59 stations per epoch, so the 59-station configuration solved as a
         * ~28-station network: an uninstrumented drop (standing invariant #4) whose
         * only record was a warning line in a rotating log that names a pivot
         * magnitude and no parameter.
         *
         * Armed, each rejection also carries the spectral read of the rejected block
         * (@ref NetworkNormalEquations::StationPdFailure): the smallest eigenvalue, the
         * eigenvalue multiplicity under the relative cutoff, the pivot triple the
         * decision used, and the five largest-|weight| entries of the null eigenvector
         * resolved to StateManager labels (@c AMB:… / @c IONO:… / @c CBIAS:… / @c ZWD /
         * @c CLK) through the assembly's own @c h2local map.  The drop then names the
         * parameter the station cannot determine, which separates a standing
         * structural null (a datum the station cannot satisfy) from a newborn-arc
         * transient.  A per-epoch @c n_sta_pd_dropped count joins the run-end tail.
         *
         * Measure-only: the rejection, the drop and the message are unchanged; the
         * eigen-decomposition runs only on a block that is already being discarded.
         * Trace only: never folded into the warm-resume fingerprint.  Default off: no
         * eigen work, no rows, byte-identical.
         */
        bool trace_station_pd_null{ false };
        /**
         * @brief The floor of the station rank test against rounding
         *        (@c network.station_pd_rank_floor).
         *
         * @c NetworkNormalEquations::addStation refuses a station whose local block has a
         * pivot that is not positive or lies below 1e-12 of the reference pivot.  A block
         * that is singular in exact arithmetic still factorizes in floating point, and its
         * null pivot is then rounding: its sign and size are chance, so the block is refused
         * at some epochs and admitted at others (VOIM00MDG, day 153 06:30:00: refused five
         * epochs, admitted at the sixth with a pivot 30 times below the rounding it can
         * carry, after which its integer decisions went wrong).
         *
         * The floor compares each pivot @f$d_k@f$ of the block's LDLᵀ with the rounding the
         * factorization can carry into it, @f$n\,\varepsilon\,(\sum_i |v_i|\sqrt{N_{ii}})^2@f$,
         * where @f$v = L^{-T} e_k@f$ is the direction whose information the pivot is.  A block
         * whose smallest ratio lies below this value is refused like any other rejected block
         * (the same drop, the same events and the same return).  The desk table of
         * 2026-12-21: singular synthetic blocks give at most 0.16 (dense random rows, weights
         * over eight decades; 0.043 for blocks shaped like a station), VOIM00MDG's admitted
         * block 0.033; 319 real blocks of five exported epochs at least 5.2e4, and the model of
         * the data rows over every admitted station-epoch of the eight field days, the
         * simulator and four Oregon days at least 4.1e4 (the model lies within a factor 17 of
         * the exported blocks, so at least about 2.4e3).  Suggested value 10, near the
         * geometric middle: 60 times the largest singular block, 240 times below the weakest
         * admitted block by the model.
         *
         * Range 0 (off) or (0, 1000].  Off: nothing is computed, byte-identical.  On: one
         * triangular inverse of the local block per station-epoch.
         */
        double station_pd_rank_floor{ 0.0 };
        /**
         * @brief Per-satellite readout of the closed-loop consumer
         *        (@c network.trace_consumer_sat) to @c logs/closed_loop_sat_trace.csv
         *
         * @c closed_loop_trace.csv carries week, tow, @c n_sats, the AR columns and the
         * position error, and nothing per satellite.  EV6
         * (@c docs/record/refound/EV6_hour6_decouple_event_2026-09-15.md §9 item 1) named this
         * as the blocker for the hour-6 consumer events on the RF-0hv field posture:
         * without per-satellite consumer content, a float re-convergence cannot be
         * separated from the slant-iono half of the RF-0b applied pair, and an
         * undeclared wire step cannot be seen landing.
         *
         * Armed, the consumer engine harvests one row per (satellite, raw phase signal)
         * at the tail of every @c processEpoch that runs the estimation tail, and the
         * producer's emit/store seam writes them beside @c closed_loop_trace.csv: the
         * applied clock / code-bias / phase-bias corrections (the consumer's own gated
         * reads, not a re-derivation), the producer's discontinuity counters as the
         * store presents them, what the consumer did with each declaration that epoch
         * (reset / carry / re-inflate / none: the re-coupling edge of invariant #7 on
         * the consumer side), the pre-fit innovations and post-fit residuals, and the
         * ambiguity and slant-iono state values with their variances (a declared reset
         * shows as variance re-inflation; an undeclared float re-convergence shows as
         * the ambiguity moving with large residuals and no variance step).
         *
         * Measure-only: the harvest reads state the epoch has already committed and
         * writes nothing back; the consumer's solve is byte-identical with the knob on.
         * Trace only: never folded into the warm-resume fingerprint.  Requires the
         * closed-loop harness (@c network.closed_loop.enable); without a consumer there
         * is nothing to read, and the loader reports it.  Default off: no buffer, no
         * event recording, no file.
         */
        bool trace_consumer_sat{ false };
        /**
         * @brief Bump only the generation of the channel that moved
         *        (@c network.disc_mark_scope, @c "sat" (default) | @c "channel")
         *
         * `NetworkProductEmitter::markSatDiscontinuity` drops a satellite into one
         * `forced_bump_sats_` set, and `satForced()` is read by the clock, code-bias and
         * phase-bias emit blocks alike, so a clock-only guard (the Q3 anchor decouple,
         * the CLK-R step test) declares a phase-bias discontinuity that did not happen.
         * Measured on RF-0hv: 117 of 390 declared consumer cell-epochs were empty
         * (< 0.02 m of phase-bias motion), and the hour-6 ramp was the consumer
         * resetting five satellites for a 20-satellite clock decouple (CST §7.1 / EV6).
         *
         * Under @c "channel" each marking site names the channels it reports, and only
         * those generations step; a site that moves two channels names both.  The
         * re-coupling edge is unchanged: the emitter's own per-(sat, signal) phase and
         * (opt-in) code jump tests still declare a genuine re-realization on a channel
         * that no mark named, so such re-realizations stay declared.
         *
         * Replay: the @c R record carries satellite ids and no channel set, so a
         * @c NetworkProductIO replay re-marks with the full satellite scope.  The scope
         * travels in the S contract (@c discscope=), so @c checkContract names the
         * divergence rather than hiding it; a channel-scoped lineage that must be
         * replay-exact needs an R-record grammar extension (open item).
         *
         * Emit side only: no estimate, no datum, no row of the normal equations.
         * Default @c "sat" is byte-identical.
         */
        std::string disc_mark_scope{ "sat" };
        /**
         * @brief Scope of a datum change on the wire
         *        (@c network.datum_change_mark_scope, @c "all" (default) | @c "clock")
         *
         * A clock-pivot handover re-expresses one constellation's clocks by a common step
         * and leaves its phase and code biases where they were, yet the emitter marks
         * every channel of every satellite of it, so a between-satellite differenced user
         * resets every ambiguity of that constellation (a GPS-only user restarts; card DHH
         * section 1).  Under @c "clock" a scoped datum change steps only the clock
         * counters of the constellation; each satellite passes the purity check first
         * (its drift-corrected clock step within 0.03 m of the constellation median, two
         * earlier records), else it keeps every channel
         * (@c NetworkProductEmitter::setDatumMarkClockScope).  Needs the clock channel
         * (@c network.emit_clock_disc); a global datum change keeps every channel.
         *
         * Emit side only: no estimate, no datum.  It changes the declared population on
         * the wire, so it travels in the S contract (@c dmscope=clock) and is
         * fingerprinted.  Default @c "all" is byte-identical.
         */
        std::string datum_change_mark_scope{ "all" };
        /**
         * @brief Declare each phase step by its class on the families listed
         *        (@c network.disc_step_class_pairs, entries "<constellation>:<signal>/<signal>").
         *
         * At every emission each listed family's satellites have their step classified on the
         * level a user's phase reads (products/PhaseStepClassTest.hpp: quiet, whole,
         * ionosphere-like, fraction), and the signals of a whole or fraction step carry a
         * phase discontinuity-counter increment in place of the value test; a quiet or
         * ionosphere-like step carries none.  A key of no listed family, or not classified
         * at an emission, keeps the value test.  A family's code signals are its phase
         * signals with L read as C.  Emit side only.  Empty (default): off, byte-identical.
         */
        std::vector<std::string> disc_step_class_pairs;
        /// @c network.disc_step_class_tol_cyc: the class test's tolerance (cycles, in (0, 0.5);
        /// default 0.15, the stream-step read's own).
        double disc_step_class_tol_cyc{ 0.15 };
        /**
         * @brief Hold the emitted phase bias of a (satellite, signal) at the first value
         *        of its generation (@c network.emit_pb_hold).
         *
         * PBH read 3 measured the wire's phase-bias movement against truth on both
         * beds: the within-arc RMS of the phase bias alone is 0.0227 m (sim) and
         * 0.0467 m (field), against 0.0030 / 0.0274 m for the clock alone, and the
         * correlation between the first differences of the two errors is +0.006: the
         * phase bias does not compensate the clock, it adds to it.  On the simulator
         * the true satellite phase bias is constant in time, so every movement of the
         * emitted value is error by construction.
         *
         * The resulting contract passes identities, like the @c iode= ephemeris
         * cutover, rather than signed frame deltas: the emitted value of a key is
         * frozen at the first value of its generation, and a new generation is
         * declared (@ref SsrPhaseBiasEntry::hold_generation, the @c gen= wire token),
         * so a consumer re-floats on the declaration instead of integrating a
         * wandering correction.  Handover steps, cold or continuous, never reach the
         * wire and therefore need no delta.
         *
         * Emit side only.  The estimator's own value keeps evolving behind the hold:
         * the solve, the clock records and the code-bias records are byte-identical
         * with the knob on, and the held value is written before the emitter's
         * phase-bias value-jump test, so that test screens what the consumer receives.
         *
         * Default off: byte-identical (no hold, no @c gen= token, no @c pbhold= in the
         * S contract).
         */
        bool emit_pb_hold{ false };
        /**
         * @brief Arc gap (s) beyond which a returning key starts a new hold generation
         *        (@c network.emit_pb_hold_max_gap_s, default 300).
         *
         * A key not emitted for longer than this is a re-acquisition, not a
         * continuation: holding it at a value estimated before the gap would assert a
         * frame the estimator has since abandoned.  The gap is measured in product
         * content time between the key's own emissions, and crossing it is an event at
         * both edges (a @c PB_HOLD / @c gen_start row with cause @c gap, plus the
         * run-end counters), as a first sighting is.
         *
         * Inert unless @ref emit_pb_hold.
         */
        double emit_pb_hold_max_gap_s{ 300.0 };
        /**
         * @brief Start a new hold generation on the phase-bias keys of a satellite whose
         *        clock the anchor guard's test tripped
         *        (@c network.emit_pb_hold_trip_generation, default false).
         *
         * A tripped clock is the producer stating that the satellite's clock moved
         * apart from its prior.  Without this knob the hold keeps the satellite in its
         * first generation, so the wire's phase-visible clock never carries the move
         * and the consumer has no declared event to refloat on.  Armed, every
         * phase-bias key of a satellite that the guard's test tripped at an epoch
         * (the statistic, the absolute backstop or a satellite clock event of the
         * IF-TD pool) opens a new generation at that epoch, the same edge a gap opens:
         * the estimate becomes the held value, the phase-visible reference is
         * re-taken, and the consumer refloats the satellite's ambiguities on the
         * stamped generation.  A frame retirement (gap, datum, external refloat)
         * does not open one: a datum decoupling acts on every satellite of a
         * constellation and its common move stays on the clock through the hold's
         * de-commoning.
         *
         * Emit side only.  Not fingerprinted: it acts only on an event.  Inert unless
         * @ref emit_pb_hold and @c network.clock_temporal_anchor (the guard records the
         * trip) are armed.  Which declarations count is @ref emit_pb_hold_trip_trigger.
         */
        bool emit_pb_hold_trip_generation{ false };
        /**
         * @brief Which of the guard's declarations open a generation
         *        (@c network.emit_pb_hold_trip_generation_trigger: @c any_trip, the default,
         *        or @c clock_event).
         *
         * @c any_trip keeps the rule of @ref emit_pb_hold_trip_generation as built: a test
         * trip or a satellite clock event.  @c clock_event opens a generation only on a
         * satellite clock event of the IF-TD pools (@c slip_clk, @c slip_clk_late); a test
         * trip leaves the satellite in its generation and is counted at run end.  See
         * @ref NetworkPbHoldTripTrigger.  An unknown value is refused (it would change the
         * emitted product).  Emit side only, not fingerprinted; inert unless
         * @ref emit_pb_hold_trip_generation acts.
         */
        NetworkPbHoldTripTrigger emit_pb_hold_trip_trigger{ NetworkPbHoldTripTrigger::AnyTrip };
        /**
         * @brief Hold the phase-visible clock instead of the phase bias
         *        (@c network.emit_pb_hold_phase_clock, default false).
         *
         * With @ref emit_pb_hold alone, a held phase bias is frozen while the emitted
         * clock moves, so a level move (clock and every phase bias of the satellite
         * together, invisible to phase) reaches the wire's phase side
         * @f$c - p@f$.  With this mode the held emission is
         * @f$p(t_0) + [\tilde c(t) - \tilde c(t_0)]@f$, where @f$\tilde c@f$ is the
         * emitted clock less the accumulated per-epoch median clock step of the
         * satellite's constellation over its satellites present at consecutive
         * emissions: the phase-visible clock is constant over a generation up to a
         * per-constellation common mode the consumer's receiver clock and inter-system
         * bias absorb, and every clock move (the level included) reaches the code only.
         *
         * Posture limit: within a generation the consumer's phase-visible clock motion
         * is the a priori clock product's.  Valid with a precise a priori clock (the
         * simulator's truth, the COD finals on the field); with a broadcast a priori
         * (@c apriori_source brdc_rts) it would drop the real clock motion.  Emit-side
         * only: the solve, the C and B records are byte-identical.  Declared on the S
         * line as @c pbhold=2.  Requires @ref emit_pb_hold.
         */
        bool emit_pb_hold_phase_clock{ false };
        /**
         * @brief The smoothed hold (@c network.emit_pb_hold_smoothed, default false)
         *
         * The held key keeps @f$(C - P)(t) = (c - p)(t_0|t_0) + \Phi(t)@f$ with
         * @f$\Phi = c(t|t) - c(t_0|t)@f$: the phase side keeps the generation-start
         * phase-visible clock plus the estimator's smoothed clock motion since @f$t_0@f$,
         * and a revision of @f$c(t_0)@f$ (the level) reaches the phase bias, so the code
         * side only.  It is written as the phase-clock transfer of
         * @ref emit_pb_hold_phase_clock minus @f$\Phi@f$ accumulated frame-free, so the
         * members share one frame.  @f$c(t_0|t)@f$ is a clock clone
         * per hold key, a coupling row with no observation rows time-updated by the coupling time update's
         * exact rule (@ref PbHoldClone.hpp).  A clone lives while the clock anchor holds
         * its clock: it is born at the first stash at which the anchor holds, dies at the
         * epoch the anchor withdraws the clock, and the key bridges on the phase-clock
         * transfer (@ref emit_pb_hold_phase_clock's rule, its common-mode median included)
         * until the next birth.  A clone that would take the coupling time update's route dies and its key
         * carries the phase-clock transfer for the rest of the generation.  Requires
         * @ref emit_pb_hold, @c network.carry_coupling_exact_update,
         * @c network.raim_within_epoch (whose fold capture records which keys the final
         * solve folded) and @c network.clock_temporal_anchor without
         * @c network.clock_model, all refused at load time on their resolved values; excludes
         * @ref emit_pb_hold_phase_clock (its fallback).  Emit-side only: the solve, the C
         * and B records are byte-identical.  Declared on the S line as @c pbhold=3.
         */
        bool emit_pb_hold_smoothed{ false };
        /**
         * @brief Fold the station's own datum rows into its local block before the
         *        @c addStation positive-definiteness test
         *        (@c network.station_prior_before_pd).
         *
         * `NetworkNormalEquations::addStation` judges a station on its observation rows
         * alone, and the driver drops a rejected station for the epoch
         * (`present[i]=false`), while the station's own prior rows (above all the
         * RXCB-DATUM row) are installed by `addStationPrior` one call later.  Without
         * this knob the station is judged without the only row that gauges its
         * receiver DCB, and discarded for lacking it.  A measurement found 23 633
         * (golden) / 30 340 (vehicle) rejections over 720 epochs of the 6 h RF-0g field
         * posture, every one with the same rank-1 null (the receiver-DCB ↔ slant-iono ↔
         * ambiguity confound; mass split AMB 77.8 % / IONO 21.0 % / CBIAS 1.2 %;
         * `n_eig = 1` on all rows); the stations that passed did so only because a
         * prioritized phase-datum anchor's 1e10 pin happened to land in their block
         * (anchored station-epochs rejected: 0 / 14 370).
         *
         * On, the RXCB-DATUM rows travel to @ref NetworkNormalEquations::addStation as a
         * @ref NetworkNormalEquations::StationPrior and are folded into @f$N_{rr}@f$ /
         * @f$u_r@f$ before the LDLᵀ factorization, so the test sees the matrix the solve
         * uses.  The same rows are then withheld from the later `addStationPrior` call:
         * the two paths do not sum, so a row that entered here must not enter again.
         *
         * @par Scope: datum rows only
         * The phase-leveling / rx-CB carry rows stay on the post-test path deliberately:
         * folding a carried value into the admission decision
         * would let the carry's own staleness decide whether a station is in the solve,
         * which is the decoupling edge of invariant #7 and needs its own change.
         *
         * Solve-affecting (it changes which stations are in the network), and inert
         * without @c network.rx_code_bias_datum, since there are then no datum rows to
         * move.  Default off: nothing is collected or folded early, byte-identical.
         */
        bool station_prior_before_pd{ false };
        /**
         * @brief Hold the receiver phase biases of a constellation with no dual-band phase line
         *        of sight at a station (@c network.station_single_band_park).
         *
         * When every phase line of sight of a constellation at a station is on one band, its
         * receiver phase bias, inter-system offset and slant ionospheres shift together and no
         * row informs the shift; the station fails the @c addStation positive-definiteness test
         * and is dropped (PALM00ATA, day 129 under the broadcast clock: its E5a satellites had
         * no clock).  On, the split holds such a constellation's receiver phase biases at their
         * seed (ParamDisposition::HeldAtSeed, outside the block: no weight enters, no harvest)
         * while no phase row of it entering the solve at the station is dual-band; when the
         * second band returns, the free direction (those biases and any carried inter-system
         * offset and slant ionosphere of the constellation) is reborn loose as one re-coupling.  A measure-only diagnostic counts the free
         * directions of a station still refused.  Counted, with one event per park episode under
         * @c network.trace_topology.  Default off: byte-identical.
         */
        bool station_single_band_park{ false };
        /**
         * @brief The phase wind-up walked through a stop of the whole network
         *        (@c network.stop_windup_walk; network/slip/StopReturn.hpp).
         *
         * The accumulated wind-up restarts from the raw angle after a gap of
         * @c estimation.phase_windup_max_gap_s, which loses the whole cycles.  When no epoch reaches
         * the network for that long, every accumulator restarts in the same epoch and the integers
         * held around the chain's loops are wrong by those cycles.  On, at the first epoch after
         * such a stop every accumulator that was live before it is walked through the stop from the
         * orbit products alone, before any station model is evaluated, and holds the value it would
         * hold had every epoch been processed.  An arc whose satellite was at the horizon during the
         * stop, or without an orbit, ends there and restarts as before.  Events and a run-end line.
         * Inert without @c estimation.accumulate_phase_windup.  Default off: byte-identical.
         */
        bool stop_windup_walk{ false };
        /**
         * @brief A station's entry after an absence from the solve is a re-coupling with a
         *        cold entry (@c network.station_entry_cold).
         *
         * A station that was out of the solve for at least one epoch while the network ran
         * (refused, or absent from the network's first epoch on) is decoupled.  On, while
         * it is out and at the epoch it returns, the chain forgets the station's tree
         * memory (its arcs' pin targets, its own parent edges and the satellites whose
         * parent edge it held), so its edges are elected as first sightings and no
         * satellite keeps hanging off a station outside the solve; and at its return its
         * carried states (wet delay, receiver clock and its drift, receiver code and phase
         * biases, slant ionosphere, phase colour, leveling ambiguities) are dropped, so they
         * are born loose from the return epoch.  Both edges are events with the station's
         * identity (refused at, returned at, epochs out, the family that failed) and
         * counters.  Default off: byte-identical.
         */
        bool station_entry_cold{ false };
        /**
         * @brief The station verdict (@c network.station_verdict): a whole station whose data
         *        are faulty is barred from the chain's datum roles and, when the fault is
         *        confirmed, taken out of the network to the end of the run.
         *
         * Two instruments name a station, each read at its own cadence
         * (network/qc/StationVerdict.hpp): RAIM's attribution names it with a prominence over
         * 40 at an epoch (the station becomes SUSPECT: from the next epoch it is neither the
         * datum receiver of a component nor the host of a satellite in the chain's election;
         * its observations stay in), and the congruence screen confirms it with t over 4 at a
         * swept epoch while it is suspect (the station goes OUT: from the next epoch its
         * observations are withheld at the network's input, as a station outage).  A suspect
         * station that RAIM does not name again for 30 minutes is cleared.  Nothing is read
         * before the congruence screen is calibrated for the station nor in the station's
         * first 10 minutes in the solve.  Every edge is an event with the station's identity
         * (@c network.trace_topology) and a run-end counter.  Without
         * @c network.station_verdict_return a station out stays out to the end of the run (the
         * run-end report says so); the rule of the integer level is
         * @c network.station_verdict_fraction and the rule of the position prior
         * @c network.station_verdict_pull.  Requires @c network.raim,
         * @c network.raim_attribution and @c network.congruence_screen (the loader fails
         * without them).  Default off: byte-identical.
         */
        bool station_verdict{ false };
        /**
         * @brief Planted verdicts, the operator's command (@c network.station_verdict_plant):
         *        an entry "STATION@tow" takes the named station out at the epoch of that time
         *        of week (its observations withheld from the next epoch), counted apart from
         *        the verdicts the rules give; it returns as any out station does (a settled
         *        station-user, with @ref station_verdict_return).  An entry
         *        "STATION@out@back" keeps it out by the operator's word until the epoch of the
         *        second time (the next week's when it is under the first: the week's roll
         *        between them), with no station-user and no settle limit; from that epoch it
         *        returns through its proof as any out station does.  It requires
         *        @ref station_verdict_return (the loader fails without it).  Inert
         *        without @ref station_verdict.  A test instrument: its times are times of week, so
         *        in a run longer than a week an entry names the same time in every week.  A
         *        warm resume keeps a planted station out, its return time read from this list
         *        again.  Default empty.
         */
        std::vector<std::string> station_verdict_plant;
        /**
         * @brief The return of a station the verdict took out (@c network.station_verdict_return), after
         *        proof, at a position the network has learned itself (the author's ruling of 2026-12-17).
         *
         * From the epoch a station's observations are withheld, a still user of the network's own
         * products (the built-in user's engine, position process noise 0) processes them.  When it has
         * settled (a lasting hold, a stated sigma of at most 0.3, 0.3, 1.0 cm east, north, up, its last
         * six 5-minute window means within 0.5, 0.5, 2.0 cm, held pairs at every epoch of the last 30
         * minutes) the station returns cold: at its held coordinate when the settled position is within
         * 2 cm horizontally and 4 cm vertically of it (or within 3 stated sigmas), else at the settled
         * position, which replaces the held coordinate (an adoption).  A station not settled 3 hours
         * after its out edge, or out for the third time, stays out to the end.  Requires
         * @c network.station_verdict and @c network.closed_loop.consume_network_products (the loader
         * fails without them).  Default off: build 1 of the verdict to the byte.
         */
        bool station_verdict_return{ false };
        /**
         * @brief The verdict's rule of the integer level, rule K (@c network.station_verdict_fraction): a
         *        station whose share of ring-fix rows refused for fraction stands out from the network's goes
         *        out (the managing session's design of 2026-12-18, ge-port-rows's trigger).
         *
         * In windows of 10 minutes from the network's first epoch, a station's share of the ring fix's rows
         * (every system) refused for fraction, less the median share over the stations with rows in the
         * window, at 0.3 or more in one window takes the station out at the epoch that closes the window, by
         * the verdict's own out edge: its observations are withheld, its station-user proves it, and it
         * returns adopted or at its held coordinate.  A window is read only after the station has had rows in
         * each of the 6 windows before it (its first hour in the run, after an entry and after a return is
         * not read), and after a window in which the network itself was fit to be read: the median station
         * with no row refused for fraction and half of its rows held.  That start is the same at the run's
         * first epoch and after a network-wide gap; the event @c verdict_k_reads says when the rule begins to
         * read and the run-end report how long it did not.  Named again after a return at its held coordinate (no adoption), a station stays out
         * to the end.  An adoption with no horizontal move and a vertical one over 1 cm is counted as
         * antenna-like (measure only).  Requires @c network.station_verdict and
         * @c network.station_verdict_return (the loader fails without them).  Default off: the verdict and
         * its return to the byte.
         */
        bool station_verdict_fraction{ false };
        /**
         * @brief Rule K's counting windows (@c network.station_verdict_fraction_windows): a station is named
         *        when its signal (its share of ring-fix rows refused for fraction, less the window's median
         *        share) is at or over the bar in this many read windows of 10 minutes in a row.
         *
         * 1 (the default) is rule K as built: one window names.  Counted on the eight 2026 field days with two
         * systems: one window names 7 of 429 station-days, two windows 3; on the simulator's cases two windows
         * name 10 minutes later.  A window under the bar, a window not read, a window the network passed whole
         * and an out edge start the count again.  The window state is not in the snapshot, so the count is not
         * fingerprinted.  1 to 6; a value other than 1 requires @c network.station_verdict_fraction.
         */
        int station_verdict_fraction_windows{ 1 };
        /**
         * @brief The verdict's rule of the position prior, the pull (@c network.station_verdict_pull): a station
         *        whose carried position offset stands far outside its prior goes out.
         *
         * At each epoch a station's pull is its carried position offset (network.station_position_prior) over
         * its birth sigma, sqrt((e^2 + n^2) / sigma_h^2 + u^2 / sigma_u^2), the up term only on a carried up
         * axis.  Its largest value in each window of 10 minutes (rule K's windows, from the network's first
         * epoch) at 5 or more, with the carried offset at that pull beyond the return's floors of "moved"
         * (2 cm horizontal or 4 cm up, StationUserRule; a bar in sigmas alone names a healthy field station
         * under a 1 mm prior), for two windows in a row takes the station out at the epoch that closes the
         * second, by the verdict's own out edge: its observations are withheld, its station-user proves it, and
         * it returns adopted or at its held coordinate.  The pull is read only when the prior says it is readable
         * (every estimated axis harvested at the last harvest, the station not in an opening of
         * network.station_position_sigma_by_station), and not in a station's first hour after its position's
         * re-birth at a return (its position is learning again; the re-birth divides by the station-user's
         * stated sigma).  Named by this rule after a return (adopted or at its held coordinate), a station is
         * moving steadily, which a still station-user cannot prove (its adoption lags a moving antenna): that
         * out edge is final for the run, with no second proof (sta_unstable, reason moving); out a third time
         * it stays out (the return's rule).  On the simulator: 0 false names in 355 right stations with the prior on.  Requires
         * @c network.station_verdict, @c network.station_verdict_return and @c network.station_position_prior
         * (the loader fails without them).  Default off: the verdict, its return and rule K to the byte.
         */
        bool station_verdict_pull{ false };
        /**
         * @brief The verdict's rule of the station's own noise, rule V (@c network.station_verdict_variance): a
         *        station whose post-fit rows in the network grew noisier than its own start goes out (the managing
         *        session's ruling of 2026-12-18 after the 24-hour field day).
         *
         * It reads the network variance ratio the verdict measures: each station's post-fit rows (the rows
         * networkPostfitSigma0 forms), as the mean of w v^2 over a window of 30 minutes, code and phase apart,
         * against the median of the station's own first four windows.  A window with the phase ratio at 4 or more
         * and the code ratio at 5 or more, the second of two such windows in a row, takes the station out at the
         * epoch that closes it, by the verdict's own out edge (the return's proof follows).  Named again after a
         * return at its held coordinate, the station stays out to the end.  The station's reference starts again
         * after an adoption (its first four windows after it).  Named at the desk: the smallest fault factor the
         * bars name over two windows is 6.4 on the simulator's tenfold-noise case, and the 2026 field days stay a
         * factor 2.1 to 3.0 below them (a 24-hour day included).  Requires @c network.station_verdict,
         * @c network.station_verdict_return and a post-fit trace (@c network.trace_postfit_sigma0,
         * @c network.trace_postfit_keyed or @c network.trace_postfit_rows: the rows are formed only with one of
         * them); the loader fails without them.  Default off: the verdict to the byte.
         */
        bool station_verdict_variance{ false };
        /**
         * @brief The question to a station that stays in (@c network.station_verdict_ask): "off", "links" or "by_system".
         *
         * On, rule K takes no station out.  A station whose refused links are improbable at the other stations' rate in
         * the same ten minutes is asked: it stays in, gets no new integer and holds no datum role, while its own receiver
         * runs beside the network with a new position at every epoch.  The station goes out when that position
         * contradicts its held coordinate, or without an answer in three hours.  "links" counts all links together;
         * "by_system" weighs each by its constellation's rate, for a network with fixed BeiDou links.  Requires
         * @c network.station_verdict, @c network.station_verdict_return and @c network.station_verdict_fraction.
         * Default "off": rule K's own out edge, to the byte (network/qc/StationAsk.hpp).
         */
        std::string station_verdict_ask{ "off" };
        /**
         * @brief The question answered by the return's own proof (@c network.station_verdict_question): "off", "proof", "closing"
         *        or "quiet".
         *
         * On, rule K takes no station out.  A station whose refused links are improbable by constellation at the other
         * stations' rate in the same ten minutes is asked, a satellite that most other stations refuse left out.  It
         * gives back the integers it decided since its last ordinary window and stays in, while a still receiver of its
         * own proves its place beside the network with the return's bars.  Settled at the held place, the question is
         * closed; settled elsewhere and taken as the return takes it, the station goes out, and it is adopted at the new
         * place when a second receiver, begun then, settles there too, as every station out is while the key is on
         * (network/qc/StationSecondProof.hpp); settled
         * elsewhere and not taken, it stays in and the proof goes on.  A proof not settled in three hours goes on once for as
         * long again while its receiver holds its integers, and begins again otherwise.  No
         * station goes out for want of an answer.  "proof" sets no bar.  The two others bar new integers of the
         * constellations that asked while the question stands (the whole station when another one asks as well), and name
         * what ends the bar: the closing alone ("closing"), or also a window with evidence and without a refused link
         * ("quiet") (network/qc/StationBar.hpp); they need network.ring_fix in the order "certain".  Requires
         * @c network.station_verdict, @c network.station_verdict_return and @c network.station_verdict_fraction, and not
         * together with @c network.station_verdict_ask.  Default "off", to the byte (network/qc/StationQuestion.hpp).
         */
        std::string station_verdict_question{ "off" };
        /// The bar of @c network.station_verdict_question gives up the station's datum roles of the barred constellations as
        /// well (@c network.station_verdict_question_roles, default true): it is neither a component's datum receiver nor a
        /// satellite's host there while another station can be.  False: new integers alone.  Read with a bar only.
        bool station_verdict_question_roles{ true };
        /// The earthquake response (@c network.station_open_*; the fields and their defaults are in
        /// config/StationOpenConfig.hpp, held apart so that a change to them does not recompile every reader of this
        /// header).  Null outside the network mode; off by default: nothing is opened, byte-identical.
        std::shared_ptr<const NetworkStationOpenConfig> station_open;
        /// The way back of a station the verdict holds out for good (@c network.station_verdict_retry*; the fields
        /// and their defaults are in config/StationWayBackConfig.hpp).  Null outside the network mode; off by
        /// default: a final station stays out to the end of the run, byte-identical.
        std::shared_ptr<const NetworkStationWayBackConfig> station_way_back;
        /// Three additions to the return of a station out (@c network.station_verdict_up_check,
        /// @c network.station_verdict_extend_s, @c network.station_verdict_place_test; the fields and their defaults
        /// are in config/StationReturnConfig.hpp).  Null outside the network mode; off by default, byte-identical.
        std::shared_ptr<const NetworkStationReturnConfig> station_return;
        /// The check of a station's band identity at the network's input (@c network.band_identity.*; the fields
        /// and their defaults are in config/BandIdentityConfig.hpp, held apart so that a change to them does not
        /// recompile every reader of this header).  Null outside the network mode: the check is off.
        std::shared_ptr<const NetworkBandIdentityConfig> band_identity;
        /// The shared clock of a live rehearsal (@c network.pace.*, read by the producer and by the live path; the
        /// fields and their defaults are in config/PaceConfig.hpp, held apart so that a change to them does not
        /// recompile every reader of this header).  Off by default (speed 0): nothing waits, byte-identical.
        std::shared_ptr<const NetworkPaceConfig> pace;
        bool trace_section_timers{ false };  ///< Per-epoch section-timer breakdown of the network solve (D0): @c NetworkEstimator wall-clock accumulators around assembly / Schur reduce / constrained point-solve / the explicit shared-covariance full inverse / the per-station covariance consumers.  Arms @c NetworkNormalEquations::setPerfTiming so those primitives record their milliseconds; the driver logs a @c "Network (D0)" line per emitted epoch and an end-of-run "RUN TOTALS" line, so a profiling run shows which term dominates and therefore which Tier-D scaling option (D1 selected inverse / D2 rate split / D3-D4 channel and ordering) is worth pursuing.  Diagnostic only: no product bytes, no decision change; when off, every instrumented primitive skips the clock read entirely (no measurable overhead, numerically byte-identical).
        bool write_run_manifest{ false }; ///< Write @c network_run_manifest.json (JSONL, two records) (L15): a run-provenance snapshot at startup (config path and FNV-1a-64 hash of the config bytes, build stamp, and the full network.* toggle/knob dump), plus an end-of-run record with the epoch counts and loop wall time.  Makes an archived @c logs/ folder self-describing (which toggle set produced it) even when the code is uncommitted.  Does not read git state.  Off by default.
        double health_interval_s{ 0.0 };  ///< Operator health-record cadence in seconds of processed (content) time (RTB-6).  When > 0, the producer appends a machine-readable @c network_service_health.csv row every @c health_interval_s of data: cumulative epochs emitted / skipped / gate-withheld / σ̂0-withheld / runaway, the σ̂0 EWMA (−1 sentinel = unavailable when its feeding tiers @c emit_ura, @c raim and @c phase_leveling are not all armed; the value would otherwise stay at its 1.0 initial value), stations present, clock satellites, mean ms per epoch over the health window just ended, last-emit age, and the realized per-constellation clock pivots ("G:G05;E:E11"; empty before the first emit).  A service run is thereby observable without waiting for the exit-time summary (every other health output assumes a finite run).  Distinct from the RTA-10 per-epoch product @c H status record (this is an aggregate operator heartbeat, not product content) and from the pyviz @c network_health viewer (which reads @c network_trace.csv, a different output, hence this file's @c service name).  Column semantics: @c docs/rt_service_operations.md.  Negative values clamp to 0 with a warning.  Default 0 = off: no file, byte-identical.
        double trace_rotate_mb{ 0.0 };    ///< Size-based rotation threshold (MiB) for the unbounded service CSVs: the always-on @c network_trace.csv / @c network_solution.csv and the RTB-6 @c network_service_health.csv (P1).  When > 0, a file crossing the threshold is closed, the suffix chain shifts (<tt>file.csv.k → file.csv.(k+1)</tt> up to @ref trace_rotate_keep, oldest deleted), the live file becomes <tt>file.csv.1</tt>, and a fresh live file reopens with the header rewritten, so every rolled generation parses standalone.  The pyviz viewers discover only the live file name; rotated @c .1…@c .keep suffixes are not read, so the operator concatenates the chain (stripping the headers of non-first generations) or points a viewer at one generation (see @c docs/rt_service_operations.md).  Checked once per processed epoch, so a file may overshoot by up to one epoch's rows.  Negative values clamp to 0 with a warning.  Default 0 = off: no rename or close ever happens, byte-identical.
        int    trace_rotate_keep{ 3 };    ///< Rolled generations retained per rotating CSV (<tt>.1 … .keep</tt>; the shift deletes <tt>.keep</tt> first) (P1).  Inert unless @ref trace_rotate_mb > 0.  Values < 1 clamp to 1 with a warning.  Default 3.
        double warmup_ura_floor_m{ 0.0 }; ///< Cold-start quality-ramp URA floor (m) (RTB-7(b)).  While the start-up ramp is active, the emitted per-satellite URA is floored at this value, so a freshly (re)started producer advertises degraded quality and a consumer deweights or withholds instead of trusting an unconverged network solution.  The ramp lifts (see @c networkWarmupRampLifted) when both hold: (1) emitted epochs ≥ max(@ref warmup_epochs, @c phase_leveling_warmup_epochs), i.e. the carry population is warm, not merely counted; and (2) the σ̂0 EWMA has received ≥ @ref warmup_epochs updates, or the EWMA is structurally unavailable this run (the RTB-6 sentinel condition: @c emit_ura, @c raim and @c phase_leveling not all armed; the epoch count alone then decides).  The lift is logged with the RTB-7(c) cold-start-to-product-grade metric (also a @c network_service_health.csv column).  On an RTB-7(a) warm resume the ramp state is restored from the snapshot, so a warm-resumed producer is not degraded.  Requires @c network.emit_ura (without it the loader warns that the floor has no effect).  Default 0 = off: emitted URA unchanged (byte-identical).
        int    warmup_epochs{ 0 };        ///< Quality-ramp horizon (RTB-7(b)): the minimum emitted-epoch count and the minimum σ̂0-EWMA update count required before @c warmup_ura_floor_m lifts (combined with @c phase_leveling_warmup_epochs; see @ref warmup_ura_floor_m for the exact rule).  Inert unless @c warmup_ura_floor_m > 0.  Default 0 = off (the ramp then waits only for the phase-leveling warm-up).
        // --- Producer state snapshot and warm resume (RTB-7(a)) ---------------
        /// Path of the producer state-snapshot file (empty = off, byte-identical).
        /// A relative path lands under the network log directory.  When set, the
        /// producer atomically rewrites this file every @ref state_snapshot_interval_s
        /// of product time (temp file and rename, so a crash mid-write never corrupts
        /// the previous good snapshot) with both cross-epoch state layers (driver
        /// carries / oscillators / pivots / pending-bump sets / generation id, and the
        /// emitter's discontinuity stream state).  At start-up, a snapshot that
        /// parses, matches the run's datum-relevant config fingerprint, and is younger
        /// than the carry-validity horizon (the max of @c phase_leveling_max_gap_s /
        /// @c clock_model_max_gap_s against the first live epoch) triggers a warm
        /// resume: state is restored, the RTA-3 generation id is preserved (no consumer
        /// reset), and per-key staleness is judged by the existing downstream gap
        /// handling.  Anything else cold-starts safely with a warning and a fresh
        /// generation id.  See @c products/NetworkStateSnapshot.hpp.
        std::string state_snapshot_path;
        /// Snapshot cadence in seconds of product (content) time (RTB-7(a)).  Checked
        /// at the end of each emitted epoch.  Non-positive values clamp back to the
        /// default with a warning.  Inert while @ref state_snapshot_path is empty.
        /// Default 10.
        double state_snapshot_interval_s{ 10.0 };
        /// Also serialize the invariant DD carry (the z-store branch and the
        /// carry_sat_vertex / carry_group_id numbering) into the snapshot, so that a warm
        /// resume is branch-faithful: the phase-ambiguity integer/lane realization
        /// resumes identically instead of the phase side re-converging onto a different
        /// branch, as it does when the carry is not serialized (RTB-7(c)).  Requires
        /// @c carry_invariant and @ref state_snapshot_path.  Off by default:
        /// byte-identical snapshots (no SV/GG/CARRY records emitted).  Adds ~Σ K_c²
        /// doubles per snapshot (the dense per-component @f$P^z@f$), so the snapshot
        /// grows with the carried DD count.
        bool state_snapshot_carry{ false };
        /// Write the carry blob's per-component @f$P^z@f$ as its diagonal only (blob v3,
        /// one @c PD row per block instead of @c K_c dense @c P rows) (RTB-7(e)).  The
        /// dense @f$P^z@f$ is @f$\sum K_c^2@f$ numbers against @f$\sum K_c@f$ means and
        /// dominates the file: at 305 stations, 13,086,007 covariance numbers against
        /// 7,869 means, i.e. 99% of a 258 MB snapshot, while every other layer (D2
        /// border, emitter, pivots, counters) totals 48 KB.  Diagonal-only is ~1663x
        /// smaller (258 MB → ~160 KB), on the hypothesis that the resumed branch (which
        /// integer / lane realization the phase side lands on) lives in the means and
        /// the cross-covariance is re-earned from data within an epoch or two, as the
        /// C1 dense shared border already resumes.  It is a real trade: a diagonal prior
        /// is not a uniform inflation; it tightens the common-mode direction of
        /// correlated chords while loosening the coordinate directions, so it must be
        /// A/B-tested on datum-invariant quantities before it is trusted.
        ///
        /// Write side only: @c restoreCarry dispatches on the blob's row tag, so either
        /// shape restores under either setting, and this knob is deliberately not in the
        /// warm-resume config fingerprint (it is a serialization representation, not a
        /// datum-relevant rule), which lets a full-blob and a diagonal-blob resume arm
        /// be compared against one shared converge run.  Off (default): the v2 blob,
        /// byte-identical.  Inert unless @ref state_snapshot_carry.
        bool state_snapshot_carry_diagonal{ false };
        /// Also write each chord's linearization double-difference
        /// @f$z_\ell=\sum c\,x_{\mathrm{lin}}@f$ into the carry blob (one @c ZL row per
        /// block, beside @c Z) (RS-2, docs/record/SPEC_event_harness.md §21.4).
        ///
        /// The serialized @f$\hat z@f$ is the correction-frame DD (@f$\lambda N@f$ minus
        /// @f$\sum c\,x_{\mathrm{lin}}@f$), so it is meaningful only against the writer's
        /// own linearization.  A resumed run re-seeds every station ambiguity @c x_lin
        /// from code at its first epoch, and the prior fold then forms
        /// @f$v=z_{\rm free}-G^\top x_s-\hat z@f$ against that linearization, so every
        /// restored chord is wrong by
        /// @f$\sum c\,(x_{\mathrm{lin,writer}}-x_{\mathrm{lin,now}})@f$ and is folded
        /// stiff (measured on the field golden: the whole first post-resume solve
        /// discharges through one prior class, @c dd_fold norm 7.8e7 against 616 for
        /// every code observation of 61 stations).  This row is the writer half of the
        /// repair; its reader half (the RS-2 re-base) was retired, so the row is written
        /// and parsed only.
        ///
        /// Write side only and format-forward: a reader that finds no @c ZL row behaves
        /// as before, so the knob is not in the warm-resume fingerprint.  Products and
        /// every trace stay byte-identical when armed; only the snapshot gains the rows.
        /// Inert unless @ref state_snapshot_carry.
        bool state_snapshot_carry_lin{ false };
        /// Make any failure to complete a warm resume (missing file, parse failure,
        /// fingerprint mismatch, age gate, emitter-section failure) a hard run error
        /// instead of a warning and a cold start (RTB-7(d) HB-1).  Off by default
        /// (byte-identical).  Guards the same-snapshot A/B hazard: a resume overwrites
        /// the snapshot it read, so a relaunch without re-seeding sees a snapshot from
        /// its own future, the age gate rejects it, and the run cold-starts with only a
        /// warning, which a development harness would then grade as if it were warm.
        /// Arm this in any A/B.
        bool state_snapshot_require{ false };
        /// Also write every snapshot to `<state_snapshot_path>.ep<NNNN>` (zero-padded
        /// epoch index, same atomic temp-file and rename), giving a per-epoch blob
        /// history for branch grading (`scripts/diff_carry_blobs.py`) (RTB-7(d) BR-1).
        /// Write side only: the read path is untouched and the estimation is
        /// structurally byte-identical (the writer runs after emit over const refs).
        /// Off by default; heavy on disk.
        bool state_snapshot_keep_history{ false };
        /// Resume frame capture (§18.10): also serialize the realization-frame state
        /// (phase-anchor incumbents and sticky pin targets, Q3 clock-anchor
        /// per-satellite state, CLK-R held frame) into every snapshot, under the
        /// format-v2 header.  Off (default): the v1 format byte for byte (old readers
        /// keep parsing); a resume can use the rows (network.resume_frame_restore) only
        /// when the writer captured them.  Write side only; inert unless
        /// state_snapshot_path.
        bool state_snapshot_frame_capture{ false };
        /// Resume coupling-regressor capture (§18.12; the write side of
        /// network.resume_coupling_restore): also serialize every carried leveling / ZWD
        /// row's coupling-carry regression on the free shared border, under the format-v3
        /// header: a QS shared-column dictionary keyed on (identity, ŝ_prev, P_prev), one
        /// packed QL/QZ line per carried row holding only (dictionary id, M_rj) in
        /// harvest order, and the QR write-epoch clock-refloat set (a hard-refloated
        /// satellite is skip-stashed, so no other record can carry the flag).
        /// Deliberately a separate knob, not a clause of
        /// @ref GnssProcessor::NetworkConfig::state_snapshot_frame_capture "state_snapshot_frame_capture": the regressors are ~37x the rest of the
        /// file (~9.9 MB at 63 stations, 131 terms per row; ~14 GB over a 12 h leg with
        /// @ref state_snapshot_keep_history), so tying them to the frame knob would
        /// inflate every inexpensive frame recipe and make the stored branch library
        /// ambiguous.  Requires state_snapshot_frame_capture (hard error otherwise): the
        /// restore is reachable only behind network.resume_frame_restore, which is inert
        /// on a snapshot with no frame rows.  Write side only: the capture block reads
        /// @c ctx.carry after the emit and writes only into the snapshot, so the writer
        /// run's products and every trace stay byte-identical.  Off (default): the v1/v2
        /// bytes are unchanged (the containers stay empty, so @c hasCouplingState() is
        /// false and the header selector and the @c END line count are untouched).
        /// Inert unless state_snapshot_path.
        bool state_snapshot_coupling_capture{ false };
        /// Resume datum capture (RS-3; the write side of network.resume_datum_restore,
        /// docs/record/SPEC_event_harness.md §21.7): also serialize the two datum memories the
        /// snapshot otherwise lacks: the eq34 chain datum's last-epoch spanning tree
        /// (@c EQD sticky datum receiver per (constellation,signal), @c EQP each
        /// receiver's parent-edge satellite, @c EQS each satellite's component root,
        /// @c EQT last epoch's pin targets, @c EQE the longevity elevations, @c EQR the
        /// gap-retained edges) and the time-linked code-bias datum memory (@c CBP the
        /// previous-epoch solved split, @c CBS the ever-harvested satellite set).
        /// Without them a warm resume re-elects the tree from scratch and re-seeds every
        /// code-bias channel: measured at the field seam, 110 @c PHASE_DATUM/eq34_reref
        /// and 30 @c CB_DATUM/reseed_disc_landed events at the first post-resume epoch,
        /// an R record naming 30 satellites, and a 14 m per-satellite phase-bias offset.
        /// A separate knob, not a clause of @ref GnssProcessor::NetworkConfig::state_snapshot_frame_capture "state_snapshot_frame_capture": the frame
        /// rows are the satellite side of the same tree (@c anchor_incumbent) and are
        /// already in wide use, while these are the receiver side plus a second,
        /// unrelated datum; pairing them is a recipe decision, not a format one.  The rows
        /// use the existing header version (the optional-@c var_first precedent): a
        /// reader that finds none behaves as before, and an older binary fails the tag
        /// check and cold-starts, which is this format's documented safe path.  Write
        /// side only: the capture block reads @c ctx.carry after the emit and writes only
        /// into the snapshot, so the writer's products and every trace stay
        /// byte-identical.  Inert unless state_snapshot_path.
        bool state_snapshot_datum_capture{ false };
        /// Resume emit-layer capture (RS-5; the write side of network.resume_emit_restore,
        /// docs/record/SPEC_event_harness.md §21.10): also serialize the output-only emit
        /// engine the snapshot otherwise lacks: @c NetworkEmitRebase's emission frame
        /// (@c ER, one previous emitted bias per "sat|signal").  It is a plain run-local,
        /// so without these rows every warm resume cold-starts it, and the first
        /// post-resume epoch emits the raw
        /// solve-frame phase bias while the continuous wire carries the whole
        /// accumulated re-base (measured at the field seam: 17.666 m p50 per (sat,signal)
        /// emitted against 1.695 m in the estimator's own state, the difference
        /// accounted for exactly by the two emit layers, §21.10).  A separate knob, not a
        /// clause of @ref GnssProcessor::NetworkConfig::state_snapshot_frame_capture "state_snapshot_frame_capture": those rows are the estimator's
        /// realization frame, while these are the emit layer on top of it, and pairing
        /// them is a recipe decision.  The rows use the existing header version (the
        /// RS-3 / optional-@c var_first precedent), so a reader that finds none behaves
        /// as before.  Write side only: the capture block reads the engines after the
        /// emit and writes only into the snapshot, so the writer's products and every
        /// trace stay byte-identical.  Inert unless state_snapshot_path.
        bool state_snapshot_emit_capture{ false };
        /// Resume station-layer capture (RS-6; the write side of
        /// network.resume_station_restore, docs/record/SPEC_event_harness.md §21.13): also
        /// serialize the two per-station cross-epoch memories the snapshot otherwise
        /// lacks: the rx-CB carry (@c RC, one receiver code-bias posterior per (station
        /// roster index, CB state key), with exactly the @c Z row's field set) and the
        /// T5 / Iono-2 per-LOS SH representation-error deviation carry (@c SD, one
        /// @c ShDevCarry per "STATION|SAT").  Both live in @c NetworkCarryState, and
        /// without this knob neither is in the snapshot, so every warm resume restarts
        /// them cold: the rx-CB restart re-splits code bias / iono / clock per station
        /// and signal (its 10σ inject gate withholds 26 % of priors on a leg against
        /// 13 % on the seed), and the deviation restart cold-seeds ~400 line-of-sight
        /// entries at the first leg epoch, which causes the SH a₀₀ transient (§21.13).
        /// A separate knob, not a clause of @ref GnssProcessor::NetworkConfig::state_snapshot_emit_capture "state_snapshot_emit_capture": those rows
        /// are the emit layer, these are the station layer underneath the estimator.
        /// The rows use the existing header version (the RS-3 / RS-5 precedent), so a
        /// reader that finds none behaves as before.  Write side only: the capture block
        /// copies @c ctx.carry after the emit into the snapshot alone, so the writer's
        /// products and every trace stay byte-identical.  Inert unless
        /// state_snapshot_path.
        bool state_snapshot_station_capture{ false };
        /// Canonical-signal capture (RS-8, SPEC_event_harness §21.16; the write half of
        /// @c network.resume_signal_canon_restore): every snapshot also carries each
        /// station's per-(constellation, band, obs-type) canonical signal, the latch that
        /// @c PppModel::decideConstellationCanonicals picks from the station's first
        /// processed epoch's satellite counts and then locks for the run, as
        /// format-forward @c CN rows under the existing header.  Without it a warm
        /// resume re-decides the latch from the resume epoch's counts; in the measured
        /// case three stations flipped between L2X and L2W, which changed the L2X
        /// tracker set, left the eq34 L2X component without its datum receiver, and
        /// stepped the six L2X phase-bias families by ~25 m one epoch after the resume
        /// (§21.16).  A separate knob, not a clause of
        /// @ref GnssProcessor::NetworkConfig::state_snapshot_station_capture "state_snapshot_station_capture": those rows are estimator carries, this is
        /// a per-station signal-selection latch.  Write side only: the capture reads each
        /// station's model after the emit and writes into the snapshot alone, so the
        /// writer's products and every trace stay byte-identical.  Inert unless
        /// state_snapshot_path.
        bool state_snapshot_signal_capture{ false };
        /// Code-bias linearization-point capture (RS-9; the write side of
        /// network.resume_rxcb_lin_restore, docs/record/SPEC_event_harness.md §21.18): beside
        /// every @c RC row, also serialize an @c RL row holding the station
        /// @c StateManager's current @c x_lin for that code-bias state.  The @c RC row
        /// carries the rx-CB carry's numerator; this is the reference its inject gate
        /// differences against (@c cb_innov = @c value_abs − @c x_lin(cb), against a
        /// fixed 5.13 m bar), seeded once from one epoch of code behind
        /// @c StateInitializer::isCodeBiasInitialized and never written back.  With only
        /// the numerator restored (RS-6), a warm-resume leg re-derives the reference
        /// from the resume epoch, and 17 of 61 field stations sat outside the bar every
        /// epoch against 7 in the continuous run, losing their receiver-DCB memory for
        /// the whole leg (§21.18).  Requires @ref state_snapshot_station_capture (an RL
        /// row with no RC row would restore a reference for a carry that is not there);
        /// the loader warns and disarms without it.  The rows use the existing header
        /// version (the RS-3 / RS-5 / RS-6 precedent).  Write side only: the capture
        /// block reads the station state vectors after the emit and writes only into the
        /// snapshot, so the writer's products and every trace stay byte-identical.
        /// Inert unless state_snapshot_path.
        bool state_snapshot_rxcb_lin_capture{ false };
        /// Hold capture (card CRS2; the write side of @c network.resume_hold_restore):
        /// every snapshot also carries the emit-side phase-bias hold (@c network.emit_pb_hold)
        /// as format-forward rows under the existing header: one @c PH row per held key
        /// (generation, held value, last emission time and the transfer references), one
        /// @c PHM row per constellation (the accumulated common emitted-clock step) and the
        /// @c PHC / @c PHF previous-clock baselines per satellite.  Without them a warm
        /// resume first-sights every held key: generation 1, held value equal to the current
        /// estimate, a re-level of the wire's phase biases by up to 21 m per key that the
        /// consumer ignores on a held key by design (card CRS section 4).  A separate knob,
        /// not a clause of @ref GnssProcessor::NetworkConfig::state_snapshot_emit_capture "state_snapshot_emit_capture": those rows are the re-base
        /// frame, these are the hold on top of it.  Write side only: the capture copies the
        /// entity tables after the emit into the snapshot alone, so the writer's products
        /// and every trace stay byte-identical.  Inert unless state_snapshot_path and
        /// @c emit_pb_hold.
        bool state_snapshot_hold_capture{ false };
        /// Chain memory capture (@c network.state_snapshot_chain_capture), the write half of
        /// @c network.resume_chain_restore: every snapshot also carries the chain memory section
        /// (network/state/ChainMemory.hpp), the chain's tree memory, the ring fix's links and maps, the emitter's
        /// held-value state and the group-delay latch with its window.  With it the loader keeps the chain's root
        /// and merge rows when a snapshot is written.  Write side only: the products and every trace are unchanged.
        /// Requires @c state_snapshot_datum_capture; inert without @c state_snapshot_path.
        bool state_snapshot_chain_capture{ false };
        bool trace_station_residuals{ false }; ///< Emit @c network_station_residuals.csv (L13): every post-fit RAIM cell (per non-pivot station with carried ambiguities, per sat) with its measurement-standardized residual @c s_raw (already B2-normalized), the σ̂0-normalized @c s_norm, and the epoch σ̂0.  Identifies the station that corrupts the network solution.  Very heavy (≈ stations x sats x RAIM epochs, e.g. 50x40x3600 ≈ 7M rows); requires @c raim at runtime with the RAIM ambiguity pool populated (by @c phase_leveling, or by network.raim_carry_invariant on a carry_invariant lineage).  Off by default; byte-identical when off.
        bool trace_raim_redundancy{ false }; ///< Emit @c network_raim_redundancy.csv (SPEC_t3_null_derivation §7.1): one row per post-fit RAIM phase row (station x sat x signal x row) with its weight, Baarda redundancy @c r_i, raw residual, measurement-standardized @c z_meas = |v|·√w and Baarda-standardized @c z_baarda = z_meas/√r_i.  The RAIM cell is a maximum over signals, so @ref trace_station_residuals cannot separate L1C from L2W/L5Q; this trace can.  Diagnostic: it makes @c row_r be computed but never used, so unlike @c raim_redundancy_normalize (which is solve-affecting) the census is solve-neutral.  Costs one @c rowRedundancy call per station per epoch.  Requires @c raim at runtime with the RAIM ambiguity pool populated (by @c phase_leveling, or by network.raim_carry_invariant on a carry_invariant lineage).  Off by default; byte-identical when off.
        bool trace_ssr_consumer{ false }; ///< Consumer-side trace (L10): the RealTimeEngine SSR consumer writes @c ssr_consumer_trace.csv (correction age, clk-applied, c0, URA, the recomputed R-inflation add-variance, phase-bias age/freshness, and disc counters) per modeled satellite per processed epoch.  The V4 consumer-side evidence that the producer's URA and discontinuity counters reach the user solution.  Off by default; byte-identical when off.
        bool trace_zwd{ false };          ///< Emit @c network_zwd.csv (L7): per present station each emitted epoch, the estimated ZWD (a-priori state plus reconstructed correction) and its datum-conditioned formal σ, plus a carried flag (a ZWD carry prior was injected).  The V7 instrument for border-station formal-σ sharpening under @c carry_zwd; no other output provides it.  O(stations x epochs); off by default, byte-identical when off.
        /// Emit @c network_sat_bias_states.csv (L14): per emitted (satellite, code signal)
        /// each epoch, the emitted satellite code bias and its σ̂0-scaled formal σ from the
        /// shared posterior covariance.  This fills the one export gap of the truth-graded
        /// fixture: the B product record has no σ field in any configuration, so the
        /// code-bias variance factor (the field "cb vf ≈ 10" question) cannot be obtained
        /// otherwise.  Deliberately a trace rather than a `sigma=` token on the B record:
        /// a wire token would change the product grammar (and any consumer fingerprint
        /// keyed on the header legend).  The covariance gets the same treatment as in the
        /// URA and combined-σ channels (gauge-nulled, datum pins skipped,
        /// positive-variance guarded), so the numbers are comparable.
        /// O(sats x signals x epochs); off by default, byte-identical when off.
        bool trace_sat_bias_states{ false };
        /// Emit @c network_rx_states.csv (L14b): per present station each emitted epoch,
        /// the receiver clock and every receiver code-bias (DCB/IFB) state with its
        /// datum-conditioned formal σ, on the @c network_zwd.csv pattern
        /// (reconstructStation + conditionalLocalVarianceDiag).  The receiver half of
        /// §4.8: under the W6 slice @c estimate_ifb is forced on, yet those columns
        /// appear nowhere else as estimates with σ (only as census labels carrying
        /// standardized prior residuals), so without this trace the Table-8 receiver
        /// term cannot be graded against an injected truth.
        /// O(stations x (1 + codes) x epochs); off by default, byte-identical when off.
        bool trace_rx_states{ false };
        /// Frame observatory of the eq34 chain datum (network/solve/ChainFrame.hpp): writes
        /// @c network_chain_edges.csv (every tree edge each epoch, with its chain-event row and
        /// legacy step), @c network_chain_frame.csv (the chord table each epoch: two-band float,
        /// covariance, certified and lattice integers) and, with @c trace_events, CHAIN rows in
        /// @c network_events.csv, plus the run-end frame census.  Measure-only: the election reads
        /// nothing it writes.  Inert unless @c network.phase_datum_eq34.  Off by default,
        /// byte-identical when off.
        bool trace_chain_datum{ false };
        /// Emit @c network_pb_prehold.csv: every emitted satellite phase bias as sampled
        /// immediately before the phase-bias hold (the estimate, its sigma and the clock), with
        /// the value and generation the hold then emitted and, on an eq34 run, the satellite's
        /// role in the chain tree.  Measure-only.  Off by default, byte-identical when off.
        bool trace_pb_prehold{ false };
        /// Emit @c network_rpb_states.csv: every receiver phase-bias state of an eq34 run each
        /// epoch, with its sigma, pin, rank-floor weight, time-link prior, parent satellite,
        /// depth, component, chain event and shift; the run end reports the time-link NEES.
        /// Measure-only.  Inert unless @c network.phase_datum_eq34.  Off by default,
        /// byte-identical when off.
        bool trace_rpb_states{ false };
        /// Emit @c network_windup_arcs.csv: each station's wind-up accumulator per arc, a row at the
        /// arc's start and one at every anchor epoch with the accumulated angle, so that two runs'
        /// integers can be compared with each arc's whole-cycle wind-up difference removed
        /// (network/diag/WindupArcs.hpp).  Measure-only; empty unless
        /// @c estimation.accumulate_phase_windup.  Off by default, byte-identical when off.
        bool trace_windup_arcs{ false };
        /// Emit @c network_fast_solve.csv: at every epoch the satellite clocks of the fast solve, with the nearly constant
        /// values held at this epoch's own and at 30, 60 and 300 s old ones, against the network's
        /// (network/diag/FastSolveShadow.hpp).  Measure-only.  Off by default, byte-identical when off.
        bool trace_fast_solve{ false };
        /// @c network.trace_solve_hand_over (bool, default false): at every epoch, take what the finished solve hands on
        /// (network/solve/SolveHandOver.hpp), put its values back into the solve's own rows by name and count.  One
        /// report at the run end.  Measure-only.
        bool trace_solve_hand_over{ false };
        /// @c network.solve_hand_over_dir (string, default empty: off): the folder every finished solve's hand-over is written
        /// to, one file a solve (network/solve/SolveHandOverFile.hpp), for the engine that solves the satellite clocks beside
        /// this one.  Relative to the run's working folder.  Measure-only here.
        std::string solve_hand_over_dir;
        /// The fast process (@c network.fast_engine.*, network/solve/FastEngine.hpp): this run solves no network, only every
        /// epoch's satellite clocks, on the hand-overs another run writes with @c network.solve_hand_over_dir.
        struct FastEngine {
            /// @c network.fast_engine.hand_over_dir (string, default empty: off, byte-identical): the folder of the hand-overs.
            std::string hand_over_dir;
            /// @c network.fast_engine.age_s (seconds, default 30, above 0): an epoch uses the newest solve that is at least
            /// this old by its epoch, whatever else is there already, so that a run can be repeated.
            double age_s{ 30.0 };
            /// @c network.fast_engine.max_age_s (seconds, default 300, not below @c age_s): a solve older than this is not used,
            /// and the epoch has no clocks.
            double max_age_s{ 300.0 };
            /// @c network.fast_engine.slow_product (string, default empty: no product): the product file of the run that writes
            /// the hand-overs.  With it this run writes @c network.product_output_path: its own clocks with everything else of
            /// that file (network/emit/FastProduct.hpp).
            std::string slow_product;
            /// @c network.fast_engine.mw_wait_s (seconds, default 150, not negative): how long after the start the wide-lane slip
            /// test only notes and frees no arc, because its mean stands on a few samples then.
            double mw_wait_s{ 150.0 };
        };
        FastEngine fast_engine;   ///< The fast process; off without a folder.
        /// @c network.zwd_event_inflate_m: the wet delay's event response (a slip latch at the station, a RAIM per-arc
        /// attribution, a RAIM flag on the wet delay's own prior row) keeps the carried wet delay and adds this
        /// standard deviation (m) to it in quadrature, instead of erasing it and re-seeding it from one epoch.  0
        /// (default): erase, as before.  Read only where the event response is armed (the float vehicle with
        /// @c network.carry_zwd_in_block).
        double zwd_event_inflate_m{ 0.0 };
        /// Emit @c network_live.jsonl (network/diag/LiveRecord.hpp): one JSON line per
        /// processed epoch, flushed at each line, for the live monitor
        /// (scripts/netview/netview.py live): how the epoch ended, the post-fit sigma0 of code
        /// and phase, per receiver and per satellite post-fit residual summaries, the wet delay,
        /// the receiver clock sigma, the emitted clocks, the held-out user's error and the
        /// epoch's events.  Measure-only; off by default, byte-identical when off (no file).
        bool trace_live_record{ false };
        bool trace_events{ false };       ///< Emit @c network_events.csv (L2): one structured long-format row per discrete QC action (tiers T1 IF-slip … T6 clock-monitor, plus GATE / SIGMA0 / PIVOT / RETRO), in place of scraping spdlog with regular expressions for which satellite, station or arc was acted on and when.  Pivot handover and retro-bump arming are logged nowhere else.  Rows are written even on epochs that are later withheld (they are part of the disposition record).  O(QC events); off by default, byte-identical when off (no new file).
        /// Replay a product file that has no S contract line.  Such a
        /// wire (from before the S contract line) replays with the default emitter (no
        /// clock-discontinuity channel, the flat default phase-bias threshold), so it
        /// cannot reproduce the producer's declarations; the consumer replay refuses it
        /// with an error naming the cause unless this is set.  It is the switch for
        /// grading a legacy leg on purpose.  Default false.
        bool replay_allow_undeclared_wire{ false };

        // --- Product-contract identity and survey-grade station coordinates (RTA-12) ---
        /// Declared reference frame of the fixed station coordinates, e.g. "IGS20".
        /// Pure declaration (no auto-detection); travels in the S-contract line as an
        /// optional @c frame= field; empty (default) writes nothing (byte-identity).
        std::string frame_id;
        /// Declared coordinate epoch, a decimal year ("2024.5") or an ISO date
        /// ("2024-07-01").  Travels as the optional @c cepoch= S-line field; empty
        /// (default) writes nothing.  When @ref use_sif_coordinates propagated any
        /// roster coordinate and this was left empty, the loader defaults it to the
        /// propagation date (decimal year).
        std::string coord_epoch;
        /// Resolve roster coordinates from the loaded SIF registry
        /// (@c processing.enable_station_info) for stations whose @c position_ecef
        /// was not given in the JSON: the occupation valid at the run date is
        /// velocity-propagated to that date (x(t) = x_ref + v·(t − t_ref) + periodic
        /// + post-seismic; see @c resolveStationCoordinate).  Explicit JSON ECEF
        /// always takes precedence.  Off (default): a missing @c position_ecef remains
        /// a hard load error.
        bool use_sif_coordinates{ false };
        /// Coordinate-age advisory: when @ref coord_epoch is set and parseable and the
        /// run date is more than this many years after it, log a single warning at
        /// roster build (plate motion is ~2-7 cm/yr, so re-propagation is advisable).
        /// 0 (default) = off.  Suggested: 1.0.  Advisory only; automatic
        /// re-propagation or product re-basing would be a larger follow-on (RTF
        /// scale), not this knob.
        double coord_age_warn_years{ 0.0 };
    };

}  // namespace GnssProcessor
