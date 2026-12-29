/**
 * @file RingFixSignMemory.cpp
 * @brief The sign statistic of the held links in the saved state (network/ar/RingFixSignMemory.hpp).
 */

#include "network/ar/RingFixSignMemory.hpp"

#include "network/ar/RingFix.hpp"
#include "network/state/MemoryLines.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cstddef>
#include <deque>
#include <sstream>
#include <tuple>
#include <utility>

namespace GnssProcessor {

using namespace memory_lines;

namespace {

/// The times as pieces "first:step:number": a piece goes on while first + k step is the time itself, to the last bit.
std::string timesOf(const std::vector<double>& t) {
    std::string out;
    for (std::size_t i = 0; i < t.size();) {
        const double step = i + 1 < t.size() ? t[i + 1] - t[i] : 0.0;
        std::size_t  n    = 1;
        while (i + n < t.size() && t[i] + static_cast<double>(n) * step == t[i + n]) ++n;
        out += fmt::format("{}{}:{}:{}", out.empty() ? "" : ";", t[i], step, n);
        i += n;
    }
    return out;
}

/// The reverse of @ref timesOf; false when it is malformed.
bool parseTimes(const std::string& text, std::vector<double>& t) {
    constexpr long long kMost = 1'000'000;   // far over an hour at any rate: a damaged number asks for no memory
    t.clear();
    std::istringstream is(text);
    for (std::string piece; std::getline(is, piece, ';');) {
        const std::size_t a = piece.find(':'), b = a == std::string::npos ? a : piece.find(':', a + 1);
        double    first = 0.0, step = 0.0;
        long long n = 0;
        if (b == std::string::npos || !parseExact(piece.substr(0, a), first) || !parseExact(piece.substr(a + 1, b - a - 1), step)
            || !parseInt(piece.substr(b + 1), n) || n < 1 || n > kMost)
            return false;
        for (long long k = 0; k < n; ++k) t.push_back(first + static_cast<double>(k) * step);
    }
    return true;
}

/// Whether the link keeps anything beside its RL line.
bool hasSignFields(const RingFixLink& L) {
    const RingFixLink none{};
    return std::tie(L.barred_until_s, L.barred_n1, L.barred_n2, L.monitor_trigger, L.decided_frac, L.decided_sigma, L.sign_bar, L.sign_pending,
                    L.sign_physical, L.physical_stamp1, L.physical_stamp2)
        != std::tie(none.barred_until_s, none.barred_n1, none.barred_n2, none.monitor_trigger, none.decided_frac, none.decided_sigma, none.sign_bar,
                    none.sign_pending, none.sign_physical, none.physical_stamp1, none.physical_stamp2);
}

bool readLinkFields(FieldReader& r, RingFixLink& L) {
    L.barred_until_s  = r.number();
    L.barred_n1       = r.whole();
    L.barred_n2       = r.whole();
    const long long trigger = r.whole();
    L.decided_frac    = r.number();
    L.decided_sigma   = r.number();
    L.sign_bar        = r.flag();
    L.sign_pending    = r.flag();
    L.sign_physical   = r.flag();
    L.physical_stamp1 = r.number();
    L.physical_stamp2 = r.number();
    if (!r.atEnd() || trigger < 0 || trigger > static_cast<long long>(RingFixMonitorTrigger::Neighbours)) return false;
    L.monitor_trigger = static_cast<RingFixMonitorTrigger>(trigger);
    return true;
}

bool readSignLink(FieldReader& r, RingFixSignLink& L) {
    L.hold_s = r.number();
    L.frac   = r.number();
    L.sigma  = r.number();
    L.run    = static_cast<int>(r.whole());
    L.opened = r.flag();
    std::vector<double> t, b, elev, t_own, mean;
    if (!parseTimes(r.text(), t) || !parsePacked(r.text(), b) || !parsePacked(r.text(), elev) || !parseTimes(r.text(), t_own)) return false;
    const std::string bands = r.text();
    if (!parsePacked(r.text(), mean) || !r.atEnd()) return false;
    if (b.size() != t.size() || elev.size() != t.size() || bands.size() != t_own.size() || mean.size() != t_own.size()) return false;
    for (std::size_t k = 0; k < t.size(); ++k) L.rows.emplace_back(t[k], b[k], elev[k]);
    for (std::size_t k = 0; k < t_own.size(); ++k) {
        const int band = bands[k] - '0';
        if (band < 0 || band >= kRingFixSignBands) return false;
        L.own.emplace_back(t_own[k], band, mean[k]);
    }
    return true;
}

}  // namespace

void ringFixWriteSignMemory(const NetworkRingFix& rf, std::ostream& os) {
    if (!rf.sign_release) return;
    const auto b01 = [](bool v) { return v ? 1 : 0; };
    for (const auto& [id, L] : rf.links)
        if (hasSignFields(L))
            os << fmt::format("RSB,{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}\n", id.station, id.sat, id.sig1, id.sig2, L.barred_until_s, L.barred_n1,
                              L.barred_n2, static_cast<int>(L.monitor_trigger), L.decided_frac, L.decided_sigma, b01(L.sign_bar), b01(L.sign_pending),
                              b01(L.sign_physical), L.physical_stamp1, L.physical_stamp2);
    for (const auto& [id, L] : rf.window.sign.links) {
        std::vector<double> t, b, elev, t_own, mean;
        std::string         bands;
        for (const auto& [time, value, e] : L.rows) { t.push_back(time); b.push_back(value); elev.push_back(e); }
        for (const auto& [time, band, value] : L.own) { t_own.push_back(time); bands += static_cast<char>('0' + band); mean.push_back(value); }
        if (t.empty() && t_own.empty() && L.run == 0 && !L.opened) continue;   // nothing that a new link would not have
        os << fmt::format("RSG,{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}\n", id.station, id.sat, id.sig1, id.sig2, L.hold_s, L.frac, L.sigma, L.run,
                          b01(L.opened), timesOf(t), packed(b), packed(elev), timesOf(t_own), bands, packed(mean));
    }
}

bool ringFixReadSignLine(NetworkRingFix& rf, const std::vector<std::string>& f) {
    if (f.empty() || (f[0] != "RSB" && f[0] != "RSG")) return false;
    if (!rf.sign_release) return true;   // read and dropped
    FieldReader r(f, 1);
    RingFixLinkId id;
    id.station = static_cast<int>(r.whole());
    id.sat     = r.text();
    id.sig1    = r.text();
    id.sig2    = r.text();
    if (!r.ok) return false;
    if (f[0] == "RSB") {
        const auto it = rf.links.find(id);   // its RL line stands before this one
        if (it == rf.links.end()) return false;
        RingFixLink L = it->second;
        if (!readLinkFields(r, L)) return false;
        it->second = std::move(L);
        return true;
    }
    RingFixSignLink L;
    if (!readSignLink(r, L)) return false;
    RingFixSignMonitor& S = rf.window.sign;
    const auto [it, fresh] = S.links.try_emplace(id);
    if (!fresh) return false;
    L.index    = S.next_index++;
    it->second = std::move(L);
    return true;
}

void ringFixSignMemoryDone(NetworkRingFix& rf) {
    RingFixSignMonitor& S = rf.window.sign;
    std::vector<std::tuple<double, int, int, double>> all;   // time, band, link index, |mean|
    for (const auto& [id, L] : S.links)
        for (const auto& [time, band, value] : L.own) all.emplace_back(time, band, L.index, value);
    // By time, for the buffers let their oldest entries go at the front; the epochs' own order of the links is kept.
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return std::get<0>(a) < std::get<0>(b); });
    for (int b = 0; b < kRingFixSignBands; ++b) {
        S.buf[b].clear();
        S.members[b].clear();
    }
    for (const auto& [time, band, index, value] : all) {
        S.buf[band].emplace_back(time, index, value);
        ++S.members[band][index];
    }
}

}  // namespace GnssProcessor
