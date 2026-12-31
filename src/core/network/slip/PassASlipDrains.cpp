/**
 * @file PassASlipDrains.cpp
 * @brief The PASS A response drain stages declared in PassASlipDrains.hpp.
 */

#include "network/slip/PassASlipDrains.hpp"

#include "network/slip/GfArcJump.hpp"          // networkSlipDrainGfArcJump
#include "network/slip/ThreeCarrier.hpp"       // networkSlipDrainThreeCarrier
#include "network/slip/SlipQc.hpp"             // the drain seams
#include "network/slip/HeldSide.hpp"           // the values over a stop
#include "network/slip/StationMoveBlock.hpp"  // neighbours read together over a stop
#include "network/slip/StationMoveField.hpp"  // ... as a smooth field of displacements
#include "network/slip/StationMovePlace.hpp"  // ... and opened about their new places
#include "network/assembly/Responses.hpp"     // prmRespond, ResponseSite
#include "network/assembly/SignalRoster.hpp"  // signalRosterModelledArcs
#include "network/state/ArcLedger.hpp"        // ArcReentryEpoch, the re-entry population
#include "network/state/Entities.hpp"         // net::relevelPendMap, net::assignSatFlags
#include "network/ar/ArSuspect.hpp"           // arSuspectNote
#include "network/carry/Inject.hpp"           // the injected free_epoch directive
#include "network/carry/ZwdCarry.hpp"         // zwdEventRespond: a station back at its old place
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"           // StateKeys::makeAmbiguityKey (the slip mask)
#include "math/Coordinates.hpp"                // the axes of a station's move
#include "math/TimeUtils.hpp"                  // TimeUtils::continuousGpsSeconds (the slip mask)
#include "network/ar/RingFix.hpp"              // NetworkRingFix: the slip mask's arc and counters
#include "network/diag/RunTraces.hpp"          // the mask's event row
#include "network/qc/StationOpen.hpp"          // StationOpenCounters (route C's restart), route D
#include "network/slip/StopReturn.hpp"         // the detectors as they were before a stop (route D over it)
#include "network/state/StationParams.hpp"     // markPendingReseed
#include "slip/IfPhaseSlipDetector.hpp"
#include <cmath>
#include <fmt/format.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace GnssProcessor {

std::map<net::ArcTuple, RelevelPend> passAMwRefloatStage(const PassAView& v, bool mw_carry_warm,
                                                         const bool datum_detect_on,
                                                         RelevelEpochState* relevel_ptr,
                                                         const CommonBandEpoch* common_band_ptr) {
    const SyncedEpoch& se = v.se;
    NetworkRunContext& ctx = v.ctx;
    net::NetworkEntities& entities = ctx.entities;   // written: sats
    NetworkRunTraces& traces = v.traces;
    const GnssConfig& config_ = v.config_;
    auto log = v.log;
    auto& stations = v.stations;
    std::vector<std::vector<PppObservation>>& modeled = v.modeled;
    std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;
    SlipQcChannel& qc = v.qc;
    const int n_sta_total = v.n_sta_total;
    const bool carry_invariant = v.carry_invariant;
    net::ArcTable& arc_rows = v.arc_rows;
    const int i_lo = v.i_lo;
    PassABuffers& pa = v.pa;

    // The datum-station slip re-reference's carry erases, read off the
    // drain's own counter around the call (serial: between the two parallel regions).
    const long long dse0 = qc.counters.datum_slip_carry_erases;
    // The datum re-reference queues as the drain takes them: copied in
    // from the satellite table and written back when the drain may have changed them.
    std::set<std::string> datum_reref_pb_sats =
        net::satSet(ctx.entities.sats, &net::SatelliteState::datum_reref_pb);
    std::set<std::string> datum_reref_amb_sats =
        net::satSet(ctx.entities.sats, &net::SatelliteState::datum_reref_amb);
    // The bridge pends as the drains below take them: copied in from
    // the lines of sight here and written back after the last drain.
    std::map<net::ArcTuple, RelevelPend> relevel_pend = net::relevelPendMap(ctx.entities.los);
    networkSlipDrainMwRefloat(pa, config_, stations, present, modeled, i_lo,
                              n_sta_total, carry_invariant, mw_carry_warm,
                              carry_slipped_ambs, qc.epoch, qc.params, qc.hist,
                              qc.counters, se, traces, log,
                              datum_detect_on ? &datum_reref_pb_sats : nullptr,
                              datum_detect_on ? &datum_reref_amb_sats : nullptr,
                              datum_detect_on ? &ctx.carry.refsat_mark_sats : nullptr,
                              datum_detect_on ? &arc_rows : nullptr,
                              relevel_ptr,
                              relevel_ptr ? &relevel_pend : nullptr,
                              relevel_ptr ? &arc_rows : nullptr,
                              // Simulation-only oracle slip response: null unless
                              // network.cycle_slip.oracle_relevel armed the run,
                              // so the off path never reaches a hook call
                              // (structurally byte-identical).
                              ctx.carry.slip_oracle.get(),
                              common_band_ptr,
                              // The MW re-flag rule reads each band's last re-level.
                              &arc_rows,
                              // The receiver's flag needs no reference of ours: the resume warm-up does not hold it back.
                              v.carry_warm);
    if (datum_detect_on) {
        net::assignSatFlags(entities, &net::SatelliteState::datum_reref_pb, datum_reref_pb_sats);
        net::assignSatFlags(entities, &net::SatelliteState::datum_reref_amb, datum_reref_amb_sats);
    }
    prmRespond(ctx.counters.prm_resp, ResponseSite::AmbDatumSlipErase,
               qc.counters.datum_slip_carry_erases - dse0);
    return relevel_pend;
}

void passAIfTdStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                    std::map<net::ArcTuple, RelevelPend>& relevel_pend,
                    const CommonBandEpoch* common_band_ptr,
                    IfTdSatClockSink* sat_clock_ptr,
                    IfTdSatCentreSink* sat_centre_ptr,
                    const StationMoveEpoch* station_moves,
                    const SatelliteStepEpoch* satellite_steps) {
    const SyncedEpoch& se = v.se;
    NetworkRunContext& ctx = v.ctx;
    NetworkRunTraces& traces = v.traces;
    const GnssConfig& config_ = v.config_;
    auto log = v.log;
    bool carry_warm = v.carry_warm;
    auto& stations = v.stations;
    std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;
    SlipQcChannel& qc = v.qc;
    const int n_sta_total = v.n_sta_total;
    const bool carry_invariant = v.carry_invariant;
    const bool trace_flag_rates = v.trace_flag_rates;
    net::ArcTable& arc_rows = v.arc_rows;
    auto& fr_if_slip = v.fr_if_slip;
    const int i_lo = v.i_lo;
    PassABuffers& pa = v.pa;

    // The mark sink is passed only when network.mark_refsat_reset_disc is armed, so
    // the off path passes nullptr and the driver's insert is never reached (byte-identical).
    networkSlipIfTdDriver(pa, config_, stations, present, i_lo, n_sta_total,
                          carry_invariant, carry_warm, carry_slipped_ambs,
                          trace_flag_rates, fr_if_slip, se, traces, log,
                          config_.networkMarkRefsatResetDisc()
                              ? &ctx.carry.refsat_mark_sats : nullptr,
                          relevel_ptr,
                          relevel_ptr ? &arc_rows : nullptr,
                          relevel_ptr ? &qc.counters : nullptr,
                          relevel_ptr ? &relevel_pend : nullptr,
                          // The qualified raw verdicts (d_gf) and per-station
                          // empirical step scales of the GF bridge, only when
                          // network.cycle_slip.relevel_bridge_gf is armed (nullptr
                          // keeps the off path inert).
                          config_.networkCycleSlipRelevelBridgeGf() ? &qc.epoch : nullptr,
                          config_.networkCycleSlipRelevelBridgeGf() ? &qc.hist : nullptr,
                          ctx.carry.slip_oracle.get(),    // simulation-only oracle
                          common_band_ptr,                // common-band scope
                          // Pair-width tally: always passed, because the
                          // per-pair-kind tally is knob-independent telemetry
                          // (network.cycle_slip.if_phase_td_pairs), so a `first`
                          // run's run-end clause already sizes what the one
                          // watched pair sees.
                          // Counters only; the solve, the products and the event
                          // rows are untouched while the knob is `first`.
                          &ctx.counters.n_iftd_pair,
                          // Satellite clock event sink: null unless
                          // network.cycle_slip.if_phase_td_sat_clock_event armed the run,
                          // so the off path never reaches the classification.
                          sat_clock_ptr,
                          // Two-way centring sink: null unless
                          // network.cycle_slip.if_phase_td_sat_centre armed the run.
                          sat_centre_ptr,
                          // The GF trigger's IF-TD witness: null unless
                          // network.cycle_slip.gf_arc_jump_witness_k armed the run.
                          qc.params.gf_jump.witness_k > 0.0 ? &qc.epoch.if_td_ratio : nullptr,
                          // The GF trigger's joint form: null unless
                          // network.cycle_slip.gf_arc_jump_joint_bar or _hybrid_m armed the run.
                          qc.params.gf_jump.jointArmed() ? &qc.epoch.if_td_sample : nullptr,
                          // The stations' own moves: null unless network.station_open_move armed the run.
                          station_moves,
                          // The satellites' own steps, out of the joint and hybrid forms' samples only.
                          satellite_steps);
}

namespace {

/// The text of a station's move for its event.
std::string stationMoveDetail(const StationMoveReading& r, const NetStation& st) {
    const StationMoveFit& f = r.say.fit;
    const Coordinates::Llh llh = Coordinates::ecefToLlh(st.ecef);
    const Eigen::Vector3d enu = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad).transpose() * f.d;
    std::string out;
    for (const int k : f.out.arcs) out += (out.empty() ? "" : "+") + r.in.rows[static_cast<std::size_t>(k)].sat;
    for (const std::string& sat : f.out.refs) out += (out.empty() ? "" : "+") + sat + "(reference)";
    return fmt::format("east_m={:.4f};north_m={:.4f};up_m={:.4f};rms_m={:.4f};worst={:.3f};dof={};global_p={:.2g};arcs={};"
                       "over_bar={};left_out={};values={}",
                       enu.x(), enu.y(), enu.z(), f.rms_m, f.worst, f.dof, f.globalP(), r.in.rows.size(),
                       r.in.over_bar, out.empty() ? "none" : out, r.steps_out ? "satellite_steps_out" : "own")
           + (r.say.by == StationMoveReadBy::Block ? ";read=block" : r.say.by == StationMoveReadBy::Field ? ";read=field" : "");
}

/// The level of one reading of the epoch: with the satellites' steps taken out of the slip test there are two.
double stationMoveReadingLevel(const PassAView& v) {
    const bool twice = v.config_.getNetworkConfig().slip_qc.if_phase_td_sat_centre == SlipQcConfig::IfTdCentre::Satellite;
    return stationMoveLevel(v.ctx.knobs.open_move_false_per_day, v.dt, twice ? 2 : 1);
}

}  // namespace

StationMoveEpoch passAStationMoveReadStage(const PassAView& v, bool over_stop) {
    StationMoveEpoch out;
    if (!v.ctx.knobs.open_move) return out;
    out.armed = true;
    out.read = stationMoveReadings(v.stations, v.present, v.modeled, v.i_lo, v.n_sta_total, v.config_,
                                   /*steps=*/nullptr, stationMoveReadingLevel(v), over_stop);
    for (const auto& [s, r] : out.read.station)
        if (r.say.moved()) out.displaced.insert(s);
    return out;
}

StationOpenDecision passAStationMoveSettleStage(const PassAView& v, const SatelliteStepEpoch* steps, StationMoveEpoch& moves) {
    if (!moves.armed) return {};
    NetworkRunContext& ctx = v.ctx;
    StationOpenCounters& c = ctx.carry.station_open.counters;   // written
    const std::vector<NetStation>& stations = v.stations;
    const auto event = [&](const char* name, int s, const char* action, const std::string& before = {},
                           const std::string& after = {}) {
        const NetStation& st = stations[static_cast<std::size_t>(s)];
        const StationMoveReading& r = moves.read.station.at(s);
        v.traces.emitEvent(v.se.time, "STATION_OPEN", name, "", st.name, r.say.stat, r.say.bar, action,
                           before + stationMoveDetail(r, st) + after);
    };
    ++c.d_epochs;
    c.d_expected += stationMoveLevel(ctx.knobs.open_move_false_per_day, v.dt, /*readings=*/1);
    if (steps)
        stationMoveSettle(moves.read, stationMoveReadings(stations, v.present, v.modeled, v.i_lo, v.n_sta_total,
                                                          v.config_, steps, stationMoveReadingLevel(v)));

    // The stations read as moved, and the bursts of slips no move explains.
    std::map<int, double> moved;   // station -> its statistic
    std::set<int> by_field;        // of them, read as one field over a stop
    for (const auto& [s, r] : moves.read.station) {
        ++c.d_station_epochs;
        if (r.say.moved()) {
            ++c.d_read;
            if (r.steps_out) ++c.d_read_steps_out;
            moved[s] = r.say.stat;
            if (r.say.by == StationMoveReadBy::Field) by_field.insert(s);
        } else if (r.in.over_bar >= kStationMoveTriggerArcs) {
            const char* why = stationMoveCauseName(r.say.cause);
            ++c.d_unexplained[why];
            event("arcs_unexplained", s, "none", fmt::format("cause={};", why));
        }
    }

    const StationOpenDecision d =
        networkStationOpenRouteD(ctx, stations, v.traces, v.se.time, v.pl_now_s, moved, by_field, &moves.places);
    for (const auto& [s, refusal] : d.refused) {   // the slip test's own answer stays
        const char* why = stationOpenRefusalName(refusal);
        ++c.d_refused[why];
        event("station_move_refused", s, "refuse", fmt::format("cause={};", why));
    }
    for (const int s : d.open) {
        const StationMoveReading& r = moves.read.station.at(s);
        int kept = 0, slipped = 0;
        for (std::size_t k = 0; k < r.in.rows.size(); ++k) {
            const StationMoveRow& row = r.in.rows[k];
            const double left = r.say.fit.left_m[k];
            moves.left_m[{ s, row.sat, row.pair }] = moves.read.median_m.at(row.pair) + left;
            if (std::abs(left) > row.thr_m) ++slipped;
            else if (std::abs(row.seen_m) > row.thr_m) ++kept;
        }
        const auto [refs_kept, refs_added] = stationMoveResets(r, v.pa.sta_if_resets[static_cast<std::size_t>(s)]);
        c.d_arcs_kept += kept;
        c.d_arcs_slipped += slipped;
        c.d_refs_kept += refs_kept;
        c.d_refs_slipped += static_cast<long long>(r.say.fit.out.refs.size());
        event("station_move", s, "open", {},
              fmt::format(";arcs_kept={};arcs_slipped={};references_kept={};references_added={}", kept, slipped, refs_kept,
                          refs_added));
    }
    return d;
}

/// The slip test's values over the stop, from the detectors that were run on it (@p own names their stations).
static std::vector<HeldSideValue> stopValues(const PassAView& v, const std::map<int, std::unique_ptr<IfPhaseSlipDetector>>& own) {
    std::vector<HeldSideValue> out;
    for (const auto& [i, detector] : own) {
        const std::size_t u = static_cast<std::size_t>(i);
        std::map<std::string, const Eigen::Vector3d*> los;
        for (const PppObservation& o : v.modeled[u])
            if (o.los.allFinite() && o.los.squaredNorm() > 0.5) los[o.satellite] = &o.los;
        for (const auto& [sat, j] : v.stations[u].if_slip->getLastIfJumps()) {
            const auto e = los.find(sat);
            if (!j.valid || !std::isfinite(j.delta_grad_m) || e == los.end()) continue;
            out.push_back({i, sat, j.delta_grad_m, *e->second, ifElevMap(j.elevation_deg)});
        }
    }
    return out;
}

/// One row for a group and one for each of its stations: what was read of them with their neighbours.
static void blockEvents(const PassAView& v, const StationMoveBlockInput& in, const PatchReading& r) {
    const auto name = [&](int k) { return v.stations[static_cast<std::size_t>(in.station[static_cast<std::size_t>(k)])].name; };
    for (std::size_t j = 0; j < r.groups.size(); ++j) {
        const PatchGroup& g = r.groups[j];
        std::string members;
        for (std::size_t k = 0; j > 0 && k < g.stations.size(); ++k)
            if (g.stations[k]) members += (members.empty() ? "" : "+") + name(static_cast<int>(k));
        v.traces.emitEvent(v.se.time, "STATION_OPEN", "block_read", "", "", g.beyond, std::nullopt, patchVerdictName(g.verdict),
                           fmt::format("group={};stations={};east_m={:.4f};north_m={:.4f};up_m={:.4f};sigma_across_m={:.4f};"
                                       "rest_weight={:.3g};asked={};arcs={};sat_spread_m={:.4f};dof={};members={}",
                                       j, std::count(g.stations.begin(), g.stations.end(), char{1}), g.move.x(), g.move.y(),
                                       g.move.z(), g.sigma_across_m, g.rest_weight, r.stations, r.arcs, r.part_spread_m, r.dof,
                                       members.empty() ? "the_others" : members));
    }
    for (const PatchStationRead& s : r.read)
        v.traces.emitEvent(v.se.time, "STATION_OPEN", "block_station", "", name(s.station), s.evidence + s.odds, r.needed,
                           patchStationVerdictName(s.verdict),
                           fmt::format("group={};evidence={:.2f};odds={:.2f};other_move={:.2f}", s.group, s.evidence, s.odds, s.other));
}

std::set<int> passAStationMoveBlockStage(const PassAView& v, StationMoveEpoch& moves) {
    if (!v.ctx.knobs.open_move_block || v.slip_ev.stop_values.empty()) return {};
    StationOpenCounters& c = v.ctx.carry.station_open.counters;   // written
    const StationMoveBlockInput in = stationMoveBlockInput(v.slip_ev.stop_values, moves.read, v.modeled, v.stations, v.dt);
    const PatchReading r = patchScan(in.in, v.config_.getNetworkConfig().ring_fix.network_stop_test_level, v.ctx.knobs.open_group_min);
    ++c.block_stops;
    for (std::size_t j = 1; j < r.groups.size(); ++j) {
        ++c.block_groups;
        ++c.block_verdicts[patchVerdictName(r.groups[j].verdict)];
    }
    blockEvents(v, in, r);

    std::set<int> named;
    for (const PatchStationRead& s : r.read) {
        if (s.verdict != PatchStationVerdict::Moved) continue;
        const int i = in.station[static_cast<std::size_t>(s.station)];
        const auto it = moves.read.station.find(i);
        if (it == moves.read.station.end()) continue;
        const Coordinates::Llh llh = Coordinates::ecefToLlh(v.stations[static_cast<std::size_t>(i)].ecef);
        if (it->second.say.moved()) ++c.block_named_too;
        stationMoveTakeBlock(it->second, Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad) * r.groups[static_cast<std::size_t>(s.group)].move,
                             (s.evidence + s.odds) / std::log(10.0), r.needed / std::log(10.0));
        moves.displaced.insert(i);
        named.insert(i);
    }
    c.block_named += static_cast<long long>(named.size());
    return named;
}

/// One row for the stop and one for each station that moved or stands alone in the field.
static void fieldEvents(const PassAView& v, const StationMoveBlockInput& in, const FieldReading& r) {
    const auto name = [&](int k) { return v.stations[static_cast<std::size_t>(in.station[static_cast<std::size_t>(k)])].name; };
    const auto named = [&](const std::set<FieldStationVerdict>& which) {
        std::string out;
        for (const FieldStationRead& s : r.read)
            if (which.count(s.verdict)) out += (out.empty() ? "" : "+") + name(s.station);
        return out.empty() ? std::string("none") : out;
    };
    using Say = FieldStationVerdict;
    v.traces.emitEvent(v.se.time, "STATION_OPEN", "field_read", "", "", r.gain, r.needed, fieldVerdictName(r.verdict),
                       fmt::format("stations={};in_reach={};out_of_reach={};arcs={};size_m={:g};length_km={:g};sat_spread_m={:.4f};moved={};at_rest={};"
                                   "between={};alone={}",
                                   r.stations, r.in_reach, r.out_of_reach, r.arcs, r.size_m, r.length_m / 1000.0, r.part_spread_m,
                                   named({Say::Moved, Say::MovedBeside}), named({Say::AtRest}), named({Say::Between}), named({Say::Alone})));
    for (const FieldStationRead& s : r.read)
        if (s.moved() || s.verdict == Say::Alone)
            v.traces.emitEvent(v.se.time, "STATION_OPEN", "field_station", "", name(s.station), s.evidence, s.needed,
                               fieldStationVerdictName(s.verdict),
                               fmt::format("east_m={:.4f};north_m={:.4f};up_m={:.4f};sigma_across_m={:.4f}", s.move.x(), s.move.y(),
                                           s.move.z(), s.sigma_across_m));
}

/// The stations with a carried position that could not be read over the stop: nobody knows whether they moved.
static std::vector<int> fieldUnread(const PassAView& v, const StationMoveBlockInput& in, const FieldReading& r, const StationMoveEpoch& moves) {
    std::set<int> read;
    for (const FieldStationRead& s : r.read) {
        const int i = in.station[static_cast<std::size_t>(s.station)];
        if (moves.read.station.count(i) > 0 && s.move.allFinite()) read.insert(i);
    }
    std::vector<int> out;
    for (int i = 0; i < static_cast<int>(v.stations.size()); ++i) {
        const net::StationPositionCarry* pc = net::get(v.ctx.entities.stations, StationId{i}, &net::StationState::pos);
        if (read.count(i) == 0 && pc != nullptr && pc->enu[0]) out.push_back(i);
    }
    return out;
}

/// Where a field moved a large share of the stations: every one that was read goes to route D with its new place.  An empty set: a wide
/// reading that the network does not confirm, the field opens nobody.  Nothing: the field answers as without the key.
static std::optional<std::set<int>> fieldPlaces(const PassAView& v, const StationMoveBlockInput& in, const FieldReading& r, StationMoveEpoch& moves) {
    if (!v.ctx.knobs.open_field_place || r.verdict != FieldVerdict::Moved) return std::nullopt;
    StationOpenCounters& c = v.ctx.carry.station_open.counters;   // written
    const std::vector<int> unread = fieldUnread(v, in, r, moves);
    const FieldPlaceCount n = fieldPlaceCount(r, v.ctx.knobs.open_place_sigmas, v.ctx.knobs.open_place_share,
                                              static_cast<int>(r.read.size() + unread.size()));
    ++c.place_stops;
    v.traces.emitEvent(v.se.time, "STATION_OPEN", "field_place", "", "", static_cast<double>(n.moved), static_cast<double>(n.needed),
                       n.acts ? "acts" : n.unconfirmed ? "unconfirmed" : "too_few",
                       fmt::format("read={};of={};over_the_limit={};needed={};needed_of_read={};sigmas={:g};share={:g}", n.read, n.all, n.moved,
                                                                n.needed, n.needed_of_read, v.ctx.knobs.open_place_sigmas, v.ctx.knobs.open_place_share));
    if (n.unconfirmed) {
        ++c.place_unconfirmed;
        return std::set<int>{};
    }
    if (!n.acts) return std::nullopt;
    ++c.place_acted;
    networkStationPlaceOvertake(v.ctx, v.stations, v.traces, v.se.time);
    const int least = !v.ctx.knobs.open_place_hold_one ? -1 : fieldPlaceLeastMoved(r, v.ctx.knobs.open_place_sigmas, [&](int k) {
        return networkStationOpenFloorAsk(v.ctx, v.stations, {in.station[static_cast<std::size_t>(k)]}, v.pl_now_s).asked == 1;
    });
    std::set<int> handed;
    for (const FieldStationRead& s : r.read) {
        const int i = in.station[static_cast<std::size_t>(s.station)];
        const auto it = moves.read.station.find(i);
        if (it == moves.read.station.end() || !s.move.allFinite()) continue;
        if (s.station == least) {
            ++c.place_held;
            v.traces.emitEvent(v.se.time, "STATION_OPEN", "field_place_held", "", v.stations[static_cast<std::size_t>(i)].name,
                               s.move.head<2>().norm() / s.sigma_across_m, v.ctx.knobs.open_place_sigmas, "hold",
                               fmt::format("east_m={:.4f};north_m={:.4f};up_m={:.4f};sigma_across_m={:.4f}", s.move.x(), s.move.y(), s.move.z(), s.sigma_across_m));
            it->second.say = {};   // not opened by its own reading either
            continue;
        }
        if (it->second.say.moved()) ++c.field_named_too;
        moves.places[i] = fieldPlaceOf(s);
        stationMoveTakeField(it->second, v.stations[static_cast<std::size_t>(i)].ecef, s);
        moves.displaced.insert(i);
        handed.insert(i);
    }
    for (const int i : unread) {
        moves.places[i].read = false;
        StationMoveReading& m = moves.read.station[i];
        if (!m.say.moved()) {   // one that route D read as moved by itself keeps its own reading
            if (!m.in.rows.empty()) stationMoveTakeField(m, v.stations[static_cast<std::size_t>(i)].ecef, FieldStationRead{});
            m.say.cause = StationMoveCause::None;
            m.say.by    = StationMoveReadBy::Field;
        }
        moves.displaced.insert(i);
        handed.insert(i);
    }
    return handed;
}

/// One row for each station opened with or without a new place, and the counts.
static void fieldPlaceEvents(const PassAView& v, const StationMoveEpoch& moves, const StationOpenDecision& taken) {
    if (moves.places.empty()) return;
    StationOpenCounters& c = v.ctx.carry.station_open.counters;   // written
    for (const int s : taken.open) {
        const auto at = moves.places.find(s);
        if (at == moves.places.end()) continue;
        const StationMovePlace& p = at->second;
        ++(p.known ? c.place_opened : p.read ? c.place_opened_loose : c.place_unread);
        v.traces.emitEvent(v.se.time, "STATION_OPEN", "field_place_open", "", v.stations[static_cast<std::size_t>(s)].name,
                           p.known ? p.sigma_across_m : v.ctx.knobs.open_sigma_h_m, std::nullopt, p.known ? "place" : p.read ? "loose" : "unread",
                           fmt::format("east_m={:.4f};north_m={:.4f};up_m={:.4f}", p.move.x(), p.move.y(), p.move.z()));
    }
    for (const auto& [s, refusal] : taken.refused) c.place_refused += static_cast<long long>(moves.places.count(s));
}

std::set<int> passAStationMoveFieldStage(const PassAView& v, StationMoveEpoch& moves) {
    if (!v.ctx.knobs.open_move_field) return {};   // a stop without values is read as one: its event and its counter say so
    StationOpenCounters& c = v.ctx.carry.station_open.counters;   // written
    const StationMoveBlockInput in = stationMoveBlockInput(v.slip_ev.stop_values, moves.read, v.modeled, v.stations, v.dt);
    FieldReading r = fieldRead(in.in, v.config_.getNetworkConfig().ring_fix.network_stop_test_level, v.n_threads);
    stationMoveFieldMisread(r, in, v.stations, v.ctx.inject, v.traces, v.se.time);   // a planted wrong reading (network.inject)
    ++c.field_verdicts[fieldVerdictName(r.verdict)];
    for (const FieldStationRead& s : r.read) ++c.field_stations[fieldStationVerdictName(s.verdict)];
    fieldEvents(v, in, r);

    if (const std::optional<std::set<int>> all = fieldPlaces(v, in, r, moves)) {
        c.field_named += static_cast<long long>(all->size());
        return *all;
    }
    std::set<int> named;
    for (const FieldStationRead& s : r.read)
        if (const int i = in.station[static_cast<std::size_t>(s.station)]; s.moved() && moves.read.station.count(i) > 0) named.insert(i);
    // More than the frame's floor lets leave: the rest of them would hold the frame while it goes with them.  Nobody is handed over, and
    // the routes answer as without the key.
    const StationOpenFloorAsk ask = networkStationOpenFloorAsk(v.ctx, v.stations, named, v.pl_now_s);
    if (ask.over()) {
        ++c.field_stood_back;
        v.traces.emitEvent(v.se.time, "STATION_OPEN", "field_stands_back", "", "", static_cast<double>(ask.asked), static_cast<double>(ask.may),
                           "none", fmt::format("named={};in_frame={};may_leave={}", named.size(), ask.asked, ask.may));
        return {};
    }
    for (const FieldStationRead& s : r.read) {
        const int i = in.station[static_cast<std::size_t>(s.station)];
        if (named.count(i) == 0) continue;
        const auto it = moves.read.station.find(i);
        if (it->second.say.moved()) ++c.field_named_too;
        stationMoveTakeField(it->second, v.stations[static_cast<std::size_t>(i)].ecef, s);
        moves.displaced.insert(i);
    }
    c.field_named += static_cast<long long>(named.size());
    return named;
}

void passAStopMoveStage(const PassAView& v) {
    networkStationPlaceJudge(v.ctx, v.stations, v.traces, v.se.time, v.pl_now_s);
    if (v.ctx.carry.stop_return.detectors_before.empty()) return;
    std::map<int, std::shared_ptr<IfPhaseSlipDetector>> before;
    before.swap(v.ctx.carry.stop_return.detectors_before);   // written: read once
    const std::vector<std::vector<std::string>> resets = v.pa.sta_if_resets;
    std::map<int, std::unique_ptr<IfPhaseSlipDetector>> own;
    for (const auto& [i, detector] : before) {
        const std::size_t u = static_cast<std::size_t>(i);
        if (u >= v.stations.size() || u >= v.modeled.size() || v.modeled[u].empty() || !v.stations[u].if_slip) continue;
        NetStation& st = v.stations[u];
        own[i] = std::move(st.if_slip);
        st.if_slip = std::make_unique<IfPhaseSlipDetector>(*detector);
        v.pa.sta_if_resets[u].clear();
        try {
            st.if_slip->setEpochStamp(v.pl_now_s);
            passASetWetDelay(v, i, *st.if_slip);
            v.pa.sta_if_resets[u] = st.if_slip->detect(v.modeled[u], 0.0, st.ecef);
        } catch (const std::exception& ex) {
            v.log->warn("Network (earthquake response, route D): {}: no reading over the stop ({}).", st.name, ex.what());
        }
    }
    v.slip_ev.stop_values = stopValues(v, own);   // written
    if (v.ctx.knobs.open_move) {
        StationMoveEpoch moves = passAStationMoveReadStage(v, /*over_stop=*/true);
        StationOpenCounters& c = v.ctx.carry.station_open.counters;   // written
        for (const auto& [s, r] : moves.read.station)
            for (const StationMoveChain& chain : r.in.chains) {
                ++c.d_stop_chains;
                if (chain.ref_known) ++c.d_stop_refs_known;
                if (chain.free) ++c.d_stop_chains_free;
            }
        const bool field = v.ctx.knobs.open_move_field;
        const std::set<int> named = field ? passAStationMoveFieldStage(v, moves) : passAStationMoveBlockStage(v, moves);
        const StationOpenDecision taken = passAStationMoveSettleStage(v, /*steps=*/nullptr, moves);
        for (const int s : taken.open) (field ? c.field_opened : c.block_opened) += named.count(s);
        for (const auto& [s, refusal] : taken.refused)
            if (named.count(s)) ++(field ? c.field_refused : c.block_refused)[stationOpenRefusalName(refusal)];
        fieldPlaceEvents(v, moves, taken);
    }
    for (auto& [i, detector] : own) {
        std::unique_ptr<IfPhaseSlipDetector>& at = v.stations[static_cast<std::size_t>(i)].if_slip;
        if (detector && at) detector->foldWetDelayLargest(*at);
        at = std::move(detector);
    }
    v.pa.sta_if_resets = resets;
}

SatelliteStepEpoch passASatelliteStepStage(const PassAView& v, const std::set<int>& left_out) {
    const NetworkConfig& nc = v.config_.getNetworkConfig();
    const bool read = nc.slip_qc.if_phase_td_sat_centre == SlipQcConfig::IfTdCentre::Satellite
                   || (nc.clock_anchor_step_release && !v.ctx.knobs.cta_step_move)
                   || v.qc.params.gf_jump.jointArmed();
    if (!read || !v.config_.networkCycleSlipIfPhaseTd()) return {};
    return satelliteStepEpoch(v.stations, v.present, v.i_lo, v.n_sta_total,
                              nc.cycle_slip_if_phase_td_pairs == NetworkIfPhaseTdPairs::All, left_out);
}

namespace {

/// The satellites' steps over the span that each clock's value stands for (passAClockStepReadStage's text), without the arcs of @p flagged.
std::map<std::string, SatelliteStepRead> clockStepsSinceRead(const PassAView& v, const std::set<int>& left_out,
                                                             const std::set<std::pair<int, std::string>>& flagged) {
    const NetworkConfig& nc = v.config_.getNetworkConfig();
    std::map<std::string, SatelliteStepRead> out;
    if (!v.ctx.carry.clock_steps_s) return out;   // the first epoch
    const double applied_s = *v.ctx.carry.clock_steps_s;
    const auto   readSince = [&](double since_s) {
        std::map<std::string, SatelliteStepRead> reads;
        // Longer than this no clock is held, and the phases hold more than the clocks (the wind-up of an absence).
        if (v.ctx.knobs.cta_max_gap_s > 0.0 && v.pl_now_s - since_s > v.ctx.knobs.cta_max_gap_s) return reads;
        reads = satelliteStepReads(satelliteStepEpoch(v.stations, v.present, v.i_lo, v.n_sta_total,
                                                      nc.cycle_slip_if_phase_td_pairs == NetworkIfPhaseTdPairs::All,
                                                      left_out, since_s, flagged));
        for (auto& [sat, read] : reads) read.since_s = since_s;
        return reads;
    };
    out = readSince(applied_s);
    // The clock of a satellite that was not read in that epoch stands where its last reading left it.
    std::map<double, std::map<std::string, SatelliteStepRead>> earlier;
    net::forEach(v.ctx.entities.sats, &net::SatelliteState::clock_read_s, [&](const SatId& id, double read_s) {
        if (read_s == applied_s) return;
        const auto [reads, fresh] = earlier.try_emplace(read_s);
        if (fresh) reads->second = readSince(read_s);
        const auto it = reads->second.find(net::satKey(id));
        if (it != reads->second.end()) out[it->first] = it->second;
    });
    return out;
}

}  // namespace

std::map<std::string, SatelliteStepRead> passAClockStepReadStage(const PassAView& v, const SatelliteStepEpoch& steps,
                                                                 const std::set<int>& left_out) {
    if (v.ctx.knobs.cta_step_move) return clockStepsSinceRead(v, left_out, {});
    return v.config_.getNetworkConfig().clock_anchor_step_release ? satelliteStepReads(steps) : std::map<std::string, SatelliteStepRead>{};
}

void passAClockFollowReadStage(const PassAView& v, const std::set<int>& left_out) {
    if (v.ctx.knobs.clock_follow == ClockFollowForm::Off) return;
    std::set<std::pair<int, std::string>> flagged;
    for (const auto& [station, amb_key] : v.slip_ev.relevel.free_ambs)
        if (const std::optional<ArcId> arc = net::arcKey(station, amb_key)) flagged.insert({station, net::satKey(arc->sat)});
    v.ctx.counters.cfs_flagged_arcs += static_cast<long long>(flagged.size());
    v.slip_ev.clock_follow_read = clockStepsSinceRead(v, left_out, flagged);
}

void passAClockStepReleaseStage(const PassAView& v, const std::map<std::string, SatelliteStepRead>& steps) {
    const NetworkConfig& nc = v.config_.getNetworkConfig();
    const bool for_clocks = v.ctx.knobs.cta_step_move;
    if (!nc.clock_anchor_step_release && !for_clocks) return;
    net::NetworkEntities& entities = v.ctx.entities;   // written: sats
    EpochEvents::Slip& slip_ev = v.slip_ev;            // written
    SlipQcCounters& cnt = v.qc.counters;               // written
    int pivots = 0;
    net::forEach(std::as_const(entities.constellations), &net::ConstellationState::cxu_pivot, [&](System, const auto&) { ++pivots; });
    const double level = clockStepLevel(v.dt, pivots);
    // The interval the earlier readings were taken at: across a stop of the network this epoch's is longer.
    const double before_dt  = v.ctx.carry.clock_steps_dt_s;
    const double regular_dt = before_dt > 0.0 ? std::min(v.dt, before_dt) : v.dt;
    for (const auto& [sat, s] : steps) {
        std::vector<double>& sizes = net::putSat(entities, sat, &net::SatelliteState::clock_step_sizes);
        const double epochs = regular_dt > 0.0 ? std::max(1.0, (v.pl_now_s - s.since_s) / regular_dt) : 1.0;   // the reading runs over
        const ClockStepNoise noise = for_clocks ? clockStepNoise(sizes, s.se_m, s.se_free, epochs) : ClockStepNoise{};
        const SatelliteStepVerdict r =
            satelliteStepTest(sizes, s.step_m, nc.clock_anchor_step_release_floor_m,
                              nc.clock_anchor_step_release_k);
        if (for_clocks) {
            const bool beyond = isClockStep(s.step_m, noise, level);
            const bool shared = s.share >= kSatelliteStepShare;
            slip_ev.sat_step_seen[sat] = {s.step_m, beyond && shared, beyond && !shared, s.since_s, noise};
        }
        if (!nc.clock_anchor_step_release) continue;
        ++cnt.clock_step_read;
        if (s.reference_only) ++cnt.clock_step_read_reference_only;
        if (!r.release) continue;
        ++cnt.clock_step_released;
        if (std::abs(s.step_m) > cnt.clock_step_max_m) cnt.clock_step_max_m = std::abs(s.step_m);
        slip_ev.sat_clock_step.emplace(sat, s.step_m);
        v.traces.emitEvent(v.se.time, "T1_if_slip", "clock_step_release", sat, "",
                           std::abs(s.step_m), r.bar_m, "release",
                           fmt::format("step={:.4f};ordinary={:.4f};n={};reference_only={}", s.step_m,
                                       r.ordinary_m, s.n, s.reference_only ? 1 : 0));
    }
}

void passAGfArcJumpStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                         std::map<net::ArcTuple, RelevelPend>& relevel_pend,
                         const CommonBandEpoch* common_band_ptr) {
    const SyncedEpoch& se = v.se;
    NetworkRunContext& ctx = v.ctx;
    NetworkRunTraces& traces = v.traces;
    auto log = v.log;
    bool carry_warm = v.carry_warm;
    auto& stations = v.stations;
    std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;
    SlipQcChannel& qc = v.qc;
    const int n_sta_total = v.n_sta_total;
    const bool carry_invariant = v.carry_invariant;
    const bool ar_suspect_armed = v.ar_suspect_armed;
    const int i_lo = v.i_lo;

    // ---- Arc-scoped GF jump trigger ---------------------------------
    // (include/network/slip/GfArcJump.hpp.)  The pre-solve witness of the slips the MW
    // drain and the IF-TD driver above both miss: the equal count (1,1) on both
    // bands, the 60/77 family (one or two wide-lane cycles), and a slip repeated in
    // the epoch after an IF-TD flag.  Sited after the
    // IF-TD driver, so a band that driver already freed takes only the cause bit (its
    // response and bridge pend stay as they were), and before the wind-up, gap re-entry and injected-free drains.
    // This epoch's later stages read the latch it fills, among them the chain election, the ring fix, the float
    // vehicle's drop, the PASS-B inject and, under the prioritized datum only, the anchor-slip handover.  No-op unless
    // network.cycle_slip.gf_arc_jump.
    networkSlipDrainGfArcJump(qc, stations, present, i_lo, n_sta_total,
                              carry_invariant, carry_warm, carry_slipped_ambs,
                              se, traces, log, relevel_ptr,
                              relevel_ptr ? &relevel_pend : nullptr,
                              common_band_ptr);
    // The producer AR search's suspect-corner mask (network/ar/ArSuspect.hpp):
    // every GF flag stamps its corner, whatever the drain did with it (a cold,
    // pinned or common-band-kept flag still names a doubtful arc).
    if (ar_suspect_armed)
        for (const LosId& los : qc.epoch.gf_jump_flagged)
            arSuspectNote(ctx.carry.ar_suspect, los,
                          static_cast<long long>(ctx.counters.n_loop_epochs),
                          kArSuspectGfJump, &ctx.counters.netar_suspect);
}

void passAThreeCarrierTestStage(const PassAView& v) {
    auto& stations = v.stations;
    std::vector<bool>& present = v.present;
    SlipQcChannel& qc = v.qc;
    const int n_sta_total = v.n_sta_total;

    // ---- Three-carrier test (include/network/slip/ThreeCarrier.hpp) ------
    // Before the common-band verdict, so its code-outlier rule reads this epoch's tests; after the raw
    // observables, which it reads.  No-op unless network.cycle_slip.three_carrier_m.
    networkSlipTestThreeCarrier(qc, stations, present, n_sta_total);
}

void passAThreeCarrierStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                            std::map<net::ArcTuple, RelevelPend>& relevel_pend,
                            const CommonBandEpoch* common_band_ptr) {
    const SyncedEpoch& se = v.se;
    NetworkRunTraces& traces = v.traces;
    auto log = v.log;
    bool carry_warm = v.carry_warm;
    auto& stations = v.stations;
    std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;
    SlipQcChannel& qc = v.qc;
    const int n_sta_total = v.n_sta_total;
    const bool carry_invariant = v.carry_invariant;
    const int i_lo = v.i_lo;

    // ---- Three-carrier slip test ------------------------------------
    // (include/network/slip/ThreeCarrier.hpp.)  After the GF jump trigger: the LLI and IF-TD frees above are the
    // L1/L2 detectors of the identification rule (the MW frees and the GF flags are not), and a band
    // any drain above already freed takes only the cause bit.  Before the wind-up, gap re-entry and
    // injected-free drains, like every freeing site.  No-op unless network.cycle_slip.three_carrier_m.
    networkSlipDrainThreeCarrier(qc, stations, present, i_lo, n_sta_total,
                                 carry_invariant, carry_warm, carry_slipped_ambs,
                                 se, traces, log, relevel_ptr,
                                 relevel_ptr ? &relevel_pend : nullptr,
                                 common_band_ptr);
}

void passAWindupRestartStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                             std::map<net::ArcTuple, RelevelPend>& relevel_pend) {
    const SyncedEpoch& se = v.se;
    NetworkRunContext& ctx = v.ctx;
    NetworkRunTraces& traces = v.traces;
    const GnssConfig& config_ = v.config_;
    auto log = v.log;
    double pl_now_s = v.pl_now_s;
    bool carry_warm = v.carry_warm;
    auto& stations = v.stations;
    std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;
    SlipQcChannel& qc = v.qc;
    const int n_sta_total = v.n_sta_total;
    const bool carry_invariant = v.carry_invariant;
    net::ArcTable& arc_rows = v.arc_rows;
    const int i_lo = v.i_lo;

    // ---- Wind-up accumulator-restart response -----------------------------
    // Drains the per-station restart ledgers that
    // the model evaluations above just filled and refloats the stepped arcs: the
    // wired slip response that any accumulate_phase_windup arm requires.
    // A restart-freed pair enters this epoch's freed set like every other.  No-op unless
    // network.cycle_slip.windup_restart_refloat (disarmed by the loader outside
    // accumulated mode).  It receives the leveling carry for the reason the gap
    // re-entry drain below does: a restart is a return after a gap, so the arc
    // usually has no ambiguity column yet at this point and its carry entry is the
    // target.
    networkSlipDrainWindupRestart(config_, stations, present, i_lo, n_sta_total,
                                  carry_invariant, carry_warm,
                                  carry_slipped_ambs, qc.counters, se, traces,
                                  log, relevel_ptr, &relevel_pend,
                                  ctx.carry.slip_oracle.get(),    // simulation-only oracle
                                  &arc_rows, pl_now_s, ctx.knobs.pl_max_gap_s,
                                  // The arc identity from the arc ledger.
                                  ctx.roster.active ? &ctx.arc_ledger : nullptr,
                                  &ctx.counters.sid.n3b);
}

void passAGapReentryStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                          std::map<net::ArcTuple, RelevelPend>& relevel_pend) {
    const SyncedEpoch& se = v.se;
    NetworkRunContext& ctx = v.ctx;
    NetworkRunTraces& traces = v.traces;
    auto log = v.log;
    double pl_now_s = v.pl_now_s;
    bool carry_warm = v.carry_warm;
    auto& stations = v.stations;
    std::vector<std::vector<PppObservation>>& modeled = v.modeled;
    std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;
    SlipQcChannel& qc = v.qc;
    EpochEvents::Slip& slip_ev = v.slip_ev;
    const int n_sta_total = v.n_sta_total;
    const bool carry_invariant = v.carry_invariant;
    net::ArcTable& arc_rows = v.arc_rows;
    const int i_lo = v.i_lo;

    // ---- Gap re-entry refloat (gap response) ------------------------------
    // An arc that re-appears within network.phase_leveling_max_gap_s may have no detector covering its return epoch
    // (MW keeps an arc across at most 120 s, mw::kDefaultMaxGapSeconds; IF-TD tests a return only where the station's
    // whole constellation was absent, against the last epoch before the absence), so its
    // pre-gap zero-q leveling level would be re-injected across a break that the raw
    // MW/GF evidence (or the receiver's own LLI) says it did not survive.  This drain
    // is the wired slip response: it marks both bands of a slipped re-entry
    // exactly as a detected slip.
    //
    // Sited here because it must run in the same epoch as the re-entry (the PASS-B
    // leveling inject in networkPassB_ would fold the stale level, and it reads
    // `relevel.free_ambs`), so a gap-freed pair enters this epoch's freed set like
    // every other response.
    //
    // It receives the leveling carry (`arc_rows`) and (pl_now_s, pl_max_gap_s),
    // not only the parameter set, because at this point in the epoch a re-entering arc has no
    // ambiguity column (PASS B's networkBirthLocalStates re-creates it later).  The
    // carry entry is what survives the gap and what the inject would bridge, so the
    // carry is the drain's target and its oracle; the ambiguity key is synthesised
    // in the inject site's own format.  A drain that walked the live ambiguity map
    // instead would find no re-entering arc and do nothing.
    // No-op unless network.cycle_slip.gap_reentry_relevel.
    //
    // Ledger re-entry population (network.ledger_reentry): the
    // population of both drains below becomes the arc ledger's admitted
    // Gap-to-Reentered set.  It is built here because this is the first point at
    // which the epoch's modelled rows exist (computeModels ran in PASS A above) and
    // the last before the response needs them.  It is a query on the ledger's
    // admitted timestamps, not a step: the admitted machine is advanced once per
    // epoch in the roster's audit pass, far downstream, and advancing it twice
    // would make every arc look continuous.  Disarmed, `sid` stays empty and both
    // drains take their raw-driven path, byte for byte.
    ArcReentryEpoch sid;
    sid.armed = qc.params.ledger_reentry && ctx.roster.active;
    sid.refloat_no_verdict = qc.params.ledger_reentry_refloat;
    if (sid.armed) {
        std::set<ArcLedger::Key> admitted;
        signalRosterModelledArcs(ctx.roster, modeled, present, admitted,
                                 &sid.not_modelled);
        arcLedgerReentryPopulation(ctx.arc_ledger, admitted,
                                   ctx.arc_ledger.epochIndex(), pl_now_s,
                                   ctx.knobs.pl_max_gap_s, sid);
    }
    // The per-arc outcome sink of the unified "answered" census is written
    // in both states of network.ledger_reentry on every run (the roster is built
    // on every run), so the four-way split is comparable
    // across the flip.  A record only: nothing in the solve reads it.
    ArcReentryOutcomeMap* sid_out =
        ctx.roster.active ? &slip_ev.sid_reentry_outcome : nullptr;
    networkSlipDrainGapReentry(stations, present, i_lo, n_sta_total,
                               carry_invariant, carry_warm, carry_slipped_ambs,
                               qc.epoch, qc.params,
                               arc_rows, pl_now_s, ctx.knobs.pl_max_gap_s,
                               qc.counters, se, traces, log,
                               relevel_ptr,
                               relevel_ptr ? &relevel_pend : nullptr,
                               sid.armed ? &sid : nullptr, sid_out,
                               ctx.roster.active ? &ctx.arc_ledger : nullptr);

    // ---- The same response, keyed on the signal ------------------
    // The drain above
    // answers a raw row that went absent.  A satellite that keeps one tracking
    // signal through a primary-pair loss of lock keeps its row, so that tier does
    // not see it, and the returning phases' carried ambiguities would fold across
    // the break.  Sited immediately after it, for the same reason (same epoch as the
    // re-entry), with the same arguments.
    // No-op unless network.cycle_slip.gap_reentry_per_signal (a rider of
    // gap_reentry_relevel).
    networkSlipDrainGapReentryPerSignal(stations, present, i_lo, n_sta_total,
                                        carry_invariant, carry_warm, carry_slipped_ambs,
                                        qc.epoch, qc.params,
                                        arc_rows, pl_now_s, ctx.knobs.pl_max_gap_s,
                                        qc.counters, se, traces, log,
                                        relevel_ptr,
                                        relevel_ptr ? &relevel_pend : nullptr,
                                        sid.armed ? &sid : nullptr, sid_out);
}

void passAInjectedFreeStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                            std::map<net::ArcTuple, RelevelPend>& relevel_pend) {
    const SyncedEpoch& se = v.se;
    NetworkRunContext& ctx = v.ctx;
    NetworkRunTraces& traces = v.traces;
    auto log = v.log;
    bool carry_warm = v.carry_warm;
    auto& stations = v.stations;
    std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;
    const int n_sta_total = v.n_sta_total;
    const bool carry_invariant = v.carry_invariant;

    // ---- Injected free_epoch arc response (event harness) -------------------
    // An `arc_erase` event carrying
    // "mode": "free_epoch" is answered here, as a detector refloat, instead of by
    // the post-fit RAIM attribution block, so the A/B can price the extra actions of
    // the erase path.  Sited with the other PASS-A drains so that this epoch's PASS-B
    // leveling inject reads the free-epoch latch it fills (post-fit RAIM runs after
    // that inject, and the latch does not outlive the epoch).
    // Unreachable unless the injector staged a free_epoch directive.
    if (ctx.inject.armed && !ctx.inject.arc_erase_now.empty())
        networkSlipDrainInjectedFree(ctx.inject.arc_erase_now, stations, present,
                                     n_sta_total, carry_invariant, carry_warm,
                                     carry_slipped_ambs, ctx.inject, se, traces, log,
                                     relevel_ptr,
                                     relevel_ptr ? &relevel_pend : nullptr);
}

bool passAArcBornSince(const LocalCarry& lc, double event_s) {
    return std::max(lc.birth_s, lc.relevel_s) >= event_s - 1e-6;
}

std::vector<std::string> passAStationOpenArcsSince(int i, const StationParams& params, const net::ArcTable& arc_rows,
                                                   double event_s) {
    std::vector<std::string> out;
    for (const auto& [arc, slot] : params.amb) {
        (void)slot;
        const LocalCarry* lc = net::getArc(arc_rows, net::ArcTuple{i, net::satKey(arc.sat), net::signalKey(arc.signal)},
                                           &net::ArcState::amb);
        if (lc != nullptr && passAArcBornSince(*lc, event_s)) out.push_back(net::ambKey(arc));
    }
    return out;
}

std::vector<std::string> passAStationFloatArcs(int i, const StationParams& params, const net::ArcTable& arc_rows, const NetworkRingFix* rf) {
    std::set<std::pair<std::string, std::string>> held;   // satellite, signal
    if (rf != nullptr)
        for (const auto& [id, link] : rf->links)
            if (id.station == i && link.held) {
                held.insert({id.sat, id.sig1});
                held.insert({id.sat, id.sig2});
            }
    std::map<std::pair<SatId, SignalId>, int> tree_links;   // the tree's edges at each satellite and signal
    for (const auto& [id, row] : arc_rows)
        if (row.eq34_prev_target) ++tree_links[{id.sat, id.signal}];
    std::vector<std::string> out;
    for (const auto& [arc, slot] : params.amb) {
        (void)slot;
        const std::string sat = net::satKey(arc.sat), sig = net::signalKey(arc.signal);
        const auto row = arc_rows.find(ArcId{StationId{i}, arc.sat, arc.signal});
        if (row == arc_rows.end() || held.count({sat, sig}) > 0) continue;
        // An edge of the datum's tree stays, but one that alone holds its satellite: that satellite's phase bias is this station's state.
        const bool edge = row->second.eq34_prev_target.has_value();
        if (edge ? tree_links[{arc.sat, arc.signal}] > 1 : !row->second.amb) continue;
        out.push_back(net::ambKey(arc));
    }
    return out;
}

int passALendResumedArcs(NetworkRunContext& ctx, std::vector<NetStation>& stations) {
    if (!std::exchange(ctx.carry.resume.slip_arcs, false)) return 0;
    // The last epoch that stored a solution: its harvest stamped the entries it stashed with its time.
    const double last_s = static_cast<double>(ctx.counters.prev_week) * 604800.0 + ctx.counters.prev_tow;
    constexpr double kSameEpochS = 0.5;
    int lent = 0;
    for (const auto& [arc, row] : ctx.entities.arcs) {
        const std::size_t i = static_cast<std::size_t>(arc.station.index);
        if (arc.station.index < 0 || i >= stations.size()) continue;
        const bool carried = row.amb && std::abs(row.amb->last_seen_s - last_s) < kSameEpochS;
        if (!carried && !row.eq34_prev_target) continue;
        if (stations[i].params.amb.emplace(SatSignalId{arc.sat, arc.signal}, kLentAmbiguity).second) ++lent;
    }
    ctx.counters.n_resume_slip_arcs += lent;
    return lent;
}

void passATakeBackResumedArcs(std::vector<NetStation>& stations) {
    for (NetStation& st : stations)
        for (auto it = st.params.amb.begin(); it != st.params.amb.end();)
            it = it->second == kLentAmbiguity ? st.params.amb.erase(it) : std::next(it);
}

int passAStationOpenLatch(int i, StationParams& params, bool carry_invariant, bool carry_warm,
                          std::set<std::pair<int, std::string>>& carry_slipped_ambs, RelevelEpochState* relevel,
                          std::map<net::ArcTuple, RelevelPend>* relevel_pend, const std::vector<std::string>* only) {
    std::vector<std::string> keys;
    if (only != nullptr) {
        keys = *only;
    } else {
        for (const auto& [arc, slot] : params.amb) {
            (void)slot;
            keys.push_back(net::ambKey(arc));
        }
    }
    for (const std::string& amb_key : keys) {
        if (carry_invariant) carry_slipped_ambs.insert({i, amb_key});
        if (!carry_warm) continue;
        markPendingReseed(params, amb_key);
        if (relevel != nullptr) {
            relevel->free_ambs.insert({i, amb_key});
            relevel->free_cause[{i, amb_key}] |= RelevelEpochState::kCauseStationOpen;
        }
    }
    if (carry_warm && relevel_pend != nullptr && !keys.empty()) {
        std::set<std::string> sats;   // with a list, the satellites of the arcs latched ("G05" of "G05_L1C")
        if (only != nullptr)
            for (const std::string& k : keys) sats.insert(k.substr(0, k.find('_')));
        for (auto it = relevel_pend->begin(); it != relevel_pend->end();) {
            const bool mine = std::get<0>(it->first) == i && (only == nullptr || sats.count(std::get<1>(it->first)) > 0);
            it = mine ? relevel_pend->erase(it) : std::next(it);
        }
    }
    return static_cast<int>(keys.size());
}

void passAStationAskRestartStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                                 std::map<net::ArcTuple, RelevelPend>& relevel_pend) {
    NetworkRunContext& ctx = v.ctx;
    if (ctx.knobs.station_ask == StationAskForm::Off) return;
    auto& stations = v.stations;   // written: pending-reseed marks
    const std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;   // written
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    SlipQcCounters& qc_cnt = v.qc.counters;   // written
    NetworkRunTraces& traces = v.traces;
    const SyncedEpoch& se = v.se;
    const int i_lo = v.i_lo;
    const bool carry_warm = v.carry_warm;
    const bool carry_invariant = v.carry_invariant;
    const int n = std::min(v.n_sta_total, static_cast<int>(stations.size()));
    // ---- End of the bindings ----
    for (int i = i_lo; i < n; ++i) {   // the legacy pivot station's ambiguities are gauge-pinned
        const net::StationVerdictRecord* seen = net::get(sta_rows, StationId{i}, &net::StationState::verdict);
        if (seen == nullptr || seen->ask.restart_system == 0) continue;
        const std::size_t ui = static_cast<std::size_t>(i);
        if (ui >= present.size() || !present[ui]) continue;   // waits for its next record
        const char system = seen->ask.restart_system;
        net::put(sta_rows, StationId{i}, &net::StationState::verdict).ask.restart_system = 0;
        std::vector<std::string> keys;
        for (const auto& [arc, slot] : stations[ui].params.amb) {
            (void)slot;
            std::string key = net::ambKey(arc);
            if (!key.empty() && key.front() == system) keys.push_back(std::move(key));
        }
        const int arcs = passAStationOpenLatch(i, stations[ui].params, carry_invariant, carry_warm, carry_slipped_ambs,
                                               relevel_ptr, relevel_ptr != nullptr ? &relevel_pend : nullptr, &keys);
        if (carry_warm && relevel_ptr != nullptr) qc_cnt.relevel_free_marked += arcs;
        traces.emitEvent(se.time, "TOPOLOGY", "sta_first_link_restart", "", stations[ui].name, static_cast<double>(arcs),
                         std::nullopt, "free_epoch", fmt::format("system={};arcs={}", system, arcs));
    }
}

void passAStationOpenRestartStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                                  std::map<net::ArcTuple, RelevelPend>& relevel_pend) {
    NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_open) return;
    const SyncedEpoch& se = v.se;
    NetworkRunTraces& traces = v.traces;
    auto& stations = v.stations;   // written: pending-reseed marks
    const std::vector<bool>& present = v.present;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;   // written
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    SlipQcCounters& qc_cnt = v.qc.counters;   // written
    const int n_sta_total = v.n_sta_total;
    const int i_lo = v.i_lo;
    const double now_s = v.pl_now_s;
    const bool carry_warm = v.carry_warm;
    const bool carry_invariant = v.carry_invariant;
    const net::ArcTable& arc_rows = v.arc_rows;   // the arcs' births (the rule for arcs born since the event)
    // ---- End of the bindings ----
    StationOpenCounters& c = ctx.carry.station_open.counters;
    const int n = std::min(n_sta_total, static_cast<int>(stations.size()));
    for (int i = 0; i < n; ++i) {
        net::StationPositionCarry* pc = net::get(sta_rows, StationId{i}, &net::StationState::pos);
        if (pc == nullptr || !pc->opening || now_s < pc->opening->open_s) continue;
        net::StationPositionOpening& o = *pc->opening;
        if (!o.restart && !o.since_event) continue;
        const std::size_t ui = static_cast<std::size_t>(i);
        if (ui >= present.size() || !present[ui]) continue;   // waits for its next record
        const bool since = !o.restart;
        const bool floats = o.restart && stationPlaceWentBack(o);   // back at its old place: what it learned at the given one goes
        o.restart = false;
        o.since_event = false;
        const bool pinned = i < i_lo;   // the legacy pivot station: its ambiguities are gauge-pinned
        // An integer decided at the given place says what two stations' places said then: it goes too, and its arcs are floats again.
        long long holds = 0;
        if (floats && ctx.carry.ring_fix)
            for (const RingFixLinkId& id : ringFixReleaseStationSince(*ctx.carry.ring_fix, i, o.event_s, now_s)) {
                const RingFixLink& L = ctx.carry.ring_fix->links.at(id);
                traces.emitEvent(se.time, "RINGFIX", "release", id.sat, stations[ui].name, std::nullopt, std::nullopt,
                                 ringFixReleaseName(RingFixRelease::Opening),
                                 fmt::format("sig1={} sig2={} n1={} n2={} ring={} held_s={:.0f} event_tow={:.1f}", id.sig1, id.sig2, L.n1, L.n2,
                                             L.ring, now_s - L.decided_s, std::fmod(o.event_s, 604800.0)));
                ++holds;
            }
        const std::vector<std::string> born =
            pinned ? std::vector<std::string>{}
            : since ? passAStationOpenArcsSince(i, stations[ui].params, arc_rows, o.event_s)
            : floats ? passAStationFloatArcs(i, stations[ui].params, arc_rows, ctx.carry.ring_fix.get())
                             : std::vector<std::string>{};
        const int of = static_cast<int>(stations[ui].params.amb.size());
        const int arcs = pinned ? 0
                                : passAStationOpenLatch(i, stations[ui].params, carry_invariant, carry_warm,
                                                        carry_slipped_ambs, relevel_ptr,
                                                        relevel_ptr != nullptr ? &relevel_pend : nullptr,
                                                        since || floats ? &born : nullptr);
        // The wet delay goes with the floats: it was learned with them, and what a slip adds to its sigma does not cover it.  The place is known
        // and the held links stand, so the next solve finds it again.
        if (floats && zwdEventRespond(sta_rows, i, ZwdEdgeCause::SlipLatch, now_s, /*inflate_m=*/0.0, ctx.counters))
            traces.emitEvent(se.time, "ZWD", "slip_latch", "", stations[ui].name, std::nullopt, std::nullopt, "erase", "no_prior_this_epoch;via=back_at_old_place");
        const bool latched = carry_warm && relevel_ptr != nullptr;
        if (latched) qc_cnt.relevel_free_marked += arcs;
        if (since) {
            c.since_arcs += arcs;
        } else {
            ++c.restarts;
            c.restart_arcs += arcs;
        }
        traces.emitEvent(se.time, "STATION_OPEN", "pos_restart", "", stations[ui].name, static_cast<double>(arcs),
                         std::nullopt, "free_epoch",
                         fmt::format("route={};cause=station_open;arcs={};latch={};funnel={};pivot={}", o.route, arcs,
                                     latched ? "free_ambs" : "none", carry_invariant ? 1 : 0, pinned ? 1 : 0)
                             + (since ? fmt::format(";form=since_event;of={};event_tow={:.1f}", of,
                                                    std::fmod(o.event_s, 604800.0))
                                 : floats ? fmt::format(";form=floats;of={};holds={};event_tow={:.1f}", of, holds, std::fmod(o.event_s, 604800.0))
                                      : std::string()));
    }
}

SlipMaskSnapshot passASlipMaskSnapStage(const PassAView& v) {
    const SyncedEpoch& se = v.se;
    const NetworkRunContext& ctx = v.ctx;
    const net::ArcTable& arc_rows = v.arc_rows;
    // ---- End of the bindings ----
    SlipMaskSnapshot snap;
    const NetworkRingFix* rf = ctx.carry.ring_fix.get();
    if (rf == nullptr || rf->mask_station < 0) return snap;
    const double tow = std::fmod(TimeUtils::continuousGpsSeconds(se.time), 604800.0);
    if (tow < rf->mask_tow - 0.5 || rf->counters.mask_epochs >= rf->mask_n_epochs) return snap;
    snap.active = true;
    for (const auto& [id, row] : arc_rows)
        if (id.station.index == rf->mask_station && net::satKey(id.sat) == rf->mask_sat)
            snap.amb.emplace_back(net::arcTuple(id), row.amb);
    return snap;
}

void passASlipMaskApplyStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                             std::map<net::ArcTuple, RelevelPend>& relevel_pend, const SlipMaskSnapshot& snap) {
    const SyncedEpoch& se = v.se;
    NetworkRunContext& ctx = v.ctx;
    NetworkRunTraces& traces = v.traces;
    auto& stations = v.stations;
    std::set<std::pair<int, std::string>>& carry_slipped_ambs = v.carry_slipped_ambs;   // written
    net::ArcTable& arc_rows = v.arc_rows;   // written: the masked arc's carried entries restored
    // ---- End of the bindings ----
    if (!snap.active || !ctx.carry.ring_fix) return;
    NetworkRingFix& rf = *ctx.carry.ring_fix;
    long long removed = 0, restored = 0;
    std::string sigs;
    for (const auto& [key, amb] : snap.amb) {
        const std::string& sig = std::get<2>(key);
        sigs += (sigs.empty() ? "" : " ") + sig;
        const std::pair<int, std::string> amb_key{std::get<0>(key), StateKeys::makeAmbiguityKey(std::get<1>(key), sig)};
        if (relevel_ptr != nullptr) {
            removed += static_cast<long long>(relevel_ptr->free_ambs.erase(amb_key));
            relevel_ptr->free_cause.erase(amb_key);
        }
        removed += static_cast<long long>(carry_slipped_ambs.erase(amb_key));
        removed += static_cast<long long>(relevel_pend.erase(key));
        const std::optional<ArcId> arc_id = net::arcKey(key);
        if (!arc_id) continue;
        const auto it = arc_rows.find(*arc_id);
        if (it == arc_rows.end()) continue;
        const bool same = it->second.amb.has_value() == amb.has_value()
                       && (!amb.has_value() || (it->second.amb->value_abs == amb->value_abs
                                                && it->second.amb->var == amb->var
                                                && it->second.amb->relevel_s == amb->relevel_s));
        if (!same) {
            it->second.amb = amb;
            ++restored;
        }
    }
    ++rf.counters.mask_epochs;
    rf.counters.mask_keys_removed += removed;
    rf.counters.mask_carries_restored += restored;
    const std::string name = (rf.mask_station >= 0 && static_cast<std::size_t>(rf.mask_station) < stations.size())
                                 ? stations[static_cast<std::size_t>(rf.mask_station)].name : std::string{};
    traces.emitEvent(se.time, "RINGFIX", "mask_slip", rf.mask_sat, name, std::nullopt, std::nullopt, "sim",
                     fmt::format("signals={} removed={} restored={}", sigs, removed, restored));
}

} // namespace GnssProcessor
