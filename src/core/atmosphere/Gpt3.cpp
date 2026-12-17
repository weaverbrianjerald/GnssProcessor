/**
 * @file Gpt3.cpp
 * @brief Implementation of the GPT3 5° empirical pressure/temperature model.
 *
 * Implements:
 *  - ASCII grid load (1 header line + 2592 data rows, 64 columns each).  The VMF3
 *    "a" coefficients are stored x1000 in the file and are returned unscaled.  A
 *    failed load leaves the instance empty and unloaded.
 *  - Annual + semi-annual harmonic evaluation per cell.
 *  - Bilinear lat/lon interpolation with longitude wrap-around.
 *  - Exponential pressure reduction with the cell's virtual temperature, as in
 *    the GPT2 / GPT3 reference code, and linear temperature lapse, from the grid
 *    orthometric reference height to the station's orthometric height.
 *
 * References:
 *   Landskron, D., and J. Boehm (2018), VMF3/GPT3: refined discrete and
 *   empirical troposphere mapping functions, J. Geod., 92(4), 349–360.
 *   Lagler, K., M. Schindelegger, J. Boehm, H. Krasna, and T. Nilsson (2013),
 *   GPT2: Empirical slant delay model for radio space geodetic techniques,
 *   Geophys. Res. Lett., 40, 1069–1073 (the pressure reduction GPT3 keeps).
 */

#include "atmosphere/Gpt3.hpp"
#include "common/Constants.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <system_error>

namespace GnssProcessor {

    namespace {
        // Number of whitespace-separated columns per data row in gpt3_5.grd.
        constexpr int N_COLS = 64;
        // Pressure reduction of the GPT2 / GPT3 reference code:
        //   P(h) = P(Hs) * exp(-c * dh),  c = G_MEAN * M_DRY / (R_GAS * Tv),
        //   Tv   = T0 * (1 + VIRTUAL_T_Q * Q),
        // with T0 the cell's temperature and Q its specific humidity (kg/kg), both at
        // the grid height.  The scale height follows the cell's own air: near 7.2 km
        // over the Antarctic plateau against 8.4 km at 288 K, which matters where a
        // corner cell lies a kilometre or more above the station.
        constexpr double G_MEAN = 9.80665;      // m/s^2
        constexpr double M_DRY = 28.965e-3;     // kg/mol, molar mass of dry air
        constexpr double R_GAS = 8.3143;        // J/(mol K), as in the reference code
        constexpr double VIRTUAL_T_Q = 0.6077;  // virtual-temperature factor per kg/kg of humidity
        // The grid file stores specific humidity in g/kg.
        constexpr double Q_SCALE = 1.0e-3;
        // Temperature lapse uses dT [K/km] applied to dh [m] × 1e-3.
        constexpr double KM_PER_M = 1.0e-3;
        // The grid file stores the VMF3 hydrostatic and wet "a" coefficients
        // multiplied by 1000 (a_h a0 of about 1.2 for a physical 1.2e-3).  load()
        // converts them to the physical, dimensionless values.
        constexpr double A_COEFF_SCALE = 1.0e-3;
        // Plausible range of the stored (x1000) a0 values.  The shipped grid spans
        // 1.136 to 1.280 for a_h and 0.383 to 0.657 for a_w.  A cell outside these
        // ranges means the file is in other units, so the load is refused rather than
        // returning mapping coefficients that are off by orders of magnitude.
        constexpr double A_H_STORED_MIN = 0.8;
        constexpr double A_H_STORED_MAX = 1.8;
        constexpr double A_W_STORED_MIN = 0.2;
        constexpr double A_W_STORED_MAX = 1.2;

        // The longest token the fast row reader takes; a longer one sends its row to the stream.  The grid's
        // tokens are a dozen characters, and a short token keeps the stream's digit-count limit out of play.
        constexpr std::ptrdiff_t FAST_TOKEN_MAX = 32;

        // The whitespace of the classic locale (the stream's locale here: nothing sets a global locale).
        bool isClassicSpace(char c) {
            return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r';
        }

        // Reads the first N_COLS tokens of a grid row with std::from_chars.  It succeeds only when the row
        // holds at least N_COLS tokens (split at classic whitespace, as the stream splits them) and each of
        // the first N_COLS is consumed whole by from_chars into a zero or normal value.  Tokens after the
        // N_COLS-th are not read, as the stream loop does not read them.  On any other row it returns false
        // (v may hold partial values) and the caller reads the row with the stream: a short row, a sign
        // '+', "nan", "inf", hex, a bare exponent, an out-of-range or subnormal value, a token with trailing
        // characters or a long token all take the stream path, so they read as before.
        bool fastParseRow(const std::string& line, double (&v)[N_COLS]) {
            const char* p = line.data();
            const char* const end = p + line.size();
            for (int k = 0; k < N_COLS; ++k) {
                while (p != end && isClassicSpace(*p)) ++p;
                if (p == end) return false;
                const char* tok_end = p;
                while (tok_end != end && !isClassicSpace(*tok_end)) ++tok_end;
                if (tok_end - p > FAST_TOKEN_MAX) return false;
                double x = 0.0;
                const std::from_chars_result r = std::from_chars(p, tok_end, x);
                if (r.ec != std::errc() || r.ptr != tok_end) return false;
                const int cls = std::fpclassify(x);
                if (cls != FP_ZERO && cls != FP_NORMAL) return false;
                v[k] = x;
                p = tok_end;
            }
            return true;
        }
    } // namespace

    bool Gpt3::parseRow(const std::string& line, double (&v)[N_COLS], int* columns_read) {
        int parsed = 0;
        if (fastParseRow(line, v)) {
            parsed = N_COLS;
        } else {
            // Any row the fast reader declines is read as before.
            std::istringstream iss(line);
            while (parsed < N_COLS && (iss >> v[parsed])) {
                ++parsed;
            }
        }
        if (columns_read) *columns_read = parsed;
        return parsed == N_COLS;
    }

    double Gpt3::harmonic(const double coeffs[5], double doy) {
        const double omega = 2.0 * Constants::PI * doy / 365.25;
        const double c1 = std::cos(omega);
        const double s1 = std::sin(omega);
        const double c2 = std::cos(2.0 * omega);
        const double s2 = std::sin(2.0 * omega);
        return coeffs[0] + coeffs[1] * c1 + coeffs[2] * s1 + coeffs[3] * c2 + coeffs[4] * s2;
    }

    bool Gpt3::load(const std::filesystem::path& grid_file, LogManager& log_mgr) {
        auto logger = log_mgr.getLogger("gpt3");

        // A failed load leaves the instance empty and unloaded, including an instance
        // that held a grid before: every return below leaves cells_ empty and
        // loaded_ false until the final success.
        loaded_ = false;
        cells_.clear();

        std::ifstream f(grid_file);
        if (!f.is_open()) {
            logger->error("GPT3: cannot open grid file '{}'", grid_file.string());
            return false;
        }

        std::string line;
        if (!std::getline(f, line)) {
            logger->error("GPT3: grid file '{}' is empty", grid_file.string());
            return false;
        }
        // Header sanity: starts with '%'.
        if (line.empty() || line.front() != '%') {
            logger->error("GPT3: grid file '{}' missing '%' header line", grid_file.string());
            return false;
        }

        cells_.clear();
        cells_.reserve(static_cast<size_t>(N_LAT) * N_LON);

        size_t row = 0;
        while (std::getline(f, line)) {
            if (line.empty()) continue;
            double v[N_COLS];
            int parsed = 0;
            if (!parseRow(line, v, &parsed)) {
                logger->error("GPT3: row {} has only {} columns (expected {})",
                              row, parsed, N_COLS);
                cells_.clear();
                return false;
            }

            // The a0 of the two mapping coefficients is checked in the file's units
            // before scaling.
            if (!(v[24] >= A_H_STORED_MIN && v[24] <= A_H_STORED_MAX) ||
                !(v[29] >= A_W_STORED_MIN && v[29] <= A_W_STORED_MAX)) {
                logger->error("GPT3: row {} has a_h a0 {} and a_w a0 {}, outside the expected "
                              "[{}, {}] and [{}, {}] of a grid storing the coefficients x1000",
                              row, v[24], v[29], A_H_STORED_MIN, A_H_STORED_MAX,
                              A_W_STORED_MIN, A_W_STORED_MAX);
                cells_.clear();
                return false;
            }

            Cell c;
            for (int i = 0; i < 5; ++i) c.p[i]   = v[2  + i];  // pressure (Pa)
            for (int i = 0; i < 5; ++i) c.T[i]   = v[7  + i];  // temperature (K)
            for (int i = 0; i < 5; ++i) c.Q[i]   = v[12 + i];  // specific humidity (g/kg)
            for (int i = 0; i < 5; ++i) c.dT[i]  = v[17 + i];  // lapse (K/km)
            c.undu = v[22];
            c.Hs   = v[23];
            for (int i = 0; i < 5; ++i) c.a_h[i] = v[24 + i] * A_COEFF_SCALE;  // VMF hydrostatic a
            for (int i = 0; i < 5; ++i) c.a_w[i] = v[29 + i] * A_COEFF_SCALE;  // VMF wet a
            for (int i = 0; i < 5; ++i) c.la[i]  = v[34 + i];  // water-vapour decrease factor
            for (int i = 0; i < 5; ++i) c.Tm[i]  = v[39 + i];  // weighted-mean temperature (K)
            cells_.push_back(c);
            ++row;
        }

        const size_t expected = static_cast<size_t>(N_LAT) * N_LON;
        if (cells_.size() != expected) {
            logger->error("GPT3: loaded {} cells, expected {}", cells_.size(), expected);
            cells_.clear();
            return false;
        }

        loaded_ = true;
        logger->info("GPT3: loaded {} cells from '{}'", cells_.size(), grid_file.string());
        return true;
    }

    std::shared_ptr<const Gpt3> Gpt3::shared(const std::filesystem::path& grid_file,
                                             LogManager& log_mgr) {
        // One entry per grid file: the loaded grid, or nullptr for a file that failed.
        static std::mutex cache_mutex;
        static std::map<std::filesystem::path, std::shared_ptr<const Gpt3>> cache;
        const std::lock_guard<std::mutex> lock(cache_mutex);
        const auto found = cache.find(grid_file);
        if (found != cache.end()) return found->second;
        auto grid = std::make_shared<Gpt3>();
        std::shared_ptr<const Gpt3> entry;
        if (grid->load(grid_file, log_mgr)) entry = std::move(grid);
        cache.emplace(grid_file, entry);
        return entry;
    }

    Gpt3::Bracket Gpt3::bracketOf(double lat_deg, double lon_deg) {
        Bracket br;
        // --- latitude bracket ---
        // Grid latitudes run 87.5°, 82.5°, ..., -87.5° (north to south).
        double lat_idx = (LAT_FIRST - lat_deg) / LAT_STEP;
        lat_idx = std::clamp(lat_idx, 0.0, static_cast<double>(N_LAT - 1));
        br.i_lat = static_cast<int>(std::floor(lat_idx));
        if (br.i_lat >= N_LAT - 1) br.i_lat = N_LAT - 2;
        br.f_lat = lat_idx - br.i_lat;

        // --- longitude bracket with wrap-around ---
        // Grid longitudes run 2.5°, 7.5°, ..., 357.5° east, wrapping.
        double lon_norm = std::fmod(lon_deg, 360.0);
        if (lon_norm < 0.0) lon_norm += 360.0;
        double lon_idx = (lon_norm - LON_FIRST) / LON_STEP;
        while (lon_idx < 0.0)               lon_idx += N_LON;
        while (lon_idx >= N_LON)            lon_idx -= N_LON;
        br.i_lon = static_cast<int>(std::floor(lon_idx));
        if (br.i_lon < 0) br.i_lon = 0;
        if (br.i_lon >= N_LON) br.i_lon = N_LON - 1;
        br.f_lon = lon_idx - br.i_lon;
        br.i_lon_next = (br.i_lon + 1) % N_LON;
        return br;
    }

    bool Gpt3::query(double lat_deg, double lon_deg, double h_ellipsoidal_m, double doy,
                     Result& out) const {
        if (!loaded_) return false;
        if (!std::isfinite(lat_deg) || !std::isfinite(lon_deg) ||
            !std::isfinite(h_ellipsoidal_m) || !std::isfinite(doy)) {
            return false;
        }
        const Bracket br = bracketOf(lat_deg, lon_deg);
        const int i_lat = br.i_lat, i_lon = br.i_lon, i_lon_next = br.i_lon_next;
        const double f_lat = br.f_lat, f_lon = br.f_lon;

        // Per-corner reduction: harmonic eval of P/T/Q/dT/a_h/a_w followed by
        // the exponential (pressure) and lapse (temperature) extrapolation from
        // grid Hs to station h_ortho.  a_h/a_w have no height reduction: VMF puts
        // the height correction into the mapping function itself.
        struct CornerVals { double P_mbar, T_K, a_h, a_w; };
        auto reduce = [&](const Cell& c) -> CornerVals {
            const double p_grid_Pa  = harmonic(c.p,  doy);
            const double T_grid_K   = harmonic(c.T,  doy);
            const double q_grid     = harmonic(c.Q,  doy) * Q_SCALE;
            const double dT_per_km  = harmonic(c.dT, doy);

            const double h_ortho = h_ellipsoidal_m - c.undu;
            const double dh = h_ortho - c.Hs;

            const double Tv_K = T_grid_K * (1.0 + VIRTUAL_T_Q * q_grid);
            const double c_per_m = G_MEAN * M_DRY / (R_GAS * Tv_K);
            const double p_station_Pa = p_grid_Pa * std::exp(-c_per_m * dh);
            const double T_station_K  = T_grid_K + dT_per_km * dh * KM_PER_M;

            const double a_h_val = harmonic(c.a_h, doy);
            const double a_w_val = harmonic(c.a_w, doy);
            return { p_station_Pa * 0.01, T_station_K, a_h_val, a_w_val };
        };

        const Cell& c00 = cells_[static_cast<size_t>(i_lat)     * N_LON + i_lon];
        const Cell& c01 = cells_[static_cast<size_t>(i_lat)     * N_LON + i_lon_next];
        const Cell& c10 = cells_[static_cast<size_t>(i_lat + 1) * N_LON + i_lon];
        const Cell& c11 = cells_[static_cast<size_t>(i_lat + 1) * N_LON + i_lon_next];

        const CornerVals v00 = reduce(c00);
        const CornerVals v01 = reduce(c01);
        const CornerVals v10 = reduce(c10);
        const CornerVals v11 = reduce(c11);

        const double w00 = (1.0 - f_lat) * (1.0 - f_lon);
        const double w01 = (1.0 - f_lat) * f_lon;
        const double w10 = f_lat         * (1.0 - f_lon);
        const double w11 = f_lat         * f_lon;

        out.pressure_mbar = w00 * v00.P_mbar + w01 * v01.P_mbar + w10 * v10.P_mbar + w11 * v11.P_mbar;
        out.temperature_K = w00 * v00.T_K    + w01 * v01.T_K    + w10 * v10.T_K    + w11 * v11.T_K;
        out.a_h           = w00 * v00.a_h    + w01 * v01.a_h    + w10 * v10.a_h    + w11 * v11.a_h;
        out.a_w           = w00 * v00.a_w    + w01 * v01.a_w    + w10 * v10.a_w    + w11 * v11.a_w;
        return true;
    }

    double Gpt3::askneNordiusZwd(double e_hPa, double Tm_K, double lambda) {
        // The constants of the published asknewet.m.
        constexpr double K1 = 77.604;                    // K/hPa
        constexpr double K2 = 64.79;                     // K/hPa
        constexpr double K2P = K2 - K1 * 18.0152 / 28.9644;   // K/hPa
        constexpr double K3 = 377600.0;                  // K^2/hPa
        const double rd = R_GAS / M_DRY;                 // J/(kg K), specific gas constant of dry air
        return 1.0e-6 * (K2P + K3 / Tm_K) * rd / (lambda + 1.0) / G_MEAN * e_hPa;
    }

    bool Gpt3::queryWet(double lat_deg, double lon_deg, double h_ellipsoidal_m, double doy,
                        WetResult& out) const {
        if (!loaded_) return false;
        if (!std::isfinite(lat_deg) || !std::isfinite(lon_deg) ||
            !std::isfinite(h_ellipsoidal_m) || !std::isfinite(doy)) {
            return false;
        }
        const Bracket br = bracketOf(lat_deg, lon_deg);

        // Per corner: the water-vapour pressure at the grid height, reduced to the
        // station's height with the corner's own lambda and pressure ratio.
        struct CornerWet { double e_hPa, Tm_K, la; };
        auto reduce = [&](const Cell& c) -> CornerWet {
            const double p_grid_Pa = harmonic(c.p,  doy);
            const double T_grid_K  = harmonic(c.T,  doy);
            const double q_grid    = harmonic(c.Q,  doy) * Q_SCALE;
            const double la        = harmonic(c.la, doy);
            const double Tm_K      = harmonic(c.Tm, doy);

            const double dh = (h_ellipsoidal_m - c.undu) - c.Hs;
            const double Tv_K = T_grid_K * (1.0 + VIRTUAL_T_Q * q_grid);
            const double c_per_m = G_MEAN * M_DRY / (R_GAS * Tv_K);
            const double ratio = std::exp(-c_per_m * dh);          // p(station) / p(grid)

            const double e0_hPa = q_grid * p_grid_Pa / (0.622 + 0.378 * q_grid) * 0.01;
            return { e0_hPa * std::pow(ratio, la + 1.0), Tm_K, la };
        };

        const CornerWet v00 = reduce(cells_[static_cast<size_t>(br.i_lat)     * N_LON + br.i_lon]);
        const CornerWet v01 = reduce(cells_[static_cast<size_t>(br.i_lat)     * N_LON + br.i_lon_next]);
        const CornerWet v10 = reduce(cells_[static_cast<size_t>(br.i_lat + 1) * N_LON + br.i_lon]);
        const CornerWet v11 = reduce(cells_[static_cast<size_t>(br.i_lat + 1) * N_LON + br.i_lon_next]);

        const double w00 = (1.0 - br.f_lat) * (1.0 - br.f_lon);
        const double w01 = (1.0 - br.f_lat) * br.f_lon;
        const double w10 = br.f_lat         * (1.0 - br.f_lon);
        const double w11 = br.f_lat         * br.f_lon;

        out.e_hPa  = w00 * v00.e_hPa + w01 * v01.e_hPa + w10 * v10.e_hPa + w11 * v11.e_hPa;
        out.Tm_K   = w00 * v00.Tm_K  + w01 * v01.Tm_K  + w10 * v10.Tm_K  + w11 * v11.Tm_K;
        out.lambda = w00 * v00.la    + w01 * v01.la    + w10 * v10.la    + w11 * v11.la;
        out.zwd_m  = askneNordiusZwd(out.e_hPa, out.Tm_K, out.lambda);
        return std::isfinite(out.zwd_m) && out.zwd_m > 0.0;
    }

} // namespace GnssProcessor
