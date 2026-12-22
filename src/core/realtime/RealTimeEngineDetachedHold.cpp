/**
 * @file RealTimeEngineDetachedHold.cpp
 * @brief The detached hold (estimation.ambiguity_resolution.detached_hold) and the bar on fixing that empties it.
 *
 * resolveAmbiguities (RealTimeEngineEstimate.cpp) calls these around the integer search.  The memory of the held
 * integers and its rows are filter/HeldMemory.hpp.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/GnssIdentity.hpp"
#include "common/PppUtils.hpp"          // carrier wavelengths
#include "filter/HeldMemory.hpp"
#include "filter/StateKeySchema.hpp"
#include "math/TimeUtils.hpp"

#include <Eigen/Dense>
#include <fmt/format.h>

#include <cstddef>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// ---------------------------------------------------------------------------
// The detached hold (estimation.ambiguity_resolution.detached_hold; card HRT, design (b))
// ---------------------------------------------------------------------------
//
// One float recursion that no fix touches; the integers in memory (filter/HeldMemory.hpp), one
// record per satellite against one anchor per (constellation, signal) group; the search run every
// epoch on the float conditioned on the memory, so it sees the state the held run carries; the fix
// it installs taken into the memory; the output formed every epoch as the float conditioned on the
// memory.  With estimation.ambiguity_resolution.hold_test the held set of each constellation is
// tested against the float before the search (measure: traced; act: a set above the level leaves
// the memory, a reset and never a repair) and a fix enters only if its own set is under the level.

namespace {

/// The members of a memory as "sat signal" strings (the closure counts).
std::set<std::string> heldMembers(const HeldMemory& m) {
    std::set<std::string> out;
    for (const auto& [key, g] : m.groups) {
        if (g.anchor.empty()) continue;
        out.insert(g.anchor + " " + g.signal);
        for (const auto& [sat, e] : g.sats) out.insert(sat + " " + g.signal);
    }
    return out;
}

/// The groups of one constellation copied from @p from into @p to (those of @p to removed first).
void restoreConstellation(HeldMemory& to, const HeldMemory& from, char c) {
    for (auto it = to.groups.begin(); it != to.groups.end();)
        it = it->second.constellation == c ? to.groups.erase(it) : std::next(it);
    for (const auto& [key, g] : from.groups)
        if (g.constellation == c) to.groups[key] = g;
}

}  // namespace

void RealTimeEngine::setFixingBarred(bool barred) {
    if (barred == fixing_bar_.barred) return;
    fixing_bar_.barred = barred;
    fixing_bar_.released = false;
}

bool RealTimeEngine::fixingBarredEpoch_(RtEpochContext& ctx) {
    if (!fixing_bar_.barred) return false;
    ++fixing_bar_.epochs;
    if (fixing_bar_.released) return true;
    fixing_bar_.released = true;
    // Every hold leaves: the held satellites' ambiguities re-floated at the reset sigma (all signals), their held
    // pairs forgotten, and the detached hold's memory emptied.  The float of the other satellites is left alone.
    std::set<std::string> sats;
    if (ambiguity_resolver_) sats = ambiguity_resolver_->heldSatellites();
    for (const auto& s : held_.memory.satellites()) sats.insert(s);
    const double reset_std = config_.getAmbiguityStd();
    int n_keys = 0;
    for (const auto& sat : sats) {
        std::vector<std::string> keys;
        for (const auto& [key, idx] : state_manager_->getAmbiguities()) {
            (void)idx;
            const auto parts = StateKeys::parseAmbiguityKey(key);
            if (parts && parts->satellite == sat) keys.push_back(key);
        }
        for (const auto& key : keys)
            if (state_manager_->resetAmbiguity(key, reset_std)) ++n_keys;
        noteAmbLevelDisturbed_(sat);
    }
    if (ambiguity_resolver_) ambiguity_resolver_->forgetHeldPairs(sats);
    held_.memory = HeldMemory{};
    fixing_bar_.released_satellites += static_cast<long long>(sats.size());
    std::string list;
    for (const auto& s : sats) list += (list.empty() ? "" : ",") + s;
    log_manager_.getLogger("rt_engine")->warn(
        "{}Refused product contract: fixing barred; {} held satellite(s) released ({} ambiguity key(s) re-floated at "
        "std {:.3f} m): {}", ctx.epoch_prefix, sats.size(), n_keys, reset_std, list.empty() ? "none" : list);
    return true;
}

void RealTimeEngine::heldForget_(const std::string& epoch_prefix) {
    const HeldForget f = heldMemoryForget(held_.memory, *state_manager_);
    held_.counters.left_restart += f.restarted;
    held_.counters.left_absent  += f.absent;
    held_.counters.left_emptied += f.emptied;
    held_.counters.rekeys       += f.rekeyed;
    if (f.left.empty()) return;
    auto log = log_manager_.getLogger("rt_engine");
    std::string list;
    for (const auto& e : f.left) list += (list.empty() ? "" : "; ") + e;
    log->info("{}HELDMEM leave: {} member(s) ({} restart, {} absent, {} emptied; {} anchor(s) re-keyed): {}",
              epoch_prefix, f.left.size(), f.restarted, f.absent, f.emptied, f.rekeyed, list);
}

void RealTimeEngine::heldTestAndRelease_(RtEpochContext& ctx) {
    const int mode = config_.getArHoldTest();
    if (mode == 0 || held_.memory.groups.empty()) {
        for (auto& [c, run] : held_.above_run) run = 0;
        return;
    }
    auto log = log_manager_.getLogger("rt_engine");
    const Eigen::VectorXd x = state_manager_->getStateVector();
    const Eigen::MatrixXd P = state_manager_->getCovariance();
    const double hv = config_.getArHoldVariance();
    Eigen::VectorXd xc;
    Eigen::MatrixXd Pc;
    conditionOnHeld(x, P, heldMemoryRows(held_.memory, *state_manager_), hv, xc, Pc);
    const double pos_q = heldPositionForm(x, P, xc, Pc, static_cast<int>(state_manager_->getPositionIndex()));
    const double t_s = TimeUtils::continuousGpsSeconds(ctx.current_time);
    std::set<char> tested;
    for (const HeldSetTest& t : heldMemoryTest(held_.memory, *state_manager_, x, P, kHoldTestAlpha)) {
        tested.insert(t.constellation);
        ++held_.counters.test_evaluations;
        int& run = held_.above_run[t.constellation];
        const bool above = t.above();
        if (above) {
            ++held_.counters.test_above;
            if (run == 0) ++held_.counters.crossings_1;
            if (++run == 10) ++held_.counters.crossings_10;
        } else {
            run = 0;
        }
        HeldTestTraceRow row{ "test", t.constellation, held_.memory.memberCount(t.constellation), t.rows, t.T,
                              t.level, pos_q, t.worst_w, t.worst_sat, t.worst_signal };
        held_.test_rows.push_back(row);
        if (!above || mode != 2) continue;
        // Act: the constellation's held set leaves the memory (a reset, not a repair).
        HeldReleaseOpen rel;
        rel.constellation = t.constellation;
        rel.t_s = t_s;
        restoreConstellation(rel.released, held_.memory, t.constellation);
        const int n_members = held_.memory.memberCount(t.constellation);
        restoreConstellation(held_.memory, HeldMemory{}, t.constellation);
        held_.counters.left_release += n_members;
        ++held_.counters.releases;
        held_.releases_open.push_back(std::move(rel));
        row.event = "release";
        held_.test_rows.push_back(row);
        run = 0;
        log->info("{}HELDREL release {}: {} member(s), T {:.2f} above {:.2f} ({} rows); worst {} {} w {:+.2f}; "
                  "position form {:.2f}", ctx.epoch_prefix, t.constellation, n_members, t.T, t.level, t.rows,
                  t.worst_sat, t.worst_signal, t.worst_w, pos_q);
    }
    for (auto& [c, run] : held_.above_run)
        if (!tested.count(c)) run = 0;
}

AmbiguityResolution RealTimeEngine::resolveDetached_(RtEpochContext& ctx, const std::map<std::string, int>& wl_ambs,
                                                     const std::map<std::string, double>& wl_fracs,
                                                     const std::map<std::string, WlArcQuality>& wl_quality) {
    auto log = log_manager_.getLogger("rt_engine");
    const std::string& epoch_prefix = ctx.epoch_prefix;
    const double hv = config_.getArHoldVariance();
    const Eigen::VectorXd x = state_manager_->getStateVector();
    const Eigen::MatrixXd P = state_manager_->getCovariance();

    // The search reads the float conditioned on the memory: the state the held run carries.
    StateManager conditioned(*state_manager_);
    {
        Eigen::VectorXd xc;
        Eigen::MatrixXd Pc;
        conditionOnHeld(x, P, heldMemoryRows(held_.memory, *state_manager_), hv, xc, Pc);
        conditioned.setStateVector(xc);
        conditioned.setCovariance(Pc);
    }
    ambiguity_resolver_->setHeldMemory(&held_.memory);   // the census counts from the memory
    AmbiguityResolution ar_result =
        ambiguity_resolver_->resolve(conditioned, ctx.modeled_obs, wl_ambs, wl_fracs, wl_quality);
    last_ar_ran_ = true;
    last_ar_result_ = ar_result;
    ++held_.counters.searches;
    if (!ar_result.success && !ar_result.state_written) return ar_result;
    if (ar_result.success)
        log->info("{}AR: fixed {}/{} ambs, ratio={:.2f} (detached hold: into the memory)",
                  epoch_prefix, ar_result.num_fixed, ar_result.num_candidates, ar_result.ratio);

    // Take the fix into a copy of the memory; the entry test of each constellation it touched.
    const PppUtils& utils = ppp_model_->pppUtils();
    const HeldWavelengthFn lambda = [&utils](const std::string& sat, const std::string& sig) {
        return utils.getWavelength(systemOfSat(sat), sig, sat);
    };
    HeldMemory tentative = held_.memory;
    const HeldHarvest h = heldMemoryHarvest(tentative, *state_manager_, ar_result.fixed_state,
                                            ar_result.fixed_covariance, hv, lambda);
    held_.counters.changed += h.changed;
    held_.counters.islands += h.islands;
    const int mode = config_.getArHoldTest();
    if (mode != 0 && (h.joined > 0 || h.changed > 0)) {
        std::set<char> touched;
        for (const auto& js : h.joined_sats) touched.insert(js.empty() ? 'G' : js[0]);
        if (h.changed > 0)
            for (const auto& [key, g] : tentative.groups) touched.insert(g.constellation);
        for (const HeldSetTest& t : heldMemoryTest(tentative, *state_manager_, x, P, kHoldTestAlpha)) {
            if (!touched.count(t.constellation)) continue;
            ++held_.counters.entry_tests;
            const bool above = t.above();
            if (above) ++held_.counters.entry_above;
            const bool refuse = above && mode == 2;
            held_.test_rows.push_back(HeldTestTraceRow{ refuse ? "entry_refused" : "entry", t.constellation,
                                                        tentative.memberCount(t.constellation), t.rows, t.T,
                                                        t.level, 0.0, t.worst_w, t.worst_sat, t.worst_signal });
            if (!refuse) continue;
            restoreConstellation(tentative, held_.memory, t.constellation);
            log->info("{}HELDREL entry refused {}: T {:.2f} above {:.2f} ({} rows); worst {} {} w {:+.2f}",
                      epoch_prefix, t.constellation, t.T, t.level, t.rows, t.worst_sat, t.worst_signal, t.worst_w);
        }
    }
    const std::set<std::string> before = heldMembers(held_.memory);
    const std::set<std::string> after  = heldMembers(tentative);
    std::vector<std::string> joined;
    for (const auto& mbr : after)
        if (!before.count(mbr)) joined.push_back(mbr);
    held_.counters.joined += static_cast<long long>(joined.size());
    if (!joined.empty()) ++held_.counters.fixes_taken;
    held_.memory = std::move(tentative);
    if (!joined.empty()) {
        std::string list;
        for (const auto& e : joined) list += (list.empty() ? "" : "; ") + e;
        log->info("{}HELDMEM join: {} member(s): {}", epoch_prefix, joined.size(), list);
    }
    heldNoteReturns_(TimeUtils::continuousGpsSeconds(ctx.current_time), epoch_prefix);
    return ar_result;
}

void RealTimeEngine::heldNoteReturns_(double t_s, const std::string& epoch_prefix) {
    if (held_.releases_open.empty()) return;
    auto log = log_manager_.getLogger("rt_engine");
    for (auto it = held_.releases_open.begin(); it != held_.releases_open.end();) {
        if (it->t_first_member < 0.0 && held_.memory.memberCount(it->constellation) > 0) it->t_first_member = t_s;
        // Compare every pair of released satellites that are both members again, group by group.
        int compared = 0, differ = 0;
        for (const auto& [key, old_g] : it->released.groups) {
            const auto ng = held_.memory.groups.find(key);
            if (ng == held_.memory.groups.end()) continue;
            std::vector<std::string> both;
            if (ng->second.holds(old_g.anchor)) both.push_back(old_g.anchor);
            for (const auto& [sat, e] : old_g.sats)
                if (ng->second.holds(sat)) both.push_back(sat);
            for (std::size_t a = 1; a < both.size(); ++a) {
                const int d_old = old_g.integerOf(both[a]) - old_g.integerOf(both[0]);
                const int d_new = ng->second.integerOf(both[a]) - ng->second.integerOf(both[0]);
                ++compared;
                if (d_old != d_new) ++differ;
            }
        }
        if (compared == 0) { ++it; continue; }
        const bool same = differ == 0;
        ++(same ? held_.counters.after_same : held_.counters.after_other);
        const double without = (it->t_first_member - it->t_s) / 60.0;
        held_.counters.minutes_without_hold += without;
        log->info("{}HELDREL return {}: {} after {:.1f} min ({} of {} pair(s) differ); first member again after "
                  "{:.1f} min", epoch_prefix, it->constellation, same ? "after_same" : "after_other",
                  (t_s - it->t_s) / 60.0, differ, compared, without);
        it = held_.releases_open.erase(it);
    }
}

void RealTimeEngine::formHeldOutput_() {
    const Eigen::VectorXd x = state_manager_->getStateVector();
    const Eigen::MatrixXd P = state_manager_->getCovariance();
    conditionOnHeld(x, P, heldMemoryRows(held_.memory, *state_manager_), config_.getArHoldVariance(), held_.fix_x,
                    held_.fix_P);
    held_.fix_valid = true;
    ++held_.counters.epochs;
    if (!held_.memory.groups.empty()) ++held_.counters.epochs_any_held;
}

void RealTimeEngine::heldView_(Eigen::VectorXd& x, Eigen::MatrixXd& P) const {
    HeldMemory continuous = held_.memory;
    heldMemoryForget(continuous, *state_manager_);
    const Eigen::VectorXd xf = state_manager_->getStateVector();
    const Eigen::MatrixXd Pf = state_manager_->getCovariance();
    conditionOnHeld(xf, Pf, heldMemoryRows(continuous, *state_manager_), config_.getArHoldVariance(), x, P);
}

/// The run-end line of the detached hold: counts, test, releases, the closure identity (joined = left + still held).
std::string RealTimeEngine::detachedHoldRunEndLine() const {
    const DetachedHoldCounters& c = held_.counters;
    const long long at_end = held_.memory.memberCount();
    const long long left = c.left_restart + c.left_absent + c.left_emptied + c.left_release;
    const bool closed = c.joined == left + at_end;
    const char* mode = config_.getArHoldTest() == 2 ? "act" : (config_.getArHoldTest() == 1 ? "measure" : "off");
    return fmt::format(
        "Detached hold: {} epochs, {} with a member ({:.1f} %); {} searches on the conditioned float, {} fixes taken; "
        "members {} joined, {} integers moved, {} islands not taken; left {} restart, {} absent, {} emptied, {} "
        "released; {} anchors re-keyed; {} held at the end; closure {} = {} + {} {}; hold test {}: {} sets tested, {} "
        "above (alpha 1e-5), crossings {} (one epoch) and {} (ten epochs), {} releases ({} after_same, {} "
        "after_other, {} not returned, {:.1f} min without a member over the returned), entry {} tested, {} above",
        c.epochs, c.epochs_any_held,
        c.epochs > 0 ? 100.0 * static_cast<double>(c.epochs_any_held) / static_cast<double>(c.epochs) : 0.0,
        c.searches, c.fixes_taken, c.joined, c.changed, c.islands, c.left_restart, c.left_absent, c.left_emptied,
        c.left_release, c.rekeys, at_end, c.joined, left, at_end, closed ? "(holds)" : "(FAILS)", mode,
        c.test_evaluations, c.test_above, c.crossings_1, c.crossings_10, c.releases, c.after_same, c.after_other,
        held_.releases_open.size(), c.minutes_without_hold, c.entry_tests, c.entry_above);
}

}  // namespace GnssProcessor
