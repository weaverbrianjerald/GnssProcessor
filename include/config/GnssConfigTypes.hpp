#pragma once

/**
 * @file GnssConfigTypes.hpp
 * @brief Configuration vocabulary for GnssConfig: the enums and POD
 *        config sub-structs consumed by GnssConfig and its callers.
 *
 * Kept apart from GnssConfig.hpp so that a caller needing only a config enum
 * or struct can include this lighter header instead of the full config header.
 * GnssConfig.hpp includes this file. All types are in namespace GnssProcessor.
 */

#include "logging/LogManager.hpp"   // LogLevel (used by LoggingConfig)
#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

    /**
     * @brief Enumeration for the top-level application execution mode.
     *
     * Selects between batch post-processing from files and real-time
     * streaming operation.
     */
    enum class AppMode {
        PostProcessing, ///< Batch processing from RINEX / product files.
        RealTime        ///< Streaming / live processing from RTCM data.
    };

    /**
     * @brief Selects how input files (RINEX observations, navigation,
     *        SP3/CLK/BIA/ERP, ATX, ocean loading) are located.
     *
     * - Internal: self-sufficient mode. PathResolver discovers files by
     *   globbing the configured @c internal_data_root (defaults to
     *   @c \<project_root\>/data). Suitable for unit tests, demos, and
     *   any turnkey run without a network connection. Forces
     *   @c DownloadConfig::enabled = false.
     * - Production: PathResolver delegates to @c ProductResolver, which
     *   computes IGS long-name filenames from year/doy/station and
     *   downloads any missing products from CDDIS into
     *   @c DownloadConfig::data_root.  Used for real PPP / PPP-RTK runs
     *   on arbitrary stations and dates.
     *
     * The two modes share the same on-disk layout (orbit/, clock/,
     * dcb/, erp/, brdc/, rinex/, atx/, nc/), so switching data sources is
     * a one-line config change.
     */
    enum class DataSource {
        Internal,   ///< Use files under @c internal_data_root only.
        Production  ///< Auto-download from CDDIS into @c data_root.
    };

    /**
     * @brief Per-station live-transport descriptor for the multi-station
     *        streaming front-end (@c network.streaming) (RTF-3).
     *
     * Describes where one roster station's live observation bytes come from.
     * An empty @c input_type (the default) means the station has no stream.
     * Under batch processing that holds for every station.  Under streaming, such
     * a station contributes no live epochs: the front-end logs a warning when it
     * is built, and the station is absent from every dispatched epoch, a case the
     * downstream code handles as normal.  The field set mirrors @c NtripConfig and
     * the realtime aux-stream descriptors so the front-end maps 1:1 onto the
     * existing transports.
     */
    struct StationTransportConfig {
        std::string input_type;           ///< "" (no stream) | "ntrip" | "tcp" | "file" (RTCM3 dump replay).
        std::string host;                 ///< Caster / TCP server hostname.
        int         port{ 2101 };         ///< Caster / TCP port.
        std::string mountpoint;           ///< NTRIP mountpoint (ntrip only).
        std::string username;             ///< NTRIP username ("" = anonymous).
        std::string password;             ///< NTRIP password.  Empty: the netrc entry of @c host supplies the login and password (@c NtripCredentials.hpp).
        bool        use_tls{ false };     ///< HTTPS caster (e.g. port-443 casters).
        bool        tls_insecure{ false };///< Skip TLS peer/host verification (testing only).
        std::string input_path;           ///< RTCM3 dump path for "file" replay lanes.
        int         reconnect_delay_s{ 5 };///< Reconnect back-off base seconds (per-attempt jitter added).

        /// @brief True when the station declares any live transport.
        /// @return True when @c input_type is non-empty ("ntrip", "tcp" or "file"); false for
        ///         a station with no stream.
        bool configured() const { return !input_type.empty(); }
    };

    /**
     * @brief Configuration for one station in a baseline / network processing run.
     *
     * Each station supplies its own RINEX observation file.  Reference
     * stations additionally require a known ECEF position (fixed during
     * the solve).  Rovers may optionally supply an a-priori position to
     * seed the filter; otherwise the position is initialized from the
     * RINEX header approximate position.
     */
    struct StationConfig {
        std::string name;                         ///< Short station identifier (e.g. "REF1", "ROV1").
        std::filesystem::path rinex_path;         ///< Path to the station's observation RINEX file.
        std::array<double, 3> position_ecef{ 0.0, 0.0, 0.0 }; ///< A-priori (or fixed) ECEF position (m).
        bool has_position{ false };               ///< True if @c position_ecef was supplied in the config.
        bool fixed{ false };                      ///< True when the station position is held fixed (reference station).
        /// Provenance: true when @c position_ecef was resolved from a loaded SIF
        /// registry (velocity-propagated occupation) under
        /// @c network.use_sif_coordinates rather than given in the JSON.  Explicit
        /// JSON coordinates take precedence, so this is false whenever the config
        /// supplies them.  Logged per station at roster build (RTA-12).
        bool position_from_sif{ false };
        /// @name The header of a receiver without an observation file (read for network.closed_loop.station only)
        /// A live stream (RTCM, SBF) carries no RINEX header.  The live user (network.closed_loop.live) with an empty
        /// @c rinex_path takes the antenna, its eccentricity, the a priori and the receiver type from these keys.  The
        /// receiver's own RTCM 1033 and 1006 are compared with them; a difference is logged, never applied.
        /// @{
        std::string antenna;                                          ///< ANT # / TYPE model, its ANTEX name (e.g. "LEIAR25.R3").
        std::string radome;                                           ///< ANT # / TYPE radome code; empty reads "NONE".
        std::array<double, 3> antenna_delta_hen{ 0.0, 0.0, 0.0 };     ///< ANTENNA: DELTA H/E/N (m), the marker to the ARP.
        std::array<double, 3> approx_position_ecef{ 0.0, 0.0, 0.0 };  ///< APPROX POSITION XYZ (m): the marker's a priori.
        bool has_approx_position{ false };                            ///< True when @c approx_position_ecef was given.
        std::string receiver_type;                                    ///< REC # / TYPE (the fixing gate's receiver class).
        bool has_header{ false };                                     ///< True when any of these keys was given.
        /// @}
        /// Live transport for the streaming front-end (default: none).
        /// Ignored entirely under batch processing (network.streaming off).
        StationTransportConfig transport;
    };

    /**
     * @brief Configuration for double-differenced baseline / network processing.
     *
     * Used when @c ProcessingMode is @c BaselineSingle or @c BaselineMulti.
     * A single reference station is required in both cases.  For
     * @c BaselineSingle exactly one rover is expected; for @c BaselineMulti
     * one or more rovers may be listed, each double-differenced independently
     * against the master reference (star topology).
     */
    struct BaselineConfig {
        StationConfig reference;              ///< Master reference station (fixed coordinates).
        std::vector<StationConfig> rovers;    ///< Rover stations (one for Single, >=1 for Multi).
        double max_baseline_km{ 30.0 };       ///< Soft upper bound for the short-baseline atmosphere assumption.
        double epoch_sync_tolerance_s{ 0.01 };///< Max time-tag difference when matching epochs across receivers.
        bool code_only{ false };              ///< Debug toggle: skip phase DD updates (filter uses only code DDs, no ambiguity states).
        bool use_doppler{ false };            ///< Include Doppler ('D') observables when forming DDs.  Only the loader reads this flag (it parses and logs it); the baseline row builder does not consult it.  The baseline filter has no velocity state, so Doppler DDs are not consumed.
        bool signal_aliasing{ true };         ///< Pair signals across receivers at the band level when tracking attributes differ (e.g. rover C2W against reference C2C, both GPS L2).  When false, only exact RINEX-3 code matches form DD rows (the strict behavior).  On by default because mixed-receiver networks are common and the strict path drops usable measurements without a warning.  The satellite-DCB residual on cross-attribute code rows is small (typically < 1 m); on phase rows the float ambiguity absorbs it.  DCB harmonization for ambiguity fixing is planned (phase 2), not implemented.
        bool use_iono_free{ false };          ///< Use the dual-frequency ionosphere-free combination instead of per-band uncombined DDs.  On long baselines (> 10–20 km) the ionosphere does not cancel between receivers; the IF combination removes the first-order term at the cost of about 3× code noise and a non-integer ambiguity (float only: AR is excluded for IF rows).  On short baselines IF is unnecessary and noisier than uncombined processing; the toggle exists for testing and teaching.  Per satellite pair and observable type, of the bands available at both rover and reference the row builder combines the two whose combination amplifies the noise least into one IF row.  Satellite pairs with fewer than two shared bands, or with no two under a noise factor of 10, are dropped in IF mode.
        bool enable_pivot_handover{ true };   ///< When the per-constellation sticky pivot changes (the incumbent left the shared-satellite set), apply an S-transformation that re-references the existing DD ambiguities to the new pivot instead of erasing and re-seeding them.  This preserves integer cycle information across the change; without it, each pivot handover produces a position discontinuity while the re-seeded float ambiguities absorb the rover's geometry residual again.  The transform is x_new = T·x_old, P_new = T·P_old·Tᵀ, with T the standard DD S-transform from DDs against the old pivot to DDs against the new one.  Default true; false restores the reset-on-handover behavior for testing or comparison.
        bool estimate_differential_tropo{ false };  ///< Estimate a single differential zenith wet delay (Δzwd ≡ ZWD_rov − ZWD_ref) as a state, mapped to slant via the wet mapping function.  PppModel applies only the Saastamoinen ZHD a-priori; the wet delay is otherwise unmodeled, and on short baselines (< ~10 km) it cancels in BRSD because both stations see nearly identical wet path delays.  On longer baselines (especially with altitude differences) Δzwd can reach several centimeters, and the residual leaks into vertical position and float ambiguities.  Set true with use_iono_free for the typical long-baseline configuration.  Per phase DD row the H column entry is (mf_w_rov_i − mf_w_rov_p); this short-baseline approximation assumes the mapping functions match between rover and reference.  Single state (one Δzwd, one process-noise channel); not adequate for > 100 km baselines, where rover and reference mapping functions diverge.
        double differential_tropo_init_std_m{ 0.1 };  ///< Initial standard deviation of the differential ZWD state (m).  Default covers ~1 cm/10 km horizontal × 30 km plus modest altitude-difference contribution.  Used only when @c estimate_differential_tropo is true.
        double differential_tropo_process_noise_m_per_sqrt_s{ 1e-4 };  ///< Random-walk process noise spectral density (m/√s) for the differential ZWD state.  Default 1e-4 ≈ 6 mm/√h, a typical published value for short-to-medium-baseline differential troposphere drift.  Squared to a per-second variance rate inside @c getProcessNoiseMatrix.  Used only when @c estimate_differential_tropo is true.
    };

    /**
     * @brief Producer a-priori satellite orbit/clock source for the PPP-RTK
     *        network producer (@c network.apriori_source).
     *
     * Selects what the network producer's per-satellite a-priori clock (and the
     * orbit its geometry uses) is referenced to; the estimable satellite-clock
     * state then absorbs the error of that a-priori.  Frozen conventions:
     * @c docs/rt_service_conventions.md §1 and the work-item decomposition in
     * @c docs/rt_service_conventions.md §6 (D1–D10) / §7 (work items 1–8).
     */
    enum class NetworkAprioriSource {
        Sp3,      ///< (default) Resolved precise SP3(+CLK) files; the emitted clock C0 is a delta against the SP3/CLK product identity (the original behaviour, byte-identical).
        BrdcRts,  ///< Broadcast ephemeris (@c LiveEphemerisStore) + external IGS-SSR (4076) orbit corrections; the emitted C0 is a delta against broadcast(IODE) + the applied RTS orbit (the self-sufficient real-time service mode).
        /// SP3 orbits and the broadcast clock of the navigation file, no CLK product.
        /// The a priori clock is continuous across ephemeris cut-overs through a
        /// per-ephemeris offset table (@c BrdcClockApriori); the wire's clock refers to the
        /// stamped ephemeris (C_wire = C_est + O, @c iode=k).  Keeps sp3's anchor-sigma auto.
        Sp3BrdcClock
    };

    /**
     * @brief Ephemeris selection rule of the native broadcast clock a priori
     *        (@c network.brdc_select).
     */
    enum class NetworkBrdcSelect {
        Ttom   ///< The latest healthy record transmitted at or before the epoch (the bed's rule).
    };

    /**
     * @brief Denominator by which the clock-anchor guard (and the prior-residual
     *        census's @c clk family) standardizes.
     *
     * The guard's statistic is `ê / √(P⁻ − P⁺)` on the common-removed residual
     * ê = (x̂ₛ − μₛ) − median_c.  Both variances therefore have to be variances of
     * that contrast, not of the raw state; the original pairing matched only the
     * posterior half.  This enum makes the two halves independently selectable,
     * so that the fold change and the denominator change can be bisected (one
     * earlier A/B changed both at once and could not separate them).
     *
     * For a group of n carried clocks of one constellation with covariance C,
     * the contrast variance is
     *   Var(xₛ − mean_t x_t) = C_ss − 2·mean_t C_st + mean_{t,u} C_tu,
     * which is @ref GnssProcessor::clockAnchorGaugeProject.  Applied to the
     * posterior block it gives the matched P⁺; applied to the prior (diagonal
     * `var_eff`, plus the gauge-free fold's implicit ∞ along 1, to which the
     * contrast is orthogonal) it gives the matched P⁻.
     */
    enum class NetworkClockAnchorStat {
        Auto,   ///< (default) follow the fold: @c Post under `clock_anchor_gauge_free`, @c Raw otherwise.  Reproduces the behaviour from before this knob existed, byte for byte.
        Raw,    ///< Both halves are the raw marginals (P⁻ = var_eff, P⁺ = cov(c,c)): the original statistic.  Mis-specified whenever the prior constrains the gauge, because the raw P⁺ still carries the common-mode variance the contrast removed.
        Post,   ///< Posterior half projected, prior half raw: the pairing the gauge-free arm was first built with.  Kept selectable for exact reproduction, not because it is correct.
        Proj    ///< Both halves projected onto the contrast.  The consistent statistic, and the only one that is correct for both folds.
    };

    /**
     * @brief How the receiver geometry-free direction is held (@c network.rx_gf_datum).
     *
     * Each (receiver, constellation) has one direction the data cannot see: every slant
     * ionosphere of the constellation at the receiver shifted by iota, the receiver DCB by
     * -(1 - mu_2) iota, an extra-band IFB by -mu_k iota and every receiver phase bias by
     * +mu_j iota.  With a free slant ionosphere and no ionosphere constraint nothing hard
     * holds it; @c network.rx_code_bias_datum folds a loose prior on the DCB.  An exact rank
     * computation (the third-band datum record, XBD) shows one row per (receiver,
     * constellation) on the DCB, at every receiver including the chain roots, completes the
     * datum as a pure datum (it constrains no estimable quantity), on dual and on triple
     * frequency.  Read only with @c network.rx_code_bias_datum.
     */
    enum class NetworkRxGfDatum {
        PriorRefold,  ///< (default) the loose prior folded on every epoch on top of the carried posterior: today's behaviour, byte-identical.
        BirthPrior,   ///< The loose prior folded only when the DCB column has no carried row this epoch (a birth, a return after the gap prune, an erase); the carried posterior holds the direction after.  Removes the repeated prior.
        Hard          ///< A hard row (the chain pins' weight) on the DCB of every (receiver, constellation), roots included: at the prior's target 0 when the column has no carried row, at its carried value otherwise.  Its placement and release are events.
    };

    /**
     * @brief How many band pairs the IF-TD detector evaluates per satellite
     *        (`network.cycle_slip.if_phase_td_pairs`, SPEC_event_harness §14.10).
     *
     * The iono-free triple difference is formed over a pair of phase bands.  With
     * @c First the detector forms exactly one pair per satellite, from the first two
     * distinct bands it finds (L1C+L2W on GPS, L1C+L5Q on Galileo).  Every other pair
     * is then unwatched, and the equal-count case that the common-band scope's IF-TD
     * veto exists to catch (§14.2) goes unchecked on all of them: two bands slipping
     * by the same integer leave their Melbourne-Wübbena lane silent while the
     * iono-free combination moves 0.107 m per cycle, so a silent MW pair with no
     * IF-TD pair behind it exonerates two bands that both moved.
     *
     * Measured on the storm bed: a true L5Q slip of −31 cycles followed by L1C −29
     * moved the (L1C+L5Q) MW lane by 2 wide-lane cycles, which stayed below the
     * detector, and the verdict freed L2W, the one band that had not slipped.  An
     * IF-TD on (L1C,L5Q) would have read −2.5 m and vetoed it.
     *
     * Pooling (centre / scale / shrinkage) is per pair kind in both the driver and
     * the verdict's preview, and each additional pair gets its own gradient chain and
     * its own reference election, so @c All is a pure addition: the first pair's
     * decisions are unchanged.
     */
    enum class NetworkIfPhaseTdPairs {
        First,  ///< (default) one pair per satellite, from the first two distinct phase bands: the original path, byte-identical.
        All     ///< Every distinct pair of the satellite's tracked phase bands (3 on a triple-band arc, 1 on a dual-band one), each with its own pool, gradient chain, reference election and reset keys.
    };

    /**
     * @brief Which Melbourne-Wubbena pairs the network's wide-lane detector forms
     *        (`network.cycle_slip.mw_detect_pairs`).
     *
     * On a two-band lineage there is one pair and the knob is inert.  On the
     * three-band lineage the detector forms three pairs per satellite,
     * and the two pairs that carry band 5 produced most of the `mw_wl_slip`
     * detections (55 of 66 in the measured run).  An earlier emulation removed those
     * pairs and the band-5 code rows of the solve in one step; this knob removes the
     * pairs alone, so the two effects can be attributed separately (L5P section 2).
     *
     * @c Primary forms only the pair whose two signals both sit on the
     * constellation's ionosphere-free pin bands, which on a lineage that latches one
     * signal per band is the station's latched band-1 / band-2 pair.  The band-5
     * phase keeps every other response it has (LLI, gap re-entry, IF-TD, the band
     * scope); only the wide-lane pair goes, and standing invariant #1 is graded on
     * exactly that for this knob (gate G2).
     */
    enum class NetworkMwDetectPairs {
        All,     ///< (default) every pair the detector produced: the original path, byte-identical.
        Primary  ///< Only the primary pair (both signals on the pin bands); a pair carrying any other band is not formed.
    };

    /**
     * @brief Configuration for real-time streaming mode.
     *
     * When AppMode::RealTime is selected these settings control the NTRIP
     * caster connection, observation source and output behaviour.
     */
    struct RealTimeConfig {
        std::string ntrip_host;                   ///< NTRIP caster hostname.
        int         ntrip_port{ 2101 };           ///< NTRIP caster port.
        std::string ntrip_mountpoint;             ///< NTRIP mountpoint name.
        std::string ntrip_user;                   ///< NTRIP username (empty = anonymous).
        std::string ntrip_password;               ///< NTRIP password.  Empty: the netrc entry of @c ntrip_host supplies the login and password (@c NtripCredentials.hpp); committed configs leave it empty.
        std::string nmea_gga;                     ///< Optional GGA sentence for VRS.
        int         reconnect_delay_s{ 5 };       ///< Seconds before reconnect on failure.
        bool        ntrip_use_tls{ false };       ///< Connect to the primary caster over HTTPS (port-443 casters such as CDDIS).  Transport setting, not a GnssConfig feature flag.  Default false keeps plain-HTTP casters byte-identical.
        bool        ntrip_tls_insecure{ false };  ///< When @c ntrip_use_tls, skip TLS certificate verification (testing only).
        std::string input_type{ "ntrip" };        ///< Transport for the primary stream: "ntrip", "tcp", "file".
        std::string input_format{ "rtcm" };       ///< Wire format of the primary stream: "rtcm" or "sbf" (Septentrio Binary Format).
        std::string input_path;                   ///< Path for "file" input.
        std::string tcp_host;                     ///< Host for "tcp" input (e.g. receiver IP).
        int         tcp_port{ 28784 };            ///< Port for "tcp" input.
        /// Seconds without a received byte after which the primary "tcp" connection is
        /// treated as lost and redialed (@c realtime.tcp_silent_timeout_s); see
        /// @c TcpConfig::silent_timeout_s.  0 (default) is off and keeps the socket
        /// open for as long as the peer does, byte-identical to earlier releases.
        double      tcp_silent_timeout_s{ 0.0 };
        std::string output_type{ "console" };     ///< Output destination: "console", "file", "nmea".
        std::string output_path;                  ///< Path for file-based output.
        size_t      max_epoch_buffer{ 100 };      ///< Max epochs to buffer before dropping oldest.
        /// Pin precise (e.g. ultra-rapid SP3) orbits while satellite clocks still
        /// arrive from the live/network stream ("ULT orbits + network clocks").
        /// Default false: the orbit source follows the clock source
        /// (@c GnssConfig::realtimeUsesLiveOrbitClockSource), byte-identical.  When
        /// true (real-time only), the engine loads and resolves precise SP3 and skips
        /// only the precise CLK; the switchover at the boundary between consecutive
        /// ultra-rapid orbit files is a datum event that producer and consumer must
        /// cross at the same epoch.
        bool        use_precise_orbits{ false };

        /**
         * @brief Optional second RTCM stream carrying SSR corrections.
         *
         * Independent of the primary stream above: the primary feeds rover
         * observations into the engine; this stream feeds RTCM SSR (1057-1068,
         * 1240-1270 and IGS-SSR 4076) into the SsrCorrectionStore.  Both streams may
         * be active concurrently; the realtime loop polls each with a short timeout
         * and dispatches frames to the engine.
         *
         * Disabled by default; with @c enabled=true, @c input_type selects the
         * stream type.
         */
        struct Corrections {
            bool        enabled{ false };         ///< Master switch for this aux stream (default off).
            std::string input_type{ "ntrip" };    ///< "ntrip", "tcp", or "file" (replay).
            std::string ntrip_host;               ///< NTRIP caster hostname (for "ntrip" input).
            int         ntrip_port{ 2101 };       ///< NTRIP caster port (for "ntrip" input).
            std::string ntrip_mountpoint;         ///< e.g. "IGS01" on products.igs-ip.net
            std::string ntrip_user;               ///< NTRIP username (empty = anonymous).
            std::string ntrip_password;           ///< As @c RealTimeConfig::ntrip_password: empty reads the netrc entry of @c ntrip_host.
            std::string nmea_gga;                 ///< Optional GGA sentence sent to the caster (VRS mountpoints).
            int         reconnect_delay_s{ 5 };   ///< Seconds before reconnect on failure.
            bool        ntrip_use_tls{ false };   ///< Connect this aux caster over HTTPS (CDDIS-class port-443 SSR/nav mountpoints).
            bool        ntrip_tls_insecure{ false }; ///< When @c ntrip_use_tls, skip TLS certificate verification (testing only).
            std::string input_path;               ///< Path for "file" input_type.
            std::string tcp_host;                 ///< Host for "tcp" input.
            int         tcp_port{ 28784 };        ///< Port for "tcp" input.
            /// Seconds without a received byte after which this stream's "tcp" connection
            /// is treated as lost and redialed (@c tcp_silent_timeout_s key inside this
            /// stream's block); see @c TcpConfig::silent_timeout_s.  0 (default) is off.
            /// An ephemeris stream can be quiet for a minute or more between messages.
            double      tcp_silent_timeout_s{ 0.0 };

            /**
             * @brief Per-stream SSR ingest accept policy (@c corrections_accept key
             *        inside this stream's block) (RTA-8(b)).
             *
             * @c "all" (default) pushes every decoded SSR record from this stream into
             * the correction store (the legacy behaviour, byte-identical).
             * @c "orbit_only" pushes orbit and URA records unchanged but drops
             * standalone clock, code-bias, phase-bias and high-rate-clock records, and
             * decomposes combined orbit+clock records (1060/1066-class) into an
             * orbit-only push.  This is the ingest half of the wiring "orbits from the
             * external RTS stream, clocks and biases from the project's network
             * product": without it, the RTS stream's clock content would land in the
             * singleton store and shadow the injected network clock (the store's fresh
             * combined record takes precedence over a standalone clock).  Unknown
             * values warn at load and fall back to @c "all".  Applied per frame in
             * @c RealTimeEngine::feedRtcmFrame via @c RealTimeEngine::ssrPushAction.
             */
            std::string accept{ "all" };
        };
        Corrections corrections;                   ///< Optional SSR corrections stream.

        /**
         * @brief Optional third RTCM stream carrying broadcast ephemeris (nav).
         *
         * For an observation-only station mountpoint (one that streams MSM obs but no
         * broadcast nav, 1019/1020/1042/1044/1046), this supplies the broadcast
         * orbits and clocks that the SSR overlay corrects.  Without it,
         * @c LiveEphemerisStore stays empty for the obs constellations and every
         * satellite is unpositionable, so @c PppModel::computeModels fails for the
         * whole epoch ("No valid PPP observations modeled") and the session yields
         * 0 epochs.  It is typically pointed at a dedicated broadcast-ephemeris caster
         * mountpoint (e.g. @c BCEP00BKG0 on products.igs-ip.net).  Frames route to
         * @c RealTimeEngine::feedRtcmFrame as for the corrections stream, so decoded
         * nav lands in the live store transparently.
         *
         * Independent of @c corrections: a PPP-RTK run off an obs-only station needs
         * all three sources (obs / nav / SSR).  Disabled by default; a station that
         * bundles its own nav (e.g. BRUX00BEL0) needs only the primary and corrections
         * streams.  Reuses the @c Corrections transport descriptor
         * (host/port/mountpoint/file/tcp); the two streams differ only in payload (SSR
         * against broadcast nav), not in transport.
         */
        using Ephemeris = Corrections;
        Ephemeris ephemeris;                       ///< Optional broadcast-ephemeris (nav) stream.

        /**
         * @brief Path to a live (growing) network product file to consume (RTA-6).
         *
         * When non-empty, @c Application::runRealTime owns an @c SsrCorrectionStore
         * and @c NetworkProductTail pair: the tail is polled once per poll-loop
         * iteration, newly completed product epochs are replayed into the owned store,
         * the store is injected into the engine via @c RealTimeEngine::setSsrStore
         * (consume flags from the @c processing.network_consumer profile when
         * enabled), and the engine's obs↔SSR hold buffer is woken via
         * @c notifyProductsAdvanced.  The producer must run
         * @c network.product_flush_per_epoch (and preferably
         * @c network.contract_rebroadcast_s and @c network.serialize_disc_counters for
         * late-join robustness).  Empty (default) = off; the realtime path is
         * byte-identical.
         */
        std::string network_products_path;

        /**
         * @brief RT filter-state snapshot path (@c realtime.state_snapshot_path).
         *
         * The consumer-side warm start, complementing RTB-7: the producer snapshot
         * deliberately excludes per-station filter state, and the closed-loop / user
         * engine's own KF memory (position, ZWD, per-sat iono, receiver biases,
         * ambiguities and the full covariance) otherwise re-converges for hours after
         * every restart.  Non-empty arms both halves on the engine: a periodic atomic
         * snapshot write (every @ref state_snapshot_interval_s of data time), and a
         * staged warm resume at start-up, applied at the first processed epoch when
         * the fingerprint matches and the age is within @ref state_snapshot_horizon_s,
         * and otherwise discarded with a logged reason and a clean cold start.  The
         * closed-loop consumer inherits this via @c deriveClosedLoopConsumerConfig
         * (full config copy), so setting it in a network run's config arms the
         * held-out consumer, not the producer.  Empty (default) = off, byte-identical.
         * See @c src/core/realtime/RealTimeEngineStateSnap.cpp.
         */
        std::string state_snapshot_path;

        /**
         * @brief RT snapshot write cadence in data seconds
         *        (@c realtime.state_snapshot_interval_s, default 10).
         */
        double state_snapshot_interval_s{ 10.0 };

        /**
         * @brief RT warm-resume staleness horizon in seconds
         *        (@c realtime.state_snapshot_horizon_s, default 300).
         *
         * Beyond it the staged snapshot is discarded: every restored arc would be
         * stale, the exposure being undetected cycle slips within the gap, and the
         * engine's own LLI / slip QC / SSR-break reactions are the wired response only
         * for bounded gaps.  The first post-resume predict inflates over the true gap
         * (the previous-epoch time is restored to the snapshot epoch), so within the
         * horizon the covariance reflects the outage.
         */
        double state_snapshot_horizon_s{ 300.0 };

        /**
         * @brief Warm-resume seam response: refloat the restored stiff time-linked
         *        states (@c realtime.state_snapshot_seam_refloat, default true).
         *
         * The response that standing invariant #1 requires, shown to be necessary on
         * the sim closed-loop ladder in two steps.  A producer that itself
         * warm-resumed emits a deliberately unsignalled product transient (generation
         * id preserved, no disc bumps; that continuity is what protects cold
         * consumers), so none of the restored datum-break baselines fire on it.  The
         * restored state then resists the transient wherever it is stiff:
         *
         *  - The restored ZWD (troposphere q ~1e-9) pins the pre-outage
         *    clock/tropo/vertical partition.  A cold consumer parks the transient's
         *    elevation-common part in ZWD (measured: an excursion from 0.16 to 0.64 m
         *    off the converged 0.10 m before relaxing back); the warm consumer's
         *    pinned ZWD sends the same tension into the vertical at mapping-amplified
         *    scale, a monotone Up walk to ~-9 m over the first minutes (h6 rms 7.44
         *    against 1.07 cold), recovering only as the producer's own transient
         *    decays.
         *  - Restored stiff carrier ambiguities do the same on engines that carry them
         *    across epochs (this consumer re-seeds per epoch, so the ambiguity half
         *    measured inert here; it is kept for the lineages where it is not).
         *
         * On (default): every restored ambiguity is marked pending-reseed through the
         * same @c StateManager::resetAmbiguity path the disc-counter and slip
         * reactions use, and the restored ZWD variance is re-inflated to
         * @c initial_std.troposphere with its cross-covariances zeroed.  The value
         * stays as the (correct) seed, so the transient can park in ZWD as on a cold
         * start while position starts warm.  Per-satellite iono is left alone (its own
         * q relaxes it within an epoch, and its value re-anchors the geometry-free
         * split).  Off keeps everything stiff, which suits only a producer proven to be
         * emission-continuous across the outage.
         */
        bool state_snapshot_seam_refloat{ true };

        /**
         * @brief What the warm resume restores
         *        (@c realtime.state_snapshot_restore_scope, default "core").
         *
         * "core": restore the core block only (position / receiver clock / ZWD as
         * seed / ISBs, plus the producer-continuity baselines: generation id, disc
         * counters, A5 applied maps, epoch counter and previous-epoch time).  Dynamic
         * states (ambiguities, per-sat iono, receiver DCBs) are not restored; they are
         * re-created per epoch as on a cold start.  Measured on the sim ladder: across
         * a producer that also warm-resumed, every restored dynamic state resists the
         * producer's deliberately unsignalled resume transient (stiff ambiguities
         * walked Up to −9 m, h6 rms 7.44 against 1.07 cold, and freeing them together
         * with the ZWD only moved the tension into the freed states: ZWD rose to
         * 2.9 m, h6 10.7), while the core memory is the part that starts warm
         * (epoch-0 3D 1.7 m restored against 4.5 cold).
         *
         * "full": also rebuild and restore every dynamic state (exact-layout replay
         * and covariance).  The right scope when the product stream is continuous
         * across the outage, i.e. a consumer-only restart against a producer that
         * kept running (the RT service-bounce case this knob was built for); the sim
         * co-restart venue is its measured worst case.  The seam-refloat policy
         * applies in both scopes.
         */
        std::string state_snapshot_restore_scope{ "core" };

        /**
         * @brief Write the initializer's seed latches into the consumer snapshot
         *        (@c realtime.state_snapshot_latch_capture, default false; card CRS2).
         *
         * One @c I row per @c StateInitializer latch (inter-system bias, phase clock,
         * receiver code bias, cold receiver clock), under the existing header.  Write
         * side only: the rows change no estimate.  Inert unless @ref state_snapshot_path.
         */
        bool state_snapshot_latch_capture{ false };

        /**
         * @brief Restore the initializer's seed latches at a warm resume
         *        (@c realtime.state_snapshot_latch_restore, default false; card CRS2).
         *
         * Without it a restored consumer re-runs its first-epoch seeds on the states it
         * restored: on the GPS + Galileo golden the Galileo inter-system bias and both
         * receiver code biases are overwritten from one epoch of code under the restored
         * tight covariance (10.76 to 0.40 m, -1.37 to 6.28 m; card CRS section 6), which
         * costs 14 m against an unbroken wire.  Armed, every latch the file holds true is
         * set before the first processed epoch, except that the code-bias latch is set
         * under the "full" restore scope only: the "core" scope re-creates the receiver
         * code-bias states per epoch, and they need their seed.  A file without @c I rows
         * is inert and says so.  Forward-only resume response policy, not in the
         * consumer's snapshot fingerprint.  Off = byte-identical.
         */
        bool state_snapshot_latch_restore{ false };

        /**
         * @brief Blunder gate on the RTCM 1005/1006 a-priori seed (m) (RTA-12(3)).
         *
         * The engine seeds the filter a-priori from a decoded station ARP when no
         * configured reference position pins it.  With this gate armed (> 0) and a
         * plausible a-priori already present (a RINEX-header / SBF-PVT / earlier-ARP
         * seed), a decoded ARP that disagrees with it by more than this many metres is
         * rejected with a warning carrying both coordinates and the distance; a
         * misconfigured caster (wrong mountpoint, stale 1005 coordinates) could
         * otherwise move the a-priori across the country.  A configured reference
         * position is never overwritten; with the gate armed it is also cross-checked
         * against the broadcast ARP (warning on disagreement).  0 (default) = off: the
         * legacy seed-always behaviour, byte-identical.  Suggested: 10.0.
         */
        double arp_blunder_gate_m{ 0.0 };

        /**
         * @brief GPS-UTC leap-second count for the RT wall-clock → GPS conversion
         *        (@c realtime.leap_seconds) (RTB-1(c)).
         *
         * Default 18 = the compiled @c TimeUtils::LEAP_SECONDS (valid from
         * 2017-01-01), so an absent key changes nothing.  Applied via
         * @c TimeUtils::setLeapSecondsOverride at @c RealTimeEngine::initialize; it
         * feeds @c TimeUtils::nowContinuousGpsSeconds, the host-clock anchor of the
         * RTCM decode paths (cold-start week promotion, GLONASS day resolution,
         * obs-lag measurement), so a future leap-second insertion can be handled by
         * config without a rebuild.  Deriving the count from the broadcast nav message
         * (LNAV ΔtLS) is a larger follow-on (RTF scale).
         */
        int leap_seconds{ 18 };

        /**
         * @brief Derive the LLI loss-of-lock bit (0x1) from MSM lock times
         *        (@c realtime.msm_lli_from_locktime) (RTB-3).
         *
         * RTCM MSM carries per-(sat, signal) lock times, not RINEX LLI flags; only the
         * half-cycle 0x2 bit can be set statelessly at decode.  With this armed,
         * @c RealTimeEngine runs a @c LockTimeTracker over the decoded lock times at
         * epoch assembly and ORs 0x1 into the assembled observation's LLI when the lock
         * time decreased (RTKLIB @c lossoflock rule; see LockTimeTracker.hpp).  Default
         * false: arming changes slip-detection behaviour on RT replays (the
         * LLI-triggered reset paths start firing), so it must be an explicit choice.
         */
        bool msm_lli_from_locktime{ false };

        /**
         * @brief Honor the SSR orbit reference point in the satellite PCO term
         *        (@c realtime.honor_ssr_reference_point) (RTB-5(c)).
         *
         * Legacy RTCM SSR (1057/1060/1240-series) corrects the broadcast orbit to the
         * satellite antenna phase center; IGS-SSR 4076 and SP3 correct to the center of
         * mass.  @c PppModel applies the satellite PCO unconditionally, which is
         * correct for CoM baselines but counts the PCO z-offset twice (0.6-2.6 m along
         * the LOS) when an APC-referenced legacy-SSR orbit is in effect.  When armed,
         * the satellite-PCO range term is skipped for exactly those satellites whose
         * applied orbit correction this epoch is tagged @c SsrReferencePoint::APC
         * (recorded per satellite by @c Geometry at the orbit-overlay apply sites).
         * Default false: the legacy behaviour, byte-identical, including for users who
         * knowingly run legacy SSR with the double count.
         */
        bool honor_ssr_reference_point{ false };
    };

    /**
     * @brief Network-consumer profile for a standalone user.
     *
     * The closed-loop harness inside @c Application::runNetwork derives its consumer
     * config from the producer config (@c GnssConfig::deriveClosedLoopConsumerConfig).
     * A standalone real-time consumer, a separate process tailing a live product file
     * (@c realtime.network_products_path), has no producer config to derive from, so
     * this profile block (@c processing.network_consumer) declares the same intent
     * explicitly, and @c GnssConfig::applyNetworkConsumerProfile applies the same
     * couplings through the shared @c GnssConfig::applyNetworkConsumerCouplings helper
     * (one source of truth with the closed-loop derivation).  Default
     * @c enable=false leaves every path byte-identical.
     *
     * RTA-9(a): when @c bias is on and the config does not set
     * @c processing.enable_ssr_bias_max_age explicitly,
     * @c applyNetworkConsumerProfile arms the bias staleness gate (an explicit
     * @c false is respected); consuming network biases without an age gate would
     * apply arbitrarily stale biases across producer withhold gaps without notice.
     *
     * RTA-9(c), cadence sizing: the consumer's staleness gates work only if the
     * producer emit cadence is much shorter than the acceptance window, so
     * @c processing.ssr_max_age_s must satisfy emit cadence ≪ ssr_max_age/2 (e.g. a
     * 5 s product cadence fits the 30 s default comfortably; a 30 s cadence needs
     * ssr_max_age ≥ 60 s, or every other epoch drops to broadcast grade).
     * @c processing.ssr_clock_stale_hold_factor adds margin for producer withhold
     * gaps (RAIM/QC epochs that emit nothing): held clocks stay applied with
     * inflated R instead of dropping abruptly to broadcast grade.
     *
     * Age skew, the next rung of the same ladder: beyond each product's own age, the
     * orbit and clock products must agree with each other.  A brdc_rts clock echoes
     * the RTS orbit it was estimated against; @c orbit_clock_max_skew_s (below)
     * withholds the clock when the applied orbit disagrees with that echo.  The
     * withheld satellite then falls to the ordinary staleness rungs above
     * (stale-held extrapolation, then broadcast-grade drop), and the per-satellite
     * mismatch counters (store side, summarized by @c RealTimeEngine beside the
     * RTA-13 counters) make the incoherence visible either way.
     */
    struct NetworkConsumerConfig {
        bool enable{ false };        ///< Master switch.  Only takes effect when a product source exists (realtime.network_products_path set).
        bool clock{ true };          ///< Consume the network clock (setSsrStore consume_clock).  false = keep precise SP3/CLK, consume only the bias products.
        bool bias{ true };           ///< Consume the network code/phase bias (setSsrStore consume_bias).
        bool undifferenced{ true };  ///< Consumer user model: true = undifferenced uncombined PPP-RTK user (direct per-band LAMBDA, no BSSD); false = legacy BSSD consumer.
        /**
         * @brief Where the SSR orbit overlay reads from
         *        (@c processing.network_consumer.orbit_source) (RTA-8(a)).
         *
         * @c "external" (default): the orbit overlay stays on the process-wide
         * singleton store, fed by the external RTS corrections stream (which should
         * be ingest-filtered with @c corrections_accept="orbit_only", RTA-8(b), so
         * that its clock content cannot shadow the network clock), while clocks and
         * biases come from the injected network-product store.  @c "network": the
         * orbit overlay reads the injected store too, for a network product that
         * carries its own orbit corrections.  Unknown values warn at load and fall
         * back to @c "external".  Maps to @c RealTimeEngine::SsrOrbitSource at the
         * @c setSsrStore call site in @c Application::runRealTime; ignored when the
         * profile is off (the legacy coupled routing is used).
         */
        std::string orbit_source{ "external" };
        /// Optional explicit override for @c RealTimeEngine::setArIgnoreMwWl
        /// (tri-state: -1 = absent, derive as the closed-loop driver does,
        /// @c !getArWlOnly() after the couplings; 0/1 = forced).  The MW detector's
        /// WL integers are in the .BIA frame; feeding them to AR while the float
        /// carries network phase biases injects a conflicting WL datum, so the
        /// derived value is true for the undifferenced consumer.
        int  ar_ignore_mw_wl{ -1 };
        /**
         * @brief Orbit/clock coherence age-skew budget (s)
         *        (@c processing.network_consumer.orbit_clock_max_skew_s).
         *
         * A @c brdc_rts network clock record echoes the RTS orbit update it was
         * estimated against (IOD-SSR and content epoch); broadcast radial-orbit error
         * is absorbed 1:1 into that clock, so consuming it against a different orbit
         * update produces a dm–m range bias that residual QC cannot see.  With this
         * budget set > 0, the consumer withholds the clock for a satellite whose
         * applied orbit disagrees with the echo (different IOD-SSR, no applied orbit
         * at all, or a content epoch skewed by more than the budget); the RTA-9
         * staleness ladder then governs (stale-hold rung, then broadcast-grade drop),
         * as for a missing clock.  Default 0: the epoch-skew comparison and the
         * withhold are off; IOD-SSR identity mismatches are still counted
         * (per-satellite counters on the store, RTA-13 count-only convention).  Armed
         * on the injected/owned product store and the singleton at the
         * @c setCodeBiasBandFallback sites.  It should match the producer's RTS orbit
         * update interval (one generation ≈ 5–30 s).
         */
        double orbit_clock_max_skew_s{ 0.0 };
        std::string expect_reference_receiver;  ///< Optional S-contract expectation: producer reference receiver id ("" = don't pin).
        std::string expect_apriori_product_id;  ///< Optional S-contract expectation: a-priori orbit/clock product identity ("" = don't pin).
        std::string expect_frame_id;            ///< Optional S-contract expectation (RTA-12): reference frame id, e.g. "IGS20" ("" = don't pin).
        std::string expect_atx_id;              ///< Optional S-contract expectation (RTA-12): producer ATX basename, e.g. "igs20.atx" ("" = don't pin).
        std::string expect_orbit_ref;           ///< Optional S-contract expectation (RTA-12): orbit reference point, "CoM" or "APC" ("" = don't pin).
    };

    /**
     * @brief Enumeration for GNSS processing modes.
     *
     * Defines the available processing modes for the GNSS processor.
     */
    enum class ProcessingMode {
        PPP,             ///< Precise Point Positioning (single receiver, external products).
        PPP_RTK,         ///< PPP with RTK enhancements (single receiver, uncombined).
        BaselineSingle,  ///< Double-differenced single baseline: one rover + one reference station.
        BaselineMulti,   ///< Double-differenced multi-receiver network (star topology: N rovers against one reference).
        PPP_RTK_Network, ///< Minimum-constraint S-system network producer: joint multi-station estimator
                         ///< emitting satellite clock + code/phase bias (+ atmosphere) under a declared S-basis.
        PPP_RTK_User     ///< PPP-RTK consumer of network PPP_RTK_Network products (post-processing closed-loop
                         ///< counterpart): uncombined PPP-RTK + network SSR bias/atmosphere consume + S-basis cross-check.
    };

    /**
     * @brief Human-readable name of a processing mode, as printed in the log.
     *
     * One label per enumerator, in the spelling @c processing.mode accepts
     * (hyphenated, any case).  The loader's "Processing mode" line and the
     * configuration summary both print it, so the two cannot disagree.
     *
     * @param mode Processing mode.
     * @return Static NUL-terminated name, e.g. "PPP-RTK-Network".
     */
    inline const char* processingModeLabel(ProcessingMode mode) {
        switch (mode) {
            case ProcessingMode::PPP:             return "PPP";
            case ProcessingMode::PPP_RTK:         return "PPP-RTK";
            case ProcessingMode::BaselineSingle:  return "Baseline-Single";
            case ProcessingMode::BaselineMulti:   return "Baseline-Multi";
            case ProcessingMode::PPP_RTK_Network: return "PPP-RTK-Network";
            case ProcessingMode::PPP_RTK_User:    return "PPP-RTK-User";
        }
        return "unknown";
    }

    /**
     * @brief Frequency bands the Kalman filter estimates.
     *
     * Formerly @c SignalMode.  "Frequency" names what this enum controls (band
     * scope), leaving "signal" to mean the full (band, tracking-attribute) tuple.
     * Combined with @c ChannelMode it expresses the full KF active-signal set.
     */
    enum class FrequencyMode {
        Dual,   ///< Two bands per constellation (e.g. GPS L1+L2).
        Triple, ///< Three bands per constellation (e.g. GPS L1+L2+L5).
        All,    ///< Every band a constellation publishes.
        Independent ///< Like @c All, but drops a constellation's E5/B2 *sidebands*
                    ///< (Galileo E5a+E5b, BeiDou B2a+B2b, RINEX bands 5 and 7) for
                    ///< any satellite that also reports the coherent **wideband**
                    ///< (RINEX band 8: Galileo E5 alt-BOC, BeiDou B2(a+b)).  The
                    ///< wideband is the joint coherent processing of those same
                    ///< sidebands, so feeding all three to the diagonal-R filter
                    ///< counts the band twice as if independent, inflating its
                    ///< weight and letting one signal's bias drag the shared
                    ///< (iono/clock/tropo/position) states.  Pruning keeps only
                    ///< the independent information.  Decided per satellite from
                    ///< the observed signals: when the wideband is absent the
                    ///< sidebands are retained (fallback; no band is lost).
    };

    /**
     * @brief Tracking-mode channel selection within an active band.
     *
     * @c Single picks one canonical tracking attribute per band via
     * @c signalAttributePriority (e.g. GPS L1 → L1W); @c All keeps every
     * tracked channel as an independent ambiguity state (e.g. L1W and
     * L1C both get their own ambiguity).  State-vector size scales with
     * the channel count, but the redundancy aids cross-consistency.
     */
    enum class ChannelMode {
        Single, ///< Canonical tracking attribute per band (default).
        All     ///< Every tracking-mode channel present in the band.
    };

    /**
     * @brief How a station's canonical tracking attribute is chosen per band.
     *
     * @c ChannelMode::Single keeps one tracking attribute per band and observation
     * type; this enum selects the rule that decides which one, at the station's first
     * processed epoch, in @c PppModel::decideConstellationCanonicals.
     *
     *  - @c Count : the signal observed on the most satellites of that epoch, ties
     *    going to the earlier entry of the priority list.  The original rule and the
     *    default.  One satellite missing the semi-codeless pair at that epoch is
     *    enough to latch the civil signal (L1C) for the whole run.
     *  - @c Priority : the first signal of the priority list whose satellite count
     *    reaches @c canonical_signal_min_coverage times the largest count of that
     *    band and observation type; the code then follows the phase's tracking
     *    attribute when that code exists at the station under the same coverage
     *    condition (so a station that latches L1W takes C1W).
     *
     * Selected by @c processing.canonical_signal_rule.  @c Count is structurally
     * byte-identical to the original producer.
     */
    enum class CanonicalSignalRule {
        Count,   ///< Highest satellite count wins, ties to priority order (default, the original rule).
        Priority ///< Priority-list order wins above a coverage floor; code follows the phase attribute.
    };

    /**
     * @brief What the second-band admission tests before it admits a constellation's
     *        rows at a station (@c network.second_band_scope).
     *
     *  - @c Station   : the constellation is admitted at a station while at least
     *    @c network.second_band_min_sats of its satellites are on two modelled bands at
     *    that station in the epoch.  Every satellite of the constellation is then
     *    admitted, on one band or two, so single-band satellites among dual-band peers
     *    keep their rows.  The default.
     *  - @c Satellite : each satellite is admitted on its own, while it is on two
     *    modelled bands in the epoch.  A satellite that loses its second band for a few
     *    epochs leaves the solve at that station for them.
     *
     * Selected by @c network.second_band_scope; inert unless
     * @c network.second_band_admission is armed.
     */
    enum class SecondBandScope {
        Station,   ///< Test the constellation at the station (default).
        Satellite  ///< Test each satellite at the station.
    };

    /**
     * @brief What the ledger-driven gap re-entry response does with an arc that the
     *        raw slip tiers did not see this epoch (@c network.ledger_reentry_no_verdict)
     *        (phase 3).
     *
     * The population of the response is the ledger's admitted lifecycle, which differs
     * from the raw tiers' resumptions: an arc can be raw-Tracking and admitted-Gap at
     * the same epoch (the estimator stopped carrying a signal the receiver kept
     * reporting), and no raw tier then has a verdict for it.
     */
    enum class LedgerReentryNoVerdict {
        Bridge,  ///< the original behaviour: leave it to the PASS-B inject, but count it and write an event.
        Refloat  ///< treat it as unmeasurable, which @c gap_reentry_relevel_unmeasurable then decides.
    };

    /**
     * @brief MW slip detector frequency-band scope.
     *
     * Independent of the KF's @c FrequencyMode so the detector can be
     * tuned for cross-consistency without inflating the state vector.
     * @c Mirror inherits the KF's @c FrequencyMode; the other values
     * override it.
     */
    enum class MwFrequencyMode {
        Mirror, ///< Match the KF's @c FrequencyMode (default).
        Dual,   ///< Override: two bands.
        Triple, ///< Override: three bands.
        All     ///< Override: every available band (from @c raw_observed).
    };

    /**
     * @brief MW slip detector channel-multiplicity scope.
     *
     * Independent of the KF's @c ChannelMode.  @c Mirror inherits the
     * KF setting; @c Single or @c All overrides it.  A common
     * combination is KF @c Single + MW @c All: a lean state vector, while
     * every tracked channel feeds the slip cross-checks.
     */
    enum class MwChannelMode {
        Mirror, ///< Match the KF's @c ChannelMode (default).
        Single, ///< Override: canonical channel only.
        All     ///< Override: every tracked channel.
    };

    /**
     * @brief Carrier-phase ambiguity parameterization in the Kalman state.
     *
     * Selects how phase ambiguities are stored in the state vector and, by
     * extension, how the measurement Jacobian is built and how
     * @c AmbiguityResolver / @c MwSlipDetector interact with the float
     * solution.
     *
     *  - @c PerBand : one ambiguity per (satellite, signal/IF combo), the
     *    original layout.  Key format @c "<sat>_<sig>" (e.g. @c "G01_L1C",
     *    @c "G01_L1C_L5Q").  The MW detector resolves WL integers
     *    independently and feeds them to AmbiguityResolver as a
     *    pseudo-observation map.
     *
     *  - @c NlWl : one narrow-lane state per (sat, band) plus one
     *    wide-lane state per (sat, band-pair).  Key formats
     *    @c "<sat>_NL_<band>" and @c "<sat>_WL_<band_hi>_<band_lo>"
     *    (e.g. @c "G01_NL_1", @c "G01_WL_1_2").  WL slip-detection
     *    output writes directly into the WL state covariance, and
     *    LAMBDA can search the NL sub-vector with WL pre-constrained.
     *    Halves the integer search dimension and exposes the full WL
     *    information to the filter rather than only as an
     *    out-of-band hold update.
     *
     * Default is @c PerBand (the original behaviour); selected by
     * @c estimation.state_ambiguity_basis.
     */
    enum class StateAmbiguityBasis {
        PerBand, ///< One ambiguity per (sat, signal): the original layout.
        NlWl     ///< Narrow-lane + wide-lane state pair per (sat, band-pair).
    };

    /**
     * @brief Which new arcs the small-call rule of the user's pair form counts, and what it reads their odds from
     *        (@c estimation.ambiguity_resolution.nl_pair_small_call_scope; the rule: @c testSmallCallOdds).
     */
    enum class SmallCallScope {
        Group,       ///< The new arcs of one pivot group, each on its own fraction and sigma (default).
        Call,        ///< The new arcs of the whole call, each on its own fraction and sigma.
        Conditional  ///< As Group; beside new arcs of other groups, each arc given the integers of those arcs.
    };

    /// Every scope of the small-call rule, in the order of the enum.
    inline constexpr std::array<SmallCallScope, 3> kSmallCallScopes{ SmallCallScope::Group, SmallCallScope::Call,
                                                                     SmallCallScope::Conditional };

    /**
     * @brief Which new arcs the common-fraction condition of the user's pair form reads together
     *        (@c estimation.ambiguity_resolution.nl_pair_common_scope; the condition: @c testCommonFraction).
     */
    enum class CommonFractionScope {
        Group,   ///< The new arcs of one pivot group (default).
        Call,    ///< The new arcs of the whole call.
        Fisher   ///< As Group, and the groups' probabilities combined by Fisher's rule.
    };

    /// Every scope of the common-fraction condition, in the order of the enum.
    inline constexpr std::array<CommonFractionScope, 3> kCommonFractionScopes{ CommonFractionScope::Group,
                                                                               CommonFractionScope::Call,
                                                                               CommonFractionScope::Fisher };

    /**
     * @brief The signal pairs whose wide lane the user's rounding test admits
     *        (@c estimation.ambiguity_resolution.wl_rounding_scope; the test: @c wlCodeAdmitsByRounding).
     */
    enum class WlRoundingScope {
        All,            ///< Every signal pair (default).
        PhaseDecidable  ///< The pairs whose narrow-lane phase can contradict a wrong wide lane (@c wlPhaseDecidable).
    };

    /**
     * @brief The default primary bands of ambiguity resolution, per constellation
     *        (@c estimation.ambiguity_resolution.primary_bands).
     *
     * The two bands whose signals carry the wide-lane and N_1 step of the resolver,
     * as two RINEX band digits: the bands the phase-bias products give biases for.
     * The key is the constellation name as @c systemName spells it.
     *
     * @return GPS "12" (L1, L2), Galileo "15" (E1, E5a), BeiDou "26" (B1I, B3I).
     */
    inline std::map<std::string, std::string> defaultArPrimaryBands() {
        return { { "GPS", "12" }, { "Galileo", "15" }, { "BeiDou", "26" } };
    }

    /**
     * @brief True when a @c primary_bands entry is two distinct RINEX band digits.
     *
     * @param bands The entry's value, for example "12".
     * @return True for exactly two characters, both ASCII digits, not equal.
     */
    inline bool isValidArPrimaryBandPair(const std::string& bands) {
        return bands.size() == 2 && bands[0] >= '0' && bands[0] <= '9'
            && bands[1] >= '0' && bands[1] <= '9' && bands[0] != bands[1];
    }

    /**
     * @brief Enumeration for satellite velocity interpolation.
     *
     * Specifies the type of interpolation used for satellite velocity computation.
     */
    enum class SatelliteInterpolationMode {
        Lagrange,///< Lagrange analytical derivative.
        Finite,  ///< Finite central difference.
        Hermite, ///< Monotone Hermite slopes.
        Spline   ///< Cubic spline.
    };

    /**
     * @brief Enumeration for satellite clock interpolation.
     *
     * Specifies the type of interpolation used for satellite clock computation.
     */
    enum class SatelliteClockInterpolationMode {
        Linear,         ///< 2-node bracket linear interpolation (MMSE-optimal for pure Brownian motion with noise-free samples).
        Lagrange,       ///< Bracket-centered polynomial Lagrange (overfits noisy random-walk clocks; not recommended for 30 s IGS Final).
        LsqSatClock     ///< Weighted linear LSQ over multi-node window, anchored by explicit clock-rate observations at the
                        ///< coarse-cadence epochs (typ. every 5 min in IGS Final).  Reduces observation-noise component by
                        ///< ~sqrt(N/2) vs Linear at the cost of mm-level RW bias and discontinuity at clock epochs (window
                        ///< slides → LSQ refit).  Degrades gracefully to Linear when too few nodes are available.
    };

    /**
     * @brief Source of a priori pressure and temperature used by the
     *        Saastamoinen zenith hydrostatic delay.
     */
    enum class TroposphereAprioriSource {
        StandardAtmosphere, ///< Frozen sea-level @c receiver.zhd_pressure_mbar / @c zhd_temp_kelvin reduced by standard lapse.
        Gpt3                ///< Lookup pressure & temperature from the GPT3 5° grid at the receiver lat/lon/h/doy (Landskron & Boehm 2018).
    };

    /**
     * @brief Label of an a priori troposphere source, in the spelling
     *        @c receiver.troposphere_apriori_source accepts.
     *
     * @param source A priori source.
     * @return Static NUL-terminated name: "standard_atmosphere" or "gpt3".
     */
    inline const char* troposphereAprioriSourceLabel(TroposphereAprioriSource source) {
        switch (source) {
            case TroposphereAprioriSource::StandardAtmosphere: return "standard_atmosphere";
            case TroposphereAprioriSource::Gpt3:               return "gpt3";
        }
        return "unknown";
    }

    /**
     * @brief Tropospheric mapping function that maps zenith delays to
     *        slant delays.
     *
     * @c Nmf is the Niell (1996) mapping function: latitude-tabulated
     * coefficients of the Marini continued fraction (hydrostatic mean plus an
     * annual term, wet mean only) with the Niell height correction.  It was
     * configured and logged as "gmf" before 2026-11-07; the Global Mapping
     * Function of Boehm et al. (2006) is not implemented, and "gmf" is kept as
     * the legacy spelling of @c Nmf.
     *
     * @c Vmf3 supplies @c a_h/@c a_w from the GPT3 5° grid (empirical
     * climatology, no operational 6-hourly product chain) combined with
     * the published degree/order-12 spherical-harmonic expansion of
     * @c b/c (Landskron & Boehm 2018).  GPT3 must be loaded: selecting
     * @c Vmf3 populates the GPT3 grid automatically even when
     * @c troposphere_apriori_source is left at @c StandardAtmosphere.
     */
    enum class TroposphereMappingFunction {
        Nmf,   ///< Niell Mapping Function (Niell 1996).  No external grid required.  Configured as "nmf" (legacy "gmf").
        Vmf3   ///< VMF3 empirical from GPT3 (Landskron & Boehm 2018).  Requires gpt3_5.grd.
    };

    /**
     * @brief Label of a mapping function, in the canonical spelling
     *        @c receiver.troposphere_mapping_function accepts.
     *
     * The loader's run-start line and the troposphere model's own line both
     * print it, so the two cannot disagree.
     *
     * @param function Mapping function.
     * @return Static NUL-terminated name: "nmf" or "vmf3".
     */
    inline const char* troposphereMappingFunctionLabel(TroposphereMappingFunction function) {
        switch (function) {
            case TroposphereMappingFunction::Nmf:  return "nmf";
            case TroposphereMappingFunction::Vmf3: return "vmf3";
        }
        return "unknown";
    }

    /**
     * @brief What a value of @c receiver.troposphere_mapping_function selects.
     */
    struct TroposphereMappingSpelling {
        TroposphereMappingFunction function{ TroposphereMappingFunction::Nmf }; ///< Selected mapping function.
        bool recognized{ true };   ///< False for an unknown value, which selects @c Nmf.
        bool legacy{ false };      ///< True for "gmf", the legacy spelling of @c Nmf.
    };

    /**
     * @brief Read a value of @c receiver.troposphere_mapping_function.
     *
     * "nmf" selects @c Nmf (the canonical spelling and the loader default),
     * "gmf" selects the same @c Nmf path and is flagged as the legacy
     * spelling, "vmf3" selects @c Vmf3.  Any other value is flagged as not
     * recognized and selects @c Nmf.
     *
     * @param lowercase_value The configured value, already folded to lower case.
     * @return The selection and its two flags.
     */
    inline TroposphereMappingSpelling parseTroposphereMappingFunction(const std::string& lowercase_value) {
        TroposphereMappingSpelling s;
        if (lowercase_value == "vmf3") {
            s.function = TroposphereMappingFunction::Vmf3;
        } else if (lowercase_value == "gmf") {
            s.legacy = true;
        } else if (lowercase_value != "nmf") {
            s.recognized = false;
        }
        return s;
    }

    /**
     * @brief Configuration for the post-fit residual history tracker.
     *
     * The tracker (see @c filter/ResidualHistoryTracker.hpp) maintains
     * an EWMA mean and variance of the post-fit residual for each
     * (satellite, signal) row.  When the spatial pivot-slip detector
     * in @c KalmanFilter flags a candidate group, the tracker
     * supplies a temporal corroboration signal: the fraction of
     * rows in the group whose residual exceeds @c z_threshold sigma
     * relative to its own EWMA history.  When that fraction exceeds
     * @c fraction_threshold the temporal evidence and spatial
     * evidence agree → high-confidence pivot slip.
     *
     * All settings live under the JSON path
     * @c estimation.residual_history.{enabled,alpha,warmup_n,
     * z_threshold,fraction_threshold}.
     */
    struct ResidualHistoryConfig {
        bool        enabled            = false; ///< Master toggle.  Default off; opt in via JSON.
        double      alpha              = 0.05;  ///< EWMA forgetting factor (≈30-epoch effective window at α=0.05).
        std::size_t warmup_n           = 20;    ///< Min samples per (sat, signal) before z-tests fire.
        double      z_threshold        = 4.0;   ///< |z| threshold for declaring a row temporally anomalous.
        double      fraction_threshold = 0.5;   ///< Group-level fraction-of-anomalous-rows threshold for corroborating a spatial pivot-slip request.
    };

    /**
     * @brief Configuration for the stuck-code-bias detector + reset path.
     *
     * The sat-bias estimator can fall into a closed loop where the
     * code residual on one (satellite, signal) row keeps tripping
     * the outlier gate: the bias state has over-converged around a
     * value that has drifted from the truth, every new innovation
     * shows up as a large residual, the gate excludes the row, and
     * the bias state never gets the chance to update.  Either or
     * both of two signals fire the reset:
     *  - @c min_streak consecutive outlier-rejection epochs on the
     *    same (sat, signal): the "already-stuck" case, where the
     *    bias is wrong enough that nothing ever survives the gate.
     *  - EWMA |mean| of post-fit residuals exceeding @c bias_floor_m
     *    on a warmed-up row: the slow-drift case, where the row
     *    still survives the gate but its converged bias has drifted.
     *
     * On trigger the corresponding sat-bias state is re-seeded
     * (value snapped by the EWMA mean if available; variance
     * inflated back to @c initial_std.sat_bias²) via
     * @c StateManager::resetSatBiasState.  The tracker's history for
     * that row is also cleared so the next handful of epochs
     * re-establish the baseline against the fresh state.
     *
     * All settings live under
     * @c estimation.stuck_code_bias.{enabled,min_streak,bias_floor_m}.
     */
    struct StuckCodeBiasConfig {
        bool        enabled       = true; ///< Master toggle.  Default on: cheap to evaluate, and it guards against a known failure mode.
        std::size_t min_streak    = 5;    ///< Consecutive-rejection epochs that trigger a reset.  0 disables the streak branch.
        double      bias_floor_m  = 3.0;  ///< EWMA |mean| (m) above which a warmed-up row's bias is considered drifted.  0 disables the drift branch.
    };

    /**
     * @brief Configuration for sat-wide state re-inflation after a
     *        cycle-slip / LLI ambiguity reset.
     *
     * In PPP-RTK uncombined mode the per-sat iono state and the
     * per-(sat, signal) sat-bias states can co-converge to a joint
     * partition that absorbs slant iono in a non-unique way: the
     * iono state holds I_true minus some leakage δ/α, and the
     * sat-bias state holds b_true plus δ.  Phase ambiguities anchor
     * the partition while they are alive.  When a sat-wide cycle slip
     * or LLI lock loss resets every phase ambiguity for that
     * satellite, the new ambiguities re-seed against whatever the
     * current iono/sat-bias states hold, which fixes the (possibly
     * wrong) pre-reset partition for the rest of the arc.  The
     * residual on the signals not anchored by phase (typically L5 in
     * a triple-frequency setup) then carries the elevation-dependent
     * component that cannot be modelled, for hundreds of epochs.
     *
     * On a sat-wide ambiguity reset the iono state's diagonal is
     * re-inflated to @c iono_std_m² and every sat-bias state for
     * that satellite has its diagonal re-inflated to
     * @c sat_bias_std_m².  The values are preserved (slant iono and
     * hardware delays do not change because the receiver lost phase
     * lock); only the cross-state covariance is removed, so the
     * filter can re-partition cleanly over the next several epochs
     * of measurements.  Pivots are skipped at the StateManager layer
     * (the diag==0 guard detects their frozen rows, of variance 0).
     *
     * All settings live under
     * @c estimation.slip_state_reinflation.{enabled,iono_std_m,sat_bias_std_m}.
     */
    struct SlipStateReinflationConfig {
        bool   enabled        = true; ///< Master toggle.  Default on: the partition failure mode is structural to uncombined PPP-RTK with sat-bias estimation.
        double iono_std_m     = 5.0;  ///< Re-inflated iono diagonal std (m).  0 or negative disables the iono branch (StateManager falls back to initial_std.ionosphere).
        double sat_bias_std_m = 5.0;  ///< Re-inflated sat-bias diagonal std (m).  0 or negative disables the sat-bias branch (StateManager falls back to initial_std.sat_bias).
    };

    /**
     * @brief Real-time startup gate: defer estimation until the SSR correction
     *        stream is ready, so the filter seeds code+phase together instead of
     *        cold-starting code-only on metre-grade broadcast clocks.
     *
     * Cold-starting before SSR is in place is harmful: the filter converges
     * position / receiver clock / per-sat iono / sat biases against metre-level
     * broadcast clocks, and then SSR moves each satellite from broadcast grade to
     * cm grade at a different epoch, turning phase on mid-arc and seeding a fresh
     * ambiguity against an already contaminated (iono, bias) partition.  Waiting
     * until corrections are ready avoids the wasted code-only convergence and the
     * staggered partition-fixing transitions.
     *
     * Readiness criterion (real-time only): at least @c min_satellites satellites
     * are broadcast+SSR (cm-grade clock, phase retained; not
     * @c PppObservation::broadcast_only).  By default that quorum is sufficient, and
     * stragglers still on a broadcast-only clock join later as their SSR arrives: a
     * late satellite joining an already converged RTK filter is benign (its fresh
     * ambiguity initialises against a converged state; the harm the gate prevents is
     * the global code-only cold start, not individual late joiners).
     * @c require_all_above_mask instead blocks until every modeled above-mask
     * satellite is broadcast+SSR (no straggler transitions at all, but one lagging
     * satellite delays the start).  Until satisfied, the engine accumulates nav/SSR,
     * keeps refreshing the a-priori, and runs no predict/update.  No-op in
     * post-processing (all products are present at once, so @c computeModels never
     * yields broadcast_only).
     *
     * Config: @c estimation.defer_until_corrections_ready.{enabled,min_satellites,require_all_above_mask,timeout_s}.
     */
    struct CorrectionsReadyGateConfig {
        bool   enabled        = false; ///< Master toggle.  Default off: keeps the incremental cold start for existing configs.
        int    min_satellites = 5;     ///< Global quorum / solvable floor: start once at least this many sats (across all constellations) are cm-grade (broadcast+SSR).
        int    min_satellites_per_system = 4; ///< Per-constellation quorum: each active constellation with >=2 above-mask sats must have at least min(this, its above-mask count) cm-grade before start.  Guarantees multi-constellation phase geometry at start (prevents the GPS-only-phase cold start that drives the ZWD/height degeneracy).  <=0 disables the per-system check (flat global floor only).
        bool   require_all_above_mask = false; ///< If true, also require every above-mask sat to be broadcast+SSR (no stragglers).  Default false = quorum (start at the floors; late sats join as SSR arrives).
        bool   drop_broadcast_grade = false; ///< If true, drop broadcast-grade (broadcast_only) sats from the solution entirely each epoch (not only their phase) once estimation runs, so that metre-grade code never enters a precise SSR PPP-RTK solution and a broadcast-grade sat can never become a BSSD pivot.  Default false = keep broadcast-grade code (broadcast-only float).
        double timeout_s      = 0.0;   ///< If > 0, start in degraded mode after this many seconds without readiness.  0 = wait indefinitely.
    };

    /**
     * @brief Soft a-priori constraint on the zenith wet delay (ZWD) state.
     *
     * Under BSSD the only receiver-side common-mode states are position + ZWD,
     * and the [up, ZWD] subspace is near-collinear (both enter the single-
     * differenced range via monotone elevation functions).  With no anchor, a
     * common-mode start error runs equal-and-opposite into that near-null
     * direction (ZWD and height to ~1000 m) until satellite geometry
     * re-conditions it.  A recurring soft pseudo-observation pulls ZWD toward a
     * climatological value and shrinks the [up, ZWD] covariance correlation each
     * epoch: the covariance-consistent form of a clamp that keeps ZWD from running
     * away (a value-only clamp would fight the filter and never recover the
     * height).  At a loose @c sigma_m it costs the converged solution nothing (the
     * cm-level geometric ZWD signal overrides the prior once geometry is good).
     *
     * Config: @c estimation.zwd_constraint.{enabled,apriori_m,sigma_m}.
     */
    struct ZwdConstraintConfig {
        bool   enabled   = false; ///< Master toggle.  Default off; set true for real-time BSSD PPP-RTK.
        double apriori_m = 0.10;  ///< Climatological ZWD prior mean (m).  ~0.1 m is a temperate-latitude default.
        double sigma_m   = 0.30;  ///< Prior 1-sigma (m).  Loose enough not to bias the converged cm-level ZWD; tight enough to bound the null-space runaway.  Tighten toward ~0.1 m for a harder anchor.
    };

    /**
     * @brief Reference level the MW detector measures slip deviations against.
     *
     * The MW slip test is |mw[k] − reference| > kσ·spread.  The choice of
     * reference determines what "deviation" means and which spread estimate
     * is statistically consistent with it:
     *
     *  - @c HatchMean : the legacy behaviour.  The reference is the slow Hatch
     *    (recursive) mean (α = 1/100 at maturity, ~100-epoch memory), and the
     *    spread is the MAD of first time-differences.  Under a smooth MW trend of
     *    slope s per epoch the lag offset settles at ≈ 99·s while the TD1 MAD
     *    stays at the noise floor; the two statistics are mismatched, so mild
     *    drifts (≲ 1 mm/epoch) produce persistent false slips on mature arcs, and
     *    steeper drifts (~7–9 mm/epoch) can even pass the repair fractional gate
     *    and publish a confident wrong integer.
     *
     *  - @c LocalMedian : the reference is the median of a short causal window of
     *    recent accepted MW values (length @c mw_local_window), and the spread is
     *    the MAD of the same window (×√2, so the configured
     *    @c mw_sigma_multiplier keeps its legacy TD1-equivalent scale).
     *    Deviation and spread measure the same quantity, so a trend lifts both and
     *    cancels to first order, while a genuine step still produces a spike in the
     *    deviation.  Causal: no future data, and the current epoch is excluded from
     *    its own reference.  Remaining weakness: a smooth quadratic signal
     *    (curvature) moves the level away from the window median faster than the
     *    window forgets, leaking into the deviation as a soft ramp.
     *
     *  - @c TimeDifference : no level reference at all; the deviation is the
     *    time-difference of the MW series (order selected by @c mw_td_order),
     *    gated by the MAD of the same time-difference history.  Memoryless, hence
     *    immune to trends and curvature: a linear drift contributes a near-constant
     *    offset (first order) or exactly zero (second order) that the matching MAD
     *    absorbs, while a slip still produces a spike of dN·λ_WL for one epoch.
     *    The cost is noise amplification (σ_TD1 = √2·σ_MW, σ_TD2 = √6·σ_MW), so
     *    smaller real slips sit closer to the gate.  Second order additionally
     *    echoes a real slip with opposite sign one epoch later; the echo is
     *    contained by the erase-on-slip arc restart (unlocked arcs) or absorbed
     *    (locked arcs).
     *
     * In every mode the Hatch mean and the WL integer/lock machinery are
     * unaffected by this selection.
     *
     * Configured via @c estimation.cycle_slip.mw_detect_reference
     * ("hatch_mean" | "local_median" | "time_difference").
     */
    enum class MwDetectReference {
        HatchMean,      ///< Legacy: deviation from the slow Hatch mean, TD1-MAD spread.
        LocalMedian,    ///< Deviation from a short causal window median, window-MAD spread.
        TimeDifference  ///< Deviation is the MW time-difference (order per MwTdOrder), TD-MAD spread.
    };

    /**
     * @brief Differencing order for @c MwDetectReference::TimeDifference.
     *
     *  - @c First : dev = mw[k] − mw[k−1].  A linear MW trend of slope s per epoch
     *    appears as a constant ≈ s (millimetres, far below the √2-amplified noise),
     *    a quadratic as a slow ramp that the matching TD1 MAD tracks.  The default
     *    and the recommended starting point.
     *  - @c Second : dev = mw[k] − 2·mw[k−1] + mw[k−2].  Exactly zero for any
     *    linear trend and a small constant for a quadratic, at the cost of a
     *    further √3 noise amplification over first order and a sign-flipped echo of
     *    every real slip one epoch later.  Intended for data where curvature
     *    defeats the first-order statistic.
     *
     * Configured via @c estimation.cycle_slip.mw_td_order
     * ("first" | "second").
     */
    enum class MwTdOrder {
        First,   ///< mw[k] − mw[k−1] (default).
        Second   ///< mw[k] − 2·mw[k−1] + mw[k−2].
    };

    /**
     * @brief Which navigation aiding sources participate in the estimator.
     *
     * Selection tokens consumed by @c AidingSourceRegistry::createEnabled to
     * compose the @c AidingSourceManager source set, the navigation-aiding
     * analogue of @c CycleSlipConfig / @c SlipDetectorRegistry.  Each flag maps to
     * an @c AidingSourceKind; the IMU is the primary (built first).  For
     * backward compatibility, @c imu defaults to the existing @c imu.enabled
     * (@c enableImu()) when @c estimation.aiding.imu is not set explicitly.
     * @c vision is staged (its .cpp is excluded from the build; the registry
     * warns and skips it if selected).
     *
     * @see docs/record/aiding_source_abstraction_design.md
     */
    struct AidingConfig {
        bool imu    = false;  ///< IMU INS error-state aiding (primary; default = enableImu()).
        bool zupt   = false;  ///< Zero-velocity update pseudo-measurement.
        bool nhc    = false;  ///< Non-holonomic constraint (lateral/vertical body velocity ~ 0).
        bool wheel  = false;  ///< Wheel/odometer speed.
        bool baro   = false;  ///< Barometric height.
        bool vision = false;  ///< Visual odometry / landmarks (staged; the registry skips it with a warning).

        /// ZUPT pseudo-measurement std (m/s) per velocity axis: the assumed
        /// uncertainty of the "velocity == 0 while stationary" constraint.
        /// Smaller => stronger pull to zero.  Via estimation.aiding.zupt_sigma_mps.
        double zupt_sigma_mps = 0.05;
    };

    /**
     * @brief Selects which cycle-slip detectors run.
     *
     * Drives the config-driven composition of the @c CycleSlipManager detector
     * set via @c SlipDetectorRegistry::createEnabled.  The Melbourne-Wübbena
     * wide-lane detector is the primary detector and the source of the WL
     * integers consumed by ambiguity resolution and the BSSD pivot machinery,
     * so @c mw defaults on; the auxiliary detectors default off (the original
     * MW-only behaviour) and are opted in per kind.  Kinds whose
     * implementation is still staged (geometry-free @c gf, ionosphere-free
     * phase @c ifp) are accepted for forward compatibility, but the registry
     * skips them with a warning until their .cpp is compiled in.
     *
     * All detector-selection settings live under
     * @c estimation.cycle_slip.{mw,graphic,ewl,gf,if}.
     *
     * @c turbo_edit is not a detector kind but a coordination mode: when set
     * (and the MW detector is enabled), the @c CycleSlipManager / @c RealTimeEngine
     * pair the MW wide-lane integer @f$\Delta N_{WL}=\Delta N_1-\Delta N_2@f$
     * with the geometry-free phase jump
     * @f$\Delta\Phi_{GF}=\lambda_1\Delta N_1-\lambda_2\Delta N_2@f$ to solve for
     * the per-signal integer slips @f$(\Delta N_1,\Delta N_2)@f$ (Blewitt
     * TurboEdit).  This turns a dual-frequency slip into a targeted,
     * covariance-preserving per-signal repair, which MW alone cannot do (one
     * equation, two unknowns), and covers MW's @f$\Delta N_1=\Delta N_2@f$ blind
     * spot.  It adapts to the data rate: at high rate (≤1 s) the GF jump is
     * essentially iono-free and the full repair machinery engages; at coarser
     * rates (e.g. 30 s RINEX) the uncancelled ionospheric residual inflates the
     * measured GF noise, and every GF-backed decision is gated on that noise
     * against the integer lattice it must discriminate
     * (@c turbo_edit_split_max_sigma).  Large MW-detected slips still split and
     * repair under a quiet ionosphere, and flagged satellites fall back to the
     * conservative reset as activity rises.  A per-epoch cross-satellite IVI gate
     * also suppresses repair when the ionosphere is disturbed, regardless of
     * rate.  See the "Rate adaptivity" note in the @c TurboEditResolver header.
     */
    struct CycleSlipConfig {
        bool mw         = true;   ///< Melbourne-Wübbena wide-lane detector (primary; default on).
        bool graphic    = false;  ///< GRAPHIC code+phase per-signal detector.
        bool ewl        = false;  ///< Extra-wide-lane MW detector (3+ frequency satellites).
        bool gf         = false;  ///< Geometry-free detector (staged; the registry skips it with a warning if set).
        bool ifp        = false;  ///< Ionosphere-free phase detector (staged; the registry skips it with a warning if set).
        bool turbo_edit = false;  ///< MW+GF joint per-signal slip repair (TurboEdit); rate-adaptive. See struct doc.
        /// MW-only code-domain veto (effective only with @c turbo_edit): an MW flag
        /// whose geometry-free phase is affirmatively stable (|TD2| within the arc's
        /// own MAD noise, with the zero gate sharp enough to discriminate the slip
        /// lattice, under quiet iono, a mature arc and no LLI) is classified as a
        /// code-domain artifact (multipath, NLOS, DLL stress), and the mandated phase
        /// ambiguity reset is skipped: no integer pair of plausible size is
        /// consistent with a flat GF, and the KF phase-innovation (residual) gate
        /// backstops the remaining null-line-pair risk.  See the "code-domain veto"
        /// note in the TurboEditResolver header.  Via
        /// @c estimation.cycle_slip.turbo_edit_mw_only_veto.
        bool turbo_edit_mw_only_veto = true;
        /// The three-carrier slip test at the user (@c estimation.cycle_slip.three_carrier_m; card L5T2,
        /// src/core/realtime/RealTimeEngineThreeCarrier.cpp).  0 (the default): off, byte-identical.  m > 0: on GPS
        /// satellites with phase on bands 1, 2 and 5, the epoch step of IF(L1,L2) - IF(L1,L5) is tested at alpha
        /// 1e-3 against the receiver's other three-band satellites, in the satellite's own variance over its last m
        /// unflagged values and before that in the receiver's cross-section; a lone D flag holds the satellite's
        /// phase rows one epoch and the next
        /// epoch decides (a spike resets nothing, a step or no next epoch resets L1, L2 and L5: the user has no
        /// ionosphere-free L1/L2 detector to clear the pair); loss of lock on L1 or L2 resets L5 too.  In [0, 1000].
        int three_carrier_m = 0;
        /// The user's three-carrier code-outlier wave-off (@c estimation.cycle_slip.three_carrier_code_outlier;
        /// card L5T2), default off: an MW mandate on a three-band satellite whose phase test ran and stayed quiet
        /// skips its phase reset.  Off, the part of the test that adds detection (D, the hold, the step) is
        /// measured alone; the wave-off removes the only user detector of L1/L2 slips with a small D ((1,0,0)
        /// 54 mm, (7,1,0) 2 mm), which IF-TD covers at the network and nothing covers at the user.  Read only with
        /// @ref three_carrier_m.
        bool three_carrier_code_outlier = false;
        /// The two-carrier geometry-free jump test at the user (@c estimation.cycle_slip.gf_jump_m; card GFU,
        /// src/core/realtime/RealTimeEngineGfJump.cpp): the network's hybrid jump test (network/slip/GfArcJump.hpp,
        /// card GFI2) at one receiver on GPS L1/L2.  0 (the default): off, byte-identical.  m > 0: each satellite's
        /// 30 s geometry-free step against its last clean step and its one-epoch Melbourne-Wubbena step are tested
        /// jointly against the integer slips at alpha 1e-3, each term in the satellite's own variance over its last
        /// m unflagged values (Student t, m degrees of freedom) and, before that, in the receiver's small
        /// cross-section (the GF term in the unit of the thin-shell slant factor, the MW term in the unit of the user's
        /// stochastic-model sigma of one MW value at the satellite's elevation, so that satellites and epochs are
        /// compared in one unit); a flag (where a slip explains the step better than no slip) resets the satellite's L1 and
        /// L2 ambiguities (reset, not repair: the step cannot say which carrier slipped).  In [0, 1000].
        int gf_jump_m = 0;
        /// The geometry-free jump test asks the satellite's other phases first (@c estimation.cycle_slip.gf_jump_witness;
        /// slip/GfJumpWitness.hpp).  False (the default): off, byte-identical.  True: where L2W against L2C, the three
        /// carriers L1C, L2C and L5 and, if the receiver gives it, L1W against L1C show that nothing broke, neither in the
        /// flagged step nor in the one it is compared with, a flag resets nothing; the satellite is looked at once more at
        /// the next epoch.  Read only with @ref gf_jump_m.
        bool gf_jump_witness = false;
        /// The step test on GPS L2W against L2C at the user (@c estimation.cycle_slip.pair_step_cyc, cycles;
        /// slip/PairStepDetector.hpp).  0 (the default): off, byte-identical.  Over 0: when L2W less L2C (L2S, L2L or
        /// L2X) of a satellite steps by that much or more from one epoch to the next, one of the two phases broke,
        /// and the satellite's L1C and L2W ambiguities are reset (reset, not repair).  No code, model or ionosphere
        /// enters, so it sees a half or a whole cycle where the ionosphere is too rough for the other tests.  In
        /// [0, 100].
        double pair_step_cyc = 0.0;
        /// Gap-spanning GF bridge (effective only with @c turbo_edit): when a GF
        /// arc's chain breaks for at most this many seconds (per-signal dropout or
        /// full receiver gap), the pre-gap GF level is stashed, and the across-gap
        /// GF jump, drift-corrected by the arc's own EWMA GF rate, serves as the
        /// joint-solve evidence at the first post-gap epochs, instead of the
        /// resolver having no evidence until three consecutive epochs rebuild a
        /// TD2.  A λ-quantized jump attributes the re-lock slip per signal
        /// (continuous signal → integer repair; dropped signal → its ambiguity was
        /// pruned and re-seeded on return, so the slip is moot and the mandate is
        /// suppressed); a flat jump classifies the MW flag as a code artifact
        /// (re-acquisition DLL transient).  Bounded by ionospheric coherence:
        /// beyond ~15 s even quiet-iono drift approaches the integer-pair spacing.
        /// 0 disables the bridge (post-gap MW flags are then not adjudicated and
        /// lead to a reset).  Via @c estimation.cycle_slip.turbo_edit_max_gap_s.
        double turbo_edit_max_gap_s = 15.0;
        /// Soft-LLI bridge (effective only with @c turbo_edit and a non-zero
        /// @c turbo_edit_max_gap_s, high rate only): when a receiver-declared loss
        /// of lock (LLI) on an AR-capable dual-frequency satellite would otherwise
        /// trigger an immediate full ambiguity reset, the satellite's phase
        /// ambiguities are held across the (short) LLI gap instead: the GF arc is
        /// kept, the pre-gap values are snapshotted, the held phase measurements are
        /// excluded from the KF update across the MW one-epoch confirmation delay,
        /// and the gap bridge applies a covariance-preserving integer repair at gap
        /// return (@c snapshot + dN·λ) rather than discarding the converged
        /// ambiguity precision and AR continuity.  This assumes that the carrier loop
        /// held phase coherence across the LLI; if it instead re-acquired (arbitrary
        /// integer), the KF phase-innovation gate resets the wrong held repair one
        /// epoch late, the same cost as the re-acquisition reset path.  Beyond
        /// @c turbo_edit_max_gap_s the full reset applies.  Default off (baseline
        /// unchanged).  Via @c estimation.cycle_slip.turbo_edit_bridge_lli.  See
        /// docs/record/turbo_edit_lli_bridge_design.md.
        bool turbo_edit_bridge_lli = false;
        /// @c estimation.cycle_slip.lli_slip_mask: which bits of a phase observation's loss-of-lock indicator the
        /// Melbourne-Wubbena slip detector reads as a loss of lock.  3 (default since 2026-12-05): bit 0 (lock
        /// lost) and bit 1 (half-cycle ambiguity) only.  7 (the detector as first built, the default before
        /// 2026-12-05): any bit.  Bit 2 is not a loss of lock in either RINEX version: RINEX 2.11 defines it as
        /// "operating under anti-spoofing" and RINEX 3 as BOC tracking of an MBOC-modulated signal (Galileo).  A
        /// receiver that raises it at every epoch (a Leica GR50 on E1) has every such ambiguity reset at every
        /// epoch under 7, and its between-satellite reference changes at every epoch with it.  No decoder of this
        /// code sets bit 2 (RTCM MSM, SBF and the lock-time derivations set bits 0 and 1 only); RINEX passes the
        /// file's digit through.  The network's slip scan reads bits 0 and 1 of it (network/slip/LossOfLock.hpp).
        int lli_slip_mask = 3;
        /// @c estimation.cycle_slip.lli_taken_signals_only: a loss-of-lock bit counts only on a phase the user takes.
        /// Without it the Melbourne-Wubbena detector resets every phase ambiguity of a satellite when any phase in
        /// the observation file carries a bit of @c lli_slip_mask, a signal the filter never sees among them
        /// (Galileo E6 at a user of E1 and E5a).  With it a phase is taken when the filter has observed it on that
        /// satellite at some epoch so far, this one included, or when one of the epoch's wide-lane pairs uses it; a
        /// bit on any other phase is passed over, logged and counted (run-end line).  A phase stays taken once it
        /// has been: a bit raised while it is left out for some epochs still resets the ambiguity the filter keeps
        /// for it.  Read by the user's detectors only (@c MwSlipDetector::applyUserLockLossScope); the network has a
        /// key of its own (@c network.cycle_slip.lli_modelled_signals_only).  False (default): byte-identical.
        bool lli_taken_signals_only = false;
        /// @c estimation.cycle_slip.lli_one_band_reset: a loss-of-lock bit counts at an epoch without a wide-lane pair
        /// too.  The Melbourne-Wubbena detector needs two bands with code and phase; at an epoch where a satellite has
        /// one, it leaves the satellite before it reads the bits, and the ambiguity goes on across the break: with one
        /// band the slant ionosphere takes up the slip.  With the key, a bit of @c lli_slip_mask on a phase the filter
        /// observes at that epoch resets the ambiguity of every phase it observes on the satellite, as at an epoch with
        /// a pair (a reset, never a repair); each event is logged and counted (run-end line).  A bit on a phase not
        /// observed at that epoch resets nothing: the filter drops that ambiguity there and starts a new one when the
        /// phase returns.  Read by the user's detectors only (@c MwSlipDetector::applyUserLockLossScope); the network
        /// refloats each flagged signal at any number of bands.  False (default): byte-identical.
        bool lli_one_band_reset = false;
        /// @c estimation.cycle_slip.windup_restart_refloat: the user's response to a restart of the phase wind-up
        /// accumulator (realtime/WindUpRestartResponse.hpp).  In accumulated mode a satellite unseen for more than
        /// @c estimation.phase_windup_max_gap_s restarts its wind-up from the raw angle: the modelled wind-up steps by
        /// whole cycles on every band while the phase is continuous (no loss-of-lock bit, no slip test).  With the key
        /// every ambiguity of a restarted satellite is reset, and a restart of a reference satellite of the
        /// between-satellite differences resets its system; one line per restart with the satellite named, and a
        /// run-end line.  Armed without the key wherever the waiting queue runs (@c network.closed_loop.epoch_wait_s
        /// above 0), where a skip longer than the horizon is a restart.  Inert in fractional mode.  The network's
        /// response to the same restart is @c network.cycle_slip.windup_restart_refloat.  False (default):
        /// byte-identical.
        bool windup_restart_refloat = false;
        /// WL-settle deferral cap (s) for the gap-bridge joint solve (effective only
        /// with @c turbo_edit, @c turbo_edit_bridge_lli and a non-zero
        /// @c turbo_edit_max_gap_s): when the across-gap GF jump is solid but the MW
        /// wide-lane evidence is float-only and ambiguous (two or more integer
        /// candidates fit the GF lattice; candidates k and k±2 differ by a null-line
        /// pair only a few mm apart in GF), the adjudication is deferred instead of
        /// guessed.  The soft-LLI holds stay in place (measurements excluded, states
        /// protected from pruning), the pre-gap GF level stays stashed, and in each
        /// subsequent epoch the post-restart MW arc's Hatch mean re-estimates the
        /// across-gap WL step with √n-averaged code noise (the instantaneous float at
        /// re-acquisition is NL-code-biased by up to several cycles).  The joint
        /// solve re-runs once that estimate can be rounded with confidence (the
        /// WL-lock criterion: |frac| + 3·σ_mean < 0.5 cycles, n ≥ 10); at this cap
        /// with no settle, or if the post-gap GF chain flags a new event, the
        /// satellite falls back to the conservative reset.  0 disables deferral (an
        /// ambiguous bridged solve resets immediately).  Via
        /// @c estimation.cycle_slip.turbo_edit_wl_settle_max_s.
        double turbo_edit_wl_settle_max_s = 45.0;
        /// Split-capability gate (effective only with @c turbo_edit): the maximum 1σ
        /// uncertainty, in cycles, of the float per-signal integer that the
        /// TurboEdit joint solve rounds (σ_TD2 / |λ1−λ2|).  This parameter makes the
        /// resolver rate-adaptive: the per-signal split (and the bridged across-gap
        /// attribution) emits integers only when the arc's measured GF noise
        /// satisfies σ_TD2 ≤ this × |λ1−λ2|.  At the 0.2 default a 3.5σ GF error
        /// still lands inside the rounding well of the true integer (the
        /// wrong-integer acceptance distance is 1 − frac_max = 0.7 cycles).
        /// Millimetric 1 s phase noise passes trivially (high-rate behaviour
        /// unchanged); at 30 s the uncancelled iono residual passes only while the
        /// ionosphere is quiet, and MW-flagged satellites otherwise fall back to the
        /// conservative reset.  Raising this admits repairs from noisier GF evidence
        /// (more repairs, more wrong-integer risk); lowering it moves toward
        /// reset-always.  Via @c estimation.cycle_slip.turbo_edit_split_max_sigma.
        double turbo_edit_split_max_sigma = 0.2;

        // --- Per-detector MAD threshold scale factors (kσ gate multipliers) ---
        // Each adaptive slip threshold is `multiplier × max(σ_MAD, floor)`,
        // where σ_MAD is the robust (MAD×1.4826) noise estimate.  Raising the
        // multiplier widens the gate (fewer detections, fewer false resets, but
        // smaller real slips can slip through); lowering it tightens detection.
        // The defaults equal the former hard-coded values; each must be > 0.
        // Configured via @c estimation.cycle_slip.<name>_sigma_multiplier.
        double mw_sigma_multiplier         = 8.0;  ///< MW (Melbourne-Wübbena) wide-lane gate.
        double turbo_edit_sigma_multiplier = 6.0;  ///< TurboEdit GF-only (MW blind-spot) gate.
        double graphic_sigma_multiplier    = 6.0;  ///< GRAPHIC code+phase gate.
        double ewl_sigma_multiplier        = 5.0;  ///< Extra-wide-lane gate.

        /// Statistic the GRAPHIC detector tests (effective only with @c graphic).
        /// False (default): |dG|, the between-epoch GRAPHIC difference, which holds
        /// the range rate times the epoch spacing, so for a moving satellite it
        /// exceeds the threshold at the first epoch the window gives one (arc epoch 6)
        /// and the arc is reset there.  True: the change of dG from one epoch to the
        /// next minus its median over the arc's recent window, which a constant range
        /// rate does not move; the first possible detection is one epoch later.  The
        /// GRAPHIC trace gains a trailing @c resid_m column.  Via
        /// @c estimation.cycle_slip.graphic_trend_centred.
        bool graphic_trend_centred = false;

        // --- MW detection-reference selection (see MwDetectReference doc) ---
        /// Reference the MW slip deviation is measured against.
        /// "hatch_mean" (legacy) | "local_median" (trend-immune level test) |
        /// "time_difference" (jump test immune to trend and curvature).  Via
        /// @c estimation.cycle_slip.mw_detect_reference.
        MwDetectReference mw_detect_reference = MwDetectReference::HatchMean;
        /// Differencing order for the "time_difference" reference:
        /// "first" (default) | "second".  Ignored in the other modes.  Via
        /// @c estimation.cycle_slip.mw_td_order.
        MwTdOrder mw_td_order = MwTdOrder::First;
        /// A flagged MW sample whose own slip estimate rounds to zero cycles of its lane (|dev| below half the lane's
        /// wavelength: nearer "no slip" than "one lane cycle") is a code outlier, not a slip: no phase reset, no arc
        /// restart, and the sample stays out of the arc's mean and scale.  The k-sigma threshold stays the outlier
        /// test.  Via @c estimation.cycle_slip.mw_zero_slip_is_outlier.  Off (default): byte-identical.
        bool mw_zero_slip_is_outlier = false;
        /// Length (epochs) of the causal local-median window used when
        /// @c mw_detect_reference is @c LocalMedian.  Must be ≥ 15 (the
        /// detector's MAD-maturity floor, MwSlipDetector::kMinEpochsForAdaptive)
        /// and ≤ 64 (the fixed per-arc ring capacity); the loader clamps with
        /// a warning.  Via @c estimation.cycle_slip.mw_local_window.
        int mw_local_window = 20;
    };

    /**
     * @brief Configuration for GIM-based ionosphere weighting (PPP-RTK).
     *
     * When enabled, an external IONEX global ionosphere map is applied
     * each epoch as a soft pseudo-observation on the per-satellite slant
     * ionosphere states.  A large per-constellation common-mode variance
     * leaves the absolute ionospheric level unconstrained (it carries an
     * un-modellable receiver datum bias), so only the trustworthy
     * between-satellite structure of the GIM is imposed.
     *
     * JSON: estimation.ionosphere_weighting.{enable,common_mode_sigma_m,
     * std_scale,floor_m,elevation_cutoff_deg}.
     */
    struct IonosphereWeightingConfig {
        bool   enabled = false;             ///< Master toggle.  Default off; opt in via JSON.
        double common_mode_sigma_m = 50.0;  ///< Per-constellation common-mode std (m); large => absolute level free.
        double std_scale = 1.0;             ///< Scale on the GIM RMS-derived per-row pseudo-obs std.
        double floor_m = 0.05;              ///< Lower floor on the per-row pseudo-obs std (m).
        double elevation_cutoff_deg = 10.0; ///< Satellites below this elevation are not GIM-constrained.
    };

    /**
     * @brief Co-estimated global single-layer SH-VTEC ionosphere (network producer).
     *
     * When @c network.estimate_iono_sh is on, the PPP-RTK network producer
     * co-estimates its own global ionosphere, a sun-fixed spherical-harmonic VTEC
     * field, jointly with the satellite code biases (W6 OSB), so it does not import
     * an external GIM (`.INX`).  The SH coefficients are shared columns in
     * @ref NetworkEstimator (SharedParamKind::VtecSh); the per-(rx,sat) slant-iono
     * states are kept, and the field is an informative (Kaula-regularized) prior on
     * their between-satellite structure, reusing the GIM weighting's common-mode-
     * free R unchanged (so the receiver-DCB ↔ iono level stays free).
     *
     * JSON: estimation.global_vtec_sh.{enable, max_degree, layer_height_km,
     * kaula_scale_tecu, q_per_degree, mean_vtec_prior_tecu, mean_vtec_prior_sigma_tecu,
     * representation_sigma_tecu, sun_fixed, trace}.
     */
    struct GlobalVtecShConfig {
        bool   enabled = false;                ///< Master toggle (set by network.estimate_iono_sh).
        int    max_degree = 4;                 ///< Triangular truncation degree N → (N+1)² coeffs.
        double layer_height_km = 450.0;        ///< Single-layer shell height H (km).
        double earth_radius_km = 6371.0;       ///< Shell base radius R_e (km).
        double kaula_scale_tecu = 10.0;        ///< Kaula prior scale: σ_n = kaula_scale/n (TECU) for n≥1.
        double q_per_degree = 1.0e-2;          ///< Per-degree random-walk q (TECU²/s), scaled by 1/n² for n≥1.
        double mean_vtec_prior_tecu = 15.0;    ///< a₀₀ climatology mean (TECU); the value is data-determined and only loosely anchored.
        double mean_vtec_prior_sigma_tecu = 30.0;  ///< a₀₀ prior σ (TECU), deliberately loose (climatology, not an IONEX value).
        double representation_sigma_tecu = 5.0;    ///< Per-LOS single-layer representativeness σ (VTEC TECU), mapped to slant.  The field is an informative prior on the slant states, not a tight constraint: a tight value aliases small-scale TEC that the field cannot represent into very large low-degree coefficients at global scale.
        bool   sun_fixed = true;               ///< Expand the field in sun-fixed longitude (λ_ipp − λ_mean_sun).
        bool   trace = false;                  ///< Write the per-epoch SH coefficient trace (network_vtec_sh.csv) + the per-epoch health trace (network_vtec_sh_health.csv, T1a).
        double a00_warn_low_tecu  = 2.0;       ///< Physical-band lower bound on the estimated mean VTEC a₀₀ (TECU).  a₀₀ below this fires a per-epoch divergence warning (T1a health probe); the field co-estimation can drive a₀₀ to unphysical values (e.g. −91 TECU) when the SH surface cannot represent the GF code-bias lump structure.
        double a00_warn_high_tecu = 150.0;     ///< Physical-band upper bound on a₀₀ (TECU); above this the divergence warning fires.  Set low ≥ high to silence the warning.
        // ---- Optional second thin shell, dual-layer field (Iono-2 mechanism A) ----
        // 0 = off (single legacy layer, byte-identical).  When > 0, a second SH
        // coefficient set at layer2_height_km joins the shared border, and the pin row
        // sums both layers: ι = Σ_l M_l(el)·tecu·SH_l(IPP_l)·c_l.  The two mapping
        // profiles (450 against 1300 km: 2.55 against 1.74 at el = 10°) plus the IPP
        // displacement give the field an elevation-dependent per-LOS structure that a
        // single shell cannot represent.  The a00 split between the layers is
        // quasi-null from ground-only geometry, so layer 2 carries a tight
        // climatology anchor (mean ± sigma below) while the total mean VTEC stays
        // data-determined through layer 1's loose 15 ± 30; the a00 physical-band
        // warning monitors the layer sum.  Keys: layer 1 keeps "SH|n|m|C"; layer 2
        // uses "SH2|n|m|C".
        int    layer2_max_degree = 0;          ///< Second-shell truncation degree N₂ (0 = off: single layer).
        double layer2_height_km = 1300.0;      ///< Second-shell height H₂ (km), plasmasphere-side.
        double layer2_kaula_scale_tecu = 3.0;  ///< Layer-2 Kaula scale (smoother, smaller upper field).
        double layer2_q_per_degree = 1.0e-2;   ///< Layer-2 per-degree RW q (TECU²/s), 1/n² scaled for n≥1.
        double layer2_mean_vtec_prior_tecu = 3.0;       ///< Layer-2 a₀₀ climatology mean (TECU).
        double layer2_mean_vtec_prior_sigma_tecu = 5.0; ///< Layer-2 a₀₀ prior σ (TECU), deliberately tight (split constraint).
        int    row_decimation_epochs = 0;      ///< Temporal treatment of the quasi-static SH pseudo-obs constraint (T1b; 0/1 = off = the original behaviour).  The sun-fixed field is quasi-static, so re-applying the SH↔slant rows as independent white observations every epoch is a data-incest channel (it collapses the formal σ without new information).  Mechanism: the rows are still applied every epoch (so the satellite-code-bias observability they provide is preserved and no epoch is withheld; pure row-skipping instead makes the observability gate withhold every skipped epoch), but their variance is inflated by N (σ × √N), so each epoch's white row carries only 1/N of the information, matching the information rate of one full look per N epochs.
        double rep_error_tau_s = 0.0;          ///< Correlated per-(station,sat) SH representativeness-error deviation (T5/Iono-2, v2 exact harvest).  0 = off, byte-identical.  When > 0, the SH↔slant pin row `ι − SH·c = 0 + ε(white)` becomes `ι − SH·c = d̂ₖ|ₖ₋₁ + ε(floor² + Pₖ|ₖ₋₁)`, where d is a per-LOS Gauss–Markov deviation (τ = this value, steady-state σ = representation_sigma_tecu, carried in vertical TECU so that level and variance are elevation-stationary).  v2 replaces the v1 scalar filter (falsified as circular) with the exact joint-posterior harvest: d̂ = d_pred + [P/(P+f²)]·(û − d_pred), with û/V̂ the solved posterior mean/variance of the pin functional (one NetworkEstimator::stationRegression per LOS plus the datum-frame shared covariance), and P⁺ = P·(U+f²)/(U+P+f²), with the data-only information U recovered from V̂ (see docs/record/SPEC_iono2_mechB_v3.md §6-§10).  This is the per-LOS iono temporal accumulation channel that the per-epoch producer otherwise lacks (the NL-AR representation lever; the single-layer surface leaves ~70 % of LOS residuals > 3σ at any degree, per the T4 A/B).  Slip handling: the C3c PASS-A funnel (carry_slipped_ambs, per-signal → per-sat projection) erases the entry (reset rather than repair, cold re-tap at σ_ss).  Supersedes row_decimation_epochs when set.
        bool rep_error_d5_keep = false;        ///< Erase-policy split for the deviation carry's slip response (Iono-2 v3k).  Default false = v2/v3 behaviour (every C3c-funnel entry erases the (station,sat) deviation).  When true, only slips confirmed by a raw detector (MW/LLI/IF-TD firing this epoch: the carry_slipped_raw provenance set captured at PASS-A insertion) erase; D5-only re-taps (the prior-epoch innovation drain, of which 97 % were measured to coincide with no raw observable step, i.e. iono-representation tension; docs/record/SPEC_slip_qc_hardening.md §8.2 F3 and SPEC_iono2_mechB_v3) keep the accumulated level and re-tap the variance to steady state (shDevD5Retap: var → var_ss, mean held).  Motivation: with every D5 re-tap erasing, the mean deviation lifetime measured ≈ 0.7·τ, so the accumulation channel never matures.  Safety: the weak re-tapped prior lets a genuinely missed small slip be re-estimated away within a few harvests, and the v3 de-mean removes any common mode of the kept levels (arm with rep_error_demean).  Inert without rep_error_tau_s.
        bool rep_error_demean = false;         ///< Once per epoch, remove the information-weighted global mean and the per-station means from the carried deviation priors (serial PASS-B pre-pass, after slip erase and GM aging) (Iono-2 v3).  A common vertical-TECU deviation has the row signature M(el)·tecu_to_m, identical to the a00 column, so the pair is quasi-null, and the harvest → age → re-assert alternation ratchets it (measured: a00 from 25 to 104 TECU in 3 h with mechanism B alone, 207–255 with the dual layer amplifying ~2.2×; docs/record/SPEC_iono2_mechB_v3.md).  The de-mean enforces the deviation state's contract (per-LOS structure not representable by SH plus receiver lumps): the common component stays with a00 / the receiver DCB, where the data put it each epoch, and the carry never re-asserts it as independent prior information.  Variances unchanged (conservative).  Inert unless rep_error_tau_s > 0.  Default false (standing invariant #6).
    };

    /**
     * @brief Configuration for the adaptive ionospheric process-noise scheme.
     *
     * In PPP-RTK uncombined mode the per-satellite slant ionospheric state
     * is driven by a single static process-noise spectral density
     * (@c ProcessNoise::ionosphere).  When @c enabled, @c IonoVariabilityMonitor
     * scales that baseline per satellite, per epoch, from a direct measure
     * of ionospheric disturbance: the running variability of the
     * geometry-free (L1-L2) carrier-phase second time-difference, a
     * TEC-acceleration proxy.
     *
     * The per-satellite multiplier is the squared ratio of a recent-window
     * MAD-sigma to a baseline-window MAD-sigma of that satellite's TD2
     * series, clamped to [1, max_multiplier].  Using the ratio
     * self-normalizes: the slowly varying geometric (obliquity-curvature)
     * component sits in both windows and cancels, so quiet conditions
     * yield a multiplier near 1 at any elevation and the existing
     * 1/sin^2(el) obliquity scaling is not double-counted.
     *
     * JSON: estimation.adaptive_iono_process_noise.{enable,recent_window,
     * baseline_window,max_multiplier,min_epochs,trace}.
     */
    struct AdaptiveIonoQConfig {
        bool   enabled         = false; ///< Master toggle.  Default off; opt in via JSON.
        int    recent_window   = 20;    ///< Recent-window length (epochs) for the short-term TD2 MAD-sigma.
        int    baseline_window = 240;   ///< Baseline-window length (epochs) for the long-term TD2 MAD-sigma.
        double max_multiplier  = 100.0; ///< Upper clamp on the per-satellite process-noise multiplier (lower clamp 1.0).
        int    min_epochs      = 30;    ///< Min TD2 samples on an arc before its multiplier may deviate from 1.0.
        bool   trace           = false; ///< Write a per-satellite GF/TD2/variability CSV trace to the log directory.
    };

    /**
     * @brief Enumeration for measurement stochastic (weighting) models.
     *
     * Selects how observation variances are scaled based on satellite geometry
     * or signal quality indicators.
     */
    enum class StochasticModelType {
        Constant,   ///< Use the a-priori σ² directly, no geometry scaling.
        Elevation,      ///< Classic 1/sin²(el) weighting (default).
        SNR,            ///< SNR-based weighting using the SIGMA-ε model.
        SatelliteBlock  ///< Block/frequency-dependent zenith noise with 1/sin²(el) scaling.
    };

    /**
     * @brief Struct representing receiver antenna orientation.
     *
     * Contains azimuth and elevation angles for antenna orientation.
     */
    struct ReceiverAntennaOrientation {
        double azimuth_deg{ 0.0 };   ///< Antenna azimuth orientation in degrees.
        double elevation_deg{ 90.0 }; ///< Antenna elevation orientation in degrees.
    };

    /**
     * @brief Struct for process noise spectral densities (variance rates).
     *
     * Each field is a spectral density in m*m/s. The Kalman filter multiplies
     * by dt (seconds) to obtain the variance (m*m) added per prediction step:
     *   variance_per_epoch = q * dt
     * Exception: @c acceleration_psd is an acceleration PSD (m*m/s^3) and
     * expands to the coupled CWNA block, not a simple q*dt term.
     */
    struct ProcessNoise {
        /// Position (m*m/s). Zero for static positioning; use ~100 for kinematic.
        double position{ 0.0 };

        /// Receiver clock (m*m/s).  The default 1e4 allows sqrt(1e4 * 30) ≈ 550 m
        /// per 30 s epoch.  A value of 1e8 (sqrt(1e8 * 30) ≈ 55 km at 30 s) models
        /// the clock as white noise, effectively unconstrained each epoch, which is
        /// standard PPP practice for GNSS receivers without atomic clocks.  The
        /// clock is also initialized by WLS at each epoch.
        double clock{ 1e4 };

        /// Troposphere ZWD (m*m/s). 1e-8 yields ~6 mm/sqrt(hr),
        /// consistent with mid-latitude IGS analysis center defaults
        /// (Boehm et al.). Allows the ZWD to track weather-driven changes
        /// over multi-hour arcs without over-constraining the estimate.
        double troposphere{ 1e-8 };

        /// Ionosphere zenith delay (m*m/s). Only active in PPP-RTK
        /// uncombined mode. Scaled to slant by 1/sin²(el) per satellite.
        /// The default 0.10 is at the upper end of the typical 0.01-0.1 range
        /// for the zenith value.
        /// This is the random-walk driving noise; when @c enable_iono_rate is
        /// on the per-sat iono becomes a constant-velocity [I,Idot] block and
        /// this field is superseded by @c iono_rate_psd (see below).
        double ionosphere{ 0.10 };

        /// Per-satellite slant-iono rate acceleration PSD (m*m/s^3).  Active
        /// only when @c enable_iono_rate is on: the per-sat slant iono is
        /// modelled as a constant-velocity pair [I_s, Idot_s] with transition
        /// [[1,dt],[0,1]] and the coupled CWNA (continuous white-noise
        /// acceleration) block Q[I]=q*dt^3/3, Q[I,Idot]=q*dt^2/2, Q[Idot]=q*dt,
        /// the same template as the receiver clock-bias/clock-rate pair
        /// (@c clock_rate).  The rate carries the largely deterministic slant-iono
        /// ramp (obliquity change + pierce-point motion + diurnal VTEC trend),
        /// leaving only the turbulent second-order part as process noise, so the
        /// iono prior tightens ~1000x relative to the random walk (stronger
        /// AR/position and in-band iono-fault detection).  Obliquity-scaled to
        /// slant by 1/sin^2(el) like the level state.  The default 1e-10 was fit
        /// from real 24 h GPS+Galileo arc data (the zenith acceleration PSD that
        /// reproduces the observed second-difference scatter of 2 mm at zenith to
        /// 8 mm at 12 deg elevation).  Orthogonal to
        /// @c adaptive_iono_process_noise, which inflates this PSD in storms.
        double iono_rate_psd{ 1e-10 };

        /// Carrier phase ambiguity (m*m/s).  Default 1e-12 is a "safety
        /// floor": sub-mm accumulation per day, indistinguishable from
        /// the constant-ambiguity model in physical terms, but enough
        /// to keep the per-(sat, signal) ambiguity covariance from
        /// underflowing toward zero on long arcs.  Variance shrinks with
        /// every measurement update; without a floor, after hours of
        /// clean tracking the joint covariance Cholesky can lose
        /// positive-definiteness and trigger numerical errors.  0.0
        /// recovers the strict constant-ambiguity model, for cases where
        /// the joint covariance is known to tolerate the conditioning.
        double ambiguity{ 1e-12 };

        /// Receiver code bias / inter-frequency bias (m*m/s). In uncombined
        /// PPP-RTK, one code bias per non-reference signal absorbs the
        /// receiver hardware delay difference. Very stable short-term;
        /// 1e-4 allows ~55 mm of drift per 30 s (sqrt(1e-4 * 30)).
        double code_bias{ 1e-4 };

        /// Inter-system time bias (m*m/s). ISBs are very stable short-term;
        /// 1e-7 allows ~1.7 mm of drift per 30 s, sufficient for
        /// GPS-Galileo/GLONASS/BeiDou time offset evolution.
        double system_time_offset{ 1e-7 };

        /// Troposphere horizontal gradient (m*m/s). North and East gradients
        /// use the same spectral density. 5e-12 yields ~0.13 mm/sqrt(hr),
        /// appropriate for slow azimuthal asymmetry evolution.
        double tropo_gradient{ 5e-12 };

        /// Phase clock offset delta (m*m/s). In the "common clock + delta"
        /// parameterization the delta captures the receiver code-phase hardware
        /// bias difference, which is physically stable (nearly constant over
        /// hours). A very small random-walk spectral density keeps the delta
        /// tightly constrained so the common clock absorbs epoch-to-epoch
        /// timing variations while ambiguities remain estimable.
        /// 1e-9 yields ~2 mm/sqrt(hr) drift.
        double phase_clock{ 1e-9 };

        /// White-noise acceleration power spectral density (m*m/s^3).  The
        /// single CWNA (continuous white-noise acceleration) parameter: when
        /// velocity is estimated it drives the coupled position+velocity
        /// process-noise block (Q[pos]=q*dt^3/3, Q[pos,vel]=q*dt^2/2,
        /// Q[vel]=q*dt), so position and velocity noise derive from one
        /// physical quantity with the correct cross-covariance.  Unlike the
        /// other fields it is not a simple q*dt term.  ~1e0-1e2 for
        /// pedestrian/vehicular dynamics, near 0 for a static receiver.
        /// Config key: acceleration_psd_q (legacy alias: velocity_q).
        double acceleration_psd{ 1e2 };

        /// Per-satellite signal bias (m*m/s).  Absorbs uncorrected satellite
        /// hardware delays on signals without BIA product coverage.  Nearly
        /// constant over hours; 1e-10 allows ~0.05 mm of drift per 30 s.
        double sat_bias{ 1e-10 };

        /// Receiver-satellite code bias (m*m/s): the random-walk spectral density of the
        /// receiver's deviation from the published satellite code bias, one state per
        /// (satellite, raw code signal), applied on every predict to every state of the
        /// family whether or not its satellite is in view.  Single-receiver filter only,
        /// when @c estimation.estimate_rx_sat_code_bias is on.  The deviation is a hardware
        /// property of the receiver and satellite pair that is constant over days; 1e-10
        /// allows about 3 mm in a day.  Config key: @c rx_sat_code_bias_q.
        double rx_sat_code_bias{ 1e-10 };

        /// Per-satellite signal code bias (m*m/s).  Network producer
        /// (PPP_RTK_Network) only: the estimable satellite code-bias (OSB) state
        /// when @c network.estimate_sat_code_bias is on.  Satellite code hardware
        /// delays are very stable (geodetic-grade DCBs drift ~mm/day), so the
        /// default mirrors @c sat_bias (1e-10, ~0.05 mm per 30 s).  Separate
        /// from @c sat_bias so the network can tune the shared OSB carry-forward
        /// independently of the single-receiver fallback bias.  Config key:
        /// @c sat_code_bias_q.
        double sat_code_bias{ 1e-10 };

        /// Per-satellite signal phase bias (m*m/s).  Network producer
        /// (PPP_RTK_Network) only: the estimable satellite phase-bias state.
        /// Phase hardware delays are even more stable than code, so the default
        /// is two orders below @c sat_bias (~0.005 mm per 30 s).  Strictly
        /// constant (q=0) would over-converge the diagonal P and leave the
        /// satellite column deaf to genuine slow drift, so a tiny RW is used.
        double sat_phase_bias{ 1e-12 };

        /// Per-satellite clock random-walk spectral density (m*m/s) for the
        /// PPP_RTK_Network producer's Δδtˢ states.  A loose default: satellite
        /// clocks drift far faster than biases; the carried-forward prior plus
        /// this RW gives epoch-to-epoch continuity without over-constraining.
        double sat_clock{ 1e-2 };

        /// Receiver clock-rate spectral density (m*m/s^3).  Under the CWNA
        /// model on the (clock-bias, clock-rate) pair, clock-bias picks up
        /// q*dt^3/3, clock-rate picks up q*dt, with q*dt^2/2 cross-covariance.
        /// 1e-4 is appropriate for a typical TCXO; OCXO-grade receivers warrant
        /// a value a few orders of magnitude smaller.  Active only when
        /// @c estimate_velocity is on (Doppler processing).
        double clock_rate{ 1e-4 };

        /// Inter-system clock-rate offset spectral density (m*m/s^3).  The
        /// rate counterpart of @c system_time_offset.  A single shared
        /// oscillator drives all bands, so ISBR is physically near zero,
        /// which the tight default reflects.  Active only when
        /// @c estimate_velocity is on.
        double system_time_rate_offset{ 1e-10 };
    };

    /**
     * @brief Struct for initial state standard deviations.
     *
     * Specifies initial uncertainties for state variables.
     */
    struct InitialStd {
        double position{ 1e2 };       ///< Initial position standard deviation (m).
        double velocity{ 1e2 };       ///< Initial velocity standard deviation (m/s).
        double clock{ 1e3 };          ///< Initial clock bias standard deviation (m).
        double troposphere{ 0.5 };      ///< Initial tropospheric zenith delay standard deviation (m).
        double ionosphere{ 5.0 };       ///< Initial ionospheric zenith delay standard deviation (m).
        double ionosphere_rate{ 0.1 };  ///< Initial slant-iono rate standard deviation (m/s): the cold-start Idot_s uncertainty when @c enable_iono_rate is on. Generous; quickly informed by the F-coupling into I_s.
        double ambiguity{ 1e3 };      ///< Initial ambiguity standard deviation (m).
        double code_bias{ 10.0 };         ///< Initial receiver code bias (IFB) standard deviation (m).
        double system_time_offset{ 1e2 }; ///< Initial inter-system time bias standard deviation (m).
        double tropo_gradient{ 1e-3 };     ///< Initial tropo gradient standard deviation (m).
        double phase_clock{ 1e3 };          ///< Initial phase clock offset standard deviation (m).
        double sat_bias{ 10.0 };              ///< Initial per-satellite signal bias standard deviation (m).
        double rx_sat_code_bias{ 0.15 };      ///< Initial receiver-satellite code-bias standard deviation (m) per signal: the measured per-satellite spread of the float wide lane (0.095 to 0.138 cycle) over 0.773 cycle per metre.  Single-receiver filter only.
        double sat_phase_bias{ 10.0 };        ///< Initial per-satellite signal phase bias standard deviation (m); PPP_RTK_Network only.
        double sat_clock{ 1000.0 };           ///< Initial per-satellite clock standard deviation (m); PPP_RTK_Network only (loose; Δδtˢ against the a-priori product clock).
        double clock_rate{ 1.0 };             ///< Initial receiver clock-rate standard deviation (m/s).
        double system_time_rate_offset{ 1e-2 }; ///< Initial inter-system clock-rate offset standard deviation (m/s).
    };

    /**
     * @brief Struct for default measurement noise parameters.
     *
     * Provides fallback noise values when RINEX does not specify variances.
     */
    struct DefaultMeasurementNoise {
        double code_std_m{ 0.30 };   ///< Code measurement standard deviation (m).
        double phase_std_m{ 0.002 }; ///< Phase measurement standard deviation (m).
        double doppler_std_m{ 0.5 }; ///< Doppler measurement standard deviation (Hz).
    };

    /**
     * @brief Parameters for the SNR-based stochastic model.
     *
     * The model computes measurement variance using the
     * variance-additive form (Hadas & Bosy 2015, building on the
     * Hartinger & Brunner 1999 SIGMA-ε framework):
     *
     *   σ² = a² + b² · 10^(-CN0_dBHz / 10)
     *
     * with @c a the high-SNR noise floor (the asymptote at
     * CN0 → ∞) and @c b the SNR-sensitivity coefficient.  Both have
     * units of metres.  Variance-additive is preferred over the
     * legacy σ-additive form (σ = a + b · 10^(-SNR/10)) because
     * independent noise contributions add in *variance*, not in
     * standard deviation; squaring the σ-additive form generates an
     * unphysical 2ab cross-term.
     *
     * On top of the variance, the model applies:
     *  - Per-band chip-rate scaling for *code* observations
     *    (reuses @c SatBlockNoiseParams::freq_band_scale).  Phase
     *    observations get no per-band scaling: chip rate does not
     *    enter the carrier-loop noise formula.
     *  - Wieser 2002 hybrid elevation amplification: the SNR-derived
     *    σ² is multiplied by 1/sin²(el) (gated by
     *    @c phase_elevation_weighting for phase rows).  This captures
     *    multipath-driven noise that pure SNR weighting misses.
     *
     * When the receiver-reported S-observable is missing for a given
     * row, the model synthesizes a CN0 from elevation using a typical
     * antenna gain pattern (CN0_zenith ≈ 50 dBHz, drop ≈ 15 dB to
     * horizon) rather than discontinuously switching to a different
     * functional form.
     *
     * Reference values (variance-additive form):
     *   code  : a ≈ 0.10–0.30 m,    b ≈ 30–100 m
     *   phase : a ≈ 0.001–0.003 m,  b ≈ 0.3–1.0 m
     *
     * References:
     *  - Hartinger H., Brunner F.K. (1999),
     *    "Variances of GPS phase observations: the SIGMA-ε model",
     *    GPS Solutions.
     *  - Wieser A. (2002),
     *    "Robust and fuzzy techniques for parameter estimation and
     *    quality assessment in GPS", Engineering Geodesy / TU Graz.
     *  - Hadas T., Bosy J. (2015),
     *    "IGS RTS precise orbits and clocks verification and accuracy
     *    of real time PPP", GPS Solutions 19(1).
     */
    struct SnrModelParams {
        double code_a{ 0.30 };        ///< High-SNR code σ floor (m).  σ → a as CN0 → ∞.
        double code_b{ 50.0 };        ///< Code SNR-sensitivity coefficient (m).
        double phase_a{ 0.001 };      ///< High-SNR phase σ floor (m).
        double phase_b{ 0.5 };        ///< Phase SNR-sensitivity coefficient (m).
        double snr_floor_dbhz{ 20.0 };///< CN0 floor; observations below this are clamped (or rejected upstream).
        double snr_ceil_dbhz{ 55.0 }; ///< CN0 ceiling; observations above this are clamped to avoid σ → a noise floor exactly.
    };

    /**
     * @brief Parameters for the satellite-block-dependent stochastic model.
     *
     * Assigns zenith-direction code and phase noise based on the satellite
     * block type extracted from the ATX antenna model (e.g. "BLOCK IIF",
     * "BLOCK IIIA", "GALILEO-2").  A per-frequency-band scale factor is
     * applied on top.  The result is then scaled with elevation like the
     * standard Elevation model: the variance is divided by sin^(2p)(el),
     * with p the configured code or phase elevation power (1/sin²(el) at
     * the default p = 1.0).
     *
     * Block types are matched by substring (case-insensitive) so that
     * "BLOCKIIIA" matches an ATX type of "G04_BLOCKIIIA_G074".
     */
    struct SatBlockNoiseParams {
        /// Per-block scale factor (unitless).  Multiplied at config-
        /// load time by @c measurement_noise.code_std_m and
        /// @c measurement_noise.phase_std_m to populate the absolute
        /// @c block_code_std_m / @c block_phase_std_m tables below.
        ///
        /// The ratios encode the relative hardware-noise hierarchy:
        /// legacy blocks (Block II/IIR, GLONASS-M legacy, BeiDou-2) sit
        /// at 1.0× the configured baseline; modern hardware (Block III,
        /// Galileo FOC, BeiDou-3) gets ~0.85.  Intermediate blocks fall
        /// in between.  The spread is driven by satellite EIRP and
        /// signal-generation quality, which move received C/N0 by only
        /// ~1-3 dB block-to-block; since code σ ∝ 1/√(C/N0) that is a
        /// ~11-29% noise effect, so the block axis is deliberately the
        /// *narrowest* of the four (block × band × attribute × baseline).
        /// The baseline σ is tuned once via
        /// @c measurement_noise.{code,phase}_std_m, and the per-block
        /// proportions multiply it (consistently between code and phase).
        ///
        /// Overridable from JSON under
        /// @c filter.satellite_block.block_scale_factors as an ordered
        /// array of [substring, scale] pairs; omitting the JSON key
        /// keeps these defaults.
        ///
        /// Keys are substrings matched against the ATX type field;
        /// first hit wins.  Ordering matters: specific blocks must
        /// precede their parents (BLOCKIIIA before BLOCKIII before
        /// BLOCKII; BEIDOU-3 before BEIDOU; GLONASS-M+ before
        /// GLONASS-K before GLONASS).
        /// Defaults tuned for high-quality IGS-grade receivers
        /// (Septentrio PolaRx5/mosaic, Trimble Alloy/NetR9, Javad Delta,
        /// Leica GR50, etc).  The range is compressed to ~1.18×
        /// (best/worst), because on such a receiver the self-noise floor
        /// dominates block-to-block payload differences: chip-rate and
        /// signal-design effects (per band, per attribute) matter more
        /// than which satellite block transmitted the signal.  A 3×
        /// spread, as extrapolated from legacy / early-2000s receivers,
        /// does not reflect production hardware.
        std::vector<std::pair<std::string, double>> block_scale_factors{
            {"BLOCKIIIA",  0.85},  ///< GPS III/IIIA: modern digital payload
            {"BLOCKIIIF",  0.85},  ///< GPS IIIF: same generation as IIIA
            {"BLOCKIII",   0.85},  ///< Fallback for unqualified BLOCK III
            {"BLOCKIIF",   0.90},  ///< GPS IIF: modernized but pre-III
            {"BLOCKIIR-M", 0.95},  ///< IIR-M: modernized civil L2C/M-code
            {"BLOCKIIR",   1.00},  ///< IIR: older but capable
            {"BLOCKII",    1.00},  ///< Legacy reference (mostly retired)
            {"GALILEO",    0.85},  ///< Modern signal design (BOC, pilots); IOV lumped in
            {"BEIDOU-3",   0.85},  ///< BDS-3: modern, BOC signals
            {"BEIDOU",     1.00},  ///< BDS-2: legacy, multipath-prone
            {"GLONASS-K",  0.90},  ///< CDMA-capable, modern
            {"GLONASS-M+", 1.00},  ///< Mid-tier GLONASS-M variants
            {"GLONASS",    1.00},  ///< Legacy FDMA reference
            {"QZSS-2",     0.85},  ///< QZSS Block II: modern signals
            {"QZSS",       0.90}   ///< QZSS fallback
        };

        /// Zenith code noise per block type (meters).  Derived at
        /// config-load time as @c block_scale_factors × @c
        /// measurement_noise.code_std_m.  Direct edits here are
        /// overwritten when the loader runs; this field exists so
        /// that the lookup-time consumer (@c StochasticModel) can
        /// keep its existing two-table interface without needing
        /// live access to the measurement-noise baseline.
        std::vector<std::pair<std::string, double>> block_code_std_m;

        /// Zenith phase noise per block type (meters).  Derived as
        /// @c block_scale_factors × @c measurement_noise.phase_std_m,
        /// preserving the same per-block ratio structure as the code
        /// table.  The per-block phase differentiation therefore
        /// follows the configured baseline phase σ automatically
        /// rather than living in a parallel hand-tuned table.
        std::vector<std::pair<std::string, double>> block_phase_std_m;

        /// Per-observable (code / phase) scale tables.
        ///
        /// Wraps the per-band and per-(system, attribute) scale factors
        /// for a single observable type.  @c SatBlockNoiseParams holds
        /// two instances: @c code (chip-rate-driven defaults: narrow
        /// correlator C/A penalty, high-chip-rate band gains) and
        /// @c phase (carrier-tracking-driven defaults: no chip-rate
        /// effects, gentler per-band gradient, attribute differences
        /// largely flat).  Splitting the axis lets each observable use
        /// physically motivated defaults instead of forcing one table
        /// to compromise between the two regimes.  The chip-rate-driven
        /// 1.8× C/A penalty on GPS @c C, for example, has no analogue on
        /// phase (the carrier is the same physical signal regardless of
        /// the code attached), so phase keeps GPS @c C at 1.0.
        ///
        /// Lookup for @c tracking_attr_scale is: (1) @c [system][attr]
        /// → (2) @c ["default"][attr] → (3) 1.0.  System name matches
        /// @c PppUtils::getSystemString (e.g. "GPS", "Galileo").
        /// @c freq_band_scale is keyed by band digit (RINEX signal code
        /// second character) with 1.0 as the implicit fallback.
        struct ObservableScale {
            /// Per-band scale factor keyed by RINEX band digit.
            std::map<char, double> freq_band_scale;
            /// Per-system, per-attribute scale factor.  Outer key is
            /// system name (or "default"); inner key is the RINEX
            /// attribute character.
            std::map<std::string, std::map<char, double>> tracking_attr_scale;
        };

        /// Code-observable scale tables.  Chip-rate-driven calibration.
        ///
        /// @c freq_band_scale: anchored at band '1' = 1.0 (L1 C/A and
        /// P(Y) share this slot, with the C/A penalty captured under
        /// the attribute axis).  Band '5' family (GPS L5, Galileo
        /// E5a, BeiDou B2a) and '7' (E5b / B2b) get meaningful chip-
        /// rate gain; '8' (Galileo E5 alt-BOC wideband) is the cleanest
        /// code measurement available.
        ///
        /// @c tracking_attr_scale: the attribute axis encodes the
        /// *tracking-method* penalty/bonus relative to clean full-code
        /// BPSK of the same band.  GPS @c C/A carries a small narrow-
        /// correlator penalty (~1.15 on a high-quality receiver).  The
        /// large penalty is semi-codeless P(Y) (@c W = 1.40): cross-
        /// correlation / Z-tracking has a real SNR loss, so on a good
        /// receiver L1/L2 P(Y) code is actually *noisier* than C/A.
        /// The band axis gives band 2 no chip-rate bonus (L2C is
        /// BPSK(1)), so the W penalty is what makes C2W > C1C.  GLONASS
        /// FDMA @c C/A (@c C = 1.50) is the noisiest code in GNSS: its
        /// 0.511 Mcps half-chip-rate cannot be seen on the GPS-anchored
        /// band axis, so it lives on the (system-specific) attribute.
        /// Combined I+Q channels (@c X = 0.85) are cleaner (coherent
        /// 3 dB carrier-power gain).  Pilot-only channels (@c Q, @c L,
        /// Galileo @c C, BeiDou B1C @c P) are data-free; data-only
        /// channels (@c I, @c S, @c B, @c D) carry a light data-
        /// modulation tracking penalty.
        ObservableScale code{
            // freq_band_scale
            {
                {'1', 1.0},   ///< L1 / E1 / B1 (reference, BPSK(1)-class)
                {'2', 1.0},   ///< L2: L2C is BPSK(1) ≈ band 1; P(Y) noise handled by 'W' attr
                {'5', 0.4},   ///< L5 / E5a / B2a: BPSK(10), ~3.2× sharper thermal
                {'6', 0.5},   ///< E6 BPSK(5) / B3I: intermediate chip rate
                {'7', 0.4},   ///< E5b / B2b: BPSK(10), like band 5
                {'8', 0.25},  ///< E5 alt-BOC(15,10) wideband: cleanest code available
            },
            // tracking_attr_scale
            {
                // ---- Cross-system fallback ----
                {"default", {
                    {'P', 1.0},   ///< P-code reference (also: B1C pilot; see BeiDou override)
                    {'W', 1.40},  ///< Semi-codeless P(Y): cross-correlation/Z-tracking SNR loss
                    {'Y', 1.0},   ///< Explicit Y-code
                    {'M', 1.0},   ///< Military M-code
                    {'L', 0.9},   ///< L2C(L) pilot: data-free
                    {'S', 1.05},  ///< L2C(M+L) data/mixed: light data-modulation penalty
                    {'X', 0.85},  ///< Combined I+Q: coherently 3 dB stronger
                    {'I', 1.05},  ///< Data-only: light data-modulation penalty
                    {'Q', 0.9},   ///< Pilot-only: data-free
                }},
                // ---- GPS ----
                {"GPS", {
                    {'C', 1.15},  ///< C/A (narrow correlator): small penalty against P(Y)
                    // 'W' (semi-codeless P(Y)) inherits default 'W' = 1.40.
                }},
                // ---- Galileo ----
                // 'C' is the E1C pilot, not the noisy GPS C/A.  E5a/E5b
                // pilots are 'Q'; data channels 'I'; combined 'X'.
                {"Galileo", {
                    {'A', 1.0},   ///< E1A PRS (placeholder; usually masked)
                    {'B', 1.05},  ///< E1B OS data (CBOC): light data penalty
                    {'C', 0.85},  ///< E1C pilot: data-free
                    {'X', 0.85},  ///< E1 B+C / E5 I+Q (incl. alt-BOC): coherent gain
                    {'Q', 0.9},   ///< E5a/E5b pilot-only
                    {'I', 1.05},  ///< E5a/E5b data-only
                    {'Z', 0.9},   ///< E6 B+C combined
                }},
                // ---- BeiDou ----
                // 'P' is the B1C pilot, not the GPS P-code.  'I' is the
                // legacy B1I/B2I/B3I data channel.
                {"BeiDou", {
                    {'I', 1.05},  ///< B1I / B2I / B3I data-only (legacy BPSK)
                    {'Q', 0.9},   ///< B2a / B2b / B3 pilot-only
                    {'X', 0.85},  ///< Combined I+Q: coherent gain
                    {'D', 1.05},  ///< B1C data
                    {'P', 0.85},  ///< B1C pilot (overrides default P-code reference)
                }},
                // ---- GLONASS ----
                // FDMA legacy signals: 'C' is the 0.511 Mcps C/A (lowest
                // chip rate in GNSS), 'P' the 5.11 Mcps P-code.  The band
                // axis is GPS-anchored and cannot see GLONASS's chip rate,
                // so the chip-rate effect is carried here.  CDMA L3OC
                // (band 3, I/Q/X) falls through to the 'default' table.
                {"GLONASS", {
                    {'C', 1.50},  ///< L1OF/L2OF FDMA C/A: 0.511 Mcps
                    {'P', 0.70},  ///< L1SF/L2SF FDMA P: 5.11 Mcps
                }},
            }
        };

        /// Phase-observable scale tables.  Carrier-tracking-driven.
        ///
        /// Conservative defaults: the phase noise hierarchy on real
        /// data tracks code in *direction* (high-chip-rate bands
        /// cleaner, pilots slightly cleaner) but with *smaller spread*
        /// (chip rate does not enter the PLL noise formula at all; the
        /// observed phase-band differences are signal-strength and
        /// receiver-tracking artefacts, not 10× chip-rate effects).
        /// These are "effective σ in metres" ratios, so they already
        /// fold in the wavelength scaling (a fixed cycle-noise maps to
        /// more metres on a longer-λ carrier) together with C/N0 and
        /// processing gain.  Measured ratios on a recent IGS day show
        /// band 7 ≈ 0.35 and band 8 ≈ 0.33 of band 1; these defaults
        /// (0.45 / 0.40) sit just above the measured floor, leaving a
        /// little headroom for noisier receivers and stronger
        /// ionospheric conditions.  Calibrated data can justify a
        /// tighter JSON override.
        ///
        /// @c freq_band_scale: gentler gradient than code.  Band 2 is
        /// only modestly below band 1: the longer L2 wavelength works
        /// *against* a metre-noise reduction, and semi-codeless P(Y)
        /// degrades the carrier too (handled on the 'W' attribute), so
        /// a value as aggressive as 0.6 is too optimistic; 0.85 is
        /// closer to observed L2 phase.  Bands 5/7/8 are genuinely
        /// cleaner (stronger, wider modern signals overcome the
        /// wavelength penalty).
        ///
        /// @c tracking_attr_scale: flatter than code by system.  The
        /// chip-rate-driven C/A penalty does not apply to phase, so GPS
        /// @c C is 1.0 (not 1.15 like code).  The one non-trivial entry
        /// is @c W = 1.10: semi-codeless tracking degrades the recovered
        /// carrier as well as the code, just far less than the 1.40 code
        /// penalty.  Pilot-versus-data differences are present but small
        /// (5-10%, not 20-30%): phase tracks the carrier regardless of
        /// data wipe-off success.
        ObservableScale phase{
            // freq_band_scale
            {
                {'1', 1.0},   ///< L1 / E1 / B1 (reference)
                {'2', 0.85},  ///< L2: modest gain; longer λ + semi-codeless offset the bonus
                {'5', 0.55},  ///< L5 / E5a / B2a: modern modulation, stronger signal
                {'6', 0.70},  ///< E6 / L6 / B3: mid-tier
                {'7', 0.45},  ///< E5b / B2b: cleaner than band 5 on Galileo FOC
                {'8', 0.40},  ///< E5 alt-BOC wideband: cleanest phase available
            },
            // tracking_attr_scale
            {
                // ---- Cross-system fallback ----
                // Smaller deviations than code: phase carrier-loop noise
                // is less sensitive to the data-modulation distinction
                // than code correlator noise.
                {"default", {
                    {'P', 1.0},  ///< P-code reference
                    {'W', 1.10}, ///< Semi-codeless P(Y): carrier degraded (far less than code's 1.40)
                    {'Y', 1.0},  ///< Explicit Y-code
                    {'M', 1.0},  ///< Military M-code
                    {'L', 0.95}, ///< L2C(L) pilot: light pilot bonus
                    {'S', 1.05}, ///< L2C(M+L) data/mixed: light data penalty
                    {'X', 0.9},  ///< Combined I+Q: coherent power gain (smaller than code)
                    {'I', 1.05}, ///< Data-only: light penalty
                    {'Q', 0.95}, ///< Pilot-only: light pilot bonus
                }},
                // ---- GPS ----
                // No chip-rate-driven C/A penalty on phase: the carrier
                // is the same physical signal regardless of code.  GPS C
                // phase residuals match GPS L (L1C pilot) and Galileo C
                // (E1C pilot) on real data.  'W' inherits default 1.10.
                {"GPS", {
                    {'C', 1.0},  ///< C/A: no narrow-correlator penalty on phase
                }},
                // ---- Galileo ----
                {"Galileo", {
                    {'A', 1.0},
                    {'B', 1.0},
                    {'C', 0.95}, ///< E1C pilot: light bonus
                    {'X', 0.90}, ///< E1 B+C / E5 I+Q (incl. alt-BOC): coherent gain
                    {'Q', 0.95}, ///< E5a/E5b pilot-only: light bonus
                    {'I', 1.05}, ///< E5a/E5b data-only: light penalty
                    {'Z', 0.95}, ///< E6 B+C combined
                }},
                // ---- BeiDou ----
                {"BeiDou", {
                    {'I', 1.0},  ///< B1I/B2I/B3I data
                    {'Q', 0.95}, ///< pilot-only: light bonus
                    {'X', 0.90}, ///< combined I+Q: coherent gain
                    {'D', 1.0},  ///< B1C data
                    {'P', 0.95}, ///< B1C pilot: light bonus
                }},
                // ---- GLONASS ----
                // Phase noise is chip-rate-independent, so FDMA C/A gets
                // only a small C/N0-driven penalty (not the 1.50 code one).
                {"GLONASS", {
                    {'C', 1.05}, ///< L1OF/L2OF FDMA C/A: light penalty
                }},
            }
        };

        /// Fallback code noise when no block match is found (meters).
        /// Derived at config-load time as
        /// @c measurement_noise.code_std_m (i.e.\ scale factor 1.0,
        /// equivalent to the worst legacy block).
        double default_code_std_m{ 0.15 };
        /// Fallback phase noise when no block match is found (meters).
        /// Derived at config-load time as
        /// @c measurement_noise.phase_std_m.
        double default_phase_std_m{ 0.001 };

        /// Whether to route phase observations through the
        /// block × @c phase.freq_band_scale × @c phase.tracking_attr_scale
        /// × elevation pipeline (@c true, default), or use the simpler
        /// @c default_phase_std_m × elevation path (@c false).
        ///
        /// The flat path rests on a PLL-physics argument: the per-block
        /// carrier-loop noise differential sits below the multipath /
        /// atmospheric noise floor, and the chip-rate-driven frequency
        /// scaling does not apply after correlation.  Real-data phase
        /// residuals do show structure across bands and tracking
        /// attributes, just a different structure from code, so the
        /// model keeps the structural shape but uses dedicated @c phase
        /// tables with carrier-tracking-driven defaults (no chip-rate
        /// C/A penalty, smaller band gradient, near-flat attribute
        /// differences).  See the @c ObservableScale documentation for
        /// the per-axis rationale.
        ///
        /// When @c true, phase uses the per-block @c block_phase_std_m
        /// table (populated from @c block_scale_factors ×
        /// @c measurement_noise.phase_std_m at config load), the
        /// @c phase.freq_band_scale table, and the
        /// @c phase.tracking_attr_scale per-system table.  Elevation
        /// amplification uses @c phase_elevation_power (gentler than
        /// code's) via @c computeElevation's per-observable dispatch.
        ///
        /// Has no effect when the active stochastic model is anything
        /// other than @c SatelliteBlock: @c Constant / @c Elevation /
        /// @c SNR models keep their own phase paths unchanged.
        bool apply_to_phase{ true };
    };

    /**
     * @brief Selects how GNSS and INS measurements are fused.
     *
     * Both modes update one filter with the same raw GNSS rows; no mode feeds a GNSS
     * position or velocity solution into the INS.
     * - LooseCoupled: the IMU drives the prediction step only.  Attitude and sensor biases
     *   are corrected through their covariance with position and velocity.
     * - TightCoupled: the Doppler rows also carry partials on the attitude error and the
     *   accelerometer bias.  Without Doppler observations (processing.rinex_types without
     *   'D') there is no such row, and the mode is the same as LooseCoupled.
     *
     */
    enum class ImuCouplingMode {
        LooseCoupled,   ///< IMU prediction, raw GNSS rows without partials on the IMU's states.
        TightCoupled    ///< The same, with partials on attitude and accelerometer bias on the Doppler rows.
    };

    /**
     * @brief Configuration for IMU (Inertial Measurement Unit) integration.
     *
     * When enabled, the Kalman filter uses IMU specific-force and angular-rate
     * measurements to propagate position, velocity and attitude between GNSS
     * epochs.  The coupling_mode selects loosely- or tightly-coupled fusion.
     * Nine additional states (3 attitude error + 3 accelerometer bias +
     * 3 gyroscope bias) are added to the filter.
     */
    struct ImuConfig {
        bool enabled{ false };                       ///< Master enable for IMU integration.
        ImuCouplingMode coupling_mode{ ImuCouplingMode::LooseCoupled }; ///< Fusion strategy.
        std::filesystem::path imu_file_path;         ///< Path to the IMU CSV data file.

        /// Accelerometer noise density (m/s²/√Hz).  Typical MEMS: 0.01–0.1.
        double accel_noise_density{ 0.05 };
        /// Gyroscope noise density (rad/s/√Hz).  Typical MEMS: 1e-4–1e-3.
        double gyro_noise_density{ 5e-4 };
        /// Accelerometer bias instability (m/s³/√Hz, random-walk spectral density).
        double accel_bias_instability{ 1e-4 };
        /// Gyroscope bias instability (rad/s²/√Hz, random-walk spectral density).
        double gyro_bias_instability{ 1e-6 };

        /// Initial accelerometer bias standard deviation (m/s²).
        double initial_accel_bias_std{ 0.1 };
        /// Initial gyroscope bias standard deviation (rad/s).
        double initial_gyro_bias_std{ 1e-3 };

        /// Initial attitude uncertainty (rad).  Seeds the attitude
        /// block of the error-state covariance.
        double initial_attitude_std{ 0.1 };
    };


    /**
     * @brief Grouped enable/disable flags for core PPP model corrections.
     *
     * Each flag controls whether the corresponding correction term is
     * computed and applied during observation modelling.  When a flag is
     * false, the associated correction evaluates to zero (the neutral
     * element for an additive range correction) so the rest of the
     * processing chain is unaffected.
     *
     * The core correction terms default to \c true, so the full model is
     * active unless individual terms are disabled.  The optional models
     * (Klobuchar and higher-order ionosphere, ocean pole tide, atmospheric
     * loading) and the ATX/bias policy flags default to \c false, as noted
     * on each member.
     */
    struct ModelCorrections {
        // --- Atmosphere ---
        bool enable_troposphere{ true };               ///< Saastamoinen ZHD and its hydrostatic mapping, Niell's or VMF3 (receiver.troposphere_mapping_function).
        bool enable_klobuchar_ionosphere{ false };     ///< Klobuchar ionospheric delay model (single-frequency fallback only).  IF combinations and DD short-baselines cancel ionosphere geometrically; PPP-RTK uncombined estimates per-satellite slant iono states.  In all three of those configs the Klobuchar model is a no-op, but constructing the @c Ionosphere instance still pays for an extra @c Model::Geometry load and the Klobuchar coefficient parse.  Default off; intended only for single-frequency PPP runs that need an a-priori ionosphere.
        bool enable_higher_order_ionosphere{ false };  ///< Apply second-order (B·cos(θ)·STEC/f³) and third-order (η·STEC²/f⁴) ionospheric delays as a per-signal observation-level correction, evaluated at the GIM-derived IPP using a centered tilted dipole geomagnetic field.  Requires a loaded IONEX GIM as the absolute-STEC source; the engine auto-loads the GIM when this flag is on even if @c estimation.ionosphere_weighting.enabled is false.  No-op when no GIM resolves (warning logged at startup).  Magnitudes: I₂ ~1–2 cm at L1 during high TEC, I₃ ~mm; the IF combination only partially cancels these, so the largest visible benefit is in standard PPP (IF).  For PPP-RTK uncombined and short-baseline DD the higher-order term mostly cancels in the SD / DD differencing, so this flag is closer to a consistency knob than a bias remover.  Default off.

        // --- Relativistic / propagation ---
        bool enable_relativistic_correction{ true };  ///< Periodic relativistic clock correction (-2 r·v / c²).
        bool enable_shapiro_delay{ true };             ///< Shapiro (gravitational path) delay.

        // --- Geophysical site displacements ---
        bool enable_solid_earth_tide{ true };          ///< IERS 2010 solid Earth tide displacement.
        bool solid_tide_iers_2007_sign{ false };       ///< In the solid tide's second step (diurnal band), subtract the out-of-phase part of the east component, as the IERS routine does since its correction of 20 June 2007; off adds it, as the routine did before.  At most 0.16 mm of east.  A network, its users and a simulator fixture they read must share the setting.
        bool enable_ocean_tide_loading{ true };        ///< Ocean tidal loading displacement (BLQ).
        bool otl_from_sif{ false };                    ///< Take the ocean tidal loading coefficients from the Station Information File registry (three components, FES2014b) without arming @c processing.enable_station_info, which would also replace the a-priori position and the ocean pole tide source. The registry is loaded from @c files.station_info_path(s) or \<data\>/static/sif/. A station the registry does not resolve falls back to BLQ, then EOT20 (radial only), then zero, exactly as before. The SIF east and north columns are read as the BLQ west and south rows (the M-PAGES reading, checked against HARDISP), not as true east and north. Only used when @c enable_ocean_tide_loading is on. Default off keeps runs byte-identical.
        bool otl_nodal_corrections{ false };           ///< Apply the 18.6-year nodal amplitude factors f and phase corrections u to the 11 loading constituents, and take the Greenwich argument from UTC instead of GPS time (a 0.15 degree shift on M2). Sub-millimetre to about 1 mm at ocean sites; the IERS HARDISP reference gets the same effect from its admittance side lines. Only used when @c enable_ocean_tide_loading is on. Default off keeps runs byte-identical.
        bool otl_remove_diurnal_translation{ false };  ///< Remove the net translation (a uniform ECEF displacement) of the SIF diurnal loading field, K1 O1 P1 Q1, from the coefficients of each station served by @c otl_from_sif. The SIF loading is relative to the centre of mass; on consumer replays of CODE-based network products the translation is not seen in the data (north-component scale -0.11, 95 % interval -0.75 to +0.27, against 1.19 for the rest of the model, 13 sites in 11 six-hour windows), and it carries 5.7 of the 8.0 mm of north loading at WTZZ00DEU in the 01 to 06 UT window of 2024-129. The table holds for the IGS20 SIF registry (scripts/otl_compare/net_translation.py). Only used with @c otl_from_sif and @c enable_ocean_tide_loading. Default off keeps runs byte-identical.
        bool otl_grid_remove_diurnal_translation{ false };  ///< Take the same translation out of the height of a station that the EOT20 grid serves (@c data_download.nc_path, the fallback for a station without a registry record or BLQ entry). Height alone: the grid holds no east and north loading to take it from. The translation is 10 to 18 mm peak to peak on a day when K1 and O1 add up, as much as the whole grid loading of an inland station. Read only where the grid is the source, with @c enable_ocean_tide_loading on. Default off keeps runs byte-identical.
        double otl_grid_max_departure_mm{ 0.0 };       ///< Refuse the EOT20 grid for a station where it does not hold a tide [mm of height]: where K2 departs from 0.272 of S2, or P1 from 0.331 of K1, by more than this (otlGridDeparture()). The station then has no loading, as without a source, with one warning. The grid is false in parts of eastern North America and near the mouth of the Amazon: its S2 amplitude reaches 1.25 m there and stays under 0.03 m everywhere else. Read only where the grid is the source, with @c enable_ocean_tide_loading on; in [0, 1000]. 0 (the default): off, byte-identical.
        bool enable_pole_tide{ true };                 ///< Pole tide displacement (from ERP): IERS 2010 Sec. 7.1.4 rotational deformation.
        bool enable_ocean_pole_tide{ false };          ///< Ocean pole tide load displacement (IERS 2010 Sec. 7.1.5 / Desai 2002), added on top of @c enable_pole_tide.  Requires the opole load grid (files.opt_grid_path or \<data\>/static/opole/).  ~0.1-2 mm; default off keeps runs byte-identical.
        bool enable_atmospheric_loading{ false };      ///< Atmospheric pressure loading (S1/S2 thermal-tide site displacement). Requires per-station S1/S2 load coefficients (files.atm_tide_grid_path or \<data\>/static/apl/). Sun-synchronous, so it does not average out in static daily PPP. Default off keeps runs byte-identical.

        // --- Antenna phase centre ---
        bool enable_satellite_pco{ true };             ///< Satellite antenna phase centre offset.
        bool enable_satellite_pcv{ true };             ///< Satellite antenna phase centre variation.
        bool satellite_pcv_azimuth_from_y{ false };    ///< Azimuth at which a satellite's PCV table is read.  True counts it from the body Y axis toward X (0 along +Y, 90 along +X), as the ANTEX 1.4 format defines it; false counts it from X toward Y, the mirror image.  A table without azimuth sectors reads the same either way.  A network, the users of its products and a simulated data set must share one setting: ambiguities, satellite phase biases and clocks absorb most of a mismatch.  Default false, the reading of every run and simulated data set made before the key.
        bool enable_receiver_pco{ true };              ///< Receiver antenna phase centre offset.
        bool enable_receiver_pcv{ true };              ///< Receiver antenna phase centre variation.
        std::string receiver_antenna_type_override{ "" };  ///< Receiver antenna type when no RINEX header supplies one (live SBF/RTCM). Format "MODEL RADOME", e.g. "LEIAR25         NONE". Empty = use RINEX header (which always wins). Real-time path only.
        bool enable_receiver_cross_system_atx_fallback{ false };  ///< Receiver only: when the receiver ATX entry lacks a non-GPS frequency, substitute the nearest GPS band (E1->G01, E5a->G05, B1C->G01, B2a->G05, ...). Valid because the receiver phase pattern is frequency-dependent on shared hardware. Never applied to the satellite antenna (E01 and G01 are different spacecraft). Opt-in.
        bool enable_atx_frequency_fallback{ true };    ///< When the ATX entry does not have PCO/PCV for the requested frequency (common for L5 / E5* / B2a on older satellites or receiver antennas), look up the nearest available frequency on the same antenna and use its values instead of skipping the correction without notice.  Cross-frequency PCO drift on a single physical antenna is typically <1 cm, better than the few-cm vertical residual that comes from skipping a frequency entirely.  false restores the legacy "skip if missing" behaviour for A/B comparison.
        bool require_atx_coverage{ false };            ///< When true, drop observations whose (sat, signal) lacks complete ATX coverage on both the satellite and receiver entries, i.e., satellite PCO+PCV and receiver PCO+PCV must all resolve to non-empty entries for the row's exact frequency, without @c enable_atx_frequency_fallback substituting a neighbouring frequency.  Default false (legacy behaviour: observations are kept and any missing PCO/PCV is zeroed without notice).  True suits a run with `frequency_mode: "all"` (legacy alias `signal_mode`) in which the ATX file serves as the authoritative whitelist, dropping rows that would otherwise be processed without proper antenna calibration.
        bool require_atx_coverage_for_ar{ false };     ///< When true, AR (WL constraints, LAMBDA NL search) skips (sat, signal) pairs lacking strict ATX coverage even though the underlying observations are still used in the float Kalman update.  Softer counterpart to @c require_atx_coverage: keeps "all"-signal float estimation while restricting integer fixing to the ATX-curated subset.  Default false (no AR-side gating).
        bool restrict_ar_for_substituted_atx{ false }; ///< When true, AR additionally skips (sat, signal) pairs whose ATX correction was computed via the frequency-fallback substitution chain (rather than an exact entry).  Targets specifically the cases where the antenna model is approximate; signals lacking ATX entirely (no substitution applied) are still allowed.  Usable alongside or instead of @c require_atx_coverage_for_ar, depending on which kind of imperfection is to be gated.  Default false.
        bool loosen_amb_q_for_substituted_atx{ false }; ///< When true, ambiguity states whose underlying (sat, signal) had their ATX correction frequency-fallback-substituted use a looser process noise (@c ambiguity_q_substituted_atx) instead of the standard @c process_noise.ambiguity.  Compensates for the small but non-zero modeling error introduced by the substituted PCV/PCO.  Default false.
        double ambiguity_q_substituted_atx{ 1e-12 };   ///< Process noise (m²/s) applied to ambiguity states for substituted-ATX (sat, signal) pairs when @c loosen_amb_q_for_substituted_atx is true.  The PCV/PCO substitution does not inject random noise; it introduces a deterministic, slowly varying bias in the LOS direction, driven by the mismatch between the requested-frequency antenna pattern and the substituted-frequency pattern (e.g. L2 standing in for L5).  That mismatch projects onto the LOS as the satellite sweeps elevation/azimuth across the arc.  Order-of-magnitude estimate: a ~10 mm PCO_Up substitution mismatch combined with an MEO elevation rate of ~1.5e-4 rad/s yields a LOS bias drift of ~1 μm/s at mid-elevation, i.e. Q ≈ (1 μm/s)² · 1 s ≈ 1e-12 m²/s.  This coincides with the standard @c process_noise.ambiguity default, so a well-formed substitution adds negligible Q on top of the baseline ambiguity random walk.  The override therefore serves as an explicit statement that the substituted-ATX bias has been audited and the standard Q is sized to absorb it, not as a noise-injection knob; raise it to ~1e-11 only with direct evidence (e.g. an arc-correlated residual signature on substituted signals) that the standard Q is too tight.  Values above ~1e-10 start moving real estimation strength out of the ambiguity into other states.
        double ambiguity_std_substituted_atx{ 1e3 };   ///< Initial ambiguity standard deviation (m) for newly-seeded ambiguities whose (sat, signal) had their ATX correction frequency-fallback-substituted.  Replaces @c getAmbiguityStd() at addAmbiguity time when @c loosen_amb_q_for_substituted_atx is true.  Default 1e3, the same scale as the standard ambiguity initialization; 5e3 or larger makes the filter especially loose on substituted-ATX seeds, since the substituted PCV can introduce a per-epoch sub-cycle bias that the float ambiguity has to absorb.
        double atx_substitution_phase_std_m{ 0.0 };    ///< Zenith standard deviation (m) of an additive carrier-phase measurement-noise term applied to phase rows whose ATX correction (satellite or receiver side) was frequency-fallback-substituted (@c wasAtxSubstituted true).  Summed in quadrature onto the stochastic-model phase variance as @f$(\sigma/\sin\,\mathrm{el})^2@f$ before any iono-free combination (so the IF coefficients propagate it).  @c 0 disables it; default off, opt-in like the other substituted-ATX knobs.  Complementary to @c ambiguity_q_substituted_atx, not a duplicate: that knob lets the per-(sat, signal) ambiguity random walk absorb the per-satellite, slowly varying LOS bias of a substituted PCO/PCV (which does not bias coordinates).  It cannot absorb the azimuthally symmetric, elevation-dependent receiver-PCV residual, which is common across satellites at a given elevation and therefore aliases into the elevation-structured states (ZWD and station height) like a small tropo mismodel.  Tightening per-signal phase σ (e.g. Galileo E5 alt-BOC at sub-mm) raises the Kalman gain on exactly those rows, so without this term the unmodeled PCV residual leaks into the vertical with high confidence.  This inflation downweights substituted phase to a realistic effective σ while leaving properly calibrated signals at full precision; the elevation amplification is @f$1/\sin^2@f$, matching the phase thermal term, because the PCV residual and its vertical aliasing are both worst at low elevation.  Recommended ~0.003 (3 mm) for a fallback between neighbouring GNSS bands; 0.005–0.010 for a large inter-frequency PCO gap or when an elevation-correlated phase-residual / ZWD signature appears on substituted signals.
        bool apply_phase_shifts{ false };              ///< When true, RINEX phase observations have the receiver-applied @c "SYS / PHASE SHIFT" values subtracted at parse time, recovering the unshifted phase convention.  Default false because most modern BIA products (CODE, CAS, GFZ) are calibrated against the receiver-shifted phases as recorded in RINEX, so leaving the shifts in place is the standard PPP convention.  True only when the bias product is explicitly calibrated for the unshifted convention, or when running without external BIA and using in-house bias estimation that benefits from a uniform shift-free input.

        // --- Carrier-phase ---
        bool enable_phase_windup{ true };              ///< Carrier-phase wind-up correction.

        // --- Product biases ---
        bool enable_code_phase_bias{ true };            ///< Code/phase bias corrections from BIA product files.
        bool bias_coverage_requires_apply{ false };     ///< When true, the "already corrected?" gates in
                                                        ///< @c MeasurementModel (per-(sat,signal) sat-bias absorber
                                                        ///< allocation and the no-BIA code downweight) treat a .BIA
                                                        ///< entry as coverage only while @c enable_code_phase_bias is
                                                        ///< actually applying it.  Default false preserves the legacy
                                                        ///< behaviour, where a loaded-but-unapplied .BIA reports
                                                        ///< coverage it does not provide, suppressing the absorber
                                                        ///< states and the downweight even though the rows carry the
                                                        ///< raw satellite OSB content (the PPP-RTK closed-loop
                                                        ///< consumer defect: network configs force
                                                        ///< @c enable_code_phase_bias off for @c estimate_iono_sh, the
                                                        ///< derived consumer inherits it, and the untreated code rows
                                                        ///< bias the float vertically).  The network producer path
                                                        ///< (@c ProcessingMode::PPP_RTK_Network) is exempt: its code
                                                        ///< rows are handled by network-estimated shared code-bias
                                                        ///< states, so coverage semantics there stay legacy regardless
                                                        ///< of this flag.  Detector- and seed-side uses of
                                                        ///< @c hasBiasEntry (MW/EWL alignment, WLS seeds) are
                                                        ///< intentionally unaffected: they consume product values
                                                        ///< internally and do not double-count against the filter.

        // --- Processing strategy ---
        bool refine_emission_time{ true };              ///< When true, @c Geometry::computeSatelliteGeometry runs a
                                                        ///< second pass through @c computeEmissionState with the
                                                        ///< slant tropospheric ZHD and IF-combined satellite + receiver
                                                        ///< ATX LOS projection subtracted from the seed pseudorange.
                                                        ///< This drives the residual t_em error from tens of ns (driven
                                                        ///< by the ~3 m tropo + ~1-7 m PCO content of the raw pseudorange)
                                                        ///< down to ~ns / ~μm of sat displacement.  Cost: one extra
                                                        ///< Neville orbit interp + clock interp + 1-2 ATX evaluations
                                                        ///< per sat per epoch (~15-20% overall per-epoch overhead).
                                                        ///< false disables the refinement pass entirely, for A/B
                                                        ///< comparison or when investigating artifacts that may be
                                                        ///< sensitive to the second-pass logic.  Independent of
                                                        ///< @c enable_troposphere and the antenna model: when this
                                                        ///< flag is true the refinement only adds whichever components
                                                        ///< (tropo, ATX) are individually enabled / wired in.
    };

    /**
     * @brief Configuration for automatic data download and local caching.
     *
     * When enabled, the application automatically downloads satellite orbit,
     * clock, bias, ERP and broadcast navigation products from CDDIS, and
     * optionally observation RINEX data.  Files already downloaded are
     * reused from the local cache.
     */
    struct DownloadConfig {
        bool enabled{ false };                       ///< Master enable for auto-download.
        std::filesystem::path data_root;             ///< Local cache root directory.
        std::string product_source{ "COD" };         ///< 3-char analysis centre prefix.
        std::string product_type{ "FIN" };            ///< Product latency: FIN, RAP, ULT.
        std::filesystem::path netrc_path;            ///< Path to .netrc file (empty = default).
        std::string station;                         ///< 4- or 9-char station name for RINEX download.
        std::string station_country{ "USA" };         ///< 3-char country code.
        int year{ 0 };                               ///< Observation year (0 = auto-detect).
        int doy{ 0 };                                ///< Observation day-of-year (0 = auto-detect).
        bool download_rinex{ false };                ///< Download observation RINEX from CDDIS.
        bool download_products{ true };              ///< Download SP3/CLK/BIA/ERP/BRDC.
        bool download_gim{ false };                  ///< Download the IONEX GIM (global ionosphere map).
        std::filesystem::path atx_path;              ///< Path to local ATX file (not downloaded).
        std::filesystem::path nc_path;               ///< Path to local ocean-loading NC file (internal mode: a relative path in the JSON is read under the data root). Empty: no grid.
        std::filesystem::path crx2rnx_path;          ///< Path to crx2rnx executable for Hatanaka decompression.
        bool keep_zip_after_unzip{ false };          ///< If true, keep the .gz after decompression. Default false (delete to save disk).
        bool atx_auto_refresh{ false };              ///< Opt-in: refresh igs20.atx from IGS at run start (shells out to scripts/refresh_atx.py). Default off for reproducibility.
        double atx_refresh_max_age_days{ 7.0 };      ///< Skip the network check when the local ATX is younger than this (per-run throttle). 0 = always check.
        std::string atx_refresh_url;                 ///< Optional ATX source URL override (empty = script default, files.igs.org/.../igs20.atx).
    };

    /**
     * @brief Configuration for spdlog file loggers and CSV trace outputs.
     *
     * Each flag switches one log file or trace CSV on.  A flag that the "logging" section
     * of the JSON config does not name is off: the loader reads every missing flag as
     * false, so a config names each output it wants.  The initial values below hold only
     * for a configuration that was never loaded from a file.
     */
    struct LoggingConfig {
        // --- spdlog file loggers (.log) ---
        bool enable_main_log{ true };              ///< logs/main_log.log
        bool enable_gnss_config{ true };            ///< logs/gnss_config.log
        bool enable_kalman_filter{ true };          ///< logs/kalman_filter.log
        bool enable_smoother{ true };               ///< logs/smoother.log
        bool enable_state_manager{ true };          ///< logs/state_manager.log
        bool enable_ppp_model{ true };              ///< logs/ppp_model.log
        bool enable_measurement_model{ true };      ///< logs/measurement_model.log
        bool enable_mw_slip_detector{ true };       ///< logs/mw_slip_detector.log
        bool enable_if_slip_detector{ true };       ///< logs/if_slip_detector.log
        bool enable_gf_slip_detector{ true };       ///< logs/gf_slip_detector.log
        bool enable_turbo_edit_resolver{ true };    ///< logs/turbo_edit_resolver.log
        bool enable_cycle_slip_manager{ true };     ///< logs/cycle_slip_manager.log
        bool enable_ambiguity_resolver{ true };     ///< logs/ambiguity_resolver.log
        bool enable_corrections{ true };            ///< logs/corrections.log
        bool enable_geometry{ true };               ///< logs/geometry.log
        bool enable_troposphere{ true };            ///< logs/troposphere.log
        bool enable_ionosphere{ true };             ///< logs/ionosphere.log
        bool enable_antenna{ true };                ///< logs/antenna.log
        bool enable_antenna_model{ true };          ///< logs/antenna_model.log
        bool enable_ocean_tide{ true };             ///< logs/ocean_tide.log
        bool enable_planetary_model{ true };        ///< logs/planetary_model.log
        bool enable_stochastic_model{ true };       ///< logs/stochastic_model.log
        bool enable_rinex_parser{ true };           ///< logs/rinex_parser.log
        bool enable_product_parser{ true };         ///< logs/product_parser.log
        bool enable_product_cache{ true };          ///< logs/product_cache.log
        bool enable_resolver{ true };               ///< logs/resolver.log
        bool enable_state_initializer{ true };      ///< logs/state_initializer.log
        bool enable_bssd_pivot_manager{ true };     ///< logs/bssd_pivot_manager.log
        bool enable_bssd_transform{ true };         ///< logs/bssd_transform.log
        bool enable_ppp_utils{ true };              ///< logs/ppp_utils.log
        bool enable_downloader{ true };             ///< logs/downloader.log
        bool enable_ntrip{ true };                  ///< logs/ntrip.log
        bool enable_rt_engine{ true };              ///< logs/rt_engine.log
        bool enable_imu{ true };                    ///< logs/imu.log

        // --- CSV trace files ---
        bool enable_state_trace{ true };            ///< logs/state_trace.csv
        bool enable_ambiguity_trace{ true };        ///< logs/ambiguity_trace.csv
        bool enable_ionosphere_trace{ true };       ///< logs/ionosphere_trace.csv
        bool enable_sat_bias_trace{ true };         ///< logs/sat_bias_trace.csv
        bool enable_code_bias_trace{ true };        ///< logs/code_bias_trace.csv (receiver DCB/IFB)
        bool enable_sat_status_trace{ true };       ///< logs/satellite_status_trace.csv
        bool enable_dop_trace{ true };              ///< logs/dop_trace.csv
        bool enable_residual_trace{ true };         ///< logs/measurement_residuals.csv
        bool enable_wls_trace{ true };              ///< logs/wls_trace.csv
        bool enable_smoother_trace{ true };         ///< logs/smoother_trace.csv
        bool enable_mw_slip_trace{ true };          ///< logs/mwwl_trace.csv
        bool enable_if_slip_trace{ true };          ///< logs/if_slip_trace.csv
        bool enable_gf_slip_trace{ true };          ///< logs/gf_slip_trace.csv
        bool enable_turbo_edit_trace{ true };       ///< logs/turbo_edit_trace.csv
        bool enable_windup_trace{ false };          ///< logs/windup_trace.csv (phase wind-up diagnostic; off by default)

        /**
         * @brief Concise per-epoch logging for the Kalman-filter logger.
         *
         * When @c true, the @c kalman_filter logger emits only the first
         * and last measurement-update pass within each epoch (regardless
         * of whether outliers were found); all intermediate rebuild
         * passes are suppressed.  This bounds the per-pass log volume
         * when tight phase noise and aggressive outlier rejection are in
         * use; the typical reduction is 5-10× on outlier-heavy runs.
         *
         * Pass-1 messages are written immediately at their original
         * level; intermediate passes are buffered into a per-pass slot
         * and discarded; the final pass's slot is replayed when the
         * caller signals end-of-epoch.  No call-site changes are needed:
         * the gate is implemented as a sink wrapper around the existing
         * @c kalman_filter sinks, applied at startup.
         */
        bool kalman_filter_concise_log{ false };

        /**
         * @brief Look up whether a given spdlog logger name is enabled.
         * @param name Logger name (e.g. "kalman_filter").
         * @return true if the logger should produce file output.
         */
        bool isLoggerEnabled(const std::string& name) const;

        /**
         * @brief Per-logger severity overrides parsed from JSON @c logging.levels.
         *
         * Map of logger name → LogLevel. Loggers absent from this map fall
         * back to the global level set in @c LogManager::initialize() (Info
         * by default). Disabled loggers (via the @c enable_X flags above)
         * take precedence over any entry here.
         *
         * Example JSON:
         * @code
         * "logging": {
         *   "levels": {
         *     "kalman_filter": "debug",
         *     "geometry": "warn",
         *     "ppp_model": "info"
         *   }
         * }
         * @endcode
         */
        std::map<std::string, LogLevel> per_logger_levels;
    };

} // namespace GnssProcessor
