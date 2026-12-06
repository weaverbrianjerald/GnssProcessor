/**
 * @file test_geometry_sat_pv_table.cpp
 * @brief Geometry::getSatellitePV reading the per-satellite orbit table of loadData(), against the
 *        function as it stood at 0f5cf45 (carried below as the reference).
 *
 * loadData() builds, per satellite, what the query used to recompute at every call from the
 * satellite's records alone: the SP3 interval and the gap bound, the records passing the node
 * filter with their epochs, and whether every record's IODE is unknown (the closest-record IODE
 * scan is then skipped).  The reference below is the 0f5cf45 body from the index lookup down,
 * statement for statement; the log statements are replaced by comments (they write no output the
 * query returns), and the live broadcast fallback is a lambda returning nothing, which is what the
 * real one returns with the live store empty (the fixture clears it).  The returned position and
 * velocity are compared bit for bit (memcmp of the doubles):
 *
 *  - always, on synthetic satellites: queries on a node, between nodes, at both ends of the span and
 *    outside it; a satellite with invalid, non-finite and out-of-range nodes; one with fewer than
 *    nine valid nodes; one with a hole wider than the gap bound; one with an uneven spacing (and a
 *    repeated epoch) among the first ten records; one whose records carry IODEs, with an SSR orbit
 *    correction the IODE gate admits at some queries and refuses at others;
 *  - on a real SP3 day when one is on disk: the path(s) in the environment variable
 *    GNSS_SATPV_SP3 (separated by ';'), every satellite on a grid of query epochs over each run of
 *    its records (records more than a day apart start a new run), a few epochs inside each hole
 *    between runs, and every record epoch.
 *
 * Counts and intervals expected of the table come from the test's own record tables, never from
 * the code under test.  GeometrySatPvTestAccess (befriended in ModelGeometry.hpp) points the
 * Geometry at the synthetic records and re-runs loadData().
 */

#include <gtest/gtest.h>

#include "model/ModelGeometry.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "math/Interpolate.hpp"
#include "math/TimeUtils.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include "products/ProductTypes.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "rinex/RinexParser.hpp"
#include "rtcm/RtcmTypes.hpp"
#include "common/Constants.hpp"

#include <spdlog/spdlog.h>

#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace GnssProcessor {
namespace Model {

/// Befriended in ModelGeometry.hpp: replaces the Geometry's orbit records and re-points its orbit table
/// through loadData() (a new build for records no other Geometry holds), and reads one satellite's table back.
struct GeometrySatPvTestAccess {
    static void setOrbits(Geometry& g, std::shared_ptr<const std::vector<OrbitData>> records) {
        g.orbits_ = std::move(records);
        g.loadData();
    }
    static const std::unordered_map<std::string, std::vector<const OrbitData*>>& index(const Geometry& g) {
        return g.orbit_table_->index;
    }
    static bool hasTable(const Geometry& g, const std::string& sat) {
        return g.orbit_table_->nodes.count(sat) != 0;
    }
    static size_t validCount(const Geometry& g, const std::string& sat) {
        return g.orbit_table_->nodes.at(sat).valid.size();
    }
    static double interval(const Geometry& g, const std::string& sat) {
        return g.orbit_table_->nodes.at(sat).sp3_interval;
    }
    static double maxSpan(const Geometry& g, const std::string& sat) {
        return g.orbit_table_->nodes.at(sat).max_span;
    }
    static bool iodeAllUnknown(const Geometry& g, const std::string& sat) {
        return g.orbit_table_->nodes.at(sat).iode_all_unknown;
    }
    static std::vector<double> validTimes(const Geometry& g, const std::string& sat) {
        std::vector<double> out;
        for (const auto& n : g.orbit_table_->nodes.at(sat).valid) out.push_back(n.t);
        return out;
    }
};

namespace {

using PV = std::pair<Eigen::Vector3d, Eigen::Vector3d>;

// ---------------------------------------------------------------------------------------------
// The reference: Geometry::getSatellitePV at 0f5cf45, from the index lookup down.
// ---------------------------------------------------------------------------------------------
PV referenceSatellitePV(const std::unordered_map<std::string, std::vector<const OrbitData*>>& orbit_index_,
                        const std::string& satellite, const GnssTime& time,
                        const SsrCorrectionStore& ssr_store, double ssr_max_age, bool trig_sp3_interp) {
    constexpr size_t IGS_POINTS = 11;
    constexpr size_t MIN_POINTS = 9;
    constexpr double MIN_POS_NORM = 1.9e7;   // ~19,000 km (lowest MEO orbit)
    constexpr double MAX_POS_NORM = 4.5e7;   // ~45,000 km (above BeiDou GEO ~42,164 km)
    constexpr double MAX_VEL_NORM = 5.0e3;    // ~5 km/s (GNSS satellites: ~3-4 km/s)

    const auto zero_result = std::make_pair(Eigen::Vector3d::Zero(), Eigen::Vector3d::Zero());

    if (satellite.empty()) {
        // (log) empty satellite ID
        return zero_result;
    }

    // The live store is empty in this suite: the broadcast fallback returns nothing.
    auto liveFallback = [&]() -> std::optional<std::pair<Eigen::Vector3d, Eigen::Vector3d>> {
        return std::nullopt;
    };

    // O(1) index lookup
    auto it = orbit_index_.find(satellite);
    if (it == orbit_index_.end()) {
        if (auto r = liveFallback()) return *r;
        // (log) no orbit data
        return zero_result;
    }

    const auto& sat_orbits = it->second;  // Already sorted chronologically in loadData()
    const double t_query = TimeUtils::continuousGpsSeconds(time);

    double sp3_interval = 300.0; // fallback = 5-minutes
    if (sat_orbits.size() >= 2) {
        std::vector<double> spacings;
        spacings.reserve(std::min<size_t>(sat_orbits.size() - 1, 10));
        for (size_t i = 0; i + 1 < sat_orbits.size() && spacings.size() < 10; ++i) {
            double dt = TimeUtils::continuousGpsSeconds(sat_orbits[i + 1]->time)
                      - TimeUtils::continuousGpsSeconds(sat_orbits[i]->time);
            if (dt > 0.0) spacings.push_back(dt);
        }
        if (!spacings.empty()) {
            std::sort(spacings.begin(), spacings.end());
            sp3_interval = spacings[spacings.size() / 2]; // median
        }
    }
    const double MAX_SPAN = sp3_interval * (IGS_POINTS - 1) + 1.0;

    // === Step 1: collect all valid nodes for this satellite ===
    struct NodeEntry {
        const OrbitData* ptr;
        double t;   // precomputed continuousGpsSeconds
    };
    std::vector<NodeEntry> valid_nodes;
    valid_nodes.reserve(sat_orbits.size());

    for (const OrbitData* o : sat_orbits) {
        if (!o->position_valid || !o->position.allFinite()) continue;
        double norm = o->position.norm();
        if (norm <= MIN_POS_NORM || norm >= MAX_POS_NORM) continue;
        valid_nodes.push_back({ o, TimeUtils::continuousGpsSeconds(o->time) });
    }

    if (valid_nodes.size() < MIN_POINTS) {
        if (auto r = liveFallback()) return *r;
        // (log) insufficient valid nodes
        return zero_result;
    }

    // === Coverage gate (stale-SP3 shadowing) ===
    {
        const double t_cov_first = valid_nodes.front().t;
        const double t_cov_last  = valid_nodes.back().t;
        if (t_query < t_cov_first - sp3_interval || t_query > t_cov_last + sp3_interval) {
            if (auto r = liveFallback()) {
                // (log) outside SP3 span; using broadcast ephemeris
                return *r;
            }
        }
    }

    // === Step 2: bracket-centred window selection ===
    const size_t n_total = valid_nodes.size();
    const size_t n_win = std::min(IGS_POINTS, n_total);

    auto upper_it = std::upper_bound(valid_nodes.begin(), valid_nodes.end(), t_query,
        [](double t, const NodeEntry& n) { return t < n.t; });

    size_t bracket_lo;
    if (upper_it == valid_nodes.begin()) {
        bracket_lo = 0;
    } else if (upper_it == valid_nodes.end()) {
        bracket_lo = n_total - 1;
    } else {
        bracket_lo = std::distance(valid_nodes.begin(), upper_it) - 1;
    }

    auto centered_window = [&](size_t width) -> std::pair<size_t, size_t> {
        const size_t half = (width - 1) / 2;
        size_t s;
        if (bracket_lo < half) {
            s = 0;
        } else if (bracket_lo + (width - half) > n_total) {
            s = n_total - width;
        } else {
            s = bracket_lo - half;
        }
        return { s, s + width };
    };

    auto [win_start, win_end] = centered_window(n_win);
    std::vector<NodeEntry> nodes(valid_nodes.begin() + win_start,
                                 valid_nodes.begin() + win_end);

    // === Step 3: extrapolation and gap checks (chronological order) ===
    const double t_first = nodes.front().t;
    const double t_last  = nodes.back().t;

    if (t_query < t_first || t_query > t_last) {
        const double extrap_dist = (t_query < t_first) ? (t_first - t_query) : (t_query - t_last);
        if (extrap_dist > sp3_interval / 2.0) {
            // (log) position extrapolation
        }
    }

    const double span = t_last - t_first;
    if (span > MAX_SPAN) {
        auto [s2, e2] = centered_window(std::min(MIN_POINTS, n_total));
        nodes.assign(valid_nodes.begin() + s2, valid_nodes.begin() + e2);

        const double trimmed_span = nodes.back().t - nodes.front().t;
        if (trimmed_span > MAX_SPAN) {
            // (log) data gap too large after trimming
            return zero_result;
        }
    }

    // === Step 4: build interpolation arrays sorted by distance from query ===
    const size_t n = nodes.size();

    std::sort(nodes.begin(), nodes.end(), [t_query](const NodeEntry& a, const NodeEntry& b) {
        return std::abs(a.t - t_query) < std::abs(b.t - t_query);
    });

    const double omegaE_interp = Constants::EARTH_ANGULAR_VELOCITY;
    std::vector<double> x(n);
    std::vector<double> yx(n), yy(n), yz(n);
    for (size_t i = 0; i < n; ++i) {
        x[i] = nodes[i].t;
        const double dt_node = nodes[i].t - t_query;
        const double alpha = omegaE_interp * dt_node;
        const double cs = std::cos(alpha);
        const double sn = std::sin(alpha);
        const double px = nodes[i].ptr->position.x();
        const double py = nodes[i].ptr->position.y();
        yx[i] = cs * px - sn * py;
        yy[i] = sn * px + cs * py;
        yz[i] = nodes[i].ptr->position.z();
    }

    Eigen::Vector3d pos = Eigen::Vector3d::Zero();
    Eigen::Vector3d vel = Eigen::Vector3d::Zero();

    try {
        double px, vx, py, vy, pz, vz;
        if (trig_sp3_interp) {
            std::vector<double> sig;
            sig.reserve(n);
            bool any_sigma = false;
            for (size_t i = 0; i < n; ++i) {
                const float a = nodes[i].ptr->accuracy_sigma_m;
                sig.push_back(a > 0.0f ? static_cast<double>(a) : 0.0);
                if (a > 0.0f) any_sigma = true;
            }
            if (!any_sigma) sig.clear();

            Interpolate::trigSvdInterp(x, yx, sig, t_query, px, vx);
            Interpolate::trigSvdInterp(x, yy, sig, t_query, py, vy);
            Interpolate::trigSvdInterp(x, yz, sig, t_query, pz, vz);
        } else {
            Interpolate::nevilleInterpDeriv(x, yx, t_query, px, vx);
            Interpolate::nevilleInterpDeriv(x, yy, t_query, py, vy);
            Interpolate::nevilleInterpDeriv(x, yz, t_query, pz, vz);
        }

        pos = Eigen::Vector3d(px, py, pz);
        vel = Eigen::Vector3d(vx + omegaE_interp * py,
                              vy - omegaE_interp * px,
                              vz);
    }
    catch (const std::exception&) {
        // (log) exception during interpolation
        return zero_result;
    }

    // Validate position
    if (!pos.allFinite()) {
        // (log) non-finite position
        return zero_result;
    }

    double pos_norm = pos.norm();
    if (pos_norm <= MIN_POS_NORM || pos_norm >= MAX_POS_NORM) {
        // (log) position out of range
        return zero_result;
    }

    // Validate velocity
    if (!vel.allFinite() || vel.norm() > MAX_VEL_NORM) {
        // (log) invalid velocity
        vel = Eigen::Vector3d::Zero();
    }

    int brdc_iode = -1;
    {
        const auto it_idx = orbit_index_.find(satellite);
        if (it_idx != orbit_index_.end() && !it_idx->second.empty()) {
            const double t_query = TimeUtils::continuousGpsSeconds(time);
            const OrbitData* closest = nullptr;
            double best_dt = std::numeric_limits<double>::max();
            for (const OrbitData* nd : it_idx->second) {
                const double dt_abs = std::abs(
                    TimeUtils::continuousGpsSeconds(nd->time) - t_query);
                if (dt_abs < best_dt) { best_dt = dt_abs; closest = nd; }
            }
            if (closest) brdc_iode = closest->iode;
        }
    }

    {
        if (auto ssr = ssr_store.getOrbitClock(satellite, time, ssr_max_age);
            ssr && ssr->has_orbit
            && SsrCorrectionStore::iodeMatches(brdc_iode, ssr->iode)) {
            const double dt = TimeUtils::continuousGpsSeconds(time)
                            - TimeUtils::continuousGpsSeconds(ssr->orbit_epoch_time);
            pos = SsrCorrectionStore::applyOrbitToPosition(
                pos, vel, ssr->delta_rac, ssr->delta_rac_dot, dt);
        }
    }

    // (log) the debug line of the window bounds
    return { pos, vel };
}

// ---------------------------------------------------------------------------------------------
// Synthetic orbits
// ---------------------------------------------------------------------------------------------

constexpr int    kWeek      = 2400;
constexpr double kTow0      = 172800.0;       // Tuesday 00:00
constexpr double kRadius    = 26'560'000.0;   // GPS semi-major axis (m)
constexpr double kIncl      = 55.0 * Constants::PI / 180.0;

/// A circular 55-degree orbit, expressed in ECEF (the Earth turns under it).
Eigen::Vector3d circularEcef(double t_rel, double raan, double phase0) {
    const double n = std::sqrt(3.986004418e14 / (kRadius * kRadius * kRadius));
    const double u = phase0 + n * t_rel;
    const Eigen::Vector3d orb(kRadius * std::cos(u), kRadius * std::sin(u), 0.0);
    const Eigen::Vector3d inc(orb.x(), orb.y() * std::cos(kIncl), orb.y() * std::sin(kIncl));
    const double om = raan - Constants::EARTH_ANGULAR_VELOCITY * t_rel;
    return { inc.x() * std::cos(om) - inc.y() * std::sin(om),
             inc.x() * std::sin(om) + inc.y() * std::cos(om),
             inc.z() };
}

GnssTime timeAt(double t_rel) {
    return GnssTime{ kWeek, kTow0 + t_rel };
}

/// One synthetic record: the satellite, its epoch relative to kTow0, and how it is spoiled.
enum class Spoil { None, Invalid, NonFinite, TooLow, TooHigh };

OrbitData record(const std::string& sat, double t_rel, double raan, double phase0,
                 Spoil spoil = Spoil::None, int iode = -1) {
    OrbitData od;
    od.satellite = sat;
    od.time = timeAt(t_rel);
    od.position = circularEcef(t_rel, raan, phase0);
    od.velocity = Eigen::Vector3d::Zero();
    od.position_valid = true;
    od.iode = iode;
    switch (spoil) {
        case Spoil::None: break;
        case Spoil::Invalid:   od.position_valid = false; break;
        case Spoil::NonFinite: od.position.x() = std::numeric_limits<double>::quiet_NaN(); break;
        case Spoil::TooLow:    od.position *= 1.0e7 / kRadius; break;     // 10,000 km
        case Spoil::TooHigh:   od.position *= 5.0e7 / kRadius; break;     // 50,000 km
    }
    return od;
}

/// What the test expects of one satellite's table, from its own record list.
struct SatPlan {
    std::string sat;
    std::vector<double> t_rel;          ///< record epochs, in the order the records are pushed
    std::vector<Spoil> spoil;           ///< per record
    std::vector<int> iode;              ///< per record
    double raan{0.0};
    double phase0{0.0};

    size_t validCount() const {
        return static_cast<size_t>(std::count(spoil.begin(), spoil.end(), Spoil::None));
    }
    /// The median of the first ten positive spacings of the records sorted by epoch; 300 s if none.
    double interval() const {
        std::vector<double> ts = t_rel;
        std::sort(ts.begin(), ts.end());
        std::vector<double> sp;
        for (size_t i = 0; i + 1 < ts.size() && sp.size() < 10; ++i) {
            if (ts[i + 1] - ts[i] > 0.0) sp.push_back(ts[i + 1] - ts[i]);
        }
        if (sp.empty()) return 300.0;
        std::sort(sp.begin(), sp.end());
        return sp[sp.size() / 2];
    }
    bool iodeAllUnknown() const {
        return std::all_of(iode.begin(), iode.end(), [](int v) { return v == -1; });
    }
    /// The IODE of the record closest to @p t_rel (the earlier one on a tie, as the scan's strict
    /// minimum over the sorted records gives).
    int closestIode(double t_rel_q) const {
        std::vector<size_t> order(t_rel.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return t_rel[a] < t_rel[b]; });
        double best = std::numeric_limits<double>::max();
        int out = -1;
        for (size_t i : order) {
            const double d = std::abs(t_rel[i] - t_rel_q);
            if (d < best) { best = d; out = iode[i]; }
        }
        return out;
    }
    void push(std::vector<OrbitData>& out) const {
        for (size_t i = 0; i < t_rel.size(); ++i) {
            out.push_back(record(sat, t_rel[i], raan, phase0, spoil[i], iode[i]));
        }
    }
};

SatPlan regularPlan(const std::string& sat, double step, size_t count, double raan, double phase0) {
    SatPlan p;
    p.sat = sat;
    p.raan = raan;
    p.phase0 = phase0;
    for (size_t i = 0; i < count; ++i) {
        p.t_rel.push_back(step * static_cast<double>(i));
        p.spoil.push_back(Spoil::None);
        p.iode.push_back(-1);
    }
    return p;
}

bool bitEqual(const PV& a, const PV& b) {
    return std::memcmp(a.first.data(), b.first.data(), 3 * sizeof(double)) == 0
        && std::memcmp(a.second.data(), b.second.data(), 3 * sizeof(double)) == 0;
}

std::string show(const PV& v) {
    std::ostringstream os;
    os.precision(17);
    os << "pos(" << v.first.x() << ", " << v.first.y() << ", " << v.first.z() << ") vel("
       << v.second.x() << ", " << v.second.y() << ", " << v.second.z() << ")";
    return os.str();
}

// ---------------------------------------------------------------------------------------------
// Fixture: a Geometry over an empty product cache, its records replaced per test.
// ---------------------------------------------------------------------------------------------

class GeometrySatPvTable : public ::testing::Test {
protected:
    void SetUp() override {
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "geometry_sat_pv_table";
        std::error_code ec;
        fs::create_directories(dir, ec);
        // Another test may have registered these names; initialize() throws on a duplicate of
        // the default logger.  Only the names this fixture creates are dropped.
        spdlog::drop("gnss_processor");
        spdlog::drop("geometry");
        log_.initialize(dir, LogLevel::Off);

        config_.getModelCorrections().enable_ocean_tide_loading = false;   // no grid load in loadData()
        LiveEphemerisStore::getInstance().clear();                         // no broadcast fallback
        ProductCache::getInstance().clearCache();                          // the Geometry starts empty

        parser_ = std::make_unique<ProductParser>(config_, log_);
        rinex_ = std::make_unique<RinexParser>(config_, log_, *parser_);
        geom_ = std::make_unique<Geometry>(config_, ProductCache::getInstance(), *rinex_, log_);
        geom_->setSsrStore(&empty_store_);
    }

    void TearDown() override {
        geom_.reset();
        rinex_.reset();
        parser_.reset();
        LiveEphemerisStore::getInstance().clear();
        spdlog::drop("gnss_processor");
        spdlog::drop("geometry");
    }

    void load(std::vector<OrbitData> records) {
        records_ = std::make_shared<const std::vector<OrbitData>>(std::move(records));
        GeometrySatPvTestAccess::setOrbits(*geom_, records_);
    }

    PV reference(const std::string& sat, const GnssTime& t, const SsrCorrectionStore& store) const {
        return referenceSatellitePV(GeometrySatPvTestAccess::index(*geom_), sat, t, store,
                                    config_.getSsrMaxAge(), config_.enableTrigSp3Interp());
    }

    /// The query against the reference, bit for bit; returns the query's result.
    PV expectSame(const std::string& sat, double t_rel, const SsrCorrectionStore& store) {
        const GnssTime t = timeAt(t_rel);
        geom_->setSsrStore(&store);
        const PV got = geom_->getSatellitePV(sat, t);
        geom_->setSsrStore(&empty_store_);
        const PV ref = reference(sat, t, store);
        EXPECT_TRUE(bitEqual(got, ref)) << sat << " at t_rel " << t_rel << "\n  table:     " << show(got)
                                        << "\n  reference: " << show(ref);
        return got;
    }
    PV expectSame(const std::string& sat, double t_rel) { return expectSame(sat, t_rel, empty_store_); }

    static bool isZero(const PV& v) { return v.first.isZero(0.0) && v.second.isZero(0.0); }

    LogManager log_;
    GnssConfig config_;
    std::unique_ptr<ProductParser> parser_;
    std::unique_ptr<RinexParser> rinex_;
    std::unique_ptr<Geometry> geom_;
    std::shared_ptr<const std::vector<OrbitData>> records_;
    SsrCorrectionStore empty_store_;
};

// A clean 300 s satellite: on nodes, between nodes, both ends of the span, outside the span.
TEST_F(GeometrySatPvTable, RegularSatelliteMatchesReferenceEverywhere) {
    const SatPlan p = regularPlan("G91", 300.0, 73, 0.3, 0.1);   // 6 h
    std::vector<OrbitData> recs;
    p.push(recs);
    load(recs);

    ASSERT_TRUE(GeometrySatPvTestAccess::hasTable(*geom_, "G91"));
    EXPECT_EQ(GeometrySatPvTestAccess::validCount(*geom_, "G91"), p.validCount());
    EXPECT_EQ(GeometrySatPvTestAccess::interval(*geom_, "G91"), p.interval());
    EXPECT_EQ(GeometrySatPvTestAccess::maxSpan(*geom_, "G91"), p.interval() * 10.0 + 1.0);
    EXPECT_TRUE(GeometrySatPvTestAccess::iodeAllUnknown(*geom_, "G91"));

    const double last = p.t_rel.back();
    for (double t : { 0.0, 300.0, 3600.0, last - 300.0, last }) {                   // on nodes, both ends
        EXPECT_FALSE(isZero(expectSame("G91", t)));
    }
    for (double t : { 0.5, 150.0, 1234.567, 7777.25, last - 0.5, last - 149.0 }) {  // between nodes
        EXPECT_FALSE(isZero(expectSame("G91", t)));
    }
    for (double t : { -100.0, -299.0, -2000.0, last + 120.0, last + 600.0, last + 5000.0 }) {
        expectSame("G91", t);                                                       // outside the span
    }
    expectSame("G99", 600.0);                                                      // no records at all
    EXPECT_TRUE(isZero(geom_->getSatellitePV("G99", timeAt(600.0))));
}

// Invalid, non-finite and out-of-range nodes are left out of the table and of every window.
TEST_F(GeometrySatPvTable, SpoiledNodesAreFilteredAsTheReferenceDoes) {
    SatPlan p = regularPlan("G92", 300.0, 49, 1.1, 2.0);   // 4 h
    p.spoil[0]  = Spoil::Invalid;
    p.spoil[5]  = Spoil::NonFinite;
    p.spoil[6]  = Spoil::TooLow;
    p.spoil[20] = Spoil::TooHigh;
    p.spoil[21] = Spoil::Invalid;
    p.spoil[48] = Spoil::NonFinite;
    std::vector<OrbitData> recs;
    p.push(recs);
    load(recs);

    EXPECT_EQ(GeometrySatPvTestAccess::validCount(*geom_, "G92"), p.validCount());
    EXPECT_EQ(GeometrySatPvTestAccess::validCount(*geom_, "G92"), 43u);
    EXPECT_EQ(GeometrySatPvTestAccess::interval(*geom_, "G92"), p.interval());   // spoiled records still space

    // The table's epochs are those of the unspoiled records, ascending.
    std::vector<double> want;
    for (size_t i = 0; i < p.t_rel.size(); ++i) {
        if (p.spoil[i] == Spoil::None) want.push_back(TimeUtils::continuousGpsSeconds(timeAt(p.t_rel[i])));
    }
    EXPECT_EQ(GeometrySatPvTestAccess::validTimes(*geom_, "G92"), want);

    for (double t : { 0.0, 10.0, 1500.0, 1650.0, 1800.0, 6000.0, 6150.0, 6300.0, 14100.0, 14400.0, 14500.0 }) {
        expectSame("G92", t);
    }
}

// Fewer than nine valid nodes: no fit (the zero result), as in the reference.
TEST_F(GeometrySatPvTable, FewerThanNineValidNodesGivesTheZeroResult) {
    SatPlan p = regularPlan("G93", 300.0, 12, 0.7, 0.4);
    p.spoil[1] = Spoil::Invalid;
    p.spoil[4] = Spoil::TooHigh;
    p.spoil[8] = Spoil::NonFinite;
    p.spoil[9] = Spoil::TooLow;
    std::vector<OrbitData> recs;
    p.push(recs);
    load(recs);

    ASSERT_EQ(p.validCount(), 8u);
    EXPECT_EQ(GeometrySatPvTestAccess::validCount(*geom_, "G93"), 8u);
    for (double t : { 0.0, 450.0, 1500.0, 3300.0 }) {
        EXPECT_TRUE(isZero(expectSame("G93", t)));
    }
}

// A hole wider than the gap bound: the window is re-picked at nine nodes, then refused when the
// hole is still inside it.
TEST_F(GeometrySatPvTable, HoleWiderThanTheGapBoundMatchesReference) {
    SatPlan p;
    p.sat = "G94";
    p.raan = 2.2;
    p.phase0 = 1.3;
    for (int i = 0; i < 30; ++i) p.t_rel.push_back(300.0 * i);              // 0 .. 8700
    for (int i = 0; i < 30; ++i) p.t_rel.push_back(8700.0 + 4200.0 + 300.0 * i);   // a 4200 s hole
    p.spoil.assign(p.t_rel.size(), Spoil::None);
    p.iode.assign(p.t_rel.size(), -1);
    std::vector<OrbitData> recs;
    p.push(recs);
    load(recs);

    const double max_span = GeometrySatPvTestAccess::maxSpan(*geom_, "G94");
    EXPECT_EQ(max_span, 300.0 * 10.0 + 1.0);
    ASSERT_GT(4200.0, max_span);

    size_t zeros = 0;
    for (double t = 6000.0; t <= 15000.0; t += 150.0) {   // through the hole and both sides of it
        if (isZero(expectSame("G94", t))) ++zeros;
    }
    EXPECT_GT(zeros, 0u);                     // the hole refuses some queries
    EXPECT_FALSE(isZero(expectSame("G94", 1200.0)));   // far from it, a normal fit
}

// An uneven spacing and a repeated epoch among the first ten records: the interval is the median of
// the first ten positive spacings.
TEST_F(GeometrySatPvTable, UnevenEarlySpacingSetsTheSameInterval) {
    SatPlan p;
    p.sat = "G95";
    p.raan = 4.0;
    p.phase0 = 0.9;
    // Spacings 300, 0 (repeat), 600, 300, 900, 120, 300, 900, 600, 300, 900, then 300 s onwards.
    const double steps[] = { 300, 0, 600, 300, 900, 120, 300, 900, 600, 300, 900 };
    double t = 0.0;
    p.t_rel.push_back(t);
    for (double s : steps) { t += s; p.t_rel.push_back(t); }
    for (int i = 0; i < 30; ++i) { t += 300.0; p.t_rel.push_back(t); }
    p.spoil.assign(p.t_rel.size(), Spoil::None);
    p.iode.assign(p.t_rel.size(), -1);
    std::vector<OrbitData> recs;
    p.push(recs);
    load(recs);

    // First ten positive spacings: 300 600 300 900 120 300 900 600 300 900; sorted, [5] is 600.
    EXPECT_EQ(p.interval(), 600.0);
    EXPECT_EQ(GeometrySatPvTestAccess::interval(*geom_, "G95"), 600.0);
    EXPECT_EQ(GeometrySatPvTestAccess::maxSpan(*geom_, "G95"), 6001.0);

    for (double q = -700.0; q <= t + 700.0; q += 233.0) expectSame("G95", q);
    for (double q : { 300.0, 900.0, 4020.0, t }) expectSame("G95", q);
}

// Records carrying IODEs: the closest record's IODE gates an SSR orbit correction; with every IODE
// unknown the correction passes at every query.
TEST_F(GeometrySatPvTable, IodeGateMatchesReferenceWithAndWithoutIodes) {
    SatPlan mixed = regularPlan("G96", 30.0, 40, 5.0, 0.2);       // 30 s records, IODE 10 and 11
    for (size_t i = 0; i < mixed.iode.size(); ++i) mixed.iode[i] = (i % 2 == 0) ? 10 : 11;
    const SatPlan plain = regularPlan("G97", 30.0, 40, 5.5, 0.6); // every IODE unknown
    std::vector<OrbitData> recs;
    mixed.push(recs);
    plain.push(recs);
    load(recs);

    EXPECT_FALSE(GeometrySatPvTestAccess::iodeAllUnknown(*geom_, "G96"));
    EXPECT_TRUE(GeometrySatPvTestAccess::iodeAllUnknown(*geom_, "G97"));
    EXPECT_EQ(GeometrySatPvTestAccess::iodeAllUnknown(*geom_, "G96"), mixed.iodeAllUnknown());

    // One SSR orbit correction per satellite at t_rel 600 s, IODE 10, fresh for 30 s either side.
    SsrCorrectionStore store;
    SsrHeader h;
    h.epoch_time = timeAt(600.0);
    h.iod_ssr = 1;
    h.system = System::GPS;
    for (const char* sat : { "G96", "G97" }) {
        SsrOrbitCorrection o;
        o.sat = sat;
        o.iode = 10;
        o.delta_rac = Eigen::Vector3d(0.8, -1.5, 0.4);
        o.delta_rac_dot = Eigen::Vector3d(0.001, 0.002, -0.001);
        o.received_time = timeAt(600.0);
        o.epoch_time = timeAt(600.0);
        o.iod_ssr = 1;
        store.pushOrbit(o, h);
    }

    size_t applied_mixed = 0, refused_mixed = 0, applied_plain = 0;
    for (double q = 580.0; q <= 620.0; q += 2.5) {
        const PV with = expectSame("G96", q, store);
        const PV without = expectSame("G96", q);
        const bool applied = !bitEqual(with, without);
        const int iode = mixed.closestIode(q);
        EXPECT_EQ(applied, iode == 10) << "G96 at " << q << ": closest IODE " << iode;
        (applied ? applied_mixed : refused_mixed) += 1;

        const PV with_p = expectSame("G97", q, store);
        const PV without_p = expectSame("G97", q);
        EXPECT_FALSE(bitEqual(with_p, without_p)) << "G97 at " << q;   // unknown IODE admits it
        if (!bitEqual(with_p, without_p)) ++applied_plain;
    }
    EXPECT_GT(applied_mixed, 0u);
    EXPECT_GT(refused_mixed, 0u);
    EXPECT_GT(applied_plain, 0u);
}

// Several satellites in one product: every table is built and matches its own plan.
TEST_F(GeometrySatPvTable, EverySatelliteGetsItsTable) {
    std::vector<SatPlan> plans = { regularPlan("G81", 900.0, 30, 0.1, 0.0),
                                   regularPlan("E82", 300.0, 60, 1.0, 1.0),
                                   regularPlan("C83", 300.0, 50, 2.0, 2.0) };
    std::vector<OrbitData> recs;
    // Pushed interleaved and out of order: loadData() sorts each satellite's records.
    for (size_t k = 60; k-- > 0;) {
        for (const auto& p : plans) {
            if (k < p.t_rel.size()) recs.push_back(record(p.sat, p.t_rel[k], p.raan, p.phase0));
        }
    }
    load(recs);
    for (const auto& p : plans) {
        ASSERT_TRUE(GeometrySatPvTestAccess::hasTable(*geom_, p.sat)) << p.sat;
        EXPECT_EQ(GeometrySatPvTestAccess::validCount(*geom_, p.sat), p.validCount()) << p.sat;
        EXPECT_EQ(GeometrySatPvTestAccess::interval(*geom_, p.sat), p.interval()) << p.sat;
        for (double q = -50.0; q <= p.t_rel.back() + 50.0; q += 411.0) expectSame(p.sat, q);
    }
}

// A real SP3 day, when one is on disk (GNSS_SATPV_SP3: path[;path...]).
TEST_F(GeometrySatPvTable, RealSp3DayMatchesReference) {
    const char* env = std::getenv("GNSS_SATPV_SP3");
    if (env == nullptr || *env == '\0') {
        GTEST_SKIP() << "GNSS_SATPV_SP3 not set (an SP3 file or ';'-separated list)";
    }
    std::vector<std::filesystem::path> paths;
    std::stringstream ss(env);
    for (std::string item; std::getline(ss, item, ';');) {
        if (!item.empty()) paths.emplace_back(item);
    }
    std::vector<OrbitData> recs;
    ASSERT_TRUE(parser_->parseSp3(paths, recs)) << env;
    ASSERT_FALSE(recs.empty());

    // The test's own table: per satellite, its epochs and its valid-node count by the filter.
    std::map<std::string, std::vector<double>> epochs;
    std::map<std::string, size_t> valid;
    for (const OrbitData& od : recs) {
        if (od.satellite.empty()) continue;
        epochs[od.satellite].push_back(TimeUtils::continuousGpsSeconds(od.time));
        const double nrm = od.position.norm();
        if (od.position_valid && od.position.allFinite() && nrm > 1.9e7 && nrm < 4.5e7) ++valid[od.satellite];
    }
    load(std::move(recs));

    // The walk.  A satellite's sorted record epochs are cut into runs of consecutive records wherever
    // two neighbours lie more than kRunSplitS apart.  The bound is one day: a daily file's records
    // span less than a day, so no hole inside one file reaches it and one file is one run, walked
    // exactly as the earlier whole-span walk walked it; files days apart (two days of a year in
    // GNSS_SATPV_SP3) become separate runs and the empty days between them are not walked.
    //   - each run: every kStepS from kMarginS before its first record to kMarginS after its last;
    //   - each hole between two runs: kHoleQueries epochs spaced evenly between the earlier run's
    //     last record and the later run's first;
    //   - every record epoch.
    constexpr double kRunSplitS = 86400.0;
    constexpr double kMarginS = 450.0;
    constexpr double kStepS = 97.0;
    constexpr int kHoleQueries = 5;

    size_t queries = 0;
    size_t runs = 0;
    size_t holes = 0;
    size_t whole_span_walk = 0;   // the earlier walk's count over the same table, its loop without queries
    const auto compare = [&](const std::string& sat, double t) {
        // Continuous GPS seconds back to week and time of week.
        const int week = static_cast<int>(std::floor(t / 604800.0));
        const GnssTime q{ week, t - 604800.0 * week };
        const PV got = geom_->getSatellitePV(sat, q);
        const PV ref = reference(sat, q, empty_store_);
        EXPECT_TRUE(bitEqual(got, ref)) << sat << " at week " << q.week << " tow " << q.tow;
        ++queries;
    };
    for (auto& [sat, ts] : epochs) {
        ASSERT_TRUE(GeometrySatPvTestAccess::hasTable(*geom_, sat)) << sat;
        EXPECT_EQ(GeometrySatPvTestAccess::validCount(*geom_, sat), valid[sat]) << sat;
        std::sort(ts.begin(), ts.end());
        for (double t = ts.front() - kMarginS; t <= ts.back() + kMarginS; t += kStepS) ++whole_span_walk;
        whole_span_walk += ts.size();

        size_t first = 0;   // index of the current run's first record
        for (size_t k = 0; k < ts.size(); ++k) {
            const bool run_ends = (k + 1 == ts.size()) || (ts[k + 1] - ts[k] > kRunSplitS);
            if (!run_ends) continue;
            for (double t = ts[first] - kMarginS; t <= ts[k] + kMarginS; t += kStepS) compare(sat, t);
            ++runs;
            if (k + 1 < ts.size()) {
                const double a = ts[k];
                const double b = ts[k + 1];
                for (int h = 1; h <= kHoleQueries; ++h) compare(sat, a + (b - a) * h / (kHoleQueries + 1));
                ++holes;
            }
            first = k + 1;
        }
        for (double t : ts) compare(sat, t);
    }
    EXPECT_GT(queries, 0u);
    std::printf("[ real SP3 ] %zu satellites, %zu runs, %zu holes, %zu queries compared bit for bit "
                "(the whole-span walk: %zu)\n",
                epochs.size(), runs, holes, queries, whole_span_walk);
}

}  // namespace
}  // namespace Model
}  // namespace GnssProcessor
