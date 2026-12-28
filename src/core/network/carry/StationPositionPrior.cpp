/**
 * @file StationPositionPrior.cpp
 * @brief The stochastic constraint on the station positions: the block columns, the birth and
 *        backstop rows, the harvest with the frame condition, the trace and the run-end report
 *        (see network/carry/StationPositionPrior.hpp).
 */

#include "network/carry/StationPositionPrior.hpp"

#include "config/GnssConfig.hpp"                    // getNetworkConfig (trace_topology)
#include "config/NetworkConfigTypes.hpp"            // NetworkStationPositionSigma

#include "network/assembly/Contributions.hpp"     // RowTag, makeRowTag
#include "network/assembly/StationBuild.hpp"      // StationBuild, StationCarryFrame, networkGrowBlockRows
#include "network/carry/Coupling.hpp"             // LocalBlockCol
#include "network/carry/LocalCarryHarvest.hpp"    // HarvestBorder, StationHarvestBlock, networkHarvestColumn
#include "network/diag/RunTraces.hpp"             // the trace stream
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"            // StationAssembly, NetStation, LocalCarry
#include "network/runend/RunEnd.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "math/Coordinates.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// The axis names, in slot order (the split rotates the slots to east, north and up).
constexpr const char* kPositionAxisName[3] = {"east", "north", "up"};

/// The tolerance on a start time (s): an epoch within a quarter second of it has reached it (as
/// network.inject's events).
constexpr double kOpenGuardS = 0.25;

/// The random walk of axis @p a (m^2/s): the horizontal rate for east and north.
double positionAxisQ(const NetworkKnobs& k, int a) { return a < 2 ? k.pos_q_h : k.pos_q_u; }

/// The ENU-to-ECEF rotation at a station (columns: east, north, up in ECEF).
Eigen::Matrix3d positionEnuToEcefAt(const Eigen::Vector3d& ecef_sta) {
    const Coordinates::Llh llh = Coordinates::ecefToLlh(ecef_sta);
    return Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
}

/// The median of a copy of @p v (0 for an empty set; the mean of the two middle values for an
/// even count).
double positionMedian(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const std::size_t h = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(h), v.end());
    const double hi = v[h];
    if (v.size() % 2 == 1) return hi;
    const double lo = *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(h));
    return 0.5 * (lo + hi);
}

}  // namespace

Eigen::Vector3d stationPositionFrameMean(const std::vector<Eigen::Vector3d>& d_ecef) {
    if (d_ecef.size() < 2) return Eigen::Vector3d::Zero();
    Eigen::Vector3d s = Eigen::Vector3d::Zero();
    for (const Eigen::Vector3d& d : d_ecef) s += d;
    return s / static_cast<double>(d_ecef.size());
}

Eigen::Vector3d stationPositionEnuOf(const Eigen::Vector3d& d_ecef, const Eigen::Vector3d& ecef_sta) {
    return positionEnuToEcefAt(ecef_sta).transpose() * d_ecef;
}

const NetworkStationPositionSigma* stationPositionOwnSigma(const NetworkKnobs& k, const std::string& station) {
    for (const NetworkStationPositionSigma& e : k.pos_sigma_by_station)
        if (e.station == station) return &e;
    return nullptr;
}

double stationPositionOpenTimeS(const NetworkKnobs& k, const NetworkStationPositionSigma& e, double now_s) {
    constexpr double kOpenFromStart = -std::numeric_limits<double>::infinity();
    if (e.from_tow_s < 0.0) return kOpenFromStart;
    const bool anchored = k.pos_run_start_s >= 0.0;
    const double week_s = std::floor((anchored ? k.pos_run_start_s : now_s) / 604800.0) * 604800.0;
    const double open_s = week_s + e.from_tow_s;
    // A start time before the run's first epoch in its week: open from the start.
    if (anchored && open_s < k.pos_run_start_s) return kOpenFromStart;
    return open_s;
}

const NetworkStationPositionSigma* stationPositionOpened(const NetworkKnobs& k, const std::string& station,
                                                         double now_s) {
    const NetworkStationPositionSigma* own = stationPositionOwnSigma(k, station);
    if (own == nullptr) return nullptr;
    return now_s >= stationPositionOpenTimeS(k, *own, now_s) - kOpenGuardS ? own : nullptr;
}

double stationPositionBirthSigma(const NetworkKnobs& k, const std::string& station, int axis, double now_s) {
    const NetworkStationPositionSigma* own = stationPositionOpened(k, station, now_s);
    if (own != nullptr) return axis < 2 ? own->sigma_h_m : own->sigma_u_m;
    return axis < 2 ? k.pos_sigma_h_m : k.pos_sigma_u_m;
}

double stationPositionOpeningVar(const NetworkKnobs& k, const std::string& station, int axis,
                                 double last_seen_s, double now_s) {
    const NetworkStationPositionSigma* own = stationPositionOwnSigma(k, station);
    if (own == nullptr || own->from_tow_s < 0.0) return 0.0;   // open from the first epoch: born open
    const double t_open = stationPositionOpenTimeS(k, *own, now_s) - kOpenGuardS;
    if (!(last_seen_s < t_open && now_s >= t_open)) return 0.0;
    const double s = axis < 2 ? own->sigma_h_m : own->sigma_u_m;
    return s * s;
}

bool stationPositionIsOpen(const NetworkKnobs& k, const net::StationPositionCarry* pc, const std::string& station,
                           double now_s) {
    if (stationPositionOpened(k, station, now_s) != nullptr) return true;
    return pc != nullptr && pc->opening && pc->opening->standsAt(now_s);
}

double stationPositionBirthSigma(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                 const std::string& station, int axis, double now_s) {
    if (stationPositionOpened(k, station, now_s) == nullptr && pc != nullptr && pc->opening
        && pc->opening->standsAt(now_s))
        return axis < 2 ? pc->opening->sigma_h_m : pc->opening->sigma_u_m;
    return stationPositionBirthSigma(k, station, axis, now_s);
}

double stationPositionOpeningVar(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                 const std::string& station, int axis, double last_seen_s, double now_s) {
    double v = stationPositionOpeningVar(k, station, axis, last_seen_s, now_s);
    if (pc != nullptr && pc->opening) {
        const net::StationPositionOpening& o = *pc->opening;
        if (o.open_s >= 0.0 && last_seen_s < o.open_s && now_s >= o.open_s) {
            const double s = axis < 2 ? o.sigma_h_m : o.sigma_u_m;
            v += s * s;
        }
    }
    return v;
}

double stationPositionVarEff(const NetworkKnobs& k, const net::StationPositionCarry* pc, const std::string& station,
                             int axis, const LocalCarry& ent, double now_s) {
    // A position outlives a data gap: no horizon, the gap adds q times its length.  An opening reached since the
    // last harvest adds its sigma squared once.
    const double gap = std::max(0.0, now_s - ent.last_seen_s);
    return ent.var + positionAxisQ(k, axis) * gap
           + stationPositionOpeningVar(k, pc, station, axis, ent.last_seen_s, now_s);
}

double stationPositionStationBirthSigma(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                        const std::string& station, int axis, double now_s) {
    if (pc != nullptr && axis >= 0 && axis < 3) {
        // An opening by the earthquake response after the re-birth takes the opening's sigma.
        const bool opened_since = pc->opening && pc->opening->standsAt(now_s) && pc->opening->open_s >= pc->reborn_s;
        const double s = pc->reborn_sigma[static_cast<std::size_t>(axis)];
        if (!opened_since && s > 0.0 && std::isfinite(s)) return s;
    }
    return stationPositionBirthSigma(k, pc, station, axis, now_s);
}

StationPositionPriorRow stationPositionPriorRow(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                                const std::string& station, int axis, double now_s,
                                                double last_harvest_s) {
    using Form = StationPositionPriorRow::Form;
    StationPositionPriorRow r;
    const std::size_t ua = static_cast<std::size_t>(axis);
    const LocalCarry* ent = (pc != nullptr && axis >= 0 && axis < 3 && pc->enu[ua]) ? &*pc->enu[ua] : nullptr;
    if (ent != nullptr) {
        // Backstop: the carried offset at its variance, without its cross terms: the learned offset is kept,
        // never reset to the roster.
        double var_eff = stationPositionVarEff(k, pc, station, axis, *ent, now_s);
        if (var_eff > 0.0 && std::isfinite(var_eff) && std::isfinite(ent->value_abs)) {
            r.form = Form::Backstop;
            // Back from a gap: a fresh row at the offset the station had, its sigma at most the birth sigma.
            if (stationPositionReturning(ent->last_seen_s, last_harvest_s)) {
                const double sb = stationPositionStationBirthSigma(k, pc, station, axis, now_s);
                r.form = Form::Return;
                if (var_eff > sb * sb) {
                    var_eff = sb * sb;
                    r.form = Form::ReturnCapped;
                }
            }
            r.w = 1.0 / var_eff;
            r.y = ent->value_abs;
            return r;
        }
    }
    // Birth: 0 (the held coordinate) at the axis's birth sigma: the station's own when open, the
    // station-user's stated sigma after a re-birth.
    const double sig = stationPositionStationBirthSigma(k, pc, station, axis, now_s);
    r.form = Form::Birth;
    r.w = 1.0 / (sig * sig);
    r.y = 0.0;
    return r;
}

int stationPositionOpenEdit(const NetworkKnobs& k, const net::StationPositionCarry& pc_open, const std::string& station,
                            const StationAssembly& R, double now_s, double last_harvest_s, PlBlockRaw& blk,
                            bool& blk_edited, Eigen::VectorXd& w) {
    blk_edited = false;
    int n = 0;
    const auto axisOf = [&](Eigen::Index col) -> int {
        for (int a = 0; a < 3; ++a)
            if (col >= 0 && R.pl_pos[static_cast<std::size_t>(a)] == col) return a;
        return -1;
    };
    const auto partsOf = [&](Eigen::Index col) -> const RowVarParts* {
        for (const auto& [c, p] : R.pos_var_parts)
            if (c == col) return &p;
        return nullptr;
    };
    const auto carryOf = [&](int a) -> const LocalCarry* {
        const std::optional<LocalCarry>& e = pc_open.enu[static_cast<std::size_t>(a)];
        return e ? &*e : nullptr;
    };
    // The block: each position row's variance on the diagonal.
    const Eigen::Index nb = static_cast<Eigen::Index>(R.pl_blk.rows.size());
    for (Eigen::Index r = 0; r < nb; ++r) {
        const Eigen::Index col = R.pl_blk.rows[static_cast<std::size_t>(r)].local_col;
        const int a = axisOf(col);
        if (a < 0) continue;
        const RowVarParts* parts = partsOf(col);
        const LocalCarry* ent = carryOf(a);
        if (parts == nullptr || ent == nullptr) continue;
        if (!blk_edited) {
            blk = R.pl_blk;
            blk_edited = true;
        }
        const double s2 = rowVarSigma2(stationPositionVarEff(k, &pc_open, station, a, *ent, now_s), *parts);
        blk.Sigma(r, r) = s2;
        blk.rows[static_cast<std::size_t>(r)].var_eff = s2;
        ++n;
    }
    // The scalar coupling rows of the position columns (the fallback of a block that was not positive definite).
    if (R.cpl_row_start >= 0) {
        for (std::size_t rr = 0; rr < R.cpl_row_local_cols.size(); ++rr) {
            const Eigen::Index rri = static_cast<Eigen::Index>(rr);
            if (nb > 0 && rri >= R.pl_blk.row0 && rri < R.pl_blk.row0 + nb) continue;   // a block row
            const Eigen::Index col = R.cpl_row_local_cols[rr];
            const int a = axisOf(col);
            if (a < 0) continue;
            const RowVarParts* parts = partsOf(col);
            const LocalCarry* ent = carryOf(a);
            const Eigen::Index row = R.cpl_row_start + rri;
            if (parts == nullptr || ent == nullptr || row >= w.size()) continue;
            w(row) = 1.0 / rowVarSigma2(stationPositionVarEff(k, &pc_open, station, a, *ent, now_s), *parts);
            ++n;
        }
    }
    // The backstop, return and birth rows.
    for (int a = 0; a < 3; ++a) {
        const Eigen::Index row = R.pos_prior_row[static_cast<std::size_t>(a)];
        if (row < 0 || row >= w.size()) continue;
        w(row) = stationPositionPriorRow(k, &pc_open, station, a, now_s, last_harvest_s).w;
        ++n;
    }
    return n;
}

double stationPositionLastHarvestS(const NetworkRunContext& ctx) {
    double last = -std::numeric_limits<double>::infinity();
    for (const auto& kv : ctx.entities.stations)
        if (kv.second.pos)
            for (const std::optional<LocalCarry>& e : kv.second.pos->enu)
                if (e) last = std::max(last, e->last_seen_s);
    return last;
}

bool stationPositionReturning(double last_seen_s, double last_harvest_s) {
    return std::isfinite(last_harvest_s) && last_seen_s < last_harvest_s - 1e-6;
}

StationPositionPull stationPositionPull(const NetworkKnobs& k, const net::StationPositionCarry* pc,
                                        const std::string& station, double now_s, double last_harvest_s) {
    StationPositionPull p;
    if (!k.pos_prior_on) return p;
    const NetworkStationPositionSigma* open = stationPositionOpened(k, station, now_s);
    p.opened = stationPositionIsOpen(k, pc, station, now_s);
    p.reborn = pc != nullptr && pc->reborn_s >= 0.0;
    // The earthquake response's opening, when it is later than any re-birth: the pull counts from the opening while
    // it stands and from the rejoin after it, and after the rejoin reads the offset about the point it rejoined at.
    const net::StationPositionOpening* op =
        (pc != nullptr && pc->opening && pc->opening->open_s >= 0.0 && pc->opening->open_s <= now_s
         && pc->opening->open_s >= pc->reborn_s) ? &*pc->opening : nullptr;
    const bool joined = op != nullptr && op->joined_s >= 0.0 && !p.opened;
    if (op != nullptr && open == nullptr) {
        p.since_birth_s = now_s - (joined ? op->joined_s : op->open_s);
    } else if (p.reborn) {
        p.since_birth_s = now_s - pc->reborn_s;
    } else if (open != nullptr) {
        const double t0 = stationPositionOpenTimeS(k, *open, now_s);
        if (std::isfinite(t0)) p.since_birth_s = now_s - t0;
    }
    bool all = true;
    bool fresh = true;
    double sum = 0.0;
    for (int a = 0; a < 3; ++a) {
        if (a == 2 && !(k.pos_sigma_u_m > 0.0)) continue;   // up held: not estimated (the split's test)
        const std::size_t ua = static_cast<std::size_t>(a);
        double sb = stationPositionStationBirthSigma(k, pc, station, a, now_s);
        if (joined && op->joined_sigma_enu[ua] > 0.0) sb = std::hypot(sb, op->joined_sigma_enu[ua]);
        p.birth_sigma_enu[ua] = sb;
        if (pc == nullptr || !pc->enu[ua]) {
            all = false;
            continue;
        }
        const LocalCarry& e = *pc->enu[ua];
        p.offset_enu[ua] = joined ? e.value_abs - op->joined_enu[ua] : e.value_abs;
        p.sigma_enu[ua]  = std::sqrt(std::max(0.0, e.var));
        if (stationPositionReturning(e.last_seen_s, last_harvest_s)) fresh = false;
        if (sb > 0.0 && std::isfinite(sb)) {
            sum += (p.offset_enu[ua] / sb) * (p.offset_enu[ua] / sb);
            ++p.axes;
        }
    }
    p.carried      = all && p.axes > 0;
    p.fresh        = p.carried && fresh;
    p.pull         = std::sqrt(sum);
    p.in_frame_set = p.fresh && !p.opened && !p.reborn;
    p.readable     = p.fresh && !p.opened;
    return p;
}

StationPositionPull stationPositionPullOf(const NetworkRunContext& ctx, int station, const std::string& name,
                                          double now_s) {
    if (!ctx.knobs.pos_prior_on) return StationPositionPull{};
    const net::StationPositionCarry* pc = net::get(ctx.entities.stations, StationId{station}, &net::StationState::pos);
    return stationPositionPull(ctx.knobs, pc, name, now_s, stationPositionLastHarvestS(ctx));
}

void stationPositionRebirth(net::StationPositionCarry& pc, const std::array<double, 3>& sigma_enu, double now_s) {
    for (std::size_t a = 0; a < 3; ++a) {
        pc.enu[a].reset();
        pc.reborn_sigma[a] = (sigma_enu[a] > 0.0 && std::isfinite(sigma_enu[a])) ? sigma_enu[a] : 0.0;
    }
    pc.reborn_s = now_s;
    ++pc.reborns;
}

void networkStationPositionRebirth(NetworkRun& run, const NetworkEpoch& ep, int station,
                                   const std::array<double, 3>& sigma_enu) {
    // ---- From the run and the epoch ----
    NetworkRunContext& ctx = run.ctx;
    net::StationTable& sta_rows = ctx.entities.stations;   // written: pos
    StationPositionCounters& C = ctx.counters;             // written
    NetworkRunTraces& traces = run.traces;                 // written: the event
    const std::vector<NetStation>& stations = run.setup.stations;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (!ctx.knobs.pos_prior_on) return;
    if (station < 0 || static_cast<std::size_t>(station) >= stations.size()) return;
    net::StationPositionCarry& pc = net::put(sta_rows, StationId{station}, &net::StationState::pos);
    stationPositionRebirth(pc, sigma_enu, now_s);
    ++C.n_pos_rebirths;
    const std::string& name = stations[static_cast<std::size_t>(station)].name;
    double sig[3];
    for (int a = 0; a < 3; ++a) sig[a] = stationPositionStationBirthSigma(ctx.knobs, &pc, name, a, now_s);
    C.pos_rebirth_events.push_back(fmt::format("{} at second {:.1f} of the week ({:02d}:{:02d}:{:02d}), sigma east "
                                               "{:.4f} north {:.4f} up {:.4f} m, re-birth {}",
                                               name, t.tow, static_cast<int>(t.tow / 3600.0) % 24,
                                               static_cast<int>(t.tow / 60.0) % 60, static_cast<int>(t.tow) % 60,
                                               sig[0], sig[1], sig[2], pc.reborns));
    if (topo)
        traces.emitEvent(t, "TOPOLOGY", "sta_pos_reborn", "", name, sig[0], std::nullopt, "recouple",
                         fmt::format("sigma={:.4f},{:.4f},{:.4f};count={};frame=out", sig[0], sig[1], sig[2],
                                     pc.reborns));
}

// ---- PASS B station steps ----

void networkStationPositionBlockCols(StationCarryFrame& carry) {
    // ---- From the station build ----
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    const double pl_now_s = build.clock.pl_now_s;
    const int i = build.i;
    const NetStation& st = build.st;
    const std::map<int, int>& h2local = build.R.h2local;
    const bool legacy_local_inject = carry.legacy_local_inject;
    const bool do_amb_carry = carry.do_amb_carry;
    std::vector<LocalBlockCol>& pos_bc = carry.pos_bc;   // written
    // ---- End of the bindings ----
    if (!ctx.knobs.pos_prior_on) return;
    // The block is built only where the station's carry injects; elsewhere every axis with a
    // carry takes the backstop row in networkStationPositionRows.
    if (!(legacy_local_inject && do_amb_carry)) return;
    const net::StationPositionCarry* pc =
        net::get(ctx.entities.stations, StationId{i}, &net::StationState::pos);
    if (pc == nullptr) return;   // no carry yet: birth rows
    const double last_harvest_s = stationPositionLastHarvestS(ctx);
    for (int a = 0; a < 3; ++a) {
        const int slot = st.params.position[static_cast<std::size_t>(a)];
        if (slot < 0) continue;
        const auto hit = h2local.find(slot);
        if (hit == h2local.end()) continue;   // held (up at sigma 0) or no weighted row
        const std::optional<LocalCarry>& ent = pc->enu[static_cast<std::size_t>(a)];
        if (!ent) continue;                   // not carried yet: birth row
        // Back from a gap: not into the block, where the coupling rows' marginalization could widen
        // it; the return row of networkStationPositionRows carries it at most at the birth sigma.
        if (stationPositionReturning(ent->last_seen_s, last_harvest_s)) continue;
        // A position outlives a data gap: no horizon, the gap adds q times its length.  An opening
        // reached since the last harvest adds its sigma squared once (stationPositionVarEff).
        const double gap = std::max(0.0, pl_now_s - ent->last_seen_s);
        const double var_eff = stationPositionVarEff(ctx.knobs, pc, st.name, a, *ent, pl_now_s);
        if (!(var_eff > 0.0) || !std::isfinite(var_eff) || !std::isfinite(ent->value_abs))
            continue;                         // not pushed: the backstop row covers it
        // The column is the offset itself, linearized at 0 (the roster coordinate).
        LocalBlockCol col{static_cast<Eigen::Index>(hit->second), /*x_lin=*/0.0, &*ent, var_eff,
                          gap, /*vce_fac=*/1.0};
        col.is_rx_pos = true;
        pos_bc.push_back(col);
    }
}

StationStep networkStationPositionRows(StationBuild& build) {
    // ---- From the station build ----
    const NetworkRunContext& ctx = build.ctx;
    const double pl_now_s = build.clock.pl_now_s;
    const int i = build.i;
    const NetStation& st = build.st;
    StationAssembly& R = build.R;   // written: the record, the rows, the counters
    const std::map<int, int>& h2local = R.h2local;
    // ---- End of the bindings ----
    if (!ctx.knobs.pos_prior_on) return StationStep::Next;
    const net::StationPositionCarry* pc =
        net::get(ctx.entities.stations, StationId{i}, &net::StationState::pos);
    const double last_harvest_s = pc != nullptr ? stationPositionLastHarvestS(ctx)
                                                : -std::numeric_limits<double>::infinity();
    std::vector<std::tuple<Eigen::Index, double, double>> brows;   // (col, w, y)
    std::vector<std::size_t> baxis;                                // each row's axis
    for (int a = 0; a < 3; ++a) {
        const auto au = static_cast<std::size_t>(a);
        const int slot = st.params.position[au];
        if (slot < 0) continue;
        const auto hit = h2local.find(slot);
        if (hit == h2local.end()) continue;   // held or no weighted row: no column
        const Eigen::Index col = static_cast<Eigen::Index>(hit->second);
        R.pl_pos[au] = col;                   // the harvest's record
        R.pl_pos_present = true;
        if (R.pl_pos_folded[au]) continue;    // the carry folded: nothing more
        // The carry exists but did not fold (refused by the block's screen, no block built, or no
        // fallback row): the backstop, or the return from a gap (no coupling row reaches it); no
        // carry: the birth row (stationPositionPriorRow).
        const StationPositionPriorRow pr = stationPositionPriorRow(ctx.knobs, pc, st.name, a, pl_now_s, last_harvest_s);
        using Form = StationPositionPriorRow::Form;
        if (pr.form == Form::Birth) {
            ++R.pos_birth_rows;
            if (stationPositionIsOpen(ctx.knobs, pc, st.name, pl_now_s)) ++R.pos_own_birth_rows;
        } else {
            ++R.pos_backstop_rows;
            if (pr.form != Form::Backstop) ++R.pos_return_rows;
            if (pr.form == Form::ReturnCapped) ++R.pos_return_capped;
        }
        brows.emplace_back(col, pr.w, pr.y);
        baxis.push_back(au);
    }
    const Eigen::Index nb = static_cast<Eigen::Index>(brows.size());
    if (nb > 0) {
        const Eigen::Index m0 = R.A_s.rows();
        networkGrowBlockRows(R.A_s, R.A_r, R.w, R.y, nb);
        for (Eigen::Index k = 0; k < nb; ++k) {
            const auto& [bcol, bw, by] = brows[static_cast<std::size_t>(k)];
            R.A_r(m0 + k, bcol) = 1.0;
            R.w(m0 + k) = bw;
            R.y(m0 + k) = by;   // the linearization point is 0
            R.row_tags.push_back(RowTag{ContributionKind::RxPositionPrior, {}, {}});
            R.pos_prior_row[baxis[static_cast<std::size_t>(k)]] = m0 + k;   // an opening's re-solve edits it
        }
    }
    return StationStep::Next;
}

// ---- End of the PASS B station steps ----

// ---- PASS B serial tally ----

void networkStationPositionTally(NetworkRunContext& ctx, const std::vector<StationAssembly>& asm_res) {
    if (!ctx.knobs.pos_prior_on) return;
    StationPositionCounters& C = ctx.counters;
    for (const StationAssembly& Rc : asm_res) {
        C.n_pos_birth_rows    += Rc.pos_birth_rows;
        C.n_pos_own_birth_rows += Rc.pos_own_birth_rows;
        C.n_pos_backstop_rows += Rc.pos_backstop_rows;
        C.n_pos_return_rows   += Rc.pos_return_rows;
        C.n_pos_return_capped += Rc.pos_return_capped;
        C.n_pos_block_cols    += Rc.pl_blk_pos_cols;
        C.n_pos_not_folded    += Rc.pl_blk_pos_not_folded;
        C.n_pos_fallback_rows += Rc.pos_fallback_rows;
    }
}

// ---- Harvest ----

void networkHarvestRxPosition(NetworkRun& run, const NetworkEpoch& ep, HarvestBorder& border,
                              const std::vector<StationHarvestBlock>& blocks) {
    // ---- From the run, the epoch and the harvest ----
    NetworkRunContext& ctx = run.ctx;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const double pl_now_s = ep.clock.pl_now_s;
    StationPositionCounters& C = ctx.counters;           // written
    net::StationTable& sta_rows = ctx.entities.stations;  // written: pos
    NetworkRunTraces& traces = run.traces;                // written: the gap return's event
    const bool topo = run.config.getNetworkConfig().trace_topology;
    const GnssTime& t = ep.se.time;
    // ---- End of the bindings ----
    if (!ctx.knobs.pos_prior_on) return;

    // The previous harvest of any position: a station whose entries were all stamped then is in
    // the frame set (it was carried at the last harvest and is harvested now).  A station
    // returning from a gap is not, so its accumulated change steps nothing.
    const double prev_harvest_s = stationPositionLastHarvestS(ctx);

    struct Harvested {
        std::size_t i{0};
        net::StationPositionCarry pos;            ///< The station's entries after this harvest.
        bool in_frame{false};
        Eigen::Vector3d d_ecef{Eigen::Vector3d::Zero()};
    };
    std::vector<Harvested> got;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const StationHarvestBlock& sb = blocks[i];
        if (!sb.ok || est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (!R.pl_pos_present) continue;
        const std::size_t est_idx = static_cast<std::size_t>(est_index_of[i]);
        const std::shared_ptr<PlHarvestBlock> pblk = sb.segmentBlock(BlockSegment::RxPosition);
        Eigen::Index brow = sb.rowOf(BlockSegment::RxPosition);   // the segment's rows, axis order
        const net::StationPositionCarry* prev = net::get(sta_rows, StationId{static_cast<int>(i)},
                                                    &net::StationState::pos);
        Harvested h;
        h.i = i;
        if (prev != nullptr) h.pos = *prev;   // an axis without a column this epoch keeps its entry
        if (ctx.knobs.station_open && h.pos.first_s < 0.0) h.pos.first_s = pl_now_s;   // the response's guard
        bool all_prev = prev != nullptr;
        bool any = false;
        // A return from a gap (the re-coupling edge): the sigmas before and after, the birth sigma.
        bool back = false;
        double back_gap = 0.0;
        std::array<double, 3> sig_before{-1.0, -1.0, -1.0}, sig_after{-1.0, -1.0, -1.0}, sig_birth{-1.0, -1.0, -1.0};
        int n_opened = 0;   // axes whose carry crossed the station's start time since the last harvest
        Eigen::Vector3d d_enu = Eigen::Vector3d::Zero();
        for (std::size_t a = 0; a < 3; ++a) {
            const Eigen::Index col = R.pl_pos[a];
            if (col < 0) continue;
            const Eigen::Index row = brow++;
            if (col >= sb.xr.size()) { ++C.n_pos_stash_fail; h.pos.enu[a].reset(); continue; }
            const double value = sb.xr(col);   // the offset: the linearization point is 0
            Eigen::VectorXd cross;
            auto hc = networkHarvestColumn(run, ep, border, est_idx, col, pblk ? &sb.cols : nullptr,
                                           pblk ? &cross : nullptr);
            const double var = hc.first;
            if (!std::isfinite(value) || !(var > 0.0) || !std::isfinite(var)) {
                ++C.n_pos_stash_fail;
                h.pos.enu[a].reset();   // born again next epoch, counted
                all_prev = false;
                continue;
            }
            LocalCarry ent{value, var, pl_now_s, std::move(hc.second)};
            if (pblk && cross.size() == pblk->C.rows() && row < pblk->C.rows()) {
                pblk->C.row(row) = cross.transpose();
                ent.blk     = pblk;
                ent.blk_idx = static_cast<int>(row);
            }
            if (prev != nullptr && prev->enu[a]
                && stationPositionOpeningVar(ctx.knobs, stations[i].name, static_cast<int>(a),
                                             prev->enu[a]->last_seen_s, pl_now_s) > 0.0)
                ++n_opened;
            const bool had = prev != nullptr && prev->enu[a]
                             && std::abs(prev->enu[a]->last_seen_s - prev_harvest_s) <= 1e-6;
            if (had) d_enu(static_cast<Eigen::Index>(a)) = value - prev->enu[a]->value_abs;
            else all_prev = false;
            if (prev != nullptr && prev->enu[a] && stationPositionReturning(prev->enu[a]->last_seen_s, prev_harvest_s)) {
                back = true;
                back_gap = std::max(back_gap, pl_now_s - prev->enu[a]->last_seen_s);
                sig_before[a] = std::sqrt(std::max(0.0, prev->enu[a]->var));
                sig_after[a] = std::sqrt(var);
                sig_birth[a] = stationPositionStationBirthSigma(ctx.knobs, prev, stations[i].name, static_cast<int>(a),
                                                                pl_now_s);
                const double ratio = sig_birth[a] > 0.0 ? sig_after[a] / sig_birth[a] : 0.0;
                if (ratio > C.pos_gap_return_ratio_max) {
                    C.pos_gap_return_ratio_max = ratio;
                    C.pos_gap_return_ratio_sta = stations[i].name + " " + kPositionAxisName[a];
                }
            }
            h.pos.enu[a] = std::move(ent);
            any = true;
            ++C.n_pos_stash;
        }
        if (!any) continue;
        if (back) {
            ++C.n_pos_gap_returns;
            if (topo) {
                auto three = [](const std::array<double, 3>& s) {
                    std::string o;
                    for (std::size_t k = 0; k < 3; ++k)
                        o += (k == 0 ? "" : ",") + (s[k] >= 0.0 ? fmt::format("{:.5f}", s[k]) : std::string("-"));
                    return o;
                };
                traces.emitEvent(t, "TOPOLOGY", "pos_gap_return", "", stations[i].name, back_gap, std::nullopt,
                                 "recouple",
                                 fmt::format("gap_s={:.1f};sig_before={};sig_after={};sig_birth={}", back_gap,
                                             three(sig_before), three(sig_after), three(sig_birth)));
            }
        }
        if (n_opened > 0) {
            C.n_pos_open_axes += n_opened;
            const double tow = pl_now_s - 604800.0 * std::floor(pl_now_s / 604800.0);
            C.pos_open_events.push_back(fmt::format("{} at second {:.1f} of the week ({:02d}:{:02d}:{:02d}), {} axis(es)",
                                                    stations[i].name, tow, static_cast<int>(tow / 3600.0) % 24,
                                                    static_cast<int>(tow / 60.0) % 60, static_cast<int>(tow) % 60,
                                                    n_opened));
        }
        // A station at its own sigmas, once open, moves on its own: it is not in the frame set.  Nor
        // is a station re-born at the verdict's return (to the end of the run).
        h.in_frame = all_prev && !stationPositionIsOpen(ctx.knobs, prev, stations[i].name, pl_now_s)
                     && h.pos.reborn_s < 0.0;
        if (h.in_frame) h.d_ecef = positionEnuToEcefAt(stations[i].ecef) * d_enu;
        got.push_back(std::move(h));
    }

    // The frame condition (rate form): the mean change of the frame set, removed from every
    // station harvested now.  Only the estimated axes move; with up held, only the horizontal
    // projection of the mean is removed.
    if (ctx.knobs.pos_frame_nnt) {
        std::vector<Eigen::Vector3d> d;
        for (const Harvested& h : got)
            if (h.in_frame) d.push_back(h.d_ecef);
        if (d.size() >= 2) {
            const Eigen::Vector3d m = stationPositionFrameMean(d);
            const double norm = m.norm();
            ++C.n_pos_frame_epochs;
            if (norm > 1e-4) ++C.n_pos_frame_over_01mm;
            C.pos_frame_max_m = std::max(C.pos_frame_max_m, norm);
            C.pos_frame_removed_m.push_back(norm);
            for (Harvested& h : got) {
                const Eigen::Vector3d m_enu = stationPositionEnuOf(m, stations[h.i].ecef);
                for (std::size_t a = 0; a < 3; ++a)
                    if (asm_res[h.i].pl_pos[a] >= 0 && h.pos.enu[a]
                        && std::abs(h.pos.enu[a]->last_seen_s - pl_now_s) <= 1e-6)
                        h.pos.enu[a]->value_abs -= m_enu(static_cast<Eigen::Index>(a));
            }
        }
    }
    for (Harvested& h : got)
        net::put(sta_rows, StationId{static_cast<int>(h.i)}, &net::StationState::pos) = std::move(h.pos);
}

// ---- Observer ----

void networkStationPositionTrace(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    StationPositionCounters& C = run.ctx.counters;   // written: its own row count
    std::ofstream& out = run.traces.station_position_trace;   // written
    const std::vector<NetStation>& stations = run.setup.stations;
    const net::StationTable& sta_rows = ctx.entities.stations;
    const double now_s = ep.clock.pl_now_s;
    const long long n_epoch = static_cast<long long>(ctx.counters.n_loop_epochs);
    // ---- End of the bindings ----
    if (!ctx.knobs.pos_prior_on) return;   // arming gate: network.station_position_prior
    if (!out.is_open() || n_epoch % 10 != 0) return;
    const double week = std::floor(now_s / 604800.0);
    const double tow  = now_s - 604800.0 * week;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const net::StationPositionCarry* pc =
            net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::pos);
        if (pc == nullptr) continue;
        std::string v, s;
        for (const std::optional<LocalCarry>& e : pc->enu) {
            v += e ? fmt::format(",{:.5f}", e->value_abs) : std::string(",");
            s += e ? fmt::format(",{:.5f}", std::sqrt(std::max(0.0, e->var))) : std::string(",");
        }
        out << fmt::format("{:.0f},{:.1f},{}{}{}\n", week, tow, stations[i].name, v, s);
        ++C.n_pos_trace_rows;
    }
}

// ---- Run-end report ----

int networkStationPositionRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    if (!ctx.knobs.pos_prior_on) return 0;
    const StationPositionCounters& C = ctx.counters;
    const std::vector<NetStation>& stations = v.setup.stations;
    log->info("Network: station position prior: {} birth row(s), {} carried column(s) folded in the "
              "block, {} by the scalar fallback, {} not folded (block not positive definite), {} "
              "backstop row(s); {} axis entries harvested, {} refused; frame condition ({}): {} "
              "harvest(s), removed mean median {:.3f} mm, largest {:.3f} mm, {} over 0.1 mm; {} trace "
              "row(s).",
              C.n_pos_birth_rows, C.n_pos_block_cols, C.n_pos_fallback_rows, C.n_pos_not_folded,
              C.n_pos_backstop_rows, C.n_pos_stash, C.n_pos_stash_fail,
              ctx.knobs.pos_frame_nnt ? "rate_nnt" : "none", C.n_pos_frame_epochs,
              1e3 * positionMedian(C.pos_frame_removed_m), 1e3 * C.pos_frame_max_m,
              C.n_pos_frame_over_01mm, C.n_pos_trace_rows);
    // The stations at their own sigmas: each one's sigmas and its offset at the end.
    for (const NetworkStationPositionSigma& e : ctx.knobs.pos_sigma_by_station) {
        std::string at_end = "not carried";
        for (std::size_t si = 0; si < stations.size(); ++si) {
            if (stations[si].name != e.station) continue;
            const net::StationPositionCarry* pc =
                net::get(ctx.entities.stations, StationId{static_cast<int>(si)}, &net::StationState::pos);
            if (pc == nullptr) break;
            at_end.clear();
            for (std::size_t a = 0; a < 3; ++a)
                at_end += fmt::format("{}{} {}", a == 0 ? "" : ", ", kPositionAxisName[a],
                                      pc->enu[a] ? fmt::format("{:+.2f} cm", 1e2 * pc->enu[a]->value_abs)
                                                 : std::string("-"));
            break;
        }
        const std::string from = e.from_tow_s >= 0.0
                                     ? fmt::format(" from second {:.1f} of the GPS week", e.from_tow_s)
                                     : std::string();
        log->info("Network: station position prior, own sigmas at {}{}: east and north {:.4f} m, up {:.4f} m, "
                  "out of the frame condition; offset at the end {}.",
                  e.station, from, e.sigma_h_m, e.sigma_u_m, at_end);
    }
    bool any_from = false;
    for (const NetworkStationPositionSigma& e : ctx.knobs.pos_sigma_by_station) any_from = any_from || e.from_tow_s >= 0.0;
    if (any_from) {
        std::string list;
        for (const std::string& s : C.pos_open_events) list += (list.empty() ? "" : "; ") + s;
        log->info("Network: station position prior: {} axis opening(s) at a start time: {}.", C.n_pos_open_axes,
                  list.empty() ? std::string("none (no carried axis reached its start time)") : list);
    }
    if (!ctx.knobs.pos_sigma_by_station.empty())
        log->info("Network: station position prior: {} birth row(s) at the own sigmas of {} station(s).",
                  C.n_pos_own_birth_rows, ctx.knobs.pos_sigma_by_station.size());
    // The re-coupling edges: the returns from a gap and the re-births at the verdict's return.
    log->info("Network: station position prior, returns from a gap: {} station harvest(s) back from a gap; {} "
              "axis row(s) entered as the return row (not in the block), {} capped at the birth sigma; the largest "
              "carried sigma after a return is {:.2f} times the birth sigma{}.",
              C.n_pos_gap_returns, C.n_pos_return_rows, C.n_pos_return_capped, C.pos_gap_return_ratio_max,
              C.pos_gap_return_ratio_sta.empty() ? std::string() : " (" + C.pos_gap_return_ratio_sta + ")");
    if (ctx.knobs.station_verdict_return) {
        std::string list;
        for (const std::string& s : C.pos_rebirth_events) list += (list.empty() ? "" : "; ") + s;
        log->info("Network: station position prior, re-births at the station verdict's return: {}{}{}; each re-born "
                  "station is out of the frame set to the end of the run.",
                  C.n_pos_rebirths, list.empty() ? "" : ": ", list);
    }
    // The learned offsets at the end, per axis: the stations over 1, 2 and 5 cm and the largest.
    for (std::size_t a = 0; a < 3; ++a) {
        long long n1 = 0, n2 = 0, n5 = 0, n = 0;
        double big = 0.0;
        std::string big_sta;
        for (const auto& kv : ctx.entities.stations) {
            if (!kv.second.pos || !kv.second.pos->enu[a]) continue;
            const double x = kv.second.pos->enu[a]->value_abs;
            ++n;
            if (std::abs(x) > 0.01) ++n1;
            if (std::abs(x) > 0.02) ++n2;
            if (std::abs(x) > 0.05) ++n5;
            if (std::abs(x) > std::abs(big)) {
                big = x;
                const auto si = static_cast<std::size_t>(kv.first.index);
                big_sta = si < stations.size() ? stations[si].name : std::to_string(kv.first.index);
            }
        }
        if (n == 0) continue;
        log->info("Network: station position prior, {}: {} station(s) carried, {} over 1 cm, {} over "
                  "2 cm, {} over 5 cm; largest {:+.2f} cm at {}.",
                  kPositionAxisName[a], n, n1, n2, n5, 1e2 * big, big_sta.empty() ? "-" : big_sta);
    }
    if (C.n_pos_stash > 0 && C.n_pos_block_cols + C.n_pos_fallback_rows + C.n_pos_backstop_rows == 0)
        log->warn("Network: station position prior INERT: offsets were harvested but no carried "
                  "offset ever folded; the positions acted only through their birth rows.  Read "
                  "the run as the prior OFF, not as its test.");
    return 0;
}

} // namespace GnssProcessor
