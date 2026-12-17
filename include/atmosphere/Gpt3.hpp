#pragma once

/**
 * @file Gpt3.hpp
 * @brief Global Pressure and Temperature 3 (GPT3) empirical model.
 *
 * Provides station pressure and temperature lookups from the 5° GPT3 grid
 * (Landskron & Boehm 2018), an alternative to the standard-atmosphere
 * assumption (fixed 1013.25 mbar / 288.15 K at sea level) for the Saastamoinen
 * zenith hydrostatic delay, plus the VMF3 "a" coefficients.  The grid is a
 * single ASCII file (@c gpt3_5.grd, 36 latitudes × 72 longitudes, 64
 * parameters per cell) obtained from https://vmf.geo.tuwien.ac.at/codes/.
 *
 * Reference:
 *   Landskron, D., and J. Boehm (2018), VMF3/GPT3: refined discrete and
 *   empirical troposphere mapping functions, J. Geod., 92(4), 349–360.
 */

#include "logging/LogManager.hpp"
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace GnssProcessor {

    /**
     * @class Gpt3
     * @brief GPT3 5° empirical pressure/temperature lookup.
     *
     * Loads the GPT3 5° grid once and answers @c query() calls for any
     * station position and day-of-year.  Pressure is reduced from the
     * grid's orthometric reference height @c Hs to the station's
     * orthometric height (ellipsoidal height minus grid undulation)
     * with the exponential form of the GPT2 / GPT3 reference code, whose
     * scale height follows the cell's virtual temperature; temperature is
     * reduced with the grid's seasonally-varying lapse rate @c dT.
     *
     * The implementation returns pressure, temperature and the VMF3
     * hydrostatic and wet "a" coefficients (@c query()), and the climatological
     * zenith wet delay from the grid's water-vapour pressure, water-vapour
     * decrease factor (lambda) and weighted-mean temperature by Askne and
     * Nordius (@c queryWet()).  The same file also carries tropospheric
     * gradients; these can be added without changing the grid load.
     */
    class Gpt3 {
    public:
        /**
         * @brief Output of a successful @c query().
         *
         * @c a_h and @c a_w are the bilinearly interpolated, harmonic
         * VMF mapping-function "a" coefficients at the station's lat/lon
         * and DOY.  They are filled even when the Saastamoinen ZHD path
         * does not use them, so the same query call can drive both the
         * a priori P/T and the VMF3 mapping function in a single pass.
         */
        struct Result {
            double pressure_mbar;  /**< Total pressure at station, mbar. */
            double temperature_K;  /**< Temperature at station, Kelvin. */
            double a_h;            /**< VMF hydrostatic mapping "a" coefficient (dimensionless, about 1.2e-3). */
            double a_w;            /**< VMF wet mapping "a" coefficient (dimensionless, about 0.55e-3). */
        };

        /**
         * @brief Output of a successful @c queryWet(): the climatological water vapour at a station.
         *
         * Each value is the bilinear interpolation of the four corners' values, as in the
         * published GPT3 code (gpt3_5_fast.m): the water-vapour pressure is reduced to the
         * station's height at each corner, lambda and the mean temperature are not reduced.
         */
        struct WetResult {
            double e_hPa;   /**< Water-vapour pressure at the station, hPa. */
            double Tm_K;    /**< Weighted-mean temperature of the water vapour, Kelvin. */
            double lambda;  /**< Water-vapour decrease factor (dimensionless, about 2 to 4). */
            double zwd_m;   /**< Zenith wet delay from the three by @c askneNordiusZwd(), metres. */
        };

        /**
         * @brief Default-construct an empty (unloaded) model.
         *
         * @c isLoaded() returns false until @c load() succeeds.
         */
        Gpt3() = default;

        /**
         * @brief Load the 5° grid from the given file.
         *
         * Parses an ASCII @c gpt3_5.grd: one header line starting with '%',
         * followed by 36 × 72 = 2592 data rows of 64 whitespace-separated
         * values each (blank lines are skipped).  Rows iterate
         * longitude-fastest from (lat = 87.5, lon = 2.5) southwards/eastwards
         * in 5° steps.
         *
         * The file stores the VMF3 hydrostatic and wet "a" coefficients
         * multiplied by 1000 (a_h a0 of about 1.2 for a physical 1.2e-3).  The
         * load converts them, so @c query() returns the physical values.  A row
         * whose a_h a0 lies outside [0.8, 1.8] or whose a_w a0 lies outside
         * [0.2, 1.2] in the file's units is refused, because a file in other
         * units would otherwise return coefficients off by orders of magnitude.
         *
         * @param grid_file Filesystem path to @c gpt3_5.grd.
         * @param log_mgr   Logger used to report load progress / errors.
         * @return @c true if the grid loaded successfully (full 2592
         *         cells with no parse failures and every coefficient in range),
         *         @c false otherwise.  On failure the instance is left empty and
         *         unloaded (@c isLoaded() false), including an instance that
         *         held a grid before the call.
         */
        bool load(const std::filesystem::path& grid_file, LogManager& log_mgr);

        /**
         * @brief The grid of one file, read once per process and shared read-only.
         *
         * Every station model of a network run reads the same grid file.  The first call
         * for a file loads it with @c load(); later calls for the same path return the same
         * grid without reading the file again.  @c query() is const, so the shared grid is
         * safe to read from any number of models and threads.  The cache is the one owner of
         * the loaded grids; it is guarded by a mutex and lives until the process ends.
         *
         * @param grid_file Filesystem path to @c gpt3_5.grd (the cache key, as given).
         * @param log_mgr   Logger used by the one @c load() of each file.
         * @return The loaded grid, or @c nullptr when the file failed to load (a failed
         *         file is not read again: every later call returns @c nullptr at once).
         */
        static std::shared_ptr<const Gpt3> shared(const std::filesystem::path& grid_file,
                                                  LogManager& log_mgr);

        /**
         * @brief @c true once @c load() has populated the grid.
         * @return True after a successful @c load(); false before any load or after a failed one.
         */
        bool isLoaded() const { return loaded_; }

        /**
         * @brief Look up pressure, temperature and VMF3 coefficients at a station.
         *
         * Combines four-corner bilinear interpolation in latitude /
         * longitude with annual + semi-annual harmonic evaluation in
         * day-of-year, then reduces each corner's pressure and temperature
         * from the grid's orthometric reference height @c Hs to the
         * station's orthometric height (ellipsoidal height minus geoid
         * undulation), @c dh = h_ortho - Hs:
         *   P = P0 exp(-g M_d dh / (R Tv)),  Tv = T0 (1 + 0.6077 Q),
         *   T = T0 + dT dh,
         * with @c g = 9.80665 m/s^2, @c M_d = 28.965e-3 kg/mol,
         * @c R = 8.3143 J/(mol K), and @c T0, @c Q, @c dT the cell's
         * temperature, specific humidity and lapse rate (Lagler et al. 2013,
         * kept by GPT3).  The VMF3 coefficients have no height reduction.
         *
         * Latitudes outside [-87.5°, 87.5°] are clamped to the edge
         * row; longitudes are wrapped into [0°, 360°).
         *
         * @param lat_deg            Geodetic latitude in degrees.
         * @param lon_deg            Geodetic longitude in degrees (any
         *                           range; normalized internally).
         * @param h_ellipsoidal_m    Station ellipsoidal height (meters).
         * @param doy                Fractional day-of-year
         *                           (1.0 = 1 Jan 00:00 UTC).
         * @param[out] out           Populated with pressure (mbar),
         *                           temperature (K), @c a_h and @c a_w
         *                           on success.
         * @return @c true on success, @c false if the model is unloaded
         *         or the inputs are not finite.
         */
        bool query(double lat_deg, double lon_deg, double h_ellipsoidal_m, double doy,
                   Result& out) const;

        /**
         * @brief Look up the climatological water vapour and zenith wet delay at a station.
         *
         * The same four corners and harmonics as @c query().  At each corner the
         * water-vapour pressure at the grid height, e0 = Q p0 / (0.622 + 0.378 Q), is
         * reduced to the station's height as e = e0 (p / p0)^(lambda + 1), with p the
         * pressure reduced as in @c query() (Askne and Nordius 1987, eq. 14, as in the
         * published gpt3_5_fast.m).  e, the mean temperature Tm and lambda are then
         * interpolated bilinearly, and the zenith wet delay follows from
         * @c askneNordiusZwd().
         *
         * @param lat_deg          Geodetic latitude in degrees.
         * @param lon_deg          Geodetic longitude in degrees (any range).
         * @param h_ellipsoidal_m  Station ellipsoidal height (meters).
         * @param doy              Fractional day-of-year (1.0 = 1 Jan 00:00 UTC).
         * @param[out] out         Populated on success.
         * @return @c true on success, @c false if the model is unloaded, the inputs are
         *         not finite, or the result is not finite and positive.
         */
        bool queryWet(double lat_deg, double lon_deg, double h_ellipsoidal_m, double doy,
                      WetResult& out) const;

        /**
         * @brief The zenith wet delay of Askne and Nordius (1987), as in the published asknewet.m.
         *
         *   zwd = 1e-6 (k2' + k3 / Tm) Rd / ((lambda + 1) g) e,
         *
         * with k2' = k2 - k1 Mw / Md (k1 = 77.604 K/hPa, k2 = 64.79 K/hPa, Mw = 18.0152,
         * Md = 28.9644), k3 = 377600 K^2/hPa, Rd = 8.3143 / 28.965e-3 J/(kg K) and
         * g = 9.80665 m/s^2.
         *
         * @param e_hPa   Water-vapour pressure, hPa.
         * @param Tm_K    Weighted-mean temperature of the water vapour, Kelvin.
         * @param lambda  Water-vapour decrease factor.
         * @return The zenith wet delay in metres (about 0.10 m for e = 10 hPa, Tm = 270 K,
         *         lambda = 3).
         */
        static double askneNordiusZwd(double e_hPa, double Tm_K, double lambda);

        /**
         * @brief Read the first 64 values of one grid data row; the one row reader of @c load().
         *
         * Two paths, one result.  When the row holds at least 64 tokens (split at the whitespace
         * of the classic locale: space, tab, LF, VT, FF, CR) and each of the first 64 is at most
         * 32 characters, read whole by @c std::from_chars, and zero or normal in value, those 64
         * values are taken from @c std::from_chars.  Any other row (fewer than 64 tokens, a token
         * @c std::from_chars does not read whole, a sign '+', "nan", "inf", hex, an out-of-range
         * or subnormal value, a longer token) is read for that row by the stream code @c load()
         * has always used: an @c std::istringstream over the line, up to 64 extractions, stopping
         * at the first that fails.  Tokens after the 64th are read by neither path.
         *
         * @param line         One data row of @c gpt3_5.grd (not the header, not empty).
         * @param[out] v       The row's values in file order and units; on @c true all 64 are
         *                     set, on @c false the first @p *columns_read are, the rest are
         *                     unspecified.
         * @param[out] columns_read  Optional: the number of values read (64 on @c true).
         * @return @c true when 64 values were read (by either path); @c false when the stream
         *         path read fewer.  @c load() refuses the file on a @c false row, as it always
         *         has: it logs the row number and the column count, leaves the instance empty
         *         and unloaded and returns @c false.
         */
        static bool parseRow(const std::string& line, double (&v)[64], int* columns_read = nullptr);

    private:
        static constexpr int N_LAT = 36;        /**< Latitude grid count (5° × 36 = 180°). */
        static constexpr int N_LON = 72;        /**< Longitude grid count (5° × 72 = 360°). */
        static constexpr double LAT_FIRST = 87.5;   /**< Northernmost grid latitude (deg). */
        static constexpr double LON_FIRST = 2.5;    /**< Westernmost grid longitude (deg). */
        static constexpr double LAT_STEP = 5.0;     /**< Latitude spacing (deg). */
        static constexpr double LON_STEP = 5.0;     /**< Longitude spacing (deg). */

        /** @brief The four grid corners around a station and its bilinear fractions. */
        struct Bracket {
            int    i_lat{0};       /**< Row of the northern corners. */
            int    i_lon{0};       /**< Column of the western corners. */
            int    i_lon_next{0};  /**< Column of the eastern corners (wraps at 360°). */
            double f_lat{0.0};     /**< Fraction from the northern to the southern row. */
            double f_lon{0.0};     /**< Fraction from the western to the eastern column. */
        };

        /**
         * @brief The corners of @c query() and @c queryWet(): latitudes clamped to the
         *        edge rows, longitudes wrapped into [0°, 360°).
         */
        static Bracket bracketOf(double lat_deg, double lon_deg);

        /**
         * @brief Per-cell parameters used by the query.
         *
         * Only the columns needed for pressure, temperature, the VMF3
         * "a" coefficients and the water vapour are retained (specific humidity
         * enters the pressure reduction through the virtual temperature and the
         * water-vapour pressure); the gradient columns are parsed and discarded,
         * so the file is read in its published format.
         */
        struct Cell {
            double p[5];   /**< Pressure harmonic (a0, A1, B1, A2, B2) in Pa. */
            double T[5];   /**< Temperature harmonic (a0, A1, B1, A2, B2) in K. */
            double Q[5];   /**< Specific humidity harmonic in g/kg, as stored in the file. */
            double dT[5];  /**< Temperature lapse-rate harmonic in K/km. */
            double undu;   /**< Geoid undulation at grid cell (m). */
            double Hs;     /**< Orthometric grid height (m). */
            double a_h[5]; /**< VMF hydrostatic "a" harmonic (dimensionless, file value x 1e-3). */
            double a_w[5]; /**< VMF wet "a" harmonic (dimensionless, file value x 1e-3). */
            double la[5];  /**< Water-vapour decrease factor (lambda) harmonic (dimensionless). */
            double Tm[5];  /**< Weighted-mean temperature harmonic in K. */
        };

        /**
         * @brief Evaluate the 5-coefficient annual + semi-annual harmonic.
         *
         * @c V(doy) = a0 + A1 cos(ω) + B1 sin(ω) + A2 cos(2ω) + B2 sin(2ω)
         * with @c ω = 2π × doy / 365.25.
         */
        static double harmonic(const double coeffs[5], double doy);

        /** @brief Flat row-major store: index = lat_idx × N_LON + lon_idx. */
        std::vector<Cell> cells_;
        bool loaded_{ false };
    };

} // namespace GnssProcessor
