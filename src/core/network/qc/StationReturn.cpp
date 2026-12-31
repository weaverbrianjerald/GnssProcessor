// The return of a station the verdict took out (network.station_verdict_return): a still user of the network's own
// products proves the station's data while it is out; settled, the station returns cold, at its held coordinate or
// at the position it settled at.  The file comment of include/network/qc/StationReturn.hpp states the rule and its
// numbers.

#include "network/qc/StationReturn.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"   // TimeUtils::continuousGpsSeconds (the verdict's clock)
#include "network/carry/StationPositionPrior.hpp"   // networkStationPositionRebirth
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"        // NetworkEpoch
#include "network/driver/Run.hpp"          // NetworkRun
#include "network/driver/RunTypes.hpp"     // NetStation, moveStationHeldCoordinate
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationBar.hpp"         // stationBarOfReturn
#include "network/qc/StationQuestion.hpp"    // stationQuestionProofExtend
#include "network/qc/StationSecondProof.hpp"   // stationSecondProofAgrees, stationSecondProofHeld, stationWordStands, stationProofBeginNew
#include "network/qc/StationReturnChecks.hpp"   // stationReturnUpCheck, stationProofExtend, stationPlaceProven, stationPlaceWords
#include "network/qc/StationVerdict.hpp"   // stationVerdictReturned, StationVerdictCounters
#include "network/runend/RunEnd.hpp"
#include "network/solve/StationEntry.hpp"  // networkStationColdDrop
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"

#include "realtime/ArObserve.hpp"          // absorbWireChain, WireChainContext
#include "realtime/ConsumerSatTrace.hpp"   // ConsumerSatRow (the variance test's rows)
#include "realtime/ConsumerTrace.hpp"      // enuSigmaFromEcefCovariance
#include "realtime/RealTimeEngine.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

StationUser::StationUser() = default;
StationUser::~StationUser() = default;

std::string stationUserBarsText(std::uint32_t fail) {
    static const std::pair<std::uint32_t, const char*> kNames[] = {
        {kStationUserBarHold, "hold"},         {kStationUserBarSigma, "sigma"},
        {kStationUserBarSteady, "steady"},     {kStationUserBarIntegers, "integers"},
        {kStationUserBarVariance, "variance"}, {kStationUserBarPlace, "place"},
        {kStationUserBarStill, "still"},
    };
    std::string s;
    for (const auto& [bit, name] : kNames) {
        if ((fail & bit) == 0) continue;
        if (!s.empty()) s += ',';
        s += name;
    }
    return s.empty() ? std::string("none") : s;
}

void stationUserVarianceOfRows(const std::vector<ConsumerSatRow>& rows, StationUserEpoch& e) {
    for (const ConsumerSatRow& r : rows) {
        if (r.have_sd_code && r.sd_sigma_code_m > 0.0 && std::isfinite(r.sd_res_code_m)) {
            const double z = r.sd_res_code_m / r.sd_sigma_code_m;
            e.code_z2 += z * z;
            ++e.code_n;
        }
        if (r.have_sd_phase && r.sd_sigma_phase_m > 0.0 && std::isfinite(r.sd_res_phase_m)) {
            const double z = r.sd_res_phase_m / r.sd_sigma_phase_m;
            e.phase_z2 += z * z;
            ++e.phase_n;
        }
    }
}

bool stationUserProofStep(StationUserProof& p, const StationUserEpoch& e) {
    using R = StationUserRule;
    // (c) and (e) the windows: an epoch that opens a new window closes the last one.
    p.window_closed = false;
    if (p.window_n == R::kWindowEpochs) {
        p.window_means.push_back(p.window_sum / static_cast<double>(p.window_n));
        if (p.window_means.size() > static_cast<std::size_t>(R::kWindows)) p.window_means.pop_front();
        p.window_vars.push_back(p.window_var);
        if (p.window_vars.size() > static_cast<std::size_t>(R::kWindows)) p.window_vars.pop_front();
        if (p.window_var.code_n > 0) {
            const double n = static_cast<double>(p.window_var.code_n);
            p.code_worst = std::max(p.code_worst, (p.window_var.code_z2 / n - 1.0) * std::sqrt(0.5 * n));
        }
        p.window_closed = true;
        p.window_n = 0;
        p.window_sum.setZero();
        p.window_var = StationUserVarWindow{};
    }
    p.window_sum += e.offset_enu;
    p.window_var.code_z2 += e.code_z2;
    p.window_var.code_n += e.code_n;
    p.window_var.phase_z2 += e.phase_z2;
    p.window_var.phase_n += e.phase_n;
    ++p.window_n;
    ++p.epochs;
    // (a) and (d): the run of epochs with held pairs.
    p.held_run = e.held ? p.held_run + 1 : 0;
    const bool lasting_hold = p.held_run >= R::kHoldEpochs;
    const bool integers = p.held_run >= R::kIntegerEpochs;
    if (!e.held) p.marks.clear();
    if (p.window_closed && e.held) {
        p.marks.push_back({e.offset_enu, std::max(e.sigma_enu.x(), e.sigma_enu.y())});
        if (p.marks.size() > static_cast<std::size_t>(R::kWindows) + 1) p.marks.pop_front();
    }
    // (b) the stated sigma.
    p.last_sigma_enu = e.sigma_enu;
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
    // (e) the variance ratios over the same complete windows; a kind with no row there is not tested.
    bool variance = p.window_vars.size() == static_cast<std::size_t>(R::kWindows);
    p.var_code = p.var_phase = std::numeric_limits<double>::quiet_NaN();
    if (variance) {
        StationUserVarWindow sum;
        for (const StationUserVarWindow& w : p.window_vars) {
            sum.code_z2 += w.code_z2;
            sum.code_n += w.code_n;
            sum.phase_z2 += w.phase_z2;
            sum.phase_n += w.phase_n;
        }
        if (sum.code_n > 0) p.var_code = sum.code_z2 / static_cast<double>(sum.code_n);
        if (sum.phase_n > 0) p.var_phase = sum.phase_z2 / static_cast<double>(sum.phase_n);
        if (sum.code_n == 0 || sum.phase_n == 0) ++p.var_untested;
        variance = (sum.code_n == 0 || p.var_code <= R::kVarCodeMax)
                   && (sum.phase_n == 0 || p.var_phase <= R::kVarPhaseMax);
    }
    p.fail = (lasting_hold ? 0u : kStationUserBarHold) | (sigma ? 0u : kStationUserBarSigma)
             | (steady ? 0u : kStationUserBarSteady) | (integers ? 0u : kStationUserBarIntegers)
             | (variance ? 0u : kStationUserBarVariance);
    if (p.fail == 0u) {
        p.settled = true;
        p.at = e;
    }
    return p.settled;
}

StationMovedFloors stationPastMovedFloors(double horizontal_m, double vertical_m) {
    StationMovedFloors f;
    f.horizontal = horizontal_m > StationUserRule::kFloorHM;
    f.vertical = vertical_m > StationUserRule::kFloorUM;
    return f;
}

StationUserMove stationUserMoveOf(const Eigen::Vector3d& offset_enu, const Eigen::Vector3d& sigma_enu) {
    using R = StationUserRule;
    const double h = std::hypot(offset_enu.x(), offset_enu.y());
    const double sh = std::max(sigma_enu.x(), sigma_enu.y());
    const double u = std::abs(offset_enu.z());
    const StationMovedFloors floors = stationPastMovedFloors(h, u);
    const bool horizontal = floors.horizontal && h > R::kMovedSigmas * sh;
    const bool vertical = floors.vertical && u > R::kMovedSigmas * sigma_enu.z();
    StationUserMove m;
    m.adopt = horizontal;
    m.up_only = !horizontal && vertical;
    return m;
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
/// a null engine (counted; the station then ends unsettled at the settle limit).
}  // namespace

std::unique_ptr<StationUser> makeStationUser(NetworkRun& run, const NetStation& sta, double now_s, bool still) {
    const GnssConfig& config = run.config;
    const NetworkConfig& nc = config.getNetworkConfig();
    NetworkSetupResult& setup = run.setup;
    auto u = std::make_unique<StationUser>();
    u->start_s = now_s;
    u->held_arp = heldArp(config, *setup.sync, sta);
    u->config = std::make_unique<GnssConfig>(config.deriveStationUserConfig(rinexPathOf(nc, sta.name), still));
    if (setup.station_users.log_manager == nullptr) return u;
    u->engine = std::make_unique<RealTimeEngine>(*u->config, *setup.station_users.log_manager);
    if (!u->engine->initialize()) {
        u->engine.reset();
        return u;
    }
    // As the built-in user is armed (driver/SetupUser.cpp): direct search on the network-bias float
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
    // The variance test's rows: the engine's per-satellite readout (no file; nothing in the solve changes).
    u->engine->setConsumerSatTrace(true);
    return u;
}

std::optional<StationUserEpoch> stationUserEpoch(StationUser& u, const std::vector<RinexObservation>& obs,
                                                 const NetworkSolutionEpoch& sol) {
    if (!u.engine) return std::nullopt;
    // The chain components of this epoch's phase biases, as the built-in user receives them.
    if (u.engine->arObserveArmed()) {
        WireChainContext chain = u.engine->wireChainContext();
        absorbWireChain(chain, sol);
        u.engine->setWireChainContext(chain);
    }
    if (!u.engine->processEpoch(obs)) return std::nullopt;
    const Eigen::Vector3d pos = u.engine->getPosition();
    if (!pos.allFinite() || pos.norm() < 1.0) return std::nullopt;
    const Coordinates::Llh llh = Coordinates::ecefToLlh(u.held_arp);
    StationUserEpoch e;
    e.offset_enu = Coordinates::ecefToEnu(pos - u.held_arp, llh);
    e.sigma_enu = enuSigmaFromEcefCovariance(u.engine->getPositionCovariance(), llh);
    e.held = u.engine->lastArRan() && u.engine->lastArResult().n_held_pairs > 0;
    stationUserVarianceOfRows(u.engine->consumerSatRows(), e);
    return e;
}

void stationUserMeasureFrom(StationUser& u, const Eigen::Vector3d& place_enu, const Eigen::Vector3d& sigma_enu) {
    u.place_sigma_enu = sigma_enu;
    const Eigen::Vector3d d = place_enu - u.place_enu;
    if (d.isZero(0.0)) return;
    u.place_enu = place_enu;
    u.held_arp += Coordinates::enuToEcef(d, Coordinates::ecefToLlh(u.held_arp));
    StationUserProof& p = u.proof;
    p.window_sum -= static_cast<double>(p.window_n) * d;
    for (Eigen::Vector3d& m : p.window_means) m -= d;
    for (StationUserMark& m : p.marks) m.offset_enu -= d;
    if (p.settled) p.at.offset_enu -= d;
}

std::string stationReturnedOffsetText(const Eigen::Vector3d& offset_enu, const Eigen::Vector3d& sigma_enu) {
    const StationMovedFloors floors =
        stationPastMovedFloors(std::hypot(offset_enu.x(), offset_enu.y()), std::abs(offset_enu.z()));
    if (!floors.any()) return "under the floors";
    if (stationUserMoveOf(offset_enu, sigma_enu).up_only) return "an up-only offset beyond the vertical floor, not adopted";
    return "beyond a floor but within its stated sigmas, not adopted";
}

bool stationUserSettleLimitReached(const net::StationVerdictRecord& rec, double now_s, bool from_user_start,
                                   double extended_s) {
    const double from_s = from_user_start ? rec.way.proof_s : rec.out_s;
    return from_s >= 0.0 && now_s - from_s - rec.gap_s >= StationUserRule::kSettleLimitS + extended_s;
}

bool stationPlantedBackDue(const net::StationVerdictRecord& rec, double now_s) {
    return rec.planted && rec.planted_back_s >= 0.0 && now_s >= rec.planted_back_s - 0.5;
}

bool stationPlantedBackWaits(const net::StationVerdictRecord& rec, double now_s) {
    return rec.planted && rec.planted_back_s >= 0.0 && !stationPlantedBackDue(rec, now_s);
}

void stationPlantedBackStartProof(net::StationVerdictRecord& rec, double now_s) {
    rec.planted = false;
    rec.planted_back_s = -1.0;
    rec.gap_s = now_s - rec.out_s;   // the settle limit counts from here: the time out by the operator's word is no proof
    rec.way.proof_s = -1.0;
}

void networkStationUsersArm(NetworkRun& run, LogManager& log_manager) {
    if (!run.ctx.knobs.station_verdict_return) return;
    if (run.ctx.knobs.station_ask != StationAskForm::Off && run.ctx.knobs.station_question == StationQuestionForm::Off
        && !(run.config.deriveStationUserConfig({}, /*still=*/false).getProcessNoise().position > 0.0))
        throw std::runtime_error("network.station_verdict_ask needs filter.process_noise.position_q above 0: the station's "
                                 "receiver takes a new position at every epoch, and one held still states far less than "
                                 "its error.");
    StationUserSet& users = run.setup.station_users;
    users.log_manager = &log_manager;
    const std::filesystem::path& prod = run.setup.prod_path;
    users.csv_path = (prod.empty() ? run.log_dir : prod.parent_path()) / "station_adopted.csv";
}

void stationReturnAdopt(NetworkRun& run, const GnssTime& time, int si, net::StationVerdictRecord& rec, const StationUser& u,
                        const StationAdoptedPlace& place, double minutes, const std::string& words) {
    NetworkRunContext& ctx = run.ctx;
    // ---- From the run ----
    NetStation& sta = run.setup.stations[static_cast<std::size_t>(si)];   // written: the held coordinate
    NetworkRunTraces& traces = run.traces;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // ---- End of the bindings ----
    StationVerdictCounters& c = ctx.counters;
    using R = StationUserRule;
    const double tow = time.tow;
    const double now_s = TimeUtils::continuousGpsSeconds(time);   // the verdict's clock
    const Eigen::Vector3d &pos = place.arp, &off = place.offset_enu, &sig = place.sigma_enu;
    const Eigen::Vector3d old_ecef = sta.ecef;
    // The learned position becomes the held one: the move is taken against the held coordinate as it stands
    // now (an injected step during the proof moves it), so the station is held where its user settled.
    moveStationHeldCoordinate(sta, pos - heldArp(run.config, *run.setup.sync, sta));
    ++rec.adoptions;
    // The adoption's time, in the record only: the position prior learns of the return at the cold entry.
    rec.adopted_s = now_s;
    // Rule V: the station's noise is read against windows after the move.
    if (ctx.knobs.station_verdict_variance) stationVerdictVarianceRestartReference(c, rec, si);
    rec.adopted_shift_ecef = {sta.ecef.x() - old_ecef.x(), sta.ecef.y() - old_ecef.y(), sta.ecef.z() - old_ecef.z()};
    rec.adopted_sigma_enu = {sig.x(), sig.y(), sig.z()};
    rec.returned_held = false;
    rec.return_sigma_enu = rec.adopted_sigma_enu;   // the position prior's re-birth at the cold entry
    ++c.sv_adopted;
    c.sv_adoption_rows.push_back(fmt::format(
        "{},{},{:.1f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{}",
        sta.name, time.week, tow, old_ecef.x(), old_ecef.y(), old_ecef.z(), sta.ecef.x(), sta.ecef.y(),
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
        traces.emitEvent(time, "TOPOLOGY", "sta_adopted", "", sta.name, std::hypot(off.x(), off.y()),
                         R::kFloorHM, "recouple",
                         fmt::format("old={:.4f},{:.4f},{:.4f};new={:.4f},{:.4f},{:.4f};enu={:.4f},{:.4f},{:.4f};"
                                     "sigma={:.4f},{:.4f},{:.4f};count={};minutes={:.1f};var_code={:.4f};"
                                     "var_phase={:.4f}{}",
                                     old_ecef.x(), old_ecef.y(), old_ecef.z(), sta.ecef.x(), sta.ecef.y(),
                                     sta.ecef.z(), off.x(), off.y(), off.z(), sig.x(), sig.y(), sig.z(),
                                     rec.adoptions, minutes, u.proof.var_code, u.proof.var_phase, words));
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
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);   // the verdict's clock
    // A network-wide gap (the verdict writes this epoch after this step): a start for the verdict.
    const double gap = stationVerdictGapS(c, now_s);
    const bool restart = stationVerdictRestartDue(gap);
    const bool topo = nc.trace_topology;
    const StationReturnCheckSinks checks{ctx.counters, c.sv_report, traces, se.time, topo};
    int n_out = 0;   // the stations out at this epoch, for the up check's line
    if (ctx.knobs.station_up_check)
        for (std::size_t i = 0; i < stations.size(); ++i)
            if (const net::StationVerdictRecord* r = net::get(sta_rows, StationId{static_cast<int>(i)},
                                                              &net::StationState::verdict);
                r != nullptr && r->state == net::StationVerdictState::Out)
                ++n_out;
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
        // A network-wide gap is not the station-user's time: its settle limit does not count it.
        if (restart) rec.gap_s += gap;
        // A planted return time ("STATION@out@back", an operator's out-and-back): the station is out by the operator's
        // word until then, with no station-user to return it and no settle limit to end it; then its proof starts.
        if (stationPlantedBackWaits(rec, now_s)) continue;
        if (stationPlantedBackDue(rec, now_s)) {
            ++c.sv_planted_backs;
            c.sv_report.push_back(fmt::format("BACK {} at tow {:.1f}: its planted return time, {:.1f} s after the out "
                                              "edge; its proof starts", sta.name, tow, now_s - rec.out_s));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_back", "", sta.name, now_s - rec.out_s, std::nullopt,
                                 "prove",
                                 fmt::format("out_since={:.1f};planted_back={:.1f}", stationVerdictTowOf(rec.out_s),
                                             stationVerdictTowOf(rec.planted_back_s)));
            stationPlantedBackStartProof(rec, now_s);
        }
        // The settle limit, counted from the out edge (with the way back armed, from the station-user's start), and
        // the proof's one extension past it (network.station_verdict_extend_s).
        const auto running = user_set.users.find(si);
        StationUser* const u_now = running != user_set.users.end() ? running->second.get() : nullptr;
        const double extended_s = u_now != nullptr ? u_now->extended_s : 0.0;
        // The receiver begun at a question's "far" brings its own clock: the epoch's end clears the record's at an out edge.
        if (u_now != nullptr && u_now->from_question && rec.way.proof_s < 0.0) rec.way.proof_s = u_now->start_s;
        if (stationUserSettleLimitReached(rec, now_s, ctx.knobs.station_way_back, extended_s)
            && !stationProofExtend(checks, sta.name, u_now, ctx.knobs.proof_extend_s)
            && !(u_now != nullptr && u_now->from_question
                 && stationQuestionProofExtend(run, se.time, sta.name, *u_now, (now_s - u_now->start_s) / 60.0))) {
            rec.final_out = net::StationVerdictFinal::Unsettled;
            ++c.sv_unsettled;
            const double limit_s = R::kSettleLimitS + extended_s;
            const StationUserProof* proof = u_now != nullptr ? &u_now->proof : nullptr;
            const long long n = proof != nullptr ? proof->epochs : 0;
            const std::string reason = n > 0 ? stationUserBarsText(proof->fail) : std::string("no_solution");
            const double vc = proof != nullptr ? proof->var_code : std::numeric_limits<double>::quiet_NaN();
            const double vp = proof != nullptr ? proof->var_phase : std::numeric_limits<double>::quiet_NaN();
            if (proof != nullptr && (proof->fail & kStationUserBarVariance) != 0u && n > 0) ++c.sv_unsettled_variance;
            // With the extension armed the edge also names the sigma the proof ended at.
            const std::string at_sigma =
                ctx.knobs.proof_extend_s > 0.0 && n > 0
                    ? fmt::format(";sigma={:.4f},{:.4f},{:.4f}", proof->last_sigma_enu.x(), proof->last_sigma_enu.y(),
                                  proof->last_sigma_enu.z())
                    : std::string();
            user_set.users.erase(si);
            c.sv_report.push_back(fmt::format("UNSETTLED {} at tow {:.1f}: its station-user had not settled {:g} s after "
                                              "{} ({} epoch(s) with a solution; failing at the last: {}; "
                                              "variance code {:.3f} phase {:.3f}); {}",
                                              sta.name, tow, limit_s,
                                              ctx.knobs.station_way_back ? "its start" : "the out edge", n, reason, vc,
                                              vp, ctx.knobs.station_way_back ? "out until its next retry, while one is left"
                                                                             : "out to the end of the run"));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_unsettled", "", sta.name, now_s - rec.out_s,
                                 limit_s, "stay_out",
                                 fmt::format("out_since={:.1f};epochs={};reason={};var_code={:.4f};var_phase={:.4f}{}",
                                             stationVerdictTowOf(rec.out_s), n, reason, vc, vp, at_sigma));
            continue;
        }
        const auto w = withheld.find(sta.name);
        if (w == withheld.end() || w->second.empty()) continue;
        std::unique_ptr<StationUser>& slot = user_set.users[si];
        if (!slot) {
            slot = makeStationUser(run, sta, now_s);
            slot->from_question = rec.first_proof.standsFor(rec.out_s);   // a second proof begun again (a retry, a restart)
            ++c.sv_users_started;
            if (ctx.knobs.station_way_back) {
                rec.way.proof_s = now_s;   // its settle limit's clock: a proof started again has its full limit
                rec.gap_s = 0.0;
            }
            if (!slot->engine) ++c.sv_user_init_failed;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_user_started", "", sta.name, std::nullopt, std::nullopt,
                                 slot->engine ? "prove" : "init_failed",
                                 fmt::format("out_since={:.1f};held_arp={:.4f},{:.4f},{:.4f}",
                                             stationVerdictTowOf(rec.out_s),
                                             slot->held_arp.x(), slot->held_arp.y(), slot->held_arp.z()));
        }
        StationUser& u = *slot;
        const std::optional<StationUserEpoch> solved = stationUserEpoch(u, w->second, sol);
        if (solved) u.last_epoch_s = now_s;
        // The signals its receiver has taken: once at the proof's start, again where a constellation is decided later.
        if (std::string signals = u.engine ? u.engine->chosenSignalsText() : std::string();
            topo && !signals.empty() && signals != u.signals_named) {
            traces.emitEvent(se.time, "TOPOLOGY", "sta_user_signals", "", sta.name, std::nullopt, std::nullopt,
                             "measure_only", signals);
            u.signals_named = std::move(signals);
        }
        if (!solved) continue;
        const StationUserEpoch& e = *solved;
        ++c.sv_user_epochs;
        c.sv_var_code_rows += e.code_n;
        c.sv_var_phase_rows += e.phase_n;
        const bool settled = stationUserProofStep(u.proof, e);
        if (u.proof.fail == kStationUserBarVariance) ++c.sv_var_blocked_epochs;   // every other bar held
        if (topo && u.proof.window_closed) {
            const StationUserVarWindow& w = u.proof.window_vars.back();
            const double wc = w.code_n > 0 ? w.code_z2 / static_cast<double>(w.code_n)
                                           : std::numeric_limits<double>::quiet_NaN();
            const double wp = w.phase_n > 0 ? w.phase_z2 / static_cast<double>(w.phase_n)
                                            : std::numeric_limits<double>::quiet_NaN();
            traces.emitEvent(se.time, "TOPOLOGY", "sta_user_window", "", sta.name, wp, R::kVarPhaseMax,
                             "measure_only",
                             fmt::format("win_code={:.4f};win_phase={:.4f};n_code={};n_phase={};var_code={:.4f};"
                                         "var_phase={:.4f};fail={};epochs={}{}",
                                         wc, wp, w.code_n, w.phase_n, u.proof.var_code, u.proof.var_phase,
                                         stationUserBarsText(u.proof.fail), u.proof.epochs,
                                         ctx.knobs.station_question == StationQuestionForm::Off
                                             ? std::string()   // where it stands: with the question on only
                                             : fmt::format(";held_run={};enu={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f},{:.4f}",
                                                           u.proof.held_run, e.offset_enu.x(), e.offset_enu.y(), e.offset_enu.z(),
                                                           e.sigma_enu.x(), e.sigma_enu.y(), e.sigma_enu.z())));
        }
        // A second proof that lacks its stated sigma alone may say already that it stands where the first one settled.
        const bool agrees = !settled && ctx.knobs.station_question != StationQuestionForm::Off && stationSecondProofAgreesNow(rec, u, e);
        if (agrees) u.proof.at = e;
        if (!settled && !agrees) continue;
        // Settled: the station returns, at the settled position when it moved.
        const Eigen::Vector3d off = u.proof.at.offset_enu, sig = u.proof.at.sigma_enu;
        const double minutes = (now_s - u.start_s) / 60.0;
        const StationUserMove move = stationUserMoveOf(off, sig);
        // A new place counts only while the estimate stands (network.station_verdict_question): else a new receiver begins.
        if (ctx.knobs.station_question != StationQuestionForm::Off && move.adopt && !stationWordStands(checks, sta.name, u, e)) {
            stationProofBeginNew(run, se.time, si, rec, "moved");   // u is gone
            continue;
        }
        // The place test (network.station_verdict_place_test): without the epoch's own word the proof goes on.
        if (ctx.knobs.station_place_test && move.adopt
            && !stationPlaceProven(checks, sta.name, u, u.engine->consumerSatRows()))
            continue;
        // One proof moves nobody (network.station_verdict_question): a receiver begun after it has to agree.
        if (ctx.knobs.station_question != StationQuestionForm::Off && move.adopt
            && !stationSecondProofAgrees(run, se.time, si, rec, u))
            continue;   // a new receiver has taken the place of u
        ++c.sv_settled;
        // The up check (network.station_verdict_up_check): the operator's coordinate refused, the station stays out.
        if (ctx.knobs.station_up_check
            && stationReturnUpCheck(checks, sta.name, u, ctx.knobs.station_up_bar_m, n_out, rec)) {
            user_set.users.erase(si);
            continue;
        }
        // A coordinate the operator gave for this proof (network.station_verdict_commands): the data's word on it.
        std::string on_operator;
        if (rec.way.operator_check) {
            on_operator = move.adopt     ? ";operator=contradicted"
                          : move.up_only ? ";operator=up_only"
                                         : ";operator=agreed";
            c.sv_report.push_back(fmt::format("OPERATOR'S COORDINATE {} at tow {:.1f}: {}", sta.name, tow,
                                              move.adopt     ? "contradicted, the learned position adopted"
                                              : move.up_only ? "held, an up-only offset not adopted"
                                                             : "agreed within the floors"));
            rec.way.operator_check = false;
        }
        std::string words = on_operator;   // the edge's event
        if (ctx.knobs.station_place_test)
            words += stationPlaceWords(ctx.counters, u, u.engine->consumerSatRows(), move.adopt);
        if (move.adopt) {
            StationAdoptedPlace place{u.engine->getPosition(), off, sig};
            if (agrees) place = stationFirstProofPlace(rec.first_proof, u.held_arp);   // the one full proof of the two
            if (rec.first_proof.standsFor(rec.out_s)) {
                words += fmt::format(";proofs={};first={:.1f}", rec.first_proof.proofs + 1,
                                     stationVerdictTowOf(rec.first_proof.settled_s));
                rec.first_proof = {};
            }
            stationReturnAdopt(run, se.time, si, rec, u, place, minutes, words);
        } else {
            stationSecondProofHeld(run, se.time, si, rec, u);   // no-op without a proof written down
            ++c.sv_returned_held;
            rec.returned_held = true;
            rec.return_sigma_enu = {sig.x(), sig.y(), sig.z()};   // the position prior's re-birth at the cold entry
            c.sv_report.push_back(fmt::format("RETURNED {} at tow {:.1f} at its held coordinate: settled {:.1f} min after "
                                              "its station-user's start at offset E {:.4f} N {:.4f} U {:.4f} m, {}; "
                                              "returns cold", sta.name, tow, minutes, off.x(), off.y(), off.z(),
                                              stationReturnedOffsetText(off, sig)));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_returned", "", sta.name, std::hypot(off.x(), off.y()),
                                 R::kFloorHM, "recouple",
                                 fmt::format("at=held;enu={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f},{:.4f};minutes={:.1f};"
                                             "out_since={:.1f};var_code={:.4f};var_phase={:.4f}{}", off.x(), off.y(),
                                             off.z(), sig.x(), sig.y(), sig.z(), minutes, stationVerdictTowOf(rec.out_s),
                                             u.proof.var_code, u.proof.var_phase, words));
            // An up-only offset beyond the vertical floor is not adopted (the station-user's up is its weak
            // component); it is reported for whoever keeps the station list (an antenna's height or its
            // calibration, or the station-user's own bias there).
            if (move.up_only) {
                ++c.sv_antenna_like;
                c.sv_report.push_back(fmt::format("ANTENNA-LIKE {} at tow {:.1f}: returned at its held coordinate, "
                                                  "the up-only offset not adopted (E {:.4f} N {:.4f} U {:.4f} m, "
                                                  "sigma U {:.4f} m)", sta.name, tow, off.x(), off.y(), off.z(),
                                                  sig.z()));
                if (topo)
                    traces.emitEvent(se.time, "TOPOLOGY", "sta_antenna_like", "", sta.name, off.z(), R::kFloorUM,
                                     "measure_only",
                                     fmt::format("at=held;enu={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f},{:.4f}",
                                                 off.x(), off.y(), off.z(), sig.x(), sig.y(), sig.z()));
            }
        }
        stationVerdictReturned(rec, now_s);
        stationBarOfReturn(run, se.time, si, rec);   // network.station_verdict_question with a bar: back under it; else inert
        user_set.users.erase(si);
    }
}

void networkStationVerdictColdReturn(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (!ctx.knobs.station_verdict_return) return;
    // ---- From the run and the epoch ----
    net::NetworkEntities& entities = ctx.entities;   // written: all
    const std::vector<NetStation>& stations = run.setup.stations;
    // ---- End of the bindings ----
    StationVerdictCounters& c = ctx.counters;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int si = static_cast<int>(i);
        const net::StationVerdictRecord* seen = net::get(entities.stations, StationId{si}, &net::StationState::verdict);
        if (seen == nullptr || !seen->return_pending) continue;
        const std::array<double, 3> settle_sigma = seen->return_sigma_enu;
        const StationColdDrop d = networkStationColdDrop(entities, si, stations[i].name);
        ++c.sv_cold_returns;
        c.sv_cold_carries += d.carries;
        c.sv_cold_chain_cells += d.chain_cells;
        net::put(entities.stations, StationId{si}, &net::StationState::verdict).return_pending = false;
        // The position prior's re-coupling edge: the position born again at 0 about the coordinate the station
        // comes back at, at its station-user's stated sigma (inert with the prior off).  Here, never in the move of
        // the held coordinate, which an injected jump also makes.
        networkStationPositionRebirth(run, ep, si, settle_sigma);
    }
}

int networkStationReturnRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_verdict_return) return 0;
    const StationVerdictCounters& c = ctx.counters;
    v.log->info("Network (station verdict, the return): ARMED.  {} station-user(s) started ({} failed to initialize), "
                "{} epoch(s) with a solution; {} settled: {} adopted at the settled position (a horizontal move), {} "
                "returned at the held coordinate ({} of them antenna-like: an up-only offset beyond {:g} m, not "
                "adopted); {} unsettled at the settle limit ({:g} s, longer where network.station_verdict_extend_s "
                "extended a proof) and {} unstable (out a third time, or named by the pull after a return), each "
                "out to the end, or until a retry where network.station_verdict_retry is on; {} "
                "cold return(s) dropped {} carried state(s) and {} chain memory cell(s).  The fraction-refusal half "
                "of the integer test is not built for the station-user (held pairs at every epoch of the last {} "
                "stand for it).",
                c.sv_users_started, c.sv_user_init_failed, c.sv_user_epochs, c.sv_settled, c.sv_adopted,
                c.sv_returned_held, c.sv_antenna_like, StationUserRule::kFloorUM, c.sv_unsettled, StationUserRule::kSettleLimitS, c.sv_unstable, c.sv_cold_returns,
                c.sv_cold_carries, c.sv_cold_chain_cells, StationUserRule::kIntegerEpochs);
    v.log->info("Network (station verdict, the return): the variance test (bounds code {:g}, phase {:g}, the mean of "
                "(residual / stated sigma)^2 over the settle test's windows): {} code and {} phase between-satellite "
                "row(s) read; {} station-user epoch(s) held every bar but it; {} of the unsettled failed it at their "
                "last epoch.",
                StationUserRule::kVarCodeMax, StationUserRule::kVarPhaseMax, c.sv_var_code_rows, c.sv_var_phase_rows,
                c.sv_var_blocked_epochs, c.sv_unsettled_variance);
    if (c.sv_planted_backs > 0)
        v.log->info("Network (station verdict, the return): {} proof(s) started at a planted return time "
                    "(\"STATION@out@back\"); before it the station has no station-user and no settle limit.",
                    c.sv_planted_backs);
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
