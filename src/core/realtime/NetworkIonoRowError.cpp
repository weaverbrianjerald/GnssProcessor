/**
 * @file NetworkIonoRowError.cpp
 * @brief The time-correlated error of the user's plane ionosphere rows (card IOS section 9, form 4); see the header.
 */

#include "realtime/NetworkIonoRowError.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include <fmt/format.h>

namespace GnssProcessor {

namespace {

std::string seriesKey(const IonoSiteResidual& r) { return r.site + "|" + r.sat + "|" + r.reference; }

}  // namespace

std::pair<double, double> ionoRowErrorTransition(double dt, double tau, double sbar) {
    const double phi = std::exp(-dt / tau);
    return { phi, sbar * sbar * (1.0 - phi * phi) };
}

void IonoCorrelationTime::add(double t, const std::vector<IonoSiteResidual>& residuals) {
    std::map<std::string, double> now;
    for (const auto& r : residuals) now[seriesKey(r)] = r.residual_m;

    // This epoch's pairs: the same series kIonoTauLagSeconds earlier.
    EpochSums s;
    s.t = t;
    for (const auto& [t0, earlier] : history_) {
        if (std::abs(t - kIonoTauLagSeconds - t0) > kIonoTauTimeTolerance) continue;
        for (const auto& [key, b] : now) {
            const auto a = earlier.find(key);
            if (a == earlier.end()) continue;
            s.ab += a->second * b;
            s.aa += a->second * a->second;
            s.bb += b * b;
            ++s.n;
        }
        break;
    }
    sums_.push_back(s);
    history_.emplace_back(t, std::move(now));
    while (!history_.empty() && history_.front().first < t - kIonoTauLagSeconds - kIonoTauTimeTolerance)
        history_.pop_front();
    // Later points within [t - W + L, t]: both points of each pair inside [t - W, t].
    const double oldest = t - (kIonoTauWindowSeconds - kIonoTauLagSeconds) - kIonoTauTimeTolerance;
    while (!sums_.empty() && sums_.front().t < oldest) sums_.pop_front();

    double ab = 0.0, aa = 0.0, bb = 0.0;
    std::size_t n = 0;
    for (const auto& e : sums_) {
        ab += e.ab;
        aa += e.aa;
        bb += e.bb;
        n += e.n;
    }
    pairs_ = n;
    tau_.reset();
    if (n < kIonoTauMinPairs || !(aa > 0.0) || !(bb > 0.0)) return;
    const double rho = std::clamp(ab / std::sqrt(aa * bb), kIonoTauRhoMin, kIonoTauRhoMax);
    tau_ = -kIonoTauLagSeconds / std::log(rho);
}

void IonoRowPasses::restartFrame_(const std::string& frame) {
    ++counters_.frame_restarts;
    counters_.ends_reference += static_cast<long>(passes_.size());
    passes_.clear();
    frame_ = frame;
}

std::vector<IonoRowErrorStep> IonoRowPasses::step(double t, const std::string& reference,
                                                  const std::vector<IonoRowSigma>& rows, std::optional<double> tau) {
    IonoRowErrorCounters& n = counters_;
    ++(tau ? n.epochs_with_tau : n.epochs_without_tau);
    std::map<std::string, const IonoRowSigma*> row_of;
    for (const auto& r : rows) row_of[r.sat] = &r;
    if (frame_.empty()) frame_ = reference;

    // Passes open before this epoch: every one may restart at a reference event, with that cause.
    std::set<std::string> had_pass;
    for (const auto& [sat, p] : passes_) had_pass.insert(sat);
    const std::size_t open_before = passes_.size();

    // A change of the plane reference: the frame is kept when the new reference has an open pass (each satellite
    // carries its pass when its site set equals its own last one and the reference's), or is the frame itself;
    // otherwise every pass restarts with the new reference as the frame.
    if (!reference_.empty() && reference != reference_) {
        ++n.reference_changes;
        const auto rp = passes_.find(reference);
        if (reference == frame_) {
            n.carried += static_cast<long>(passes_.size());
        } else if (rp == passes_.end()) {
            restartFrame_(reference);
        } else {
            const std::string ref_sites = rp->second.sites;
            for (auto it = passes_.begin(); it != passes_.end();) {
                const auto r = row_of.find(it->first);
                const bool carries = it->first == reference ||
                                     (r != row_of.end() && !ref_sites.empty() && r->second->sites == it->second.sites &&
                                      it->second.sites == ref_sites);
                if (carries || r == row_of.end()) {   // an absent satellite ends below, as left
                    if (carries) ++n.carried;
                    ++it;
                    continue;
                }
                ++n.ends_sites;
                ++n.ends_reference;
                it = passes_.erase(it);
            }
        }
    }
    // The local term switched on or off for a satellite: its row variance changes scale, so its pass restarts.
    std::set<std::string> local_restart;
    for (auto it = passes_.begin(); it != passes_.end();) {
        const auto r = row_of.find(it->first);
        if (r == row_of.end() || !r->second->restart) {
            ++it;
            continue;
        }
        local_restart.insert(it->first);
        it = passes_.erase(it);
    }
    // A satellite without a row this epoch ends its pass; a pass continues only from the previous epoch.
    for (auto it = passes_.begin(); it != passes_.end();) {
        const bool continues = row_of.count(it->first) && last_t_ &&
                               std::abs(it->second.last_t - *last_t_) <= kIonoTauTimeTolerance;
        if (continues) {
            ++it;
            continue;
        }
        ++n.ends_left;
        it = passes_.erase(it);
    }
    // The plane reference in the rows without a state, and not the frame: its zero correction cannot be expressed in
    // the frame, so every pass restarts with it as the frame.
    if (row_of.count(reference) && reference != frame_ && !passes_.count(reference) && open_before > 0)
        restartFrame_(reference);
    else if (row_of.count(reference) && reference != frame_ && !passes_.count(reference))
        frame_ = reference;   // nothing open: the reference simply becomes the frame

    std::vector<IonoRowErrorStep> out;
    out.reserve(rows.size());
    for (const auto& r : rows) {
        if (r.sat == frame_) continue;   // zero error by construction: no state, no step
        IonoRowErrorStep st;
        st.sat = r.sat;
        const double s2 = r.sigma_m * r.sigma_m;
        auto it = passes_.find(r.sat);
        if (it == passes_.end()) {
            st.start = local_restart.count(r.sat) ? IonoPassStart::LocalTerm
                     : had_pass.count(r.sat)      ? IonoPassStart::ReferenceChange
                     : seen_.count(r.sat)         ? IonoPassStart::Return
                                                  : IonoPassStart::First;
            ++(st.start == IonoPassStart::LocalTerm         ? n.starts_local
               : st.start == IonoPassStart::ReferenceChange ? n.starts_reference
               : st.start == IonoPassStart::Return          ? n.starts_return
                                                            : n.starts_first);
            Pass p;
            p.last_t = t;
            p.sum_s2 = s2;
            p.n_s2 = 1;
            p.sites = r.sites;
            passes_[r.sat] = p;
            seen_[r.sat] = true;
            st.birth_var_m2 = s2;
            st.sbar_m = r.sigma_m;
            st.apply = true;
            ++n.rows_applied;
            out.push_back(st);
            continue;
        }
        Pass& p = it->second;
        const double dt = t - p.last_t;
        p.last_t = t;
        if (r.sigma_m > 0.0) {   // the plane reference (zero correction) adds no sigma and keeps its sites
            p.sum_s2 += s2;
            ++p.n_s2;
            p.sites = r.sites;
        }
        ++p.k;
        st.k = p.k;
        st.sbar_m = std::sqrt(p.sum_s2 / static_cast<double>(p.n_s2));
        if (tau) {
            const auto [phi, q] = ionoRowErrorTransition(dt, *tau, st.sbar_m);
            st.propagate = true;
            st.phi = phi;
            st.q_m2 = q;
            st.apply = true;
            ++n.rows_applied;
        } else {
            ++n.rows_without_tau;
        }
        out.push_back(st);
    }
    reference_ = reference;
    last_t_ = t;
    return out;
}

std::vector<IonoRowErrorStep> IonoRowErrorModel::step(double t, char constellation, const std::string& reference,
                                                      const std::vector<IonoSiteResidual>& residuals,
                                                      const std::vector<IonoRowSigma>& rows) {
    Constellation& c = cons_[constellation];
    c.tau.add(t, residuals);
    return c.passes.step(t, reference, rows, c.tau.tau());
}

std::map<char, IonoRowErrorCounters> IonoRowErrorModel::counters() const {
    std::map<char, IonoRowErrorCounters> out;
    for (const auto& [sys, c] : cons_) out[sys] = c.passes.counters();
    return out;
}

void IonoRowErrorModel::prime(double t, char constellation, const std::vector<IonoSiteResidual>& residuals) {
    Constellation& c = cons_[constellation];
    c.tau.add(t, residuals);
    c.passes.countPrimed();
}

std::string IonoRowErrorModel::frame(char constellation) const {
    const auto it = cons_.find(constellation);
    return it == cons_.end() ? std::string() : it->second.passes.frame();
}

std::optional<double> IonoRowErrorModel::tau(char constellation) const {
    const auto it = cons_.find(constellation);
    if (it == cons_.end()) return std::nullopt;
    return it->second.tau.tau();
}

std::string IonoRowErrorModel::runEndLine() const {
    std::string text;
    for (const auto& [sys, n] : counters()) {
        const auto tau = this->tau(sys);
        text += fmt::format(
            "{}{}: correlation time primed from {} network-file epochs before the start; passes started {} (first {}, "
            "return {}, at a reference event {}), ended {} (left {}, at a reference event {}, of which site sets "
            "differed {}); plane reference changes {}, passes carried across them {}, restarts with a new frame {}; "
            "rows applied {}, withheld before a correlation time {}; epochs with a correlation time {}, without {}; "
            "last correlation time {}",
            text.empty() ? "" : "; ", sys, n.primed_epochs, n.starts_first + n.starts_return + n.starts_reference,
            n.starts_first, n.starts_return, n.starts_reference, n.ends_left + n.ends_reference, n.ends_left,
            n.ends_reference, n.ends_sites, n.reference_changes, n.carried, n.frame_restarts, n.rows_applied,
            n.rows_without_tau, n.epochs_with_tau, n.epochs_without_tau,
            tau ? fmt::format("{:.1f} min", *tau / 60.0) : std::string("none"));
        if (n.starts_local > 0) text += fmt::format(", passes restarted at a switch of the local term {}", n.starts_local);
    }
    return text.empty() ? "no plane rows" : text;
}

}  // namespace GnssProcessor
