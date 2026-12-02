#pragma once

/**
 * @file ProductTypes.hpp
 * @brief Plain-data records for orbit, clock, antenna, bias, ERP, ocean tide, and Sun ephemeris products.
 *
 * Read by @c ProductParser, cached by @c ProductCache, consumed by
 * @c PppModel and @c GnssCorrections.  No behavior: only the shapes the
 * product loaders fill in and the model layers query.  Each type carries
 * enough metadata (timestamp, validity window where applicable) for the
 * cache to interpolate or look up by epoch.
 *
 * @c ClockRefSignals + @c ClockRefMap describe the per-system
 * iono-free reference signal pair that satellite clocks are estimated
 * against.  The BIA file's DESCRIPTION block populates them so the
 * uncombined PPP-RTK measurement model can compute the GF-IF
 * coefficients per signal.
 */

#include "math/TimeUtils.hpp"
#include <Eigen/Dense>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

    /**
     * @brief Satellite orbit solution (position and velocity) at a time.
     *
     * Holds ephemeris or precise-orbit outputs, or propagation results.
     */
    struct OrbitData {
        std::string satellite;                       /**< Satellite identifier */
        GnssTime time;                               /**< Epoch of the orbit data */
        Eigen::Vector3d position;                    /**< Satellite ECEF position (meters) */
        Eigen::Vector3d velocity;                    /**< Satellite ECEF velocity (meters/second) */
        bool position_valid{ false };                /**< True if position has been computed/validated */
        bool velocity_valid{ false };                /**< True if velocity has been computed/validated */
        int  iode{ -1 };                             /**< Issue of Data, Ephemeris (broadcast-nav only).
                                                          -1 = unknown / not from broadcast (e.g. SP3-derived).
                                                          Used by the SSR-overlay path to ensure the correction
                                                          applies to the same ephemeris baseline. */
        float accuracy_sigma_m{ 0.0f };              /**< Orbit position accuracy 1-sigma (meters), derived
                                                          from the SP3 per-satellite accuracy exponent (the
                                                          '++' header block, sigma = 2^acc mm) or, when present,
                                                          the per-record SP3-c/d position std-dev exponents.
                                                          0.0 = not present / unknown; trigSvdInterp treats a
                                                          zero (or all-equal) sigma set as a uniform unit weight,
                                                          so the SP3 interpolation is unweighted in that case.
                                                          Kept with the other fields by the parsed-product disk
                                                          cache (ProductDiskCache); a field added to this struct
                                                          is added to that cache's record layout too, with its
                                                          format version raised. */
    };

    /**
     * @brief Satellite clock data covering an interval or epoch.
     */
    struct ClockData {
        std::string satellite;                       /**< Satellite identifier */
        GnssTime time;                               /**< Epoch of the clock sample */
        GnssTime start_time;                         /**< Validity interval start */
        GnssTime end_time;                           /**< Validity interval end */
        double clock_bias{ 0.0 };                    /**< Satellite clock bias (seconds or converted to meters as used) */
        double clock_bias_sigma{ 0.0 };              /**< Reported bias σ (s) from AS record (col 2 of NV pair). 0 if not present. */
        double clock_rate{ 0.0 };                    /**< Satellite clock rate / drift (s/s) from AS continuation line.
                                                          Typically present only at coarse-cadence epochs (e.g. every 5 min
                                                          in many IGS Final products).  Use @c has_rate to discriminate. */
        double clock_rate_sigma{ 0.0 };              /**< Reported rate σ (s/s) from AS continuation line.  0 if not present. */
        bool   has_rate{ false };                    /**< True iff @c clock_rate was read from a valid AS continuation line. */
        int    iode{ -1 };                           /**< IODE of the broadcast ephemeris record this sample
                                                          was generated from.  -1 = unknown / not from broadcast
                                                          (e.g. CLK-derived).  Used by the SSR-overlay path
                                                          to keep clock corrections paired with the right
                                                          broadcast baseline. */
    };

    /**
     * @brief Antenna metadata including phase center offsets and variations.
     *
     * The maps use signal or frequency keys (e.g. "L1", "L2") to store PCO/PCV values.
     */
    struct AntennaData {
        std::string type;                            /**< Antenna model/type string */
        std::map<std::string, Eigen::Vector3d> pco;  /**< Phase center offsets for each frequency (meters) */
        std::map<std::string, std::vector<std::vector<double>>> pcv; /**< Phase center variation grid for each frequency */
        double dazi{ 0.0 };                          /**< Azimuth spacing for PCV grid (degrees) or metadata */
        double dzen{ 0.0 };                          /**< Zenith spacing for PCV grid (degrees) or metadata */
        double zen1{ 0.0 };                          /**< Start zenith/nadir angle for PCV grid (degrees) */
        GnssTime valid_from;                         /**< Start validity for antenna model */
        GnssTime valid_until;                        /**< End validity for antenna model */
    };

    /**
     * @brief Receiver or satellite bias entry (e.g. code-phase biases).
     */
    struct BiasData {
        std::string satellite;                       /**< Satellite identifier or receiver id */
        std::string signal;                          /**< Signal type (e.g. "L1", "C1") this bias applies to */
        double bias{ 0.0 };                          /**< Bias value (units depend on use; e.g. meters) */
        double std_dev;                              /**< Standard deviation of the bias */
        GnssTime start_time;                         /**< Validity interval start */
        GnssTime end_time;                           /**< Validity interval end */
    };

    /**
     * @brief Receiver bias entry from a SINEX_BIAS file (OSB or DSB record with a
     *        non-empty STATION field).
     *
     * External receiver DCBs are the final rung of the EXT-CB ladder (item 0b,
     * docs/record/SPEC_level_information_budget.md §17): they are the one soft-bias
     * absorber the network cannot determine by itself, and the S2H verdict found
     * the a₀₀ anchor's authority insufficient in both carry postures, which makes
     * this record class the blocker for the level endpoint.  The parser keeps
     * every station-bearing line instead of skipping it.  COD MGX OSB files carry
     * such lines with 4-char stations and a 1-char PRN field; COD's GPS receiver
     * OSBs are 0.0000 by convention, because their receiver group delay lives in
     * the receiver clock.  The CAS MGEX DCB product publishes the nonzero receiver
     * DCBs as DSB records.
     *
     * The records are parsed and stored only; nothing consumes them yet.  The
     * estimation rung (pinning receiver DCB states to product values) is a
     * separate default-off change with its own A/B, gated on the CAS product being
     * on disk.
     */
    struct ReceiverBiasData {
        std::string station;                         /**< Receiver/station id as written (4-char COD MGX, up to 9-char SINEX). */
        char        constellation{ '?' };            /**< System char from the record's PRN field, else its SVN field, else '?' ('G','E','R','C','J','?'). */
        std::string signal;                          /**< First (or only, for OSB) observation code, e.g. "C1C". */
        std::string signal2;                         /**< Second observation code; non-empty iff this is a DSB (bias = signal − signal2). */
        double      bias{ 0.0 };                     /**< Bias in meters (converted from ns like the satellite path). */
        double      std_dev{ 0.0 };                  /**< Standard deviation in meters. */
        GnssTime    start_time;                      /**< Validity interval start */
        GnssTime    end_time;                        /**< Validity interval end */
        bool        is_dsb{ false };                 /**< true = DSB (differential) record; false = OSB (observable-specific). */
    };

    /**
     * @brief Satellite clock reference observable pair parsed from the BIA DESCRIPTION block.
     *
     * The satellite clock for each GNSS system is estimated from an ionosphere-free
     * combination of two specific code signals (e.g. C1W+C2W for GPS).  In uncombined
     * PPP-RTK mode the receiver hardware delay for each signal relative to this IF
     * combination is parameterised using geometry-free ionosphere-free (GF-IF)
     * coefficients.  This struct stores the two reference signal codes so the
     * measurement model can compute the correct coefficients.
     */
    struct ClockRefSignals {
        std::string sig1;                            /**< First reference code signal (e.g. "C1W") */
        std::string sig2;                            /**< Second reference code signal (e.g. "C2W") */
    };

    /** Per-system satellite clock reference observables (system char 'G','E',… -> pair). */
    using ClockRefMap = std::map<char, ClockRefSignals>;

    /**
     * @brief Earth rotation / pole correction parameters (ERP) at an epoch.
     */
    struct ErpData {
        GnssTime time;                               /**< Epoch of ERP values */
        double xp{ 0.0 };                            /**< Pole position X (arcseconds or radians depending on usage) */
        double yp{ 0.0 };                            /**< Pole position Y (arcseconds or radians depending on usage) */
        double ut1_utc{ 0.0 };                       /**< UT1-UTC correction (seconds) */
        double dX{ 0.0 };                            /**< CIP celestial-pole offset dX (arcseconds). From IERS finals2000A;
                                                          absent in standard IGS .ERP files, so defaults to 0.  Consumed only
                                                          by the CIO frame transform (Planetary::celestialToTerrestrial). */
        double dY{ 0.0 };                            /**< CIP celestial-pole offset dY (arcseconds). See dX. */
    };

    /**
     * @brief Ocean tide displacement for a receiver at a given time.
     */
    struct OceanTideData {
        GnssTime time;                               /**< Epoch of the ocean tide correction */
        Eigen::Vector3d displacement;                /**< Displacement vector to apply (meters) */
    };

} // namespace GnssProcessor
