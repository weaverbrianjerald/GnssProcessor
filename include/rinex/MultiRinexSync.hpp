#pragma once

/**
 * @file MultiRinexSync.hpp
 * @brief Multi-station RINEX loader and per-epoch synchronizer.
 *
 * Used by double-differenced baseline / network processing.  Owns one
 * RinexParser per configured station (reference + rovers) and produces
 * a time-aligned vector of @c SyncedEpoch records so that the DD
 * measurement model can iterate over epochs where multiple receivers
 * observed simultaneously.
 */

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "rinex/RinexParser.hpp"
#include "products/ProductParser.hpp"
#include "math/TimeUtils.hpp"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

    /**
     * @brief Observations from multiple receivers aligned to a single GPS epoch.
     *
     * Produced by @c MultiRinexSync::synchronize().  The @c time field is
     * taken from the reference station's epoch; rover observations
     * matched within @c BaselineConfig::epoch_sync_tolerance_s are entered
     * into @c by_station under their station name.  Stations whose
     * observations fall outside the tolerance at this epoch are absent
     * from the map; the caller decides whether to process a partial epoch
     * or skip it.  Under the union schedule (@ref SyncSchedule) an epoch the
     * reference station does not hold has no entry for it, and its time is
     * the tag of the first key station (in name order) that holds it.
     */
    struct SyncedEpoch {
        GnssTime time{};                                                 ///< Reference epoch time (GPS scale).
        std::map<std::string, std::vector<RinexObservation>> by_station; ///< Station name -> satellite observations.
    };

    /**
     * @brief Which epochs @c MultiRinexSync::synchronize() schedules (the network's
     *        @c network.epoch_schedule; the baseline and the consumer replay keep the default).
     *
     * The default is the reference schedule: every epoch of the reference station, and no
     * other.  The union schedule keeps every epoch of the reference station, built exactly
     * as the reference schedule builds it, and adds the grid epochs the reference station
     * does not hold but at least @c min_stations key stations do.  The grid is the key
     * stations' modal epoch spacing (each station's most common spacing, then the most
     * common among the stations, the smaller on a tie); a key station's epoch is on the grid
     * when it lies within the sync tolerance of a multiple of the step.
     *
     * The run's start offset and length do not change the schedule: they say which of its epochs
     * the caller processes, and only the report reads them, to count those.  The run begins at the
     * first epoch that lies the offset after the schedule's first, and ends its length after that
     * epoch (the epoch at the end is not processed).
     */
    struct SyncSchedule {
        bool                  union_of_stations{ false }; ///< false (default): the reference schedule; true: the union.
        std::set<std::string> not_keys;                   ///< Stations matched at every epoch that make no epoch (the network's held-out consumer).
        int                   min_stations{ 2 };          ///< The union's floor: the key stations an epoch without the reference needs.
        double                run_offset_s{ 0.0 };        ///< The run's start offset (s).
        double                run_length_s{ 0.0 };        ///< The run's length (s); <= 0: to the schedule's end.
    };

    /// @brief What @c MultiRinexSync::synchronize() built under the union schedule (all zero under the
    ///        reference schedule).  The counts of epochs are those inside the run (@ref SyncSchedule); the
    ///        epochs of a file that does not cover the same time as the run are named in @c outside.
    struct SyncScheduleReport {
        bool        union_of_stations{ false }; ///< The union schedule was built.
        std::size_t key_stations{ 0 };          ///< Loaded stations that make epochs, the reference included.
        double      step_s{ 0.0 };              ///< The grid step (s).
        std::size_t epochs{ 0 };                ///< Epochs scheduled inside the run.
        std::size_t reference_epochs{ 0 };      ///< Of them, the reference station's epochs (built as the reference schedule builds them).
        std::size_t without_reference{ 0 };     ///< Of them, grid epochs the reference station does not hold.
        std::size_t spans_without_reference{ 0 };  ///< Runs of consecutive scheduled epochs without the reference station.
        std::size_t longest_span_epochs{ 0 };   ///< The longest such run, in epochs.
        GnssTime    longest_span_start{};       ///< The first epoch of the longest run.
        std::size_t under_floor{ 0 };           ///< Grid epochs without the reference station held by fewer than the floor's key stations: not scheduled.
        std::size_t off_grid{ 0 };              ///< Epochs of key stations other than the reference beyond the tolerance of the grid: they make no epoch.
        /// The key stations with epochs read before the schedule's first epoch, or later than a file that begins with
        /// the schedule is read (the parse window, @c MultiRinexSync::setParseWindowSeconds), and how many.  Each
        /// file is read from its own first epoch, so a file that begins late is read past the run's end.
        std::vector<std::pair<std::string, std::size_t>> outside;

        /// @brief The stations of @c outside in words, for the schedule's log lines.
        /// @return "no station read outside the run", or "read outside the run: NAME n epoch(s), ...".
        std::string outsideText() const;
    };

    /**
     * @brief Loads and aligns RINEX observations from multiple receivers.
     *
     * Construction only wires up per-station configs and parsers; no file
     * I/O happens until @c load() is called.  @c synchronize() must be
     * called after a successful load.  Both are separable so the caller
     * can report load errors before doing the (comparatively cheap)
     * alignment work.
     *
     * Ownership model: each station keeps its own copy of the base
     * GnssConfig with @c observation_path swapped, so the parser's
     * @c const GnssConfig& reference remains valid for the lifetime of
     * the @c MultiRinexSync instance.
     */
    class MultiRinexSync {
    public:
        /**
         * @brief Construct the synchronizer.
         *
         * @param base_config      Global configuration (copied per station).
         * @param baseline_config  Stations to load and align.
         * @param log_manager      Shared log manager.
         * @param product_parser   Shared product parser required by RinexParser constructors.
         */
        MultiRinexSync(const GnssConfig& base_config,
                       const BaselineConfig& baseline_config,
                       LogManager& log_manager,
                       ProductParser& product_parser);

        /**
         * @brief Clip every station's parse to the first @p span_s seconds.
         *
         * Forwarded to each station's @c RinexParser before @c load().  A
         * caller that consumes only a short data span (e.g. a network solve
         * bounded by @c processing.max_duration_s) then skips parsing, and the
         * synchronizer skips copying, the unused remainder of full-day files.
         * Must be called before @c load() to take effect.  A value @c <= 0
         * (the default) means "no window" (parse full files), so the baseline
         * DD path is unchanged unless it opts in.
         *
         * @param span_s Maximum span in seconds from each file's first epoch.
         */
        void setParseWindowSeconds(double span_s) { parse_window_s_ = span_s; }

        /**
         * @brief Codes one station's file is read under another name (the network's phase-family intake,
         *        @c RinexParser::setObsCodeRenames).  Call before @c load(); an unknown station is ignored.
         * @param station  The station name as given in the roster.
         * @param renames  System -> (declared code -> the name it is read under).
         */
        void setObsCodeRenames(const std::string& station,
                               std::map<System, std::map<std::string, std::string>> renames);

        /**
         * @brief Choose the schedule @c synchronize() builds (@ref SyncSchedule).  Call before
         *        @c synchronize(); the default is the reference schedule.
         * @param schedule The schedule.
         */
        void setSchedule(SyncSchedule schedule) { schedule_ = std::move(schedule); }

        /// @brief What the last @c synchronize() built under the union schedule.
        /// @return The report; all zero before a synchronize, and under the reference schedule.
        const SyncScheduleReport& scheduleReport() const { return schedule_report_; }

        /**
         * @brief Parse each station's RINEX observation file.
         *
         * A station that fails to parse is logged and left @c loaded=false; it
         * is skipped by @c synchronize() rather than sinking the whole roster.
         * @return True if every station parsed successfully; false if any
         *         station failed (callers that tolerate partial rosters should
         *         check @c parserOf() for the stations they require instead of
         *         treating a false return as fatal).
         */
        bool load();

        /**
         * @brief Build the time-aligned SyncedEpoch vector.
         *
         * Walks the reference station's epochs as the schedule.  For each
         * reference epoch, searches each rover's epoch list (forward from
         * a cursor position) for a match within
         * @c BaselineConfig::epoch_sync_tolerance_s.  Rover epochs with no
         * matching reference epoch are skipped entirely (no DD is possible
         * without the reference).
         *
         * Stations that failed to load are skipped with a warning; the
         * schedule is built from the stations that did load.
         *
         * Under the union schedule (@ref setSchedule) the reference station's
         * epochs are kept and built as above, and the grid epochs it does not
         * hold are added (@ref SyncSchedule); each station other than the
         * reference is matched at every epoch as above.
         *
         * @return True on success; false when the reference station is not loaded
         *         or has no observations, and under the union schedule when the
         *         key stations give no epoch spacing or a step not above twice the
         *         tolerance (the grid would not separate the epochs).
         */
        bool synchronize();

        /// @brief Access the synchronized epoch vector populated by @c synchronize().
        /// @return Reference to the epochs in reference-station time order; empty before a
        ///         successful @c synchronize().  Valid for the lifetime of this object, and
        ///         the @c retainSystems / @c removeObservationsIf instance overloads edit it in place.
        const std::vector<SyncedEpoch>& getSyncedEpochs() const { return synced_; }

        /**
         * @brief Keep only the observations of the active systems.
         *
         * The network producer's single admission point for constellations.  The RINEX
         * parser keeps every system and the network admits an observation by its signal
         * priority list, while the receiver inter-system bias is allocated by
         * @c processing.active_systems.  Removing the inactive systems once, right after
         * the sync, makes the two agree for every downstream reader of the synced epochs
         * (the model, the admission censuses, the closed-loop consumer feed).  Station
         * keys stay in place even when a station's vector empties, so a station with no
         * usable observation in an epoch is represented the same way as without the
         * filter.
         *
         * @param epochs The synced epochs, filtered in place.
         * @param active The active system names (@c processing.active_systems: "GPS",
         *               "Galileo", "GLONASS", "BeiDou", "QZSS", "SBAS").
         * @return The number of observations removed per system name (systems with
         *         removals only; empty when every observation was already active).
         */
        static std::map<std::string, std::size_t> retainSystems(
            std::vector<SyncedEpoch>& epochs, const std::vector<std::string>& active);

        /// @brief @ref retainSystems applied to this instance's synced epochs.
        /// @param active The active system names.
        /// @return The number of observations removed per system name.
        std::map<std::string, std::size_t> retainSystems(const std::vector<std::string>& active) {
            return retainSystems(synced_, active);
        }

        /**
         * @brief Remove the observations a predicate selects from synced epochs.
         *
         * The second door beside @ref retainSystems, for a rule that depends on the epoch
         * time (the broadcast health in force).  Station keys stay in place, as there.
         *
         * @param epochs The synced epochs, filtered in place.
         * @param drop   Called with the epoch time and each observation; true removes it.
         * @return The number of observations removed.
         */
        static std::size_t removeObservationsIf(
            std::vector<SyncedEpoch>& epochs,
            const std::function<bool(const GnssTime&, const RinexObservation&)>& drop);

        /// @brief @ref removeObservationsIf applied to this instance's synced epochs.
        /// @param drop Called with the epoch time and each observation; true removes it.
        /// @return The number of observations removed.
        std::size_t removeObservationsIf(
            const std::function<bool(const GnssTime&, const RinexObservation&)>& drop) {
            return removeObservationsIf(synced_, drop);
        }

        /// @brief Access the parsed RINEX header for a station (by name).
        /// @param station Station name as given in the baseline or network roster.
        /// @return The station's header; a shared empty header when the station is unknown.
        ///         Valid for the lifetime of this object.
        const RinexHeader& headerOf(const std::string& station) const;

        /// @brief Access the underlying RinexParser for a station (by name).
        /// Returns nullptr when the station is unknown or not loaded.
        /// Exposed so downstream consumers (e.g. Geometry) can reach per-station
        /// header metadata such as the GLONASS frequency slot table.
        /// @param station Station name as given in the baseline or network roster.
        /// @return The station's parser (owned by this object), or nullptr when the station
        ///         is unknown or failed to load.
        const RinexParser* parserOf(const std::string& station) const;

        /// @brief Reference station name (convenience accessor).
        /// @return Reference to the reference station's name in the baseline config.
        const std::string& referenceName() const { return baseline_config_.reference.name; }

    private:
        /// Per-station holding struct.  Stored in @c stations_ map so the
        /// @c config member's address is stable for the parser's reference.
        struct StationData {
            GnssConfig config;
            std::unique_ptr<RinexParser> parser;
            bool loaded{ false };
        };

        /// Per-epoch observation bucket: (time, observations at that time).
        using PerEpochObs = std::vector<std::pair<GnssTime, std::vector<RinexObservation>>>;

        /// Group a flat observation vector (sorted by time) into per-epoch buckets.
        static PerEpochObs groupByEpoch(const std::vector<RinexObservation>& obs);

        /// Locate the first rover epoch whose time is within @p tol_s of @p t,
        /// starting the search at @p start_hint (forward only).  Returns
        /// @c rover_epochs.size() when no match exists.
        static size_t findEpochWithin(const PerEpochObs& rover_epochs,
                                      size_t start_hint,
                                      const GnssTime& t,
                                      double tol_s);

        /// Match every station but @p skip at time @p t (forward cursors, within @p tol_s) and move
        /// each matched epoch's observations into @p se; counts each station's hit or miss.
        static void matchStations(std::map<std::string, PerEpochObs>& per_station,
                                  std::map<std::string, size_t>& cursors,
                                  const std::string& skip, const GnssTime& t, double tol_s,
                                  SyncedEpoch& se,
                                  std::map<std::string, size_t>& hits,
                                  std::map<std::string, size_t>& misses);

        /// The union schedule (@ref SyncSchedule), on the grouped epochs; fills @c synced_ and
        /// @c schedule_report_.  Returns false, logged, when the grid cannot be built.
        bool synchronizeUnion(std::map<std::string, PerEpochObs>& per_station,
                              const std::string& ref_name, double tol);

        const GnssConfig& base_config_;
        const BaselineConfig& baseline_config_;
        LogManager& log_manager_;
        ProductParser& product_parser_;

        std::map<std::string, StationData> stations_;
        std::vector<SyncedEpoch> synced_;
        double parse_window_s_{ 0.0 };  ///< Per-file parse-window span (s); <=0 means unbounded.
        SyncSchedule       schedule_;         ///< The schedule synchronize() builds (default: the reference schedule).
        SyncScheduleReport schedule_report_;  ///< What the last synchronize() built under the union.
    };

} // namespace GnssProcessor
