/**
 * @file NetworkIonoSameEpoch.cpp
 * @brief The same-epoch sigma of the user's file ionosphere (see realtime/NetworkIonoSameEpoch.hpp).
 */

#include "realtime/NetworkIonoSameEpoch.hpp"

#include "math/StudentT.hpp"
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
constexpr std::size_t kMinPairSatellites = 3;   ///< Satellites the epoch's median of a receiver pair needs.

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

const NetworkIonoLink* linkOf(const NetworkIonoEpoch& links, const std::string& station, const std::string& sat) {
    const auto r = links.find(station);
    if (r == links.end()) return nullptr;
    const auto s = r->second.find(sat);
    return s == r->second.end() ? nullptr : &s->second;
}

/// The t scale and the weight of a MAD: scale = MAD f / t(nu; 0.75), sigma = scale sqrt(nu / (nu - 2)).
void fillScale(IonoFileCorrection& c, double mad, double factor, double nu) {
    const double q75 = StudentT::twoSidedQuantile(0.5, nu);
    c.mad_m = mad;
    c.nu = nu;
    c.scale_m = mad * factor / q75;
    c.sigma_m = c.scale_m * std::sqrt(nu / (nu - 2.0));
    c.t_crit = StudentT::twoSidedQuantile(kIonoEpochAlpha, nu);
}

/// One satellite's plane: the prediction at the user and what the scale needs.
struct PlaneFit {
    std::size_t i{ 0 };                 ///< Index of the satellite in the offered list.
    double value{ 0.0 };                ///< Prediction at the user, y_hat_u.
    double leverage_u{ 0.0 };           ///< h_u.
    int band{ 0 };                      ///< Elevation band of the satellite at the user.
    int n_sites{ 0 };                   ///< Sites in the plane.
    bool inside{ false };               ///< The user is inside the hull of the sites.
    double elevation_net_deg{ 0.0 };    ///< Mean elevation at the stations used.
};

/// The plane form of one constellation.
void planeSameEpoch(const IonoFileSettings& st, const NetworkIonoEpoch& links, const std::vector<std::size_t>& idx,
                    const std::vector<IonoFileUserSat>& sats, const IonoFileOffsets& offsets,
                    CrossSectionPool& pool, std::vector<IonoFileCorrection>& out) {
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
            if (usable(linkOf(links, r, sats[i].sat))) ++n;
        if (n > best_count || (n == best_count && sats[i].elevation_deg > sats[ref].elevation_deg)) {
            best_count = n;
            ref = i;
        }
    }
    std::vector<PlaneFit> fits;
    std::vector<double> u;
    std::vector<int> u_band;
    for (const std::size_t i : idx) {
        out[i].reference = sats[ref].sat;
        if (i == ref) continue;
        std::map<std::string, std::vector<double>> sites;   // site -> y of its stations
        std::set<std::string> sites_s;                       // sites where the satellite alone is usable
        double el_sum = 0.0;
        int el_n = 0;
        for (const auto& r : rx) {
            const NetworkIonoLink* ls = linkOf(links, r, sats[i].sat);
            const NetworkIonoLink* lr = linkOf(links, r, sats[ref].sat);
            if (usable(ls)) sites_s.insert(site_of.at(r));
            if (!usable(ls) || !usable(lr)) continue;
            sites[site_of.at(r)].push_back(ls->iono_m - lr->iono_m);
            el_sum += ls->elevation_deg;
            ++el_n;
        }
        if (sites.size() < kIonoMinSites) {
            out[i].cause = sites_s.size() >= kIonoMinSites ? IonoFileCause::ReferenceNotInteger
                                                           : IonoFileCause::FewSites;
            out[i].n_sites = static_cast<int>(sites.size());
            continue;
        }
        const Eigen::Index n = static_cast<Eigen::Index>(sites.size());
        Eigen::MatrixXd A(n, 3);
        Eigen::VectorXd y(n);
        std::vector<std::array<double, 2>> pts;
        Eigen::Index k = 0;
        for (const auto& [site, vals] : sites) {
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
        const Eigen::VectorXd r = y - A * beta;
        PlaneFit f;
        f.i = i;
        f.value = beta(0);
        f.leverage_u = N_inv(0, 0);   // the user is the origin of the offsets: x_u = (1, 0, 0)
        f.band = ionoSameEpochBand(sats[i].elevation_deg, st.min_elev_deg);
        f.n_sites = static_cast<int>(n);
        f.inside = ionoInsideHull({ 0.0, 0.0 }, pts);
        f.elevation_net_deg = el_sum / static_cast<double>(el_n);
        fits.push_back(f);
        for (Eigen::Index j = 0; j < n; ++j) {
            const double h = (A.row(j) * N_inv * A.row(j).transpose()).value();
            if (h < 1.0 - 1e-9) {
                u.push_back(r(j) / std::sqrt(1.0 - h));
                u_band.push_back(f.band);
            }
        }
    }
    if (fits.empty()) {
        if (best_count >= 0) out[ref].cause = IonoFileCause::FewSites;
        return;
    }
    // The scale: MAD of the standardized residuals per band (kIonoBandMin values), else over all.
    double mad_all = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> v;
    if (u.size() >= kCrossSectionMin) {
        const auto [med, mad] = medianMad(u);
        mad_all = mad;
        if (mad > 0.0)
            for (const double x : u) v.push_back(std::abs(x - med) / mad);
    }
    std::map<int, double> mad_band;
    {
        std::map<int, std::vector<double>> per;
        for (std::size_t j = 0; j < u.size(); ++j) per[u_band[j]].push_back(u[j]);
        for (const auto& [b, vals] : per)
            if (vals.size() >= kIonoBandMin) mad_band[b] = medianMad(vals).second;
    }
    // The degrees of freedom, pooled with the previous epochs of the run.
    const CrossSectionTail tail = crossSectionTailPooled(pool, v, kIonoNuFitP2, kIonoEpochAlpha);
    bool any = false;
    double ref_t = 0.0, ref_nu = 0.0;
    for (const PlaneFit& f : fits) {
        IonoFileCorrection& c = out[f.i];
        c.value_m = f.value;
        c.leverage_u = f.leverage_u;
        c.n_sites = f.n_sites;
        c.inside = f.inside;
        c.elevation_net_deg = f.elevation_net_deg;
        const auto mb = mad_band.find(f.band);
        const double mad = mb != mad_band.end() ? mb->second : mad_all;
        if (!tail.formed || !(mad > 0.0)) {
            c.cause = IonoFileCause::TooFew;
            continue;
        }
        fillScale(c, mad, std::sqrt(1.0 + f.leverage_u), tail.nu);
        ref_t = c.t_crit;
        ref_nu = c.nu;
        if (!f.inside) {
            c.cause = IonoFileCause::OutsideHull;
            continue;
        }
        c.valid = true;
        any = true;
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
            const NetworkIonoLink* l = linkOf(links, r, cr.sat);
            if (usable(l)) {
                el += l->elevation_deg;
                ++n;
            }
        }
        cr.elevation_net_deg = n > 0 ? el / n : 0.0;
    } else {
        cr.cause = IonoFileCause::TooFew;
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
        const NetworkIonoLink* la = linkOf(links, a, sats[i].sat);
        const NetworkIonoLink* lb = linkOf(links, b, sats[i].sat);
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
    if (cand.size() < kMinPairSatellites) {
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
        fillScale(c, mad, 1.0, tail.nu);
        const NetworkIonoLink* la = linkOf(links, a, c.sat);
        const NetworkIonoLink* lb = linkOf(links, b, c.sat);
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

int ionoSameEpochBand(double elevation_deg, double cut_deg) {
    int band = 0;
    for (const double edge : { 20.0, 35.0, 50.0 })
        if (edge > cut_deg && elevation_deg >= edge) ++band;
    return band;
}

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
                              std::vector<IonoFileCorrection>& out) {
    if (idx.empty()) return;
    const char cons = sats[idx.front()].sat[0];
    switch (settings.combine) {
    case IonoFileCombine::Plane:
        planeSameEpoch(settings, links, idx, sats, offsets, pools.plane[cons], out);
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
