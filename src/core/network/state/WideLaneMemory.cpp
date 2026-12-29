/**
 * @file WideLaneMemory.cpp
 * @brief The wide-lane slip test's memory in the saved state (network/state/WideLaneMemory.hpp).
 */

#include "network/state/WideLaneMemory.hpp"

#include "config/GnssConfig.hpp"
#include "network/state/MemoryLines.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <ostream>
#include <set>
#include <sstream>
#include <utility>

namespace GnssProcessor {

using namespace memory_lines;

namespace {

/// A value that may be none (NaN).
std::string maybe(double v) { return std::isfinite(v) ? fmt::format("{}", v) : std::string("-"); }

double readMaybe(FieldReader& r) {
    const std::string s = r.text();
    double            v = 0.0;
    if (s == "-") return std::numeric_limits<double>::quiet_NaN();
    if (!parseExact(s, v)) r.ok = false;
    return v;
}

std::string joined(const std::set<std::string>& names) {
    std::string out;
    for (const std::string& n : names) out += (out.empty() ? "" : "+") + n;
    return out;
}

std::set<std::string> split(const std::string& text) {
    std::set<std::string> out;
    std::istringstream    is(text);
    for (std::string n; std::getline(is, n, '+');) out.insert(n);
    return out;
}

/// A list of pairs: its length, then <key>,<value> each.
template <class Map, class Put>
void putPairs(std::ostream& os, const Map& m, const Put& put) {
    os << ',' << m.size();
    for (const auto& [key, value] : m) os << ',' << key << ',' << put(value);
}

template <class Map, class Get>
void readPairs(FieldReader& r, Map& m, const Get& get) {
    for (std::size_t n = r.length(2); n > 0 && r.ok; --n) {
        const std::string key = r.text();
        m[key] = get(r);
    }
}

std::size_t readCount(FieldReader& r) {
    const long long n = r.whole();
    if (n < 0) r.ok = false;
    return n < 0 ? 0 : static_cast<std::size_t>(n);
}

bool readWindow(FieldReader& r, std::deque<double>& window) {
    std::vector<double> v;
    if (!parsePacked(r.text(), v) || v.size() > mw::kMwWindowSize) return false;
    window.assign(v.begin(), v.end());
    return true;
}

std::string packedWindow(const std::deque<double>& window) { return packed(std::vector<double>(window.begin(), window.end())); }

void putArc(std::ostream& os, const std::string& station, const std::string& key, const mw::MwArcStats& a) {
    os << fmt::format("MA,{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}", station, key, a.mean, a.M2, a.count, a.mean_lag,
                      a.M2_lag, a.count_lag, a.prev_mw, a.last_epoch_s, a.bia_corrected ? 1 : 0, a.rounded_wl, a.wl_locked ? 1 : 0, a.lambda_wl, a.code1,
                      a.code2, a.last_dev, maybe(a.last_sigma), maybe(a.prev_diff), a.td_confirm_pending ? 1 : 0, a.td_confirm_jump_m, a.td_confirm_pre_mw,
                      a.td_confirm_dev_m, a.td_confirm_thresh_m, a.td_confirm_mode, a.step_epoch_s);
    const std::size_t n = std::min(a.mw_window_size, a.mw_window.size());
    os << fmt::format(",{},{},{},{}\n", packedWindow(a.diff_window), packedWindow(a.td2_window), a.mw_window_head,
                      packed(std::vector<double>(a.mw_window.begin(), a.mw_window.begin() + static_cast<std::ptrdiff_t>(n))));
}

bool readArc(FieldReader& r, mw::MwArcStats& a) {
    a.mean                = r.number();
    a.M2                  = r.number();
    a.count               = readCount(r);
    a.mean_lag            = r.number();
    a.M2_lag              = r.number();
    a.count_lag           = readCount(r);
    a.prev_mw             = r.number();
    a.last_epoch_s        = r.number();
    a.bia_corrected       = r.flag();
    a.rounded_wl          = static_cast<int>(r.whole());
    a.wl_locked           = r.flag();
    a.lambda_wl           = r.number();
    a.code1               = r.text();
    a.code2               = r.text();
    a.last_dev            = r.number();
    a.last_sigma          = readMaybe(r);
    a.prev_diff           = readMaybe(r);
    a.td_confirm_pending  = r.flag();
    a.td_confirm_jump_m   = r.number();
    a.td_confirm_pre_mw   = r.number();
    a.td_confirm_dev_m    = r.number();
    a.td_confirm_thresh_m = r.number();
    a.td_confirm_mode     = static_cast<int>(r.whole());
    a.step_epoch_s        = r.number();
    if (!readWindow(r, a.diff_window) || !readWindow(r, a.td2_window)) return false;
    a.mw_window_head = readCount(r);
    std::vector<double> ring;
    if (!parsePacked(r.text(), ring) || ring.size() > a.mw_window.size() || a.mw_window_head >= a.mw_window.size()) return false;
    std::copy(ring.begin(), ring.end(), a.mw_window.begin());
    a.mw_window_size = ring.size();
    return r.atEnd() && a.M2 >= 0.0;
}

}  // namespace

std::string wideLaneMemorySettings(const GnssConfig& config) {
    const auto& cs = config.getCycleSlipConfig();
    return fmt::format("{},{},{},{},{},{},{}", static_cast<int>(cs.mw_detect_reference), static_cast<int>(cs.mw_td_order), cs.mw_local_window,
                       static_cast<int>(config.getResolvedMwFrequencyMode()), static_cast<int>(config.getResolvedMwChannelMode()),
                       config.getInhouseBiasEstimation() ? 1 : 0, config.networkCycleSlipLliModelledOnly() ? 1 : 0);
}

long long wideLaneMemoryWrite(std::ostream& os, const std::string& station, const MwSlipDetector::Memory& m) {
    const auto number = [](double v) { return fmt::format("{}", v); };
    os << fmt::format("ML,{},{}", station, maybe(m.sigma_global));
    putPairs(os, m.pivots, [](const std::string& sat) { return sat; });
    os << ',' << m.deprioritized.size();
    for (const std::string& sat : m.deprioritized) os << ',' << sat;
    putPairs(os, m.sigma_pair, number);
    putPairs(os, m.sigma_constellation, number);
    putPairs(os, m.taken_phases, joined);
    putPairs(os, m.lli_bands, joined);
    os << ',' << m.lli_mw.size();
    for (const auto& [key, s] : m.lli_mw) os << fmt::format(",{},{},{}", key, s.mw_m, s.epoch_s);
    os << '\n';
    for (const auto& [key, a] : m.arcs) putArc(os, station, key, a);
    for (const auto& [key, d] : m.demoted) os << fmt::format("MD,{},{},{},{},{},{}\n", station, key, d.pre_level_m, d.lambda_wl, d.epoch_s, d.bia_corrected ? 1 : 0);
    for (const auto& [key, b] : m.biases) os << fmt::format("MB,{},{},{},{},{},{}\n", station, key, b.bias_m, b.bias_var_m2, b.commit_count, b.last_update_epoch_s);
    return 1 + static_cast<long long>(m.arcs.size() + m.demoted.size() + m.biases.size());
}

bool isWideLaneMemoryLine(const std::string& tag) { return tag == "ML" || tag == "MA" || tag == "MD" || tag == "MB"; }

bool wideLaneMemoryRead(const std::vector<std::string>& f, MwSlipDetector::Memory& m) {
    if (f.size() < 3 || f[1].empty() || f[2].empty()) return false;
    if (f[0] == "ML") {
        FieldReader            r(f, 2);
        MwSlipDetector::Memory own;
        const auto number = [](FieldReader& x) { return x.number(); };
        const auto names  = [](FieldReader& x) { return split(x.text()); };
        own.sigma_global = readMaybe(r);
        readPairs(r, own.pivots, [](FieldReader& x) { return x.text(); });
        for (std::size_t n = r.length(1); n > 0 && r.ok; --n) own.deprioritized.insert(r.text());
        readPairs(r, own.sigma_pair, number);
        readPairs(r, own.sigma_constellation, number);
        readPairs(r, own.taken_phases, names);
        readPairs(r, own.lli_bands, names);
        for (std::size_t n = r.length(3); n > 0 && r.ok; --n) {
            const std::string key = r.text();
            MwSlipDetector::LliEpochSample& s = own.lli_mw[key];
            s.mw_m    = r.number();
            s.epoch_s = r.number();
        }
        if (!r.atEnd()) return false;
        own.arcs    = std::move(m.arcs);
        own.demoted = std::move(m.demoted);
        own.biases  = std::move(m.biases);
        m = std::move(own);
        return true;
    }
    FieldReader r(f, 3);
    if (f[0] == "MA") {
        mw::MwArcStats a;
        if (!readArc(r, a)) return false;
        m.arcs[f[2]] = std::move(a);
        return true;
    }
    if (f[0] == "MD") {
        mw::DemotedArcLevel d;
        d.pre_level_m   = r.number();
        d.lambda_wl     = r.number();
        d.epoch_s       = r.number();
        d.bia_corrected = r.flag();
        if (r.atEnd()) m.demoted[f[2]] = d;
        return r.atEnd();
    }
    if (f[0] != "MB") return false;
    mw::EstimatedBias b;
    b.bias_m              = r.number();
    b.bias_var_m2         = r.number();
    b.commit_count        = readCount(r);
    b.last_update_epoch_s = r.number();
    if (r.atEnd()) m.biases[f[2]] = b;
    return r.atEnd();
}

}  // namespace GnssProcessor
