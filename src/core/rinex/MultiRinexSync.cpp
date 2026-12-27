/*!
 * \file MultiRinexSync.cpp
 * \brief Implementation of the multi-station RINEX loader and synchronizer.
 */

#include "rinex/MultiRinexSync.hpp"
#include "math/TimeUtils.hpp"
#include "common/PppUtils.hpp"   // system names for retainSystems
#include "config/NetworkConfigTypes.hpp"
#include <fmt/format.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <set>
#include <utility>
#include <vector>
#ifdef _OPENMP
#include <omp.h>       // omp_get_max_threads, for per-station RINEX parse parallelism
#endif
#include <Eigen/Core>  // Eigen::nbThreads / setNbThreads: pinned to 1 inside the parallel region

namespace GnssProcessor {

    // ===================================================================
    // Construction
    // ===================================================================

    MultiRinexSync::MultiRinexSync(const GnssConfig& base_config,
                                   const BaselineConfig& baseline_config,
                                   LogManager& log_manager,
                                   ProductParser& product_parser)
        : base_config_(base_config),
          baseline_config_(baseline_config),
          log_manager_(log_manager),
          product_parser_(product_parser) {

        auto addStation = [&](const StationConfig& sc) {
            // Emplace first, then initialise in-place so the RinexParser's
            // const-reference to StationData::config remains valid for the
            // lifetime of the map entry (std::map does not invalidate
            // addresses on subsequent inserts).
            auto [it, inserted] = stations_.emplace(sc.name, StationData{});
            if (!inserted) {
                log_manager_.getLogger("main_log")->warn(
                    "Duplicate station name '{}' in baseline config; ignoring second entry",
                    sc.name);
                return;
            }
            it->second.config = base_config_;
            it->second.config.setObservationPath(sc.rinex_path);
            it->second.parser = std::make_unique<RinexParser>(
                it->second.config, log_manager_, product_parser_);
        };

        addStation(baseline_config_.reference);
        for (const auto& rv : baseline_config_.rovers) {
            addStation(rv);
        }
    }

    void MultiRinexSync::setObsCodeRenames(const std::string& station,
                                           std::map<System, std::map<std::string, std::string>> renames) {
        const auto it = stations_.find(station);
        if (it != stations_.end() && it->second.parser) it->second.parser->setObsCodeRenames(std::move(renames));
    }

    // ===================================================================
    // RINEX loading
    // ===================================================================

    bool MultiRinexSync::load() {
        auto log = log_manager_.getLogger("main_log");

        // ------------------------------------------------------------------
        // Gather stable per-station handles into an index-ordered vector.
        //
        // std::map is not random-access, so an OpenMP `parallel for` (which
        // needs an integer loop counter) cannot iterate it directly.  A
        // {name, StationData*} pair is taken per entry in map order.  Node
        // addresses are stable for the lifetime of stations_ (std::map never
        // relocates nodes), so each worker may mutate the StationData it is
        // handed without touching the map.  The index order is the map's key
        // order, which is the deterministic order the post-parse summary
        // preserves.
        // ------------------------------------------------------------------
        struct Item { const std::string* name; StationData* sd; };
        std::vector<Item> items;
        items.reserve(stations_.size());
        for (auto& [name, sd] : stations_) items.push_back(Item{ &name, &sd });
        const int n_sta_total = static_cast<int>(items.size());

        // ------------------------------------------------------------------
        // Parallel-on decision and worker-thread count.
        //
        // Mirrors the network producer's per-station gate
        // (ApplicationNetworkSetup.cpp), so ingestion and the solve follow one
        // parallelism rule: parallelize only when the operator enabled it, the
        // roster strictly exceeds the min-station threshold, and the hardware
        // offers more than one thread.  base_config_ already carries the
        // NetworkConfig knobs, so no extra plumbing is required.
        // ------------------------------------------------------------------
        const NetworkConfig& nc = base_config_.getNetworkConfig();

        int hw_max_threads = 1;
#ifdef _OPENMP
        hw_max_threads = omp_get_max_threads();
#endif
        const bool parallel_on = nc.parallel_stations
                                 && n_sta_total > nc.parallel_min_stations
                                 && hw_max_threads > 1;
        const int n_threads = parallel_on
            ? (nc.parallel_max_threads > 0
                   ? std::min(nc.parallel_max_threads, hw_max_threads)
                   : hw_max_threads)
            : 1;

#ifndef _OPENMP
        if (nc.parallel_stations && n_sta_total > nc.parallel_min_stations) {
            log->warn("Parallel RINEX ingestion requested ({} stations) but this "
                      "build has no OpenMP; loading serially.", n_sta_total);
        }
#endif
        if (parallel_on) {
            log->info("Parallel RINEX ingestion: {} stations across {} threads "
                      "(thread-count-invariant; results + logs ordered by station).",
                      n_sta_total, n_threads);
        }

        // ------------------------------------------------------------------
        // Logger prewarm: the one shared mutable state on the parse path.
        //
        // RinexParser fetches getLogger("rinex_parser") anew (uncached) on
        // every log line.  The first getLogger() call for a name creates the
        // logger and inserts it into the shared loggers_ map, while a fetch of
        // an existing logger is a lock-free find; a find racing that insert is
        // undefined behaviour (LogManager.cpp documents the prewarm contract).
        // Creating "rinex_parser" here, single-threaded, ensures that only the
        // lock-free path runs inside the region.  "main_log" is already warm
        // (fetched above); "product_parser", touched only in the parse-exception
        // catch, is created at ProductParser construction.
        // ------------------------------------------------------------------
        if (parallel_on) (void)log_manager_.getLogger("rinex_parser");

        // RINEX parsing does not use Eigen, so the pin is defensive: it keeps
        // any incidental Eigen call from spawning nested threads that
        // oversubscribe the station pool.  Guarded on parallel_on so the serial
        // path is byte-identical to the loader without parallelism.
        const int eigen_threads_saved = Eigen::nbThreads();
        if (parallel_on) Eigen::setNbThreads(1);

        // ------------------------------------------------------------------
        // Per-station result slots (indexed, never push_back).
        //
        // Each worker writes only its own slot i, capturing every value the
        // deterministic post-region summary needs, so the parallel body emits
        // no logs and touches no shared state.  `ok` is a plain bool in a POD
        // rather than an element of std::vector<bool>, whose packed bits would
        // race on adjacent writes.
        // ------------------------------------------------------------------
        struct Slot {
            bool        ok{ false };       ///< parse() succeeded.
            bool        threw{ false };    ///< An exception escaped parse() (caught per-iteration).
            std::string err;               ///< Exception message when threw.
            std::string obs_path;          ///< Observation path (for the "Loading..." line).
            std::size_t obs_count{ 0 };    ///< Observation count for the summary line.
            double      interval{ 0.0 };   ///< Header sampling interval (s) for the summary line.
            std::string marker;            ///< Header marker name for the summary line.
        };
        std::vector<Slot> slots(static_cast<std::size_t>(n_sta_total));

        // Wall-clock the parse region only (not product load or synchronize) so
        // the reported number isolates ingestion cost and is directly comparable
        // between parallel and serial runs; the gate that serializes the later
        // epoch loop does not affect this bracket.
        const auto t_parse_start = std::chrono::steady_clock::now();

        // ------------------------------------------------------------------
        // Parallel produce: pure per-station compute into the owned slot.
        //
        // Standard pragma form for this codebase: parallel for, with
        // schedule(dynamic) (station files vary widely in size), num_threads
        // bound to the cap, and if(parallel_on) so the same loop runs serially
        // below the gate without a separate branch.  Every exception is caught
        // here, because an exception escaping an OpenMP structured block is
        // undefined behaviour.
        // ------------------------------------------------------------------
#pragma omp parallel for schedule(dynamic) num_threads(n_threads) if(parallel_on)
        for (int i = 0; i < n_sta_total; ++i) {
            StationData* sd = items[static_cast<std::size_t>(i)].sd;
            Slot&        r  = slots[static_cast<std::size_t>(i)];
            r.obs_path = sd->config.getObservationPath().string();
            try {
                sd->parser->setMaxObservationSpanSeconds(parse_window_s_);
                if (sd->parser->parse()) {
                    sd->loaded = true;  // each worker mutates only its own StationData.
                    const auto& h = sd->parser->getHeader();
                    r.ok        = true;
                    r.obs_count = sd->parser->getObservations().size();
                    r.interval  = h.interval.value_or(0.0);
                    r.marker    = h.marker_name;
                }
            } catch (const std::exception& e) {
                r.threw = true;
                r.err   = e.what();
            } catch (...) {
                r.threw = true;
                r.err   = "unknown exception";
            }
        }

        if (parallel_on) Eigen::setNbThreads(eigen_threads_saved);

        const double parse_s =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - t_parse_start).count();
        log->info("RINEX ingestion: parsed {} stations in {:.3f} s ({}).",
                  n_sta_total, parse_s, parallel_on ? "parallel" : "serial");

        // ------------------------------------------------------------------
        // Serial drain: emit every log line in deterministic map order and
        // fold the aggregate result.  The log lines are those of the serial
        // loader, emitted after the region so their order does not depend on
        // the thread count.
        // ------------------------------------------------------------------
        bool ok = true;
        for (int i = 0; i < n_sta_total; ++i) {
            const std::string& name = *items[static_cast<std::size_t>(i)].name;
            const Slot&        r    = slots[static_cast<std::size_t>(i)];

            log->info("Loading RINEX for station '{}': {}", name, r.obs_path);

            if (r.threw) {
                // A worker caught an exception the serial path would have let
                // propagate; surface it as a parse failure rather than
                // re-throwing, keeping load()'s partial-roster contract.
                log->error("Failed to parse RINEX for station '{}': {}", name, r.err);
                ok = false;
                continue;
            }
            if (!r.ok) {
                log->error("Failed to parse RINEX for station '{}'", name);
                ok = false;
                continue;
            }
            log->info("  station '{}': {} observations, interval={}s, marker='{}'",
                      name, r.obs_count, r.interval, r.marker);
        }
        return ok;
    }

    // ===================================================================
    // Per-epoch grouping
    // ===================================================================

    MultiRinexSync::PerEpochObs
    MultiRinexSync::groupByEpoch(const std::vector<RinexObservation>& obs) {
        PerEpochObs out;
        if (obs.empty()) return out;

        GnssTime current = obs.front().time;
        std::vector<RinexObservation> bucket;

        auto sameEpoch = [](const GnssTime& a, const GnssTime& b) {
            // Observations at the same epoch share an identical RINEX time tag.
            // Allow 1 µs slack for floating-point round-trip.
            return a.week == b.week && std::abs(a.tow - b.tow) < 1e-6;
        };

        for (const auto& o : obs) {
            if (!sameEpoch(o.time, current)) {
                if (!bucket.empty()) out.emplace_back(current, std::move(bucket));
                bucket.clear();
                current = o.time;
            }
            bucket.push_back(o);
        }
        if (!bucket.empty()) out.emplace_back(current, std::move(bucket));
        return out;
    }

    // ===================================================================
    // Forward-only epoch matching
    // ===================================================================

    size_t MultiRinexSync::findEpochWithin(const PerEpochObs& rover_epochs,
                                           size_t start_hint,
                                           const GnssTime& t,
                                           double tol_s) {
        const double t_sec = TimeUtils::continuousGpsSeconds(t);
        for (size_t i = start_hint; i < rover_epochs.size(); ++i) {
            const double d = TimeUtils::continuousGpsSeconds(rover_epochs[i].first) - t_sec;
            if (std::abs(d) <= tol_s) return i;
            if (d > tol_s) break;   // rover has moved past reference; no match at this t.
        }
        return rover_epochs.size();
    }

    // ===================================================================
    // Synchronization
    // ===================================================================

    bool MultiRinexSync::synchronize() {
        auto log = log_manager_.getLogger("main_log");

        // Group each station's observations by epoch time.
        std::map<std::string, PerEpochObs> per_station;
        for (const auto& [name, sd] : stations_) {
            if (!sd.loaded) {
                // A failed station is skipped, not fatal: a large roster should
                // still align on the stations that did load.  The reference is
                // checked explicitly below: its absence from per_station is fatal,
                // because the schedule is built from its epochs.
                log->warn("MultiRinexSync::synchronize(): station '{}' not loaded; "
                          "excluding it from the aligned schedule", name);
                continue;
            }
            per_station.emplace(name, groupByEpoch(sd.parser->getObservations()));
        }

        const auto& ref_name = baseline_config_.reference.name;
        auto ref_it = per_station.find(ref_name);
        if (ref_it == per_station.end() || ref_it->second.empty()) {
            log->error("MultiRinexSync::synchronize(): reference station '{}' has no observations",
                       ref_name);
            return false;
        }
        schedule_report_ = SyncScheduleReport{};
        if (schedule_.union_of_stations)
            return synchronizeUnion(per_station, ref_name, baseline_config_.epoch_sync_tolerance_s);
        // Each epoch's observations are moved into the schedule, not copied: per_station is local to this
        // call, every reference epoch is read once, and a rover epoch is taken at most once (its cursor moves
        // past a matched index, and the search reads only the epoch times behind it).
        auto& ref_epochs = ref_it->second;

        const double tol = baseline_config_.epoch_sync_tolerance_s;

        // One forward cursor per rover station.
        std::map<std::string, size_t> cursors;
        for (const auto& [name, _] : per_station) cursors[name] = 0;

        synced_.clear();
        synced_.reserve(ref_epochs.size());

        std::map<std::string, size_t> rover_hits;
        std::map<std::string, size_t> rover_misses;
        for (const auto& [name, _] : per_station) {
            if (name != ref_name) { rover_hits[name] = 0; rover_misses[name] = 0; }
        }

        for (auto& [t, ref_obs] : ref_epochs) {
            SyncedEpoch se;
            se.time = t;
            se.by_station[ref_name] = std::move(ref_obs);

            for (auto& [name, epochs] : per_station) {
                if (name == ref_name) continue;
                size_t& cur = cursors[name];
                // Advance past rover epochs that are earlier than (t - tol)
                // so the search starts at a meaningful position.
                const double t_lo = TimeUtils::continuousGpsSeconds(t) - tol;
                while (cur < epochs.size()
                       && TimeUtils::continuousGpsSeconds(epochs[cur].first) < t_lo) {
                    ++cur;
                }
                const size_t idx = findEpochWithin(epochs, cur, t, tol);
                if (idx < epochs.size()) {
                    se.by_station[name] = std::move(epochs[idx].second);
                    cur = idx + 1;
                    ++rover_hits[name];
                } else {
                    ++rover_misses[name];
                }
            }
            synced_.push_back(std::move(se));
        }

        log->info("MultiRinexSync: aligned {} epochs against reference '{}'",
                  synced_.size(), ref_name);
        for (const auto& [name, hits] : rover_hits) {
            const size_t misses = rover_misses[name];
            const double pct = ref_epochs.empty() ? 0.0 : 100.0 * hits / ref_epochs.size();
            log->info("  rover '{}': {}/{} matched ({:.1f}%), {} missing",
                      name, hits, ref_epochs.size(), pct, misses);
        }
        return true;
    }

    // ===================================================================
    // The union schedule
    // ===================================================================

    void MultiRinexSync::matchStations(std::map<std::string, PerEpochObs>& per_station,
                                       std::map<std::string, size_t>& cursors,
                                       const std::string& skip, const GnssTime& t, double tol_s,
                                       SyncedEpoch& se,
                                       std::map<std::string, size_t>& hits,
                                       std::map<std::string, size_t>& misses) {
        // The matching of the reference schedule's loop in synchronize(), for one epoch: each station's cursor
        // moves past the epochs earlier than t - tol, the first epoch within the tolerance is taken, and a taken
        // epoch is never read again.
        const double t_lo = TimeUtils::continuousGpsSeconds(t) - tol_s;
        for (auto& [name, epochs] : per_station) {
            if (name == skip) continue;
            size_t& cur = cursors[name];
            while (cur < epochs.size() && TimeUtils::continuousGpsSeconds(epochs[cur].first) < t_lo) ++cur;
            const size_t idx = findEpochWithin(epochs, cur, t, tol_s);
            if (idx < epochs.size()) {
                se.by_station[name] = std::move(epochs[idx].second);
                cur = idx + 1;
                ++hits[name];
            } else {
                ++misses[name];
            }
        }
    }

    std::string SyncScheduleReport::outsideText() const {
        if (outside.empty()) return "no station read outside the run";
        std::string text;
        for (const auto& [name, n] : outside)
            text += fmt::format("{}{} {} epoch(s)", text.empty() ? "read outside the run: " : ", ", name, n);
        return text;
    }

    bool MultiRinexSync::synchronizeUnion(std::map<std::string, PerEpochObs>& per_station,
                                          const std::string& ref_name, double tol) {
        auto log = log_manager_.getLogger("main_log");
        SyncScheduleReport rep;
        rep.union_of_stations = true;

        // The key stations, and the grid step: each key station's most common epoch spacing (on the millisecond
        // grid), then the most common among the stations; std::map walks ascending, so a tie keeps the smaller.
        std::vector<std::string> keys;
        std::map<long long, std::size_t> votes;
        for (const auto& [name, epochs] : per_station) {
            if (schedule_.not_keys.count(name)) continue;
            keys.push_back(name);
            std::map<long long, std::size_t> spacing;
            for (std::size_t i = 1; i < epochs.size(); ++i) {
                const long long d = TimeUtils::elapsedMs(TimeUtils::continuousGpsSeconds(epochs[i].first),
                                                         TimeUtils::continuousGpsSeconds(epochs[i - 1].first));
                if (d > 0) ++spacing[d];
            }
            long long mode = 0;
            std::size_t most = 0;
            for (const auto& [d, n] : spacing)
                if (n > most) { most = n; mode = d; }
            if (mode > 0) ++votes[mode];
        }
        rep.key_stations = keys.size();
        long long step_ms = 0;
        std::size_t most = 0;
        for (const auto& [d, n] : votes)
            if (n > most) { most = n; step_ms = d; }
        if (step_ms <= 0) {
            log->error("MultiRinexSync: union schedule: the {} key station(s) give no epoch spacing", keys.size());
            return false;
        }
        const double step = 1.0e-3 * static_cast<double>(step_ms);
        if (step <= 2.0 * tol) {
            log->error("MultiRinexSync: union schedule: the grid step {:.3f} s is not above twice the sync tolerance "
                       "{:.3f} s, so the grid would not separate the epochs", step, tol);
            return false;
        }
        rep.step_s = step;

        // The grid epoch of a time, and whether the time lies within the tolerance of it.
        auto onGrid = [step, tol](const GnssTime& t, long long& k) {
            const double s = TimeUtils::continuousGpsSeconds(t);
            k = std::llround(s / step);
            return std::abs(s - static_cast<double>(k) * step) <= tol;
        };

        // The grid epochs the reference station holds (each of its epochs is scheduled whether on the grid or not).
        PerEpochObs& ref_epochs = per_station.at(ref_name);
        std::set<long long> ref_keys;
        for (const auto& [t, obs] : ref_epochs) {
            long long k = 0;
            if (onGrid(t, k)) ref_keys.insert(k);
        }

        // The grid epochs the other key stations hold, each station counted once per grid epoch, with the tag of
        // the first holder in name order; their epochs off the grid make none.
        struct Held { int stations = 0; GnssTime tag{}; };
        std::map<long long, Held> held;
        std::vector<double> off_grid_s;      // the times of those epochs (continuous GPS seconds), for the report
        for (const std::string& name : keys) {
            if (name == ref_name) continue;
            bool have_last = false;
            long long last = 0;
            for (const auto& [t, obs] : per_station.at(name)) {
                long long k = 0;
                if (!onGrid(t, k)) { off_grid_s.push_back(TimeUtils::continuousGpsSeconds(t)); continue; }
                if (have_last && k == last) continue;   // a second epoch of the station at one grid epoch
                have_last = true;
                last = k;
                Held& h = held[k];
                if (h.stations++ == 0) h.tag = t;
            }
        }

        // The added epochs: the grid epochs the reference station does not hold that the floor's key stations do.
        struct Added { double s; GnssTime tag; };
        std::vector<Added> added;
        std::vector<double> under_floor_s;   // the times of the epochs the floor leaves out, for the report
        for (const auto& [k, h] : held) {
            if (ref_keys.count(k)) continue;
            const double s = TimeUtils::continuousGpsSeconds(h.tag);
            if (h.stations < schedule_.min_stations) { under_floor_s.push_back(s); continue; }
            added.push_back({s, h.tag});
        }

        // The schedule: the reference station's epochs in their order, each added epoch placed before the first
        // reference epoch later than it, so that with nothing added it is the reference schedule.
        constexpr std::size_t kAdded = std::numeric_limits<std::size_t>::max();
        struct Entry { GnssTime t; std::size_t ref_index; };
        std::vector<Entry> entries;
        entries.reserve(ref_epochs.size() + added.size());
        std::size_t a = 0;
        for (std::size_t i = 0; i < ref_epochs.size(); ++i) {
            const double s = TimeUtils::continuousGpsSeconds(ref_epochs[i].first);
            while (a < added.size() && added[a].s < s) entries.push_back({added[a++].tag, kAdded});
            entries.push_back({ref_epochs[i].first, i});
        }
        while (a < added.size()) entries.push_back({added[a++].tag, kAdded});

        // The run's part of the schedule, by the epoch loop's own rules: it begins at the first epoch that has
        // reached the start offset from the schedule's first, and ends its length after that epoch.  The end is the
        // loop's comparison, on the same doubles, so the count is the loop's also for an epoch at the very end.
        const double first_s = TimeUtils::continuousGpsSeconds(entries.front().t);
        double run_first_s = first_s;
        for (const Entry& e : entries) {
            run_first_s = TimeUtils::continuousGpsSeconds(e.t);
            if (TimeUtils::offsetReached(run_first_s, first_s, schedule_.run_offset_s)) break;
        }
        auto inRun = [&](double s) {
            return TimeUtils::offsetReached(s, first_s, schedule_.run_offset_s)
                && (schedule_.run_length_s <= 0.0 || s - run_first_s < schedule_.run_length_s);
        };
        for (const double s : off_grid_s)    if (inRun(s)) ++rep.off_grid;
        for (const double s : under_floor_s) if (inRun(s)) ++rep.under_floor;

        // The key stations read outside the time a file that begins with the schedule covers.
        for (const std::string& name : keys) {
            std::size_t n = 0;
            for (const auto& [t, obs] : per_station.at(name)) {
                const double s = TimeUtils::continuousGpsSeconds(t);
                if (s < first_s - tol || (parse_window_s_ > 0.0 && s > first_s + parse_window_s_ + tol)) ++n;
            }
            if (n > 0) rep.outside.emplace_back(name, n);
        }

        std::map<std::string, size_t> cursors, hits, misses;
        for (const auto& [name, _] : per_station) {
            cursors[name] = 0;
            if (name != ref_name) { hits[name] = 0; misses[name] = 0; }
        }
        synced_.clear();
        synced_.reserve(entries.size());
        std::size_t span = 0;
        GnssTime span_start{};
        for (const Entry& e : entries) {
            SyncedEpoch se;
            se.time = e.t;
            const bool in_run = inRun(TimeUtils::continuousGpsSeconds(e.t));
            if (in_run) ++rep.epochs;
            if (e.ref_index != kAdded) {
                se.by_station[ref_name] = std::move(ref_epochs[e.ref_index].second);
                if (in_run) ++rep.reference_epochs;
                span = 0;
            } else if (in_run) {
                ++rep.without_reference;
                if (span++ == 0) {
                    ++rep.spans_without_reference;
                    span_start = e.t;
                }
                if (span > rep.longest_span_epochs) {
                    rep.longest_span_epochs = span;
                    rep.longest_span_start  = span_start;
                }
            }
            matchStations(per_station, cursors, ref_name, se.time, tol, se, hits, misses);
            synced_.push_back(std::move(se));
        }
        schedule_report_ = rep;

        // The lines of the reference schedule first, in its words (with nothing added they are its lines to the
        // byte), then the union's own line.
        log->info("MultiRinexSync: aligned {} epochs against reference '{}'", synced_.size(), ref_name);
        for (const auto& [name, n_hits] : hits) {
            const size_t n_miss = misses[name];
            const double pct = synced_.empty() ? 0.0 : 100.0 * n_hits / synced_.size();
            log->info("  rover '{}': {}/{} matched ({:.1f}%), {} missing", name, n_hits, synced_.size(), pct, n_miss);
        }
        log->info("MultiRinexSync: union schedule of {} key station(s) on a {:.3f} s grid: {} epochs in the run, {} of "
                  "the reference '{}', {} without it in {} span(s) (the longest {} epoch(s)), {} under the floor of {} "
                  "station(s), {} station epoch(s) off the grid; {}",
                  rep.key_stations, rep.step_s, rep.epochs, rep.reference_epochs, ref_name, rep.without_reference,
                  rep.spans_without_reference, rep.longest_span_epochs, rep.under_floor, schedule_.min_stations,
                  rep.off_grid, rep.outsideText());
        return true;
    }

    // ===================================================================
    // Header access
    // ===================================================================

    const RinexHeader& MultiRinexSync::headerOf(const std::string& station) const {
        static const RinexHeader empty;
        auto it = stations_.find(station);
        if (it == stations_.end() || !it->second.parser) return empty;
        return it->second.parser->getHeader();
    }

    const RinexParser* MultiRinexSync::parserOf(const std::string& station) const {
        auto it = stations_.find(station);
        if (it == stations_.end() || !it->second.loaded) return nullptr;
        return it->second.parser.get();
    }

    std::map<std::string, std::size_t> MultiRinexSync::retainSystems(
            std::vector<SyncedEpoch>& epochs, const std::vector<std::string>& active) {
        std::map<std::string, std::size_t> removed;
        const std::set<std::string> keep(active.begin(), active.end());
        for (auto& se : epochs) {
            for (auto& [station, obs] : se.by_station) {
                (void)station;
                obs.erase(std::remove_if(obs.begin(), obs.end(),
                                         [&](const RinexObservation& o) {
                                             const std::string sys =
                                                 PppUtils::getSystemString(o.system);
                                             if (keep.count(sys)) return false;
                                             ++removed[sys];
                                             return true;
                                         }),
                          obs.end());
            }
        }
        return removed;
    }

    std::size_t MultiRinexSync::removeObservationsIf(
            std::vector<SyncedEpoch>& epochs,
            const std::function<bool(const GnssTime&, const RinexObservation&)>& drop) {
        std::size_t removed = 0;
        for (auto& se : epochs) {
            for (auto& [station, obs] : se.by_station) {
                (void)station;
                const auto keep_end = std::remove_if(
                    obs.begin(), obs.end(),
                    [&](const RinexObservation& o) { return drop(se.time, o); });
                removed += static_cast<std::size_t>(obs.end() - keep_end);
                obs.erase(keep_end, obs.end());
            }
        }
        return removed;
    }

} // namespace GnssProcessor
