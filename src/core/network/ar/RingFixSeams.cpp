/**
 * @file RingFixSeams.cpp
 * @brief The main network seams of the ring fix: setup, the release and hold table before PASS B, the PASS B hold
 *        rows, the decision after the solve, the near-null monitor and the run-end report (see network/ar/RingFix.hpp).
 *        The stages are in RingFixHold.cpp and RingFixDecide.cpp, the decision's other steps in RingFixWindow.cpp,
 *        RingFixLock.cpp, RingFixTreeEdge.cpp and RingFixScreen.cpp, a stop of the network in RingFixStop*.cpp.
 */

#include "network/ar/RingFix.hpp"
#include "network/ar/ArLattice.hpp"             // arLatticeArmed (the start line names the veto)
#include "network/ar/RingFixDecide.hpp"         // the decision's stages
#include "network/ar/RingFixHold.hpp"           // the hold epoch's stages
#include "network/ar/RingFixWindow.hpp"         // the window monitor (measure only) and the sign release
#include "network/ar/RingFixLock.hpp"           // the lock alarm (measure only)
#include "network/ar/RingFixTreeEdge.hpp"       // the tree-edge test
#include "network/ar/RingFixTruthTree.hpp"      // the truth audit of the tree's links (simulation only)
#include "network/ar/RingFixScreen.hpp"         // the link ionosphere screen
#include "network/qc/CrossSectionTest.hpp"         // the post-fit monitor's cross-section constants

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "common/GnssIdentity.hpp"            // ArcId (the latch's arcs)
#include "filter/FixingGateForms.hpp"           // normalUpperQuantile (the cascade integer-consistency test)
#include "filter/StateKeySchema.hpp"            // StateKeys::makeAmbiguityKey
#include "network/assembly/Contributions.hpp"   // makeRowTag
#include "network/assembly/StationBuild.hpp"    // StationBuild, StationCarryFrame
#include "network/diag/RunTraces.hpp"
#include "network/slip/OraclePin.hpp"            // networkOraclePinParseAmbCsv
#include "network/slip/RawObservables.hpp"       // GapResumption (the keep-carry evidence)
#include "network/slip/SlipOracle.hpp"           // networkSlipOracleParseCsv
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/solve/ChainFrame.hpp"
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "rinex/MultiRinexSync.hpp"             // SyncedEpoch

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <optional>
#include <stdexcept>

namespace GnssProcessor {

// ---- The helpers the seams and their stages share ----

std::string ringFixGroupOf(const std::string& sat, const std::string& sig) { return sat.substr(0, 1) + "|" + sig; }

std::set<net::ArcTuple> ringFixLatchedArcs(const RelevelEpochState& relevel) {
    std::set<net::ArcTuple> out;
    for (const auto& [sta, amb_key] : relevel.free_ambs) {
        const std::optional<ArcId> arc = net::arcKey(sta, amb_key);
        if (!arc) continue;
        out.insert({sta, net::satKey(arc->sat), net::signalKey(arc->signal)});
    }
    return out;
}

std::vector<RingFixNearNullIn> ringFixNearNullInputs(const NetworkRingFix& rf) {
    std::vector<RingFixNearNullIn> nn_in;
    for (const auto& [id, L] : rf.links) {
        if (!L.held || L.nn_n < rf.nn_min_epochs) continue;
        const bool e1e5a = !id.sat.empty() && id.sat[0] == 'E' && id.sig1.size() >= 2 && id.sig2.size() >= 2
                           && id.sig1[1] == '1' && id.sig2[1] == '5';
        // A family of network.ring_fix.nn_families ("C:L2I/L6I"); Galileo E1/E5a is always read.
        const bool listed = !e1e5a && !id.sat.empty() && !rf.nn_families.empty()
                            && rf.nn_families.count(id.sat.substr(0, 1) + ":" + id.sig1 + "/" + id.sig2) != 0;
        if (!e1e5a && !listed) continue;
        if (!(L.lambda1 > 0.0 && L.lambda2 > L.lambda1)) continue;
        if (e1e5a) {
            nn_in.push_back({id, 4.0 * L.lambda2 - 3.0 * L.lambda1, L.nn_gf_m, L.nn_if_m});
            continue;
        }
        const std::pair<int, int> ab = ringFixNearNullPair(L.lambda1, L.lambda2);
        RingFixNearNullIn x{id, ab.second * L.lambda2 - ab.first * L.lambda1, L.nn_gf_m, L.nn_if_m};
        x.a = ab.first;
        x.b = ab.second;
        nn_in.push_back(x);
    }
    return nn_in;
}

std::string ringFixStationName(const std::vector<NetStation>& stations, int i) {
    return (i >= 0 && static_cast<std::size_t>(i) < stations.size()) ? stations[static_cast<std::size_t>(i)].name
                                                                       : std::string{};
}

void ringFixGatherKeepEvidence(NetworkRingFix& rf, const std::vector<GapResumption>& resumptions) {
    rf.keep_evidence.clear();
    if (!rf.rehost_keep_carry || !rf.entryGapChecked()) return;
    std::map<RingFixLinkId, RingFixNearNullVerdict> signature;   // the last epoch's code residuals (entry_revalidate)
    if (rf.entry_revalidate)
        for (const RingFixNearNullVerdict& v :
             ringFixNearNullVerdicts(ringFixNearNullInputs(rf), rf.nn_tol_gf_m, rf.nn_max_if_m))
            signature.emplace(v.id, v);
    for (const auto& [id, L] : rf.links) {
        if (!L.held) continue;
        RingFixEntryEvidence ev;   // usable: set by the election from this epoch's latch
        for (const GapResumption& g : resumptions) {
            if (g.station != id.station || g.satellite != id.sat) continue;
            ev.resumed = true;
            if ((g.sig1 == id.sig1 && g.sig2 == id.sig2) || (g.sig1 == id.sig2 && g.sig2 == id.sig1)) {
                ev.gap_measured = g.measurable;
                ev.gap_shifted = g.shifted;
            }
        }
        if (const auto sg = signature.find(id); sg != signature.end()) {
            ev.signature = true;
            ev.signature_k = sg->second.k;
            ev.signature_if_m = sg->second.dev_if_m;
        }
        rf.keep_evidence.emplace(id, ev);
    }
}

namespace {

// ---- The parts of the setup (networkRingFixArm has their order) and the window test's run-end account ----

/// The decision rule, the held-first walk, the decision cap, the fraction bound, the event window, the persistence,
/// the settled flags' switch, the order, the gate, the gap horizon and the audit file, then the rule's run-start line,
/// which names the lattice's veto on a run that has a lattice (@p lattice).
void ringFixArmRule(NetworkRingFix& rf, const NetworkConfig& nc, double pl_max_gap_s, bool lattice,
                    const std::shared_ptr<spdlog::logger>& log) {
    rf.rule = nc.ring_fix.rule == "plain" ? RingFixRule::Plain
            : nc.ring_fix.rule == "log"   ? RingFixRule::Log
                                          : RingFixRule::Gated;
    rf.held_first = nc.ring_fix.held_first;
    rf.held_first_by_life = rf.held_first && nc.ring_fix.held_first_by_life;
    if (rf.held_first_by_life)
        log->warn("Network (ring fix): HELD FIRST BY LIFE: whenever the chain's walk takes a held arc to attach a vertex, "
                  "it takes the held arc of the most remaining life (the satellite's elevation at the station, plus 90 "
                  "degrees while rising; a slipped arc last), so a setting satellite is re-hosted onto the held link it "
                  "keeps longest.");
    rf.max_decisions_per_epoch = nc.ring_fix.max_decisions_per_epoch;
    rf.max_frac_cyc = nc.ring_fix.max_frac_cyc;
    if (rf.max_frac_cyc != kRingFixMaxFracCyc)
        log->warn("Network (ring fix): FRACTION BOUND {:.2f} cycle in place of the frozen {:.2f}{} "
                  "(network.ring_fix.max_frac_cyc).",
                  rf.max_frac_cyc, kRingFixMaxFracCyc,
                  rf.max_frac_cyc >= 0.5 ? ": no bound, the gate's other tests decide alone" : "");
    rf.window_s = nc.ring_fix.event_window_s;
    rf.persist_epochs = nc.ring_fix.persist_epochs;
    if (rf.window_s != kRingFixWindowDefaultS || rf.persist_epochs != kRingFixPersistDefaultEpochs)
        log->warn("Network (ring fix): TIME KEYS: event window {:.0f} s (default {:.0f}), persistence {} epochs (default "
                  "{}): the damage gate, the persistence count, the crossing re-validation and the cascade read them.",
                  rf.window_s, kRingFixWindowDefaultS, rf.persist_epochs, kRingFixPersistDefaultEpochs);
    rf.settled_flags_on = nc.ring_fix.settled_flags;
    if (rf.settled_flags_on)
        log->warn("Network (ring fix): SETTLED FLAGS: on every phase-bias record of a held family, signal_integer 1 "
                  "only while the satellite is reached from its datum receiver through held links and tree edges "
                  "that entered as held links, wide_lane_integer 1; both 0 on the other records.");
    rf.order = nc.ring_fix.order == "certain" ? RingFixOrder::Certain : RingFixOrder::Ring;
    rf.gate_rule = nc.ring_fix.gate == "odds" ? RingFixGateRule::Odds : RingFixGateRule::Sigma;
    rf.max_gap_s = pl_max_gap_s;
    rf.audit_file = nc.ring_fix.audit_frame_file;
    if (!rf.audit_file.empty()) rf.audit = ringFixReadAuditFile(rf.audit_file);
    log->warn("Network (ring fix): ARMED, rule {} ({}). Chords of pair families are decided {} (gate: {} and "
              "fraction at most {:.2f} of the "
              "ionosphere-free N1 with the wide lane rounded; event window {:.0f} s; {} epochs of the same "
              "integers{}), held by a prior row of sigma {:g} m from the next epoch, and "
              "released at a slip latch, a refloat, a gap beyond {:.0f} s, a chain event or the residual "
              "monitor ({:.3f} m at {} epochs). Audit: {}.",
              ringFixRuleName(rf.rule),
              rf.rule == RingFixRule::Plain ? "NEGATIVE CONTROL: every candidate rounded"
              : rf.rule == RingFixRule::Log ? "LOG ONLY: the frozen rule is traced, nothing is held"
                                            : "the frozen rule",
              rf.order == RingFixOrder::Certain ? "in the order of certainty" : "ring by ring from the chain's root",
              rf.gate_rule == RingFixGateRule::Odds ? std::string("the odds test of the line below")
                                                    : fmt::format("sigma at most {:.2f} cycle", kRingFixMaxSigmaCyc),
              rf.max_frac_cyc, rf.window_s, rf.persist_epochs, lattice ? "; the lattice vetoes" : "",
              kRingFixHoldSigmaM, rf.max_gap_s, kRingFixMonitorBoundM, kRingFixMonitorEpochs,
              rf.audit_file.empty() ? std::string("none")
                                    : fmt::format("'{}' ({} arcs)", rf.audit_file, rf.audit.size()));
}

/// Simulation only: the fixture's truth (every held integer audited in the frame of its epoch) and the oracle phase.
/// @throws std::runtime_error when a roster station has no truth file.
void ringFixArmTruth(NetworkRingFix& rf, const NetworkConfig& nc, const std::vector<NetStation>& stations,
                     const std::shared_ptr<spdlog::logger>& log) {
    rf.oracle_until_s = nc.ring_fix.oracle_until_s;
    if (!nc.ring_fix.truth_root.empty()) {
        auto T = std::make_unique<RingFixTruth>();
        const std::filesystem::path root(nc.ring_fix.truth_root);
        long long n_arcs = 0, n_slips = 0;
        for (std::size_t i = 0; i < stations.size(); ++i) {
            const std::string& name = stations[i].name;
            const auto amb_file = root / name / "truth_ambiguities.csv";
            const auto slip_file = root / name / "truth_slips.csv";
            const auto wu_file = root / name / "truth_windup.csv";
            for (const auto* f : {&amb_file, &slip_file, &wu_file})
                if (!std::filesystem::exists(*f))
                    throw std::runtime_error("network.ring_fix.truth_root: no truth file for roster station '" + name
                                             + "' at '" + f->string() + "' (simulation only).");
            const auto ambs = networkOraclePinParseAmbCsv(amb_file.string());
            const auto slips = networkSlipOracleParseCsv(slip_file.string());
            for (const auto& [key, nv] : ambs) {
                RingFixTruth::Arc a;
                a.n_int = nv.first;
                const auto sit = slips.find(key);
                if (sit != slips.end())
                    for (const auto& sl : sit->second) {
                        a.slips.emplace_back(sl.s, sl.delta_cyc);
                        ++n_slips;
                    }
                T->arcs[{static_cast<int>(i), key.first, key.second}] = std::move(a);
                ++n_arcs;
            }
            for (auto& [sat, series] : ringFixParseWindupCsv(wu_file.string()))
                T->windup[{static_cast<int>(i), sat}] = std::move(series);
        }
        log->warn("Network (ring fix): TRUTH from '{}' (simulation only): {} arcs, {} slips; every held integer is "
                  "audited in the frame of its epoch.", nc.ring_fix.truth_root, n_arcs, n_slips);
        rf.truth = std::move(T);
    }
    if (rf.oracle_until_s > 0.0)
        log->warn("Network (ring fix): ORACLE PHASE for the first {:.0f} s (simulation only): every chord with a true "
                  "integer is held at it; afterwards the rule alone decides.", rf.oracle_until_s);
}

/// The decision's options, each named only when armed (a run under the defaults logs what it logged before): the order
/// certain, the odds gate, the pair families considered and the wide lane's bound, the settled flags' wait and rule.
void ringFixArmDecisionOptions(NetworkRingFix& rf, const NetworkConfig& nc,
                               const std::shared_ptr<spdlog::logger>& log) {
    if (rf.order == RingFixOrder::Certain)
        log->warn("Network (ring fix): order CERTAIN: every chord with a float is a candidate (rings reported, not "
                  "enforced); the links that pass are decided the highest log-odds of N1 first, {}.",
                  rf.max_decisions_per_epoch > 0 ? fmt::format("at most {} per epoch", rf.max_decisions_per_epoch)
                                                 : std::string("with no cap per epoch"));
    if (rf.gate_rule == RingFixGateRule::Odds)
        log->warn("Network (ring fix): gate ODDS: in place of the sigma bound, the log-odds of N1 and of the wide "
                  "lane's own float at least {:.4f} (ln 1e6), the fraction of N1 at most {:.2f}.",
                  kRingFixMinLogOdds, rf.max_frac_cyc);
    for (const std::string& e : nc.ring_fix.pairs)
        rf.pairs.insert({e.substr(0, 1), e.substr(2, 3), e.substr(6, 3)});
    rf.wl_frac_max = nc.ring_fix.wl_frac_max;
    if (!rf.pairs.empty()) {
        std::string list;
        for (const std::string& e : nc.ring_fix.pairs) list += (list.empty() ? "" : ", ") + e;
        log->warn("Network (ring fix): PAIRS {} only: a chord of another pair family is never decided, held or "
                  "traced (counted at run end).", list);
    }
    rf.settled_largest = rf.settled_flags_on && nc.ring_fix.settled_rule == "largest";
    rf.settled_wait = rf.settled_flags_on ? nc.ring_fix.settled_wait_emissions : 0;
    if (rf.settled_wait > 0)
        log->warn("Network (ring fix): SETTLED WAIT {}: a satellite the settled flags' rule puts in a family's set is "
                  "flagged only from its {}-th consecutive emission in the set.", rf.settled_wait,
                  rf.settled_wait + 1);
    if (rf.settled_largest)
        log->warn("Network (ring fix): SETTLED RULE LARGEST: the settled flags flag the largest set of a family's "
                  "satellites mutually tied through held links and certified tree edges, whatever receiver roots it, "
                  "once it holds {} satellites; the incumbent set is kept until another holds {} more.",
                  kRingFixSettledMinSats, kRingFixSettledHysteresis);
}

/// The near-null guard and its release form, the near-null monitor, the entry re-validation and the re-attachment of
/// untied satellites, each named only when armed.
void ringFixArmNearNull(NetworkRingFix& rf, const NetworkConfig& nc, const std::shared_ptr<spdlog::logger>& log) {
    rf.nn_guard = nc.ring_fix.nn_guard;
    rf.nn_min_epochs = nc.ring_fix.nn_guard_min_epochs;
    rf.nn_tol_gf_m = nc.ring_fix.nn_guard_tol_gf_m;
    rf.nn_max_if_m = nc.ring_fix.nn_guard_max_if_m;
    rf.nn_guard_release = rf.nn_guard && nc.ring_fix.nn_guard_release;
    if (rf.nn_guard)
        log->warn("Network (ring fix): NEAR-NULL GUARD: a held Galileo E1/E5a chord whose post-fit code residuals, "
                  "averaged over its last {} epochs and centred on its satellite's family and then its receiver, sit at "
                  "k near-null steps (geometry-free within {:.2f} m of k (4 lambda2 - 3 lambda1), ionosphere-free within "
                  "{:.2f} m) {}; tree edges are not moved.",
                  rf.nn_min_epochs, rf.nn_tol_gf_m, rf.nn_max_if_m,
                  rf.nn_guard_release ? "is released at its first flag (RELEASE FORM: its integer is never moved)"
                  : nc.ring_fix.nn_families.empty()
                      ? "moves by -k (3, 4); a second flag during the same hold releases it"
                      : "moves by -k (3, 4), a chord of a listed family by -k times its own pair; a second flag during "
                        "the same hold releases it");
    rf.nn_monitor = nc.ring_fix.nn_monitor;
    if (rf.nn_monitor)
        log->warn("Network (ring fix): NEAR-NULL MONITOR (measure-only): each held Galileo E1/E5a chord's code signature "
                  "(averaged over {} epochs, centred) is tallied where it sits at a whole near-null step with an "
                  "ionosphere-free deviation within {:.2f} m; events at each episode's edges and a run-end table; nothing "
                  "is moved or released.",
                  rf.nn_min_epochs, rf.nn_max_if_m);
    rf.nn_families = std::set<std::string>(nc.ring_fix.nn_families.begin(), nc.ring_fix.nn_families.end());
    for (const std::string& f : rf.nn_families) {
        const System sys = systemFromLetter(f[0]);
        const std::pair<int, int> ab =
            ringFixNearNullPair(nominalWavelengthOfDigitM(sys, f[3]), nominalWavelengthOfDigitM(sys, f[7]));
        log->warn("Network (ring fix): NEAR-NULL FAMILY {}: its held chords join the near-null signature with the pair "
                  "({}, {}){}.",
                  f, ab.first, ab.second,
                  std::find(nc.ring_fix.pairs.begin(), nc.ring_fix.pairs.end(), f) == nc.ring_fix.pairs.end()
                      ? " (INERT: the family is not in network.ring_fix.pairs, so none of its links is ever held)"
                  : (rf.nn_guard || rf.nn_monitor || nc.ring_fix.entry_revalidate)
                      ? ""
                      : " (INERT: neither the guard, the monitor nor the entry re-validation is armed)");
    }
    rf.entry_revalidate = nc.ring_fix.entry_revalidate;
    if (rf.entry_revalidate)
        log->warn("Network (ring fix): ENTRY RE-VALIDATION: a held link that enters the tree is a known step across the "
                  "cut only when, having come back across a gap (or entering a returning satellite's tree), the gap "
                  "re-entry test measured its own held pair and found no shift, and, for a Galileo E1/E5a link, its "
                  "near-null signature (code residuals averaged over {} epochs, centred) is not at a whole step with an "
                  "ionosphere-free deviation within {:.2f} m; otherwise the step is unknown and the crossing links are "
                  "released.  A chain re-host kept on a held link (network.ring_fix.rehost_keep_carry) asks the same "
                  "checks on the evidence of the epoch's start, and a refused keep is released as without the option.",
                  rf.nn_min_epochs, rf.nn_max_if_m);
    rf.reattach = rf.settled_flags_on && nc.ring_fix.reattach;
    if (rf.reattach)
        log->warn("Network (ring fix): RE-ATTACHMENT OF UNTIED SATELLITES: a satellite of a family's tree unsettled "
                  "and without a tie for {:.0f} s, with at least {} candidate links in the flagged piece (window "
                  "passed, ionosphere-free sigma at most {:.2f} cycle) whose fractions agree (circular spreads at most "
                  "{:.2f} cycle ionosphere-free, {:.2f} wide lane) on a common offset (at least {:.2f} or {:.2f} "
                  "cycle), has its tree edge moved at the next election onto the candidate nearest their medians, in "
                  "every band of its family (an ordinary re-host); not again within {:.0f} s.",
                  kRingFixReattachDwellS, kRingFixReattachMinLinks, kRingFixMaxSigmaCyc, kRingFixReattachMaxSdIfCyc,
                  kRingFixReattachMaxSdWlCyc, kRingFixReattachMinOffsetIfCyc, kRingFixReattachMinOffsetWlCyc,
                  kRingFixReattachHoldoffS);
}

/// The configured families of the chord table, the cascades and their options, the settled flags per family, then
/// the wide lane's bound named (its line follows the cascades' lines).
/// @throws std::runtime_error when a cascade names a signal of unknown wavelength.
void ringFixArmCascades(NetworkRingFix& rf, const NetworkConfig& nc, const std::shared_ptr<spdlog::logger>& log) {
    rf.form_configured_pairs = nc.ring_fix.form_configured_pairs && !rf.pairs.empty();
    if (rf.form_configured_pairs) {
        for (const auto& [c, s1, s2] : rf.pairs) rf.configured_pairs[c[0]].emplace_back(s1, s2);
        log->warn("Network (ring fix): CONFIGURED FAMILIES FORMED: the chord table forms every family of the pairs "
                  "on an arc that tracks both its signals, beside the rule that pairs band 1 with the lowest other "
                  "band.");
    }
    for (const std::string& e : nc.ring_fix.cascade) {
        RingFixCascade c;
        c.letter = e[0];
        c.ck = e.substr(0, 1);
        c.s1 = e.substr(2, 3);
        c.s2 = e.substr(6, 3);
        c.s3 = e.substr(10, 3);
        c.ref = ringFixCascadeReference(std::string(1, c.letter) + "01", c.s1, c.s2, c.s3);
        c.name = e;
        if (c.ref.empty())
            throw std::runtime_error("network.ring_fix.cascade: '" + e + "' has a signal of unknown wavelength.");
        log->warn("Network (ring fix): CASCADE {}: on every link the pair holds, {}'s integer is decided against "
                  "{}'s held integer from their float difference (fraction within {:.2f} cycle, the odds gate, {} "
                  "epochs), then held; released with the pair, at a slip of {}, across a cut of its band, by the "
                  "monitor or after a gap.", e, c.s3, c.ref, kRingFixCascadeMaxFracCyc, rf.persist_epochs, c.s3);
        rf.cascades.push_back(c);
    }
    rf.cascade_tree = nc.ring_fix.cascade_tree && !rf.cascades.empty();
    if (rf.cascade_tree)
        log->warn("Network (ring fix): CASCADE TREE: a cascade's third band grows its tree on its pair's forest: the "
                  "chain's walk takes first the tree edges of both of the pair's bands, then the links the pair holds, "
                  "then the band's own incumbents and new edges.");
    rf.cascade_rehost_keep = nc.ring_fix.cascade_rehost_keep && !rf.cascades.empty();
    if (rf.cascade_rehost_keep)
        log->warn("Network (ring fix): CASCADE RE-HOST KEEPS THE CARRY: a chain re-host of a third band onto a link the "
                  "cascade holds, whose carry sits on the held integer, takes it at a step of 0 and keeps the moved "
                  "side's carries; the held cascade links across it stay held.");
    rf.cascade_cut_certify = nc.ring_fix.cascade_cut_certify && !rf.cascades.empty();
    rf.cascade_cut_alpha = nc.ring_fix.cascade_consistency_alpha;
    if (rf.cascade_cut_certify)
        log->warn("Network (ring fix): CASCADE CUT CERTIFICATION: a third band's cut releases its crossing held links "
                  "as before, and after the solve their float differences' departures from their held integers "
                  "estimate the moved side's step; a step of 0 at the pair's odds level with the links agreeing "
                  "(chi-square at {:g}) holds them again at once, otherwise they stay released.",
                  rf.cascade_cut_alpha);
    rf.cascade_log = nc.ring_fix.cascade_log && !rf.cascades.empty();
    if (rf.cascade_log)
        log->warn("Network (ring fix): CASCADE LOG: the cascades decide and trace, never hold: a link that passes the "
                  "gate for the persistence is traced as would_hold at every such epoch, and its third signal stays "
                  "float.");
    rf.flags_per_family = rf.settled_flags_on && !rf.cascades.empty();
    if (rf.flags_per_family)
        log->warn("Network (ring fix): SETTLED FLAGS PER FAMILY: a satellite signal is flagged only while every family "
                  "it belongs to flags the satellite; a cascade's third signal has the cascade's own family.");
    if (rf.wl_frac_max > 0.0)
        log->warn("Network (ring fix): WIDE-LANE BOUND: a link every other test would decide is refused while its wide "
                  "lane's fraction exceeds {:.3f} cycle (refusal wl_fraction).", rf.wl_frac_max);
}

/// The odds gate's factor on the formal sigmas, the code-event window and the re-host's keep of the carry, each named
/// only when set.
void ringFixArmRehost(NetworkRingFix& rf, const NetworkConfig& nc, const std::shared_ptr<spdlog::logger>& log) {
    rf.sigma_scale = nc.ring_fix.sigma_scale;
    rf.code_event_window_s = nc.ring_fix.code_event_window_s;
    rf.rehost_keep_carry = nc.ring_fix.rehost_keep_carry;
    if (rf.rehost_keep_carry)
        log->warn("Network (ring fix): RE-HOST KEEPS THE CARRY: a chain re-host onto a held link whose carry sits "
                  "on the held integer (within 1e-4 cycle) takes it at a step of 0 and keeps the moved side's "
                  "carried entries, receiver and satellite phase biases instead of releasing them; a held link "
                  "whose carry is off its integer is released as before.");
    if (rf.code_event_window_s > 0.0)
        log->warn("Network (ring fix): CODE-EVENT WINDOW {:.0f} s: no decision on a satellite's links within that "
                  "time after its code reference moves or its code datum re-seeds (refusal code_event); links "
                  "already held are kept.", rf.code_event_window_s);
    if (rf.sigma_scale != 1.0)
        log->warn("Network (ring fix): SIGMA SCALE {:.2f}: the log-odds of N1 and of the wide lane are computed with "
                  "{:.2f} times their formal sigmas (the trace keeps the formal sigmas).", rf.sigma_scale,
                  rf.sigma_scale);
}

/// The response to a tracking break of a held link's own (network.ring_fix.resume_response), the stop of the whole
/// network (network.ring_fix.network_stop_s) and the joint test after it (network.ring_fix.network_stop_test_level),
/// each named at run start when on.
void ringFixArmResume(NetworkRingFix& rf, const NetworkConfig& nc, const std::shared_ptr<spdlog::logger>& log) {
    const std::string& v = nc.ring_fix.resume_response;
    rf.resume_response = v == "release"      ? RingFixResumeResponse::Release
                       : v == "revalidate"   ? RingFixResumeResponse::Revalidate
                                             : RingFixResumeResponse::Off;
    if (rf.resume_response == RingFixResumeResponse::Release)
        log->warn("Network (ring fix): RESUME RESPONSE release: a held link whose own station and satellite resume after "
                  "a tracking break with a shifted or unmeasured level (the slip layer's gap resumption records of the "
                  "epoch, on the link's pair or one of its signals) is released in that epoch, before PASS B, cause "
                  "resume, its carried entries re-opened; a clean measured resumption keeps the hold.");
    else if (rf.resume_response == RingFixResumeResponse::Revalidate)
        log->warn("Network (ring fix): RESUME RESPONSE revalidate: such a held link is suspended in that epoch (not held, "
                  "carried entries re-opened, its integers kept) and held again at them once its own float accepts them "
                  "at the level {:g} (chi-square, two degrees of freedom, formal covariance times sigma_scale^2) and the "
                  "odds rule decides them, at {} consecutive decision epochs; a rejection while the odds rule decides "
                  "other integers, the decision window of {:.0f} s without re-validation, a slip, a chain event or a new "
                  "break give the integers up (cause resume); a clean measured resumption keeps the hold.",
                  kRingFixResumeLevel, rf.persist_epochs, rf.window_s);
    rf.network_stop_s = nc.ring_fix.network_stop_s;
    if (rf.network_stop_s > 0.0)
        log->warn("Network (ring fix): STOP OF THE WHOLE NETWORK: at the first epoch more than {:g} s after the last one "
                  "every held link takes an unmeasured resumption and the resume response ({}), before the election; the "
                  "held cascade links are released with them and no former tree edge is held at its old target.",
                  rf.network_stop_s, ringFixResumeResponseName(rf.resume_response));
    rf.network_stop_test_level = nc.ring_fix.network_stop_test_level;
    if (rf.network_stop_test_level > 0.0)
        log->warn("Network (ring fix): JOINT TEST AFTER A STOP: in place of that response the held integers of the arcs the "
                  "wind-up was walked through are kept, suspended at the first epoch back and tested together on their joint "
                  "covariance, one arc at a time at the level {:g}; the accepted ones are in that epoch's solution, a named "
                  "link is released, and a named tree edge is unseated by the next election while its links stay.",
                  rf.network_stop_test_level);
    rf.network_stop_test_stations = nc.ring_fix.network_stop_test_stations;
    if (rf.network_stop_test_stations)
        log->warn("Network (ring fix): STATIONS IN THE TEST AFTER A STOP: beside an arc that slipped, a station that moved is an "
                  "alternative (chi-square over the directions in which the integers know its displacement within the opened "
                  "sigma, at the stop's part of network.station_open_move_false_per_day over the held stations); a station named "
                  "is opened in that epoch's solution and keeps its integers, unless an arc of its own is named as well.");
}

/// The tree-edge test (network.ring_fix.tree_edge_test), named at run start when on.  "cut" acts through the chain's
/// slip row (the de-seat path and its release), so it refuses to run without it.
void ringFixArmTreeEdge(NetworkRingFix& rf, const NetworkConfig& nc, bool slip_row,
                        const std::shared_ptr<spdlog::logger>& log) {
    const std::string& v = nc.ring_fix.tree_edge_test;
    rf.tree_edge_mode = v == "flag" ? RingFixTreeEdgeMode::Flag
                      : v == "cut"  ? RingFixTreeEdgeMode::Cut
                                    : RingFixTreeEdgeMode::Off;
    if (rf.tree_edge_mode == RingFixTreeEdgeMode::Off) return;
    if (rf.tree_edge_mode == RingFixTreeEdgeMode::Cut && !slip_row)
        throw std::runtime_error("network.ring_fix.tree_edge_test \"cut\" needs the chain's slip row "
                                 "(network.phase_datum_eq34 with \"slip\" in network.phase_datum_eq34_event_rows): "
                                 "the cut is that row's de-seat and release.");
    log->warn("Network (ring fix): TREE-EDGE TEST {}: every tree edge of a pair family's first band scored against the "
              "float chords that cross it (narrow lane for GPS and BeiDou, wide lane for Galileo), at every {}th epoch; "
              "flag at n >= {}, s above the null's 99.9 % quantile for n, |m| >= {:g} cycle, standing {} sampled epochs; "
              "TREE_EDGE events at the flag and its clearing.{}",
              ringFixTreeEdgeModeName(rf.tree_edge_mode), kRingFixTreeEdgeStride, kRingFixTreeEdgeMinChords,
              kRingFixTreeEdgeMinAbsMean, kRingFixTreeEdgeStanding,
              rf.tree_edge_mode == RingFixTreeEdgeMode::Flag ? "  Measure only." : "");
    if (rf.tree_edge_mode == RingFixTreeEdgeMode::Cut)
        log->warn("Network (ring fix): TREE-EDGE TEST cut: per family and sampled epoch, the flagged edge with the "
                  "largest n x s is cut at the next election (cause tree_edge_split, the chain's de-seat path: both "
                  "bands of the edge lose their seat; with no other route the edge stays, released with an unknown "
                  "step); the family's edges restart their standing count; the link's carried entries re-open and its "
                  "integers are barred for {:.0f} s.  TREE_EDGE events at the cut, at the link's return as a chord and "
                  "at its next decision.",
                  kRingFixTreeEdgeBarS);
}

/// The windowed residual monitor (network.ring_fix.window_monitor), measure only: the receiver class of each roster
/// station from its file header, named at run start when on.
void ringFixArmWindow(NetworkRingFix& rf, const NetworkConfig& nc, const NetworkSetupResult& setup,
                      const std::shared_ptr<spdlog::logger>& log) {
    rf.window_monitor = nc.ring_fix.window_monitor;
    if (!rf.window_monitor) return;
    std::vector<std::string> types;
    for (const NetStation& st : setup.stations)
        types.push_back(setup.sync ? setup.sync->headerOf(st.name).receiver_type : std::string());
    rf.window.rx_class = ringFixWindowRxClasses(types);
    std::map<std::string, int> classes;
    for (const std::string& c : rf.window.rx_class) ++classes[c];
    std::string list;
    for (const auto& [c, n] : classes) list += fmt::format("{}{} ({})", list.empty() ? "" : ", ", c, n);
    log->warn("Network (ring fix): WINDOW MONITOR (measure only, nothing released, no product changed): on every held "
              "link the scaled sums in the robust scale of the other links of its class over the trailing hour "
              "(station class, h {:g}; network class, h {:g}; reference half of {:.4f} of the pair's (1, 1) footprint; "
              "no scale with fewer than {} other links), O2b (k {:g} m, h {:g} m-epochs), O1 ({:.0f} min, {:g} m), O2a "
              "({} epochs, {:g} m), share_sta and share_sat; network_ring_fix_window.csv and RINGFIX window_open / "
              "window_close events.  Receiver classes: {}.",
              kRingFixWindowHStation, kRingFixWindowHNetwork, kRingFixWindowFootprintShare, kRingFixWindowMinOthers,
              kRingFixWindowO2bKM, kRingFixWindowO2bHM, kRingFixWindowO1S / 60.0, kRingFixWindowO1MeanM,
              kRingFixWindowO2aEpochs, kRingFixWindowO2aM, list);
}

/// The lock alarm (network.ring_fix.lock_alarm), measure only: its rule named at run start when on.
void ringFixArmLock(NetworkRingFix& rf, const NetworkConfig& nc, const std::shared_ptr<spdlog::logger>& log) {
    rf.lock_alarm = nc.ring_fix.lock_alarm;
    if (!rf.lock_alarm) return;
    log->warn("Network (ring fix): LOCK ALARM (measure only, nothing released, no product changed): every epoch, a "
              "satellite with at least {} float links is locked when the circular mean of their signed fractions is "
              "{:g} cycle or more from an integer, {:.0f} % lie within {:g} cycle of it and {:.0f} % exceed {:g} times "
              "their sigma; RINGFIX lock_on / lock_off events, the live record's lock field, a run-end line.",
              kRingFixLockMinLinks, kRingFixLockMinFracCyc, 100.0 * kRingFixLockShare, kRingFixLockNearCyc,
              100.0 * kRingFixLockShare, kRingFixLockSigmas);
}

/// The level agreement (network.ring_fix.level_agreement): its rule named at run start when on.
void ringFixArmLevel(NetworkRingFix& rf, const NetworkConfig& nc, const std::shared_ptr<spdlog::logger>& log) {
    rf.level.on = nc.ring_fix.level_agreement;
    if (!rf.level.on) return;
    log->warn("Network (ring fix): LEVEL AGREEMENT: a satellite with at least {} free links, {} times its held ones or more, whose "
              "ionosphere-free fractions agree (circular spread under {:.2f} cycle) on a common one over {:.2f} cycle and {:g} median "
              "stated sigmas, their common wide lane within {:.2f} cycle, for {:.0f} s without a break, is hung at the next election on "
              "the link nearest that fraction, at that link's integers and by a known step that every carried value of the satellite "
              "takes; not again within {:.0f} s.  Its held links are decided again, its old tie keeps no integer, receivers get the "
              "discontinuity mark.  While a datum receiver is in question, votes that rest on it count neither for a move nor against one.  RINGFIX level_* events and a "
              "run-end line.",
              kRingFixLevelMinLinks, kRingFixLevelFreePerHeld, kRingFixLevelMaxSpreadCyc, kRingFixLevelMinOffsetCyc,
              kRingFixLevelSigmas, kRingFixLevelMaxWlCyc, kRingFixLevelStandS, kRingFixLevelHoldoffS);
}

/// The word to receivers on an open level (network.ring_fix.open_level_unsettled): named at run start when on.
void ringFixArmOpenLevel(NetworkRingFix& rf, const NetworkConfig& nc, const std::shared_ptr<spdlog::logger>& log) {
    rf.open_level.on = nc.ring_fix.open_level_unsettled;
    if (!rf.open_level.on) return;
    log->warn("Network (ring fix): OPEN LEVELS ARE TOLD: after a move of a satellite's level, a satellite of its family is not flagged "
              "settled while a guard has it on its open list, or, where no guard stands and for {:.0f} s after the move, when at least {} "
              "free links have stood for {:.0f} s on a common fraction over {:.2f} cycle with a scatter below it, until that fraction is "
              "back.  Its flag rises after the settled flags' wait.  No level and no integer changes.  RINGFIX level_open_on / "
              "level_open_off events and a run-end line.",
              kRingFixLevelHoldoffS, kRingFixLevelMinLinks, kRingFixOpenLevelStandS, kRingFixLevelMinOffsetCyc);
}

/// The window test of a decision's wide lane (network.ring_fix.wl_window_test): its mode and level, named at run start
/// when on.
void ringFixArmWlWindow(NetworkRingFix& rf, const NetworkConfig& nc, const std::shared_ptr<spdlog::logger>& log) {
    const std::string& mode = nc.ring_fix.wl_window_test;
    rf.wl_window.mode = mode == "refuse" ? RingFixWlWindowMode::Refuse
                      : mode == "count"  ? RingFixWlWindowMode::Count
                                         : RingFixWlWindowMode::Off;
    if (rf.wl_window.mode == RingFixWlWindowMode::Off) return;
    rf.wl_window.min_log_odds = std::log(1000.0 / nc.ring_fix.wl_window_level);
    log->warn("Network (ring fix): WINDOW TEST OF THE WIDE LANE ({}): the variance of a link's wide-lane float is read "
              "from the spread of {} windows of its own arc (Student's t, {} degrees of freedom), and the decision's "
              "pair must beat every other one, the ionosphere-free row counted in, by odds of {:.0f} ({:g} wrong lane(s) "
              "accepted in 1,000 decisions); an arc under {} epochs never passes.{}",
              mode, kRingFixWlWindows, kRingFixWlWindows - 1, std::exp(rf.wl_window.min_log_odds),
              nc.ring_fix.wl_window_level, kRingFixWlWindows * kRingFixWlWindowMinEpochs,
              rf.wl_window.mode == RingFixWlWindowMode::Count
                  ? "  Counted beside the decision: nothing changes."
                  : "  A decision that does not pass is refused (cause wl_window) and asked again at the next epoch.");
}

/// The run-end account of the window test (network.ring_fix.wl_window_test); nothing with it off.
void ringFixWlWindowRunEnd(const NetworkRingFix& rf, const std::shared_ptr<spdlog::logger>& log) {
    const RingFixWlWindow& W = rf.wl_window;
    if (W.mode == RingFixWlWindowMode::Off) return;
    const char* mode = ringFixWlWindowModeName(W.mode);
    log->info("Network (ring fix, window test, {}): {} link-epoch(s) in the arcs' sums, {} without both codes; sums "
              "emptied {} time(s) at a birth and {} at a tree edge.  Read {} time(s) with every other test passed: {} "
              "passed, {} not, {} on an arc too short.",
              mode, W.epochs_entered, W.epochs_no_code, W.emptied_born, W.emptied_tree, W.read, W.passed, W.not_passed,
              W.too_young);
    if (W.read == 0) log->warn("Network (ring fix, window test): on and read NOTHING.");
    if (W.mode == RingFixWlWindowMode::Count) {
        log->info("Network (ring fix, window test, count): {} decision(s), {} of them not yet passed by the test for the "
                  "persistence count.", W.decisions, W.count_not_ready);
        const auto& T = W.count_truth;
        if (T[0][0] + T[0][1] + T[1][0] + T[1][1] > 0)
            log->info("Network (ring fix, window test, count): by the truth, passed: {} right, {} wrong; not yet passed: "
                      "{} right, {} wrong.", T[1][1], T[1][0], T[0][1], T[0][0]);
        return;
    }
    long long waiting = 0;
    for (const auto& [id, L] : rf.links)
        if (L.wl_due_s >= 0.0) ++waiting;
    std::vector<double> waits = W.waited_s;
    std::sort(waits.begin(), waits.end());
    const double median = waits.empty() ? 0.0 : waits[waits.size() / 2];
    const double longest = waits.empty() ? 0.0 : waits.back();
    log->info("Network (ring fix, window test, refuse): {} decision(s) made; {} due by the other tests had to wait: {} "
              "came later on the same lane, {} on another lane, {} never (the arc ended first), {} still wait; the "
              "waits' median {:.1f} min, longest {:.1f} min.",
              W.decisions, W.due, W.due_same_lane, W.due_other_lane, W.due_never, waiting, median / 60.0,
              longest / 60.0);
    if (W.due != W.due_same_lane + W.due_other_lane + W.due_never + waiting)
        log->warn("Network (ring fix, window test, refuse): the account of the waiting decisions is OPEN.");
    if (W.due_truth[0] + W.due_truth[1] > 0)
        log->info("Network (ring fix, window test, refuse): by the truth, of the decisions that had to wait {} were due "
                  "on a right pair ({} came right, {} came wrong) and {} on a wrong one ({} came right, {} came wrong).",
                  W.due_truth[1], W.came_truth[1][1], W.came_truth[1][0], W.due_truth[0], W.came_truth[0][1],
                  W.came_truth[0][0]);
}

/// Settle test, post-fit monitor, the cascades' tests and sign release (network.ring_fix.sign_release), named when on.
void ringFixArmSign(NetworkRingFix& rf, const NetworkConfig& nc, const NetworkSetupResult& setup,
                    const std::shared_ptr<spdlog::logger>& log) {
    rf.sign_release = nc.ring_fix.sign_release;
    rf.postfit_monitor = nc.ring_fix.postfit_monitor;
    rf.settle_test = nc.ring_fix.settle_test;
    rf.cascade_gate_odds = nc.ring_fix.cascade_gate == "odds";
    rf.cascade_settle_test = nc.ring_fix.cascade_settle_test;
    rf.cascade_postfit_monitor = nc.ring_fix.cascade_postfit_monitor;
    if (nc.ring_fix.cascade_consistency_alpha > 0.0) {
        rf.cascade_consistency_crit = normalUpperQuantile(nc.ring_fix.cascade_consistency_alpha / 2.0);
        log->warn("Network (ring fix): THE CASCADES' INTEGER-CONSISTENCY TEST: a float difference whose fraction over its "
                  "formal sigma exceeds {:.3f} (the standard normal at two-sided {:g}) is refused (cause consistency).",
                  rf.cascade_consistency_crit, nc.ring_fix.cascade_consistency_alpha);
    }
    if (rf.cascade_gate_odds || rf.cascade_settle_test || rf.cascade_postfit_monitor || rf.cascade_consistency_crit > 0.0)
        log->warn("Network (ring fix): THE CASCADES' OWN TESTS, on their links only (the pair untouched): gate {}; wait "
                  "{}; release {}.",
                  rf.cascade_gate_odds ? "the log-odds over the formal sigma at least ln 1e6, no fraction bound"
                                       : "the frozen fraction and odds",
                  rf.cascade_settle_test ? "the settle test against the epoch's other cascade candidates" : "none",
                  rf.cascade_postfit_monitor ? "the post-fit monitor's two t tiers (the fixed rule as fallback)"
                                             : "the fixed 30 mm for 4 epochs");
    if (rf.settle_test)
        log->warn("Network (ring fix): SETTLE TEST: a decision that reaches its persistence count waits while its "
                  "float is still moving: s = (n_if(t) - n_if(t0)) / sqrt(sigma_if(t0)^2 - sigma_if(t)^2) over its run, "
                  "robustly standardized against the same epoch's other candidates, beyond Student's t at {:g} (degrees "
                  "of freedom on the last {} epochs); no test below {} candidates.", kRingFixSettleAlpha,
                  kCrossSectionPoolEpochs, kCrossSectionMin);
    if (rf.postfit_monitor)
        log->warn("Network (ring fix): POST-FIT MONITOR: in place of the fixed {:.3f} m for {} epochs, two robust tests "
                  "of a held link against the other held links of the same epoch: its ionosphere-free post-fit residual, "
                  "and its {}-epoch mean, each as its distance from the median of the held links of its elevation band "
                  "over their median absolute deviation, against Student's t at {:g} with the degrees of freedom "
                  "estimated from the cross-section (fixed at {:g} below {} links, where the fixed rule acts beside it; below {} "
                  "links the fixed rule alone); released at {} "
                  "epochs running (single epoch) or {} (level).", kRingFixMonitorBoundM, kRingFixMonitorEpochs,
                  kRingFixPostfitLevelEpochs, kRingFixPostfitAlpha, kCrossSectionColdNu, kCrossSectionNuMin,
                  kCrossSectionMin, kRingFixPostfitGrossRun, kRingFixPostfitLevelRun);
    rf.sign_min_frac = nc.ring_fix.sign_release_min_frac;
    if (!rf.sign_release) return;
    rf.window.sign.trace = nc.ring_fix.trace_sign;
    if (rf.window.sign.trace) {
        if (rf.window.rx_class.empty()) {   // the window monitor's classes, when it is off
            std::vector<std::string> types;
            for (const NetStation& st : setup.stations)
                types.push_back(setup.sync ? setup.sync->headerOf(st.name).receiver_type : std::string());
            rf.window.rx_class = ringFixWindowRxClasses(types);
        }
        log->warn("Network (ring fix): SIGN TRACE (measure only, nothing released by it, no product changed): "
                  "network_ring_fix_sign.csv, per held link and epoch b, its trailing mean, the band scale and z the "
                  "release reads, and the scales of the same means over the other held links of the station class "
                  "and of the network receiver class ({:g} times the median |mean| over the trailing {:.0f} min, at "
                  "least {} other links, no floor).",
                  kRingFixWindowMadToSigma, kRingFixSignScaleS / 60.0, kRingFixWindowMinOthers);
    }
    log->warn("Network (ring fix): SIGN RELEASE: on every held link the narrow-lane projection of its two post-fit "
              "phase residuals, its trailing {:.0f}-minute mean within the hold ({} rows), z against {:g} times the "
              "median |mean| of the other held links of its elevation band over the trailing {:.0f} min (no scale "
              "with fewer than {} other links); |z| above {:g} at {} consecutive held epochs on a hold decided at a "
              "fraction of {:.2f} or more sets the residual monitor's trip (release cause monitor, form sign).  The "
              "released integers are barred for {:.0f} s; a new decision on them marks the link physical for its "
              "arc.  RINGFIX sign_open, release, bar_end, hold (after_sign) and sign_physical events.",
              kRingFixSignWindowS / 60.0, kRingFixSignMinRows, kRingFixWindowMadToSigma, kRingFixSignScaleS / 60.0,
              kRingFixWindowMinOthers, kRingFixSignZ, kRingFixSignEpochs, rf.sign_min_frac, kRingFixSignBarS);
}

void ringFixArmSlipMask(NetworkRingFix& rf, const NetworkConfig& nc, const std::vector<NetStation>& stations,
                        const std::shared_ptr<spdlog::logger>& log) {
    if (nc.ring_fix.mask_slip_arc.empty()) return;   // simulation only: one arc's slip mask; an unknown station throws
    const std::string& arc = nc.ring_fix.mask_slip_arc;
    const std::string sta = arc.substr(0, arc.find(':'));
    rf.mask_sat = arc.substr(arc.find(':') + 1);
    for (std::size_t i = 0; i < stations.size(); ++i)
        if (stations[i].name == sta) rf.mask_station = static_cast<int>(i);
    if (rf.mask_station < 0)
        throw std::runtime_error("network.ring_fix.mask_slip_arc: no roster station '" + sta + "'.");
    rf.mask_tow = nc.ring_fix.mask_slip_tow;
    rf.mask_n_epochs = nc.ring_fix.mask_slip_epochs;
    log->warn("Network (ring fix): SLIP MASK (simulation only): the producer's slip flags of {} are masked for {} "
              "epoch(s) from TOW {:.0f}: its carried entries are restored after the epoch's slip drains and it is "
              "taken out of the free-epoch latch, the slip funnel and the bridge pends.",
              arc, rf.mask_n_epochs, rf.mask_tow);
}

}  // namespace

// ---- Setup ----

void networkRingFixArm(NetworkRun& run) {
    NetworkRunContext& ctx = run.ctx;
    const NetworkConfig& nc = run.nc;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const std::vector<NetStation>& stations = run.setup.stations;
    const double pl_max_gap_s = ctx.knobs.pl_max_gap_s;
    // ---- End of the bindings ----
    if (!nc.ring_fix.enable) return;
    auto rf = std::make_unique<NetworkRingFix>();
    ringFixArmRule(*rf, nc, pl_max_gap_s, arLatticeArmed(run.config), log);
    ringFixArmTruth(*rf, nc, stations, log);
    ringFixArmDecisionOptions(*rf, nc, log);
    ringFixArmNearNull(*rf, nc, log);
    ringFixArmCascades(*rf, nc, log);
    ringFixArmRehost(*rf, nc, log);
    ringFixArmSlipMask(*rf, nc, stations, log);
    ringFixArmResume(*rf, nc, log);
    ringFixArmWindow(*rf, nc, run.setup, log);
    ringFixArmLock(*rf, nc, log);
    ringFixArmLevel(*rf, nc, log);
    ringFixArmOpenLevel(*rf, nc, log);
    ringFixArmTreeEdge(*rf, nc, ctx.knobs.eq34_row_slip, log);
    ringFixArmSign(*rf, nc, run.setup, log);
    ringFixArmLinkIonoScreen(*rf, nc, ctx.knobs.eq34_row_slip, stations.size(), log);
    ringFixArmWlWindow(*rf, nc, log);
    ctx.carry.ring_fix = std::move(rf);
}

// ---- Before PASS B: the releases and the hold table ----

void networkRingFixHoldEpoch(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    const ChainEpochObs* obs_rec = ep.events.phase_datum.chain.get();
    const RelevelEpochState& relevel = ep.events.slip.relevel;
    // ---- End of the bindings ----
    if (!ctx.carry.ring_fix) return;
    networkRingFixHoldTruth(run, ep);
    const RingFixChainFacts facts = ringFixChainFacts(obs_rec);
    const std::set<net::ArcTuple> latched = ringFixLatchedArcs(relevel);
    const std::vector<RingFixCut> cuts = networkRingFixHoldCuts(run, ep, latched);
    networkRingFixHoldThroughCuts(run, ep, latched, cuts);
    networkRingFixHoldLevelMoves(run, ep);   // no-op without network.ring_fix.level_agreement
    networkRingFixHoldPlantToTree(run, ep, facts);
    networkRingFixHoldToTree(run, ep, facts);
    networkRingFixHoldRoots(run, ep, facts);
    networkRingFixHoldReleases(run, ep, facts, latched);
    networkRingFixHoldTreeEdgeCuts(run, ep, facts);
    networkRingFixHoldCascadeReleases(run, ep, facts, latched, cuts);
    networkRingFixHoldPlant(run, ep);
    networkRingFixHoldInherit(run, ep, facts, latched, cuts);
    networkRingFixHoldTargets(run, ep);
    networkRingFixHoldTable(run);
}

// ---- PASS B: the hold rows ----

void networkRingFixPriors(StationCarryFrame& carry) {
    StationBuild& build = carry.build;
    const NetworkRunContext& ctx = build.ctx;
    const NetworkSetupResult& setup = build.setup;
    const int i = build.i;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    const bool legacy_local_inject = carry.legacy_local_inject;
    const Eigen::VectorXd& x_lin = carry.x_lin;
    std::vector<std::tuple<Eigen::Index, double, double, RowTag>>& inj = carry.inj;
    const auto& stations = setup.stations;
    // This epoch's hold table, built serially before PASS B and only read here; null on every
    // run without the ring fix, so this step is unreachable when off.
    const std::map<std::tuple<int, std::string, std::string>, double>* table =
        ctx.carry.ring_fix ? &ctx.carry.ring_fix->table : nullptr;
    const bool rfix_on = table != nullptr && !table->empty();
    // ---- End of the bindings ----
    if (!(legacy_local_inject && rfix_on)) return;
    const double lam = 1.0 / (kRingFixHoldSigmaM * kRingFixHoldSigmaM);
    for (const auto& [arc, amb_idx] : st.params.amb) {
        const std::string arc_sat = net::satKey(arc.sat);
        const std::string arc_signal = net::signalKey(arc.signal);
        const auto it = table->find(std::make_tuple(i, arc_sat, arc_signal));
        if (it == table->end()) continue;
        ++R.rfix_offered;
        // A tree edge's 1e10 pin is the frame: a second row there would fight it.  The hold epoch takes a link that
        // became a tree edge out of the held set before PASS B (networkRingFixHoldToTree); this is the backstop.
        // Each skip names its arc in this station's own list of its cause (merged serially).
        const auto skip = [&](RingFixRowSkip c, long long& n) {
            ++n;
            R.rfix_skip_arcs[static_cast<std::size_t>(c)].emplace_back(arc_sat, arc_signal);
        };
        if (stations[static_cast<std::size_t>(i)].pinned_amb_targets.count(
                StateKeys::makeAmbiguityKey(arc_sat, arc_signal)) != 0) {
            skip(RingFixRowSkip::TreeEdge, R.rfix_gauge_skipped);
            continue;
        }
        if (amb_idx >= x_lin.size()) { skip(RingFixRowSkip::IndexPastState, R.rfix_no_column_index); continue; }
        const auto hit = h2local.find(amb_idx);
        if (hit == h2local.end() || !std::isfinite(x_lin(amb_idx))) {
            skip(RingFixRowSkip::NoLocalColumn, R.rfix_no_column_local);
            continue;
        }
        const double eta = lam * (it->second - x_lin(amb_idx));
        if (!std::isfinite(eta)) { skip(RingFixRowSkip::NonFiniteRow, R.rfix_no_column_eta); continue; }
        inj.emplace_back(static_cast<Eigen::Index>(hit->second), lam, eta,
                         makeRowTag(ContributionKind::PriorAmbiguityRingHold, arc_sat, arc_signal));
        ++R.rfix_rows;
    }
}

namespace {

/// A hold row's link as the run-end line names it: the row's station and satellite, its signal with the pair (or
/// cascade) it belongs to, and that link's ring at its decision; a row whose link is not found keeps its signal alone.
RingFixNamedLink ringFixRowLink(const NetworkRingFix& rf, int station, const std::string& sat, const std::string& sig) {
    RingFixNamedLink out{station, sat, sig, -1};
    for (auto it = rf.links.lower_bound({station, sat, "", ""});
         it != rf.links.end() && it->first.station == station && it->first.sat == sat; ++it)
        if (it->first.sig1 == sig || it->first.sig2 == sig) {
            out.signals = sig + " of " + it->first.sig1 + "/" + it->first.sig2;
            out.ring = it->second.ring;
            return out;
        }
    for (auto it = rf.cascade_links.lower_bound({station, sat, "", ""});
         it != rf.cascade_links.end() && it->first.station == station && it->first.sat == sat; ++it)
        if (it->first.sig2 == sig) {   // a cascade link keeps no ring of its own
            out.signals = sig + " of cascade " + it->first.sig1 + ">" + it->first.sig2;
            return out;
        }
    return out;
}

}  // namespace

void networkRingFixStationTally(NetworkRunContext& ctx, const std::vector<StationAssembly>& asm_res) {
    if (!ctx.carry.ring_fix) return;
    NetworkRingFix& rf = *ctx.carry.ring_fix;
    RingFixCounters& C = rf.counters;
    for (std::size_t i = 0; i < asm_res.size(); ++i) {
        const StationAssembly& Rc = asm_res[i];
        C.rows_offered         += Rc.rfix_offered;
        C.rows_injected        += Rc.rfix_rows;
        C.rows_gauge_skipped   += Rc.rfix_gauge_skipped;
        C.rows_no_column_index += Rc.rfix_no_column_index;
        C.rows_no_column_local += Rc.rfix_no_column_local;
        C.rows_no_column_eta   += Rc.rfix_no_column_eta;
        for (std::size_t c = 0; c < kRingFixRowSkipCount; ++c)
            for (const auto& [sat, sig] : Rc.rfix_skip_arcs[c])
                C.rows_skipped_links[c].add(ringFixRowLink(rf, static_cast<int>(i), sat, sig));
    }
}

// ---- After the solve: the monitor, the audit and the decisions ----

void networkRingFixDecide(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    const ChainEpochObs* obs_rec = ep.events.phase_datum.chain.get();
    // ---- End of the bindings ----
    if (!ctx.carry.ring_fix || obs_rec == nullptr || !obs_rec->armed) return;
    networkRingFixDecideReports(run, ep);
    const RingFixDecideChain chain = networkRingFixDecideChain(run, ep);
    RingFixDecideReadings readings = networkRingFixDecideReadings(run, ep, chain);
    networkRingFixTruthTree(run, ep, chain, readings);       // simulation only: the tree's links against truth
    const RingFixDecideAudit audit = networkRingFixDecideAudit(run, readings);
    networkRingFixDecideLiveHolds(run, ep, readings, audit);
    networkRingFixWindowMonitor(run, ep, readings, audit);   // window_monitor measures; sign_release trips held links
    networkRingFixLockAlarm(run, ep, readings, audit);       // measure only; no-op without the key
    networkRingFixTreeEdgeTest(run, ep, readings, audit);    // no-op with the test off
    const std::vector<RingFixEvent> decisions = networkRingFixDecideLinks(run, ep, readings);
    const RingFixDecideCascades cascades = networkRingFixDecideCascades(run, ep, chain, audit);
    networkRingFixDecideTrace(run, ep, readings, audit, decisions, cascades);
    networkRingFixLevelAgreement(run, ep, readings);         // no-op without the key
    networkRingFixOpenLevel(run, ep);                        // no-op without the key; before the flags
    networkRingFixDecideSettled(run, ep, chain, readings, cascades);
    networkRingFixOpenLevelRaise(run, ep);                   // no-op without the key; after them
    networkRingFixDecideNearNull(run, ep);
}

// ---- The near-null monitor (an epoch observer) ----

void networkRingFixNearNullMonitor(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTraces& traces = run.traces;
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    // ---- End of the bindings ----
    if (!ctx.carry.ring_fix || !ctx.carry.ring_fix->nn_monitor) return;
    NetworkRingFix& rf = *ctx.carry.ring_fix;
    const auto nameOf = [&](int i) {
        return (i >= 0 && static_cast<std::size_t>(i) < stations.size()) ? stations[static_cast<std::size_t>(i)].name
                                                                           : std::string{};
    };
    const std::vector<RingFixNearNullVerdict> v =
        ringFixNearNullVerdicts(ringFixNearNullInputs(rf), rf.nn_tol_gf_m, rf.nn_max_if_m);
    for (const RingFixNnMonitorEdge& e : ringFixNnMonitorStep(rf.nn_mon, v, t.tow, rf.nn_max_if_m))
        traces.emitEvent(t, "RINGFIX", e.opened ? "nn_monitor_on" : "nn_monitor_off", e.id.sat, nameOf(e.id.station),
                         e.dev_gf_m, std::nullopt, "monitor",
                         fmt::format("sig1={} sig2={} k={} dev_gf={:.3f} dev_if={:.3f}", e.id.sig1, e.id.sig2, e.k,
                                     e.dev_gf_m, e.dev_if_m));
}

// ---- Run-end report ----

int networkRingFixRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // ---- End of the bindings ----
    if (!ctx.carry.ring_fix) return 0;
    const NetworkRingFix& rf = *ctx.carry.ring_fix;
    const RingFixCounters& C = rf.counters;
    long long held_end = 0;
    std::map<int, long long> held_by_ring;
    for (const auto& [id, L] : rf.links)
        if (L.held) { ++held_end; ++held_by_ring[L.ring]; }
    std::string by_ring, first, held_rings;
    for (int r = 0; r < 8; ++r) {
        if (C.decided_by_ring[r] > 0)
            by_ring += fmt::format("{}ring {}: {}", by_ring.empty() ? "" : ", ", r, C.decided_by_ring[r]);
        if (C.first_hold_s[r] >= 0.0)
            first += fmt::format("{}ring {} at TOW {:.0f}", first.empty() ? "" : ", ", r,
                                 std::fmod(C.first_hold_s[r], 604800.0));
    }
    for (const auto& [r, n] : held_by_ring)
        held_rings += fmt::format("{}ring {}: {}", held_rings.empty() ? "" : ", ", r, n);
    std::string released, refused;
    for (std::size_t k = 0; k < kRingFixReleaseCount; ++k) {
        // The resume cause is named only with network.ring_fix.resume_response on: off, the line is unchanged.
        if (static_cast<RingFixRelease>(k) == RingFixRelease::Resume && rf.resume_response == RingFixResumeResponse::Off)
            continue;
        // The earthquake response's cause (network.station_open_response) is named only when it released a hold.
        if (static_cast<RingFixRelease>(k) == RingFixRelease::Opening && C.released[k] == 0) continue;
        released += fmt::format("{}{} {}", k ? ", " : "", ringFixReleaseName(static_cast<RingFixRelease>(k)),
                                C.released[k]);
    }
    for (std::size_t k = 0; k < kRingFixRefuseCount; ++k) {
        const auto c = static_cast<RingFixRefuse>(k);
        if (c == RingFixRefuse::Odds && rf.gate_rule != RingFixGateRule::Odds) continue;
        if (c == RingFixRefuse::Cap && rf.order != RingFixOrder::Certain) continue;
        if (c == RingFixRefuse::WlFraction && !(rf.wl_frac_max > 0.0)) continue;
        if (c == RingFixRefuse::CodeEvent && !(rf.code_event_window_s > 0.0)) continue;
        if (c == RingFixRefuse::Barred && rf.tree_edge_mode != RingFixTreeEdgeMode::Cut && !rf.sign_release) continue;
        if (c == RingFixRefuse::Settle && !rf.settle_test) continue;
        if (c == RingFixRefuse::Neighbours && !rf.link_iono_screen) continue;
        if (c == RingFixRefuse::WlWindow && rf.wl_window.mode != RingFixWlWindowMode::Refuse) continue;
        if (c == RingFixRefuse::Asked && C.refused[k] == 0) continue;   // named only when a question refused a link
        refused += fmt::format("{}{} {}", k ? ", " : "", ringFixRefuseName(c), C.refused[k]);
    }
    long long rel_total = 0;
    for (std::size_t k = 0; k < kRingFixReleaseCount; ++k) rel_total += C.released[k];
    const long long rows_no_column = C.rows_no_column_index + C.rows_no_column_local + C.rows_no_column_eta;
    const bool rows_closed = C.rows_offered == C.rows_injected + C.rows_gauge_skipped + rows_no_column;
    log->warn("Network (ring fix, rule {}): {} link(s) decided over {} decision epoch(s) ({}); first hold by "
              "ring: {}; held at the end {} ({}); {} held link-epoch(s); {} hold-table hit(s): {} hold row(s) "
              "folded, {} skipped on a tree edge, {} without a column ({} index past the state, {} not a column of "
              "the epoch, {} a non-finite row; {}).",
              ringFixRuleName(rf.rule), C.decided, C.epochs_decided,
              by_ring.empty() ? "none" : by_ring, first.empty() ? "none" : first, held_end,
              held_rings.empty() ? "none" : held_rings, C.held_link_epochs, C.rows_offered, C.rows_injected,
              C.rows_gauge_skipped, rows_no_column, C.rows_no_column_index, C.rows_no_column_local,
              C.rows_no_column_eta, rows_closed ? "CLOSED" : "OPEN: the sum differs");
    if (C.withheld_links_kept > 0)
        log->info("Network (ring fix): epochs without a stored solution: {} unbroken run(s) of a link kept over one "
                  "(link-epochs).", C.withheld_links_kept);
    // The links behind the hold rows that never reached the solve, by cause; only when any.
    std::vector<std::string> station_names;
    station_names.reserve(v.setup.stations.size());
    for (const NetStation& st : v.setup.stations) station_names.push_back(st.name);
    const auto linkText = [&](const RingFixNamedLink& l) { return ringFixNamedLinkText(l, station_names); };
    if (C.rows_gauge_skipped + rows_no_column > 0) {
        std::string by_cause;
        for (std::size_t k = 0; k < kRingFixRowSkipCount; ++k) {
            const BoundedTally<RingFixNamedLink>& t = C.rows_skipped_links[k];
            if (t.empty()) continue;
            by_cause += fmt::format("{}{} {}: {}", by_cause.empty() ? "" : "; ",
                                    ringFixRowSkipName(static_cast<RingFixRowSkip>(k)), t.total(), t.text(linkText));
        }
        log->warn("Network (ring fix, hold rows not folded): {}.", by_cause);
    }
    // A link that became a tree edge left the held set without a release (the chain pins it).
    const std::string to_tree = C.to_tree > 0 ? fmt::format(" + to tree {}", C.to_tree) : std::string();
    // An open suspension (network.ring_fix.resume_response "revalidate") is neither held nor released.
    const long long suspended_end = ringFixActiveCrossings(rf);
    const std::string suspended = suspended_end > 0 ? fmt::format(" + suspended {}", suspended_end) : std::string();
    log->warn("Network (ring fix): released {} ({}); {} carried entr(ies) re-opened by the release; "
              "decided {} = released {}{} + held {}{}: {}.  Refused link-epochs: {} (not_candidate: under the "
              "order ring a link nearer the root is not held, under the order certain the link has no float).",
              rel_total, released, C.carry_reopened, C.decided, rel_total, to_tree, held_end, suspended,
              C.decided == rel_total + C.to_tree + held_end + suspended_end ? "closed" : "NOT CLOSED", refused);
    if (rf.resume_response != RingFixResumeResponse::Off) {
        const auto byClass = [&](const char* what, const long long* n) {
            return fmt::format("{} {} (shifted {}, unmeasured {})", what,
                               n[static_cast<std::size_t>(RingFixResumeClass::Shifted)]
                                   + n[static_cast<std::size_t>(RingFixResumeClass::Unmeasured)],
                               n[static_cast<std::size_t>(RingFixResumeClass::Shifted)],
                               n[static_cast<std::size_t>(RingFixResumeClass::Unmeasured)]);
        };
        long long susp = 0, closed = 0;
        for (std::size_t k = 0; k < kRingFixResumeClassCount; ++k) {
            susp += C.resume_suspended[k];
            closed += C.resume_revalidated[k] + C.resume_contradicted[k] + C.resume_expired[k] + C.resume_ended[k];
        }
        const std::string tail =
            rf.resume_response == RingFixResumeResponse::Release
                ? byClass("released", C.resume_released)
                : fmt::format("{}; of them {}, {}, {}, {}; open at the end {}: {}", byClass("suspended", C.resume_suspended),
                              byClass("held again", C.resume_revalidated),
                              byClass("contradicted", C.resume_contradicted), byClass("expired", C.resume_expired),
                              byClass("ended", C.resume_ended), suspended_end,
                              susp == closed + suspended_end ? "closed" : "NOT CLOSED");
        log->warn("Network (ring fix, resume response {}): {} clean resumption(s) on held links kept; {}; {} at a missing "
                  "carry; the first links: {}.",
                  ringFixResumeResponseName(rf.resume_response), C.resume_kept_clean, tail, C.resume_fresh,
                  C.resume_links.text(linkText));
    }
    if (rf.network_stop_s > 0.0)
        log->warn("Network (ring fix, stop of the whole network): {}", ringFixStopRunEndText(rf.network_stop_s, rf.stop, rf.network_stop_test_level, rf.stop_pending.size(), rf.network_stop_test_stations));
    if (rf.tree_edge_mode != RingFixTreeEdgeMode::Off) {
        const RingFixTreeEdgeTest& T = rf.tree_edge;
        long long standing = 0;
        for (const auto& [edge, L] : T.edges) standing += L.flagged ? 1 : 0;
        log->warn("Network (ring fix, tree-edge test {}): {} sampled epoch(s), {} edge-epoch(s) scored with {} or more "
                  "crossing chords; flags raised {} = cleared {} + standing at the end {}: {}; the first edges flagged: {}; "
                  "the test's own time {:.0f} ms ({:.2f} ms per sampled epoch).",
                  ringFixTreeEdgeModeName(rf.tree_edge_mode), T.sampled, T.scored, kRingFixTreeEdgeMinChords, T.flags,
                  T.clears, standing, T.flags == T.clears + standing ? "closed" : "NOT CLOSED",
                  T.flagged_links.text(linkText), T.score_ms, T.sampled > 0 ? T.score_ms / T.sampled : 0.0);
        if (rf.tree_edge_mode == RingFixTreeEdgeMode::Cut) {
            const long long pending = static_cast<long long>(T.requests.size());
            std::string by_hour;
            for (const auto& [group, hours] : T.cuts_by_hour) {
                std::string h;
                for (const auto& [hour, n] : hours) h += fmt::format("{}h{} {}", h.empty() ? "" : ", ", hour + 1, n);
                by_hour += fmt::format("{}{} ({})", by_hour.empty() ? "" : "; ", group, h);
            }
            log->warn("Network (ring fix, tree-edge test cut): cuts requested {} = de-seated {} + released in place {} "
                      "+ gone before the election {} + pending at the end {}: {}; by family and hour: {}; the cut links "
                      "seen again as a chord {}, decided again {} (at the barred integers {}, at others {}; "
                      "simulation: right {}, wrong {}); barred refusals {}; the first edges cut: {}.",
                      T.requested, T.deseated, T.in_place, T.gone, pending,
                      T.requested == T.deseated + T.in_place + T.gone + pending ? "closed" : "NOT CLOSED",
                      by_hour.empty() ? "none" : by_hour, T.returned, T.decided_same + T.decided_new, T.decided_same,
                      T.decided_new, T.decided_right, T.decided_wrong,
                      C.refused[static_cast<std::size_t>(RingFixRefuse::Barred)], T.cut_links.text(linkText));
        }
    }
    if (rf.window_monitor) {
        const RingFixWindowMonitor& Wm = rf.window;
        std::string forms;
        long long open_end = 0;
        for (const auto& [id, L] : Wm.links)
            for (bool b : L.open) open_end += b ? 1 : 0;
        long long opened = 0, closed = 0;
        for (std::size_t f = 0; f < kRingFixWindowFormCount; ++f) {
            forms += fmt::format("{}{} {}/{}", forms.empty() ? "" : ", ",
                                 ringFixWindowFormName(static_cast<RingFixWindowForm>(f)), Wm.opened[f], Wm.closed[f]);
            opened += Wm.opened[f];
            closed += Wm.closed[f];
        }
        log->warn("Network (ring fix, window monitor, measure only): {} held link-epochs watched, {} with a residual; "
                  "scaled sums formed {} (station class) and {} (network class), unscaled {} and {}; episodes opened / "
                  "closed by form: {}; opened {} = closed {} + open at the end {}: {}.",
                  Wm.link_epochs, Wm.with_residual, Wm.formed[0], Wm.formed[1], Wm.unscaled[0], Wm.unscaled[1], forms,
                  opened, closed, open_end, opened == closed + open_end ? "closed" : "NOT CLOSED");
    }
    if (rf.lock_alarm) {
        const RingFixLockAlarm& La = rf.lock;
        if (La.epochs_locked > 0)
            log->warn("Network (ring fix, lock alarm, measure only): {}", ringFixLockRunEndText(La));
        else
            log->info("Network (ring fix, lock alarm, measure only): {}", ringFixLockRunEndText(La));
        if (La.sat_epochs_read == 0)
            log->warn("Network (ring fix, lock alarm): armed and read NOTHING (no satellite had {} float links at any "
                      "epoch; standing invariant 4).", kRingFixLockMinLinks);
    }
    if (rf.level.on) {
        log->warn("Network (ring fix, level agreement): {}", ringFixLevelRunEndText(rf.level));
        if (rf.level.counters.sat_epochs == 0)
            log->warn("Network (ring fix, level agreement): armed and read NOTHING (standing invariant 4).");
    }
    if (rf.open_level.on) log->warn("Network (ring fix, open levels): {}", ringFixOpenLevelRunEndText(rf.open_level));
    if (rf.settle_test) {
        const RingFixSettle& St = rf.settle;
        log->info("Network (ring fix, settle test): {} decision(s) tested against the epoch's candidates (alpha {:g}); "
                  "{} held while the float moved ({} of links released earlier), largest v {:.1f} MAD; {} without a "
                  "usable cross-section (decided as without the test).", St.tested, kRingFixSettleAlpha, St.held,
                  St.held_after_release, St.max_v, St.untested);
        if (St.tested + St.untested == 0)
            log->warn("Network (ring fix, settle test): armed and tested NOTHING (standing invariant 4).");
    }
    ringFixWlWindowRunEnd(rf, log);
    if (rf.postfit_monitor) {
        const RingFixPostfitMonitor& M = rf.postfit;
        std::string course;
        for (const auto& [t, n1, c1, nl, cl] : M.course)
            course += fmt::format("{}{:.0f} s: nu {:.1f} crit {:.1f} / nu {:.1f} crit {:.1f}", course.empty() ? "" : ", ",
                                  t - rf.t0_s, n1, c1, nl, cl);
        log->info("Network (ring fix, post-fit monitor): {} held link-epoch(s) with a residual; tested {} (single epoch) "
                  "and {} (level); {} in epochs without a usable cross-section ({} under the fixed rule); {} epoch(s) "
                  "on the cold tail (nu {:g}); trips by the t test {} (single epoch, largest {:.1f} MAD) and {} (level, "
                  "largest {:.1f} MAD), by the fixed rule as the small-cross-section fallback {}; the tails' course "
                  "(single epoch / level) from the run's start: {}.",
                  M.link_epochs, M.tested_gross, M.tested_level, M.no_cross, M.fallback_link_epochs, M.cold_epochs,
                  kCrossSectionColdNu, M.trips_gross, M.max_v_gross, M.trips_level, M.max_v_level, M.trips_fallback,
                  course.empty() ? "none" : course);
        std::vector<std::pair<long long, int>> by_station;
        for (const auto& [sta, n] : M.named_by_station) by_station.emplace_back(n, sta);
        std::sort(by_station.rbegin(), by_station.rend());
        std::string named_text;
        for (std::size_t k = 0; k < by_station.size() && k < 6; ++k) {
            const int sta = by_station[k].second;
            const std::string nm = (sta >= 0 && static_cast<std::size_t>(sta) < v.setup.stations.size())
                                       ? v.setup.stations[static_cast<std::size_t>(sta)].name : std::to_string(sta);
            named_text += fmt::format("{}{} {}", named_text.empty() ? "" : ", ", nm, by_station[k].first);
        }
        log->info("Network (ring fix, post-fit monitor): station events (a level shared by a station's held links, "
                  "the station's median against the other stations' under the same test): {} station-epoch(s) named, "
                  "at {} station(s){}{}; {} level test(s) read the level less the station's common part.",
                  M.station_named, M.named_by_station.size(), named_text.empty() ? "" : ": ", named_text,
                  M.tested_level_c);
        if (M.tested_gross == 0)
            log->warn("Network (ring fix, post-fit monitor): armed and tested NOTHING: no epoch had a usable "
                      "cross-section of held links (standing invariant 4).");
    }
    if (rf.sign_release) {
        const RingFixSignMonitor& S = rf.window.sign;
        long long in_bar = 0, pending = 0, physical_now = 0;
        for (const auto& [id, L] : rf.links) {
            in_bar += L.sign_bar ? 1 : 0;
            pending += L.sign_pending ? 1 : 0;
            physical_now += L.sign_physical ? 1 : 0;
        }
        log->warn("Network (ring fix, sign release, limit {:.2f}): {} held link-epoch(s) watched, b formed on {}, the "
                  "mean on {}, z on {}; episodes {} = tripped {} + below the limit {} + physical {}: {}; monitor "
                  "releases by trigger: sign {}, residual {}; bars ended {} (in force at the end {}), held "
                  "link-epochs on other integers inside a bar {}, barred refusals {}; decided again {} (on the "
                  "released integers {}, marked physical; on others {}; still to come {}); physical marks ended with "
                  "the arc {} (in force at the end {}); bars followed through a cut {}, dropped at an unknown step {}; "
                  "the first links released: {}; the first marked physical: {}; the statistic's own time {:.0f} ms.",
                  rf.sign_min_frac, S.link_epochs, S.with_b, S.formed, S.with_z, S.opened, S.tripped, S.below_limit,
                  S.physical, S.opened == S.tripped + S.below_limit + S.physical ? "closed" : "NOT CLOSED", S.released,
                  S.released_residual, S.bars_ended, in_bar, S.held_in_bar,
                  C.refused[static_cast<std::size_t>(RingFixRefuse::Barred)], S.after_same + S.after_other,
                  S.after_same, S.after_other, pending, S.physical_ended, physical_now, C.bars_followed,
                  C.bars_dropped, S.released_links.text(linkText), S.physical_links.text(linkText), S.time_ms);
    }
    // The first links refused by each cause; one line per cause that refused any.
    for (std::size_t k = 0; k < kRingFixRefuseCount; ++k) {
        const BoundedTally<RingFixNamedLink>& t = C.refused_links[k];
        if (t.empty()) continue;
        log->warn("Network (ring fix, refused links): {} {} link-epoch(s), the first links: {}.",
                  ringFixRefuseName(static_cast<RingFixRefuse>(k)), t.total(), t.text(linkText));
    }
    if (C.cuts > 0 || C.to_tree > 0 || C.inherited > 0 || C.root_kept > 0)
        log->warn("Network (ring fix, the chain's events): {} cut(s) on a band, {} with a known step ({} of 0); {} held "
                  "link(s) re-expressed, {} released across an unknown step; {} became tree edges; {} old host(s) "
                  "inherited; {} kept through a pinned root handover; {} stamp rebase(s) after a cut's erase.",
                  C.cuts, C.cuts_known, C.cuts_known_zero, C.reexpressed, C.cut_released, C.to_tree, C.inherited,
                  C.root_kept, C.stamps_rebased);
    if (C.cuts > 0 || rf.held_first)
        log->warn("Network (ring fix, cuts by kind): {} held first ({} with a step of 0), {} other known, {} unknown; "
                  "{} re-attachment(s) through a held link kept {} held link(s); {} usable held link(s) released "
                  "across an unknown step; {} cut(s) with a nested release; {} carried entr(ies) re-opened to the "
                  "release floor of {:g} m^2.{}",
                  C.cuts_held_first, C.cuts_held_first_zero, C.cuts_known - std::min(C.cuts_known, C.cuts_held_first),
                  C.cuts - C.cuts_known, C.reattached, C.held_first_kept, C.cut_released_usable, C.cuts_nested,
                  C.release_floored, kRingFixReleaseFloorM2,
                  rf.held_first ? " Held first ARMED (network.ring_fix.held_first)." : "");
    if (rf.settled_flags_on)
        log->warn("Network (ring fix, settled flags): {} satellite-signal-epochs of held families flagged settled, "
                  "{} not; {} flips between consecutive epochs.{}",
                  C.settled_signal_epochs, C.unsettled_signal_epochs, C.settled_flips,
                  (rf.settled_largest ? fmt::format("  Rule largest: {} change(s) of identity, {} satellite(s) changed "
                                                    "side at them.", C.settled_identity_changes,
                                                    C.settled_side_changes)
                                      : std::string())
                      + (rf.settled_wait > 0 ? fmt::format("  Wait of {} emission(s): {} satellite-signal-epochs in "
                                                           "the set held back before the raise.", rf.settled_wait,
                                                           C.settled_wait_held)
                                             : std::string()));
    if (rf.reattach)
        log->warn("Network (ring fix, re-attachment of untied satellites): {} move(s) requested; {} band-move(s) "
                  "applied, {} missed; past the {:.0f} s dwell without a move: {} satellite-epoch(s) with fewer than "
                  "{} candidates, {} whose candidates disagree, {} whose candidates converge (offsets below {:.2f} and "
                  "{:.2f} cycle), {} within a {:.0f} s hold-off; moved satellites flagged within {:.0f} s: {}, not: {}.",
                  C.untied_requests, C.untied_applied, C.untied_missed, kRingFixReattachDwellS, C.untied_few,
                  kRingFixReattachMinLinks, C.untied_spread, C.untied_converging, kRingFixReattachMinOffsetIfCyc,
                  kRingFixReattachMinOffsetWlCyc, C.untied_held_off, kRingFixReattachHoldoffS, kRingFixReattachWatchS,
                  C.untied_flagged_after, C.untied_unflagged_after);
    if (rf.nn_guard)
        log->warn("Network (ring fix, near-null guard): {} held chord-epoch(s) checked; {} flagged (a deviation fitting k "
                  "near-null steps within {:.2f} m, ionosphere-free within {:.2f} m), {} refused for the ionosphere-free "
                  "deviation; {} pair(s) moved by -k {}, {} of them by one step; {} chord(s) released for a second "
                  "flag; {} carried entr(ies) re-opened.",
                  C.nn_link_checks, C.nn_flagged, rf.nn_tol_gf_m, rf.nn_max_if_m, C.nn_refused_if, C.nn_moves,
                  rf.nn_families.empty() ? "(3, 4)" : "their family's pair", C.nn_moves_one, C.nn_releases, C.nn_reopened);
    if (rf.nn_monitor) {
        const RingFixNnMonitor& M = rf.nn_mon;
        std::vector<std::pair<RingFixLinkId, RingFixNnMonitorLink>> rows(M.links.begin(), M.links.end());
        rows.erase(std::remove_if(rows.begin(), rows.end(), [](const auto& r) { return r.second.epochs == 0; }), rows.end());
        std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second.epochs > b.second.epochs; });
        log->warn("Network (ring fix, near-null monitor): {} held chord-epoch(s) with a signature, {} at a whole step "
                  "(ionosphere-free within {:.2f} m); {} chord(s) ever at a step; the chords with the most step epochs "
                  "follow (measure-only: nothing moved or released).",
                  M.checks, M.steps, rf.nn_max_if_m, rows.size());
        const auto& names = v.setup.stations;
        for (std::size_t i = 0; i < rows.size() && i < 20; ++i) {
            const auto& [id, L] = rows[i];
            const std::string name = (id.station >= 0 && static_cast<std::size_t>(id.station) < names.size())
                                         ? names[static_cast<std::size_t>(id.station)].name : std::string("?");
            log->warn("   {}-{} {}/{}: {} step epoch(s) in {} episode(s), k {}, mean geometry-free {:+.3f} m, "
                      "ionosphere-free {:+.3f} m, tow {:.0f} to {:.0f}",
                      name, id.sat, id.sig1, id.sig2, L.epochs, L.episodes, L.k,
                      L.sum_gf_m / static_cast<double>(L.epochs), L.sum_if_m / static_cast<double>(L.epochs),
                      L.first_tow, L.last_tow);
        }
    }
    if (rf.entryGapChecked())
        log->warn("Network (ring fix, entry re-validation): {} cut(s) on a band whose entry link was a usable held link; "
                  "{} taken as a known step; {} refused: {} with the held pair not measured across a gap, {} shifted "
                  "across it, {} for the near-null signature (their steps unknown, the crossing links released).",
                  C.entry_checked, C.entry_known, C.entry_checked - std::min(C.entry_checked, C.entry_known),
                  C.entry_refused_unchecked, C.entry_refused_shifted, C.entry_refused_signature);
    if (rf.entryGapChecked() && rf.rehost_keep_carry)
        log->warn("Network (ring fix, entry re-validation of kept re-hosts): {} re-host(s) onto a usable held link "
                  "checked (per band); {} kept at a step of 0; {} refused: {} with the held pair not measured across a "
                  "gap, {} shifted across it, {} for the near-null signature (released as without the option).",
                  C.keep_checked, C.keep_known, C.keep_checked - std::min(C.keep_checked, C.keep_known),
                  C.keep_refused_unchecked, C.keep_refused_shifted, C.keep_refused_signature);
    for (const RingFixCascade& c : rf.cascades) {
        const auto it = rf.cascade_counters.find(c.name);
        const RingFixCascadeCounters CC = it != rf.cascade_counters.end() ? it->second : RingFixCascadeCounters{};
        std::string rel;
        long long rel_n = 0;
        for (const auto& [cause, n] : CC.released) {
            rel += fmt::format("{}{} {}", rel.empty() ? "" : ", ", cause, n);
            rel_n += n;
        }
        log->warn("Network (ring fix, cascade {} against {}): decided {}; held link-epochs {}; released {}{}; to the "
                  "tree {}; refused link-epochs: fraction {}, odds {}, persistence {}, no float {}.{}{}{}{}",
                  c.name, c.ref, CC.decided, CC.held_link_epochs, rel_n, rel.empty() ? std::string() : " (" + rel + ")",
                  CC.to_tree, CC.refused_fraction, CC.refused_odds, CC.refused_persist, CC.refused_no_float,
                  rf.truth ? fmt::format("  Truth: held link-epochs right {}, WRONG {}; decisions WRONG {}.",
                                         CC.truth_right, CC.truth_wrong, CC.decided_truth_wrong)
                           : std::string(),
                  rf.cascade_tree ? fmt::format("  Tree on the pair's forest: {} tree edge-epochs of {}, {} on the "
                                                "pair's tree edges, {} on links the pair holds, {} otherwise.",
                                                CC.tree_edges, c.s3, CC.tree_pair, CC.tree_held, CC.tree_other)
                                  : std::string(),
                  rf.cascade_log ? fmt::format("  Log mode: {} would-hold link-epochs, none held{}.", CC.would_hold,
                                               rf.truth ? fmt::format(" (truth: WRONG {})", CC.would_truth_wrong)
                                                        : std::string())
                                 : std::string(),
                  rf.cascade_rehost_keep
                      ? fmt::format("  Re-hosts of {} onto held links: {} kept at the held integer, {} released off "
                                    "it, {} released for another cause.", c.s3, CC.rehost_kept, CC.rehost_off_integer,
                                    CC.rehost_not_kept)
                      : std::string());
        // The cascades' tests (network.ring_fix.cascade_gate, _settle_test, _postfit_monitor, _consistency_alpha).
        if (rf.cascade_gate_odds || rf.cascade_settle_test || rf.cascade_postfit_monitor || rf.cascade_consistency_crit > 0.0)
            log->warn("Network (ring fix, cascade {} tests): gate {}; settle test {} decision(s) waited (tested {}, "
                      "untested {}, largest v {:.2f}); release by the monitor: t single-epoch {}, t level {}, fixed rule "
                      "{} (link-epochs in the t test {}, in an epoch without its cross-section {}); integer-consistency "
                      "refusals {} (critical |frac|/sigma {:.3f}).",
                      c.name, rf.cascade_gate_odds ? "odds (no fraction bound)" : "frozen", CC.refused_settle,
                      rf.cascade_settle.tested, rf.cascade_settle.untested, rf.cascade_settle.max_v,
                      CC.monitor_trips_gross, CC.monitor_trips_level, CC.monitor_trips_fixed,
                      rf.cascade_postfit.link_epochs, rf.cascade_postfit.no_cross, CC.refused_consistency,
                      rf.cascade_consistency_crit);
        if (CC.refused_asked > 0)
            log->info("Network (ring fix, cascade {}): {} link-epoch(s) refused because a question stood at the station "
                      "(network.station_verdict_ask).", c.name, CC.refused_asked);
        if (rf.cascade_cut_certify)
            log->warn("Network (ring fix, cascade {} cut certification): {} cut(s) with crossing held links tested; {} "
                      "certified, {} link(s) held again at their integers; not certified: {} with fewer than two links "
                      "read, {} below the odds level, {} with the links disagreeing.{}",
                      c.name, CC.cut_cert_cuts, CC.cut_cert_certified, CC.cut_cert_relinked, CC.cut_cert_few,
                      CC.cut_cert_odds, CC.cut_cert_consistency,
                      rf.truth ? fmt::format("  Truth: links held again WRONG {}.", CC.cut_cert_truth_wrong)
                               : std::string());
    }
    if (rf.rehost_keep_carry)
        log->warn("Network (ring fix, re-hosts onto held links): {} kept with their carries (the new host's carry on "
                  "the held integer); {} released because that carry was 1e-4 cycle or more off the held integer (a "
                  "link decided the epoch before); {} released for another cause (no carry at the new host, an "
                  "unknown draft step).",
                  C.rehost_kept, C.rehost_off_integer, C.rehost_not_kept);
    if (!rf.pairs.empty()) {
        // Each listed pair with the link-epochs it was considered at, and the families left out by name;
        // a listed pair that matched no chord gets a warning of its own.
        std::string considered;
        std::vector<std::string> unmatched;
        for (const auto& [sys, s1, s2] : rf.pairs) {
            const std::string fam = sys + ":" + s1 + "/" + s2;
            const auto it = C.pair_link_epochs.find(fam);
            const long long n = it != C.pair_link_epochs.end() ? it->second : 0;
            considered += fmt::format("{}{} {}", considered.empty() ? "" : ", ", fam, n);
            if (n == 0) unmatched.push_back(fam);
        }
        log->warn("Network (ring fix, pairs): {} chord link-epoch(s) of other pair families were not considered "
                  "({}); considered by listed pair: {}.",
                  C.excluded_link_epochs, C.excluded_families.text([](const std::string& f) { return f; }), considered);
        for (const std::string& fam : unmatched)
            log->warn("Network (ring fix, pairs): the listed pair {} matched no chord link-epoch over the run: no "
                      "station tracked it as a chord of a pair family, or its signals are read under another family "
                      "(a member signal under its identity's).", fam);
    }
    if (rf.mask_station >= 0)
        log->warn("Network (ring fix, slip mask, simulation only): {} masked epoch(s); {} latch, funnel or pend entr(ies) "
                  "removed; {} carried entr(ies) the drains had changed restored.",
                  C.mask_epochs, C.mask_keys_removed, C.mask_carries_restored);
    if (rf.rule == RingFixRule::Log)
        log->warn("Network (ring fix, log rule): the frozen rule would have decided {} link(s) at {} link-epoch(s), "
                  "{} of them with integers other than the link's first{}; nothing was held.",
                  C.log_links, C.log_link_epochs, C.log_changed,
                  rf.truth ? fmt::format("; against truth {} right, {} WRONG", C.log_truth_right, C.log_truth_wrong)
                           : std::string());
    if (rf.oracle_until_s > 0.0)
        log->warn("Network (ring fix, oracle phase of {:.0f} s): {} link(s) held at their true integers, {} held "
                  "integer(s) set again, {} hold(s) put off to the next epoch (released, latched, re-levelled or "
                  "cut in the epoch).", rf.oracle_until_s, C.oracle_decided, C.oracle_corrected, C.oracle_waited);
    if (rf.truth)
        log->warn("Network (ring fix truth audit, each held link by itself): held link-epochs right {}, WRONG {}, without "
                  "a true integer {}; decisions WRONG {}; {} branch(es) started without a wind-up row; {} of the WRONG named "
                  "on a tie{}.",
                  C.truth_right, C.truth_wrong, C.truth_none, C.decided_truth_wrong, rf.truth->arcs_without_windup, C.truth_tied,
                  C.truth_file_checked > 0
                      ? fmt::format("; against the audit file {} chord-band-epochs compared, {} differ",
                                    C.truth_file_checked, C.truth_file_mismatch)
                      : std::string());
    if (rf.truth) {
        std::vector<std::string> names;
        for (const NetStation& s : v.setup.stations) names.push_back(s.name);
        log->warn("{}", ringFixTruthTreeLine(rf, names));
    }
    if (rf.audit.empty())
        log->warn("Network (ring fix audit): no audit file; nothing was compared against truth.");
    else
        log->warn("Network (ring fix audit, '{}'): decisions right {}, WRONG {}; held link-epochs right {}, "
                  "WRONG {}, not listed {}.",
                  rf.audit_file, C.decided_right, C.decided_wrong, C.audit_right, C.audit_wrong,
                  C.audit_unlisted);
    return 0;
}

} // namespace GnssProcessor
