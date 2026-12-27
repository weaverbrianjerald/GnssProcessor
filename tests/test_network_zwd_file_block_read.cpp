/**
 * @file test_network_zwd_file_block_read.cpp
 * @brief NetworkZwdFile::read, whose network_zwd.csv rows are read from one block as views with std::from_chars
 *        (a token taken only when read whole), against the row loop it replaced (std::getline, fields as strings,
 *        std::stod), carried verbatim below.
 *
 * Each file of a table is read by NetworkZwdFile::read and by the reference loop over the same bytes; the epochs,
 * the row count and every value (station index, wet delay and sigma, compared bit for bit) must be the same.  The
 * table covers:
 *  - tokens: plain decimals of both signs, negative zero, exponents, a leading space or '+', trailing text, hex,
 *    inf, nan, subnormal and out-of-range values, empty fields, long digit strings, the largest and the smallest
 *    normal double;
 *  - lines: LF, CRLF, a carriage return before CRLF, comment and empty lines, short rows, extra columns, a last line
 *    with and without its newline, the header's columns in another order;
 *  - stations: the excluded station, a station without a position, a station not in network_stations.csv, a sigma
 *    of zero or below;
 *  - a file larger than the 4 MiB read block.
 *
 * Suite NetworkZwdFileBlockRead is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "realtime/NetworkZwdPrior.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <tuple>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

// ---- The row loop at 39d3899, verbatim (helpers prefixed ref) ---------------------------------------------------

constexpr double kZwdWeekSeconds = 604800.0;

/// Split one CSV line (the network's traces carry no quoted fields) and drop a trailing carriage return.
void refSplitCsv(const std::string& line, std::vector<std::string>& out) {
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

/// Parse a number; @p ok is false for an empty or malformed field.
double refToDouble(const std::string& s, bool& ok) {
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

/// One value as the reference keeps it.
struct RefValue {
    std::size_t station;   ///< Index into the table's stations.
    double z;              ///< Wet delay (m).
    double s;              ///< Sigma (m).
};

/// The reference read of network_zwd.csv: the header by std::getline, then the 39d3899 row loop.  The station
/// index is built from the table's stations as read() builds it.
std::map<std::int64_t, std::vector<RefValue>> referenceRows(const std::string& path,
                                                            const std::vector<NetworkZwdStation>& stations,
                                                            std::size_t& rows) {
    std::map<std::int64_t, std::vector<RefValue>> epochs;
    rows = 0;
    std::map<std::string, std::size_t> index;
    for (std::size_t i = 0; i < stations.size(); ++i) index[stations[i].name] = i;
    std::ifstream in(path);
    std::map<std::string, std::size_t> col;
    std::string line;
    std::vector<std::string> f;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        refSplitCsv(line, f);
        for (std::size_t i = 0; i < f.size(); ++i) col[f[i]] = i;
        break;
    }
    const std::size_t iw = col["week"], it = col["tow"], is = col["station"], iz = col["zwd_m"],
                      isd = col["std_m"];
    const std::size_t width = std::max({ iw, it, is, iz, isd }) + 1;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        refSplitCsv(line, f);
        if (f.size() < width) continue;
        const auto st = index.find(f[is]);
        if (st == index.end()) continue;   // the excluded station, or one without a position
        bool ow = false, ot = false, oz = false, os = false;
        const double seconds = refToDouble(f[iw], ow) * kZwdWeekSeconds + refToDouble(f[it], ot);
        const double z = refToDouble(f[iz], oz), s = refToDouble(f[isd], os);
        if (!(ow && ot && oz && os) || !(s > 0.0)) continue;
        epochs[static_cast<std::int64_t>(std::llround(seconds * 10.0))].push_back({ st->second, z, s });
        ++rows;
    }
    return epochs;
}

// ---- The table ----------------------------------------------------------------------------------------------------

/// A fixed linear congruential sequence, so every file is the same on every run.
struct Lcg {
    std::uint64_t s;   ///< The state.
    /// The next index below @p n.
    std::size_t pick(std::size_t n) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<std::size_t>((s >> 33) % n);
    }
};

/// Value tokens: mostly plain decimals, then every form that from_chars must hand to std::stod.
const std::vector<std::string>& valueTokens() {
    static const std::vector<std::string> v = {
        "0.123456", "0.087", "0.2105", "1.5e-2", "2E-1", "0.0123456789012345678901", "-0.05", "0", "-0", "0.0",
        ".5", "5.", "-.5", "00012.5", "123456789012345678901234567890", "1.7976931348623157e308",
        "2.2250738585072014e-308", " 0.1", "+0.2", "0.3abc", "0.4 ", "0x1p-3", "inf", "-inf", "nan", "NaN",
        "4.9e-324", "1e-310", "1e400", "-1e400", "", "e5", "-", "1e", "0.1.2" };
    return v;
}

/// Week tokens.
const std::vector<std::string>& weekTokens() {
    static const std::vector<std::string> v = { "2420", "2420", "2420", "2420.0", "2.42e3", " 2420", "+2420",
                                                "2420x", "", "2421" };
    return v;
}

/// Time-of-week tokens: the 30 s grid and the forms around it.
std::string towToken(Lcg& g) {
    static const std::vector<std::string> odd = { "-0", "97200.04", "97199.96", "1e400", "nan", " 97200",
                                                  "+97230.000", "97230.000\r", "" };
    if (g.pick(6) == 0) return odd[g.pick(odd.size())];
    const int k = static_cast<int>(g.pick(40));
    return std::to_string(97200 + 30 * k) + ".000";
}

/// Station names: listed, excluded, without a position and unknown.
const std::vector<std::string>& stationNames() {
    static const std::vector<std::string> v = { "AAAA00USA", "BBBB00USA", "CCCC00USA", "DDDD00USA", "AAAA00USA",
                                                "USER00USA", "NOPOS0USA", "ZZZZ00USA", "aaaa00usa", "" };
    return v;
}

/// Write network_stations.csv: four stations with positions, the user, one with an unreadable position.
void writeStations(const fs::path& dir) {
    std::ofstream o(dir / "network_stations.csv", std::ios::binary);
    o << "station,role,ecef_x,ecef_y,ecef_z,phase_tracking\n"
      << "AAAA00USA,network,-2496289.0,-3853100.0,4448946.0,G:L1C L2W\n"
      << "BBBB00USA,network,-2516289.0,-3843100.0,4448346.0,G:L1C L2W\n"
      << "CCCC00USA,network,-2486289.0,-3863100.0,4442946.0,G:L1C L2W\n"
      << "USER00USA,user,-2500289.0,-3851100.0,4446946.0,G:L1C L2W\n"
      << "NOPOS0USA,network,abc,-3851100.0,4446946.0,G:L1C L2W\n"
      << "DDDD00USA,network,-2506289.0,-3833100.0,4458946.0,G:L1C L2W\n";
}

/// The form of one network_zwd.csv of the table.
struct ZwdForm {
    const char* name;                ///< The case.
    std::vector<std::string> cols;   ///< The header's columns in order.
    const char* eol;                 ///< The line end of most lines.
    bool last_newline;               ///< The last line ends with a newline.
    std::size_t rows;                ///< Data lines written.
    std::uint64_t seed;              ///< The sequence's seed.
};

/// Write network_zwd.csv in @p form.
void writeZwd(const fs::path& dir, const ZwdForm& form) {
    Lcg g{ form.seed };
    std::string text = "# a comment before the header\n";
    for (std::size_t i = 0; i < form.cols.size(); ++i) text += (i ? "," : "") + form.cols[i];
    text += form.eol;
    for (std::size_t r = 0; r < form.rows; ++r) {
        const std::size_t kind = g.pick(40);
        std::string line;
        if (kind == 0) line = "# comment";
        else if (kind == 1) line = "";
        else if (kind == 2) line = "2420,97200.000,AAAA00USA";   // short
        else {
            for (std::size_t i = 0; i < form.cols.size(); ++i) {
                const std::string& c = form.cols[i];
                std::string v;
                if (c == "week") v = weekTokens()[g.pick(weekTokens().size())];
                else if (c == "tow") v = towToken(g);
                else if (c == "station") v = stationNames()[g.pick(stationNames().size())];
                else if (c == "zwd_m" || c == "std_m")
                    v = g.pick(3) ? valueTokens()[g.pick(7)] : valueTokens()[g.pick(valueTokens().size())];
                else v = "x";
                line += (i ? "," : "") + v;
            }
        }
        const bool last = r + 1 == form.rows;
        const std::size_t e = g.pick(10);
        const std::string eol = e == 0 ? "\r\r\n" : e == 1 ? "\n" : form.eol;
        text += line;
        if (!last || form.last_newline) text += eol;
    }
    std::ofstream(dir / "network_zwd.csv", std::ios::binary) << text;
}

/// The bits of a double (negative zero and NaN payloads compared exactly).
std::uint64_t bits(double v) {
    std::uint64_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return b;
}

/// Read @p dir both ways and compare.
void expectSameAsReference(const fs::path& dir, const std::string& what) {
    std::string error;
    const NetworkZwdFile t = NetworkZwdFile::read(dir.string(), "USER00USA", error);
    std::size_t ref_rows = 0;
    const auto ref = referenceRows((dir / "network_zwd.csv").string(), t.stations(), ref_rows);
    if (ref.empty()) {
        EXPECT_FALSE(error.empty()) << what;
        return;
    }
    ASSERT_TRUE(error.empty()) << what << ": " << error;
    EXPECT_EQ(t.rowCount(), ref_rows) << what;
    EXPECT_EQ(t.epochCount(), ref.size()) << what;
    for (const auto& [key, values] : ref) {
        const std::vector<NetworkZwdValue>* got = t.epoch(static_cast<double>(key) / 10.0);
        ASSERT_NE(got, nullptr) << what << " key " << key;
        ASSERT_EQ(got->size(), values.size()) << what << " key " << key;
        for (std::size_t i = 0; i < values.size(); ++i) {
            EXPECT_EQ((*got)[i].station, values[i].station) << what << " key " << key << " row " << i;
            EXPECT_EQ(bits((*got)[i].zwd_m), bits(values[i].z)) << what << " key " << key << " row " << i;
            EXPECT_EQ(bits((*got)[i].sigma_m), bits(values[i].s)) << what << " key " << key << " row " << i;
        }
    }
}

}  // namespace

TEST(NetworkZwdFileBlockRead, EveryFileOfTheTableReadsAsTheReference) {
    const std::vector<std::string> plain = { "week", "tow", "station", "zwd_m", "std_m" };
    const std::vector<std::string> other = { "std_m", "extra", "station", "tow", "zwd_m", "week", "more" };
    const std::vector<ZwdForm> forms = {
        { "LF", plain, "\n", true, 4000, 1u },
        { "CRLF, last line without newline", plain, "\r\n", false, 4000, 2u },
        { "columns in another order, extra columns", other, "\r\n", true, 4000, 3u },
        { "LF, last line without newline", other, "\n", false, 4000, 4u },
        { "one row", plain, "\n", false, 1, 5u },
        { "header only", plain, "\n", true, 0, 6u },
    };
    for (const ZwdForm& form : forms) {
        const fs::path dir = fs::temp_directory_path() / ("zwd_block_read_test_" + std::to_string(form.seed));
        fs::remove_all(dir);
        fs::create_directories(dir);
        writeStations(dir);
        writeZwd(dir, form);
        expectSameAsReference(dir, form.name);
        fs::remove_all(dir);
    }
}

TEST(NetworkZwdFileBlockRead, AFileLargerThanTheReadBlock) {
    // About 6 MB: rows cross the 4 MiB block boundary.
    const fs::path dir = fs::temp_directory_path() / "zwd_block_read_test_large";
    fs::remove_all(dir);
    fs::create_directories(dir);
    writeStations(dir);
    writeZwd(dir, { "large", { "week", "tow", "station", "zwd_m", "std_m" }, "\r\n", true, 160000, 7u });
    ASSERT_GT(fs::file_size(dir / "network_zwd.csv"), std::uintmax_t{ 4u } << 20);
    expectSameAsReference(dir, "large");
    fs::remove_all(dir);
}
