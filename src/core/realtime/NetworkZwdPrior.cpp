#include "realtime/NetworkZwdPrior.hpp"

#include "math/Coordinates.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <set>
#include <string_view>
#include <system_error>

#include <fmt/format.h>

namespace GnssProcessor {
namespace {

constexpr double kZwdWeekSeconds = 604800.0;
constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();

/// Split one CSV line (the network's traces carry no quoted fields) and drop a trailing carriage return.
void zwdSplitCsv(const std::string& line, std::vector<std::string>& out) {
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
double zwdToDouble(const std::string& s, bool& ok) {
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

/// zwdSplitCsv on a view: the same fields, the trailing carriage return dropped from the last one.
void zwdSplitCsv(std::string_view line, std::vector<std::string_view>& out) {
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

/// zwdToDouble on a view.  std::from_chars takes a field only when it reads the whole field to a normal or zero
/// result: it and std::stod both round correctly, so the double and the verdict are the same.  Any other field (a
/// leading space or '+', trailing text, hex, inf, nan, a subnormal or out-of-range value) goes to zwdToDouble
/// itself.
double zwdToDouble(std::string_view s, bool& ok) {
    ok = false;
    if (s.empty()) return 0.0;
    double v = 0.0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec == std::errc{} && ptr == s.data() + s.size() && (v == 0.0 || std::isnormal(v))) {
        ok = true;
        return v;
    }
    return zwdToDouble(std::string(s), ok);
}

/// The rest of an opened CSV, read in large blocks.  Text mode, as std::getline read it (CRLF arrives as LF).
std::string zwdReadRest(std::ifstream& in) {
    constexpr std::size_t kBlock = std::size_t{1} << 22;
    std::string buf;
    std::vector<char> block(kBlock);
    while (in.read(block.data(), static_cast<std::streamsize>(kBlock)) || in.gcount() > 0)
        buf.append(block.data(), static_cast<std::size_t>(in.gcount()));
    return buf;
}

/// The lines of a block as std::getline gives them: split at '\n', a last line without one still counts, and a
/// final '\n' adds no line.
struct ZwdBlockLines {
    const std::string& buf;   ///< The block.
    std::size_t pos{ 0 };     ///< The start of the next line.

    /// The next line in @p line; false after the last.
    bool next(std::string_view& line) {
        if (pos >= buf.size()) return false;
        const std::size_t nl = buf.find('\n', pos);
        const std::size_t end = (nl == std::string::npos) ? buf.size() : nl;
        line = std::string_view(buf).substr(pos, end - pos);
        pos = (nl == std::string::npos) ? buf.size() : nl + 1;
        return true;
    }
};

/// Open a CSV at its header and map each needed column to its index.
bool openCsv(const std::string& path, const std::vector<std::string>& needed, std::ifstream& in,
             std::map<std::string, std::size_t>& col, std::string& error) {
    in.open(path);
    if (!in) {
        error = "cannot open " + path;
        return false;
    }
    std::string line;
    std::vector<std::string> fields;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        zwdSplitCsv(line, fields);
        for (std::size_t i = 0; i < fields.size(); ++i) col[fields[i]] = i;
        break;
    }
    for (const auto& name : needed)
        if (!col.count(name)) {
            error = path + " has no column '" + name + "'";
            return false;
        }
    return true;
}

double planeDistanceKm(const NetworkZwdStation& a, const NetworkZwdStation& b) {
    return std::hypot(a.e_km - b.e_km, a.n_km - b.n_km);
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// The table
// ---------------------------------------------------------------------------------------------------------------

std::int64_t NetworkZwdFile::keyOf(double gps_seconds) {
    return static_cast<std::int64_t>(std::llround(gps_seconds * 10.0));
}

void NetworkZwdFile::setStations(const std::vector<std::pair<std::string, Eigen::Vector3d>>& stations_ecef) {
    setFrame(stations_ecef);
    index_.clear();
    for (std::size_t i = 0; i < stations_.size(); ++i) index_[stations_[i].name] = i;
    epochs_.clear();
    rows_ = 0;
}

std::vector<std::string> NetworkZwdFile::stationNames() const {
    std::vector<std::string> out;
    out.reserve(stations_.size());
    for (const auto& s : stations_) out.push_back(s.name);
    return out;
}

bool NetworkZwdFile::addRow(double gps_seconds, std::string_view station, double zwd_m, double sigma_m) {
    const auto st = index_.find(station);
    if (st == index_.end() || !(sigma_m > 0.0)) return false;   // the excluded station, one without a position
    epochs_[keyOf(gps_seconds)].push_back({ st->second, zwd_m, sigma_m });
    ++rows_;
    return true;
}

void NetworkZwdFile::setFrame(const std::vector<std::pair<std::string, Eigen::Vector3d>>& stations_ecef) {
    centroid_.setZero();
    for (const auto& [name, x] : stations_ecef) centroid_ += x;
    if (!stations_ecef.empty()) centroid_ /= static_cast<double>(stations_ecef.size());
    const auto llh = Coordinates::ecefToLlh(centroid_);
    lat0_ = llh.lat_rad;
    lon0_ = llh.lon_rad;
    stations_.clear();
    for (const auto& [name, x] : stations_ecef) {
        NetworkZwdStation s = project(x);
        s.name = name;
        stations_.push_back(s);
    }
}

NetworkZwdStation NetworkZwdFile::project(const Eigen::Vector3d& ecef) const {
    const Eigen::Vector3d d = ecef - centroid_;
    const double sl = std::sin(lon0_), cl = std::cos(lon0_), sp = std::sin(lat0_), cp = std::cos(lat0_);
    NetworkZwdStation s;
    s.e_km = (-sl * d.x() + cl * d.y()) / 1e3;
    s.n_km = (-sp * cl * d.x() - sp * sl * d.y() + cp * d.z()) / 1e3;
    s.h_km = Coordinates::ecefToLlh(ecef).h_m / 1e3;
    return s;
}

NetworkZwdFile NetworkZwdFile::read(const std::string& logs_dir, const std::string& exclude_station,
                                    std::string& error) {
    NetworkZwdFile t;
    error.clear();
    std::vector<std::pair<std::string, Eigen::Vector3d>> ecef;
    std::vector<std::string> f;
    std::string line;
    {
        std::ifstream in;
        std::map<std::string, std::size_t> col;
        if (!openCsv(logs_dir + "/network_stations.csv", { "station", "ecef_x", "ecef_y", "ecef_z" }, in, col, error))
            return {};
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            zwdSplitCsv(line, f);
            if (f.size() <= std::max({ col["station"], col["ecef_x"], col["ecef_y"], col["ecef_z"] })) continue;
            if (f[col["station"]] == exclude_station) continue;
            bool ox = false, oy = false, oz = false;
            const Eigen::Vector3d x(zwdToDouble(f[col["ecef_x"]], ox), zwdToDouble(f[col["ecef_y"]], oy),
                                    zwdToDouble(f[col["ecef_z"]], oz));
            if (ox && oy && oz) ecef.emplace_back(f[col["station"]], x);
        }
    }
    if (ecef.empty()) {
        error = logs_dir + "/network_stations.csv lists no station";
        return {};
    }
    t.setStations(ecef);
    {
        std::ifstream in;
        std::map<std::string, std::size_t> col;
        if (!openCsv(logs_dir + "/network_zwd.csv", { "week", "tow", "station", "zwd_m", "std_m" }, in, col, error))
            return {};
        const std::size_t iw = col["week"], it = col["tow"], is = col["station"], iz = col["zwd_m"],
                          isd = col["std_m"];
        const std::size_t width = std::max({ iw, it, is, iz, isd }) + 1;
        // The rows are read from one block as views (the same lines, fields and doubles as std::getline,
        // zwdSplitCsv and std::stod gave).
        const std::string rest = zwdReadRest(in);
        ZwdBlockLines lines{ rest };
        std::vector<std::string_view> fv;
        std::string_view row;
        while (lines.next(row)) {
            if (row.empty() || row[0] == '#') continue;
            zwdSplitCsv(row, fv);
            if (fv.size() < width) continue;
            bool ow = false, ot = false, oz = false, os = false;
            const double seconds = zwdToDouble(fv[iw], ow) * kZwdWeekSeconds + zwdToDouble(fv[it], ot);
            const double z = zwdToDouble(fv[iz], oz), s = zwdToDouble(fv[isd], os);
            if (!(ow && ot && oz && os)) continue;
            t.addRow(seconds, fv[is], z, s);   // the excluded station, one without a position, sigma not above 0: no row
        }
    }
    if (t.epochs_.empty()) {
        error = logs_dir + "/network_zwd.csv has no row for the listed stations";
        return {};
    }
    return t;
}

NetworkZwdFile NetworkZwdFile::fromRows(
    const std::vector<std::pair<std::string, Eigen::Vector3d>>& stations_ecef,
    const std::map<double, std::vector<std::tuple<std::string, double, double>>>& rows) {
    NetworkZwdFile t;
    t.setStations(stations_ecef);
    for (const auto& [seconds, values] : rows)
        for (const auto& [name, z, s] : values) {
            t.epochs_[keyOf(seconds)].push_back({ t.index_.at(name), z, s });   // as given (tests), no check
            ++t.rows_;
        }
    return t;
}

const std::vector<NetworkZwdValue>* NetworkZwdFile::epoch(double gps_seconds) const {
    const auto it = epochs_.find(keyOf(gps_seconds));
    return it == epochs_.end() ? nullptr : &it->second;
}

std::vector<std::pair<double, const std::vector<NetworkZwdValue>*>> NetworkZwdFile::epochsBetween(double from,
                                                                                               double to) const {
    std::vector<std::pair<double, const std::vector<NetworkZwdValue>*>> out;
    for (auto it = epochs_.lower_bound(keyOf(from)); it != epochs_.end() && it->first < keyOf(to); ++it)
        out.emplace_back(static_cast<double>(it->first) / 10.0, &it->second);
    return out;
}

std::vector<const std::vector<NetworkZwdValue>*> NetworkZwdFile::epochsBefore(double gps_seconds, int n) const {
    std::vector<const std::vector<NetworkZwdValue>*> out;
    auto it = epochs_.lower_bound(keyOf(gps_seconds));
    while (static_cast<int>(out.size()) < n && it != epochs_.begin()) {
        --it;
        out.push_back(&it->second);
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// The interpolation
// ---------------------------------------------------------------------------------------------------------------

bool zwdHeightSlope(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values, std::size_t exclude,
                    double& d) {
    Eigen::Matrix4d N = Eigen::Matrix4d::Zero();
    Eigen::Vector4d b = Eigen::Vector4d::Zero();
    int used = 0;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i == exclude) continue;
        const auto& v = values[i];
        const auto& s = file.stations()[v.station];
        const double z = std::max(v.zwd_m, 1e-3);
        const double w = (z / v.sigma_m) * (z / v.sigma_m);
        const Eigen::Vector4d a(1.0, s.e_km, s.n_km, s.h_km);
        N += w * a * a.transpose();
        b += w * a * std::log(z);
        ++used;
    }
    if (used < 8) return false;
    const Eigen::FullPivLU<Eigen::Matrix4d> lu(N);
    if (!lu.isInvertible()) return false;
    d = lu.solve(b)(3);
    return std::isfinite(d);
}

std::vector<std::size_t> zwdNearestThree(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values,
                                         const NetworkZwdStation& point, std::size_t exclude) {
    std::vector<std::size_t> idx;
    for (std::size_t i = 0; i < values.size(); ++i)
        if (i != exclude) idx.push_back(i);
    std::stable_sort(idx.begin(), idx.end(), [&](std::size_t a, std::size_t b) {
        return planeDistanceKm(file.stations()[values[a].station], point)
             < planeDistanceKm(file.stations()[values[b].station], point);
    });
    if (idx.size() > 3) idx.resize(3);
    return idx;
}

double zwdInterpolate(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values,
                      const std::vector<std::size_t>& chosen, const NetworkZwdStation& point, double d) {
    double sw = 0.0, swz = 0.0;
    for (const std::size_t i : chosen) {
        const auto& s = file.stations()[values[i].station];
        const double dist = std::max(planeDistanceKm(s, point), 1.0);
        const double w = 1.0 / (dist * dist);
        sw += w;
        swz += w * values[i].zwd_m * std::exp(d * (point.h_km - s.h_km));
    }
    return swz / sw;
}

ZwdSeedSigma zwdSeedSigma(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values,
                          const std::vector<std::size_t>& chosen, const NetworkZwdStation& point, double d,
                          const ZwdSigmaRule& rule) {
    double sw = 0.0;
    for (const std::size_t i : chosen) {
        const double dist = std::max(planeDistanceKm(file.stations()[values[i].station], point), 1.0);
        sw += 1.0 / (dist * dist);
    }
    ZwdSeedSigma out;
    double lever = 0.0;
    for (const std::size_t i : chosen) {
        const auto& s = file.stations()[values[i].station];
        const double dist = std::max(planeDistanceKm(s, point), 1.0);
        const double w = (1.0 / (dist * dist)) / sw;
        const double dh = point.h_km - s.h_km;
        out.d_km += w * dist;
        lever += w * values[i].zwd_m * std::exp(d * dh) * dh;
    }
    out.lever_m_km = std::abs(lever);
    out.bin = static_cast<std::size_t>(
        std::upper_bound(rule.bins_km.begin(), rule.bins_km.end(), out.d_km) - rule.bins_km.begin());
    out.s_d_m = rule.bins_m.at(out.bin);
    out.s_h_m = out.lever_m_km * rule.slope_sd_per_km;
    out.sigma_m = std::hypot(out.s_d_m, out.s_h_m);
    return out;
}

bool zwdOwnResidual(const NetworkZwdFile& file, const std::vector<NetworkZwdValue>& values, std::size_t k,
                    double& residual) {
    double d = 0.0;
    if (!zwdHeightSlope(file, values, k, d)) return false;
    const NetworkZwdStation& self = file.stations()[values[k].station];
    const auto near = zwdNearestThree(file, values, self, k);
    if (near.empty()) return false;
    residual = values[k].zwd_m - zwdInterpolate(file, values, near, self, d);
    return true;
}

ZwdTroposphere readZwdTroposphere(const std::string& logs_dir, std::string& error) {
    ZwdTroposphere t;
    error.clear();
    const std::string path = logs_dir + "/gnss_config.log";
    std::ifstream in(path);
    if (!in) {
        error = "cannot open " + path;
        return {};
    }
    const auto field = [](const std::string& line, const std::string& key) {
        const std::size_t p = line.find(key);
        if (p == std::string::npos) return std::string{};
        const std::size_t b = p + key.size();
        const std::size_t e = line.find_first_of(", \r\n", b);
        return line.substr(b, e == std::string::npos ? std::string::npos : e - b);
    };
    std::string line;
    std::string toggles;   // the older line's value: the single receiver's key
    while (std::getline(in, line)) {
        if (t.apriori.empty() && line.find("Troposphere a priori: source=") != std::string::npos) {
            t.apriori = field(line, "source=");
            t.mapping = field(line, "mapping=");
        }
        if (t.gradients.empty() && line.find("Network stations: tropo_grad=") != std::string::npos)
            t.gradients = field(line, "tropo_grad=");
        if (toggles.empty() && line.find("Toggles: tropo_grad=") != std::string::npos)
            toggles = field(line, "tropo_grad=");
    }
    if (!t.gradients.empty()) {
        t.gradients_from = "the 'Network stations: tropo_grad=' line of " + path;
    } else if (!toggles.empty()) {
        t.gradients = toggles;
        t.gradients_from = "the 'Toggles: tropo_grad=' line of " + path
                           + " (an older log: the single receiver's key, not the stations')";
    }
    if (t.apriori.empty() || t.mapping.empty())
        error = path + " has no 'Troposphere a priori: source=..., mapping=...' line";
    else if (t.gradients.empty())
        error = path + " has no 'Network stations: tropo_grad=...' line nor 'Toggles: tropo_grad=...' line";
    if (!error.empty()) return {};
    return t;
}

std::string zwdPostureRefusal(const ZwdTroposphere& network, const ZwdTroposphere& user, const std::string& logs_dir) {
    return zwdPostureRefusalAt(network, user, logs_dir + "/gnss_config.log");
}

std::string zwdPostureRefusalAt(const ZwdTroposphere& network, const ZwdTroposphere& user, const std::string& where) {
    if (network.apriori == user.apriori && network.mapping == user.mapping) return {};
    return fmt::format(
        "network.closed_loop.zwd_prior: the network run's troposphere posture (a priori {}, mapping {}, gradients {}; "
        "{}) differs from the user's (a priori {}, mapping {}, gradients {}) in its a priori model or mapping function",
        network.apriori, network.mapping, network.gradients, where, user.apriori, user.mapping, user.gradients);
}

ZwdPostureCheck zwdPostureCheck(const ZwdTroposphere& network, const ZwdTroposphere& user, const std::string& where) {
    ZwdPostureCheck c;
    c.refusal = zwdPostureRefusalAt(network, user, where);
    if (!c.refusal.empty()) return c;
    const std::string& from = network.gradients_from.empty() ? where : network.gradients_from;
    c.gradients_differ = network.gradients != user.gradients;
    if (c.gradients_differ)
        c.line = fmt::format("troposphere posture a priori {}, mapping {} (equal); gradients: network {}, user {}: "
                             "accepted, the seed is the zenith value (the network's gradients from {})",
                             user.apriori, user.mapping, network.gradients, user.gradients, from);
    else
        c.line = fmt::format("troposphere posture a priori {}, mapping {}, gradients {} (equal; the network's "
                             "gradients from {})",
                             user.apriori, user.mapping, user.gradients, from);
    return c;
}

// ---------------------------------------------------------------------------------------------------------------
// The seed
// ---------------------------------------------------------------------------------------------------------------

void NetworkZwdPrior::setup(NetworkZwdFile file, const Eigen::Vector3d& user_ecef, const ZwdPriorSettings& settings) {
    file_ = std::move(file);
    settings_ = settings;
    user_ = file_.project(user_ecef);
    user_.name = "user";
    nearest_km_ = std::numeric_limits<double>::infinity();
    for (const auto& s : file_.stations()) {
        const double dist = planeDistanceKm(s, user_);
        if (dist < nearest_km_) {
            nearest_km_ = dist;
            nearest_name_ = s.name;
        }
    }
    counters_.outside = !(nearest_km_ <= settings_.max_km);
    if (settings_.rule.distance_height) counters_.seeds_by_bin.assign(settings_.rule.bins_km.size() + 1, 0);
}

std::optional<double> NetworkZwdPrior::valueAt(double gps_seconds) const {
    const std::vector<NetworkZwdValue>* values = file_.epoch(gps_seconds);
    double slope = 0.0;
    if (values == nullptr || !zwdHeightSlope(file_, *values, kNone, slope)) return std::nullopt;
    std::vector<std::size_t> kept;
    for (const std::size_t i : zwdNearestThree(file_, *values, user_, kNone)) {
        double r = 0.0;
        if (zwdOwnResidual(file_, *values, i, r) && std::abs(r) <= settings_.neighbour_m) kept.push_back(i);
    }
    if (kept.size() < 2) return std::nullopt;
    return zwdInterpolate(file_, *values, kept, user_, slope);
}

ZwdSeedDecision NetworkZwdPrior::decide(double gps_seconds, double state_sd, double birth_sd) {
    ZwdSeedDecision out;
    if (seeded_ && state_sd >= settings_.rebirth_fraction * birth_sd) {   // a re-birth: the state lost its seed
        seeded_ = false;
        ++counters_.rebirths;
    }
    if (seeded_ || counters_.outside) return out;
    const std::vector<NetworkZwdValue>* values = file_.epoch(gps_seconds);
    if (values == nullptr) {
        ++counters_.no_epoch;
        return out;
    }
    double d = 0.0;
    if (!zwdHeightSlope(file_, *values, kNone, d)) {
        ++counters_.no_slope;
        return out;
    }
    const auto near = zwdNearestThree(file_, *values, user_, kNone);
    const auto window = file_.epochsBefore(gps_seconds, settings_.return_epochs);
    std::vector<std::size_t> kept;
    for (std::size_t j = 0; j < near.size(); ++j) {
        const std::size_t i = near[j];
        const std::size_t station = (*values)[i].station;
        const std::string& name = file_.stations()[station].name;
        double r = 0.0;
        if (!zwdOwnResidual(file_, *values, i, r) || std::abs(r) > settings_.neighbour_m) {
            ++counters_.neighbour_drop;
            ++counters_.dropped_by_station[name];
            continue;
        }
        bool returned = true;
        for (const auto* past : window) {
            for (std::size_t m = 0; m < past->size(); ++m) {
                if ((*past)[m].station != station) continue;
                double rp = 0.0;
                if (zwdOwnResidual(file_, *past, m, rp) && std::abs(rp) > settings_.neighbour_m) returned = false;
                break;
            }
            if (!returned) break;
        }
        if (!returned) {
            ++counters_.neighbour_not_returned;
            ++counters_.dropped_by_station[name];
            continue;
        }
        kept.push_back(i);
        out.neighbours[j] = name;
        out.neighbour_sigma_m[j] = (*values)[i].sigma_m;
    }
    if (kept.size() < 2) {
        ++counters_.too_few_neighbours;
        out.neighbours = {};
        out.neighbour_sigma_m = {};
        return out;
    }
    out.apply = true;
    out.value_m = zwdInterpolate(file_, *values, kept, user_, d);
    out.sigma_m = settings_.sigma_m;
    if (settings_.rule.distance_height) {
        out.rule_applied = true;
        out.terms = zwdSeedSigma(file_, *values, kept, user_, d, settings_.rule);
        out.sigma_m = out.terms.sigma_m;
        ++counters_.seeds_by_bin[out.terms.bin];
        counters_.sigmas_applied_m.push_back(out.sigma_m);
    }
    out.reseed = ever_seeded_;
    if (ever_seeded_)
        ++counters_.reseed;
    else
        ++counters_.first_use;
    seeded_ = true;
    ever_seeded_ = true;
    return out;
}

namespace {

/// "[50, 75]": a list of numbers as the run lines print it.
std::string zwdList(const std::vector<double>& v, int digits) {
    std::string out = "[";
    for (std::size_t i = 0; i < v.size(); ++i) out += fmt::format("{}{:.{}f}", i ? ", " : "", v[i], digits);
    return out + "]";
}

/// The rule's settings as the run lines print them.
std::string zwdRuleText(const ZwdSigmaRule& rule) {
    return fmt::format("sigma rule distance_height (bins {} km, s(D) {} m, slope sd {:.4f} per km)",
                       zwdList(rule.bins_km, 1), zwdList(rule.bins_m, 4), rule.slope_sd_per_km);
}

}  // namespace

std::string NetworkZwdPrior::runStartLine() const {
    if (settings_.rule.distance_height)
        return fmt::format(
            "zwd_prior seed: {} network stations, {} epochs, {} rows; nearest to the user {} at {:.1f} km ({}); {}, "
            "bound {:.0f} km, neighbour bound {:.3f} m over the seed epoch and the {} network epochs before it",
            file_.stations().size(), file_.epochCount(), file_.rowCount(), nearest_name_, nearest_km_,
            counters_.outside ? "OUTSIDE: no seed for the run" : "inside", zwdRuleText(settings_.rule),
            settings_.max_km, settings_.neighbour_m, settings_.return_epochs);
    return fmt::format(
        "zwd_prior seed: {} network stations, {} epochs, {} rows; nearest to the user {} at {:.1f} km ({}); sigma {:.4f} "
        "m, bound {:.0f} km, neighbour bound {:.3f} m over the seed epoch and the {} network epochs before it",
        file_.stations().size(), file_.epochCount(), file_.rowCount(), nearest_name_, nearest_km_,
        counters_.outside ? "OUTSIDE: no seed for the run" : "inside", settings_.sigma_m, settings_.max_km,
        settings_.neighbour_m, settings_.return_epochs);
}

std::string NetworkZwdPrior::runEndLine() const {
    std::string by;
    for (const auto& [name, n] : counters_.dropped_by_station)
        by += fmt::format("{}{} {}", by.empty() ? "" : ", ", name, n);
    return fmt::format(
        "zwd_prior: first_use {}, reseed {}, rebirths {}, outside {}, no_epoch {}, no_slope {}, too_few_neighbours {}, "
        "neighbour_drop {}, neighbour_not_returned {}{}",
        counters_.first_use, counters_.reseed, counters_.rebirths, counters_.outside ? 1 : 0, counters_.no_epoch,
        counters_.no_slope, counters_.too_few_neighbours, counters_.neighbour_drop, counters_.neighbour_not_returned,
        by.empty() ? "" : " (" + by + ")") + runEndRuleText();
}

std::string NetworkZwdPrior::runEndRuleText() const {
    if (!settings_.rule.distance_height) return {};
    const auto& edges = settings_.rule.bins_km;
    std::string bins;
    for (std::size_t b = 0; b < counters_.seeds_by_bin.size(); ++b) {
        const std::string range = b == 0 ? fmt::format("<{:.1f} km", edges.front())
                                : b == edges.size() ? fmt::format(">={:.1f} km (beyond the last edge: extrapolation)",
                                                                  edges.back())
                                : fmt::format("{:.1f}-{:.1f} km", edges[b - 1], edges[b]);
        bins += fmt::format("{}{} {}", b ? ", " : "", range, counters_.seeds_by_bin[b]);
    }
    std::string spread = "no seed applied";
    if (!counters_.sigmas_applied_m.empty()) {
        std::vector<double> v = counters_.sigmas_applied_m;
        std::sort(v.begin(), v.end());
        const std::size_t n = v.size();
        const double median = n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
        spread = fmt::format("sigma applied min {:.5f} median {:.5f} max {:.5f} m", v.front(), median, v.back());
    }
    return fmt::format("; {}; seeds by bin of D: {}; {}", zwdRuleText(settings_.rule), bins, spread);
}

}  // namespace GnssProcessor
