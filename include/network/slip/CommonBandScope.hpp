#pragma once
/**
 * @file CommonBandScope.hpp
 * @brief Common-band slip scope: on a cycle slip, free only the bands the
 *        evidence implicates (`network.cycle_slip.common_band_scope`).
 *
 * ### Problem
 *
 * On a triple-frequency arc, a slip on one band moves every Melbourne-Wübbena
 * (MW) pair that contains the band. An L5 slip fires the (1,5) and (2,5) pairs
 * and leaves (1,2) silent. Each firing pair's drain refloats both of its bands,
 * so the per-epoch union is all three. (A drain is one of the serial PASS A
 * stages in network/slip/PassASlipDrains.hpp that applies a slip response. To refloat a band is to give up its
 * carried ambiguity: the leveling vehicle folds no prior this epoch, the float vehicle one of birth variance or more.)
 * That all-band free leaves a mean ambiguity-level error of 0.45 to 0.65 cycles
 * from 14 to 45 epochs after the slip (at low elevation, with the slant
 * ionosphere shifted by -0.08 m), for a slip that touched one band. Most slips
 * fire two pairs (about 2.2 admissions per detection row on the storm test data,
 * a 6-hour simulated 60-station data set with about 2,500 injected slips), so
 * most unscoped responses are all-band.
 *
 * ### Rule
 *
 * Per (station, satellite, epoch), over the tracked phase bands B:
 *
 *  - An MW pair is silent iff the detector processed a sample for it this epoch
 *    (@c MwSlipDetector::getEpochPairStatus), the arc's sample count at that
 *    sample reached `common_band_min_arc_epochs`, and it did not flag. "Did not
 *    flag" means there is no @c MwSlipResult for the pair, admitted or dropped
 *    (a dropped flag is still not silence). Immature and unprocessed pairs are
 *    not silent.
 *
 *    This is the detection-grade question, not the cleanliness-grade one.
 *    @c getEpochCleanPairs requires 3σ <= 0.7·λ_WL (λ_WL is the wide-lane
 *    wavelength), which a pair with a short wide-lane wavelength cannot meet on
 *    noisy data however quiet it is. In a 60-station simulation the MW scatter
 *    (median-absolute-deviation σ, p50) was 0.414 m on L1C+L2W against that
 *    pair's 0.201 m bar. That set names only the extra-wide pairs, so a rule
 *    built on it never engages on a single-band slip. The cleanliness set is
 *    unchanged for its TurboEdit consumer.
 *
 *  - A silence carries its own threshold (@ref GnssProcessor::CommonBandProcessed::thresh_wl "CommonBandProcessed::thresh_wl").
 *    A pair whose gate stood at 8 wide-lane (WL) cycles did not exclude a
 *    6-cycle slip; it could not have seen one. Such silences are counted
 *    (@ref GnssProcessor::CommonBandVerdict::weak_silence "CommonBandVerdict::weak_silence") and still allowed to exonerate, so
 *    the cost of trusting them is measured.
 *
 *  - A silent pair whose ionosphere-free time-difference (IF-TD) pair flagged
 *    this epoch cannot exonerate (the IF-TD veto). This covers the equal-count
 *    case: L1 and L2 slipping by the same integer leave MW(1,2) silent while the
 *    iono-free combination moves 0.107 m per cycle. By default the IF-TD detector forms one pair per satellite
 *    (`network.cycle_slip.if_phase_td_pairs = first`: L1C+L2W on GPS), so the veto reaches only that pair. `all`
 *    puts an IF-TD pair behind every MW pair, but the veto looks for it under the MW detector's order of the two
 *    names and misses a pair the IF-TD detector names the other way (Galileo MW L7Q+L5Q, IF-TD L5Q+L7Q).
 *    Under `first`, an L1C+L5Q slip of nearly equal counts leaves MW(L1C+L5Q)
 *    silent with no IF-TD pair behind it, and the verdict frees L2W, the one
 *    band that did not slip.
 *
 *  - Reference-arc clause (`common_band_ref_arc`, default off). The veto can
 *    fire only where the pooled IF-TD test can flag. On the chain's reference
 *    satellite the double difference (dd) is 0 by construction, so
 *    `|dd - med| > thr` does not respond to a slip however large. With the
 *    clause armed, such a pair is untested
 *    (@ref GnssProcessor::CommonBandEvidence::iftd_untested "CommonBandEvidence::iftd_untested") rather than silent. It is refused
 *    as an exonerator in the same way as `immature` and `lli_shadow` pairs:
 *    counted in @ref GnssProcessor::CommonBandVerdict::iftd_ref_arc "CommonBandVerdict::iftd_ref_arc", named
 *    `iftd(<pair>)=ref_arc` (inline when the refusal branch reaches it,
 *    otherwise in the basis tail, as the flagged set is named), and never listed as `iftd(<pair>)silent` (its MW token
 *    still reads `mw(<pair>)silent(...)`). Without the clause, an equal-count L1C+L5X slip on a
 *    satellite that is the reference of both L5 chains narrows to the innocent
 *    band L2W under both `first` and `all`, while the same slip on a
 *    non-reference satellite is vetoed under `all`. Cost: a single-band L1 slip on a
 *    reference arc also loses its narrowing, because its only silent pair is
 *    now untested.
 *
 *  - LLI shadow. A pair is not silent (it is treated as immature) at any epoch
 *    where one of its bands carried a receiver loss-of-lock indicator (LLI) bit
 *    at the previous epoch (@ref GnssProcessor::CommonBandProcessed::lli_shadow "CommonBandProcessed::lli_shadow", exported by
 *    @c MwSlipDetector::getEpochPairStatus). The uncombined LLI policy (@c MwSlipDetector::preserveArcsOnLli_)
 *    schedules the ambiguity resets and skips the satellite's samples while preserving the MW arc,
 *    so the count runs through the flagged epoch and the first sample after it
 *    looks mature, although the pair saw nothing at the epoch the receiver
 *    declared broken. A band-common slip does not move the wide lane in any
 *    case. On the storm test data every spurious `keep` verdict came one epoch
 *    after an LLI, on a pair containing the flagged band. The rule is
 *    band-scoped: a pair of two unflagged bands is unaffected by the receiver's
 *    report and may still exonerate, which keeps the correct late narrowings
 *    (the flagged band is re-implicated one epoch later).
 *
 *  - A band carrying a loss-of-lock flag is implicated regardless.
 *
 *  - `exonerated(b) ⇔ no LLI on b ∧ ∃ silent, un-vetoed pair p ∋ b`, and
 *    `implicated = B \ exonerated`.
 *
 * In this rule narrowing requires positive exoneration. Three fallbacks keep the unscoped response (free every band
 * any drain would have freed): no MW pair fired; nothing was exonerated; or `implicated` came out empty although a
 * pair fired (inconsistent evidence, e.g. (1,2) firing alone while (1,5) and (2,5) are both silent). The anchor
 * clause (@c CommonBandOutcome::AnchorColocate) also keeps it. Two more rules restrict the drains without any
 * exoneration: at a loss of lock with no fired pair the receiver's bits are the scope
 * (@c CommonBandOutcome::LliOnly), and a code outlier implicates no band (@c CommonBandOutcome::CodeOutlier).
 *
 * The verdict is formed once per epoch, before the drains, and governs those that ask it
 * (@ref GnssProcessor::commonBandMayFree "commonBandMayFree"): the MW refloat, the IF-TD pair refloat, the GF jump and
 * the three-carrier response each free only their own bands intersected with `implicated`. The loss-of-lock drain
 * frees the bands the receiver flags: a lost lock is always implicated, and an open half cycle is no evidence here.
 * The wind-up restart, gap re-entry, injected-free and station-opening drains free without asking either.
 *
 * ### Why the rule is set-theoretic
 *
 * An earlier band scope picked the band to keep from the MW/geometry-free (GF)
 * decomposition. It failed on the storm test data: its fallback kept L1C
 * regardless of what had happened to it, and the share of ambiguities resolved
 * to the correct integer collapsed. This rule
 * needs no decomposition, keeps only bands that were positively exonerated, and
 * with no exoneration does nothing; the loss-of-lock and code-outlier verdicts above restrict without one.
 *
 * The scope is off by default, and byte-identical when off: the drains receive a
 * null verdict pointer, for which @ref GnssProcessor::commonBandMayFree "commonBandMayFree" answers true for every
 * signal. The counters are collected whether or not the knob is armed, so an off
 * run's run-end line already states what arming would have narrowed.
 */

#include "network/state/Entities.hpp"   // net::satSignalKey, net::satKey
#include "network/slip/BandBreak.hpp"     // BandBreak: a band's own phase-minus-code step
#include "network/slip/ThreeCarrier.hpp"  // ThreeCarrierLinkEpoch (the code-outlier rule's input)

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// Signal pair in its detector's order: the MW detector's by frequency (sig1 the higher), the IF-TD detector's by name.
using CommonBandPair = std::pair<std::string, std::string>;

/// What the MW detector did with one pair this epoch (from
/// @c MwSlipDetector::getEpochPairStatus).
struct CommonBandProcessed {
    /// Arc sample count at the flag decision (the maturity gate's input).
    int arc_n{ 0 };
    /// The detector's own verdict. Advisory only: the rule decides "flagged"
    /// from the emitted @c MwSlipResult set, which is what the drains act on.
    bool flagged{ false };
    /// Detection threshold at that sample, in wide-lane cycles. A silence is
    /// only as informative as this threshold is small: a pair whose threshold
    /// stood at 8 WL cycles could not have seen a 6-cycle slip. Non-finite when
    /// the sample left before a threshold existed.
    double thresh_wl{ 0.0 };
    /// LLI shadow: one of this pair's bands carried a receiver loss-of-lock bit
    /// at the previous epoch, so the pair's previous sample was withheld and this
    /// one is the first after the gap. The pair looks mature but its silence says
    /// nothing about the epoch the receiver declared broken (see the file banner),
    /// so it is treated as immature for one epoch and may not exonerate.
    /// Band-scoped: a pair made only of unflagged bands is unaffected.
    bool lli_shadow{ false };
};

/**
 * @brief This epoch's slip evidence for one (station, satellite).
 *
 * Collected in the parallel region of PASS A (the per-station slip scan; see
 * docs/onboarding/07_network_tour.md), in per-station slots only. The exception
 * is the IF-TD sets (@ref iftd_flagged, @ref iftd_silent, @ref iftd_untested),
 * which come from the network-pooled decision and are previewed serially just
 * before the verdict.
 */
struct CommonBandEvidence {
    /// Every MW pair the detector processed a sample for this epoch. This is
    /// the silence source: a pair is silent iff it is here, mature, not
    /// LLI-shadowed, and absent from @ref flagged_pairs. It is not the
    /// cleanliness set; see @c MwSlipDetector::getEpochPairStatus for why.
    std::map<CommonBandPair, CommonBandProcessed> processed;
    /// MW pairs that flagged this epoch, whether admitted to the refloat path or
    /// dropped on the admission gate. A dropped flag still means not silent.
    std::set<CommonBandPair> flagged_pairs;
    /// IF-TD pairs flagged this epoch (the pooled, network-wide decision).
    std::set<CommonBandPair> iftd_flagged;
    /// IF-TD pairs evaluated this epoch and not flagged. Recorded for the
    /// verdict's basis string only; this silence exonerates nothing on its own.
    std::set<CommonBandPair> iftd_silent;
    /// Reference-arc clause: pairs whose IF-TD sample at this (station,
    /// satellite) is on the chain's reference satellite. Its double difference
    /// is 0 by construction (@c IfJumpInfo::is_reference), so the pooled test
    /// `flagged = |dd - med| > thr` cannot respond to a slip there. The pair is
    /// untested rather than silent, and the rule refuses it as an exonerator
    /// (@ref CommonBandVerdict::iftd_ref_arc). Populated only when
    /// `network.cycle_slip.common_band_ref_arc` is armed. With the knob off it
    /// stays empty and such a sample is folded into @ref iftd_flagged or
    /// @ref iftd_silent by its flag, which keeps the off path byte-identical.
    std::set<CommonBandPair> iftd_untested;
    /// Phase signals carrying a loss-of-lock bit this epoch.
    std::set<std::string> lli_signals;
    /// Live bands whose own phase minus code stepped between the epoch before and this one (@ref bandsWithOwnStep).  Such
    /// a band has slipped whatever the receiver and the pairs say, so both rules implicate it.  Filled only with
    /// `network.amb_float_drop_jump_by_signal`.
    std::set<std::string> own_step;
};

/// The step of a band's own phase minus code from which on the band has slipped (m).  The code sets it: between two
/// epochs the code of a band that did not slip stays under it, single outliers at low elevation excepted, and such an
/// outlier costs one more arc reopened beside a flagged one.  A slip under it moves the satellite's phase bias at the
/// other stations by a few centimetres at most until the prior-row test finds the arc.
inline constexpr double kBandOwnStepM = 5.0;

/// The phase-minus-code steps of an epoch by (station index, "<satellite>_<signal>"): @c RelevelEpochState::band_break.
using CommonBandSteps = std::map<std::pair<int, std::string>, BandBreak>;

/**
 * @brief The bands of a line of sight that stepped by themselves: @ref kBandOwnStepM and more between adjacent epochs.
 * @param steps The epoch's steps (null: none).
 * @param i     Station index.
 * @param sat   Satellite id.
 * @param live  The bands asked for (the arc's tracked ones).
 * @return Those of @p live that stepped.
 */
std::set<std::string> bandsWithOwnStep(const CommonBandSteps* steps, int i, const std::string& sat,
                                       const std::set<std::string>& live);

/// Why a verdict came out the way it did.
enum class CommonBandOutcome {
    NoFlag,          ///< No MW pair fired: nothing to scope, no verdict counted.
    Narrowed,        ///< Positive exoneration: the response is restricted to @c implicated.
    NoExoneration,   ///< A pair fired and nothing was exonerated: unscoped response.
    Inconsistent,    ///< A pair fired, yet every band was exonerated: unscoped response.
    /// The evidence would have narrowed, but this station currently anchors a
    /// phase-bias family of this satellite. (The prioritized phase datum pins each (satellite, signal) phase-bias
    /// family on one station's ambiguity, the anchor, re-elected every epoch with the incumbent kept unless its arc
    /// is freed. Under the eq34 chain, which both reference files run, the station is that of the satellite's parent
    /// edge in last epoch's tree.) Narrowing there splits the
    /// satellite's per-frequency references across stations: an L1-only response
    /// hands over only the L1C family and leaves L2W/L5Q pinned where they were,
    /// after which the bands' arc levels walk independently. On the storm test
    /// data this raised the share of satellite-epochs with families anchored at
    /// different stations from 6.6 % to 16.5 % and the downstream consumer's
    /// settled p50 error from 0.174 to 0.230 m, while every producer channel held
    /// or improved. On an anchor arc the response therefore stays all-band, so
    /// every family of the satellite is freed in the same epoch and the anchor
    /// election can hand all of them to one successor station.
    AnchorColocate,
    /// LLI-epoch verdict. The receiver flagged one or more bands at this epoch,
    /// and the uncombined LLI branch withholds every MW sample of that satellite,
    /// so no pair could flag and the main rule forms no verdict. Without a
    /// verdict the drains run unscoped. That is harmless while the LLI drain is
    /// the only actor, since the receiver's bits already scope it. When an IF-TD
    /// pair containing a flagged band fires in the same epoch (any pair under `if_phase_td_pairs = all`, the
    /// satellite's one pair under `first`), the unscoped pair refloat frees both of its
    /// bands, and under `all` every LLI epoch becomes an all-band free (in a test with that
    /// setting the level residual 45 epochs after the slip rose from 0.005 to
    /// 0.335 cycles and the slant ionosphere peak from 0.004 to 0.143 m). Here the receiver's bits are the
    /// scope: implicated = the flagged live bands, with no exoneration step. They count also where the LLI drain
    /// suppresses the report as uncorroborated (`mw_lli_corroborate`, on in both reference files).
    LliOnly,
    /// Code-outlier verdict (`network.cycle_slip.three_carrier_m`, network/slip/ThreeCarrier.hpp): on a three-band
    /// arc the three-carrier test tested this epoch, an MW pair flagged and no phase-only test confirmed (no D flag
    /// or held step, no IF-TD flag on the arc, no loss of lock).  MW carries code, so the flag is a code outlier (or
    /// a slip class the phase tests are blind to): no phase band is implicated and no drain refloats the arc.  The
    /// basis names the code signal common to the flagged pairs, or "undecided".
    CodeOutlier
};

/// One (station, satellite, epoch) verdict.
struct CommonBandVerdict {
    /// Bands the response may free. On every fallback this is the full tracked
    /// set, i.e. the unscoped response.
    std::set<std::string> implicated;
    /// Bands a silent, mature, un-vetoed pair positively cleared; for a code outlier, every live band.
    std::set<std::string> exonerated;
    /// Of @ref implicated, the bands that are there by their own step alone (@ref CommonBandEvidence::own_step): the
    /// receiver did not flag them, and without the step the verdict would have kept them.
    std::set<std::string> own_step;
    CommonBandOutcome outcome{ CommonBandOutcome::NoFlag };  ///< The verdict the rule reached (see @ref CommonBandOutcome).
    /// True only for @c CommonBandOutcome::Narrowed, for @c CommonBandOutcome::CodeOutlier (no band may be freed)
    /// and for an @c CommonBandOutcome::LliOnly verdict whose flagged set is a strict subset
    /// of the live bands: the only states in which a drain skips anything.
    bool narrowed{ false };
    /// Human-readable evidence trail for the event row, `;`-separated. The event writer turns each comma into `;` to
    /// keep `detail` one CSV field, so `mw(<pair>)silent(n=..,thr=..)` reads `silent(n=..;thr=..)` in the trace.
    std::string basis;
    /// Silent pairs refused as exonerators because IF-TD flagged them.
    int iftd_veto{ 0 };
    /// Which pairs those were. The scope relies on the vetoes coming from band
    /// pairs the single-pair IF-TD detector does not watch, which a total cannot
    /// show, so the veto carries its own identity and the run-end report breaks
    /// it down by pair kind.
    std::set<CommonBandPair> iftd_veto_pairs;
    /// Silent pairs refused as exonerators because their IF-TD sample sits on
    /// the chain's reference arc (@ref CommonBandEvidence::iftd_untested), where
    /// the pooled test cannot flag: a structural dead zone, not evidence of a
    /// clean arc. Counted apart from @ref iftd_veto although the response is the
    /// same. A veto is evidence that the pair moved; this is the absence of a
    /// usable test, and only this one carries the clause's price (a single-band slip on a reference
    /// arc whose only silent pair is the untested one loses its narrowing).
    int iftd_ref_arc{ 0 };
    /// Which pairs those were (the same identity @ref iftd_veto_pairs carries
    /// for the veto), so the run-end report can attribute the dead zone to the
    /// chains whose reference the arc is.
    std::set<CommonBandPair> iftd_ref_arc_pairs;
    /// Silent pairs refused as exonerators for arc immaturity.
    int immature_pairs{ 0 };
    /// Silent pairs refused as exonerators because one of their bands carried an
    /// LLI at the previous epoch (@ref CommonBandProcessed::lli_shadow). Counted
    /// apart from @ref immature_pairs although the response is the same, because
    /// the two refusals have different causes and only this one is a receiver
    /// report.
    int lli_shadow{ 0 };
    /// Silent pairs whose detection threshold exceeded @ref GnssProcessor::kWeakSilenceWlCyc "kWeakSilenceWlCyc": a
    /// silence that could not have excluded a slip of that size. Reported only;
    /// the pair still exonerates. It measures how much of the narrowing rests on
    /// a threshold too loose to mean much.
    int weak_silence{ 0 };
    /// True when this verdict came from the LLI-epoch rule
    /// (@ref networkCommonBandLliVerdict) rather than the main rule. Carried so
    /// the event row can name the rule even when the anchor clause rewrites the
    /// outcome to @ref CommonBandOutcome::AnchorColocate; without it the two
    /// paths' co-locate rows are indistinguishable in the trace.
    bool lli_epoch{ false };
    /// 1 when the anchor clause turned a would-be narrowing into the all-band
    /// response because this station anchors a family of this satellite.
    /// @ref exonerated stays populated: the evidence was sound, and the datum
    /// topology, not the evidence, refuses the narrowing.
    int anchor_colocate{ 0 };
};

/// A silence is "weak" above this threshold, in wide-lane cycles. 6 cycles is
/// the low end of the injected slip sizes in the event test harness, so a pair
/// whose gate stood above it did not exclude the event class the scope responds
/// to.
inline constexpr double kWeakSilenceWlCyc = 6.0;

/**
 * @brief The pure rule: one verdict from one epoch's evidence.
 *
 * Total over its inputs and free of I/O, config and global state, so every case
 * of the rule is unit-testable directly.
 *
 * @param live_bands      The arc's tracked phase bands B (the station's live
 *                        ambiguity signals for this satellite). Empty means
 *                        nothing to scope.
 * @param ev              This epoch's evidence for the (station, satellite).
 * @param min_arc_epochs  Maturity bar a silent pair must reach to exonerate.
 * @param station_anchors_satellite  True when the station currently anchors any
 *        phase-bias family of this satellite (any band). Anchor clause: a
 *        would-be narrowing there becomes
 *        @c CommonBandOutcome::AnchorColocate instead, so the satellite's
 *        families are never left realized at different stations.
 * @return The verdict. @c implicated is always a set a drain can intersect
 *         with; on every non-narrowed outcome it equals @p live_bands.
 */
CommonBandVerdict networkCommonBandVerdict(const std::set<std::string>& live_bands,
                                           const CommonBandEvidence& ev,
                                           int min_arc_epochs,
                                           bool station_anchors_satellite = false);

/**
 * @brief LLI-epoch verdict, for an epoch the main rule
 *        (@ref GnssProcessor::networkCommonBandVerdict "networkCommonBandVerdict") cannot see.
 *
 * Formed only when the receiver flagged at least one band of this (station,
 * satellite) and no MW pair flagged. On the uncombined path that means every MW
 * sample of the satellite was withheld, so the main rule has nothing to weigh.
 * The receiver's bits are taken as the scope directly: `implicated = lli_signals ∩ live_bands`, with no exoneration
 * step. The LLI drain frees exactly those bands, or none where `mw_lli_corroborate` suppresses the report as
 * uncorroborated; the verdict is formed either way. It makes every sibling drain of the same epoch that asks it (the
 * IF-TD pair refloat, the GF jump, the three-carrier response) follow the same set instead of freeing both of the
 * pair's bands.
 *
 * When an MW pair did flag at an LLI epoch this function is not called: the main
 * rule runs, and it already implicates every LLI band (a band with a
 * loss-of-lock bit is implicated regardless).
 *
 * @param live_bands    The arc's tracked phase bands.
 * @param ev            This epoch's evidence: the receiver's bits (@c lli_signals), the bands that stepped by themselves
 *                      (@c own_step) and the pairs the phase-only test flagged (@c iftd_flagged).  A flagged pair of
 *                      two bands the receiver did not name implicates both; one that contains a named band adds nothing.
 * @param station_anchors_satellite  True when the station currently anchors any
 *        phase-bias family of this satellite. The anchor clause applies here as
 *        on the normal path, for the same reason (see
 *        @c CommonBandOutcome::AnchorColocate). Without it on this path, the
 *        share of split-referenced satellites rose from 6.6 % to 14.4 % per
 *        epoch on the storm test data.
 * @return A @c CommonBandOutcome::LliOnly verdict, or
 *         @c CommonBandOutcome::AnchorColocate when the clause refuses it.
 *         @c narrowed is true only when the flagged set is a strict subset of
 *         @p live_bands; otherwise the scope would equal the unscoped response
 *         and there is nothing to gate. @c implicated is @p live_bands whenever
 *         no flagged band is live, so a caller that registers the verdict anyway
 *         cannot restrict a drain by accident.
 */
CommonBandVerdict networkCommonBandLliVerdict(const std::set<std::string>& live_bands,
                                             const CommonBandEvidence& ev,
                                             bool station_anchors_satellite = false);

/// Per-epoch reading of how fragmented the phase-bias datum is across stations.
struct SplitRefCount {
    /// Satellites with >= 2 anchored families whose anchors are not all at the
    /// same station: the population whose per-frequency biases are realized at
    /// stations whose arc levels walk independently.
    int split{ 0 };
    /// Satellites with >= 2 anchored families: the population that can split,
    /// and the denominator for @ref split.
    int multi_anchored{ 0 };
};

/**
 * @brief Count split-referenced satellites in an anchor incumbent map.
 *
 * Run at every anchor election, whatever the scope knob: it measures the effect of the
 * anchor clause, so it must read the same on a run with the scope off. Under the eq34
 * chain and the legacy pivot datum no anchor election runs and nothing is counted. Cost is
 * one pass over the map, which holds one entry per anchored (satellite, signal).
 *
 * @param anchor_incumbent  Map from "&lt;sat&gt;_&lt;signal&gt;" to the anchoring
 *                          station name, as left by the election for this epoch.
 * @return The split and multi-anchored satellite counts.
 */
inline SplitRefCount networkSplitReferencedSats(
        const std::map<std::string, std::string>& anchor_incumbent) {
    // Per satellite: the first station seen, and whether a different one followed.
    std::map<std::string, std::pair<std::string, bool>> per_sat;
    std::map<std::string, int> n_fam;
    for (const auto& [amb, sta] : anchor_incumbent) {
        const auto id = net::satSignalKey(amb);   // "<sat>_<signal>"
        if (!id) continue;
        const std::string sat = net::satKey(id->sat);
        ++n_fam[sat];
        auto it = per_sat.find(sat);
        if (it == per_sat.end()) per_sat.emplace(sat, std::make_pair(sta, false));
        else if (it->second.first != sta) it->second.second = true;
    }
    SplitRefCount out;
    for (const auto& [sat, st] : per_sat) {
        if (n_fam[sat] < 2) continue;
        ++out.multi_anchored;
        if (st.second) ++out.split;
    }
    return out;
}

/**
 * @brief This epoch's verdicts plus the census, owned by the PASS A slip scan.
 *
 * Only narrowed verdicts reach @ref GnssProcessor::CommonBandEpoch::narrowed_at "narrowed_at": a drain that finds no entry
 * for its (station, satellite) runs the unscoped response, which makes the off
 * path and every fallback structurally identical.
 */
struct CommonBandEpoch {
    /// True when `network.cycle_slip.common_band_scope` is armed. With it
    /// false the census still runs, but @ref narrowed_at stays empty and no
    /// event row is written.
    bool armed{ false };

    /// (station index, satellite) maps to its verdict, narrowed verdicts only.
    std::map<std::pair<int, std::string>, CommonBandVerdict> narrowed_at;

    /// (station index, satellite) maps to @ref CommonBandVerdict::own_step where it is not empty, narrowed verdict or
    /// not: the loss-of-lock drain frees the bands the receiver flagged, and these with them.
    std::map<std::pair<int, std::string>, std::set<std::string>> own_step_at;

    /// Every verdict formed this epoch, narrowed or not, in station/satellite
    /// order: the source of the event rows.
    std::vector<std::pair<std::pair<int, std::string>, CommonBandVerdict>> all;

    /// @name Per-epoch census (folded by the caller into NetworkServiceCounters, code outliers into SlipQcCounters)
    /// @{
    long long verdicts{ 0 };          ///< Arcs with 2 or more live bands and a fired MW pair, code outliers left out.
    long long narrowed_n{ 0 };        ///< Of those, narrowed by positive exoneration.
    long long all_no_exoneration{ 0 };///< Fallback: a pair fired, nothing exonerated.
    long long all_inconsistent{ 0 };  ///< Fallback: a pair fired, every band exonerated.
    long long bands_kept{ 0 };        ///< Bands spared by a narrowed verdict (sum of |exonerated|).
    long long iftd_veto{ 0 };         ///< Silent pairs refused as exonerators by an IF-TD flag.
    /// Silent pairs refused because their IF-TD sample is the chain's reference
    /// (dd = 0, so the pooled test cannot flag it). Nonzero only with `common_band_ref_arc` armed and three or more
    /// bands on the arc (with two, the pair that fired is the only one). This is the clause's on-path telemetry: an
    /// armed run on a known reference arc of three bands that reports 0 here has dead wiring,
    /// not a quiet arc.
    long long iftd_ref_arc{ 0 };
    long long immature_pairs{ 0 };    ///< Silent pairs refused as exonerators for arc age.
    long long lli_shadow{ 0 };        ///< Silent pairs refused because a band carried an LLI at the previous epoch.
    /// Verdicts formed from the receiver's LLI bits alone, at an epoch where
    /// every MW sample of the satellite was withheld so the main rule could not
    /// run. Counted whether or not the knob is armed, and kept out of
    /// @ref verdicts, whose denominator is "(station, satellite) pairs with at
    /// least one fired MW pair".
    long long lli_verdicts{ 0 };
    /// Of those, the ones that restrict a drain (the flagged set is a strict
    /// subset of the live bands).
    long long lli_narrowed{ 0 };
    /// Of the LLI-epoch verdicts, the ones the anchor clause refused. Also
    /// counted in @ref anchor_colocate, which stays the total. Kept separate so a
    /// split-reference change can be attributed to the LLI-epoch path or to the
    /// main one.
    long long lli_anchor_colocate{ 0 };
    long long weak_silence{ 0 };      ///< Exonerating silences whose threshold exceeded 6 WL cycles.
    long long anchor_colocate{ 0 };   ///< Would-be narrowings refused because the station anchors the satellite.
    long long would_narrow{ 0 };      ///< Knob off: exoneration verdicts that would have narrowed.
    long long own_step_bands{ 0 };    ///< Bands implicated by their own step alone (`network.amb_float_drop_jump_by_signal`).
    long long code_outliers{ 0 };     ///< Code-outlier verdicts (three-carrier test armed).
    std::map<std::string, long long> code_outlier_by_signal;  ///< ...by the named code signal.
    /// @ref iftd_veto broken down by the IF-TD pair kind that vetoed (key
    /// "L1C_L5Q", value the count). Under `if_phase_td_pairs = first` only the
    /// one watched pair can appear here, which is the measurement the scope's
    /// claim rests on.
    std::map<std::string, long long> iftd_veto_by_pair;
    /// @ref iftd_ref_arc broken down by the IF-TD pair kind whose reference arc
    /// it was (key "L1C_L5X", value the count). The clause's cost is per chain:
    /// a satellite that is the reference of both L5 chains loses two pairs while
    /// the (1,2) reference loses one, which the total cannot show.
    std::map<std::string, long long> iftd_ref_arc_by_pair;
    /// @}

    /// Drop every per-epoch value (called once per processed epoch).
    void clear() {
        narrowed_at.clear();
        own_step_at.clear();
        own_step_bands = 0;
        all.clear();
        verdicts = narrowed_n = all_no_exoneration = all_inconsistent = 0;
        bands_kept = iftd_veto = immature_pairs = weak_silence = lli_shadow = 0;
        anchor_colocate = would_narrow = iftd_ref_arc = 0;
        lli_verdicts = lli_narrowed = lli_anchor_colocate = 0;
        code_outliers = 0;
        code_outlier_by_signal.clear();
        iftd_veto_by_pair.clear();
        iftd_ref_arc_by_pair.clear();
    }

    /**
     * @brief The bands a drain may free for (@p i, @p sat).
     * @param i    Station index.
     * @param sat  Satellite id.
     * @return Pointer to the implicated set when this (station, satellite) has a
     *         narrowed verdict; @c nullptr otherwise, meaning the unscoped
     *         response, which every drain must then run unchanged.
     */
    const std::set<std::string>* implicatedAt(int i, const std::string& sat) const {
        const auto it = narrowed_at.find({ i, sat });
        return (it == narrowed_at.end()) ? nullptr : &it->second.implicated;
    }
};

/**
 * @brief Drain hook: may this drain free @p signal of (@p i, @p sat)?
 *
 * The single predicate of the drains the verdict governs (the MW refloat, the IF-TD pair refloat, the GF jump, the
 * three-carrier response), so they cannot diverge; the loss-of-lock, wind-up, gap re-entry, injected-free and
 * station-opening drains do not ask it. A null @p cbs (the knob off), an unarmed epoch, or a (station, satellite)
 * with no narrowed verdict answers true for every signal: the unscoped response.
 *
 * @param cbs     This epoch's verdicts, or @c nullptr when the scope is off.
 * @param i       Station index.
 * @param sat     Satellite id.
 * @param signal  The phase signal the drain is about to free.
 * @return True when the drain may free it.
 */
inline bool commonBandMayFree(const CommonBandEpoch* cbs, int i,
                              const std::string& sat, const std::string& signal) {
    if (!cbs || !cbs->armed) return true;
    const std::set<std::string>* impl = cbs->implicatedAt(i, sat);
    return !impl || impl->count(signal) > 0;
}

/**
 * @brief Drain hook: the bands of (@p i, @p sat) that are freed with the flagged ones because they stepped themselves.
 * @param cbs This epoch's verdicts, or @c nullptr when the scope is off.
 * @param i   Station index.
 * @param sat Satellite id.
 * @return The bands; @c nullptr when there is none.
 */
inline const std::set<std::string>* commonBandOwnStep(const CommonBandEpoch* cbs, int i, const std::string& sat) {
    if (!cbs || !cbs->armed) return nullptr;
    const auto it = cbs->own_step_at.find({ i, sat });
    return it == cbs->own_step_at.end() ? nullptr : &it->second;
}

// ---- Run-end reports ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the common-band scope verdicts.
 *
 * Prints a block on every run, whether or not the scope is armed.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkCommonBandScopeRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

/// @brief Run-scope counters of the common-band scope, a base of NetworkServiceCounters (network/state/RunContext.hpp).
struct CommonBandScopeCounters {
    /// The veto's per-pair-kind breakdown: silent MW pairs the common-band scope
    /// refused as exonerators because an IF-TD pair flagged, attributed to the
    /// IF-TD pair kind that vetoed. The scope relies on the vetoes coming from
    /// pairs the single-pair detector never watched, so the total
    /// (@c n_cb_iftd_veto) alone cannot show it.
    std::map<std::string, long long> n_cb_iftd_veto_by_pair;
};

} // namespace GnssProcessor
