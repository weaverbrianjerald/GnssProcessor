#pragma once
/**
 * @file MemoryLines.hpp
 * @brief The comma-separated lines of the saved state's verbatim sections: written with a number's shortest exact form, read field by field.
 *
 * Shared by network/state/StationMemory.cpp, ClockStepMemory.cpp, StationPositionMemory.cpp and StationJointMemory.cpp.
 */

#include <fmt/format.h>

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <ostream>
#include <string>
#include <system_error>
#include <vector>

namespace GnssProcessor::memory_lines {

/// A list of numbers at the end of a line: its length, then the numbers.
inline void putList(std::ostream& os, const std::deque<double>& v) {
    os << ',' << v.size();
    for (const double x : v) os << fmt::format(",{}", x);
}

/// The fields of one comma-separated line (empty fields kept).
inline std::vector<std::string> splitFields(const std::string& line) {
    std::vector<std::string> f;
    std::string cur;
    for (const char c : line) {
        if (c == ',') {
            f.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    f.push_back(cur);
    return f;
}

/// A double read from the whole of @p s, or false: the exact inverse of the writer's shortest form.
inline bool parseExact(const std::string& s, double& out) {
    if (s.empty()) return false;
    const char* first = s.data();
    const char* last = s.data() + s.size();
    const auto r = std::from_chars(first, last, out);
    return r.ec == std::errc() && r.ptr == last && std::isfinite(out);
}

/// An integer read from the whole of @p s through the exact double parser (the writer prints integers as such).
inline bool parseInt(const std::string& s, long long& out) {
    double v = 0.0;
    if (!parseExact(s, v) || v != std::floor(v)) return false;
    out = static_cast<long long>(v);
    return true;
}

/// Numbers as one field: the eight bytes of each, the lowest first, in base64.  Exact, half as long as the shortest digits, and as fast to read
/// as to copy; the long lists of a state are written so.  A list without numbers is the empty field.
inline std::string packed(const std::vector<double>& v) {
    static constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((8 * v.size() + 2) / 3 * 4);
    std::uint32_t bits = 0;
    int           n    = 0;
    const auto add = [&](unsigned char byte) {
        bits = (bits << 8) | byte;
        if (++n < 3) return;
        for (int s = 18; s >= 0; s -= 6) out += kLetters[(bits >> s) & 63u];
        bits = 0;
        n    = 0;
    };
    for (const double x : v) {
        std::uint64_t u = 0;
        std::memcpy(&u, &x, sizeof u);
        for (int k = 0; k < 8; ++k) add(static_cast<unsigned char>(u >> (8 * k)));
    }
    if (n > 0) {
        bits <<= 8 * (3 - n);
        for (int s = 18, k = 0; k < 4; s -= 6, ++k) out += k <= n ? kLetters[(bits >> s) & 63u] : '=';
    }
    return out;
}

/// The reverse of @ref packed; false when the field is not such a list.
inline bool parsePacked(const std::string& s, std::vector<double>& v) {
    v.clear();
    if (s.size() % 4 != 0) return false;
    const std::size_t pad = s.empty() ? 0 : (s[s.size() - 1] == '=' ? 1u : 0u) + (s[s.size() - 2] == '=' ? 1u : 0u);
    const std::size_t bytes = s.size() / 4 * 3 - pad;
    if (bytes % 8 != 0) return false;
    v.reserve(bytes / 8);
    std::uint32_t bits = 0;
    std::uint64_t u    = 0;
    int           n = 0, have = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        int        d = 0;
        if (c >= 'A' && c <= 'Z')      d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+')             d = 62;
        else if (c == '/')             d = 63;
        else if (c != '=' || i + pad < s.size()) return false;
        bits = (bits << 6) | static_cast<std::uint32_t>(d);
        if (++n < 4) continue;
        for (int k = 16; k >= 0; k -= 8) {
            if (8 * v.size() + static_cast<std::size_t>(have) >= bytes) break;
            u |= static_cast<std::uint64_t>((bits >> k) & 255u) << (8 * have);
            if (++have < 8) continue;
            double x = 0.0;
            std::memcpy(&x, &u, sizeof x);
            v.push_back(x);
            u    = 0;
            have = 0;
        }
        bits = 0;
        n    = 0;
    }
    return v.size() == bytes / 8;
}

/// The fields of one line read one after the other; @ref ok turns false at the first that is missing or not what is asked for.
class FieldReader {
public:
    FieldReader(const std::vector<std::string>& f, std::size_t first) : f_(f), k_(first) {}

    std::string text() {
        if (k_ >= f_.size()) { ok = false; return {}; }
        return f_[k_++];
    }
    double number() {
        double v = 0.0;
        if (!parseExact(text(), v)) ok = false;
        return v;
    }
    long long whole() {
        long long v = 0;
        if (!parseInt(text(), v)) ok = false;
        return v;
    }
    bool flag() { return whole() != 0; }
    /// The length of a list whose entries take @p width fields each; 0 when it does not fit into the line.
    std::size_t length(std::size_t width) {
        const long long n = whole();
        if (!ok || n < 0 || static_cast<std::size_t>(n) > (f_.size() - k_) / width) { ok = false; return 0; }
        return static_cast<std::size_t>(n);
    }
    std::deque<double> list() {
        std::deque<double> v(length(1));
        for (double& x : v) x = number();
        return v;
    }
    bool atEnd() const { return ok && k_ == f_.size(); }

    bool ok{true};

private:
    const std::vector<std::string>& f_;
    std::size_t k_;
};

}  // namespace GnssProcessor::memory_lines
