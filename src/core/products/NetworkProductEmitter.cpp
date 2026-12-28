/**
 * @file NetworkProductEmitter.cpp
 * @brief Implementation of the PPP-RTK network product emitter (Sink A): the armed tests, the marks, and one
 *        emission's records and counters.
 *
 * The pre-passes of an emission are in NetworkProductEmitterPrepass.cpp, the snapshot lines in
 * NetworkProductEmitterState.cpp.
 */

#include "products/NetworkProductEmitter.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "common/GnssTypes.hpp"
#include "common/SignalBand.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

NetworkProductEmitter::NetworkProductEmitter(double disc_threshold_m, bool emit_clock_disc,
                                             double staleness_horizon_s,
                                             bool code_bias_jump_test,
                                             bool clock_disc_on_set_change,
                                             double disc_threshold_frac_cycles,
                                             bool disc_mark_scope_channel,
                                             int disc_phase_visible_min_sats)
    : disc_threshold_m_(disc_threshold_m),
      disc_threshold_frac_cycles_(disc_threshold_frac_cycles),
      disc_mark_scope_channel_(disc_mark_scope_channel),
      emit_clock_disc_(emit_clock_disc),
      staleness_horizon_s_(staleness_horizon_s),
      code_bias_jump_test_(code_bias_jump_test),
      clock_disc_on_set_change_(clock_disc_on_set_change) {
    // The phase-visible step test is armed by a positive minimum voter count; anything
    // else is the legacy phase test (the member's default 0).
    if (disc_phase_visible_min_sats > 0) disc_pv_min_sats_ = disc_phase_visible_min_sats;
}

void NetworkProductEmitter::setStepClassTest(const std::vector<std::string>& pairs, double tol_cyc) {
    if (!(tol_cyc > 0.0 && tol_cyc < 0.5))
        throw std::invalid_argument("step-class tolerance must be in (0, 0.5) cycle");
    std::vector<StepClassFamily> fams;
    for (const std::string& e : pairs) {
        if (e.size() != 9 || e[1] != ':' || e[5] != '/' || e[2] != 'L' || e[6] != 'L' || e[3] == e[7])
            throw std::invalid_argument("step-class family '" + e + "' is not \"<c>:<signal>/<signal>\"");
        StepClassFamily f;
        f.constellation = e[0];
        f.p1 = e.substr(2, 3);
        f.p2 = e.substr(6, 3);
        f.c1 = "C" + f.p1.substr(1);
        f.c2 = "C" + f.p2.substr(1);
        const System sys = systemFromLetter(f.constellation);
        f.f1_hz = nominalCarrierFrequencyOfDigitHz(sys, f.p1[1]);
        f.f2_hz = nominalCarrierFrequencyOfDigitHz(sys, f.p2[1]);
        if (!(f.f1_hz > 0.0 && f.f2_hz > 0.0) || f.f1_hz == f.f2_hz)
            throw std::invalid_argument("step-class family '" + e + "' has no two distinct nominal frequencies");
        fams.push_back(f);
    }
    sc_families_ = std::move(fams);
    sc_tol_cyc_  = tol_cyc;
    last_sc_.clear();
    sc_have_prev_ = false;
}

void NetworkProductEmitter::setUnsettledSteps(const std::vector<std::string>& families) {
    std::vector<UnsettledFamily> fams;
    for (const std::string& e : families) {
        if (e.size() != 9 || e[1] != ':' || e[5] != '/' || e[2] != 'L' || e[6] != 'L' || e[3] == e[7])
            throw std::invalid_argument("unsettled-steps family '" + e + "' is not \"<c>:<signal>/<signal>\"");
        fams.push_back(UnsettledFamily{ e[0], e.substr(2, 3), e.substr(6, 3), e });
    }
    us_families_ = std::move(fams);
    us_prev_both_.clear();
}

void NetworkProductEmitter::setUnsettledThirdSignals(const std::vector<std::string>& cascades) {
    std::vector<UnsettledThird> thirds;
    for (const std::string& e : cascades) {
        // "<c>:<s1>/<s2>><s3>": 13 characters, the third signal after the '>'.
        if (e.size() != 13 || e[1] != ':' || e[5] != '/' || e[9] != '>' || e[10] != 'L')
            throw std::invalid_argument("cascade '" + e + "' is not \"<c>:<signal>/<signal>><signal>\"");
        thirds.push_back(UnsettledThird{ e[0], e.substr(10, 3), std::string(1, e[0]) + ":" + e.substr(10, 3) + " (cascade)" });
    }
    us_thirds_ = std::move(thirds);
}

bool NetworkProductEmitter::continuityGuardLowered_(const std::string& key) const {
    if (!(cg_thr_cyc_ > 0.0)) return false;
    const auto it = cg_hold_left_.find(key);
    return it != cg_hold_left_.end() && it->second > 0;
}

void NetworkProductEmitter::continuityGuardRun_(const NetworkSatSolution& s, SsrPhaseBias& rec,
                                                const std::map<std::string, double>& level,
                                                const std::set<std::string>& stepped) {
    for (const UnsettledFamily& f : us_families_) {
        if (s.sat.empty() || letterOfSat(s.sat) != f.constellation) continue;
        const auto e1 = rec.bias_per_signal.find(f.p1);
        const auto e2 = rec.bias_per_signal.find(f.p2);
        if (e1 == rec.bias_per_signal.end() || e2 == rec.bias_per_signal.end()) continue;
        const std::string k1 = s.sat + "|" + f.p1, k2 = s.sat + "|" + f.p2;
        GuardRun& run = cg_run_[f.name + "|" + s.sat];
        const auto lv = level.find(f.name + "|" + s.sat);
        // Both flags up as emitted (a held key was lowered in the phase records), a level, and no step of any rule:
        // the run goes on; otherwise a flagged emission with a level starts a run and any other ends it.
        const bool flagged = e1->second.signal_integer && e2->second.signal_integer;
        if (!flagged || lv == level.end()) { run = GuardRun{}; continue; }
        if (run.n == 0 || stepped.count(k1) != 0 || stepped.count(k2) != 0) { run = GuardRun{ lv->second, 1 }; continue; }
        ++run.n;
        if (run.n <= cg_min_run_ || std::abs(lv->second - run.ref) <= cg_thr_cyc_) continue;
        // The trip: both flags lowered from this emission for the hold, both counters stepped now (the unsettled
        // steps step them at the lowered emissions after this one, and once more when the flags rise).
        ++cg_trips_[f.name];
        for (auto* e : { &e1->second, &e2->second }) {
            e->signal_integer = false;
            e->discontinuity_counter = ++disc_counter_[s.sat + "|" + (e == &e1->second ? f.p1 : f.p2)];
        }
        cg_lowered_keys_ += 2;
        cg_lowered_last_.insert(k1);
        cg_lowered_last_.insert(k2);
        cg_hold_left_[k1] = cg_hold_;
        cg_hold_left_[k2] = cg_hold_;
        run = GuardRun{};
    }
}

void NetworkProductEmitter::applyContinuityGuardFlags(NetworkSolutionEpoch& sol) const {
    if (cg_lowered_last_.empty()) return;
    for (NetworkSatSolution& s : sol.sats)
        for (auto& [signal, npb] : s.phase_bias)
            if (cg_lowered_last_.count(s.sat + "|" + signal) != 0) npb.signal_integer = false;
}

void NetworkProductEmitter::stampWanderTerm(NetworkSolutionEpoch& sol, SsrCorrectionStore& store, bool global_bump,
                                            const std::set<char>& datum_consts,
                                            const std::set<std::string>& retro_sats) {
    if (!wander_armed_) return;
    std::vector<WanderSample> samples;
    samples.reserve(sol.sats.size());
    for (const NetworkSatSolution& s : sol.sats) {
        if (s.sat.empty() || !s.has_clock) continue;
        std::set<std::string> held;
        for (const auto& kv : s.phase_bias) held.insert(kv.first);
        const char cons = letterOfSat(s.sat);
        const WanderPairSignals pair = wanderPair(cons, held);
        if (pair.s1.empty()) continue;
        const System sys = systemOfSat(s.sat);
        const auto id1 = SignalId::fromObsCode(sys, pair.s1);
        const auto id2 = SignalId::fromObsCode(sys, pair.s2);
        if (!id1 || !id2) continue;
        const double f1 = id1->frequencyHz(0);
        const double f2 = id2->frequencyHz(0);
        if (!(f1 > 0.0 && f2 > 0.0) || f1 == f2) continue;
        const double a1 = f1 * f1 / (f1 * f1 - f2 * f2);
        const double a2 = -f2 * f2 / (f1 * f1 - f2 * f2);
        const NetworkPhaseBias& pb1 = s.phase_bias.at(pair.s1);
        const NetworkPhaseBias& pb2 = s.phase_bias.at(pair.s2);
        WanderSample w;
        w.sat           = s.sat;
        w.level_m       = s.clock_c0_m - (a1 * pb1.bias_m + a2 * pb2.bias_m);
        w.record_step_m = s.record_step_m;
        w.record        = s.clock_iode;
        w.marks         = fmt::format("{}:{}:{}:{}|{}:{}:{}:{}|{}", pair.s1, pb1.signal_integer ? 1 : 0,
                                      pb1.wide_lane_integer, discontinuityCounter(s.sat, pair.s1), pair.s2,
                                      pb2.signal_integer ? 1 : 0, pb2.wide_lane_integer,
                                      discontinuityCounter(s.sat, pair.s2), clockDiscontinuityCounter(s.sat));
        w.declared      = global_bump || datum_consts.count(cons) != 0 || retro_sats.count(s.sat) != 0;
        samples.push_back(std::move(w));
    }
    const std::map<std::string, double> tokens = wander_.update(sol.epoch_time.week * 604800.0 + sol.epoch_time.tow,
                                                                samples);
    for (NetworkSatSolution& s : sol.sats) {
        const auto it = tokens.find(s.sat);
        s.wander_m = it == tokens.end() ? 0.0 : it->second;
        if (it != tokens.end()) store.setClockWander(s.sat, it->second);
    }
}

void NetworkProductEmitter::setContinuityGuard(double thr_cyc, int hold, int min_run) {
    if (us_families_.empty())
        throw std::invalid_argument("the continuity guard needs the unsettled steps (setUnsettledSteps first)");
    if (!(thr_cyc > 0.0) || hold < 1 || min_run < 1)
        throw std::invalid_argument("the continuity guard needs a threshold > 0, a hold >= 1 and a minimum run >= 1");
    cg_thr_cyc_ = thr_cyc;
    cg_hold_    = hold;
    cg_min_run_ = min_run;
}

const char* NetworkProductEmitter::discChannelName(DiscChannel c) {
    switch (c) {
        case kDiscChanClock:     return "clk";
        case kDiscChanCodeBias:  return "cb";
        case kDiscChanPhaseBias: return "pb";
        default:                 return "?";
    }
}

double NetworkProductEmitter::discThresholdM(const std::string& sat,
                                             const std::string& signal) const {
    // Legacy flat metre gate unless the per-λ fractional-cycle mode is armed.
    if (disc_threshold_frac_cycles_ <= 0.0) return disc_threshold_m_;
    // frac·λ(sat,signal) is a fixed contract: λ is a public, static property of the
    // band, so producer and replay consumer compute the same threshold.  λ comes from
    // SignalBand's stateless classifier; an unrecognized signal (λ == 0) falls back to
    // the flat gate, so an unknown code does not disable the discontinuity test.
    const auto cls = classifySignalForSat(sat, signal);
    const double lambda = nominalWavelengthM(cls.band);
    return (lambda > 0.0) ? disc_threshold_frac_cycles_ * lambda : disc_threshold_m_;
}

void NetworkProductEmitter::markDatumChange(const std::set<char>& constellations) {
    if (constellations.empty()) force_all_bump_ = true;   // global (pre-A2 semantics)
    else forced_bump_consts_.insert(constellations.begin(), constellations.end());
}

void NetworkProductEmitter::markReleasedSignals(const std::set<std::pair<std::string, std::string>>& keys) {
    if (sc_families_.empty()) return;   // the release increments belong to the step declaration
    for (const auto& [sat, signal] : keys) {
        sc_release_pending_.insert(sat + "|" + signal);
        ++sc_release_marks_;
    }
}

void NetworkProductEmitter::markSatDiscontinuity(const std::set<std::string>& satellites,
                                                 unsigned channels) {
    forced_bump_sats_.insert(satellites.begin(), satellites.end());
    // Under the per-channel scope, record which channels the marking site names;
    // an empty mask means all channels.  The legacy scope never reads
    // the map, so it is not built there and that path is unchanged.  Two sites
    // marking the same satellite in one epoch OR their masks; this is how a site
    // that moves two channels (the T3c δtˢ↔dˢ re-split, an ephemeris cutover with
    // an unknown Δ) declares both.
    // The clock scope of a datum change reads the mask too (a clock-only mark on a
    // scoped constellation stays clock-only), so the map is built under either scope.
    if (!disc_mark_scope_channel_ && !datum_mark_clock_scope_) return;
    const unsigned mask = (channels & kDiscChanAll) ? (channels & kDiscChanAll) : kDiscChanAll;
    for (const auto& s : satellites) forced_bump_chan_[s] |= mask;
}

unsigned NetworkProductEmitter::pendingMarkChannels(const std::string& sat) const {
    // Read-only twin of constForced_ and satForced_: the same two sources
    // with the same precedence.  It is a separate copy because satForced_
    // updates the MS tally and the MarkScopeEvent census as side effects;
    // callers run this probe before the emit, so counting here would
    // double-count there.  It does not look at the clock scope of a datum
    // change: there it answers every channel, also for a satellite whose
    // biases datumForcedBias_ and satForced_ leave undeclared.
    unsigned mask = 0u;
    if (!sat.empty()
        && (force_all_bump_ || forced_bump_consts_.count(letterOfSat(sat)) != 0))
        mask |= kDiscChanAll;   // a datum change re-declares every channel it reaches
    if (forced_bump_sats_.count(sat) != 0) {
        if (!disc_mark_scope_channel_) {
            mask |= kDiscChanAll;   // legacy scope: the mark names the whole satellite
        } else {
            const auto it = forced_bump_chan_.find(sat);
            mask |= (it == forced_bump_chan_.end()) ? kDiscChanAll : it->second;
        }
    }
    return mask;
}

std::map<char, NetworkProductEmitter::PbSeamConstTally>
NetworkProductEmitter::pbSeamCensus(const NetworkSolutionEpoch& sol) const {
    // Read-only twin of the phase jump test in emitPhaseBias_, kept as a separate copy
    // so that it cannot change any emitted byte: it reproduces the test's population,
    // threshold and key spelling and nothing else.  The OFF run does not call it; the
    // ON run calls it before emitToStore.  The tallied step is the raw ΔPB: the
    // declared level-step removal is not applied here.  A change to the jump test's
    // population or threshold belongs here too.
    std::map<char, PbSeamConstTally> out;
    const double epoch_s = sol.epoch_time.week * 604800.0 + sol.epoch_time.tow;
    for (const auto& s : sol.sats) {
        if (s.sat.empty() || s.phase_bias.empty()) continue;
        const char cst = letterOfSat(s.sat);
        for (const auto& [signal, npb] : s.phase_bias) {
            const std::string key = s.sat + "|" + signal;
            const auto last_it = last_phase_bias_.find(key);
            if (last_it == last_phase_bias_.end()) continue;          // first sighting: nothing to compare
            if (staleness_horizon_s_ > 0.0) {                          // same staleness probe as staleKey_ (RTA-11)
                const auto seen = phase_last_seen_s_.find(key);
                if (seen != phase_last_seen_s_.end()
                    && (epoch_s - seen->second) > staleness_horizon_s_)
                    continue;                                          // stale ⇒ the test skips it too
            }
            PbSeamConstTally& t = out[cst];
            ++t.keys_tested;
            const double d = std::abs(npb.bias_m - last_it->second);
            if (d > t.max_abs_delta_m) t.max_abs_delta_m = d;
            if (d > discThresholdM(s.sat, signal)) ++t.keys_over;
        }
    }
    return out;
}

int NetworkProductEmitter::discontinuityCounter(const std::string& sat,
                                                const std::string& signal) const {
    const auto it = disc_counter_.find(sat + "|" + signal);
    return it != disc_counter_.end() ? it->second : 0;
}

int NetworkProductEmitter::codeBiasDiscontinuityCounter(const std::string& sat,
                                                        const std::string& signal) const {
    const auto it = code_disc_counter_.find(sat + "|" + signal);
    return it != code_disc_counter_.end() ? it->second : 0;
}

int NetworkProductEmitter::clockDiscontinuityCounter(const std::string& sat) const {
    const auto it = clock_disc_counter_.find(sat);
    return it != clock_disc_counter_.end() ? it->second : 0;
}

// The three tests below are the emitter's own first-sighting predicates, unchanged:
// the phase and code sides test the last-value baseline map (an absent key means no
// previous emission to difference against, so the jump test is skipped and the
// baseline is seeded), and the clock side tests the seen-set that the A2 clock
// channel fills.  Callers read them before emitToStore, so they describe the
// previous emission.
bool NetworkProductEmitter::isPhaseFirstSighting(const std::string& sat,
                                                 const std::string& signal) const {
    return last_phase_bias_.find(sat + "|" + signal) == last_phase_bias_.end();
}

bool NetworkProductEmitter::isCodeFirstSighting(const std::string& sat,
                                                const std::string& signal) const {
    return last_code_bias_.find(sat + "|" + signal) == last_code_bias_.end();
}

bool NetworkProductEmitter::isClockFirstSighting(const std::string& sat) const {
    return seen_clock_sats_.find(sat) == seen_clock_sats_.end();
}

void NetworkProductEmitter::adoptDiscontinuityCounters(
    const std::map<std::string, int>& phase,
    const std::map<std::string, int>& code,
    const std::map<std::string, int>& clock) {
    // Tail-reader adoption (RTA-4): overwrite the counters, and only the counters,
    // with the file's authoritative post-emit values.  Baselines, first-sighting
    // markers and satellite-set trackers stay as the preceding emitToStore seeded
    // them, so later epochs step on top of the adopted values.
    for (const auto& [key, v] : phase) disc_counter_[key]       = v;
    for (const auto& [key, v] : code)  code_disc_counter_[key]  = v;
    for (const auto& [sat, v] : clock) clock_disc_counter_[sat] = v;
}

const char* NetworkProductEmitter::filedDisagreementClassName(FiledDisagreementClass c) {
    switch (c) {
        case FiledDisagreementClass::PhaseFlagDown:    return "phase flag down";
        case FiledDisagreementClass::PhaseFlagRise:    return "phase flag rise";
        case FiledDisagreementClass::PhaseFlagUp:      return "phase flag up";
        case FiledDisagreementClass::PhaseReplayAhead: return "phase replay step only";
        case FiledDisagreementClass::Code:             return "code";
        case FiledDisagreementClass::Clock:            return "clock";
    }
    return "?";
}

void NetworkProductEmitter::takeFiledCounter_(FiledDisagreementClass cls, const std::string& key, int filed,
                                              int& own) {
    if (own != filed) {
        filed_disagreements_.push_back(FiledDisagreement{ cls, key, filed, own });
        ++filed_disagreement_totals_[static_cast<std::size_t>(cls)];
    }
    own = filed;
}

void NetworkProductEmitter::rebaseRecordStep_(const std::string& sat, double step_m) {
    constexpr double kC = Constants::SPEED_OF_LIGHT;
    // The step-class levels E_b = (C - P_b + x) / lambda_b: the clock enters each band over its wavelength.
    for (std::size_t fi = 0; fi < sc_families_.size(); ++fi) {
        const StepClassFamily& fam = sc_families_[fi];
        const auto it = last_sc_.find(std::to_string(fi) + "|" + sat);
        if (it == last_sc_.end()) continue;
        it->second.e1 += step_m * fam.f1_hz / kC;
        it->second.e2 += step_m * fam.f2_hz / kC;
    }
    // The phase-visible baselines: the clock less the phase bias, one per signal of the satellite.
    const std::string prefix = sat + "|";
    for (auto it = last_pv_.lower_bound(prefix); it != last_pv_.end() && it->first.compare(0, prefix.size(), prefix) == 0;
         ++it)
        it->second.cmp_m += step_m;
    // The purity check's two earlier clocks (a constant shift leaves their own difference alone).
    if (const auto h = dms_clock_hist_.find(sat); h != dms_clock_hist_.end()) {
        h->second[0].second += step_m;
        h->second[1].second += step_m;
    }
    // The continuity guard's levels (E_1, E_2) at the last emission, on the families' nominal wavelengths.
    for (const UnsettledFamily& f : us_families_) {
        const double l1 = nominalWavelengthM(classifySignalForSat(sat, f.p1).band);
        const double l2 = nominalWavelengthM(classifySignalForSat(sat, f.p2).band);
        if (!(l1 > 0.0 && l2 > 0.0)) continue;
        if (const auto it = cg_prev_e_.find(f.name + "|" + sat); it != cg_prev_e_.end()) {
            it->second.first  += step_m / l1;
            it->second.second += step_m / l2;
        }
        // ... and the reference of the running flagged run, whose level (f1 E_1 - f2 E_2) / (f1 - f2) moves by this.
        if (const auto run = cg_run_.find(f.name + "|" + sat); run != cg_run_.end() && run->second.n > 0)
            run->second.ref += step_m / l1 + step_m / l2;
    }
    ++record_rebases_;
    record_rebase_max_abs_m_ = std::max(record_rebase_max_abs_m_, std::abs(step_m));
}

// The per-channel staleness probe on the epoch's product time (RTA-11).
// On the phase and code channels, a key whose last emit is further back than the
// horizon skips the value-jump test (and, for code, the structural triggers) and
// its baseline is overwritten with the new value: a return after a long absence
// is not treated as a fault.  A forced datum change still steps the counter on
// such a return, on all three channels; the clock channel does not check
// staleness at all.  Product time only (deterministic under replay); the maps
// are populated only when the horizon is armed, so the OFF path is byte-identical.
bool NetworkProductEmitter::staleKey_(const std::map<std::string, double>& last_seen, const std::string& key,
                                      double epoch_s) const {
    if (staleness_horizon_s_ <= 0.0) return false;
    const auto it = last_seen.find(key);
    return it != last_seen.end() && (epoch_s - it->second) > staleness_horizon_s_;
}

// Whether a constellation's datum was force-bumped this emit (A2 per-
// constellation scoping).  markDatumChange with an empty set sets
// force_all_bump_, which bumps every constellation (the pre-A2 global bump); a
// scoped call bumps only the named constellations.
bool NetworkProductEmitter::constForced_(char cst) const {
    return force_all_bump_ || forced_bump_consts_.count(cst) != 0;
}

// Whether a specific satellite was retro-bumped this emit (B1
// markSatDiscontinuity): a post-emit QC tier flagged its corrections as
// contaminated last epoch, so its phase, code and clock counters step now, for
// that satellite only.  Under the per-channel scope the mark applies
// only to the channels the marking site named; an unnamed channel is suppressed,
// counted, and gets a MARK_SCOPE event row (the decoupling identity of
// invariant #7).  The channel's own jump test still runs as the backstop: a phase
// bias that re-realizes under a clock-only mark is still declared by the
// `value_jump` branch below.  Under the legacy scope the mask is not consulted and this is
// the plain set lookup.
bool NetworkProductEmitter::satForced_(const std::string& sat, DiscChannel chan) {
    if (forced_bump_sats_.count(sat) == 0) return false;
    if (!disc_mark_scope_channel_) {
        // Clock scope of a datum change: a mark on a satellite of a scoped
        // constellation that the purity check kept clock-only bumps the channels
        // it names (the handover's clock-anchor decouple names the clock alone).
        if (!sat.empty() && dms_scoped_consts_.count(letterOfSat(sat)) != 0
            && dms_refused_sats_.count(sat) == 0) {
            const auto it = forced_bump_chan_.find(sat);
            const unsigned mask = (it == forced_bump_chan_.end()) ? kDiscChanAll : it->second;
            return (mask & chan) != 0u;
        }
        return true;
    }
    const auto it = forced_bump_chan_.find(sat);
    const unsigned mask = (it == forced_bump_chan_.end()) ? kDiscChanAll : it->second;
    if (mask & chan) {
        switch (chan) {
            case kDiscChanClock:     ++mark_channel_tally_.clk; break;
            case kDiscChanCodeBias:  ++mark_channel_tally_.cb;  break;
            case kDiscChanPhaseBias: ++mark_channel_tally_.pb;  break;
            default: break;
        }
        return true;
    }
    // One row per (satellite, suppressed channel) per emit, not per signal:
    // the code and phase channels are visited once per signal.  The vector holds
    // at most 3 × (marked satellites) entries, so the linear scan is cheap.
    const bool already =
        std::any_of(mark_scope_events_.begin(), mark_scope_events_.end(),
                    [&](const MarkScopeEvent& e) {
                        return e.suppressed == chan && e.sat == sat;
                    });
    if (!already) mark_scope_events_.push_back(MarkScopeEvent{ sat, mask, chan });
    return false;
}

// Whether a constellation datum change forces a satellite code- or phase-bias
// channel: always without the clock scope; under it, only for a satellite the purity
// check kept on every channel.  The clock channel keeps constForced_.
bool NetworkProductEmitter::datumForcedBias_(char cst, const std::string& sat) const {
    if (!constForced_(cst)) return false;
    if (dms_scoped_consts_.count(cst) == 0) return true;
    return dms_refused_sats_.count(sat) != 0;
}

/// The clock record of one satellite, its counter and its URA.
void NetworkProductEmitter::emitClock_(Emission& e, const NetworkSatSolution& s, const SsrHeader& header) {
    if (!s.has_clock) return;
    const NetworkSolutionEpoch& sol = e.sol;
    SsrCorrectionStore& store = e.store;
    const FiledDiscCounters* filed = e.filed;
    const double epoch_s = e.epoch_s;
    const char cst = rinexLetter(header.system);   // key of the per-constellation maps
    const auto& clock_set_changed = e.clock_set_changed;

    SsrClockCorrection rec;
    rec.sat           = s.sat;
    rec.c0            = s.clock_c0_m;
    rec.c1            = s.clock_c1_m_s;   // two-state clock-model drift (B3b); 0 with clock_model off (zero-order hold)
    rec.c2            = 0.0;
    rec.received_time = sol.epoch_time;
    rec.epoch_time    = sol.epoch_time;
    rec.iod_ssr       = sol.iod_ssr;
    // Carry the per-sat broadcast-anchor IODE and the RTS-orbit echo values
    // from the solution into the wire struct, so the live closed loop and
    // file replay stamp the store identically (RTF-2 plumbing).  In
    // sp3 mode all three hold the "unstamped" sentinel (-1 / -1 / {0,0});
    // brdc_rts mode populates them.  getOrbitClock's clock gate is
    // therefore byte-identical in sp3 mode (a standalone clock's clock_iode
    // inherits the paired orbit anchor).
    rec.iode          = s.clock_iode;
    rec.orbit_iod_ssr = s.orbit_iod_ssr;
    rec.orbit_epoch   = s.orbit_epoch;
    // Carry the per-sat combined code-correction σ and the code/phase
    // correlation into the store record, so the live closed loop and file
    // replay stamp them identically (M4, contract v2).  Both stay 0
    // (unstamped) unless network.emit_combined_sigma populated them, so the
    // store is otherwise byte-identical.
    rec.combined_code_sigma_m = s.sigcc_m;
    rec.code_phase_corr       = s.rho;
    // The wander token as the wire carries it (a replay); the producer stamps it after this emission
    // (stampWanderTerm).  0 without the token, so the store is otherwise byte-identical.
    rec.wander_m              = s.wander_m;
    rec.solve_time            = sol.solve_time;   // {0,0} but in a product whose clocks are solved between two solves

    // Clock discontinuity bookkeeping (A2): step the counter on a datum
    // change scoped to this satellite's constellation (a clock-pivot
    // handover), on a B1 satellite mark, or on a clock-set change.  A first
    // sighting only records the satellite (counter stays 0), so the
    // consumer's noteSsrDiscontinuity reacts only to changes.  Gated on
    // emit_clock_disc_, so a pre-A2 store is byte-identical
    // (rec.disc_counter stays 0).
    if (emit_clock_disc_) {
        int&       cctr        = clock_disc_counter_[s.sat];  // value-inits to 0
        const bool seen_before = seen_clock_sats_.count(s.sat) != 0;
        // The clock counter has only datum-change triggers (no magnitude
        // jump test), and it does not check staleness (RTA-11): a clock
        // datum move (a pivot handover or re-declaration, or under the
        // sum-to-zero datum a constellation clock-set change,
        // clock_disc_on_set_change) steps it even when the satellite returns
        // beyond the staleness horizon, because a consumer that kept its
        // state across the gap needs the reset.  staleKey_ exists only to
        // suppress a spurious jump test on the phase and code channels.
        if (seen_before && !s.sat.empty()
            && (constForced_(cst) || satForced_(s.sat, kDiscChanClock)
                || clock_set_changed.count(cst) != 0)) ++cctr;
        seen_clock_sats_.insert(s.sat);
        if (staleness_horizon_s_ > 0.0) clock_last_seen_s_[s.sat] = epoch_s;
        // A file reader takes the file's counter after the rules above have run (see takeFiledCounter_).
        if (filed)
            if (const auto f = filed->clock.find(s.sat); f != filed->clock.end())
                takeFiledCounter_(FiledDisagreementClass::Clock, s.sat, f->second, cctr);
        rec.disc_counter = cctr;
    } else if (filed) {
        // The file carries a clock counter this emitter does not stamp: it is kept as the
        // emitter's counter only, as the earlier counter installation did.
        if (const auto f = filed->clock.find(s.sat); f != filed->clock.end())
            takeFiledCounter_(FiledDisagreementClass::Clock, s.sat, f->second, clock_disc_counter_[s.sat]);
    }

    store.pushClock(rec, header);
    // The stamped record of this clock, for the next emission's record change (brdc_rts), and the
    // record changes that came without a step (the continuity tests read them without a re-base).
    if (rec.iode >= 0 && !s.sat.empty()) {
        const auto li = last_clock_iode_.find(s.sat);
        if (li != last_clock_iode_.end() && li->second != rec.iode && s.record_step_m == 0.0)
            ++record_changes_unstepped_;
        last_clock_iode_[s.sat] = rec.iode;
    }
    // Purity check history (clock scope of a datum change only): newest first.
    if (datum_mark_clock_scope_ && !s.sat.empty()) {
        auto& hist = dms_clock_hist_[s.sat];
        hist[1] = hist[0];
        hist[0] = { epoch_s, s.clock_c0_m };
        int& nh = dms_clock_hist_n_[s.sat];
        nh = std::min(nh + 1, 2);
    }

    // Per-satellite URA quality channel (B1): EWMA(σ̂0) × formal clock σ,
    // computed by the driver.  Pushed only when the producer populated it
    // (emit_ura on); absent otherwise, so the store is byte-identical.
    if (s.has_ura) {
        SsrUra ura;
        ura.sat           = s.sat;
        ura.ura_m         = s.clock_ura_m;
        ura.received_time = sol.epoch_time;
        ura.iod_ssr       = sol.iod_ssr;
        store.pushUra(ura, header);
    }
}

/// The code-bias record of one satellite and its counters.
void NetworkProductEmitter::emitCodeBias_(Emission& e, const NetworkSatSolution& s, const SsrHeader& header) {
    if (s.code_bias_m.empty()) return;
    const NetworkSolutionEpoch& sol = e.sol;
    SsrCorrectionStore& store = e.store;
    const FiledDiscCounters* filed = e.filed;
    const double epoch_s = e.epoch_s;
    const char cst = rinexLetter(header.system);   // key of the per-constellation maps
    auto& cur_band_tuple = e.cur_band_tuple;
    const auto& changed_channels = e.changed_channels;

    SsrCodeBias rec;
    rec.sat           = s.sat;
    rec.received_time = sol.epoch_time;
    rec.iod_ssr       = sol.iod_ssr;

    // The per-satellite ionosphere-free pin re-references when this
    // satellite's distinct-band set changes (a band drops, or it falls
    // to a single distinct frequency and takes the all-ones gauge), even
    // without a (const,signal) membership change; all its code biases step.
    const auto bt_it = prev_band_tuple_.find(s.sat);
    const bool sat_band_changed =
        (bt_it != prev_band_tuple_.end() && cur_band_tuple[s.sat] != bt_it->second);

    for (const auto& [signal, bias] : s.code_bias_m) {
        const std::string key  = s.sat + "|" + signal;
        const std::string chan = std::string(1, cst) + "|" + signal;

        // Step on a forced (clock-pivot) datum change, a per-(const,
        // signal) sum-to-zero set re-reference, this satellite's IF-pin
        // band-set change, or the opt-in value jump.  A first sighting
        // records the bias and leaves the counter at 0; the consumer's
        // noteSsrDiscontinuity reacts only to changes, so a steady counter
        // never triggers.
        int&       ctr           = code_disc_counter_[key];  // value-inits to 0 on first sight
        const auto cb_last_it    = last_code_bias_.find(key);
        const bool have_baseline = (cb_last_it != last_code_bias_.end());
        const bool fresh         = have_baseline && !staleKey_(code_last_seen_s_, key, epoch_s);
        const bool forced        = (!s.sat.empty() && datumForcedBias_(cst, s.sat))
                                   // per-sat retro-bump on the code channel (B1)
                                   || satForced_(s.sat, kDiscChanCodeBias);
        // Opt-in magnitude test (network.code_bias_disc_jump_test): the phase
        // jump test applied to code.  It catches value wander under weak
        // separation, which the structural triggers cannot see (they detect
        // gauge re-references, not the estimate drifting).  A stale baseline
        // suppresses it, as on the phase side.
        // Return plan R-A: a free column's declared follow step (the
        // B-record lvl= token) is removed first, as the C-record step is for the
        // phase biases.  Absent on an unarmed wire, so the test is the earlier
        // difference bit for bit.
        bool value_jump = false;
        if (code_bias_jump_test_ && have_baseline) {
            const double bar   = discThresholdM(s.sat, signal);
            const double raw_d = bias - cb_last_it->second;
            const auto   lv    = s.cb_level_step_m.find(signal);
            if (lv == s.cb_level_step_m.end()) {
                value_jump = std::abs(raw_d) > bar;
            } else {
                value_jump = std::abs(raw_d - lv->second) > bar;
                if (!value_jump && std::abs(raw_d) > bar) ++clv_cb_jump_excluded_;
            }
        }
        // A forced datum change steps the counter even on a beyond-horizon
        // return, since the consumer may still hold old-datum state (RTA-11).
        // The structural re-reference triggers (per-(const,signal)
        // sum-to-zero channel change, IF-pin band-set change) and the opt-in
        // value-jump test are suppressed on a stale baseline, as the phase
        // jump test is, because they compare against stale state.
        // Under network.code_disc_skip_set_change the channel set change is no trigger
        // (the time-linked datum moves no target at a rise or set); the emission it alone
        // would have stepped is counted instead.
        const bool set_changed = changed_channels.count(chan) != 0;
        const bool set_trigger = set_changed && !code_disc_skip_set_change_;
        if (code_disc_skip_set_change_ && have_baseline && fresh && set_changed && !forced
            && !sat_band_changed && !value_jump)
            ++code_set_steps_not_declared_;
        if (have_baseline && (forced
                || (fresh && (set_trigger || sat_band_changed || value_jump)))) {
            ++ctr;
        }
        last_code_bias_[key]        = bias;
        if (staleness_horizon_s_ > 0.0) code_last_seen_s_[key] = epoch_s;
        rec.bias_per_signal[signal] = bias;
        rec.disc_per_signal[signal] = ctr;
    }
    // A phase-family member's code-bias record (the codes-shared form, network.phase_family_codes) repeats its
    // identity's counter after every rule above, as a member's phase-bias record does.
    if (!pf_member_of_.empty() && !s.sat.empty())
        for (auto& [signal, ctr_m] : rec.disc_per_signal) {
            const auto m = pf_member_of_.find({s.sat[0], signal});
            if (m == pf_member_of_.end()) continue;
            const auto id = rec.disc_per_signal.find(m->second);
            if (id == rec.disc_per_signal.end()) continue;
            ctr_m = id->second;
            code_disc_counter_[s.sat + "|" + signal] = id->second;
        }
    // A file reader takes the file's counters after every rule above (see takeFiledCounter_).
    if (filed)
        for (auto& [signal, ctr_r] : rec.disc_per_signal) {
            const std::string key = s.sat + "|" + signal;
            const auto f = filed->code.find(key);
            if (f == filed->code.end()) continue;
            int& own = code_disc_counter_[key];
            takeFiledCounter_(FiledDisagreementClass::Code, key, f->second, own);
            ctr_r = own;
        }
    store.pushCodeBias(rec, header);
}

/// The phase-bias record of one satellite, its counters and its settled flags.
void NetworkProductEmitter::emitPhaseBias_(Emission& e, const NetworkSatSolution& s, const SsrHeader& header) {
    if (s.phase_bias.empty()) return;
    const NetworkSolutionEpoch& sol = e.sol;
    SsrCorrectionStore& store = e.store;
    const FiledDiscCounters* filed = e.filed;
    const double epoch_s = e.epoch_s;
    const char cst = rinexLetter(header.system);   // key of the per-constellation maps
    const bool cg_on = continuityGuardOn_();
    const auto& pv_verdict = e.pv_verdict;
    const auto& sc_verdict = e.sc_verdict;
    const auto& us_step    = e.us_step;
    const auto& cg_level   = e.cg_level;
    auto& cg_stepped       = e.cg_stepped;   // written

    SsrPhaseBias rec;
    rec.sat           = s.sat;
    rec.received_time = sol.epoch_time;
    rec.iod_ssr       = sol.iod_ssr;
    for (const auto& [signal, npb] : s.phase_bias) {
        const std::string key = s.sat + "|" + signal;

        // Discontinuity bookkeeping (stream state the estimator does not
        // know): step on a jump beyond the threshold or on a forced datum
        // change.  A first sighting records the bias and leaves the counter
        // at 0; the consumer's noteSsrDiscontinuity reacts only to changes,
        // so a steady counter never triggers a reset.
        int& ctr = disc_counter_[key];   // value-inits to 0 on first sight
        const auto last_it       = last_phase_bias_.find(key);
        const bool have_baseline = (last_it != last_phase_bias_.end());
        const bool fresh         = have_baseline && !staleKey_(phase_last_seen_s_, key, epoch_s);
        const bool forced        = (!s.sat.empty() && datumForcedBias_(cst, s.sat))
                                   // per-sat retro-bump on the phase channel (B1)
                                   || satForced_(s.sat, kDiscChanPhaseBias);
        // A forced datum change (clock-pivot handover or global
        // re-declaration) steps the counter even on a beyond-horizon return,
        // because a consumer with an unbroken carrier arc across the gap still
        // needs the reset (RTA-11).  The jump test is suppressed on a stale
        // baseline: a comparison against an hours-old value would produce a
        // spurious bump when the satellite reappears.
        bool value_jump = false;
        if (fresh) {
            // The satellite's declared level step (the C-record lvl= token) is
            // removed first: the clock record moved by the same amount, so the
            // phase side did not step.  It is 0 on an unarmed wire,
            // so the difference is then bit-identical to the earlier one.
            const double raw_d = (npb.bias_m - last_it->second) - s.level_step_m;
            const double bar   = discThresholdM(s.sat, signal);
            const bool   raw_over = std::abs(raw_d) > bar;
            if (s.level_step_m != 0.0 && !raw_over
                && std::abs(npb.bias_m - last_it->second) > bar)
                ++clv_jump_excluded_;
            value_jump = raw_over;
            // Under the phase-visible step test a tested key is declared on what a
            // user of between-satellite differences sees, in place of the phase
            // bias alone; the legacy verdict is kept for the counters only.  A key
            // the test did not take (no clock) keeps the legacy verdict above.
            if (disc_pv_min_sats_ > 0) {
                const auto pv = pv_verdict.find(key);
                if (pv != pv_verdict.end() && pv->second.tested) {
                    if (raw_over) ++pv_edges_.legacy_would_step;
                    if (pv->second.step && !raw_over) ++pv_edges_.stepped_not_legacy;
                    value_jump = pv->second.step;
                }
            }
            // Under the step-class declaration a classified key is declared by its
            // class alone (a whole or fraction step of its band).
            if (!sc_verdict.empty()) {
                const auto sc = sc_verdict.find(key);
                if (sc != sc_verdict.end()) {
                    if (value_jump && !sc->second) ++sc_value_only_;
                    if (sc->second && !value_jump) ++sc_class_only_;
                    value_jump = sc->second;
                    if (sc->second && !forced) ++sc_keys_stepped_;
                }
            }
        }
        // The step declaration's release increment: the chain freed this key's level (a mark
        // consumed by the first emission that carries the key).
        const bool released = !sc_release_pending_.empty() && sc_release_pending_.erase(key) != 0;
        if (released) {
            if (!have_baseline) ++sc_release_no_baseline_;
            else {
                ++sc_release_landed_;
                if (!forced && !value_jump) ++sc_release_only_;
            }
        }
        // The unsettled steps: a key of a held family whose two signals are not both flagged, or that
        // settles at this emission.
        const auto us = us_step.find(key);
        const bool unsettled = us != us_step.end();
        if (unsettled && have_baseline) {
            auto& n = us_counts_[*us->second.first];
            ++(us->second.second ? n.second : n.first);
        }
        if (have_baseline && (forced || value_jump || released || unsettled)) {
            ++ctr;
            if (cg_on) cg_stepped.insert(key);   // a step of any rule ends the guard's run
        }
        last_phase_bias_[key] = npb.bias_m;
        if (staleness_horizon_s_ > 0.0) phase_last_seen_s_[key] = epoch_s;
        // The phase-visible baseline: the key's clock less phase bias at this
        // emission, dropped when the satellite has no clock (the next emission
        // then takes the legacy test).
        if (disc_pv_min_sats_ > 0) {
            if (s.has_clock) last_pv_[key] = PvBaseline{ s.clock_c0_m - npb.bias_m, epoch_s };
            else             last_pv_.erase(key);
        }

        SsrPhaseBiasEntry entry;
        entry.bias_m                = npb.bias_m;
        entry.signal_integer        = npb.signal_integer;
        if (continuityGuardLowered_(key)) {   // the continuity guard holds this key's flag lowered
            if (entry.signal_integer) {
                ++cg_lowered_keys_;
                cg_lowered_last_.insert(key);
            }
            entry.signal_integer = false;
        }
        entry.wide_lane_integer     = npb.wide_lane_integer;
        entry.discontinuity_counter = ctr;
        entry.sigma_m               = npb.sigma_m;   // 0 unless emit_phase_bias_sigma populated it (gauge-exact); the P record carries it as sigma= (B1b)
        entry.combined_sigma_m      = npb.sigc_m;     // combined phase-correction σ (clock + phase bias); 0 unless emit_combined_sigma populated it (M4)
        // Hold generation, passed through from the emitted epoch.
        // 0 unless networkPbHold held this key; with the knob off every entry
        // reads 0 and the consumer takes its earlier path (byte-identical).
        // The hold runs before this function, so the value-jump test above
        // has screened the held value, which is what the consumer receives:
        // the declaration and the payload agree.
        entry.hold_generation       = npb.hold_generation;
        rec.bias_per_signal[signal] = entry;
    }
    if (cg_on) continuityGuardRun_(s, rec, cg_level, cg_stepped);
    // A phase-family member repeats its identity's counter and flag (setPhaseFamilyMembers), after every rule
    // above has stepped or lowered the identity at this emission.
    if (!pf_member_of_.empty() && !s.sat.empty())
        for (auto& [signal, entry] : rec.bias_per_signal) {
            const auto m = pf_member_of_.find({s.sat[0], signal});
            if (m == pf_member_of_.end()) continue;
            const auto id = rec.bias_per_signal.find(m->second);
            if (id == rec.bias_per_signal.end()) continue;
            entry.discontinuity_counter = id->second.discontinuity_counter;
            entry.signal_integer        = id->second.signal_integer;
            const std::string mkey = s.sat + "|" + signal;
            disc_counter_[mkey] = id->second.discontinuity_counter;
            if (cg_lowered_last_.count(s.sat + "|" + m->second) != 0) cg_lowered_last_.insert(mkey);
            else                                                     cg_lowered_last_.erase(mkey);
        }
    // A file reader takes the file's counters after every rule above, the guard and the member copy included
    // (see takeFiledCounter_).  The class of a disagreement is read from the record's flag and the key's flag
    // at its previous emission.
    if (filed)
        for (auto& [signal, entry] : rec.bias_per_signal) {
            const std::string key = s.sat + "|" + signal;
            const auto f = filed->phase.find(key);
            if (f == filed->phase.end()) continue;
            int& own = disc_counter_[key];
            const auto prev = filed_prev_flag_.find(key);
            const bool rose = entry.signal_integer && prev != filed_prev_flag_.end() && !prev->second;
            const FiledDisagreementClass cls =
                f->second < own        ? FiledDisagreementClass::PhaseReplayAhead
                : !entry.signal_integer ? FiledDisagreementClass::PhaseFlagDown
                : rose                  ? FiledDisagreementClass::PhaseFlagRise
                                        : FiledDisagreementClass::PhaseFlagUp;
            takeFiledCounter_(cls, key, f->second, own);
            entry.discontinuity_counter = own;
            filed_prev_flag_[key]       = entry.signal_integer;
        }
    store.pushPhaseBias(rec, header);
}

// Forced-bump consumption (RT0-5 seam; as in P0-1, the emitter's stream state
// describes the last emitted product).  A constellation's forced datum bump is
// consumed only if at least one of its satellites was in this epoch's emission.
// A constellation with no satellites here (removed by the runaway quarantine,
// or all set below the horizon) keeps the flag pending, so the bump lands at
// the first emit where it reappears.  Consuming it now would lose the
// discontinuity signal: none of the constellation's (sat,signal) keys were
// processed above, so no counter stepped, and on its return the consumer would
// combine new-datum values with old-datum ambiguity state without notice.
//
// This is replay-deterministic: the pending state is a function of the emitted
// epoch sequence and the markDatumChange calls, and the product file reproduces
// both.  The E-line datum_consts are recorded on the trigger epoch (even for a
// constellation pruned from that epoch) and the replayed epochs are the same
// pruned epochs, so a fresh replay emitter defers and lands the bump on the same
// epochs.  When every flagged constellation is present, everything clears here.
void NetworkProductEmitter::consumeForcedBumps_(const NetworkSolutionEpoch& sol) {
    std::set<char> present_consts;
    for (const auto& s : sol.sats)
        if (!s.sat.empty()) present_consts.insert(letterOfSat(s.sat));
    if (force_all_bump_) {
        // The global (empty-set) bump forces every constellation.  A tracked
        // constellation (one with previously emitted keys, for which a consumer may
        // hold old-datum state) that is absent from this epoch would lose the bump,
        // so it moves to the scoped pending set and lands at its next emit.
        // "Tracked" is derived from the emitter's own emitted-key state, which is a
        // function of the emitted sequence and therefore replay-safe.
        auto pendIfAbsent = [&](char cst) {
            if (present_consts.count(cst) == 0) forced_bump_consts_.insert(cst);
        };
        // The phase and code keys are "sat|signal", so their satellite leads the key.
        for (const auto& kv : last_phase_bias_)
            if (!kv.first.empty()) pendIfAbsent(letterOfSat(kv.first));
        for (const auto& kv : last_code_bias_)
            if (!kv.first.empty()) pendIfAbsent(letterOfSat(kv.first));
        for (const auto& sat : seen_clock_sats_)
            if (!sat.empty()) pendIfAbsent(letterOfSat(sat));
        force_all_bump_ = false;
    }
    for (auto it = forced_bump_consts_.begin(); it != forced_bump_consts_.end();) {
        if (present_consts.count(*it)) it = forced_bump_consts_.erase(it);   // landed above
        else ++it;                                                           // pending
    }
    // The B1 retro-bump is consumed by this emit.  The driver marks only satellites
    // present in the post-quarantine epoch; an absent flagged satellite stays
    // pending on the driver side (ura_retro_sats) and is neither marked nor
    // serialized in this epoch's R record.  Every mark therefore lands, and replay
    // re-marks the same satellites.
    forced_bump_sats_.clear();
    forced_bump_chan_.clear();   // the mask map is kept in step with the set
}

void NetworkProductEmitter::emitToStore(const NetworkSolutionEpoch& sol,
                                        SsrCorrectionStore& store,
                                        const FiledDiscCounters* filed) {
    // The disagreements of the file's counters with this emitter's own rules, for this emission only.
    filed_disagreements_.clear();

    // A broadcast record change moved a satellite's emitted clock while the level a user reads (the stamped
    // record's clock plus the correction) did not move: every stored clock baseline of the satellite is
    // re-based by the step first, so the continuity tests below compare that level across the switch and
    // declare only what remains.  On the precise a priori no record is stamped, and nothing here runs but for the
    // measured clock steps the producer follows (network/solve/ClockStepMove.hpp).
    for (const auto& s : sol.sats)
        if (!s.sat.empty() && s.has_clock && s.record_step_m != 0.0) rebaseRecordStep_(s.sat, s.record_step_m);

    // Publish the solution-generation id on the store's epoch surface so an
    // in-process consumer can detect a producer restart: a change of a present id is
    // a global datum break (RTA-3).  When the producer does not stamp one (0), the
    // store field stays absent and the consumer never reacts (byte-identical).
    if (sol.generation_id != 0) store.setGenerationId(sol.generation_id);

    // The declared code-level steps (the C and B records' lvl= tokens),
    // accumulated per satellite for a consumer that answers them.  Absent on an unarmed
    // wire, so the store is untouched.
    for (const auto& s : sol.sats)
        if (!s.sat.empty() && (s.level_step_m != 0.0 || !s.cb_level_step_m.empty()))
            store.addDeclaredLevelSteps(s.sat, s.level_step_m, s.cb_level_step_m);

    Emission e{ sol, store, filed, sol.epoch_time.week * 604800.0 + sol.epoch_time.tow };

    // The pre-passes: what each needs of the whole epoch before any satellite's record is written.
    findCodeSetChanges_(e);
    findClockSetChanges_(e);
    // Per-emit scratch for the mark-scope census.  Both stay empty or zero
    // under the legacy satellite scope, so that path allocates nothing.
    mark_scope_events_.clear();
    mark_channel_tally_ = MarkChannelTally{};

    checkDatumScopePurity_(e);
    testPhaseVisibleSteps_(e);
    testStepClasses_(e);
    formGuardLevels_(e);
    markUnsettledSteps_(e);

    for (const auto& s : sol.sats) {
        SsrHeader header;
        header.epoch_time  = sol.epoch_time;
        header.iod_ssr     = sol.iod_ssr;
        header.provider_id = sol.provider_id;
        header.solution_id = sol.solution_id;
        header.system      = systemOfSat(s.sat);

        emitClock_(e, s, header);
        emitCodeBias_(e, s, header);
        emitPhaseBias_(e, s, header);
    }
    // The continuity guard's hold counts emissions; the levels of this emission are the next one's baselines.
    if (continuityGuardOn_()) {
        for (auto it = cg_hold_left_.begin(); it != cg_hold_left_.end();)
            it = (--it->second > 0) ? std::next(it) : cg_hold_left_.erase(it);
        cg_prev_e_ = std::move(e.cg_e_now);   // replaced, not merged: a datum step compares consecutive emissions only
    }

    // Replace (never merge) the previous-epoch code-bias trackers with this epoch's:
    // a channel or satellite that disappears and returns is then a first sighting
    // both live and in a fresh replay process, so the counters reproduce
    // deterministically.
    prev_code_satset_ = std::move(e.cur_code_satset);
    prev_band_tuple_  = std::move(e.cur_band_tuple);
    if (clock_disc_on_set_change_) prev_clock_satset_ = std::move(e.cur_clock_satset);

    consumeForcedBumps_(sol);

    // The phase-visible test's notion of "consecutive": this emission is the previous
    // one for the next, and its voters and below-minimum groups are the edges' baseline.
    if (disc_pv_min_sats_ > 0) {
        have_prev_emit_    = true;
        prev_emit_epoch_s_ = e.epoch_s;
        pv_prev_voters_    = std::move(e.pv_voters);
        pv_prev_below_min_ = std::move(e.pv_below_min);
    }
}

} // namespace GnssProcessor
