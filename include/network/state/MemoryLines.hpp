#pragma once
/**
 * @file MemoryLines.hpp
 * @brief The comma-separated lines of the saved state's verbatim sections: written with a number's shortest exact form, read field by field.
 *
 * Shared by network/state/StationMemory.cpp and network/state/ClockStepMemory.cpp.
 */

#include <fmt/format.h>

#include <charconv>
#include <cmath>
#include <cstddef>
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
