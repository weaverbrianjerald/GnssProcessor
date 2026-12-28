/**
 * @file ApplicationVirtualStation.cpp
 * @brief The virtual reference station (@c network.closed_loop.virtual_station): the observations of a base
 *        station at a chosen place, written as RINEX from a finished run of the network.
 *
 * An RTK rover cannot read the network's corrections.  It reads a base station near it.  This driver is the consumer
 * replay (ApplicationConsumerReplay.cpp) with another end: the same product file, the same contract checks, the same
 * user engine at the place of @c network.closed_loop.station.  But the filter does not run.  At every epoch of the
 * network the engine predicts what a receiver without errors would observe there
 * (@c RealTimeEngine::predictObservations), the publication rule decides what is written
 * (realtime/VirtualStationRules.hpp), and the RINEX writer writes it.
 *
 * The place needs no observation file: the station entry gives the position and the null antenna.  The file covers
 * every epoch of the product file; the run's start offset and length are not read.
 */

#include "app/Application.hpp"

#include "app/ClosedLoopUser.hpp"
#include "common/PppUtils.hpp"
#include "math/TimeUtils.hpp"
#include "products/NetworkProductIO.hpp"
#include "realtime/NetworkIonoFile.hpp"
#include "realtime/VirtualObservation.hpp"
#include "realtime/VirtualStationRules.hpp"
#include "sim/RinexObsWriter.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// A constellation's pair as the network fixes it: the two bands' tracking codes, first band first.
struct WrittenPair {
    char system;
    std::array<const char*, 2> band;
};
constexpr std::array<WrittenPair, 2> kWrittenPairs{ { { 'G', { "1C", "2W" } }, { 'E', { "1C", "5Q" } } } };

/// The first guess of a code (m): a satellite in medium orbit at middle elevation (the emission time iterates from it).
constexpr double kRoughCodeM = 2.3e7;

const WrittenPair* pairOf(const std::string& sat) {
    for (const WrittenPair& p : kWrittenPairs)
        if (!sat.empty() && sat[0] == p.system) return &p;
    return nullptr;
}

/// What to ask the engine for at a network epoch: every satellite of the record with both phase biases of its pair.
std::vector<RinexObservation> wantedOf(const NetworkSolutionEpoch& epoch) {
    std::vector<RinexObservation> out;
    for (const NetworkSatSolution& s : epoch.sats) {
        const WrittenPair* pair = pairOf(s.sat);
        if (pair == nullptr || !s.has_clock) continue;
        RinexObservation obs;
        obs.satellite = s.sat;
        obs.system = systemOfSat(s.sat);
        obs.time = epoch.epoch_time;
        bool both = true;
        for (const char* code : pair->band) {
            both = both && s.phase_bias.count("L" + std::string(code)) != 0;
            obs.measurements["C" + std::string(code)] = kRoughCodeM;
            obs.measurements["L" + std::string(code)] = 1.0;   // present; its value is not read
        }
        if (both) out.push_back(std::move(obs));
    }
    return out;
}

/// The remarks of the file's header; a RINEX comment has 60 columns.
constexpr std::string_view kRemarkOrigin = "COMPUTED FROM A NETWORK'S CORRECTIONS, NOT OBSERVED";
constexpr std::string_view kRemarkScreenOn = "NETWORK'S LINK IONOSPHERE SCREEN: ON";
constexpr std::string_view kRemarkScreenOff = "NETWORK'S LINK IONOSPHERE SCREEN: OFF (ERRORS OF 0.5 M)";
constexpr std::string_view kRemarkScreenUnknown = "NETWORK'S LINK IONOSPHERE SCREEN: NOT KNOWN";
static_assert(kRemarkOrigin.size() <= 60 && kRemarkScreenOn.size() <= 60 && kRemarkScreenOff.size() <= 60
              && kRemarkScreenUnknown.size() <= 60);

/// What the file is, and whether its network looked for wrong ionospheres.
std::vector<std::string> remarksOf(const std::string& network_logs) {
    const std::optional<bool> screened = networkRanLinkIonoScreen(network_logs);
    const std::string_view screen = !screened ? kRemarkScreenUnknown : *screened ? kRemarkScreenOn : kRemarkScreenOff;
    return { std::string(kRemarkOrigin), std::string(screen) };
}

/// Whether the prediction gives code and phase on both bands of the pair.
bool complete(const PredictedSatellite& p, const WrittenPair& pair) {
    for (const char* code : pair.band)
        if (p.value_m.count("C" + std::string(code)) == 0 || p.correction_m.count("L" + std::string(code)) == 0)
            return false;
    return p.has_ionosphere;
}

}  // namespace

int Application::runVirtualStation(const std::vector<NetworkProductRecord>& records, ClosedLoopUserWire& wire) {
    auto log = log_manager_.getLogger("main_log");
    const ClosedLoopConfig& cl = config_.getNetworkConfig().closed_loop;
    const VirtualStationConfig& vs = *cl.virtual_station;
    if (!cl.iono_file || !cl.zwd_prior) {
        log->error("Virtual station: it takes the ionosphere and the wet delay of the network, so network.closed_loop."
                   "iono_file and network.closed_loop.zwd_prior must be on.");
        return 1;
    }
    const std::unique_ptr<ClosedLoopUser> user =
        closedLoopUserOpen(config_, wire, log_dir_, log_manager_, "Virtual station", "end of the virtual station");
    if (!user) return 1;

    const PppUtils utils(log_manager_);
    std::array<std::array<double, 2>, kWrittenPairs.size()> wavelength{};
    std::array<std::array<double, 2>, kWrittenPairs.size()> iono_factor{};   // the band's delay per metre on L1
    const double f_ref = utils.getFrequency("L1C", System::GPS, "G01");
    sim::ObsHeaderSpec header;
    for (std::size_t i = 0; i < kWrittenPairs.size(); ++i) {
        const System sys = systemFromLetter(kWrittenPairs[i].system);
        std::vector<std::string> codes;
        for (std::size_t b = 0; b < 2; ++b) {
            const std::string code = kWrittenPairs[i].band[b], phase = "L" + code;
            const double f = utils.getFrequency(phase, sys, "");
            wavelength[i][b] = utils.getWavelength(sys, phase);
            iono_factor[i][b] = (f_ref / f) * (f_ref / f);
            codes.push_back("C" + code);
            codes.push_back(phase);
        }
        header.obs_types.emplace_back(kWrittenPairs[i].system, codes);
    }
    header.pgm = "gnss_processor VRS";
    header.run_by = "network virtual sta";
    header.comments = remarksOf(cl.iono_file_logs);
    header.marker_name = cl.station.name;
    header.marker_number = cl.station.name;
    header.marker_type = "GEODETIC";
    header.observer = "none";
    header.agency = "computed, not observed";
    header.rec_type = "VIRTUAL";
    header.ant_type = fmt::format("{:<16}{}", "ADVNULLANTENNA", "NONE");
    header.approx_xyz = cl.station.position_ecef;
    header.time_of_first_obs = records.front().epoch.epoch_time;
    header.interval_s = records.size() > 1 ? TimeUtils::continuousGpsSeconds(records[1].epoch.epoch_time)
                                                 - TimeUtils::continuousGpsSeconds(records[0].epoch.epoch_time)
                                           : 30.0;
    sim::RinexObsWriter writer;
    std::string error;
    if (!writer.open(vs.output, header, &error)) {
        log->error("Virtual station: '{}' cannot be written: {}", vs.output, error);
        return 1;
    }
    log->info("Virtual station '{}' at ({:.4f}, {:.4f}, {:.4f}) m: written to '{}'.  A satellite is written {:.0f} s "
              "after both its phases are integers, with a leverage of at most {:.2f}.", cl.station.name,
              cl.station.position_ecef[0], cl.station.position_ecef[1], cl.station.position_ecef[2], vs.output,
              vs.wait_s, vs.max_leverage);

    VirtualStationRule rule;
    rule.wait_s = vs.wait_s;
    rule.max_leverage = vs.max_leverage;
    rule.max_gap_s = 2.0 * header.interval_s;
    VirtualStationPublisher publisher(rule);
    VirtualIonosphereLevel level;
    long long epochs = 0;
    for (const NetworkProductRecord& rec : records) {
        const std::vector<PredictedSatellite> predicted =
            closedLoopUserPredict(*user, rec.epoch.epoch_time, wantedOf(rec.epoch));
        ++epochs;
        std::map<char, std::map<std::string, double>> ionosphere;
        for (const PredictedSatellite& p : predicted)
            if (p.has_ionosphere) ionosphere[p.sat[0]][p.sat] = p.ionosphere_m;
        std::map<char, double> shift;
        for (const auto& [system, values] : ionosphere) shift[system] = level.shift(system, values);

        std::vector<VirtualSatInput> inputs;
        std::map<std::string, const PredictedSatellite*> by_sat;
        for (const PredictedSatellite& p : predicted) {
            const WrittenPair* pair = pairOf(p.sat);
            if (pair == nullptr) continue;
            const std::size_t i = static_cast<std::size_t>(pair - kWrittenPairs.data());
            VirtualSatInput in;
            in.sat = p.sat;
            in.integer = p.integer;
            in.has_ionosphere = complete(p, *pair);
            in.leverage = p.leverage;
            for (std::size_t b = 0; b < 2 && in.has_ionosphere; ++b)
                in.correction_cyc[b] = (p.correction_m.at("L" + std::string(pair->band[b]))
                                        - iono_factor[i][b] * shift[p.sat[0]]) / wavelength[i][b];
            inputs.push_back(in);
            by_sat[p.sat] = &p;
        }
        const auto written = publisher.step(TimeUtils::continuousGpsSeconds(rec.epoch.epoch_time),
                                            static_cast<long long>(rec.epoch.generation_id), inputs);
        if (written.empty()) continue;   // no epoch is written without a satellite: old values are not carried on
        std::vector<sim::SatObs> rows;
        for (const auto& [sat, w] : written) {
            const PredictedSatellite& p = *by_sat.at(sat);
            const WrittenPair* pair = pairOf(sat);
            const std::size_t i = static_cast<std::size_t>(pair - kWrittenPairs.data());
            sim::SatObs row;
            row.sat_id = sat;
            for (std::size_t b = 0; b < 2; ++b) {
                const std::string code = pair->band[b], phase = "L" + code;
                const double raise = iono_factor[i][b] * shift[sat[0]];
                row.values["C" + code] = p.value_m.at("C" + code) + raise;
                row.values[phase] = (p.value_m.at(phase) - raise) / wavelength[i][b] - static_cast<double>(w.whole[b]);
                if (w.lost_lock) row.lli[phase] = 1;
            }
            rows.push_back(std::move(row));
        }
        writer.writeEpoch(rec.epoch.epoch_time, rows);
    }
    writer.close();
    closedLoopUserPredictEnd(*user);

    const VirtualStationCounters& c = publisher.counters();
    const auto refused = [&c](VirtualSatRefusal why) {
        const auto it = c.refused.find(why);
        return it == c.refused.end() ? 0LL : it->second;
    };
    log->info("Virtual station '{}': {} network epoch(s), {} written with {:.1f} satellites on average.  Not written "
              "(satellite-epochs): {} without both integers, {} young, {} without an ionosphere at the place, {} beyond "
              "the leverage.  Steps by whole cycles kept: {}; marked steps: {}; restarts of all satellites: {}.",
              cl.station.name, epochs, c.epochs,
              c.epochs > 0 ? static_cast<double>(c.written) / static_cast<double>(c.epochs) : 0.0,
              refused(VirtualSatRefusal::NotInteger), refused(VirtualSatRefusal::Waiting),
              refused(VirtualSatRefusal::NoIonosphere), refused(VirtualSatRefusal::Outside), c.whole_steps,
              c.marked_steps, c.restarts);
    if (c.epochs == 0) {
        log->error("Virtual station '{}': no epoch was written.", cl.station.name);
        return 1;
    }
    return 0;
}

}  // namespace GnssProcessor
