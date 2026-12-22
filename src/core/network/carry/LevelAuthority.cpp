/**
 * @file LevelAuthority.cpp
 * @brief The level-authority census, implementation; see the header and
 *        `docs/record/SPEC_level_authority_internal.md` §3/§5.
 */

#include "network/carry/LevelAuthority.hpp"

#include "network/state/RunContext.hpp"
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/qc/RobustStats.hpp"
#include "network/slip/RawObservables.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <utility>
#include <vector>

// The run-end reports at the end of this file:
#include "network/runend/RunEnd.hpp"
#include <memory>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/SetupResult.hpp"
#include "rinex/MultiRinexSync.hpp"

namespace GnssProcessor {

void networkLevelAuthorityCensus(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<std::vector<PppObservation>>& modeled = ep.pass_a.modeled;
    const std::vector<bool>& present = ep.pass_a.present;
    // ---- End of the bindings ----
    (void)log;
    if (!ctx.knobs.lvlauth_on) return;

    // Shell convention: the same shell as the SH tie rows (layer 0, the dominant
    // shell on dual-layer postures).  A different shell height would make the
    // comparison of L_cs with a00 invalid by construction.
    const auto& shc = config_.getGlobalVtecShConfig();
    const double Re = shc.earth_radius_km * 1000.0;
    const double shell_m = shc.layer_height_km * 1000.0;   // layer 0 = the dominant shell
    constexpr double kC = Constants::SPEED_OF_LIGHT;       // m/s
    constexpr double kIonoK = 40.3e16;       // m·Hz²/TECU

    // Tier-1 inputs: per station, (vertical TECU, weight) over the mature LOS of
    // the current epoch.  The modeled rows are looked up in the CS map; the map
    // itself is not iterated, because it is never pruned and keeps entries for
    // satellites that have left the tracked set.
    std::vector<std::vector<std::pair<double, double>>> sta_rows(stations.size());
    long long immature = 0;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        if (i >= present.size() || !present[i]) continue;
        for (const auto& o : modeled[i]) {
            const IonoCsState* it = net::getLos(ctx.entities.los, static_cast<int>(i), o.satellite,
                                                &net::LosState::iono_cs);
            if (it == nullptr) continue;
            const IonoCsState& cs = *it;
            if (cs.n <= 0 || !(cs.lam1_m > 0.0) || !std::isfinite(cs.val)) continue;
            if (cs.n < ctx.knobs.lvlauth_min_n) { ++immature; continue; }
            const IppGeometry g =
                computeIppGeometry(stations[i].ecef, o.sat_pos, Re, shell_m);
            if (!(g.mapping > 0.0)) continue;
            // val is slant metres at the pair's primary band: STEC[TECU] =
            // val·f1²/40.3e16 with f1 = c/λ1; VTEC = STEC / M.
            const double f1 = kC / cs.lam1_m;
            const double v_tecu = cs.val * f1 * f1 / kIonoK / g.mapping;
            const double w = cs.var > 1e-12 ? 1.0 / cs.var : 1.0e12;
            if (!std::isfinite(v_tecu)) continue;
            sta_rows[i].emplace_back(v_tecu, w);
            // Publish this row's pierce point and weight so an offline reference
            // field (GIM in the field, truth in sim) can be reduced through the
            // same sampling (§4 of that document).  Per §5, a planetary-mean grade with
            // unmatched sampling measures the roster's geography, and re-deriving
            // the LOS set offline (all visible LOS instead of mature CS-GF only)
            // would reintroduce that term on a smaller scale.  The row is written
            // before the min_los gate: every row that entered tier 1 is dumped,
            // even when its station later fails to qualify for tier 2, so the
            // reference side applies the same gate itself.
            if (ctx.knobs.lvlauth_los_dump && traces.level_authority_los_trace.is_open())
                traces.level_authority_los_trace
                    << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow) << ','
                    << stations[i].name << ',' << o.satellite << ','
                    << fmt::format("{:.6f}", g.ipp_lat_rad * 180.0 / Constants::PI) << ','
                    << fmt::format("{:.6f}", g.ipp_lon_rad * 180.0 / Constants::PI) << ','
                    << fmt::format("{:.6f}", g.mapping) << ','
                    << fmt::format("{:.4f}", g.elevation_rad * 180.0 / Constants::PI) << ','
                    << fmt::format("{:.6f}", v_tecu) << ','
                    << fmt::format("{:.6e}", w) << ',' << cs.n << '\n';
        }
    }
    ctx.counters.n_lvlauth_immature += immature;

    const auto red = levelAuthorityReduce(sta_rows, ctx.knobs.lvlauth_min_los);
    auto& out = traces.level_authority_trace;
    if (!red) {
        // "Unavailable is not 0": no row this epoch, only the counter moves.
        return;
    }
    ++ctx.counters.n_lvlauth_epochs;
    ctx.counters.lvlauth_sum += red->level_tecu;
    if (red->level_tecu < ctx.counters.lvlauth_min) ctx.counters.lvlauth_min = red->level_tecu;
    if (red->level_tecu > ctx.counters.lvlauth_max) ctx.counters.lvlauth_max = red->level_tecu;

    if (out.is_open()) {
        // FLEET row, with the SH a00 column last (see below).
        out << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow)
            << ",FLEET,," << fmt::format("{:.4f}", red->level_tecu) << ','
            << fmt::format("{:.4f}", red->mad_tecu) << ',' << red->n_sta << ','
            << red->n_los << ',' << immature << ',';
        // The a00 field is written only when the SH channel is estimated, and is
        // blank otherwise.  Its only producer was the retired SH health gate, so with
        // SH on it holds the constant 0.0000 it printed whenever that gate was off: a
        // placeholder that keeps the column layout, not a measurement.
        if (config_.estimateNetworkIonoSh())
            out << fmt::format("{:.4f}", 0.0);
        out << '\n';
        // STA rows: the per-station tier-1 means, which are the d_r,GF-class
        // diagnostic and the sampling-matched grading population for G2.
        for (std::size_t i = 0; i < sta_rows.size(); ++i) {
            const auto& rows = sta_rows[i];
            if (static_cast<int>(rows.size()) < ctx.knobs.lvlauth_min_los) continue;
            double sw = 0.0, swv = 0.0;
            for (const auto& [v, w] : rows) { sw += w; swv += w * v; }
            out << se.time.week << ',' << fmt::format("{:.3f}", se.time.tow)
                << ",STA," << stations[i].name << ','
                << fmt::format("{:.4f}", swv / sw) << ",,,"
                << rows.size() << ",,\n";
        }
    }
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

// Run-end report: the level-authority census.
int networkLevelAuthorityRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // Level-authority census run-end readout.  An armed run with 0 census epochs
    // past warmup is a miswire, not a quiet day (invariant #4).
    if (!config_.networkLevelAuthorityCsgf()) return 0;
    const auto& c = ctx.counters;
    if (c.n_lvlauth_epochs > 0)
        log->info("Network (LV-6 level-authority census): {} FLEET epoch(s); "
                  "L_cs mean {:.3f} / min {:.3f} / max {:.3f} TECU; {} immature-LOS "
                  "skip(s) (min_n {}).  MEASURE-ONLY — nothing folded, nothing "
                  "gated on this statistic.",
                  c.n_lvlauth_epochs, c.lvlauth_sum / c.n_lvlauth_epochs,
                  c.lvlauth_min, c.lvlauth_max, c.n_lvlauth_immature,
                  config_.networkLevelAuthorityMinN());
    else
        log->warn("Network (LV-6 level-authority census): ARMED but produced ZERO "
                  "fleet epochs — past the min_n warmup this is a MISWIRE "
                  "(invariant #4), not a quiet day.");
    return 0;
}

// ---- End of the run-end reports ----

}  // namespace GnssProcessor
