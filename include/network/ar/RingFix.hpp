#pragma once
/**
 * @file RingFix.hpp
 * @brief Integer fixing in the network on the eq34 chain: ring by ring outward from its root, or the most certain link
 *        first (@c network.ring_fix.order); @c network.ring_fix.*, default off.
 *
 * ## What it does
 *
 * The eq34 chain pins the ambiguities of a spanning tree per band at integer targets and the
 * root receiver's phase bias, so every other link (a chord) has, in the chain's frame, an
 * absolute ambiguity equal to its wavelength times an integer.  This mechanism decides those
 * integers for chords of a pair family (band 1 and band 2 of a constellation), holds them in
 * the network's own solve, and releases them at every event that can invalidate them:
 *
 *  1. **Decide** (after the solve of epoch t, @ref networkRingFixDecide): a chord is a candidate ring by ring outward
 *     from the root (@ref ringFixRings), or as soon as it has a float under @c order "certain"; its two-band float
 *     passes the gate (@ref ringFixGate: the wide lane rounded first, then the ionosphere-free row; a bound on the
 *     fraction, and one on the formal sigma or, under @c gate "odds", on the log-odds), the damage gate (an event
 *     window, the lattice veto), the tests armed by their keys and a persistence count (@ref ringFixDecideStep).
 *  2. **Hold** (from epoch t + 1, in PASS B, @ref networkRingFixPriors): one diagonal prior row
 *     per band at lambda times the integer, the row shape of the simulation-only oracle pin.
 *  3. **Release** (before PASS B, @ref networkRingFixHoldEpoch and @ref ringFixReleaseStep): at a slip latch, a refloat
 *     by another mechanism, a gap beyond the leveling horizon, a chain event that touches the link, a trip of its
 *     monitor (@ref RingFixMonitorTrigger) and, under their keys, a tracking break of its own, a stop of the network,
 *     its station parked or opened (@ref RingFixRelease); the carried entries are re-opened by the vehicle's drop (or
 *     erased: on the leveling vehicle, at a park), so a released link is never held at a stale level.
 *  4. **Audit** (simulation only, each with its key): every held integer at every epoch against a frame-target file
 *     (@c network.ring_fix.audit_frame_file) and against the fixture's truth (@c network.ring_fix.truth_root).
 *
 * Both edges of a hold are events with identities (standing invariant 7): a @c RINGFIX @c hold
 * row at the decision and a @c RINGFIX @c release row with its cause, in network_events.csv; the
 * per-epoch trace is network_ring_fix.csv and the run-end line counts every decision, release,
 * refusal and audit verdict.
 *
 * ## Off path
 *
 * Without @c network.ring_fix.enable the run state (@c NetworkCarryState::ring_fix) is null and
 * every call site tests it first, so no branch below is reachable and the output is
 * byte-identical.
 *
 * The rule's numbers are constants of this file, fixed in writing before any graded run of the mechanism.  Four are
 * the defaults of keys (network.ring_fix.event_window_s, persist_epochs, max_frac_cyc, max_decisions_per_epoch).
 *
 * The rule's four time windows (@ref kRingFixWindowDefaultS, @ref kRingFixGapS, @ref kRingFixPersistDefaultEpochs,
 * @ref kRingFixMonitorEpochs) take their values from their rows in the table of time windows
 * (network/driver/TimeWindows.hpp), which states each in seconds with its counting clock; the
 * constants keep their names and values.
 */

#include "network/state/Entities.hpp"   // net::ArcTable
#include "network/diag/BoundedTally.hpp"   // BoundedTally (the names behind the run-end counts)
#include "network/driver/TimeWindows.hpp"  // the time windows of the rule (kNetworkTimeWindows)
#include "network/qc/CrossSectionTest.hpp"   // CrossSectionPool (the post-fit monitor's tail estimates)
#include "network/ar/RingFixLevelAgreement.hpp"   // RingFixLevelAgreement (the level agreement's state)
#include "network/ar/RingFixOpenLevel.hpp"   // RingFixOpenLevel (the word to receivers on an open level)
#include "network/ar/RingFixLock.hpp"      // RingFixLockAlarm (the lock alarm's state)
#include "network/ar/RingFixStop.hpp"      // RingFixStopState (the stops of the whole network)
#include "network/ar/RingFixWideLaneWindows.hpp"   // RingFixWlSums, RingFixWlVerdict (the window test of the wide lane)

#include <spdlog/spdlog.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct GapResumption;   // network/slip/RawObservables.hpp (ringFixGatherKeepEvidence)
struct SigResumption;   // network/slip/RawObservables.hpp (ringFixResumeClassOf)

// ---- The frozen rule --------------------------------------------------------------------------

/// The bound of gate "sigma" on the formal sigma of the ionosphere-free N1 (cycles); gate "odds" does not ask it.
inline constexpr double kRingFixMaxSigmaCyc = 0.10;
/// The default of network.ring_fix.max_frac_cyc, the gate's bound on the fraction of N1 (cycles); a run reads the key.
inline constexpr double kRingFixMaxFracCyc = 0.20;
/// The damage gate's event window (s): no decision on a link with an event inside it.  The loader default of
/// network.ring_fix.event_window_s; the run reads NetworkRingFix::window_s.
inline constexpr double kRingFixWindowDefaultS = networkTimeWindowSeconds(NetworkTimeWindow::RingFixWindow);
/// A pause longer than this between two epochs at which a link is a chord with a float restarts
/// its continuity count (s).
inline constexpr double kRingFixGapS = networkTimeWindowSeconds(NetworkTimeWindow::RingFixGap);
/// Epochs at which a candidate must pass the gate with the same integers before it is decided.  The loader default of
/// network.ring_fix.persist_epochs; the run reads NetworkRingFix::persist_epochs.
inline constexpr int kRingFixPersistDefaultEpochs =
    static_cast<int>(networkTimeWindowEpochs(NetworkTimeWindow::RingFixPersist));
/// The hold row's sigma on each band's ambiguity column (m): the oracle pin's row.
inline constexpr double kRingFixHoldSigmaM = 1.0e-4;
/// The monitor's bound on the held link's post-fit ionosphere-free phase residual (m).
inline constexpr double kRingFixMonitorBoundM = 0.03;
/// Consecutive epochs above the monitor's bound that release a held link.
inline constexpr int kRingFixMonitorEpochs =
    static_cast<int>(networkTimeWindowEpochs(NetworkTimeWindow::RingFixMonitor));
/// network.ring_fix.resume_response "revalidate": the level of the test of a suspended link's held integers against its
/// own float (a chi-square test with two degrees of freedom in the float's formal covariance times sigma_scale^2).  A
/// probability, not a size: the same level holds for any receiver class, the scale coming from the float itself.
inline constexpr double kRingFixResumeLevel = 1.0e-3;
/// A released link's carried variance is re-opened to at least this (m^2): a link held from its first
/// stash has the hold's own variance as its birth variance, which a drop would restore.
inline constexpr double kRingFixReleaseFloorM2 = 1.0;
/// The default of network.ring_fix.max_decisions_per_epoch: the cap of order "certain", most certain first (0: no cap).
inline constexpr int kRingFixMaxDecisionsPerEpoch = 3;
/// Rule "largest" of the settled flags (network.ring_fix.settled_rule): the fewest satellites a flagged set holds.
inline constexpr int kRingFixSettledMinSats = 4;
/// Rule "largest": another set replaces the incumbent once it holds this many more satellites.
inline constexpr int kRingFixSettledHysteresis = 2;
/// The re-attachment of untied satellites (network.ring_fix.reattach): how long a satellite of a family's tree stays
/// unsettled and without a tie before its tree edge may move (s).
inline constexpr double kRingFixReattachDwellS = 1800.0;
/// The re-attachment: how long after a move its satellite is not moved again (s), longer than its links' window and
/// persistence after the re-host.
inline constexpr double kRingFixReattachHoldoffS = 3600.0;
/// The re-attachment: the smallest common offset of the candidates that moves a satellite, ionosphere-free (cycles);
/// below it and below the wide lane's the links are converging onto the satellite's level.
inline constexpr double kRingFixReattachMinOffsetIfCyc = 0.10;
/// The re-attachment: the smallest common offset of the candidates that moves a satellite, wide lane (cycles).
inline constexpr double kRingFixReattachMinOffsetWlCyc = 0.15;
/// The re-attachment: the fewest agreeing candidate links of the flagged piece.
inline constexpr int kRingFixReattachMinLinks = 3;
/// The re-attachment: the candidates' largest circular standard deviation of the ionosphere-free fraction (cycles).
inline constexpr double kRingFixReattachMaxSdIfCyc = 0.08;
/// The re-attachment: the candidates' largest circular standard deviation of the wide-lane fraction (cycles).
inline constexpr double kRingFixReattachMaxSdWlCyc = 0.10;
/// The re-attachment: how long after a move its satellite is watched for its flag (s).
inline constexpr double kRingFixReattachWatchS = 1800.0;
/// The cascade's gate "fraction": the largest fraction of the reference-less-third float difference decided (cycles).
inline constexpr double kRingFixCascadeMaxFracCyc = 0.10;
/// Change L: the bound on the log of the likelihood ratio between the nearest and the next integer,
/// ln(1e6), for N1 and for the wide lane.
inline constexpr double kRingFixMinLogOdds = 13.815510557964274;

/// The order of the decisions (@c network.ring_fix.order).
enum class RingFixOrder : std::uint8_t {
    Ring,     ///< Ring by ring: a link waits until its inner vertex's links towards the root are held.
    Certain,  ///< Every chord with a float is a candidate; the most certain first, up to max_decisions_per_epoch.
};

/// The gate of the decisions (@c network.ring_fix.gate).
enum class RingFixGateRule : std::uint8_t {
    Sigma,  ///< The frozen gate: the formal sigma and the fraction of the ionosphere-free N1.
    Odds,   ///< Change L: the log-odds of N1 and of the wide lane's own float, and the fraction of N1.
};

/// The decision rule of a run (@c network.ring_fix.rule).
enum class RingFixRule : std::uint8_t {
    Gated,  ///< The frozen rule: the gate, the damage gate and the persistence count.
    Plain,  ///< The negative control: every candidate with a float is rounded and held at once.
    Log,    ///< Log only: the frozen rule is evaluated and traced, nothing is held (the products are unchanged).
};

/// Why a held link was released.
enum class RingFixRelease : std::uint8_t {
    Slip,     ///< Either band in the epoch's free-epoch latch (any slip detector or re-entry response).
    Refloat,  ///< Either band's carried entry dropped or erased by another mechanism (RAIM, gap cliff, screen).
    Gap,      ///< Absent, or no chord of its pair family, for longer than the leveling horizon; or its station parked.
    Chain,    ///< It crosses a cut with an unknown step, or its component's root changed (a tree entry is no release).
    Monitor,  ///< A trip of its monitor, by any trigger (RingFixMonitorTrigger: residual, sign, post-fit, neighbours).
    Resume,   ///< A break of its own (station, satellite), shifted or unmeasured (resume_response), or a network stop (network_stop_s).
    Opening,  ///< Decided at its station since the event of the station's opening by the earthquake response (network.station_open_response).
};
/// Number of release causes.
inline constexpr std::size_t kRingFixReleaseCount = 7;

/// Which trigger set a held link's monitor trip.  All release through cause Monitor; each after the first has a key.
/// Under network.ring_fix.sign_release the release event names the trigger and the run end counts the sign's apart.
enum class RingFixMonitorTrigger : std::uint8_t {
    Residual,  ///< The post-fit ionosphere-free residual above its bound at consecutive epochs (the residual monitor).
    Sign,      ///< The windowed narrow-lane sign past its limit at consecutive epochs (network.ring_fix.sign_release).
    PostfitGross,  ///< The held-link post-fit monitor's single-epoch tier (network.ring_fix.postfit_monitor).
    PostfitLevel,  ///< The held-link post-fit monitor's level tier (network.ring_fix.postfit_monitor).
    Neighbours,    ///< Its link ionosphere stands a whole step off its neighbours' (network.ring_fix.link_iono_screen).
};

/// @brief The trigger's name in events ("residual", "sign", "postfit_gross", "postfit_level", "neighbours").
/// @param t The trigger.
/// @return Its name.
const char* ringFixMonitorTriggerName(RingFixMonitorTrigger t);

/// A decision's relation to the link's last sign release (network.ring_fix.sign_release).
enum class RingFixAfterSign : std::uint8_t {
    None,   ///< No sign release pending on the link.
    Same,   ///< Decided again on the released integers (followed through the chain's re-expressions): marked physical.
    Other,  ///< Decided on other integers.
};

/// Why a link that is not held was not decided at an epoch (the first test it failed).
enum class RingFixRefuse : std::uint8_t {
    NotCandidate,  ///< Order ring: a link of its inner vertex towards the root is not held.  Order certain: no float.
    NoFloat,       ///< No usable two-band float or covariance this epoch.
    Window,        ///< An event inside the window (re-level, latch, gap, tree link, release) or a missing carry.
    Sigma,         ///< The formal sigma of the ionosphere-free N1 above its bound.
    Fraction,      ///< The fraction of the ionosphere-free N1 above its bound.
    Lattice,       ///< The producer's lattice of fixed cycles implies another integer on a band.
    Persist,       ///< Passed this epoch, the persistence count not yet reached.
    Odds,          ///< Change L: the log-odds of N1 or of the wide lane below the bound.
    Cap,           ///< Change O: passed every test, passed over by the per-epoch cap (the count is kept).
    WlFraction,    ///< Passed the tests before it (persistence too); the wide lane's fraction above network.ring_fix.wl_frac_max.
    CodeEvent,     ///< Its satellite's code reference moved or its code datum re-seeded within network.ring_fix.code_event_window_s.
    Barred,        ///< Passed the gate at the integers barred until RingFixLink::barred_until_s (a tree-edge cut or a sign release).
    Settle,        ///< Passed every test (persistence included), the float still moving over its run (network.ring_fix.settle_test).
    Neighbours,    ///< Would be decided, its link ionosphere a whole step off its neighbours' (network.ring_fix.link_iono_screen).
    WlWindow,      ///< Passed the epoch's tests before it; its wide lane did not pass the window test (network.ring_fix.wl_window_test).
    Asked,         ///< Passed the fraction and lattice tests; a question stands at its station (network.station_verdict_ask).
};
/// Number of refusal causes.
inline constexpr std::size_t kRingFixRefuseCount = 16;

/**
 * @brief The name of a decision rule ("gated", "plain", "log").
 * @param r The rule.
 * @return Its name as a static string; "?" for a value outside the enum.
 */
const char* ringFixRuleName(RingFixRule r);

/**
 * @brief The name of a release cause ("slip", "refloat", "gap", "chain", "monitor", "resume", "opening").
 * @param c The cause.
 * @return Its name as a static string; "?" for a value outside the enum.
 */
const char* ringFixReleaseName(RingFixRelease c);

/**
 * @brief The name of a refusal cause ("not_candidate", "no_float", "window", "sigma",
 *        "fraction", "lattice", "persist", "odds", "cap", "wl_fraction", "code_event", "barred", "settle", "neighbours",
 *        "wl_window", "asked").
 * @param c The cause.
 * @return Its name as a static string; "?" for a value outside the enum.
 */
const char* ringFixRefuseName(RingFixRefuse c);

/// Why a hold-table hit in PASS B was not folded as a hold row (the first test it failed).
enum class RingFixRowSkip : std::uint8_t {
    TreeEdge,        ///< The arc is a tree edge of the chain: its 1e10 pin is the frame, a second row would fight it.
    IndexPastState,  ///< The arc's column index lies past this epoch's linearization point x_lin.
    NoLocalColumn,   ///< The column is not one of the station's columns this epoch (h2local), or its x_lin is non-finite.
    NonFiniteRow,    ///< The row's right-hand side is non-finite.
};
/// Number of hold-row skip causes.
inline constexpr std::size_t kRingFixRowSkipCount = 4;

/**
 * @brief The name of a hold-row skip cause, as the run-end line prints it.
 * @param c The cause.
 * @return "on a tree edge", "index past the state", "not a column of the epoch" or "a non-finite row"; "?" outside
 *         the enum.
 */
const char* ringFixRowSkipName(RingFixRowSkip c);

/// The response of a held link to a tracking break of its own (station, satellite) (network.ring_fix.resume_response).
enum class RingFixResumeResponse : std::uint8_t {
    Off,         ///< No response at the resumption (default): the release step's causes alone, as before.
    Release,     ///< A shifted or unmeasured resumption releases the hold in its epoch, cause resume.
    Revalidate,  ///< It suspends the hold (not held, carries re-opened, the integers kept in a crossing record) until the link's own float confirms or contradicts them.
};

/**
 * @brief The name of a response ("off", "release", "revalidate"), as the key spells it.
 * @param r The response.
 * @return Its name; "?" outside the enum.
 */
const char* ringFixResumeResponseName(RingFixResumeResponse r);

/// The class of a gap resumption of a held link's own (station, satellite) at one epoch (first match wins, in the
/// order shifted, unmeasured, clean; @ref ringFixResumeClassOf).
enum class RingFixResumeClass : std::uint8_t {
    None,        ///< No resumption record of its station and satellite names a signal of the link this epoch.
    Clean,       ///< The link's pair, or a signal of it, measured across the break with no shift: the hold is kept.
    Shifted,     ///< A measured level shift on the row or on one of the link's signals.
    Unmeasured,  ///< No level on both sides of the break for the link's pair, or for a signal of it.
};
/// Number of resumption classes.
inline constexpr std::size_t kRingFixResumeClassCount = 4;

/**
 * @brief The name of a resumption class ("none", "clean", "shifted", "unmeasured").
 * @param c The class.
 * @return Its name; "?" outside the enum.
 */
const char* ringFixResumeClassName(RingFixResumeClass c);

// ---- The gate ---------------------------------------------------------------------------------

/// The gate's reading of one two-band float.
struct RingFixGate {
    bool      valid{false};    ///< The inputs were finite and the covariance usable.
    long long wl{0};           ///< The rounded wide lane, round(f1 - f2) (cycles).
    long long n1{0};           ///< Band 1's integer, round of the ionosphere-free row with the wide lane rounded.
    long long n2{0};           ///< Band 2's integer, n1 - wl.
    double    n_if{0.0};       ///< The ionosphere-free row with the wide lane rounded (cycles of band 1).
    double    sigma_if{0.0};   ///< Its formal sigma (cycles).
    double    frac_if{0.0};    ///< |n_if - n1| (cycles).
    double    sigma_wl{0.0};   ///< The wide lane's formal sigma (cycles).
    double    frac_wl{0.0};    ///< |(f1 - f2) - wl| (cycles).
    bool      pass{false};     ///< Gate "sigma": sigma_if within kRingFixMaxSigmaCyc and frac_if within max_frac.
    double    log_odds_if{0.0};  ///< ln of the likelihood ratio of N1's nearest and next integer, (1 - 2 frac_if) / (2 sigma_if^2).
    double    log_odds_wl{0.0};  ///< The same for the wide lane's own float, (1 - 2 frac_wl) / (2 sigma_wl^2).
    bool      pass_odds{false};  ///< Change L: frac_if within its bound and both log-odds at least kRingFixMinLogOdds.
};

/**
 * @brief The gate on one link's two-band float: the wide lane rounded first, then band 1's
 *        integer from the ionosphere-free row with the wide lane rounded.
 *
 * With r = lambda2 / lambda1 (= F1 / F2), the row is n = (r f1 - f2 - z) / (r - 1) with
 * z = round(f1 - f2); n1 = round(n), n2 = n1 - z.  Its formal variance is
 * a^2 q11 + 2 a b q12 + b^2 q22 with a = r / (r - 1), b = -1 / (r - 1).  The link passes when the
 * sigma is at most @ref kRingFixMaxSigmaCyc and |n - n1| at most @p max_frac (gate "sigma"; "odds" reads @c pass_odds).
 *
 * @param f1      Band-1 float (cycles).
 * @param f2      Band-2 float (cycles).
 * @param q11     Band-1 variance (cycles^2).
 * @param q12     Band-1, band-2 covariance (cycles^2).
 * @param q22     Band-2 variance (cycles^2).
 * @param lambda1 Band-1 wavelength (m).
 * @param lambda2 Band-2 wavelength (m), longer than band 1's.
 * @param sigma_scale A factor on both formal sigmas in the two log-odds (network.ring_fix.sigma_scale;
 *        1, the default, uses the formal sigmas).  @c sigma_if, @c sigma_wl and @c pass keep the
 *        formal sigmas.
 * @param max_frac The bound on the fraction of N1 in @c pass and @c pass_odds (network.ring_fix.max_frac_cyc;
 *        the default, @ref kRingFixMaxFracCyc, is the frozen value; 0.5 is no bound).
 * @return The reading; @c valid false for non-finite inputs, a negative variance of the row or of the wide lane, or
 *         wavelengths that do not order.
 */
RingFixGate ringFixGate(double f1, double f2, double q11, double q12, double q22,
                        double lambda1, double lambda2, double sigma_scale = 1.0,
                        double max_frac = kRingFixMaxFracCyc);

/**
 * @brief Whether a satellite's code event still closes its links to decisions
 *        (network.ring_fix.code_event_window_s).
 * @param code_event_s The satellite's last code-reference move or code-datum re-seed (s; negative: none).
 * @param window_s     The window (s; 0: none).
 * @param now_s        This epoch (s).
 * @return true while the event is inside the window.
 */
bool ringFixCodeEventOpen(double code_event_s, double window_s, double now_s);

/**
 * @brief The satellites of one held family that rule "root" settles (network.ring_fix.settled_rule): reached from their
 *        tree's datum receiver through held links and tree edges that entered the tree as held links.
 *
 * The links form a graph over receivers and satellites; a satellite is settled when it lies in one component
 * with its own datum receiver.  The components are the arc graph's disjoint sets (@ref arcgraph::Dsu).
 *
 * @param links       The family's certified links, (station index, satellite): its held links and its tree
 *                    edges that entered as held links.
 * @param root_of_sat Every satellite of the family's tree -> its tree's datum receiver (station index).
 * @return The settled satellites (a subset of the keys of @p root_of_sat).
 */
std::set<std::string> ringFixSettledSats(const std::vector<std::pair<int, std::string>>& links,
                                         const std::map<std::string, int>& root_of_sat);

/// One candidate link of an untied satellite for the re-attachment (network.ring_fix.reattach).
struct RingFixReattachCand {
    int    station{-1};   ///< The link's station (roster index).
    double frac_if{0.0};  ///< Its ionosphere-free fraction in the chain frame, n_if - n1 (cycles of band 1), in [-0.5, 0.5].
    double frac_wl{0.0};  ///< Its wide-lane fraction, (f1 - f2) - round(f1 - f2) (cycles), in [-0.5, 0.5].
};

/// The re-attachment's reading of one untied satellite's candidates (@ref ringFixReattachChoice).
struct RingFixReattachPick {
    bool   ok{false};      ///< Enough candidates agree on a common offset large enough: a move is chosen.
    bool   converging{false};  ///< They agree but their common offset is below both minimums: no move.
    int    index{-1};      ///< The chosen candidate, an index into the candidates (-1 unless @ref ok).
    int    n{0};           ///< The candidates read.
    double med_if{0.0};    ///< Their circular median of the ionosphere-free fraction (cycles).
    double med_wl{0.0};    ///< Their circular median of the wide-lane fraction (cycles).
    double sd_if{0.0};     ///< Their circular standard deviation of the ionosphere-free fraction (cycles).
    double sd_wl{0.0};     ///< Their circular standard deviation of the wide-lane fraction (cycles).
};

/**
 * @brief The re-attachment's choice for one untied satellite (network.ring_fix.reattach): whether its candidate links
 *        agree, and which of them carries the satellite.
 *
 * The fractions are angles on the circle of one cycle.  For each direction the circular mean m and the circular
 * standard deviation sqrt(-2 ln R) / (2 pi) are formed (R the mean resultant length); the median is the median of
 * the fractions unwrapped about m, plus m.  The candidates agree when there are at least
 * @ref kRingFixReattachMinLinks of them and both spreads are within @ref kRingFixReattachMaxSdIfCyc and
 * @ref kRingFixReattachMaxSdWlCyc.  Agreeing candidates move the satellite only when their common offset is an
 * offset, not a convergence: |median| at least @ref kRingFixReattachMinOffsetIfCyc ionosphere-free or
 * @ref kRingFixReattachMinOffsetWlCyc wide lane (else @c converging).  The chosen candidate is the one with the
 * smallest |d_if| / kRingFixReattachMaxSdIfCyc + |d_wl| / kRingFixReattachMaxSdWlCyc, d its wrapped distance to the
 * medians, ties by the lower index.  The median, so that one receiver's code does not set the wide lane for all.
 *
 * @param cands The candidates (their order breaks ties).
 * @return The reading; @c ok false with the spreads and medians filled when the candidates are too few, disagree or
 *         converge.
 */
RingFixReattachPick ringFixReattachChoice(const std::vector<RingFixReattachCand>& cands);

/// The choice of rule "largest" of the settled flags at one epoch (@ref ringFixLargestSettledSet).
struct RingFixLargestSet {
    std::set<std::string> sats;    ///< The flagged satellites (empty: none flagged).
    bool      switched{false};     ///< Another component replaced a non-empty incumbent: a change of identity.
    long long side_changes{0};     ///< At a change of identity, the satellites in one of the two sets only.
};

/// How a link came to be held (ringFixHoldLink): decided by the gates, held at the truth in the oracle phase, or
/// inherited from the previous epoch's tree edge.  The kinds differ in their stamps, their re-base flag and their
/// counters, and in the link's marks inherited and oracle.
enum class RingFixHoldKind : std::uint8_t { Decided, Oracle, Inherited };

/// How a held link stops being held (ringFixUnholdLink): a release (by the release step, the resume response, a stop of
/// the network or a station's opening), a release across an unknown cut, or a link taken into the chain's tree (not a
/// release: the chain pins it).  The kinds differ in what they reset beyond the common fields.
enum class RingFixUnholdKind : std::uint8_t { Release, CutRelease, ToTree };

/// One cascade of network.ring_fix.cascade: a held pair and the third signal it carries to.
struct RingFixCascade {
    char        letter{0};   ///< The constellation's RINEX letter.
    std::string ck;          ///< Its constellation key, as the pairs name it ("G").
    std::string s1, s2;      ///< The held pair's two signals.
    std::string s3;          ///< The third signal.
    std::string ref;         ///< The pair's signal the third is decided against (@ref ringFixCascadeReference).
    std::string name;        ///< "<c>:<s1>/<s2>><s3>".
};

/// The cascade's decision reading of one link (@ref ringFixCascadeGate).
struct RingFixCascadeGate {
    bool      valid{false};    ///< The inputs were finite and the variance not negative.
    long long d{0};            ///< The reference less the third, rounded (cycles).
    double    frac{0.0};       ///< |difference - d| (cycles).
    double    sigma{0.0};      ///< The difference's formal sigma (cycles), unscaled.
    double    log_odds{0.0};   ///< ln of the likelihood ratio of d and the next integer at the scaled sigma.
    bool      pass{false};     ///< The odds at kRingFixMinLogOdds or more and, if bounded, frac within its bound.
};

/**
 * @brief The cascade's gate: the float difference of the reference and the third signal, f_ref - f_3, whose rounding
 *        is the difference of their integers in the chain's frame (each band's potentials are its root's plus whole
 *        numbers).  The reference's float sits at its held integer, so the difference carries the third band's
 *        post-hold float and its extra-wide-lane (or same-frequency) precision.
 * @param f_ref       The reference's float (cycles).
 * @param f3          The third signal's float (cycles).
 * @param q11         The reference's conditional variance (cycles^2).
 * @param q12         Their conditional covariance (cycles^2).
 * @param q22         The third's conditional variance (cycles^2).
 * @param sigma_scale The factor on the formal sigma of the odds (network.ring_fix.sigma_scale).
 * @param fraction_bound True (the frozen gate): the fraction must also be at most kRingFixCascadeMaxFracCyc; false
 *                    (network.ring_fix.cascade_gate "odds"): the log-odds alone decide, at kRingFixMinLogOdds.
 * @return The reading; @c pass decides.
 */
RingFixCascadeGate ringFixCascadeGate(double f_ref, double f3, double q11, double q12, double q22, double sigma_scale,
                                      bool fraction_bound = true);

/**
 * @brief The pair's signal a cascade decides its third signal against: the one on the third's band (a same-frequency
 *        sibling, GPS L1W from L1C), else the one nearest in frequency (GPS L5 from L2, Galileo E5b from E5a).
 * @param sat A satellite of the constellation (its letter selects the frequencies).
 * @param s1  The pair's first signal.
 * @param s2  The pair's second signal.
 * @param s3  The third signal.
 * @return @p s1 or @p s2; empty when a wavelength is unknown.
 */
std::string ringFixCascadeReference(const std::string& sat, const std::string& s1, const std::string& s2,
                                    const std::string& s3);

/**
 * @brief The lead rank of one arc of a cascade's third band grown on its pair's forest (network.ring_fix.cascade_tree,
 *        arcgraph::ForestRules::lead_rank): the arcs on which the pair fixes both integers come first, so that the
 *        third band's tree paths close over arcs whose slant ionosphere the pair's integers fix.
 * @param pair_tree_edge  The arc is a tree edge of both bands of the pair at this election.
 * @param pair_held       The pair holds the arc's integers (a held link, its monitor not tripped, not freed).
 * @param third_incumbent The arc was a tree edge of the third band at the last election.
 * @param third_slipped   The arc slipped on the third band this epoch.
 * @param eligible_host   The arc is an eligible host on the third band (its ambiguity has converged).
 * @return 1 for a tree edge of the pair, 2 for a held link that is an incumbent of the third band, 3 for another held
 *         link; 0 (no lead) for any other arc, for an arc slipped on the third band, and for an ineligible host that is
 *         no incumbent (a fresh arc is not pinned ahead of the walk's own rules).
 */
int ringFixCascadeLeadRank(bool pair_tree_edge, bool pair_held, bool third_incumbent, bool third_slipped,
                           bool eligible_host);

struct RingFixCascadeLink;

/**
 * @brief The third-signal integer a chain re-host of the third band onto a cascade link may keep
 *        (network.ring_fix.cascade_rehost_keep), as a re-host onto a pair's held link keeps the pair's integer.
 * @param link        The cascade link the new tree edge lies on.
 * @param ref_freed   The link's reference signal is in this epoch's free-epoch latch.
 * @param third_freed The link's third signal is in this epoch's free-epoch latch.
 * @return The held integer when the link is held, its monitor not tripped and neither signal freed; none otherwise.
 */
std::optional<long long> ringFixCascadeKeepInteger(const RingFixCascadeLink& link, bool ref_freed, bool third_freed);

/// The verdict of a cut's certification (network.ring_fix.cascade_cut_certify, ringFixCutCertify).
struct RingFixCutCertify {
    int         n{0};             ///< Crossing links read.
    double      k{0.0};           ///< The moved side's step, the weighted mean departure (cycles).
    double      se{0.0};          ///< Its standard error (cycles), from the links' scaled sigmas.
    double      log_odds{0.0};    ///< ln of the likelihood ratio of the step 0 and the nearest other integer.
    double      chi2{0.0};        ///< The links' disagreement, sum of ((d_i - k) / (sigma_i s))^2.
    double      chi2_crit{0.0};   ///< Its critical value, chi-square with n - 1 degrees of freedom at 1 - alpha.
    bool        certified{false}; ///< The step 0 is certified.
    const char* reason{""};      ///< Why not: "few_links", "odds" or "consistency" ("" when certified).
};

/**
 * @brief The certification of a cut of a cascade's third band from the held links that cross its moved side.
 *
 * Each link's departure d_i = (f_ref - f_3) - (n_ref - n_3) is its float difference's distance from its held
 * integers after the epoch's solve, in which its carries were re-opened at the cut; under a step k of the moved side
 * every d_i is k plus noise of the link's formal sigma.  The weighted mean (weights 1 / (sigma_i s)^2) estimates k with
 * standard error se.  Certified when at least two links are read, |k| < 0.5 and the log-odds of 0 against the nearest
 * other integer, (1 - 2 |k|) / (2 se^2) (the cascade gate's form), reach kRingFixMinLogOdds, and the chi-square of
 * d_i - k stays within chi2(n - 1, 1 - alpha).
 * @param d           The departures (cycles).
 * @param sigma       The links' formal sigmas of the float difference (cycles), unscaled.
 * @param sigma_scale network.ring_fix.sigma_scale.
 * @param alpha       The agreement level (network.ring_fix.cascade_consistency_alpha).
 * @return The verdict; links with a non-finite departure or a sigma not above 0 are not read.
 */
RingFixCutCertify ringFixCutCertify(const std::vector<double>& d, const std::vector<double>& sigma, double sigma_scale,
                                    double alpha);

/// One link of a cascade: the third signal of a link the pair holds.
struct RingFixCascadeLink {
    bool      held{false};          ///< Held now.
    long long n3{0};                ///< The held third-signal integer (cycles).
    long long n_ref{0};             ///< The reference's held integer at the decision.
    double    lambda3{0.0};         ///< The third signal's wavelength (m).
    int       streak{0};            ///< Consecutive epochs that passed with the same integer.
    long long streak_n3{0};         ///< The streak's integer.
    double    decided_s{-1.0};      ///< When it was decided (continuous GPS seconds; -1: never).
    double    stamp3{0.0};          ///< The third signal's carried re-level stamp at the decision.
    double    absent_since_s{-1.0}; ///< Held and absent since (-1: present).
    int       monitor_bad{0};       ///< Consecutive epochs with the third signal's residual above the monitor's bound.
    bool      monitor_trip{false};  ///< The monitor asks for a release at the next epoch.
    double    released_s{-1.0};     ///< Its last release (-1: never).
    double    settle_w0{0.0};       ///< network.ring_fix.cascade_settle_test: the float difference at the run's start (cycles).
    double    settle_sig0{0.0};     ///< ...and its formal sigma then (cycles); 0: no run start recorded.
};

/// A held cascade link a cut released this epoch, kept for the cut's certification after the solve
/// (network.ring_fix.cascade_cut_certify).
struct RingFixCutCandidate {
    long long n3{0};       ///< Its held third-signal integer at the cut (cycles).
    long long n_ref{0};    ///< Its reference's held integer then (cycles).
    int       cut{0};      ///< The index of the cut it crossed among the epoch's cuts (the certification's group).
    double    decided_s{-1.0};   ///< When the released hold was decided (continuous GPS seconds).
    int         entry_station{-1}; ///< The cut's released edge: its station (roster index).
    std::string entry_sat;         ///< ...its satellite.
    std::string row;               ///< The releasing row's name ("rehost", "returning", "slip", "merge").
};

/// A cascade's run counters.
struct RingFixCascadeCounters {
    long long decided{0};              ///< Decisions.
    long long held_link_epochs{0};     ///< Link-epochs held in the solve.
    long long to_tree{0};              ///< Held links that became tree edges of the third band.
    long long refused_fraction{0};     ///< Link-epochs refused for the fraction.
    long long refused_odds{0};         ///< Link-epochs refused for the odds.
    long long refused_persist{0};      ///< Link-epochs that passed and wait for the persistence.
    long long refused_no_float{0};     ///< Link-epochs without a float.
    long long refused_settle{0};       ///< Decisions that waited for the settle test (network.ring_fix.cascade_settle_test).
    long long refused_consistency{0};  ///< Link-epochs refused by the integer-consistency test (cascade_consistency_alpha).
    long long refused_asked{0};        ///< Link-epochs refused because a question stands at the station (network.station_verdict_ask).
    long long monitor_trips_gross{0};  ///< Releases asked by the t monitor's single-epoch tier (cascade_postfit_monitor).
    long long monitor_trips_level{0};  ///< ...by its level tier.
    long long monitor_trips_fixed{0};  ///< ...by the fixed rule as the monitor's fallback (not counted with it off).
    long long truth_right{0};          ///< Simulation: held link-epochs right against truth in the epoch's frame.
    long long truth_wrong{0};          ///< Simulation: held link-epochs wrong.
    long long decided_truth_wrong{0};  ///< Simulation: decisions wrong.
    std::map<std::string, long long> released;   ///< Releases by cause (pair, slip, drift, monitor, gap, cut, resume).
    // The third band's tree on the pair's forest (network.ring_fix.cascade_tree): its tree edge-epochs by how the walk
    // took them.
    long long tree_edges{0};           ///< Tree edge-epochs of the third band.
    long long tree_pair{0};            ///< ...taken as a tree edge of the pair (lead rank 1).
    long long tree_held{0};            ///< ...taken as a link the pair holds (lead ranks 2 and 3).
    long long tree_other{0};           ///< ...taken otherwise (an incumbent or a new edge of the walk).
    // The log mode (network.ring_fix.cascade_log).
    long long would_hold{0};           ///< Link-epochs that passed the gate for the persistence, traced, not held.
    long long would_truth_wrong{0};    ///< Simulation: of them, wrong against truth in the epoch's frame.
    // Re-hosts of the third band onto held cascade links (network.ring_fix.cascade_rehost_keep).
    long long rehost_kept{0};          ///< Kept at the held integer (the new host's carry on it), a step of 0.
    long long rehost_off_integer{0};   ///< Released: the new host's carry 1e-4 cycle or more off the held integer.
    long long rehost_not_kept{0};      ///< Released for another cause (no carry at the new host, an unknown draft step).
    // Cuts certified from their crossing links (network.ring_fix.cascade_cut_certify).
    long long cut_cert_cuts{0};        ///< Cuts whose crossing held links were released and tested.
    long long cut_cert_certified{0};   ///< ...certified (the step 0).
    long long cut_cert_relinked{0};    ///< Links held again at their integers by a certification.
    long long cut_cert_few{0};         ///< Cuts not certified: fewer than two crossing links read.
    long long cut_cert_odds{0};        ///< ...the step 0 below the pair's odds level.
    long long cut_cert_consistency{0}; ///< ...the links disagree.
    long long cut_cert_truth_wrong{0}; ///< Simulation: links held again at an integer wrong against truth.
};

/**
 * @brief The wait on the settled flag's raise (network.ring_fix.settled_wait_emissions): a satellite in this epoch's
 *        set is flagged only from its (wait + 1)-th consecutive emission in the set.
 * @param in_set The family's set this epoch (the rule's choice).
 * @param run    [in/out] Satellite -> its consecutive emissions in the set; a satellite out of the set leaves it.
 * @param wait   Emissions in the set before the raise (0: the set itself).
 * @return The flagged satellites.
 */
std::set<std::string> ringFixSettledWait(const std::set<std::string>& in_set, std::map<std::string, int>& run,
                                         int wait);

/**
 * @brief Rule "largest" of the settled flags: the largest set of a family's satellites mutually tied through held
 *        links and certified tree edges, whatever receiver roots it, with a minimum and a hysteresis.
 *
 * The links form a graph over receivers and satellites, and the family's tree satellites fall into its components.
 * The incumbent (last epoch's flagged set) is followed into the component that holds most of it; that component is
 * flagged, with this epoch's membership, while it holds at least @p min_sats satellites and no other component holds
 * @p hysteresis more.  Otherwise the largest component is flagged when it holds at least @p min_sats, and none is
 * flagged below.  Ties go to the component whose lexically smallest satellite comes first.
 *
 * @param links      (station index, satellite) of every held link and certified tree edge of the family.
 * @param tree_sats  The family's satellites in its first band's tree.
 * @param incumbent  Last epoch's flagged set (empty at the start).
 * @param min_sats   The fewest satellites a flagged set holds.
 * @param hysteresis The lead another component needs to replace the incumbent.
 * @return The flagged set, whether it changed identity, and the satellites that changed side then.
 */
RingFixLargestSet ringFixLargestSettledSet(const std::vector<std::pair<int, std::string>>& links,
                                           const std::set<std::string>& tree_sats,
                                           const std::set<std::string>& incumbent, int min_sats, int hysteresis);

// ---- Rings and candidates ---------------------------------------------------------------------

/// A link's identity: the station (roster index), the satellite and its pair family's signals.
struct RingFixLinkId {
    int         station{-1};  ///< Roster index.
    std::string sat;          ///< Satellite ("G05").
    std::string sig1;         ///< Band-1 phase signal ("L1C").
    std::string sig2;         ///< Band-2 phase signal ("L2W").
    /// @brief Strict weak order (station, satellite, band 1, band 2).
    /// @param o The other identity.
    /// @return True when this identity sorts first.
    bool operator<(const RingFixLinkId& o) const {
        return std::tie(station, sat, sig1, sig2) < std::tie(o.station, o.sat, o.sig1, o.sig2);
    }
};

/**
 * @brief A link as a run-end line names it: the station, the satellite, the signals and the
 *        ring at the epoch it was counted.  The station is a roster index, named at the run end.
 */
struct RingFixNamedLink {
    int         station{-1};  ///< Roster index.
    std::string sat;          ///< Satellite ("G09").
    std::string signals;      ///< The link's pair ("L1C/L2W"); for a hold row, its signal and pair ("L1C of L1C/L2W").
    int         ring{-1};     ///< Its ring when counted (-1: not in the rings).
    /** @brief Equality of every field.  @param o The other link.  @return True when equal. */
    bool operator==(const RingFixNamedLink& o) const {
        return station == o.station && sat == o.sat && signals == o.signals && ring == o.ring;
    }
};

/**
 * @brief A link as the run-end line prints it: "BOGT00COL-G09 L1C/L2W ring 2".
 * @param l The link.
 * @param station_names The roster's station names (a station outside them prints as "#<index>").
 * @return The text.
 */
std::string ringFixNamedLinkText(const RingFixNamedLink& l, const std::vector<std::string>& station_names);

/// One band's tree and chords, as the rings read them.  Vertices are keys: "R:<station index>"
/// for a receiver, "S:<satellite>" for a satellite (the chain record's keys).
struct RingFixTree {
    /// Tree edges: (child, parent, the child's depth below its component's root).
    std::vector<std::tuple<std::string, std::string, int>> edges;
    /// Chords: (receiver key, satellite key).
    std::vector<std::pair<std::string, std::string>> chords;
};

/// A chord's place in the rings.
struct RingFixRingInfo {
    int         ring{-1};          ///< The larger depth of its two vertices (-1: a vertex not in the tree).
    std::string inner;             ///< The vertex of smaller depth.
    bool        candidate{false};  ///< Every link of the inner vertex towards the root is held.
};

/**
 * @brief The rings of one band's chords and which of them are candidates.
 *
 * A vertex's depth is read from the tree edges (a child's depth is given, its parent's is one
 * less).  A chord's ring is the larger depth of its two vertices and its inner vertex the one of
 * smaller depth.  The chord is a candidate when every link of its inner vertex to a vertex of
 * smaller depth than the inner vertex is held: a tree link always is, a chord when it is in
 * @p held.  A ring-2 chord's inner vertex (a satellite at depth 1) reaches the root through its
 * tree link alone, so ring 2 is always a candidate.
 *
 * @param tree One band's tree edges and chords.
 * @param held The chords held now, as (receiver key, satellite key).
 * @return Every chord of @p tree with its ring, inner vertex and candidacy.
 */
std::map<std::pair<std::string, std::string>, RingFixRingInfo>
ringFixRings(const RingFixTree& tree, const std::set<std::pair<std::string, std::string>>& held);

// ---- The run state ------------------------------------------------------------------------------

/**
 * @brief A held link's crossing of a tracking break of its own under network.ring_fix.resume_response "revalidate":
 *        the integers it held, kept as a hypothesis while the link is not held, until its own float confirms them (the
 *        link is held again), contradicts them, the record expires, or another event ends it.
 *
 * Holds two integers and counts, no level: the carried entries stay the vehicle's, re-opened at the suspension.
 */
struct RingFixCrossing {
    bool               active{false};                     ///< A suspension is open.
    double             since_s{-1.0};                     ///< The resumption epoch (continuous GPS seconds).
    RingFixResumeClass cls{RingFixResumeClass::None};     ///< The resumption's class.
    bool               carry_fresh{false};                ///< The link's carried entries were missing at the resumption.
    long long          n1{0};                             ///< The held band-1 integer.
    long long          n2{0};                             ///< The held band-2 integer.
    int                agree{0};                          ///< Decision epochs in a row at which the float accepted them (ringFixResumeTest).
    int                epochs{0};                         ///< Decision epochs since the suspension.
    double             d_gf_m{0.0};                       ///< The resumption's geometry-free level change (m; 0 when not measured).
};

/// One link's state across epochs.
struct RingFixLink {
    double    lambda1{0.0};          ///< Band-1 wavelength (m).
    double    lambda2{0.0};          ///< Band-2 wavelength (m).
    double    chord_since_s{-1.0};   ///< Start of the current run of epochs at which it is a chord with a float (-1: none).
    double    last_chord_s{-1.0};    ///< Last epoch at which it was a chord with a float (-1: never).
    int       streak{0};             ///< Consecutive candidate epochs that passed with the same integers.
    long long streak_n1{0};          ///< The streak's band-1 integer.
    long long streak_n2{0};          ///< The streak's band-2 integer.
    bool      held{false};           ///< Held now.
    long long n1{0};                 ///< The held band-1 integer (cycles).
    long long n2{0};                 ///< The held band-2 integer (cycles).
    int       ring{-1};              ///< The ring at the decision.
    double    decided_s{-1.0};       ///< When it was decided (continuous GPS seconds; -1: never).
    double    stamp1{0.0};           ///< Band 1's carried re-level stamp when it was decided.
    double    stamp2{0.0};           ///< Band 2's carried re-level stamp when it was decided.
    std::string root;                ///< Its component's root receiver when decided, moved with a pinned handover.
    double    absent_since_s{-1.0};  ///< Held and absent since (-1: present).
    int       monitor_bad{0};        ///< Consecutive epochs above the monitor's bound.
    bool      monitor_trip{false};   ///< The monitor asks for a release at the next epoch.
    double    released_s{-1.0};      ///< Its last release (-1: never).
    bool      wrong_now{false};      ///< The audit found its held integers wrong at the last epoch.
    bool      rebase_stamps{false};  ///< Its carries erased, re-opened or missing: the next stamps are the baseline.
    bool      inherited{false};      ///< Held as an old host of a cut (not decided by the rule).
    bool      oracle{false};         ///< Held by the oracle phase.
    bool      log_decided{false};    ///< Log rule: the rule would have decided it (at least once).
    long long log_n1{0};             ///< Log rule: the first would-be band-1 integer.
    long long log_n2{0};             ///< Log rule: the first would-be band-2 integer.
    // The near-null signature (network.ring_fix.nn_guard, nn_monitor and entry_revalidate each keep it).
    int       nn_n{0};               ///< Code-residual epochs in the moving average since the hold or the guard's last move.
    double    nn_gf_m{0.0};          ///< Moving average of the geometry-free combination of its two post-fit code residuals (m).
    double    nn_if_m{0.0};          ///< Moving average of their ionosphere-free combination (m).
    bool      nn_moved{false};       ///< The guard moved its pair during this hold.
    RingFixCrossing crossing;        ///< network.ring_fix.resume_response "revalidate": the open suspension, if any.
    // A bar on the integers (network.ring_fix.tree_edge_test "cut", network.ring_fix.sign_release): the decision
    // refuses this pair until then.  The cuts re-express it as they re-express a held link (ringFixApplyCuts).
    double    barred_until_s{-1.0};  ///< The bar's end (continuous GPS seconds; -1: no bar).
    long long barred_n1{0};          ///< The barred band-1 integer.
    long long barred_n2{0};          ///< The barred band-2 integer.
    // The sign release (network.ring_fix.sign_release); the bar above holds the released integers.
    RingFixMonitorTrigger monitor_trigger{RingFixMonitorTrigger::Residual};   ///< Which trigger set monitor_trip.
    double    decided_frac{-1.0};    ///< The gate's frac_if at the decision (-1: held without a gate decision).
    double    decided_sigma{-1.0};   ///< The gate's sigma_if at the decision (-1: held without a gate decision).
    bool      sign_bar{false};       ///< The bar comes from a sign release: its end is reported once.
    bool      sign_pending{false};   ///< Released by the sign: its next decision is reported as same or other.
    bool      sign_physical{false};  ///< Decided again on the released integers: the sign no longer acts in this arc.
    double    physical_stamp1{0.0};  ///< Band 1's carried re-level stamp when marked physical (a later one ends the arc).
    double    physical_stamp2{0.0};  ///< Band 2's carried re-level stamp when marked physical.
    // The settle test (network.ring_fix.settle_test): the float and its sigma at the persistence run's first epoch.
    double    settle_nif0{0.0};      ///< n_if at the run's first epoch (cycles of band 1).
    double    settle_sig0{0.0};      ///< Its formal sigma then (cycles).
    // The window test of the wide lane (network.ring_fix.wl_window_test); all at their initial values with it off.
    RingFixWlSums wl_sums;           ///< The single-epoch wide lanes behind the network's float while the link is not held.
    int       wl_due_run{0};         ///< Epochs in a row at which every other test of the epoch passed on one pair.
    int       wl_pass_run{0};        ///< Of them, the last ones in a row at which the window test passed as well.
    long long wl_run_n1{0};          ///< That pair's band-1 integer.
    long long wl_run_n2{0};          ///< That pair's band-2 integer.
    double    wl_due_s{-1.0};        ///< Refuse mode: since when a decision due by the other tests waits (continuous GPS seconds; -1: none).
    long long wl_due_lane{0};        ///< The wide lane it was due on, moved with the frame.
    int       wl_due_truth{0};       ///< Simulation: 1 when that pair was right, 2 when it was wrong, 0 not known.
};

/// One link as the decision reads it after the solve.
struct RingFixDecideObs {
    RingFixLinkId id;                  ///< The link.
    double    lambda1{0.0};            ///< Band-1 wavelength (m).
    double    lambda2{0.0};            ///< Band-2 wavelength (m).
    bool      have_float{false};       ///< A usable two-band float and covariance this epoch.
    double    f1{0.0};                 ///< Band-1 float (cycles).
    double    f2{0.0};                 ///< Band-2 float (cycles).
    double    q11{0.0};                ///< Band-1 variance (cycles^2).
    double    q12{0.0};                ///< Covariance (cycles^2).
    double    q22{0.0};                ///< Band-2 variance (cycles^2).
    int       ring{-1};                ///< Its ring this epoch.
    bool      candidate{false};        ///< Its ring's turn has come.
    bool      asked{false};            ///< A question stands at its station (network.station_verdict_ask, network.station_verdict_question): no new integer.
    bool      one_an_epoch{false};     ///< Its station's links come back after a bar (network/qc/StationBar.hpp): one new integer an epoch there, the most certain first.
    std::string root;                  ///< Its component's root receiver this epoch.
    bool      have_lat1{false};        ///< The lattice implies band 1's integer.
    bool      have_lat2{false};        ///< The lattice implies band 2's integer.
    long long lat1{0};                 ///< That integer (band 1).
    long long lat2{0};                 ///< That integer (band 2).
    bool      carry_ok{false};         ///< Both bands' carried entries exist.
    double    relevel1_s{0.0};         ///< Band 1's carried re-level stamp (0: unstamped).
    double    relevel2_s{0.0};         ///< Band 2's carried re-level stamp (0: unstamped).
    bool      latched{false};          ///< Either band in this epoch's free-epoch latch.
    double    code_event_s{-1.0};      ///< Its satellite's last code-reference move or code-datum re-seed (s; negative: none).
    bool      have_resid{false};       ///< Held links: the post-fit ionosphere-free phase residual was formed.
    double    resid_if_m{0.0};         ///< That residual (m).
    bool      have_b{false};           ///< Held links under sign_release or postfit_monitor: b and elevation were formed.
    double    b_m{0.0};                ///< The narrow-lane projection of the two post-fit phase residuals (m; ringFixSignNarrowLane).
    double    elev_deg{0.0};           ///< The line of sight's elevation (degrees).
    bool      have_code{false};        ///< Held links (nn_guard, nn_monitor or entry_revalidate): both post-fit code residuals formed.
    double    code_gf_m{0.0};          ///< Their geometry-free combination, band 1 minus band 2 (m).
    double    code_if_m{0.0};          ///< Their ionosphere-free combination (m).
    RingFixWlEpoch wl_epoch;           ///< Links not held under network.ring_fix.wl_window_test: the wide lane of this epoch's two codes alone.
    bool      have_truth{false};       ///< Simulation only: the link's true integers in this epoch's frame are known.
    long long truth1{0};               ///< Its true band-1 integer.
    long long truth2{0};               ///< Its true band-2 integer.
    long long tree_off1{0};            ///< Simulation only: what wrong links of the tree put into @ref truth1 (cycles, networkRingFixTruthTree); 0 while they are right.
    long long tree_off2{0};            ///< The same in @ref truth2.
    bool      truth_tied{false};       ///< Simulation only: a held link named wrong where an equally short answer names others in its place.

    /// @brief Whether a pair of integers is right by itself: the true one with the tree's errors taken out.
    /// @param n1 The band-1 integer.
    /// @param n2 The band-2 integer.
    /// @return True when both are; read with @ref have_truth.
    bool trueAt(long long n1, long long n2) const { return n1 == truth1 + tree_off1 && n2 == truth2 + tree_off2; }
};

/// A held link's resumption at one epoch as the release reads it (network.ring_fix.resume_response).
struct RingFixResumeReading {
    RingFixResumeClass cls{RingFixResumeClass::None};   ///< The class (none: no record names a signal of the link).
    double             d_gf_m{0.0};                     ///< The record's geometry-free level change (m; 0 when not measured).
    long long          gap_epochs{0};                   ///< Processed epochs missed.
    int                lli{0};                          ///< 1 when the record carries a loss of lock on a link signal at the return.
};

/// One link as the release reads it before PASS B.
struct RingFixHoldObs {
    bool        present{false};   ///< A chord of both bands' trees this epoch.
    bool        tree_now{false};  ///< A tree link in either band this epoch.
    bool        in_cut{false};    ///< A vertex on the moved side of one of this epoch's cut releases.
    std::string root;             ///< Its component's root receiver this epoch ("" when not found).
    bool        latched{false};   ///< Either band in this epoch's free-epoch latch.
    bool        carry_ok{false};  ///< Both bands' carried entries exist.
    double      stamp1{0.0};      ///< Band 1's carried re-level stamp now.
    double      stamp2{0.0};      ///< Band 2's carried re-level stamp now.
    RingFixResumeReading resume;  ///< The link's own resumption this epoch (read under network.ring_fix.resume_response only).
};

/// What a step did to one link.
struct RingFixEvent {
    enum class Kind : std::uint8_t {
        Hold,     ///< Decided: held from the next epoch.
        Release,  ///< Released, with @ref release.
        Refuse,   ///< Not decided this epoch, with @ref refuse.
    };
    Kind           kind{Kind::Refuse};              ///< What happened.
    RingFixLinkId  id;                              ///< The link.
    RingFixRelease release{RingFixRelease::Slip};   ///< Release: the cause.
    RingFixRefuse  refuse{RingFixRefuse::NotCandidate};  ///< Refuse: the cause.
    RingFixGate    gate;                            ///< The gate's reading (Hold, and Refuse when formed).
    bool           inherited{false};                ///< Hold: an old host of a cut, held at its moved target.
    bool           oracle{false};                   ///< Hold: decided by the oracle phase.
    bool           log_only{false};                 ///< Hold under the log rule: a would-be decision, nothing held.
    RingFixMonitorTrigger trigger{RingFixMonitorTrigger::Residual};   ///< Release of cause Monitor: the trigger.
    RingFixAfterSign after_sign{RingFixAfterSign::None};             ///< Hold: its relation to the last sign release.
    // The window test of the wide lane (network.ring_fix.wl_window_test).
    RingFixWlVerdict wl_window;                     ///< Its reading, formed where every other test of the epoch passed.
    bool             wl_due{false};                 ///< Refuse: a decision due by the other tests starts to wait here.
    bool             wl_ready{false};               ///< Hold in count mode: it had passed for the persistence count as well.
    double           wl_waited_s{-1.0};             ///< Hold in refuse mode: how long the decision waited (s; -1: not at all).
    bool             wl_other_lane{false};          ///< Hold after a wait: on another wide lane than the one it was due on.
};

/// The run counters (the run-end line).
struct RingFixCounters {
    long long epochs_decided{0};          ///< Epochs the decision ran.
    long long withheld_links_kept{0};     ///< Unbroken runs kept over an epoch without a stored solution (link-epochs).
    long long decided{0};                 ///< Holds begun: decided by the rule, set by the oracle phase or inherited.
    long long decided_by_ring[8]{};       ///< Of them, by ring (index 7: ring 7 or more).
    long long held_link_epochs{0};        ///< Held links present at an epoch's decision.
    long long released[kRingFixReleaseCount]{};  ///< Releases by cause.
    long long refused[kRingFixRefuseCount]{};    ///< Link-epochs refused, by cause.
    long long refused_one_an_epoch{0};    ///< Of cause cap: another link of the station had its integer of the epoch after a bar (network/qc/StationBar.hpp).
    long long rows_offered{0};            ///< Hold-table hits in PASS B: rows_injected + rows_gauge_skipped + the three without a column.
    long long rows_injected{0};           ///< Hold rows folded in PASS B.
    long long rows_gauge_skipped{0};      ///< Table hits on a gauge-pinned (tree) arc, never folded.
    long long rows_no_column_index{0};    ///< Table hits without a column: the column index past this epoch's x_lin.
    long long rows_no_column_local{0};    ///< Table hits without a column: not a column of the station this epoch, or a non-finite x_lin.
    long long rows_no_column_eta{0};      ///< Table hits without a column: the row's right-hand side non-finite.
    long long carry_reopened{0};          ///< Carried entries the release re-opened (drop or erase).
    long long audit_right{0};             ///< Held link-epochs whose integers the audit found right.
    long long audit_wrong{0};             ///< Held link-epochs whose integers the audit found wrong.
    long long audit_unlisted{0};          ///< Held link-epochs the audit file does not list.
    long long decided_wrong{0};           ///< Decisions the audit found wrong at the decision.
    long long decided_right{0};           ///< Decisions the audit found right at the decision.
    double    first_hold_s[8]{-1, -1, -1, -1, -1, -1, -1, -1};  ///< First decision by ring (continuous GPS seconds; -1: none).
    // Stage N2.
    long long cuts{0};                    ///< Cut releases seen (per band).
    long long cuts_known{0};              ///< Of them, with a known step.
    long long cuts_known_zero{0};         ///< Of them, with a step of 0 (the frame kept).
    long long reexpressed{0};             ///< Held links re-expressed by a known step.
    long long bars_followed{0};           ///< Bars on integers (or a sign release's pending comparison) re-expressed by a known step.
    long long bars_dropped{0};            ///< Bars (and pending comparisons) ended at a cut with an unknown step.
    long long cut_released{0};            ///< Held links released for crossing a cut with an unknown step (in released[Chain] too).
    long long to_tree{0};                 ///< Held links that became tree edges (left the held set, the chain pins them).
    long long inherited{0};               ///< Old hosts held at their moved target.
    long long root_kept{0};               ///< Held links kept through a pinned root handover.
    long long stamps_rebased{0};          ///< Stamp rebases at the release step (RingFixLink::rebase_stamps).
    long long oracle_decided{0};          ///< Links held by the oracle phase.
    long long oracle_corrected{0};        ///< Held integers the oracle phase set again (they differed from truth).
    long long truth_right{0};             ///< Held link-epochs the truth audit found right, each by its own integers.
    long long truth_wrong{0};             ///< Held link-epochs the truth audit found wrong.
    long long truth_tied{0};              ///< Of them, named on a tie (@ref ringFixTruthTies).
    long long truth_none{0};              ///< Held link-epochs without a true integer (no cycle, no truth row).
    long long truth_tree_right{0};        ///< Link-epochs of the tree the truth audit found right.
    long long truth_tree_wrong{0};        ///< Link-epochs of the tree the truth audit found wrong.
    long long truth_tree_tied{0};         ///< Of them, named on a tie.
    long long truth_tree_open{0};         ///< Link-epochs of the tree that no held link closes: nothing judges them.
    long long decided_truth_wrong{0};     ///< Decisions the truth audit found wrong at the decision.
    long long truth_file_checked{0};      ///< Chord-band-epochs where the truth and the audit file both give an integer.
    long long truth_file_mismatch{0};     ///< Of them, where they differ.
    // Stage N2b.
    long long cuts_held_first{0};         ///< Cuts whose moved side re-attached through a held link the walk took first.
    long long cuts_held_first_zero{0};    ///< Of them, with a known step of 0.
    long long rehost_kept{0};             ///< Chain re-hosts onto a held link kept, not released (rehost_keep_carry): the host's carry on the held integer.
    long long rehost_off_integer{0};      ///< Re-hosts onto a held link released: the host's carry 1e-4 cycle or more off the held integer.
    long long rehost_not_kept{0};         ///< Re-hosts onto a held link released for another cause (no carry, an unknown draft step).
    long long settled_signal_epochs{0};   ///< Satellite-signal-epochs of held families flagged settled (settled_flags).
    long long unsettled_signal_epochs{0}; ///< Satellite-signal-epochs of held families not flagged settled.
    long long settled_flips{0};           ///< Changes of a satellite signal's settled flag between consecutive epochs.
    long long settled_identity_changes{0}; ///< Rule "largest": changes of a family's flagged set to another component.
    long long settled_side_changes{0};    ///< Rule "largest": satellites that changed side at those changes.
    long long settled_wait_held{0};       ///< The wait: satellite-signal-epochs in the set held back before the raise.
    long long reattached{0};              ///< Re-attachments through a held link (one per released edge the walk took first).
    long long held_first_kept{0};         ///< Held links crossing those cuts that stay held, re-expressed or not (no entry links).
    long long cut_released_usable{0};     ///< Held links released across an unknown step while usable (not latched, monitor not tripped).
    long long cuts_nested{0};             ///< Cuts whose whole moved side holds a release of its own.
    long long release_floored{0};         ///< Carried entries the release floor re-opened (the vehicle's drop alone stayed tighter).
    long long log_truth_right{0};         ///< Log rule: would-be decisions at the true integers (simulation only).
    long long log_truth_wrong{0};         ///< Log rule: would-be decisions off the true integers (simulation only).
    long long oracle_waited{0};           ///< Oracle holds put off an epoch (released, latched, re-levelled or no carry).
    long long log_links{0};               ///< Log rule: links the rule would have decided.
    long long log_link_epochs{0};         ///< Log rule: link-epochs at which it would have decided.
    long long log_changed{0};             ///< Log rule: would-be decisions with integers other than the link's first.
    // Stages N2c and O1.
    long long excluded_link_epochs{0};    ///< Chord link-epochs of pair families outside network.ring_fix.pairs (never decided).
    long long mask_epochs{0};             ///< Simulation only: epochs at which the slip mask removed the masked arc's flags.
    long long mask_keys_removed{0};       ///< Of them, the latch, funnel and bridge-pend entries removed.
    long long mask_carries_restored{0};   ///< Of them, carried entries the epoch's drains had changed, restored.
    // The re-attachment of untied satellites (network.ring_fix.reattach).
    long long untied_requests{0};         ///< Moves requested (one per satellite and family).
    long long untied_applied{0};          ///< Band-moves the election applied: the walk took the chosen arc.
    long long untied_missed{0};           ///< Band-moves not applied: the arc absent, or the satellite reached another way.
    long long untied_few{0};              ///< Satellite-epochs past the dwell with too few candidates (no move).
    long long untied_spread{0};           ///< Satellite-epochs past the dwell whose candidates disagree (no move).
    long long untied_converging{0};       ///< Satellite-epochs past the dwell whose candidates agree on a small offset (no move).
    long long untied_held_off{0};         ///< Satellite-epochs past the dwell within a moved satellite's hold-off (no move).
    long long untied_flagged_after{0};    ///< Moved satellites flagged within kRingFixReattachWatchS of the move.
    long long untied_unflagged_after{0};  ///< Moved satellites not flagged within it.
    // The near-null guard (network.ring_fix.nn_guard).
    long long nn_link_checks{0};          ///< Held chord-epochs checked (moving average full, satellite and receiver groups formed).
    long long nn_flagged{0};              ///< Of them, a deviation that fits a near-null step with a small ionosphere-free deviation.
    long long nn_refused_if{0};           ///< Of them, a step-sized geometry-free deviation refused for its ionosphere-free one.
    long long nn_moves{0};                ///< Pairs moved by -k (3, 4).
    long long nn_moves_one{0};            ///< Of them, by one step.
    long long nn_releases{0};             ///< Chords released: at a second flag, or at the first (nn_guard_release).
    long long nn_reopened{0};             ///< Carried entries re-opened after a move.
    // The check of held entries to the tree (entry_revalidate, or resume_response not "off": the gap part).
    long long entry_checked{0};           ///< Cuts (per band) whose entry link was usable (held, not latched, not tripped).
    long long entry_known{0};             ///< Of them, the entry's held integer taken as a known step.
    long long entry_refused_unchecked{0}; ///< Refused: the link came back across a gap and its held pair was not measured.
    long long entry_refused_shifted{0};   ///< Refused: the gap re-entry test found the held pair shifted.
    long long entry_refused_signature{0}; ///< Refused: the near-null signature sits at a whole step.
    // The same check of a re-host onto a usable held link (with rehost_keep_carry), per band.
    long long keep_checked{0};            ///< Kept re-hosts onto a usable held link whose entry was checked.
    long long keep_known{0};              ///< Of them, the held integer taken as a known step (kept at a step of 0).
    long long keep_refused_unchecked{0};  ///< Refused: back across a gap, the held pair not measured across it.
    long long keep_refused_shifted{0};    ///< Refused: the gap re-entry test found the held pair shifted.
    long long keep_refused_signature{0};  ///< Refused: the near-null signature sits at a whole step.
    // The names behind the counts.  Filled serially (the decision, the station tally in
    // station order); read by the run-end lines only.
    std::map<std::string, long long> pair_link_epochs;   ///< Chord link-epochs considered, per listed pair "E:L1C/L5Q" (network.ring_fix.pairs set only).
    BoundedTally<std::string> excluded_families;         ///< Chord link-epochs not considered, by family "E:L1X/L5X" (the first ten).
    BoundedTally<RingFixNamedLink> rows_skipped_links[kRingFixRowSkipCount];   ///< Hold-table hits not folded, by cause (index RingFixRowSkip), the first ten links.
    BoundedTally<RingFixNamedLink> refused_links[kRingFixRefuseCount];        ///< Link-epochs refused, by cause (index RingFixRefuse), the first ten links.
    // network.ring_fix.resume_response: the responses to a tracking break of the link's own, by class (index
    // RingFixResumeClass).  All 0 with the key off.
    long long resume_kept_clean{0};                              ///< Clean resumptions met on held links: the hold kept.
    long long resume_released[kRingFixResumeClassCount]{};       ///< Holds released at the resumption or by a stop.
    long long resume_suspended[kRingFixResumeClassCount]{};      ///< "revalidate": holds suspended at the resumption.
    long long resume_revalidated[kRingFixResumeClassCount]{};    ///< ...held again at their integers (the float confirmed them).
    long long resume_contradicted[kRingFixResumeClassCount]{};   ///< ...given up: the float decided other integers.
    long long resume_expired[kRingFixResumeClassCount]{};        ///< ...given up: not confirmed within the run's window_s.
    long long resume_ended[kRingFixResumeClassCount]{};          ///< ...given up: a slip, a chain event or a new resumption.
    long long resume_fresh{0};                                   ///< Responses (release or suspension) at which the link's carry was missing.
    BoundedTally<RingFixNamedLink> resume_links;                 ///< The first ten links that responded.
    long long readings_ahead_stations{0};  ///< network.parallel_ring_fix_readings: station-epochs whose chord readings were computed ahead in parallel.
};

/// A move of the re-attachment waiting for the next election (network.ring_fix.reattach).
struct RingFixUntiedMove {
    int         station{-1};   ///< The chosen station (roster index).
    std::string family;        ///< Its family, "<constellation key>:<signal 1>/<signal 2>".
};

/// What one election did with a move of the re-attachment, per band (network.ring_fix.reattach).
struct RingFixUntiedOutcome {
    std::string family;        ///< The family, "<constellation key>:<signal 1>/<signal 2>".
    std::string signal;        ///< The band's signal.
    std::string sat;           ///< The satellite.
    int         station{-1};   ///< The chosen station (roster index).
    int         taken{-1};     ///< The station of the edge the walk took for the satellite (-1: none).
    bool        applied{false};   ///< The walk took the chosen arc.
};

struct RingFixTruth;   // below: the fixture's truth (simulation only)

// ---- The tree-edge test (network.ring_fix.tree_edge_test) --------------------------------
// A tree edge of the chain scored against the float chords that cross it (arcgraph::crossingScores): an edge
// whose crossing chords agree on one non-zero remainder is flagged; under "cut" it is cut at the next election
// (cause tree_edge_split).  Functions: network/ar/RingFixTreeEdge.hpp.

/// The test's mode.
enum class RingFixTreeEdgeMode : std::uint8_t {
    Off,    ///< Not run (default; the build is identical).
    Flag,   ///< The score and the flag, measure only.
    Cut,    ///< The flag, and the flagged edge cut at the next election.
};

/// @brief The mode's name ("off", "flag", "cut").
/// @param m The mode.
/// @return Its name.
const char* ringFixTreeEdgeModeName(RingFixTreeEdgeMode m);

// The flag's numbers, fixed before the test's first run (network/ar/RingFixTreeEdge.hpp describes the flag).
inline constexpr double kRingFixTreeEdgeNear = 0.1;       ///< The share's bound: within this of the mean (cycles).
inline constexpr double kRingFixTreeEdgeMinAbsMean = 0.2; ///< |m| at or above this (cycles).
inline constexpr int    kRingFixTreeEdgeMinChords = 5;    ///< n at or above this.
inline constexpr int    kRingFixTreeEdgeStanding = 5;     ///< Consecutive sampled epochs before the flag.
inline constexpr int    kRingFixTreeEdgeStride = 4;       ///< Sampled at every fourth epoch the ring fix decides.
inline constexpr double kRingFixTreeEdgeBarS = 3600.0;    ///< "cut": the cut link's integers are refused this long (s).

/**
 * @brief The null's 99.9 % quantile of the share s for n crossing chords (from the scores of every
 *        edge-epoch of the two valid simulator runs, 0 wrong held).
 *
 * Narrow lane (GPS; BeiDou takes the same column, the null having no BeiDou run): 1.000 (n 5 to 7), 1.000 (8 to
 * 11), 0.933 (12 to 19), 0.850 (20 to 39), 0.729 (40 and more).  Wide lane (Galileo E1/E5a): 1.000, 1.000, 0.889,
 * 0.897, 0.700.  Below 12 chords the flag cannot fire (s cannot exceed 1).
 *
 * @param wide_lane True for a family read in the wide lane.
 * @param n         Crossing chords (at least kRingFixTreeEdgeMinChords).
 * @return The quantile; the flag needs s above it.
 */
double ringFixTreeEdgeQuantile(bool wide_lane, int n);

/// One tree edge's state in the test.
struct RingFixTreeEdgeLink {
    int    standing{0};      ///< Consecutive sampled epochs meeting the flag's condition.
    bool   flagged{false};   ///< Flagged now.
    double flag_s{-1.0};     ///< When the flag rose (continuous GPS seconds; -1: not flagged).
};

/// What a requested cut became at the election that read it.
enum class RingFixTreeEdgeCutOutcome : std::uint8_t {
    Pending,    ///< Requested; no election has read it yet.
    Deseated,   ///< The edge lost its seat and its child re-attached through another edge (the chain's de-seat).
    InPlace,    ///< No other route reached the child: the edge stayed, released with an unknown step (the slip row's release).
    Gone,       ///< The edge was no tree edge at that election (it had left the tree by itself).
};

/// @brief The outcome's name ("pending", "deseated", "in_place", "gone").
/// @param o The outcome.
/// @return Its name.
const char* ringFixTreeEdgeCutOutcomeName(RingFixTreeEdgeCutOutcome o);

/// One cut of the tree-edge test, from its request (at a sampled decision) to the link's next decision.
struct RingFixTreeEdgeCut {
    std::string group;            ///< The band-1 group of the edge's pair family ("G|L1C"), as the chain names its bands.
    std::string sig2;             ///< The family's band-2 signal.
    bool        wide_lane{false}; ///< The family is read in the wide lane.
    int         n{0};             ///< The score at the request: crossing chords,
    double      m{0.0};           ///< ...their circular mean (cycles),
    double      s{0.0};           ///< ...and the share near it.
    int         k{0};             ///< The step the mean implies (narrow-lane families; 0 on the wide lane).
    double      flag_s{-1.0};     ///< When the edge's flag rose (continuous GPS seconds).
    double      request_s{-1.0};  ///< When the cut was requested.
    bool        have_bar{false};  ///< The edge's pins on both bands were read at the request.
    long long   bar_n1{0};        ///< The band-1 pin's integer at the request (the integer the cut bars).
    long long   bar_n2{0};        ///< The band-2 pin's integer at the request.
    RingFixTreeEdgeCutOutcome outcome{RingFixTreeEdgeCutOutcome::Pending};   ///< What the election did.
    double      cut_s{-1.0};      ///< The election's epoch.
    bool        returned{false};  ///< The link was seen as a chord with a float after the cut.
    bool        screen{false};    ///< Asked for by the link ionosphere screen, not by the crossing score.
    /// Asked by the test of the held integers after a stop of the network (network/ar/RingFixStopTest.hpp), not by the
    /// tree-edge test: answered there, with its own counters and events, and no integer is barred.
    bool        stop_test{false};
};

/// A tree edge the test after a stop of the network named (network/ar/RingFixStopTest.hpp), until its story ends: from the
/// naming over the election that unseats it to its next hold as an ordinary link.
struct RingFixStopEdge {
    std::string sig2;             ///< The pair's band-2 signal (band 1 is in the key).
    double      T{0.0};           ///< Its statistic,
    double      bound{0.0};       ///< ...the level's bound,
    double      named_s{-1.0};    ///< ...and when it was named (continuous GPS seconds).
    bool        have_pins{false}; ///< Both its pins were whole numbers of cycles:
    long long   n1{0};            ///< ...on band 1,
    long long   n2{0};            ///< ...and on band 2.
    RingFixTreeEdgeCutOutcome outcome{RingFixTreeEdgeCutOutcome::Pending};   ///< What the election did.
    double      unseated_s{-1.0}; ///< That election's epoch.
    bool        returned{false};  ///< The arc was seen as an ordinary link after it.
};

/// The test's run state and counters.
struct RingFixTreeEdgeTest {
    long long epochs{0};    ///< Epochs the ring fix decided (the sampling counter).
    long long sampled{0};   ///< Sampled epochs.
    long long scored{0};    ///< Edge-epochs scored with at least kRingFixTreeEdgeMinChords crossing chords.
    long long flags{0};     ///< Flags raised.
    long long clears{0};    ///< Flags cleared (by the score or by the edge leaving the tree).
    double    score_ms{0.0};  ///< Wall time of the test's sampled epochs (ms): its cost against the epoch wall.
    std::map<net::ArcTuple, RingFixTreeEdgeLink> edges;   ///< (station, satellite, band-1 signal) -> its state.
    BoundedTally<RingFixNamedLink> flagged_links;          ///< The first ten edges flagged.
    // Filled under "cut" and, whatever the mode, by the link ionosphere screen and the test after a network stop.
    std::map<net::ArcTuple, RingFixTreeEdgeCut> requests; ///< Cuts requested, read by the next election (chainArcCut).
    std::map<net::ArcTuple, RingFixTreeEdgeCut> cut;      ///< Answered, until the next decision (a screen's: window_s).
    long long requested{0};   ///< Cuts requested.
    long long deseated{0};    ///< ...that de-seated the edge,
    long long in_place{0};    ///< ...released it in place,
    long long gone{0};        ///< ...found it gone.
    long long returned{0};    ///< Cut links seen again as a chord with a float.
    long long decided_same{0};   ///< Cut links decided again at the barred integers (after the bar).
    long long decided_new{0};    ///< Cut links decided again at other integers.
    long long decided_right{0};  ///< Simulation only: of the decisions after a cut, at the true integers.
    long long decided_wrong{0};  ///< Simulation only: ...at other integers.
    std::map<std::string, std::map<int, long long>> cuts_by_hour;   ///< Band-1 group -> hour from the first decision -> cuts made.
    BoundedTally<RingFixNamedLink> cut_links;   ///< The first ten edges cut.
};

// ---- The windowed residual monitor (network.ring_fix.window_monitor; measure only) ----------------
// Nothing is released and no product changes: the monitor forms its statistics on every held
// link, writes them to network_ring_fix_window.csv, and raises a RINGFIX event at the open and at the close of each
// episode, per form.  Functions: network/ar/RingFixWindow.hpp.

/// The monitor's forms: three fixed forms and the scaled sums with the two class choices.
enum class RingFixWindowForm : std::uint8_t {
    O2b,             ///< Two-sided CUSUM of the residual in metres (k 6 mm, h 0.4 m-epochs).
    O1,              ///< Mean of the last 40 min of residuals at 8 mm or more (80 % of the window present).
    O2a,             ///< 40 consecutive residuals of one sign at 4 mm or more.
    ScaledStation,   ///< Two-sided CUSUM in units of the station class's robust scale (h 95).
    ScaledNetwork,   ///< The same with the network receiver class's scale (h 105).
};
inline constexpr std::size_t kRingFixWindowFormCount = 5;   ///< Number of RingFixWindowForm values.

/// @brief The form's name in events, trace columns and run-end lines ("o2b", "o1", "o2a", "scaled_station",
///        "scaled_network").
/// @param f The form.
/// @return Its name.
const char* ringFixWindowFormName(RingFixWindowForm f);

// The three fixed forms (O2b, O1, O2a), their numbers set on 2026-11-19.
inline constexpr double kRingFixWindowO2bKM = 0.006;     ///< O2b reference k (m).
inline constexpr double kRingFixWindowO2bHM = 0.4;       ///< O2b threshold h (m-epochs); trips at or above.
inline constexpr double kRingFixWindowO1S = 2400.0;      ///< O1 window (s, 40 min).
inline constexpr double kRingFixWindowO1MeanM = 0.008;   ///< O1 trip: |mean| at or above (m).
inline constexpr double kRingFixWindowO1Cover = 0.8;     ///< O1: share of the window's epochs present.
inline constexpr int    kRingFixWindowO2aEpochs = 40;    ///< O2a run length (consecutive residuals with a value).
inline constexpr double kRingFixWindowO2aM = 0.004;      ///< O2a: |residual| at or above (m).
// The scaled statistic (its sums and its scale: network/ar/RingFixWindow.hpp).
inline constexpr double kRingFixWindowScaleS = 3600.0;   ///< The class scale's trailing span (s): (t - 1 h, t].
inline constexpr double kRingFixWindowMadToSigma = 1.4826;   ///< Robust scale = this times the MAD about the median.
/// Other held links with a residual in the trailing hour below which the class scale is not formed (the
/// link-epoch is counted unscaled).  The same number of stations makes a receiver type a class of its own
/// (ringFixWindowRxClasses, network/ar/RingFixWindow.hpp).
inline constexpr int    kRingFixWindowMinOthers = 3;
/// Trip levels of the scaled sums (trip above h), from an offline replay at the residual monitor's own rate,
/// 1.21 trips per 1000 clean held link-hours.  That replay formed the scale as the median of each link's
/// hourly robust scale; this monitor forms it as the robust scale of the other links' residuals over the
/// trailing hour (ringFixWindowScale, network/ar/RingFixWindow.hpp), so its own rate at these levels can
/// differ from the replay's.
inline constexpr double kRingFixWindowHStation = 95.0;
inline constexpr double kRingFixWindowHNetwork = 105.0;   ///< See kRingFixWindowHStation.
/// The share of a one-cycle (1, 1) error's ionosphere-free footprint left on the held link's residual: 13.5 mm of
/// the Galileo E1/E5a footprint c / (f1 + f5) = 108.94 mm, the median of the observed one-cycle pairs.  The
/// reference d of a link is half of this share of its own pair's footprint (ringFixWindowReference).
inline constexpr double kRingFixWindowFootprintShare = 0.0135 / 0.10894;
/// share_sta / share_sat (columns of network_ring_fix_window.csv): a neighbour counts as disturbed when its mean
/// residual over the overlap is at least this (m, either sign), among neighbours with at least
/// kRingFixWindowShareOverlapS of overlap.
inline constexpr double kRingFixWindowShareM = 0.004;
inline constexpr double kRingFixWindowShareOverlapS = 1800.0;   ///< See kRingFixWindowShareM (s).

// ---- The sign release (network.ring_fix.sign_release) ----
// The statistic lives in the window monitor (network/ar/RingFixWindow.hpp, ringFixSignStep); its trip is the residual
// monitor's (release cause Monitor, trigger Sign).  Its forms: the narrow-lane projection
// b = (r1 - gamma r2) / (1 + gamma^2), gamma = (lambda1 / lambda2)^2, of the held link's two post-fit phase residuals;
// its trailing 30-minute mean within the hold; z = mean / (1.4826 median |mean|) over the other held links of the
// mean's elevation band in the trailing hour.
inline constexpr double kRingFixSignWindowS = 1800.0;   ///< The trailing mean's span (s): (t - 30 min, t].
inline constexpr int    kRingFixSignMinRows = 48;       ///< Rows the trailing mean needs (80 % of 60 at 30 s).
inline constexpr double kRingFixSignScaleS = 3600.0;    ///< The null scale's trailing span (s): (t - 1 h, t].
inline constexpr double kRingFixSignZ = 5.0;            ///< The limit on |z| (past it: above).
inline constexpr int    kRingFixSignEpochs = 20;        ///< Consecutive held epochs past the limit that trip it.
inline constexpr double kRingFixSignBarS = 3600.0;      ///< The released integers' bar (s).
inline constexpr int    kRingFixSignBands = 4;          ///< Elevation bands: [0, 20), [20, 35), [35, 50), [50, 90] degrees.

/// The sign statistic's episode: what the run of one hold did when it reached kRingFixSignEpochs.
enum class RingFixSignAction : std::uint8_t {
    Trip,        ///< The monitor's trip set: released at the next epoch.
    BelowLimit,  ///< The hold was decided at a fraction under network.ring_fix.sign_release_min_frac: no trip.
    Physical,    ///< The link is marked physical in this arc: no trip.
};

/// @brief The action's name in events ("release", "below_limit", "physical").
/// @param a The action.
/// @return Its name.
const char* ringFixSignActionName(RingFixSignAction a);

/// One held link's state in the sign statistic (the window restarts at a new hold; the null entries do not).
struct RingFixSignLink {
    int       index{-1};             ///< The link's index in the band buffers (stable for the run).
    double    hold_s{-1.0};          ///< decided_s of the watched hold; another value is a new hold.
    double    frac{-1.0};            ///< The hold's decision fraction (the gate's at the decision, else at first sight).
    double    sigma{-1.0};           ///< Its sigma_if (-1: none).
    std::deque<std::tuple<double, double, double>> rows;   ///< (time, b, elevation) of the hold's rows in the window.
    int       run{0};                ///< Consecutive held epochs with |z| past the limit.
    bool      opened{false};         ///< This hold's run reached kRingFixSignEpochs (one episode per hold).
    std::deque<std::tuple<double, int, double>> own;   ///< Its own null entries: (time, band, |mean|), trailing hour.
};

/// One held link's state in the post-fit monitor (network.ring_fix.postfit_monitor).
struct RingFixPostfitLink {
    double hold_s{-1.0};       ///< The hold it belongs to (RingFixLink::decided_s): a new hold restarts it.
    double last_s{-1.0};       ///< Its last epoch in the monitor: a missed epoch restarts it.
    std::deque<double> r;      ///< Its last kRingFixPostfitLevelEpochs ionosphere-free post-fit residuals (m), oldest first.
    int gross_run{0};          ///< Consecutive epochs with its single-epoch statistic above that tier's bar.
    int level_run{0};          ///< Consecutive epochs with its level statistic above that tier's bar.
};
/// The held-link post-fit monitor (network.ring_fix.postfit_monitor): in place of the fixed 30 mm for 4 epochs, two
/// tiers, each a robust statistical test of the held link against the other held links of the same epoch
/// (network/qc/CrossSectionTest.hpp): the link's distance from the median of the held links of its elevation band over
/// their median absolute deviation, against the critical value of Student's t at kRingFixPostfitAlpha, with the degrees
/// of freedom estimated from the pooled recent epochs (fixed at 3, a gross-error test, below 100 pooled values).
/// Single-epoch tier: the ionosphere-free post-fit residual beyond its critical value for kRingFixPostfitGrossRun
/// epochs running; level tier: the kRingFixPostfitLevelEpochs-epoch mean beyond its critical value for
/// kRingFixPostfitLevelRun epochs running (both runs derived from a per-hold false-release probability). The level needs its
/// epochs by definition; the single-epoch tier covers a hold's first ones. With fewer than 8 held links at the epoch
/// there is no test and the fixed rule stands; below 100 pooled values the fixed rule acts beside the t(3) test.
/// The degrees of freedom rest on the last kCrossSectionPoolEpochs epochs' values of the same run (one parameter,
/// steadied). A level shared by a station's held links at the epoch is the station's, not a link's (a fast wet-delay
/// change, as MAJU00MHL on 2026 day 147): the stations' median levels are tested against each other in the same form,
/// a station beyond its critical value is named a station event, and its links' level test runs on the level less
/// the station's median level.
struct RingFixPostfitMonitor {
    std::map<RingFixLinkId, RingFixPostfitLink> links;   ///< Per held link.
    double    prev_epoch_s{-1.0};    ///< The previous epoch the monitor ran.
    bool      formed{false};         ///< The single-epoch cross-section was usable this epoch (else the fixed rule).
    bool      cold_now{false};       ///< ...but its tail stood at 3 (under 100 pooled values): the fixed rule acts too.
    long long link_epochs{0};        ///< Held link-epochs with a residual and an elevation.
    long long tested_gross{0};       ///< ...tested by the single-epoch tier.
    long long tested_level{0};       ///< ...tested by the level tier.
    long long no_cross{0};           ///< ...in an epoch without a usable cross-section (fewer than 8 held links).
    long long fallback_link_epochs{0};   ///< Held link-epochs under the fixed rule (no cross-section, or a cold one).
    long long cold_epochs{0};        ///< Epochs whose single-epoch tail was fixed at 3 (under 100 pooled values).
    long long trips_gross{0};        ///< Trips set by the single-epoch tier.
    long long trips_level{0};        ///< Trips set by the level tier.
    long long trips_fallback{0};     ///< Trips set by the fixed rule acting as the named fallback (small cross-sections).
    long long station_named{0};      ///< Station-epochs named as a station event (a level shared by the station's links).
    long long tested_level_c{0};     ///< Level tests run on the level less the station's common part (named stations).
    std::map<int, long long> named_by_station;   ///< Station index -> epochs named as a station event.
    CrossSectionPool pool_gross;     ///< The single-epoch tier's recent standardized values (its tail estimate).
    CrossSectionPool pool_level;     ///< The level tier's.
    CrossSectionPool pool_level_c;   ///< The level less the station's common part.
    CrossSectionPool pool_station;   ///< The stations' median levels (the station-event test).
    double    max_v_gross{0.0};      ///< The largest single-epoch statistic at a trip (MAD units).
    double    max_v_level{0.0};      ///< The largest level statistic at a trip (MAD units).
    double    next_course_s{-1.0};   ///< The next time a point of the tails' course is kept.
    /// The tails' course: (time, single-epoch nu, its critical value, level nu, its critical value) at the first epoch
    /// of every hour with a usable cross-section.
    std::vector<std::tuple<double, double, double, double, double>> course;
};
/// The level's span (epochs): 5 minutes at 30 s.
inline constexpr std::size_t kRingFixPostfitLevelEpochs = 10;
/// The two-sided level of each statistic's test.
inline constexpr double kRingFixPostfitAlpha = 1.0e-4;
/// The fit point of the degrees of freedom (two-sided tail of the cross-section's 95 % point).
inline constexpr double kRingFixPostfitFitP2 = 0.05;
/// The per-hold false-release probability the runs are chosen for: about one false release per 1,000 holds.
inline constexpr double kRingFixPostfitHoldFalseP = 1.0e-3;
/// The single-epoch tier's run (epochs): the smallest k whose per-hold false-release probability
/// 1 - exp(-H p (1 - q) q^(k-1)) is at most kRingFixPostfitHoldFalseP on the 2026 reference beds (p the exceedance
/// rate, q its continuation probability, H the mean hold life; worst bed p 2.3e-4, q 0.16, H 232: k = 4, 1.8e-4).
inline constexpr int kRingFixPostfitGrossRun = 4;
/// The level tier's run (epochs), chosen the same way (worst bed p 4.0e-4, q 0.54, H 199: k = 7, 9.2e-4).
inline constexpr int kRingFixPostfitLevelRun = 7;
/// Held links an elevation band needs for its own centre and scale (else every band together).
inline constexpr std::size_t kRingFixPostfitBandMin = 20;
/// Held links with a full level a station needs for its common level (the station-event test).
inline constexpr std::size_t kRingFixPostfitStationMin = 4;

/// The settle test before a decision (network.ring_fix.settle_test). A link in its persistence run
/// carries s = (n_if(t) - n_if(t0)) / sqrt(sigma_if(t0)^2 - sigma_if(t)^2), its float's change over the run against
/// what two nested estimates of one constant allow (t0 the run's first epoch). A decision that reaches its persistence
/// count waits (refusal Settle, the count kept) while its s stands out of the same epoch's other candidates: the
/// robust standardization v = |s - median| / MAD and Student's t at kRingFixSettleAlpha, the degrees of freedom on the
/// pooled recent epochs (network/qc/CrossSectionTest). With fewer than 8 candidates there is no test.
struct RingFixSettle {
    CrossSectionPool pool;           ///< The candidates' recent standardized values (the tail estimate).
    long long tested{0};             ///< Decisions tested.
    long long held{0};               ///< Decisions held (refusal Settle).
    long long held_after_release{0}; ///< ...of links released earlier in the run.
    long long untested{0};           ///< Decisions without a usable cross-section (decided as without the test).
    double    max_v{0.0};            ///< The largest v held.
};
/// The settle test's level: a wait costs minutes, a wrong hold about half an hour (2026 day 147),
/// so the test is set to wait one decision in a hundred that would have settled.
inline constexpr double kRingFixSettleAlpha = 1.0e-2;
/// The fit point of its degrees of freedom (the 95 % point: the candidates' cross-section is small).
inline constexpr double kRingFixSettleFitP2 = 0.05;

/// The window test of the wide lane before a decision (network.ring_fix.wl_window_test): its setting and its counters.
/// The test and the sums are in network/ar/RingFixWideLaneWindows.hpp, each link's sums in @ref RingFixLink::wl_sums.
/// The sums hold the epochs behind the network's float and no others: they are emptied when either band is born,
/// dropped or latched free, when the link was a tree edge meanwhile, and at a hold.  In refuse mode a decision that has
/// passed the tests before this one for the persistence count is due from there on (the wide lane's bound and the tests
/// after it are not asked): it comes later (on the same lane or on another) or its arc ends first.
struct RingFixWlWindow {
    RingFixWlWindowMode mode{RingFixWlWindowMode::Off};   ///< Off, count or refuse.
    double    min_log_odds{0.0};       ///< The odds asked for (natural logarithm).
    long long epochs_entered{0};       ///< Link-epochs that entered a link's sums.
    long long epochs_no_code{0};       ///< Link-epochs with a float whose two codes were not both in the solve.
    long long emptied_born{0};         ///< Sums emptied at a birth, a drop or a latch of either band.
    long long emptied_tree{0};         ///< Sums emptied because the link was a tree edge meanwhile.
    long long read{0};                 ///< Link-epochs read: every other test of the epoch had passed.
    long long passed{0};               ///< Of them, passed.
    long long not_passed{0};           ///< Of them, formed and not passed.
    long long too_young{0};            ///< Of them, on an arc too short for the windows (never passed).
    long long decisions{0};            ///< Decisions made with the test on.
    long long count_not_ready{0};      ///< Count mode: of them, not passed for the persistence count at the decision.
    long long count_truth[2][2]{};     ///< Count mode, simulation: decisions by [ready][right].
    long long due{0};                  ///< Refuse mode: decisions due by the other tests that had to wait.
    long long due_truth[2]{};          ///< Refuse mode, simulation: of them, by [right].
    long long due_same_lane{0};        ///< Of the waiting ones, came later on the lane they were due on.
    long long due_other_lane{0};       ///< Of the waiting ones, came later on another lane.
    long long due_never{0};            ///< Of the waiting ones, the arc ended first.
    long long came_truth[2][2]{};      ///< Refuse mode, simulation: waiting decisions that came, by [due on the right pair][came on the right pair].
    std::vector<double> waited_s;      ///< The waits of those that came (s).
};

/// The sign statistic's run state and counters (network.ring_fix.sign_release).
struct RingFixSignMonitor {
    std::map<RingFixLinkId, RingFixSignLink> links;   ///< Every link watched.
    int       next_index{0};                          ///< The next link index.
    /// Per elevation band: the trailing hour's (time, link index, |trailing mean|) of every held link with a mean.
    std::deque<std::tuple<double, int, double>> buf[kRingFixSignBands];
    std::map<int, int> members[kRingFixSignBands];    ///< Per band: link index -> its entries in buf.
    bool      trace{false};          ///< network.ring_fix.trace_sign: network_ring_fix_sign.csv (measure only).
    /// Per class choice (0 the station class, 1 the network receiver class) and class key: the trailing hour's (time,
    /// link index, |trailing mean|) of every held link with a mean; filled only with the trace.
    std::map<std::string, std::deque<std::tuple<double, int, double>>> cls_buf[2];
    std::map<std::string, std::map<int, int>> cls_members[2];   ///< Per choice and key: link index -> its entries.
    long long link_epochs{0};        ///< Held link-epochs watched.
    long long with_b{0};             ///< Of them, with both bands' residuals (b formed).
    long long formed{0};             ///< Of them, with the trailing mean formed.
    long long with_z{0};             ///< Of them, with z formed (a band scale behind the mean).
    long long opened{0};             ///< Episodes: tripped + below_limit + physical.
    long long tripped{0};            ///< Of them, monitor trips set.
    long long below_limit{0};        ///< Of them, on holds decided at a fraction under the limit.
    long long physical{0};           ///< Of them, on links marked physical.
    long long released{0};           ///< Monitor releases with the sign as trigger (each sets the bar).
    long long released_residual{0};  ///< Monitor releases by the residual or a post-fit tier (not the neighbours').
    long long bars_ended{0};         ///< Sign bars that ran out.
    long long held_in_bar{0};        ///< Held link-epochs (on other integers) inside a sign bar.
    long long after_same{0};         ///< Next decisions on the released integers (each marks the link physical).
    long long after_other{0};        ///< Next decisions on other integers.
    long long physical_ended{0};     ///< Physical marks ended with the arc (a re-level, a chord gap, a slip, refloat or gap release).
    double    time_ms{0.0};          ///< The statistic's own time (ms).
    BoundedTally<RingFixNamedLink> released_links;   ///< The first ten links the sign released.
    BoundedTally<RingFixNamedLink> physical_links;   ///< The first ten links marked physical.
};

/// One held link's state in the windowed monitor (reset at a new hold).
struct RingFixWindowLink {
    int       index{-1};             ///< The link's index in the class buffers (stable for the run).
    double    hold_s{-1.0};          ///< decided_s of the watched hold; another value is a new hold.
    long long n1{0};                 ///< The held band-1 integer at the last epoch held.
    long long n2{0};                 ///< The held band-2 integer at the last epoch held.
    double    first_s{-1.0};         ///< The hold's first row with a residual (-1: none yet).
    double    s_plus[2]{0.0, 0.0};   ///< Scaled sum S+ by class choice (0 station, 1 network).
    double    s_minus[2]{0.0, 0.0};  ///< Scaled sum S- by class choice.
    double    scale[2]{0.0, 0.0};    ///< The scale used at the last formed epoch (m; 0: never formed).
    int       scale_n[2]{0, 0};      ///< The other links behind it.
    double    o2b_plus{0.0};         ///< O2b S+ (m-epochs).
    double    o2b_minus{0.0};        ///< O2b S- (m-epochs).
    std::deque<std::pair<double, double>> o1;   ///< O1: (time, residual) of the rows in the last 40 min.
    int       o2a_run{0};            ///< O2a: the current run of one sign at 4 mm or more.
    int       o2a_sign{0};           ///< Its sign (0: none).
    std::vector<std::pair<double, double>> hist;   ///< (time, cumulative residual) of each row with a residual.
    bool      open[kRingFixWindowFormCount]{};     ///< An episode of the form is open.
    double    open_s[kRingFixWindowFormCount]{};   ///< When it opened.
};

/// The windowed monitor's run state and counters.
struct RingFixWindowMonitor {
    std::vector<std::string> rx_class;   ///< Per roster station: its receiver class (type, or manufacturer).
    std::map<RingFixLinkId, RingFixWindowLink> links;   ///< The held links being watched.
    std::map<RingFixLinkId, int> index;                 ///< Every link ever watched -> its buffer index.
    /// Per class choice (0 station, 1 network): class key -> the trailing hour's (time, link index, residual).
    std::map<std::string, std::deque<std::tuple<double, int, double>>> buf[2];
    std::map<std::string, int> open_in_class[2];   ///< Per class choice: class key -> open scaled episodes.
    std::map<std::string, std::map<int, int>> members[2];   ///< Per class choice: class key -> link index -> its entries in buf.
    double    dt_s{0.0};               ///< The epoch interval: the smallest positive step between epochs seen (s).
    long long link_epochs{0};          ///< Held link-epochs watched.
    long long with_residual{0};        ///< Of them, with a residual.
    long long formed[2]{0, 0};         ///< Per class choice: link-epochs with the scaled sums formed.
    long long unscaled[2]{0, 0};       ///< Per class choice: link-epochs with a residual and no class scale.
    long long opened[kRingFixWindowFormCount]{};   ///< Episodes opened, per form.
    long long closed[kRingFixWindowFormCount]{};   ///< Episodes closed, per form.
    RingFixSignMonitor sign;           ///< The sign statistic (network.ring_fix.sign_release; empty with it off).
};

/// One held chord's tally of the near-null monitor: the epochs and episodes its signature sat at a whole step.
struct RingFixNnMonitorLink {
    long long epochs{0};      ///< Checked epochs at a step signature.
    long long episodes{0};    ///< Runs of such epochs (an episode opens at a step epoch after a non-step one).
    bool      on{false};      ///< The last checked epoch was at a step signature.
    int       k{0};           ///< The last step's whole number of steps.
    double    sum_gf_m{0.0};  ///< Sum of the centred geometry-free deviations over the step epochs (m).
    double    sum_if_m{0.0};  ///< Sum of the centred ionosphere-free deviations over the step epochs (m).
    double    first_tow{-1.0};///< Time of week of the first step epoch (s); -1 before any.
    double    last_tow{-1.0}; ///< Time of week of the last step epoch (s).
};

/// The near-null monitor's state: global counters and the per-chord tallies.
struct RingFixNnMonitor {
    long long checks{0};      ///< Held chord-epochs with a signature verdict.
    long long steps{0};       ///< Of them, at a whole step (k != 0) with the ionosphere-free deviation within bound.
    std::map<RingFixLinkId, RingFixNnMonitorLink> links;   ///< Per chord.
};

/**
 * @brief What the ring fix knows of a cut's entry link when it decides whether the link's held integer is a known step.
 *
 * The entry link is the edge that carries the cut's moved side now.  A held link that enters the tree is a re-coupling
 * (standing invariant 7): its integer becomes the moved side's frame step only once it is re-validated
 * (network.ring_fix.entry_revalidate, or resume_response not "off" for the gap part; @ref ringFixEntryVerdict).
 */
struct RingFixEntryEvidence {
    bool   usable{false};         ///< Held, monitor not tripped, not latched now (cut: its signal; keep-carry: both).
    bool   resumed{false};        ///< Its arcs came back across a gap this epoch, or the cut is the returning row's.
    bool   gap_measured{false};   ///< The gap re-entry test measured the link's own held pair across the gap.
    bool   gap_shifted{false};    ///< ... and found it shifted (|dMW| or |dGF| over the gate).
    bool   signature{false};      ///< The near-null signature has a verdict for the link (Galileo E1/E5a, enough epochs).
    int    signature_k{0};        ///< Its whole number of steps: round(centred geometry-free deviation / step).
    double signature_if_m{0.0};   ///< Its centred ionosphere-free deviation (m).
};

/// The ring fix's verdict on a cut's entry link.
enum class RingFixEntryVerdict : std::uint8_t {
    NotHeld,       ///< Not a usable held link: the step is unknown, as before.
    Known,         ///< The held integer is the known step.
    GapUnchecked,  ///< Refused: the link came back across a gap and its held pair was not measured across it.
    GapShifted,    ///< Refused: the gap re-entry test found the held pair shifted.
    Signature,     ///< Refused: the near-null signature sits at a whole step with a small ionosphere-free deviation.
    RowUnknown,    ///< The asking mechanism's rule leaves the step unknown whatever the link (the chain's returning row).
};

/**
 * @brief The chord floats the ring fix's readings computed this epoch, offered to the chain frame's chord table.
 *
 * The readings (networkRingFixDecideReadings, sol-prep) and the chain-frame observer's chord table
 * (networkChainFrameChordTable, the epoch's stash tail) both form what chainChordFloats gives per station, on the same
 * estimator, shared estimate, shared datum and station assembly: nothing between the two writes any of them.  (With
 * network.parallel_ring_fix_readings the readings use chainChordFloatsOnFrame, the same arithmetic.)  The readings
 * record each station's request (its rows' satellite and signal pair, in order) with the result, and the chord table
 * takes it when its own request is the same list, else computes the station again.  Measure-only: no solve reads it.
 */
struct RingFixChordFloats {
    /// One station's call: its request and what chainChordFloats returned for it.
    struct Station {
        std::size_t est_idx{0};   ///< The station's kernel slot.
        /// The request, one (satellite, band-1 signal, band-2 signal) per row, in the call's order.
        std::vector<std::tuple<std::string, std::string, std::string>> keys;
        bool ok{false};                       ///< The call's return value.
        std::vector<char> filled;             ///< Per row: the row's floats were filled.
        /// Per row: float_cyc_1, float_cyc_2, q11, q12, q22 as the call wrote them (read only where filled).
        std::vector<std::array<double, 5>> vals;
    };
    bool   have{false};   ///< Recorded this run at least once; @ref week / @ref tow name the epoch.
    int    week{0};       ///< The epoch of the record.
    double tow{0.0};      ///< Its time of week (s).
    std::map<int, Station> by_station;   ///< Roster index -> the station's call (the record's epoch only).
    long long reused{0};      ///< Run count: chord-table stations that took the recorded result.
    long long recomputed{0};  ///< Run count: chord-table stations computed again (no record or another request).
};

struct ChainChordRow;   // network/solve/ChainFrame.hpp

/**
 * @brief Open this epoch's record: the stations of an earlier epoch are dropped.
 * @param m    The record.
 * @param week The epoch's GPS week.
 * @param tow  The epoch's time of week (s).
 */
void ringFixChordFloatsOpen(RingFixChordFloats& m, int week, double tow);

/**
 * @brief Record one station's chainChordFloats call of this epoch, right after the call.
 * @param m       The record, opened for this epoch (@ref ringFixChordFloatsOpen).
 * @param station The station's roster index.
 * @param est_idx Its kernel slot, as passed to the call.
 * @param rows    The rows as the call left them (request order; floats written where filled).
 * @param ok      The call's return value.
 * @param filled  The call's per-row fill flags.
 */
void ringFixChordFloatsRecord(RingFixChordFloats& m, int station, std::size_t est_idx,
                              const std::vector<ChainChordRow>& rows, bool ok, const std::vector<char>& filled);

/**
 * @brief Give a station the result recorded this epoch when its request is the recorded one.
 *
 * The request is the same when the epoch, the station, its kernel slot and the rows' (satellite, band-1 signal,
 * band-2 signal) list in order are the same: the call would then run on the same inputs.  On success the rows'
 * float_cyc_1, float_cyc_2, q11, q12 and q22 are written where the record filled them, exactly as the call writes
 * them, and the fill flags and the call's return value are given back.
 * @param m       The record.
 * @param week    This epoch's GPS week.
 * @param tow     This epoch's time of week (s).
 * @param station The station's roster index.
 * @param est_idx Its kernel slot.
 * @param rows    [in,out] The station's rows; their floats are written on success.
 * @param filled  [out] The per-row fill flags, on success.
 * @param ok      [out] The recorded call's return value, on success.
 * @return true when the record answered the request; false (nothing written) otherwise.
 */
bool ringFixChordFloatsRecall(const RingFixChordFloats& m, int week, double tow, int station, std::size_t est_idx,
                              std::vector<ChainChordRow>& rows, std::vector<char>& filled, bool& ok);

/**
 * @brief Run-scope state of the ring fix.  Null on every run without @c network.ring_fix.enable.
 *
 * Non-copyable (a copy would duplicate the held set and misreport the edges); movable.
 */
struct NetworkRingFix {
    /** @brief Default constructor: no links, nothing held. */
    NetworkRingFix() = default;
    /** @brief Deleted: a copy would duplicate the held set and misreport the edges. */
    NetworkRingFix(const NetworkRingFix&) = delete;
    /** @brief Deleted (see the copy constructor).
     *  @return Not applicable: the operator is deleted. */
    NetworkRingFix& operator=(const NetworkRingFix&) = delete;
    /** @brief Move constructor: the state moves whole (one owner at a time). */
    NetworkRingFix(NetworkRingFix&&) = default;
    /** @brief Move assignment: the state moves whole (one owner at a time).
     *  @return This state. */
    NetworkRingFix& operator=(NetworkRingFix&&) = default;

    RingFixRule rule{RingFixRule::Gated};   ///< The decision rule.
    RingFixOrder order{RingFixOrder::Ring};          ///< The order of the decisions.
    RingFixGateRule gate_rule{RingFixGateRule::Sigma};  ///< The gate of the decisions.
    double      max_gap_s{900.0};           ///< The gap horizon of a held link (the leveling carry's, phase_leveling_max_gap_s).
    std::string audit_file;                 ///< The audit's frame-target file ("" = no audit).
    /// (station name, satellite, signal) -> the frame integer of the audit file.
    std::map<std::tuple<std::string, std::string, std::string>, long long> audit;
    /// Every link seen as a chord of a pair family, with its state.
    std::map<RingFixLinkId, RingFixLink> links;
    /// (station index, satellite) -> the last epoch it was a tree link in either band of a considered pair family
    /// (@ref signalOfConsideredPair: a tree edge of another family, a third band's own tree, does not stamp it).
    std::map<std::pair<int, std::string>, double> last_tree_s;
    /// This epoch's hold rows, built before PASS B: (station index, satellite, signal) -> the held
    /// value lambda times the integer (m).  Read only inside the parallel PASS B produce.
    std::map<std::tuple<int, std::string, std::string>, double> table;
    RingFixCounters counters;               ///< Run counters.
    // Stage N2.
    std::unique_ptr<RingFixTruth> truth;    ///< The fixture's truth (network.ring_fix.truth_root); null without it.
    double      oracle_until_s{0.0};        ///< The oracle phase's length from the first epoch (s; 0 = none).
    bool        held_first{false};          ///< The chain's walk re-attaches through held links first (network.ring_fix.held_first).
    bool        held_first_by_life{false};  ///< The held-first walk tries the held arcs by remaining life (network.ring_fix.held_first_by_life).
    /// The pair families considered (network.ring_fix.pairs), as (constellation key, signal 1, signal 2); empty: all.
    std::set<std::tuple<std::string, std::string, std::string>> pairs;
    double      wl_frac_max{0.0};           ///< The decision's bound on the wide lane's fraction (cycles; 0: none).
    double      sigma_scale{1.0};           ///< The odds gate's factor on the formal sigmas (network.ring_fix.sigma_scale).
    double      max_frac_cyc{kRingFixMaxFracCyc};   ///< The gate's bound on the fraction of N1 (network.ring_fix.max_frac_cyc).
    double      code_event_window_s{0.0};   ///< No decision on a satellite's links this long after its code event (s; 0: none).
    /// The damage gate's event window (s; network.ring_fix.event_window_s): no decision on a link re-levelled, released,
    /// a tree link or not yet a chord with a float within it; also how long a crossing record and a screen's cut stand.
    double      window_s{kRingFixWindowDefaultS};
    /// Consecutive candidate epochs with the same integers before a decision (network.ring_fix.persist_epochs); also
    /// the agreements that re-validate a crossing record and the epochs a cascade's third integer must stand.
    int         persist_epochs{kRingFixPersistDefaultEpochs};
    bool        rehost_keep_carry{false};   ///< A chain re-host onto a held link keeps the moved side's carries (network.ring_fix.rehost_keep_carry).
    int         max_decisions_per_epoch{kRingFixMaxDecisionsPerEpoch};   ///< Decisions per epoch under the order certain (network.ring_fix.max_decisions_per_epoch; 0: no cap).
    bool        settled_flags_on{false};    ///< The stream carries the settled flags (network.ring_fix.settled_flags).
    /// Tree edges that entered the tree as held links, (station, satellite, first signal of the pair, or a cascade's
    /// third signal), kept while the edge stays in the tree (settled_flags only).
    std::set<std::tuple<int, std::string, std::string>> certified_edges;
    /// This epoch's settled flag of every satellite signal of a held family present in its tree, (satellite,
    /// signal) -> settled (settled_flags only).
    std::map<std::pair<std::string, std::string>, bool> settled;
    bool        settled_largest{false};     ///< The settled flags follow rule "largest" (network.ring_fix.settled_rule).
    /// Rule "largest": each family's set at the last epoch, before the wait, by pair ("G:L1C/L2W") or cascade name.
    std::map<std::string, std::set<std::string>> settled_incumbent;
    int         settled_wait{0};            ///< The wait on the raise, emissions (network.ring_fix.settled_wait_emissions).
    /// The wait: each family's satellites and their consecutive emissions in the set.
    std::map<std::string, std::map<std::string, int>> settled_run;
    /// The cascades (network.ring_fix.cascade); empty: none.
    std::vector<RingFixCascade> cascades;
    /// Each cascade link, keyed as (station, satellite, reference, third signal).
    std::map<RingFixLinkId, RingFixCascadeLink> cascade_links;
    /// Each cascade's run counters, by its name.
    std::map<std::string, RingFixCascadeCounters> cascade_counters;
    bool        flags_per_family{false};    ///< The settled flags are kept per family (armed with a cascade).
    bool        cascade_tree{false};        ///< A cascade's third band grows its tree on its pair's forest (network.ring_fix.cascade_tree).
    bool        cascade_log{false};         ///< The cascades decide and trace, never hold (network.ring_fix.cascade_log).
    bool        cascade_rehost_keep{false}; ///< A re-host of a third band onto a held cascade link keeps its integer (network.ring_fix.cascade_rehost_keep).
    bool        cascade_cut_certify{false}; ///< A third band's cut is certified from its crossing held links (network.ring_fix.cascade_cut_certify).
    double      cascade_cut_alpha{0.0};     ///< The crossing links' agreement level (network.ring_fix.cascade_consistency_alpha).
    /// This epoch's crossing links released by a third band's cut, from the hold stage to the decision after the solve;
    /// cleared at each hold stage (network.ring_fix.cascade_cut_certify).
    std::map<RingFixLinkId, RingFixCutCandidate> cut_cands;
    /**
     * @brief The cascade a cascade link belongs to.
     * @param id The link (station, satellite, reference, third signal).
     * @return The cascade; null when none.
     */
    const RingFixCascade* cascadeOf(const RingFixLinkId& id) const {
        for (const RingFixCascade& c : cascades)
            if (!id.sat.empty() && c.letter == id.sat[0] && c.ref == id.sig1 && c.s3 == id.sig2) return &c;
        return nullptr;
    }
    bool        form_configured_pairs{false};   ///< The chord table forms every configured family (network.ring_fix.form_configured_pairs).
    /// The configured families by constellation letter, for the chord table (form_configured_pairs only).
    std::map<char, std::vector<std::pair<std::string, std::string>>> configured_pairs;
    /// @brief The families that the chord table forms beside its rule: everyone who asks for a station's chord floats takes them from
    ///        here, since floats are shared only between equal lists (@ref ringFixChordFloatsRecall).
    /// @return @ref configured_pairs with network.ring_fix.form_configured_pairs; null without.
    const std::map<char, std::vector<std::pair<std::string, std::string>>>* formedPairs() const {
        return form_configured_pairs ? &configured_pairs : nullptr;
    }
    // Simulation only: the slip mask (network.ring_fix.mask_slip_*).
    int         mask_station{-1};           ///< The masked arc's station (roster index; -1: no mask).
    std::string mask_sat;                   ///< The masked arc's satellite.
    double      mask_tow{-1.0};             ///< The first masked epoch (GPS time of week, s).
    int         mask_n_epochs{1};           ///< The number of masked epochs.
    /// @brief Whether a link's pair family is considered (network.ring_fix.pairs; all when the list is empty).
    /// @param sys The constellation key ("G", "E"). @param sig1 Band-1 signal. @param sig2 Band-2 signal.
    /// @return True when the family is in the list or the list is empty.
    bool pairConsidered(const std::string& sys, const std::string& sig1, const std::string& sig2) const {
        return pairs.empty() || pairs.count({sys, sig1, sig2}) != 0;
    }
    /// @brief Whether a phase signal is a band of a considered pair family (network.ring_fix.pairs; every signal
    ///        when the list is empty): the bands whose tree edges open a pair link's event window
    ///        (@ref last_tree_s), so that a tree of another family on the same arc (a third band's own tree)
    ///        does not hold the pair link back.
    /// @param sys The constellation key ("G"). @param sig The phase signal ("L2W").
    /// @return True when @p sig is signal 1 or signal 2 of a considered family of @p sys, or the list is empty.
    bool signalOfConsideredPair(const std::string& sys, const std::string& sig) const {
        if (pairs.empty()) return true;
        for (const auto& [s, a, b] : pairs)
            if (s == sys && (a == sig || b == sig)) return true;
        return false;
    }
    /// @brief Whether a held entry's step asks the gap evidence (@ref chainEntryStep with revalidate): under
    ///        network.ring_fix.entry_revalidate, and under network.ring_fix.resume_response so that an entry in the
    ///        resumption epoch is refused by the one owner of a held entry's step (the near-null part stays
    ///        entry_revalidate's).
    /// @return True when either key is on.
    bool entryGapChecked() const { return entry_revalidate || resume_response != RingFixResumeResponse::Off; }
    double      t0_s{-1.0};                 ///< The first epoch the ring fix saw (continuous GPS seconds).
    /// The previous epoch's tree edges with their targets: (station, satellite, signal) -> target (cycles).
    std::map<std::tuple<int, std::string, std::string>, double> prev_targets;
    // The responses to a tracking break and to a stop of the network, then (reattach) the re-attachment.
    /// The response to a tracking break of a held link's own (station, satellite) (network.ring_fix.resume_response).
    RingFixResumeResponse resume_response{RingFixResumeResponse::Off};
    /// A time without an epoch longer than this is a tracking gap for every held link (network.ring_fix.network_stop_s; s; 0: off).
    double      network_stop_s{0.0};
    /// The level of the joint test of the held integers after such a stop (network.ring_fix.network_stop_test_level; 0: no
    /// test, every held link takes the resume response).
    double      network_stop_test_level{0.0};
    /// That test asks the stations as well whether they moved (network.ring_fix.network_stop_test_stations).
    bool        network_stop_test_stations{false};
    /// The held links that wait for that test: suspended at the stop, taken back or released at the epoch they are seen
    /// again (network/ar/RingFixStopTest.hpp).  Empty without the test and outside a stop's aftermath.
    std::set<RingFixLinkId> stop_pending;
    /// The tree edges that test named and an election is asked to unseat, (station, satellite, band-1 signal) -> the edge.
    std::map<std::tuple<int, std::string, std::string>, RingFixStopEdge> stop_edges;
    RingFixStopState stop;                  ///< The stage's clock and counters (network/ar/RingFixStop.hpp; empty with it off).
    bool        reattach{false};            ///< The re-attachment is armed (network.ring_fix.reattach).
    /// (family, satellite) -> when the satellite became unsettled and untied (continuous GPS seconds).
    std::map<std::pair<std::string, std::string>, double> untied_since_s;
    /// The moves for the next election, (signal, satellite) -> the move (both signals of the family carry it).
    std::map<std::pair<std::string, std::string>, RingFixUntiedMove> untied_moves;
    /// (family, satellite) -> the epoch of its last applied move, watched for its flag.
    std::map<std::pair<std::string, std::string>, double> untied_moved_s;
    /// (family, satellite) -> the epoch of its last requested move, for the hold-off (kRingFixReattachHoldoffS).
    std::map<std::pair<std::string, std::string>, double> untied_last_move_s;
    /// This epoch's election outcomes of the moves, for the decision seam's events (cleared there).
    std::vector<RingFixUntiedOutcome> untied_outcomes;
    /// This epoch's entry evidence of every held link, for the keep-carry path's check (rehost_keep_carry with
    /// @ref entryGapChecked): gathered before the election by @ref ringFixGatherKeepEvidence from the slip layer's gap
    /// resumptions and, with entry_revalidate, the near-null signature as the last epoch's decision left it; replaced
    /// each epoch, empty otherwise.  The election sets each link's usability from this epoch's latch.
    std::map<RingFixLinkId, RingFixEntryEvidence> keep_evidence;
    /// This epoch's refused keeps (the link and the verdict), for the decision seam's events (cleared there).
    std::vector<std::pair<RingFixLinkId, RingFixEntryVerdict>> keep_refusals;
    // The near-null guard (network.ring_fix.nn_guard).
    bool        nn_guard{false};            ///< The guard is armed (network.ring_fix.nn_guard).
    int         nn_min_epochs{60};          ///< The moving average's length and the epochs before a chord is checked.
    double      nn_tol_gf_m{0.12};          ///< The fit tolerance of the geometry-free deviation to k near-null steps (m).
    double      nn_max_if_m{0.30};          ///< The bound on the ionosphere-free deviation (m).
    std::vector<RingFixLinkId> nn_reopen;   ///< Chords moved after the last solve: their carried entries re-open before PASS B.
    bool        entry_revalidate{false};    ///< Held entries to the tree are re-validated (network.ring_fix.entry_revalidate).
    bool        nn_monitor{false};          ///< The near-null monitor is armed (network.ring_fix.nn_monitor).
    std::set<std::string> nn_families;      ///< The families read besides Galileo E1/E5a (network.ring_fix.nn_families).
    bool        nn_guard_release{false};    ///< The guard releases a flagged chord at its first flag, never moves it (network.ring_fix.nn_guard_release).
    RingFixNnMonitor nn_mon;                ///< Its state (measure-only).
    bool window_monitor{false};             ///< network.ring_fix.window_monitor: the windowed residual monitor (measure only).
    bool lock_alarm{false};                 ///< network.ring_fix.lock_alarm: the lock alarm (measure only).
    RingFixLockAlarm lock;                  ///< Its state and counters (empty with it off).
    RingFixLevelAgreement level;            ///< network.ring_fix.level_agreement: its switch, clocks, requests and counters (empty with it off).
    RingFixOpenLevel open_level;            ///< network.ring_fix.open_level_unsettled: the satellites told open and their counters (empty with it off).
    bool link_iono_screen{false};           ///< network.ring_fix.link_iono_screen: a pair off its neighbours' ionosphere is refused or released (network/ar/RingFixScreen.hpp).
    double link_iono_screen_false_per_day{1.6};   ///< network.ring_fix.link_iono_screen_false_per_day: the refusals a day accepted.
    bool link_iono_screen_refuse_at_zero{false};  ///< network.ring_fix.link_iono_screen_refuse_at_zero: a decision is refused as soon as zero is.
    bool postfit_monitor{false};            ///< network.ring_fix.postfit_monitor: the held-link post-fit monitor (card PSF).
    RingFixPostfitMonitor postfit;          ///< Its state and counters (empty with it off).
    bool settle_test{false};                ///< network.ring_fix.settle_test: a decision waits while its float moves.
    RingFixSettle settle;                   ///< Its state and counters (empty with it off).
    RingFixWlWindow wl_window;              ///< network.ring_fix.wl_window_test: the window test of a decision's wide lane.
    // The cascade's own tests (network.ring_fix.cascade_gate, cascade_settle_test, cascade_postfit_monitor): each
    // acts on the cascade's links only, with its own state, so the pair's tests and links are untouched.
    bool cascade_gate_odds{false};          ///< The cascade's gate is the log-odds alone (no fraction bound).
    bool cascade_settle_test{false};        ///< A cascade decision waits while its float difference moves.
    RingFixSettle cascade_settle;           ///< Its state and counters.
    bool cascade_postfit_monitor{false};    ///< The t-form monitor releases the held third signals.
    RingFixPostfitMonitor cascade_postfit;  ///< Its state and counters.
    double cascade_consistency_crit{0.0};   ///< The integer-consistency test's critical value of |frac| / sigma (0: off).
    /// network.ring_fix.sign_release: the window monitor's windowed sign trips the residual monitor's release.
    bool   sign_release{false};
    double sign_min_frac{0.10};             ///< network.ring_fix.sign_release_min_frac: the least decision fraction it acts on.
    RingFixWindowMonitor window;            ///< State of window monitor and sign statistic (empty with neither).
    RingFixTreeEdgeMode tree_edge_mode{RingFixTreeEdgeMode::Off};   ///< network.ring_fix.tree_edge_test.
    RingFixTreeEdgeTest tree_edge;          ///< Its state, and the cuts the screen and the test after a stop ask for.
    RingFixChordFloats chord_floats;        ///< This epoch's chord floats, offered to the chain frame (measure-only).
};

// ---- The near-null guard (network.ring_fix.nn_guard) -------------------------------------------

/// One held chord as the near-null guard reads it.
struct RingFixNearNullIn {
    RingFixLinkId id;          ///< The chord.
    double        step_m{0.0}; ///< Its pair's near-null step on the code's geometry-free combination, b lambda2 - a lambda1 (m).
    double        gf_m{0.0};   ///< Moving average of its geometry-free post-fit code residual (m).
    double        if_m{0.0};   ///< Moving average of its ionosphere-free post-fit code residual (m).
    int           a{3};        ///< The near-null pair's band-1 cycles (Galileo E1/E5a: 3; network.ring_fix.nn_families).
    int           b{4};        ///< Its band-2 cycles (Galileo E1/E5a: 4).
};

/// The guard's verdict on one chord.
struct RingFixNearNullVerdict {
    RingFixLinkId id;               ///< The chord.
    double        dev_gf_m{0.0};    ///< Its geometry-free deviation, centred on its satellite's family, then its receiver (m).
    double        dev_if_m{0.0};    ///< Its ionosphere-free deviation, centred the same way (m).
    int           k{0};             ///< Near-null steps the held pair sits above the code's level, round(dev_gf / step).
    bool          act{false};       ///< k != 0, the deviation fits k steps and the ionosphere-free deviation is small.
    bool          refused_if{false};///< k != 0 and the deviation fits, refused for the ionosphere-free deviation.
    int           a{3};             ///< The chord's near-null pair, band 1 (from its input): the guard moves by -k (a, b).
    int           b{4};             ///< The pair's band 2.
};

/**
 * @brief The near-null guard's verdicts on the held chords of an epoch (pure).
 *
 * A Galileo E1/E5a chord held at the pair k (3, 4) above the truth carries the geometry-free phase error 3 lambda1 -
 * 4 lambda2; its free slant ionosphere absorbs it, and its code rows then show a geometry-free residual of k (4 lambda2
 * - 3 lambda1), about 0.448 m per step, with the ionosphere-free residual untouched, while a chord's own code bias shows
 * in both.  Each chord's moving averages are centred twice: on the median over the chords of its satellite and pair
 * family (at least 4), then on the median of its receiver's chords' remaining deviations (at least 3; the chords of
 * one constellation and band pair, since a receiver's code bias differs by family); a chord in a
 * smaller group gets no verdict.  k = round(dev_gf / step); @c act when k != 0, |dev_gf - k step| <= tol_gf_m and
 * |dev_if| <= max_if_m.
 *
 * @param in       The held chords whose moving averages are full.
 * @param tol_gf_m The fit tolerance of the geometry-free deviation to k steps (m).
 * @param max_if_m The bound on the ionosphere-free deviation (m).
 * @return One verdict per chord that has both groups.
 */
std::vector<RingFixNearNullVerdict> ringFixNearNullVerdicts(const std::vector<RingFixNearNullIn>& in, double tol_gf_m,
                                                            double max_if_m);

/**
 * @brief The near-null pair of a two-band family: the (a, b) of the smallest ionosphere-free phase error (pure).
 *
 * A chord held k (a, b) above the truth carries the ionosphere-free phase error
 * k (a / lambda1 - b / lambda2) / (1 / lambda1^2 - 1 / lambda2^2) and the geometry-free one k (a lambda1 - b lambda2),
 * which the free slant ionosphere absorbs and the code rows then show as k (b lambda2 - a lambda1).  The pair returned
 * is the one with a in [1, 20] and b in [1, 30] of the smallest ionosphere-free error, the smaller a on a tie: Galileo
 * E1/E5a (3, 4), GPS L1/L2 (7, 9), BeiDou B1I/B3I (13, 16) (network.ring_fix.nn_families).
 * @param lambda1 Band-1 wavelength (m).
 * @param lambda2 Band-2 wavelength (m), longer than @p lambda1.
 * @return The pair (a, b); (0, 0) when the wavelengths are not positive and in that order.
 */
std::pair<int, int> ringFixNearNullPair(double lambda1, double lambda2);

// ---- The near-null monitor (network.ring_fix.nn_monitor; measure-only) ------------------------

/// One transition of a chord's monitor state at an epoch: an episode opening or closing.
struct RingFixNnMonitorEdge {
    RingFixLinkId id;          ///< The chord.
    bool          opened{false};  ///< True: an episode opens; false: it closes.
    int           k{0};        ///< The step's whole number of steps (opening).
    double        dev_gf_m{0.0};  ///< The centred geometry-free deviation (m).
    double        dev_if_m{0.0};  ///< The centred ionosphere-free deviation (m).
};

/**
 * @brief One epoch of the near-null monitor: tallies each verdict and returns the episodes that open or close.
 *
 * A verdict is at a step when its whole number of steps is not 0 and its ionosphere-free deviation is within
 * @p max_if_m (the guard's signature without its fit tolerance: nothing is moved here).  A chord with no
 * verdict this epoch keeps its state.  Measure-only: nothing the solve or the stream reads.
 * @param m        The monitor's state; updated.
 * @param v        This epoch's verdicts (@ref ringFixNearNullVerdicts).
 * @param tow      This epoch's time of week (s).
 * @param max_if_m The bound on the ionosphere-free deviation (m).
 * @return The episodes that opened or closed at this epoch, in verdict order.
 */
std::vector<RingFixNnMonitorEdge> ringFixNnMonitorStep(RingFixNnMonitor& m, const std::vector<RingFixNearNullVerdict>& v,
                                                       double tow, double max_if_m);

// ---- The steps (pure: unit-tested on hand-built epochs) ---------------------------------------

/**
 * @brief Keeps the unbroken runs of the links present at an epoch that ends without a stored solution.
 *
 * The decision asks how long a link has been a chord with a float without a pause above @ref kRingFixGapS, and it
 * does not run at such an epoch.  At 30 s a single one would end the run of every link of the network.
 *
 * @param rf      The ring fix (written: the last chord time of the links kept).
 * @param now_s   The epoch (continuous GPS seconds).
 * @param present Whether both signals of a link have an ambiguity in the epoch's rows, off the tree.
 * @return The links kept: present, and with an unbroken run up to this epoch.  A link that came back at this very
 *         epoch, after a longer pause, is not kept, so its run starts at the next decision.
 */
long long ringFixPresentAtWithheldEpoch(NetworkRingFix& rf, double now_s,
                                        const std::function<bool(const RingFixLinkId&)>& present);

/**
 * @brief The window test of the decision (@ref ringFixDecideStep), shared with the re-attachment's candidates.
 *
 * Holds when both carried entries exist, neither band is latched, their re-level stamps (when stamped) are at least
 * @p window_s old, the link has been a chord with a float for at least the window, was no tree link within it and was
 * not released within it.
 *
 * @param L           The link's state.
 * @param o           The link's reading this epoch.
 * @param last_tree_s The last epoch it was a tree link in either band (continuous GPS seconds).
 * @param now_s       This epoch (continuous GPS seconds).
 * @param window_s    The event window (s): the run's NetworkRingFix::window_s (network.ring_fix.event_window_s).
 * @return true when the window holds.
 */
bool ringFixWindowOk(const RingFixLink& L, const RingFixDecideObs& o, double last_tree_s, double now_s,
                     double window_s);

/**
 * @brief Hold a link at integers (n1, n2): the fields every hold resets, and the decision counters.
 * @param rf      The ring fix (its counters).
 * @param L       The link.
 * @param n1, n2  The held integers.
 * @param ring    The link's ring.
 * @param root    The datum receiver of the link's component.
 * @param now_s   The epoch.
 * @param kind    Decided and Oracle set the stamps from @p stamp1 and @p stamp2; Inherited keeps the link's own.
 * @param rebase_stamps  The re-base flag the path sets (a decision false, the oracle phase where a carry is missing,
 *                an inherited hold true).
 * @param stamp1, stamp2  The carries' relevel stamps (read for Decided and Oracle only).
 */
void ringFixHoldLink(NetworkRingFix& rf, RingFixLink& L, long long n1, long long n2, int ring, const std::string& root,
                     double now_s, RingFixHoldKind kind, bool rebase_stamps, double stamp1, double stamp2);

/**
 * @brief Stop holding a link: the fields every un-hold resets, and those its kind resets beyond them.  No counter.
 * @param L      The link.
 * @param now_s  The epoch.
 * @param kind   Release (also the release time, the absence clock and the audit's flag), CutRelease (the release
 *               time, the absence clock and the re-base flag), ToTree (the re-base flag).
 */
void ringFixUnholdLink(RingFixLink& L, double now_s, RingFixUnholdKind kind);

/**
 * @brief The decision of one epoch, after the solve (@ref ringFixDecideStep, declared below the post-fit monitor).
 *
 * For each observed link: its continuity is updated; a held link updates its monitor (the residual above
 * @ref kRingFixMonitorBoundM at @ref kRingFixMonitorEpochs consecutive epochs sets @c monitor_trip, read by the next
 * release step; under network.ring_fix.postfit_monitor @ref ringFixPostfitMonitorStep does, this rule its fallback); a
 * link that is not held is refused (the first test it fails, in the order not candidate, no float, window, code event,
 * sigma, fraction, lattice, barred, wide-lane window, persist, wide-lane fraction, settle, neighbours, cap; a keyed one
 * only when armed) or decided.  Under @ref RingFixRule::Plain a candidate with a float is decided at once.  The window
 * holds when both carried entries exist, their re-level stamps (when stamped) are at least @c rf.window_s old, neither
 * band is latched, the link has been a chord with a float for at least the window, was no tree link within it and was
 * not released within it.  A link passes the persistence test at the @c rf.persist_epochs th consecutive epoch that
 * passed with the same integers; any refusal but persist, settle and cap restarts the count.
 *
 * Under @ref RingFixGateRule::Odds the sigma test is replaced by the odds test (after the fraction
 * test): both log-odds at least @ref kRingFixMinLogOdds.  Under @ref RingFixOrder::Certain every link
 * with a float is a candidate, and the links that pass every test are decided after the loop, the
 * highest log-odds of N1 first (ties by link), at most @c rf.max_decisions_per_epoch (default
 * @ref kRingFixMaxDecisionsPerEpoch; 0: no cap); the others
 * are refused with the cause cap and keep their persistence count.
 *
 * During the oracle phase (simulation only: @c rf.oracle_until_s after @c rf.t0_s) every link with
 * true integers is held at them at once, and a held link whose integers differ is set to them; the
 * rule does not run.
 *
 * Under network.ring_fix.resume_response "revalidate" a suspended link (@ref RingFixCrossing) is tested first, before
 * the rule, in its float's own scale (@ref ringFixResumeTest): the record's integers accepted at
 * @ref kRingFixResumeLevel and decided by the odds rule count an agreement, and at @c rf.persist_epochs
 * consecutive agreements the link is held again at them (not counted as a decision; no window); the record's
 * integers rejected at that level while the odds rule decides others contradicts the record; a record older than the
 * decision window (@c rf.window_s) expires, since from then on the rule may decide the link anyway.  A
 * contradicted or expired record counts a release with cause resume, and the link goes on under the rule.
 *
 * A link with a bar on its integers (network.ring_fix.tree_edge_test "cut", network.ring_fix.sign_release) is refused
 * the barred pair until the bar's end (refusal barred, after the lattice test).  Under network.ring_fix.sign_release a
 * decision records the gate's fraction and sigma on the link; the first decision after a sign release is Same (on the
 * released integers: the link is marked physical for its arc) or Other; a chord gap or a later re-level of either
 * band ends a physical mark; a held link's epochs inside a sign bar are counted.
 *
 * Under network.ring_fix.link_iono_screen the epoch's whole pairs (held, tree edges, and the links that passed every test)
 * are read together against their neighbours (network/ar/RingFixScreen.hpp): a named link about to be decided is refused
 * with the cause neighbours and its persistence count starts again; a named held link's trip is set with that trigger.
 *
 * @param rf     The run state (links and counters written).
 * @param links  This epoch's chords of pair families with their readings.
 * @param now_s  The epoch (continuous GPS seconds).
 * @param resume_edges Optional out: the suspensions' second edges of this epoch (cleared records), for the events.
 * @param screen Optional: this epoch of the link ionosphere screen, opened with the tree edges.  Written: the held links
 *               and the links about to be decided, and what the test says of each.  Null, or off: nothing is read.
 * @return One event per decision and per refusal, those made after the loop over @p links (order certain, settle) last.
 */
/// One held link's input to the post-fit monitor's tiers (@ref ringFixPostfitTiers).
struct RingFixPostfitRow {
    RingFixPostfitLink* P{nullptr};   ///< The link's monitor record (its runs written).
    int    sta{-1};                   ///< Its station (roster index), for the station's common level.
    double r{0.0};                    ///< Its post-fit residual this epoch (m).
    double lev{0.0};                  ///< Its level, the mean of its last kRingFixPostfitLevelEpochs residuals (NaN: not full).
    int    band{0};                   ///< Its elevation band (ringFixSignBand), or 0 for one band.
};
/// The tiers' verdict on one row.
struct RingFixPostfitVerdict {
    bool   gross{false};   ///< The single-epoch tier's run reached kRingFixPostfitGrossRun.
    bool   level{false};   ///< The level tier's run reached kRingFixPostfitLevelRun.
    double v1{0.0};        ///< Its single-epoch statistic (MAD units).
    double vlev{0.0};      ///< Its level statistic (MAD units; the level less the station's common part at a named station).
};
/**
 * @brief The held-link post-fit monitor's two tiers on one epoch's held links: the one owner of the test, run by the
 *        pair's monitor (@ref ringFixPostfitMonitorStep) and by the cascade's (network.ring_fix.cascade_postfit_monitor).
 *
 * The station's common level (median level of a station's links, at least kRingFixPostfitStationMin) and the
 * stations' test against each other (a station beyond its critical value is named a station event); each link's
 * residual and level against the epoch's other links in its elevation band (robust standardization, Student's t at
 * kRingFixPostfitAlpha, the degrees of freedom on the pooled recent epochs); the runs on each link's record.
 *
 * @param M     The monitor (its pools, counters, course and the formed/cold flags written).
 * @param rows  This epoch's held links.
 * @param now_s The epoch (continuous GPS seconds).
 * @return One verdict per row; empty when the single-epoch cross-section is not usable (the fixed rule stands).
 */
std::vector<RingFixPostfitVerdict> ringFixPostfitTiers(RingFixPostfitMonitor& M, const std::vector<RingFixPostfitRow>& rows,
                                                       double now_s);

/**
 * @brief The held-link post-fit monitor of one epoch (network.ring_fix.postfit_monitor), run by ringFixDecideStep
 *        before its loop: the held links' cross-sections, the two tiers' tests against Student's t critical values
 *        from those cross-sections, and the trips (RingFixLink::monitor_trip with trigger PostfitGross or PostfitLevel).
 * @param rf      The run state (rf.postfit and the links' trips written).
 * @param links   This epoch's chords with their readings (held links with a residual and an elevation are tested).
 * @param reheld  Links held again this epoch by the suspensions' test (held from the next epoch: not tested).
 * @param now_s   The epoch (continuous GPS seconds).
 */
void ringFixPostfitMonitorStep(NetworkRingFix& rf, const std::vector<RingFixDecideObs>& links,
                               const std::set<RingFixLinkId>& reheld, double now_s);

struct RingFixResumeEdge;
struct RingFixScreenEpoch;   // network/ar/RingFixScreen.hpp
std::vector<RingFixEvent> ringFixDecideStep(NetworkRingFix& rf,
                                            const std::vector<RingFixDecideObs>& links,
                                            double now_s,
                                            std::vector<RingFixResumeEdge>* resume_edges = nullptr,
                                            RingFixScreenEpoch* screen = nullptr);

/**
 * @brief The release of one epoch, before PASS B.
 *
 * For each held link the first cause that applies, in the order chain (a tree link now, on a cut
 * release's moved side, or its component's root changed), slip (latched), refloat (a carried
 * entry missing or re-levelled since the decision), monitor (tripped), gap (absent for longer than
 * @c rf.max_gap_s).  A held link absent within the horizon keeps its hold and takes no row.  A
 * released link is no longer held, its streak and monitor restart and its release time is
 * recorded; the caller re-opens its carried entries.  A monitor release carries the trigger that set
 * the trip (@ref RingFixMonitorTrigger).  Under network.ring_fix.sign_release a release by the sign bars the
 * released integers for @ref kRingFixSignBarS and marks the next decision for reading (same or
 * other); a slip, refloat or gap release ends a physical mark (the arc ended).
 *
 * @param rf    The run state (links and counters written).
 * @param obs   The held links' readings this epoch; a held link missing from the map is absent.
 * @param now_s The epoch (continuous GPS seconds).
 * @return One event per release.
 */
std::vector<RingFixEvent> ringFixReleaseStep(NetworkRingFix& rf,
                                             const std::map<RingFixLinkId, RingFixHoldObs>& obs,
                                             double now_s);

/// A held link that @ref ringFixForgetStation released: its identity and its state when it was held.
struct RingFixForgottenLink {
    RingFixLinkId id;     ///< The link.
    RingFixLink   link;   ///< Its state, as it was held.
};

/**
 * @brief Forget a station's links, of every constellation or of one: a held one is released, and every record of them
 *        is erased.
 *
 * For a station whose measurements were not what its file says: no integer decided from them may be used again.  The
 * release step does not see to it.  While the station is out its links have no row and no ring, but the chain's cut
 * marks a held link it touches to take its next re-level stamps as its baseline (@ref ringFixApplyCuts), so the link
 * would come back held, and the held-first election could make it the station's tree edge.
 *
 * @param rf      The run state (links and the release counters, cause gap, written).
 * @param station The station's roster index.
 * @param only    The constellation; none forgets every one.
 * @return The held links released, for the events.
 */
std::vector<RingFixForgottenLink> ringFixForgetStation(NetworkRingFix& rf, int station,
                                                       const std::optional<System>& only);

/**
 * @brief Release every held link of a station decided at or after a time: the earthquake response's rule for the
 *        holds fixed since an event at a station it opens (network/qc/StationOpen.hpp).
 *
 * Each such link is un-held as by the release step (@ref ringFixUnholdLink, kind Release) and counted under cause
 * @c Opening.  A link decided before @p since_s keeps its hold; a suspended link is not held and is left.
 *
 * @param rf      The run state (links and the release counters written).
 * @param station The station's roster index.
 * @param since_s The event's epoch (continuous GPS seconds).
 * @param now_s   The epoch (continuous GPS seconds).
 * @param systems The constellations released, by letter; empty: every one.
 * @return The links released, in the table's order.
 */
std::vector<RingFixLinkId> ringFixReleaseStationSince(NetworkRingFix& rf, int station, double since_s, double now_s,
                                                      const std::string& systems = {});

// ---- The response to a tracking break of the link's own (network.ring_fix.resume_response) ----

/**
 * @brief The class of a held link's resumption this epoch, from the slip layer's records of the epoch.
 *
 * Only records of the link's own station and satellite that name one of its signals count (an off-pair return of the
 * satellite is not the link's break).  Such a row record (@c GapResumption) is clean only when it measured the link's
 * own pair (either order) without a shift, the entry check's rule, and unmeasured otherwise; a signal record
 * (@c SigResumption) counts when its signal is one of the link's.  First match wins: shifted, then unmeasured, then
 * clean.
 * @param id   The link.
 * @param rows The epoch's row-level resumptions (@c RawSlipEpoch::resumptions).
 * @param sigs The epoch's one-signal resumptions (@c RawSlipEpoch::sig_resumptions).
 * @param lli_bits The bits of a loss-of-lock digit that count (network/slip/LossOfLock.hpp).
 * @return The class, with the geometry-free change, the gap and whether the record that set it reports a loss of lock.
 */
RingFixResumeReading ringFixResumeClassOf(const RingFixLinkId& id, const std::vector<GapResumption>& rows,
                                          const std::vector<SigResumption>& sigs, int lli_bits);

/// One edge of a response to a tracking break, for its event row and counters.
struct RingFixResumeEdge {
    enum class Kind : std::uint8_t {
        Release,  ///< "release": the hold released at the resumption.
        Suspend,  ///< "revalidate": the hold suspended at the resumption (first edge).
        Clear,    ///< "revalidate": the suspension ended (second edge), with @ref verdict.
    };
    Kind               kind{Kind::Release};             ///< What happened.
    RingFixLinkId      id;                              ///< The link.
    RingFixResumeClass cls{RingFixResumeClass::None};   ///< The resumption's class.
    bool               carry_fresh{false};              ///< The link's carry was missing at the resumption.
    std::string        verdict;                         ///< Clear: "revalidated", "contradicted", "expired" or "ended:<cause>".
    long long          n1{0};                           ///< The held band-1 integer.
    long long          n2{0};                           ///< The held band-2 integer.
    long long          m1{0};                           ///< Clear, contradicted: the float's band-1 integer.
    long long          m2{0};                           ///< Clear, contradicted: the float's band-2 integer.
    double             d_gf_m{0.0};                     ///< The resumption's geometry-free change (m).
    long long          gap_epochs{0};                   ///< The resumption's gap (processed epochs).
    int                lli{0};                          ///< The resumption's loss-of-lock bit.
};

/**
 * @brief The response to a tracking break of the link's own, before PASS B (network.ring_fix.resume_response).
 *
 * Gate: returns at once with the key off.  For each held link with a reading of class shifted or unmeasured that the
 * release step would not release for chain or slip (latched, root changed, tree, cut): "release" releases it (cause
 * resume), "revalidate" suspends it (not held, the integers kept in @ref RingFixLink::crossing).  A clean reading keeps
 * the hold and is counted.  Under "revalidate" a suspended link in @p obs is ended by a latch, a root change, a tree
 * entry or a new resumption of any class but clean.  The caller re-opens the carried entries of every released or
 * suspended link and writes the events.
 * @param rf    The run state (links and counters written).
 * @param obs   The held links' readings this epoch, and the suspended links' under "revalidate".
 * @param now_s The epoch (continuous GPS seconds).
 * @return One edge per release, suspension and ended suspension.
 */
std::vector<RingFixResumeEdge> ringFixResumeStep(NetworkRingFix& rf, const std::map<RingFixLinkId, RingFixHoldObs>& obs,
                                                 double now_s);

/// The verdict of the test of a suspended link's held integers against its float.
enum class RingFixResumeTest : std::uint8_t {
    None,          ///< No usable float or covariance: no evidence this epoch.
    Agree,         ///< The held integers accepted at the level, and the odds rule decides them.
    Contradict,    ///< The held integers rejected at the level, and the odds rule decides other integers.
    Undecided,     ///< Neither: the float does not yet tell.
};

/**
 * @brief The test of a suspended link's held integers against its float, in the float's own scale.
 *
 * T = d' (s^2 Q)^-1 d with d the float minus (n1, n2) in cycles, Q its formal covariance and s the run's
 * network.ring_fix.sigma_scale, against the chi-square quantile with two degrees of freedom at
 * @ref kRingFixResumeLevel (-2 ln level); the odds rule is the gate's (both log-odds at least
 * @ref kRingFixMinLogOdds, formal sigmas times s), without the gate's fixed fraction bound.  No fixed size enters.
 * @param g      The gate's reading of the float (@ref ringFixGate with the run's sigma_scale).
 * @param o      The decision's reading of the link (the float and its covariance).
 * @param n1     The held band-1 integer.
 * @param n2     The held band-2 integer.
 * @param sigma_scale The run's factor on the formal sigmas.
 * @param T_out  Optional out: the statistic (NaN without a usable covariance).
 * @return The verdict.
 */
RingFixResumeTest ringFixResumeTest(const RingFixGate& g, const RingFixDecideObs& o, long long n1, long long n2,
                                    double sigma_scale, double* T_out = nullptr);

/**
 * @brief The open suspensions (network.ring_fix.resume_response "revalidate").
 * @param rf The run state.
 * @return The links with an active crossing record.
 */
long long ringFixActiveCrossings(const NetworkRingFix& rf);

// ---- End of the response to a tracking break ----

/**
 * @brief Read an audit frame-target file into the run state.
 *
 * Header contract: the line begins `station,sat,signal,frame_int` (the frame-target files of
 * scripts/irdu_frame_targets.py; further columns are ignored).
 *
 * @param path File to read.
 * @return (station name, satellite, signal) -> frame integer.
 * @throws std::runtime_error on a missing file, a malformed header or row, or a duplicate arc.
 */
std::map<std::tuple<std::string, std::string, std::string>, long long>
ringFixReadAuditFile(const std::string& path);

/// The audit's verdict on one held link at one epoch.
enum class RingFixAudit : std::uint8_t {
    Right,     ///< Both bands' integers equal the file's.
    Wrong,     ///< A band's integer differs from the file's.
    Unlisted,  ///< The file lists neither band.
};

/**
 * @brief The audit of one held link.
 * @param audit        The audit file's integers.
 * @param station_name The link's station name.
 * @param id           The link.
 * @param n1           Its held band-1 integer.
 * @param n2           Its held band-2 integer.
 * @return Right when every listed band matches and at least one is listed, Wrong when a listed
 *         band differs, Unlisted when neither band is listed.
 */
RingFixAudit ringFixAuditLink(
    const std::map<std::tuple<std::string, std::string, std::string>, long long>& audit,
    const std::string& station_name, const RingFixLinkId& id, long long n1, long long n2);

// ---- Stage N2: held integers through the chain's events ------------------------------------------

/**
 * @brief One cut release of the epoch on one band, as the held integers read it.
 *
 * The chain re-attached the moved side M (the released vertex and its subtree) through a released
 * edge; every vertex of M moved by one integer frame step on the band.  The step is known only when
 * the released edge was a held link before the event (@ref ringFixCutStep).
 */
struct RingFixCut {
    std::string           sys;             ///< The band's constellation key ("G", "E"; empty: any), the release's group being "<key>|<signal>".
    std::string           signal;          ///< The band's phase signal.
    std::set<int>         stations;        ///< Receivers of M (roster index).
    std::set<std::string> sats;            ///< Satellites of M.
    bool                  known{false};    ///< The step is known.
    long long             delta{0};        ///< M's frame step on the band (cycles), when known.
    std::string           row;             ///< The releasing row's name ("rehost", "returning", "slip", "merge").
    int                   entry_station{-1};  ///< The released edge's station (the edge that carries M now).
    std::string           entry_sat;          ///< The released edge's satellite.
    bool                  held_first{false};  ///< The walk took the released edge first because its integer was held.
};

/**
 * @brief The frame step of a cut's moved side from its released edge.
 *
 * With the released edge e' held at N_h before the event and pinned at k' now: delta = N_h - k' when
 * the moved vertex is e''s satellite, k' - N_h when it is e''s receiver.
 *
 * @param held_before   The released edge was held before the event (and not latched, not tripped).
 * @param n_held        Its held integer on the band.
 * @param target_cyc    Its target this epoch (cycles), which must be an integer.
 * @param sat_is_child  The moved vertex is the released edge's satellite.
 * @param[out] delta    The step, written when known.
 * @return True when the step is known.
 */
bool ringFixCutStep(bool held_before, long long n_held, double target_cyc, bool sat_is_child,
                    long long& delta);

/**
 * @brief Whether a cut's entry link's held integer is a known step: the one owner of that decision.
 *
 * The chain's returning row declares a returning vertex's step unknown (its first-sighting target); the cut step
 * (@ref ringFixCutStep) makes it known from a held entry link.  With @p revalidate the held entry must also pass:
 * a link that came back across a gap needs the gap re-entry test's clean measurement of its own held pair (a slip on
 * the held pair, unseen because the slip layer watched other bands, once became a satellite's level), and a Galileo
 * E1/E5a link whose near-null signature sits at a whole step is refused (such steps were once found promoted into the
 * tree).  Without @p revalidate a usable link is known, as before.
 *
 * @param e           The entry link's evidence.
 * @param revalidate  The entry is checked (@c NetworkRingFix::entryGapChecked: entry_revalidate or resume_response on).
 * @param max_if_m    The bound on the signature's ionosphere-free deviation (network.ring_fix.nn_guard_max_if_m): a
 *                    larger one is the link's own code bias, not a step.
 * @return The verdict; only @c Known makes the step known.
 */
RingFixEntryVerdict ringFixEntryVerdict(const RingFixEntryEvidence& e, bool revalidate, double max_if_m);

/// @brief The verdict's name for events and logs. @param v The verdict. @return "known", "gap_unchecked", ...
const char* ringFixEntryVerdictName(RingFixEntryVerdict v);

/// Who asks whether a held entry's step is known (@ref chainEntryStep).
enum class ChainEntryKind : std::uint8_t {
    CutEntry,      ///< The ring fix's cut: the entry link that carries a released moved side (@ref ringFixCutStep).
    ReturningRow,  ///< The chain's returning row: a vertex that rejoins its tree after an absence.
    KeepCarry,     ///< The chain's rehost row onto a held link (network.ring_fix.rehost_keep_carry).
};

/**
 * @brief Whether a held entry's step is known: the one owner of that decision for the three mechanisms that ask it.
 *
 * A pair's held link that enters the chain's tree carries its integer as a known step only by this decision (an entry
 * is a re-coupling, standing invariant 7; a cascade's: @ref ringFixCascadeKeepInteger).  Each mechanism's own rule:
 *  - @c CutEntry: @ref ringFixEntryVerdict (a usable link; with @p revalidate, the gap re-entry test and the near-null
 *    signature as well);
 *  - @c ReturningRow: never known (@c RowUnknown): the returning vertex takes its first-sighting target and the walk
 *    re-references its moved side, while the ring fix's cut re-expresses its held links across it (a different
 *    object, decided by @c CutEntry);
 *  - @c KeepCarry: the cut's rule, on evidence gathered before the election (@ref ringFixGatherKeepEvidence: the gap
 *    resumptions of PASS A, the near-null signature of the epoch's start); off, a usable link is known.
 *
 * @param kind        Who asks.
 * @param e           The entry link's evidence.
 * @param revalidate  The entry is checked (@c NetworkRingFix::entryGapChecked; read by @c CutEntry and @c KeepCarry).
 * @param max_if_m    The near-null signature's ionosphere-free bound (network.ring_fix.nn_guard_max_if_m).
 * @return The verdict; only @c Known makes the step known.
 */
RingFixEntryVerdict chainEntryStep(ChainEntryKind kind, const RingFixEntryEvidence& e, bool revalidate,
                                   double max_if_m);

/**
 * @brief Gather this epoch's entry evidence of every held link for the keep-carry path's check.
 *
 * Runs before the election (network.ring_fix.rehost_keep_carry with entry_revalidate or with resume_response not "off";
 * otherwise it only empties @c keep_evidence).  A link's evidence: whether its arc came back across a gap this epoch,
 * and whether the gap re-entry test measured and found shifted its own held pair (the slip layer's gap resumptions,
 * final after PASS A); with entry_revalidate its near-null signature, from the ring fix's state at the epoch's start
 * (the last epoch's code residuals).  The election takes each link's usability from this epoch's latch.
 *
 * @param rf           The ring fix's state; writes @c keep_evidence.
 * @param resumptions  This epoch's gap resumptions (the slip-QC channel's).
 */
void ringFixGatherKeepEvidence(NetworkRingFix& rf, const std::vector<GapResumption>& resumptions);

// The chain election's writes to the ring fix's state: the election reads the held links and changes the ring fix's
// state only through these functions.

/// How a chain re-host onto a held link ended (network.ring_fix.rehost_keep_carry, and
/// network.ring_fix.cascade_rehost_keep for a cascade's third band).
enum class RingFixRehostKeep : std::uint8_t {
    Kept,        ///< The new host's carry sits on the held integer and the draft's step is known: kept at a step of 0.
    OffInteger,  ///< Released: the new host's carry is off the held integer.
    NotKept,     ///< Released for another cause: no carry at the new host, or an unknown draft step.
};

/**
 * @brief Count a chain re-host onto a held link in the run counters.
 * @param rf       The ring fix's state; writes @c counters, or the cascade's @c cascade_counters entry.
 * @param cascade  The cascade whose third band was re-hosted onto one of its held links; null for a pair's link.
 * @param outcome  How the re-host ended.
 */
void ringFixCountRehost(NetworkRingFix& rf, const RingFixCascade* cascade, RingFixRehostKeep outcome);

/**
 * @brief Count a re-host onto a usable held link that the entry check examined (@c NetworkRingFix::entryGapChecked with
 *        network.ring_fix.rehost_keep_carry), and record a refused one for the decision seam's events.
 * @param rf       The ring fix's state; writes @c counters and @c keep_refusals.
 * @param id       The held link the re-host would keep.
 * @param verdict  The held entry's step under keep-carry's rule (@ref chainEntryStep).
 */
void ringFixCountKeepCheck(NetworkRingFix& rf, const RingFixLinkId& id, RingFixEntryVerdict verdict);

/**
 * @brief Record the election's outcome of an untied satellite's move and retire the move (network.ring_fix.reattach):
 *        counted as applied or missed, kept for the decision seam's events, erased from the moves.
 * @param rf       The ring fix's state; writes @c counters, @c untied_outcomes and @c untied_moves.
 * @param outcome  The outcome; its signal and satellite key the move.
 */
void ringFixRecordUntiedOutcome(NetworkRingFix& rf, const RingFixUntiedOutcome& outcome);

/**
 * @brief Add one election's third-band tree edges of a cascade to its run counters, by how the walk took them.
 * @param rf       The ring fix's state; writes the cascade's @c cascade_counters entry (created when absent).
 * @param cascade  The cascade.
 * @param pair     Edges taken as pair tree edges (lead rank 1, not a re-attachment's lead arc).
 * @param held     Edges taken as held links (lead rank 2 or more).
 * @param other    Every other edge, a re-attachment's lead arc included.
 */
void ringFixCountCascadeTree(NetworkRingFix& rf, const RingFixCascade& cascade, long long pair, long long held,
                             long long other);

/**
 * @brief Write the ring fix's memory to the snapshot's chain memory section (network.state_snapshot_chain_capture):
 *        its first epoch, its links and open suspensions, the last tree times, the certified edges, the settled sets
 *        and waits, the cascade links, the previous targets, the untied satellites' times and moves and the guard's
 *        pending re-opens, one line each (tags @c R*); with network.ring_fix.sign_release the sign statistic, the links' bars, sign
 *        marks, trip trigger, decision fraction and sigma (network/ar/RingFixSignMemory.hpp).  Not written: a link's settle start and
 *        window sums; the counters; the state of the other monitors, of the tree-edge test and of the stop.
 * @param rf  The ring fix's state.
 * @param os  The section being written.
 */
void ringFixWriteMemory(const NetworkRingFix& rf, std::ostream& os);

/**
 * @brief Read one line of the ring fix's memory back (network.resume_chain_restore).
 * @param rf  The ring fix's state; written.
 * @param f   The line's comma-separated fields, the tag first.
 * @return True when the line is one of the ring fix's and was read; false for another tag or a malformed line.
 */
bool ringFixReadMemoryLine(NetworkRingFix& rf, const std::vector<std::string>& f);

/// What the cuts of an epoch did to the held links.
struct RingFixCutOutcome {
    std::vector<std::pair<RingFixLinkId, std::string>> released;  ///< Links released (crossing a cut with an unknown step), with the cut's row.
    /// Links re-expressed: (link, step on band 1, step on band 2, the rows).
    std::vector<std::tuple<RingFixLinkId, long long, long long, std::string>> reexpressed;
    long long touched{0};   ///< Held links with an end in a moved side (their carries were erased: stamps rebased).
    /// Per cut, in the order given: the held links that cross it and stay held (the re-expressed ones included).
    std::vector<std::vector<RingFixLinkId>> kept_by_cut;
};

/**
 * @brief Apply an epoch's cuts to the held links.
 *
 * A held link with exactly one end in a cut's moved side on one of its bands is re-expressed by the
 * cut's step (minus when its satellite is in M, plus when its receiver is) when the step is known,
 * and released (cause chain) when it is not; one with both ends in M, or none, keeps its integer.
 * Every held link with an end in a moved side has its carried stamps rebased at the next release step.
 * A bar on a link's integers in force (or a sign release's pending comparison) is re-expressed by the
 * same rule, held or not; at an unknown step the bar and the comparison end (counted).
 * A cut's moved side is the released vertex's whole subtree, so a link that leaves a nested cut and its
 * outer one crosses both and takes both steps.
 *
 * @param rf    The run state (links and counters written).
 * @param cuts  This epoch's cuts.
 * @param now_s The epoch (continuous GPS seconds).
 * @return What the cuts did.
 */
RingFixCutOutcome ringFixApplyCuts(NetworkRingFix& rf, const std::vector<RingFixCut>& cuts, double now_s);

/**
 * @brief Ends every suspension (network.ring_fix.resume_response "revalidate") that a cut separates: one end of the
 *        link on the cut's moved side and the other not, on the link's constellation and either band.  Known or
 *        unknown, the step leaves the record's integers in a frame other than the one they were decided in.
 * @param rf    The run state (links and counters written).
 * @param cuts  This epoch's cuts.
 * @param now_s The epoch (continuous GPS seconds).
 * @return One edge (kind clear, verdict "ended:cut") per ended suspension.
 */
std::vector<RingFixResumeEdge> ringFixEndCrossingsAtCuts(NetworkRingFix& rf, const std::vector<RingFixCut>& cuts,
                                                         double now_s);

/**
 * @brief The band of a held link that a cut is on.
 *
 * A band is a constellation and a phase signal: GPS L1 and Galileo E1 share the code L1C, and a cut
 * on one says nothing about the other's frame.
 *
 * @param c  The cut (an empty @c sys matches any constellation).
 * @param id The link.
 * @return 1 or 2 for the link's band 1 or band 2, 0 when the cut is on neither.
 */
int ringFixCutBand(const RingFixCut& c, const RingFixLinkId& id);

/// A tree edge of the previous epoch that is a chord of its pair family now.
struct RingFixInheritCand {
    RingFixLinkId id;               ///< The link.
    long long     k1{0};            ///< Its target on band 1 at the previous epoch (cycles).
    long long     k2{0};            ///< Its target on band 2 at the previous epoch (cycles).
    double        lambda1{0.0};     ///< Band-1 wavelength (m).
    double        lambda2{0.0};     ///< Band-2 wavelength (m).
    bool          latched{false};   ///< Either band in this epoch's free-epoch latch.
    int           ring{-1};         ///< Its ring now.
    std::string   root;             ///< Its component's root now.
};

/**
 * @brief Hold the old hosts: each candidate not held and not latched is held at its previous targets
 *        moved by the steps of the cuts it crosses, when every such step is known.
 * @param rf    The run state.
 * @param cands The candidates.
 * @param cuts  This epoch's cuts.
 * @param now_s The epoch.
 * @return One Hold event (flag @c inherited) per link held.
 */
std::vector<RingFixEvent> ringFixInherit(NetworkRingFix& rf, const std::vector<RingFixInheritCand>& cands,
                                         const std::vector<RingFixCut>& cuts, double now_s);

// ---- Truth (simulation only) ----------------------------------------------------------------------

/// One link of a signal beside the truth (network/ar/RingFixTruthTree.hpp).
struct RingFixTruthLink {
    int         station{-1};   ///< Roster index.
    std::string sat;           ///< Satellite.
    long long   off{0};        ///< The integer the network imposes less the arc's true one (cycles).
};

/// The links of one signal of one pair family at one epoch beside the truth.
struct RingFixTruthSignal {
    std::string                   sys;             ///< Constellation letter.
    std::string                   sig1;            ///< The pair's first signal.
    std::string                   sig2;            ///< The pair's second signal.
    bool                          second{false};   ///< The signal is the pair's second.
    std::vector<RingFixTruthLink> links;           ///< The links held in this epoch's solve, then the tree's.
    std::size_t                   n_held{0};       ///< How many of them are held links.

    /// @return The signal.
    const std::string& signal() const { return second ? sig2 : sig1; }
    /// @return The key of its shifts ("E|L1C/L5Q|L5Q").
    std::string key() const { return sys + "|" + sig1 + "/" + sig2 + "|" + signal(); }
    /// @param id A link.
    /// @return True when the link is of this pair family.
    bool holds(const RingFixLinkId& id) const { return id.sat.compare(0, 1, sys) == 0 && id.sig1 == sig1 && id.sig2 == sig2; }
};

/// The whole-cycle shifts of the stations and satellites between the network's integers and the true ones, in one signal
/// (network/ar/RingFixTruthTree.hpp).
struct RingFixTruthShifts {
    std::map<int, long long>         station;   ///< Roster index -> cycles.
    std::map<std::string, long long> sat;       ///< Satellite -> cycles.
};

/**
 * @brief The fixture's truth as the ring fix reads it: each arc's integer and slips, each receiver's
 *        wind-up per satellite, and the producer's wind-up branch of each arc.
 *
 * The producer's integer of an arc is the fixture's slip-accumulated integer plus the branch
 * round_half_up(wu(t0)), wu the fixture's accumulated wind-up at the arc's first epoch t0, a new arc
 * after a gap above @ref kRingFixArcGapS (the rule of scripts/simnet_producer_ar_grade.py).
 */
struct RingFixTruth {
    /// One arc's integer and its jumps (continuous GPS seconds, cycles), ascending.
    struct Arc {
        long long n_int{0};                              ///< The pre-slip integer.
        std::vector<std::pair<double, long long>> slips;  ///< (time, jump).
    };
    /// One wind-up branch of a (receiver, satellite): its first epoch, its last epoch, its integer.
    struct Branch {
        double    start_tow{0.0};  ///< First epoch (time of week, s).
        double    last_tow{0.0};   ///< Last epoch seen (time of week, s).
        long long k{0};            ///< The branch integer.
    };
    std::map<std::tuple<int, std::string, std::string>, Arc> arcs;          ///< (station, sat, signal) -> the arc.
    std::map<std::pair<int, std::string>, std::map<double, double>> windup; ///< (station, sat) -> tow -> cycles.
    std::map<std::pair<int, std::string>, std::vector<Branch>> branches;   ///< (station, sat) -> its branches.
    long long arcs_without_windup{0};   ///< Branches started without a wind-up row (k = 0).
    /// The last audited epoch's shifts, by pair family and signal ("E|L1C/L5Q|L5Q").
    std::map<std::string, RingFixTruthShifts> shifts;
    /// The tree's links wrong at the last audited epoch: (station, satellite) -> their errors ("L1C -1 L5Q -1").
    std::map<std::pair<int, std::string>, std::string> tree_wrong;
    std::map<std::pair<int, std::string>, long long> tree_wrong_epochs;   ///< Each tree link that was wrong -> at how many epochs.
};

/// A gap above this ends a (receiver, satellite) arc for the wind-up branch (s).
inline constexpr double kRingFixArcGapS = 300.0;

/**
 * @brief round_half_up of a wind-up in cycles: floor(w + 0.5).
 * @param w The accumulated wind-up (cycles).
 * @return The branch integer.
 */
long long ringFixWindupBranch(double w);

/**
 * @brief Record that a (receiver, satellite) is seen at an epoch: a new branch at its first epoch or
 *        after a gap above @ref kRingFixArcGapS, with the wind-up at that epoch.
 * @param T       The truth.
 * @param station Roster index.
 * @param sat     Satellite.
 * @param tow     Time of week (s).
 */
void ringFixTruthObserve(RingFixTruth& T, int station, const std::string& sat, double tow);

/**
 * @brief Carry a (receiver, satellite)'s wind-up branch over a stop of the whole network for as long as the producer walked
 *        its accumulator (network/slip/StopReturn.hpp), so that the audit and the producer end an arc at the same time.
 *
 * Acts on the last branch when it was live at the walk's start (last seen no more than @ref kRingFixArcGapS before it):
 * its last epoch becomes the last time walked.  @ref ringFixTruthObserve then continues it or starts a new branch by its
 * own rule.
 * @param T        The truth.
 * @param station  Roster index.
 * @param sat      Satellite.
 * @param from_tow The epoch the accumulator held before the walk (time of week, s).
 * @param to_tow   The last time walked (time of week, s); not above @p from_tow: nothing to do.
 */
void ringFixTruthWalked(RingFixTruth& T, int station, const std::string& sat, double from_tow, double to_tow);

/**
 * @brief The producer's true integer of an arc at an epoch.
 * @param T       The truth.
 * @param station Roster index.
 * @param sat     Satellite.
 * @param signal  Phase signal.
 * @param now_s   Continuous GPS seconds (the slips' clock; a slip at now_s counts).
 * @param tow     Time of week (s), for the branch.
 * @param[out] n  The integer.
 * @return False when the arc has no truth row.
 */
bool ringFixTruthN(const RingFixTruth& T, int station, const std::string& sat, const std::string& signal,
                   double now_s, double tow, long long& n);

/**
 * @brief The true integer of a chord in the frame of an epoch: the sum over its fundamental cycle of
 *        coefficient times the true integer, less the sum over the tree terms of coefficient times target.
 * @param T            The truth.
 * @param terms        The cycle's terms: (station, satellite, signal, coefficient), the chord included (+1).
 * @param pin_sum_cyc  Sum over the tree terms of coefficient times target (cycles).
 * @param pins_integer Every target on the path is an integer.
 * @param now_s        Continuous GPS seconds.
 * @param tow          Time of week (s).
 * @param[out] n       The integer.
 * @return False when a target is not an integer, a term has no truth, or the sum is not an integer.
 */
bool ringFixTruthFrameInteger(const RingFixTruth& T,
                              const std::vector<std::tuple<int, std::string, std::string, int>>& terms,
                              double pin_sum_cyc, bool pins_integer, double now_s, double tow, long long& n);

/**
 * @brief Read one receiver's truth_windup.csv.
 *
 * Header contract: the line begins `week,tow_s,satellite,windup_cycles`.
 *
 * @param path File to read.
 * @return satellite -> tow -> accumulated wind-up (cycles).
 * @throws std::runtime_error on a missing file or a malformed header or row.
 */
std::map<std::string, std::map<double, double>> ringFixParseWindupCsv(const std::string& path);

// ---- The network seams ----------------------------------------------------------------------

struct NetworkRun;          // network/driver/Run.hpp
struct NetworkEpoch;        // network/driver/Epoch.hpp
struct NetworkRunEndView;   // network/runend/RunEnd.hpp
struct NetworkRunContext;   // network/state/RunContext.hpp
struct StationAssembly;     // network/driver/RunTypes.hpp
struct StationCarryFrame;   // network/assembly/StationBuild.hpp
struct NetworkSolutionEpoch;   // products/NetworkProductEmitter.hpp
struct RelevelEpochState;   // network/driver/RunTypes.hpp
struct NetStation;          // network/driver/RunTypes.hpp

// The helpers the seams and their stages share (network/ar/RingFixSeams.cpp, the stages of
// network/ar/RingFixHold.hpp and network/ar/RingFixDecide.hpp).

/**
 * @brief The chain record's group key of a link's band.
 * @param sat The satellite ("E05"); its first letter names the constellation.
 * @param sig The band's phase signal ("L1C").
 * @return "<letter>|<signal>" ("E|L1C"), the key the record's edges and roots carry (a chord record carries none).
 */
std::string ringFixGroupOf(const std::string& sat, const std::string& sig);

/**
 * @brief The arcs in this epoch's free-epoch latch, as (station, satellite, signal).
 * @param relevel This epoch's latch (the PASS A slip and re-entry responses; the float vehicle's drops follow it).
 * @return Every latched arc whose ambiguity key round-trips to an arc.
 */
std::set<net::ArcTuple> ringFixLatchedArcs(const RelevelEpochState& relevel);

/**
 * @brief The near-null signature's inputs: every held Galileo E1/E5a chord whose moving averages of
 *        its code residuals span @c rf.nn_min_epochs, with its step 4 lambda2 - 3 lambda1, and every such chord of a
 *        family of @c rf.nn_families (network.ring_fix.nn_families) with its pair from @ref ringFixNearNullPair and
 *        the step b lambda2 - a lambda1.
 *
 * The guard (network.ring_fix.nn_guard), the monitor (network.ring_fix.nn_monitor) and the entry
 * re-validation (network.ring_fix.entry_revalidate) read the verdicts of the same inputs.
 *
 * @param rf The ring fix (its links and their moving averages).
 * @return One input per qualifying held chord, in link order.
 */
std::vector<RingFixNearNullIn> ringFixNearNullInputs(const NetworkRingFix& rf);

/**
 * @brief A station's roster name for an event row.
 * @param stations The roster.
 * @param i        The station's roster index.
 * @return Its name, or "" when @p i is out of range.
 */
std::string ringFixStationName(const std::vector<NetStation>& stations, int i);

/**
 * @brief Setup builder: builds the run state when @c network.ring_fix.enable is set.  Called once from runNetwork.
 * @param run The run: writes run.ctx.carry.ring_fix; reads run.nc, run.setup, run.ctx.knobs and run.log.
 * @throws std::runtime_error when the audit file or the fixture's truth cannot be read, a cascade's wavelength or the
 *         masked station is unknown, or an armed test lacks the rule, the order or the chain's slip row it needs.
 */
void networkRingFixArm(NetworkRun& run);

/**
 * @brief Before PASS B: the releases of this epoch and the hold rows PASS B folds.
 *
 * Serial, after the phase-datum election (the chain record) and PASS A's slip latch, and before
 * the float vehicle's drop pass and PASS B.  Reads each held link's state from the chain record,
 * the latch and the carried entries, runs @ref ringFixReleaseStep, re-opens the released links'
 * carried entries for every cause (the vehicle's drop under float_kf, an erase on the leveling vehicle; one re-levelled
 * since the decision only on the float vehicle, when tighter than @ref kRingFixReleaseFloorM2), writes the
 * release events and rebuilds the hold table.  Gate: the run state exists.  The body is an
 * ordered list of stages (network/ar/RingFixHold.hpp, which states their order and why).
 *
 * @param run The run. Written: run.ctx (the ring fix's state, the released links' carries, the injector's ledger),
 *            run.traces (events), run.setup.stations (a planted pin). Read: run.config, run.engines.slip_qc, run.log.
 * @param ep  The epoch: ep.se.time, ep.clock.pl_now_s, ep.events.phase_datum.chain, ep.events.slip.relevel,
 *            ep.pass_a.present (the truth's arcs).
 */
void networkRingFixHoldEpoch(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The hold rows of one station: one diagonal prior row per held band column.
 *
 * Step `ring_hold` of kStationCarrySteps (network/assembly/StationBuild.hpp); its kinds:
 * PriorAmbiguityRingHold.  It returns at once unless `legacy_local_inject` holds and the hold
 * table is non-empty.  Records: the rfix_* counters of StationAssembly.
 *
 * @param carry The station's carry frame (the build, the priors, the block columns).
 */
void networkRingFixPriors(StationCarryFrame& carry);

/**
 * @brief Folds the stations' hold-row accounting into the run counters.  Serial, after the
 *        parallel produce.  Does nothing without the run state.
 * @param ctx     The run context: the counters are written.
 * @param asm_res The stations' assembled blocks, read.
 */
void networkRingFixStationTally(NetworkRunContext& ctx,
                                const std::vector<StationAssembly>& asm_res);

/**
 * @brief After the solve: the monitor, the audit and the decisions of this epoch.
 *
 * Serial, after the producer's search and the lattice step, before the solution's preparation.
 * Forms each pair-family chord's two-band float and conditional covariance (the chord table's
 * quantities, @c chainChordFloats), its ring (@ref ringFixRings), its lattice integers and its
 * carried entries' stamps; each held link's post-fit ionosphere-free phase residual; runs
 * @ref ringFixDecideStep; audits every held link; writes the hold events and the trace.
 * Gate: the run state exists and the chain record is armed.  The body is an ordered list of
 * stages (network/ar/RingFixDecide.hpp, which states their order and why).
 *
 * @param run The run. Written: run.ctx (the ring fix's state, the screen's and the station verdict's counters),
 *            run.traces (events, trace), run.setup.link_iono (integer marks). Read: run.engines, run.setup, run.config.
 * @param ep  The epoch after the solve: ep.solve (x_s, plan), ep.assembly (asm_res, est_index_of), ep.events (the
 *            chain record, the latch), ep.pass_a.modeled (the elevations), ep.se.time, ep.clock.
 */
void networkRingFixDecide(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief What the ring fix notes of an epoch that ends at an exit of the solve, where its decision does not run.
 *
 * Called by @c networkSolveSkip (network/solve/SolveGlue.hpp).  The links the epoch's rows hold keep their unbroken
 * runs (@ref ringFixPresentAtWithheldEpoch), and the links on its tree are stamped as at a decision, so one withheld
 * epoch does not stop the decisions of the whole network for the event window.
 *
 * Gate: the ring fix's state and an armed chain record.
 *
 * @param run The run; written: @c ctx.carry.ring_fix (the links' last chord times, the last tree times, the counter).
 * @param ep  The epoch, read: @c events.phase_datum.chain, @c assembly.asm_res, @c clock.pl_now_s.
 */
void networkRingFixWithheldEpoch(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief The near-null monitor (network.ring_fix.nn_monitor): an epoch observer, measure-only.
 *
 * After the decision, the centred code signature of every held Galileo E1/E5a chord (the guard's moving averages and
 * verdicts, nothing moved) is tallied by @ref ringFixNnMonitorStep; an RINGFIX nn_monitor_on / nn_monitor_off event at
 * each episode's edges; a run-end table of the chords with the most step epochs.  Its row in kNetworkEpochObservers
 * (slot RosterTail).  Gate: the ring fix's state exists and the monitor is armed.
 *
 * @param run The run. Written: the ring fix's monitor state, run.traces (events). Read: the held chords' averages.
 * @param ep  The epoch (its time).
 */
void networkRingFixNearNullMonitor(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Stamps the settled flags on an epoch's phase-bias records (network.ring_fix.settled_flags).
 *
 * On a record of a held family (a pair of @p rf's pairs or, unless the cascades only log, a cascade's third signal;
 * matched by constellation and signal) signal_integer is the satellite signal's settled flag of this epoch (false when
 * the satellite has none) and wide_lane_integer is 1; on every other record both are 0.  Called last in the solution's
 * preparation, after every record exists: the wire fill copies a record of the same band and channel
 * family into a missing modelled signal, and the copy carries the flags of its own signal, not those
 * of its source.
 *
 * @param sol The epoch's solution; every phase-bias record is stamped in place.
 * @param rf  The ring fix after this epoch's decisions (its pairs and its settled flags).
 */
void ringFixStampSettledFlags(NetworkSolutionEpoch& sol, const NetworkRingFix& rf);

/**
 * @brief Run-end report: the ring fix's decisions, holds, releases, refusals and audit.
 *
 * Gate: the run state exists (nothing is printed otherwise).
 *
 * @param v The run at its end.
 * @return 0 (the report does not set the exit code).
 */
int networkRingFixRunEnd(const NetworkRunEndView& v);

} // namespace GnssProcessor
