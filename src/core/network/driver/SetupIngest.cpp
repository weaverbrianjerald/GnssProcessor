/**
 * @file SetupIngest.cpp
 * @brief @internal The setup stages of the observations: roster, sources, reader, sync, window, satellite health.
 *
 * Eight stages of kNetworkSetupStages (ApplicationNetworkSetup.cpp), in the order they run.  They leave the synced
 * epochs, cleared of the inactive constellations and, when asked, of the satellites the broadcast flags, and the
 * processing window.
 */

#include "network/driver/SetupStages.hpp"

#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/assembly/PhaseFamily.hpp"
#include "network/assembly/SignalRoster.hpp"   // signalRosterPhaseFamilies
#include "network/driver/EpochSchedule.hpp"    // networkEpochScheduleLine
#include "network/driver/SetupResult.hpp"
#include "network/solve/Sbasis.hpp"            // satHealthSeries
#include "products/ProductParser.hpp"
#include "products/RinexNavParser.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// The sync roster: the clock-datum station is the reference, the others are its rovers.
int networkSetupRoster(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();

    // --- Phase 2: multi-station RINEX ingestion + epoch alignment -----------
    // MultiRinexSync is driven by a BaselineConfig roster; adapt the network
    // stations into it with the clock-datum station as the "reference" so the
    // synced schedule walks its epochs (by_station includes the reference).
    // Under network.epoch_schedule union the schedule also takes the grid epochs
    // the reference lacks and the producer stations hold (set below, before the
    // sync; network/driver/EpochSchedule.hpp).
    auto& roster = setup.roster;
    roster.epoch_sync_tolerance_s = nc.epoch_sync_tolerance_s;
    bool pivot_found = false;
    for (const auto& s : nc.stations) {
        if (s.name == nc.clock_datum_station) {
            roster.reference = s;
            pivot_found = true;
        } else {
            roster.rovers.push_back(s);
        }
    }
    if (!pivot_found) {
        log->error("Network: clock_datum_station '{}' not in stations list",
                   nc.clock_datum_station);
        return 1;
    }
    return 0;
}

// Whether the built-in user runs (it joins the sync roster) and which a priori orbits and clocks the run takes.
int networkSetupUserAndApriori(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    BaselineConfig& roster = setup.roster;   // written

    // Closed-loop integer-recovery harness: a held-out consumer station joins the
    // sync roster only so that its observations are time-aligned with the network
    // schedule.  It is not one of the joint estimator's stations (networkSetupStations);
    // it consumes the producer's emitted SSR products instead.
    const ClosedLoopConfig& cl = nc.closed_loop;
    setup.closed_loop_on = cl.enable && !cl.station.name.empty();
    const bool closed_loop_on = setup.closed_loop_on;
    // The wait for a network epoch (network.closed_loop.epoch_wait_s) belongs to a user that reads a product file, so
    // the built-in user, which takes each epoch in the run itself, leaves it alone.  A reference file may still state
    // it: its replay and live users read it there.
    if (closed_loop_on && cl.epoch_wait_s > 0.0)
        log->info("Network: network.closed_loop.epoch_wait_s {:g} s is not read by the built-in user, which takes each "
                  "epoch in the run itself; a user that reads the product file waits for it", cl.epoch_wait_s);

    // A-priori orbit/clock source (network.apriori_source).  sp3 (default): the
    // precise SP3/CLK cache is the a-priori, byte-identical to the producer before
    // the knob existed.  sp3_brdc_clock: SP3 orbits with the broadcast clock
    // (networkSetupBroadcastClock).  brdc_rts: the a-priori is broadcast ephemeris
    // (LiveEphemerisStore), the self-sufficient real-time service mode.  Its flag is
    // threaded through Phase 3 (nav load and SP3-error lift), the producer-station
    // gate suppression (D1), the anchor-σ re-base (D6), the clock-IODE stamp and the
    // apriori_product_id.  Every use is guarded on it, so the sp3 path is textually unchanged.
    setup.brdc_rts =
        (config_.networkAprioriSource() == NetworkAprioriSource::BrdcRts);
    if (closed_loop_on) {
        roster.rovers.push_back(cl.station);
        log->info("Network: closed-loop consumer '{}' added to the sync roster "
                  "(held OUT of the joint solve)", cl.station.name);
    }
    return 0;
}

// The multi-station reader and its epoch schedule (network.epoch_schedule).
int networkSetupSync(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    LogManager& log_manager_ = env.log_manager;
    ProductParser* const product_parser_ = &env.product_parser;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    const ClosedLoopConfig& cl = env.config.getNetworkConfig().closed_loop;
    const BaselineConfig& roster = setup.roster;
    const bool closed_loop_on = setup.closed_loop_on;

    setup.sync = std::make_unique<MultiRinexSync>(config_, roster, log_manager_,
                                                  *product_parser_);
    MultiRinexSync& sync = *setup.sync;

    // The schedule (network.epoch_schedule): under the union the producer stations make
    // the epochs; the held-out consumer is matched at each epoch and makes none.
    if (nc.epoch_schedule == NetworkEpochSchedule::Union) {
        SyncSchedule schedule;
        schedule.union_of_stations = true;
        schedule.min_stations      = nc.epoch_schedule_min_stations;
        schedule.run_offset_s      = config_.networkStartOffsetHours() * 3600.0;   // the two for the report's counts
        schedule.run_length_s      = config_.getMaxDuration();
        if (closed_loop_on) schedule.not_keys.insert(cl.station.name);
        sync.setSchedule(std::move(schedule));
    }
    return 0;
}

// The code renames of the phase families, set on the producer stations' parsers before the load.
int networkSetupPhaseFamilyIntake(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    MultiRinexSync& sync = *setup.sync;

    // The network's phase-family intake (network.phase_families): at every producer station a
    // family member's phase, Doppler and signal-strength codes are read under the family identity's, so the estimator
    // sees one family per band (one satellite phase bias, one chain group, one ring-fix family).  The member's code
    // keeps its name (its own code bias) unless network.phase_family_codes renames it as well, the slip layer pairs the
    // phase with the receiver's own code, and the held-out consumer is read as recorded.  No table: nothing is renamed.
    {
        const PhaseFamilyTable families = signalRosterPhaseFamilies(config_);
        // Not built for a stream: the streamed ingest does not pass the RINEX parse where the
        // intake reads a member's codes under the identity's names, so a streamed network run with the table is
        // refused (field-blocking for real time; inert in post-processing).
        if (!families.empty() && nc.streaming.enable)
            throw std::runtime_error("network.phase_families is post-processing only in this build: the streamed "
                                     "network ingest (network.streaming) does not pass the RINEX parse where a member's "
                                     "codes are read under the identity's names (card NRF section 112.3).");
        if (!families.empty()) {
            std::map<System, std::map<std::string, std::string>> renames;
            for (const PhaseFamilyRow& r : families) {
                for (const ObsType ty : {ObsType::Phase, ObsType::Doppler, ObsType::Snr})
                    renames[r.member.sys][r.member.obsCode(ty)] = r.identity.obsCode(ty);
                // The codes-shared form (network.phase_family_codes): the member's code too.
                if (nc.phase_family_codes)
                    renames[r.member.sys][r.member.obsCode(ObsType::Code)] = r.identity.obsCode(ObsType::Code);
            }
            std::size_t n_sta = 0;
            for (const auto& s : nc.stations) {
                if (setup.closed_loop_on && s.name == nc.closed_loop.station.name) continue;
                sync.setObsCodeRenames(s.name, renames);
                ++n_sta;
            }
            std::string what;
            for (const auto& [sys, m] : renames)
                for (const auto& [from, to] : m) what += fmt::format("{}{}>{}", what.empty() ? "" : " ", from, to);
            log->warn("Network: PHASE-FAMILY INTAKE (network.phase_families): {} producer station(s) read {} where their "
                      "files declare them (a file that also declares the identity's code keeps both); {}{}.", n_sta, what,
                      nc.phase_family_codes ? "CODES SHARED (network.phase_family_codes): one satellite code bias per "
                                              "band for both tracking kinds"
                                            : "codes keep their names",
                      setup.closed_loop_on ? fmt::format("; the held-out consumer {} is read as recorded",
                                                         nc.closed_loop.station.name)
                                           : std::string());
        }
    }
    return 0;
}

// The parse window, the parse and the epoch alignment.
int networkSetupLoadAndSync(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    MultiRinexSync& sync = *setup.sync;

    // Clip each station's parse to the processing window.  The epoch loop in
    // runNetwork processes at most processing.max_duration_s of data; without the
    // clip, load() would parse (and synchronize() would copy) the full 24 h of every
    // station even when only the first minutes are used, which dominates wall time
    // at ~50 full-day stations.  The 60 s margin covers per-station first-epoch
    // jitter; max_duration_s <= 0 keeps full-file parsing.
    //
    // The parse window is anchored at the file start, but network.start_offset_hours
    // makes the epoch loop skip that span first, and the max-duration cutoff counts
    // from the first epoch past the offset.  The window therefore covers
    // [0, start_offset + max_duration + margin]; clipping to max_duration alone would
    // cut off the offset span and leave no epochs to solve.
    if (config_.getMaxDuration() > 0.0) {
        const double start_offset_s = config_.networkStartOffsetHours() * 3600.0;
        const double span_s = start_offset_s + config_.getMaxDuration() + 60.0;
        sync.setParseWindowSeconds(span_s);
        if (start_offset_s > 0.0)
            log->info("Network: clipping RINEX parse to the first {:.0f} s of each station "
                      "(start_offset {:.0f} s + max_duration_s {:.0f} s + 60 s margin)",
                      span_s, start_offset_s, config_.getMaxDuration());
        else
            log->info("Network: clipping RINEX parse to the first {:.0f} s of each "
                      "station (max_duration_s {:.0f} s + 60 s margin)",
                      span_s, config_.getMaxDuration());
    }

    if (!sync.load()) {
        // Non-fatal: a station that failed to parse is excluded from the aligned
        // schedule (synchronize() skips it, and fails when it is the datum station
        // itself).  A large roster therefore proceeds when some stations'
        // observation files are missing or corrupt, which is expected when fetching
        // ~50 stations from a public archive.
        log->warn("Network: one or more station RINEX files failed to parse; "
                  "proceeding with the stations that loaded (the datum station "
                  "is required and is checked next).");
    }
    if (!sync.synchronize()) {
        log->error("Network: failed to synchronise epochs across stations");
        return 1;
    }
    if (sync.scheduleReport().union_of_stations)
        log->info("{}", networkEpochScheduleLine(sync.scheduleReport(), nc.clock_datum_station,
                                                 nc.epoch_schedule_min_stations));
    return 0;
}

// The one admission rule of the constellations: processing.active_systems.
int networkSetupAdmitSystems(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    MultiRinexSync& sync = *setup.sync;

    // The network's single admission point for constellations.  The parser keeps every
    // system and the model admits an observation by its signal priority list, while each
    // station's inter-system bias is allocated by processing.active_systems, so an
    // inactive system with a priority list would enter the rows with no bias column.  The
    // loader accepts that combination with a warning; removing the inactive systems here,
    // before any reader of the synced epochs runs, makes processing.active_systems the one
    // admission rule.
    {
        const std::map<std::string, std::size_t> removed =
            sync.retainSystems(config_.getActiveSystems());
        std::string active, what;
        std::size_t n_removed = 0;
        for (const std::string& sys : config_.getActiveSystems())
            active += (active.empty() ? "" : ", ") + sys;
        for (const auto& [sys, n] : removed) {
            what += fmt::format("{}{} {}", what.empty() ? "" : ", ", sys, n);
            n_removed += n;
        }
        log->info("Network: admission by processing.active_systems [{}] — {} "
                  "observation(s) of inactive systems removed from the synced epochs{}{}.",
                  active, n_removed, what.empty() ? "" : ": ", what);
    }
    return 0;
}

// The processing window, from the synced epochs.
int networkSetupWindow(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    MultiRinexSync& sync = *setup.sync;

    const auto& synced = sync.getSyncedEpochs();
    if (synced.empty()) {
        log->error("Network: zero synchronised epochs — check epoch_sync_tolerance_s "
                   "and whether the station files overlap in time");
        return 1;
    }
    log->info("Network: multi-station sync complete — {} synchronised epochs", synced.size());
    // The processing window [window_t0_s, window_t1_s), with the epoch loop's own bounds:
    // the start-offset skip (networkFastForward, EpochAdmission.cpp), then the max-duration cutoff
    // (without a cutoff the window ends 1 s after the last synced epoch).  The group-delay
    // latch takes the navigation records in force during the window, and the S contract
    // names the product files in force during it.
    setup.window_t0_s = TimeUtils::continuousGpsSeconds(synced.front().time)
                      + config_.networkStartOffsetHours() * 3600.0;
    setup.window_t1_s = config_.getMaxDuration() > 0.0
                      ? setup.window_t0_s + config_.getMaxDuration()
                      : TimeUtils::continuousGpsSeconds(synced.back().time) + 1.0;
    return 0;
}

// The broadcast satellite health and its door (network.sat_health).
int networkSetupSatHealth(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    MultiRinexSync& sync = *setup.sync;

    // Broadcast satellite health on the network path (network.sat_health).  The
    // series is built once from the navigation file, a record taking force at its clock
    // epoch as in the O3 latch.  "exclude": a satellite's observations leave the synced
    // epochs at which the broadcast flags it, here beside the constellation door, so every
    // reader downstream sees it absent there (a return is the satellite's re-admission, as
    // after an eclipse).  "pivot": the clock-pivot election reads the series
    // (network/solve/ClockDatum.cpp) and the observations stay.  The coverage election of the clock
    // pivot (network.pivot_election) skips an unhealthy satellite through the same series.
    if (config_.networkSatHealth() != 0 || config_.networkPivotElection() != 0) {
        const char* health_reader = config_.networkSatHealth() != 0 ? "network.sat_health"
                                                                    : "network.pivot_election";
        const std::filesystem::path nav_path = config_.getNavigationPath();
        if (nav_path.empty()) {
            log->error("Network: {} needs a broadcast navigation "
                       "file, but files.navigation_path is empty.  Set it, let PathResolver "
                       "auto-resolve a BRDC / _MN.rnx file covering the day, or set "
                       "{} to off.", health_reader, health_reader);
            return 1;
        }
        const std::vector<BroadcastEphemeris> nav = RinexNavParser::parse(nav_path.string());
        const auto& priorities = config_.getSignalPriorities();
        const auto gal = priorities.find(systemName(System::Galileo));
        int gal_mask = gal != priorities.end() ? NetworkSbasis::galileoHealthMask(gal->second) : 0;
        if (gal_mask == 0) gal_mask = 0x1FF;   // no Galileo band named: every signal's bits count
        setup.sat_health = NetworkSbasis::satHealthSeries(nav, gal_mask);
        if (setup.sat_health.sats.empty()) {
            log->error("Network: parsed 0 usable broadcast records from '{}', so "
                       "{} has no health to read.", nav_path.string(), health_reader);
            return 1;
        }
        // The satellites flagged at some time inside the window, with the flagged spans.
        const double t0 = setup.window_t0_s;
        const double t1 = setup.window_t1_s;
        std::set<std::string> flagged_sats;
        std::string flagged;
        int n_edges = 0;
        for (const auto& [sat, steps] : setup.sat_health.sats) {
            std::string spans;
            for (std::size_t i = 0; i < steps.size(); ++i) {
                if (i > 0 && steps[i].t_gps_s > t0 && steps[i].t_gps_s < t1) ++n_edges;
                if (!steps[i].unhealthy) continue;
                // The first step's status also holds before its time.
                const double a = i == 0 ? t0 : std::max(t0, steps[i].t_gps_s);
                const double b = i + 1 < steps.size() ? std::min(t1, steps[i + 1].t_gps_s) : t1;
                if (b <= a) continue;
                spans += (spans.empty() ? "" : ", ")
                       + ((a == t0 && b == t1)
                              ? std::string("the whole window")
                              : fmt::format("TOW {:.0f} to {:.0f}", std::fmod(a, 604800.0),
                                            std::fmod(b, 604800.0)));
            }
            if (spans.empty()) continue;
            flagged_sats.insert(sat);
            flagged += fmt::format("{}{} ({})", flagged.empty() ? "" : "; ", sat, spans);
        }
        log->info("Network: broadcast health from '{}' ({} record(s), {} unhealthy "
                  "under the band mask, Galileo mask 0x{:03X}): {} satellite(s) flagged inside "
                  "the window [TOW {:.1f}, TOW {:.1f}){}{}; {} status change(s) inside it.  "
                  "Mode '{}'.",
                  nav_path.filename().string(), setup.sat_health.records,
                  setup.sat_health.records_unhealthy, gal_mask, flagged_sats.size(),
                  std::fmod(t0, 604800.0), std::fmod(t1, 604800.0),
                  flagged.empty() ? "" : ": ", flagged, n_edges,
                  config_.networkSatHealth() == 0 ? "off (read by network.pivot_election)"
                  : config_.networkSatHealth() == 1 ? "pivot" : "exclude");
        const std::string& declared = config_.getNetworkConfig().clock_datum_satellite;
        if (!declared.empty() && flagged_sats.count(declared))
            log->warn("Network: the declared clock pivot {} "
                      "(network.clock_datum_satellite) is flagged unhealthy inside the window; "
                      "the declaration is kept.", declared);
        if (config_.networkSatHealth() == 2) {
            const std::size_t n_removed = sync.removeObservationsIf(
                [&](const GnssTime& t, const RinexObservation& o) {
                    const double ts = TimeUtils::continuousGpsSeconds(t);
                    if (!setup.sat_health.unhealthyAt(o.satellite, ts)) return false;
                    if (ts >= t0 && ts < t1) ++setup.sat_health_removed[o.satellite];
                    return true;
                });
            long long in_window = 0;
            std::string by_sat;
            for (const auto& [sat, k] : setup.sat_health_removed) {
                in_window += k;
                by_sat += fmt::format("{}{} {}", by_sat.empty() ? "" : ", ", sat, k);
            }
            log->info("Network: the health door removed {} observation(s) of flagged "
                      "satellites from the synced epochs, {} inside the window{}{}.",
                      n_removed, in_window, by_sat.empty() ? "" : ": ", by_sat);
        }
    }
    return 0;
}

}  // namespace GnssProcessor
