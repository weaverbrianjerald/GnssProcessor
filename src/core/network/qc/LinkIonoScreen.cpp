/**
 * @file LinkIonoScreen.cpp
 * @brief The slant ionosphere of a link against the surface of its neighbours (see network/qc/LinkIonoScreen.hpp).
 */

#include "network/qc/LinkIonoScreen.hpp"

#include "common/Constants.hpp"
#include "math/StudentT.hpp"
#include "math/TimeUtils.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

namespace GnssProcessor {

namespace {

/// 1 less a link's share h of its own value in the fit, its redundancy: below this the fit is made of the link alone (a
/// rounding bound, not a choice: it is 0 for such a link and the ridge leaves it near 1e-9).
constexpr double kNoRedundancy = 1e-6;
/// The ridge over the mean diagonal of the normal equations.
constexpr double kRidge = 1e-9;
/// The smallest variance factor carried (m^2): an exact fit has no scale.
constexpr double kMinVariance = 1e-12;

/// One row of the design matrix: three entries of its satellite's surface, one of its station's offset.
struct DesignRow {
    Eigen::Index surface{0};   ///< First of the satellite's three columns (level, east, north).
    Eigen::Index offset{0};    ///< The station's column.
    double east{0.0};          ///< The station's east coordinate, scaled.
    double north{0.0};         ///< Its north coordinate, scaled.

    /// The row times a vector of the unknowns.
    double dot(const Eigen::VectorXd& v) const {
        return v(surface) + east * v(surface + 1) + north * v(surface + 2) + v(offset);
    }
    /// The matrix @p q times the row (transposed).
    Eigen::VectorXd times(const Eigen::MatrixXd& q) const {
        return q.col(surface) + east * q.col(surface + 1) + north * q.col(surface + 2) + q.col(offset);
    }
    /// The row times @p q times the row: sixteen entries, whatever the network's size.
    double form(const Eigen::MatrixXd& q) const {
        const Eigen::Index col[4] = {surface, surface + 1, surface + 2, offset};
        const double val[4] = {1.0, east, north, 1.0};
        double sum = 0.0;
        for (int c = 0; c < 4; ++c)
            for (int d = 0; d < 4; ++d) sum += val[c] * val[d] * q(col[c], col[d]);
        return sum;
    }
};

/// The stations' coordinates in the plane touching the Earth at their centre, scaled to a mean square of one.
std::map<int, std::pair<double, double>> planeCoordinates(const std::vector<LinkIonoRow>& rows,
                                                          const std::vector<Eigen::Vector3d>& ecef) {
    std::map<int, std::pair<double, double>> out;
    Eigen::Vector3d centre = Eigen::Vector3d::Zero();
    for (const LinkIonoRow& r : rows)
        if (out.emplace(r.station, std::make_pair(0.0, 0.0)).second) centre += ecef[static_cast<std::size_t>(r.station)];
    centre /= static_cast<double>(out.size());
    // Stations spread evenly over the whole Earth have no centre to speak of: any plane does, and nothing is tested.
    const Eigen::Vector3d up = centre.norm() > 1.0 ? Eigen::Vector3d(centre.normalized()) : Eigen::Vector3d(1.0, 0.0, 0.0);
    Eigen::Vector3d east = Eigen::Vector3d(0.0, 0.0, 1.0).cross(up);
    if (east.norm() > 1e-9) east.normalize();
    else east = Eigen::Vector3d(0.0, 1.0, 0.0);
    const Eigen::Vector3d north = up.cross(east);
    double sum = 0.0;
    for (auto& [station, en] : out) {
        const Eigen::Vector3d d = ecef[static_cast<std::size_t>(station)] - centre;
        en = {d.dot(east), d.dot(north)};
        sum += en.first * en.first + en.second * en.second;
    }
    const double scale = std::max(1.0, std::sqrt(sum / (2.0 * static_cast<double>(out.size()))));
    for (auto& [station, en] : out) en = {en.first / scale, en.second / scale};
    return out;
}

/// The links that say something of others: those whose satellite has more than three of them and whose station has
/// more than one.  A link outside adds nothing to a surface or to an offset, so it is taken out before the next count.
struct Core {
    std::vector<char> in;               ///< One flag per link.
    std::vector<LinkIonoState> why;     ///< Outside: FewLinks or LoneStation; inside (or gone from the fit): Stands.
    std::vector<int> sat, rx;           ///< The core's links per satellite and per station.
};

/// The core of the links of the fit (@p in), over their satellites and stations.
Core coreOf(const std::vector<char>& in, const std::vector<int>& sat_of, const std::vector<int>& rx_of,
            std::size_t n_sat, std::size_t n_rx) {
    Core c{in, std::vector<LinkIonoState>(in.size(), LinkIonoState::Stands), {}, {}};
    for (bool changed = true; changed;) {
        changed = false;
        c.sat.assign(n_sat, 0);
        c.rx.assign(n_rx, 0);
        for (std::size_t i = 0; i < in.size(); ++i) {
            if (c.in[i] == 0) continue;
            ++c.sat[static_cast<std::size_t>(sat_of[i])];
            ++c.rx[static_cast<std::size_t>(rx_of[i])];
        }
        for (std::size_t i = 0; i < in.size(); ++i) {
            if (c.in[i] == 0) continue;
            const bool few = c.sat[static_cast<std::size_t>(sat_of[i])] <= 3;
            if (!few && c.rx[static_cast<std::size_t>(rx_of[i])] > 1) continue;
            c.in[i] = 0;
            c.why[i] = few ? LinkIonoState::FewLinks : LinkIonoState::LoneStation;
            changed = true;
        }
    }
    return c;
}

/// The step nearest to @p off, with its sign; 0 without steps.
double nearestStep(const std::vector<double>& steps, double off) {
    double best = 0.0, dist = std::numeric_limits<double>::infinity();
    for (const double s : steps)
        for (const double z : {-s, s})
            if (std::abs(off - z) < dist) {
                dist = std::abs(off - z);
                best = z;
            }
    return best;
}

}  // namespace

const char* linkIonoStateName(LinkIonoState s) {
    switch (s) {
        case LinkIonoState::Stands:      return "stands";
        case LinkIonoState::Named:       return "named";
        case LinkIonoState::FewLinks:    return "few_links";
        case LinkIonoState::LoneStation: return "lone_station";
        case LinkIonoState::WideScale:   return "wide_scale";
        case LinkIonoState::NotTold:     return "not_told";
        case LinkIonoState::Split:       return "split";
    }
    return "?";
}

double linkIonoPairMove(double lambda1, double lambda2, double lambda_ref, double d1, double d2) {
    const double a1 = (lambda1 / lambda_ref) * (lambda1 / lambda_ref);
    const double a2 = (lambda2 / lambda_ref) * (lambda2 / lambda_ref);
    return (lambda1 * d1 - lambda2 * d2) / (a2 - a1);
}

std::vector<double> linkIonoSteps(double lambda1, double lambda2, double lambda_ref, double gate_frac) {
    std::vector<double> out;
    if (!(lambda1 > 0.0 && lambda2 > lambda1 && lambda_ref > 0.0)) return out;
    const double a = (lambda2 / lambda1) * (lambda2 / lambda1);
    for (int w = 1; w <= kLinkIonoLanes; ++w) {
        const double x = static_cast<double>(w) * lambda2 / (a * lambda1 - lambda2);
        const double lo = std::floor(x);
        const double below = x - lo, above = 1.0 - below;
        const auto take = [&](double n1, double own, double other) {
            if (own > other && own - other >= gate_frac) return;   // the rounding goes to the other side
            out.push_back(std::abs(linkIonoPairMove(lambda1, lambda2, lambda_ref, n1, n1 + static_cast<double>(w))));
        };
        take(lo, below, above);
        take(lo + 1.0, above, below);
    }
    std::sort(out.begin(), out.end());
    return out;
}

double linkIonoLevel(double false_per_day, double dt_s, std::size_t tests) {
    if (tests == 0) return 0.0;
    return std::clamp(false_per_day * dt_s / static_cast<double>(TimeUtils::SECONDS_IN_DAY), 0.0, 1.0)
           / static_cast<double>(tests);
}

LinkIonoScreen linkIonoScreen(const std::vector<LinkIonoRow>& rows, const std::vector<Eigen::Vector3d>& ecef,
                              const std::vector<std::vector<double>>& steps, double alpha) {
    LinkIonoScreen out;
    const std::size_t n = rows.size();
    out.links.resize(n);
    if (n == 0 || !(alpha > 0.0)) return out;

    // The columns: three per satellite, then one per station.
    std::map<int, int> sat_no, rx_no;
    for (const LinkIonoRow& r : rows) {
        sat_no.emplace(r.sat, 0);
        rx_no.emplace(r.station, 0);
    }
    int next = 0;
    for (auto& [sat, k] : sat_no) k = next++;
    next = 0;
    for (auto& [station, k] : rx_no) k = next++;
    const Eigen::Index n_surface = 3 * static_cast<Eigen::Index>(sat_no.size());
    const Eigen::Index p = n_surface + static_cast<Eigen::Index>(rx_no.size());
    const std::map<int, std::pair<double, double>> plane = planeCoordinates(rows, ecef);

    std::vector<DesignRow> a(n);
    std::vector<int> sat_of(n), rx_of(n);
    std::vector<double> w(n);
    Eigen::MatrixXd normal = Eigen::MatrixXd::Zero(p, p);
    Eigen::VectorXd rhs = Eigen::VectorXd::Zero(p);
    for (std::size_t i = 0; i < n; ++i) {
        const LinkIonoRow& r = rows[i];
        sat_of[i] = sat_no.at(r.sat);
        rx_of[i] = rx_no.at(r.station);
        const auto& en = plane.at(r.station);
        a[i] = {3 * static_cast<Eigen::Index>(sat_of[i]), n_surface + static_cast<Eigen::Index>(rx_of[i]), en.first,
                en.second};
        const double s = std::sin(r.elevation_deg * Constants::PI / 180.0);
        w[i] = s * s;
        const Eigen::Index col[4] = {a[i].surface, a[i].surface + 1, a[i].surface + 2, a[i].offset};
        const double val[4] = {1.0, a[i].east, a[i].north, 1.0};
        for (int c = 0; c < 4; ++c) {
            rhs(col[c]) += w[i] * val[c] * r.iono_m;
            for (int d = 0; d < 4; ++d) normal(col[c], col[d]) += w[i] * val[c] * val[d];
        }
    }
    normal.diagonal().array() += kRidge * normal.trace() / static_cast<double>(p);
    Eigen::MatrixXd q = normal.ldlt().solve(Eigen::MatrixXd::Identity(p, p));
    const Eigen::VectorXd x = q * rhs;

    // Each link's misfit e to the fit, and its share h of its own value.  Both are kept for a link that has left:
    // then e is its misfit to the fit without it, and h the weighted variance of that fit at the link.
    std::vector<double> e(n), h(n);
    for (std::size_t i = 0; i < n; ++i) {
        e[i] = rows[i].iono_m - a[i].dot(x);
        h[i] = w[i] * a[i].form(q);
    }
    std::vector<char> in(n, 1);
    Core core = coreOf(in, sat_of, rx_of, sat_no.size(), rx_no.size());
    const auto satCount = [&](std::size_t i) { return core.sat[static_cast<std::size_t>(sat_of[i])]; };
    const auto rxCount = [&](std::size_t i) { return core.rx[static_cast<std::size_t>(rx_of[i])]; };
    // A link the fit can do without: its satellite's surface and its station's offset stand on others.
    const auto spared = [&](std::size_t i) { return core.in[i] != 0 && 1.0 - h[i] > kNoRedundancy; };

    // 1. One link at a time: the largest beyond the critical value leaves the fit.
    std::vector<std::size_t> left;
    double rss = 0.0, nu = 0.0;
    while (true) {
        double rank = 0.0;
        std::size_t kept = 0;
        rss = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            if (in[i] == 0) continue;
            ++kept;
            rank += h[i];
            rss += w[i] * e[i] * e[i];
        }
        nu = static_cast<double>(kept) - std::round(rank);
        if (nu - 1.0 < 1.0) {   // nothing is left over once a link is taken out
            for (std::size_t i = 0; i < n; ++i)
                out.links[i].state = core.why[i] != LinkIonoState::Stands ? core.why[i] : LinkIonoState::WideScale;
            return out;
        }
        std::size_t worst = n;
        double t_worst = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            if (!spared(i)) continue;
            const double f = 1.0 - h[i];
            const double s2 = std::max((rss - w[i] * e[i] * e[i] / f) / (nu - 1.0), kMinVariance);
            const double t = std::abs(e[i]) * std::sqrt(w[i] / (f * s2));
            if (t > t_worst) {
                t_worst = t;
                worst = i;
            }
        }
        if (worst == n || t_worst <= StudentT::twoSidedQuantile(alpha, nu - 1.0)) break;
        const double f = 1.0 - h[worst];
        const Eigen::VectorXd g = a[worst].times(q);
        const double gain = w[worst] / f;
        const double shift = gain * e[worst];
        for (std::size_t i = 0; i < n; ++i) {
            const double c = a[i].dot(g);
            e[i] += c * shift;
            h[i] += w[i] * c * c * gain;
        }
        q.noalias() += gain * g * g.transpose();
        in[worst] = 0;
        core = coreOf(in, sat_of, rx_of, sat_no.size(), rx_no.size());
        left.push_back(worst);
    }

    // 2. The verdicts against the links that stand.
    const double s2 = std::max(rss / nu, kMinVariance);
    const double crit = StudentT::twoSidedQuantile(alpha, nu);
    out.nu = nu;
    out.crit = crit;
    out.scale_m = std::sqrt(s2);
    const auto halfStep = [&](std::size_t i) {
        const std::vector<double>& s = steps[static_cast<std::size_t>(rows[i].steps)];
        return s.empty() ? 0.0 : 0.5 * s.front();
    };
    for (std::size_t i = 0; i < n; ++i) {
        if (in[i] == 0) continue;
        LinkIonoReading& r = out.links[i];
        if (!spared(i)) {
            r.state = core.why[i] != LinkIonoState::Stands ? core.why[i] : LinkIonoState::NotTold;
            continue;
        }
        r.off_m = e[i] / (1.0 - h[i]);
        r.sigma_m = std::sqrt(s2 / (w[i] * (1.0 - h[i])));
        if (crit * r.sigma_m >= halfStep(i)) r.state = LinkIonoState::WideScale;
    }
    std::vector<std::size_t> named, wide;   // wide: zero refused and a step fits, but half a step cannot be told
    for (const std::size_t j : left) {
        LinkIonoReading& r = out.links[j];
        if (satCount(j) < 3) { r.state = LinkIonoState::FewLinks; continue; }
        if (rxCount(j) < 1) { r.state = LinkIonoState::LoneStation; continue; }
        const double v = (1.0 + h[j]) / w[j];
        r.off_m = e[j];
        r.sigma_m = std::sqrt(s2 * v);
        if (std::abs(r.off_m) <= crit * r.sigma_m) continue;   // it stands against the links that stand
        ++out.refused;
        const bool wide_scale = crit * r.sigma_m >= halfStep(j);
        if (wide_scale) r.state = LinkIonoState::WideScale;
        if (halfStep(j) <= 0.0) continue;   // no step list: the link is fitted and never named
        const double step = nearestStep(steps[static_cast<std::size_t>(rows[j].steps)], r.off_m);
        if (std::abs(r.off_m - step) > crit * r.sigma_m) continue;   // off by no whole step: the ionosphere's own
        // The same with any one other link of its satellite or station let go.
        bool told = true;
        const Eigen::VectorXd g = a[j].times(q);
        for (std::size_t k = 0; k < n && told; ++k) {
            if (core.in[k] == 0 || (sat_of[k] != sat_of[j] && rx_of[k] != rx_of[j])) continue;
            if (!spared(k)) {   // the surface or the offset rests on this link alone
                told = false;
                continue;
            }
            const double c = a[k].dot(g);
            const double gain = w[k] / (1.0 - h[k]);
            told = std::abs(r.off_m + c * gain * e[k]) > crit * std::sqrt(s2 * (v + c * c * gain));
        }
        if (wide_scale) {
            if (told) {
                r.wide_step_m = step;
                wide.push_back(j);
            }
            continue;
        }
        if (!told) { r.state = LinkIonoState::NotTold; continue; }
        r.state = LinkIonoState::Named;
        r.step_m = step;
        named.push_back(j);
    }
    // Most links of a station, and of a satellite, say which lane is theirs.
    std::map<int, int> named_rx, named_sat;
    for (const std::size_t j : named) {
        ++named_rx[rx_of[j]];
        ++named_sat[sat_of[j]];
    }
    for (const std::size_t j : named)
        if (named_rx[rx_of[j]] >= rxCount(j) || named_sat[sat_of[j]] >= satCount(j)) {
            out.links[j].state = LinkIonoState::Split;
            out.links[j].step_m = 0.0;
        }
    // The same holds for a link off by a step too wide to tell: counted with the named ones of its station and satellite.
    for (const std::size_t j : wide) {
        ++named_rx[rx_of[j]];
        ++named_sat[sat_of[j]];
    }
    for (const std::size_t j : wide)
        if (named_rx[rx_of[j]] >= rxCount(j) || named_sat[sat_of[j]] >= satCount(j)) out.links[j].wide_step_m = 0.0;
    return out;
}

}  // namespace GnssProcessor
