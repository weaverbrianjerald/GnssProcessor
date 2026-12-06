/**
 * @file NetworkIonoSameEpoch.cpp
 * @brief The same-epoch sigma of the user's file ionosphere (see realtime/NetworkIonoSameEpoch.hpp).
 */

#include "realtime/NetworkIonoSameEpoch.hpp"

#include "math/StudentT.hpp"
#include "network/qc/CrossSectionTest.hpp"
#include "realtime/NetworkIonoConstraint.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

#include <Eigen/Dense>

namespace GnssProcessor {
namespace {

constexpr double kTwoPi = 6.283185307179586;
constexpr double kPi = 3.141592653589793;

/// The median, the mean of the two middle values for an even count (as numpy's, which card IOS's readers used).
double medianOf(std::vector<double> v) {
    const std::size_t n = v.size();
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n / 2), v.end());
    const double hi = v[n / 2];
    if (n % 2 == 1) return hi;
    const double lo = *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n / 2));
    return 0.5 * (lo + hi);
}

/// (median, MAD) of a non-empty sample.
std::pair<double, double> medianMad(const std::vector<double>& v) {
    const double m = medianOf(v);
    std::vector<double> a(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) a[i] = std::abs(v[i] - m);
    return { m, medianOf(std::move(a)) };
}

/// The test's scale, nu, the weight and the critical value: scale = spread f / t(nu; 0.75) (pair, spread the MAD) or
/// spread f (plane, spread the residual standard deviation, q75 = 1), sigma = scale sqrt(nu / (nu - 2)).
void fillScale(IonoFileCorrection& c, double spread, double factor, double q75, double nu) {
    c.spread_m = spread;
    c.nu = nu;
    c.scale_m = spread * factor / q75;
    c.sigma_m = c.scale_m * std::sqrt(nu / (nu - 2.0));
    c.t_crit = StudentT::twoSidedQuantile(kIonoEpochAlpha, nu);
}

/// Keep in @p sites only the @p k sites nearest the user (the offsets are about the user), ties broken by the site
/// name; every site when there are @p k or fewer.
void keepNearestSites(std::map<std::string, std::vector<double>>& sites, const IonoFileOffsets& offsets,
                      std::size_t k) {
    if (sites.size() <= k) return;
    std::vector<std::pair<double, std::string>> by_distance;
    for (const auto& [site, vals] : sites) {
        const auto& en = offsets.at(site);
        by_distance.emplace_back(std::hypot(en[0], en[1]), site);
    }
    std::sort(by_distance.begin(), by_distance.end());
    for (std::size_t j = k; j < by_distance.size(); ++j) sites.erase(by_distance[j].second);
}

/// The plane form of one constellation: the per-satellite prediction interval (Nearest: over the nearest sites).
void planeSameEpoch(const IonoFileSettings& st, const NetworkIonoEpoch& links, const std::vector<std::size_t>& idx,
                    const std::vector<IonoFileUserSat>& sats, const IonoFileOffsets& offsets,
                    std::vector<IonoFileCorrection>& out, std::vector<IonoSiteResidual>* residuals,
                    std::string* held) {
    // The receivers with a position, and the site of each: the first listed receiver within the site radius.
    std::vector<std::string> rx;
    for (const auto& s : st.stations)
        if (offsets.count(s)) rx.push_back(s);
    std::map<std::string, std::string> site_of;
    for (const auto& r : rx) {
        const auto& p = offsets.at(r);
        for (const auto& q : rx) {
            const auto& o = offsets.at(q);
            if (std::hypot(p[0] - o[0], p[1] - o[1]) <= kIonoSiteRadiusKm) {
                site_of[r] = q;
                break;
            }
        }
    }
    const auto usable = [&](const NetworkIonoLink* l) {
        return l && l->elevation_deg >= st.min_elev_deg && l->integer;
    };
    // The plane reference: usable at the most receivers, then the highest elevation at the user.
    int best_count = -1;
    std::size_t ref = idx.front();
    for (const std::size_t i : idx) {
        int n = 0;
        for (const auto& r : rx)
            if (usable(networkIonoLinkOf(links, r, sats[i].sat))) ++n;
        if (n > best_count || (n == best_count && sats[i].elevation_deg > sats[ref].elevation_deg)) {
            best_count = n;
            ref = i;
        }
    }
    // error_state: the held reference stays while it is offered and usable at kIonoMinSites sites or more.
    if (held) {
        for (const std::size_t i : idx) {
            if (held->empty() || sats[i].sat != *held) continue;
            std::set<std::string> sites_r;
            for (const auto& r : rx)
                if (usable(networkIonoLinkOf(links, r, sats[i].sat))) sites_r.insert(site_of.at(r));
            if (sites_r.size() >= kIonoMinSites) ref = i;
        }
        *held = sats[ref].sat;
    }
    bool any = false;
    double ref_t = 0.0, ref_nu = 0.0;
    for (const std::size_t i : idx) {
        IonoFileCorrection& c = out[i];
        c.reference = sats[ref].sat;
        if (i == ref) continue;
        std::map<std::string, std::vector<double>> sites;   // site -> y of its stations
        std::set<std::string> sites_s;                       // sites where the satellite alone is usable
        double el_sum = 0.0;
        int el_n = 0;
        for (const auto& r : rx) {
            const NetworkIonoLink* ls = networkIonoLinkOf(links, r, sats[i].sat);
            const NetworkIonoLink* lr = networkIonoLinkOf(links, r, sats[ref].sat);
            if (usable(ls)) sites_s.insert(site_of.at(r));
            if (!usable(ls) || !usable(lr)) continue;
            sites[site_of.at(r)].push_back(ls->iono_m - lr->iono_m);
            el_sum += ls->elevation_deg;
            ++el_n;
        }
        // Nearest: only the sites nearest the user enter the plane; the hull test below reads the kept sites, and
        // the mean elevation at the network is taken again over the kept sites' receivers (same order as above).
        if (st.combine == IonoFileCombine::Nearest) {
            keepNearestSites(sites, offsets, st.nearest_sites);
            el_sum = 0.0;
            el_n = 0;
            for (const auto& r : rx) {
                const NetworkIonoLink* ls = networkIonoLinkOf(links, r, sats[i].sat);
                const NetworkIonoLink* lr = networkIonoLinkOf(links, r, sats[ref].sat);
                if (!usable(ls) || !usable(lr) || !sites.count(site_of.at(r))) continue;
                el_sum += ls->elevation_deg;
                ++el_n;
            }
        }
        c.n_sites = static_cast<int>(sites.size());
        for (const auto& [site, vals] : sites) c.sites += (c.sites.empty() ? "" : ",") + site;
        if (sites.size() < kIonoMinSites) {
            c.cause = sites_s.size() >= kIonoMinSites ? IonoFileCause::ReferenceNotInteger : IonoFileCause::FewSites;
            continue;
        }
        const Eigen::Index n = static_cast<Eigen::Index>(sites.size());
        Eigen::MatrixXd A(n, 3);
        Eigen::VectorXd y(n);
        std::vector<std::array<double, 2>> pts;
        std::vector<std::string> site_names;
        Eigen::Index k = 0;
        for (const auto& [site, vals] : sites) {
            site_names.push_back(site);
            const auto& en = offsets.at(site);
            A(k, 0) = 1.0;
            A(k, 1) = en[0];
            A(k, 2) = en[1];
            double sum = 0.0;
            for (const double v : vals) sum += v;
            y(k) = sum / static_cast<double>(vals.size());
            pts.push_back(en);
            ++k;
        }
        const Eigen::Matrix3d N_inv = (A.transpose() * A).inverse();
        const Eigen::Vector3d beta = N_inv * (A.transpose() * y);
        const double rss = (y - A * beta).squaredNorm();
        const double nu = static_cast<double>(n - 3);
        c.value_m = beta(0);
        c.leverage_u = N_inv(0, 0);   // the user is the origin of the offsets: x_u = (1, 0, 0)
        c.inside = ionoInsideHull({ 0.0, 0.0 }, pts);
        c.elevation_net_deg = el_sum / static_cast<double>(el_n);
        const double s = std::sqrt(rss / nu);
        if (!(s > 0.0)) {   // an exact fit carries no scale
            c.cause = IonoFileCause::TooFew;
            continue;
        }
        fillScale(c, s, std::sqrt(1.0 + c.leverage_u), 1.0, nu);
        ref_t = std::max(ref_t, c.t_crit);   // the reference's test takes the widest critical value
        ref_nu = ref_nu > 0.0 ? std::min(ref_nu, nu) : nu;
        if (!c.inside) {
            c.cause = IonoFileCause::OutsideHull;
            continue;
        }
        c.valid = true;
        any = true;
        if (residuals) {
            const Eigen::VectorXd r = y - A * beta;
            for (Eigen::Index j = 0; j < n; ++j)
                residuals->push_back({ site_names[static_cast<std::size_t>(j)], sats[i].sat, sats[ref].sat, r(j) });
        }
    }
    IonoFileCorrection& cr = out[ref];
    if (any) {
        cr.valid = true;
        cr.value_m = 0.0;
        cr.sigma_m = 0.0;   // its error is common to every other correction and cancels in the rows
        cr.scale_m = 0.0;
        cr.t_crit = ref_t;
        cr.nu = ref_nu;
        cr.inside = true;
        double el = 0.0;
        int n = 0;
        for (const auto& r : rx) {
            const NetworkIonoLink* l = networkIonoLinkOf(links, r, cr.sat);
            if (usable(l)) {
                el += l->elevation_deg;
                ++n;
            }
        }
        cr.elevation_net_deg = n > 0 ? el / n : 0.0;
    } else {
        cr.cause = best_count >= 0 ? IonoFileCause::FewSites : IonoFileCause::Missing;
    }
}

/// The pair form of one constellation.
void pairSameEpoch(const IonoFileSettings& st, const NetworkIonoEpoch& links, const std::vector<std::size_t>& idx,
                   const std::vector<IonoFileUserSat>& sats, double gps_seconds,
                   std::deque<std::pair<double, std::vector<double>>>& pool, std::vector<IonoFileCorrection>& out) {
    const std::string& a = st.stations[0];
    const std::string& b = st.stations[1];
    std::vector<std::size_t> cand;
    std::vector<double> d;
    for (const std::size_t i : idx) {
        const NetworkIonoLink* la = networkIonoLinkOf(links, a, sats[i].sat);
        const NetworkIonoLink* lb = networkIonoLinkOf(links, b, sats[i].sat);
        if (!la || !lb) {
            out[i].cause = IonoFileCause::Missing;
        } else if (la->elevation_deg < st.min_elev_deg || lb->elevation_deg < st.min_elev_deg) {
            out[i].cause = IonoFileCause::LowElevation;
        } else if (!la->integer || !lb->integer) {
            out[i].cause = IonoFileCause::NotInteger;
        } else {
            out[i].elevation_net_deg = 0.5 * (la->elevation_deg + lb->elevation_deg);
            cand.push_back(i);
            d.push_back(la->iono_m - lb->iono_m);
        }
    }
    if (cand.size() < kIonoMinPairSatellites) {
        for (const std::size_t i : cand) out[i].cause = IonoFileCause::TooFew;
        return;
    }
    const double m = medianOf(d);
    std::vector<double> aligned(d.size());
    for (std::size_t k = 0; k < d.size(); ++k) aligned[k] = d[k] - m;
    // The previous epochs of the pool: within the pool's span, at most kIonoPairPoolEpochs - 1 of them.
    while (!pool.empty() && gps_seconds - pool.front().first > kIonoPairPoolSeconds + 1e-6) pool.pop_front();
    while (pool.size() > kIonoPairPoolEpochs - 1) pool.pop_front();
    std::vector<double> prev;
    for (const auto& e : pool) prev.insert(prev.end(), e.second.begin(), e.second.end());
    // nu: the whole pool standardized by its own median and MAD.
    std::vector<double> whole = prev;
    whole.insert(whole.end(), aligned.begin(), aligned.end());
    std::vector<double> v;
    if (whole.size() >= kCrossSectionMin) {
        const auto [med, mad] = medianMad(whole);
        if (mad > 0.0)
            for (const double x : whole) v.push_back(std::abs(x - med) / mad);
    }
    const CrossSectionTail tail = crossSectionTail(v, kIonoNuFitP2, kIonoEpochAlpha);
    for (std::size_t k = 0; k < cand.size(); ++k) {
        IonoFileCorrection& c = out[cand[k]];
        std::vector<double> others = prev;
        for (std::size_t j = 0; j < aligned.size(); ++j)
            if (j != k) others.push_back(aligned[j]);
        c.n_sites = static_cast<int>(others.size());
        c.inside = true;
        if (others.size() < kIonoPairPoolMin || !tail.formed) {
            c.cause = IonoFileCause::TooFew;
            continue;
        }
        const auto [med, mad] = medianMad(others);
        if (!(mad > 0.0)) {
            c.cause = IonoFileCause::TooFew;
            continue;
        }
        fillScale(c, mad, 1.0, StudentT::twoSidedQuantile(0.5, tail.nu), tail.nu);
        const NetworkIonoLink* la = networkIonoLinkOf(links, a, c.sat);
        const NetworkIonoLink* lb = networkIonoLinkOf(links, b, c.sat);
        c.value_m = 0.5 * (la->iono_m + lb->iono_m + m);
        if (std::abs(aligned[k] - med) / mad > tail.crit) {
            c.cause = IonoFileCause::Disagree;
            continue;
        }
        c.valid = true;
    }
    pool.emplace_back(gps_seconds, std::move(aligned));
}

}  // namespace

bool ionoInsideHull(const std::array<double, 2>& p, const std::vector<std::array<double, 2>>& pts) {
    if (pts.size() < 3) return false;
    std::vector<double> ang;
    for (const auto& q : pts) ang.push_back(std::atan2(q[1] - p[1], q[0] - p[0]));
    std::sort(ang.begin(), ang.end());
    double gap = ang.front() + kTwoPi - ang.back();
    for (std::size_t k = 1; k < ang.size(); ++k) gap = std::max(gap, ang[k] - ang[k - 1]);
    return gap < kPi;
}

void ionoSameEpochCorrections(const IonoFileSettings& settings, const NetworkIonoEpoch& links,
                              const std::vector<std::size_t>& idx, const std::vector<IonoFileUserSat>& sats,
                              const IonoFileOffsets& offsets, double gps_seconds, IonoSameEpochPools& pools,
                              std::vector<IonoFileCorrection>& out, std::vector<IonoSiteResidual>* residuals) {
    if (idx.empty()) return;
    const char cons = sats[idx.front()].sat[0];
    switch (settings.combine) {
    case IonoFileCombine::Plane:
    case IonoFileCombine::Nearest:   // the same plane over the sites nearest the user
        planeSameEpoch(settings, links, idx, sats, offsets, out, residuals,
                       settings.error_state ? &pools.plane_ref[cons] : nullptr);
        break;
    case IonoFileCombine::Pair:
        pairSameEpoch(settings, links, idx, sats, gps_seconds, pools.pair[cons], out);
        break;
    case IonoFileCombine::Single:   // no measured form (refused at load)
        for (const std::size_t i : idx) out[i].cause = IonoFileCause::TooFew;
        break;
    }
}

}  // namespace GnssProcessor
