#include "realtime/NetworkIonoFile.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <string_view>
#include <system_error>
#include <vector>

#include <fmt/format.h>

namespace GnssProcessor {
namespace {

constexpr double kWeekSeconds = 604800.0;

/// Split one CSV line (the network's traces carry no quoted fields) and drop a trailing carriage return.
void splitCsv(const std::string& line, std::vector<std::string>& out) {
    out.clear();
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find(',', start);
        if (pos == std::string::npos) {
            out.emplace_back(line.substr(start));
            break;
        }
        out.emplace_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    if (!out.back().empty() && out.back().back() == '\r') out.back().pop_back();
}

/// A trace opened at its header (comment lines starting with '#' are skipped), with the index of each column.
struct CsvTrace {
    std::ifstream in;
    std::map<std::string, std::size_t> col;
    std::size_t need_width{ 0 };   ///< One past the largest needed column index.

    bool open(const std::string& path, const std::vector<std::string>& needed, std::string& error) {
        in.open(path);
        if (!in) {
            error = "cannot open " + path;
            return false;
        }
        std::string line;
        std::vector<std::string> fields;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            splitCsv(line, fields);
            for (std::size_t i = 0; i < fields.size(); ++i) col[fields[i]] = i;
            break;
        }
        for (const auto& name : needed) {
            const auto it = col.find(name);
            if (it == col.end()) {
                error = path + " has no column '" + name + "'";
                return false;
            }
            need_width = std::max(need_width, it->second + 1);
        }
        return true;
    }
};

/**
 * The lines of the rest of an opened trace, as std::getline gives them: split at '\n', a last line without one
 * still counts, and a final '\n' adds no line.  The trace is read in 4 MB blocks in text mode (CRLF arrives as LF)
 * and only one block is held: the unfinished last line of a block is moved to the front of the buffer and the next
 * block is read after it.  A line is valid until the next call of next().
 */
class TraceLines {
public:
    explicit TraceLines(std::ifstream& in) : in_(in) {}

    bool next(std::string_view& line) {
        for (;;) {
            const char* const b = buf_.data();
            const void* const nl = (end_ > pos_) ? std::memchr(b + pos_, '\n', end_ - pos_) : nullptr;
            if (nl != nullptr) {
                const std::size_t at = static_cast<std::size_t>(static_cast<const char*>(nl) - b);
                line = std::string_view(b + pos_, at - pos_);
                pos_ = at + 1;
                return true;
            }
            if (eof_) {   // the last line, without a newline
                if (pos_ >= end_) return false;
                line = std::string_view(b + pos_, end_ - pos_);
                pos_ = end_;
                return true;
            }
            readBlock();
        }
    }

private:
    static constexpr std::size_t kBlock = std::size_t{1} << 22;

    /// Carry the unfinished line to the front and read the next block after it.  A short read is the end of the
    /// trace (the stream fails on it, so no later read would return anything).
    void readBlock() {
        const std::size_t carry = end_ - pos_;
        if (carry > 0 && pos_ > 0) std::memmove(buf_.data(), buf_.data() + pos_, carry);
        pos_ = 0;
        end_ = carry;
        if (buf_.size() < end_ + kBlock) buf_.resize(end_ + kBlock);
        in_.read(buf_.data() + end_, static_cast<std::streamsize>(kBlock));
        const std::size_t got = static_cast<std::size_t>(in_.gcount());
        end_ += got;
        if (got < kBlock) eof_ = true;
    }

    std::ifstream& in_;
    std::vector<char> buf_;
    std::size_t pos_{ 0 };   ///< Start of the next line in buf_.
    std::size_t end_{ 0 };   ///< One past the last byte read into buf_.
    bool eof_{ false };
};

/// splitCsv on a view: the same fields, the trailing carriage return dropped from the last one.
void splitCsv(std::string_view line, std::vector<std::string_view>& out) {
    out.clear();
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find(',', start);
        if (pos == std::string_view::npos) {
            out.emplace_back(line.substr(start));
            break;
        }
        out.emplace_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    if (!out.back().empty() && out.back().back() == '\r') out.back().remove_suffix(1);
}

/// Parse a number; @p ok is false for an empty or malformed field.
double toDouble(const std::string& s, bool& ok) {
    ok = false;
    if (s.empty()) return 0.0;
    try {
        std::size_t used = 0;
        const double v = std::stod(s, &used);
        ok = used > 0 && std::isfinite(v);
        return v;
    } catch (...) {
        return 0.0;
    }
}

/// toDouble on a view.  std::from_chars takes the plain decimal fields (the whole field consumed, a normal or zero
/// result): it and std::stod both round correctly, so the double and the verdict are the same.  Any other field (a
/// leading space or '+', trailing text, hex, inf, nan, a subnormal or out-of-range value) goes to toDouble itself.
double toDouble(std::string_view s, bool& ok) {
    ok = false;
    if (s.empty()) return 0.0;
    double v = 0.0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec == std::errc{} && ptr == s.data() + s.size() && (v == 0.0 || std::isnormal(v))) {
        ok = true;
        return v;
    }
    return toDouble(std::string(s), ok);
}

/// Continuous GPS seconds of a row's week and time-of-week fields.
bool rowSeconds(const std::vector<std::string_view>& f, std::size_t iw, std::size_t it, double& seconds) {
    bool ok_w = false, ok_t = false;
    const double week = toDouble(f[iw], ok_w);
    const double tow = toDouble(f[it], ok_t);
    seconds = week * kWeekSeconds + tow;
    return ok_w && ok_t;
}

/// One link of the reader's whole-day sets: the epoch key, the receiver as its index among the listed receivers
/// and the satellite as its index among the satellite names met so far.  Each index stands for exactly one name,
/// so two links are equal exactly when their (epoch, receiver name, satellite name) are equal.
struct LinkId {
    std::int64_t epoch = 0;
    int receiver = 0;
    int sat = 0;
    bool operator<(const LinkId& o) const {
        if (epoch != o.epoch) return epoch < o.epoch;
        if (receiver != o.receiver) return receiver < o.receiver;
        return sat < o.sat;
    }
    bool operator==(const LinkId& o) const { return epoch == o.epoch && receiver == o.receiver && sat == o.sat; }
};

/// A pin of one band of a link (the chain trace), the band as its index among the band names met so far.
struct LinkPin {
    LinkId link;
    int band = 0;
    bool operator<(const LinkPin& o) const { return link < o.link || (link == o.link && band < o.band); }
    bool operator==(const LinkPin& o) const { return link == o.link && band == o.band; }
};

/// Names by index: intern gives each distinct name the next index; find gives -1 for a name never interned.
struct NameIndex {
    std::map<std::string, int, std::less<>> index;
    int intern(std::string_view name) {
        const auto it = index.find(name);
        if (it != index.end()) return it->second;
        const int id = static_cast<int>(index.size());
        index.emplace(std::string(name), id);
        return id;
    }
    int find(std::string_view name) const {
        const auto it = index.find(name);
        return it == index.end() ? -1 : it->second;
    }
};

/// Sort and drop repeats: the vector then holds the set of what was pushed, in order, for binary search.
template <class T>
void sortUnique(std::vector<T>& v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
}

}  // namespace

std::int64_t NetworkIonoFile::keyOf(double gps_seconds) {
    return static_cast<std::int64_t>(std::llround(gps_seconds * 10.0));
}

std::optional<bool> networkRanLinkIonoScreen(const std::string& logs_dir) {
    constexpr int kRotatedKept = 3;   // the older files the logger keeps beside the current one (LogManager.cpp)
    for (int age = 0; age <= kRotatedKept; ++age) {
        std::ifstream in(logs_dir + (age == 0 ? std::string("/main_log.log") : fmt::format("/main_log.{}.log", age)));
        if (!in) {
            if (age == 0) return std::nullopt;
            return false;   // the file before this one holds the start of the run
        }
        std::string line;
        while (std::getline(in, line))
            if (line.find("LINK IONOSPHERE SCREEN: every epoch") != std::string::npos) return true;
    }
    return std::nullopt;   // all the files that are kept are there: the start of the run can be gone
}

NetworkIonoFile NetworkIonoFile::read(const std::string& logs_dir, const std::vector<std::string>& stations,
                                      std::string& error) {
    NetworkIonoFile t;
    error.clear();
    t.stations_ = stations;
    // A row is kept when its receiver column names a listed receiver.  (The earlier substring search for any
    // listed name in the whole line was a pre-filter only: a row whose receiver column is a listed name always
    // contains that name, so the exact test alone keeps the same rows.)
    // The whole-day sets hold typed links (see LinkId): the receiver by its index in the listed receivers (the
    // first index of a name listed twice), the satellite and the band by their index in the names met so far.
    std::map<std::string, int, std::less<>> listed;
    for (std::size_t i = 0; i < stations.size(); ++i) listed.emplace(stations[i], static_cast<int>(i));
    NameIndex sats, bands;
    std::vector<LinkId> integer;   // the links with integers at an epoch; sorted and unique once built
    std::vector<LinkPin> pins;     // the chain's pinned bands of each link
    std::vector<std::string_view> f;
    std::string_view line;
    double seconds = 0.0;
    // The listed receiver's index, or -1 for a receiver not listed.
    const auto receiverOf = [&](std::string_view name) {
        const auto it = listed.find(name);
        return it == listed.end() ? -1 : it->second;
    };

    // 1. The ring fix: a held or decided row holds the link's pair at that epoch.
    {
        CsvTrace c;
        if (!c.open(logs_dir + "/network_ring_fix.csv", { "week", "tow", "station", "sat", "state" }, error))
            return {};
        const std::size_t iw = c.col["week"], it = c.col["tow"], ista = c.col["station"], isat = c.col["sat"],
                          istate = c.col["state"];
        TraceLines lines(c.in);
        while (lines.next(line)) {
            if (line.empty() || line[0] == '#') continue;
            splitCsv(line, f);
            if (f.size() < c.need_width) continue;
            const int receiver = receiverOf(f[ista]);
            if (receiver < 0) continue;
            if (f[istate] != "held" && f[istate] != "decided") continue;
            if (!rowSeconds(f, iw, it, seconds)) continue;
            integer.push_back({ keyOf(seconds), receiver, sats.intern(f[isat]) });
            ++t.counts_.ring_fix_rows;
        }
    }
    // 2. The chain: a row with a pin target pins one band of the link; two bands pinned give its integers.
    {
        CsvTrace c;
        if (!c.open(logs_dir + "/network_chain_edges.csv",
                    { "week", "tow", "band", "edge_sta", "edge_sat", "target_cyc" }, error))
            return {};
        const std::size_t iw = c.col["week"], it = c.col["tow"], iband = c.col["band"], ista = c.col["edge_sta"],
                          isat = c.col["edge_sat"], itarget = c.col["target_cyc"];
        TraceLines lines(c.in);
        while (lines.next(line)) {
            if (line.empty() || line[0] == '#') continue;
            splitCsv(line, f);
            if (f.size() < c.need_width) continue;
            const int receiver = receiverOf(f[ista]);
            if (receiver < 0 || f[itarget].empty()) continue;
            if (!rowSeconds(f, iw, it, seconds)) continue;
            pins.push_back({ { keyOf(seconds), receiver, sats.intern(f[isat]) }, bands.intern(f[iband]) });
            ++t.counts_.pin_rows;
        }
    }
    // A link with two or more distinct bands pinned at an epoch has its integers.  After sortUnique the pins of
    // one link are adjacent, one per distinct band.
    sortUnique(pins);
    for (std::size_t i = 0; i < pins.size();) {
        std::size_t j = i + 1;
        while (j < pins.size() && pins[j].link == pins[i].link) ++j;
        if (j - i >= 2) integer.push_back(pins[i].link);
        i = j;
    }
    sortUnique(integer);
    // 3. The slant ionosphere of the listed receivers.
    {
        CsvTrace c;
        if (!c.open(logs_dir + "/network_ionosphere.csv",
                    { "week", "tow", "station", "sat", "elevation_deg", "iono_total_m" }, error))
            return {};
        const std::size_t iw = c.col["week"], it = c.col["tow"], ista = c.col["station"], isat = c.col["sat"],
                          iel = c.col["elevation_deg"], iiono = c.col["iono_total_m"];
        TraceLines lines(c.in);
        while (lines.next(line)) {
            if (line.empty() || line[0] == '#') continue;
            splitCsv(line, f);
            if (f.size() < c.need_width) continue;
            const int receiver = receiverOf(f[ista]);
            if (receiver < 0) continue;
            bool ok_el = false, ok_iono = false;
            const double el = toDouble(f[iel], ok_el);
            const double iono = toDouble(f[iiono], ok_iono);
            if (!ok_el || !ok_iono || !rowSeconds(f, iw, it, seconds)) continue;
            const std::string sta(f[ista]), sat(f[isat]);
            NetworkIonoLink link;
            link.iono_m = iono;
            link.elevation_deg = el;
            const int sat_id = sats.find(sat);   // a satellite in neither trace has no integers
            const LinkId id{ keyOf(seconds), receiver, sat_id };
            link.integer = sat_id >= 0 && std::binary_search(integer.begin(), integer.end(), id);
            t.addLink(seconds, sta, sat, link);
            ++t.counts_.rows;
            if (link.integer) ++t.counts_.rows_integer;
        }
    }
    // 4. The receivers' positions.
    {
        CsvTrace c;
        if (!c.open(logs_dir + "/network_stations.csv", { "station", "ecef_x", "ecef_y", "ecef_z" }, error))
            return {};
        const std::size_t ista = c.col["station"], ix = c.col["ecef_x"], iy = c.col["ecef_y"], iz = c.col["ecef_z"];
        TraceLines lines(c.in);
        while (lines.next(line)) {
            if (line.empty() || line[0] == '#') continue;
            splitCsv(line, f);
            if (f.size() < c.need_width || receiverOf(f[ista]) < 0) continue;
            bool okx = false, oky = false, okz = false;
            const std::array<double, 3> p{ toDouble(f[ix], okx), toDouble(f[iy], oky), toDouble(f[iz], okz) };
            if (okx && oky && okz) t.setPosition(std::string(f[ista]), p);
        }
    }
    for (const auto& s : stations) {
        const bool has_rows = std::any_of(t.epochs_.begin(), t.epochs_.end(),
                                          [&](const auto& e) { return e.second.count(s) > 0; });
        if (!has_rows) {
            error = "receiver " + s + " has no row in " + logs_dir + "/network_ionosphere.csv";
            return {};
        }
    }
    t.counts_.epochs = t.epochs_.size();
    return t;
}

void NetworkIonoFile::addLink(double gps_seconds, const std::string& station, const std::string& sat,
                              const NetworkIonoLink& link) {
    epochs_[keyOf(gps_seconds)][station][sat] = link;
}

void NetworkIonoFile::setPosition(const std::string& station, const std::array<double, 3>& ecef) {
    positions_[station] = ecef;
}

const NetworkIonoEpoch* NetworkIonoFile::epochAt(double gps_seconds) const {
    const std::int64_t k = keyOf(gps_seconds);
    const auto it = epochs_.lower_bound(k - 5);
    if (it == epochs_.end() || it->first > k + 5) return nullptr;
    return &it->second;
}

std::vector<std::pair<double, const NetworkIonoEpoch*>> NetworkIonoFile::epochsBetween(double from, double to) const {
    std::vector<std::pair<double, const NetworkIonoEpoch*>> out;
    const std::int64_t end = keyOf(to) - 5;
    for (auto it = epochs_.lower_bound(keyOf(from) - 5); it != epochs_.end() && it->first < end; ++it)
        out.emplace_back(static_cast<double>(it->first) / 10.0, &it->second);
    return out;
}

bool NetworkIonoFile::position(const std::string& station, std::array<double, 3>& ecef) const {
    const auto it = positions_.find(station);
    if (it == positions_.end()) return false;
    ecef = it->second;
    return true;
}

std::string NetworkIonoFile::runStartLine() const {
    std::string names;
    for (const auto& s : stations_) names += (names.empty() ? "" : " ") + s;
    const double share = counts_.rows > 0 ? 100.0 * static_cast<double>(counts_.rows_integer)
                                                / static_cast<double>(counts_.rows)
                                          : 0.0;
    return fmt::format("Network iono file: receivers {} ({} with a position); {} epochs, {} links, {} with network "
                       "integers ({:.1f} %); ring-fix rows {}, chain pin rows {}",
                       names, positions_.size(), counts_.epochs, counts_.rows, counts_.rows_integer, share,
                       counts_.ring_fix_rows, counts_.pin_rows);
}

}  // namespace GnssProcessor
