#pragma once

/**
 * @file ProductDiskCache.hpp
 * @brief The on-disk cache of parsed products: the orbit (SP3), clock (CLK) and antenna (ATX)
 *        records of @c ProductParser, kept as binary files so that a later run reads them
 *        instead of parsing the text again.
 *
 * Armed by @c files.enable_product_parse_cache (default false).  Every run that loads products
 * (a network run, its built-in user, a user start, a PPP run) parses the same text files of
 * the day again; parsing them is most of a user start's fixed start-up.  With the key true,
 * @c ProductParser::loadProducts asks this cache first and parses only on a miss, after which
 * it stores what it parsed.
 *
 * **Where the files are.** Under the data tree's cache folder of the run's day:
 * @c \<root\>/cache/\<YYYY-DOY\>/parsed_products/ (@c folderFor).  The day is the observation
 * file's, when it sits in @c \<root\>/\<YYYY-DOY\>/obs/ (the date-first layout of
 * @c PathResolver); otherwise the day of the first product file in @c \<root\>/\<YYYY-DOY\>/products/.
 * The observation day comes first because a run's product list also holds the neighbouring days'
 * orbit and clock files, and the first of them is the day before.  One file per product kind, set
 * of source files and set of parse options: @c orbits_\<h\>.bin, @c clocks_\<h\>.bin,
 * @c antennas_\<h\>.bin, with @c \<h\> 16 hexadecimal digits of a hash of the kind, the source
 * paths and the parse options.  A run with neither file in the layout is not cached (one log line
 * says so).
 *
 * **The parse options (@c ProductParseOptions).** The readers return other records for the same
 * file under another option, so the options are part of the name: runs of different options read
 * and write different files and neither sees the other's.  A file named without them (written by
 * an engine before 2026-12-06) is neither read nor replaced.
 *
 * **When a file is used (the validity rule, owned by @c staleReason).** A cache file is used
 * only when its format version is this build's @c kFormatVersion, its kind is the kind asked
 * for, and it lists the same source files, in the same order, each with the same path, size,
 * last write time and content hash (FNV-1a 64 over the file's bytes) as the file on disk now.
 * A changed, touched or re-downloaded product therefore never reads a stale cache.  A file that
 * fails the rule, cannot be read, is truncated or fails its own checksum is ignored: the
 * product is parsed as without the cache, the reason is logged (logger @c product_cache), and
 * the parse result replaces the file.
 *
 * **What a file holds.** The magic @c "GNSSPPC\n", the format version, the kind, the source
 * stamps, the record count, the records, then an FNV-1a 64 checksum of every byte before it.
 * Numbers are stored with their exact bytes (little-endian, as the x86-64 machines that run
 * the engine store them), so a record read back is bit for bit the record that was parsed and
 * the run's output is identical with the cache cold, warm or off.
 *
 * **Writing.** A file is written whole to a temporary name in the same folder and then renamed
 * over the final name, so a reader sees either the old file or the new one, never a part.  Two
 * runs that write the same file at once write the same bytes; when the rename fails (Windows
 * refuses to replace a file another process has open), the temporary file is removed, the
 * failure is logged, and the next run tries again.
 *
 * **Reading the three kinds together.** A load is two halves: @c readQuiet reads and checks the
 * file and writes no log, so it may run on any thread; @c emit writes its one log line and hands
 * over the records on the caller's thread.  @c ProductDiskCacheLoads runs the three kinds'
 * @c readQuiet at once and takes each where the caller loaded it alone, so the log's text and
 * order and every decision are those of three @c load calls in a row.
 */

#include "logging/LogManager.hpp"
#include "products/ProductTypes.hpp"

#include <cstdint>
#include <filesystem>
#include <future>
#include <string>
#include <vector>

namespace GnssProcessor {

    /**
     * @brief One source file of a cached product, as the validity rule reads it.
     */
    struct ProductSourceStamp {
        std::string path;                ///< The source path as the configuration names it (generic form, '/').
        std::uint64_t size_bytes{ 0 };   ///< File size in bytes.
        std::int64_t write_time{ 0 };    ///< Last write time, in ticks of the file system clock.
        std::uint64_t content_hash{ 0 }; ///< FNV-1a 64 of the file's bytes.
    };

    /**
     * @brief The options, beside the source files, that change the records the cached readers return.
     *
     * The one list of them, for @c ProductParser::parseSp3, @c parseClk and @c parseAtx together.  A
     * reader that comes to depend on another option (a configuration key, a process-wide switch)
     * gains its field here and its text in @c nameText in the same commit; otherwise two runs that
     * differ in that option read each other's records.  Each value is read where the readers read
     * it, not from the configuration, so the name says what the parse did.
     */
    struct ProductParseOptions {
        /// @c TimeUtils::exactCalendarTime (the key @c processing.exact_epoch_time): how the three readers
        /// turn a calendar date into GPS time, up to 20 microseconds apart on every orbit and clock epoch
        /// and antenna validity time.
        bool exact_calendar_time{ false };

        /** @brief The options this process parses with now. @return The values in effect. */
        static ProductParseOptions inEffect();

        /** @brief The options as the cache file's name hashes them. @return One line of text, never empty. */
        std::string nameText() const;
    };

    /**
     * @brief The on-disk cache of parsed orbit, clock and antenna records (see the file comment).
     *
     * One instance serves one call of @c ProductParser::loadProducts.  The class holds only its
     * folder, its parse options and its logger; the files are the state.
     */
    class ProductDiskCache {
    public:
        /// The product kinds the cache keeps; the value is written into the file.
        enum class Kind : std::uint8_t {
            Orbits = 1,   ///< SP3 orbit records (@ref OrbitData).
            Clocks = 2,   ///< CLK satellite clock records (@ref ClockData).
            Antennas = 3  ///< ATX antenna models (@ref AntennaData).
        };

        /// Version of the file layout and of what it holds; a file of another version is never read.
        /// Raised whenever a cached record type or the layout changes, and in the same commit as any
        /// change to the records an SP3, clock or antenna reader returns for the same file (the rule
        /// is stated once, in ProductParser's class comment).  History: 1 the first layout; 2 the SP3
        /// reader keeps each file's first epoch; 3 the clock reader keeps the first record after the
        /// header.
        static constexpr std::uint32_t kFormatVersion = 3;

        /**
         * @brief What a cache file says about itself: the part the validity rule compares.
         */
        struct Header {
            std::uint32_t format_version{ 0 };          ///< Layout version the file was written with.
            Kind kind{ Kind::Orbits };                  ///< Product kind of the records.
            std::vector<ProductSourceStamp> sources;    ///< The source files the records were parsed from, in order.
        };

        /// When @c readQuiet stamps the source files.
        enum class StampTiming {
            Inline,   ///< After the cache file is read and checked, on the reading thread (the order of @c load).
            Beside    ///< On a thread of its own, while the cache file is read and summed; used at the same step.
        };

        /// The one log line of a load (logger @c product_cache), kept to be written by @c emit.
        struct LogLine {
            bool warning{ false };   ///< True: written at warning level; false: at info level.
            std::string text;        ///< The line's text.
        };

        /**
         * @brief Everything one kind's load decides, before anything is logged.
         * @tparam Record OrbitData, ClockData or AntennaData.
         */
        template <class Record>
        struct Outcome {
            bool hit{ false };            ///< True: @c records are the cached records.
            bool header_read{ false };    ///< True: the file's checksum and header were read (@c header is set).
            Header header;                ///< The header read from the file.
            std::string stale_reason;     ///< @c staleReason's words when the file was stale; empty otherwise.
            std::vector<Record> records;  ///< The records on a hit; empty otherwise.
            LogLine line;                 ///< The line @c load writes for this outcome.
        };

        /**
         * @brief The cache folder of a run's day, from the date-first data layout.
         *
         * An observation file at @c \<root\>/\<YYYY-DOY\>/obs/\<station\>/\<file\> gives
         * @c \<root\>/cache/\<YYYY-DOY\>/parsed_products.  Otherwise the first path of
         * @p product_paths whose folder is @c \<root\>/\<YYYY-DOY\>/products gives it.
         *
         * @param observation_path The run's observation file (@c GnssConfig::getObservationPath()),
         *                         possibly empty.
         * @param product_paths    The run's product files (@c GnssConfig::getProductPaths()).
         * @return The cache folder, or an empty path when neither sits in the layout.
         */
        static std::filesystem::path folderFor(const std::filesystem::path& observation_path,
                                               const std::vector<std::filesystem::path>& product_paths);

        /**
         * @brief A cache on one folder.  Nothing is read or created until @c load or @c store.
         * @param folder      The cache folder (@c folderFor).
         * @param log_manager Logging facility (logger @c product_cache); held by reference.
         * @param options     The options the records are parsed with; by default those in effect now.
         */
        ProductDiskCache(std::filesystem::path folder, LogManager& log_manager,
                         ProductParseOptions options = ProductParseOptions::inEffect());

        /** @brief The cache folder. @return The folder given at construction. */
        const std::filesystem::path& folder() const { return folder_; }

        /**
         * @brief Read one source file's stamp now: its size, last write time and content hash.
         * @param source The source file.
         * @param[out] out The stamp; its @c path is @p source in generic form.
         * @return False when the file cannot be read (the stamp is then incomplete).
         */
        static bool stampSource(const std::filesystem::path& source, ProductSourceStamp& out);

        /**
         * @brief The validity rule: whether a cache file may stand for the source files now.
         *
         * The one place that decides it.  In order: the format version, the kind, the number
         * of source files, then for each source its path, size, last write time and content
         * hash.
         *
         * @param stored  The header read from the cache file.
         * @param kind    The kind being loaded.
         * @param current The stamps of the source files now (@c stampSource), in the order the
         *                parse would read them.
         * @return An empty string when the file is valid; otherwise the first reason it is not,
         *         in words for the log.
         */
        static std::string staleReason(const Header& stored, Kind kind,
                                       const std::vector<ProductSourceStamp>& current);

        /**
         * @brief The cache file for a kind and a list of source files, under this cache's parse options.
         * @param kind    The product kind.
         * @param sources The source files, in parse order.
         * @return @c folder() / @c "\<kind\>_\<h\>.bin".
         */
        std::filesystem::path fileFor(Kind kind, const std::vector<std::filesystem::path>& sources) const;

        /**
         * @brief Read the records parsed from @p sources, when a valid cache file holds them.
         *
         * A miss (no file, a stale file, an unreadable or corrupt file) returns false, logs
         * why, and leaves @p out as it was; the caller then parses.
         *
         * @param sources The source files, in parse order.
         * @param[out] out The records, exactly as the parse returned them when the file was stored.
         * @return True on a hit.
         */
        bool load(const std::vector<std::filesystem::path>& sources, std::vector<OrbitData>& out);
        /** @copydoc load(const std::vector<std::filesystem::path>&, std::vector<OrbitData>&) */
        bool load(const std::vector<std::filesystem::path>& sources, std::vector<ClockData>& out);
        /** @copydoc load(const std::vector<std::filesystem::path>&, std::vector<OrbitData>&) */
        bool load(const std::vector<std::filesystem::path>& sources, std::vector<AntennaData>& out);

        /**
         * @brief The first half of @c load: read and check the cache file of @p sources, writing no log.
         *
         * Safe on any thread (it reads only the folder and the files).  The checks run in the order the
         * validity rule states: the file, its length, its checksum, its header, the source stamps, the
         * rule, the records.  The first that fails ends the read, as in @c load.
         *
         * @tparam Record OrbitData, ClockData or AntennaData (the kind follows from it).
         * @param sources The source files, in parse order; held by reference until the call returns.
         * @param timing  When the sources are stamped (@c StampTiming); the outcome is the same either way.
         * @return The outcome, with the line @c load would write.
         */
        template <class Record>
        Outcome<Record> readQuiet(const std::vector<std::filesystem::path>& sources, StampTiming timing) const;

        /**
         * @brief The second half of @c load: write the outcome's log line and, on a hit, hand over its records.
         * @tparam Record OrbitData, ClockData or AntennaData.
         * @param outcome The outcome of @c readQuiet; its records are moved out on a hit.
         * @param[out] out The records on a hit; left as it was on a miss.
         * @return True on a hit.
         */
        template <class Record>
        bool emit(Outcome<Record>& outcome, std::vector<Record>& out);

        /**
         * @brief Write the records parsed from @p sources to their cache file.
         *
         * Failures (a source that cannot be stamped, a folder that cannot be created, a write
         * or rename that fails) are logged and change nothing else: the run goes on with the
         * records it parsed.
         *
         * @param sources The source files, in parse order.
         * @param records The records the parse returned.
         * @return True when the file was written.
         */
        bool store(const std::vector<std::filesystem::path>& sources, const std::vector<OrbitData>& records);
        /** @copydoc store(const std::vector<std::filesystem::path>&, const std::vector<OrbitData>&) */
        bool store(const std::vector<std::filesystem::path>& sources, const std::vector<ClockData>& records);
        /** @copydoc store(const std::vector<std::filesystem::path>&, const std::vector<OrbitData>&) */
        bool store(const std::vector<std::filesystem::path>& sources, const std::vector<AntennaData>& records);

    private:
        /** @brief The shared body of the three @c store overloads. */
        template <class Record>
        bool storeKind(Kind kind, const std::vector<std::filesystem::path>& sources,
                       const std::vector<Record>& records);

        std::filesystem::path folder_;   ///< The cache folder.
        ProductParseOptions options_;    ///< The options the records are parsed with; part of every file's name.
        LogManager& log_manager_;        ///< Logging facility (not owned).
    };

    /**
     * @brief The cache reads of one @c ProductParser::loadProducts call, run at once.
     *
     * The constructor starts the read of every kind it is given sources for.  The first of them
     * (orbits, clocks, antennas, in that order) is read on the caller's thread when it is taken;
     * each later one starts at once on a thread of its own (@c std::async).  Every read stamps
     * its sources beside it (@c StampTiming::Beside).  At most six threads are alive: the
     * caller, two kind reads and the three reads' stamp threads.
     *
     * @c take is called where the caller loaded the kind alone before.  It waits for that kind,
     * writes its log line and hands over its records, so the log's text and order equal those of
     * @c ProductDiskCache::load called in the same places.  No worker writes a log.  An exception
     * of a read is carried to its @c take and thrown there, so the first kind taken throws first,
     * as in the serial order.  A @c take whose sources differ from the started ones, or a second
     * @c take of a kind, reads serially on the caller's thread (@c StampTiming::Inline).
     *
     * Neither copied nor moved: the workers read the source lists this object holds.  Its
     * destruction waits for any read still running.
     */
    class ProductDiskCacheLoads {
    public:
        /**
         * @brief Start the reads.
         * @param cache    The cache to read; held by reference, must outlive this object.
         * @param orbits   SP3 sources, in parse order; empty: orbits are not read.
         * @param clocks   CLK sources, in parse order; empty: clocks are not read.
         * @param antennas The ATX source; empty: antennas are not read.
         */
        ProductDiskCacheLoads(ProductDiskCache& cache, std::vector<std::filesystem::path> orbits,
                              std::vector<std::filesystem::path> clocks,
                              std::vector<std::filesystem::path> antennas);
        ProductDiskCacheLoads(const ProductDiskCacheLoads&) = delete;
        ProductDiskCacheLoads& operator=(const ProductDiskCacheLoads&) = delete;

        /**
         * @brief The outcome of one kind's read, waited for; nothing is logged.
         * @tparam Record OrbitData, ClockData or AntennaData.
         * @param sources The sources the caller loads now, in parse order.
         * @return The started read's outcome when @p sources are the started ones and it was not taken
         *         yet; otherwise a serial read's.
         */
        template <class Record>
        ProductDiskCache::Outcome<Record> takeOutcome(const std::vector<std::filesystem::path>& sources);

        /**
         * @brief @c ProductDiskCache::load of one kind, from its started read.
         * @tparam Record OrbitData, ClockData or AntennaData.
         * @param sources The sources the caller loads now, in parse order.
         * @param[out] out The records on a hit; left as it was on a miss.
         * @return True on a hit.
         */
        template <class Record>
        bool take(const std::vector<std::filesystem::path>& sources, std::vector<Record>& out) {
            ProductDiskCache::Outcome<Record> outcome = takeOutcome<Record>(sources);
            return cache_.emit(outcome, out);
        }

    private:
        /** @brief One kind's sources and its read. */
        template <class Record>
        struct Slot {
            std::vector<std::filesystem::path> sources;              ///< As given; empty: not read.
            std::future<ProductDiskCache::Outcome<Record>> pending;  ///< The read; invalid once taken.
        };

        /** @brief Start one kind's read: deferred to its @c take when @p first, else on a thread now. */
        template <class Record>
        void start(Slot<Record>& slot, bool& first);

        /** @brief The slot of a record type. */
        template <class Record>
        Slot<Record>& slotOf();

        ProductDiskCache& cache_;     ///< The cache read (not owned).
        Slot<OrbitData> orbits_;      ///< Orbits; in a slot the read is destroyed (waited for) before its sources.
        Slot<ClockData> clocks_;      ///< Clocks.
        Slot<AntennaData> antennas_;  ///< Antennas.
    };

} // namespace GnssProcessor
