/**
 * @file AmbiguityResolver.cpp
 * @brief MLAMBDA integer ambiguity resolution implementation.
 *
 * Implements the Modified LAMBDA method following Chang et al. (2005)
 * and integrates it with the GnssProcessor Kalman filter for PPP-RTK
 * integer ambiguity resolution and fix-and-hold.
 */

#include "filter/AmbiguityResolver.hpp"
#include "filter/HeldMemory.hpp"
#include "filter/IlsCore.hpp"
#include "filter/StateKeySchema.hpp"
#include "filter/KalmanFilter.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "math/Symmetrize.hpp"
#include "math/TimeUtils.hpp"
#include "realtime/ThirdSignal.hpp"
#include <cmath>
#include <algorithm>
#include <functional>
#include <numeric>
#include <limits>
#include <set>
#include <fmt/format.h>

namespace GnssProcessor {

// ===========================================================================
// Construction
// ===========================================================================

AmbiguityResolver::AmbiguityResolver(const AmbiguityResolverConfig& config,
                                     LogManager& log_manager)
    : config_(config), log_manager_(log_manager), ppp_utils_(log_manager) {
}

// ===========================================================================
// LDL^T decomposition
// ===========================================================================

// The MLAMBDA numerical kernels (ldlDecompose, reduction, search, mlambda,
// computeBootstrapSuccessRate) live in filter/IlsCore.hpp as pure free
// functions shared with the PPP-RTK network producer path.  These members are
// thin forwarders, so the test seam (MlambdaTestAccess) and the
// StateManager-coupled entry points below keep their call sites.  Behavior is
// bit-identical to the kernels before the extraction.
bool AmbiguityResolver::ldlDecompose(const Eigen::MatrixXd& Q,
                                     Eigen::MatrixXd& L,
                                     Eigen::VectorXd& d) {
    return ils::ldlDecompose(Q, L, d);
}

// ===========================================================================
// MLAMBDA lattice reduction (decorrelation)
// ===========================================================================

void AmbiguityResolver::reduction(Eigen::MatrixXd& L, Eigen::VectorXd& d,
                                  Eigen::MatrixXd& Z) {
    ils::reduction(L, d, Z);
}

// ===========================================================================
// Integer least-squares search (modified Schnorr-Euchner enumeration)
// ===========================================================================

int AmbiguityResolver::search(const Eigen::MatrixXd& L,
                              const Eigen::VectorXd& d,
                              const Eigen::VectorXd& zs,
                              Eigen::MatrixXd& zn,
                              Eigen::VectorXd& sq,
                              int m) {
    return ils::search(L, d, zs, zn, sq, m);
}

// ===========================================================================
// Full MLAMBDA
// ===========================================================================

bool AmbiguityResolver::mlambda(const Eigen::VectorXd& a,
                                const Eigen::MatrixXd& Q,
                                Eigen::VectorXd& afix,
                                Eigen::VectorXd& s,
                                Eigen::VectorXd* d_out) {
    return ils::mlambda(a, Q, afix, s, d_out);
}

// ===========================================================================
// Bootstrap-rounding success rate
// ===========================================================================

double AmbiguityResolver::computeBootstrapSuccessRate(const Eigen::VectorXd& d) {
    return ils::computeBootstrapSuccessRate(d);
}

// ===========================================================================
// Partial ambiguity resolution (greedy backward elimination)
// ===========================================================================

AmbiguityResolver::PartialFix AmbiguityResolver::selectFixableSubset_(
    const Eigen::VectorXd& y_cycles,
    const Eigen::MatrixXd& Q_cycles) const {

    // The backward-elimination loop lives in filter/IlsCore.hpp as
    // ils::selectFixableSubset, shared with the network producer's ilsFix.
    // This member is a thin adapter that maps config_ → IlsGateConfig and the
    // returned ils::PartialFix → AmbiguityResolver::PartialFix.  Bit-identical
    // to the pre-extraction loop (verbatim port, same gate values).
    const ils::IlsGateConfig gates{
        config_.ratio_threshold,
        config_.no_ratio_upper_bound ? std::numeric_limits<double>::infinity()
                                     : config_.ratio_upper_bound,
        config_.min_success_rate,
        config_.nl_max_per_pair_frac,
        config_.enable_partial_ar,
    };
    const ils::PartialFix pf = ils::selectFixableSubset(y_cycles, Q_cycles, gates);

    PartialFix out;
    out.success     = pf.success;
    out.kept        = pf.kept;
    out.afix_cycles = pf.afix_cycles;
    out.ratio       = pf.ratio;
    out.p_s         = pf.p_s;
    out.max_frac    = pf.max_frac;
    return out;
}

// ===========================================================================
// Diagnostic: conditioning of the DD ambiguity covariance
//
// qbCondition() reports the eigenvalue spread of the ambiguity covariance in
// the cycle domain, the matrix MLAMBDA searches (the DD block, or the NL-space
// matrix on the WL/NL path).  The fix sites evaluate it before the fix and on
// the block rebuilt from the fixed covariance, which shows whether applying
// the integer fix as a Joseph-form pseudo-observation leaves Qb well-conditioned
// for the next epoch (the intent stated at the fix sites) or collapses it as
// the back-substitution form does.  Motivation: a smaller hold_variance
// (1e-3 to 1e-7) gave fewer fixed epochs and a divergent kinematic solution,
// both signatures of a fix that drives the covariance singular.
//
// Read-only: the eigenvalues are computed on a copy.  The probe is not gated by
// log level: the pre-fix matrix is decomposed before every search, the rebuilt
// matrix after every successful fix, and each fix logs one QBCOND line at info
// level.
// ===========================================================================
// QbCond and rebuildQbCycles are declared in filter/AmbiguityResolver.hpp.
QbCond qbCondition(const Eigen::MatrixXd& Qb_cycles) {
    QbCond c;
    const Eigen::Index n = Qb_cycles.rows();
    if (n <= 0 || !Qb_cycles.allFinite()) return c;
    Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(
        0.5 * (Qb_cycles + Qb_cycles.transpose()), Eigen::EigenvaluesOnly);
    if (es.info() != Eigen::Success) return c;
    const Eigen::VectorXd ev = es.eigenvalues();
    c.lo = ev.minCoeff();
    c.hi = ev.maxCoeff();
    c.cond   = (c.lo > 0.0) ? (c.hi / c.lo) : std::numeric_limits<double>::infinity();
    c.sig_lo = (c.lo > 0.0) ? std::sqrt(c.lo) : 0.0;
    c.sig_hi = (c.hi > 0.0) ? std::sqrt(c.hi) : 0.0;
    return c;
}

// ===========================================================================
// Per-ambiguity arc age and information (maturity gate and diagnostics)
// ===========================================================================

void AmbiguityResolver::refreshArcAges_(const StateManager& state_manager,
                                        const std::vector<PppObservation>& observations) {
    const double now_s = observations.empty() ? -1.0 : TimeUtils::continuousGpsSeconds(observations.front().time);
    // satellite -> elevation in degrees (the same field the AR elevation mask uses).
    std::map<std::string, double> sat_elev;
    for (const auto& obs : observations) sat_elev[obs.satellite] = obs.elevation;

    const auto& amb = state_manager.getAmbiguities();
    std::set<std::string> present;
    for (const auto& [key, idx] : amb) {
        (void)idx;
        const auto parts = StateKeys::parseAmbiguityKey(key);
        if (!parts) continue;
        const std::string k = parts->satellite + "|" + parts->signal;
        present.insert(k);
        ArcState& a = arcs_[k];

        // A refloat re-inflates the variance but keeps the key, so counting
        // presence alone would carry the pre-slip age across the discontinuity
        // and report a new arc as mature.  The arc restarts when the key's
        // continuity generation changes: birth, a reset or reseed request, the
        // post-fit screen's single-row reset (noteAmbiguityDiscontinuity only),
        // a translation and a rename all advance it.  The pending-reseed mark is
        // not usable here: the measurement build re-seeds the key and clears the
        // mark before the update, so the resolver never sees it.
        const uint64_t g = state_manager.getAmbiguityGeneration(key);
        if (a.generation != g) {
            a = ArcState{};
            a.generation = g;
        }

        ++a.epochs;
        if (a.start_s < 0.0) a.start_s = now_s;
        const auto it = sat_elev.find(parts->satellite);
        if (it != sat_elev.end() && it->second > 0.0) {
            // Same sin(el) form as the elevation stochastic model
            // (StochasticModel.cpp:127), so `info` is the accumulated
            // unit-weight code information under the weighting in use.
            const double s = std::sin(it->second * Constants::PI / 180.0);
            a.info += s * s;
        }
    }
    // Keys that left the state vector are dropped: a re-acquired ambiguity
    // starts a new arc instead of resuming its pre-gap count.
    for (auto it = arcs_.begin(); it != arcs_.end();)
        it = present.count(it->first) ? std::next(it) : arcs_.erase(it);

    partner_release_.clear();
    if (!(config_.refloat_partner_signal || config_.hold_release_cyc > 0.0)) return;

    // The release rules see every discontinuity of an ambiguity through its
    // continuity generation: birth, a refloat with the pending-reseed mark, and
    // also an edit that the post-fit screen or a slip repair makes on its own
    // copies of x and P and records with noteAmbiguityDiscontinuity only.  The
    // pending mark alone misses that last kind, which is the single-row reset of
    // the post-fit screen (arcs_ above reads the same generation).  key_gen_ holds, per key, the
    // generation seen last epoch and the epochs since it last changed.
    std::set<std::string> restarted_sats;   // a satellite with a key that ended or began
    std::map<std::string, std::pair<bool, bool>> starts_and_older;   // sat -> (start, older)
    std::set<std::string> third_only;       // a satellite whose only restart this epoch is a third signal's
    // third_signal_restart_scope: a third signal's key that begins or ends is a restart of that signal alone.
    const auto isThird = [this](const StateKeys::AmbiguityKeyParts& p) {
        return config_.third_signal_restart_scope
            && isThirdSignal(p.signal, systemName(systemOfSat(p.satellite)), config_.primary_bands);
    };
    for (const auto& [key, idx] : amb) {
        (void)idx;
        const auto parts = StateKeys::parseAmbiguityKey(key);
        if (!parts) continue;
        const uint64_t g = state_manager.getAmbiguityGeneration(key);
        auto it = key_gen_.find(key);
        if (it == key_gen_.end() || it->second.first != g) key_gen_[key] = { g, 1 };
        else ++it->second.second;
        const int stable = key_gen_[key].second;
        auto& so = starts_and_older[parts->satellite];
        if (stable == 1) {
            if (isThird(*parts)) third_only.insert(parts->satellite);
            else { so.first = true; restarted_sats.insert(parts->satellite); }
        }
        if (stable >= 3) so.second = true;
    }
    for (auto it = key_gen_.begin(); it != key_gen_.end();) {
        if (amb.count(it->first)) { ++it; continue; }
        const auto parts = StateKeys::parseAmbiguityKey(it->first);
        if (parts) {
            if (isThird(*parts)) third_only.insert(parts->satellite);
            else restarted_sats.insert(parts->satellite);
        }
        it = key_gen_.erase(it);
    }
    if (config_.third_signal_restart_scope) {
        auto tlog = log_manager_.getLogger("ambiguity_resolver");
        const double ttow = observations.empty() ? 0.0 : observations.front().time.tow;
        for (const auto& sat : third_only) {
            if (restarted_sats.count(sat)) continue;   // a primary restart too: the partner rule decides
            ++n_third_only_restarts_;
            tlog->info("THIRDRESTART tow={:.1f} sat={}: the third signal restarted alone; only it is refloated, "
                       "the primary signals and their holds are kept (total {})", ttow, sat, n_third_only_restarts_);
        }
    }

    // Per satellite: does one signal begin this epoch while another has carried on
    // for at least three epochs?  The three-epoch bar keeps the partner refloat from
    // answering itself: the refloat it requests restarts every signal of the
    // satellite together one epoch later.
    if (config_.refloat_partner_signal) {
        auto log = log_manager_.getLogger("ambiguity_resolver");
        const double tow = observations.empty() ? 0.0 : observations.front().time.tow;
        for (const auto& [sat, so] : starts_and_older) {
            if (!(so.first && so.second)) continue;
            partner_release_.push_back(sat);
            ++n_partner_releases_;
            log->info("PARTNERREL tow={:.1f} sat={}: one signal restarted while another "
                      "carried on; refloating all signals (total {})",
                      tow, sat, n_partner_releases_);
        }
    }

    // A hold is forgotten when an arc of either of its satellites ends or begins.
    if (!held_pairs_.empty()) {
        for (auto it = held_pairs_.begin(); it != held_pairs_.end();) {
            const bool gone = restarted_sats.count(it->second.sat_i)
                           || restarted_sats.count(it->second.sat_ref);
            it = gone ? held_pairs_.erase(it) : std::next(it);
        }
    }
}

int AmbiguityResolver::arcAgeOf_(const std::string& sat,
                                 const std::string& signal) const {
    const auto it = arcs_.find(sat + "|" + signal);
    return (it == arcs_.end()) ? 0 : it->second.epochs;
}

double AmbiguityResolver::arcAgeSecondsOf_(const std::string& sat, const std::string& signal, double now_s) const {
    const auto it = arcs_.find(sat + "|" + signal);
    if (it == arcs_.end() || it->second.start_s < 0.0) return 0.0;
    return 1e-3 * static_cast<double>(TimeUtils::elapsedMs(now_s, it->second.start_s));
}

std::vector<double> AmbiguityResolver::candidateAges_(const std::vector<NlCandidate>& candidates,
                                                      const std::vector<DdPair>& pairs,
                                                      const std::vector<PppObservation>& observations) const {
    std::vector<double> ages(candidates.size(), 0.0);
    if (observations.empty()) return ages;
    const double now_s = TimeUtils::continuousGpsSeconds(observations.front().time);
    for (std::size_t k = 0; k < candidates.size(); ++k) {
        const DdPair& hi = pairs[candidates[k].dd_idx_1];
        const DdPair& lo = pairs[candidates[k].dd_idx_2];
        ages[k] = std::min({ arcAgeSecondsOf_(hi.sat_i, hi.signal, now_s), arcAgeSecondsOf_(hi.sat_ref, hi.signal, now_s),
                             arcAgeSecondsOf_(lo.sat_i, lo.signal, now_s), arcAgeSecondsOf_(lo.sat_ref, lo.signal, now_s) });
    }
    return ages;
}

double AmbiguityResolver::arcInfoOf_(const std::string& sat,
                                     const std::string& signal) const {
    const auto it = arcs_.find(sat + "|" + signal);
    return (it == arcs_.end()) ? 0.0 : it->second.info;
}

// ===========================================================================
// Held-pair release (AmbiguityResolverConfig::hold_release_cyc)
// ===========================================================================

AmbiguityResolver::HoldMisfit AmbiguityResolver::holdMisfit_(
    const AmbiguityResolution::HeldPairFix& h, double dd1, double dd2) {
    const double held1 = h.n1 * h.lam1;
    const double held2 = (h.n1 - h.wl) * h.lam2;
    const double d_wl  = (dd1 / h.lam1 - dd2 / h.lam2) - h.wl;
    const double g1    = h.f1 * h.f1;
    const double g2    = h.f2 * h.f2;
    const double lam_nl = Constants::SPEED_OF_LIGHT / (h.f1 + h.f2);
    const double d_if_m = (g1 * (dd1 - held1) - g2 * (dd2 - held2)) / (g1 - g2);
    return { d_wl, d_if_m / lam_nl };
}

std::vector<std::string> AmbiguityResolver::chooseReleaseSatellites_(
    const std::vector<std::pair<std::string, std::string>>& held,
    const std::vector<std::pair<std::string, std::string>>& contradicted) {
    std::map<std::string, int> n_held_as_ref, n_bad_as_ref;
    for (const auto& [i, r] : held) ++n_held_as_ref[r];
    for (const auto& [i, r] : contradicted) ++n_bad_as_ref[r];
    std::set<std::string> out;
    for (const auto& [i, r] : contradicted) {
        const int bad = n_bad_as_ref[r];
        const bool ref_at_fault = bad >= 2 && 2 * bad > n_held_as_ref[r];
        out.insert(ref_at_fault ? r : i);
    }
    return { out.begin(), out.end() };
}

int AmbiguityResolver::refloatSatellites(StateManager& state_manager,
                                         const std::vector<std::string>& satellites,
                                         double std_m) const {
    if (satellites.empty()) return 0;
    const std::set<std::string> want(satellites.begin(), satellites.end());
    std::vector<std::string> keys;
    for (const auto& [key, idx] : state_manager.getAmbiguities()) {
        (void)idx;
        const auto parts = StateKeys::parseAmbiguityKey(key);
        if (parts && want.count(parts->satellite)) keys.push_back(key);
    }
    int n = 0;
    for (const auto& key : keys)
        if (state_manager.resetAmbiguity(key, std_m)) ++n;
    return n;
}

// ===========================================================================
// DD pair construction
// ===========================================================================

HeldPairRekey rekeyHeldPairsToReference(std::map<std::string, AmbiguityResolution::HeldPairFix>& held,
                                        char constellation, const std::string& sig_hi,
                                        const std::string& r_old, const std::string& r_new) {
    HeldPairRekey out;
    if (r_old == r_new) return out;
    using Fix = AmbiguityResolution::HeldPairFix;
    const auto inGroup = [&](const Fix& h) {
        return h.sat_ref == r_old && h.sig_hi == sig_hi && !h.sat_i.empty() && h.sat_i[0] == constellation;
    };
    // The bridges (r_new - r_old), one per lower signal.
    std::map<std::string, Fix> bridge;
    for (const auto& [k, h] : held) {
        (void)k;
        if (inGroup(h) && h.sat_i == r_new) bridge[h.sig_lo] = h;
    }
    std::vector<Fix> added;
    for (auto it = held.begin(); it != held.end();) {
        const Fix& h = it->second;
        if (!inGroup(h)) { ++it; continue; }
        const auto b = bridge.find(h.sig_lo);
        if (h.sat_i == r_new) {                      // the bridge: becomes (r_old - r_new)
            Fix r = h;
            r.sat_i = r_old;  r.sat_ref = r_new;
            r.n1 = -h.n1;     r.wl = -h.wl;
            for (auto& e : r.extras) { e.ewl = -e.ewl; e.n = -e.n; }
            added.push_back(std::move(r));
            ++out.rekeyed;
        } else if (b != bridge.end()) {              // (i - r_old) - (r_new - r_old)
            Fix r = h;
            r.sat_ref = r_new;
            r.n1 = h.n1 - b->second.n1;
            r.wl = h.wl - b->second.wl;
            r.extras.clear();
            for (const auto& e : h.extras) {
                for (const auto& eb : b->second.extras) {
                    if (eb.signal != e.signal) continue;
                    AmbiguityResolution::HeldExtraFix x = e;
                    x.ewl = e.ewl - eb.ewl;
                    x.n   = e.n - eb.n;
                    r.extras.push_back(x);
                    break;
                }
            }
            added.push_back(std::move(r));
            ++out.rekeyed;
        } else {
            ++out.dropped;
        }
        it = held.erase(it);
    }
    for (auto& r : added) held[r.sat_i + "|" + r.sat_ref + "|" + r.sig_hi + "|" + r.sig_lo] = std::move(r);
    return out;
}

std::vector<std::string> redirectPivotRelease(const std::vector<std::string>& chosen,
                                              const std::vector<std::pair<std::string, std::string>>& contradicted,
                                              const std::set<std::string>& frozen) {
    std::set<std::string> out;
    for (const auto& sat : chosen) {
        if (!frozen.count(sat)) { out.insert(sat); continue; }
        for (const auto& [i, r] : contradicted) {
            if (r == sat && !frozen.count(i)) out.insert(i);
        }
    }
    return { out.begin(), out.end() };
}

void AmbiguityResolver::noteSearchReferences_(const std::vector<DdPair>& pairs, double tow) {
    std::map<std::string, std::string> ref_now;   // "G|L1C" -> reference
    for (const DdPair& p : pairs) {
        if (p.sat_ref.empty()) continue;
        ref_now[p.sat_ref.substr(0, 1) + "|" + p.signal] = p.sat_ref;
    }
    auto log = log_manager_.getLogger("ambiguity_resolver");
    for (const auto& [group, ref] : ref_now) {
        ++(frozen_pivots_.count(ref) ? search_pivot_counters_.pivot_reference : search_pivot_counters_.other_reference);
        auto it = search_ref_of_group_.find(group);
        if (it != search_ref_of_group_.end() && it->second != ref) {
            const std::string old_ref = it->second;
            const HeldPairRekey rk = rekeyHeldPairsToReference(held_pairs_, group[0], group.substr(2), old_ref, ref);
            ++search_pivot_counters_.reference_changes;
            search_pivot_counters_.rekeyed += rk.rekeyed;
            search_pivot_counters_.dropped += rk.dropped;
            log->info("SPPREF tow={:.1f} group={} reference {} -> {} (new is pivot: {}); held pairs re-keyed {}, "
                      "dropped {}", tow, group, old_ref, ref, frozen_pivots_.count(ref) ? "yes" : "no",
                      rk.rekeyed, rk.dropped);
        }
        search_ref_of_group_[group] = ref;
    }
}

std::string AmbiguityResolver::searchPivotRunEndLine() const {
    const SearchPivotCounters& c = search_pivot_counters_;
    return fmt::format("Search includes the pivot (end of run): group-epochs with the pivot as the search reference {}, "
                       "with another reference {}; reference changes {}; held pairs re-keyed {}, dropped {}; release "
                       "choices of a frozen pivot redirected {} (search_includes_pivot)",
                       c.pivot_reference, c.other_reference, c.reference_changes, c.rekeyed, c.dropped,
                       c.pivot_releases_redirected);
}

int AmbiguityResolver::forgetHeldPairs(const std::set<std::string>& satellites) {
    int n = 0;
    for (auto it = held_pairs_.begin(); it != held_pairs_.end();) {
        const bool gone = satellites.count(it->second.sat_i) || satellites.count(it->second.sat_ref);
        if (gone) ++n;
        it = gone ? held_pairs_.erase(it) : std::next(it);
    }
    return n;
}

std::vector<AmbiguityResolver::DdPair> AmbiguityResolver::buildDdPairs(
    const StateManager& state_manager,
    const std::vector<PppObservation>& observations) const {

    // Build satellite -> elevation map
    std::map<std::string, double> sat_elev;
    for (const auto& obs : observations) {
        sat_elev[obs.satellite] = obs.elevation;
    }

    // Get all ambiguity keys and group by (constellation, signal)
    const auto& amb_map = state_manager.getAmbiguities();

    // Parse ambiguity key format: "G01_L1C" -> satellite="G01", signal="L1C"
    struct AmbInfo {
        std::string key;
        std::string satellite;
        std::string signal;
        std::string constellation; // first char of satellite
        int state_idx;
        double elevation;
        bool is_pivot{ false };   // search_includes_pivot: the group's frozen BSSD pivot, its search reference
    };
    std::vector<AmbInfo> ambs;

    // Hoist the full-state copies out of the per-ambiguity loop.  Both
    // getStateVector and getCovariance return by value; doing them once
    // per ambiguity is O(n) and O(n²) per call respectively, which adds
    // up on a state with many ambiguities even though AR only runs once
    // per epoch.
    const Eigen::VectorXd sv = state_manager.getStateVector();
    const Eigen::MatrixXd P  = state_manager.getCovariance();
    // search_includes_pivot: the frozen BSSD pivots stay candidates (as their group's reference).
    static const std::set<std::string> kNoPivots;
    const std::set<std::string>& frozen_sats =
        config_.search_includes_pivot ? state_manager.getFrozenPivotSatellites() : kNoPivots;

    for (const auto& [key, idx] : amb_map) {
        // Skip any non-PPP keys that may share the ambiguity map (e.g.
        // baseline DD entries in mixed configurations).  The PPP parser
        // splits on the first underscore, so iono-free combinations
        // ("L1C_L5Q") stay whole in the signal field.
        const auto parsed = StateKeys::parseAmbiguityKey(key);
        if (!parsed) continue;

        AmbInfo info;
        info.key = key;
        info.satellite = parsed->satellite;
        info.signal = parsed->signal;
        info.constellation = info.satellite.substr(0, 1);
        info.state_idx = static_cast<int>(idx);

        // Two separate filters with documented intent:
        //   (1) value == 0  → uninitialized seed.  MeasurementModel::ambiguitySeed()
        //       returns 0 when the obs/modeled maps don't have the signal,
        //       so the float ambiguity hasn't yet been informed by data.
        //       LAMBDA candidate would be undefined.
        //   (2) variance == 0 → frozen BSSD pivot.  The pivot's row/col
        //       are zeroed by PivotManager::freezePivotAmbiguityCovariance
        //       and the value is set to exactly 0 by the SD reference.  A
        //       state with zero variance can't be decorrelated; LAMBDA
        //       would divide by zero or produce a degenerate Q matrix.
        // Both are robust under exact float arithmetic: the values are
        // assigned via setZero() and don't drift (KF gain·residual is
        // zero when the covariance row/col are zero).  Listing both checks
        // documents intent and survives future changes that might leave
        // one or the other non-zero.
        if (info.state_idx >= sv.size()) continue;
        // search_includes_pivot: a frozen BSSD pivot (value 0 and variance 0 by construction) is kept, as its group's
        // search reference; it passes the same mask and filters as every candidate below.
        info.is_pivot = P(info.state_idx, info.state_idx) == 0.0 && frozen_sats.count(info.satellite) > 0;
        if (!info.is_pivot) {
            if (sv(info.state_idx) == 0.0) continue;          // uninitialized seed
            if (P(info.state_idx, info.state_idx) == 0.0) continue;  // frozen pivot
        }

        auto it = sat_elev.find(info.satellite);
        info.elevation = (it != sat_elev.end()) ? it->second : 0.0;

        // Skip below AR elevation mask
        if (info.elevation < config_.elevation_mask_ar) continue;

        // Skip unresolvable ambiguities: missing BIA/ATX coverage means
        // the float value absorbs a time-constant bias and cannot be
        // resolved to the correct integer.
        if (state_manager.isAmbiguityUnresolvable(key)) continue;

        // Per-constellation AR filter.  When @c ar_active_systems is
        // non-empty, ambiguities outside the listed systems are skipped.
        // They remain in the float Kalman filter; they're just excluded
        // from the LAMBDA candidate set.
        if (!config_.ar_active_systems.empty()) {
            const std::string sys = systemName(systemOfSat(info.satellite));
            if (std::find(config_.ar_active_systems.begin(),
                          config_.ar_active_systems.end(),
                          sys) == config_.ar_active_systems.end()) {
                continue;
            }
        }

        ambs.push_back(std::move(info));
    }

    // Group by (constellation, signal)
    std::map<std::string, std::vector<size_t>> groups;
    for (size_t i = 0; i < ambs.size(); ++i) {
        groups[ambs[i].constellation + "|" + ambs[i].signal].push_back(i);
    }

    // Build DD pairs: for each group, select highest-elevation as reference
    std::vector<DdPair> pairs;
    for (const auto& [gk, indices] : groups) {
        if (indices.size() < 2) continue;

        // Find pivot (highest elevation); with search_includes_pivot the group's frozen BSSD pivot when it is a
        // candidate, so the pairs are the single-difference states themselves.
        size_t ref_idx = indices[0];
        for (size_t idx : indices) {
            if (ambs[idx].elevation > ambs[ref_idx].elevation) {
                ref_idx = idx;
            }
        }
        for (size_t idx : indices) {
            if (ambs[idx].is_pivot) ref_idx = idx;
        }

        // Create DD pairs: each non-pivot vs pivot
        for (size_t idx : indices) {
            if (idx == ref_idx) continue;
            DdPair pair;
            pair.state_idx_i = ambs[idx].state_idx;
            pair.state_idx_ref = ambs[ref_idx].state_idx;
            pair.sat_i = ambs[idx].satellite;
            pair.sat_ref = ambs[ref_idx].satellite;
            pair.signal = ambs[idx].signal;
            pairs.push_back(pair);
        }
    }

    return pairs;
}

// ===========================================================================
// Resolve without a WL constraint (forwards to the overload with an empty map)
// ===========================================================================

AmbiguityResolution AmbiguityResolver::resolve(
    const StateManager& state_manager,
    const std::vector<PppObservation>& observations) {
    return resolve(state_manager, observations, {});
}

// ===========================================================================
// Resolve (with optional WL constraint)
// ===========================================================================

AmbiguityResolution AmbiguityResolver::resolve(
    const StateManager& state_manager,
    const std::vector<PppObservation>& observations,
    const std::map<std::string, int>& wl_ambiguities,
    const std::map<std::string, double>& wl_fractions,
    const std::map<std::string, WlArcQuality>& wl_quality) {

    AmbiguityResolution result = resolveCore_(state_manager, observations, wl_ambiguities,
                                              wl_fractions, wl_quality);
    ++fix_quality_.endings[static_cast<std::size_t>(result.ending)];

    // The held-pair memory takes the fix only once it is final (after the
    // ratio upper bound), so a rejected fix is never remembered as held.
    if (result.success && config_.hold_release_cyc > 0.0) {
        for (const auto& h : result.held_pairs)
            held_pairs_[h.sat_i + "|" + h.sat_ref + "|" + h.sig_hi + "|" + h.sig_lo] = h;
    }
    for (const auto& sat : partner_release_) {
        if (std::find(result.release_satellites.begin(), result.release_satellites.end(), sat)
                == result.release_satellites.end())
            result.release_satellites.push_back(sat);
    }
    return result;
}

AmbiguityResolution AmbiguityResolver::resolveCore_(
    const StateManager& state_manager,
    const std::vector<PppObservation>& observations,
    const std::map<std::string, int>& wl_ambiguities,
    const std::map<std::string, double>& wl_fractions,
    const std::map<std::string, WlArcQuality>& wl_quality) {

    auto log = log_manager_.getLogger("ambiguity_resolver");
    AmbiguityResolution result;

    // Update arc ages before the ar_mode gate, so a float-only run (ar_mode 0)
    // keeps the same age series as an AR run and an AR-on/AR-off A/B can be
    // compared on it.
    refreshArcAges_(state_manager, observations);

    if (config_.ar_mode == 0) {
        log->debug("AR disabled (ar_mode=0)");
        result.gate_reason = 1;   // disabled (T2c)
        result.ending = ArEnding::Disabled;
        return result;
    }

    // Convergence guard 1: minimum-epochs gate.  AR runs LAMBDA on the float
    // covariance.  A marginal fix accepted before that covariance has settled
    // tends to lock onto wrong integers; once a wrong integer is constrained
    // into the state, the next LAMBDA call sees a degenerate covariance
    // direction and returns inflated, meaningless ratios.  Skip the first
    // @c min_epochs invocations.
    ++epoch_count_;
    if (epoch_count_ <= config_.min_epochs) {
        log->debug("AR skipped: epoch {}/{} (min_epochs convergence guard)",
                   epoch_count_, config_.min_epochs);
        result.gate_reason = 2;   // min_epochs guard (T2c)
        result.ending = ArEnding::MinEpochs;
        return result;
    }

    // NlWl basis: skip the per-band DD-pair and LAMBDA pipeline.  The state
    // vector holds NL/WL ambiguities directly, so there are no per-(sat, signal)
    // DD pairs to enumerate.  This path applies MW-resolved WL integers as
    // 1-row pseudo-observations and stops there; a full LAMBDA NL search with
    // the WL pre-constrained is not implemented (see the CLAUDE.md notes on the
    // WL-fix-with-tight-coupling milestone).
    if (config_.state_ambiguity_basis == StateAmbiguityBasis::NlWl) {
        const Eigen::VectorXd x = state_manager.getStateVector();
        const Eigen::MatrixXd P = state_manager.getCovariance();
        if (P.rows() >= 3) {
            const double sigma_3d = std::sqrt(
                std::max(P(0, 0), 0.0) + std::max(P(1, 1), 0.0) + std::max(P(2, 2), 0.0));
            if (sigma_3d > config_.max_position_sigma_m) {
                log->debug("AR (NlWl) skipped: 3D position σ={:.4f} m > {:.4f} m (sigma gate)",
                           sigma_3d, config_.max_position_sigma_m);
                result.gate_reason = 3;   // position-σ gate (T2c)
                result.gate_sigma_3d = sigma_3d;
                result.ending = ArEnding::SigmaGate;
                return result;
            }
        }
        return applyMwWlConstraintsNlWl_(state_manager, x, P,
                                          wl_ambiguities, wl_fractions, observations,
                                          wl_quality);
    }

    // Build DD pairs
    auto pairs = buildDdPairs(state_manager, observations);
    result.num_candidates = static_cast<int>(pairs.size());
    if (config_.search_includes_pivot) {   // the reference kinds, and the held-pair memory at a reference change
        frozen_pivots_ = state_manager.getFrozenPivotSatellites();
        noteSearchReferences_(pairs, observations.empty() ? 0.0 : observations.front().time.tow);
    }

    // --- Closed-loop frame diagnostic.  Runs only when the ambiguity_resolver
    // logger is at debug level, like the debug dumps below, so output is
    // byte-identical otherwise.  Logs the between-satellite SD float ambiguity
    // fraction (cycles) for every pair here, ahead of the position-σ gate: that
    // gate returns before the metre-to-cycle conversion, so without this block
    // the half-cycle clustering test never runs on a float that has not
    // converged.  If the injected network satellite phase-bias frame is off by
    // half a cycle, these fractions cluster near ±0.5 instead of 0.
    // See docs / project_closedloop_consumer_vertical_bug.
    if (!pairs.empty() && log->should_log(spdlog::level::debug)) {
        const Eigen::VectorXd x_dbg = state_manager.getStateVector();
        std::map<std::string, const PppObservation*> obs_dbg;
        for (const auto& o : observations) obs_dbg[o.satellite] = &o;
        double sum_abs = 0.0; int n_dbg = 0;
        for (const auto& pr : pairs) {
            auto it = obs_dbg.find(pr.sat_i);
            if (it == obs_dbg.end()) continue;
            const double lam = ppp_utils_.getWavelength(it->second->system,
                                                        pr.signal, pr.sat_i);
            if (!(std::isfinite(lam) && lam > 0.0)) continue;
            if (pr.state_idx_i >= x_dbg.size() || pr.state_idx_ref >= x_dbg.size()) continue;
            const double sd_cyc = (x_dbg(pr.state_idx_i) - x_dbg(pr.state_idx_ref)) / lam;
            const double frac   = sd_cyc - std::round(sd_cyc);
            log->debug("CLFRAC sat_i={} sat_ref={} sig={} sd_cyc={:.4f} frac={:+.4f}",
                       pr.sat_i, pr.sat_ref, pr.signal, sd_cyc, frac);
            sum_abs += std::abs(frac); ++n_dbg;
        }
        if (n_dbg > 0) {
            log->debug("CLFRAC_SUMMARY n={} mean_abs_frac={:.4f}", n_dbg, sum_abs / n_dbg);
        }
        // The formal covariance of the same differences (m^2): one line per
        // signal pair of one satellite pair, the variance when the two
        // signals are the same.  With the CLFRAC values this gives the formal
        // sigma of the wide lane and of the ionosphere-free narrow lane, so a
        // float that misses its integer can be read against its own claimed
        // precision.
        const Eigen::MatrixXd P_dbg = state_manager.getCovariance();
        const auto n_state = P_dbg.rows();
        auto ddCov = [&P_dbg](const DdPair& a, const DdPair& b) {
            return P_dbg(a.state_idx_i, b.state_idx_i) - P_dbg(a.state_idx_i, b.state_idx_ref)
                 - P_dbg(a.state_idx_ref, b.state_idx_i) + P_dbg(a.state_idx_ref, b.state_idx_ref);
        };
        for (size_t a = 0; a < pairs.size(); ++a) {
            const DdPair& pa = pairs[a];
            if (pa.state_idx_i >= n_state || pa.state_idx_ref >= n_state) continue;
            for (size_t b = a; b < pairs.size(); ++b) {
                const DdPair& pb = pairs[b];
                if (pb.sat_i != pa.sat_i || pb.sat_ref != pa.sat_ref) continue;
                if (pb.state_idx_i >= n_state || pb.state_idx_ref >= n_state) continue;
                log->debug("CLCOV sat_i={} sat_ref={} sig_a={} sig_b={} cov_m2={:.6e}",
                           pa.sat_i, pa.sat_ref, pa.signal, pb.signal, ddCov(pa, pb));
            }
        }
    }

    if (pairs.empty()) {
        censusHeldPairs_(pairs, Eigen::MatrixXd(), observations, result);
        log->debug("No DD ambiguity pairs available for AR");
        result.gate_reason = 4;   // no candidates (T2c)
        result.ending = ArEnding::NoPairs;
        return result;
    }

    const Eigen::VectorXd x = state_manager.getStateVector();
    const Eigen::MatrixXd P = state_manager.getCovariance();
    censusHeldPairs_(pairs, P, observations, result);   // measure only

    // Convergence guard 2: formal position-σ gate.  Complements the
    // min-epochs gate with the filter's own confidence instead of an epoch
    // count.  When the 3D position σ is wide, the ambiguity covariance is
    // usually still wide too and the integer search is not reliable.
    if (P.rows() >= 3) {
        const double sigma_3d = std::sqrt(
            std::max(P(0, 0), 0.0) + std::max(P(1, 1), 0.0) + std::max(P(2, 2), 0.0));
        if (sigma_3d > config_.max_position_sigma_m && config_.success_rate_replaces_sigma_gate) {
            // The search's own success-rate test (min_success_rate) decides instead of the
            // fixed position-sigma bound; the call is counted.
            ++fixing_gate_counters_.sigma_gate_passed;
            log->debug("AR: 3D position σ={:.4f} m > {:.4f} m passed on to the success-rate test "
                       "(success_rate_replaces_sigma_gate)", sigma_3d, config_.max_position_sigma_m);
        } else if (sigma_3d > config_.max_position_sigma_m) {
            log->debug("AR skipped: 3D position σ={:.4f} m > {:.4f} m (sigma gate)",
                       sigma_3d, config_.max_position_sigma_m);
            result.gate_reason = 3;   // position-σ gate (T2c)
            result.gate_sigma_3d = sigma_3d;
            result.ending = ArEnding::SigmaGate;
            return result;
        }
    }

    // WL-only path: apply MW-resolved WL integers as Kalman pseudo-observations
    // and return without any LAMBDA NL search.  Intended as a conservative
    // first stage that checks the WL pipeline before full WL+NL LAMBDA fixes
    // are enabled.  With this mode on, the LAMBDA paths are never reached.
    if (config_.wl_only) {
        if (wl_ambiguities.empty()) {
            log->debug("WL-only mode: no MW-resolved WL integers available this epoch");
            result.gate_reason = 4;   // no candidates: no WL integers (T2c)
            return result;
        }
        auto wl_only_result = resolveWlOnly(pairs, x, P, wl_ambiguities,
                                            wl_fractions, observations, wl_quality);
        wl_only_result.num_candidates = result.num_candidates;
        return wl_only_result;
    }

    // Try WL-constrained NL resolution first when WL integers are available:
    // from the MW detector, or from the float states themselves (wl_from_float,
    // which needs no MW integer and so also runs on correction streams).
    // The extra-wide lanes decided first (ewl_decided_first): held on their own before the wide lane, so the wide-lane
    // and narrow-lane steps below see the held state.
    Eigen::VectorXd x_ewl;
    Eigen::MatrixXd P_ewl;
    std::vector<std::string> ewl_release;
    const bool ewl_written = ewlFirstActive()
        && decideExtraWideLanesFirst_(pairs, observations, x, P, x_ewl, P_ewl, ewl_release);
    if (ewlFirstActive() && (config_.wl_from_float || !wl_ambiguities.empty())) {
        auto wl_result = resolveWlConstrained(pairs, ewl_written ? x_ewl : x, ewl_written ? P_ewl : P,
                                              wl_ambiguities, observations);
        if (wl_result.success && ratioBoundRejects_(wl_result)) {
            wl_result.success = false;
            wl_result.ending  = ArEnding::RatioHigh;
        }
        wl_result.num_candidates = result.num_candidates;
        wl_result.n_sat_pairs    = result.n_sat_pairs;
        wl_result.n_held_pairs   = result.n_held_pairs;
        wl_result.held_joined    = result.held_joined;
        wl_result.held_left      = result.held_left;
        wl_result.release_satellites.insert(wl_result.release_satellites.end(), ewl_release.begin(),
                                            ewl_release.end());
        if (!wl_result.success && ewl_written) {   // the held extra-wide lanes alone are installed
            wl_result.fixed_state      = x_ewl;
            wl_result.fixed_covariance = P_ewl;
            wl_result.state_written    = true;
        }
        return wl_result;
    }
    if (config_.wl_from_float || !wl_ambiguities.empty()) {
        auto wl_result = resolveWlConstrained(pairs, x, P, wl_ambiguities, observations);
        if (wl_result.success) {
            // Upper-bound ratio check: a ratio above this indicates a
            // degenerate covariance direction (often from a previous wrong-
            // integer hold).  The fix looks ultra-confident but is suspect.
            if (ratioBoundRejects_(wl_result)) {
                log->warn("AR rejecting WL-constrained fix: ratio={:.3e} > upper bound {:.1e} "
                          "(degenerate covariance — staying float).",
                          wl_result.ratio, config_.ratio_upper_bound);
                wl_result.success = false;
                wl_result.ending  = ArEnding::RatioHigh;
            }
            wl_result.num_candidates = result.num_candidates;
            wl_result.n_sat_pairs    = result.n_sat_pairs;
            wl_result.n_held_pairs   = result.n_held_pairs;
            wl_result.held_joined    = result.held_joined;
            wl_result.held_left      = result.held_left;
            return wl_result;
        }
        // The failed search's ending and ratio reach the trace, and its code-bias reset
        // list reaches the caller: a persisted wide-lane contradiction is an event whether
        // or not any pair was fixed in the same epoch (a lone contradicted pair fails the
        // search).  Its release list does not (the result below carries none of it).
        result.ending                = wl_result.ending;
        result.search_ratio          = wl_result.search_ratio;
        result.bias_reset_satellites = wl_result.bias_reset_satellites;
        // WL-constrained AR failed: stay float.
        //
        // Do not fall through to the unconstrained LAMBDA fallback below.  That
        // fallback searches the full per-band DD set, which includes DDs whose
        // WL is not in @c wl_ambiguities (no MW lock, |frac| above the cap, or a
        // BIA gap on the WL pair-mate).  Searching those DDs lets LAMBDA pick
        // integer combinations whose implied (N_1 − N_2) contradicts the WL that
        // MW locked, and a wrong-WL fix is worse than no fix.
        //
        // The WL is the easier integer to fix (long λ_WL, robust under BSSD).  A
        // satellite whose WL is not locked cannot have its NL fixed reliably
        // either, because both depend on the same models (BIA, antenna,
        // wind-up).  The rule is therefore no NL AR for satellites whose WL is
        // float, and the unconstrained LAMBDA would break it.
        log->debug("WL-constrained AR failed; skipping unconstrained LAMBDA "
                   "fallback (MW WL info available — won't second-guess it)");
        return result;
    }

    const int nb = static_cast<int>(pairs.size());
    const int na = static_cast<int>(x.size()); // full state size

    // Extract DD ambiguity float vector: y_dd = x[i] - x[ref]
    Eigen::VectorXd y_dd(nb);
    for (int k = 0; k < nb; ++k) {
        y_dd(k) = x(pairs[k].state_idx_i) - x(pairs[k].state_idx_ref);
    }

    // Extract DD ambiguity covariance: Qb = D * P_amb * D^T
    // where D selects (row_i - row_ref) from the ambiguity block
    Eigen::MatrixXd Qb(nb, nb);
    for (int i = 0; i < nb; ++i) {
        for (int j = 0; j < nb; ++j) {
            int ii = pairs[i].state_idx_i;
            int ir = pairs[i].state_idx_ref;
            int ji = pairs[j].state_idx_i;
            int jr = pairs[j].state_idx_ref;
            Qb(i, j) = P(ii, ji) - P(ii, jr) - P(ir, ji) + P(ir, jr);
        }
    }

    // Ensure Qb is symmetric positive definite
    math::symmetrize(Qb);

    // Cross-covariance between non-ambiguity states and DD ambiguities
    // Qab(k, dd) = P(k, i) - P(k, ref)  for k in [0, na)
    Eigen::MatrixXd Qab(na, nb);
    for (int k = 0; k < na; ++k) {
        for (int dd = 0; dd < nb; ++dd) {
            Qab(k, dd) = P(k, pairs[dd].state_idx_i) - P(k, pairs[dd].state_idx_ref);
        }
    }

    // Convert meters → cycles for MLAMBDA.  Integer ambiguities are
    // integer-cycle quantities; running MLAMBDA on the meter-domain
    // floats rounds to integer-meter values that have no carrier-phase
    // semantics and produces ratios near 1.0 regardless of how well-
    // converged the float is.  Per-pair λ is looked up from the
    // observation's system + signal so GLONASS FDMA's per-satellite
    // wavelength is handled correctly.
    std::map<std::string, const PppObservation*> obs_map;
    for (const auto& obs : observations) obs_map[obs.satellite] = &obs;

    std::vector<double> pair_lambda(nb);
    for (int k = 0; k < nb; ++k) {
        auto it = obs_map.find(pairs[k].sat_i);
        if (it == obs_map.end()) {
            log->debug("MLAMBDA: no obs for sat {}, skipping AR", pairs[k].sat_i);
            return result;
        }
        const double lam = ppp_utils_.getWavelength(it->second->system,
                                                     pairs[k].signal,
                                                     pairs[k].sat_i);
        if (!(std::isfinite(lam) && lam > 0.0)) {
            log->debug("MLAMBDA: invalid λ for {} {}, skipping AR",
                       pairs[k].sat_i, pairs[k].signal);
            return result;
        }
        pair_lambda[k] = lam;
    }

    Eigen::VectorXd y_cycles(nb);
    Eigen::MatrixXd Qb_cycles(nb, nb);
    for (int i = 0; i < nb; ++i) {
        y_cycles(i) = y_dd(i) / pair_lambda[i];
        for (int j = 0; j < nb; ++j) {
            Qb_cycles(i, j) = Qb(i, j) / (pair_lambda[i] * pair_lambda[j]);
        }
    }

    // Diagnostic: pre-fix conditioning of the matrix MLAMBDA is about to search.
    const QbCond qb_pre = qbCondition(Qb_cycles);

    // Run MLAMBDA on cycle-domain inputs.
    Eigen::VectorXd afix_cycles;
    Eigen::VectorXd s;
    Eigen::VectorXd d_lambda;
    if (!mlambda(y_cycles, Qb_cycles, afix_cycles, s, &d_lambda)) {
        log->debug("MLAMBDA failed (matrix not positive definite or search failed)");
        return result;
    }

    // Ratio test
    if (s(0) <= 0.0 || s(1) <= 0.0) {
        log->debug("MLAMBDA: invalid squared distances s1={:.6f} s2={:.6f}", s(0), s(1));
        return result;
    }

    result.ratio = s(1) / s(0);
    log->info("MLAMBDA: {} DD ambs, ratio={:.2f} (threshold={:.1f}), s1={:.4f} s2={:.4f}",
              nb, result.ratio, config_.ratio_threshold, s(0), s(1));

    // Full-set acceptance battery.  Each failing gate logs its reason and sets
    // full_ok=false; on failure the resolver tries a partial-subset fix (when
    // enabled) or stays float.  p_s and max_dd_frac are hoisted so the
    // full-set success log below can reuse them.
    double p_s         = 0.0;
    double max_dd_frac = 0.0;
    int    worst_dd_k  = -1;
    bool   full_ok     = true;

    if (result.ratio < config_.ratio_threshold) {
        log->info("AR ratio test failed: {:.2f} < {:.1f}", result.ratio, config_.ratio_threshold);
        full_ok = false;
    } else if (result.ratio > config_.ratio_upper_bound) {
        log->warn("AR rejecting fix: ratio={:.3e} > upper bound {:.1e} "
                  "(degenerate covariance — staying float).",
                  result.ratio, config_.ratio_upper_bound);
        full_ok = false;
    } else {
        // FFR gate: bootstrap success rate.
        p_s = computeBootstrapSuccessRate(d_lambda);
        if (p_s < config_.min_success_rate) {
            log->info("AR rejecting fix despite passing ratio ({:.2f}): "
                      "bootstrap P_s={:.5f} < min_success_rate={:.4f}",
                      result.ratio, p_s, config_.min_success_rate);
            full_ok = false;
        } else {
            // Per-DD residual cap: refuse the fix if any individual DD's
            // |float − fixed| (in cycles) exceeds the cap.
            for (int k = 0; k < nb; ++k) {
                const double per_dd = std::abs(y_cycles(k) - afix_cycles(k));
                if (per_dd > max_dd_frac) {
                    max_dd_frac = per_dd;
                    worst_dd_k  = k;
                }
            }
            if (max_dd_frac > config_.nl_max_per_pair_frac) {
                log->info("AR rejecting fix despite passing ratio ({:.2f}) and P_s={:.5f}: "
                          "DD {}-{} {} has |frac|={:.3f} cyc > nl_max_per_pair_frac={:.3f}",
                          result.ratio, p_s,
                          pairs[worst_dd_k].sat_i, pairs[worst_dd_k].sat_ref,
                          pairs[worst_dd_k].signal,
                          max_dd_frac, config_.nl_max_per_pair_frac);
                full_ok = false;
            }
        }
    }

    if (!full_ok) {
        if (!config_.enable_partial_ar) return result;

        // Partial AR: the full set failed its gates, so retry on the first
        // subset, in greedy backward elimination, that clears the same battery.
        // The survivors map back to DD pairs and are applied as SD
        // pseudo-observations as in the full-set path below, with fewer rows.
        PartialFix pf = selectFixableSubset_(y_cycles, Qb_cycles);
        if (!pf.success) {
            log->info("Partial AR: no fixable subset found ({} DD candidates); staying float", nb);
            // Diagnostic: conditioning at rejection.  Read with the accept-path
            // lines, it shows whether rejections correlate with a collapsed Qb.
            log->info("QBCOND path=reject nb={} nfix=0 R={:.3e} "
                      "pre_cond={:.4e} pre_sig_lo={:.4e} pre_sig_hi={:.4e} "
                      "post_cond=0 post_sig_lo=0 post_sig_hi=0 "
                      "cond_ratio=0 siglo_ratio=0 ratio=0",
                      nb, config_.hold_variance,
                      qb_pre.cond, qb_pre.sig_lo, qb_pre.sig_hi);
            return result;
        }

        const int m = static_cast<int>(pf.kept.size());
        Eigen::MatrixXd H = Eigen::MatrixXd::Zero(m, na);
        Eigen::VectorXd v = Eigen::VectorXd::Zero(m);
        for (int a = 0; a < m; ++a) {
            const int k = pf.kept[a];
            const double afix_m = pf.afix_cycles(a) * pair_lambda[k];
            if (pairs[k].state_idx_i   >= 0 && pairs[k].state_idx_i   < na) H(a, pairs[k].state_idx_i)   = +1.0;
            if (pairs[k].state_idx_ref >= 0 && pairs[k].state_idx_ref < na) H(a, pairs[k].state_idx_ref) = -1.0;
            v(a) = afix_m - y_dd(k);
            result.fixed_dd_rows.push_back({ pairs[k].state_idx_i, pairs[k].state_idx_ref });
            if (log->should_log(spdlog::level::debug)) {
                log->debug("  [PAR] DD {}-{} {}: float={:.3f} cyc fixed={} cyc diff={:+.4f} cyc (λ={:.4f} m)",
                           pairs[k].sat_i, pairs[k].sat_ref, pairs[k].signal,
                           y_cycles(k), static_cast<int>(std::round(pf.afix_cycles(a))),
                           y_cycles(k) - pf.afix_cycles(a), pair_lambda[k]);
            }
        }
        Eigen::MatrixXd R = Eigen::MatrixXd::Identity(m, m) * config_.hold_variance;
        KalmanFilter::josephPseudoUpdate(x, P, H, v, R,
                                         result.fixed_state, result.fixed_covariance);
        result.success   = true;
        result.num_fixed = m;
        result.ratio     = pf.ratio;
        result.p_succ    = pf.p_s;
        log->info("Partial AR succeeded (Kalman pseudo-obs, R={:.4f} m²): {}/{} ambiguities fixed, "
                  "ratio={:.2f}, P_s={:.5f}, max|frac|={:.3f} cyc",
                  config_.hold_variance, m, nb, pf.ratio, pf.p_s, pf.max_frac);
        {   // Diagnostic: Qb conditioning across the fix (partial-AR path)
            const QbCond qb_post =
                qbCondition(rebuildQbCycles(result.fixed_covariance, pairs, pair_lambda));
            log->info("QBCOND path=partial nb={} nfix={} R={:.3e} "
                      "pre_cond={:.4e} pre_sig_lo={:.4e} pre_sig_hi={:.4e} "
                      "post_cond={:.4e} post_sig_lo={:.4e} post_sig_hi={:.4e} "
                      "cond_ratio={:.4e} siglo_ratio={:.4e} ratio={:.2f}",
                      nb, m, config_.hold_variance,
                      qb_pre.cond, qb_pre.sig_lo, qb_pre.sig_hi,
                      qb_post.cond, qb_post.sig_lo, qb_post.sig_hi,
                      (qb_pre.cond > 0.0 ? qb_post.cond / qb_pre.cond : 0.0),
                      (qb_pre.sig_lo > 0.0 ? qb_post.sig_lo / qb_pre.sig_lo : 0.0),
                      pf.ratio);
        }
        return result;
    }

    // Convert the integer fix back to meters for the state-space Kalman
    // pseudo-observation update (state is in meters; afix_cycles came
    // from the cycle-domain MLAMBDA above).
    Eigen::VectorXd afix(nb);
    for (int k = 0; k < nb; ++k) {
        afix(k) = afix_cycles(k) * pair_lambda[k];
    }

    if (log->should_log(spdlog::level::debug)) {
        for (int k = 0; k < nb; ++k) {
            log->debug("  DD {}-{} {}: float={:.3f} cyc fixed={} cyc diff={:+.4f} cyc (λ={:.4f} m)",
                       pairs[k].sat_i, pairs[k].sat_ref, pairs[k].signal,
                       y_cycles(k), static_cast<int>(std::round(afix_cycles(k))),
                       y_cycles(k) - afix_cycles(k), pair_lambda[k]);
        }
    }

    // Fix succeeded: apply the integer fix as a Kalman pseudo-observation
    // update rather than by back-substitution.
    //
    // The back-substitution form
    //     x_fixed = x − Qab · Qb⁻¹ · (y_dd − afix)
    //     P_fixed = P  − Qab · Qb⁻¹ · Qab'
    // is a perfect-measurement (R = 0) update.  After it, the ambiguity
    // rows of P_fixed have near-zero variance, so the next epoch's LAMBDA
    // call sees a near-singular Qb in the integer search and returns
    // meaningless ratios that keep the filter in the upper-bound rejection
    // guard.  A Joseph-form update with R = hold_variance keeps the
    // covariance well-conditioned and lets later epochs either re-confirm
    // the fix (converging toward the integer) or detect a slip through the
    // residual.
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(nb, na);
    Eigen::VectorXd v = Eigen::VectorXd::Zero(nb);
    for (int k = 0; k < nb; ++k) {
        if (pairs[k].state_idx_i   >= 0 && pairs[k].state_idx_i   < na) H(k, pairs[k].state_idx_i)   = +1.0;
        if (pairs[k].state_idx_ref >= 0 && pairs[k].state_idx_ref < na) H(k, pairs[k].state_idx_ref) = -1.0;
        v(k) = afix(k) - y_dd(k);
        result.fixed_dd_rows.push_back({ pairs[k].state_idx_i, pairs[k].state_idx_ref });
    }

    Eigen::MatrixXd R   = Eigen::MatrixXd::Identity(nb, nb) * config_.hold_variance;
    KalmanFilter::josephPseudoUpdate(x, P, H, v, R,
                                     result.fixed_state, result.fixed_covariance);

    result.success = true;
    result.num_fixed = nb;
    result.p_succ  = p_s;

    log->info("AR succeeded (Kalman pseudo-obs, R={:.4f} m²): {} ambiguities fixed, "
              "ratio={:.2f}, P_s={:.5f}, max|frac|={:.3f} cyc",
              config_.hold_variance, nb, result.ratio, p_s, max_dd_frac);

    {   // Diagnostic: Qb conditioning across the fix (full-set path)
        const QbCond qb_post =
            qbCondition(rebuildQbCycles(result.fixed_covariance, pairs, pair_lambda));
        log->info("QBCOND path=full nb={} nfix={} R={:.3e} "
                  "pre_cond={:.4e} pre_sig_lo={:.4e} pre_sig_hi={:.4e} "
                  "post_cond={:.4e} post_sig_lo={:.4e} post_sig_hi={:.4e} "
                  "cond_ratio={:.4e} siglo_ratio={:.4e} ratio={:.2f}",
                  nb, nb, config_.hold_variance,
                  qb_pre.cond, qb_pre.sig_lo, qb_pre.sig_hi,
                  qb_post.cond, qb_post.sig_lo, qb_post.sig_hi,
                  (qb_pre.cond > 0.0 ? qb_post.cond / qb_pre.cond : 0.0),
                  (qb_pre.sig_lo > 0.0 ? qb_post.sig_lo / qb_pre.sig_lo : 0.0),
                  result.ratio);
    }

    return result;
}

// ===========================================================================
// Resolve (baseline / DD path)
//
// The state vector already holds DD ambiguity floats keyed
// "DD|cons|sat_i|rov_code|pivot".  The MLAMBDA core expects integer-
// valued targets, so meter-valued floats are converted to cycles by
// dividing by the per-pair carrier wavelength before the search, and
// the integer fix is multiplied back to meters for the Kalman
// pseudo-observation update.  No SD subtraction is applied: the state is
// already DD.
// ===========================================================================

AmbiguityResolution AmbiguityResolver::resolveDd(
    const StateManager& state_manager,
    const std::vector<PppObservation>& observations,
    const std::set<std::string>& exclude_keys) {

    auto log = log_manager_.getLogger("ambiguity_resolver");
    AmbiguityResolution result;

    if (config_.ar_mode == 0) {
        log->debug("AR (DD) disabled (ar_mode=0)");
        return result;
    }

    // Convergence gates, as on the SD path (rationale in resolve()).
    ++epoch_count_;
    if (epoch_count_ <= config_.min_epochs) {
        log->debug("AR (DD) skipped: epoch {}/{} (min_epochs convergence guard)",
                   epoch_count_, config_.min_epochs);
        return result;
    }

    {
        const Eigen::MatrixXd P_chk = state_manager.getCovariance();
        if (P_chk.rows() >= 3) {
            const double sigma_3d = std::sqrt(
                std::max(P_chk(0, 0), 0.0) + std::max(P_chk(1, 1), 0.0) + std::max(P_chk(2, 2), 0.0));
            if (sigma_3d > config_.max_position_sigma_m) {
                log->debug("AR (DD) skipped: 3D position σ={:.4f} m > {:.4f} m (sigma gate)",
                           sigma_3d, config_.max_position_sigma_m);
                return result;
            }
        }
    }

    // sat -> elevation lookup for the elevation mask.
    std::map<std::string, double> sat_elev;
    for (const auto& obs : observations) {
        sat_elev[obs.satellite] = obs.elevation;
    }

    // Per-DD-pair info captured during key parsing.  Stored in a local
    // struct rather than reusing DdPair because DD-mode pairs only need
    // a single state index (the DD itself) plus the per-pair wavelength.
    struct DdEntry {
        int state_idx;        ///< Index of the DD ambiguity float in the full state vector.
        std::string sat_i;    ///< Non-pivot satellite (for diagnostics).
        std::string sat_p;    ///< Pivot satellite (for diagnostics).
        std::string rov_code; ///< Rover RINEX code (drives wavelength lookup).
        double      lambda;   ///< Carrier wavelength of @c rov_code on this satellite (m).
    };
    std::vector<DdEntry> entries;

    const auto& amb_map = state_manager.getAmbiguities();
    const Eigen::VectorXd x_full = state_manager.getStateVector();

    int n_skipped_excluded  = 0;  // non-integer-capable per MeasurementModel
    int n_skipped_elevation = 0;
    int n_skipped_unknown   = 0;
    int n_skipped_no_obs    = 0;

    for (const auto& [key, idx] : amb_map) {
        if (key.compare(0, 3, "DD|") != 0) continue;

        // Parse "DD|<cons>|<sat_i>|<rov_code>|<pivot>" by walking '|'.
        // Skip any malformed key: the writer guarantees this format, so a
        // mismatch most likely means stale state from another mode.
        const auto p1 = key.find('|', 0);              // after "DD"
        const auto p2 = key.find('|', p1 + 1);
        const auto p3 = key.find('|', p2 + 1);
        const auto p4 = key.find('|', p3 + 1);
        if (p1 == std::string::npos || p2 == std::string::npos
         || p3 == std::string::npos || p4 == std::string::npos) {
            ++n_skipped_unknown;
            continue;
        }
        const std::string cons     = key.substr(p1 + 1, p2 - p1 - 1);
        const std::string sat_i    = key.substr(p2 + 1, p3 - p2 - 1);
        const std::string rov_code = key.substr(p3 + 1, p4 - p3 - 1);
        const std::string pivot    = key.substr(p4 + 1);

        if (exclude_keys.count(key)) { ++n_skipped_excluded; continue; }

        // Per-constellation AR filter (mirrors the SD path).
        if (!config_.ar_active_systems.empty()
            && std::find(config_.ar_active_systems.begin(),
                          config_.ar_active_systems.end(),
                          cons) == config_.ar_active_systems.end()) {
            continue;
        }

        auto e_it = sat_elev.find(sat_i);
        if (e_it == sat_elev.end()) { ++n_skipped_no_obs; continue; }
        if (e_it->second < config_.elevation_mask_ar) {
            ++n_skipped_elevation;
            continue;
        }

        // The key's constellation field comes from ddConstellationName: a name, or a
        // one-letter field only for a letter outside the six constellations, which
        // systemFromName also reads as Unknown.
        const System sys = systemFromName(cons);
        if (sys == System::Unknown) { ++n_skipped_unknown; continue; }

        const double lam = ppp_utils_.getWavelength(sys, rov_code, sat_i);
        if (!(std::isfinite(lam) && lam > 0.0)) { ++n_skipped_unknown; continue; }

        const int sidx = static_cast<int>(idx);
        if (sidx < 0 || sidx >= x_full.size()) { ++n_skipped_unknown; continue; }

        // A DD ambiguity that's still at exactly its initial seed has
        // had no measurement update applied yet; including it would
        // distort the search and the ratio test.
        if (x_full(sidx) == 0.0) { ++n_skipped_unknown; continue; }

        entries.push_back({ sidx, sat_i, pivot, rov_code, lam });
    }

    result.num_candidates = static_cast<int>(entries.size());

    log->debug("AR (DD) candidate set: {} eligible, skipped: non_integer_capable={}, "
               "elev<mask={}, no_obs={}, malformed/unknown={}",
               entries.size(), n_skipped_excluded, n_skipped_elevation,
               n_skipped_no_obs, n_skipped_unknown);

    if (entries.size() < 2) {
        log->debug("AR (DD): need at least 2 candidates, have {}", entries.size());
        return result;
    }

    const Eigen::MatrixXd P_full = state_manager.getCovariance();
    const int nb = static_cast<int>(entries.size());
    const int na = static_cast<int>(x_full.size());

    // Float vector and covariance in meters (the state's native units).
    Eigen::VectorXd y_meters(nb);
    Eigen::MatrixXd Qb_meters(nb, nb);
    for (int i = 0; i < nb; ++i) {
        y_meters(i) = x_full(entries[i].state_idx);
        for (int j = 0; j < nb; ++j) {
            Qb_meters(i, j) = P_full(entries[i].state_idx, entries[j].state_idx);
        }
    }
    math::symmetrize(Qb_meters);

    // Convert to cycles for MLAMBDA.  diag(D) = 1/lambda is the
    // meters→cycles transform, applied symmetrically to the covariance.
    Eigen::VectorXd y_cycles(nb);
    Eigen::MatrixXd Qb_cycles(nb, nb);
    for (int i = 0; i < nb; ++i) {
        y_cycles(i) = y_meters(i) / entries[i].lambda;
        for (int j = 0; j < nb; ++j) {
            Qb_cycles(i, j) = Qb_meters(i, j)
                            / (entries[i].lambda * entries[j].lambda);
        }
    }

    Eigen::VectorXd afix_cycles;
    Eigen::VectorXd s;
    Eigen::VectorXd d_lambda;
    if (!mlambda(y_cycles, Qb_cycles, afix_cycles, s, &d_lambda)) {
        log->debug("MLAMBDA (DD) failed (covariance not positive definite or search failed)");
        return result;
    }

    if (s(0) <= 0.0 || s(1) <= 0.0) {
        log->debug("MLAMBDA (DD): invalid squared distances s1={:.6f} s2={:.6f}", s(0), s(1));
        return result;
    }

    result.ratio = s(1) / s(0);
    log->info("MLAMBDA (DD): {} ambs, ratio={:.2f} (threshold={:.1f}), s1={:.4f} s2={:.4f}",
              nb, result.ratio, config_.ratio_threshold, s(0), s(1));

    // Full-set acceptance battery (see resolve() for the rationale of the
    // hoisted p_s / max_dd_frac and the partial-AR fallback).
    double p_s         = 0.0;
    double max_dd_frac = 0.0;
    int    worst_dd_k  = -1;
    bool   full_ok     = true;

    if (result.ratio < config_.ratio_threshold) {
        log->info("AR (DD) ratio test failed: {:.2f} < {:.1f}",
                  result.ratio, config_.ratio_threshold);
        full_ok = false;
    } else if (result.ratio > config_.ratio_upper_bound) {
        log->warn("AR (DD) rejecting fix: ratio={:.3e} > upper bound {:.1e} "
                  "(degenerate covariance — staying float).",
                  result.ratio, config_.ratio_upper_bound);
        full_ok = false;
    } else {
        // FFR gate.
        p_s = computeBootstrapSuccessRate(d_lambda);
        if (p_s < config_.min_success_rate) {
            log->info("AR (DD) rejecting fix despite passing ratio ({:.2f}): "
                      "bootstrap P_s={:.5f} < min_success_rate={:.4f}",
                      result.ratio, p_s, config_.min_success_rate);
            full_ok = false;
        } else {
            // Per-DD residual cap.
            for (int k = 0; k < nb; ++k) {
                const double per_dd = std::abs(y_cycles(k) - afix_cycles(k));
                if (per_dd > max_dd_frac) {
                    max_dd_frac = per_dd;
                    worst_dd_k  = k;
                }
            }
            if (max_dd_frac > config_.nl_max_per_pair_frac) {
                log->info("AR (DD) rejecting fix despite passing ratio ({:.2f}) and P_s={:.5f}: "
                          "DD {}-{} {} has |frac|={:.3f} cyc > nl_max_per_pair_frac={:.3f}",
                          result.ratio, p_s,
                          entries[worst_dd_k].sat_i, entries[worst_dd_k].sat_p,
                          entries[worst_dd_k].rov_code,
                          max_dd_frac, config_.nl_max_per_pair_frac);
                full_ok = false;
            }
        }
    }

    if (!full_ok) {
        if (!config_.enable_partial_ar) return result;

        // Partial AR: retry on the first subset, in greedy backward elimination,
        // that clears the battery.  Baseline DD rows are single-column because
        // the state is the DD ambiguity.
        PartialFix pf = selectFixableSubset_(y_cycles, Qb_cycles);
        if (!pf.success) {
            log->info("Partial AR (DD): no fixable subset found ({} DD candidates); staying float", nb);
            return result;
        }

        const int m = static_cast<int>(pf.kept.size());
        Eigen::MatrixXd H = Eigen::MatrixXd::Zero(m, na);
        Eigen::VectorXd v = Eigen::VectorXd::Zero(m);
        for (int a = 0; a < m; ++a) {
            const int k = pf.kept[a];
            const double afix_m = pf.afix_cycles(a) * entries[k].lambda;
            if (entries[k].state_idx >= 0 && entries[k].state_idx < na)
                H(a, entries[k].state_idx) = +1.0;
            v(a) = afix_m - x_full(entries[k].state_idx);
            if (log->should_log(spdlog::level::debug)) {
                log->debug("  [PAR] DD {}-{} {}: float={:.4f} m fixed={:.4f} m diff={:.4f} m (lambda={:.4f} m)",
                           entries[k].sat_i, entries[k].sat_p, entries[k].rov_code,
                           x_full(entries[k].state_idx), afix_m, v(a), entries[k].lambda);
            }
        }
        Eigen::MatrixXd R = Eigen::MatrixXd::Identity(m, m) * config_.hold_variance;
        KalmanFilter::josephPseudoUpdate(x_full, P_full, H, v, R,
                                         result.fixed_state, result.fixed_covariance);
        result.success   = true;
        result.num_fixed = m;
        result.ratio     = pf.ratio;
        result.p_succ    = pf.p_s;
        log->info("Partial AR (DD) succeeded (Kalman pseudo-obs, R={:.4f} m²): {}/{} ambiguities fixed, "
                  "ratio={:.2f}, P_s={:.5f}, max|frac|={:.3f} cyc",
                  config_.hold_variance, m, nb, pf.ratio, pf.p_s, pf.max_frac);
        return result;
    }

    // Convert the integer fix back to meters for the constraint.
    Eigen::VectorXd afix_meters(nb);
    for (int i = 0; i < nb; ++i) {
        afix_meters(i) = afix_cycles(i) * entries[i].lambda;
    }

    // Apply the integer fix as a Kalman pseudo-observation update
    // rather than by back-substitution: the R = 0 back-substitution form
    // makes the next epoch's LAMBDA degenerate (rationale in the matching
    // comment blocks in resolve() and resolveWlConstrained()).
    //
    // Baseline DD: each row is a single-column constraint, since the state
    // itself is the DD ambiguity and no SD subtraction applies.
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(nb, na);
    Eigen::VectorXd v = Eigen::VectorXd::Zero(nb);
    for (int k = 0; k < nb; ++k) {
        if (entries[k].state_idx >= 0 && entries[k].state_idx < na)
            H(k, entries[k].state_idx) = +1.0;
        v(k) = afix_meters(k) - x_full(entries[k].state_idx);
    }

    Eigen::MatrixXd R   = Eigen::MatrixXd::Identity(nb, nb) * config_.hold_variance;
    KalmanFilter::josephPseudoUpdate(x_full, P_full, H, v, R,
                                     result.fixed_state, result.fixed_covariance);

    result.success   = true;
    result.num_fixed = nb;
    result.p_succ    = p_s;

    log->info("AR (DD) succeeded (Kalman pseudo-obs, R={:.4f} m²): {} ambiguities fixed, "
              "ratio={:.2f}, P_s={:.5f}, max|frac|={:.3f} cyc",
              config_.hold_variance, nb, result.ratio, p_s, max_dd_frac);

    if (log->should_log(spdlog::level::debug)) {
        for (int k = 0; k < nb; ++k) {
            log->debug("  DD {}-{} {}: float={:.4f} m fixed={:.4f} m diff={:.4f} m (lambda={:.4f} m)",
                       entries[k].sat_i, entries[k].sat_p, entries[k].rov_code,
                       y_meters(k), afix_meters(k), -v(k), entries[k].lambda);
        }
    }

    return result;
}

// ===========================================================================
// Float widelane and the N_1 search covariance floor
// ===========================================================================

AmbiguityResolver::FloatWidelane AmbiguityResolver::floatWidelane_(
    const DdPair& p1, const DdPair& p2, double lam1, double lam2,
    const Eigen::VectorXd& x, const Eigen::MatrixXd& P) {

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const Eigen::Index n = x.size();
    const int idx[4] = { p1.state_idx_i, p1.state_idx_ref, p2.state_idx_i, p2.state_idx_ref };
    for (const int i : idx) {
        if (i < 0 || i >= n || i >= P.rows()) return { nan, nan };
    }
    // w = g · (a1_i, a1_ref, a2_i, a2_ref) with g = (1/λ1, −1/λ1, −1/λ2, +1/λ2).
    const double g[4] = { 1.0 / lam1, -1.0 / lam1, -1.0 / lam2, 1.0 / lam2 };
    double w = 0.0, var = 0.0;
    for (int a = 0; a < 4; ++a) {
        w += g[a] * x(idx[a]);
        for (int b = 0; b < 4; ++b) var += g[a] * g[b] * P(idx[a], idx[b]);
    }
    if (!(var >= 0.0)) return { nan, nan };
    return { w, std::sqrt(var) };
}

void AmbiguityResolver::addSharedReferenceFloor_(Eigen::MatrixXd& Q,
                                                 const std::vector<std::string>& ref_of,
                                                 double floor_cyc) {
    const double half = 0.5 * floor_cyc * floor_cyc;
    const Eigen::Index n = Q.rows();
    for (Eigen::Index k = 0; k < n; ++k) {
        Q(k, k) += half;                              // the I term
        for (Eigen::Index l = 0; l < n; ++l) {
            if (ref_of[k] == ref_of[l]) Q(k, l) += half;   // the M term (k = l included)
        }
    }
}

// ===========================================================================
// WL-constrained NL resolution (two-step approach)
// ===========================================================================

AmbiguityResolver::NlRowCoefficients AmbiguityResolver::nlRowCoefficients(
    double f1, double f2, double lam1, double lam2, bool iono_free) {

    // Both rows estimate the same integer N_1 once the widelane WL = N_1 − N_2 is
    // known; they differ in what they are sensitive to.  A slant-iono error moves
    // the metre-domain ambiguities (λ1·N_1, λ2·N_2) along α = (1, (f1/f2)²).
    //
    //   Narrowlane (legacy, default):  a_NL = (f1, f2)/(f1+f2)
    //     y = (f1·N_1 + f2·N_2)/(f1+f2) = N_1 − [f2/(f1+f2)]·WL
    //     Picks up 0.959 cycles per TECU of slant-iono error, so the default
    //     nl_max_per_pair_frac = 0.15 cycles is an implicit 0.156 TECU demand.
    //
    //   Iono-free (nl_iono_free_row):  c_IF = (f1², −f2²)/(f1²−f2²)
    //     B_IF = c_IF·(λ1·N_1, λ2·N_2) = λ_NL·(N_1 + [f2/(f1−f2)]·WL),
    //     since c_IF1·λ1 + c_IF2·λ2 = c(f1−f2)/(f1²−f2²) = c/(f1+f2) = λ_NL.
    //     c_IF·α = 0 exactly, so the row does not see slant ionosphere at all.
    //
    // The cost is the factor (f1+f2)/(f1−f2) = 8.06 for GPS L1/L2, which scales
    // both the row norm (about 65× in variance) and the widelane sensitivity
    // (3.53 cycles of N_1 per cycle of WL error, against 0.438).  The iono-free
    // row trades an ionospheric bias for amplified widelane error and noise.
    NlRowCoefficients c{};
    if (iono_free) {
        // Rows in [1/m] so T·(DD metres) lands in NL cycles:
        //   t = c_IF / λ_NL  with λ_NL = c/(f1+f2)  ⇒  t_1 = f1²/((f1−f2)·c)
        const double f_dif   = f1 - f2;
        const double c_light = Constants::SPEED_OF_LIGHT;
        c.t_1   =  f1 * f1 / (f_dif * c_light);
        c.t_2   = -(f2 * f2) / (f_dif * c_light);
        c.shift = -f2 / f_dif;
        c.bt_2  = -f1 / f_dif;
    } else {
        // Legacy narrowlane row.  The expressions are kept verbatim from the
        // original in-line form so the off path stays bit-identical, not merely
        // algebraically equal (standing invariant #6).
        const double f_sum = f1 + f2;
        c.t_1   =  f1 / (lam1 * f_sum);
        c.t_2   =  f2 / (lam2 * f_sum);
        c.shift =  f2 / (f1 + f2);
        c.bt_2  = -f1 / f_sum;
    }
    return c;
}

// ===========================================================================
// Wide-lane decision by the code and the ionosphere-free phase
// ===========================================================================

WlBranchDecision decideWlBranch(double w, double sigma_w, double r0, double r1,
                                double sigma_n, double gap, double wl_max_frac,
                                const WlCodeForm& form) {
    WlBranchDecision out;
    if (!(std::isfinite(w) && std::isfinite(sigma_w))) {
        out.reason = WlBranchReason::NotFinite;
        return out;
    }
    const double d = w - std::round(w);
    out.cap_admits  = std::abs(d) + 3.0 * sigma_w <= wl_max_frac;
    if (form.by_rounding) {
        out.p_wrong     = wlRoundingFailureProbability(w, sigma_w);
        out.code_admits = wlCodeAdmitsByRounding(w, sigma_w, form.rounding_alpha);
    } else {
        out.code_admits = form.by_sigma ? wlCodeAdmitsBySigma(w, sigma_w, form.scale, form.alpha)
                                        : out.cap_admits;
    }

    // Three integers within reach: the code cannot tell the neighbours apart.
    if (1.0 + std::abs(d) <= 3.0 * sigma_w) {
        out.reason = WlBranchReason::Reach;
        return out;
    }

    // Decisive means the phase sits within half a gap of an integer N_1 with the
    // three-sigma margin.  Both at once cannot happen for consistent fractions; for
    // inconsistent inputs the phase is read as decisive for neither.
    const double half_gap = 0.5 * gap;
    const bool dec0 = std::abs(r0) + 3.0 * sigma_n <= half_gap;
    const bool dec1 = std::abs(r1) + 3.0 * sigma_n <= half_gap;
    if (dec0 != dec1) out.phase = dec1 ? WlBranchChoice::W1 : WlBranchChoice::W0;

    if (out.code_admits) {
        // The code admits W0, so the neighbour is no candidate.  A phase that is
        // decisive for the neighbour contradicts the code: neither integer is taken.
        if (out.phase == WlBranchChoice::W1) {
            out.reason = WlBranchReason::Contradiction;
        } else {
            out.integer = WlBranchChoice::W0;
            out.reason  = WlBranchReason::Code;
        }
        return out;
    }

    // The code does not admit.  The neighbour is a candidate when the code cannot
    // exclude it.
    out.w1_candidate = 1.0 - std::abs(d) <= 3.0 * sigma_w;
    if (out.phase == WlBranchChoice::W0) {
        out.integer = WlBranchChoice::W0;
        out.reason  = WlBranchReason::PhaseW0;
    } else if (out.phase == WlBranchChoice::W1 && out.w1_candidate) {
        out.integer = WlBranchChoice::W1;
        out.reason  = WlBranchReason::PhaseW1;
    } else {
        out.reason = WlBranchReason::Undecided;
    }
    return out;
}

WlBranchPersistStep stepWlBranchPersistence(const std::optional<WlBranchRun>& entry,
                                            bool decisive, long integer,
                                            double tow, double persist_s) {
    WlBranchPersistStep out;
    if (!decisive) return out;     // erased: not decisive for either integer

    const double since_last = entry ? tow - entry->last_tow : 0.0;
    const bool continues = entry && entry->integer == integer && since_last >= 0.0
                        && since_last <= std::max(persist_s, 1.0);
    out.keep = true;
    out.run.integer   = integer;
    out.run.began_tow = continues ? entry->began_tow : tow;
    out.run.last_tow  = tow;
    out.persisted_s   = tow - out.run.began_tow;
    out.ripe          = out.persisted_s >= persist_s;
    return out;
}

const char* wlBranchReasonWord(WlBranchReason reason) {
    switch (reason) {
        case WlBranchReason::NotFinite:     return "nonfinite";
        case WlBranchReason::Reach:         return "reach";
        case WlBranchReason::Code:          return "code";
        case WlBranchReason::Contradiction: return "contradiction";
        case WlBranchReason::PhaseW0:       return "phase_w0";
        case WlBranchReason::PhaseW1:       return "phase_w1";
        case WlBranchReason::Undecided:     return "undecided";
        case WlBranchReason::Waiting:       return "waiting";
    }
    return "unknown";
}

namespace {
/// The word of a choice for the @c WLBRANCH line.
const char* wlBranchChoiceWord(WlBranchChoice c) {
    switch (c) {
        case WlBranchChoice::W0:   return "w0";
        case WlBranchChoice::W1:   return "w1";
        case WlBranchChoice::None: break;
    }
    return "none";
}

/// The settle test's words for the @c WLROUND line; none with wl_rounding_settle_test off.
std::string settleWords(bool armed, const WlSettleTest& t) {
    return armed ? fmt::format(" settle={:.2f} settle_n={} settled={}", t.max_stat, t.measured, t.refuse ? 0 : 1)
                 : std::string{};
}
} // namespace

bool AmbiguityResolver::decideWlBranchOfPair_(
    const DdPair& p_hi, const DdPair& p_lo, double lam1, double lam2, double f1, double f2,
    const FloatWidelane& fw, const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
    double tow, WlBranchEpoch& epoch, int& dd_wl) {

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const long   w0  = std::isfinite(fw.w) ? std::lround(fw.w) : 0L;
    const long   w1  = w0 + ((fw.w - std::round(fw.w)) >= 0.0 ? 1L : -1L);

    // The N_1 float of the iono-free row for each candidate integer.  The row is
    // always the iono-free one here: it does not see the slant ionosphere, so the
    // phase it reports is the one the code bias states leave undetermined.
    double r0 = nan, r1 = nan, sigma_n = nan, gap = 0.0;
    if (f1 > f2 && std::isfinite(fw.w)) {
        const NlRowCoefficients row = nlRowCoefficients(f1, f2, lam1, lam2, true);
        const int idx[4] = { p_hi.state_idx_i, p_hi.state_idx_ref,
                             p_lo.state_idx_i, p_lo.state_idx_ref };
        const double g[4] = { row.t_1, -row.t_1, row.t_2, -row.t_2 };
        double base = 0.0, var = 0.0;
        for (int a = 0; a < 4; ++a) {
            base += g[a] * x(idx[a]);
            for (int b = 0; b < 4; ++b) var += g[a] * g[b] * P(idx[a], idx[b]);
        }
        const double n0 = base + row.shift * static_cast<double>(w0);
        const double n1 = base + row.shift * static_cast<double>(w1);
        r0 = n0 - std::round(n0);
        r1 = n1 - std::round(n1);
        const double floor_cyc = config_.nl_sigma_floor_cyc;
        if (var >= 0.0) sigma_n = std::sqrt(var + floor_cyc * floor_cyc);
        gap = std::abs(row.shift - std::round(row.shift));
    }

    WlCodeForm form{ config_.wl_admit_sigma_test, config_.wl_sigma_scale, config_.gate_alpha };
    WlSignalPairRule* const rule = wlSignalPairRule_(p_hi.sat_i, p_hi.signal, p_lo.signal, f1, f2);
    form.by_rounding    = config_.wl_admit_rounding_test && (!rule || rule->by_rounding);
    form.rounding_alpha = config_.wl_rounding_alpha;
    WlBranchDecision dec = decideWlBranch(fw.w, fw.sigma, r0, r1, sigma_n, gap,
                                          config_.wl_max_frac, form);
    if (form.by_sigma && !form.by_rounding && std::isfinite(fw.w) && std::isfinite(fw.sigma))
        countWlForm_(dec.code_admits, dec.cap_admits);

    // The phase's integer must have been decisive for the persistence time before a
    // decision by the phase, or a contradiction, takes effect.
    const std::string run_key = p_hi.sat_i + "|" + p_hi.sat_ref + "|" + p_hi.signal + "|"
                              + p_lo.signal;

    // The rounding form: the code's own verdict must have held for the persistence time
    // with one integer before the code admits alone (row Code).
    RoundingVerdict rounding;
    if (form.by_rounding && std::isfinite(fw.w) && std::isfinite(fw.sigma)) {
        rounding = roundingVerdict_(p_hi, p_lo, fw, dec.cap_admits, tow);
        if (dec.reason == WlBranchReason::Code) {
            if (rounding.ripe) {
                ++wl_rounding_counters_.admitted;
                if (!dec.cap_admits) ++wl_rounding_counters_.admitted_cap_refuses;
            } else if (rounding.settle.refuse) {
                // The code does not admit an unsettled float, so W0 is the phase's to decide, as where the odds refuse.
                // A persisted contradiction between the odds and the phase stays an event either way.
                const bool by_phase = dec.phase == WlBranchChoice::W0;
                dec.integer = by_phase ? WlBranchChoice::W0 : WlBranchChoice::None;
                dec.reason  = by_phase ? WlBranchReason::PhaseW0 : WlBranchReason::Undecided;
            } else {
                dec.integer = WlBranchChoice::None;
                dec.reason  = WlBranchReason::Waiting;
                ++wl_rounding_counters_.waiting;
            }
        }
    }
    if (rule && dec.reason == WlBranchReason::Code) ++rule->admitted;
    std::optional<WlBranchRun> run;
    if (const auto it = wl_branch_runs_.find(run_key); it != wl_branch_runs_.end())
        run = it->second;
    const bool decisive_phase = dec.phase != WlBranchChoice::None;
    const long phase_integer  = dec.phase == WlBranchChoice::W1 ? w1 : w0;
    WlBranchPersistStep step = stepWlBranchPersistence(
        run, decisive_phase, phase_integer, tow, config_.wl_branch_persist_s);

    bool contradiction_event = false;
    if (dec.reason == WlBranchReason::PhaseW0 || dec.reason == WlBranchReason::PhaseW1) {
        if (step.ripe) {
            ++wl_branch_counters_.by_phase;
        } else {
            dec.integer = WlBranchChoice::None;
            dec.reason  = WlBranchReason::Waiting;
            ++wl_branch_counters_.waiting;
        }
    } else if (dec.reason == WlBranchReason::Contradiction && step.ripe) {
        contradiction_event = true;
        ++wl_branch_counters_.contradictions;
        epoch.contradicted.emplace_back(p_hi.sat_i, p_hi.sat_ref);
    }
    const double persisted_s = step.persisted_s;
    if (contradiction_event) {      // the event does not repeat every epoch
        step.run.began_tow = tow;
        step.persisted_s   = 0.0;
    }
    if (step.keep) wl_branch_runs_[run_key] = step.run;
    else           wl_branch_runs_.erase(run_key);

    ++wl_branch_counters_.evaluated;
    if (dec.reason == WlBranchReason::Reach) ++wl_branch_counters_.refused_reach;
    if (dec.code_admits) epoch.code_admitted.emplace_back(p_hi.sat_i, p_hi.sat_ref);

    log_manager_.getLogger("ambiguity_resolver")->info(
        "WLBRANCH tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} w={:.4f} sigma_w={:.4f} "
        "w0={} w1={} r0={:.4f} r1={:.4f} sigma_n={:.4f} gap={:.4f} code={} cand1={} phase={} "
        "persist={:.1f} decision={} reason={}",
        tow, p_hi.sat_i, p_hi.sat_ref, p_hi.signal, p_lo.signal, fw.w, fw.sigma, w0, w1,
        r0, r1, sigma_n, gap, dec.code_admits ? "admit" : "refuse", dec.w1_candidate ? 1 : 0,
        wlBranchChoiceWord(dec.phase), persisted_s, wlBranchChoiceWord(dec.integer),
        wlBranchReasonWord(dec.reason));

    if (form.by_rounding)
        log_manager_.getLogger("ambiguity_resolver")->info(
            "WLROUND tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} w={:.4f} sigma_w={:.4f} "
            "p_wrong={:.3e} alpha={:.1e} code={} cap={} run={:.1f} ripe={}{} decision={} reason={}",
            tow, p_hi.sat_i, p_hi.sat_ref, p_hi.signal, p_lo.signal, fw.w, fw.sigma, dec.p_wrong,
            form.rounding_alpha, dec.code_admits ? "admit" : "refuse", dec.cap_admits ? "admit" : "refuse",
            rounding.run_s, rounding.ripe ? 1 : 0, settleWords(config_.wl_rounding_settle_test, rounding.settle),
            wlBranchChoiceWord(dec.integer), wlBranchReasonWord(dec.reason));

    if (dec.integer == WlBranchChoice::None) return false;
    dd_wl = static_cast<int>(dec.integer == WlBranchChoice::W1 ? w1 : w0);
    return true;
}

AmbiguityResolver::RoundingVerdict AmbiguityResolver::roundingVerdict_(const DdPair& p_hi, const DdPair& p_lo,
                                                                       const FloatWidelane& fw, bool cap, double tow) {
    const std::string run_key = p_hi.sat_i + "|" + p_hi.sat_ref + "|" + p_hi.signal + "|" + p_lo.signal;
    WlRoundingCounters& c = wl_rounding_counters_;
    RoundingVerdict out;
    out.p_wrong = wlRoundingFailureProbability(fw.w, fw.sigma);
    out.odds    = wlCodeAdmitsByRounding(fw.w, fw.sigma, config_.wl_rounding_alpha);
    if (config_.wl_rounding_settle_test) {
        out.settle = wideLaneSettled_(run_key, p_hi, p_lo, fw, tow);
        if (out.settle.refuse && out.odds) ++c.settle_refused_odds;
    }
    out.passes = out.odds && !out.settle.refuse;
    ++c.tested;
    if (out.passes) ++c.passed;
    if (!out.passes && cap) ++c.refused_cap_admits;

    std::optional<WlBranchRun> run;
    if (const auto it = wl_code_runs_.find(run_key); it != wl_code_runs_.end()) run = it->second;
    const WlBranchPersistStep step = stepWlBranchPersistence(run, out.passes, std::lround(fw.w), tow,
                                                             config_.wl_branch_persist_s);
    if (step.keep) wl_code_runs_[run_key] = step.run;
    else           wl_code_runs_.erase(run_key);
    out.run_s = step.persisted_s;
    out.ripe  = out.passes && step.ripe;
    return out;
}

WlSettleTest AmbiguityResolver::wideLaneSettled_(const std::string& run_key, const DdPair& p_hi, const DdPair& p_lo,
                                                 const FloatWidelane& fw, double tow) {
    if (!(fw.sigma > kPairNewArcSigmaCyc)) {   // held: what it reads after a release is a new history
        wl_settle_runs_.erase(run_key);
        return {};
    }
    const auto generation = [this](const std::string& sat, const std::string& signal) {
        const auto it = arcs_.find(sat + "|" + signal);
        return it != arcs_.end() ? it->second.generation : uint64_t{ 0 };
    };
    const std::array<uint64_t, 4> now{ generation(p_hi.sat_i, p_hi.signal), generation(p_hi.sat_ref, p_hi.signal),
                                       generation(p_lo.sat_i, p_lo.signal), generation(p_lo.sat_ref, p_lo.signal) };
    WlSettleRun& run = wl_settle_runs_[run_key];
    const double gap = tow - run.last_tow;
    if (run.generations != now || gap < 0.0 || gap > kWlSettleMaxGapS) run.floats.clear();
    run.generations = now;
    run.last_tow    = tow;

    const WlFloatSample sample{ fw.w, fw.sigma * fw.sigma };
    const WlSettleTest  test = testWideLaneSettled(run.floats, sample, kPairConditionAlpha);
    run.floats.push_back(sample);
    while (run.floats.size() > static_cast<std::size_t>(kPairSettleWindowCalls)) run.floats.pop_front();

    WlRoundingCounters& c = wl_rounding_counters_;
    ++(test.measured > 0 ? c.settle_tested : c.settle_unmeasured);
    if (test.refuse) ++c.settle_refused;
    return test;
}

WlSignalPairRule* AmbiguityResolver::wlSignalPairRule_(const std::string& sat, const std::string& sig_hi,
                                                       const std::string& sig_lo, double f1, double f2) {
    if (!config_.wl_admit_rounding_test || config_.wl_rounding_scope == WlRoundingScope::All) return nullptr;
    WlSignalPairRule& rule = wl_signal_pairs_[fmt::format("{} {}/{}", letterOfSat(sat), sig_hi, sig_lo)];
    rule.half_gap    = wlPhaseHalfGap(f1, f2);
    rule.by_rounding = wlPhaseDecidable(f1, f2, config_.nl_sigma_floor_cyc);
    ++rule.tested;
    return &rule;
}

std::string AmbiguityResolver::wlRoundingRunEndLine() const {
    const WlRoundingCounters& c = wl_rounding_counters_;
    std::string pairs;
    for (const auto& [name, rule] : wl_signal_pairs_)
        pairs += fmt::format("{}{} half gap {:.3f}, {}, {} of {} pair-epochs admitted by the code",
                             pairs.empty() ? "; by signal pair (wl_rounding_scope phase_decidable): " : "; ", name,
                             rule.half_gap,
                             rule.by_rounding ? "rounding test" : config_.wl_admit_sigma_test ? "sigma rule" : "fixed rule",
                             rule.admitted, rule.tested);
    std::string settle;
    if (config_.wl_rounding_settle_test)
        settle = fmt::format("; settle test (wl_rounding_settle_test): {} pair-epochs tested, {} refused, {} of them "
                             "passed by the odds, {} without an earlier epoch to compare with",
                             c.settle_tested, c.settle_refused, c.settle_refused_odds, c.settle_unmeasured);
    return fmt::format("Wide-lane admission by the rounding failure probability (level {:.1e}, "
                       "held {:.0f} s): {} pair-epochs tested, {} passed, {} waiting for the run to hold, {} admitted "
                       "({} of them refused by the fixed rule), {} refused that the fixed rule admits "
                       "(wl_admit_rounding_test)",
                       config_.wl_rounding_alpha, config_.wl_branch_persist_s, c.tested, c.passed, c.waiting,
                       c.admitted, c.admitted_cap_refuses, c.refused_cap_admits) + settle + pairs;
}

void AmbiguityResolver::pruneWlBranchRuns_(double tow) {
    // A run whose last decisive epoch is long past (or lies in the future, as after a
    // week rollover) can never continue; dropping it keeps the map to the pairs in play.
    const double max_age = 10.0 * std::max(config_.wl_branch_persist_s, 30.0);
    for (auto it = wl_branch_runs_.begin(); it != wl_branch_runs_.end();) {
        const double age = tow - it->second.last_tow;
        it = (age > max_age || age < 0.0) ? wl_branch_runs_.erase(it) : std::next(it);
    }
    for (auto it = wl_code_runs_.begin(); it != wl_code_runs_.end();) {   // empty unless wl_admit_rounding_test
        const double age = tow - it->second.last_tow;
        it = (age > max_age || age < 0.0) ? wl_code_runs_.erase(it) : std::next(it);
    }
    for (auto it = wl_settle_runs_.begin(); it != wl_settle_runs_.end();) {   // empty unless wl_rounding_settle_test
        const double age = tow - it->second.last_tow;
        it = (age > max_age || age < 0.0) ? wl_settle_runs_.erase(it) : std::next(it);
    }
}

std::string AmbiguityResolver::wlBranchRunEndLine() const {
    const WlBranchCounters& c = wl_branch_counters_;
    return fmt::format("Wide-lane branch check: {} pairs evaluated, {} decided by the phase, "
                       "{} persisted contradictions, {} pair-epochs waiting for persistence, "
                       "{} refused for reach, {} satellites returned for a code-bias reset",
                       c.evaluated, c.by_phase, c.contradictions, c.waiting, c.refused_reach,
                       c.satellites_returned);
}

// ===========================================================================
// Extra signals of a satellite pair (AmbiguityResolverConfig::extra_signals)
// ===========================================================================

ExtraWideLaneAdmission admitExtraWideLane(double e, double sigma_e, double wl_max_frac) {
    // An extra-wide lane is a difference of cycle counts: it needs no division by a
    // frequency difference, so two close frequencies (E5a and E5b, 9.8 m) cannot
    // amplify an error in it, and no amplification guard is applied.
    ExtraWideLaneAdmission out;
    if (!(std::isfinite(e) && std::isfinite(sigma_e))) return out;
    out.integer  = std::lround(e);
    out.admitted = std::abs(e - std::round(e)) + 3.0 * sigma_e <= wl_max_frac;
    return out;
}

PrimaryExtraSplit splitPrimaryAndExtra(const std::string& system_name,
                                       const std::vector<PairSignal>& signals,
                                       const std::map<std::string, std::string>& primary_bands) {
    PrimaryExtraSplit out;
    const auto entry = primary_bands.find(system_name);
    if (entry == primary_bands.end()) {
        // No entry: the rule from before the extra signals, exactly two signals.
        if (signals.size() != 2) return out;
        const bool first_is_hi = signals[0].freq > signals[1].freq;
        out.hi     = first_is_hi ? 0 : 1;
        out.lo     = first_is_hi ? 1 : 0;
        out.usable = true;
        return out;
    }

    if (entry->second.size() != 2) return out;   // malformed entry: nothing is primary

    // The first signal on each primary band is a primary signal.
    int first_of_band[2] = { -1, -1 };
    for (int k = 0; k < static_cast<int>(signals.size()); ++k) {
        const std::string& s = signals[k].signal;
        if (s.size() < 2) continue;
        for (int b = 0; b < 2; ++b)
            if (first_of_band[b] < 0 && s[1] == entry->second[b]) { first_of_band[b] = k; break; }
    }
    if (first_of_band[0] < 0 || first_of_band[1] < 0) return out;

    const bool a_is_hi = signals[first_of_band[0]].freq > signals[first_of_band[1]].freq;
    out.hi = a_is_hi ? first_of_band[0] : first_of_band[1];
    out.lo = a_is_hi ? first_of_band[1] : first_of_band[0];
    for (int k = 0; k < static_cast<int>(signals.size()); ++k)
        if (k != out.hi && k != out.lo) out.extras.push_back(k);
    out.usable = true;
    return out;
}

std::vector<AmbiguityResolver::ExtraCandidate> AmbiguityResolver::evaluateExtraWideLanes_(
    const std::vector<DdPair>& pairs, int lo_pair_idx, double lam_lo,
    const std::vector<ExtraCandidate>& extras, const Eigen::VectorXd& x,
    const Eigen::MatrixXd& P, double tow, bool log_lines) {

    std::vector<ExtraCandidate> admitted;
    const DdPair& p_lo = pairs[lo_pair_idx];
    for (ExtraCandidate cand : extras) {
        // e = n_lo - n_x: the widelane form of floatWidelane_ with the lower primary
        // signal in the first slot and the extra signal in the second.
        const FloatWidelane fw = floatWidelane_(p_lo, pairs[cand.pair_idx], lam_lo, cand.lam, x, P);
        const ExtraWideLaneAdmission adm = admitExtraWideLane(fw.w, fw.sigma, config_.wl_max_frac);
        cand.e   = fw.w;
        cand.ewl = static_cast<int>(adm.integer);
        ++extra_counters_.evaluated;
        if (adm.admitted) ++extra_counters_.admitted;
        if (log_lines) {
            log_manager_.getLogger("ambiguity_resolver")->info(
                "EWLFLOAT tow={:.1f} sat_i={} sat_ref={} sig_lo={} sig_x={} e={:.4f} "
                "sigma={:.4f} ewl={} admitted={}",
                tow, p_lo.sat_i, p_lo.sat_ref, p_lo.signal, cand.signal, fw.w, fw.sigma,
                cand.ewl, adm.admitted ? 1 : 0);
        }
        if (adm.admitted) admitted.push_back(std::move(cand));
    }
    return admitted;
}

std::string AmbiguityResolver::extraSignalsRunEndLine() const {
    const ExtraSignalCounters& c = extra_counters_;
    if (!extraSignalsActive())
        return fmt::format("Third signals as float: {} pair-epochs decided on their primary pair, {} extra signals "
                           "left float (third_signal_float)", c.float_pairs, c.float_signals);
    return fmt::format("Extra signals: {} extra-wide lanes evaluated, {} admitted, {} fixed, "
                       "{} held pairs released by an extra-wide lane",
                       c.evaluated, c.admitted, c.fixed, c.releases_caused);
}

// ===========================================================================
// Held census and endings (measure only)
// ===========================================================================

bool AmbiguityResolver::ddPairHeld_(const DdPair& p, const Eigen::MatrixXd& P) const {
    if (held_memory_) return held_memory_->holds(p.sat_i, p.signal) && held_memory_->holds(p.sat_ref, p.signal);
    const int n = static_cast<int>(P.rows());
    if (p.state_idx_i < 0 || p.state_idx_i >= n || p.state_idx_ref < 0 || p.state_idx_ref >= n) return false;
    const double var = P(p.state_idx_i, p.state_idx_i) - 2.0 * P(p.state_idx_i, p.state_idx_ref)
                     + P(p.state_idx_ref, p.state_idx_ref);
    return isHeldDdVariance(var, config_.hold_variance);
}

int AmbiguityResolver::referenceFreeHeldSet_(const std::vector<DdPair>& pairs, const Eigen::MatrixXd& P,
                                             std::set<std::string>& held) const {
    held.clear();
    const int n = static_cast<int>(P.rows());
    // The satellites of each (constellation, signal) group with their state, from the search's pairs.
    std::map<std::pair<char, std::string>, std::map<std::string, int>> groups;
    for (const DdPair& p : pairs) {
        if (p.sat_i.empty() || p.state_idx_i < 0 || p.state_idx_i >= n || p.state_idx_ref < 0 || p.state_idx_ref >= n)
            continue;
        auto& g = groups[{ p.sat_i[0], p.signal }];
        g.emplace(p.sat_i, p.state_idx_i);
        g.emplace(p.sat_ref, p.state_idx_ref);
    }
    // Per group, the satellites tied by a double difference at the hold scale (connected components).
    std::map<std::string, std::string> parent;
    std::function<std::string(const std::string&)> root = [&](const std::string& a) {
        std::string r = a;
        while (parent[r] != r) r = parent[r];
        return r;
    };
    std::map<std::string, int> signals_tied;                                 // satellite -> signals with a tie
    std::map<std::pair<std::string, std::string>, int> shared;               // satellite pair -> signals tied in one group
    for (const auto& [key, sats] : groups) {
        std::vector<std::pair<std::string, int>> v(sats.begin(), sats.end());
        std::map<std::string, std::string> gp;
        for (const auto& [sat, idx] : v) gp[sat] = sat;
        std::function<std::string(const std::string&)> groot = [&](const std::string& a) {
            std::string r = a;
            while (gp[r] != r) r = gp[r];
            return r;
        };
        for (std::size_t a = 0; a < v.size(); ++a)
            for (std::size_t b = a + 1; b < v.size(); ++b) {
                const int i = v[a].second, j = v[b].second;
                const double var = P(i, i) - 2.0 * P(i, j) + P(j, j);
                if (!isHeldDdVariance(var, config_.hold_variance)) continue;
                const std::string ra = groot(v[a].first), rb = groot(v[b].first);
                if (ra != rb) gp[ra] = rb;
            }
        std::map<std::string, std::vector<std::string>> comp;
        for (const auto& [sat, idx] : v) comp[groot(sat)].push_back(sat);
        for (const auto& [r, members] : comp) {
            if (members.size() < 2) continue;
            for (std::size_t a = 0; a < members.size(); ++a) {
                ++signals_tied[members[a]];
                for (std::size_t b = a + 1; b < members.size(); ++b)
                    ++shared[{ std::min(members[a], members[b]), std::max(members[a], members[b]) }];
            }
        }
    }
    // Held: tied on two signals or more.  Groups of held satellites: joined when they share a group on
    // two signals; the count is the sum over those groups of the size less one.
    for (const auto& [sat, k] : signals_tied)
        if (k >= 2) { held.insert(sat); parent[sat] = sat; }
    for (const auto& [ab, k] : shared) {
        if (k < 2 || !held.count(ab.first) || !held.count(ab.second)) continue;
        const std::string ra = root(ab.first), rb = root(ab.second);
        if (ra != rb) parent[ra] = rb;
    }
    std::map<std::string, int> sizes;
    for (const auto& sat : held) ++sizes[root(sat)];
    int count = 0;
    for (const auto& [r, size] : sizes) count += size - 1;
    return count;
}

void AmbiguityResolver::censusHeldPairs_(const std::vector<DdPair>& pairs,
                                         const Eigen::MatrixXd& P,
                                         const std::vector<PppObservation>& observations,
                                         AmbiguityResolution& result) {
    // Held signals per satellite pair, and the satellites present in the pairs.
    std::map<std::pair<std::string, std::string>, int> held_signals;   // (sat_i, sat_ref) -> count
    std::set<std::string> present;
    const int n = static_cast<int>(P.rows());
    for (const DdPair& p : pairs) {
        present.insert(p.sat_i);
        present.insert(p.sat_ref);
        int& count = held_signals[{ p.sat_i, p.sat_ref }];
        if (p.state_idx_i < 0 || p.state_idx_i >= n || p.state_idx_ref < 0 || p.state_idx_ref >= n)
            continue;
        if (ddPairHeld_(p, P)) ++count;
    }
    std::set<std::string> held_sats;
    int n_held = 0;
    if (held_memory_) {
        // The detached hold: the memory ties its members to each other, so the census reads it
        // per satellite; a pair against the search's reference would lose every satellite when
        // that reference leaves the memory, though the others stay tied.
        std::map<std::string, int> held_groups;   // satellite -> signal groups holding it
        for (const auto& [key, g] : held_memory_->groups) {
            if (g.anchor.empty() || g.sats.empty()) continue;
            ++held_groups[g.anchor];
            for (const auto& [sat, e] : g.sats) ++held_groups[sat];
        }
        for (const auto& [sat, count] : held_groups)
            if (count >= 2) held_sats.insert(sat);
        n_held = held_sats.size() >= 2 ? static_cast<int>(held_sats.size()) - 1 : 0;
    } else {
        n_held = referenceFreeHeldSet_(pairs, P, held_sats);
    }

    // The edges against the previous census epoch.
    auto log = log_manager_.getLogger("ambiguity_resolver");
    const bool debug = log->should_log(spdlog::level::debug);
    const double tow = observations.empty() ? 0.0 : observations.front().time.tow;
    int joined = 0, left = 0;
    for (const auto& sat : held_sats) {
        if (held_sats_prev_.count(sat)) continue;
        ++joined;
        if (debug) log->debug("HELDSET tow={:.1f} sat={} join", tow, sat);
    }
    for (const auto& sat : held_sats_prev_) {
        if (held_sats.count(sat)) continue;
        ++left;
        const bool still_observed = present.count(sat) > 0;
        ++(still_observed ? fix_quality_.leaves_present : fix_quality_.leaves_absent);
        if (debug) log->debug("HELDSET tow={:.1f} sat={} leave cause={}", tow, sat,
                              still_observed ? "present" : "absent");
    }
    held_sats_prev_ = std::move(held_sats);

    ++fix_quality_.epochs;
    if (n_held > 0) ++fix_quality_.epochs_any_held;
    fix_quality_.pair_epochs      += static_cast<long long>(held_signals.size());
    fix_quality_.held_pair_epochs += n_held;
    fix_quality_.joins            += joined;

    result.n_sat_pairs  = static_cast<int>(held_signals.size());
    result.n_held_pairs = n_held;
    result.held_joined  = joined;
    result.held_left    = left;
}

std::string AmbiguityResolver::fixQualityRunEndLine() const {
    const FixQualityCounters& c = fix_quality_;
    std::string endings;
    long long calls = 0;
    for (std::size_t k = 0; k < kArEndingCount; ++k) {
        calls += c.endings[k];
        if (c.endings[k] == 0) continue;
        if (!endings.empty()) endings += ", ";
        endings += fmt::format("{} {}", arEndingName(static_cast<ArEnding>(k)), c.endings[k]);
    }
    const double share = c.epochs > 0 ? 100.0 * static_cast<double>(c.epochs_any_held)
                                            / static_cast<double>(c.epochs)
                                      : 0.0;
    return fmt::format("AR endings and held integers: {} resolver calls ({}); held census {} epochs, "
                       "{} with a held pair ({:.1f} %), {} of {} pair-epochs held; held set: {} joins, "
                       "{} leaves while observed, {} by absence",
                       calls, endings.empty() ? std::string{ "none" } : endings, c.epochs,
                       c.epochs_any_held, share, c.held_pair_epochs, c.pair_epochs, c.joins,
                       c.leaves_present, c.leaves_absent);
}

// ===========================================================================
// Search over the not-yet-held candidates (search_unheld_only)
// ===========================================================================

AmbiguityResolver::UnheldSearch AmbiguityResolver::searchUnheld_(
    const std::vector<NlCandidate>& cands, const std::vector<DdPair>& pairs,
    const Eigen::MatrixXd& P, const Eigen::MatrixXd& T,
    const Eigen::VectorXd& y, const Eigen::MatrixXd& Q) const {
    UnheldSearch us;
    const int nx = static_cast<int>(P.rows());
    auto ddVar = [&](const DdPair& p) {
        if (p.state_idx_i < 0 || p.state_idx_i >= nx || p.state_idx_ref < 0 || p.state_idx_ref >= nx)
            return std::numeric_limits<double>::infinity();
        return P(p.state_idx_i, p.state_idx_i) - 2.0 * P(p.state_idx_i, p.state_idx_ref)
             + P(p.state_idx_ref, p.state_idx_ref);
    };
    for (int k = 0; k < static_cast<int>(cands.size()); ++k) {
        const bool held = held_memory_
                              ? (ddPairHeld_(pairs[cands[k].dd_idx_1], P) && ddPairHeld_(pairs[cands[k].dd_idx_2], P))
                              : (isHeldDdVariance(ddVar(pairs[cands[k].dd_idx_1]), config_.hold_variance)
                                 && isHeldDdVariance(ddVar(pairs[cands[k].dd_idx_2]), config_.hold_variance));
        (held ? us.held : us.free).push_back(k);
    }
    if (us.free.empty()) {
        us.ending = ArEnding::AllHeld;
        return us;
    }

    // The free floats and covariance conditioned on the held candidates' integers.
    const int nf = static_cast<int>(us.free.size());
    const int nh = static_cast<int>(us.held.size());
    Eigen::VectorXd y_f(nf);
    Eigen::MatrixXd Q_ff(nf, nf);
    for (int a = 0; a < nf; ++a) {
        y_f(a) = y(us.free[a]);
        for (int b = 0; b < nf; ++b) Q_ff(a, b) = Q(us.free[a], us.free[b]);
    }
    if (nh > 0) {
        Eigen::VectorXd r_h(nh);
        Eigen::MatrixXd Q_hh(nh, nh), Q_fh(nf, nh);
        for (int a = 0; a < nh; ++a) {
            r_h(a) = y(us.held[a]) - std::round(y(us.held[a]));
            for (int b = 0; b < nh; ++b) Q_hh(a, b) = Q(us.held[a], us.held[b]);
        }
        for (int a = 0; a < nf; ++a)
            for (int b = 0; b < nh; ++b) Q_fh(a, b) = Q(us.free[a], us.held[b]);
        const Eigen::LDLT<Eigen::MatrixXd> ldlt(Q_hh);
        y_f  -= Q_fh * ldlt.solve(r_h);
        Q_ff -= Q_fh * ldlt.solve(Eigen::MatrixXd(Q_fh.transpose()));
        math::symmetrize(Q_ff);
    }
    us.y_cond = y_f;

    // The degeneracy bar: a free direction as tight as a hold.  The hold variance of each
    // DD carried into the search's cycles through the candidate's row of T.
    double h_max = 0.0;
    for (int a = 0; a < nf; ++a) {
        const NlCandidate& c = cands[us.free[a]];
        const double t1 = T(us.free[a], c.dd_idx_1);
        const double t2 = T(us.free[a], c.dd_idx_2);
        h_max = std::max(h_max, config_.hold_variance * (t1 * t1 + t2 * t2));
    }
    us.hold_scale = kHeldVarianceFactor * h_max;
    us.min_eig = Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd>(Q_ff, Eigen::EigenvaluesOnly)
                     .eigenvalues().minCoeff();

    Eigen::VectorXd s, d;
    if (!mlambda(y_f, Q_ff, us.afix, s, &d) || s.size() < 2 || s(0) <= 0.0 || s(1) <= 0.0) {
        us.ending = ArEnding::SearchFailed;
        return us;
    }
    us.ratio = s(1) / s(0);
    us.bound_would_fire = us.ratio > config_.ratio_upper_bound;
    if (us.bound_would_fire && us.min_eig <= us.hold_scale) {
        us.ending = ArEnding::Degenerate;
        return us;
    }
    if (us.ratio < config_.ratio_threshold) {
        us.ending = ArEnding::RatioLow;
        return us;
    }
    us.p_s = computeBootstrapSuccessRate(d);
    if (us.p_s < config_.min_success_rate) {
        us.ending = ArEnding::SuccessRate;
        return us;
    }
    for (int a = 0; a < nf; ++a) us.max_frac = std::max(us.max_frac, std::abs(y_f(a) - us.afix(a)));
    if (us.max_frac > config_.nl_max_per_pair_frac) {
        us.ending = ArEnding::PairFrac;
        return us;
    }
    us.ending = ArEnding::Fixed;
    return us;
}

bool AmbiguityResolver::ratioBoundRejects_(const AmbiguityResolution& accepted) const {
    // The search over the not-yet-held candidates has applied the bound itself, only
    // where its conditioned covariance is degenerate; applying it again here would refuse
    // exactly the new pairs whose floats sit on their integers.
    if (config_.search_unheld_only) return false;
    if (config_.no_ratio_upper_bound) return false;   // counted where the battery passes it on
    return accepted.ratio > config_.ratio_upper_bound;
}

PairFloorTest AmbiguityResolver::pairTestBySigma_(const Eigen::VectorXd& y, const Eigen::VectorXd& afix,
                                                  const Eigen::VectorXd& q_formal_diag, int n,
                                                  const std::vector<double>& age_s, double& max_frac, int& worst) {
    std::vector<double> frac(n), sigma(n);
    max_frac = 0.0;
    for (int k = 0; k < n; ++k) {
        frac[k]  = y(k) - afix(k);
        sigma[k] = q_formal_diag(k) > 0.0 ? std::sqrt(q_formal_diag(k)) : 0.0;
        max_frac = std::max(max_frac, std::abs(frac[k]));
    }
    const PairFloorTest call = testPairsWithFloor(frac, sigma, age_s, config_.nl_pair_test_floor,
                                                  config_.nl_sigma_scale, config_.gate_alpha);
    const PairSigmaTest& t = call.test;
    worst = t.worst >= 0 ? t.worst : 0;
    if (t.refuse) max_frac = std::abs(frac[t.worst]);   // the refused pair's own fraction

    FixingGateCounters& c = fixing_gate_counters_;
    ++c.pair_tests;
    c.pair_no_scale += t.no_scale;
    if (pairTestFloorActive()) c.pair_floor.note(call);
    double cap_frac = 0.0;
    for (double f : frac) cap_frac = std::max(cap_frac, std::abs(f));
    const bool cap_refuses = cap_frac > config_.nl_max_per_pair_frac;
    if (t.refuse) {
        ++c.pair_refused;
        if (!cap_refuses) ++c.pair_refused_cap_admits;
    } else if (cap_refuses) {
        ++c.pair_admitted_cap_refuses;
    }
    log_manager_.getLogger("ambiguity_resolver")->debug(
        "PAIRSIGMA n={} max_stat={:.3f} threshold={:.3f} worst={} scale={:.2f} no_scale={} "
        "cap_frac={:.3f} refuse={} cap_refuses={}{}",
        n, t.max_stat, t.threshold, t.worst, config_.nl_sigma_scale, t.no_scale, cap_frac,
        t.refuse ? 1 : 0, cap_refuses ? 1 : 0,
        pairTestFloorActive() ? fmt::format(" plain_stat={:.3f} plain_worst={} plain_refuse={} floored={}",
                                            call.plain.max_stat, call.plain.worst, call.plain.refuse ? 1 : 0, call.floored)
                              : std::string());
    return call;
}

std::string formatSearchCovarianceLine(double tow, const std::vector<std::string>& labels, const Eigen::VectorXd& y,
                                       const Eigen::MatrixXd& q, const Eigen::MatrixXd& q_formal) {
    const Eigen::Index n = y.size();
    auto triangle = [n](const Eigen::MatrixXd& m) {
        std::string out;
        for (Eigen::Index i = 0; i < n; ++i)
            for (Eigen::Index j = i; j < n; ++j) out += (out.empty() ? "" : " ") + fmt::format("{:.6g}", m(i, j));
        return out;
    };
    std::string names, ys;
    for (std::size_t k = 0; k < labels.size(); ++k) names += (k ? " " : "") + labels[k];
    for (Eigen::Index k = 0; k < n; ++k) ys += (k ? " " : "") + fmt::format("{:.6f}", y(k));
    const bool q_ok  = q.rows() == n && q.cols() == n;
    const bool qf_ok = q_formal.rows() == n && q_formal.cols() == n;
    return fmt::format("NLCOV tow={:.1f} n={} pairs=[{}] y=[{}] q={} qf={}", tow, n, names, ys,
                       q_ok ? "[" + triangle(q) + "]" : std::string("none"),
                       qf_ok ? "[" + triangle(q_formal) + "]" : std::string("none"));
}

void AmbiguityResolver::logSearchSpectrum_(double tow, const Eigen::VectorXd& y, const Eigen::MatrixXd& Q_formal,
                                           const Eigen::VectorXd& s, const Eigen::VectorXd& d) const {
    // The same search on the formal matrix (no error floor): its ratio, its conditional variances and
    // their bootstrap success rate, for the replay of a success-rate form of the ratio gate.
    Eigen::VectorXd afix_f, s_f, d_f;
    const bool ok_f = Q_formal.rows() == y.size() && mlambda(y, Q_formal, afix_f, s_f, &d_f) && s_f.size() >= 2;
    auto join = [](const Eigen::VectorXd& v) {
        std::string out;
        for (Eigen::Index i = 0; i < v.size(); ++i) out += (i ? " " : "") + fmt::format("{:.4e}", v(i));
        return out;
    };
    log_manager_.getLogger("ambiguity_resolver")->info(
        "SEARCHSPECTRUM tow={:.1f} n={} ratio={:.4e} s1={:.4e} s2={:.4e} p_s={:.6f} d=[{}] | formal ok={} "
        "ratio={:.4e} s1={:.4e} s2={:.4e} p_s={:.6f} d=[{}]",
        tow, y.size(), s(1) / s(0), s(0), s(1), computeBootstrapSuccessRate(d), join(d), ok_f ? 1 : 0,
        ok_f && s_f(0) > 0.0 ? s_f(1) / s_f(0) : 0.0, ok_f ? s_f(0) : 0.0, ok_f ? s_f(1) : 0.0,
        ok_f ? computeBootstrapSuccessRate(d_f) : 0.0, ok_f ? join(d_f) : std::string());
}

void AmbiguityResolver::countWlForm_(bool form_admits, bool cap_admits) {
    FixingGateCounters& c = fixing_gate_counters_;
    ++c.wl_tests;
    if (form_admits && !cap_admits) ++c.wl_admitted_cap_refuses;
    if (!form_admits && cap_admits) ++c.wl_refused_cap_admits;
}

std::string AmbiguityResolver::fixingGatesRunEndLine() const {
    const FixingGateCounters& c = fixing_gate_counters_;
    return fmt::format("Fixing-gate forms: position-sigma gate passed on to the success-rate test {}; "
                       "ratio above the old upper bound passed on {}; pair test "
                       "{} calls, {} refused ({} the cap would have admitted), {} admitted the cap "
                       "would have refused, {} pairs without a scale (nl scale {:.2f}); wide-lane "
                       "admission {} rows, {} admitted the fixed rule would have refused, {} refused "
                       "it would have admitted (wl scale {:.2f}); alpha {}",
                       c.sigma_gate_passed, c.ratio_over_old_bound, c.pair_tests, c.pair_refused, c.pair_refused_cap_admits,
                       c.pair_admitted_cap_refuses, c.pair_no_scale, config_.nl_sigma_scale,
                       c.wl_tests, c.wl_admitted_cap_refuses, c.wl_refused_cap_admits,
                       config_.wl_sigma_scale, config_.gate_alpha)
         + (config_.nl_pair_odds_gate
                ? fmt::format("; per-pair odds gate {} fixes tested, {} refused (level 1 / (1 - {:.4f}))",
                              c.odds_tests, c.odds_refused, config_.min_success_rate)
                : std::string());
}

bool AmbiguityResolver::candidateHeld_(const NlCandidate& candidate, const std::vector<DdPair>& pairs,
                                       const Eigen::MatrixXd& P) const {
    if (held_memory_) return false;   // the detached hold keeps its own record
    const double hold_q = config_.hold_variance * (candidate.t_coef_1 * candidate.t_coef_1
                                                   + candidate.t_coef_2 * candidate.t_coef_2);
    if (hold_q > kPairNewArcSigmaCyc * kPairNewArcSigmaCyc) return false;   // too loose a hold to tell
    return ddPairHeld_(pairs[candidate.dd_idx_1], P) && ddPairHeld_(pairs[candidate.dd_idx_2], P);
}

void AmbiguityResolver::pairRuns_(const std::vector<std::string>& keys, const std::vector<int>& dd_wl,
                                  const Eigen::VectorXd& y, const Eigen::VectorXd& q, std::vector<double>& y0,
                                  std::vector<double>& q0, std::vector<bool>& has_run) {
    const long long call = ++pair_run_call_;
    const std::size_t n = keys.size();
    y0.assign(n, 0.0);
    q0.assign(n, 0.0);
    has_run.assign(n, false);
    for (std::size_t k = 0; k < n; ++k) {
        const Eigen::Index i = static_cast<Eigen::Index>(k);
        auto& run = pair_runs_[keys[k]];
        // The run continues only from the previous call, as a new arc, with the same wide-lane integer.
        if (!run.empty() && (run.back().call != call - 1 || run.back().dd_wl != dd_wl[k])) run.clear();
        if (!run.empty()) {
            y0[k] = run.front().y;
            q0[k] = run.front().q;
            has_run[k] = true;
        }
        if (q(i) > kPairNewArcSigmaCyc * kPairNewArcSigmaCyc) {
            run.push_back({ call, dd_wl[k], y(i), q(i) });
            while (static_cast<int>(run.size()) > kPairSettleWindowCalls + 1) run.pop_front();
        } else {
            run.clear();   // held: a later new arc starts its own run
        }
    }
}

std::vector<PairPivot> AmbiguityResolver::pivotsOf_(const std::vector<NlCandidate>& candidates,
                                                    const std::vector<DdPair>& pairs) {
    std::vector<PairPivot> out;
    out.reserve(candidates.size());
    for (const NlCandidate& c : candidates)
        out.push_back({ pairs[c.dd_idx_1].sat_ref, pairs[c.dd_idx_1].signal, pairs[c.dd_idx_2].signal });
    return out;
}

void AmbiguityResolver::notePivotGroups_(const std::vector<PairGroup>& groups, const GroupsCommonTest& common,
                                         const GroupsSmallCallTest& odds, double tow) {
    if (groups.size() < 2 || common.tested + odds.tested == 0) return;
    FixingGateCounters& c = fixing_gate_counters_;
    ++c.group_calls;
    c.group_common_tests   += common.tested;
    c.group_common_refused += common.refused;
    c.group_small_tests    += odds.tested;
    c.group_small_refused  += odds.refused;
    auto log = log_manager_.getLogger("ambiguity_resolver");
    for (std::size_t g = 0; g < groups.size(); ++g) {
        const PairPivot&        p  = groups[g].pivot;
        const PairCommonTest    ct = g < common.by_group.size() ? common.by_group[g] : PairCommonTest{};
        const PairSmallCallTest sc = g < odds.by_group.size() ? odds.by_group[g] : PairSmallCallTest{};
        log->debug("PAIRGROUP tow={:.1f} ref={} signals={}/{} pairs={} common_n={} common_t={:.3f} "
                   "common_threshold={:.3f} small_n={} small_min_log_odds={:.2f} refuse={}",
                   tow, p.sat_ref, p.sig_hi, p.sig_lo, groups[g].frac.size(), ct.n, ct.stat, ct.threshold, sc.n,
                   sc.min_log_odds, ct.refuse || sc.refuse ? 1 : 0);
    }
}

namespace {

/// A condition's outcome in each of its scopes on one call of more than one pivot group, in the order of @p scopes ("group"
/// first), counted in @p n.
template <typename Scope, typename Read>
auto readEveryScope(const std::array<Scope, 3>& scopes, Scope in_force, PairScopeCounts& n, const Read& read) {
    std::array<decltype(read(in_force)), 3> out;
    for (std::size_t s = 0; s < scopes.size(); ++s) {
        out[s] = read(scopes[s]);
        if (out[s].tested > 0) ++n.by_scope[s].tested;
        if (out[s].refuse) ++n.by_scope[s].refused;
    }
    const bool group = out[0].refuse, now = out[static_cast<std::size_t>(in_force)].refuse;
    if (group && !now) ++n.admits;
    if (!group && now) ++n.refuses;
    return out;
}

/// The run-end clause of a condition with scopes; empty when no call of more than one pivot group met it.
std::string scopesClause(const char* condition, const std::array<const char*, 3>& names, std::size_t in_force,
                         const PairScopeCounts& n) {
    std::string by_scope;
    long long   tested = 0;
    for (std::size_t s = 0; s < names.size(); ++s) {
        tested += n.by_scope[s].tested;
        by_scope += fmt::format("{}{} {} calls tested, {} refused", s > 0 ? "; " : "", names[s], n.by_scope[s].tested,
                                n.by_scope[s].refused);
    }
    if (tested == 0) return {};
    return fmt::format("; {} scope in force: {} (over the calls of more than one pivot group: {}; the scope in force "
                       "admits {} calls that group refuses and refuses {} that group admits)",
                       condition, names[in_force], by_scope, n.admits, n.refuses);
}

} // namespace

GroupsCommonTest AmbiguityResolver::commonFractionRule_(const std::vector<PairGroup>& groups, double tow) {
    const CommonFractionScope in_force = config_.nl_pair_common_scope;
    const auto read = [&](CommonFractionScope scope) { return testCommonFraction(scope, groups, kPairConditionAlpha); };
    if (groups.size() < 2) return read(in_force);   // one group: every scope reads the same
    const auto by_scope = readEveryScope(kCommonFractionScopes, in_force, fixing_gate_counters_.common_scopes, read);
    const auto& [group, call, fisher] = by_scope;
    if (group.tested + call.tested > 0)
        log_manager_.getLogger("ambiguity_resolver")->debug(
            "PAIRCOMMON tow={:.1f} scope={} groups={} group_refuses={} call_n={} call_t={:.3f} call_threshold={:.3f} "
            "call_refuses={} joint_p={:.3e} joint_level={:.4f} fisher_refuses={}",
            tow, commonFractionScopeName(in_force), group.tested, group.refuse ? 1 : 0, call.worst.n, call.worst.stat,
            call.worst.threshold, call.refuse ? 1 : 0, fisher.joint_p, fisher.joint_level, fisher.refuse ? 1 : 0);
    return by_scope[static_cast<std::size_t>(in_force)];
}

GroupsSmallCallTest AmbiguityResolver::smallCallRule_(const std::vector<PairGroup>& groups, const Eigen::MatrixXd& Q,
                                                      std::vector<ArcGivenOthers>& given) {
    const SmallCallScope in_force = config_.nl_pair_small_call_scope;
    const auto read = [&](SmallCallScope scope) {
        return testSmallCallOdds(scope, groups, Q, config_.nl_pair_small_call_given_max_sigma);
    };
    if (groups.size() < 2) return read(in_force);   // one group: every scope reads the same
    const auto by_scope = readEveryScope(kSmallCallScopes, in_force, fixing_gate_counters_.small_scopes, read);
    given = by_scope[static_cast<std::size_t>(SmallCallScope::Conditional)].given;
    const GroupsSmallCallTest& out = by_scope[static_cast<std::size_t>(in_force)];
    if (out.refuse && out.refused == out.refused_fit) ++fixing_gate_counters_.given_fit_refused;
    return out;
}

void AmbiguityResolver::logRefusedPairs_(const PairCall& call, const std::vector<ArcGivenOthers>& given) const {
    auto log = log_manager_.getLogger("ambiguity_resolver");
    if (!log->should_log(spdlog::level::debug)) return;
    for (std::size_t k = 0; k < call.candidates.size(); ++k) {
        const Eigen::Index i     = static_cast<Eigen::Index>(k);
        const DdPair&      hi    = call.pairs[call.candidates[k].dd_idx_1];
        const DdPair&      lo    = call.pairs[call.candidates[k].dd_idx_2];
        const double       sigma = call.q(i) > 0.0 ? std::sqrt(call.q(i)) : 0.0;
        std::string        read;
        for (const ArcGivenOthers& g : given)
            if (g.place == k)
                read = fmt::format(" given_frac={:.4f} given_sigma={:.4f} given_log_odds={:.2f}", g.frac, g.sigma,
                                   g.log_odds);
        log->debug("PAIRREFUSED tow={:.1f} pair={}-{} signals={}/{} float={:.4f} integer={} frac={:.4f} sigma={:.4f} "
                   "new={}{}",
                   call.tow, hi.sat_i, hi.sat_ref, hi.signal, lo.signal, call.y(i), std::lround(call.afix(i)),
                   call.y(i) - call.afix(i), sigma, sigma > kPairNewArcSigmaCyc ? 1 : 0, read);
    }
}

void AmbiguityResolver::noteGivenArcs_(const PairCall& call, const std::vector<ArcGivenOthers>& given, bool refused) {
    auto log = log_manager_.getLogger("ambiguity_resolver");
    for (const ArcGivenOthers& g : given) {
        if (!refused) {
            ++fixing_gate_counters_.given_arcs;
            if (g.overSigma() > kGivenArcFarSigma) ++fixing_gate_counters_.given_arcs_far;
        }
        const DdPair& hi = call.pairs[call.candidates[g.place].dd_idx_1];
        const DdPair& lo = call.pairs[call.candidates[g.place].dd_idx_2];
        log->debug("PAIRGIVEN tow={:.1f} pair={}-{} signals={}/{} integer={} given_frac={:.4f} given_sigma={:.4f} "
                   "over_sigma={:.2f} log_odds={:.2f} refuse={}",
                   call.tow, hi.sat_i, hi.sat_ref, hi.signal, lo.signal,
                   std::lround(call.afix(static_cast<Eigen::Index>(g.place))), g.frac, g.sigma, g.overSigma(),
                   g.log_odds, refused ? 1 : 0);
    }
}

bool AmbiguityResolver::pairConditionsRefuse_(const PairCall& call, const std::vector<double>& y0,
                                              const std::vector<double>& q0, const std::vector<bool>& has_run) {
    const Eigen::VectorXd& y    = call.y;
    const Eigen::VectorXd& afix = call.afix;
    const Eigen::VectorXd& q    = call.q;
    const int n = static_cast<int>(y.size());
    std::vector<double> yv(n), qv(n), frac(n), sigma(n);
    double cap_frac = 0.0;
    for (int k = 0; k < n; ++k) {
        yv[k]    = y(k);
        qv[k]    = q(k);
        frac[k]  = y(k) - afix(k);
        sigma[k] = q(k) > 0.0 ? std::sqrt(q(k)) : 0.0;
        cap_frac = std::max(cap_frac, std::abs(frac[k]));
    }
    const bool cap_admits = cap_frac <= config_.nl_max_per_pair_frac;
    FixingGateCounters& c = fixing_gate_counters_;
    PairSettleTest st;
    bool refuse = false;
    if (config_.nl_pair_settle_test && y0.size() == static_cast<std::size_t>(n)) {
        st = testPairsSettled(yv, qv, y0, q0, has_run, kPairConditionAlpha);
        if (st.measured + st.unmeasured > 0) {
            ++c.settle_tests;
            if (st.refuse) {
                ++c.settle_refused;
                if (st.unmeasured > 0) ++c.settle_refused_no_run;
                if (cap_admits) ++c.settle_refused_cap_admits;
                refuse = true;
            }
        }
    }
    // The two conditions on the pairs of one pivot (a pivot's offset reaches its own group only), each in its scope.
    const std::vector<PairGroup> groups = groupPairsByPivot(frac, sigma, pivotsOf_(call.candidates, call.pairs));
    GroupsCommonTest ct;
    if (config_.nl_pair_common_test) {
        ct = commonFractionRule_(groups, call.tow);
        if (ct.tested > 0) {
            ++c.common_tests;
            if (ct.refuse) {
                ++c.common_refused;
                if (cap_admits) ++c.common_refused_cap_admits;
                refuse = true;
            }
        }
    }
    GroupsSmallCallTest sc;
    std::vector<ArcGivenOthers> given;   // the small-call rule's conditional reading, for the log lines and the counts
    if (config_.nl_pair_small_call_odds) {
        sc = smallCallRule_(groups, call.Q, given);
        if (sc.tested > 0) {
            ++c.small_tests;
            if (sc.refuse) {
                ++c.small_refused;
                if (cap_admits) ++c.small_refused_cap_admits;
                refuse = true;
            }
        }
    }
    log_manager_.getLogger("ambiguity_resolver")->debug(
        "PAIRCOND tow={:.1f} n={} settle_measured={} settle_no_run={} settle_max={:.3f} settle_threshold={:.3f} "
        "common_n={} common_t={:.3f} common_threshold={:.3f} small_n={} small_min_log_odds={:.2f} cap_frac={:.3f} "
        "refuse={}",
        call.tow, n, st.measured, st.unmeasured, st.max_stat, st.threshold, ct.worst.n, ct.worst.stat,
        ct.worst.threshold, sc.worst.n, sc.worst.min_log_odds, cap_frac, refuse ? 1 : 0);
    notePivotGroups_(groups, ct, sc, call.tow);
    noteGivenArcs_(call, given, refuse);
    if (refuse) logRefusedPairs_(call, given);
    return refuse;
}

std::string AmbiguityResolver::pairConditionsRunEndLine() const {
    const FixingGateCounters& c = fixing_gate_counters_;
    return fmt::format("Pair-test conditions: settle {} ({} calls tested, {} refused: {} with an arc still moving, "
                       "{} with an arc without a run; {} the cap would have admitted); common fraction {} ({} calls "
                       "tested, {} refused as pivot events; {} the cap would have admitted); alpha {}; small-call "
                       "odds {} ({} calls tested, {} refused; {} the cap would have admitted; level ln 1e6)",
                       config_.nl_pair_settle_test ? "on" : "off", c.settle_tests, c.settle_refused,
                       c.settle_refused - c.settle_refused_no_run, c.settle_refused_no_run,
                       c.settle_refused_cap_admits, config_.nl_pair_common_test ? "on" : "off", c.common_tests,
                       c.common_refused, c.common_refused_cap_admits, kPairConditionAlpha,
                       config_.nl_pair_small_call_odds ? "on" : "off", c.small_tests, c.small_refused,
                       c.small_refused_cap_admits)
         + (c.group_calls > 0
                ? fmt::format("; {} tested calls with more than one pivot group (common fraction {} groups tested, {} "
                              "refused; small-call odds {} groups tested, {} refused)",
                              c.group_calls, c.group_common_tests, c.group_common_refused, c.group_small_tests,
                              c.group_small_refused)
                : std::string())
         + pairScopesClauses_()
         + (c.held_over_bound > 0
                ? fmt::format("; {} pair-epochs read as held through a change of reference satellite", c.held_over_bound)
                : std::string())
         + (pairTestFloorActive() ? c.pair_floor.clause(config_.nl_pair_test_floor) : std::string());
}

std::string AmbiguityResolver::pairScopesClauses_() const {
    const FixingGateCounters& c = fixing_gate_counters_;
    std::array<const char*, 3> common{}, small{};
    for (std::size_t s = 0; s < 3; ++s) {
        common[s] = commonFractionScopeName(kCommonFractionScopes[s]);
        small[s]  = smallCallScopeName(kSmallCallScopes[s]);
    }
    const double bound = config_.nl_pair_small_call_given_max_sigma;
    return scopesClause("common-fraction", common, static_cast<std::size_t>(config_.nl_pair_common_scope),
                        c.common_scopes)
         + scopesClause("small-call", small, static_cast<std::size_t>(config_.nl_pair_small_call_scope), c.small_scopes)
         + (c.given_arcs > 0
                ? fmt::format("; {} small-group arcs of admitted calls read given the other groups' integers, {} of them "
                              "over {} sigma", c.given_arcs, c.given_arcs_far, kGivenArcFarSigma)
                : std::string())
         + (bound > 0.0 ? fmt::format("; the bound of {} sigma on those refused {} calls that their odds admit", bound,
                                      c.given_fit_refused)
                        : std::string());
}

bool AmbiguityResolver::decideExtraWideLanesFirst_(const std::vector<DdPair>& pairs,
                                                   const std::vector<PppObservation>& observations,
                                                   const Eigen::VectorXd& x, const Eigen::MatrixXd& P,
                                                   Eigen::VectorXd& x_out, Eigen::MatrixXd& P_out,
                                                   std::vector<std::string>& release) {
    auto log = log_manager_.getLogger("ambiguity_resolver");
    const double tow = observations.empty() ? 0.0 : observations.front().time.tow;
    const int nx = static_cast<int>(x.size());
    const auto inState = [nx](int k) { return k >= 0 && k < nx; };

    WlcEpoch ep;
    groupSatellitePairs_(pairs, observations, ep);
    struct Row {
        std::string key, sat_i, sat_ref;
        int lo_idx, x_idx;
        double lam_lo, lam_x, e, sigma;
    };
    std::vector<Row> rows;
    for (const WlcGroup& g : ep.groups) {
        if (!g.split.usable || g.split.extras.empty()) continue;
        const WlcSignal& lo = g.signals[g.split.lo];
        const DdPair& pl = pairs[lo.pair_idx];
        if (!inState(pl.state_idx_i) || !inState(pl.state_idx_ref)) continue;
        for (const int xi : g.split.extras) {
            const WlcSignal& xs = g.signals[xi];
            const DdPair& px = pairs[xs.pair_idx];
            if (!inState(px.state_idx_i) || !inState(px.state_idx_ref)) continue;
            const FloatWidelane fw = floatWidelane_(pl, px, lo.wavelength, xs.wavelength, x, P);
            rows.push_back({ pl.sat_i + "|" + pl.sat_ref + "|" + lo.signal + "|" + xs.signal, pl.sat_i, pl.sat_ref,
                             lo.pair_idx, xs.pair_idx, lo.wavelength, xs.wavelength, fw.w, fw.sigma });
        }
    }

    // Release edges of the held lanes: unsettled bias, absent, lost (re-initialized state), contradicted.
    const bool unsettled_rule = config_.band5_unsettled_response;
    const auto unsettled = [&](const std::string& a, const std::string& b) {
        return unsettled_rule && (unsettled_third_.count(a) || unsettled_third_.count(b));
    };
    std::map<std::string, const Row*> by_key;
    for (const Row& r : rows) by_key[r.key] = &r;
    // ewl_rekey_on_reference_change: the rows of a new reference inherit their integers from the held lanes.
    if (config_.ewl_rekey_on_reference_change && !ewl_holds_.empty()) {
        std::vector<HeldLane> held, wanted;
        const auto sigs = [](const std::string& key, std::string& lo, std::string& xs) {
            const auto a = key.find('|'), b = key.find('|', a + 1), c = key.find('|', b + 1);
            lo = key.substr(b + 1, c - b - 1);
            xs = key.substr(c + 1);
        };
        for (const auto& [key, h] : ewl_holds_) {
            if (by_key.count(key)) continue;   // still formed: nothing to carry
            HeldLane l{ h.sat_i, h.sat_ref, "", "", h.ewl };
            sigs(key, l.sig_lo, l.sig_x);
            held.push_back(l);
        }
        if (!held.empty()) {
            for (const auto& [key, h] : ewl_holds_) {   // the lanes still formed help the algebra too
                if (!by_key.count(key)) continue;
                HeldLane l{ h.sat_i, h.sat_ref, "", "", h.ewl };
                sigs(key, l.sig_lo, l.sig_x);
                held.push_back(l);
            }
            for (const Row& r : rows) {
                if (ewl_holds_.count(r.key)) continue;
                HeldLane l{ r.sat_i, r.sat_ref, "", "", 0 };
                sigs(r.key, l.sig_lo, l.sig_x);
                wanted.push_back(l);
            }
            std::set<std::string> carried;   // old keys whose integer moved to a new key
            for (const auto& l : rekeyExtraWideLanes(held, wanted)) {
                const std::string key = l.sat_i + "|" + l.sat_ref + "|" + l.sig_lo + "|" + l.sig_x;
                const Row* row = by_key.at(key);
                if (std::abs(row->e - static_cast<double>(l.ewl)) > config_.hold_release_cyc) continue;   // the float disagrees
                ewl_holds_[key] = { l.sat_i, l.sat_ref, l.ewl };
                ++ewl_counters_.rekeyed;
                for (const std::string& s : { l.sat_i, l.sat_ref })
                    carried.insert(s + "|" + l.via_ref + "|" + l.sig_lo + "|" + l.sig_x);
                log->info("EWLREKEY tow={:.1f} key={} e={:.4f} held={} (carried from reference {})", tow, key, row->e,
                          l.ewl, l.via_ref);
            }
            for (auto it = ewl_holds_.begin(); it != ewl_holds_.end();)   // the carried old keys leave without a release
                it = (carried.count(it->first) && !by_key.count(it->first)) ? ewl_holds_.erase(it) : std::next(it);
        }
    }
    for (auto it = ewl_holds_.begin(); it != ewl_holds_.end();) {
        const auto f = by_key.find(it->first);
        const char* why = nullptr;
        if (unsettled(it->second.sat_i, it->second.sat_ref)) { why = "unsettled"; ++ewl_counters_.released_unsettled; }
        else if (f == by_key.end()) { why = "absent"; ++ewl_counters_.released_absent; }
        else if (!(f->second->sigma <= 0.25)) { why = "lost"; ++ewl_counters_.released_lost; }
        else if (std::abs(f->second->e - static_cast<double>(it->second.ewl)) > config_.hold_release_cyc) {
            why = "contradicted";
            ++ewl_counters_.released_contradicted;
            release.push_back(it->second.sat_i);
        }
        if (why) {
            log->info("EWLREL tow={:.1f} key={} held={} cause={}", tow, it->first, it->second.ewl, why);
            it = ewl_holds_.erase(it);
        } else {
            ++it;
        }
    }

    // One call of the lanes not yet held.
    std::vector<const Row*> call;
    for (const Row& r : rows)
        if (!ewl_holds_.count(r.key) && !unsettled(r.sat_i, r.sat_ref)) call.push_back(&r);
    const long long call_no = ++ewl_run_call_;
    std::vector<double> e, sigma, e0, q0;
    std::vector<bool> has_run;
    for (const Row* r : call) {
        auto& run = ewl_runs_[r->key];
        if (!run.empty() && run.back().call != call_no - 1) run.clear();
        e.push_back(r->e);
        sigma.push_back(r->sigma);
        e0.push_back(run.empty() ? 0.0 : run.front().y);
        q0.push_back(run.empty() ? 0.0 : run.front().q);
        has_run.push_back(!run.empty());
        run.push_back({ call_no, 0, r->e, r->sigma * r->sigma });
        while (static_cast<int>(run.size()) > kPairSettleWindowCalls + 1) run.pop_front();
    }
    if (call.empty()) return false;
    ++ewl_counters_.calls;
    const ExtraWideLaneCall d = decideExtraWideLaneCall(e, sigma, e0, q0, has_run, config_.gate_alpha);
    ewl_counters_.refused_fit    += d.fit_refuses;
    ewl_counters_.refused_odds   += d.odds_refuse;
    ewl_counters_.refused_settle += d.settle_refuses;
    ewl_counters_.refused_common += d.common_refuses;
    log->debug("EWLFIRST tow={:.1f} n={} max_fit={:.3f} min_log_odds={:.2f} refuse fit={} odds={} settle={} common={}",
               tow, d.n, d.max_fit, d.min_log_odds, d.fit_refuses ? 1 : 0, d.odds_refuse ? 1 : 0,
               d.settle_refuses ? 1 : 0, d.common_refuses ? 1 : 0);
    if (!d.admit) return false;

    // Hold: one row per lane in metres of the lower primary signal, lam_lo (n_lo - n_x) = lam_lo E.
    const int m = static_cast<int>(call.size());
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(m, nx);
    Eigen::VectorXd v(m);
    for (int k = 0; k < m; ++k) {
        const Row& r = *call[k];
        const DdPair& pl = pairs[r.lo_idx];
        const DdPair& px = pairs[r.x_idx];
        const double ratio = r.lam_lo / r.lam_x;
        H(k, pl.state_idx_i)   += 1.0;
        H(k, pl.state_idx_ref) -= 1.0;
        H(k, px.state_idx_i)   -= ratio;
        H(k, px.state_idx_ref) += ratio;
        const long E = std::lround(r.e);
        v(k) = r.lam_lo * (static_cast<double>(E) - r.e);
        ewl_holds_[r.key] = { r.sat_i, r.sat_ref, E };
        log->info("EWLHOLD tow={:.1f} key={} e={:.4f} sigma={:.4f} held={}", tow, r.key, r.e, r.sigma, E);
    }
    const Eigen::MatrixXd R = Eigen::MatrixXd::Identity(m, m) * config_.hold_variance;
    KalmanFilter::josephPseudoUpdate(x, P, H, v, R, x_out, P_out);
    ++ewl_counters_.admitted;
    ewl_counters_.rows_held += m;
    return true;
}

std::string AmbiguityResolver::ratioOddsRunEndLine() const {
    const RatioOddsCounters& c = ratio_odds_counters_;
    return fmt::format("Ratio test as odds: {} searches tested, {} admitted that the ratio of {:.1f} would have refused, "
                       "{} refused that it would have admitted; level ln 1e6", c.tested, c.admitted_ratio_refuses,
                       config_.ratio_threshold, c.refused_ratio_admits);
}

std::string AmbiguityResolver::ewlFirstRunEndLine() const {
    const EwlFirstCounters& c = ewl_counters_;
    std::string line = fmt::format("Extra-wide lane decided first: {} calls, {} admitted, {} lanes held; refusals fit {}, odds {}, "
                       "settle {}, common {}; releases contradicted {}, absent {}, lost {}, unsettled {}",
                       c.calls, c.admitted, c.rows_held, c.refused_fit, c.refused_odds, c.refused_settle,
                       c.refused_common, c.released_contradicted, c.released_absent, c.released_lost,
                       c.released_unsettled);
    if (config_.ewl_rekey_on_reference_change) line += fmt::format("; re-keyed at a reference change {}", c.rekeyed);
    return line;
}

std::string AmbiguityResolver::unheldSearchRunEndLine() const {
    const UnheldSearchCounters& c = unheld_counters_;
    return fmt::format("Unheld search: {} searches, {} with every candidate held, {} of the free set, "
                       "{} fixed ({} pairs installed, {} held candidates conditioning them); the ratio "
                       "upper bound would have refused {}, {} refused as degenerate",
                       c.searches, c.all_held, c.free_searched, c.fixed, c.pairs_installed,
                       c.held_conditioning, c.bound_would_fire, c.degenerate);
}

AmbiguityResolution AmbiguityResolver::resolveWlConstrained(
    const std::vector<DdPair>& pairs,
    const Eigen::VectorXd& x,
    const Eigen::MatrixXd& P,
    const std::map<std::string, int>& wl_ambiguities,
    const std::vector<PppObservation>& observations) {

    AmbiguityResolution result;

    // S1: the satellite pairs of the epoch, their signals and their primary/extra split.
    WlcEpoch ep;
    groupSatellitePairs_(pairs, observations, ep);
    const auto& log = ep.log;   // fetched once by S1

    // Identify dual-frequency pairs with known DD WL integers (NlCandidate is
    // declared in the header beside the other stage types).
    std::vector<NlCandidate> nl_candidates;
    // Track which DD indices are consumed by NL pairs
    std::set<int> consumed_dd;
    int n_skipped_immature = 0;   ///< candidates dropped by the min_arc_info gate

    // Satellites that sit out this epoch's search: refloated by the partner rule in
    // refreshArcAges_, or released below for contradicting a held pair.
    std::set<std::string> released(partner_release_.begin(), partner_release_.end());

    // Held-pair release: compare each remembered hold with the float state.
    if (config_.hold_release_cyc > 0.0 && !held_pairs_.empty()) {
        std::vector<std::pair<std::string, std::string>> held_seen, contradicted;
        const double tow = observations.empty() ? 0.0 : observations.front().time.tow;
        const int nx = static_cast<int>(x.size());
        for (const WlcGroup& g : ep.groups) {
            const auto& infos = g.signals;
            const PrimaryExtraSplit& sp = g.split;
            if (!sp.usable) continue;
            const auto& hi = infos[sp.hi];
            const auto& lo = infos[sp.lo];
            const auto& p1 = pairs[hi.pair_idx];
            const auto& p2 = pairs[lo.pair_idx];
            const auto it = held_pairs_.find(p1.sat_i + "|" + p1.sat_ref + "|" + hi.signal
                                             + "|" + lo.signal);
            if (it == held_pairs_.end()) continue;
            if (p1.state_idx_i < 0 || p1.state_idx_i >= nx || p1.state_idx_ref < 0
                || p1.state_idx_ref >= nx || p2.state_idx_i < 0 || p2.state_idx_i >= nx
                || p2.state_idx_ref < 0 || p2.state_idx_ref >= nx) continue;
            const double dd1 = x(p1.state_idx_i) - x(p1.state_idx_ref);
            const double dd2 = x(p2.state_idx_i) - x(p2.state_idx_ref);
            const HoldMisfit m = holdMisfit_(it->second, dd1, dd2);
            held_seen.emplace_back(p1.sat_i, p1.sat_ref);
            const bool primary_bad = std::abs(m.d_wl) > config_.hold_release_cyc
                                  || std::abs(m.d_if) > config_.hold_release_cyc;
            if (primary_bad) {
                log->info("HOLDREL tow={:.1f} pair={}-{} {}/{} held_n1={} held_wl={} "
                          "d_wl={:+.3f} d_if={:+.3f} threshold={:.3f}",
                          tow, p1.sat_i, p1.sat_ref, hi.signal, lo.signal,
                          it->second.n1, it->second.wl, m.d_wl, m.d_if,
                          config_.hold_release_cyc);
            }

            // Each held extra-wide lane against the float (extra signals only): the float
            // n_lo - n_x must stay within the threshold of the held integer.
            bool extra_bad = false;
            for (const auto& he : it->second.extras) {
                for (const int xi : sp.extras) {
                    if (infos[xi].signal != he.signal) continue;
                    const auto& px = pairs[infos[xi].pair_idx];
                    if (px.state_idx_i < 0 || px.state_idx_i >= nx || px.state_idx_ref < 0
                        || px.state_idx_ref >= nx) break;
                    const double dd_x = x(px.state_idx_i) - x(px.state_idx_ref);
                    const double d_ewl = (dd2 / it->second.lam2 - dd_x / he.lam) - he.ewl;
                    if (std::abs(d_ewl) > config_.hold_release_cyc) {
                        extra_bad = true;
                        log->info("HOLDREL tow={:.1f} pair={}-{} {}/{} held_ewl={} d_ewl={:+.3f} "
                                  "threshold={:.3f}",
                                  tow, p1.sat_i, p1.sat_ref, lo.signal, he.signal, he.ewl, d_ewl,
                                  config_.hold_release_cyc);
                    }
                    break;
                }
            }
            if (extra_bad) ++extra_counters_.releases_caused;
            if (primary_bad || extra_bad) contradicted.emplace_back(p1.sat_i, p1.sat_ref);
        }
        if (!contradicted.empty()) {
            auto sats = chooseReleaseSatellites_(held_seen, contradicted);
            if (config_.search_includes_pivot) {   // a frozen pivot is never refloated: its pairs' satellites are
                const bool had_pivot = std::any_of(sats.begin(), sats.end(),
                                                   [this](const std::string& v) { return frozen_pivots_.count(v) > 0; });
                if (had_pivot) {
                    ++search_pivot_counters_.pivot_releases_redirected;
                    sats = redirectPivotRelease(sats, contradicted, frozen_pivots_);
                }
            }
            for (const auto& sat : sats) {
                released.insert(sat);
                result.release_satellites.push_back(sat);
                ++n_hold_releases_;
                log->info("HOLDREL tow={:.1f} refloat sat={} (total {})", tow, sat,
                          n_hold_releases_);
            }
            for (auto it = held_pairs_.begin(); it != held_pairs_.end();) {
                const bool gone = released.count(it->second.sat_i)
                               || released.count(it->second.sat_ref);
                it = gone ? held_pairs_.erase(it) : std::next(it);
            }
        }
    }

    // The wide-lane decision by the iono-free phase (wl_branch_check), with what it
    // collects over this epoch's pairs.
    const bool   branch_check = wlBranchActive();
    const double branch_tow   = observations.empty() ? 0.0 : observations.front().time.tow;
    WlBranchEpoch branch_epoch;
    if (branch_check || config_.wl_admit_rounding_test) pruneWlBranchRuns_(branch_tow);

    for (const WlcGroup& g : ep.groups) {
        // Two primary frequencies are needed: exactly two signals, or with the extra
        // signals on, the two signals on the constellation's primary bands.
        const auto& infos = g.signals;
        const PrimaryExtraSplit& sp = g.split;
        if (!sp.usable) continue;

        // f1 is the higher primary frequency, f2 the lower.
        const auto& hi = infos[sp.hi];
        const auto& lo = infos[sp.lo];
        const auto& p_a = pairs[hi.pair_idx];   // the satellite pair (both signals share it)
        if (!released.empty() && (released.count(p_a.sat_i) || released.count(p_a.sat_ref)))
            continue;

        // The DD widelane integer: from the float states (wl_from_float) or from
        // the MW detector's resolved WL map.
        int wl_int_i = 0, wl_int_ref = 0;   // MW per-satellite integers (MW source only)
        int dd_wl    = 0;
        if (config_.wl_from_float && branch_check) {
            // The code and the ionosphere-free phase decide together; the decision
            // table is decideWlBranch.
            const FloatWidelane fw = floatWidelane_(pairs[hi.pair_idx], pairs[lo.pair_idx],
                                                    hi.wavelength, lo.wavelength, x, P);
            const bool ok = decideWlBranchOfPair_(
                pairs[hi.pair_idx], pairs[lo.pair_idx], hi.wavelength, lo.wavelength,
                hi.freq, lo.freq, fw, x, P, branch_tow, branch_epoch, dd_wl);
            if (!observations.empty()) {
                log->info("WLFLOAT tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} "
                          "w={:.4f} sigma={:.4f} dd_wl={} admitted={}",
                          observations.front().time.tow, p_a.sat_i, p_a.sat_ref,
                          hi.signal, lo.signal, fw.w, fw.sigma,
                          ok ? static_cast<long>(dd_wl) : static_cast<long>(std::lround(fw.w)),
                          ok ? 1 : 0);
            }
            if (!ok) continue;
        } else if (config_.wl_from_float) {
            const FloatWidelane fw = floatWidelane_(pairs[hi.pair_idx], pairs[lo.pair_idx],
                                                    hi.wavelength, lo.wavelength, x, P);
            const double frac = fw.w - std::round(fw.w);
            const bool   cap  = std::isfinite(fw.w) && std::isfinite(fw.sigma)
                             && std::abs(frac) + 3.0 * fw.sigma <= config_.wl_max_frac;
            WlSignalPairRule* const rule = wlSignalPairRule_(p_a.sat_i, hi.signal, lo.signal, hi.freq, lo.freq);
            const bool by_rounding = config_.wl_admit_rounding_test && (!rule || rule->by_rounding);
            bool ok = cap;
            if (by_rounding && std::isfinite(fw.w) && std::isfinite(fw.sigma)) {
                // The rounding form, held over the persistence time with one integer.
                const RoundingVerdict v = roundingVerdict_(pairs[hi.pair_idx], pairs[lo.pair_idx], fw, cap, branch_tow);
                ok = v.ripe;
                if (v.passes && !v.ripe) ++wl_rounding_counters_.waiting;
                if (v.ripe) {
                    ++wl_rounding_counters_.admitted;
                    if (!cap) ++wl_rounding_counters_.admitted_cap_refuses;
                }
                if (!observations.empty())
                    log->info("WLROUND tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} w={:.4f} sigma_w={:.4f} "
                              "p_wrong={:.3e} alpha={:.1e} code={} cap={} run={:.1f} ripe={}{} decision={} reason=plain",
                              observations.front().time.tow, p_a.sat_i, p_a.sat_ref, hi.signal, lo.signal, fw.w,
                              fw.sigma, v.p_wrong, config_.wl_rounding_alpha, v.odds ? "admit" : "refuse",
                              cap ? "admit" : "refuse", v.run_s, v.ripe ? 1 : 0,
                              settleWords(config_.wl_rounding_settle_test, v.settle), v.ripe ? "w0" : "none");
            } else if (config_.wl_admit_sigma_test && std::isfinite(fw.w) && std::isfinite(fw.sigma)) {
                ok = wlCodeAdmitsBySigma(fw.w, fw.sigma, config_.wl_sigma_scale, config_.gate_alpha);
                countWlForm_(ok, cap);
            }
            if (rule && ok) ++rule->admitted;
            if (!observations.empty()) {
                log->info("WLFLOAT tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} "
                          "w={:.4f} sigma={:.4f} dd_wl={} admitted={}",
                          observations.front().time.tow, p_a.sat_i, p_a.sat_ref,
                          hi.signal, lo.signal, fw.w, fw.sigma,
                          static_cast<long>(std::lround(fw.w)), ok ? 1 : 0);
            }
            if (!ok) continue;
            dd_wl = static_cast<int>(std::lround(fw.w));
        } else {
            // WL key format is "SAT_SIG1_SIG2" where SIG1 is on the higher freq.
            // DD_WL = SD_WL(sat_i) - SD_WL(sat_ref)
            const std::string wl_key_i   = p_a.sat_i   + "_" + hi.signal + "_" + lo.signal;
            const std::string wl_key_ref = p_a.sat_ref  + "_" + hi.signal + "_" + lo.signal;

            auto it_i   = wl_ambiguities.find(wl_key_i);
            auto it_ref = wl_ambiguities.find(wl_key_ref);
            if (it_i == wl_ambiguities.end() || it_ref == wl_ambiguities.end()) continue;
            wl_int_i   = it_i->second;
            wl_int_ref = it_ref->second;
            dd_wl      = wl_int_i - wl_int_ref;
        }

        // Maturity gate: the constituent arcs (sat_i and sat_ref, on both
        // frequencies) must have accumulated enough elevation-weighted code
        // information.  A single immature arc fails the ratio test for the whole
        // set, so the gate acts per candidate, not per set.  Both frequencies
        // count: a refloat of the lower-frequency signal alone restarts that arc
        // only, and the pair's widelane then rests on it.
        if (config_.min_arc_info > 0.0) {
            const double info_i = std::min(arcInfoOf_(p_a.sat_i,   hi.signal),
                                           arcInfoOf_(p_a.sat_i,   lo.signal));
            const double info_r = std::min(arcInfoOf_(p_a.sat_ref, hi.signal),
                                           arcInfoOf_(p_a.sat_ref, lo.signal));
            if (std::min(info_i, info_r) < config_.min_arc_info) {
                ++n_skipped_immature;
                continue;
            }
        }

        // Diagnostic: log the MW-derived widelane integers (WLDUMP) so they can be
        // scored against the estimator-free census (scripts/mw_census_allpairs.py);
        // tow lets the comparison window-match the census series.  The N1 search
        // is anchored on dd_wl: a 1-cycle WL error shifts the N1 search target by
        // |shift_coef|, which is f2/(f1+f2) = 0.438 cycles on the narrowlane row
        // and f2/(f1−f2) = 3.53 cycles on the iono-free row (GPS L1/L2).  Either
        // way a wrong WL yields a wrong N1.
        if (!config_.wl_from_float && !observations.empty()) {
            log->info("WLDUMP tow={:.1f} sat_i={} sat_ref={} sig_hi={} sig_lo={} "
                      "wl_i={} wl_ref={} dd_wl={}",
                      observations.front().time.tow, p_a.sat_i, p_a.sat_ref,
                      hi.signal, lo.signal, wl_int_i, wl_int_ref, dd_wl);
        }

        const double f1 = hi.freq;
        const double f2 = lo.freq;
        const double f_sum = f1 + f2;
        const double f_dif = f1 - f2;
        const double lambda_nl = Constants::SPEED_OF_LIGHT / (f1 + f2);

        // A near-degenerate frequency pair makes the iono-free row blow up: the
        // amplification is (f1+f2)/(f1−f2), which is 6.9–9.7 for the usual
        // dual-frequency pairs (GPS L1/L2 8.06, L1/L5 6.90, Galileo E1/E5b 7.56,
        // E1/E6 9.62, BeiDou B1I/B3I 9.67) but 77.7 for an E5a/E5b pair, where a
        // single wrong widelane cycle displaces N_1 by about 38 cycles.  Such a
        // candidate is dropped rather than fixed wrong, and the drop is logged
        // (invariant #4).  This check runs before nlRowCoefficients() and guards
        // that function's f1−f2 divisor.
        if (config_.nl_iono_free_row) {
            constexpr double kIfRowMaxWlAmplification = 20.0;
            const double amplification = (f_dif > 0.0)
                ? f_sum / f_dif
                : std::numeric_limits<double>::infinity();
            if (!(amplification < kIfRowMaxWlAmplification)) {
                log->warn("AR iono-free row: dropping {}-{} {}/{} — WL amplification "
                          "{:.1f}x exceeds {:.1f}x (frequency pair too close; a 1-cycle "
                          "WL error would move N_1 by {:.1f} cyc)",
                          p_a.sat_i, p_a.sat_ref, hi.signal, lo.signal,
                          amplification, kIfRowMaxWlAmplification,
                          std::abs(f2 / f_dif));
                continue;
            }
        }

        // Search functional: which row of the (L1,L2) plane observes N_1.
        // Both rows target the same integer; see nlRowCoefficients().
        const NlRowCoefficients row =
            nlRowCoefficients(f1, f2, hi.wavelength, lo.wavelength,
                              config_.nl_iono_free_row);

        // The extra signals of the pair: their extra-wide lanes against the lower primary
        // signal.  They stay out of the N_1 search and ride on whatever fix the primary
        // pair earns.
        std::vector<ExtraCandidate> extras;
        if (!sp.extras.empty() && (!extraSignalsActive() || ewlFirstActive())) {
            // third_signal_float: the extras stay float; ewl_decided_first: they were decided before this step
            ++extra_counters_.float_pairs;
            extra_counters_.float_signals += static_cast<long long>(sp.extras.size());
        } else if (!sp.extras.empty()) {
            std::vector<ExtraCandidate> to_evaluate;
            for (const int xi : sp.extras)
                to_evaluate.push_back({ infos[xi].pair_idx, infos[xi].signal, infos[xi].wavelength });
            extras = evaluateExtraWideLanes_(pairs, lo.pair_idx, lo.wavelength, to_evaluate, x, P,
                                             branch_tow, !observations.empty());
        }

        nl_candidates.push_back({
            hi.pair_idx, lo.pair_idx,
            f1, f2, hi.wavelength, lo.wavelength,
            dd_wl, lambda_nl,
            row.t_1, row.t_2, row.shift, row.bt_2,
            std::move(extras)
        });
        consumed_dd.insert(hi.pair_idx);
        consumed_dd.insert(lo.pair_idx);
    }

    // A persisted contradiction between the code and the phase names satellites whose
    // receiver-satellite code-bias states the caller returns to their prior.
    if (!branch_epoch.contradicted.empty()) {
        result.bias_reset_satellites =
            chooseReleaseSatellites_(branch_epoch.code_admitted, branch_epoch.contradicted);
        wl_branch_counters_.satellites_returned +=
            static_cast<long long>(result.bias_reset_satellites.size());
        for (const auto& sat : result.bias_reset_satellites)
            log->info("WLBRANCH tow={:.1f} contradiction: code-bias reset requested for sat={}",
                      branch_tow, sat);
    }

    if (n_skipped_immature > 0) {
        // An active gate logs what it removed (invariant #4); otherwise a
        // shrinking candidate set reads as thin data rather than as the gate working.
        log->info("AR maturity gate: {} NL candidate(s) below min_arc_info={:.1f}, "
                  "{} remain", n_skipped_immature, config_.min_arc_info,
                  nl_candidates.size());
    }
    if (nl_candidates.empty()) {
        log->debug("WL-constrained AR: no dual-frequency pairs with known WL");
        result.ending = ArEnding::NoNlCandidate;
        return result;  // empty; the caller stays float (no unconstrained fallback)
    }

    // Build the reduced NL ambiguity vector and covariance.
    //
    // For each NL candidate on the default narrowlane row, the float DD NL
    // ambiguity (in cycles) is:
    //   n_NL = (f1 * DD_1/lam1 + f2 * DD_2/lam2) / (f1+f2)
    //
    // where DD_1, DD_2 are the float DD ambiguities in meters.  The iono-free
    // row uses c_IF/λ_NL instead (see nlRowCoefficients()).
    //
    // Only NL candidates enter the LAMBDA search.  Unpaired DD ambiguities
    // (single-signal DDs without a matching second frequency or WL integer)
    // are excluded: they cannot be properly resolved in the WL/NL
    // framework and would contaminate the ratio test.
    const int n_nl  = static_cast<int>(nl_candidates.size());

    if (n_nl <= 0) {
        log->debug("WL-constrained AR: no NL candidates");
        result.ending = ArEnding::NoNlCandidate;
        return result;
    }

    // Build transformation matrix T (n_nl x pairs.size()) that maps original
    // DD vector to the NL vector.
    const int n_orig = static_cast<int>(pairs.size());
    Eigen::MatrixXd T = Eigen::MatrixXd::Zero(n_nl, n_orig);

    for (int k = 0; k < n_nl; ++k) {
        const auto& nlc = nl_candidates[k];
        // Row entries are in [1/m]: y_dd carries DD ambiguities in metres
        // (λ_i·N_i), so T·y_dd lands in NL cycles.  The row (narrowlane or
        // exact iono-free) was chosen per candidate above.
        T(k, nlc.dd_idx_1) = nlc.t_coef_1;
        T(k, nlc.dd_idx_2) = nlc.t_coef_2;
    }

    // Extract original DD float vector (meters)
    Eigen::VectorXd y_dd(n_orig);
    for (int k = 0; k < n_orig; ++k)
        y_dd(k) = x(pairs[k].state_idx_i) - x(pairs[k].state_idx_ref);

    // Original DD covariance (meters^2)
    Eigen::MatrixXd Qdd(n_orig, n_orig);
    for (int i = 0; i < n_orig; ++i) {
        for (int j = 0; j < n_orig; ++j) {
            int ii = pairs[i].state_idx_i;
            int ir = pairs[i].state_idx_ref;
            int ji = pairs[j].state_idx_i;
            int jr = pairs[j].state_idx_ref;
            Qdd(i, j) = P(ii, ji) - P(ii, jr) - P(ir, ji) + P(ir, jr);
        }
    }

    // Transform to reduced NL space (cycles)
    Eigen::VectorXd y_reduced = T * y_dd;           // [n_NL cycles]
    Eigen::MatrixXd Q_reduced = T * Qdd * T.transpose();
    math::symmetrize(Q_reduced);

    // The pair test in the fraction's own scale (nl_pair_sigma_test) reads the formal
    // sigma before the floor: its receiver-class scale is measured against that sigma.
    const Eigen::VectorXd q_formal_diag = Q_reduced.diagonal();
    // The whole formal matrix, kept only for the search-spectrum and search-covariance lines.
    const Eigen::MatrixXd Q_formal = (config_.log_search_spectrum || config_.log_search_covariance)
                                         ? Q_reduced : Eigen::MatrixXd();

    // Error floor on the searched covariance (nl_sigma_floor_cyc): the formal
    // sigma omits the time-correlated phase errors, so the search, the ratio,
    // the success rate and the per-pair cap all run on the floored matrix.
    if (config_.nl_sigma_floor_cyc > 0.0) {
        std::vector<std::string> ref_of(n_nl);
        for (int k = 0; k < n_nl; ++k) ref_of[k] = pairs[nl_candidates[k].dd_idx_1].sat_ref;
        addSharedReferenceFloor_(Q_reduced, ref_of, config_.nl_sigma_floor_cyc);
    }

    // Diagnostic: pre-fix conditioning of the NL-space matrix MLAMBDA searches.
    // Compared with the post-fix rebuild at each fix site below, it shows
    // whether the Joseph-form pseudo-observation keeps Qb usable for the next
    // epoch or collapses it (the back-substitution failure mode).
    const QbCond qb_pre = qbCondition(Q_reduced);

    // Diagnostic: per-candidate NL sigma against arc age.  Tests whether the
    // sigma_hi floor (about 0.35 cycles, insensitive to both run length and
    // ionosphere_q) is the youngest arc in the set rather than a convergence
    // limit.  One line per candidate per epoch: the candidate's own marginal
    // sigma sqrt(Q_reduced(k,k)) against the age of its two constituent arcs.
    if (!observations.empty()) {
        for (int k = 0; k < n_nl; ++k) {
            const auto& nlc = nl_candidates[k];
            const auto& p1  = pairs[nlc.dd_idx_1];
            const int    age_i  = arcAgeOf_(p1.sat_i,   p1.signal);
            const int    age_r  = arcAgeOf_(p1.sat_ref, p1.signal);
            const double info_i = arcInfoOf_(p1.sat_i,   p1.signal);
            const double info_r = arcInfoOf_(p1.sat_ref, p1.signal);
            log->info("ARCAGE tow={:.1f} sat_i={} sat_ref={} sig={} "
                      "age_i={} age_ref={} age_min={} "
                      "info_i={:.2f} info_ref={:.2f} info_min={:.2f} "
                      "sig_k={:.4f} n_nl={}",
                      observations.front().time.tow, p1.sat_i, p1.sat_ref, p1.signal,
                      age_i, age_r, std::min(age_i, age_r),
                      info_i, info_r, std::min(info_i, info_r),
                      std::sqrt(std::max(Q_reduced(k, k), 0.0)), n_nl);
        }
    }
    // Rebuilds Q_reduced from an updated full covariance with the same T and pairs.
    auto rebuildQnl = [&](const Eigen::MatrixXd& P_new) {
        Eigen::MatrixXd Qdd_new(n_orig, n_orig);
        for (int i = 0; i < n_orig; ++i)
            for (int j = 0; j < n_orig; ++j) {
                const int ii = pairs[i].state_idx_i,  ir = pairs[i].state_idx_ref;
                const int ji = pairs[j].state_idx_i,  jr = pairs[j].state_idx_ref;
                Qdd_new(i, j) = P_new(ii, ji) - P_new(ii, jr) - P_new(ir, ji) + P_new(ir, jr);
            }
        Eigen::MatrixXd Q = T * Qdd_new * T.transpose();
        return Eigen::MatrixXd(0.5 * (Q + Q.transpose()));
    };

    // The extra signals of a fixed pair (extra_signals): each gets N_x = N_lo - E with
    // N_lo = N_1 - W the integer of the lower primary signal.  They are added to the fix
    // as one more pseudo-observation row each, the same row the primary signals have,
    // so the hold pins them with the same variance.  With the key off every list is
    // empty and no row is added.
    struct FixedExtra {
        int pair_idx;                            // index of the extra signal's DD pair
        AmbiguityResolution::HeldExtraFix fix;   // its integer, extra-wide lane and wavelength
    };
    auto fixExtrasOf = [](const NlCandidate& nlc, long n1_int) {
        std::vector<FixedExtra> out;
        const long n_lo = n1_int - nlc.dd_wl;
        for (const ExtraCandidate& ex : nlc.extras)
            out.push_back({ ex.pair_idx,
                            { ex.signal, ex.lam, ex.ewl, static_cast<int>(n_lo - ex.ewl) } });
        return out;
    };
    auto heldExtrasOf = [](const std::vector<FixedExtra>& fixed) {
        std::vector<AmbiguityResolution::HeldExtraFix> out;
        for (const FixedExtra& fe : fixed) out.push_back(fe.fix);
        return out;
    };
    // Writes the rows of one pair's fixed extra signals from row @p row on.
    auto addExtraRows = [&](const NlCandidate& nlc, const std::vector<FixedExtra>& fixed,
                            bool partial, Eigen::MatrixXd& H, Eigen::VectorXd& v, int& row) {
        const int nx = static_cast<int>(x.size());
        for (const FixedExtra& fe : fixed) {
            const DdPair& px = pairs[fe.pair_idx];
            if (px.state_idx_i   >= 0 && px.state_idx_i   < nx) H(row, px.state_idx_i)   = +1.0;
            if (px.state_idx_ref >= 0 && px.state_idx_ref < nx) H(row, px.state_idx_ref) = -1.0;
            v(row) = fe.fix.n * fe.fix.lam - (x(px.state_idx_i) - x(px.state_idx_ref));
            result.fixed_dd_rows.push_back({ px.state_idx_i, px.state_idx_ref });
            ++extra_counters_.fixed;
            if (log->should_log(spdlog::level::debug)) {
                log->debug("  {}EWL pair {}-{} {}/{}: N_x_fixed={} ewl={}", partial ? "[PAR] " : "",
                           px.sat_i, px.sat_ref, pairs[nlc.dd_idx_2].signal, fe.fix.signal,
                           fe.fix.n, fe.fix.ewl);
            }
            ++row;
        }
    };

    // Run MLAMBDA on the NL-only set
    // Shift y_reduced so MLAMBDA's integer search aligns with integer N_1.
    //
    // Neither reduced combination is integer-valued on its own; each is N_1
    // displaced by a known multiple of the fixed widelane:
    //
    //   narrowlane   y_reduced(k) = N_1 − [f2/(f1+f2)]·WL   (−0.438·WL, L1/L2)
    //   iono-free    y_reduced(k) = N_1 + [f2/(f1−f2)]·WL   (+3.529·WL, L1/L2)
    //
    // Left unshifted, the narrowlane form with WL=1 sits at N_1 − 0.438, where
    // neither integer is meaningfully closer and the ratio test sees s2/s1 ≈ 1.6
    // regardless of float quality.  Adding the known-WL offset back gives a
    // search variable that is integer in expectation, in both forms:
    //
    //   y_for_mlambda(k) = y_reduced(k) + shift_coef·WL_int  =  N_1 + noise
    //
    // afix_n1 is then shifted back to the reduced form so the back-transform
    // expressions below keep one form.  Q_reduced is unchanged: a constant
    // per-row shift moves the mean, not the covariance.
    Eigen::VectorXd nl_shift(n_nl);
    for (int k = 0; k < n_nl; ++k) {
        const auto& nlc = nl_candidates[k];
        nl_shift(k) = nlc.shift_coef * static_cast<double>(nlc.dd_wl);
    }
    const Eigen::VectorXd y_for_mlambda = y_reduced + nl_shift;

    // What the pair conditions read as a pair's variance: a pair already held is no new arc, also where a change of
    // reference satellite has carried its sigma above their bound (nl_pair_held_through_reference).
    Eigen::VectorXd q_conditions = q_formal_diag;
    if (config_.nl_pair_held_through_reference && pairConditionsActive())
        for (int k = 0; k < n_nl; ++k) {
            if (!candidateHeld_(nl_candidates[k], pairs, P)) continue;
            if (q_formal_diag(k) > kPairNewArcSigmaCyc * kPairNewArcSigmaCyc) ++fixing_gate_counters_.held_over_bound;
            q_conditions(k) = 0.0;
        }

    // The settle condition's runs (nl_pair_settle_test): each candidate's float and formal variance
    // at its run's first call, read before this call is appended.
    std::vector<double> settle_y0, settle_q0;
    std::vector<bool>   settle_has_run;
    if (config_.nl_pair_sigma_test && config_.nl_pair_settle_test) {
        std::vector<std::string> keys(n_nl);
        std::vector<int>         wl(n_nl);
        for (int k = 0; k < n_nl; ++k) {
            const auto& nlc = nl_candidates[k];
            keys[k] = pairs[nlc.dd_idx_1].sat_i + "-" + pairs[nlc.dd_idx_1].sat_ref + "/"
                    + pairs[nlc.dd_idx_1].signal + "/" + pairs[nlc.dd_idx_2].signal;
            wl[k] = nlc.dd_wl;
        }
        pairRuns_(keys, wl, y_for_mlambda, q_conditions, settle_y0, settle_q0, settle_has_run);
    }

    // How long each candidate's arcs have stood: the pair test's floor is for settled ones (nl_pair_test_floor_cyc).
    const std::vector<double> candidate_age_s =
        pairTestFloorActive() ? candidateAges_(nl_candidates, pairs, observations) : std::vector<double>();

    // Stage S8 for a kept subset of the candidates (partial fixing, or the free
    // candidates of search_unheld_only): two pseudo-observation rows per kept candidate
    // (both primary signals) and one per fixed extra signal, at the hold variance, from
    // integers in the N_1-aligned domain.  @p par_lines writes the "[PAR]" debug lines of
    // partial fixing.
    auto writeBackKept = [&](const std::vector<int>& kept, const Eigen::VectorXd& afix_cycles,
                             bool par_lines) {
        const int nx = static_cast<int>(x.size());
        const int m  = static_cast<int>(kept.size());
        std::vector<std::vector<FixedExtra>> kept_extras(m);
        int n_extra_rows = 0;
        for (int a = 0; a < m; ++a) {
            kept_extras[a] = fixExtrasOf(nl_candidates[kept[a]],
                                         std::lround(afix_cycles(a)));
            n_extra_rows += static_cast<int>(kept_extras[a].size());
        }
        Eigen::MatrixXd H = Eigen::MatrixXd::Zero(2 * m + n_extra_rows, nx);
        Eigen::VectorXd v = Eigen::VectorXd::Zero(2 * m + n_extra_rows);
        int extra_row = 2 * m;   // the extra signals' rows follow the primary rows
        for (int a = 0; a < m; ++a) {
            const auto&  nlc        = nl_candidates[kept[a]];
            const double n_nl_fixed = afix_cycles(a) - nl_shift(kept[a]);  // N_1 to reduced
            const double dd1 = (n_nl_fixed + nlc.shift_coef * nlc.dd_wl) * nlc.lam1;
            const double dd2 = (n_nl_fixed + nlc.bt_coef_2 * nlc.dd_wl) * nlc.lam2;
            const auto& p1 = pairs[nlc.dd_idx_1];
            const auto& p2 = pairs[nlc.dd_idx_2];
            if (p1.state_idx_i   >= 0 && p1.state_idx_i   < nx) H(2 * a,     p1.state_idx_i)   = +1.0;
            if (p1.state_idx_ref >= 0 && p1.state_idx_ref < nx) H(2 * a,     p1.state_idx_ref) = -1.0;
            v(2 * a)     = dd1 - (x(p1.state_idx_i) - x(p1.state_idx_ref));
            if (p2.state_idx_i   >= 0 && p2.state_idx_i   < nx) H(2 * a + 1, p2.state_idx_i)   = +1.0;
            if (p2.state_idx_ref >= 0 && p2.state_idx_ref < nx) H(2 * a + 1, p2.state_idx_ref) = -1.0;
            v(2 * a + 1) = dd2 - (x(p2.state_idx_i) - x(p2.state_idx_ref));
            result.fixed_dd_rows.push_back({ p1.state_idx_i, p1.state_idx_ref });
            result.fixed_dd_rows.push_back({ p2.state_idx_i, p2.state_idx_ref });
            if (config_.hold_release_cyc > 0.0) {
                result.held_pairs.push_back({ p1.sat_i, p1.sat_ref, p1.signal, p2.signal,
                                              nlc.f1, nlc.f2, nlc.lam1, nlc.lam2,
                                              static_cast<int>(std::lround(afix_cycles(a))),
                                              nlc.dd_wl, heldExtrasOf(kept_extras[a]) });
            }
            if (par_lines && log->should_log(spdlog::level::debug)) {
                log->debug("  [PAR] NL pair {}-{} {}/{}: N_1_fixed={} dd_wl={}, DD1={:.3f}m DD2={:.3f}m",
                           p1.sat_i, p1.sat_ref, p1.signal, p2.signal,
                           static_cast<int>(std::lround(afix_cycles(a))), nlc.dd_wl, dd1, dd2);
            }
            addExtraRows(nlc, kept_extras[a], par_lines, H, v, extra_row);
        }
        Eigen::MatrixXd R = Eigen::MatrixXd::Identity(2 * m + n_extra_rows, 2 * m + n_extra_rows)
                          * config_.hold_variance;
        KalmanFilter::josephPseudoUpdate(x, P, H, v, R,
                                         result.fixed_state, result.fixed_covariance);
    };

    // The search over the not-yet-held candidates (search_unheld_only): stage S7 on the
    // free candidates conditioned on the held ones, then S8 for the free pairs only.
    // A held pair is neither searched nor written again.
    if (config_.search_unheld_only) {
        const UnheldSearch us = searchUnheld_(nl_candidates, pairs, P, T, y_for_mlambda, Q_reduced);
        ++unheld_counters_.searches;
        ++(us.ending == ArEnding::AllHeld ? unheld_counters_.all_held : unheld_counters_.free_searched);
        if (us.bound_would_fire) ++unheld_counters_.bound_would_fire;
        if (us.ending == ArEnding::Degenerate) ++unheld_counters_.degenerate;
        result.ending       = us.ending;
        result.search_ratio = us.ratio;
        if (log->should_log(spdlog::level::debug)) {
            log->debug("UNHELD tow={:.1f} n_free={} n_held={} ratio={:.3e} p_s={:.5f} max_frac={:.3f} "
                       "min_eig={:.3e} hold_scale={:.3e} bound_would_fire={} ending={}",
                       ep.tow, us.free.size(), us.held.size(), us.ratio, us.p_s, us.max_frac,
                       us.min_eig, us.hold_scale, us.bound_would_fire ? 1 : 0, arEndingName(us.ending));
        }
        if (us.ending != ArEnding::Fixed) return result;   // nothing searched, or refused: nothing written
        const int m = static_cast<int>(us.free.size());
        for (int a = 0; a < m; ++a) {
            const auto&  nlc        = nl_candidates[us.free[a]];
            const double n_nl_fixed = us.afix(a) - nl_shift(us.free[a]);
            log->debug("  NL pair {}-{} {}/{}: N_1_float={:.3f} N_1_fixed={} dd_wl={}, "
                       "DD1={:.3f}m DD2={:.3f}m",
                       pairs[nlc.dd_idx_1].sat_i, pairs[nlc.dd_idx_1].sat_ref,
                       pairs[nlc.dd_idx_1].signal, pairs[nlc.dd_idx_2].signal,
                       us.y_cond(a), static_cast<int>(std::lround(us.afix(a))), nlc.dd_wl,
                       (n_nl_fixed + nlc.shift_coef * nlc.dd_wl) * nlc.lam1,
                       (n_nl_fixed + nlc.bt_coef_2 * nlc.dd_wl) * nlc.lam2);
        }
        writeBackKept(us.free, us.afix, false);
        ++unheld_counters_.fixed;
        unheld_counters_.pairs_installed   += m;
        unheld_counters_.held_conditioning += static_cast<long long>(us.held.size());
        result.success   = true;
        result.num_fixed = m;
        result.ratio     = us.ratio;
        result.p_succ    = us.p_s;
        result.ending    = ArEnding::Fixed;
        reportFix_(ep, WlcFixPath::Unheld, n_nl, m, us.ratio, us.p_s, us.max_frac,             // S9
                   qb_pre, qbCondition(rebuildQnl(result.fixed_covariance)));
        return result;
    }

    Eigen::VectorXd afix_n1;       // integer N_1 candidates (cycles)
    Eigen::VectorXd s;
    Eigen::VectorXd d_lambda;      // post-reduction LDL diagonal (for bootstrap P_s)
    if (!mlambda(y_for_mlambda, Q_reduced, afix_n1, s, &d_lambda)) {
        log->debug("WL-constrained AR: MLAMBDA failed on NL problem");
        result.ending = ArEnding::SearchFailed;
        return result;
    }
    // Convert back to the reduced representation expected by the back-transform
    // code below: afix_reduced = N_1 − shift_coef · WL_int, which is
    // N_1 − [f2/(f1+f2)] · WL_int on the narrowlane row.
    Eigen::VectorXd afix_reduced = afix_n1 - nl_shift;

    if (s(0) <= 0.0 || s(1) <= 0.0) {
        log->debug("WL-constrained AR: invalid distances s1={:.6f} s2={:.6f}", s(0), s(1));
        result.ending = ArEnding::SearchFailed;
        return result;
    }

    result.ratio = s(1) / s(0);
    result.search_ratio = result.ratio;
    if (config_.log_search_spectrum) logSearchSpectrum_(ep.tow, y_for_mlambda, Q_formal, s, d_lambda);
    if (config_.log_search_candidates) {   // log only: the searched pairs, their floats and the best integers
        std::string body;
        for (int k = 0; k < n_nl; ++k) {
            const auto& nlc = nl_candidates[k];
            body += fmt::format(" {}-{}:{:.4f}:{}:{}", pairs[nlc.dd_idx_1].sat_i, pairs[nlc.dd_idx_1].sat_ref,
                                y_for_mlambda(k), static_cast<long>(std::lround(afix_n1(k))), nlc.dd_wl);
        }
        log->info("NLCAND tow={:.1f} n={} s1={:.6f} s2={:.6f}{}", ep.tow, n_nl, s(0), s(1), body);
    }
    if (config_.log_search_covariance) {   // log only: the searched covariance, floored and formal
        std::vector<std::string> labels;
        labels.reserve(static_cast<std::size_t>(n_nl));
        for (int k = 0; k < n_nl; ++k)
            labels.push_back(pairs[nl_candidates[k].dd_idx_1].sat_i + "-" + pairs[nl_candidates[k].dd_idx_1].sat_ref);
        log->info("{}", formatSearchCovarianceLine(ep.tow, labels, y_for_mlambda, Q_reduced, Q_formal));
    }
    log->info("WL-constrained AR: {} NL ambs, ratio={:.2f} (threshold={:.1f})",
              n_nl, result.ratio, config_.ratio_threshold);

    // Full-set acceptance battery (rationale in resolve()).  p_s and
    // max_pair_frac are hoisted for the success log; on failure the resolver
    // tries a partial-subset NL fix (when enabled) or stays float.  The
    // bootstrap success rate must reach the configured min_success_rate (e.g.
    // 0.999 for a 0.1% probability of accepting a wrong-integer fix); the
    // per-pair frac cap catches a borderline integer set where one pair sits
    // near a half-cycle boundary.
    double p_s           = 0.0;
    double max_pair_frac = 0.0;
    int    worst_pair_k  = -1;
    bool   full_ok       = true;
    ArEnding refused_by  = ArEnding::None;   // the battery's first refusal of the full set
    PairFloorTest pair_test;                 // the pair test of the full set, when the battery comes to it

    const double log_odds = searchLogOdds(s(0), s(1));
    const bool ratio_refuses = config_.ratio_odds_form ? !(log_odds >= kPairSmallCallMinLogOdds)
                                                       : result.ratio < config_.ratio_threshold;
    if (config_.ratio_odds_form) {
        ++ratio_odds_counters_.tested;
        const bool old_refuses = result.ratio < config_.ratio_threshold;
        if (ratio_refuses && !old_refuses) ++ratio_odds_counters_.refused_ratio_admits;
        if (!ratio_refuses && old_refuses) ++ratio_odds_counters_.admitted_ratio_refuses;
    }
    if (ratio_refuses) {
        if (config_.ratio_odds_form)
            log->info("WL-constrained AR odds test failed: log-odds {:.2f} < {:.2f} (ratio {:.2f})", log_odds,
                      kPairSmallCallMinLogOdds, result.ratio);
        else
            log->info("WL-constrained AR ratio test failed: {:.2f} < {:.1f}",
                      result.ratio, config_.ratio_threshold);
        full_ok = false;
        refused_by = ArEnding::RatioLow;
    } else if (!config_.no_ratio_upper_bound && result.ratio > config_.ratio_upper_bound) {
        log->warn("WL-constrained AR rejecting fix: ratio={:.3e} > upper bound {:.1e} "
                  "(degenerate covariance — staying float).",
                  result.ratio, config_.ratio_upper_bound);
        full_ok = false;
        refused_by = ArEnding::RatioHigh;
    } else {
        if (config_.no_ratio_upper_bound && result.ratio > config_.ratio_upper_bound) {
            ++fixing_gate_counters_.ratio_over_old_bound;
            log->info("WL-constrained AR: ratio={:.3e} above the old upper bound {:.1e} goes on "
                      "to the success-rate and pair tests (no_ratio_upper_bound)",
                      result.ratio, config_.ratio_upper_bound);
        }
        p_s = computeBootstrapSuccessRate(d_lambda);
        if (p_s < config_.min_success_rate) {
            log->info("WL-constrained AR rejecting fix despite passing ratio "
                      "({:.2f}): bootstrap P_s={:.5f} < min_success_rate={:.4f}",
                      result.ratio, p_s, config_.min_success_rate);
            full_ok = false;
            refused_by = ArEnding::SuccessRate;
        } else if (config_.nl_pair_sigma_test) {
            pair_test = pairTestBySigma_(y_for_mlambda, afix_n1, q_formal_diag, n_nl, candidate_age_s,
                                         max_pair_frac, worst_pair_k);
            if (pair_test.test.refuse) {
                const auto& nlc = nl_candidates[worst_pair_k];
                log->info("WL-constrained AR rejecting fix despite passing ratio ({:.2f}) and "
                          "P_s={:.5f}: pair {}-{} |frac|={:.3f} cyc over its scaled sigma "
                          "exceeds the pair test (nl_pair_sigma_test)",
                          result.ratio, p_s, pairs[nlc.dd_idx_1].sat_i, pairs[nlc.dd_idx_1].sat_ref,
                          max_pair_frac);
                full_ok = false;
                refused_by = ArEnding::PairFrac;
            } else if (pairConditionsActive()
                       && pairConditionsRefuse_({ nl_candidates, pairs, y_for_mlambda, afix_n1, q_conditions,
                                                  Q_reduced, ep.tow },
                                                settle_y0, settle_q0, settle_has_run)) {
                log->info("WL-constrained AR rejecting fix despite passing ratio ({:.2f}), P_s={:.5f} "
                          "and the pair test: the settle or common-fraction condition refuses it",
                          result.ratio, p_s);
                full_ok = false;
                refused_by = ArEnding::PairFrac;
            } else {
                // Each pair's odds of its integer against the next from its own stated sd, logged at every fix the
                // tests above admit; nl_pair_odds_gate: a pair under 1 / (1 - min_success_rate) refuses the fix.
                std::vector<double> fr(static_cast<std::size_t>(n_nl)), sg(static_cast<std::size_t>(n_nl));
                for (int k = 0; k < n_nl; ++k) {
                    fr[static_cast<std::size_t>(k)] = y_for_mlambda(k) - afix_n1(k);
                    sg[static_cast<std::size_t>(k)] = q_formal_diag(k) > 0.0 ? std::sqrt(q_formal_diag(k)) : 0.0;
                    const auto& nlc = nl_candidates[k];
                    log->debug("PAIRODDS tow={:.1f} pair={}-{} frac={:.4f} sigma={:.4f} log_odds={:.3f}", ep.tow,
                               pairs[nlc.dd_idx_1].sat_i, pairs[nlc.dd_idx_1].sat_ref, fr[static_cast<std::size_t>(k)],
                               sg[static_cast<std::size_t>(k)],
                               pairIntegerLogOdds(fr[static_cast<std::size_t>(k)], sg[static_cast<std::size_t>(k)]));
                }
                if (config_.nl_pair_odds_gate) {
                    const PairOddsTest og = testPairsByOdds(fr, sg, config_.min_success_rate);
                    ++fixing_gate_counters_.odds_tests;
                    if (og.refuse) {
                        ++fixing_gate_counters_.odds_refused;
                        const auto& nlc = nl_candidates[og.worst];
                        log->info("WL-constrained AR rejecting fix despite passing ratio ({:.2f}), P_s={:.5f} and the "
                                  "pair tests: pair {}-{} frac={:.3f} sigma={:.3f} has odds {:.3g} < {:.3g} = "
                                  "1 / (1 - min_success_rate) (nl_pair_odds_gate)",
                                  result.ratio, p_s, pairs[nlc.dd_idx_1].sat_i, pairs[nlc.dd_idx_1].sat_ref,
                                  fr[static_cast<std::size_t>(og.worst)], sg[static_cast<std::size_t>(og.worst)],
                                  std::exp(std::min(og.min_log_odds, 700.0)), std::exp(og.log_level));
                        full_ok = false;
                        refused_by = ArEnding::PairFrac;
                    }
                }
            }
        } else {
            for (int k = 0; k < n_nl; ++k) {
                const double per_pair = std::abs(y_for_mlambda(k) - afix_n1(k));
                if (per_pair > max_pair_frac) {
                    max_pair_frac = per_pair;
                    worst_pair_k  = k;
                }
            }
            if (max_pair_frac > config_.nl_max_per_pair_frac) {
                const auto& nlc = nl_candidates[worst_pair_k];
                log->info("WL-constrained AR rejecting fix despite passing ratio "
                          "({:.2f}) and P_s={:.5f}: pair {}-{} has |frac|={:.3f} cyc > "
                          "nl_max_per_pair_frac={:.3f}",
                          result.ratio, p_s,
                          pairs[nlc.dd_idx_1].sat_i, pairs[nlc.dd_idx_1].sat_ref,
                          max_pair_frac, config_.nl_max_per_pair_frac);
                full_ok = false;
                refused_by = ArEnding::PairFrac;
            }
        }
    }

    if (pair_test.admits()) {   // the floor let the call through: an event, with its pairs
        if (full_ok) ++fixing_gate_counters_.pair_floor.passed;
        std::string body;
        for (const int k : pair_test.over) {
            const DdPair& p = pairs[nl_candidates[k].dd_idx_1];
            body += fmt::format(" {}-{}:{:.4f}:{:.4f}:{:.0f}", p.sat_i, p.sat_ref, y_for_mlambda(k) - afix_n1(k),
                                std::sqrt(q_formal_diag(k)), candidate_age_s[k]);
        }
        log->info("PAIRFLOOR tow={:.1f} n={} plain_stat={:.3f} stat={:.3f} threshold={:.3f} passed={}{}", ep.tow, n_nl,
                  pair_test.plain.max_stat, pair_test.test.max_stat, pair_test.test.threshold, full_ok ? 1 : 0, body);
    }

    if (!full_ok) {
        result.ending = refused_by;
        if (!config_.enable_partial_ar) return result;

        // Partial AR: retry on the first subset of NL candidates, in greedy
        // backward elimination, that clears the battery.  The search runs in
        // the N_1-aligned domain (y_for_mlambda); each kept candidate
        // back-transforms to its two signal-domain DD rows as the full-set path
        // below does.
        PartialFix pf = selectFixableSubset_(y_for_mlambda, Q_reduced);
        if (!pf.success) {
            reportFix_(ep, WlcFixPath::Reject, n_nl, 0, result.ratio, 0.0, 0.0, qb_pre, QbCond{});   // S9
            return result;
        }

        writeBackKept(pf.kept, pf.afix_cycles, true);   // S8
        const int m = static_cast<int>(pf.kept.size());
        result.success   = true;
        result.num_fixed = m;
        result.ratio     = pf.ratio;
        result.p_succ    = pf.p_s;
        result.ending    = ArEnding::FixedPartial;
        reportFix_(ep, WlcFixPath::Partial, n_nl, m, pf.ratio, pf.p_s, pf.max_frac,          // S9
                   qb_pre, qbCondition(rebuildQnl(result.fixed_covariance)));
        return result;
    }

    // Back-transform: recover fixed DD ambiguities in meters.  By construction
    // n_reduced_fixed + shift_coef·WL = N_1 and + bt_coef_2·WL = N_2 = N_1 − WL,
    // for either search row:
    //   DD_1 [m] = N_1 · lam1
    //   DD_2 [m] = N_2 · lam2
    Eigen::VectorXd afix_orig(n_orig);
    afix_orig.setZero();

    for (int k = 0; k < n_nl; ++k) {
        const auto& nlc = nl_candidates[k];
        const double n_nl_fixed = afix_reduced(k);

        afix_orig(nlc.dd_idx_1) = (n_nl_fixed + nlc.shift_coef * nlc.dd_wl) * nlc.lam1;
        afix_orig(nlc.dd_idx_2) = (n_nl_fixed + nlc.bt_coef_2 * nlc.dd_wl) * nlc.lam2;

        const double n1_float = y_for_mlambda(k);   // searched as N_1 + noise
        const int    n1_int   = static_cast<int>(std::lround(afix_n1(k)));
        log->debug("  NL pair {}-{} {}/{}: N_1_float={:.3f} N_1_fixed={} dd_wl={}, "
                   "DD1={:.3f}m DD2={:.3f}m",
                   pairs[nlc.dd_idx_1].sat_i, pairs[nlc.dd_idx_1].sat_ref,
                   pairs[nlc.dd_idx_1].signal, pairs[nlc.dd_idx_2].signal,
                   n1_float, n1_int, nlc.dd_wl,
                   afix_orig(nlc.dd_idx_1), afix_orig(nlc.dd_idx_2));
    }

    // Apply the fixed integer DD ambiguities as Kalman pseudo-observations
    // rather than by direct state/covariance overwrite.
    //
    // The back-substitution form
    //     x_fixed = x − Qab · Qbb⁻¹ · (y_dd − a_int)
    //     P_fixed = P  − Qab · Qbb⁻¹ · Qab'
    // is mathematically equivalent to a perfect (R = 0) measurement of
    // the integer.  After it, the ambiguity rows of P_fixed have
    // near-zero variance and the next epoch's LAMBDA call sees a
    // near-singular Qb in the integer search, which produces
    // meaningless ratios (s2 ≈ s1 with both huge, or ratios of order
    // 1e13 that trip the upper-bound guard).
    //
    // The Kalman pseudo-observation form below applies the same
    // integer values through a finite-variance measurement update.  Each
    // fixed DD becomes a 2-state row (+1 on sat_i, −1 on sat_ref)
    // with z = integer-fixed DD value in meters and R = hold_variance.
    // The Joseph form keeps the covariance positive-definite, so the
    // ambiguity columns retain the small but nonzero variance set by
    // R.  The next epoch's AR sees a well-conditioned Qb and can
    // either re-confirm the same fix (tightening further, converging
    // toward the integer) or detect a slip through the residual.
    std::vector<std::vector<FixedExtra>> pair_extras(n_nl);
    int n_extra_rows = 0;
    for (int k = 0; k < n_nl; ++k) {
        pair_extras[k] = fixExtrasOf(nl_candidates[k], std::lround(afix_n1(k)));
        n_extra_rows += static_cast<int>(pair_extras[k].size());
    }
    const int n_fixed_dd = 2 * n_nl + n_extra_rows;
    const int nx = static_cast<int>(x.size());

    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(n_fixed_dd, nx);
    Eigen::VectorXd v = Eigen::VectorXd::Zero(n_fixed_dd);
    int extra_row = 2 * n_nl;   // the extra signals' rows follow the primary rows

    for (int k = 0; k < n_nl; ++k) {
        const auto& nlc = nl_candidates[k];
        const auto& p1 = pairs[nlc.dd_idx_1];
        const auto& p2 = pairs[nlc.dd_idx_2];

        // Row 2k: DD_1 = a_i_1 - a_ref_1 = afix_orig(dd_idx_1)
        if (p1.state_idx_i   >= 0 && p1.state_idx_i   < nx) H(2 * k,     p1.state_idx_i)   = +1.0;
        if (p1.state_idx_ref >= 0 && p1.state_idx_ref < nx) H(2 * k,     p1.state_idx_ref) = -1.0;
        v(2 * k)     = afix_orig(nlc.dd_idx_1) - (x(p1.state_idx_i) - x(p1.state_idx_ref));

        // Row 2k+1: DD_2 constraint
        if (p2.state_idx_i   >= 0 && p2.state_idx_i   < nx) H(2 * k + 1, p2.state_idx_i)   = +1.0;
        if (p2.state_idx_ref >= 0 && p2.state_idx_ref < nx) H(2 * k + 1, p2.state_idx_ref) = -1.0;
        v(2 * k + 1) = afix_orig(nlc.dd_idx_2) - (x(p2.state_idx_i) - x(p2.state_idx_ref));
        result.fixed_dd_rows.push_back({ p1.state_idx_i, p1.state_idx_ref });
        result.fixed_dd_rows.push_back({ p2.state_idx_i, p2.state_idx_ref });
        if (config_.hold_release_cyc > 0.0) {
            result.held_pairs.push_back({ p1.sat_i, p1.sat_ref, p1.signal, p2.signal,
                                          nlc.f1, nlc.f2, nlc.lam1, nlc.lam2,
                                          static_cast<int>(std::lround(afix_n1(k))),
                                          nlc.dd_wl, heldExtrasOf(pair_extras[k]) });
        }
        addExtraRows(nlc, pair_extras[k], false, H, v, extra_row);
    }

    Eigen::MatrixXd R   = Eigen::MatrixXd::Identity(n_fixed_dd, n_fixed_dd) * config_.hold_variance;
    KalmanFilter::josephPseudoUpdate(x, P, H, v, R,
                                     result.fixed_state, result.fixed_covariance);

    result.success = true;
    result.num_fixed = n_nl;
    result.p_succ  = p_s;
    result.ending  = ArEnding::Fixed;

    reportFix_(ep, WlcFixPath::Full, n_nl, n_nl, result.ratio, p_s, max_pair_frac,            // S9
               qb_pre, qbCondition(rebuildQnl(result.fixed_covariance)));
    return result;
}

// ===========================================================================
// WL-constrained resolution: the stages (kWlcStages)
// ===========================================================================

std::shared_ptr<spdlog::logger> AmbiguityResolver::wlcLog_(const WlcEpoch& ep) const {
    // The logger fetched once by S1; a stage driven alone (a unit test) fetches it.
    return ep.log ? ep.log : log_manager_.getLogger("ambiguity_resolver");
}

void AmbiguityResolver::groupSatellitePairs_(const std::vector<DdPair>& pairs,
                                             const std::vector<PppObservation>& observations,
                                             WlcEpoch& ep) const {
    ep.log       = log_manager_.getLogger("ambiguity_resolver");
    ep.tow       = observations.empty() ? 0.0 : observations.front().time.tow;
    ep.log_lines = !observations.empty();

    // Build satellite -> observation map for system/frequency lookup
    std::map<std::string, const PppObservation*> obs_map;
    for (const auto& obs : observations)
        obs_map[obs.satellite] = &obs;

    // Group DD pairs by satellite pair key (sat_i + "|" + sat_ref): the WL/NL transform
    // needs the signals of one satellite pair together.
    std::map<std::string, std::vector<WlcSignal>> by_key;
    for (int k = 0; k < static_cast<int>(pairs.size()); ++k) {
        const auto& p = pairs[k];
        auto obs_it = obs_map.find(p.sat_i);
        if (obs_it == obs_map.end()) continue;
        const auto& obs = *obs_it->second;

        const double freq = ppp_utils_.getFrequency(p.signal, obs.system, obs.satellite);
        const double wl   = ppp_utils_.getWavelength(obs.system, p.signal, obs.satellite);
        if (!(std::isfinite(freq) && freq > 0.0 && std::isfinite(wl) && wl > 0.0)) continue;

        by_key[p.sat_i + "|" + p.sat_ref].push_back({ k, p.signal, freq, wl });
    }

    // The primary two signals of a satellite pair and its extras.  With the extra
    // signals off the table is empty and the rule is the one from before the key: a
    // pair is processed only when it has exactly two signals.
    const std::map<std::string, std::string> no_primary_bands;
    const auto& primary_bands = primarySplitActive() ? config_.primary_bands : no_primary_bands;
    ep.groups.clear();
    ep.groups.reserve(by_key.size());
    for (auto& [key, signals] : by_key) {
        std::vector<PairSignal> named;
        named.reserve(signals.size());
        for (const auto& s : signals) named.push_back({ s.signal, s.freq });
        const std::string system = systemName(systemOfSat(pairs[signals.front().pair_idx].sat_i));
        WlcGroup g;
        g.key     = key;
        g.split   = splitPrimaryAndExtra(system, named, primary_bands);
        g.signals = std::move(signals);
        ep.groups.push_back(std::move(g));
    }
}

void AmbiguityResolver::reportFix_(const WlcEpoch& ep, WlcFixPath path, int n_nl, int n_fixed, double ratio,
                                   double p_s, double max_frac,
                                   const QbCond& qb_pre, const QbCond& qb_post) {
    const auto& log = wlcLog_(ep);
    if (path == WlcFixPath::Reject) {
        log->info("Partial AR (WL/NL): no fixable subset found ({} NL candidates); staying float", n_nl);
        log->info("QBCOND path=reject n_nl={} nfix=0 R={:.3e} "
                  "pre_cond={:.4e} pre_sig_lo={:.4e} pre_sig_hi={:.4e} "
                  "post_cond=0 post_sig_lo=0 post_sig_hi=0 cond_ratio=0 siglo_ratio=0 ratio={:.2f}",
                  n_nl, config_.hold_variance,
                  qb_pre.cond, qb_pre.sig_lo, qb_pre.sig_hi, ratio);
        return;
    }
    if (path == WlcFixPath::Partial) {
        log->info("Partial AR (WL/NL) succeeded (Kalman pseudo-obs, R={:.4f} m²): {}/{} NL pairs fixed, "
                  "ratio={:.2f}, P_s={:.5f}, max|frac|={:.3f} cyc",
                  config_.hold_variance, n_fixed, n_nl, ratio, p_s, max_frac);
    } else if (path == WlcFixPath::Unheld) {
        log->info("Unheld AR (WL/NL) succeeded (Kalman pseudo-obs, R={:.4f} m²): {} free NL pairs fixed, "
                  "{} held, ratio={:.2f}, P_s={:.5f}, max|frac|={:.3f} cyc",
                  config_.hold_variance, n_fixed, n_nl - n_fixed, ratio, p_s, max_frac);
    } else {
        log->info("WL-constrained AR succeeded (Kalman pseudo-obs, R={:.4f} m²): "
                  "{} NL pairs fixed, ratio={:.2f}, P_s={:.5f}, max|frac|={:.3f} cyc",
                  config_.hold_variance, n_fixed, ratio, p_s, max_frac);
    }
    // Qb conditioning across the fix: the post-fix matrix is the search covariance
    // rebuilt from the fixed covariance.
    log->info("QBCOND path={} n_nl={} nfix={} R={:.3e} "
              "pre_cond={:.4e} pre_sig_lo={:.4e} pre_sig_hi={:.4e} "
              "post_cond={:.4e} post_sig_lo={:.4e} post_sig_hi={:.4e} "
              "cond_ratio={:.4e} siglo_ratio={:.4e} ratio={:.2f}",
              path == WlcFixPath::Partial ? "partial"
                                          : (path == WlcFixPath::Unheld ? "unheld" : "full"),
              n_nl, n_fixed, config_.hold_variance,
              qb_pre.cond, qb_pre.sig_lo, qb_pre.sig_hi,
              qb_post.cond, qb_post.sig_lo, qb_post.sig_hi,
              (qb_pre.cond   > 0.0 ? qb_post.cond   / qb_pre.cond   : 0.0),
              (qb_pre.sig_lo > 0.0 ? qb_post.sig_lo / qb_pre.sig_lo : 0.0),
              ratio);
}

// ===========================================================================
// WL-only resolution
//
// Conservative AR mode: take the MW-resolved DD WL integers as-is and
// apply each one as a Kalman pseudo-observation that constrains the
// cycle-domain combination
//     (DD_L1 / λ_L1) − (DD_L2 / λ_L2) = WL_int
// The state's L1 and L2 SD ambiguities (still floats) get pulled into
// consistency with the WL integer without any LAMBDA NL search.  No
// ratio test runs; the MW detector's own quality checks (consistent
// across epochs, near-integer Hatch mean, threshold-pass) gate which
// WL integers enter @c wl_ambiguities in the first place.  This path
// then applies the wl_max_frac point test and, when armed (both are on
// by default), the FFR gate (wl_only_ffr) and the innovation screen
// (wl_only_max_innov_cyc).
//
// Useful as a first-stage AR validation before turning on the full
// WL+NL LAMBDA pipeline.  WL has a long wavelength (~86 cm GPS), so
// MW resolution is robust even when the float NL covariance hasn't
// converged enough for safe integer rounding.
// ===========================================================================

double AmbiguityResolver::wlArcSuccessRate_(
    const std::set<std::string>& arc_keys,
    const std::map<std::string, WlArcQuality>& wl_quality,
    std::string* worst_key) const {

    if (worst_key) worst_key->clear();
    if (arc_keys.empty()) return 0.0;

    // 1/(2√2): the per-component bootstrap term is erf(1/(2√2·σ)) = P(|N(0,σ²)| < ½),
    // the same constant and the same functional ils::computeBootstrapSuccessRate
    // applies to the LAMBDA tier's conditional variances.  Sharing the formula is
    // what makes the two tiers' p_succ one comparable number.
    constexpr double kInv2Sqrt2 = 0.353553390593273762200422181052424519;

    double p_total = 1.0;
    double p_worst = 2.0;                       // above any admissible value
    for (const std::string& key : arc_keys) {
        double p_arc = 0.0;                     // fail-safe default: unknown ⇒ zero
        const auto it = wl_quality.find(key);
        if (it != wl_quality.end()) {
            const WlArcQuality& q = it->second;
            if (q.exact) {
                p_arc = 1.0;                    // SD-vs-self pivot: exact by construction
            } else if (q.count >= static_cast<std::size_t>(
                                      std::max(0, config_.wl_only_min_arc_count))
                       && std::isfinite(q.sigma_cycles) && q.sigma_cycles >= 0.0) {
                // σ → 0 on a mature arc means the integer is decided, so the
                // term saturates at 1 rather than dividing by zero.  This is safe
                // because an immature arc (count below wl_only_min_arc_count)
                // never reaches this branch and keeps p_arc = 0.
                p_arc = (q.sigma_cycles > 0.0)
                            ? std::erf(kInv2Sqrt2 / q.sigma_cycles)
                            : 1.0;
            }
        }
        if (p_arc < p_worst) { p_worst = p_arc; if (worst_key) *worst_key = key; }
        p_total *= p_arc;
        if (p_total <= 0.0) {
            // Keep scanning: the caller needs the weakest arc to eliminate, and
            // an early return would report the weakest arc seen so far rather
            // than the weakest overall.
            p_total = 0.0;
        }
    }
    return p_total;
}

AmbiguityResolution AmbiguityResolver::resolveWlOnly(
    const std::vector<DdPair>& pairs,
    const Eigen::VectorXd& x,
    const Eigen::MatrixXd& P,
    const std::map<std::string, int>& wl_ambiguities,
    const std::map<std::string, double>& wl_fractions,
    const std::vector<PppObservation>& observations,
    const std::map<std::string, WlArcQuality>& wl_quality) {

    auto log = log_manager_.getLogger("ambiguity_resolver");
    AmbiguityResolution result;
    result.fixed_state      = x;
    result.fixed_covariance = P;

    // Build sat -> obs map for system/frequency lookup
    std::map<std::string, const PppObservation*> obs_map;
    for (const auto& obs : observations)
        obs_map[obs.satellite] = &obs;

    // Group DD pairs by satellite pair, mirroring resolveWlConstrained
    struct InfoRow {
        int idx_i, idx_ref;        // SD ambiguity state indices (non-pivot, pivot)
        std::string signal;
        double freq;
        double wavelength;
    };
    std::map<std::string, std::vector<InfoRow>> sat_pair_groups;
    for (const auto& p : pairs) {
        auto obs_it = obs_map.find(p.sat_i);
        if (obs_it == obs_map.end()) continue;
        const auto& obs = *obs_it->second;
        const double freq = ppp_utils_.getFrequency(p.signal, obs.system, obs.satellite);
        const double wl   = ppp_utils_.getWavelength(obs.system, p.signal, obs.satellite);
        if (!(std::isfinite(freq) && freq > 0.0 && std::isfinite(wl) && wl > 0.0)) continue;

        const std::string spkey = p.sat_i + "|" + p.sat_ref;
        sat_pair_groups[spkey].push_back({ p.state_idx_i, p.state_idx_ref, p.signal, freq, wl });
    }

    // Collect WL constraints: one per (sat_pair, dual-frequency) combo with
    // a known DD WL integer.
    struct WlConstraint {
        int idx_L1_i, idx_L1_ref, idx_L2_i, idx_L2_ref;
        double inv_lam_L1, inv_lam_L2;
        int wl_int;
        std::string sat_i, sat_ref, sig_hi, sig_lo;
        // The two MW arcs this DD integer is built from (N_i - N_ref).  Carried
        // so the FFR gate can take its product over distinct arcs: many DDs
        // share the pivot arc, and a wrong pivot makes all of them wrong at once.
        std::string arc_key_i, arc_key_ref;
    };
    std::vector<WlConstraint> constraints;
    for (const auto& [spkey, infos] : sat_pair_groups) {
        if (infos.size() != 2) continue;  // need exactly two frequencies

        const auto& a = infos[0];
        const auto& b = infos[1];
        const bool a_is_hi = a.freq > b.freq;
        const auto& hi = a_is_hi ? a : b;
        const auto& lo = a_is_hi ? b : a;

        // Recover the satellite IDs from the spkey.
        const auto sep = spkey.find('|');
        if (sep == std::string::npos) continue;
        const std::string sat_i   = spkey.substr(0, sep);
        const std::string sat_ref = spkey.substr(sep + 1);

        const std::string wl_key_i   = sat_i   + "_" + hi.signal + "_" + lo.signal;
        const std::string wl_key_ref = sat_ref + "_" + hi.signal + "_" + lo.signal;
        auto it_i   = wl_ambiguities.find(wl_key_i);
        auto it_ref = wl_ambiguities.find(wl_key_ref);
        if (it_i == wl_ambiguities.end() || it_ref == wl_ambiguities.end()) continue;

        // Per-fix WL confidence gate (as in applyMwWlConstraintsNlWl_).  The DD
        // WL integer combines two zero-difference MW arcs (N_i − N_ref).  If
        // either arc's running fractional residual exceeds wl_max_frac (locked
        // too early, bias-contaminated, or near a half-cycle boundary), the DD
        // WL is suspect, and the pair stays float for this epoch rather than
        // committing a questionable integer to the pseudo-obs update, where a
        // wrong WL biases the whole SD ambiguity block.  Both arcs are gated;
        // the NlWl gate tests one arc at a time, but every arc there, pivots
        // included, passes it before DD constraints are formed.
        const auto frac_of = [&](const std::string& k) {
            auto it = wl_fractions.find(k);
            return it != wl_fractions.end() ? it->second : 0.0;
        };
        const double frac_i   = frac_of(wl_key_i);
        const double frac_ref = frac_of(wl_key_ref);
        if (frac_i > config_.wl_max_frac || frac_ref > config_.wl_max_frac) {
            log->debug("WL-only AR: skip DD {}-{} {}/{}: frac_i={:.3f}, frac_ref={:.3f} cyc "
                       "> wl_max_frac={:.3f}",
                       sat_i, sat_ref, hi.signal, lo.signal,
                       frac_i, frac_ref, config_.wl_max_frac);
            continue;
        }

        const int dd_wl = it_i->second - it_ref->second;
        constraints.push_back({
            hi.idx_i, hi.idx_ref, lo.idx_i, lo.idx_ref,
            1.0 / hi.wavelength, 1.0 / lo.wavelength,
            dd_wl, sat_i, sat_ref, hi.signal, lo.signal,
            wl_key_i, wl_key_ref
        });
    }

    if (constraints.empty()) {
        log->debug("WL-only AR: no dual-frequency pairs with known DD WL integers");
        return result;
    }

    // ------------------------------------------------------------------
    // FFR acceptance gate (AmbiguityResolverConfig::wl_only_ffr).
    //
    // With the gate off, the WL-only path applies every MW integer that clears
    // `wl_max_frac`, a point test on the running residual that cannot bound
    // P(the integer is wrong), and its `ratio` is only the "+inf = no LAMBDA
    // ran" sentinel.  An ungated 5-constraint fix put the held-out consumer
    // 35 m off (docs/record/SPEC_clock_temporal_anchor.md §8.11).
    //
    // The gate applies the bootstrap functional of the LAMBDA tier over the
    // distinct arcs backing the set and eliminates the weakest arc until the
    // survivors reach `min_success_rate`.  Backward elimination rather than
    // all-or-nothing follows selectFixableSubset: a confidently known subset is
    // worth applying even when one arc is not ready.
    // wl_p_succ here and wl_max_innov below are computed on every call and acted
    // on only when their gate is armed.  A disarmed run (legacy reproduction)
    // therefore still reports what the gate would have seen, instead of a 0 that
    // misreads the same way `ratio = +inf` misreads as a perfect ratio.  Both
    // cost a few flops per arc.
    double wl_p_succ = 0.0;
    {
        std::set<std::string> arcs0;
        for (const auto& c : constraints) {
            arcs0.insert(c.arc_key_i);
            arcs0.insert(c.arc_key_ref);
        }
        wl_p_succ = wlArcSuccessRate_(arcs0, wl_quality, nullptr);
    }
    if (config_.wl_only_ffr) {
        while (!constraints.empty()) {
            std::set<std::string> arcs;
            for (const auto& c : constraints) {
                arcs.insert(c.arc_key_i);
                arcs.insert(c.arc_key_ref);
            }
            std::string worst;
            wl_p_succ = wlArcSuccessRate_(arcs, wl_quality, &worst);
            if (wl_p_succ >= config_.min_success_rate) break;
            if (worst.empty()) { constraints.clear(); break; }
            const std::size_t before = constraints.size();
            constraints.erase(
                std::remove_if(constraints.begin(), constraints.end(),
                               [&](const WlConstraint& c) {
                                   return c.arc_key_i == worst || c.arc_key_ref == worst;
                               }),
                constraints.end());
            log->debug("WL-only AR (FFR): P_s={:.6f} < {:.6f}; dropping arc '{}' "
                       "({} -> {} constraint(s))",
                       wl_p_succ, config_.min_success_rate, worst,
                       before, constraints.size());
            // Dropping the pivot arc removes every DD that referenced it, so the
            // loop can empty the set in one step.  That is the intended outcome,
            // not a degenerate case: a set whose common reference is unreliable
            // has no trustworthy member.
        }
        if (constraints.empty()) {
            log->info("WL-only AR: no MW WL constraint set reaches the bootstrap "
                      "success rate {:.4f} (FFR gate) — staying FLOAT this epoch.",
                      config_.min_success_rate);
            result.gate_reason = 5;   // the guards rejected the set; MLAMBDA never ran
            return result;
        }
    }

    // ------------------------------------------------------------------
    // Innovation screen (AmbiguityResolverConfig::wl_only_max_innov_cyc): the
    // counterpart of the LAMBDA tier's per-entry nl_max_per_pair_frac.
    //
    // The FFR gate above bounds the random failure of rounding each arc, and on
    // a mature arc it correctly reports certainty.  It cannot see a systematic
    // disagreement between the asserted integer and the filter's own frame,
    // because nothing in the arc's dispersion depends on that frame.  In the
    // recorded failure every arc had p_succ = 1.000000 while the asserted
    // widelanes contradicted the float enough to move the position 33 m in one
    // epoch (SPEC_clock_temporal_anchor §8.11).
    //
    // A constraint whose innovation exceeds half a widelane (the 0.5-cycle
    // default) is not a rounding question; it is dropped rather than letting
    // a σ = 0.01 cycle pseudo-obs drag the state across the gap.
    double wl_max_innov = 0.0;
    {   // measured on every arm, armed or not (see the note above)
        const int nx_p = static_cast<int>(x.size());
        for (const auto& c : constraints) {
            if (c.idx_L1_i < 0 || c.idx_L1_i >= nx_p || c.idx_L1_ref < 0 || c.idx_L1_ref >= nx_p
             || c.idx_L2_i < 0 || c.idx_L2_i >= nx_p || c.idx_L2_ref < 0 || c.idx_L2_ref >= nx_p)
                continue;
            const double pred = (x(c.idx_L1_i) - x(c.idx_L1_ref)) * c.inv_lam_L1
                              - (x(c.idx_L2_i) - x(c.idx_L2_ref)) * c.inv_lam_L2;
            wl_max_innov = std::max(wl_max_innov,
                                    std::abs(static_cast<double>(c.wl_int) - pred));
        }
    }
    if (config_.wl_only_max_innov_cyc > 0.0) {
        const int nx_pred = static_cast<int>(x.size());
        const std::size_t before = constraints.size();
        int n_over = 0;
        double worst_over = 0.0;
        std::string worst_id;
        constraints.erase(
            std::remove_if(constraints.begin(), constraints.end(),
                           [&](const WlConstraint& c) {
                               if (c.idx_L1_i   < 0 || c.idx_L1_i   >= nx_pred ||
                                   c.idx_L1_ref < 0 || c.idx_L1_ref >= nx_pred ||
                                   c.idx_L2_i   < 0 || c.idx_L2_i   >= nx_pred ||
                                   c.idx_L2_ref < 0 || c.idx_L2_ref >= nx_pred)
                                   return true;   // unusable indices: drop, never assert
                               const double pred =
                                   (x(c.idx_L1_i) - x(c.idx_L1_ref)) * c.inv_lam_L1
                                 - (x(c.idx_L2_i) - x(c.idx_L2_ref)) * c.inv_lam_L2;
                               const double innov =
                                   std::abs(static_cast<double>(c.wl_int) - pred);
                               if (innov > wl_max_innov) wl_max_innov = innov;
                               if (innov > config_.wl_only_max_innov_cyc) {
                                   ++n_over;
                                   if (innov > worst_over) {
                                       worst_over = innov;
                                       worst_id = c.sat_i + "-" + c.sat_ref + " "
                                                + c.sig_hi + "/" + c.sig_lo;
                                   }
                                   return true;
                               }
                               return false;
                           }),
            constraints.end());
        if (n_over > 0) {
            log->warn("WL-only AR: dropped {} of {} MW WL constraint(s) whose asserted "
                      "integer disagrees with the float by more than {:.2f} cyc (worst "
                      "{:.3f} cyc on {}).  An innovation this large is a FRAME conflict, "
                      "not a rounding question — the MW wide-lane is in the .BIA frame "
                      "and a network-bias consumer's ambiguities are not.",
                      n_over, before, config_.wl_only_max_innov_cyc, worst_over, worst_id);
        }
        if (constraints.empty()) {
            log->info("WL-only AR: every MW WL constraint failed the innovation screen "
                      "— staying FLOAT this epoch.");
            result.gate_reason = 5;   // the guards rejected the set; MLAMBDA never ran
            return result;
        }
    }

    // Detect WL integer changes since the last call.  A change implies a slip
    // on L1, L2 or both for the affected satellite: the MW Hatch mean re-locked
    // at a different integer.  Applying the new constraint with the existing
    // covariance (tight from earlier epochs) gives a small gain against an
    // integer-cycle innovation, so the state would drift toward the new integer
    // over many epochs instead of snapping in one.  The covariance of the
    // affected L1 and L2 SD ambiguity states is therefore reset to
    // kAmbResetVar, so the new constraint takes full effect at once and later
    // measurement updates refine from there.  handlePhaseOutlier zeroes the
    // row and column the same way but resets to getAmbiguityStd()².
    constexpr double kAmbResetVar = 100.0;  // (10 m)²

    Eigen::MatrixXd P_local = P;  // mutable working copy
    int n_reset = 0;
    auto inflate_state = [&](int idx) {
        if (idx < 0 || idx >= P_local.rows()) return;
        P_local.row(idx).setZero();
        P_local.col(idx).setZero();
        P_local(idx, idx) = kAmbResetVar;
    };

    for (const auto& c : constraints) {
        const std::string key = c.sat_i + "_" + c.sat_ref + "_" + c.sig_hi + "_" + c.sig_lo;
        auto prev_it = previous_dd_wl_.find(key);
        if (prev_it == previous_dd_wl_.end()) continue;     // first time: no reset needed
        if (prev_it->second == c.wl_int)     continue;      // same integer: no change

        log->warn("WL integer changed for DD {}-{} {}/{}: {} → {} cycles. "
                  "Inflating L1/L2 SD ambiguity covariance to allow snap.",
                  c.sat_i, c.sat_ref, c.sig_hi, c.sig_lo,
                  prev_it->second, c.wl_int);

        // Reset the sat_i SD ambiguity states on both bands; the reference
        // entries (idx_L1_ref, idx_L2_ref) are left as they are.  The reference
        // is not a BSSD-frozen pivot: buildDdPairs skips zero-value and
        // zero-variance ambiguities, so it always has a live state.
        inflate_state(c.idx_L1_i);
        inflate_state(c.idx_L2_i);
        ++n_reset;
    }

    // Build pseudo-observation update.  H is in cycle-domain (so R is also
    // in cycles²); each row enforces (DD_L1/λ_L1) − (DD_L2/λ_L2) = WL_int.
    const int nx = static_cast<int>(x.size());
    const int nv = static_cast<int>(constraints.size());
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(nv, nx);
    Eigen::VectorXd v = Eigen::VectorXd::Zero(nv);

    for (int k = 0; k < nv; ++k) {
        const auto& c = constraints[k];
        if (c.idx_L1_i   >= 0 && c.idx_L1_i   < nx) H(k, c.idx_L1_i)   =  c.inv_lam_L1;
        if (c.idx_L1_ref >= 0 && c.idx_L1_ref < nx) H(k, c.idx_L1_ref) = -c.inv_lam_L1;
        if (c.idx_L2_i   >= 0 && c.idx_L2_i   < nx) H(k, c.idx_L2_i)   = -c.inv_lam_L2;
        if (c.idx_L2_ref >= 0 && c.idx_L2_ref < nx) H(k, c.idx_L2_ref) =  c.inv_lam_L2;

        const double dd_wl_pred = (x(c.idx_L1_i) - x(c.idx_L1_ref)) * c.inv_lam_L1
                                - (x(c.idx_L2_i) - x(c.idx_L2_ref)) * c.inv_lam_L2;
        v(k) = static_cast<double>(c.wl_int) - dd_wl_pred;
    }

    // Kalman update with cycle-domain pseudo-obs variance.  P_local has
    // inflated diagonals for any rows whose WL integer just changed so the
    // gain on those is high and the state snaps to the new integer.
    Eigen::MatrixXd R = Eigen::MatrixXd::Identity(nv, nv) * config_.wl_only_pseudo_var;
    KalmanFilter::josephPseudoUpdate(x, P_local, H, v, R,
                                     result.fixed_state, result.fixed_covariance);

    result.success     = true;
    result.num_fixed   = nv;
    result.ratio       = std::numeric_limits<double>::infinity();  // sentinel: no LAMBDA ratio test ran
    // The sentinel above says only that no ratio test ran; p_succ is the figure
    // this fix is graded on, and wl_only_fix lets a trace say which machinery
    // fixed rather than inferring it from an infinity.
    result.p_succ      = wl_p_succ;
    result.wl_only_fix = true;

    // Record the applied WL integers so the next call can detect changes.
    for (const auto& c : constraints) {
        const std::string key = c.sat_i + "_" + c.sat_ref + "_" + c.sig_hi + "_" + c.sig_lo;
        previous_dd_wl_[key] = c.wl_int;
    }

    log->info("WL-only AR: applied {} DD WL constraint(s){} (no LAMBDA NL search); "
              "P_s={:.6f}, max|innov| seen (PRE-screen) {:.4f} cyc",
              nv, n_reset > 0 ? fmt::format(", {} with reset", n_reset) : "",
              wl_p_succ, wl_max_innov);
    if (log->should_log(spdlog::level::debug)) {
        for (const auto& c : constraints) {
            log->debug("  WL DD {}-{} {}/{}: WL_int={} cyc, residual={:+.4f} cyc",
                       c.sat_i, c.sat_ref, c.sig_hi, c.sig_lo, c.wl_int,
                       static_cast<double>(c.wl_int) - (
                           (x(c.idx_L1_i) - x(c.idx_L1_ref)) * c.inv_lam_L1
                         - (x(c.idx_L2_i) - x(c.idx_L2_ref)) * c.inv_lam_L2));
        }
    }
    return result;
}

// ===========================================================================
// MW WL constraints in the NlWl basis
// ---------------------------------------------------------------------------
// Counterpart to resolveWlOnly() above.  The per-band path forms 2-row
// pseudo-observations on (L_hi_i, L_hi_ref, L_lo_i, L_lo_ref) per
// (sat_i, sat_ref) DD; the NlWl path expresses the same constraint as a
// linear combination of NL/WL state columns.
//
// State convention (per ensureRequiredStates): one NL state per sat
// (NL_R = N_<ref_band>) plus one WL state per non-ref band (canonical
// key WL_<min(R,b)>_<max(R,b)> stores N_<min> - N_<max> in cycles).  For
// any band b on a satellite with reference band R:
//
//     N_b = NL_R + alpha(R, b) * WL_<canonical>_state
//
// where alpha(R, b) = -1 when R < b (the canonical WL key has R first,
// so state = N_R - N_b → N_b = NL_R - state) and alpha(R, b) = +1 when
// R > b (canonical key has b first, so state = N_b - N_R → N_b = NL_R +
// state); alpha(R, R) = 0 (the band is the ref, no WL term).
//
// MW(hi, lo) returns the SD WL integer N_hi - N_lo in cycles.  Substituting:
//
//     MW = (NL_R + alpha(R,hi) * W_hi) - (NL_R + alpha(R,lo) * W_lo)
//        = alpha(R,hi) * W_hi - alpha(R,lo) * W_lo
//
// The NL_R term cancels.  After BSSD differencing against an AR pivot
// satellite, the structure is the same on both sats and the DD is:
//
//   alpha(R,hi) * (W_hi_i - W_hi_pivot) - alpha(R,lo) * (W_lo_i - W_lo_pivot)
//   = MW_int_i - MW_int_pivot = DD_WL_int
//
// This handles every MW arc the detector resolves:
//
//   - MW(R, b) for b != R: alpha(hi)=0 or alpha(lo)=0, so the row collapses
//     to a single non-zero coefficient on WL_<canonical>.  These are the
//     classic "L1/L2" and "L1/L5" cases when ref_band = 1.
//
//   - MW(b1, b2) where neither equals R (e.g. GPS L2/L5 EWL with R=1, or
//     Galileo E5a/E5b EWL with R=1): two non-zero coefficients across
//     two distinct WL state columns per sat, giving a 4-state DD row.  It
//     applies EWL information that the per-band path's ref-relative
//     enumeration drops without notice.
//
// The frozen BSSD pivot is left out of the search (buildDdPairs), so the
// AR-internal reference is another satellite, except under
// search_includes_pivot, where the pivot is the reference: its zero columns
// drop out of the DD and the row reduces to the sat_i side.
// ===========================================================================

AmbiguityResolution AmbiguityResolver::applyMwWlConstraintsNlWl_(
    const StateManager& state_manager,
    const Eigen::VectorXd& x,
    const Eigen::MatrixXd& P,
    const std::map<std::string, int>& wl_ambiguities,
    const std::map<std::string, double>& wl_fractions,
    const std::vector<PppObservation>& observations,
    const std::map<std::string, WlArcQuality>& wl_quality) {

    auto log = log_manager_.getLogger("ambiguity_resolver");
    AmbiguityResolution result;
    result.fixed_state      = x;
    result.fixed_covariance = P;

    if (wl_ambiguities.empty()) {
        log->debug("WL-NlWl: no MW-resolved WL integers this epoch");
        return result;
    }

    // Per-satellite lookups.
    std::map<std::string, double> sat_elev;
    std::map<std::string, const PppObservation*> obs_map;
    for (const auto& obs : observations) {
        sat_elev[obs.satellite] = obs.elevation;
        obs_map[obs.satellite] = &obs;
    }

    // Reference band per sat (from existing NL state keys).  It stays fixed
    // for the lifetime of the satellite's arc (Phase 3b).
    std::map<std::string, char> ref_band_per_sat;
    for (const auto& [key, idx] : state_manager.getAmbiguities()) {
        if (auto p = StateKeys::parseNlAmbiguityKey(key)) {
            ref_band_per_sat[p->satellite] = p->band;
        }
    }

    // wl_state_idx[sat][other_band] = state-vector index of the canonical
    // WL state coupling (ref_band, other_band).  Keyed by the band that is
    // not the ref, so callers can look up by the carrier they need,
    // regardless of canonical min/max ordering.
    std::map<std::string, std::map<char, int>> wl_state_idx;
    for (const auto& [key, idx] : state_manager.getAmbiguities()) {
        auto p = StateKeys::parseWlAmbiguityKey(key);
        if (!p) continue;
        auto rbi = ref_band_per_sat.find(p->satellite);
        if (rbi == ref_band_per_sat.end()) continue;
        const char R = rbi->second;
        char other = 0;
        if (p->band_a == R)      other = p->band_b;
        else if (p->band_b == R) other = p->band_a;
        else                     continue;  // non-ref-relative WL; Phase 3b never creates these.
        wl_state_idx[p->satellite][other] = static_cast<int>(idx);
    }

    // Per-MW-arc constraint metadata, built by parsing the keys of the
    // wl_ambiguities map (e.g. "G01_L1W_L2W") rather than by enumerating
    // state WL columns.  That lets the EWL through: the L2/L5 MW arc is in
    // this map even though the state has no WL_2_5.
    struct ArcConstraint {
        std::string sat;
        char        band_hi;     ///< Higher carrier-frequency band of the pair.
        char        band_lo;     ///< Lower carrier-frequency band of the pair.
        char        canon_a;     ///< Canonical-ascending min(band_hi, band_lo).
        char        canon_b;     ///< Canonical-ascending max(band_hi, band_lo).
        std::string sig_hi;      ///< Higher-freq signal name (for slip-snap key).
        std::string sig_lo;
        int         mw_int;      ///< MW SD-WL integer (cycles, N_hi - N_lo form).
        double      elevation;
        /// The MW detector's own stats key for this arc, carried verbatim.
        /// Do not reconstruct it from sat + sig_hi + sig_lo: sig_hi/sig_lo are
        /// frequency-ordered while the key keeps its original order, so the
        /// two disagree whenever f_a < f_b.  A reconstructed key that misses
        /// turns "unknown arc" into a silent gate bypass.
        std::string stats_key;
    };
    std::map<std::string, std::vector<ArcConstraint>> groups;  // "<cons>|<canon_a>_<canon_b>"

    for (const auto& [stats_key, mw_int] : wl_ambiguities) {
        const auto u1 = stats_key.find('_');
        if (u1 == std::string::npos) continue;
        const auto u2 = stats_key.find('_', u1 + 1);
        if (u2 == std::string::npos) continue;
        const std::string sat   = stats_key.substr(0, u1);
        const std::string sig_a = stats_key.substr(u1 + 1, u2 - u1 - 1);
        const std::string sig_b = stats_key.substr(u2 + 1);
        if (sig_a.size() < 2 || sig_b.size() < 2) continue;

        auto eit = sat_elev.find(sat);
        if (eit == sat_elev.end()) continue;
        if (eit->second < config_.elevation_mask_ar) continue;

        // Per-constellation AR filter.  Skip arcs from constellations
        // not in @c ar_active_systems.  The arc continues to be tracked
        // in the float Kalman filter (its NL/WL state is unaffected);
        // it just doesn't contribute to the AR pseudo-obs update.
        if (!config_.ar_active_systems.empty()) {
            const std::string sys = systemName(systemOfSat(sat));
            if (std::find(config_.ar_active_systems.begin(),
                          config_.ar_active_systems.end(),
                          sys) == config_.ar_active_systems.end()) {
                continue;
            }
        }

        // Per-fix WL confidence gate.  An MW arc whose running mean sits far
        // from its locked integer (frac above wl_max_frac) is suspect,
        // typically because the arc locked too early, carries unmodeled bias,
        // or sits near a half-cycle boundary.  Rather than committing the
        // questionable integer to the AR pseudo-obs update, where a wrong WL
        // would bias every NL fix that depends on it, the arc stays float for
        // this epoch.  Pivot arcs pass the same test, since the pivot is picked
        // later from the surviving arcs.
        auto fit = wl_fractions.find(stats_key);
        const double frac = (fit != wl_fractions.end()) ? fit->second : 0.0;
        if (frac > config_.wl_max_frac) {
            log->debug("WL-NlWl: skip {} {}/{}: frac={:.3f} cyc > wl_max_frac={:.3f}",
                       sat, sig_a, sig_b, frac, config_.wl_max_frac);
            continue;
        }

        auto rbi = ref_band_per_sat.find(sat);
        if (rbi == ref_band_per_sat.end()) continue;
        const char R = rbi->second;

        auto oit = obs_map.find(sat);
        if (oit == obs_map.end()) continue;
        const auto& obs = *oit->second;

        const double f_a = ppp_utils_.getFrequency(sig_a, obs.system, sat);
        const double f_b = ppp_utils_.getFrequency(sig_b, obs.system, sat);
        if (!(std::isfinite(f_a) && f_a > 0.0
           && std::isfinite(f_b) && f_b > 0.0)) continue;

        const char b_a = sig_a[1];
        const char b_b = sig_b[1];

        ArcConstraint c;
        c.sat = sat;
        if (f_a > f_b) { c.band_hi = b_a; c.band_lo = b_b; c.sig_hi = sig_a; c.sig_lo = sig_b; }
        else           { c.band_hi = b_b; c.band_lo = b_a; c.sig_hi = sig_b; c.sig_lo = sig_a; }
        c.canon_a   = std::min(b_a, b_b);
        c.canon_b   = std::max(b_a, b_b);
        c.mw_int    = mw_int;
        c.elevation = eit->second;
        c.stats_key = stats_key;

        // Skip arcs for which the satellite lacks the WL state(s) needed
        // to express the constraint as a state linear combination.
        auto wsi = wl_state_idx.find(sat);
        if (wsi == wl_state_idx.end()) continue;
        auto hasWl = [&](char band) { return wsi->second.count(band) > 0; };
        const bool need_hi = (c.band_hi != R);
        const bool need_lo = (c.band_lo != R);
        if (need_hi && !hasWl(c.band_hi)) continue;
        if (need_lo && !hasWl(c.band_lo)) continue;

        const std::string cons = systemName(systemOfSat(sat));
        const std::string gk =
            cons + "|" + std::string{ c.canon_a } + "_" + std::string{ c.canon_b };
        groups[gk].push_back(std::move(c));
    }

    if (groups.empty()) {
        log->debug("WL-NlWl: no MW arcs with state-expressible coefficients");
        return result;
    }

    // alpha(R, b): coefficient relating N_b to (NL_R, WL_<canonical>_state).
    auto alpha_coeff = [](char R, char b) -> int {
        if (R == b)  return 0;
        return (R < b) ? -1 : +1;
    };

    // Per-group AR pivot pick (highest elevation), then form DD constraints.
    // Coefficients are signed integers (∈ {-1, 0, +1}); H rows are 1, 2,
    // 3, or 4 non-zero entries depending on (band_hi, band_lo, R) and
    // whether the AR pivot's columns are BSSD-frozen.
    struct WlConstraint {
        std::vector<std::pair<int, double>> coeffs;  // (state_idx, coefficient)
        int          dd_wl_int;
        double       predicted_dd;
        std::string  sat_i;
        std::string  sat_ref;
        std::string  sig_hi;
        std::string  sig_lo;
        std::vector<int> non_pivot_wl_indices;  // for slip-snap inflation
        // The two MW arcs this DD integer is built from (a.mw_int - pivot.mw_int).
        // Carried so the FFR gate can take its product over distinct arcs: every
        // DD in a group shares the pivot arc, so a wrong pivot makes all of them
        // wrong at once and a per-DD product would count that failure once per DD.
        std::string  arc_key_i, arc_key_ref;
    };
    std::vector<WlConstraint> constraints;

    for (const auto& [gk, arcs] : groups) {
        if (arcs.size() < 2) continue;

        size_t pivot_idx = 0;
        for (size_t i = 1; i < arcs.size(); ++i) {
            if (arcs[i].elevation > arcs[pivot_idx].elevation) pivot_idx = i;
        }
        const auto& pivot = arcs[pivot_idx];

        for (size_t i = 0; i < arcs.size(); ++i) {
            if (i == pivot_idx) continue;
            const auto& a = arcs[i];

            // ref_band must match between the two sats for the
            // ref-relative state mapping to be consistent.  In a normal
            // BSSD configuration all sats in a constellation share the
            // ref_band; defensive skip otherwise.
            const char R_i   = ref_band_per_sat.at(a.sat);
            const char R_ref = ref_band_per_sat.at(pivot.sat);
            if (R_i != R_ref) {
                log->debug("WL-NlWl: skip {} vs {} on {}/{}: ref_band mismatch ({} vs {})",
                           a.sat, pivot.sat, a.sig_hi, a.sig_lo, R_i, R_ref);
                continue;
            }
            const char R = R_i;

            const double a_hi = static_cast<double>(alpha_coeff(R, a.band_hi));
            const double a_lo = static_cast<double>(alpha_coeff(R, a.band_lo));

            auto getIdx = [&](const std::string& sat, char band) -> int {
                if (band == R) return -1;       // alpha is 0 anyway
                auto sit = wl_state_idx.find(sat);
                if (sit == wl_state_idx.end()) return -1;
                auto bit = sit->second.find(band);
                return (bit == sit->second.end()) ? -1 : bit->second;
            };
            const int idx_hi_i   = getIdx(a.sat,    a.band_hi);
            const int idx_lo_i   = getIdx(a.sat,    a.band_lo);
            const int idx_hi_ref = getIdx(pivot.sat, a.band_hi);
            const int idx_lo_ref = getIdx(pivot.sat, a.band_lo);

            WlConstraint wc;
            wc.dd_wl_int = a.mw_int - pivot.mw_int;
            wc.sat_i  = a.sat;       wc.sat_ref = pivot.sat;
            wc.sig_hi = a.sig_hi;    wc.sig_lo  = a.sig_lo;
            wc.arc_key_i = a.stats_key;  wc.arc_key_ref = pivot.stats_key;

            // Coefficients per the derivation in the section header:
            //   sat_i:    +alpha(hi) on W_hi_i,    -alpha(lo) on W_lo_i
            //   sat_ref:  -alpha(hi) on W_hi_ref,  +alpha(lo) on W_lo_ref
            if (a_hi != 0.0 && idx_hi_i   >= 0) {
                wc.coeffs.push_back({ idx_hi_i,   +a_hi });
                wc.non_pivot_wl_indices.push_back(idx_hi_i);
            }
            if (a_lo != 0.0 && idx_lo_i   >= 0) {
                wc.coeffs.push_back({ idx_lo_i,   -a_lo });
                wc.non_pivot_wl_indices.push_back(idx_lo_i);
            }
            if (a_hi != 0.0 && idx_hi_ref >= 0) {
                wc.coeffs.push_back({ idx_hi_ref, -a_hi });
            }
            if (a_lo != 0.0 && idx_lo_ref >= 0) {
                wc.coeffs.push_back({ idx_lo_ref, +a_lo });
            }
            if (wc.coeffs.empty()) continue;  // safety: shouldn't happen.

            double pred = 0.0;
            for (const auto& [idx, coeff] : wc.coeffs) pred += coeff * x(idx);
            wc.predicted_dd = pred;

            constraints.push_back(std::move(wc));
        }
    }

    if (constraints.empty()) {
        log->debug("WL-NlWl: no usable DD WL constraints");
        return result;
    }

    // ------------------------------------------------------------------
    // FFR acceptance gate and innovation screen: the two guards resolveWlOnly
    // carries, for the same reason (SPEC_clock_temporal_anchor §8.11).  This
    // path is the NlWl counterpart of the per-band path: it also asserts MW
    // integers with no LAMBDA search, so its `ratio` is the "+inf = no ratio
    // test ran" sentinel, and without these guards only the per-arc
    // `wl_max_frac` point test above stands behind it, which cannot bound
    // P(integer is wrong).
    //
    // Order matters: FFR first (drop arcs that cannot be bounded), innovation
    // second (drop assertions the float contradicts).  They answer different
    // questions, random rounding failure against systematic frame
    // disagreement, and the recorded failure passed the first with
    // p_succ = 1.0 and was caught only by the second.
    // Both are computed on every call and acted on only when armed (see
    // resolveWlOnly).
    double nlwl_p_succ = 0.0;
    {
        std::set<std::string> arcs0;
        for (const auto& c : constraints) {
            arcs0.insert(c.arc_key_i);
            arcs0.insert(c.arc_key_ref);
        }
        nlwl_p_succ = wlArcSuccessRate_(arcs0, wl_quality, nullptr);
    }
    if (config_.wl_only_ffr) {
        while (!constraints.empty()) {
            std::set<std::string> arcs;
            for (const auto& c : constraints) {
                arcs.insert(c.arc_key_i);
                arcs.insert(c.arc_key_ref);
            }
            std::string worst;
            nlwl_p_succ = wlArcSuccessRate_(arcs, wl_quality, &worst);
            if (nlwl_p_succ >= config_.min_success_rate) break;
            if (worst.empty()) { constraints.clear(); break; }
            const std::size_t before = constraints.size();
            constraints.erase(
                std::remove_if(constraints.begin(), constraints.end(),
                               [&](const WlConstraint& c) {
                                   return c.arc_key_i == worst || c.arc_key_ref == worst;
                               }),
                constraints.end());
            log->debug("WL-NlWl (FFR): P_s={:.6f} < {:.6f}; dropping arc '{}' ({} -> {})",
                       nlwl_p_succ, config_.min_success_rate, worst,
                       before, constraints.size());
        }
        if (constraints.empty()) {
            log->info("WL-NlWl: no MW WL constraint set reaches the bootstrap success "
                      "rate {:.4f} (FFR gate) — staying FLOAT this epoch.",
                      config_.min_success_rate);
            result.gate_reason = 5;   // the guards rejected the set; MLAMBDA never ran
            return result;
        }
    }

    double nlwl_max_innov = 0.0;
    for (const auto& c : constraints)      // measured on every arm, armed or not
        nlwl_max_innov = std::max(nlwl_max_innov,
                                  std::abs(static_cast<double>(c.dd_wl_int) - c.predicted_dd));
    if (config_.wl_only_max_innov_cyc > 0.0) {
        const std::size_t before = constraints.size();
        int n_over = 0;
        double worst_over = 0.0;
        std::string worst_id;
        constraints.erase(
            std::remove_if(constraints.begin(), constraints.end(),
                           [&](const WlConstraint& c) {
                               // predicted_dd was formed from x above with the
                               // coefficients the H row uses, so this is the
                               // innovation the update applies.
                               const double innov =
                                   std::abs(static_cast<double>(c.dd_wl_int) - c.predicted_dd);
                               if (innov > nlwl_max_innov) nlwl_max_innov = innov;
                               if (innov > config_.wl_only_max_innov_cyc) {
                                   ++n_over;
                                   if (innov > worst_over) {
                                       worst_over = innov;
                                       worst_id = c.sat_i + "-" + c.sat_ref + " "
                                                + c.sig_hi + "/" + c.sig_lo;
                                   }
                                   return true;
                               }
                               return false;
                           }),
            constraints.end());
        if (n_over > 0) {
            log->warn("WL-NlWl: dropped {} of {} MW WL constraint(s) whose asserted integer "
                      "disagrees with the float by more than {:.2f} cyc (worst {:.3f} cyc on "
                      "{}).  An innovation this large is a FRAME conflict, not a rounding "
                      "question.",
                      n_over, before, config_.wl_only_max_innov_cyc, worst_over, worst_id);
        }
        if (constraints.empty()) {
            log->info("WL-NlWl: every MW WL constraint failed the innovation screen — "
                      "staying FLOAT this epoch.");
            result.gate_reason = 5;   // the guards rejected the set; MLAMBDA never ran
            return result;
        }
    }

    // Cross-frequency DD WL parity (consistency) check.
    //
    // For triple-frequency satellites, the three separately resolved WL DDs
    // covering bands (a, b), (a, c), (b, c) must satisfy
    //
    //     dd_canon(a,b) − dd_canon(a,c) + dd_canon(b,c) = 0     (exactly)
    //
    // by construction (telescoping cycle counts), where dd_canon(a,b) is
    // the SD WL value with N_<min_band> − N_<max_band> sign convention.
    // A non-zero parity at integer scale means at least one of the three
    // MW arcs has the wrong integer for this sat-pair this epoch.  Which
    // one cannot be told without more information, so all three are
    // rejected.
    //
    // The MW dd_wl_int is stored with sign convention "N_hi_freq − N_lo_freq"
    // (whichever band has higher carrier frequency).  It is converted to
    // canonical before the parity check by flipping the sign when the
    // higher-frequency band is not the lower-numbered band (e.g. Galileo
    // E5a/E5b: E5b at band 7 is higher frequency than E5a at band 5).
    {
        struct PairKey {
            std::string sat_i, sat_ref;
            bool operator<(const PairKey& o) const {
                return std::tie(sat_i, sat_ref) < std::tie(o.sat_i, o.sat_ref);
            }
        };
        struct CanonEntry {
            std::size_t constraint_idx;
            int         canon_dd;        // N_<lower_band> − N_<higher_band>
        };
        // Per (sat_i, sat_ref): map of (canon_a, canon_b) → entry
        std::map<PairKey, std::map<std::pair<char, char>, CanonEntry>> per_pair;
        for (std::size_t k = 0; k < constraints.size(); ++k) {
            const auto& c = constraints[k];
            if (c.sig_hi.size() < 2 || c.sig_lo.size() < 2) continue;
            const char b_hi = c.sig_hi[1];
            const char b_lo = c.sig_lo[1];
            const char a_min = std::min(b_hi, b_lo);
            const char a_max = std::max(b_hi, b_lo);
            // canon_dd uses min-band first; if hi-freq is the min band the
            // sign matches MW directly, otherwise flip.
            const int sign  = (b_hi == a_min) ? +1 : -1;
            per_pair[{ c.sat_i, c.sat_ref }]
                    [{ a_min, a_max }] = { k, sign * c.dd_wl_int };
        }

        std::set<std::size_t> rejected_idx;
        int n_parity_rejections = 0;
        for (const auto& [pk, band_map] : per_pair) {
            // Need at least 3 entries to even attempt parity.
            if (band_map.size() < 3) continue;

            // Collect distinct bands present for this sat-pair.
            std::set<char> bands;
            for (const auto& [bp, _e] : band_map) {
                bands.insert(bp.first);
                bands.insert(bp.second);
            }
            std::vector<char> band_list(bands.begin(), bands.end());

            // For each triplet (a < b < c), check if all three pairs
            // (a,b), (a,c), (b,c) are present and verify parity.
            for (std::size_t i = 0; i < band_list.size(); ++i)
            for (std::size_t j = i + 1; j < band_list.size(); ++j)
            for (std::size_t l = j + 1; l < band_list.size(); ++l) {
                const char a = band_list[i];
                const char b = band_list[j];
                const char d = band_list[l];
                auto it_ab = band_map.find({ a, b });
                auto it_ad = band_map.find({ a, d });
                auto it_bd = band_map.find({ b, d });
                if (it_ab == band_map.end() || it_ad == band_map.end()
                    || it_bd == band_map.end()) continue;
                const int parity = it_ab->second.canon_dd
                                 - it_ad->second.canon_dd
                                 + it_bd->second.canon_dd;
                if (parity != 0) {
                    log->warn("WL-NlWl: parity mismatch for {}-{} bands {}/{}/{}: "
                              "DD({},{})={} − DD({},{})={} + DD({},{})={} = {} cyc; "
                              "rejecting all three constraints this epoch",
                              pk.sat_i, pk.sat_ref, a, b, d,
                              a, b, it_ab->second.canon_dd,
                              a, d, it_ad->second.canon_dd,
                              b, d, it_bd->second.canon_dd, parity);
                    rejected_idx.insert(it_ab->second.constraint_idx);
                    rejected_idx.insert(it_ad->second.constraint_idx);
                    rejected_idx.insert(it_bd->second.constraint_idx);
                    ++n_parity_rejections;
                }
            }
        }

        if (!rejected_idx.empty()) {
            std::vector<WlConstraint> kept;
            kept.reserve(constraints.size() - rejected_idx.size());
            for (std::size_t k = 0; k < constraints.size(); ++k) {
                if (!rejected_idx.count(k)) kept.push_back(std::move(constraints[k]));
            }
            constraints = std::move(kept);
            log->info("WL-NlWl: dropped {} constraints across {} parity-mismatched triplets",
                      rejected_idx.size(), n_parity_rejections);
        }
    }

    if (constraints.empty()) {
        log->debug("WL-NlWl: all DD WL constraints rejected by parity check");
        return result;
    }

    // Slip-snap covariance inflation.  When a DD WL integer changes since
    // the last call, MW has re-locked at a different value, almost
    // certainly because of a slip on one of the two carriers.  Inflate
    // every non-pivot WL state column that participates in the new
    // constraint so the Kalman gain on the affected states is large
    // enough to snap to the new integer in a single epoch.  The AR pivot's
    // columns are left alone; they are BSSD-frozen when the AR pivot is
    // also the BSSD pivot.
    constexpr double kAmbResetVarCycles = 144.0;  // (12 cyc)², order of the L1/L2 reset
    Eigen::MatrixXd P_local = P;
    int n_reset = 0;
    auto inflate_state = [&](int idx) {
        if (idx < 0 || idx >= P_local.rows()) return;
        P_local.row(idx).setZero();
        P_local.col(idx).setZero();
        P_local(idx, idx) = kAmbResetVarCycles;
    };
    for (const auto& c : constraints) {
        const std::string key =
            c.sat_i + "_" + c.sat_ref + "_" + c.sig_hi + "_" + c.sig_lo;
        auto prev_it = previous_dd_wl_.find(key);
        if (prev_it == previous_dd_wl_.end()) continue;
        if (prev_it->second == c.dd_wl_int) continue;
        log->warn("WL integer changed for DD {}-{} {}/{}: {} → {} cycles. "
                  "Inflating non-pivot WL state columns to allow snap.",
                  c.sat_i, c.sat_ref, c.sig_hi, c.sig_lo,
                  prev_it->second, c.dd_wl_int);
        for (int idx : c.non_pivot_wl_indices) inflate_state(idx);
        ++n_reset;
    }

    // Build the pseudo-observation Kalman update.  Each row contains
    // 1–4 non-zero coefficients depending on the (band_hi, band_lo, R)
    // pattern and whether the AR-pivot's state columns are BSSD-frozen.
    const int nx = static_cast<int>(x.size());
    const int nv = static_cast<int>(constraints.size());
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(nv, nx);
    Eigen::VectorXd v = Eigen::VectorXd::Zero(nv);
    for (int k = 0; k < nv; ++k) {
        const auto& c = constraints[k];
        for (const auto& [idx, coeff] : c.coeffs) {
            if (idx >= 0 && idx < nx) H(k, idx) += coeff;
        }
        v(k) = static_cast<double>(c.dd_wl_int) - c.predicted_dd;
    }

    Eigen::MatrixXd R   = Eigen::MatrixXd::Identity(nv, nv) * config_.wl_only_pseudo_var;
    KalmanFilter::josephPseudoUpdate(x, P_local, H, v, R,
                                     result.fixed_state, result.fixed_covariance);

    result.success     = true;
    result.num_fixed   = nv;
    result.ratio       = std::numeric_limits<double>::infinity();  // sentinel: no LAMBDA ratio test ran
    result.wl_only_fix = true;
    result.p_succ      = nlwl_p_succ;
    // Both guards stand behind this path, as behind resolveWlOnly (SPEC §8.11.6
    // gap 1).  p_succ carries the realized bootstrap rate, so the trace has a
    // confidence figure besides the sentinel.

    for (const auto& c : constraints) {
        const std::string key =
            c.sat_i + "_" + c.sat_ref + "_" + c.sig_hi + "_" + c.sig_lo;
        previous_dd_wl_[key] = c.dd_wl_int;
    }

    // Bookkeeping for the log: count the constraints that exercise an
    // EWL-style multi-state coefficient pattern (no band == ref_band on
    // the non-pivot side, so both alpha(hi) and alpha(lo) are non-zero).
    int n_ewl = 0;
    for (const auto& c : constraints) {
        if (c.non_pivot_wl_indices.size() >= 2) ++n_ewl;
    }
    log->info("WL-NlWl: applied {} DD WL constraint(s) ({} EWL-style multi-state){}; "
              "P_s={:.6f}, max|innov| seen (PRE-screen) {:.4f} cyc",
              nv, n_ewl,
              n_reset > 0 ? fmt::format(", {} with reset", n_reset) : "",
              nlwl_p_succ, nlwl_max_innov);
    return result;
}

// ===========================================================================
// Fix-and-hold
// ===========================================================================

void AmbiguityResolver::holdAmbiguities(StateManager& state_manager,
                                        const AmbiguityResolution& resolution) {
    auto log = log_manager_.getLogger("ambiguity_resolver");

    if (!resolution.success || config_.ar_mode != 3) return;

    // NlWl basis: fix-and-hold needs LAMBDA-fixed integers from an NL search,
    // which is not implemented.  The MW-WL pseudo-observation already applies
    // the WL constraint inside resolve(), and a separate hold pass would only
    // re-apply the same information.  This stays a no-op until a LAMBDA NL
    // search exists alongside @c applyMwWlConstraintsNlWl_.
    if (config_.state_ambiguity_basis == StateAmbiguityBasis::NlWl) {
        log->debug("holdAmbiguities skipped: NlWl basis (LAMBDA NL fix not yet implemented)");
        return;
    }

    // The held set is the rows the fix constrained.  Rebuilding the DD pairs here
    // from the state alone has no observations, so every satellite would get
    // elevation 0 and the AR elevation mask would drop each pair; the fix itself
    // already holds the epoch's candidate set, pivots and mask.  A fix that
    // constrained no single-signal DD (WL-only) leaves the rows empty.
    const auto& rows = resolution.fixed_dd_rows;
    if (rows.empty()) {
        log->debug("Fix-and-hold skipped: the accepted fix constrained no single-signal DD ambiguity");
        return;
    }

    const int nb = static_cast<int>(rows.size());
    const int nx = static_cast<int>(state_manager.getStateSize());
    Eigen::VectorXd x = state_manager.getStateVector();
    Eigen::MatrixXd P = state_manager.getCovariance();

    // Build pseudo-observation: v = (xa[i]-xa[ref]) - (x[i]-x[ref])
    // where xa is the fixed state
    Eigen::VectorXd v = Eigen::VectorXd::Zero(nb);
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(nb, nx);
    int nv = 0;

    for (int k = 0; k < nb; ++k) {
        int idx_i = rows[k].state_idx_i;
        int idx_r = rows[k].state_idx_ref;

        if (idx_i < 0 || idx_r < 0 || idx_i >= nx || idx_r >= nx) continue;
        if (idx_i >= resolution.fixed_state.size() ||
            idx_r >= resolution.fixed_state.size()) continue;

        double dd_fixed = resolution.fixed_state(idx_i) - resolution.fixed_state(idx_r);
        double dd_float = x(idx_i) - x(idx_r);

        v(nv) = dd_fixed - dd_float;
        H(nv, idx_i) = 1.0;
        H(nv, idx_r) = -1.0;
        ++nv;
    }

    if (nv == 0) return;

    v.conservativeResize(nv);
    H.conservativeResize(nv, nx);

    // Kalman update with hold variance
    Eigen::MatrixXd R = Eigen::MatrixXd::Identity(nv, nv) * config_.hold_variance;
    KalmanFilter::josephPseudoUpdate(x, P, H, v, R, x, P);

    state_manager.setStateVector(x);
    state_manager.setCovariance(P);

    log->info("Fix-and-hold applied: {} DD constraints, hold_var={:.4f}", nv, config_.hold_variance);
}

// ===========================================================================
// Fix-and-hold for baseline (DD) state
//
// Each ambiguity row is a single selector H(k, dd_idx)=1 instead of the
// (i, ref) row used by the SD path, because the state value already is the DD.
// ===========================================================================

void AmbiguityResolver::holdAmbiguitiesDd(StateManager& state_manager,
                                          const AmbiguityResolution& resolution) {
    auto log = log_manager_.getLogger("ambiguity_resolver");

    if (!resolution.success || config_.ar_mode != 3) return;

    // Collect every DD-keyed ambiguity index that is in range of the
    // resolution's fixed_state.  Only the range is checked: an ambiguity added
    // between resolveDd() and this call is skipped when its index falls outside
    // fixed_state, since its row would reference a non-existent fixed value.
    std::vector<int> dd_indices;
    const auto& amb_map = state_manager.getAmbiguities();
    const Eigen::Index n_fixed = resolution.fixed_state.size();
    for (const auto& [key, idx] : amb_map) {
        if (key.compare(0, 3, "DD|") != 0) continue;
        const Eigen::Index ei = static_cast<Eigen::Index>(idx);
        if (ei < 0 || ei >= n_fixed) continue;
        dd_indices.push_back(static_cast<int>(idx));
    }

    if (dd_indices.empty()) {
        log->debug("Fix-and-hold (DD): no DD ambiguities in state, skipping");
        return;
    }

    const int nb = static_cast<int>(dd_indices.size());
    const int nx = static_cast<int>(state_manager.getStateSize());
    Eigen::VectorXd x = state_manager.getStateVector();
    Eigen::MatrixXd P = state_manager.getCovariance();

    // Pseudo-observation v(k) = fixed_state(dd_k) - x(dd_k).
    // H(k, dd_k) = 1: a selector rather than a difference.
    Eigen::VectorXd v(nb);
    Eigen::MatrixXd H = Eigen::MatrixXd::Zero(nb, nx);
    for (int k = 0; k < nb; ++k) {
        const int idx = dd_indices[k];
        v(k) = resolution.fixed_state(idx) - x(idx);
        H(k, idx) = 1.0;
    }

    Eigen::MatrixXd R = Eigen::MatrixXd::Identity(nb, nb) * config_.hold_variance;
    KalmanFilter::josephPseudoUpdate(x, P, H, v, R, x, P);

    state_manager.setStateVector(x);
    state_manager.setCovariance(P);

    log->info("Fix-and-hold (DD) applied: {} ambiguities, hold_var={:.4f}",
              nb, config_.hold_variance);
}

} // namespace GnssProcessor
