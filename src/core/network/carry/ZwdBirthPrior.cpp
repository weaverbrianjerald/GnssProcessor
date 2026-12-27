/**
 * @file ZwdBirthPrior.cpp
 * @brief The wet delay's birth row and the climatology alarm (network/carry/ZwdBirthPrior.hpp).
 */

#include "network/carry/ZwdBirthPrior.hpp"

#include "network/carry/ZwdCarry.hpp"            // ZwdCarryCounters (the counters live with the family's)
#include "network/assembly/StationBuild.hpp"     // StationBuild, StationStep, networkGrowBlockRows
#include "network/assembly/Contributions.hpp"    // RowTag
#include "network/driver/Epoch.hpp"              // NetworkEpoch
#include "network/driver/Run.hpp"                // NetworkRun
#include "network/driver/RunTypes.hpp"           // NetStation, StationAssembly
#include "network/driver/SetupResult.hpp"        // NetworkSetupResult
#include "network/runend/RunEnd.hpp"             // NetworkRunEndView
#include "network/state/Entities.hpp"            // net::StationTable
#include "network/state/RunContext.hpp"          // NetworkRunContext
#include "network/state/StationParams.hpp"       // the station's parameter set
#include "atmosphere/Gpt3.hpp"
#include "config/GnssConfig.hpp"
#include "common/Constants.hpp"
#include "common/GnssTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"

#include <Eigen/Dense>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

/// A continuous GPS time in seconds as week and seconds of week.
GnssTime gnssTimeOf(double t_s) {
    const int week = static_cast<int>(std::floor(t_s / 604800.0));
    return GnssTime{week, t_s - 604800.0 * week};
}

/// The time of a continuous GPS second as "week tow", for log lines.
std::string weekTow(double t_s) {
    if (!std::isfinite(t_s)) return "none";
    const GnssTime t = gnssTimeOf(t_s);
    return fmt::format("{} {:.1f}", t.week, t.tow);
}

}  // namespace

double zwdBirthStationSigmaM(double network_sigma_m, std::size_t n_stations) {
    return network_sigma_m * std::sqrt(static_cast<double>(std::max<std::size_t>(n_stations, 1)));
}

double zwdDayOfYear(double t_s) {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;
    double second = 0.0;
    TimeUtils::gpsTimeToGregorian(gnssTimeOf(t_s), year, month, day, hour, minute, second);
    // The same count as the troposphere model (Troposphere::getDayOfYear).
    static const int days_in_month[] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int doy = day;
    for (int m = 1; m < month; ++m) doy += days_in_month[m];
    const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
    if (leap && month > 2) doy += 1;
    return doy + (hour + minute / 60.0 + second / 3600.0) / 24.0;
}

ZwdAlarmReading zwdAlarmReading(const std::vector<std::pair<std::string, double>>& departures) {
    ZwdAlarmReading r;
    r.n = departures.size();
    if (departures.empty()) return r;
    std::vector<double> v;
    v.reserve(departures.size());
    for (const auto& [station, d] : departures) {
        v.push_back(d);
        if (r.max_station.empty() || std::abs(d) > std::abs(r.max_m)) {
            r.max_m = d;
            r.max_station = station;
        }
    }
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    r.median_m = (n % 2 == 1) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
    return r;
}

// ---- Setup builder ----

void networkZwdBirthPriorArm(NetworkRun& run, LogManager& log_mgr) {
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config = run.config;
    std::vector<NetStation>& stations = run.setup.stations;   // written: zwd_climatology_m
    const double window_t0_s = run.setup.window_t0_s;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    ZwdCarryCounters& C = ctx.counters;                      // written: n_zwd_clim_stations
    // ---- End of the bindings ----
    if (!(ctx.knobs.zwd_birth_sigma_m > 0.0 || ctx.knobs.zwd_clim_alarm_m > 0.0)) return;

    // The troposphere model's grid (Troposphere's constructor): an explicit path wins, else the
    // bundled grid.  Gpt3::shared returns the grid the station models already loaded.
    std::filesystem::path grid_path = config.getGpt3GridPath();
    if (grid_path.empty()) grid_path = config.getInternalDataRoot() / "static" / "gpt3" / "gpt3_5.grd";
    const std::shared_ptr<const Gpt3> grid = Gpt3::shared(grid_path, log_mgr);
    const double doy = zwdDayOfYear(window_t0_s);

    std::vector<double> values;
    for (NetStation& st : stations) {
        st.zwd_climatology_m = kNaN;
        if (!grid) continue;
        const Coordinates::Llh llh = Coordinates::ecefToLlh(st.ecef);
        Gpt3::WetResult w{};
        if (grid->queryWet(llh.lat_rad * 180.0 / Constants::PI, llh.lon_rad * 180.0 / Constants::PI,
                           llh.h_m, doy, w)) {
            st.zwd_climatology_m = w.zwd_m;
            values.push_back(w.zwd_m);
        }
    }
    C.n_zwd_clim_stations = static_cast<int>(values.size());
    const double sigma = zwdBirthStationSigmaM(ctx.knobs.zwd_birth_sigma_m, stations.size());
    if (values.empty()) {
        log->warn("Network (wet delay): no GPT3 climatology from '{}' (grid not loaded or no station "
                  "value): every birth row takes network.zwd_birth_prior_mean_m {:.3f} m and the "
                  "climatology alarm reads nothing.",
                  grid_path.string(), ctx.knobs.zwd_birth_mean_m);
    } else {
        std::vector<double> sorted = values;
        std::sort(sorted.begin(), sorted.end());
        log->info("Network (wet delay): GPT3 climatology at day {:.2f} for {} of {} stations: median {:.3f} m, "
                  "{:.3f} to {:.3f} m.",
                  doy, values.size(), stations.size(), sorted[sorted.size() / 2], sorted.front(),
                  sorted.back());
    }
    if (ctx.knobs.zwd_birth_sigma_m > 0.0)
        log->info("Network (wet delay): birth row armed, {:.3f} m for the network's common wet delay, "
                  "{:.3f} m at each of {} stations (network.zwd_birth_prior_sigma_m x root of the stations).",
                  ctx.knobs.zwd_birth_sigma_m, sigma, stations.size());
    if (ctx.knobs.zwd_clim_alarm_m > 0.0)
        log->info("Network (wet delay): climatology alarm armed at {:.3f} m on the stations' median departure.",
                  ctx.knobs.zwd_clim_alarm_m);
}

// ---- PASS B station step ----

StationStep networkZwdBirthRows(StationBuild& build) {
    // ---- From the station build ----
    const NetworkRunContext& ctx = build.ctx;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    // ---- End of the bindings ----
    if (!(ctx.knobs.zwd_birth_sigma_m > 0.0)) return StationStep::Next;

    // A carried value folded this epoch (the diagonal row, the coupled row or the local
    // block's column): the carry holds the state, no birth row.
    if (R.pl_zwd_injected || R.pl_zwd_in_block) return StationStep::Next;
    const int zidx = st.params.zwd;
    if (zidx < 0) return StationStep::Next;                       // no wet-delay state
    const auto zhit = h2local.find(zidx);
    if (zhit == h2local.end() || zhit->second < 0) return StationStep::Next;   // not in this epoch's block
    const Eigen::VectorXd& x_lin = build.postUpdateState();
    if (zidx >= x_lin.size() || !std::isfinite(x_lin(zidx))) return StationStep::Next;
    const Eigen::Index zcol = static_cast<Eigen::Index>(zhit->second);

    const bool from_grid = std::isfinite(st.zwd_climatology_m);
    const double mean = from_grid ? st.zwd_climatology_m : ctx.knobs.zwd_birth_mean_m;
    const double sigma = zwdBirthStationSigmaM(ctx.knobs.zwd_birth_sigma_m, ctx.entities.names.names.size());

    const Eigen::Index m0 = R.A_s.rows();
    networkGrowBlockRows(R.A_s, R.A_r, R.w, R.y, 1);
    R.A_r(m0, zcol) = 1.0;
    R.w(m0) = 1.0 / (sigma * sigma);
    R.y(m0) = mean - x_lin(zidx);
    R.row_tags.push_back(RowTag{ContributionKind::ZwdBirth, {}, {}});
    ++R.zwd_birth_rows;
    if (!from_grid) ++R.zwd_birth_fallback_rows;
    return StationStep::Next;
}

// ---- PASS B serial tally ----

void networkZwdBirthTally(NetworkRunContext& ctx, const std::vector<StationAssembly>& asm_res) {
    if (!(ctx.knobs.zwd_birth_sigma_m > 0.0)) return;
    for (const StationAssembly& Rc : asm_res) {
        ctx.counters.n_zwd_birth_rows          += Rc.zwd_birth_rows;
        ctx.counters.n_zwd_birth_fallback_rows += Rc.zwd_birth_fallback_rows;
    }
}

// ---- Observer ----

void networkZwdClimatologyAlarm(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    ZwdCarryCounters& C = run.ctx.counters;   // written: the alarm's own counters
    const std::vector<NetStation>& stations = run.setup.stations;
    const net::StationTable& sta_rows = ctx.entities.stations;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (!(ctx.knobs.zwd_clim_alarm_m > 0.0)) return;   // arming gate: network.zwd_climatology_alarm_m
    const double bound = ctx.knobs.zwd_clim_alarm_m;

    std::vector<std::pair<std::string, double>> departures;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const double clim = stations[i].zwd_climatology_m;
        if (!std::isfinite(clim)) continue;
        const LocalCarry* z = net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::zwd);
        if (z == nullptr || !(std::abs(z->last_seen_s - now_s) < 1e-6) || !std::isfinite(z->value_abs))
            continue;   // no value stashed at this epoch
        departures.emplace_back(stations[i].name, z->value_abs - clim);
    }
    const ZwdAlarmReading r = zwdAlarmReading(departures);
    if (r.n == 0) {
        C.zwd_alarm_median_now_m = kNaN;
        C.zwd_alarm_max_now_m = kNaN;
        return;
    }
    ++C.n_zwd_alarm_epochs;
    C.zwd_alarm_median_now_m = r.median_m;
    C.zwd_alarm_max_now_m = r.max_m;
    if (std::abs(r.median_m) > bound) {
        ++C.n_zwd_alarm_beyond;
        if (std::isfinite(C.zwd_alarm_last_s)) C.zwd_alarm_beyond_s += now_s - C.zwd_alarm_last_s;
        if (!std::isfinite(C.zwd_alarm_first_beyond_s)) C.zwd_alarm_first_beyond_s = now_s;
    }
    if (std::abs(r.median_m) > std::abs(C.zwd_alarm_max_median_m) || !std::isfinite(C.zwd_alarm_max_median_s)) {
        C.zwd_alarm_max_median_m = r.median_m;
        C.zwd_alarm_max_median_s = now_s;
    }
    if (std::abs(r.max_m) > std::abs(C.zwd_alarm_max_abs_m) || !std::isfinite(C.zwd_alarm_max_abs_s)) {
        C.zwd_alarm_max_abs_m = r.max_m;
        C.zwd_alarm_max_station = r.max_station;
        C.zwd_alarm_max_abs_s = now_s;
    }
    C.zwd_alarm_last_s = now_s;
}

// ---- Run end ----

int networkZwdBirthPriorRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const ZwdCarryCounters& C = ctx.counters;
    const std::size_t n_st = v.setup.stations.size();
    if (ctx.knobs.zwd_birth_sigma_m > 0.0) {
        v.log->info("Network (wet delay): birth rows {} ({} on the fallback mean {:.3f} m); {:.3f} m for the "
                    "network, {:.3f} m at each of {} stations; GPT3 climatology at {} stations.",
                    C.n_zwd_birth_rows, C.n_zwd_birth_fallback_rows, ctx.knobs.zwd_birth_mean_m,
                    ctx.knobs.zwd_birth_sigma_m, zwdBirthStationSigmaM(ctx.knobs.zwd_birth_sigma_m, n_st),
                    n_st, C.n_zwd_clim_stations);
        if (C.n_zwd_birth_rows == 0)
            v.log->warn("Network (wet delay): network.zwd_birth_prior_sigma_m is armed but folded NO birth row: "
                        "inert wiring, not a clean run.");
    }
    if (ctx.knobs.zwd_clim_alarm_m > 0.0) {
        v.log->info("Network (wet delay alarm, bound {:.3f} m): {} epochs read; the median departure from the GPT3 "
                    "climatology was beyond the bound on {} epochs ({:.1f} min), first at {}; largest median "
                    "{:+.3f} m at {}; largest station departure {:+.3f} m at {} ({}).",
                    ctx.knobs.zwd_clim_alarm_m, C.n_zwd_alarm_epochs, C.n_zwd_alarm_beyond,
                    C.zwd_alarm_beyond_s / 60.0, weekTow(C.zwd_alarm_first_beyond_s), C.zwd_alarm_max_median_m,
                    weekTow(C.zwd_alarm_max_median_s), C.zwd_alarm_max_abs_m,
                    C.zwd_alarm_max_station.empty() ? std::string("none") : C.zwd_alarm_max_station,
                    weekTow(C.zwd_alarm_max_abs_s));
        if (C.n_zwd_alarm_beyond > 0)
            v.log->warn("Network (wet delay alarm): the network's common wet delay stood {:.1f} min beyond {:.3f} m "
                        "from the climatology: its integers may be consistent with a wrong atmosphere.",
                        C.zwd_alarm_beyond_s / 60.0, ctx.knobs.zwd_clim_alarm_m);
    }
    return 0;
}

} // namespace GnssProcessor
