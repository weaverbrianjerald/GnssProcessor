// The return of a station the verdict took out (network.station_verdict_return): a still user of the network's own
// products proves the station's data while it is out; settled, the station returns cold, at its held coordinate or
// at the position it settled at.  The file comment of include/network/qc/StationReturn.hpp states the rule and its
// numbers.

#include "network/qc/StationReturn.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/Coordinates.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"        // NetworkEpoch
#include "network/driver/Run.hpp"          // NetworkRun
#include "network/driver/RunTypes.hpp"     // NetStation, moveStationHeldCoordinate
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationVerdict.hpp"   // stationVerdictReturned, StationVerdictCounters
#include "network/runend/RunEnd.hpp"
#include "network/solve/StationEntry.hpp"  // networkStationColdDrop
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include "realtime/ArObserve.hpp"          // absorbWireChain, WireChainContext
#include "realtime/ConsumerTrace.hpp"      // enuSigmaFromEcefCovariance
#include "realtime/RealTimeEngine.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

StationUser::StationUser() = default;
StationUser::~StationUser() = default;

bool stationUserProofStep(StationUserProof& p, const StationUserEpoch& e) {
    using R = StationUserRule;
    // (c) the windows: an epoch that opens a new window closes the last one.
    if (p.window_n == R::kWindowEpochs) {
        p.window_means.push_back(p.window_sum / static_cast<double>(p.window_n));
        if (p.window_means.size() > static_cast<std::size_t>(R::kWindows)) p.window_means.pop_front();
        p.window_n = 0;
        p.window_sum.setZero();
    }
    p.window_sum += e.offset_enu;
    ++p.window_n;
    ++p.epochs;
    // (a) and (d): the run of epochs with held pairs.
    p.held_run = e.held ? p.held_run + 1 : 0;
    const bool lasting_hold = p.held_run >= R::kHoldEpochs;
    const bool integers = p.held_run >= R::kIntegerEpochs;
    // (b) the stated sigma.
    const bool sigma = e.sigma_enu.x() <= R::kSigmaHM && e.sigma_enu.y() <= R::kSigmaHM && e.sigma_enu.z() <= R::kSigmaUM;
    // (c) the spread of the last complete windows' means.
    bool steady = p.window_means.size() == static_cast<std::size_t>(R::kWindows);
    if (steady) {
        Eigen::Vector3d lo = p.window_means.front(), hi = p.window_means.front();
        for (const Eigen::Vector3d& m : p.window_means) {
            lo = lo.cwiseMin(m);
            hi = hi.cwiseMax(m);
        }
        const Eigen::Vector3d spread = hi - lo;
        steady = spread.x() <= R::kSpreadHM && spread.y() <= R::kSpreadHM && spread.z() <= R::kSpreadUM;
    }
    if (lasting_hold && sigma && steady && integers) {
        p.settled = true;
        p.at = e;
    }
    return p.settled;
}

bool stationUserMoved(const Eigen::Vector3d& offset_enu, const Eigen::Vector3d& sigma_enu) {
    using R = StationUserRule;
    const double h = std::hypot(offset_enu.x(), offset_enu.y());
    const double sh = std::max(sigma_enu.x(), sigma_enu.y());
    const double u = std::abs(offset_enu.z());
    const bool horizontal = h > R::kFloorHM && h > R::kMovedSigmas * sh;
    const bool vertical = u > R::kFloorUM && u > R::kMovedSigmas * sigma_enu.z();
    return horizontal || vertical;
}

namespace {

/// The station's held coordinate at its antenna reference point: the coordinate itself when the roster is held at
/// the ARP (network.station_marker_to_arp), else the monument reduced by the station's header eccentricity.
Eigen::Vector3d heldArp(const GnssConfig& config, const MultiRinexSync& sync, const NetStation& sta) {
    if (config.networkStationMarkerToArp()) return sta.ecef;
    const RinexParser* parser = sync.parserOf(sta.name);
    return parser != nullptr ? Coordinates::markerToArp(sta.ecef, parser->getAntennaDeltaHen()) : sta.ecef;
}

/// A station's RINEX path in the network's configured roster (empty when it is not there).
std::filesystem::path rinexPathOf(const NetworkConfig& nc, const std::string& name) {
    for (const auto& s : nc.stations)
        if (s.name == name) return s.rinex_path;
    return std::filesystem::path();
}

/// Makes the station-user of @p sta: the built-in user's engine on the derived configuration of a still user at the
/// station, reading the network's own store as the built-in user does.  A user whose engine fails to initialize keeps
/// a null engine (counted; the station then stays out until the settle limit).
std::unique_ptr<StationUser> makeStationUser(NetworkRun& run, const NetStation& sta, double tow) {
    const GnssConfig& config = run.config;
    const NetworkConfig& nc = config.getNetworkConfig();
    NetworkSetupResult& setup = run.setup;
    auto u = std::make_unique<StationUser>();
    u->start_tow = tow;
    u->held_arp = heldArp(config, *setup.sync, sta);
    u->config = std::make_unique<GnssConfig>(config.deriveStationUserConfig(rinexPathOf(nc, sta.name)));
    if (setup.station_users.log_manager == nullptr) return u;
    u->engine = std::make_unique<RealTimeEngine>(*u->config, *setup.station_users.log_manager);
    if (!u->engine->initialize()) {
        u->engine.reset();
        return u;
    }
    // As the built-in user is armed (driver/ApplicationNetworkSetup.cpp): direct search on the network-bias float
    // without the MW wide lane of the bias file; the wire's phase-datum declaration for an observe-mode search; the
    // network's own store.  The SH-VTEC slant ionosphere (closed_loop.consume_network_iono) is evaluated at the
    // built-in user's pierce points alone: a station-user floats its own.
    u->engine->setArIgnoreMwWl(!u->config->getArWlOnly());
    if (u->config->arObserve()) {
        WireChainContext chain;
        chain.amb_datum = static_cast<int>(
            setup.pending_contract.present
                ? setup.pending_contract.decl.amb_datum
                : (config.networkPhaseDatumEq34() ? SbasisDeclaration::AmbDatum::SingleReceiverChain
                                                  : SbasisDeclaration::AmbDatum::PivotReceiverZeroAmbiguity));
        u->engine->setWireChainContext(chain);
    }
    u->engine->setSsrStore(&setup.network_store, nc.closed_loop.consume_network_clock, /*bias=*/true);
    return u;
}

}  // namespace

void networkStationUsersArm(NetworkRun& run, LogManager& log_manager) {
    if (!run.ctx.knobs.station_verdict_return) return;
    StationUserSet& users = run.setup.station_users;
    users.log_manager = &log_manager;
    const std::filesystem::path& prod = run.setup.prod_path;
    users.csv_path = (prod.empty() ? run.log_dir : prod.parent_path()) / "station_adopted.csv";
}

void networkStationReturn(NetworkRun& run, const NetworkEpoch& ep, const StationVerdictWithheld& withheld) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_verdict_return) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    std::vector<NetStation>& stations = run.setup.stations;   // written: the held coordinate at an adoption
    StationUserSet& user_set = run.setup.station_users;
    NetworkRunTraces& traces = run.traces;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const SyncedEpoch& se = ep.se;
    const NetworkSolutionEpoch& sol = ep.prep.sol;
    const NetworkConfig& nc = run.config.getNetworkConfig();
    // ---- End of the bindings ----
    StationVerdictCounters& c = ctx.counters;
    using R = StationUserRule;
    const double tow = se.time.tow;
    const double now_s = se.time.week * 604800.0 + tow;
    const bool topo = nc.trace_topology;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int si = static_cast<int>(i);
        const net::StationVerdictRecord* seen = net::get(sta_rows, StationId{si}, &net::StationState::verdict);
        const bool under_proof = seen != nullptr && seen->state == net::StationVerdictState::Out
                                 && seen->final_out == net::StationVerdictFinal::None;
        if (!under_proof) {
            user_set.users.erase(si);
            continue;
        }
        net::StationVerdictRecord& rec = net::put(sta_rows, StationId{si}, &net::StationState::verdict);
        NetStation& sta = stations[i];
        // The settle limit, counted from the out edge.
        if (tow - rec.out_tow >= R::kSettleLimitS) {
            rec.final_out = net::StationVerdictFinal::Unsettled;
            ++c.sv_unsettled;
            const auto u = user_set.users.find(si);
            const long long n = u != user_set.users.end() && u->second ? u->second->proof.epochs : 0;
            user_set.users.erase(si);
            c.sv_report.push_back(fmt::format("UNSETTLED {} at tow {:.1f}: its station-user had not settled {:g} s after "
                                              "the out edge ({} epoch(s) with a solution); out to the end of the run",
                                              sta.name, tow, R::kSettleLimitS, n));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_unsettled", "", sta.name, tow - rec.out_tow,
                                 R::kSettleLimitS, "stay_out", fmt::format("out_since={:.1f};epochs={}", rec.out_tow, n));
            continue;
        }
        const auto w = withheld.find(sta.name);
        if (w == withheld.end() || w->second.empty()) continue;
        std::unique_ptr<StationUser>& slot = user_set.users[si];
        if (!slot) {
            slot = makeStationUser(run, sta, tow);
            ++c.sv_users_started;
            if (!slot->engine) ++c.sv_user_init_failed;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_user_started", "", sta.name, std::nullopt, std::nullopt,
                                 slot->engine ? "prove" : "init_failed",
                                 fmt::format("out_since={:.1f};held_arp={:.4f},{:.4f},{:.4f}", rec.out_tow,
                                             slot->held_arp.x(), slot->held_arp.y(), slot->held_arp.z()));
        }
        StationUser& u = *slot;
        if (!u.engine) continue;
        // The chain components of this epoch's phase biases, as the built-in user receives them.
        if (u.engine->arObserveArmed()) {
            WireChainContext chain = u.engine->wireChainContext();
            absorbWireChain(chain, sol);
            u.engine->setWireChainContext(chain);
        }
        if (!u.engine->processEpoch(w->second)) continue;
        const Eigen::Vector3d pos = u.engine->getPosition();
        if (!pos.allFinite() || pos.norm() < 1.0) continue;
        ++c.sv_user_epochs;
        const Coordinates::Llh llh = Coordinates::ecefToLlh(u.held_arp);
        StationUserEpoch e;
        e.offset_enu = Coordinates::ecefToEnu(pos - u.held_arp, llh);
        e.sigma_enu = enuSigmaFromEcefCovariance(u.engine->getPositionCovariance(), llh);
        e.held = u.engine->lastArRan() && u.engine->lastArResult().n_held_pairs > 0;
        if (!stationUserProofStep(u.proof, e)) continue;
        // Settled: the station returns, at the settled position when it moved.
        ++c.sv_settled;
        const Eigen::Vector3d off = u.proof.at.offset_enu, sig = u.proof.at.sigma_enu;
        const double minutes = (tow - u.start_tow) / 60.0;
        if (stationUserMoved(off, sig)) {
            const Eigen::Vector3d old_ecef = sta.ecef;
            // The learned position becomes the held one: the move is taken against the held coordinate as it stands
            // now (an injected step during the proof moves it), so the station is held where its user settled.
            moveStationHeldCoordinate(sta, pos - heldArp(run.config, *run.setup.sync, sta));
            ++rec.adoptions;
            ++c.sv_adopted;
            c.sv_adoption_rows.push_back(fmt::format(
                "{},{},{:.1f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{}",
                sta.name, se.time.week, tow, old_ecef.x(), old_ecef.y(), old_ecef.z(), sta.ecef.x(), sta.ecef.y(),
                sta.ecef.z(), off.x(), off.y(), off.z(), sig.x(), sig.y(), sig.z(), rec.adoptions));
            c.sv_report.push_back(fmt::format("ADOPTED {} at tow {:.1f} (count {}): settled {:.1f} min after its "
                                              "station-user's start at offset E {:.4f} N {:.4f} U {:.4f} m (sigma "
                                              "{:.4f} {:.4f} {:.4f}); its held coordinate replaced; returns cold",
                                              sta.name, tow, rec.adoptions, minutes, off.x(), off.y(), off.z(), sig.x(),
                                              sig.y(), sig.z()));
            log->warn("Network (station verdict): {} ADOPTED at tow {:.1f}: held coordinate ({:.4f}, {:.4f}, {:.4f}) "
                      "replaced by ({:.4f}, {:.4f}, {:.4f}), offset E {:.4f} N {:.4f} U {:.4f} m, count {}.", sta.name,
                      tow, old_ecef.x(), old_ecef.y(), old_ecef.z(), sta.ecef.x(), sta.ecef.y(), sta.ecef.z(), off.x(),
                      off.y(), off.z(), rec.adoptions);
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_adopted", "", sta.name, std::hypot(off.x(), off.y()),
                                 R::kFloorHM, "recouple",
                                 fmt::format("old={:.4f},{:.4f},{:.4f};new={:.4f},{:.4f},{:.4f};enu={:.4f},{:.4f},{:.4f};"
                                             "sigma={:.4f},{:.4f},{:.4f};count={};minutes={:.1f}",
                                             old_ecef.x(), old_ecef.y(), old_ecef.z(), sta.ecef.x(), sta.ecef.y(),
                                             sta.ecef.z(), off.x(), off.y(), off.z(), sig.x(), sig.y(), sig.z(),
                                             rec.adoptions, minutes));
        } else {
            ++c.sv_returned_held;
            c.sv_report.push_back(fmt::format("RETURNED {} at tow {:.1f} at its held coordinate: settled {:.1f} min after "
                                              "its station-user's start at offset E {:.4f} N {:.4f} U {:.4f} m, under the "
                                              "floors; returns cold", sta.name, tow, minutes, off.x(), off.y(), off.z()));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_returned", "", sta.name, std::hypot(off.x(), off.y()),
                                 R::kFloorHM, "recouple",
                                 fmt::format("at=held;enu={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f},{:.4f};minutes={:.1f};"
                                             "out_since={:.1f}", off.x(), off.y(), off.z(), sig.x(), sig.y(), sig.z(),
                                             minutes, rec.out_tow));
        }
        stationVerdictReturned(rec, now_s);
        user_set.users.erase(si);
    }
}

void networkStationVerdictColdReturn(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_verdict_return) return;
    // ---- From the run and the epoch ----
    net::NetworkEntities& entities = ctx.entities;   // written: all
    const std::vector<NetStation>& stations = run.setup.stations;
    (void)ep;
    // ---- End of the bindings ----
    StationVerdictCounters& c = ctx.counters;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int si = static_cast<int>(i);
        const net::StationVerdictRecord* seen = net::get(entities.stations, StationId{si}, &net::StationState::verdict);
        if (seen == nullptr || !seen->return_pending) continue;
        const StationColdDrop d = networkStationColdDrop(entities, si, stations[i].name);
        ++c.sv_cold_returns;
        c.sv_cold_carries += d.carries;
        c.sv_cold_chain_cells += d.chain_cells;
        net::put(entities.stations, StationId{si}, &net::StationState::verdict).return_pending = false;
    }
}

int networkStationReturnRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_verdict_return) return 0;
    const StationVerdictCounters& c = ctx.counters;
    v.log->info("Network (station verdict, the return): ARMED.  {} station-user(s) started ({} failed to initialize), "
                "{} epoch(s) with a solution; {} settled: {} adopted at the settled position, {} returned at the held "
                "coordinate; {} unsettled {:g} s after the out edge and {} out a third time, each out to the end; {} "
                "cold return(s) dropped {} carried state(s) and {} chain memory cell(s).  The fraction-refusal half "
                "of the integer test is not built for the station-user (held pairs at every epoch of the last {} "
                "stand for it).",
                c.sv_users_started, c.sv_user_init_failed, c.sv_user_epochs, c.sv_settled, c.sv_adopted,
                c.sv_returned_held, c.sv_unsettled, StationUserRule::kSettleLimitS, c.sv_unstable, c.sv_cold_returns,
                c.sv_cold_carries, c.sv_cold_chain_cells, StationUserRule::kIntegerEpochs);
    const std::filesystem::path& file = v.setup.station_users.csv_path;
    std::ofstream os(file);
    if (!os) {
        v.log->warn("Network (station verdict, the return): could not write '{}'.", file.string());
        return 0;
    }
    os << "station,week,tow,old_x_m,old_y_m,old_z_m,new_x_m,new_y_m,new_z_m,east_m,north_m,up_m,sig_e_m,sig_n_m,"
          "sig_u_m,count\n";
    for (const std::string& row : c.sv_adoption_rows) os << row << '\n';
    v.log->info("Network (station verdict, the return): {} adopted coordinate(s) written to '{}'.",
                c.sv_adoption_rows.size(), file.string());
    return 0;
}

}  // namespace GnssProcessor
