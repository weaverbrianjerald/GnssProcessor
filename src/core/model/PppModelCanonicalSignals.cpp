/**
 * @file PppModelCanonicalSignals.cpp
 * @brief The one signal that stands for a band and type at this receiver, decided once for each constellation.
 *
 * decideConstellationCanonicals counts the satellites on each admitted channel at the constellation's first epoch and
 * locks the picks for the run; a receiver whose stream has no phase bias yet for the constellation chooses anew at every
 * epoch until it has one, where its satellites are left out meanwhile.  The rules it applies are here too: the pick by count or by priority
 * (decideCanonicalPicks) and which of the two a station runs (canonicalRuleForStation), the picks counted on the
 * stream's biases (applyLatchBiasCoverage_), and the comparison with the signals the network declares, which may
 * move a pick (applyDeclaredLatch_).  The picks are exported to a snapshot and restored from one; a restored
 * constellation is counted once more, only to compare.
 */

#include "model/PppModel.hpp"

#include "common/GnssIdentity.hpp"           // systemName, obsTypeOf
#include "config/GnssConfig.hpp"
#include "products/SignalDeclaration.hpp"    // the signals the network declares

#include <fmt/format.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

    std::map<std::pair<std::string, char>, PppModel::CanonicalPick>
    PppModel::decideCanonicalPicks(const std::vector<CanonicalCandidate>& candidates,
                                   CanonicalSignalRule rule,
                                   double min_coverage,
                                   bool code_follows_phase) {
        using Key = std::pair<std::string, char>;
        // Group by (band, obs-type), preserving the caller's priority order.
        std::map<Key, std::vector<const CanonicalCandidate*>> by_key;
        for (const auto& c : candidates) {
            if (c.count <= 0) continue;
            if (c.band.empty()) continue;
            if (c.obs_type != 'C' && c.obs_type != 'L') continue;
            by_key[Key{ c.band, c.obs_type }].push_back(&c);
        }
        const double cov = std::min(1.0, std::max(0.0, min_coverage));

        // The rule itself, optionally with one signal withheld.  With the winner
        // withheld it returns the runner-up (what would have been latched instead).
        auto choose = [&](const std::vector<const CanonicalCandidate*>& v,
                          const std::string& withheld) -> const CanonicalCandidate* {
            if (rule == CanonicalSignalRule::Priority) {
                int max_count = 0;
                for (const auto* c : v)
                    if (c->signal != withheld) max_count = std::max(max_count, c->count);
                for (const auto* c : v) {
                    if (c->signal == withheld) continue;
                    if (static_cast<double>(c->count) >= cov * static_cast<double>(max_count))
                        return c;
                }
                return nullptr;
            }
            // Count: strictly-greater replacement over the priority order, so the
            // earlier (higher-priority) entry keeps a tie (the historical rule).
            const CanonicalCandidate* best = nullptr;
            for (const auto* c : v) {
                if (c->signal == withheld) continue;
                if (!best || c->count > best->count) best = c;
            }
            return best;
        };

        std::map<Key, CanonicalPick> out;
        for (const auto& [key, v] : by_key) {
            const CanonicalCandidate* win = choose(v, std::string{});
            if (!win) continue;
            const CanonicalCandidate* run = choose(v, win->signal);
            out[key] = CanonicalPick{ win->signal, win->count,
                                      run ? run->signal : std::string{},
                                      run ? run->count : 0 };
        }
        if (rule != CanonicalSignalRule::Priority) return out;
        // With the follow clause off, each code row keeps the pick the priority
        // rule made from the code's own list above: the same
        // first-in-the-list-with-coverage decision the phase got, without reference
        // to the phase's attribute.  Nothing else in the rule changes, so a station
        // whose two lists agree latches identically either way.
        if (!code_follows_phase) return out;

        // The code follows the phase's tracking attribute where that code exists
        // at this station and clears the same floor.  A station that latches L1W
        // takes C1W, so the pair the semi-codeless receiver actually tracks stays
        // together; a station with no matching code keeps its own pick.
        for (auto& [key, pick] : out) {
            if (key.second != 'C') continue;
            const auto phase_it = out.find(Key{ key.first, 'L' });
            if (phase_it == out.end() || phase_it->second.signal.empty()) continue;
            const char attr = phase_it->second.signal.back();
            if (!pick.signal.empty() && pick.signal.back() == attr) continue;  // already follows
            const auto& v = by_key[key];
            int max_count = 0;
            for (const auto* c : v) max_count = std::max(max_count, c->count);
            for (const auto* c : v) {
                if (c->signal.empty() || c->signal.back() != attr) continue;
                if (static_cast<double>(c->count) < cov * static_cast<double>(max_count)) break;
                pick.runner_up       = pick.signal;
                pick.runner_up_count = pick.count;
                pick.signal          = c->signal;
                pick.count           = c->count;
                break;
            }
        }
        return out;
    }

    CanonicalSignalRule
    PppModel::canonicalRuleForStation(CanonicalSignalRule rule,
                                      const std::vector<std::string>& priority_stations,
                                      const std::string& station) {
        if (priority_stations.empty()) return rule;   // no scope: the global rule
        if (station.empty()) return CanonicalSignalRule::Count;
        const auto ieq = [](const std::string& a, const std::string& b) {
            if (a.size() != b.size()) return false;
            for (std::size_t i = 0; i < a.size(); ++i)
                if (std::toupper(static_cast<unsigned char>(a[i]))
                    != std::toupper(static_cast<unsigned char>(b[i]))) return false;
            return true;
        };
        for (const auto& s : priority_stations)
            if (ieq(s, station)) return CanonicalSignalRule::Priority;
        return CanonicalSignalRule::Count;
    }

    void PppModel::decideConstellationCanonicals(const std::vector<RinexObservation>& observations,
                                                 std::vector<std::string>* signal_notes) {
        // A line of the decision for the main log.  The network models its stations in
        // parallel, where a line would stand in the threads' order and without a time, so it
        // takes the lines and logs them after its loop.
        const auto note = [&](const std::string& line) {
            if (signal_notes) signal_notes->push_back(line);
            else log_manager_.getLogger("main_log")->info("{}", line);
        };

        // Group observations by constellation so per-constellation tallies
        // only consider that constellation's satellites.
        std::map<std::string, std::vector<const RinexObservation*>> by_cons;
        for (const auto& obs : observations) {
            const std::string sys = systemName(obs.system);
            if (sys == "Unknown") continue;
            by_cons[sys].push_back(&obs);
        }

        const auto& system_to_bands = getSystemToBands();

        for (const auto& [cons, sat_obs_list] : by_cons) {
            // A constellation whose latch was restored from a snapshot runs this
            // tally once more, diagnostically: it writes nothing and only counts the
            // restored entries this tally would have decided differently.  That
            // audit is the only record that a resume would have re-decided the
            // latch.  It is unreachable without a restore, so every other run takes
            // the original guard unchanged.  See docs/record/SPEC_event_harness.md §21.16
            // (RS-8).
            const bool already_decided = constellation_canonical_decided_.count(cons) > 0;
            const bool audit_only = already_decided
                                    && constellation_canonical_audit_pending_.count(cons) > 0;
            if (already_decided && !audit_only) continue;
            if (sat_obs_list.empty()) continue;

            auto pit = signal_priorities_.find(cons);
            if (pit == signal_priorities_.end()) continue;
            const auto& signals = pit->second;

            auto sit = system_to_bands.find(cons);
            if (sit == system_to_bands.end()) continue;

            // Tally every admitted priority-list channel of this constellation at
            // this epoch, in priority order, and pass the ordered candidates to
            // the pure rule.  Under the default
            // CanonicalSignalRule::Count that rule is the historical one: per
            // (band, obs_type) the highest observation count wins, and because
            // the list is walked once with strictly-greater replacement, the
            // earlier (higher-priority) signal keeps a tie.
            std::vector<CanonicalCandidate> candidates;
            candidates.reserve(signals.size());
            // Under network.closed_loop.code_latch_bias_coverage each candidate is
            // also counted on the satellites whose bias for it is on the stream
            // (the set the engine handed over before this call).  Never in the audit
            // pass, which compares a restored latch and decides nothing.
            const bool bias_rule = latch_bias_.armed && !audit_only;
            std::map<std::string, int> biased_count;

            for (const auto& sig : signals) {
                if (sig.size() < 3) continue;
                const ObsType sig_type = obsTypeOf(sig);
                if (sig_type != ObsType::Code && sig_type != ObsType::Phase) continue;
                const char obs_type = static_cast<char>(sig_type);  // 'C' or 'L', the candidate's key
                // Network coverage gate: a sparsely tracked code is not a
                // canonical candidate, so the per-band pick falls through to the
                // best admitted channel (e.g. L1C when L1W is excluded network-wide).
                if (!signalAdmitted(cons, sig)) continue;

                // Resolve which band this signal belongs to via the
                // RINEX-prefix → band-name table.
                std::string band_name;
                for (const auto& [pattern, name] : sit->second) {
                    if (sig.find(pattern) == 0) { band_name = name; break; }
                }
                if (band_name.empty()) continue;

                int count = 0;
                for (const auto* obs : sat_obs_list)
                    if (obs->measurements.count(sig)) ++count;
                if (count == 0) continue;

                if (bias_rule) {
                    int n_biased = 0;
                    for (const auto* obs : sat_obs_list)
                        if (obs->measurements.count(sig)
                            && latch_bias_pairs_.count({ obs->satellite, sig })) ++n_biased;
                    biased_count[sig] = n_biased;
                }

                candidates.push_back(CanonicalCandidate{ sig, band_name, obs_type, count });
            }

            // The rule is scoped per station.  With no station list
            // configured this is config_.canonicalSignalRule() unchanged, so the
            // output is byte-identical to the unscoped rule; with a list, the listed
            // stations decide under 'priority' and the rest under 'count'.
            const auto station_rule =
                canonicalRuleForStation(config_.canonicalSignalRule(),
                                        config_.canonicalSignalPriorityStations(),
                                        canonical_trace_label_);
            // The follow clause is the code half of the priority rule, so it is
            // passed in the same call; true is the CSL-1 behaviour.
            auto picks = decideCanonicalPicks(candidates, station_rule,
                                              config_.canonicalSignalMinCoverage(),
                                              config_.canonicalSignalCodeFollowsPhase());
            // The bias-coverage rule decides again from the re-counted candidates.  A
            // cell it leaves on the count rule's signal keeps the count rule's pick
            // whole (counts and runner-up), so its trace lines are unchanged; a moved
            // cell states the plain count of its new signal and names the count rule's
            // signal as its runner-up.
            std::string bias_note;
            // What the stream corrects of this constellation's phases, whether the receiver has them or not; read
            // only where a satellite without a phase bias is left out.
            std::map<std::string, std::set<std::string>> stream_phases;   // band name -> signals
            const bool phase_rule = bias_rule && latch_stream_phases_.has_value();
            if (phase_rule)
                for (const auto& [c, sig] : *latch_stream_phases_) {
                    if (c != cons) continue;
                    for (const auto& [pattern, name] : sit->second)
                        if (sig.find(pattern) == 0) { stream_phases[name].insert(sig); break; }
                }
            // Without any, every satellite with a phase is left out at this epoch, so the choice is made for the
            // epoch and not locked.  The counters below then speak of the epoch that locks it, and of no other.
            const bool open = phase_rule && stream_phases.empty()
                              && std::any_of(candidates.begin(), candidates.end(),
                                             [](const CanonicalCandidate& c) { return c.obs_type == 'L'; });
            const LatchBiasCoverageCounters bias_before     = latch_bias_;
            const auto                      declared_before = declared_latch_;
            if (bias_rule)
                bias_note = applyLatchBiasCoverage_(sat_obs_list, candidates, biased_count, station_rule,
                                                    phaseBandsBeyondReach(candidates, stream_phases), picks);
            struct Candidate {
                std::string signal;
                int count{ 0 };
            };
            std::map<std::pair<std::string, char>, Candidate> best;
            for (const auto& [key, pick] : picks)
                best[key] = Candidate{ pick.signal, pick.count };

            // Compare the picks with the producer's declared roster.
            // The comparison runs whenever a declaration reached
            // this model, except in the audit pass; the latch moves only under
            // network.closed_loop.roster_latch, so with the knob off the comparison
            // only counts and the output is byte-identical.  It runs before the
            // summary below so every trace line states the latch this station will
            // use, not the one its own rule would have chosen.  Unreachable without
            // a declaration.
            std::string declared_note;
            if (declared_roster_.present && !audit_only) {
                std::map<std::pair<std::string, char>, std::string> chosen;
                for (const auto& [key, cand] : best) chosen[key] = cand.signal;
                applyDeclaredLatch_(cons, sit->second, candidates, chosen);
                for (auto& [key, cand] : best) {
                    const auto dit = chosen.find(key);
                    if (dit == chosen.end() || dit->second == cand.signal) continue;
                    if (!declared_note.empty()) declared_note += ", ";
                    declared_note += key.first + std::string(1, key.second) + ": "
                                   + cand.signal + " -> " + dit->second;
                    cand.signal = dit->second;
                    cand.count  = 0;
                    for (const auto& c : candidates)
                        if (c.signal == cand.signal && c.obs_type == key.second)
                            cand.count = c.count;
                }
            }

            // Build a stable trace string for the decision log.
            std::string summary;
            for (const auto& [key, cand] : best) {
                if (!summary.empty()) summary += ", ";
                summary += cand.signal + "(" + key.first + ":"
                         + std::to_string(cand.count) + ")";
            }

            if (audit_only) {
                // Audit pass (RS-8): compare, count and log, and leave the latch
                // unchanged.  A disagreement is the case the restore prevents: the
                // kept signal is the snapshot writer's, and the tallied one is what
                // this run would have latched from the resume epoch's satellite counts.
                std::string disagreements;
                long long n_seen = 0, n_diff = 0;
                const auto cit = constellation_canonical_.find(cons);
                const std::map<std::pair<std::string, char>, std::string> kNoLatch;
                const auto& locked =
                    (cit != constellation_canonical_.end()) ? cit->second : kNoLatch;
                for (const auto& [key, cand] : best) {
                    const auto lit = locked.find(key);
                    if (lit == locked.end()) continue;   // nothing restored for this band
                    ++n_seen;
                    if (lit->second == cand.signal) continue;
                    ++n_diff;
                    if (!disagreements.empty()) disagreements += ", ";
                    disagreements += key.first + std::string(1, key.second) + " keeps "
                                   + lit->second + " vs " + cand.signal + "("
                                   + std::to_string(cand.count) + ") here";
                }
                canon_audit_entries_  += n_seen;
                canon_audit_disagree_ += n_diff;
                constellation_canonical_audit_pending_.erase(cons);
                note(fmt::format(
                    "Canonical signals audited for {} station '{}' ({} sats this "
                    "epoch): {} of {} restored entr{} would have been decided "
                    "DIFFERENTLY here{}{} | this epoch's tally: {}",
                    cons, canonical_trace_label_.empty() ? "-" : canonical_trace_label_,
                    sat_obs_list.size(), n_diff, n_seen, n_seen == 1 ? "y" : "ies",
                    n_diff > 0 ? " — " : "", disagreements, summary));
                continue;
            }

            auto& locked_now = constellation_canonical_[cons];
            locked_now.clear();   // what an epoch with an open choice left
            for (const auto& [key, cand] : best) locked_now[key] = cand.signal;
            if (open) {
                latch_bias_     = bias_before;
                declared_latch_ = declared_before;
                ++latch_bias_.open_epochs;
                if (++latch_open_[cons] == 1)
                    note(fmt::format(
                        "Canonical signals OPEN for {} station '{}' ({} sats this epoch): the stream has no phase "
                        "bias for this constellation yet, so its satellites are left out and nothing is locked; "
                        "this epoch's choice: {}",
                        cons, canonical_trace_label_.empty() ? "-" : canonical_trace_label_, sat_obs_list.size(),
                        summary));
                continue;
            }
            constellation_canonical_decided_.insert(cons);
            if (const auto waited = latch_open_.find(cons); waited != latch_open_.end()) {
                ++latch_bias_.decided_late;
                note(fmt::format(
                    "Canonical signals of {} station '{}' decided after {} epoch(s) without a phase bias on the stream",
                    cons, canonical_trace_label_.empty() ? "-" : canonical_trace_label_, waited->second));
                latch_open_.erase(waited);
            }
            // Retain the candidate list so the signal roster's census can evaluate a
            // second rule over the same first-epoch counts, such as what the count
            // rule would have latched here.  A pure store, kept on
            // every network run since the roster is built on every one,
            // and on no other: the roster is the only reader.  Nothing on the
            // latch path reads it, so no branch changes.
            if (config_.isNetworkMode()) canonical_candidates_[cons] = candidates;

            log_manager_.getLogger("ppp_model")->info(
                "Canonical signals locked for {} ({} sats this epoch): {}",
                cons, sat_obs_list.size(), summary);
            // The same decision on main_log, which every run writes; the ppp_model
            // log is empty (0 bytes) in every run, so the line above is not seen.
            // Trace-class: products are byte-identical (RS-8, §21.16).
            note(fmt::format(
                "Canonical signals decided for {} station '{}' ({} sats this epoch): {}",
                cons, canonical_trace_label_.empty() ? "-" : canonical_trace_label_,
                sat_obs_list.size(), summary));
            // A latch that the declaration moved is logged on the same logger as the
            // decision, so an armed run can be read from the trace as well as from
            // the counters.  Silent when the declaration changed nothing, so an
            // inert arm adds no bytes.
            if (!declared_note.empty())
                note(fmt::format(
                    "Canonical latch FOLLOWS the producer's declared roster for {} station "
                    "'{}' (network.closed_loop.roster_latch): {}",
                    cons, canonical_trace_label_.empty() ? "-" : canonical_trace_label_,
                    declared_note));

            // One line per station and constellation naming the latch and its
            // runner-up with both counts, under either rule, so a run states which
            // tracking attribute each band carries and by what margin the
            // alternative lost.  Trace-class: nothing downstream reads
            // it, and products and event ledgers are unaffected.
            std::string latch_detail;
            for (const auto& [key, pick] : picks) {
                if (!latch_detail.empty()) latch_detail += ", ";
                latch_detail += key.first + std::string(1, key.second) + "="
                              + pick.signal + "(" + std::to_string(pick.count) + ")";
                latch_detail += pick.runner_up.empty()
                              ? " [sole]"
                              : " over " + pick.runner_up + "("
                                + std::to_string(pick.runner_up_count) + ")";
            }
            // The rule named here is the one this station decided under, not the
            // global key, so a scoped run never reports 'priority' at a station
            // running 'count'.  With no scope the two are the same value, so an
            // unscoped run's line is unchanged.
            // The follow setting is named only when it is off: the default line
            // stays byte-identical, and a run that turned the clause off says so on
            // the line that states the latch, which is where an arm of the code
            // half is read.
            note(fmt::format(
                "Canonical latch for {} station '{}' (rule={}{}{}, min_coverage={:.2f}, "
                "{} sats this epoch): {}",
                cons, canonical_trace_label_.empty() ? "-" : canonical_trace_label_,
                station_rule == CanonicalSignalRule::Priority ? "priority" : "count",
                config_.canonicalSignalPriorityStations().empty()
                    ? std::string()
                    : fmt::format(" [scoped to {} station(s)]",
                                  config_.canonicalSignalPriorityStations().size()),
                config_.canonicalSignalCodeFollowsPhase()
                    ? std::string()
                    : std::string(", code_follows_phase=false"),
                config_.canonicalSignalMinCoverage(), sat_obs_list.size(),
                latch_detail.empty() ? std::string("(none)") : latch_detail));
            // Why each cell latched what it did under the bias-coverage rule: per band,
            // every candidate's satellites with a stream bias against those tracking it.
            // One line per station and constellation, only armed.
            if (bias_rule)
                note(fmt::format(
                    "Canonical latch counted on the stream's biases for {} station '{}' "
                    "(network.closed_loop.code_latch_bias_coverage): {}",
                    cons, canonical_trace_label_.empty() ? "-" : canonical_trace_label_,
                    bias_note));
        }
    }

    std::vector<PppModel::CanonicalCandidate>
    PppModel::biasCoveredCandidates(const std::vector<CanonicalCandidate>& candidates,
                                    const std::map<std::string, int>& biased_count,
                                    std::set<LatchCell>* ruled_cells,
                                    std::set<LatchCell>* fallback_cells) {
        const auto biasedOf = [&](const std::string& sig) {
            const auto it = biased_count.find(sig);
            return it == biased_count.end() ? 0 : it->second;
        };
        // A cell (a band's code, or its phase) is ruled when one of its candidates has a
        // satellite with a stream bias; the others keep today's counts.
        std::set<LatchCell> ruled, seen;
        for (const auto& c : candidates) {
            const LatchCell cell{ c.band, c.obs_type };
            seen.insert(cell);
            if (biasedOf(c.signal) > 0) ruled.insert(cell);
        }
        std::vector<CanonicalCandidate> out;
        out.reserve(candidates.size());
        for (const auto& c : candidates) {
            if (!ruled.count({ c.band, c.obs_type })) { out.push_back(c); continue; }
            const int n = biasedOf(c.signal);
            if (n == 0) continue;   // no satellite's bias for it on the stream: not a candidate
            CanonicalCandidate r = c;
            r.count = n;
            out.push_back(std::move(r));
        }
        if (ruled_cells) *ruled_cells = ruled;
        if (fallback_cells) {
            fallback_cells->clear();
            for (const auto& cell : seen)
                if (!ruled.count(cell)) fallback_cells->insert(cell);
        }
        return out;
    }

    std::set<std::string>
    PppModel::phaseBandsBeyondReach(const std::vector<CanonicalCandidate>& candidates,
                                    const std::map<std::string, std::set<std::string>>& stream_phases) {
        std::set<std::string> here, reached;   // bands with a phase here, and those with a corrected one
        for (const auto& c : candidates) {
            if (c.obs_type != 'L' || c.count <= 0) continue;
            here.insert(c.band);
            const auto it = stream_phases.find(c.band);
            if (it != stream_phases.end() && it->second.count(c.signal)) reached.insert(c.band);
        }
        std::set<std::string> out;
        if (reached.empty()) return out;
        for (const auto& band : here)
            if (!reached.count(band) && stream_phases.count(band)) out.insert(band);
        return out;
    }

    std::string PppModel::applyLatchBiasCoverage_(
            const std::vector<const RinexObservation*>& sat_obs_list,
            const std::vector<CanonicalCandidate>& candidates,
            const std::map<std::string, int>& biased_count,
            CanonicalSignalRule station_rule,
            const std::set<std::string>& beyond_reach,
            std::map<std::pair<std::string, char>, CanonicalPick>& picks) {
        std::set<LatchCell> ruled_cells, fallback_cells;
        const auto covered = biasCoveredCandidates(candidates, biased_count, &ruled_cells,
                                                   &fallback_cells);
        const auto bias_picks = decideCanonicalPicks(covered, station_rule,
                                                     config_.canonicalSignalMinCoverage(),
                                                     config_.canonicalSignalCodeFollowsPhase());
        const auto plainCount = [&](const std::string& sig) {
            for (const auto& c : candidates)
                if (c.signal == sig) return c.count;
            return 0;
        };

        // The candidates per cell in priority order, for the line.
        std::map<LatchCell, std::string> cell_note;
        for (const auto& c : candidates) {
            const auto it = biased_count.find(c.signal);
            auto& note = cell_note[{ c.band, c.obs_type }];
            if (!note.empty()) note += ", ";
            note += c.signal + " " + std::to_string(it == biased_count.end() ? 0 : it->second)
                  + " of " + std::to_string(c.count);
        }

        for (auto& [key, pick] : picks) {
            const bool code = key.second == 'C';
            if (fallback_cells.count(key)) {
                ++(code ? latch_bias_.fallback : latch_bias_.phase_fallback);
                if (code) {
                    cell_note[key] += " (no stream code bias: today's counts)";
                    continue;
                }
                if (beyond_reach.count(key.first)) continue;   // it leaves the picks below
                // The band's code was ruled by its biases: the phase of the same tracking is the one the stream will
                // correct, if it corrects any.  The code's row stands before the phase's ('C' < 'L'), so its pick is final.
                const auto        code_pick = picks.find({ key.first, 'C' });
                const std::string follow    = ruled_cells.count({ key.first, 'C' }) && code_pick != picks.end()
                                                  ? "L" + code_pick->second.signal.substr(1) : std::string();
                if (follow.empty() || follow == pick.signal || plainCount(follow) == 0) {
                    cell_note[key] += " (no stream phase bias: today's counts)";
                    continue;
                }
                ++latch_bias_.phase_followed;
                cell_note[key] += " (no stream phase bias: FOLLOWS the band's code, " + pick.signal + " -> " + follow + ")";
                pick.runner_up       = pick.signal;
                pick.runner_up_count = pick.count;
                pick.signal          = follow;
                pick.count           = plainCount(follow);
                continue;
            }
            if (!ruled_cells.count(key)) continue;
            ++(code ? latch_bias_.ruled : latch_bias_.phase_ruled);
            const auto bit = bias_picks.find(key);
            if (bit == bias_picks.end() || bit->second.signal == pick.signal) continue;
            // Moved: the new signal with its plain count, the count rule's as runner-up.
            ++(code ? latch_bias_.moved : latch_bias_.phase_moved);
            const std::string from = pick.signal;
            const int from_count   = pick.count;
            pick.signal          = bit->second.signal;
            pick.count           = plainCount(pick.signal);
            pick.runner_up       = from;
            pick.runner_up_count = from_count;
            long long n_without = 0;
            for (const auto* obs : sat_obs_list)
                if (obs->measurements.count(from) && !obs->measurements.count(pick.signal))
                    ++n_without;
            (code ? latch_bias_.sats_without_code : latch_bias_.sats_without_phase) += n_without;
            cell_note[key] += " (MOVED " + from + " -> " + pick.signal + ", "
                             + std::to_string(n_without) + " satellite(s) without "
                             + pick.signal + ")";
        }

        for (const auto& band : beyond_reach) {
            if (picks.erase({ band, 'L' }) == 0) continue;
            ++latch_bias_.phase_given_up;
            cell_note[{ band, 'L' }] += " (GIVEN UP: the stream corrects this band on phases that no satellite here has)";
        }

        std::string out;
        for (const auto& [cell, note] : cell_note) {
            if (!out.empty()) out += "; ";
            out += cell.first + (cell.second == 'C' ? ": " : " phase: ") + note;
        }
        if (latch_bias_pairs_.empty())
            out += " | INERT: no satellite's bias was on the stream at this epoch, every band "
                   "keeps today's counts";
        return out.empty() ? std::string("(no candidate)") : out;
    }

    void PppModel::setDeclaredSignalRoster(const NetworkSignalDeclaration& decl, bool act) {
        declared_roster_     = decl;
        declared_roster_act_ = act && decl.present;
        if (decl.present) declared_latch_.seen = true;
        declared_latch_.armed = declared_roster_act_;
    }

    void PppModel::applyDeclaredLatch_(
            const std::string& cons,
            const std::vector<std::pair<std::string, std::string>>& band_table,
            const std::vector<CanonicalCandidate>& candidates,
            std::map<std::pair<std::string, char>, std::string>& chosen) {
        const auto cit = declared_roster_.bands.find(cons);
        if (cit == declared_roster_.bands.end()) return;   // nothing declared here

        // The band name of a signal, through the same prefix table the candidate
        // walk in decideConstellationCanonicals uses.  Resolving it from the signal
        // instead of from the declaration's band digit keeps one mapping rule in
        // the file: digit and name are 1:1 within a constellation, but only this
        // table states it.
        const auto bandNameOf = [&](const std::string& sig) -> std::string {
            for (const auto& [pattern, name] : band_table)
                if (sig.find(pattern) == 0) return name;
            return {};
        };
        const auto tracked = [&](const std::string& sig, char type) {
            for (const auto& c : candidates)
                if (c.signal == sig && c.obs_type == type && c.count > 0) return true;
            return false;
        };

        std::set<std::pair<std::string, char>> handled;
        for (const auto& [band_digit, row] : cit->second) {
            (void)band_digit;
            for (const char type : { 'L', 'C' }) {
                const std::vector<std::string>& decl_list =
                    (type == 'L') ? row.phase : row.code;
                if (decl_list.empty()) continue;
                // The declaration's own order is the priority list here: the first
                // declared signal this station tracks wins.  This is the signal-latch
                // rule keyed to the producer's declaration instead of the config list.
                std::string pick;
                for (const std::string& sig : decl_list)
                    if (tracked(sig, type)) { pick = sig; break; }

                const std::string band_name =
                    bandNameOf(pick.empty() ? decl_list.front() : pick);
                if (band_name.empty()) continue;
                const auto key = std::make_pair(band_name, type);
                const auto own = chosen.find(key);
                if (own == chosen.end()) continue;   // this station latched nothing here
                handled.insert(key);
                ++declared_latch_.compared;
                // This station latched a signal for which the network declares no
                // family, so the correction it needs is absent from the wire, not
                // late (the observed dropouts).  The count does not depend on
                // what the latch then does.  It is taken before the branch below
                // because a station that tracks none of the declared signals is
                // the worst case of this class.
                if (std::find(decl_list.begin(), decl_list.end(), own->second)
                    == decl_list.end())
                    ++declared_latch_.own_not_declared;

                if (pick.empty()) {
                    // The network carries families on this band, and this station
                    // tracks none of them: its own rule stands, and that is the
                    // reading, not a failure.
                    ++declared_latch_.none_tracked;
                    ++declared_latch_.own_rule;
                    continue;
                }
                if (own->second == pick) {
                    ++declared_latch_.agree;
                    ++declared_latch_.own_rule;
                    continue;
                }
                ++declared_latch_.differ;
                if (declared_roster_act_) {
                    chosen[key] = pick;
                    ++declared_latch_.from_roster;
                } else {
                    ++declared_latch_.own_rule;
                }
            }
        }
        // Cells the declaration said nothing about keep the station's own rule, and
        // are counted so the two populations add up to the station's latch.
        for (const auto& [key, sig] : chosen) {
            (void)sig;
            if (!handled.count(key)) ++declared_latch_.own_rule;
        }
    }

    std::vector<PppModel::CanonicalSignal> PppModel::exportCanonicalSignals() const {
        std::vector<CanonicalSignal> out;
        for (const auto& [cons, per_band] : constellation_canonical_)
            for (const auto& [key, sig] : per_band)
                out.push_back(CanonicalSignal{ cons, key.first, key.second, sig });
        return out;
    }

    std::size_t PppModel::restoreCanonicalSignals(
            const std::vector<CanonicalSignal>& entries) {
        std::size_t n = 0;
        std::set<std::string> touched;
        for (const auto& e : entries) {
            if (e.constellation.empty() || e.band.empty() || e.signal.empty()) continue;
            if (e.obs_type != 'C' && e.obs_type != 'L') continue;
            constellation_canonical_[e.constellation][{ e.band, e.obs_type }] = e.signal;
            touched.insert(e.constellation);
            ++n;
        }
        // Mark each restored constellation decided: without the mark, the guard at
        // the top of decideConstellationCanonicals re-runs the tally at the first
        // processed epoch and overwrites the restored entries.
        for (const auto& cons : touched) {
            constellation_canonical_decided_.insert(cons);
            constellation_canonical_audit_pending_.insert(cons);
            std::string summary;
            for (const auto& [key, sig] : constellation_canonical_[cons]) {
                if (!summary.empty()) summary += ", ";
                summary += sig + "(" + key.first + std::string(1, key.second) + ")";
            }
            log_manager_.getLogger("main_log")->info(
                "Canonical signals restored for {} station '{}' (from the snapshot, "
                "no satellite tally): {}",
                cons, canonical_trace_label_.empty() ? "-" : canonical_trace_label_,
                summary);
        }
        return n;
    }

} // namespace GnssProcessor
