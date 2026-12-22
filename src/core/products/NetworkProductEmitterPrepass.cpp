/**
 * @file NetworkProductEmitterPrepass.cpp
 * @brief The network product emitter's pre-passes: what one emission reads of the whole epoch before it writes a
 *        satellite's record (emitToStore calls them in order).
 */

#include "products/NetworkProductEmitter.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "common/GnssTypes.hpp"
#include "common/SignalBand.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// --- Code-bias discontinuity pre-pass (H1) ----------------------------
// Build this epoch's per-(constellation, signal) satellite set and each
// satellite's distinct-band tuple from the emitted solution alone, so replay
// reproduces the datum re-reference detection with nothing extra serialized.
// The emitted code_bias_m keys are the producer's registered (sat, signal)
// shared columns, the same set that the per-(const, signal) sum-to-zero and the
// per-sat IF pin are built over, so a change of set or band tuple here is a
// datum re-reference.  The constellation key is the RINEX letter of the
// satellite's constellation (letterOfSat(sat)), the key of the
// producer's sum-to-zero rows.
void NetworkProductEmitter::findCodeSetChanges_(Emission& e) {
    const NetworkSolutionEpoch& sol = e.sol;
    auto& cur_code_satset  = e.cur_code_satset;    // written
    auto& cur_band_tuple   = e.cur_band_tuple;     // written
    auto& changed_channels = e.changed_channels;   // written
    for (const auto& s : sol.sats) {
        if (s.code_bias_m.empty() || s.sat.empty()) continue;
        const System sys = systemOfSat(s.sat);
        const char cst = rinexLetter(sys);
        std::set<char> bands;
        for (const auto& [signal, bias] : s.code_bias_m) {
            (void)bias;
            cur_code_satset[std::string(1, cst) + "|" + signal].insert(s.sat);
            if (const auto sig = SignalId::fromObsCode(sys, signal))
                bands.insert(sig->digit);  // RINEX band digit
        }
        cur_band_tuple[s.sat].assign(bands.begin(), bands.end());  // std::set<char> is sorted-unique
    }
    // Channels whose satellite set changed since the previous emit.  First-sighting
    // channels (absent from prev) are excluded: there is no step yet.
    for (const auto& [chan, sats] : cur_code_satset) {
        const auto it = prev_code_satset_.find(chan);
        if (it != prev_code_satset_.end() && it->second != sats)
            changed_channels.insert(chan);
    }
    // Under network.code_disc_skip_set_change (time-linked code datum only) the set change is
    // counted here and left out of the code-counter rule (emitCodeBias_).
    if (code_disc_skip_set_change_)
        code_set_changes_seen_ += static_cast<long long>(changed_channels.size());
}

// --- Clock set-change pre-pass (sum-to-zero datum signalling) ---------
// Under Σδtˢ=0 the clock gauge is re-imposed on each epoch's satellite set,
// so a membership change redistributes the departing/arriving common-mode
// onto every survivor.  That is a datum re-reference the pivot channel does not
// signal, since there is no pivot.  Derived from the emitted epoch like the code
// set trigger, so replay reproduces the counters with no new serialization.
// First-sighting constellations (absent from prev) are excluded: no consumer
// holds their old datum yet.  State is tracked only when the toggle is armed,
// so the OFF path is byte-identical, including the serialized emitter section.
void NetworkProductEmitter::findClockSetChanges_(Emission& e) {
    if (!clock_disc_on_set_change_) return;
    const NetworkSolutionEpoch& sol = e.sol;
    auto& clock_set_changed = e.clock_set_changed;   // written
    auto& cur_clock_satset  = e.cur_clock_satset;    // written
    for (const auto& s : sol.sats)
        if (s.has_clock && !s.sat.empty())
            cur_clock_satset[letterOfSat(s.sat)].insert(s.sat);
    for (const auto& [cst, sats] : cur_clock_satset) {
        const auto it = prev_clock_satset_.find(cst);
        if (it != prev_clock_satset_.end() && it->second != sats)
            clock_set_changed.insert(cst);
    }
}

// --- Clock scope of a datum change: the purity check (network.datum_change_mark_scope) ---
// Card DHH section 3.  A scoped datum change of a constellation steps only its clock
// counters, except for a satellite whose drift-corrected clock step departs from the
// constellation median by more than kDatumScopeCommonBoundM, or that has no two
// consecutive earlier records, or whose constellation has fewer than
// kDatumScopeMinSats satellites with a history: those keep every channel.  Off,
// nothing runs.
void NetworkProductEmitter::checkDatumScopePurity_(const Emission& e) {
    dms_scoped_consts_.clear();
    dms_refused_sats_.clear();
    datum_scope_events_.clear();
    if (!(datum_mark_clock_scope_ && emit_clock_disc_ && !force_all_bump_)) return;
    const NetworkSolutionEpoch& sol = e.sol;
    const double epoch_s = e.epoch_s;
    std::map<char, std::vector<std::pair<std::string, double>>> steps;   // cst -> (sat, d2)
    std::map<char, std::vector<std::string>>                    nohist;  // cst -> sats
    for (const auto& s : sol.sats) {
        if (s.sat.empty() || !s.has_clock) continue;
        const char cst = letterOfSat(s.sat);
        if (forced_bump_consts_.count(cst) == 0) continue;
        const auto h = dms_clock_hist_.find(s.sat);
        const auto n = dms_clock_hist_n_.find(s.sat);
        const bool two = h != dms_clock_hist_.end() && n != dms_clock_hist_n_.end() && n->second >= 2;
        const double dt1 = two ? epoch_s - h->second[0].first : 0.0;
        const double dt2 = two ? h->second[0].first - h->second[1].first : 0.0;
        if (two && dt1 > 0.0 && std::abs(dt1 - dt2) < 1e-3) {
            const double d2 = (s.clock_c0_m - h->second[0].second)
                            - (h->second[0].second - h->second[1].second);
            steps[cst].emplace_back(s.sat, d2);
        } else {
            nohist[cst].push_back(s.sat);
        }
    }
    std::set<char> csts;
    for (const auto& kv : steps)  csts.insert(kv.first);
    for (const auto& kv : nohist) csts.insert(kv.first);
    for (char cst : csts) {
        dms_scoped_consts_.insert(cst);
        const auto& st = steps[cst];
        const bool few = static_cast<int>(st.size()) < kDatumScopeMinSats;
        double med = 0.0;
        if (!st.empty()) {
            std::vector<double> v;
            v.reserve(st.size());
            for (const auto& kv : st) v.push_back(kv.second);
            std::sort(v.begin(), v.end());
            med = (v.size() % 2) ? v[v.size() / 2] : 0.5 * (v[v.size() / 2 - 1] + v[v.size() / 2]);
        }
        for (const auto& [sat, d2] : st) {
            DatumScopeEvent ev;
            ev.constellation = cst;
            ev.sat           = sat;
            ev.residual_m    = std::abs(d2 - med);
            ev.clock_only    = !few && ev.residual_m <= kDatumScopeCommonBoundM;
            ev.why = few ? DatumScopeRefusal::FewSatellites : DatumScopeRefusal::OverBound;
            if (!ev.clock_only) dms_refused_sats_.insert(sat);
            datum_scope_events_.push_back(ev);
        }
        for (const auto& sat : nohist[cst]) {
            DatumScopeEvent ev;
            ev.constellation = cst;
            ev.sat           = sat;
            ev.why           = DatumScopeRefusal::NoHistory;
            dms_refused_sats_.insert(sat);
            datum_scope_events_.push_back(ev);
        }
    }
}

// --- Phase-visible step test pre-pass (network.disc_phase_visible) -----------
// The test needs every satellite of a (constellation, signal) before it can decide
// any of them (the median), so it runs over the whole epoch here, ahead of the
// per-satellite loop that stamps the counters, and the loop looks each key's
// verdict up.  Each key's change of its clock less phase bias is read against its
// baseline: its last emission with a clock (products/PhaseVisibleStepTest.hpp).
// Not tested, with the edge counted: a key without a clock now or at its previous
// emission (the legacy test in emitPhaseBias_ applies to it), a first record (seeded), a
// return past the staleness horizon (re-seeded, as the legacy test does) and a key
// under a forced mark (declared by the mark).  Off (0), nothing here runs and the
// legacy test is unchanged.
void NetworkProductEmitter::testPhaseVisibleSteps_(Emission& e) {
    if (disc_pv_min_sats_ <= 0) return;
    const NetworkSolutionEpoch& sol = e.sol;
    auto& pv_verdict   = e.pv_verdict;     // written
    auto& pv_voters    = e.pv_voters;      // written
    auto& pv_below_min = e.pv_below_min;   // written
    std::vector<PhaseVisibleKey> pv_keys;
    std::vector<std::string>     pv_names;
    for (const auto& s : sol.sats) {
        if (s.sat.empty() || s.phase_bias.empty()) continue;
        const char cst = letterOfSat(s.sat);
        // The read-only twin of constForced_/satForced_ on the phase channel (no tally,
        // no census): a key under a forced mark is declared by it and does not vote.
        const bool forced = (pendingMarkChannels(s.sat) & kDiscChanPhaseBias) != 0u;
        for (const auto& [signal, npb] : s.phase_bias) {
            const std::string key = s.sat + "|" + signal;
            if (!s.has_clock) { ++pv_edges_.no_clock; continue; }
            PhaseVisibleKey k;
            k.sat           = s.sat;
            k.signal        = signal;
            k.constellation = cst;
            k.bar_m         = discThresholdM(s.sat, signal);
            const auto base = last_pv_.find(key);
            if (base == last_pv_.end()) {
                // No baseline: a first record, or the previous emission had no clock.
                if (last_phase_bias_.count(key) != 0) ++pv_edges_.no_clock;
                else                                  ++pv_edges_.first_records;
            } else if (staleKey_(phase_last_seen_s_, key, e.epoch_s)) {
                ++pv_edges_.returns_stale;
            } else if (forced) {
                ++pv_edges_.forced;
            } else {
                k.tested   = true;
                k.change_m = (s.clock_c0_m - npb.bias_m) - base->second.cmp_m;
                k.votes    = have_prev_emit_ && base->second.epoch_s == prev_emit_epoch_s_;
                if (!k.votes) ++pv_edges_.returns_fresh;
            }
            pv_keys.push_back(k);
            pv_names.push_back(key);
        }
    }
    const std::vector<PhaseVisibleVerdict> verdicts =
        decidePhaseVisibleSteps(pv_keys, disc_pv_min_sats_, &pv_counters_);
    for (std::size_t i = 0; i < pv_keys.size(); ++i) {
        pv_verdict[pv_names[i]] = verdicts[i];
        if (pv_keys[i].votes) pv_voters.insert(pv_names[i]);
        if (verdicts[i].tested && !verdicts[i].median_basis)
            pv_below_min.insert(std::string(1, pv_keys[i].constellation) + "|" + pv_keys[i].signal);
    }
    for (const auto& k : pv_voters)
        if (pv_prev_voters_.count(k) == 0) ++pv_edges_.vote_entries;
    for (const auto& k : pv_prev_voters_)
        if (pv_voters.count(k) == 0) ++pv_edges_.vote_exits;
    for (const auto& g : pv_below_min)
        if (pv_prev_below_min_.count(g) == 0) ++pv_edges_.below_min_entries;
    for (const auto& g : pv_prev_below_min_)
        if (pv_below_min.count(g) == 0) ++pv_edges_.below_min_exits;
}

// --- Step-class test pre-pass (network.disc_step_class_pairs) -------------------------
// Each family's satellites are classified on the levels E_1, E_2 of
// products/PhaseStepClassTest.hpp against their previous emission, which must be the
// stream's previous emission and at most 45 s earlier.  A classified key is declared when
// its band stepped by a whole or fraction step and is not declared otherwise (the value
// test does not apply to it); an unclassified key keeps the value test.  Off (no family),
// nothing here runs.
void NetworkProductEmitter::testStepClasses_(Emission& e) {
    if (sc_families_.empty()) return;
    const NetworkSolutionEpoch& sol = e.sol;
    const double epoch_s = e.epoch_s;
    auto& sc_verdict = e.sc_verdict;   // written
    const bool consecutive = sc_have_prev_ && epoch_s - sc_prev_epoch_s_ <= 45.0;
    std::map<std::string, StepClassBaseline> next_base;
    for (std::size_t fi = 0; fi < sc_families_.size(); ++fi) {
        const StepClassFamily& fam = sc_families_[fi];
        std::vector<StepClassSat> in;
        for (const auto& s : sol.sats) {
            if (s.sat.empty() || !s.has_clock || letterOfSat(s.sat) != fam.constellation) continue;
            const auto p1 = s.phase_bias.find(fam.p1);
            const auto p2 = s.phase_bias.find(fam.p2);
            const auto b1 = s.code_bias_m.find(fam.c1);
            const auto b2 = s.code_bias_m.find(fam.c2);
            if (p1 == s.phase_bias.end() || p2 == s.phase_bias.end() || b1 == s.code_bias_m.end()
                || b2 == s.code_bias_m.end())
                continue;
            double e1 = 0.0, e2 = 0.0;
            stepClassLevels(s.clock_c0_m, p1->second.bias_m, p2->second.bias_m, b1->second, b2->second,
                            fam.f1_hz, fam.f2_hz, e1, e2);
            const std::string bkey = std::to_string(fi) + "|" + s.sat;
            StepClassSat x;
            x.sat = s.sat;
            const auto base = last_sc_.find(bkey);
            if (consecutive && base != last_sc_.end() && base->second.epoch_s == sc_prev_epoch_s_) {
                x.tested = true;
                x.d1_cyc = e1 - base->second.e1;
                x.d2_cyc = e2 - base->second.e2;
            }
            in.push_back(x);
            next_base[bkey] = StepClassBaseline{ e1, e2, epoch_s };
        }
        const std::vector<StepClassVerdict> verdicts =
            classifyStepClasses(in, fam.f1_hz, fam.f2_hz, sc_tol_cyc_, kStepClassMinSats, &sc_counters_);
        for (std::size_t i = 0; i < in.size(); ++i) {
            if (verdicts[i].cls == StepClass::Untested) continue;
            bool& d1 = sc_verdict[in[i].sat + "|" + fam.p1];
            bool& d2 = sc_verdict[in[i].sat + "|" + fam.p2];
            d1 = d1 || verdicts[i].step1;
            d2 = d2 || verdicts[i].step2;
        }
    }
    last_sc_         = std::move(next_base);
    sc_have_prev_    = true;
    sc_prev_epoch_s_ = epoch_s;
}

// --- The continuity guard (network.ring_fix.continuity_guard_cyc), its pre-pass -------------------------------
// A key the guard lowered at an earlier emission is lowered at this one while its hold lasts; the unsettled steps
// below then see it as not flagged.  The pre-pass forms each family satellite's level (narrow-lane cycles, less
// the family's running datum) for the run test after the phase records.  Off (threshold 0), nothing here runs.
void NetworkProductEmitter::formGuardLevels_(Emission& e) {
    cg_lowered_last_.clear();
    if (!continuityGuardOn_()) return;
    const NetworkSolutionEpoch& sol = e.sol;
    auto& cg_level = e.cg_level;   // written
    auto& cg_e_now = e.cg_e_now;   // written
    constexpr double kC = Constants::SPEED_OF_LIGHT;
    for (const UnsettledFamily& f : us_families_) {
        const std::string c1 = "C" + f.p1.substr(1), c2 = "C" + f.p2.substr(1);
        double l1 = 0.0, l2 = 0.0;
        std::map<std::string, std::pair<double, double>> e_now;
        for (const auto& s : sol.sats) {
            if (s.sat.empty() || letterOfSat(s.sat) != f.constellation || !s.has_clock) continue;
            const auto a  = s.phase_bias.find(f.p1);
            const auto b  = s.phase_bias.find(f.p2);
            const auto ca = s.code_bias_m.find(c1);
            const auto cb = s.code_bias_m.find(c2);
            if (a == s.phase_bias.end() || b == s.phase_bias.end() || ca == s.code_bias_m.end()
                || cb == s.code_bias_m.end())
                continue;
            if (l1 <= 0.0) {
                l1 = nominalWavelengthM(classifySignalForSat(s.sat, f.p1).band);
                l2 = nominalWavelengthM(classifySignalForSat(s.sat, f.p2).band);
            }
            if (!(l1 > 0.0 && l2 > 0.0)) continue;
            const double gam = (l2 / l1) * (l2 / l1);   // (f1 / f2)^2
            const double x   = (ca->second - cb->second) / (gam - 1.0);
            e_now[s.sat] = { (s.clock_c0_m - a->second.bias_m + x) / l1,
                             (s.clock_c0_m - b->second.bias_m + gam * x) / l2 };
        }
        if (e_now.empty()) continue;
        // The family's datum: the running sum of the median epoch-to-epoch step over the satellites at both
        // emissions (4 or more), as stream_seg_drift.py forms it from the stream.
        std::vector<double> d1, d2;
        for (const auto& [sat, lv] : e_now) {
            const auto p = cg_prev_e_.find(f.name + "|" + sat);
            if (p == cg_prev_e_.end()) continue;
            d1.push_back(lv.first - p->second.first);
            d2.push_back(lv.second - p->second.second);
        }
        auto& dat = cg_datum_[f.name];
        if (d1.size() >= 4) {
            const auto median = [](std::vector<double> v) {
                const std::size_t m = v.size() / 2;
                std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(m), v.end());
                const double hi = v[m];
                if (v.size() % 2 == 1) return hi;
                return 0.5 * (hi + *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(m)));
            };
            dat.first  += median(d1);
            dat.second += median(d2);
        }
        const double f1 = kC / l1, f2 = kC / l2;
        for (const auto& [sat, lv] : e_now) {
            const std::string k = f.name + "|" + sat;
            cg_level[k] = (f1 * (lv.first - dat.first) - f2 * (lv.second - dat.second)) / (f1 - f2);
            cg_e_now[k] = lv;
        }
    }
}

// --- The unsettled steps (network.ring_fix.unsettled_steps) -----------------------------------------------
// Per family and satellite, from the flags on this emission's P records: "sat|signal" -> (the family, whether
// the step is the settling one).  Off (no family), nothing here runs.
void NetworkProductEmitter::markUnsettledSteps_(Emission& e) {
    if (us_families_.empty()) return;
    const NetworkSolutionEpoch& sol = e.sol;
    auto& us_step = e.us_step;   // written
    for (const auto& s : sol.sats) {
        if (s.sat.empty()) continue;
        for (const UnsettledFamily& f : us_families_) {
            if (letterOfSat(s.sat) != f.constellation) continue;
            const auto a = s.phase_bias.find(f.p1);
            const auto b = s.phase_bias.find(f.p2);
            if (a == s.phase_bias.end() && b == s.phase_bias.end()) continue;   // the family is not emitted
            const bool both = a != s.phase_bias.end() && b != s.phase_bias.end() && a->second.signal_integer
                              && b->second.signal_integer && !continuityGuardLowered_(s.sat + "|" + f.p1)
                              // a key the continuity guard holds lowered
                              && !continuityGuardLowered_(s.sat + "|" + f.p2);
            const std::string k = f.name + "|" + s.sat;
            const auto prev = us_prev_both_.find(k);
            // An unknown previous state (after a warm resume, which does not carry it) counts as not settled;
            // at a first sighting the key has no baseline, so a cold start is unchanged.
            const bool settling = both && (prev == us_prev_both_.end() || !prev->second);
            if (!both || settling) {
                if (a != s.phase_bias.end()) us_step[s.sat + "|" + f.p1] = { &f.name, settling };
                if (b != s.phase_bias.end()) us_step[s.sat + "|" + f.p2] = { &f.name, settling };
            }
            us_prev_both_[k] = both;
        }
        // A deciding cascade's third signal, a family of one: it steps while its record is not flagged settled,
        // and once more when the flag rises (network.ring_fix.cascade; empty: nothing here).
        for (const UnsettledThird& t : us_thirds_) {
            if (letterOfSat(s.sat) != t.constellation) continue;
            const auto a = s.phase_bias.find(t.signal);
            if (a == s.phase_bias.end()) continue;   // not emitted
            const bool flagged = a->second.signal_integer && !continuityGuardLowered_(s.sat + "|" + t.signal);
            const std::string k = t.name + "|" + s.sat;
            const auto prev = us_prev_both_.find(k);
            const bool settling = flagged && (prev == us_prev_both_.end() || !prev->second);
            if (!flagged || settling) us_step[s.sat + "|" + t.signal] = { &t.name, settling };
            us_prev_both_[k] = flagged;
        }
    }
    // The signals of no held family (network.ring_fix.unsettled_steps_unheld): never settled, so they step at
    // every emission, filled copies included.
    if (us_unheld_) {
        for (const auto& s : sol.sats) {
            if (s.sat.empty()) continue;
            const char c = letterOfSat(s.sat);
            for (const auto& [sig, pb] : s.phase_bias) {
                (void)pb;
                bool held = false;
                for (const UnsettledFamily& f : us_families_)
                    held = held || (f.constellation == c && (f.p1 == sig || f.p2 == sig));
                for (const UnsettledThird& t : us_thirds_)
                    held = held || (t.constellation == c && t.signal == sig);
                if (held) continue;
                auto it = us_unheld_names_.find(c);
                if (it == us_unheld_names_.end())
                    it = us_unheld_names_.emplace(c, std::string(1, c) + ":no held family").first;
                us_step[s.sat + "|" + sig] = { &it->second, false };
            }
        }
    }
}

} // namespace GnssProcessor
