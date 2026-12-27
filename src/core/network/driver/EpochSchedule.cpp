/**
 * @file EpochSchedule.cpp
 * @brief The network's file-source schedule at run time: the union's line, the edge events of
 *        each span without the clock datum station, the run-end lines
 *        (network/driver/EpochSchedule.hpp).
 */
#include "network/driver/EpochSchedule.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <optional>
#include <string>

namespace GnssProcessor {

namespace {

/// The time of day (hh:mm:ss, GPS time) of a time tag.
std::string timeOfDay(const GnssTime& t) {
    const long long s = static_cast<long long>(std::floor(t.tow + 0.5)) % 86400;
    return fmt::format("{:02d}:{:02d}:{:02d}", s / 3600, (s / 60) % 60, s % 60);
}

} // namespace

std::string networkEpochScheduleLine(const SyncScheduleReport& r, const std::string& datum, int floor) {
    return fmt::format(
        "Network: EPOCH SCHEDULE union (network.epoch_schedule): {} producer station(s) on a {:g} s grid, {} "
        "epoch(s) in the run: {} of the clock datum station {}, {} without it in {} span(s){}; {} grid epoch(s) under "
        "the floor of {} station(s); {} station epoch(s) off the grid; {}",
        r.key_stations, r.step_s, r.epochs, r.reference_epochs, datum, r.without_reference,
        r.spans_without_reference,
        r.longest_span_epochs > 0 ? fmt::format(" (the longest {} epoch(s) from {})", r.longest_span_epochs,
                                                timeOfDay(r.longest_span_start))
                                  : std::string(),
        r.under_floor, floor, r.off_grid, r.outsideText());
}

void networkEpochScheduleEdges(NetworkRun& run, const NetworkEpoch& ep) {
    const SyncedEpoch& se = ep.se;
    const NetworkConfig& nc = run.nc;
    EpochScheduleCounters& c = run.ctx.counters;   // written: the edge counters
    NetworkRunTraces& traces = run.traces;         // written: the events trace
    // ---- End of the bindings ----
    if (nc.epoch_schedule != NetworkEpochSchedule::Union || nc.streaming.enable) return;
    // Absent: no records of the datum station in the epoch (no entry, or an entry with none), the rule the
    // network's other readers of an epoch's stations apply.
    const auto dit = se.by_station.find(nc.clock_datum_station);
    const bool absent = dit == se.by_station.end() || dit->second.empty();
    if (absent) {
        ++c.sched_datum_absent_epochs;
        if (c.sched_datum_absent_streak++ == 0) {
            ++c.sched_datum_absent_spans;
            traces.emitEvent(se.time, "SCHEDULE", "datum_absent", "", nc.clock_datum_station, std::nullopt,
                             std::nullopt, "scheduled",
                             "the union schedule built this epoch without the clock datum station");
        }
        if (c.sched_datum_absent_streak > c.sched_datum_absent_longest)
            c.sched_datum_absent_longest = c.sched_datum_absent_streak;
    } else if (c.sched_datum_absent_streak > 0) {
        ++c.sched_datum_returned;
        traces.emitEvent(se.time, "SCHEDULE", "datum_returned", "", nc.clock_datum_station,
                         static_cast<double>(c.sched_datum_absent_streak), std::nullopt, "scheduled",
                         fmt::format("epochs_absent={}", c.sched_datum_absent_streak));
        c.sched_datum_absent_streak = 0;
    }
}

int networkEpochScheduleRunEnd(const NetworkRunEndView& v) {
    const NetworkConfig& nc = v.config.getNetworkConfig();
    const EpochScheduleCounters& c = v.ctx.counters;
    const NetworkSetupResult& setup = v.setup;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    if (nc.epoch_schedule != NetworkEpochSchedule::Union || nc.streaming.enable || !setup.sync) return 0;
    log->info("{}", networkEpochScheduleLine(setup.sync->scheduleReport(), nc.clock_datum_station,
                                             nc.epoch_schedule_min_stations));
    log->info("Network (epoch schedule): {} processed epoch(s) without the clock datum station {} in {} span(s) "
              "(the longest {} epoch(s)), {} return(s){}",
              c.sched_datum_absent_epochs, nc.clock_datum_station, c.sched_datum_absent_spans,
              c.sched_datum_absent_longest, c.sched_datum_returned,
              c.sched_datum_absent_streak > 0
                  ? fmt::format("; absent at the end of the run ({} epoch(s))", c.sched_datum_absent_streak)
                  : std::string());
    return 0;
}

} // namespace GnssProcessor
