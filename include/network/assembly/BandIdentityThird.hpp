#pragma once
/**
 * @file BandIdentityThird.hpp
 * @brief The second trigger of the band identity check: a third carrier says whether the two modelled ones are what the
 *        file calls them (Galileo; @c network.band_identity.third_band).
 *
 * ### Why a second trigger
 *
 * The first one (network/assembly/BandIdentity.hpp) reads the Doppler, and many stations write none on their second
 * band.  Nearly all of them track a third Galileo carrier.
 *
 * ### The figure
 *
 * With the phases in metres and g = (f1 / f)^2, two bands give the slant ionosphere, and the ionosphere predicts the
 * third band:
 *
 *     I = (L1 - L3) / (g3 - 1)          the ionosphere, from bands 1 and 3
 *     e = (L2 - L1) + (g2 - 1) I        band 2 less what bands 1 and 3 say it should be
 *
 * Geometry and clocks are in neither.  A cycle of wind-up, whose length differs by band, moves I by 82 mm and e by
 * 0.5 mm (E1, E5a, E5), so a sound column's e is steady, whatever the ionosphere does.  When the column carries another
 * signal, e follows the ionosphere: the slope d of -e on I is that signal's g less the column's (E6 in E5a: -0.275).
 *
 * A line of sight's values are kept as one unbroken stretch (@ref thirdBandAdd), and d is fitted over its last half
 * hour (@ref thirdBandSlope).  A satellite is judged when the stretch is ten minutes long and the fit is good enough.
 * A station fires at an epoch where three judged satellites are over the bound; it passes one where three or more are
 * judged and none is over.  No count of epochs comes on top: the window is the waiting time.
 *
 * The third band is E5 (RINEX digit 8) where the station has it, for E5 is the cleaner of the two, else E5b (digit 7).
 * Where it has both, E5b is read too, to tell which column is wrong (@ref thirdBandVerdict).
 *
 * ### What it cannot see
 *
 * A fault that spoils the code and leaves the phase; the first ten minutes of a station, and of a resumed run; a column
 * that carries E5, whose frequency is too close; a line of sight whose ionosphere hardly changes.
 *
 * The numbers are constants of @ref NetworkBandIdentityConfig, the bound is a key.  The third phase is read from the
 * epoch's records: nothing is written into them, and no model row uses it (the slip layer's raw tiers read it too).
 */

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/GnssTypes.hpp"      // System

namespace GnssProcessor {

    struct NetworkBandIdentityConfig;   // config/BandIdentityConfig.hpp
    struct RinexObservation;            // rinex/RinexParser.hpp

    /// The constellation the third-band trigger judges.  GPS is left to the Doppler: the L5 of its older satellites
    /// drifts against L1 and L2, and a failing GPS parks the whole station.
    inline constexpr System kThirdBandSystem = System::Galileo;

    /// One line of sight at one epoch.
    struct ThirdBandPair {
        double iono_m{ 0.0 };     ///< I, the slant ionosphere (m, with the phases' constant).
        double excess_m{ 0.0 };   ///< e, the second band less what the other two say (m, with a constant).
    };

    /**
     * @brief One line of sight's pair (I, e) from its three phases.
     * @param obs    The satellite's record of the epoch.
     * @param phase1 The first modelled band's phase signal ("L1C").
     * @param phase2 The second's ("L5Q").
     * @param phase3 The third band's ("L8Q").
     * @return The pair; none when a phase is missing, zero or not finite, or a frequency is unknown.
     */
    std::optional<ThirdBandPair> thirdBandPair(const RinexObservation& obs, const std::string& phase1,
                                               const std::string& phase2, const std::string& phase3);

    /// A pair kept for the fit.
    struct ThirdBandSample {
        double        t_s{ 0.0 };   ///< Its epoch (continuous GPS seconds).
        ThirdBandPair pair;         ///< The pair.
    };

    /// One line of sight's unbroken stretch on one third band: the last half hour of it.
    struct ThirdBandStretch {
        std::string                 signals;   ///< The three phase signals it was read from.
        std::deque<ThirdBandSample> samples;   ///< The kept pairs, oldest first.
    };

    /// A station's stretches, by the third band's RINEX digit and the satellite.
    using ThirdBandStore = std::map<std::pair<char, std::string>, ThirdBandStretch>;

    /**
     * @brief Add one epoch's pair to a stretch.
     *
     * The stretch ends, and this pair begins another, when the signals change, when the last kept pair is older than
     * @c kThirdGapS, or when e or I has stepped from it by more than @c kThirdStepExcessM or @c kThirdStepIonoM.  A pair
     * is kept at most every @c kThirdSampleS, so the stretch is as long at every data rate; one that is not kept still
     * ends the stretch.
     *
     * @param stretch The stretch.  // written
     * @param signals The three phase signals, as one text.
     * @param t_s     The epoch (continuous GPS seconds).
     * @param pair    The pair.
     */
    void thirdBandAdd(ThirdBandStretch& stretch, const std::string& signals, double t_s, const ThirdBandPair& pair);

    /// The fit of one stretch.
    struct ThirdBandSlope {
        double d{ 0.0 };       ///< The slope of -e on I: the column's g less the one of its name (0: sound).
        double sigma{ 0.0 };   ///< Its standard deviation.
        /// @return True when the fit is good enough to judge the satellite.
        bool judged() const;
    };

    /**
     * @brief Fit a stretch.
     * @param stretch The stretch.
     * @return The slope; none when the stretch is shorter than @c kThirdMinS, or the ionosphere does not change in it.
     */
    std::optional<ThirdBandSlope> thirdBandSlope(const ThirdBandStretch& stretch);

    /// What one epoch says of one third band at a station.
    struct ThirdBandReading {
        char   digit{ 0 };    ///< The third band's RINEX digit ('8' E5, '7' E5b; 0: none read).
        int    up{ 0 };       ///< Satellites with the three phases.
        int    judged{ 0 };   ///< Of them, those judged.
        int    over{ 0 };     ///< Of those, the ones whose |d| is over the bound.
        double d3{ 0.0 };     ///< The third largest |d| of the judged (0 with fewer than three).

        /// @return True when the station fires: three judged satellites over the bound.
        bool fires() const;
        /// @return True when the station passes: three or more judged, none over the bound.
        bool passes() const;
    };

    /// What one epoch says by a station's third bands.
    struct ThirdBandStation {
        ThirdBandReading main;    ///< E5 where the station has it at this epoch, else E5b.
        ThirdBandReading other;   ///< E5b beside E5 (digit 0: the station has one third band).
    };

    /**
     * @brief Read a station's third bands at one epoch.
     * @param store  The station's stretches.  // written
     * @param recs   The constellation's records of the epoch.
     * @param phases The two modelled phase signals, by band digit (fewer than two: nothing is read).
     * @param t_s    The epoch (continuous GPS seconds).
     * @param cfg    The settings.
     * @return The readings.
     */
    ThirdBandStation thirdBandStation(ThirdBandStore& store, const std::vector<const RinexObservation*>& recs,
                                      const std::vector<std::string>& phases, double t_s,
                                      const NetworkBandIdentityConfig& cfg);

    /// What the third-band trigger says of the two modelled bands at one epoch.
    enum class BandIdentityThird {
        Silent,    ///< Nothing.
        Pass,      ///< They are sound.
        Fire,      ///< One of them is wrong.
        Cleared,   ///< The station fires, and another witness says they are sound: the third column is the wrong one.
    };

    /// @ref BandIdentityThird with its witness.
    struct ThirdBandVerdict {
        BandIdentityThird says{ BandIdentityThird::Silent };   ///< The verdict.
        /// The witness, at Fire and Cleared: "doppler", "E5b", or "not_told" (a fire no witness confirms or denies).
        const char* witness{ "" };
    };

    /**
     * @brief Which band is wrong, at an epoch.
     *
     * A fire says that one of three columns is wrong.  Bands 1 and 2 are cleared when the Doppler trigger judges the
     * station at that epoch and passes it, or when the station's other third band passes: the third column is wrong,
     * which the network does not use.  Otherwise a fire stands, also where no witness can speak.
     *
     * @param bands          The readings.
     * @param doppler_judged Satellites the Doppler trigger judged at the epoch (0 when it is off).
     * @param doppler_failed Of them, those that failed.
     * @return The verdict.
     */
    ThirdBandVerdict thirdBandVerdict(const ThirdBandStation& bands, int doppler_judged, int doppler_failed);

    /// @param digit A third band's RINEX digit.  @return Its name ("E5", "E5b"; "none").
    const char* thirdBandName(char digit);

    /// One station's third band over the run: part of the report's row.
    struct ThirdBandTally {
        char      digit{ 0 };             ///< The third band last read.
        long long epochs_judged{ 0 };     ///< Epochs with three or more judged.
        double    d3_max{ 0.0 };          ///< The largest third-largest |d|.
        double    d3_max_tow{ -1.0 };     ///< Its epoch (GPS time of week, s; -1: none).
        long long epochs_fired{ 0 };      ///< Epochs at which the station fired.
        long long epochs_cleared{ 0 };    ///< Of them, those at which bands 1 and 2 were cleared (reported only).
        double    first_fire_tow{ -1.0 }; ///< The first firing epoch (GPS time of week, s; -1: none).
        double    last_fire_tow{ -1.0 };  ///< The last firing epoch (GPS time of week, s; -1: none).
        long long parks{ 0 };             ///< The parking edges this trigger made.
    };

} // namespace GnssProcessor
