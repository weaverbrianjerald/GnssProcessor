/**
 * @file RingFixStopTest.cpp
 * @brief The held integers tested together after a stop of the whole network: the joint test and the stage of the solve
 *        (include/network/ar/RingFixStopTest.hpp).
 */
#include "network/ar/RingFixStopTest.hpp"

#include "network/ar/FixedCycles.hpp"          // fcyc::chi2Quantile
#include "network/ar/RingFix.hpp"              // NetworkRingFix, ringFixStationName
#include "network/ar/RingFixStop.hpp"          // networkRingFixStopRelease
#include "network/assembly/Contributions.hpp"  // RowTag, ContributionKind
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/qc/RaimWithinEpoch.hpp"      // networkReplayEpoch
#include "network/solve/ChainChordTable.hpp"   // chainAmbColumns
#include "network/solve/ChainFrame.hpp"        // ChainEpochObs
#include "network/solve/Estimator.hpp"
#include "network/solve/SolveGlue.hpp"         // SolveDatum
#include "network/slip/StopReturn.hpp"         // StopReturnState
#include "network/state/Entities.hpp"          // net::signalKey
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"            // SyncedEpoch

#include <Eigen/Dense>

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>

namespace GnssProcessor {

// ---- The joint test ----

double ringFixStopLogTail(double T, int dof) {
    if (!(T > 0.0)) return 0.0;
    if (dof == 2) return -0.5 * T;
    // erfc underflows near 38 standard deviations; its leading asymptotic term stands in well before that.
    constexpr double kAsymptoticAboveT = 1000.0;
    if (T > kAsymptoticAboveT) return -0.5 * T - 0.5 * std::log(0.5 * 3.14159265358979323846 * T);
    return std::log(std::erfc(std::sqrt(0.5 * T)));
}

double ringFixStopPower(double level, int dof, double lambda) {
    if (!(lambda > 0.0)) return level;
    const double bound = fcyc::chi2Quantile(dof, 1.0 - level);
    if (dof == 1) {   // the two tails of a normal deviate shifted by sqrt(lambda)
        const auto above = [](double x) { return 0.5 * std::erfc(x / std::sqrt(2.0)); };
        return above(std::sqrt(bound) - std::sqrt(lambda)) + above(std::sqrt(bound) + std::sqrt(lambda));
    }
    // Far beyond the bound the probability is 1 to every digit kept, and the series' first term would underflow.
    if (std::sqrt(lambda) - std::sqrt(bound) > 8.0) return 1.0;
    // The Poisson mixture of central tails: weight j has mean lambda / 2, its tail the first j + 1 Poisson terms of bound / 2.
    const double a = 0.5 * lambda, b = 0.5 * bound;
    double weight = std::exp(-a), term = std::exp(-b), tail = term, power = 0.0;
    const int n = static_cast<int>(a + 12.0 * std::sqrt(a + 1.0) + 60.0);
    for (int j = 0; j <= n; ++j) {
        power += weight * tail;
        weight *= a / (j + 1.0);
        term *= b / (j + 1.0);
        tail += term;
    }
    return std::min(power, 1.0);
}

namespace {

/// One arc's statistic on the links still in the test.
struct ArcStatistic {
    double T{0.0};
    int    dof{0};
};

/// An arc's columns against the links still in the test: its two projections C'Pw and the 2 x 2 block C'PC (11, 12, 22; a
/// band the arc is not in has a zero column).
struct ArcProjection {
    std::array<double, 2> g{0.0, 0.0};
    std::array<double, 3> M{0.0, 0.0, 0.0};
};

/// The projection of one arc.  @p row_of gives a link's first row, -1 when it has left the test.
ArcProjection arcProjection(const std::vector<RingFixStopTerm>& terms, const std::vector<int>& row_of,
                            const Eigen::MatrixXd& P, const Eigen::VectorXd& Pw) {
    ArcProjection out;
    for (const RingFixStopTerm& t : terms) {
        const int r = row_of[static_cast<std::size_t>(t.link)];
        if (r < 0) continue;
        out.g[static_cast<std::size_t>(t.band)] += t.coeff * Pw(r + t.band);
        for (const RingFixStopTerm& u : terms) {
            const int s = row_of[static_cast<std::size_t>(u.link)];
            if (s < 0 || t.band > u.band) continue;
            out.M[static_cast<std::size_t>(t.band + u.band)] +=
                static_cast<double>(t.coeff) * u.coeff * P(r + t.band, s + u.band);
        }
    }
    return out;
}

/// The arc's statistic.  Two proportional columns count as one.
ArcStatistic arcStatistic(const ArcProjection& p) {
    constexpr double kProportional = 1e-9;
    ArcStatistic out;
    const std::array<double, 2>& g = p.g;
    const double m11 = p.M[0], m12 = p.M[1], m22 = p.M[2];
    const double det = m11 * m22 - m12 * m12;
    if (m11 > 0.0 && m22 > 0.0 && det > kProportional * m11 * m22) {
        out.dof = 2;
        out.T = (m22 * g[0] * g[0] - 2.0 * m12 * g[0] * g[1] + m11 * g[1] * g[1]) / det;
    } else if (m11 > 0.0 || m22 > 0.0) {
        const std::size_t b = m11 > 0.0 ? 0 : 1;
        out.dof = 1;
        out.T = g[b] * g[b] / (b == 0 ? m11 : m22);
    }
    return out;
}

/// The inverse of the block of @p P^-1 that stays when the rows @p out leave (P is the inverse covariance of all rows).
Eigen::MatrixXd withoutRows(const Eigen::MatrixXd& P, const std::vector<Eigen::Index>& in,
                            const std::vector<Eigen::Index>& out) {
    const Eigen::MatrixXd Pio = P(in, out), Poo = P(out, out);
    Eigen::MatrixXd R = P(in, in) - Pio * Poo.llt().solve(Pio.transpose());
    return 0.5 * (R + R.transpose());
}

}  // namespace

RingFixStopTestResult ringFixStopJointTest(const RingFixStopTestInput& in) {
    RingFixStopTestResult out;
    const Eigen::Index n = in.w.size();
    const int m = static_cast<int>(n / 2);
    out.kept.assign(static_cast<std::size_t>(m), 1);
    out.power.assign(static_cast<std::size_t>(std::max(in.n_arcs, 0)), -1.0);
    if (n == 0 || n % 2 != 0 || in.Q.rows() != n || in.Q.cols() != n || !in.Q.allFinite() || !in.w.allFinite()) return out;
    const Eigen::MatrixXd Q = 0.5 * in.sigma_scale * in.sigma_scale * (in.Q + in.Q.transpose());
    const Eigen::LLT<Eigen::MatrixXd> llt(Q);
    if (llt.info() != Eigen::Success) return out;
    out.valid = true;
    const double log_level = std::log(in.level);

    std::vector<std::vector<RingFixStopTerm>> of_arc(static_cast<std::size_t>(std::max(in.n_arcs, 0)));
    for (const RingFixStopTerm& t : in.terms)
        if (t.arc >= 0 && t.arc < in.n_arcs && t.link >= 0 && t.link < m && (t.band == 0 || t.band == 1) && t.coeff != 0)
            of_arc[static_cast<std::size_t>(t.arc)].push_back(t);

    std::vector<int> links(static_cast<std::size_t>(m));   // the links still in the test; row 2 k, 2 k + 1 of P is links[k]
    for (int j = 0; j < m; ++j) links[static_cast<std::size_t>(j)] = j;
    Eigen::MatrixXd P = llt.solve(Eigen::MatrixXd::Identity(n, n));
    P = (0.5 * (P + P.transpose())).eval();
    Eigen::VectorXd w = in.w;
    while (!links.empty()) {
        std::vector<int> row_of(static_cast<std::size_t>(m), -1);
        for (std::size_t k = 0; k < links.size(); ++k) row_of[static_cast<std::size_t>(links[k])] = static_cast<int>(2 * k);
        const Eigen::VectorXd Pw = P * w;
        // The arc of the smallest tail probability.
        int worst = -1;
        ArcStatistic worst_stat;
        double worst_log = 0.0;
        out.max_T_kept = 0.0;
        std::fill(out.power.begin(), out.power.end(), -1.0);
        for (int a = 0; a < in.n_arcs; ++a) {
            const ArcProjection p = arcProjection(of_arc[static_cast<std::size_t>(a)], row_of, P, Pw);
            const ArcStatistic st = arcStatistic(p);
            if (st.dof == 0) continue;
            // One cycle on both bands: the columns' sum.
            out.power[static_cast<std::size_t>(a)] =
                ringFixStopPower(in.level, st.dof, p.M[0] + 2.0 * p.M[1] + p.M[2]);
            out.max_T_kept = std::max(out.max_T_kept, st.T);
            const double lp = ringFixStopLogTail(st.T, st.dof);
            if (worst < 0 || lp < worst_log) { worst = a; worst_stat = st; worst_log = lp; }
        }
        if (worst < 0 || !(worst_log < log_level)) break;
        RingFixStopRemoval rem;
        rem.arc = worst;
        rem.T = worst_stat.T;
        rem.dof = worst_stat.dof;
        for (const RingFixStopTerm& t : of_arc[static_cast<std::size_t>(worst)])
            if (out.kept[static_cast<std::size_t>(t.link)] != 0) {
                out.kept[static_cast<std::size_t>(t.link)] = 0;
                rem.links.push_back(t.link);
            }
        std::sort(rem.links.begin(), rem.links.end());
        out.removed.push_back(std::move(rem));
        // The remaining links on their own covariance.
        std::vector<Eigen::Index> in_rows, out_rows;
        std::vector<int> left;
        for (std::size_t k = 0; k < links.size(); ++k) {
            const bool stays = out.kept[static_cast<std::size_t>(links[k])] != 0;
            for (Eigen::Index b = 0; b < 2; ++b) (stays ? in_rows : out_rows).push_back(static_cast<Eigen::Index>(2 * k) + b);
            if (stays) left.push_back(links[k]);
        }
        const Eigen::VectorXd w_left = w(in_rows);
        P = withoutRows(P, in_rows, out_rows);
        w = w_left;
        links = std::move(left);
        if (links.empty()) {
            out.max_T_kept = 0.0;
            std::fill(out.power.begin(), out.power.end(), -1.0);
        }
    }
    return out;
}

// ---- The stage of the solve ----

namespace {

using ArcSignal = std::tuple<int, std::string, std::string>;   // (station, satellite, signal)

/// The hold rows PASS B put in a station's block, by (satellite, signal).
std::set<std::pair<std::string, std::string>> holdRowsOf(const StationAssembly& R) {
    std::set<std::pair<std::string, std::string>> out;
    for (const std::vector<RowTag>* tags : {&R.carry_tags, &R.carry_merged})
        for (const RowTag& t : *tags)
            if (t.kind == ContributionKind::PriorAmbiguityRingHold && t.sat.valid())
                out.insert({t.sat.str(), net::signalKey(t.signal)});
    return out;
}

/// The links under test and their loops.
struct StopLinks {
    std::vector<RingFixLinkId>               ids;     ///< The waiting links whose two rows are in this epoch's system.
    std::vector<RingFixStopTerm>             terms;   ///< Their loops.
    std::vector<std::pair<int, std::string>> arcs;    ///< The arcs of the loops, by first appearance.
    std::map<RingFixLinkId, std::pair<int, std::string>> broken;   ///< Links released untested: the ended arc in their loop.
};

/// The waiting links present in this epoch's system, with their loops from the chain's record (a link without a loop on
/// record stands for its own arc).
/// @param through The arcs whose wind-up was walked through the stop that ends at this epoch; null at a later epoch and
///                without a walk.  A loop through any other arc breaks its link.
StopLinks linksUnderTest(const NetworkRingFix& rf, const ChainEpochObs* chain, const std::vector<StationAssembly>& asm_res,
                         const std::vector<int>& est_index_of, const std::set<std::pair<int, std::string>>* through) {
    StopLinks out;
    std::map<int, std::set<std::pair<std::string, std::string>>> rows;
    for (const RingFixLinkId& id : rf.stop_pending) {
        const std::size_t i = static_cast<std::size_t>(id.station);
        if (i >= asm_res.size() || i >= est_index_of.size() || est_index_of[i] < 0) continue;
        const auto it = rows.try_emplace(id.station).first;
        if (it->second.empty()) it->second = holdRowsOf(asm_res[i]);
        if (it->second.count({id.sat, id.sig1}) != 0 && it->second.count({id.sat, id.sig2}) != 0) out.ids.push_back(id);
    }
    if (through != nullptr && chain != nullptr) {
        const std::set<RingFixLinkId> present(out.ids.begin(), out.ids.end());
        for (const ChainChordCycle& c : chain->chords)
            for (const RingFixLinkId& id : present) {
                if (id.station != c.station || id.sat != c.sat || (id.sig1 != c.signal && id.sig2 != c.signal)) continue;
                for (const arcgraph::CycleTerm& t : c.cycle.terms) {
                    std::pair<int, std::string> arc{t.arc.station.index, t.arc.sat.str()};
                    if (through->count(arc) == 0) out.broken.emplace(id, std::move(arc));
                }
            }
        out.ids.erase(std::remove_if(out.ids.begin(), out.ids.end(),
                                     [&out](const RingFixLinkId& id) { return out.broken.count(id) != 0; }),
                      out.ids.end());
    }
    std::map<ArcSignal, std::pair<int, int>> want;   // the link's arc on a signal -> (link, band)
    for (std::size_t j = 0; j < out.ids.size(); ++j) {
        const RingFixLinkId& id = out.ids[j];
        want[{id.station, id.sat, id.sig1}] = {static_cast<int>(j), 0};
        want[{id.station, id.sat, id.sig2}] = {static_cast<int>(j), 1};
    }
    std::map<std::pair<int, std::string>, int> arc_of;
    const auto arcIndex = [&](int station, const std::string& sat) {
        const auto [it, fresh] = arc_of.try_emplace({station, sat}, static_cast<int>(out.arcs.size()));
        if (fresh) out.arcs.emplace_back(station, sat);
        return it->second;
    };
    std::set<std::pair<int, int>> looped;
    if (chain != nullptr)
        for (const ChainChordCycle& c : chain->chords) {
            const auto it = want.find({c.station, c.sat, c.signal});
            if (it == want.end() || !looped.insert(it->second).second) continue;
            for (const arcgraph::CycleTerm& t : c.cycle.terms)
                out.terms.push_back({it->second.first, it->second.second, arcIndex(t.arc.station.index, t.arc.sat.str()), t.coeff});
        }
    for (const auto& [arc, lb] : want)
        if (looped.count(lb) == 0)
            out.terms.push_back({lb.first, lb.second, arcIndex(std::get<0>(arc), std::get<1>(arc)), 1});
    return out;
}

/// The links' misfits and joint covariance from the solve without their rows (cycles).
/// @return False when a column is missing or the kernel refuses.
bool jointFloats(const NetworkRingFix& rf, const NetworkEstimator& est, const NetworkEstimator::Datum& datum,
                 const std::vector<StationAssembly>& asm_res, const std::vector<int>& est_index_of,
                 const Eigen::VectorXd& x_s, const std::vector<RingFixLinkId>& ids, RingFixStopTestInput& in,
                 std::string& why) {
    const Eigen::Index n = static_cast<Eigen::Index>(2 * ids.size());
    in.w.resize(n);
    std::vector<std::pair<std::size_t, Eigen::Index>> requests;
    requests.reserve(static_cast<std::size_t>(n));
    Eigen::VectorXd inv_lambda(n);
    try {
        int station = -1;
        ChainAmbColumns cols;
        Eigen::VectorXd xr;
        for (std::size_t j = 0; j < ids.size(); ++j) {   // the ids are in station order
            const RingFixLinkId& id = ids[j];
            const std::size_t i = static_cast<std::size_t>(id.station);
            const std::size_t slot = static_cast<std::size_t>(est_index_of[i]);
            if (id.station != station) {
                station = id.station;
                cols = chainAmbColumns(asm_res[i]);
                xr = est.reconstructStation(slot, x_s);
            }
            const RingFixLink& L = rf.links.at(id);
            for (int b = 0; b < 2; ++b) {
                const auto c = cols.find({id.sat, b == 0 ? id.sig1 : id.sig2});
                const double lambda = b == 0 ? L.lambda1 : L.lambda2;
                if (c == cols.end() || c->second.first >= xr.size() || !(lambda > 0.0)) { why = "no column"; return false; }
                const Eigen::Index r = static_cast<Eigen::Index>(2 * j) + b;
                inv_lambda(r) = 1.0 / lambda;
                in.w(r) = (c->second.second + xr(c->second.first)) / lambda - static_cast<double>(b == 0 ? L.n1 : L.n2);
                requests.emplace_back(slot, c->second.first);
            }
        }
        in.Q = est.jointConditionalCovariance(requests, datum);
    } catch (const std::exception& ex) {
        why = ex.what();
        return false;
    }
    if (in.Q.rows() != n || in.Q.cols() != n) { why = "no covariance"; return false; }
    in.Q = (inv_lambda.asDiagonal() * in.Q * inv_lambda.asDiagonal()).eval();
    return true;
}

/// The hold rows of some links, by (station, satellite, signal).
void leaveOut(EpochWorkspace& ws, const std::vector<RingFixLinkId>& ids) {
    for (const RingFixLinkId& id : ids) {
        ws.hold_rows_out.insert({id.station, id.sat, id.sig1});
        ws.hold_rows_out.insert({id.station, id.sat, id.sig2});
    }
}

}  // namespace

EpochAction networkRingFixStopTest(NetworkRun& run, const NetworkEpoch& ep, const SolveDatum& datum, EpochWorkspace& ws,
                                   std::vector<int>& est_index_of, EpochDdBuild& dd_build, Eigen::VectorXd& x_s) {
    if (!run.ctx.carry.ring_fix || !(run.ctx.carry.ring_fix->network_stop_test_level > 0.0)) return EpochAction::Proceed;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the links, the waiting set, the counters
    NetworkEstimator& est = run.engines.est;        // written: rebuilt by the replays
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX events
    const StopReturnState& walk = run.ctx.carry.stop_return;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const GnssTime& t = ep.se.time;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const ChainEpochObs* chain = ep.events.phase_datum.chain.get();
    // ---- End of the bindings ----
    RingFixStopState& S = rf.stop;
    // At the first epoch solved after the stop every held link waits, those the hold step took over from the last tree
    // among them.  The latch closes when this stage is done with the epoch; a skipped epoch leaves it open.
    const bool first_back = S.first_test_open;
    if (first_back)
        for (const auto& [id, L] : rf.links)
            if (L.held) rf.stop_pending.insert(id);
    for (auto it = rf.stop_pending.begin(); it != rf.stop_pending.end();) {
        const auto L = rf.links.find(*it);
        it = (L == rf.links.end() || !L->second.held) ? rf.stop_pending.erase(it) : std::next(it);
    }
    if (rf.stop_pending.empty()) {
        S.first_test_open = false;
        return EpochAction::Proceed;
    }
    const bool walked = walk.last_stop_s == S.last_stop_s;   // the last stop is one the wind-up was walked through
    const StopLinks under = linksUnderTest(rf, chain, asm_res, est_index_of, first_back && walked ? &walk.through : nullptr);
    if (under.ids.empty() && under.broken.empty()) {   // none is seen again yet
        S.first_test_open = false;
        return EpochAction::Proceed;
    }
    std::vector<RingFixLinkId> broken;
    for (const auto& [id, arc] : under.broken) broken.push_back(id);

    // ---- Suspended: the epoch solved without their rows, and the joint test on their floats ----
    ++S.tests;
    leaveOut(ws, broken);
    leaveOut(ws, under.ids);
    RingFixStopTestInput in;
    in.sigma_scale = rf.sigma_scale;
    in.level = rf.network_stop_test_level;
    in.terms = under.terms;
    in.n_arcs = static_cast<int>(under.arcs.size());
    std::string why;
    RingFixStopTestResult res;
    if (networkReplayEpoch(run, ep, datum, ws, est_index_of, dd_build, x_s, why)
        && jointFloats(rf, est, datum.plan.shared_datum, asm_res, est_index_of, x_s, under.ids, in, why)) {
        res = ringFixStopJointTest(in);
        if (!res.valid && !under.ids.empty()) why = "the joint covariance is not positive definite";
    }
    const bool tested = res.valid || under.ids.empty();
    std::vector<RingFixLinkId> rejected;
    if (res.valid)
        for (std::size_t j = 0; j < under.ids.size(); ++j)
            if (res.kept[j] == 0) rejected.push_back(under.ids[j]);

    // ---- Taken back: the epoch solved with the accepted links' rows (all of them when nothing was tested) ----
    ws.hold_rows_out.clear();
    leaveOut(ws, broken);
    leaveOut(ws, rejected);
    std::string why_not_solved;
    if (!networkReplayEpoch(run, ep, datum, ws, est_index_of, dd_build, x_s, why_not_solved)) {
        ++S.not_solved;
        log->error("Network (ring fix): TOW {:.1f} the epoch could not be solved again after the test of the held integers "
                   "({}); skipping it, and the links wait for the next one.", t.tow, why_not_solved);
        return EpochAction::SkipEpoch;
    }

    S.first_test_open = false;

    // ---- The two edges, as events ----
    const std::set<RingFixLinkId> out(rejected.begin(), rejected.end());
    long long accepted = 0, unproven_links = 0, unproven_edges = 0;
    std::set<std::pair<int, std::string>> own;   // the accepted links' own arcs
    for (const RingFixLinkId& id : under.ids) {
        rf.stop_pending.erase(id);
        if (out.count(id) != 0) continue;
        rf.links.at(id).rebase_stamps = true;   // its carried entries are created again by this epoch's harvest
        own.insert({id.station, id.sat});
        ++accepted;
    }
    for (const RingFixLinkId& id : broken) rf.stop_pending.erase(id);
    if (res.valid)
        for (std::size_t a = 0; a < under.arcs.size(); ++a)
            if (res.power[a] >= 0.0 && res.power[a] < kRingFixStopProvenPower)
                ++(own.count(under.arcs[a]) != 0 ? unproven_links : unproven_edges);
    const auto arcName = [&stations](const std::pair<int, std::string>& arc) {
        return ringFixStationName(stations, arc.first) + "-" + arc.second;
    };
    const auto releaseEvent = [&](const RingFixLinkId& id, std::optional<double> T, std::optional<double> bound,
                                  const char* verdict, const std::string& detail) {
        const RingFixLink& L = rf.links.at(id);
        traces.emitEvent(t, "RINGFIX", "stop_test_released", id.sat, ringFixStationName(stations, id.station), T, bound,
                         verdict,
                         fmt::format("sig1={} sig2={} n1={} n2={} {}", id.sig1, id.sig2, L.n1, L.n2, detail));
    };
    for (const RingFixStopRemoval& r : res.removed)
        for (int j : r.links)
            releaseEvent(under.ids[static_cast<std::size_t>(j)], r.T, fcyc::chi2Quantile(r.dof, 1.0 - in.level), "test",
                         fmt::format("arc={} dof={} links_with_it={}", arcName(under.arcs[static_cast<std::size_t>(r.arc)]),
                                     r.dof, r.links.size()));
    for (const auto& [id, arc] : under.broken)
        releaseEvent(id, std::nullopt, std::nullopt, "arc_ended", fmt::format("arc={}", arcName(arc)));
    networkRingFixStopRelease(run, ep, broken, RingFixResumeClass::Unmeasured);
    networkRingFixStopRelease(run, ep, rejected, RingFixResumeClass::Shifted);
    const long long n = static_cast<long long>(under.ids.size()), n_out = static_cast<long long>(rejected.size());
    S.loops_ended += static_cast<long long>(broken.size());
    if (tested) {
        S.accepted += accepted;
        S.released += n_out;
        S.arcs_named += static_cast<long long>(res.removed.size());
        S.unproven_links += unproven_links;
        S.unproven_edges += unproven_edges;
    } else {
        S.untested += n;
    }
    traces.emitEvent(t, "RINGFIX", "stop_test", std::string(), std::string(),
                     res.valid ? std::optional<double>(res.max_T_kept) : std::nullopt, -2.0 * std::log(in.level),
                     tested ? "tested" : "not_tested",
                     fmt::format("links={} accepted={} released={} arcs={} loops_ended={} unproven_links={} unproven_edges={} "
                                 "waiting={}{}", n, accepted, n_out, res.removed.size(), broken.size(), unproven_links,
                                 unproven_edges, rf.stop_pending.size(), tested ? std::string() : " why=" + why));
    if (tested)
        log->warn("Network (ring fix): TOW {:.1f} {} held link(s) tested together after the stop at the level {:g}: {} "
                  "accepted, {} released with {} arc(s), {} more released with a loop through an ended arc; one cycle would "
                  "have been missed too often on {} accepted link(s) and {} tree edge(s); {} link(s) wait to be seen again.",
                  t.tow, n, in.level, accepted, n_out, res.removed.size(), broken.size(), unproven_links, unproven_edges,
                  rf.stop_pending.size());
    else
        log->error("Network (ring fix): TOW {:.1f} {} held link(s) kept through the stop WITHOUT a test ({}).", t.tow, n, why);
    return EpochAction::Proceed;
}

}  // namespace GnssProcessor
