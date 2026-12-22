/**
 * @file StationMove.cpp
 * @brief Implementation of a station's displacement between two epochs declared in StationMove.hpp.
 */

#include "network/slip/StationMove.hpp"

#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "filter/StateKeySchema.hpp"      // StateKeys::makeAmbiguityKey (the detector's reset keys)
#include "network/driver/RunTypes.hpp"    // NetStation
#include "network/slip/SatelliteStep.hpp"
#include "network/slip/SlipQc.hpp"        // the slip test's pool statistics, scale and elevation map
#include "slip/IfPhaseSlipDetector.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>

namespace GnssProcessor {

namespace {

constexpr double kMaxCondition = 1e8;    ///< A geometry past this condition number does not determine d.
constexpr double kRidge        = 1e-9;   ///< Keeps the normal matrix positive definite in floating point (1/m^2).
constexpr double kMinRedundancy = 1e-6;  ///< Smallest redundancy a residual is divided by.

// The bars of the decision's first form (stationMoveDecide), and of nothing else.  The first is the tail of quiet days
// and the second a size in metres: neither is a level of a named distribution, which is what replaces them.
constexpr double kFirstFormStat  = 100.0;   ///< The statistic a displacement is over.
constexpr double kFirstFormRmsM  = 0.025;   ///< The largest rms of the residuals (m).
constexpr double kFirstFormWorst = 0.5;     ///< The largest residual, in units of its arc's own bar.

/// One chain's sums over the rows in the fit, its offset eliminated.
struct ChainSum {
    double          p{0.0};    ///< The offset's prior weight (0: free).
    double          w{0.0};    ///< The rows' weights and the prior's.
    Eigen::Vector3d a{Eigen::Vector3d::Zero()};   ///< The weighted mean of the design rows.
    double          y{0.0};    ///< The weighted mean of the values.
    int             n{0};      ///< Rows in the fit.
};

double weightOf(double sigma) { return sigma > 0.0 ? 1.0 / (sigma * sigma) : 0.0; }

/// The sums of every chain over the rows @p keep marks.
std::vector<ChainSum> chainSums(const StationMoveInput& in, const std::vector<char>& keep,
                                const std::vector<char>& free) {
    std::vector<ChainSum> s(in.chains.size());
    for (std::size_t c = 0; c < s.size(); ++c) s[c].w = s[c].p = free[c] ? 0.0 : weightOf(in.chains[c].ref_sigma_m);
    for (std::size_t k = 0; k < in.rows.size(); ++k) {
        if (!keep[k]) continue;
        const StationMoveRow& r = in.rows[k];
        ChainSum&    c = s[static_cast<std::size_t>(r.chain)];
        const double w = weightOf(r.sigma_m);
        c.w += w;
        c.a += w * r.design;
        c.y += w * r.y_m;
        ++c.n;
    }
    for (ChainSum& c : s) {
        if (!(c.w > 0.0)) c.w = 1.0;
        c.a /= c.w;
        c.y /= c.w;
    }
    return s;
}

/// The fit over the rows @p keep marks, with the chains @p free marks without a prior on their offset.
StationMoveFit solveMove(const StationMoveInput& in, const std::vector<char>& keep, const std::vector<char>& free) {
    StationMoveFit f;
    const std::vector<ChainSum> sum = chainSums(in, keep, free);

    Eigen::Matrix3d N = kRidge * Eigen::Matrix3d::Identity();
    Eigen::Vector3d b = Eigen::Vector3d::Zero();
    int n = 0, n_free = 0;
    for (std::size_t k = 0; k < in.rows.size(); ++k) {
        if (!keep[k]) continue;
        const StationMoveRow& r = in.rows[k];
        const double w = weightOf(r.sigma_m);
        N += w * r.design * r.design.transpose();
        b += w * r.y_m * r.design;
        ++n;
    }
    for (std::size_t c = 0; c < sum.size(); ++c) {
        N -= sum[c].w * sum[c].a * sum[c].a.transpose();
        b -= sum[c].w * sum[c].y * sum[c].a;
        if (free[c] && sum[c].n > 0) ++n_free;
    }
    f.dof = n - 3 - n_free;
    const Eigen::Vector3d ev = Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d>(N, Eigen::EigenvaluesOnly).eigenvalues();
    f.solved = f.dof >= 1 && ev(0) > 0.0 && ev(2) < kMaxCondition * ev(0);
    const Eigen::Matrix3d C = f.solved ? Eigen::Matrix3d(N.inverse()) : Eigen::Matrix3d(Eigen::Matrix3d::Zero());
    f.d        = C * b;
    f.move_sum = f.d.dot(N * f.d);

    // The value left of every row, and what each row and each reference adds to the weighted sum of squares.  h is the
    // share of a row's own error its fit takes up: the residual against the fit without the row is r / (1 - h).
    std::vector<double> off(sum.size());
    double sq = 0.0;
    f.ref.resize(sum.size());
    for (std::size_t c = 0; c < sum.size(); ++c) {
        off[c] = sum[c].y - sum[c].a.dot(f.d);
        if (sum[c].n == 0 || !(sum[c].p > 0.0)) continue;
        const double part = std::abs(off[c]) / in.chains[c].ref_thr_m;
        const double red = std::max(kMinRedundancy, 1.0 - sum[c].p * (sum[c].a.dot(C * sum[c].a) + 1.0 / sum[c].w));
        f.left_sum += sum[c].p * off[c] * off[c];
        f.worst = std::max(f.worst, part);
        f.ref[c] = { sum[c].p * off[c] * off[c] / red, part / red };
    }
    f.left_m.resize(in.rows.size());
    f.arc.resize(in.rows.size());
    for (std::size_t k = 0; k < in.rows.size(); ++k) {
        const StationMoveRow& r = in.rows[k];
        const ChainSum& c = sum[static_cast<std::size_t>(r.chain)];
        const double left = r.y_m - r.design.dot(f.d) - off[static_cast<std::size_t>(r.chain)];
        f.left_m[k] = left;
        if (!keep[k]) continue;
        const double w = weightOf(r.sigma_m), part = std::abs(left) / r.thr_m;
        const Eigen::Vector3d q = r.design - c.a;
        const double red = std::max(kMinRedundancy, 1.0 - w * (q.dot(C * q) + 1.0 / c.w));
        f.left_sum += w * left * left;
        sq += left * left;
        f.worst  = std::max(f.worst, part);
        f.arc[k] = { w * left * left / red, part / red };
    }
    f.rms_m = std::sqrt(sq / std::max(1, n));
    return f;
}

/// The entry over its own bar whose leaving out helps most; -1 when none is over it.
int worstSlip(const std::vector<StationMoveSlip>& s) {
    int at = -1;
    for (std::size_t k = 0; k < s.size(); ++k)
        if (s[k].alone > 1.0 && (at < 0 || s[k].gain > s[static_cast<std::size_t>(at)].gain)) at = static_cast<int>(k);
    return at;
}

/// One sample of a signal pair's pool: where the detector published it, and its value.
struct PoolSample {
    int    station{0};
    const std::string* sat{nullptr};
    const IfPhaseSlipDetector::IfJumpInfo* jump{nullptr};
    double dd_m{0.0};
};

/// Whether the slip test pools a published value.
bool pooled(const IfPhaseSlipDetector::IfJumpInfo& j) {
    return j.valid && std::isfinite(j.delta_grad_m) && !j.sig1.empty() && !j.sig2.empty();
}

/// The published values of one station, as the slip test takes them (every pair, or each satellite's first).
template <class F>
void forEachJump(const IfPhaseSlipDetector& det, bool all_pairs, F&& f) {
    if (all_pairs)
        for (const auto& [key, j] : det.getLastIfJumpsAllPairs()) f(key.first, j);
    else
        for (const auto& [sat, j] : det.getLastIfJumps()) f(sat, j);
}

/// One pool's median and scale with the slip test's bar: the scale and the bar of an arc of one station.
struct PoolScale {
    double median_m{0.0}, s_pool_m{0.0};
    double k{0.0}, floor_frac{0.0}, kappa{0.0};

    std::pair<double, double> of(const NetStation& st, const std::string& pair, double el_deg, double lambda_m) const {
        const auto it = st.if_pair_scale.find(pair);   // read only: the slip test owns the entry
        const double s = it == st.if_pair_scale.end()
                             ? ifTdShrunkScale(0, 0.0, s_pool_m, kappa)
                             : ifTdShrunkScale(it->second.count, it->second.ewma_scale, s_pool_m, kappa);
        const double sigma = s * ifElevMap(el_deg);
        const double thr   = std::max(k * sigma, floor_frac * lambda_m);
        return { sigma > 0.0 ? sigma : 0.25 * thr, thr };
    }
};

}  // namespace

double StationMoveFit::s02() const { return solved ? left_sum / dof : std::numeric_limits<double>::infinity(); }

const char* stationMoveCauseName(StationMoveCause c) {
    switch (c) {
        case StationMoveCause::None:           return "none";
        case StationMoveCause::NoDisplacement: return "no_displacement";
        case StationMoveCause::Residuals:      return "residuals";
        case StationMoveCause::FewRows:        return "few_rows";
    }
    return "?";
}

StationMoveFit stationMoveFit(const StationMoveInput& in, const StationMoveOut& out) {
    std::vector<char> keep(in.rows.size()), free(in.chains.size());
    for (std::size_t c = 0; c < free.size(); ++c) free[c] = in.chains[c].free || out.refs.count(in.chains[c].ref_sat) > 0;
    for (std::size_t k = 0; k < keep.size(); ++k)
        keep[k] = in.chains[static_cast<std::size_t>(in.rows[k].chain)].first && out.arcs.count(static_cast<int>(k)) == 0;
    StationMoveFit f = solveMove(in, keep, free);
    f.out = out;

    // The satellites' further pairs took no part: their chains' offsets are read with the displacement found.
    std::vector<char> further(in.rows.size());
    bool any = false;
    for (std::size_t k = 0; k < further.size(); ++k)
        any |= (further[k] = !in.chains[static_cast<std::size_t>(in.rows[k].chain)].first) != 0;
    if (any) {
        const std::vector<ChainSum> sum = chainSums(in, further, free);
        for (std::size_t k = 0; k < further.size(); ++k) {
            if (!further[k]) continue;
            const StationMoveRow& r = in.rows[k];
            const ChainSum& c = sum[static_cast<std::size_t>(r.chain)];
            f.left_m[k] = r.y_m - r.design.dot(f.d) - (c.y - c.a.dot(f.d));
        }
    }
    return f;
}

StationMoveDecision stationMoveDecide(const StationMoveInput& in, const StationMoveFit& whole,
                                      const std::map<int, StationMoveFit>& /*epoch: not read by the first form*/) {
    const auto explains = [](const StationMoveFit& f) { return f.rms_m <= kFirstFormRmsM && f.worst <= kFirstFormWorst; };
    StationMoveDecision s;
    s.fit = whole;
    while (!explains(s.fit) && s.fit.out.size() < kStationMoveMaxLeftOut) {
        const int arc = worstSlip(s.fit.arc), ref = worstSlip(s.fit.ref);
        if (arc < 0 && ref < 0) break;   // no single row is a slip: the epoch is something else
        StationMoveOut out = s.fit.out;
        if (arc >= 0 && (ref < 0 || s.fit.arc[static_cast<std::size_t>(arc)].gain
                                        >= s.fit.ref[static_cast<std::size_t>(ref)].gain))
            out.arcs.insert(arc);
        else
            out.refs.insert(in.chains[static_cast<std::size_t>(ref)].ref_sat);
        s.fit = stationMoveFit(in, out);
    }
    s.stat      = s.fit.solved ? s.fit.move_sum / std::max(1.0, s.fit.s02()) : 0.0;
    s.displaced = s.stat > kFirstFormStat;
    s.cause     = !s.displaced        ? StationMoveCause::NoDisplacement
                  : !explains(s.fit)  ? StationMoveCause::Residuals
                  : s.fit.dof < (s.fit.out.size() == 0 ? kStationMoveMinDof : kStationMoveMinDofLeftOut)
                      ? StationMoveCause::FewRows
                      : StationMoveCause::None;
    return s;
}

StationMoveReadings stationMoveReadings(const std::vector<NetStation>& stations, const std::vector<bool>& present,
                                        const std::vector<std::vector<PppObservation>>& modeled, int i_lo,
                                        int n_sta_total, const GnssConfig& config, const SatelliteStepEpoch* steps) {
    StationMoveReadings out;
    const bool all_pairs = config.networkCycleSlipIfPhaseTdPairs() == NetworkIfPhaseTdPairs::All;
    const auto scanned = [&](std::size_t i) { return present[i] && stations[i].if_slip != nullptr; };

    // The slip test's pools and their statistics, by signal pair.
    std::map<std::string, std::vector<PoolSample>> pool;
    for (int i = i_lo; i < n_sta_total; ++i) {
        if (!scanned(static_cast<std::size_t>(i))) continue;
        forEachJump(*stations[static_cast<std::size_t>(i)].if_slip, all_pairs,
                    [&](const std::string& sat, const IfPhaseSlipDetector::IfJumpInfo& j) {
                        if (pooled(j)) pool[j.sig1 + "_" + j.sig2].push_back({ i, &sat, &j, j.delta_grad_m });
                    });
    }
    std::map<std::string, PoolScale> scale;
    std::map<int, std::vector<std::pair<const std::string*, const PoolSample*>>> by_station;   // (pair, sample)
    for (auto& [pair, samples] : pool) {
        std::vector<double> dd, el;
        std::vector<char>   ref;
        for (PoolSample& s : samples) {
            if (steps)
                s.dd_m = satelliteStepTakenOut(steps->pair.at(pair), { s.station, *s.sat, s.dd_m, s.jump->is_reference });
            dd.push_back(s.dd_m);
            el.push_back(s.jump->elevation_deg);
            ref.push_back(s.jump->is_reference ? char{ 1 } : char{ 0 });
            by_station[s.station].push_back({ &pair, &s });
        }
        const IfTdPairPool stat = ifTdPoolStats(dd, el, ref);
        scale[pair] = PoolScale{ stat.med, stat.s_pool, config.networkCycleSlipIfPhaseTdKMad(),
                                 config.networkCycleSlipIfPhaseTdFloorFrac(),
                                 config.networkCycleSlipIfPhaseTdShrinkKappa() };
        out.median_m[pair] = stat.med;
    }

    for (const auto& [i, samples] : by_station) {
        const NetStation&          st  = stations[static_cast<std::size_t>(i)];
        const IfPhaseSlipDetector& det = *st.if_slip;
        std::map<std::string, const Eigen::Vector3d*> los;
        for (const PppObservation& o : modeled[static_cast<std::size_t>(i)])
            if (o.los.allFinite() && o.los.squaredNorm() > 0.5) los[o.satellite] = &o.los;

        // The chains' references: published at every epoch, also when the reference has no value of its own.
        std::map<std::string, std::pair<const std::string*, const IfPhaseSlipDetector::IfJumpInfo*>> refs;
        forEachJump(det, all_pairs, [&](const std::string& sat, const IfPhaseSlipDetector::IfJumpInfo& j) {
            if (j.is_reference && !j.sig1.empty() && !j.sig2.empty()) refs[j.state_key] = { &sat, &j };
        });

        StationMoveReading r;
        r.steps_out = steps != nullptr;
        std::map<std::string, int>    chain_of;
        std::vector<double>           gate_step;   // by chain: what the reference gate took out of its values (m)
        for (const auto& [pair, s] : samples) {
            const IfPhaseSlipDetector::IfJumpInfo& j = *s->jump;
            if (j.is_reference) continue;
            const PoolScale& ps = scale.at(*pair);
            const auto [sigma, thr] = ps.of(st, *pair, j.elevation_deg, j.lambda_if_m);
            const double seen = s->dd_m - ps.median_m;
            if (std::abs(seen) > thr) ++r.in.over_bar;
            const auto rit = refs.find(j.state_key);
            if (rit == refs.end()) continue;
            const std::string& ref_sat = *rit->second.first;
            const auto e = los.find(*s->sat), e_ref = los.find(ref_sat);
            if (e == los.end() || e_ref == los.end()) continue;

            const auto [cit, fresh] = chain_of.try_emplace(j.state_key, static_cast<int>(r.in.chains.size()));
            if (fresh) {
                const IfPhaseSlipDetector::IfJumpInfo& rj = *rit->second.second;
                StationMoveChain c;
                c.key     = j.state_key;
                c.ref_sat = ref_sat;
                c.pair    = rj.sig1 + "_" + rj.sig2;
                std::tie(c.ref_sigma_m, c.ref_thr_m) = ps.of(st, *pair, rj.elevation_deg, rj.lambda_if_m);
                const auto own = det.getLastIfJumps().find(*s->sat);
                c.first = own != det.getLastIfJumps().end() && own->second.state_key == j.state_key;
                const std::string reset = StateKeys::makeAmbiguityKey(ref_sat, c.pair);
                const auto gate = det.getLastRefFireMedians().find(reset);
                c.fired = gate != det.getLastRefFireMedians().end();
                const bool gate_moved = c.fired && det.getLastRefRebased().count(reset) > 0;
                // The satellites' steps are taken out of a chain the gate has moved without the reference's: the step
                // cannot be put back there, and the offset takes it up.
                c.free = det.getLastRefChanged().count(j.state_key) > 0 || (gate_moved && steps != nullptr);
                gate_step.push_back(gate_moved && steps == nullptr ? gate->second : 0.0);
                r.in.chains.push_back(std::move(c));
            }
            StationMoveRow row;
            row.sat     = *s->sat;
            row.pair    = *pair;
            row.chain   = cit->second;
            row.design  = *e_ref->second - *e->second;
            row.seen_m  = seen;
            row.y_m     = seen + gate_step[static_cast<std::size_t>(cit->second)];
            row.sigma_m = sigma;
            row.thr_m   = thr;
            r.in.rows.push_back(std::move(row));
        }
        out.station.emplace(i, std::move(r));
    }

    // Every station's fit first: the decision on one may read the others.
    std::map<int, StationMoveFit> whole;
    for (const auto& [i, r] : out.station) whole.emplace(i, stationMoveFit(r.in));
    for (auto& [i, r] : out.station) r.say = stationMoveDecide(r.in, whole.at(i), whole);
    return out;
}

void stationMoveSettle(StationMoveReadings& first, StationMoveReadings second) {
    for (auto& [s, r] : second.station) {
        const auto it = first.station.find(s);
        if (it == first.station.end() || r.say.moved() || !it->second.say.moved()) first.station[s] = std::move(r);
    }
    first.median_m = std::move(second.median_m);
}

double stationMoveValue(const StationMoveEpoch* moves, int sta, const std::string& sat, const std::string& pair,
                        double own_m, bool* taken) {
    if (taken) *taken = false;
    if (moves == nullptr || moves->left_m.empty()) return own_m;
    const auto it = moves->left_m.find({ sta, sat, pair });
    if (it == moves->left_m.end()) return own_m;
    if (taken) *taken = true;
    return it->second;
}

std::pair<int, int> stationMoveResets(const StationMoveReading& r, std::vector<std::string>& keys) {
    int kept = 0, added = 0;
    for (const StationMoveChain& c : r.in.chains) {
        const std::string key = StateKeys::makeAmbiguityKey(c.ref_sat, c.pair);
        const auto it = std::find(keys.begin(), keys.end(), key);
        if (r.say.fit.out.refs.count(c.ref_sat)) {
            if (it == keys.end()) {
                keys.push_back(key);
                ++added;
            }
        } else if (it != keys.end() && !c.free) {
            keys.erase(it);
            ++kept;
        }
    }
    return { kept, added };
}

}  // namespace GnssProcessor
