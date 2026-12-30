#pragma once
/**
 * @file StationMoveNet.hpp
 * @brief A made-up network with real slip detectors whose stations can be moved: the PASS A stages of route D of the earthquake
 *        response (network/slip/StationMove.hpp), epoch by epoch and over a stop of the network.
 *
 * Used by tests/network/test_station_move.cpp, tests/network/test_station_move_block.cpp and
 * tests/network/test_station_move_field.cpp.
 */

#include "NetworkTestRun.hpp"
#include "ReferenceWithoutStationKeys.hpp"
#include "TestTempDir.hpp"

#include "common/Constants.hpp"
#include "common/ParamRef.hpp"
#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationOpen.hpp"
#include "network/slip/PassASlipDrains.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/SatelliteStep.hpp"
#include "network/slip/StationMove.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "slip/IfPhaseSlipDetector.hpp"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace gnss_test {
namespace station_move {

namespace fs = std::filesystem;
using namespace GnssProcessor;

struct Sat {
    const char* id;
    double az_deg, el_deg;
};

/// One station's sky; the first of each constellation is its reference.
inline const std::vector<Sat> kGps = {{"G01", 40, 78},  {"G02", 110, 55}, {"G03", 200, 48}, {"G04", 290, 42}, {"G05", 330, 30},
                               {"G06", 75, 25},  {"G07", 150, 20}, {"G08", 250, 18}, {"G09", 10, 15}};
inline const std::vector<Sat> kGal = {{"E01", 220, 70}, {"E02", 20, 50},  {"E03", 95, 35},
                               {"E04", 170, 28}, {"E05", 265, 40}, {"E06", 310, 16}};

/// The unit vector to a satellite: east, north, up.
inline Eigen::Vector3d unitEnu(double az_deg, double el_deg) {
    const double a = az_deg * Constants::PI / 180.0, e = el_deg * Constants::PI / 180.0;
    return {std::cos(e) * std::sin(a), std::cos(e) * std::cos(a), std::sin(e)};
}

using Edit = std::function<void(nlohmann::json&)>;

constexpr int    kWeek     = 2444;
constexpr double kTow0     = 345600.0;   // 2026 day 316 00:00 (GPS week 2444)
constexpr int    kMoved    = 2;          // the station of the cases

/// The simulator's reference file with the position prior, the earthquake response and @p edit; a refusal is false.
inline bool loadMove(const std::string& tag, const Edit& edit, GnssConfig& cfg, LogManager& log) {
    std::ifstream in(fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / "golden_sim_refound.json");
    nlohmann::json j = nlohmann::json::parse(in, nullptr, true, /*ignore_comments=*/true);
    withoutStationKeys(j);   // the cases write the state of the station keys themselves
    nlohmann::json& n = j["network"];
    n["station_position_prior"]     = true;
    n["station_position_sigma_h_m"] = 0.003;
    n["station_position_sigma_u_m"] = 0.010;
    n["station_open_response"]      = true;
    n["station_open_move"]          = true;
    edit(j);
    const fs::path p = tempDir() / ("gnss_station_move_" + tag + ".json");
    { std::ofstream out(p); out << j.dump(2); }
    bool ok = false;
    try { ok = cfg.loadFromJson(p, log); } catch (const std::exception&) { ok = false; }
    std::error_code ec;
    fs::remove(p, ec);
    return ok;
}

inline const Edit kOn = [](nlohmann::json&) {};

inline Edit with(const std::string& key, const nlohmann::json& value) {
    return [key, value](nlohmann::json& j) { j["network"][key] = value; };
}

/// The slip test takes the satellites' own steps out of its values.
inline const Edit kStepsOut = [](nlohmann::json& j) { j["network"]["cycle_slip"]["if_phase_td_sat_centre"] = "satellite"; };

/// The detectors' reference gate as the network's set-up arms it from the configuration.
inline IfPhaseSlipDetector::RefGateParams refGateOf(const GnssConfig& cfg) {
    const SlipQcConfig& sq = cfg.getNetworkConfig().slip_qc;
    IfPhaseSlipDetector::RefGateParams g;
    g.enable          = sq.ref_gate;
    g.k               = sq.ref_k;
    g.min_n           = sq.ref_min_n;
    g.thin_widen      = sq.ref_thin_widen;
    g.coherence       = sq.ref_coherence;
    g.max_consecutive = sq.ref_max_consecutive;
    g.ewma_alpha      = sq.ref_ewma_alpha;
    g.shrink_kappa    = sq.ref_shrink_kappa;
    g.floor_frac      = sq.ref_floor_frac;
    g.warmup_abstain  = sq.ref_warmup_abstain;
    g.elev_norm       = sq.ref_elev_norm;
    g.elev_clamp_deg  = sq.ref_elev_clamp_deg;
    return g;
}

/// A satellite's azimuth and elevation (deg) at station @p i of the network below, every one over the file's mask.
inline std::pair<double, double> skyAt(const Sat& s, int i) { return {s.az_deg + 23.0 * i, s.el_deg + 4.0 - 0.4 * i}; }

using SatSet = std::set<std::string>;
using Moves  = std::map<int, Eigen::Vector3d>;                      ///< station -> a further displacement (east, north, up)
using Cycles = std::map<std::pair<int, std::string>, double>;       ///< (station, satellite) -> cycles slipped on band 1

/// A place on a sphere (deg).
inline Eigen::Vector3d placeAt(double lat_deg, double lon_deg) {
    const double lat = lat_deg * Constants::PI / 180.0, lon = lon_deg * Constants::PI / 180.0;
    return 6378137.0 * Eigen::Vector3d(std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat));
}
inline std::vector<Eigen::Vector3d> eightOverTheEarth() {
    std::vector<Eigen::Vector3d> out;
    for (int i = 0; i < 8; ++i) out.push_back(placeAt(-60.0 + 17.0 * i, 45.0 * i));
    return out;
}

/// Stations with real detectors on a sky of nine GPS and six Galileo satellites, their positions carried for an
/// hour, and the PASS A stages of the slip test in the scan's order.
struct MoveNet {
    const int                              n_stations;
    LogManager                             log_manager;
    GnssConfig                             cfg;
    std::unique_ptr<NetworkTestRun>        fx;
    fs::path                               dir;
    std::vector<std::vector<PppObservation>> modeled{std::vector<std::vector<PppObservation>>(n_stations)};
    std::vector<bool>                      present = std::vector<bool>(n_stations, true);
    std::set<std::string>                  shared;
    std::set<std::pair<int, std::string>>  slipped;     ///< The arcs the slip test restarted at the last epoch.
    SlipQcChannel                          qc;
    EpochEvents                            events;
    FlagRate                               fr;
    std::vector<std::map<std::string, DropReason>> drops;
    std::shared_ptr<spdlog::logger>        log{std::make_shared<spdlog::logger>(
        "test_station_move", std::make_shared<spdlog::sinks::null_sink_mt>())};
    std::vector<Eigen::Vector3d>           at{std::vector<Eigen::Vector3d>(n_stations, Eigen::Vector3d::Zero())};
    Cycles                                 cycles;
    std::map<std::string, double>          step;        ///< The satellites' own steps so far (m).
    std::set<std::pair<int, std::string>>  unseen;      ///< Satellites a station does not track.
    StationMoveEpoch                       moves;       ///< The last epoch's settled readings.
    std::vector<std::string>               gate_keys;   ///< The moved station's reference resets as the detector gave them.
    int                                    e{0};
    double                                 now_s{0.0};

    /// @param places The stations' coordinates; by default eight over the Earth, thousands of kilometres apart.
    MoveNet(const std::string& tag, const Edit& edit, const std::vector<Eigen::Vector3d>& places = eightOverTheEarth())
        : n_stations(static_cast<int>(places.size())), dir(tempDir() / ("station_move_" + tag)) {
        fs::create_directories(dir);
        EXPECT_TRUE(loadMove(tag, edit, cfg, log_manager));
        EXPECT_TRUE(cfg.getNetworkConfig().slip_qc.ref_gate) << "the hardened gate, as in the reference files";
        fx = std::make_unique<NetworkTestRun>(cfg, log, dir);
        fx->traces().events_trace.open(fx->traces().events_trace_path);
        now_s = TimeUtils::continuousGpsSeconds(GnssTime{kWeek, kTow0});
        for (int i = 0; i < n_stations; ++i) {
            fx->setup().stations.emplace_back();
            NetStation& st = fx->setup().stations.back();
            st.name = "STA" + std::to_string(i);
            st.ecef = places[static_cast<std::size_t>(i)];
            for (std::uint8_t a = 0; a < 3; ++a) {
                LocalSlot p;
                p.ref   = rxPositionRef(a);
                p.x_lin = st.ecef(static_cast<Eigen::Index>(a));
                EXPECT_TRUE(addParam(st.params, p));
            }
            for (const auto* sats : {&kGps, &kGal})
                for (const Sat& s : *sats)
                    for (const std::string& sig : signals(s.id)) {
                        LocalSlot p;
                        p.ref = ambiguityRef(*SatId::parse(s.id), *SignalId::fromObsCode(systemOf(s.id), sig));
                        EXPECT_TRUE(addParam(st.params, p));
                    }
            st.if_slip = std::make_unique<IfPhaseSlipDetector>(cfg, log_manager);
            st.if_slip->setDeferFlagging(true);
            st.if_slip->setRefGate(refGateOf(cfg));
            pos(i).first_s = now_s - 3600.0;
        }
    }
    ~MoveNet() {
        std::error_code ec;
        fx->traces().events_trace.close();
        fs::remove_all(dir, ec);
    }

    static System systemOf(const std::string& sat) { return sat[0] == 'G' ? System::GPS : System::Galileo; }
    static std::vector<std::string> signals(const std::string& sat) {
        return sat[0] == 'G' ? std::vector<std::string>{"L1C", "L2W"} : std::vector<std::string>{"L1C", "L5Q"};
    }
    net::StationPositionCarry& pos(int i) {
        return net::put(fx->ctx().entities.stations, StationId{i}, &net::StationState::pos);
    }
    StationOpenState& response() { return fx->ctx().carry.station_open; }
    StationOpenCounters& count() { return response().counters; }

    /// Station @p i's rows at this epoch: each phase is a constant, a scatter of up to 0.6 mm, the satellite's step,
    /// the station's displacement and the cycles slipped on band 1.
    std::vector<PppObservation> observe(int i) const {
        static constexpr double w[8] = {0.0004, -0.0003, 0.0002, 0.0005, -0.0006, 0.0001, -0.0002, 0.0003};
        const NetStation& st = fx->setup().stations[static_cast<std::size_t>(i)];
        const Coordinates::Llh llh = Coordinates::ecefToLlh(st.ecef);
        const Eigen::Matrix3d R = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
        std::vector<PppObservation> out;
        int k = 0;
        for (const auto* sats : {&kGps, &kGal})
            for (const Sat& s : *sats) {
                if (unseen.count({i, s.id})) {
                    ++k;
                    continue;
                }
                const auto [az, el] = skyAt(s, i);
                const Eigen::Vector3d u = unitEnu(az, el);
                PppObservation o{};
                o.satellite = s.id;
                o.system    = systemOf(s.id);
                o.time      = GnssTime{kWeek, kTow0 + 30.0 * e};
                o.elevation = el;
                o.azimuth   = az;
                o.mf_w      = 1.0 / std::sin(el * Constants::PI / 180.0);
                o.los       = R * u;
                o.sat_pos   = Eigen::Vector3d::Zero();
                o.rx_pos_linearization = Eigen::Vector3d::Zero();
                const auto sit = step.find(s.id);
                const auto cit = cycles.find({i, s.id});
                const double v = 0.05 * k + w[(3 * e + k + 5 * i) % 8] + (sit == step.end() ? 0.0 : sit->second)
                                 - u.dot(at[static_cast<std::size_t>(i)]);
                ++k;
                for (const std::string& sig : signals(s.id)) {
                    o.modeled[sig]  = 0.0;
                    o.observed[sig] = v + (sig == "L1C" && cit != cycles.end()
                                               ? cit->second * Constants::GPS_L1_WAVELENGTH : 0.0);
                }
                out.push_back(std::move(o));
            }
        return out;
    }

    /// One epoch: @p move the stations further, slip @p slips, step the satellites by @p steps, then run the stages.
    void epoch(const Moves& move = {}, const Cycles& slips = {}, const std::map<std::string, double>& steps = {}) {
        for (const auto& [i, d] : move) at[static_cast<std::size_t>(i)] += d;
        for (const auto& [arc, n] : slips) cycles[arc] += n;
        for (const auto& [sat, m] : steps) step[sat] += m;
        NetworkEpoch& ep = fx->newEpoch(GnssTime{kWeek, kTow0 + 30.0 * e});
        now_s = TimeUtils::continuousGpsSeconds(ep.se.time);
        ep.clock = EpochClock{30.0, now_s, true};
        ++fx->ctx().counters.n_loop_epochs;
        std::vector<NetStation>& stations = fx->setup().stations;
        PassABuffers pa(stations.size());
        for (int i = 0; i < n_stations; ++i) {
            const std::size_t ui = static_cast<std::size_t>(i);
            for (std::size_t a = 0; a < 3; ++a) {
                LocalCarry lc;
                lc.value_abs   = 0.001;
                lc.var         = 1e-6;
                lc.last_seen_s = now_s - 30.0;
                pos(i).enu[a]  = lc;
            }
            modeled[ui] = observe(i);
            pa.sta_if_resets[ui] = stations[ui].if_slip->detect(modeled[ui]);
        }
        gate_keys = pa.sta_if_resets[kMoved];
        slipped.clear();
        const PassAView v{ep.se, fx->ctx(), fx->traces(), cfg, log, 30.0, now_s, /*carry_warm=*/false, stations, modeled,
                          present, shared, slipped, qc, events.slip, n_stations, false, 1, true, /*carry_invariant=*/true,
                          false, false, fx->ctx().entities.arcs, fr, nullptr, /*i_lo=*/0, pa, false, drops};
        // The scan's own order (Application::networkPassASlipScan_).
        moves = passAStationMoveReadStage(v);
        const SatelliteStepEpoch sat_steps = passASatelliteStepStage(v, moves.displaced);
        const SlipQcConfig& sq = cfg.getNetworkConfig().slip_qc;
        const SatelliteStepEpoch* test_steps =
            sq.if_phase_td_sat_centre == SlipQcConfig::IfTdCentre::Satellite ? &sat_steps : nullptr;
        passAStationMoveSettleStage(v, test_steps, moves);
        const StationMoveEpoch* taken = moves.armed ? &moves : nullptr;
        CommonBandEpoch common_band;
        passACommonBandVerdict(v, common_band, test_steps, taken);
        IfTdSatCentreSink sink{sq.if_phase_td_sat_centre_min_stations, qc.counters, nullptr, test_steps};
        std::map<net::ArcTuple, RelevelPend> pend;
        passAIfTdStage(v, nullptr, pend, nullptr, nullptr, test_steps ? &sink : nullptr, taken);
        ++e;
    }

    /// The first epoch after an hour without one: the slip detectors start anew, as networkStopReturn leaves them, and the
    /// stage reads the moves from the copies.  @ref over_stop has the same readings, with and without the stop's rule.
    void stop(const Moves& move = {}, const Cycles& slips = {}) {
        for (const auto& [i, d] : move) at[static_cast<std::size_t>(i)] += d;
        for (const auto& [arc, n] : slips) cycles[arc] += n;
        e += 120;
        NetworkEpoch& ep = fx->newEpoch(GnssTime{kWeek, kTow0 + 30.0 * e});
        now_s = TimeUtils::continuousGpsSeconds(ep.se.time);
        ep.clock = EpochClock{3630.0, now_s, true};
        ++fx->ctx().counters.n_loop_epochs;
        std::vector<NetStation>& stations = fx->setup().stations;
        PassABuffers pa(stations.size());
        std::map<int, std::shared_ptr<IfPhaseSlipDetector>>& before = fx->ctx().carry.stop_return.detectors_before;
        std::vector<std::unique_ptr<IfPhaseSlipDetector>> own(stations.size());
        for (int i = 0; i < n_stations; ++i) {
            const std::size_t ui = static_cast<std::size_t>(i);
            modeled[ui]  = observe(i);
            before[i]    = std::make_shared<IfPhaseSlipDetector>(*stations[ui].if_slip);
            own[ui]      = std::make_unique<IfPhaseSlipDetector>(cfg, log_manager);
            stations[ui].if_slip->detect(modeled[ui]);   // for the two readings below
        }
        for (const bool over : {false, true})
            over_stop[over] = stationMoveReadings(stations, present, modeled, /*i_lo=*/0, n_stations, cfg, /*steps=*/nullptr,
                                                  stationMoveLevel(1e-5 * 86400.0 / 30.0, 30.0, 1), over);
        for (std::size_t i = 0; i < stations.size(); ++i) stations[i].if_slip = std::move(own[i]);
        slipped.clear();
        const PassAView v{ep.se, fx->ctx(), fx->traces(), cfg, log, 3630.0, now_s, /*carry_warm=*/false, stations, modeled,
                          present, shared, slipped, qc, events.slip, n_stations, false, 1, true, /*carry_invariant=*/true,
                          false, false, fx->ctx().entities.arcs, fr, nullptr, /*i_lo=*/0, pa, false, drops};
        passAStopMoveStage(v);
        ++e;
    }
    std::map<bool, StationMoveReadings> over_stop;   ///< The last stop's readings, by whether the stop's rule was on.

    /// The satellites whose arcs the slip test restarted at station @p i.
    SatSet restarted(int i) const {
        SatSet out;
        for (const auto& [s, arc] : slipped)
            if (s == i) out.insert(arc.substr(0, 3));
        return out;
    }
    /// The event rows that hold every one of @p words.
    int rows(const std::vector<std::string>& words) {
        fx->traces().events_trace.flush();
        std::ifstream f(fx->traces().events_trace_path);
        std::string line;
        int n = 0;
        while (std::getline(f, line))
            n += std::all_of(words.begin(), words.end(),
                             [&](const std::string& w) { return line.find(w) != std::string::npos; });
        return n;
    }
};

}  // namespace station_move
}  // namespace gnss_test
