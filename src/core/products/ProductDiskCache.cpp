/**
 * @file ProductDiskCache.cpp
 * @brief The on-disk cache of parsed orbit, clock and antenna records (see ProductDiskCache.hpp).
 */

#include "products/ProductDiskCache.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <regex>
#include <system_error>
#include <type_traits>
#include <utility>

#include <fmt/format.h>

#ifdef _WIN32
#include <io.h>        // _filelengthi64
#include <process.h>   // _getpid
#include <share.h>     // _SH_DENYNO
#else
#include <unistd.h>    // getpid
#endif

namespace GnssProcessor {

    namespace {

        constexpr char kMagic[8] = { 'G', 'N', 'S', 'S', 'P', 'P', 'C', '\n' };
        constexpr std::uint64_t kFnvOffset = 1469598103934665603ULL;
        constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

        /** @brief FNV-1a 64 of a byte range, continuing from @p h. */
        std::uint64_t fnv1a(const char* data, std::size_t n, std::uint64_t h = kFnvOffset) {
            for (std::size_t i = 0; i < n; ++i) {
                h ^= static_cast<unsigned char>(data[i]);
                h *= kFnvPrime;
            }
            return h;
        }

        /** @brief This process's id, which makes a temporary file name unique among the runs writing at once. */
        int processId() {
#ifdef _WIN32
            return _getpid();
#else
            return static_cast<int>(getpid());
#endif
        }

        const char* kindName(ProductDiskCache::Kind kind) {
            switch (kind) {
            case ProductDiskCache::Kind::Orbits:   return "orbits";
            case ProductDiskCache::Kind::Clocks:   return "clocks";
            case ProductDiskCache::Kind::Antennas: return "antennas";
            }
            return "unknown";
        }

        // ---- Byte writer and reader: the exact bytes of each value, no conversion ----

        /** @brief Appends values to a byte buffer with their exact bytes. */
        struct ByteWriter {
            std::string bytes;

            template <class T>
            void raw(const T& v) {
                static_assert(std::is_trivially_copyable_v<T>, "raw() writes plain values only");
                const auto* p = reinterpret_cast<const char*>(&v);
                bytes.append(p, sizeof(T));
            }
            void u8(std::uint8_t v) { raw(v); }
            void u32(std::uint32_t v) { raw(v); }
            void u64(std::uint64_t v) { raw(v); }
            void i32(std::int32_t v) { raw(v); }
            void i64(std::int64_t v) { raw(v); }
            void f32(float v) { raw(v); }
            void f64(double v) { raw(v); }
            void flag(bool v) { u8(v ? 1 : 0); }
            void str(const std::string& s) {
                u32(static_cast<std::uint32_t>(s.size()));
                bytes.append(s);
            }
        };

        /** @brief Reads values back; any read past the end clears @c ok and returns zeros. */
        struct ByteReader {
            const char* p;
            const char* end;
            bool ok{ true };

            template <class T>
            T raw() {
                T v{};
                if (!ok || static_cast<std::size_t>(end - p) < sizeof(T)) { ok = false; return v; }
                std::memcpy(&v, p, sizeof(T));
                p += sizeof(T);
                return v;
            }
            std::uint8_t u8() { return raw<std::uint8_t>(); }
            std::uint32_t u32() { return raw<std::uint32_t>(); }
            std::uint64_t u64() { return raw<std::uint64_t>(); }
            std::int32_t i32() { return raw<std::int32_t>(); }
            std::int64_t i64() { return raw<std::int64_t>(); }
            float f32() { return raw<float>(); }
            double f64() { return raw<double>(); }
            bool flag() { return u8() != 0; }
            std::string str() {
                const std::uint32_t n = u32();
                if (!ok || static_cast<std::size_t>(end - p) < n) { ok = false; return {}; }
                std::string s(p, n);
                p += n;
                return s;
            }
            /** @brief A count that cannot exceed the bytes left (each item takes at least one byte). */
            std::uint64_t count() {
                const std::uint64_t n = u64();
                if (n > static_cast<std::uint64_t>(end - p)) ok = false;
                return ok ? n : 0;
            }
        };

        // ---- Record layouts: every field, in declaration order ----

        void put(ByteWriter& w, const GnssTime& t) { w.i32(t.week); w.f64(t.tow); }
        void get(ByteReader& r, GnssTime& t) { t.week = r.i32(); t.tow = r.f64(); }

        void put(ByteWriter& w, const Eigen::Vector3d& v) { w.f64(v.x()); w.f64(v.y()); w.f64(v.z()); }
        void get(ByteReader& r, Eigen::Vector3d& v) {
            const double x = r.f64(), y = r.f64(), z = r.f64();
            v = Eigen::Vector3d(x, y, z);
        }

        void put(ByteWriter& w, const OrbitData& o) {
            w.str(o.satellite);
            put(w, o.time);
            put(w, o.position);
            put(w, o.velocity);
            w.flag(o.position_valid);
            w.flag(o.velocity_valid);
            w.i32(o.iode);
            w.f32(o.accuracy_sigma_m);
        }
        void get(ByteReader& r, OrbitData& o) {
            o.satellite = r.str();
            get(r, o.time);
            get(r, o.position);
            get(r, o.velocity);
            o.position_valid = r.flag();
            o.velocity_valid = r.flag();
            o.iode = r.i32();
            o.accuracy_sigma_m = r.f32();
        }

        void put(ByteWriter& w, const ClockData& c) {
            w.str(c.satellite);
            put(w, c.time);
            put(w, c.start_time);
            put(w, c.end_time);
            w.f64(c.clock_bias);
            w.f64(c.clock_bias_sigma);
            w.f64(c.clock_rate);
            w.f64(c.clock_rate_sigma);
            w.flag(c.has_rate);
            w.i32(c.iode);
        }
        void get(ByteReader& r, ClockData& c) {
            c.satellite = r.str();
            get(r, c.time);
            get(r, c.start_time);
            get(r, c.end_time);
            c.clock_bias = r.f64();
            c.clock_bias_sigma = r.f64();
            c.clock_rate = r.f64();
            c.clock_rate_sigma = r.f64();
            c.has_rate = r.flag();
            c.iode = r.i32();
        }

        void put(ByteWriter& w, const AntennaData& a) {
            w.str(a.type);
            w.u64(a.pco.size());
            for (const auto& [freq, offset] : a.pco) { w.str(freq); put(w, offset); }
            w.u64(a.pcv.size());
            for (const auto& [freq, rows] : a.pcv) {
                w.str(freq);
                w.u64(rows.size());
                for (const auto& row : rows) {
                    w.u64(row.size());
                    for (double v : row) w.f64(v);
                }
            }
            w.f64(a.dazi);
            w.f64(a.dzen);
            w.f64(a.zen1);
            put(w, a.valid_from);
            put(w, a.valid_until);
        }
        void get(ByteReader& r, AntennaData& a) {
            a.type = r.str();
            const std::uint64_t n_pco = r.count();
            for (std::uint64_t i = 0; i < n_pco && r.ok; ++i) {
                std::string freq = r.str();
                Eigen::Vector3d offset;
                get(r, offset);
                a.pco.emplace(std::move(freq), offset);
            }
            const std::uint64_t n_pcv = r.count();
            for (std::uint64_t i = 0; i < n_pcv && r.ok; ++i) {
                std::string freq = r.str();
                std::vector<std::vector<double>> rows(static_cast<std::size_t>(r.count()));
                for (auto& row : rows) {
                    row.resize(static_cast<std::size_t>(r.count()));
                    for (double& v : row) v = r.f64();
                }
                a.pcv.emplace(std::move(freq), std::move(rows));
            }
            a.dazi = r.f64();
            a.dzen = r.f64();
            a.zen1 = r.f64();
            get(r, a.valid_from);
            get(r, a.valid_until);
        }

        void putHeader(ByteWriter& w, const ProductDiskCache::Header& h) {
            w.bytes.append(kMagic, sizeof(kMagic));
            w.u32(h.format_version);
            w.u8(static_cast<std::uint8_t>(h.kind));
            w.u32(static_cast<std::uint32_t>(h.sources.size()));
            for (const auto& s : h.sources) {
                w.str(s.path);
                w.u64(s.size_bytes);
                w.i64(s.write_time);
                w.u64(s.content_hash);
            }
        }
        bool getHeader(ByteReader& r, ProductDiskCache::Header& h) {
            if (static_cast<std::size_t>(r.end - r.p) < sizeof(kMagic) ||
                std::memcmp(r.p, kMagic, sizeof(kMagic)) != 0)
                return false;
            r.p += sizeof(kMagic);
            h.format_version = r.u32();
            h.kind = static_cast<ProductDiskCache::Kind>(r.u8());
            const std::uint32_t n = r.u32();
            h.sources.clear();
            for (std::uint32_t i = 0; i < n && r.ok; ++i) {
                ProductSourceStamp s;
                s.path = r.str();
                s.size_bytes = r.u64();
                s.write_time = r.i64();
                s.content_hash = r.u64();
                h.sources.push_back(std::move(s));
            }
            return r.ok;
        }

        /**
         * @brief A file opened for binary reading through the C runtime, closed when this leaves scope.
         *
         * The cache reads its files with @c std::fread rather than @c std::ifstream::read: the MSVC
         * library serves a large @c ifstream read in 4095-byte pieces (one system read per 4 KB),
         * while one large @c fread goes to the system in large reads.  The bytes are the same.
         * The file is shared for reading and writing, as @c std::ifstream opens it.
         */
        struct InputFile {
            std::FILE* f{ nullptr };
            explicit InputFile(const std::filesystem::path& file) {
#ifdef _WIN32
                f = _wfsopen(file.c_str(), L"rb", _SH_DENYNO);
#else
                f = std::fopen(file.c_str(), "rb");
#endif
            }
            ~InputFile() {
                if (f) std::fclose(f);
            }
            InputFile(const InputFile&) = delete;
            InputFile& operator=(const InputFile&) = delete;
        };

        /** @brief The whole file as bytes; false when it cannot be read. */
        bool readFile(const std::filesystem::path& file, std::string& bytes) {
            InputFile in(file);
            if (!in.f) return false;
            // The size of the open file, not of the path: another process may replace the file at
            // the path after the open.
#ifdef _WIN32
            const long long n = _filelengthi64(_fileno(in.f));
#else
            if (fseeko(in.f, 0, SEEK_END) != 0) return false;
            const off_t n = ftello(in.f);
            if (n < 0 || fseeko(in.f, 0, SEEK_SET) != 0) return false;
#endif
            if (n < 0) return false;
            bytes.resize(static_cast<std::size_t>(n));
            return n == 0 || std::fread(bytes.data(), 1, bytes.size(), in.f) == bytes.size();
        }

    } // namespace

    ProductDiskCache::ProductDiskCache(std::filesystem::path folder, LogManager& log_manager)
        : folder_(std::move(folder)), log_manager_(log_manager) {}

    std::filesystem::path ProductDiskCache::folderFor(const std::filesystem::path& observation_path,
                                                      const std::vector<std::filesystem::path>& product_paths) {
        static const std::regex day_dir(R"(\d{4}-\d{3})");
        // `day` is a <root>/<YYYY-DOY> folder; its cache folder is <root>/cache/<YYYY-DOY>/parsed_products.
        auto isDay = [](const std::filesystem::path& day) {
            return std::regex_match(day.filename().string(), day_dir);
        };
        auto cacheOf = [](const std::filesystem::path& day) {
            return day.parent_path() / "cache" / day.filename() / "parsed_products";
        };
        const auto obs_dir = observation_path.parent_path().parent_path();   // <root>/<YYYY-DOY>/obs
        if (!observation_path.empty() && obs_dir.filename() == "obs" && isDay(obs_dir.parent_path()))
            return cacheOf(obs_dir.parent_path());
        for (const auto& p : product_paths) {
            const auto products_dir = p.parent_path();                       // <root>/<YYYY-DOY>/products
            if (products_dir.filename() == "products" && isDay(products_dir.parent_path()))
                return cacheOf(products_dir.parent_path());
        }
        return {};
    }

    bool ProductDiskCache::stampSource(const std::filesystem::path& source, ProductSourceStamp& out) {
        out = ProductSourceStamp{};
        out.path = source.generic_string();
        std::error_code ec;
        const auto size = std::filesystem::file_size(source, ec);
        if (ec) return false;
        const auto time = std::filesystem::last_write_time(source, ec);
        if (ec) return false;
        out.size_bytes = static_cast<std::uint64_t>(size);
        out.write_time = static_cast<std::int64_t>(time.time_since_epoch().count());

        InputFile in(source);
        if (!in.f) return false;
        std::vector<char> chunk(1 << 20);
        std::uint64_t h = kFnvOffset;
        std::uint64_t read_total = 0;
        for (;;) {   // to the end of the file, or the first short read (an error)
            const std::size_t got = std::fread(chunk.data(), 1, chunk.size(), in.f);
            h = fnv1a(chunk.data(), got, h);
            read_total += got;
            if (got < chunk.size()) break;
        }
        out.content_hash = h;
        return read_total == out.size_bytes;
    }

    std::string ProductDiskCache::staleReason(const Header& stored, Kind kind,
                                              const std::vector<ProductSourceStamp>& current) {
        if (stored.format_version != kFormatVersion)
            return fmt::format("format version {} (this build reads version {})", stored.format_version, kFormatVersion);
        if (stored.kind != kind)
            return fmt::format("it holds {} records, not {}", kindName(stored.kind), kindName(kind));
        if (stored.sources.size() != current.size())
            return fmt::format("it was parsed from {} source file(s), the run reads {}", stored.sources.size(), current.size());
        for (std::size_t i = 0; i < current.size(); ++i) {
            const ProductSourceStamp& was = stored.sources[i];
            const ProductSourceStamp& now = current[i];
            if (was.path != now.path)
                return fmt::format("source {} is {} now, {} when cached", i + 1, now.path, was.path);
            if (was.size_bytes != now.size_bytes)
                return fmt::format("{} changed size ({} bytes now, {} when cached)", now.path, now.size_bytes, was.size_bytes);
            if (was.write_time != now.write_time)
                return fmt::format("{} was written again after it was cached", now.path);
            if (was.content_hash != now.content_hash)
                return fmt::format("{} changed content (same size and time)", now.path);
        }
        return {};
    }

    std::filesystem::path ProductDiskCache::fileFor(Kind kind, const std::vector<std::filesystem::path>& sources) const {
        std::string key = kindName(kind);
        for (const auto& s : sources) {
            key += '\n';
            key += s.generic_string();
        }
        return folder_ / fmt::format("{}_{:016x}.bin", kindName(kind), fnv1a(key.data(), key.size()));
    }

    template <class Record>
    bool ProductDiskCache::loadKind(Kind kind, const std::vector<std::filesystem::path>& sources,
                                    std::vector<Record>& out) {
        auto log = log_manager_.getLogger("product_cache");
        const auto file = fileFor(kind, sources);
        std::string bytes;
        std::error_code ec;
        if (!std::filesystem::exists(file, ec) || !readFile(file, bytes)) {
            log->info("Parsed-product cache: no {} file {}; parsing the source", kindName(kind), file.string());
            return false;
        }
        // The last 8 bytes are the checksum of every byte before them.
        if (bytes.size() < sizeof(kMagic) + sizeof(std::uint64_t)) {
            log->warn("Parsed-product cache: {} is truncated ({} bytes); parsing the source", file.string(), bytes.size());
            return false;
        }
        const std::size_t body = bytes.size() - sizeof(std::uint64_t);
        std::uint64_t checksum = 0;
        std::memcpy(&checksum, bytes.data() + body, sizeof(checksum));
        if (checksum != fnv1a(bytes.data(), body)) {
            log->warn("Parsed-product cache: {} fails its checksum (corrupt); parsing the source", file.string());
            return false;
        }

        ByteReader r{ bytes.data(), bytes.data() + body };
        Header stored;
        if (!getHeader(r, stored)) {
            log->warn("Parsed-product cache: {} has no readable header; parsing the source", file.string());
            return false;
        }
        std::vector<ProductSourceStamp> current(sources.size());
        for (std::size_t i = 0; i < sources.size(); ++i) {
            if (!stampSource(sources[i], current[i])) {
                log->warn("Parsed-product cache: source {} cannot be read; parsing it", sources[i].string());
                return false;
            }
        }
        const std::string why = staleReason(stored, kind, current);
        if (!why.empty()) {
            log->info("Parsed-product cache: {} is stale: {}; parsing the source", file.string(), why);
            return false;
        }

        std::vector<Record> records(static_cast<std::size_t>(r.count()));
        for (auto& rec : records) {
            if (!r.ok) break;
            get(r, rec);
        }
        if (!r.ok || r.p != r.end) {
            log->warn("Parsed-product cache: {} holds malformed records; parsing the source", file.string());
            return false;
        }
        out = std::move(records);
        log->info("Parsed-product cache: read {} {} records from {}", out.size(), kindName(kind), file.string());
        return true;
    }

    template <class Record>
    bool ProductDiskCache::storeKind(Kind kind, const std::vector<std::filesystem::path>& sources,
                                     const std::vector<Record>& records) {
        auto log = log_manager_.getLogger("product_cache");
        Header header;
        header.format_version = kFormatVersion;
        header.kind = kind;
        header.sources.resize(sources.size());
        for (std::size_t i = 0; i < sources.size(); ++i) {
            if (!stampSource(sources[i], header.sources[i])) {
                log->warn("Parsed-product cache: source {} cannot be read; {} not cached", sources[i].string(), kindName(kind));
                return false;
            }
        }

        ByteWriter w;
        putHeader(w, header);
        w.u64(records.size());
        for (const auto& rec : records) put(w, rec);
        w.u64(fnv1a(w.bytes.data(), w.bytes.size()));

        const auto file = fileFor(kind, sources);
        std::error_code ec;
        std::filesystem::create_directories(folder_, ec);
        if (ec) {
            log->warn("Parsed-product cache: cannot create {} ({}); {} not cached", folder_.string(), ec.message(), kindName(kind));
            return false;
        }
        // Written whole under a temporary name, then renamed: a reader sees the old file or the new one.
        auto tmp = file;
        tmp += fmt::format(".tmp{}", processId());
        {
            std::ofstream outf(tmp, std::ios::binary | std::ios::trunc);
            outf.write(w.bytes.data(), static_cast<std::streamsize>(w.bytes.size()));
            if (!outf) {
                outf.close();
                std::filesystem::remove(tmp, ec);
                log->warn("Parsed-product cache: cannot write {}; {} not cached", tmp.string(), kindName(kind));
                return false;
            }
        }
        std::filesystem::rename(tmp, file, ec);
        if (ec) {
            const std::string why = ec.message();
            std::filesystem::remove(tmp, ec);
            log->warn("Parsed-product cache: cannot replace {} ({}); left as it was", file.string(), why);
            return false;
        }
        log->info("Parsed-product cache: wrote {} {} records to {}", records.size(), kindName(kind), file.string());
        return true;
    }

    bool ProductDiskCache::load(const std::vector<std::filesystem::path>& sources, std::vector<OrbitData>& out) {
        return loadKind(Kind::Orbits, sources, out);
    }
    bool ProductDiskCache::load(const std::vector<std::filesystem::path>& sources, std::vector<ClockData>& out) {
        return loadKind(Kind::Clocks, sources, out);
    }
    bool ProductDiskCache::load(const std::vector<std::filesystem::path>& sources, std::vector<AntennaData>& out) {
        return loadKind(Kind::Antennas, sources, out);
    }
    bool ProductDiskCache::store(const std::vector<std::filesystem::path>& sources, const std::vector<OrbitData>& records) {
        return storeKind(Kind::Orbits, sources, records);
    }
    bool ProductDiskCache::store(const std::vector<std::filesystem::path>& sources, const std::vector<ClockData>& records) {
        return storeKind(Kind::Clocks, sources, records);
    }
    bool ProductDiskCache::store(const std::vector<std::filesystem::path>& sources, const std::vector<AntennaData>& records) {
        return storeKind(Kind::Antennas, sources, records);
    }

} // namespace GnssProcessor
