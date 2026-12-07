#pragma once
/**
 * @file BandIdentityConfig.hpp
 * @brief The check of a station's band identity at the network's input (the @c network.band_identity.* keys).
 *
 * Held in its own header, behind a pointer in @c NetworkConfig, so that a change to these keys or their defaults
 * recompiles the loader, the check and its test, not every reader of the network section.  Read by
 * @c network/assembly/BandIdentity.
 */
#include <memory>

namespace GnssProcessor {

    /// What the network does with a station's constellation whose second band is not what its file says.
    enum class BandIdentityResponse {
        Off,    ///< Nothing: the check is an instrument.
        Park,   ///< The constellation's records leave the network at that station until it reads sound again.
    };

    /**
     * @brief Settings of the band identity check.
     *
     * A carrier's Doppler is proportional to its frequency, so the ratio of a satellite's Doppler on two bands is the
     * ratio of the two frequencies.  A receiver that writes another band's measurements in a band's columns shows
     * that band's ratio instead (Galileo E6 in the E5a columns: 0.8117 where E5a gives 0.7468).  The two spans are in
     * seconds, so they mean the same at every data rate.  The keys default to the check being off, and to the numbers
     * read on 259 station-days of 2026 without a fault.
     *
     * A second trigger, for Galileo, does not need the Doppler: a third carrier says whether the two modelled ones are
     * what the file calls them (network/assembly/BandIdentityThird.hpp).  @c trace and @c response act on whichever
     * triggers are on.
     */
    struct NetworkBandIdentityConfig {
        /// @c network.band_identity.trace (default false): judge every line of sight, write an event where one starts
        /// or stops failing, and report the stations at the run's end.  Changes nothing in the solve.
        bool trace{ false };
        /// @c network.band_identity.response: @c "off" (default) or @c "park".  Park judges as @c trace does.
        BandIdentityResponse response{ BandIdentityResponse::Off };
        /// @c network.band_identity.doppler_bound (default 0.03): a line of sight fails above this absolute difference
        /// between its ratio of Dopplers and the ratio of the two frequencies.
        double doppler_bound{ 0.03 };
        /// @c network.band_identity.min_doppler_hz (default 300 Hz): a line of sight whose first-band Doppler is
        /// smaller is not judged.
        double min_doppler_hz{ 300.0 };
        /// @c network.band_identity.fail_span_s (default 90 s): a constellation is parked at a failing epoch when its
        /// unbroken run of failing epochs began at least this long ago.
        double fail_span_s{ 90.0 };
        /// @c network.band_identity.return_span_s (default 600 s): a parked constellation returns when its unbroken
        /// run of clean epochs began at least this long ago.
        double return_span_s{ 600.0 };
        /// @c network.band_identity.doppler (default true): the Doppler trigger.
        bool doppler{ true };
        /// @c network.band_identity.third_band (default false): the third-band trigger (Galileo).
        bool third_band{ false };
        /// @c network.band_identity.third_band_bound (default 0.12): a satellite is over the bound when its second band's
        /// ionospheric factor is further than this from the one of its name.  The largest third-largest one on 436
        /// station-days without a fault is 0.049; Galileo E6 in the E5a columns gives 0.275.
        double third_band_bound{ 0.12 };

        // The third-band trigger's constants.
        static constexpr double kThirdWindowS = 1800.0;       ///< The fit reads the last this many seconds of a stretch.
        static constexpr double kThirdMinS = 600.0;           ///< A shorter stretch is not judged (s).
        static constexpr double kThirdSampleS = 30.0;         ///< A pair is kept at most this often (s).
        static constexpr double kThirdGapS = 45.0;            ///< A longer gap ends the stretch (s): at 30 s, one missing epoch.
        static constexpr double kThirdStepExcessM = 0.05;     ///< A larger step of e ends the stretch (m).
        static constexpr double kThirdStepIonoM = 0.15;       ///< A larger step of I ends the stretch (m).
        static constexpr double kThirdSigmaFloorM = 0.005;    ///< The fit's residual is at least this (m).
        static constexpr double kThirdSigmaMax = 0.03;        ///< A satellite whose slope is less certain is not judged.
        static constexpr int    kThirdSats = 3;               ///< Satellites that make a station fire, or pass.

        /// @return True when the check runs, as an instrument or with its response.
        bool armed() const { return trace || response != BandIdentityResponse::Off; }
        /// @return True when the check reads the Doppler columns.
        bool readsDoppler() const { return armed() && doppler; }
        /// @return True when a failing constellation is parked.
        bool parks() const { return response == BandIdentityResponse::Park; }
    };

    /**
     * @brief The settings behind the network section's pointer.
     * @param p The pointer (null in a configuration without a network section).
     * @return The settings; the defaults (off) when @p p is null.
     */
    inline const NetworkBandIdentityConfig&
    bandIdentityConfig(const std::shared_ptr<const NetworkBandIdentityConfig>& p) {
        static const NetworkBandIdentityConfig off;
        return p ? *p : off;
    }

} // namespace GnssProcessor
