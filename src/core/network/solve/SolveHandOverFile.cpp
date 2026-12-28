/**
 * @file SolveHandOverFile.cpp
 * @brief A hand-over of a finished solve as a file (include/network/solve/SolveHandOverFile.hpp).
 */
#include "network/solve/SolveHandOverFile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include <fmt/format.h>

namespace GnssProcessor {

namespace {

constexpr char kMark[8] = {'G', 'N', 'S', 'S', 'H', 'O', 'V', '\0'};
constexpr std::size_t kHeadBytes = sizeof(kMark) + sizeof(std::uint32_t) + sizeof(std::uint64_t);
constexpr double kWeekS = 604800.0;

std::uint64_t fnv1a(const char* p, std::size_t n) {
    std::uint64_t h = 1469598103934665603ULL;
    for (std::size_t i = 0; i < n; ++i) h = (h ^ static_cast<unsigned char>(p[i])) * 1099511628211ULL;
    return h;
}

/// Gathers the body.
class Writer {
public:
    template <class T>
    void put(const T& v) {
        static_assert(std::is_arithmetic_v<T>);
        const char* p = reinterpret_cast<const char*>(&v);
        bytes_.append(p, sizeof(T));
    }
    void count(std::size_t n) { put(static_cast<std::uint32_t>(n)); }
    void text(const std::string& s) { count(s.size()); bytes_ += s; }
    void sat(const SatId& s) { put(static_cast<std::int32_t>(s.sys)); put(static_cast<std::int32_t>(s.prn)); }
    void signal(const SignalId& s) { put(static_cast<std::int32_t>(s.sys)); put(s.digit); put(s.attribute); }
    void ref(const ParamRef& r) {
        put(static_cast<std::int32_t>(r.kind));
        put(static_cast<std::int32_t>(r.form));
        put(static_cast<std::int32_t>(r.sys));
        sat(r.sat);
        signal(r.signal);
        signal(r.signal_b);
        put(static_cast<std::int32_t>(r.band));
        put(static_cast<std::int32_t>(r.band_b));
        put(static_cast<std::int32_t>(r.glo_slot));
        put(r.axis);
        put(static_cast<std::int32_t>(r.core));
    }
    const std::string& bytes() const { return bytes_; }

private:
    std::string bytes_;
};

/// Takes the body apart; throws when it ends early or a count cannot be right.
class Reader {
public:
    Reader(const char* p, std::size_t n) : p_(p), left_(n) {}
    template <class T>
    T get() {
        static_assert(std::is_arithmetic_v<T>);
        if (left_ < sizeof(T)) throw std::runtime_error("the body ends early");
        T v;
        std::memcpy(&v, p_, sizeof(T));
        p_ += sizeof(T);
        left_ -= sizeof(T);
        return v;
    }
    /// A count of items that take at least @p each bytes.
    std::size_t count(std::size_t each) {
        const std::size_t n = get<std::uint32_t>();
        if (n > left_ / each) throw std::runtime_error("a count is larger than the body");
        return n;
    }
    std::string text() {
        const std::size_t n = count(1);
        std::string s(p_, n);
        p_ += n;
        left_ -= n;
        return s;
    }
    template <class E>
    E kind() { return static_cast<E>(get<std::int32_t>()); }
    SatId sat() {
        SatId s;
        s.sys = kind<System>();
        s.prn = get<std::int32_t>();
        return s;
    }
    SignalId signal() {
        SignalId s;
        s.sys = kind<System>();
        s.digit = get<char>();
        s.attribute = get<char>();
        return s;
    }
    ParamRef ref() {
        ParamRef r;
        r.kind = kind<NetworkParamKind>();
        r.form = kind<ParamForm>();
        r.sys = kind<System>();
        r.sat = sat();
        r.signal = signal();
        r.signal_b = signal();
        r.band = kind<FrequencyBand>();
        r.band_b = kind<FrequencyBand>();
        r.glo_slot = get<std::int32_t>();
        r.axis = get<std::uint8_t>();
        r.core = kind<UserCore>();
        return r;
    }
    std::size_t left() const { return left_; }

private:
    const char* p_;
    std::size_t left_;
};

void putSight(Writer& w, const HandOverSight& s) {
    w.count(s.ref.size());
    for (const ParamRef& r : s.ref) w.ref(r);
    w.count(static_cast<std::size_t>(s.cov.rows()));   // square, or empty
    for (Eigen::Index c = 0; c < s.cov.cols(); ++c)
        for (Eigen::Index r = 0; r < s.cov.rows(); ++r) w.put(s.cov(r, c));
    w.count(s.arcs.size());
    for (const HandOverArc& a : s.arcs) {
        w.signal(a.signal);
        w.put(a.start_s);
        w.put(static_cast<std::uint8_t>(a.released));
    }
    for (const auto* list : {&s.code, &s.phase}) {
        w.count(list->size());
        for (const SignalId& g : *list) w.signal(g);
    }
    w.put(s.windup_cyc);
    w.put(s.windup_s);
}

HandOverSight getSight(Reader& r) {
    HandOverSight s;
    s.ref.resize(r.count(1));
    for (ParamRef& x : s.ref) x = r.ref();
    const std::size_t side = r.count(1);
    if (side * side > r.left() / sizeof(double)) throw std::runtime_error("a matrix is larger than the body");
    const Eigen::Index n = static_cast<Eigen::Index>(side);
    s.cov.resize(n, n);
    for (Eigen::Index c = 0; c < n; ++c)
        for (Eigen::Index k = 0; k < n; ++k) s.cov(k, c) = r.get<double>();
    s.arcs.resize(r.count(1));
    for (HandOverArc& a : s.arcs) {
        a.signal = r.signal();
        a.start_s = r.get<double>();
        a.released = r.get<std::uint8_t>() != 0;
    }
    for (auto* list : {&s.code, &s.phase}) {
        list->resize(r.count(1));
        for (SignalId& g : *list) g = r.signal();
    }
    s.windup_cyc = r.get<double>();
    s.windup_s = r.get<double>();
    return s;
}

std::string bodyOf(const SolveHandOver& h, const std::vector<std::string>& stations) {
    Writer w;
    w.put(h.t_s);
    w.put(h.sigma0);
    w.count(h.shared_label.size());
    for (std::size_t c = 0; c < h.shared_label.size(); ++c) {
        w.text(h.shared_label[c]);
        w.put(h.shared_value[c]);
    }
    w.count(stations.size());
    for (std::size_t i = 0; i < stations.size(); ++i) {
        w.text(stations[i]);
        w.count(h.local[i].size());
        for (const auto& [ref, v] : h.local[i]) {
            w.ref(ref);
            w.put(v.value);
            w.put(v.x_lin);
            w.put(v.sigma);
        }
        w.count(h.sights[i].size());
        for (const auto& [sat, s] : h.sights[i]) {
            w.sat(sat);
            putSight(w, s);
        }
    }
    w.count(h.links.size());
    for (const HandOverLink& l : h.links) {
        w.put(static_cast<std::int32_t>(l.station));
        w.sat(l.sat);
        w.signal(l.signal_1);
        w.signal(l.signal_2);
        w.put(static_cast<std::int64_t>(l.n1));
        w.put(static_cast<std::int64_t>(l.n2));
        w.put(l.decided_s);
    }
    return w.bytes();
}

SolveHandOver fromBody(Reader& r, const std::vector<std::string>& stations, SolveHandOverRead& out) {
    std::unordered_map<std::string, int> own;
    for (std::size_t i = 0; i < stations.size(); ++i) own.emplace(stations[i], static_cast<int>(i));
    SolveHandOver h;
    h.t_s = r.get<double>();
    h.sigma0 = r.get<double>();
    const std::size_t n_shared = r.count(1);
    for (std::size_t c = 0; c < n_shared; ++c) {
        h.shared_label.push_back(r.text());
        h.shared_value.push_back(r.get<double>());
        h.shared_place.emplace(h.shared_label.back(), static_cast<int>(c));
    }
    h.local.resize(stations.size());
    h.sights.resize(stations.size());
    std::vector<int> index_here(r.count(1), -1);
    for (int& here : index_here) {
        const auto it = own.find(r.text());
        if (it != own.end()) here = it->second;
        ++(here >= 0 ? out.stations : out.stations_unknown);
        std::map<ParamRef, HandOverValue, ParamRefLess> local;
        for (std::size_t k = r.count(1); k > 0; --k) {
            const ParamRef ref = r.ref();
            HandOverValue v;
            v.value = r.get<double>();
            v.x_lin = r.get<double>();
            v.sigma = r.get<double>();
            local.emplace(ref, v);
        }
        std::map<SatId, HandOverSight> sights;
        for (std::size_t k = r.count(1); k > 0; --k) {
            const SatId sat = r.sat();
            sights.emplace(sat, getSight(r));
        }
        if (here < 0) continue;
        h.local[static_cast<std::size_t>(here)] = std::move(local);
        h.sights[static_cast<std::size_t>(here)] = std::move(sights);
    }
    for (std::size_t k = r.count(1); k > 0; --k) {
        HandOverLink l;
        const std::int32_t there = r.get<std::int32_t>();
        l.sat = r.sat();
        l.signal_1 = r.signal();
        l.signal_2 = r.signal();
        l.n1 = r.get<std::int64_t>();
        l.n2 = r.get<std::int64_t>();
        l.decided_s = r.get<double>();
        if (there < 0 || static_cast<std::size_t>(there) >= index_here.size()) throw std::runtime_error("a pair of no station");
        l.station = index_here[static_cast<std::size_t>(there)];
        if (l.station >= 0) h.links.push_back(l);
    }
    if (r.left() != 0) throw std::runtime_error("the body is longer than its contents");
    h.valid = true;
    h.complete = true;
    return h;
}

}  // namespace

std::string solveHandOverFileName(double t_s) {
    const long long ms = std::llround(1000.0 * t_s);
    const long long week_ms = static_cast<long long>(1000.0 * kWeekS);
    return fmt::format("hand_over_{}_{:09d}.bin", ms / week_ms, ms % week_ms);
}

std::vector<double> solveHandOverEpochs(const std::filesystem::path& folder) {
    std::vector<double> out;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        long long week = 0, ms = 0;
        int read = 0;
        if (std::sscanf(name.c_str(), "hand_over_%lld_%lld.bin%n", &week, &ms, &read) != 2 || static_cast<std::size_t>(read) != name.size())
            continue;
        out.push_back(kWeekS * static_cast<double>(week) + 1e-3 * static_cast<double>(ms));
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool writeSolveHandOver(const std::filesystem::path& file, const SolveHandOver& hand_over, const std::vector<std::string>& stations,
                        std::string& why) {
    if (!hand_over.valid || !hand_over.complete) { why = "the hand-over is not complete"; return false; }
    if (hand_over.local.size() != stations.size() || hand_over.sights.size() != stations.size()
        || hand_over.shared_label.size() != hand_over.shared_value.size()) {
        why = "the hand-over does not fit the station names";
        return false;
    }
    const std::string body = bodyOf(hand_over, stations);
    const std::uint32_t version = kSolveHandOverFileVersion;
    const std::uint64_t length = body.size(), hash = fnv1a(body.data(), body.size());
    std::filesystem::path part = file;
    part += ".part";
    {
        std::ofstream f(part, std::ios::binary | std::ios::trunc);
        f.write(kMark, sizeof(kMark));
        f.write(reinterpret_cast<const char*>(&version), sizeof(version));
        f.write(reinterpret_cast<const char*>(&length), sizeof(length));
        f.write(body.data(), static_cast<std::streamsize>(body.size()));
        f.write(reinterpret_cast<const char*>(&hash), sizeof(hash));
        f.close();
        if (!f) { why = "could not write " + part.string(); return false; }
    }
    std::error_code ec;
    std::filesystem::rename(part, file, ec);
    if (ec) { why = "could not rename to " + file.string() + ": " + ec.message(); return false; }
    return true;
}

SolveHandOverRead readSolveHandOver(const std::filesystem::path& file, const std::vector<std::string>& stations,
                                    SolveHandOver& hand_over) {
    SolveHandOverRead out;
    std::ifstream f(file, std::ios::binary);
    if (!f) { out.why = "cannot be opened"; return out; }
    const std::string all{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    if (all.size() < kHeadBytes + sizeof(std::uint64_t) || std::memcmp(all.data(), kMark, sizeof(kMark)) != 0) {
        out.why = "not a hand-over file";
        return out;
    }
    std::uint32_t version = 0;
    std::uint64_t length = 0, hash = 0;
    std::memcpy(&version, all.data() + sizeof(kMark), sizeof(version));
    std::memcpy(&length, all.data() + sizeof(kMark) + sizeof(version), sizeof(length));
    if (version != kSolveHandOverFileVersion) {
        out.why = fmt::format("version {} of the layout, this program reads {}", version, kSolveHandOverFileVersion);
        return out;
    }
    if (length != all.size() - kHeadBytes - sizeof(hash)) { out.why = "its length does not fit"; return out; }
    const char* const body = all.data() + kHeadBytes;
    std::memcpy(&hash, body + length, sizeof(hash));
    if (hash != fnv1a(body, static_cast<std::size_t>(length))) { out.why = "its hash does not fit"; return out; }
    try {
        Reader r(body, static_cast<std::size_t>(length));
        SolveHandOver h = fromBody(r, stations, out);
        hand_over = std::move(h);
        out.ok = true;
    } catch (const std::exception& e) {
        out.why = e.what();
        out.stations = out.stations_unknown = 0;
    }
    return out;
}

}  // namespace GnssProcessor
