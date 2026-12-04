/**
 * @file HeldMemory.cpp
 * @brief The detached hold's memory: forget, harvest, conditioning and the set test (see the header).
 */

#include "filter/HeldMemory.hpp"

#include "filter/AmbiguityResolverStages.hpp"
#include "filter/KalmanFilter.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/StateManager.hpp"
#include "network/ar/FixedCycles.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <set>

namespace GnssProcessor {

std::string heldGroupKey(char constellation, const std::string& signal) {
    return std::string(1, constellation) + "|" + signal;
}

bool HeldMemory::holds(const std::string& sat, const std::string& signal) const {
    if (sat.empty()) return false;
    const auto it = groups.find(heldGroupKey(sat[0], signal));
    return it != groups.end() && it->second.holds(sat);
}

int HeldMemory::memberCount() const {
    int n = 0;
    for (const auto& [key, g] : groups) n += g.members();
    return n;
}

int HeldMemory::memberCount(char constellation) const {
    int n = 0;
    for (const auto& [key, g] : groups)
        if (g.constellation == constellation) n += g.members();
    return n;
}

std::vector<std::string> HeldMemory::satellites() const {
    std::set<std::string> s;
    for (const auto& [key, g] : groups) {
        if (g.anchor.empty()) continue;
        s.insert(g.anchor);
        for (const auto& [sat, e] : g.sats) s.insert(sat);
    }
    return { s.begin(), s.end() };
}

namespace {

/// The generation of a satellite's ambiguity key in a group, 0 when the key is absent.
uint64_t generationOf(const StateManager& sm, const std::string& sat, const std::string& signal) {
    return sm.getAmbiguityGeneration(StateKeys::makeAmbiguityKey(sat, signal));
}

int indexOf(const StateManager& sm, const std::string& sat, const std::string& signal) {
    return sm.getAmbiguityIndex(StateKeys::makeAmbiguityKey(sat, signal));
}

}  // namespace

HeldForget heldMemoryForget(HeldMemory& m, const StateManager& sm) {
    HeldForget out;
    for (auto it = m.groups.begin(); it != m.groups.end();) {
        HeldGroup& g = it->second;
        auto cause = [&](const std::string& sat, uint64_t gen) -> const char* {
            const uint64_t now = generationOf(sm, sat, g.signal);
            if (now == 0) return "absent";
            if (now != gen) return "restart";
            return nullptr;
        };
        // Members first, so the anchor's replacement is a satellite that stays.
        for (auto s = g.sats.begin(); s != g.sats.end();) {
            const char* c = cause(s->first, s->second.generation);
            if (!c) { ++s; continue; }
            ++(c[0] == 'a' ? out.absent : out.restarted);
            out.left.push_back(s->first + " " + g.signal + " " + c);
            s = g.sats.erase(s);
        }
        if (const char* c = cause(g.anchor, g.anchor_generation)) {
            ++(c[0] == 'a' ? out.absent : out.restarted);
            out.left.push_back(g.anchor + " " + g.signal + " " + c);
            if (!g.sats.empty()) {
                // Re-key to the surviving member of the lowest id: n_s <- n_s - n_new.
                const auto nw = g.sats.begin();
                const std::string new_anchor = nw->first;
                const HeldEntry ne = nw->second;
                g.sats.erase(nw);
                for (auto& [sat, e] : g.sats) e.n -= ne.n;
                g.anchor = new_anchor;
                g.anchor_generation = ne.generation;
                ++out.rekeyed;
            } else {
                g.anchor.clear();
            }
        }
        if (!g.anchor.empty() && g.sats.empty()) {
            ++out.emptied;
            out.left.push_back(g.anchor + " " + g.signal + " emptied");
            g.anchor.clear();
        }
        it = g.anchor.empty() ? m.groups.erase(it) : std::next(it);
    }
    return out;
}

std::vector<HeldRow> heldMemoryRows(const HeldMemory& m, const StateManager& sm, char constellation) {
    std::vector<HeldRow> rows;
    for (const auto& [key, g] : m.groups) {
        if (g.anchor.empty() || (constellation != 0 && g.constellation != constellation)) continue;
        const int ia = indexOf(sm, g.anchor, g.signal);
        if (ia < 0) continue;
        for (const auto& [sat, e] : g.sats) {
            const int is = indexOf(sm, sat, g.signal);
            if (is < 0) continue;
            rows.push_back(HeldRow{ g.constellation, g.signal, sat, g.anchor, is, ia, g.lambda_m, e.n });
        }
    }
    return rows;
}

void conditionOnHeld(const Eigen::VectorXd& x, const Eigen::MatrixXd& P, const std::vector<HeldRow>& rows,
                     double r_m2, Eigen::VectorXd& x_out, Eigen::MatrixXd& P_out) {
    const int nx = static_cast<int>(x.size());
    std::vector<const HeldRow*> ok;
    for (const auto& r : rows)
        if (r.idx_sat >= 0 && r.idx_sat < nx && r.idx_anchor >= 0 && r.idx_anchor < nx) ok.push_back(&r);
    if (ok.empty()) {
        x_out = x;
        P_out = P;
        return;
    }
    const int m = static_cast<int>(ok.size());
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(m, nx);
    Eigen::VectorXd v(m);
    for (int k = 0; k < m; ++k) {
        H(k, ok[k]->idx_sat)    = +1.0;
        H(k, ok[k]->idx_anchor) = -1.0;
        v(k) = ok[k]->lambda_m * static_cast<double>(ok[k]->n) - (x(ok[k]->idx_sat) - x(ok[k]->idx_anchor));
    }
    const Eigen::MatrixXd R = Eigen::MatrixXd::Identity(m, m) * r_m2;
    KalmanFilter::josephPseudoUpdate(x, P, H, v, R, x_out, P_out);
}

HeldHarvest heldMemoryHarvest(HeldMemory& m, const StateManager& sm, const Eigen::VectorXd& x_fix,
                              const Eigen::MatrixXd& P_fix, double hold_variance, const HeldWavelengthFn& lambda) {
    HeldHarvest out;
    const int nx = static_cast<int>(x_fix.size());
    // The state's ambiguities by group.
    struct Amb { std::string sat; int idx; };
    std::map<std::string, std::vector<Amb>> by_group;
    std::map<std::string, std::pair<char, std::string>> group_id;
    for (const auto& [key, idx] : sm.getAmbiguities()) {
        const auto parsed = StateKeys::parseAmbiguityKey(key);
        if (!parsed || parsed->satellite.empty()) continue;
        const char c = parsed->satellite[0];
        if (c == 'R') continue;   // one wavelength per group: GLONASS FDMA is not held here
        if (static_cast<int>(idx) >= nx) continue;
        const std::string gk = heldGroupKey(c, parsed->signal);
        by_group[gk].push_back({ parsed->satellite, static_cast<int>(idx) });
        group_id[gk] = { c, parsed->signal };
    }
    for (auto& [gk, ambs] : by_group) {
        const int k = static_cast<int>(ambs.size());
        if (k < 2) continue;
        // Connected components of the hold-scale relation (union-find).
        std::vector<int> parent(static_cast<std::size_t>(k));
        std::iota(parent.begin(), parent.end(), 0);
        std::function<int(int)> root = [&](int a) { return parent[a] == a ? a : parent[a] = root(parent[a]); };
        for (int a = 0; a < k; ++a)
            for (int b = a + 1; b < k; ++b) {
                const int ia = ambs[a].idx, ib = ambs[b].idx;
                const double var = P_fix(ia, ia) - 2.0 * P_fix(ia, ib) + P_fix(ib, ib);
                if (isHeldDdVariance(var, hold_variance)) parent[root(a)] = root(b);
            }
        std::map<int, std::vector<int>> comps;
        for (int a = 0; a < k; ++a) comps[root(a)].push_back(a);

        HeldGroup* g = nullptr;
        auto git = m.groups.find(gk);
        int anchor_pos = -1;
        if (git != m.groups.end() && !git->second.anchor.empty()) {
            g = &git->second;
            for (int a = 0; a < k; ++a)
                if (ambs[a].sat == g->anchor) anchor_pos = a;
            if (anchor_pos < 0) continue;   // anchor not in the state: the forget sweep's case
        } else {
            // A new group: its largest component of two or more, anchored at the least variance.
            const std::vector<int>* best = nullptr;
            for (const auto& [r, c] : comps)
                if (c.size() >= 2 && (!best || c.size() > best->size())) best = &c;
            if (!best) continue;
            anchor_pos = (*best)[0];
            for (int a : *best)
                if (P_fix(ambs[a].idx, ambs[a].idx) < P_fix(ambs[anchor_pos].idx, ambs[anchor_pos].idx)) anchor_pos = a;
            const double lam = lambda(ambs[anchor_pos].sat, group_id[gk].second);
            if (!(std::isfinite(lam) && lam > 0.0)) continue;
            HeldGroup ng;
            ng.constellation     = group_id[gk].first;
            ng.signal            = group_id[gk].second;
            ng.lambda_m          = lam;
            ng.anchor            = ambs[anchor_pos].sat;
            ng.anchor_generation = generationOf(sm, ng.anchor, ng.signal);
            g = &(m.groups[gk] = ng);
            ++out.joined;
            out.joined_sats.push_back(ng.anchor + " " + ng.signal);
        }
        const int ra = root(anchor_pos);
        const int ia = ambs[anchor_pos].idx;
        for (int a = 0; a < k; ++a) {
            if (a == anchor_pos) continue;
            if (root(a) != ra) {
                if (comps[root(a)].size() >= 2 && !g->holds(ambs[a].sat)) ++out.islands;
                continue;
            }
            const int n = static_cast<int>(std::lround((x_fix(ambs[a].idx) - x_fix(ia)) / g->lambda_m));
            const uint64_t gen = generationOf(sm, ambs[a].sat, g->signal);
            auto e = g->sats.find(ambs[a].sat);
            if (e == g->sats.end()) {
                g->sats[ambs[a].sat] = HeldEntry{ n, gen };
                ++out.joined;
                out.joined_sats.push_back(ambs[a].sat + " " + g->signal);
            } else {
                if (e->second.n != n) ++out.changed;
                e->second = HeldEntry{ n, gen };
            }
        }
        if (g->sats.empty()) {   // a new group whose component held only its anchor: undo
            --out.joined;
            out.joined_sats.pop_back();
            m.groups.erase(gk);
        }
    }
    return out;
}

std::vector<HeldSetTest> heldMemoryTest(const HeldMemory& m, const StateManager& sm, const Eigen::VectorXd& x,
                                        const Eigen::MatrixXd& P, double alpha) {
    std::vector<HeldSetTest> out;
    std::set<char> cons;
    for (const auto& [key, g] : m.groups) cons.insert(g.constellation);
    const int nx = static_cast<int>(x.size());
    for (char c : cons) {
        std::vector<HeldRow> rows;
        for (const auto& r : heldMemoryRows(m, sm, c))
            if (r.idx_sat < nx && r.idx_anchor < nx) rows.push_back(r);
        if (rows.empty()) continue;
        const int k = static_cast<int>(rows.size());
        Eigen::VectorXd d(k);
        Eigen::MatrixXd Q(k, k);
        for (int a = 0; a < k; ++a) {
            const HeldRow& ra = rows[a];
            d(a) = (x(ra.idx_sat) - x(ra.idx_anchor)) / ra.lambda_m - static_cast<double>(ra.n);
            for (int b = 0; b <= a; ++b) {
                const HeldRow& rb = rows[b];
                const double cov = P(ra.idx_sat, rb.idx_sat) - P(ra.idx_sat, rb.idx_anchor)
                                 - P(ra.idx_anchor, rb.idx_sat) + P(ra.idx_anchor, rb.idx_anchor);
                Q(a, b) = Q(b, a) = cov / (ra.lambda_m * rb.lambda_m);
            }
        }
        HeldSetTest t;
        t.constellation = c;
        t.rows  = k;
        t.level = heldTestLevel(k, alpha);
        const Eigen::LDLT<Eigen::MatrixXd> ldlt(Q);
        t.T = (ldlt.info() == Eigen::Success) ? d.dot(ldlt.solve(d)) : std::numeric_limits<double>::infinity();
        for (int a = 0; a < k; ++a) {
            const double w = Q(a, a) > 0.0 ? d(a) / std::sqrt(Q(a, a)) : 0.0;
            if (std::abs(w) >= std::abs(t.worst_w)) {
                t.worst_w = w;
                t.worst_sat = rows[a].sat;
                t.worst_signal = rows[a].signal;
            }
        }
        out.push_back(t);
    }
    return out;
}

double heldPositionForm(const Eigen::VectorXd& x_f, const Eigen::MatrixXd& P_f, const Eigen::VectorXd& x_c,
                        const Eigen::MatrixXd& P_c, int pos_idx) {
    if (pos_idx < 0 || x_f.size() < pos_idx + 3 || x_c.size() < pos_idx + 3) return 0.0;
    const Eigen::Vector3d dx = x_c.segment<3>(pos_idx) - x_f.segment<3>(pos_idx);
    const Eigen::Matrix3d C = P_f.block<3, 3>(pos_idx, pos_idx) - P_c.block<3, 3>(pos_idx, pos_idx);
    // A held set of fewer than three independent rows moves the position only inside the range of
    // C, which is then singular: the form is taken over that range (pseudo-inverse), never refused.
    const Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> es(0.5 * (C + C.transpose()));
    if (es.info() != Eigen::Success) return 0.0;
    const Eigen::Vector3d ev = es.eigenvalues();
    const double top = ev.maxCoeff();
    if (!(top > 0.0)) return 0.0;
    const Eigen::Vector3d u = es.eigenvectors().transpose() * dx;
    double q = 0.0;
    for (int i = 0; i < 3; ++i)
        if (ev(i) > 1e-9 * top) q += u(i) * u(i) / ev(i);
    return q;
}

double heldTestLevel(int dof, double alpha) {
    return fcyc::chi2Quantile(std::max(dof, 1), 1.0 - alpha);
}

std::string heldTestTraceHeader() {
    return "week,tow,event,constellation,members,rows,T,level,pos_q,worst_w,worst_sat,worst_signal";
}

std::string formatHeldTestTraceRow(int week, double tow, const HeldTestTraceRow& r) {
    return fmt::format("{},{:.3f},{},{},{},{},{:.4f},{:.4f},{:.4f},{:+.3f},{},{}\n", week, tow, r.event,
                       r.constellation, r.members, r.rows, r.T, r.level, r.pos_q, r.worst_w, r.worst_sat,
                       r.worst_signal);
}

}  // namespace GnssProcessor
