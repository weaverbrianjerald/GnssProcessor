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
 * orbit and clock files, and the first of them is the day before.  One file per product kind and
 * set of source files: @c orbits_\<h\>.bin, @c clocks_\<h\>.bin, @c antennas_\<h\>.bin, with
 * @c \<h\> 16 hexadecimal digits of a hash of the kind and the source paths.  A run with neither
 * file in the layout is not cached (one log line says so).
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
 */

#include "logging/LogManager.hpp"
#include "products/ProductTypes.hpp"

#include <cstdint>
#include <filesystem>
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
     * @brief The on-disk cache of parsed orbit, clock and antenna records (see the file comment).
     *
     * One instance serves one call of @c ProductParser::loadProducts.  The class holds only its
     * folder and logger; the files are the state.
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
         */
        ProductDiskCache(std::filesystem::path folder, LogManager& log_manager);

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
         * @brief The cache file for a kind and a list of source files.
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
        /** @brief The shared body of the three @c load overloads. */
        template <class Record>
        bool loadKind(Kind kind, const std::vector<std::filesystem::path>& sources, std::vector<Record>& out);

        /** @brief The shared body of the three @c store overloads. */
        template <class Record>
        bool storeKind(Kind kind, const std::vector<std::filesystem::path>& sources,
                       const std::vector<Record>& records);

        std::filesystem::path folder_;   ///< The cache folder.
        LogManager& log_manager_;        ///< Logging facility (not owned).
    };

} // namespace GnssProcessor
