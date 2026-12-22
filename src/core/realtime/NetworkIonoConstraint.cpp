#include "realtime/NetworkIonoConstraint.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include <Eigen/Dense>
#include <fmt/format.h>

#include "math/RobustStats.hpp"
#include "math/StudentT.hpp"

namespace GnssProcessor {
namespace {

constexpr int kMinPlaneReceivers = 4;     ///< Receivers a plane needs (three unknowns plus one check).
constexpr double kHalfPi = 1.5707963267948966;   ///< Variance factor of a median of n values: pi / (2 n).

/// Corrections of one constellation from two receivers at the site.
void pairCorrections(const IonoFileSettings& st, const NetworkIonoEpoch& links, const std::vector<std::size_t>& idx,
                     const std::vector<IonoFileUserSat>& sats, std::vector<IonoFileCorrection>& out) {
    const std::string& a = st.stations[0];
    const std::string& b = st.stations[1];
    std::vector<std::size_t> cand;
    std::vector<double> d;
    if (!ionoPairDifferences(st, links, idx, sats, cand, d, out)) return;
    const double m = RobustStats::median(d);
    for (std::size_t k = 0; k < cand.size(); ++k) {
        IonoFileCorrection& c = out[cand[k]];
        if (std::abs(d[k] - m) > st.test_k * c.sigma_m) {
            c.cause = IonoFileCause::Disagree;
            continue;
        }
        const NetworkIonoLink* la = networkIonoLinkOf(links, a, c.sat);
        const NetworkIonoLink* lb = networkIonoLinkOf(links, b, c.sat);
        c.valid = true;
        c.value_m = 0.5 * (la->iono_m + lb->iono_m + m);
    }
}

/// Corrections of one constellation from one receiver.
void singleCorrections(const IonoFileSettings& st, const NetworkIonoEpoch& links, const std::vector<std::size_t>& idx,
                       const std::vector<IonoFileUserSat>& sats, std::vector<IonoFileCorrection>& out) {
    for (const std::size_t i : idx) {
        const NetworkIonoLink* l = networkIonoLinkOf(links, st.stations[0], sats[i].sat);
        if (!l) {
            out[i].cause = IonoFileCause::Missing;
        } else if (l->elevation_deg < st.min_elev_deg) {
            out[i].cause = IonoFileCause::LowElevation;
        } else if (!l->integer) {
            out[i].cause = IonoFileCause::NotInteger;
        } else {
            out[i].valid = true;
            out[i].value_m = l->iono_m;
            out[i].elevation_net_deg = l->elevation_deg;
        }
    }
}

/// Corrections of one constellation from a plane over the receivers, evaluated at the user.
void planeCorrections(const IonoFileSettings& st, const NetworkIonoEpoch& links, const std::vector<std::size_t>& idx,
                      const std::vector<IonoFileUserSat>& sats, const IonoFileOffsets& offsets,
                      std::vector<IonoFileCorrection>& out) {
    std::vector<std::string> rx;   // receivers with a position
    for (const auto& s : st.stations)
        if (offsets.count(s)) rx.push_back(s);
    const auto above = [&](const NetworkIonoLink* l) { return l && l->elevation_deg >= st.min_elev_deg; };
    const auto usable = [&](const NetworkIonoLink* l) { return above(l) && l->integer; };
    // Reference: usable (above the cut, integer) at the most receivers, then the highest elevation at the user.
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
    if (best_count < kMinPlaneReceivers) {
        for (const std::size_t i : idx) out[i].cause = IonoFileCause::TooFew;
        return;
    }
    bool any = false;
    double ref_el = 0.0;
    int ref_n = 0;
    for (const auto& r : rx) {
        const NetworkIonoLink* lr = networkIonoLinkOf(links, r, sats[ref].sat);
        if (usable(lr)) {
            ref_el += lr->elevation_deg;
            ++ref_n;
        }
    }
    for (const std::size_t i : idx) {
        if (i == ref) continue;
        int present = 0, high = 0;
        double el_sum = 0.0;
        Eigen::MatrixXd A(static_cast<Eigen::Index>(rx.size()), 3);
        Eigen::VectorXd y(static_cast<Eigen::Index>(rx.size()));
        Eigen::Index n = 0;
        for (const auto& r : rx) {
            const NetworkIonoLink* ls = networkIonoLinkOf(links, r, sats[i].sat);
            const NetworkIonoLink* lr = networkIonoLinkOf(links, r, sats[ref].sat);
            if (ls) ++present;
            if (above(ls) && above(lr)) ++high;
            if (!usable(ls) || !usable(lr)) continue;
            const auto& en = offsets.at(r);
            A(n, 0) = 1.0;
            A(n, 1) = en[0];
            A(n, 2) = en[1];
            y(n) = ls->iono_m - lr->iono_m;
            el_sum += ls->elevation_deg;
            ++n;
        }
        if (n < kMinPlaneReceivers) {
            out[i].cause = present < kMinPlaneReceivers ? IonoFileCause::Missing
                         : high < kMinPlaneReceivers    ? IonoFileCause::LowElevation
                                                        : IonoFileCause::NotInteger;
            continue;
        }
        const Eigen::Vector3d coef = A.topRows(n).colPivHouseholderQr().solve(y.head(n));
        out[i].valid = true;
        out[i].value_m = coef(0);
        out[i].elevation_net_deg = el_sum / static_cast<double>(n);
        any = true;
    }
    if (any) {
        out[ref].valid = true;
        out[ref].value_m = 0.0;
        out[ref].elevation_net_deg = ref_el / static_cast<double>(ref_n);
    } else {
        out[ref].cause = IonoFileCause::TooFew;
    }
}

/// Whether @p sat is its constellation's pivot: its slant state is in no row.
bool isPivot(const std::map<std::string, IonoFileUserState>& state, const std::string& sat) {
    const auto it = state.find(sat);
    return it != state.end() && it->second.pivot;
}

}  // namespace

const char* ionoFileCauseName(IonoFileCause cause) {
    switch (cause) {
    case IonoFileCause::Missing:      return "missing";
    case IonoFileCause::NotInteger:   return "not integer";
    case IonoFileCause::Disagree:     return "disagree";
    case IonoFileCause::TooFew:       return "too few";
    case IonoFileCause::LowElevation: return "low elevation";
    case IonoFileCause::Innovation:   return "innovation";
    case IonoFileCause::Pivot:        return "pivot";
    case IonoFileCause::OutsideHull:  return "outside hull";
    case IonoFileCause::FewSites:     return "few sites";
    case IonoFileCause::ReferenceNotInteger: return "reference not integer";
    case IonoFileCause::Count:        break;
    }
    return "?";
}

bool parseIonoFileCombine(const std::string& name, IonoFileCombine& combine) {
    if (name == "pair") combine = IonoFileCombine::Pair;
    else if (name == "plane") combine = IonoFileCombine::Plane;
    else if (name == "single") combine = IonoFileCombine::Single;
    else if (name == "nearest") combine = IonoFileCombine::Nearest;
    else return false;
    return true;
}

bool parseIonoFileSigmaForm(const std::string& name, IonoFileSigmaForm& form) {
    if (name == "table") form = IonoFileSigmaForm::Table;
    else if (name == "epoch") form = IonoFileSigmaForm::Epoch;
    else return false;
    return true;
}

double IonoFileSettings::sigma(double elevation_deg, char constellation) const {
    const auto own = sigma_by_system.find(constellation);
    const std::vector<double>& table = own == sigma_by_system.end() ? sigma_m : own->second;
    if (sigma_elev_deg.empty() || table.size() != sigma_elev_deg.size()) return -1.0;
    std::size_t k = 0;
    while (k + 1 < sigma_elev_deg.size() && elevation_deg >= sigma_elev_deg[k + 1]) ++k;
    return table[k];
}

IonoFileOffsets ionoFileOffsets(const std::array<double, 3>& user_ecef,
                                const std::map<std::string, std::array<double, 3>>& receivers) {
    const double lon = std::atan2(user_ecef[1], user_ecef[0]);
    const double lat = std::atan2(user_ecef[2], std::hypot(user_ecef[0], user_ecef[1]));
    const Eigen::Vector3d east(-std::sin(lon), std::cos(lon), 0.0);
    const Eigen::Vector3d north(-std::sin(lat) * std::cos(lon), -std::sin(lat) * std::sin(lon), std::cos(lat));
    IonoFileOffsets out;
    for (const auto& [name, p] : receivers) {
        const Eigen::Vector3d d(p[0] - user_ecef[0], p[1] - user_ecef[1], p[2] - user_ecef[2]);
        out[name] = { d.dot(east) / 1000.0, d.dot(north) / 1000.0 };
    }
    return out;
}

bool ionoPairDifferences(const IonoFileSettings& st, const NetworkIonoEpoch& links, const std::vector<std::size_t>& idx,
                         const std::vector<IonoFileUserSat>& sats, std::vector<std::size_t>& cand,
                         std::vector<double>& d, std::vector<IonoFileCorrection>& out) {
    const std::string& a = st.stations[0];
    const std::string& b = st.stations[1];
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
        return false;
    }
    return true;
}

std::vector<IonoFileCorrection> ionoFileCorrections(const IonoFileSettings& settings, const NetworkIonoEpoch* links,
                                                    const std::vector<IonoFileUserSat>& sats,
                                                    const IonoFileOffsets& offsets) {
    std::vector<IonoFileCorrection> out(sats.size());
    std::map<char, std::vector<std::size_t>> by_cons;
    for (std::size_t i = 0; i < sats.size(); ++i) {
        out[i].sat = sats[i].sat;
        out[i].sigma_m = settings.sigma(sats[i].elevation_deg, sats[i].sat.empty() ? char(0) : sats[i].sat[0]);
        if (!links || sats[i].sat.empty() || out[i].sigma_m < 0.0) {
            out[i].cause = IonoFileCause::Missing;
            continue;
        }
        by_cons[sats[i].sat[0]].push_back(i);
    }
    if (!links) return out;
    for (const auto& [cons, idx] : by_cons) {
        switch (settings.combine) {
        case IonoFileCombine::Pair:   pairCorrections(settings, *links, idx, sats, out); break;
        case IonoFileCombine::Single: singleCorrections(settings, *links, idx, sats, out); break;
        case IonoFileCombine::Plane:  planeCorrections(settings, *links, idx, sats, offsets, out); break;
        case IonoFileCombine::Nearest:   // same-epoch form only (the loader refuses the table form)
            for (const std::size_t i : idx) out[i].cause = IonoFileCause::TooFew;
            break;
        }
    }
    return out;
}

std::vector<IonoFileCorrection> NetworkIonoConstraint::corrections(const NetworkIonoEpoch* links,
                                                                  const std::vector<IonoFileUserSat>& sats,
                                                                  const IonoFileOffsets& offsets, double gps_seconds) {
    if (settings_.sigma_form == IonoFileSigmaForm::Table) return ionoFileCorrections(settings_, links, sats, offsets);
    std::vector<IonoFileCorrection> out(sats.size());
    std::map<char, std::vector<std::size_t>> by_cons;
    for (std::size_t i = 0; i < sats.size(); ++i) {
        out[i].sat = sats[i].sat;
        if (!links || sats[i].sat.empty()) {
            out[i].cause = IonoFileCause::Missing;
            continue;
        }
        by_cons[sats[i].sat[0]].push_back(i);
    }
    epoch_residuals_.clear();
    epoch_t_ = gps_seconds;
    const bool want_residuals = settings_.error_state || settings_.local;
    if (links)
        for (const auto& [cons, idx] : by_cons)
            ionoSameEpochCorrections(settings_, *links, idx, sats, offsets, gps_seconds, pools_, out,
                                     want_residuals ? &epoch_residuals_[cons] : nullptr);
    for (const auto& c : out) {
        if (c.sat.empty()) continue;
        IonoFileCounters& cnt = counters_[c.sat[0]];
        if (c.valid) ++cnt.corrections;
        else ++cnt.withheld[static_cast<std::size_t>(c.cause)];
    }
    if (settings_.local) applyLocal_(out, offsets);
    return out;
}

void NetworkIonoConstraint::applyLocal_(std::vector<IonoFileCorrection>& out, const IonoFileOffsets& offsets) {
    const IonoLocalBudget& budget = settings_.local_budget;
    local_switched_.clear();
    // Each constellation's fit at this epoch, from the epochs before it (causal).
    std::map<char, std::pair<const IonoLocalFit*, IonoLocalFitCause>> fits;
    for (const auto& c : out) {
        if (c.sat.empty() || fits.count(c.sat[0])) continue;
        IonoLocalFitCause cause = IonoLocalFitCause::Short;
        const IonoLocalFit* fit = local_window_[c.sat[0]].fitAt(epoch_t_, budget, cause);
        fits[c.sat[0]] = { fit, cause };
    }
    // Each satellite's sites (positions about the user) and residuals, from its own plane.
    struct Plane {
        std::vector<std::array<double, 2>> en;
        std::vector<double> e;
        std::set<std::string> sites;
    };
    std::map<std::string, Plane> planes;
    for (const auto& [cons, res] : epoch_residuals_)
        for (const auto& r : res) {
            const auto it = offsets.find(r.site);
            if (it == offsets.end()) continue;
            Plane& p = planes[r.sat];
            p.en.push_back(it->second);
            p.e.push_back(r.residual_m);
            p.sites.insert(r.site);
        }
    enum class Off { None, NoFit, Refused, Plane };
    std::set<std::string> offered;
    for (auto& c : out) {
        if (c.sat.empty()) continue;
        offered.insert(c.sat);
        const char cons = c.sat[0];
        IonoFileCounters& cnt = counters_[cons];
        Off off = Off::Plane;
        const auto pl = planes.find(c.sat);
        // The plane reference (zero correction, zero sigma) carries no term: its error cancels in the rows.
        if (c.valid && c.sigma_m > 0.0 && pl != planes.end()) {
            const auto& [fit, cause] = fits[cons];
            if (!fit) {
                const bool no_fit = cause == IonoLocalFitCause::Short || cause == IonoLocalFitCause::FewValues;
                off = no_fit ? Off::NoFit : Off::Refused;
                ++(no_fit ? cnt.local_no_fit : cnt.local_refused);
            } else {
                const IonoLocalTerm term = ionoLocalTerm(pl->second.en, pl->second.e, *fit, budget.shape);
                if (term.ok) {
                    const double amp = local_window_[cons].amplitude(epoch_t_, term.plane_s2_m2, budget);
                    c.sigma_plane_m = c.sigma_m;
                    c.local_delta_m = term.delta_m;
                    c.value_m += term.delta_m;
                    c.sigma_m = std::sqrt(term.var_m2 * amp);
                    c.scale_m = c.sigma_m;
                    c.t_crit = kIonoLocalTestK;
                    c.local = true;
                    off = Off::None;
                    ++cnt.local_applied;
                    cnt.local_sum_abs_delta_m += std::abs(term.delta_m);
                    cnt.local_sum_sigma_ratio += c.sigma_m / c.sigma_plane_m;
                }
            }
        }
        // The edges: on, off by cause, and the sites entering or leaving an applied satellite's set.
        LocalUse& use = local_use_[c.sat];
        if (c.local) {
            if (!use.on) {
                ++cnt.local_on;
                local_switched_.insert(c.sat);
                local_events_.push_back(fmt::format("local term on {}", c.sat));
            } else {
                for (const auto& s : pl->second.sites)
                    if (!use.sites.count(s)) ++cnt.local_site_in;
                for (const auto& s : use.sites)
                    if (!pl->second.sites.count(s)) ++cnt.local_site_out;
            }
            use.on = true;
            use.sites = pl->second.sites;
        } else if (use.on) {
            ++(off == Off::NoFit ? cnt.local_off_no_fit : off == Off::Refused ? cnt.local_off_refused
                                                                              : cnt.local_off_plane);
            local_switched_.insert(c.sat);
            local_events_.push_back(fmt::format("local term off {} ({})", c.sat,
                                                off == Off::NoFit ? "no fit" : off == Off::Refused ? "fit refused"
                                                                                                    : "plane"));
            use = LocalUse{};
        }
    }
    // A satellite the user no longer offers ends its term (cause plane).
    for (auto& [sat, use] : local_use_) {
        if (!use.on || offered.count(sat) || sat.empty()) continue;
        ++counters_[sat[0]].local_off_plane;
        local_switched_.insert(sat);
        local_events_.push_back(fmt::format("local term off {} (plane)", sat));
        use = LocalUse{};
    }
    // The epoch's residuals into the windows, after its own terms.
    for (const auto& [cons, res] : epoch_residuals_) addLocalEpoch_(epoch_t_, cons, res, offsets);
}

void NetworkIonoConstraint::addLocalEpoch_(double t, char cons, const std::vector<IonoSiteResidual>& residuals,
                                           const IonoFileOffsets& offsets) {
    std::map<std::string, std::pair<std::vector<std::array<double, 2>>, std::vector<double>>> by_sat;
    for (const auto& r : residuals) {
        const auto it = offsets.find(r.site);
        if (it == offsets.end()) continue;
        by_sat[r.sat].first.push_back(it->second);
        by_sat[r.sat].second.push_back(r.residual_m);
    }
    IonoLocalSums sums;
    double s2_sum = 0.0;
    long s2_n = 0;
    for (const auto& [sat, p] : by_sat) {
        ionoLocalAccumulate(p.first, p.second, sums);
        if (p.second.size() <= 3) continue;
        double ss = 0.0;
        for (const double e : p.second) ss += e * e;
        s2_sum += ss / static_cast<double>(p.second.size() - 3);
        ++s2_n;
    }
    local_window_[cons].add(t, sums, s2_sum, s2_n, settings_.local_budget);
}

// The test: k sigma with the table's sigma, or t(nu; 1 - alpha / 2) times the t scale of the same-epoch form (its
// critical value is carried by each correction; the user's own variance P enters both, unmeasured in the latter).
double NetworkIonoConstraint::testScale_(const IonoFileCorrection& c) const {
    return settings_.sigma_form == IonoFileSigmaForm::Epoch ? c.scale_m : c.sigma_m;
}

double NetworkIonoConstraint::testK_(const IonoFileCorrection& c) const {
    return settings_.sigma_form == IonoFileSigmaForm::Epoch ? c.t_crit : settings_.test_k;
}

// The pivot of each constellation (its slant state is in no row) and its hand-overs.
std::map<char, std::string> NetworkIonoConstraint::trackPivots_(const std::map<std::string, IonoFileUserState>& state,
                                                               IonoFileDecision& dec) {
    std::map<char, std::string> pivot_now;
    for (const auto& [sat, st] : state)
        if (st.pivot && !sat.empty()) pivot_now[sat[0]] = sat;
    for (const auto& [cons, sat] : pivot_now) {
        const auto it = pivot_.find(cons);
        if (it != pivot_.end() && it->second != sat) {
            ++counters_[cons].pivot_handovers;
            dec.events.push_back(fmt::format("pivot {} -> {}", it->second, sat));
        }
        pivot_[cons] = sat;
    }
    return pivot_now;
}

// The innovation test, per constellation, over the non-pivot satellites with a correction and a state.
NetworkIonoConstraint::InnovationTest NetworkIonoConstraint::testInnovations_(
    const std::vector<IonoFileCorrection>& corr, const std::map<std::string, IonoFileUserState>& state) const {
    InnovationTest test{ std::vector<bool>(corr.size(), true), std::vector<double>(corr.size(), 0.0),
                         std::vector<double>(corr.size(), 0.0) };
    std::map<char, std::vector<std::size_t>> cand;
    for (std::size_t i = 0; i < corr.size(); ++i)
        if (corr[i].valid && state.count(corr[i].sat) && !isPivot(state, corr[i].sat))
            cand[corr[i].sat[0]].push_back(i);
    for (const auto& [cons, idx] : cand) {
        std::vector<double> u;
        for (const std::size_t i : idx) u.push_back(corr[i].value_m - state.at(corr[i].sat).x_m);
        if (idx.size() >= 3) {
            // The centre is the median of u over the held satellites when two or more are held (a satellite whose
            // integers are not held rests on code and can sit decimetres off), otherwise over all; its own variance,
            // about pi / (2 n) times the typical variance of one value, enters every bound.
            std::vector<double> var(idx.size()), u_c, var_c;
            for (std::size_t j = 0; j < idx.size(); ++j) {
                const std::size_t i = idx[j];
                var[j] = testScale_(corr[i]) * testScale_(corr[i]) + std::max(0.0, state.at(corr[i].sat).var_m2);
                if (state.at(corr[i].sat).held) {
                    u_c.push_back(u[j]);
                    var_c.push_back(var[j]);
                }
            }
            if (u_c.size() < 2) {
                u_c = u;
                var_c = var;
            }
            const double m = RobustStats::median(u_c);
            const double var_centre = kHalfPi / static_cast<double>(u_c.size()) * RobustStats::median(var_c);
            for (std::size_t j = 0; j < idx.size(); ++j) {
                const std::size_t i = idx[j];
                test.innov[i] = u[j] - m;
                test.bound[i] = testK_(corr[i]) * std::sqrt(var[j] + var_centre);
                test.ok[i] = std::abs(test.innov[i]) <= test.bound[i];
            }
        } else if (idx.size() == 2) {
            double var = 0.0;
            for (const std::size_t i : idx)
                var += testScale_(corr[i]) * testScale_(corr[i]) + std::max(0.0, state.at(corr[i].sat).var_m2);
            const double kk = testK_(corr[idx[0]]);
            const bool ok = std::abs(u[0] - u[1]) <= kk * std::sqrt(var);
            for (std::size_t j = 0; j < 2; ++j) {
                test.innov[idx[j]] = u[j] - u[1 - j];
                test.bound[idx[j]] = kk * std::sqrt(var);
                test.ok[idx[j]] = ok;
            }
        }
    }
    return test;
}

// Each offered satellite's state.
void NetworkIonoConstraint::stepUses_(const std::vector<IonoFileCorrection>& corr,
                                      const std::map<std::string, IonoFileUserState>& state,
                                      const InnovationTest& test, IonoFileDecision& dec) {
    std::set<std::string> offered;
    for (std::size_t i = 0; i < corr.size(); ++i) {
        const IonoFileCorrection& c = corr[i];
        if (c.sat.empty()) continue;
        offered.insert(c.sat);
        IonoFileCounters& cnt = counters_[c.sat[0]];
        const bool has_state = state.count(c.sat) > 0;
        const bool pivot = isPivot(state, c.sat);
        const bool passing = c.valid && has_state && !pivot && test.ok[i];
        const IonoFileCause cause = pivot ? IonoFileCause::Pivot
                                  : !c.valid ? c.cause
                                  : !has_state ? IonoFileCause::Missing
                                               : IonoFileCause::Innovation;
        SatUse& use = use_[c.sat];
        if (pivot && !use.active) {   // the pivot (never active): a later return is validated
            use.released = true;
            use.streak = 0;
            continue;
        }
        if (use.active) {
            if (passing) continue;
            use.active = false;
            use.released = true;
            use.streak = 0;
            ++cnt.releases[static_cast<std::size_t>(cause)];
            if (cause == IonoFileCause::Innovation) {
                dec.refloat.push_back(c.sat);
                ++cnt.refloats;
                dec.events.push_back(fmt::format("release {} innovation {:+.4f} m (bound {:.4f} m), refloat", c.sat,
                                                 test.innov[i], test.bound[i]));
            } else {
                dec.events.push_back(fmt::format("release {} {}", c.sat, ionoFileCauseName(cause)));
            }
        } else if (passing) {
            if (!use.released) {
                use.active = true;
                ++cnt.first_uses;
            } else if (++use.streak >= settings_.return_ep) {
                use.active = true;
                use.streak = 0;
                ++cnt.returns_validated;
                dec.events.push_back(fmt::format("return {}", c.sat));
            }
        } else {
            if (use.released && use.streak > 0) {
                ++cnt.returns_failed;
                dec.events.push_back(fmt::format("return failed {} {}", c.sat, ionoFileCauseName(cause)));
            }
            use.streak = 0;
        }
    }
    // Active satellites the user no longer offers.
    for (auto& [sat, use] : use_) {
        if (!use.active || offered.count(sat)) continue;
        use.active = false;
        use.released = true;
        use.streak = 0;
        ++counters_[sat[0]].releases[static_cast<std::size_t>(IonoFileCause::Missing)];
        dec.events.push_back(fmt::format("release {} missing (not offered)", sat));
    }
}

// The per-satellite results (the trace reads them), and the applied corrections beyond 2 and 3 sigma.
void NetworkIonoConstraint::recordResults_(const std::vector<IonoFileCorrection>& corr,
                                           const std::map<std::string, IonoFileUserState>& state,
                                           const InnovationTest& test, IonoFileDecision& dec) {
    const bool epoch_form = settings_.sigma_form == IonoFileSigmaForm::Epoch;
    for (std::size_t i = 0; i < corr.size(); ++i) {
        if (corr[i].sat.empty()) continue;
        IonoFileSatResult r;
        r.sat = corr[i].sat;
        r.tested = corr[i].valid && state.count(corr[i].sat) > 0 && !isPivot(state, corr[i].sat);
        r.innov_m = test.innov[i];
        r.bound_m = test.bound[i];
        r.active = use_[corr[i].sat].active;
        dec.sats.push_back(r);
        if (r.active && r.tested && test.bound[i] > 0.0) {
            // innovation over the test's scale
            const double z = std::abs(test.innov[i]) * testK_(corr[i]) / test.bound[i];
            IonoFileCounters& cnt = counters_[corr[i].sat[0]];
            auto& by = beyond_by_sat_[corr[i].sat];
            if (z > 2.0) { ++cnt.beyond2; ++by[0]; }
            if (z > 3.0) { ++cnt.beyond3; ++by[1]; }
            if (corr[i].local) {   // local: the null of z is the normal one
                cnt.expected2 += std::erfc(2.0 / std::sqrt(2.0));
                cnt.expected3 += std::erfc(3.0 / std::sqrt(2.0));
            } else if (epoch_form && corr[i].nu > 0.0) {   // the null of z is the row's own t(nu)
                cnt.expected2 += StudentT::twoSidedTail(2.0, corr[i].nu);
                cnt.expected3 += StudentT::twoSidedTail(3.0, corr[i].nu);
            }
        }
    }
}

// Rows: per constellation, the active satellites against the pivot (when active) or the highest one.
std::vector<IonoFileRows> NetworkIonoConstraint::formRows_(const std::vector<IonoFileCorrection>& corr,
                                                           const std::map<std::string, IonoFileUserState>& state,
                                                           const std::map<std::string, double>& elevation,
                                                           const std::map<char, std::string>& pivot_now,
                                                           IonoFileDecision& dec) {
    std::vector<IonoFileRows> formed;
    std::map<char, std::vector<std::string>> active;
    for (const auto& c : corr)
        if (!c.sat.empty() && use_[c.sat].active) active[c.sat[0]].push_back(c.sat);
    for (auto& [cons, sats] : active) {
        // pivot_anchor: the pivot is the reference when its correction passes the screen (each satellite one row).
        std::set<std::string> refused;   // satellites the screen refused this epoch: no row
        const std::string anchor =
            settings_.pivot_anchor ? anchorPivot_(cons, corr, state, elevation, pivot_now, dec, refused) : "";
        if (!refused.empty())
            sats.erase(std::remove_if(sats.begin(), sats.end(), [&](const std::string& s) { return refused.count(s) > 0; }),
                       sats.end());
        if (sats.size() < (anchor.empty() ? 2u : 1u)) continue;
        auto elev = [&](const std::string& s) {
            const auto it = elevation.find(s);
            return it == elevation.end() ? 0.0 : it->second;
        };
        // The reference: the active satellite with the highest elevation (the pivot is never active), or the anchor.
        const std::string ref = !anchor.empty() ? anchor : *std::max_element(
            sats.begin(), sats.end(), [&](const std::string& a, const std::string& b) { return elev(a) < elev(b); });
        IonoFileRows rows;
        rows.constellation = cons;
        rows.reference = ref;
        for (const auto& s : sats)
            if (s != ref) rows.sats.push_back(s);
        formed.push_back(std::move(rows));
    }
    return formed;
}

IonoFileDecision NetworkIonoConstraint::decide(const std::vector<IonoFileCorrection>& corr,
                                               const std::map<std::string, IonoFileUserState>& state,
                                               const std::map<std::string, double>& elevation) {
    IonoFileDecision dec;
    dec.events = std::move(local_events_);   // local: the edges of this epoch's corrections (empty without it)
    local_events_.clear();
    const std::map<char, std::string> pivot_now = trackPivots_(state, dec);
    const InnovationTest test = testInnovations_(corr, state);
    stepUses_(corr, state, test, dec);
    recordResults_(corr, state, test, dec);
    std::vector<IonoFileRows> formed = formRows_(corr, state, elevation, pivot_now, dec);
    if (settings_.error_state) stepRowError_(corr, formed, dec);
    for (auto& rows : formed) {
        if (rows.sats.empty()) continue;   // every row withheld by the error model
        IonoFileCounters& cnt = counters_[rows.constellation];
        ++cnt.epochs_with_rows;
        cnt.rows += static_cast<long>(rows.sats.size());
        dec.rows.push_back(std::move(rows));
    }
    return dec;
}

void NetworkIonoConstraint::stepRowError_(const std::vector<IonoFileCorrection>& corr,
                                          std::vector<IonoFileRows>& rows, IonoFileDecision& dec) {
    // Per constellation of the epoch: its plane reference, its corrections' sigmas and its rows (if any).
    std::map<char, std::string> plane_ref;
    std::map<std::string, const IonoFileCorrection*> by_sat;
    for (const auto& c : corr) {
        if (c.sat.empty()) continue;
        by_sat[c.sat] = &c;
        if (!plane_ref.count(c.sat[0]) || plane_ref[c.sat[0]].empty()) plane_ref[c.sat[0]] = c.reference;
    }
    for (const auto& [cons, ref] : plane_ref) {
        IonoFileRows* r = nullptr;
        for (auto& x : rows)
            if (x.constellation == cons) r = &x;
        // The satellites whose corrections enter the rows: each row satellite and the row reference (the plane
        // reference with sigma 0, its correction zero by construction); the model leaves out its frame satellite.
        std::vector<IonoRowSigma> with_error;
        if (r) {
            std::vector<std::string> members = r->sats;
            members.push_back(r->reference);
            for (const auto& s : members) {
                const auto it = by_sat.find(s);
                if (it == by_sat.end() || !it->second->valid) continue;
                if (s == ref) with_error.push_back({ s, 0.0, std::string() });
                else with_error.push_back({ s, it->second->sigma_m, it->second->sites, local_switched_.count(s) > 0 });
            }
        }
        const std::vector<IonoRowErrorStep> steps =
            row_error_.step(epoch_t_, cons, ref, epoch_residuals_[cons], with_error);
        // A row the model does not apply (after its pass's first, before the run has a correlation time) is withheld.
        for (const auto& st : steps) {
            if (!st.apply && r) r->sats.erase(std::remove(r->sats.begin(), r->sats.end(), st.sat), r->sats.end());
            dec.row_error.push_back(st);
        }
    }
}

std::string NetworkIonoConstraint::anchorPivot_(char cons, const std::vector<IonoFileCorrection>& corr,
                                               const std::map<std::string, IonoFileUserState>& state,
                                               const std::map<std::string, double>& elevation,
                                               const std::map<char, std::string>& pivot_now, IonoFileDecision& dec,
                                               std::set<std::string>& refused) {
    IonoFileCounters& cnt = counters_[cons];
    const auto pit = pivot_now.find(cons);
    const std::string p = pit == pivot_now.end() ? std::string() : pit->second;
    // Each satellite's correction minus its state (the pivot through its frozen value): one common level per epoch.
    struct Value { std::string sat; double u, var_c; const IonoFileUserState* st; double el; };
    std::vector<Value> vals;
    bool has_pivot = false;
    for (const auto& c : corr) {
        if (c.sat.empty() || c.sat[0] != cons || !c.valid) continue;
        const auto st = state.find(c.sat);
        if (st == state.end()) continue;
        has_pivot = has_pivot || (!p.empty() && c.sat == p);
        const auto e = elevation.find(c.sat);
        vals.push_back({ c.sat, c.value_m - st->second.x_m, c.sigma_m * c.sigma_m, &st->second,
                         e == elevation.end() ? 90.0 : e->second });
    }
    // The covariance by state class: the correction's variance on the diagonal, plus
    //  - the pivot: nothing (its state is the frame, frozen);
    //  - a held satellite: its slant state's current covariance, cross terms with the other held satellites included
    //    (the frame's common error comes in here);
    //  - a satellite not held: its slant state's variance at birth on the diagonal, no cross terms, until held (a float
    //    state fed by code is tested for a gross error only and carries almost no weight in the centre).
    const auto held = [&p](const Value& v) { return v.sat != p && v.st->held; };
    const std::size_t m = vals.size();
    CrossSectionSmallEpoch u;
    u.cov.assign(m * m, 0.0);
    for (std::size_t i = 0; i < m; ++i) {
        u.ids.push_back(vals[i].sat);
        u.x.push_back(vals[i].u);
        double var = vals[i].var_c;
        if (vals[i].sat != p) {
            if (held(vals[i])) {
                var += vals[i].st->var_m2;
            } else {
                const double sin_el = std::sin(vals[i].el * 3.14159265358979323846 / 180.0);
                var += settings_.state_birth_std_m * settings_.state_birth_std_m / std::max(sin_el * sin_el, 0.01);
            }
        }
        u.cov[i * m + i] = var;
        for (std::size_t j = 0; j < m; ++j) {
            if (j == i || !held(vals[i]) || !held(vals[j])) continue;
            const auto it = vals[i].st->cov_m2.find(vals[j].sat);
            if (it != vals[i].st->cov_m2.end()) u.cov[i * m + j] = it->second;
        }
    }
    CrossSectionSmallPool& pool = anchor_pool_[cons];
    crossSectionSmallPush(pool, u);
    std::vector<double>& scales = anchor_scales_[cons];
    const auto count = [&](const CrossSectionSmallTest& t) {
        scales.push_back(t.scale_raw);
        if (t.floored) ++cnt.anchor_floor_bound;
    };
    // One pass: every satellite against the others, each left out of its own centre and scale.
    for (std::size_t i = 0; i < m; ++i) {
        if (vals[i].sat == p) continue;
        const CrossSectionSmallTest t = crossSectionSmallTest(pool, vals[i].sat, kIonoFileAnchorAlpha,
                                                              kCrossSectionSmallMin, true);
        if (!t.formed) continue;
        count(t);
        ++(held(vals[i]) ? cnt.anchor_tested_held : cnt.anchor_tested_float);
        if (t.refused) {
            refused.insert(vals[i].sat);
            ++(held(vals[i]) ? cnt.anchor_refused_held : cnt.anchor_refused_float);
        }
    }
    // The refused satellites leave this epoch's centre and scale (the pivot's test, and the later epochs' scale): their
    // values, rows and columns of the covariance.
    if (!refused.empty()) {
        CrossSectionSmallEpoch& last = pool.epochs.back();
        std::vector<std::size_t> keep;
        for (std::size_t i = 0; i < last.ids.size(); ++i)
            if (!refused.count(last.ids[i])) keep.push_back(i);
        CrossSectionSmallEpoch kept;
        const std::size_t mk = keep.size();
        kept.cov.assign(mk * mk, 0.0);
        for (std::size_t a2 = 0; a2 < mk; ++a2) {
            kept.ids.push_back(last.ids[keep[a2]]);
            kept.x.push_back(last.x[keep[a2]]);
            for (std::size_t b2 = 0; b2 < mk; ++b2) kept.cov[a2 * mk + b2] = last.cov[keep[a2] * m + keep[b2]];
        }
        last = std::move(kept);
    }
    // Refusal and return: an event at both edges, per satellite.
    std::set<std::string>& before = anchor_refused_[cons];
    cnt.anchor_sat_refused += static_cast<long>(refused.size());
    for (const auto& id : refused)
        if (!before.count(id)) {
            ++cnt.anchor_sat_entries;
            dec.events.push_back(fmt::format("screen refuses {} (no row)", id));
        }
    for (const auto& id : before)
        if (!refused.count(id)) {
            ++cnt.anchor_sat_returns;
            dec.events.push_back(fmt::format("screen returns {}", id));
        }
    before = refused;
    if (!has_pivot) {
        ++cnt.anchor_missing;
        return {};
    }
    // The pivot against the others' GLS prediction, the scale pooled over the last epochs without the pivot.
    const CrossSectionSmallTest test = crossSectionSmallTest(pool, p, kIonoFileAnchorAlpha, kCrossSectionSmallMin, true);
    if (!test.formed) {
        ++cnt.anchor_few;
        return {};
    }
    count(test);
    ++cnt.anchor_tested_pivot;
    if (test.refused) {
        ++cnt.anchor_failed;
        dec.events.push_back(fmt::format("anchor {} refused: |T| {:.2f} > {:.2f} (nu {:.0f}, scale {:.4f} m)", p,
                                         std::abs(test.t), test.crit, test.nu, test.scale));
        return {};
    }
    ++cnt.anchored_epochs;
    const auto last = anchor_last_.find(cons);
    if (last != anchor_last_.end() && last->second != p) {
        ++cnt.anchor_handovers;
        dec.events.push_back(fmt::format("re-anchor {} -> {}", last->second, p));
    }
    anchor_last_[cons] = p;
    return p;
}

template <class Use>
void NetworkIonoConstraint::walkFileResiduals_(const NetworkIonoFile& file, double from, double to,
                                               const IonoFileOffsets& offsets, Use&& use) {
    IonoSameEpochPools pools;   // its own: the run's held reference starts at the first epoch
    for (const auto& [t, links] : file.epochsBetween(from, to)) {
        std::map<std::string, std::pair<double, int>> elev;   // satellite -> (sum, count) over the listed receivers
        for (const auto& station : settings_.stations) {
            const auto it = links->find(station);
            if (it == links->end()) continue;
            for (const auto& [sat, l] : it->second) {
                elev[sat].first += l.elevation_deg;
                ++elev[sat].second;
            }
        }
        std::vector<IonoFileUserSat> sats;
        for (const auto& [sat, e] : elev)
            if (!sat.empty()) sats.push_back({ sat, e.first / static_cast<double>(e.second) });
        std::map<char, std::vector<std::size_t>> by_cons;
        for (std::size_t i = 0; i < sats.size(); ++i) by_cons[sats[i].sat[0]].push_back(i);
        std::vector<IonoFileCorrection> out(sats.size());
        for (std::size_t i = 0; i < sats.size(); ++i) out[i].sat = sats[i].sat;
        for (const auto& [cons, idx] : by_cons) {
            std::vector<IonoSiteResidual> res;
            ionoSameEpochCorrections(settings_, *links, idx, sats, offsets, t, pools, out, &res);
            use(t, cons, res);
        }
    }
}

void NetworkIonoConstraint::primeRowError(const NetworkIonoFile& file, double start, const IonoFileOffsets& offsets) {
    if ((!settings_.error_state && !settings_.local) || primed_) return;
    primed_ = true;
    if (settings_.error_state)
        walkFileResiduals_(file, start - kIonoTauWindowSeconds, start, offsets,
                           [this](double t, char cons, const std::vector<IonoSiteResidual>& res) {
                               row_error_.prime(t, cons, res);
                           });
    if (settings_.local) {
        std::map<char, double> last;   // constellation -> its last primed epoch (one count per file epoch)
        walkFileResiduals_(file, start - settings_.local_budget.window_s, start, offsets,
                           [&](double t, char cons, const std::vector<IonoSiteResidual>& res) {
                               addLocalEpoch_(t, cons, res, offsets);
                               if (!last.count(cons) || last[cons] != t) ++counters_[cons].local_primed_epochs;
                               last[cons] = t;
                           });
    }
}

IonoFileRowSystem ionoFileRowSystem(const std::vector<IonoFileRows>& rows, const std::map<std::string, double>& value,
                                    const std::map<std::string, double>& sigma,
                                    const std::map<std::string, Eigen::Index>& column, const Eigen::VectorXd& x,
                                    const std::map<std::string, Eigen::Index>* error_column) {
    IonoFileRowSystem out;
    Eigen::Index m = 0;
    for (const auto& r : rows) m += static_cast<Eigen::Index>(r.sats.size());
    if (m == 0) return out;
    const Eigen::Index n = x.size();
    out.H = Eigen::MatrixXd::Zero(m, n);
    out.z = Eigen::VectorXd(m);
    out.R = Eigen::MatrixXd::Zero(m, m);
    Eigen::Index row = 0;
    for (const auto& r : rows) {
        const double cr = value.at(r.reference);
        const double sr = sigma.at(r.reference);
        const Eigen::Index ir = column.at(r.reference);
        const Eigen::Index first = row;
        for (const auto& s : r.sats) {
            const Eigen::Index is = column.at(s);
            out.H(row, is) = 1.0;
            out.H(row, ir) = -1.0;
            out.z(row) = (value.at(s) - cr) - (x(is) - x(ir));
            out.R(row, row) = sigma.at(s) * sigma.at(s);
            ++row;
        }
        out.R.block(first, first, row - first, row - first).array() += sr * sr;
    }
    if (!error_column) return out;
    // error_state: the corrections' errors are states (the plane reference's is zero and has none); the rows'
    // covariance is the floor.
    const auto errorOf = [&](const std::string& s) {
        const auto it = error_column->find(s);
        return it == error_column->end() ? Eigen::Index(-1) : it->second;
    };
    row = 0;
    for (const auto& r : rows) {
        const Eigen::Index er = errorOf(r.reference);
        for (const auto& s : r.sats) {
            const Eigen::Index es = errorOf(s);
            if (es >= 0) {
                out.H(row, es) += 1.0;
                out.z(row) -= x(es);
            }
            if (er >= 0) {
                out.H(row, er) -= 1.0;
                out.z(row) += x(er);
            }
            ++row;
        }
    }
    out.R = Eigen::MatrixXd::Identity(m, m) * kIonoRowErrorFloorM2;
    return out;
}

std::string NetworkIonoConstraint::localRunEndClause_(char cons, const IonoFileCounters& c) const {
    using C = IonoLocalFitCause;
    long restarts = 0;
    if (settings_.error_state) {
        const auto rc = row_error_.counters();
        const auto it = rc.find(cons);
        if (it != rc.end()) restarts = it->second.starts_local;
    }
    std::string fits = "no window";
    const auto w = local_window_.find(cons);
    if (w != local_window_.end()) {
        const auto& a = w->second.attempts();
        const auto n = [&a](C k) { return a[static_cast<std::size_t>(k)]; };
        fits = fmt::format("fit attempts {} fitted, {} without a fit (start-up {}, too few values {}), {} refused (too "
                           "few bins {}, slope {})", n(C::Ok), n(C::Short) + n(C::FewValues), n(C::Short),
                           n(C::FewValues), n(C::FewBins) + n(C::Slope), n(C::FewBins), n(C::Slope));
        if (w->second.lastCause() == C::Ok) {
            const IonoLocalFit& f = w->second.lastFit();
            fits += fmt::format(", last fit s_l {:.2f} cm, L {:.0f} km, sn {:.2f} cm", 100.0 * std::sqrt(f.signal_m2),
                                f.length_km, 100.0 * std::sqrt(f.nugget_m2));
        }
    }
    const double k = c.local_applied > 0 ? static_cast<double>(c.local_applied) : 1.0;
    return fmt::format("; local term: applied {}{}, on {}, off (no fit {}, refused {}, plane {}), satellite-epochs "
                       "without a fit {}, with a refused fit {}, sites in / out {} / {}, error-state restarts {}, mean "
                       "|delta| {:.2f} cm, mean sigma ratio {:.3f}, window primed from {} file epochs, {}",
                       c.local_applied, c.local_applied == 0 ? " (inert)" : "", c.local_on, c.local_off_no_fit,
                       c.local_off_refused, c.local_off_plane, c.local_no_fit, c.local_refused, c.local_site_in,
                       c.local_site_out, restarts, 100.0 * c.local_sum_abs_delta_m / k, c.local_sum_sigma_ratio / k,
                       c.local_primed_epochs, fits);
}

std::string NetworkIonoConstraint::runEndLine() const {
    static const char* kCombine[] = { "pair", "plane", "single", "nearest" };
    const bool epoch_form = settings_.sigma_form == IonoFileSigmaForm::Epoch;
    // The table form's line is unchanged: the same-epoch causes are printed in the same-epoch form only.
    const std::size_t n_causes = epoch_form ? static_cast<std::size_t>(IonoFileCause::Count)
                                            : static_cast<std::size_t>(IonoFileCause::OutsideHull);
    std::string stations;
    for (const auto& s : settings_.stations) stations += (stations.empty() ? "" : " ") + s;
    const std::string combine = settings_.combine == IonoFileCombine::Nearest
                                    ? fmt::format("nearest {}", settings_.nearest_sites)
                                    : std::string(kCombine[static_cast<int>(settings_.combine)]);
    std::string out = fmt::format("Network iono file ({}{}, {})", combine, epoch_form ? ", same-epoch sigma" : "",
                                  stations);
    if (counters_.empty()) return out + ": no satellite offered (inert)";
    for (const auto& [cons, c] : counters_) {
        std::string rel;
        for (std::size_t i = 0; i < n_causes; ++i)
            rel += fmt::format("{}{} {}", rel.empty() ? "" : ", ", ionoFileCauseName(static_cast<IonoFileCause>(i)),
                               c.releases[i]);
        std::string by;
        for (const auto& [sat, n] : beyond_by_sat_)
            if (!sat.empty() && sat[0] == cons && n[0] > 0)
                by += fmt::format("{}{} {}/{}", by.empty() ? "" : ", ", sat, n[0], n[1]);
        out += fmt::format("; {}: epochs with rows {}, rows {}, first uses {}, releases ({}), refloats {}, returns "
                           "validated {}, failed {}, pivot hand-overs {}, applied beyond 2 / 3 sigma {} / {}{}",
                           cons, c.epochs_with_rows, c.rows, c.first_uses, rel, c.refloats, c.returns_validated,
                           c.returns_failed, c.pivot_handovers, c.beyond2, c.beyond3,
                           by.empty() ? "" : " (" + by + ")");
        if (epoch_form)
            out += fmt::format(" against {:.1f} / {:.1f} expected under each row's own t", c.expected2, c.expected3);
        if (epoch_form) {
            std::string wh;
            for (std::size_t i = 0; i < n_causes; ++i)
                if (c.withheld[i] > 0)
                    wh += fmt::format("{}{} {}", wh.empty() ? "" : ", ",
                                      ionoFileCauseName(static_cast<IonoFileCause>(i)), c.withheld[i]);
            out += fmt::format(", satellite-epochs with a correction {}, without ({})", c.corrections,
                               wh.empty() ? "none" : wh);
        }
        if (settings_.pivot_anchor)
            out += fmt::format(", anchored to the pivot {} epochs (re-anchored at {} hand-overs; fallbacks: pivot "
                               "missing {}, too few {}, refused {}; other satellites refused {} satellite-epochs, "
                               "{} refusals, {} returns)", c.anchored_epochs, c.anchor_handovers,
                               c.anchor_missing, c.anchor_few, c.anchor_failed, c.anchor_sat_refused,
                               c.anchor_sat_entries, c.anchor_sat_returns);
        if (settings_.pivot_anchor) {
            const auto sc = anchor_scales_.find(cons);
            double med = 0.0;
            if (sc != anchor_scales_.end() && !sc->second.empty()) {
                std::vector<double> v = sc->second;
                std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
                med = v[v.size() / 2];
            }
            const long tests = c.anchor_tested_pivot + c.anchor_tested_held + c.anchor_tested_float;
            out += fmt::format("; screen by class: pivot tested {} refused {}, held tested {} refused {}, not held "
                               "tested {} refused {}; pooled scale median {:.2f}, the floor at 1 bound {} of {} tests",
                               c.anchor_tested_pivot, c.anchor_failed, c.anchor_tested_held, c.anchor_refused_held,
                               c.anchor_tested_float, c.anchor_refused_float, med, c.anchor_floor_bound, tests);
        }
        if (settings_.local) out += localRunEndClause_(cons, c);
    }
    if (settings_.error_state) out += "; error state: " + row_error_.runEndLine();
    return out;
}

}  // namespace GnssProcessor
