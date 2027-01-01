/**
 * @file GrossLos.cpp
 * @brief Implementation of the gross line-of-sight screen (
 *        docs/record/SPEC_event_harness.md §24.18).  GrossLos.hpp gives the
 *        rationale and the contract.
 *
 * The row walk below uses the same walk and the same family classification as
 * @c networkPostfitSigma0 (`network/diag/FrameDiag.cpp`), the pass that measures
 * the residuals this screen acts on.  If the two disagreed about which rows are
 * code, the grade (`network_pf_rows.csv`) and the response would describe different populations.  The
 * differences are that this walk is not gated on a trace being open, that its statistic undoes the deweight
 * of a declared line of sight (the trace writes the folded weight), and that it acts on what it finds.
 */

#include "network/qc/GrossLos.hpp"

#include "network/state/RunContext.hpp"      // ctx.knobs / ctx.carry / ctx.counters
#include "config/GnssConfig.hpp"          // config_.getNetworkConfig()
#include "config/NetworkConfigTypes.hpp"
#include "network/assembly/RowClassify.hpp"  // rowTagAt, isCodeObservationKind, rowObservationCode
#include "network/diag/RunTraces.hpp"   // emitEvent

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// The run-end reports at the end of this file:
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunTypes.hpp"
#include <cstddef>
#include <memory>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "rinex/MultiRinexSync.hpp"

namespace GnssProcessor {

// ---------------------------------------------------------------------------
// Pure rules (unit-tested in tests/network/test_network_gross_los.cpp)
// ---------------------------------------------------------------------------

double networkGrossLosUndoDeweight(double r_folded, double scale) {
    return (std::isfinite(scale) && scale > 1.0) ? r_folded * scale : r_folded;
}

GrossLosVerdict networkGrossLosAssess(const std::vector<GrossLosSample>& rows,
                                      double k, int min_rows, double clear_sigma,
                                      bool min_rows_available) {
    GrossLosVerdict d;
    d.n_rows = static_cast<int>(rows.size());
    d.min_rows_eff = std::max(1, min_rows);
    if (rows.empty()) return d;   // absence is not evidence of health: under_clear stays false
    std::set<std::string> sigs;
    std::set<char> bands;   // the band digit of each row's observation code ("C1C" -> '1')
    bool all_under_clear = true;
    for (const auto& s : rows) {
        if (!std::isfinite(s.r)) continue;
        if (s.signal.size() >= 2 && std::isdigit(static_cast<unsigned char>(s.signal[1])))
            bands.insert(s.signal[1]);
        if (s.r > d.r_max) d.r_max = s.r;
        const double av = std::abs(s.v_m);
        if (av > d.v_abs_max) d.v_abs_max = av;
        if (s.r > k) {
            ++d.n_over;
            if (!s.signal.empty()) sigs.insert(s.signal);
        }
        if (s.r > clear_sigma) all_under_clear = false;
    }
    // The bar as a rule (network.gross_los_min_rows_rule).  `fixed` (the default) requires at
    // least min_rows rows over k whatever the line of sight has, which cannot be met
    // when it has fewer rows than the constant.  `available` reads the bar as
    // min(min_rows, the LOS's own code rows), so a one-row line of sight is reachable
    // while a three-row one still needs two: the multi-band corroboration the constant
    // exists for is kept wherever the line of sight can supply it.
    const int bar_fixed = std::max(1, min_rows);
    const int bar_avail = std::max(1, std::min(bar_fixed, d.n_rows));
    d.min_rows_eff = min_rows_available ? bar_avail : bar_fixed;
    d.over = d.n_over >= d.min_rows_eff;
    // The population the fixed rule cannot reach, counted under both rules so that a run
    // with the fixed rule still reports what the available one would have reached: the
    // evidence clears the available bar and the line of sight has fewer rows than the
    // constant.
    d.short_over = (d.n_rows < bar_fixed) && (d.n_over >= bar_avail);
    // The release evidence is not `!over`: the band between clear_sigma and k is
    // neither, and a line of sight sitting there keeps whatever disposition it has.
    // That gap is what gives the two bars their hysteresis.
    d.under_clear = all_under_clear;
    for (const auto& s : sigs) d.signals += (d.signals.empty() ? "" : ";") + s;
    // Whether the epoch can test the line of sight's code (read only under
    // network.gross_los_tested_edges).  Under the free slant ionosphere the code of one band has no
    // redundancy: the ionosphere takes its whole residual, which is then 0 to rounding.
    d.n_bands  = static_cast<int>(bands.size());
    d.testable = d.n_bands >= 2 && d.v_abs_max > kGrossLosTestableMinAbsV_m;
    return d;
}

int networkGrossLosHoldoffClearEpochs(int clear_epochs, int redeclare_n) {
    const int base = std::max(1, clear_epochs);
    int need = base;
    for (int n = 0; n < redeclare_n && need < kGrossLosHoldoffMaxEpochs; ++n) need *= 2;
    return std::max(base, std::min(need, kGrossLosHoldoffMaxEpochs));
}

bool networkGrossLosNoteDeclare(GrossLosState& s, double now_s) {
    const bool inside = s.last_release_s >= 0.0 && now_s - s.last_release_s <= kGrossLosRedeclareWindow_s;
    s.redeclare_n = inside ? s.redeclare_n + 1 : 0;
    s.untested_ep = 0;
    return inside;
}

void networkGrossLosNoteRelease(GrossLosState& s, double now_s) {
    s.last_release_s = now_s;
}

GrossLosEdge networkGrossLosStep(GrossLosState& s, const GrossLosVerdict& v,
                                 int declare_epochs, int clear_epochs, double tow,
                                 bool allow_declare, bool count_tested_only) {
    const int need_dec = std::max(1, declare_epochs);
    const int need_clr = std::max(1, clear_epochs);
    if (!s.gross) {
        s.clear_streak = 0;
        if (!v.over) { s.over_streak = 0; return GrossLosEdge::None; }
        ++s.over_streak;
        if (s.over_streak < need_dec) return GrossLosEdge::None;
        if (!allow_declare) {
            // A guard holds the declaration.  Hold the streak at the requirement:
            // discarding it would lose real evidence, and letting it grow would turn
            // the guard's opening into a burst of simultaneous declarations.  With the
            // streak held, the line of sight declares on the first qualifying epoch
            // after the guard opens and on no earlier one.
            s.over_streak = need_dec;
            return GrossLosEdge::Suppressed;
        }
        s.gross        = true;
        s.over_streak  = 0;           // the evidence is spent; a re-declaration must re-persist
        s.clear_streak = 0;
        s.declared_tow = tow;
        ++s.n_declared;
        return GrossLosEdge::Declare;
    }
    // Declared.  Only the release bar matters; any epoch not under it resets the
    // clearing progress.  Under network.gross_los_tested_edges a clear reading counts only when
    // the epoch tests the line of sight's code: a clear reading that is not a test (a lone band,
    // whose residual the ionosphere can take whole) is no evidence either way, so it neither
    // counts nor resets the streak (resetting would hold a line of sight whose bands alternate
    // until it sets).  A reading not under the bar resets as before, on one band too: a residual
    // the ionosphere did not take is evidence (the carried phase pins the ionosphere of a warm
    // line of sight).
    if (count_tested_only && v.under_clear && !v.testable) { ++s.untested_ep; return GrossLosEdge::None; }
    if (!v.under_clear) { s.clear_streak = 0; return GrossLosEdge::None; }
    ++s.clear_streak;
    if (s.clear_streak < need_clr) return GrossLosEdge::None;
    s.gross        = false;
    s.clear_streak = 0;
    s.over_streak  = 0;
    return GrossLosEdge::Clear;
}

bool networkGrossLosEmitOnset(GrossLosState& s, bool excluded_now) {
    const bool onset = excluded_now && !s.emit_out;
    s.emit_out = excluded_now;
    return onset;
}

GrossLosEmitMark networkGrossLosEmitMark(bool edges, bool onset, bool reseed) {
    if (!edges || onset || reseed) return GrossLosEmitMark::Mark;
    return GrossLosEmitMark::Standing;
}

GrossLosMarkLatchStep networkGrossLosMarkLatch(bool owed_in, bool edge_now, bool reseed_now) {
    GrossLosMarkLatchStep out;
    out.queue_now  = owed_in || edge_now;
    out.late       = owed_in;
    out.owed_after = reseed_now;
    return out;
}

GrossLosColdEdge networkGrossLosColdStep(GrossLosState& s, const GrossLosVerdict& v,
                                         double bound_m, bool in_hold, bool allow_declare,
                                         double tow) {
    if (!(bound_m > 0.0)) return GrossLosColdEdge::None;
    const bool over = v.n_rows > 0 && v.v_abs_max > bound_m;
    if (s.gross) return (s.cold && over) ? GrossLosColdEdge::Refloat : GrossLosColdEdge::None;
    if (!in_hold || !over) return GrossLosColdEdge::None;
    if (!allow_declare) return GrossLosColdEdge::Held;
    s.gross        = true;
    s.cold         = true;
    s.over_streak  = 0;
    s.clear_streak = 0;
    s.declared_tow = tow;
    ++s.n_declared;
    return GrossLosColdEdge::Declare;
}

// ---------------------------------------------------------------------------
// The actuator's publish half (serial, pre-assembly)
// ---------------------------------------------------------------------------

void networkGrossLosPublishScales(NetworkRunContext& ctx,
                                  std::vector<NetStation>& stations) {
    if (!ctx.knobs.gl_on) return;   // off: the map is never populated, so byte-identical
    const double f = ctx.knobs.gl_deweight;
    // Rebuild from scratch: a released or expired line of sight loses its scale in
    // the same pass that a new declaration gains one, and building fresh maps and
    // swapping them in leaves no window in which a stale key survives.
    std::vector<std::map<std::string, double>> fresh(stations.size());
    net::forEach(ctx.entities.los, &net::LosState::gross_los,
                 [&](const LosId& id, const GrossLosState& st) {
                     if (!st.gross) return;
                     const std::size_t i = static_cast<std::size_t>(id.station.index);
                     if (i >= fresh.size()) return;
                     fresh[i][net::satKey(id.sat)] = f;
                 });
    // A station-level declaration folds all of that station's code rows
    // (network.gross_los_station_tier).  The assembly's map is keyed per satellite (the same map the
    // per-LOS response writes), so a station-wide fold is expressed as "every
    // satellite this station was last seen screening".  That set is refreshed each
    // screened epoch, so a satellite that rises while the station is declared is folded
    // from the epoch after it is first screened, and one that sets drops out.
    net::forEach(ctx.entities.stations, &net::StationState::gross_los,
                 [&](const StationId& si, const net::GrossLosStationState& sst) {
                     if (!sst.gross) return;
                     const std::size_t i = static_cast<std::size_t>(si.index);
                     if (i >= fresh.size()) return;
                     for (const auto& sat : sst.sats) fresh[i][sat] = f;
                 });
    for (std::size_t i = 0; i < stations.size(); ++i)
        stations[i].gl_code_sigma_scale.swap(fresh[i]);
}

// ---------------------------------------------------------------------------
// The hold: the bounded decoupling edge (network.gross_los_bound, standing invariant #7)
// ---------------------------------------------------------------------------
namespace {

/// True when station @p si stands declared at the station tier (network.gross_los_station_tier).
bool stationDeclaredGross(const NetworkRunContext& ctx, int si) {
    const net::GrossLosStationState* sst =
        net::get(ctx.entities.stations, StationId{si}, &net::StationState::gross_los);
    return sst != nullptr && sst->gross;
}

/// Freeze one carried entry at its pre-declaration value (network.gross_los_bound).  The border
/// regression and the joint block are cleared; that is the decoupling, since a
/// regression harvested against a level the screen has declared untrusted would keep
/// injecting that level's relationship to the shared border at full strength.  The
/// value and the variance are kept unchanged.  With q = 0 on the ambiguity block, a
/// prior re-written unchanged after every harvest is a fixed prior with zero
/// process noise.
LocalCarry glFreeze(const LocalCarry& src) {
    LocalCarry h = src;
    h.coupling.clear();
    h.blk.reset();
    h.blk_idx = -1;
    return h;
}

/// One station's code rows on a solve, binned per satellite with the screen's statistic.  The walk
/// of the screen (networkGrossLosScreen) and of the declaring epoch's leave-out
/// (networkGrossLosDeclaringNow), so the two read the same rows the same way.
/// @param R                The station's assembly.
/// @param v                The station's residuals on the solve (y - A_s x_s - A_r x_r).
/// @param gl_scale         The code-row σ scale the assembly folded this epoch (undone in the statistic).
/// @param by_sat           [out] Satellite to its code rows.
/// @param folded_v_abs_max [in/out, may be null] The largest |v| on a folded row (the unbounded-edge alarm).
void glStationCodeRows(const StationAssembly& R, const Eigen::VectorXd& v,
                       const std::map<std::string, double>& gl_scale,
                       std::map<std::string, std::vector<GrossLosSample>>& by_sat,
                       double* folded_v_abs_max) {
    for (Eigen::Index row = 0; row < v.size(); ++row) {
        // Only the code observations are screened: the phase side has its own tiers,
        // the SH tie is a documented 3-sigma artifact, and the pins, prior rows and
        // coupling rows are not observations.
        const RowTag& tag = rowTagAt(R, row);
        if (!isCodeObservationKind(tag.kind) || !tag.sat.valid()) continue;
        const std::string row_sat = tag.sat.str();
        const std::string row_sig = rowObservationCode(tag);

        double gl_scale_here = 1.0;
        if (!gl_scale.empty()) {
            const auto sc = gl_scale.find(row_sat);
            if (sc != gl_scale.end()) gl_scale_here = sc->second;
        }
        const double w = (row < R.w.size()) ? R.w(row) : 1.0;
        // The statistic must not be reduced by the response it drives.  A
        // declared line of sight's code rows were folded this epoch at σ × f,
        // so |v|·√w reads f times smaller than the same residual at nominal
        // weight.  At f = 100 a 144 m residual declared at 125 σ reads 1.3 σ one
        // epoch later, under the 3 σ release bar, and the line of sight then
        // alternates between declare and clear every other epoch.  Undo the fold
        // exactly: `gl_code_sigma_scale` is the map the assembly read for this
        // epoch (this seam republishes it only at its end), so multiplying by it
        // restores the row's nominal σ, and both bars measure the data rather
        // than the response.  (The within-epoch leave-out of
        // network.gross_los_tested_edges edits a copy of the weights in the replay, never R.w,
        // so it needs no undo here.)
        const double r = networkGrossLosUndoDeweight(
            std::abs(v(row)) * std::sqrt(std::max(0.0, w)), gl_scale_here);
        if (!std::isfinite(r)) continue;
        // The alarm of an unbounded decoupling edge: the largest |v| on a
        // row that is actually folded.  A folded row's residual should stay a
        // measure of the fault; a growing one (hundreds of metres) is how an
        // unbounded decoupling edge appears from outside.  Counted whether or not
        // network.gross_los_bound is armed, so the two arms are comparable.
        if (gl_scale_here > 1.0 && folded_v_abs_max != nullptr) {
            const double av_f = std::abs(v(row));
            if (std::isfinite(av_f) && av_f > *folded_v_abs_max)
                *folded_v_abs_max = av_f;
        }
        by_sat[row_sat].push_back(GrossLosSample{ row_sig, r, v(row) });
    }
}

/// One station's residuals on the solve @p x_s, as the screen forms them after the harvest.
/// @param est     The estimator of the solve (reconstructStation).
/// @param R       The station's assembly.
/// @param est_idx The station's reduced-system index (>= 0).
/// @param x_s     The shared solution.
/// @param v       [out] y - A_s x_s - A_r x_r.
/// @return false when the station has no solution to read (no rows, a shape mismatch or a failed
///         reconstruction).
bool glStationResiduals(const NetworkEstimator& est, const StationAssembly& R, int est_idx,
                        const Eigen::VectorXd& x_s, Eigen::VectorXd& v) {
    if (!R.ok || R.A_s.cols() != x_s.size() || R.y.size() == 0) return false;
    Eigen::VectorXd x_r;
    try { x_r = est.reconstructStation(static_cast<std::size_t>(est_idx), x_s); }
    catch (...) { return false; }
    if (x_r.size() != R.A_r.cols()) return false;
    v = R.y - R.A_s * x_s - R.A_r * x_r;
    return true;
}

/// The tested edges' bookkeeping of a declaration (network.gross_los_tested_edges): the hold-off's update,
/// the hand-off's census and the suffix of the declaration event's detail.
/// @param st              [in/out] The line of sight's state (the hold-off fields).
/// @param now_s           This epoch's continuous seconds.
/// @param clr_epochs      gross_los_clear_epochs.
/// @param was_left_out    The within-epoch tier left the line of sight's code out of this epoch's solve.
/// @param tal             [in/out] The screen's run tallies.
/// @param handed_declared [in/out] The left-out lines of sight declared this epoch.
/// @param key             The line of sight (station index, satellite).
/// @return ";holdoff_ep=<n>;redeclare_n=<n>;left_out=<0|1>".
std::string glTestedDeclare(GrossLosState& st, double now_s, int clr_epochs, bool was_left_out,
                            NetworkGrossLosTallies& tal,
                            std::set<std::pair<int, std::string>>& handed_declared,
                            const std::pair<int, std::string>& key) {
    if (networkGrossLosNoteDeclare(st, now_s)) ++tal.te_redeclared;
    const int need = networkGrossLosHoldoffClearEpochs(clr_epochs, st.redeclare_n);
    tal.te_holdoff_max_ep = std::max<long long>(tal.te_holdoff_max_ep, need);
    if (was_left_out) {
        ++tal.te_left_declared;
        handed_declared.insert(key);
    } else {
        ++tal.te_declared_in_solve;
    }
    return fmt::format(";holdoff_ep={};redeclare_n={};left_out={}", need, st.redeclare_n,
                       was_left_out ? 1 : 0);
}

/// The tested edges' bookkeeping of a release on evidence: the hold-off's clock and the suffix of the
/// release event's detail.
/// @param st          [in/out] The line of sight's state.
/// @param now_s       This epoch's continuous seconds.
/// @param tested_need The tested epochs the release needed.
/// @return ";tested=<n>;untested=<n>".
std::string glTestedRelease(GrossLosState& st, double now_s, int tested_need) {
    networkGrossLosNoteRelease(st, now_s);
    return fmt::format(";tested={};untested={}", tested_need, st.untested_ep);
}

/// Guard 2, the whole-station stand-down of the σ bar: more than @p max_sta_frac of the station's lines of
/// sight over the bar, once the maturity horizon has opened.
bool glStationStanddown(bool mature, double max_sta_frac, int n_los, int n_over) {
    return mature && max_sta_frac < 1.0 && n_los > 0 &&
           static_cast<double>(n_over) > max_sta_frac * static_cast<double>(n_los);
}

/// The station's lines of sight over the cold-start bound this epoch.
int glColdOverCount(const std::map<std::string, GrossLosVerdict>& verdicts, double cold_bound) {
    int n = 0;
    for (const auto& [sat, d] : verdicts) {
        (void)sat;
        if (d.n_rows > 0 && d.v_abs_max > cold_bound) ++n;
    }
    return n;
}

/// Whether a station stands declared at the station tier after this epoch's tier step (the tier block of
/// networkGrossLosScreen, read without its writes): a stand-down declares or keeps it, and a standing
/// declaration is released when its clear streak reaches @p clr_epochs.
bool glStationTierDeclaredAfter(bool prev_gross, int prev_clear_streak, bool sta_standdown, int clr_epochs) {
    if (sta_standdown) return true;
    return prev_gross && prev_clear_streak + 1 < std::max(1, clr_epochs);
}

}  // namespace

// ---------------------------------------------------------------------------
// The declaring epoch's leave-out (network.gross_los_tested_edges)
// ---------------------------------------------------------------------------

std::vector<GrossLosLeftOut> networkGrossLosDeclaringNow(const NetworkRun& run, const NetworkEpoch& ep,
                                                         const StationResiduals& residuals) {
    // ---- From the run and the epoch ----
    const NetworkRunContext& ctx = run.ctx;
    const NetworkConfig& nc = run.config.getNetworkConfig();
    const std::vector<NetStation>& stations = run.setup.stations;
    const NetworkNormalEquations& kernel = run.engines.est.normals();
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const double tow = ep.se.time.tow;
    // ---- End of the bindings ----
    std::vector<GrossLosLeftOut> out;
    if (!ctx.knobs.gl_on || !ctx.knobs.gl_tested_edges) return out;

    // The screen's constants and guards, read as networkGrossLosScreen reads them.  The screen
    // counts the maturity horizon in emitted epochs: its Decide half runs before this epoch's
    // emission, as this class does; its Full half runs after it, so there the epoch is counted
    // as emitted (an epoch withheld later makes the two differ by one, and the run end counts it).
    const long long n_emitted = ctx.counters.n_emitted + (ctx.knobs.gl_emit_exclude ? 0 : 1);
    const bool   mature       = n_emitted >= static_cast<long long>(nc.gross_los_warmup_epochs);
    const double max_sta_frac = nc.gross_los_max_station_frac;
    const double cold_bound   = ctx.knobs.gl_cold_bound_m;
    const bool   cold_window  = cold_bound > 0.0 && !mature;
    const bool   gl2_on       = ctx.knobs.gl2_on;
    const bool   gl_sta_tier  = ctx.knobs.gl_station_tier;

    struct StationVerdicts {
        int i{-1};
        std::map<std::string, GrossLosVerdict> verdicts;
        bool sta_standdown{false};
        bool cold_standdown{false};
    };
    std::vector<StationVerdicts> passes;
    std::map<std::string, int> sat_over_stations;
    for (std::size_t i = 0; i < stations.size() && i < asm_res.size(); ++i) {
        const StationAssembly& R = asm_res[i];
        if (!R.ok || R.y.size() == 0) continue;
        const Eigen::VectorXd* v = residuals.read(i, kernel);
        if (v == nullptr) continue;
        std::map<std::string, std::vector<GrossLosSample>> by_sat;
        glStationCodeRows(R, *v, stations[i].gl_code_sigma_scale, by_sat, nullptr);
        if (by_sat.empty()) continue;
        StationVerdicts p;
        p.i = static_cast<int>(i);
        int n_over = 0;
        for (const auto& [sat, rows] : by_sat) {
            const GrossLosVerdict d = networkGrossLosAssess(rows, nc.gross_los_k, nc.gross_los_min_rows,
                                                            nc.gross_los_clear_sigma,
                                                            ctx.knobs.gl_min_rows_available);
            if (d.over) ++n_over;
            p.verdicts.emplace(sat, d);
        }
        const int n_los = static_cast<int>(p.verdicts.size());
        p.sta_standdown = glStationStanddown(mature, max_sta_frac, n_los, n_over);
        p.cold_standdown = cold_window && max_sta_frac < 1.0 && n_los > 0 &&
                           static_cast<double>(glColdOverCount(p.verdicts, cold_bound))
                               > max_sta_frac * static_cast<double>(n_los);
        if (gl2_on)
            for (const auto& [sat, d] : p.verdicts)
                if (d.over) ++sat_over_stations[sat];
        passes.push_back(std::move(p));
    }

    for (const StationVerdicts& p : passes) {
        // The station tier's state after this epoch's tier step (the screen steps it before its
        // line-of-sight walk).
        bool sta_declared_now = false;
        if (gl_sta_tier) {
            const net::GrossLosStationState* sst =
                net::get(ctx.entities.stations, StationId{p.i}, &net::StationState::gross_los);
            const bool prev_gross = sst != nullptr && sst->gross;
            sta_declared_now = mature ? glStationTierDeclaredAfter(prev_gross,
                                                                   sst != nullptr ? sst->clear_streak : 0,
                                                                   p.sta_standdown, nc.gross_los_clear_epochs)
                                      : prev_gross;
        }
        for (const auto& [sat, d] : p.verdicts) {
            const GrossLosState* sp = net::getLos(ctx.entities.los, p.i, sat, &net::LosState::gross_los);
            GrossLosState s = sp != nullptr ? *sp : GrossLosState{};   // a copy: nothing here is written
            const auto so = sat_over_stations.find(sat);
            const bool sat_down = gl2_on && mature && so != sat_over_stations.end()
                                  && so->second >= nc.gross_los_sat_min_stations;
            if (sat_down && s.gross) {   // the satellite stand-down's release, as the screen applies it
                s.gross = false;
                s.over_streak = 0;
                s.clear_streak = 0;
                s.cold = false;
            }
            if (s.gross) continue;   // declared already: its rows are folded at the deweight
            if (cold_bound > 0.0 &&
                networkGrossLosColdStep(s, d, cold_bound, cold_window, !p.cold_standdown, tow)
                    == GrossLosColdEdge::Declare) {
                out.push_back(GrossLosLeftOut{ p.i, sat, true, d });
                continue;
            }
            const bool allow = mature && !p.sta_standdown && !sat_down && !sta_declared_now;
            if (networkGrossLosStep(s, d, nc.gross_los_epochs, nc.gross_los_clear_epochs, tow, allow)
                    == GrossLosEdge::Declare)
                out.push_back(GrossLosLeftOut{ p.i, sat, false, d });
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// The seam
// ---------------------------------------------------------------------------

void networkGrossLosScreen(NetworkRun& run, const NetworkEpoch& ep, GrossLosPhase phase, EpochEvents& events) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    std::vector<NetStation>& stations = run.setup.stations;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    double now_s = ep.clock.pl_now_s;
    const std::vector<std::pair<int, std::string>>& we_code_los = ep.events.solve.we_code_los;
    const std::vector<GrossLosLeftOut>& we_gross_los = ep.events.solve.we_gross_los;
    const std::set<std::pair<int, std::string>>& pfc_prev_left = ctx.carry.postfit_code.prev_left;
    long long& pfc_quiet_onsets = ctx.carry.postfit_code.counters.quiet_onsets;   // written
    EpochEvents::Gross& gross_ev = events.gross;   // written
    // ---- End of the bindings ----
    if (phase == GrossLosPhase::Decide && !ctx.knobs.gl_emit_exclude) return;   // the driver's gate
    if (!ctx.knobs.gl_on) return;
    // The Act half applies the response deferred by this epoch's Decide pass
    // (network.gross_los_emit_exclude).  It is routed through this entry point so the driver has one call shape at
    // both sites.
    if (phase == GrossLosPhase::Act) {
        networkGrossLosAct(ctx, log, stations, asm_res, events);
        return;
    }

    const NetworkConfig& nc = config_.getNetworkConfig();
    const double k            = nc.gross_los_k;
    const int    min_rows     = nc.gross_los_min_rows;
    const int    dec_epochs   = nc.gross_los_epochs;
    const double clear_sigma  = nc.gross_los_clear_sigma;
    const int    clr_epochs   = nc.gross_los_clear_epochs;
    const double max_gap_s    = nc.gross_los_max_gap_s;
    const int    holdoff      = nc.gross_los_event_holdoff_ep;
    const int    warmup_ep    = nc.gross_los_warmup_epochs;
    const double max_sta_frac = nc.gross_los_max_station_frac;
    // --- Whole-satellite stand-down (network.gross_los_sat_standdown; docs/record/SPEC_event_harness.md §24.19).
    const bool   gl2_on       = ctx.knobs.gl2_on;
    const int    gl2_min_sta  = nc.gross_los_sat_min_stations;
    const bool   gl2_wire     = nc.gross_los_sat_wire_withhold;

    // --- Guard 1: the maturity horizon, counted in emitted epochs.  A tier that
    // fires during ignition measures ignition (invariant #4).  Without the horizon, a
    // 20-epoch cold-start smoke run declared 520 lines of sight; the deweight removed
    // the code information the cold solve needs for the receiver clocks, and the SH
    // health gate withheld 9 of 20 epochs.  During warm-up the screen still screens and counts, but it
    // makes no declaration on the σ bar and evaluates no station or satellite stand-down; only the
    // cold-start bound below declares there.  The RAIM isolated-arc refloat has a guard of the same kind
    // (networkWarmupRampLifted, under network.raim_refloat_maturity_gate, default off).
    const bool mature = ctx.counters.n_emitted >= static_cast<long long>(warmup_ep);

    // --- Sub-rules with keys of their own.  Each is already ANDed with gl_on at the knob resolve, so an
    // unarmed run takes the unchanged constants and path.
    const bool   mrr_avail    = ctx.knobs.gl_min_rows_available;
    const bool   gl_bound     = ctx.knobs.gl_bound;
    const bool   gl_emit_excl = ctx.knobs.gl_emit_exclude;
    const bool   gl_sta_tier  = ctx.knobs.gl_station_tier;
    // --- The cold-start bound; 0 = off, already resolved against
    // the screen and the hold at the knob resolve.  It acts inside the maturity horizon,
    // where the σ-bar declarations are held.
    const double cold_bound   = ctx.knobs.gl_cold_bound_m;
    const bool   cold_window  = cold_bound > 0.0 && !mature;
    // --- The tested edges (network.gross_los_tested_edges).  The lines of sight the within-epoch tier
    // left out of this epoch's solve are declared on the verdict of the solve that held their rows
    // (on this solve their residual carries the whole fault, as no row pulls it in).
    const bool   tested_edges = ctx.knobs.gl_tested_edges;
    std::map<std::pair<int, std::string>, const GrossLosLeftOut*> handed;
    if (tested_edges)
        for (const GrossLosLeftOut& g : we_gross_los) handed[{g.station, g.sat}] = &g;
    std::set<std::pair<int, std::string>> handed_declared;

    auto& tal    = ctx.counters.gross_los;
    net::LosTable& los_rows = ctx.entities.los;   // the gross-LOS dispositions
    net::NetworkEntities& entities = ctx.entities;   // written: los sats stations
    ++tal.epochs;
    ++ctx.counters.gl_seq;
    const long long seq = ctx.counters.gl_seq;
    // This epoch's deferred work goes into its gross events (gross_ev), so the lists hold only this
    // epoch's edges and emission sets.  The edge lists are filled with network.gross_los_emit_exclude off too.

    auto emitEvent = [&](const char* event, const std::string& sat,
                         const std::string& station, std::optional<double> statistic,
                         std::optional<double> threshold, const char* action,
                         const std::string& detail) {
        if (holdoff > 0) {   // the line of sight's holdoff clock (the station by NAME, O3)
            // A satellite-level event has no station (an empty name): its clock sits on the
            // row of the unset station, index -1, as the old key ("station" empty) held it.
            const std::optional<StationId> hs =
                station.empty() ? std::optional<StationId>(StationId{})
                                : net::stationOfName(ctx.entities, station);
            const long long* lp = hs ? net::getLos(los_rows, hs->index, sat,
                                                   &net::LosState::gl_event_last)
                                     : nullptr;
            if (lp != nullptr && (seq - *lp) < holdoff) return;
            if (hs) net::putLos(entities, hs->index, sat, &net::LosState::gl_event_last) = seq;
        }
        traces.emitEvent(se.time, "GROSSLOS", event, sat, station, statistic,
                         threshold, action, detail);
    };

    // --- The code rows ----------------------------------------------------------
    // A row is a code row when its contribution tag says so (isCodeObservationKind,
    // network/assembly/RowClassify.hpp): the latched code signal's rows and the second code
    // channel's companion rows, with the satellite and the signal the tag names.  The
    // network_pf_rows.csv writer (network/diag/FrameDiag.cpp) reads the same tags, so the acting
    // screen and the measuring trace agree about which rows are code.  Before the tags
    // the screen inferred it from the shared columns a row touched (a code-bias or clock
    // column, and no phase-bias column or ambiguity touch above 0.5).

    // (station index, satellite) seen with at least one code row this epoch; the
    // absence half of the streak rule works on the complement of this set.
    std::set<std::pair<int, std::string>> seen;
    int n_declared_ep = 0, n_cleared_ep = 0;
    int n_cold_edges_ep = 0;   // cold-start bound: declarations, re-erases, releases, expiries

    // The satellite stand-down needs a network-wide tally before any line of
    // sight is acted on: "the same satellite over the bar at >= N stations in one
    // epoch" is not knowable inside a per-station walk, and a decision taken partway
    // through the walk would depend on the station order.  The pass is therefore
    // split: assess every station, tally per satellite, then act.  The store holds
    // about 61 x 10 verdicts.
    struct StationPass {
        std::size_t i{0};
        std::map<std::string, GrossLosVerdict> verdicts;
        bool sta_standdown{false};
        bool cold_standdown{false};   ///< The cold station guard holds cold declarations here.
    };
    std::vector<StationPass> passes;
    passes.reserve(stations.size());
    std::map<std::string, int> sat_over_stations;   // satellite -> stations over the bar

    for (std::size_t i = 0; i < stations.size() && i < asm_res.size(); ++i) {
        if (i >= est_index_of.size() || est_index_of[i] < 0) continue;
        // The station's code rows on this solve, with the screen's statistic.  The scale map
        // is the one the assembly read for this epoch: this seam republishes it only at its
        // own end, so the map here is the one that was folded, and the statistic undoes the
        // fold with it (glStationCodeRows).
        std::map<std::string, std::vector<GrossLosSample>> by_sat;
        Eigen::VectorXd v;
        if (!glStationResiduals(est, asm_res[i], est_index_of[i], x_s, v)) continue;
        glStationCodeRows(asm_res[i], v, stations[i].gl_code_sigma_scale, by_sat, &tal.folded_v_abs_max_m);
        if (by_sat.empty()) continue;
        ++tal.stations_screened;

        // Assess every line of sight of the station before acting on any of them:
        // guard 2 needs the station's whole over-bar fraction, and a decision taken
        // partway through the alphabetical walk would depend on the satellite order.
        std::map<std::string, GrossLosVerdict> verdicts;
        int n_los_here = 0, n_over_here = 0;
        for (const auto& [sat, rows] : by_sat) {
            ++tal.los_screened;
            tal.rows_screened += static_cast<long long>(rows.size());
            GrossLosVerdict d =
                networkGrossLosAssess(rows, k, min_rows, clear_sigma, mrr_avail);
            if (tested_edges) {
                const auto h = handed.find({static_cast<int>(i), sat});
                if (h != handed.end()) d = h->second->verdict;
            }
            if (d.r_max > tal.r_max) tal.r_max = d.r_max;
            if (d.v_abs_max > tal.v_abs_max_m) tal.v_abs_max_m = d.v_abs_max;
            if (d.over) { ++tal.los_over; ++n_over_here; }
            // What the min-rows rule decides on, counted under both rules (the verdict fills
            // it either way): LOS-epochs whose evidence clears the available bar while
            // the line of sight has fewer code rows than the configured constant.  Under
            // the fixed rule, this is what the screen cannot reach.
            if (d.short_over) ++tal.los_over_short;
            ++n_los_here;
            verdicts.emplace(sat, d);
        }
        // --- Guard 2: the whole-station stand-down ---------------------------
        // A gross line of sight is isolated by definition.  When most of a station's
        // lines of sight are over the bar, the fault is the station's (for example a
        // diverged ZWD state, with every satellite of the station tens of metres off),
        // and deweighting every code row of that station removes the information that
        // determines its clock and its troposphere.  This screen cannot repair a
        // station, so it stands down and reports that in its own event.  On a field
        // run with such a collapse, the per-station over-bar fraction had p90 = 0.00 in
        // the quiet hours and 0.11-0.12 in the two worst hours, with a maximum of
        // 0.88-1.00, so the 0.5 default cap fires on the collapse and not on an
        // isolated line of sight.  Clears are not blocked (see the step's contract): a
        // guard that froze the release edge would leave the response with no exit.
        // Evaluated only once the maturity horizon has opened: before that nothing can be declared on
        // the σ bar (the cold-start bound has a station guard of its own below), so this stand-down has
        // nothing to guard, and emitting it through a cold start would fill the event stream with
        // the ignition transient rather than station faults.
        const bool sta_standdown = glStationStanddown(mature, max_sta_frac, n_los_here, n_over_here);
        if (sta_standdown) {
            ++tal.standdowns;
            ++tal.standdown_by_station[stations[i].name];
            emitEvent("gross_los_station_standdown", "", stations[i].name,
                      static_cast<double>(n_over_here) / static_cast<double>(n_los_here),
                      max_sta_frac, "standdown",
                      fmt::format("n_over={};n_los={};reason=whole_station_not_one_los",
                                  n_over_here, n_los_here));
        }
        // --- The station tier (network.gross_los_station_tier) ---------------------
        // The guard above holds only this epoch's declarations; at the next epoch, the
        // same lines of sight can declare one by one on the same evidence, turning one
        // station fault into N line-of-sight faults.  With the tier armed, the guard's
        // condition becomes a station-level verdict with its own two edges.  At the
        // declaration, every one of the station's code rows folds at the deweight and
        // its states receive the per-LOS response (erase, or hold under
        // network.gross_los_bound).  The station is released when its over-bar
        // fraction sits at or under the cap for gross_los_clear_epochs consecutive
        // screened epochs.  The release bar is the cap and not gross_los_clear_sigma:
        // the station-level statistic is the fraction, so its hysteresis is the streak.
        if (gl_sta_tier && mature) {
            auto& sst = net::put(entities.stations, StationId{static_cast<int>(i)},
                                 &net::StationState::gross_los);
            sst.sats.clear();
            for (const auto& [sat, d] : verdicts) { (void)d; sst.sats.insert(sat); }
            if (!sst.gross && sta_standdown) {
                sst.gross        = true;
                sst.clear_streak = 0;
                sst.declared_tow = se.time.tow;
                ++sst.n_declared;
                ++tal.sta_declared;
                ++tal.sta_declared_by_station[stations[i].name];
                gross_ev.gl_act_station.push_back({ static_cast<int>(i), true });
                emitEvent("gross_los_station_declare", "", stations[i].name,
                          static_cast<double>(n_over_here) / static_cast<double>(n_los_here),
                          max_sta_frac, "station_declare",
                          fmt::format("n_over={};n_los={};n_sats={};deweight_sigma_x={:g};"
                                      "episode={};reason=whole_station_not_one_los",
                                      n_over_here, n_los_here, sst.sats.size(),
                                      ctx.knobs.gl_deweight, sst.n_declared));
            } else if (sst.gross) {
                ++tal.sta_los_epochs;
                if (sta_standdown) sst.clear_streak = 0;
                else               ++sst.clear_streak;
                if (sst.clear_streak >= std::max(1, clr_epochs)) {
                    sst.gross        = false;
                    sst.clear_streak = 0;
                    ++tal.sta_released;
                    gross_ev.gl_act_station.push_back({ static_cast<int>(i), false });
                    emitEvent("gross_los_station_release", "", stations[i].name,
                              static_cast<double>(n_over_here)
                                  / static_cast<double>(n_los_here),
                              max_sta_frac, "station_release",
                              fmt::format("n_over={};n_los={};declared_tow={:.1f};episode={}",
                                          n_over_here, n_los_here, sst.declared_tow,
                                          sst.n_declared));
                }
            }
        }

        // --- The cold station guard ---------------------------
        // The whole-station rule above, read on the cold-start bound: when most of a
        // station's lines of sight are over the bound in one epoch, the fault is the
        // station's, and folding all of its code rows would remove what determines its
        // clock.  Evaluated inside the horizon only, where the cold path declares.
        bool cold_standdown = false;
        if (cold_window && max_sta_frac < 1.0 && n_los_here > 0) {
            const int n_cold_over_here = glColdOverCount(verdicts, cold_bound);
            cold_standdown = static_cast<double>(n_cold_over_here)
                           > max_sta_frac * static_cast<double>(n_los_here);
            if (cold_standdown) {
                ++tal.cold_standdowns;
                emitEvent("gross_los_cold_standdown", "", stations[i].name,
                          static_cast<double>(n_cold_over_here)
                              / static_cast<double>(n_los_here),
                          max_sta_frac, "standdown",
                          fmt::format("n_over_bound={};n_los={};bound_m={:g};"
                                      "reason=whole_station_not_one_los",
                                      n_cold_over_here, n_los_here, cold_bound));
            }
        }

        if (gl2_on)
            for (const auto& [sat, d] : verdicts)
                if (d.over) ++sat_over_stations[sat];
        passes.push_back(StationPass{ i, std::move(verdicts), sta_standdown, cold_standdown });
    }

    // --- The whole-satellite stand-down (network.gross_los_sat_standdown, §24.19) --------------------------
    // A satellite over the bar at several stations in the same epoch is not several
    // gross lines of sight; it is a satellite fault (its clock, its orbit or its code
    // bias).  In the case behind §24.19 (measured on the §24.18 arm), the per-LOS
    // screen declared ten lines of sight of one satellite at ten stations on four
    // continents in one epoch; deweighting all of them removed the satellite from the
    // code solution network-wide, and the held-out consumer error reached 56 m and
    // decayed over an
    // hour.
    //
    // This is the whole-station rule applied along the other axis, and it is the
    // population post-fit RAIM's cross-station consensus exists to route
    // (`network.raim_min_stations`, default 3: "a satellite so flagged at >= 3
    // stations is refloated network-wide").  The stand-down therefore adds no response of its own to
    // the solve (it takes the satellite's per-LOS ones back, in the Act loop below); it hands the
    // satellite to two queues of the emission, the first the one RAIM's consensus uses, the second its own:
    //   * the per-satellite retro disc bump, by setting the satellite's mark bit
    //     (net::Disc::UraRetro), the queue networkSolPrep drains into
    //     `emitter.markSatDiscontinuity`, with that seam's mark-==-land semantics
    //     (a satellite absent from an emission stays pending) and its RETRO event.
    //     networkSolPrep drains the queue only when one of its own arming terms is on
    //     (network.ura_retro_bump, reference-path slip marks, the datum-station slip
    //     re-reference, the held-basis arm, or network.gross_los_emit_exclude).
    //     The stand-down adds no term there, so with none of them armed the queued satellites
    //     stay pending and no mark lands;
    //   * the per-satellite wire withhold, by setting the satellite's
    //     wire_prune_pending flag: networkSolPrep prunes the flagged satellites out of
    //     `sol.sats` the way the RT0-5 runaway quarantine and the RTA-10
    //     per-constellation carve-out prune theirs.  Never an epoch withhold: the
    //     epoch still emits every other satellite (adapt-and-emit).
    // In the Full phase both land one epoch late, the lag every post-fit tier here
    // has (the emit seams run before SB_RAIM), which is why the consensus path is
    // edge-triggered and pending-aware.  In the Decide phase
    // (network.gross_los_emit_exclude) this pass runs before NetworkSolPrep, so both
    // land at the epoch that stood the satellite down.
    std::set<std::string> sat_down_now;
    if (gl2_on && mature)
        for (const auto& [sat, n] : sat_over_stations)
            if (n >= gl2_min_sta) sat_down_now.insert(sat);

    if (gl2_on) {
        // The decoupling edge: a satellite that was not stood down and now is.
        for (const auto& sat : sat_down_now) {
            if (!net::markSat(entities, sat, &net::SatelliteState::gl2_down)) continue;
            net::putSat(entities, sat, &net::SatelliteState::gl2_since) = se.time.tow;
            ++tal.sat_standdowns;
            ++tal.sat_standdown_by_sat[sat];
            emitEvent("gross_los_sat_standdown", sat, "",
                      static_cast<double>(sat_over_stations[sat]),
                      static_cast<double>(gl2_min_sta), "standdown",
                      fmt::format("n_sta_over={};min_sta={};reason=whole_satellite_not_one_los;"
                                  "routed={}",
                                  sat_over_stations[sat], gl2_min_sta,
                                  gl2_wire ? "retro_disc+wire_withhold" : "retro_disc"));
        }
        // The re-coupling edge: a satellite that was stood down and is not any more.
        for (const std::string& sat : net::satSet(ctx.entities.sats, &net::SatelliteState::gl2_down)) {
            if (sat_down_now.count(sat)) continue;
            const double* since = net::getSat(ctx.entities.sats, sat, &net::SatelliteState::gl2_since);
            ++tal.sat_released;
            emitEvent("gross_los_sat_release", sat, "",
                      static_cast<double>(sat_over_stations.count(sat)
                                              ? sat_over_stations[sat] : 0),
                      static_cast<double>(gl2_min_sta), "release",
                      fmt::format("n_sta_over={};standdown_tow={:.1f}",
                                  sat_over_stations.count(sat) ? sat_over_stations[sat] : 0,
                                  since != nullptr ? *since : 0.0));
            net::dropSat(entities.sats, sat, &net::SatelliteState::gl2_since);
            net::unmarkSat(entities.sats, sat, &net::SatelliteState::gl2_down);
        }
        // Route the currently stood-down set to the producer's consensus-fault
        // response.  The wire set is rebuilt every epoch, so a released satellite stops
        // being withheld in the same pass a newly faulted one starts.
        net::assignSatFlags(entities, &net::SatelliteState::wire_prune_pending, {});
        const std::size_t n_down = net::present(ctx.entities.sats, &net::SatelliteState::gl2_down);
        if (n_down > 0) {
            ++tal.sat_epochs;
            tal.sat_epoch_max = std::max<long long>(tal.sat_epoch_max, static_cast<long long>(n_down));
            for (const auto& sat : net::satSet(ctx.entities.sats, &net::SatelliteState::gl2_down)) {
                net::markSat(entities, sat, net::Disc::UraRetro);   // the consensus path's disc bump
                if (gl2_wire) net::markSat(entities, sat, &net::SatelliteState::wire_prune_pending);
            }
        }
    }

    // --- Act ------------------------------------------------------------------
    for (auto& pass : passes) {
        const std::size_t i = pass.i;
        const bool sta_standdown = pass.sta_standdown;
        for (const auto& [sat, d] : pass.verdicts) {
            const auto key = std::make_pair(static_cast<int>(i), sat);
            seen.insert(key);
            GrossLosState& st = net::putLos(entities, key.first, key.second,
                                            &net::LosState::gross_los);
            st.last_seen_s = now_s;
            // A stood-down satellite takes its lines of sight with it.  An
            // already-declared one is released here: the deweight lifts, because the
            // fault is not this line of sight's, and keeping it decoupled would keep
            // removing code the solution needs (standing invariant #7's re-coupling
            // edge, at the satellite's scale).  The release is counted
            // (sat_los_released) but does not emit the per-LOS clear event, which
            // states that the line of sight's data recovered; here they did not.
            const bool sat_down = gl2_on && net::hasSat(ctx.entities.sats, sat, &net::SatelliteState::gl2_down);
            if (sat_down && st.gross) {
                st.gross = false;
                st.over_streak = 0;
                st.clear_streak = 0;
                ++tal.sat_los_released;
                // The hold is part of the response, so it lifts with the response
                // (network.gross_los_bound): a released line of sight must not stay frozen.
                gross_ev.gl_act_release.push_back({ static_cast<int>(i), sat });
                // A cold declaration reconnects on a fresh ambiguity at every
                // exit, this one included: its carry was harvested while the fault was in
                // its rows.
                if (st.cold) {
                    st.cold = false;
                    ++tal.cold_released;
                    ++n_cold_edges_ep;
                    gross_ev.gl_act_cold_refloat.push_back({ static_cast<int>(i), sat });
                    emitEvent("gross_los_cold_release", sat, stations[i].name, d.v_abs_max,
                              cold_bound, "release",
                              fmt::format("n_rows={};declared_tow={:.1f};episode={};"
                                          "reason=sat_standdown;reseed=erase",
                                          d.n_rows, st.declared_tow, st.n_declared));
                }
            }
            // --- The cold-start bound --------------------------
            // Inside the horizon, a line of sight far beyond any plausible residual is
            // declared at once with the screen's own response (the deferred erase below
            // and the code fold the publish half applies).  A standing cold declaration
            // whose bound is exceeded again has its carried ambiguity erased again, so a
            // re-stashed ambiguity cannot make the faulty line of sight redundant through
            // its phase rows.  Off (bound 0) the step returns None and nothing here runs.
            if (cold_bound > 0.0) {
                if (cold_window) {
                    ++tal.cold_los_screened;
                    const bool over_b = d.n_rows > 0 && d.v_abs_max > cold_bound;
                    if (over_b) {
                        ++tal.cold_los_over;
                        tal.cold_v_over_max_m = std::max(tal.cold_v_over_max_m, d.v_abs_max);
                    } else if (!st.gross) {
                        tal.cold_v_under_max_m = std::max(tal.cold_v_under_max_m, d.v_abs_max);
                    }
                }
                const GrossLosColdEdge cedge = networkGrossLosColdStep(
                    st, d, cold_bound, cold_window, !pass.cold_standdown, se.time.tow);
                if (cedge == GrossLosColdEdge::Held) {
                    ++tal.cold_held_station;
                } else if (cedge == GrossLosColdEdge::Declare) {
                    ++tal.cold_declared;
                    ++tal.cold_declared_by_los[stations[i].name + ":" + sat];
                    ++n_cold_edges_ep;
                    // The screen's own erase, deferred to the act half (it must run after
                    // the carry harvest) through the cold list, whose pass also sweeps a
                    // carried ambiguity of a signal absent this epoch; the publish below
                    // folds the code rows.
                    gross_ev.gl_act_cold_refloat.push_back({ static_cast<int>(i), sat });
                    std::string detail =
                        fmt::format("n_rows={};r_max={:.1f};emitted_epochs={};"
                                    "horizon={};episode={};deweight_sigma_x={:g};"
                                    "response=erase",
                                    d.n_rows, d.r_max, ctx.counters.n_emitted,
                                    warmup_ep, st.n_declared, ctx.knobs.gl_deweight);
                    if (tested_edges)
                        detail += glTestedDeclare(st, now_s, clr_epochs, handed.count(key) != 0,
                                                  tal, handed_declared, key);
                    emitEvent("gross_los_cold_declare", sat, stations[i].name, d.v_abs_max,
                              cold_bound, "declare", detail);
                    continue;   // the σ-bar step has nothing to add on the declaring epoch
                } else if (cedge == GrossLosColdEdge::Refloat) {
                    ++tal.cold_refloats;
                    if (!cold_window) ++tal.cold_refloats_after_hold;
                    ++n_cold_edges_ep;
                    gross_ev.gl_act_cold_refloat.push_back({ static_cast<int>(i), sat });
                    emitEvent("gross_los_cold_refloat", sat, stations[i].name, d.v_abs_max,
                              cold_bound, "refloat",
                              fmt::format("n_rows={};declared_tow={:.1f};episode={};"
                                          "in_hold={}",
                                          d.n_rows, st.declared_tow, st.n_declared,
                                          cold_window ? 1 : 0));
                }
            }
            // Origin of the per-episode latency.  Stamped when an over-bar
            // streak opens and cleared when it ends, so a declaration can state how
            // long the evidence stood, not only when the response acted.
            if (d.over) {
                if (st.over_streak == 0 && !st.gross) {
                    st.first_over_tow    = se.time.tow;
                    st.first_over_age_ep = 0;
                } else {
                    ++st.first_over_age_ep;
                }
            } else if (!st.gross) {
                st.first_over_tow    = 0.0;
                st.first_over_age_ep = 0;
            }
            // A station-level declaration replaces the per-LOS ones, so it
            // forbids new per-LOS declarations at that station for as long as it
            // stands, as the guard does for one epoch.  Releases stay allowed (the
            // step's own contract).
            const bool sta_declared_now =
                gl_sta_tier && stationDeclaredGross(ctx, static_cast<int>(i));
            const bool allow =
                mature && !sta_standdown && !sat_down && !sta_declared_now;
            // Under network.gross_los_tested_edges a release needs the hold-off's tested epochs, and
            // a clear reading that is not a test neither counts nor resets.
            const int clr_need =
                tested_edges ? networkGrossLosHoldoffClearEpochs(clr_epochs, st.redeclare_n) : clr_epochs;
            if (tested_edges && st.gross && d.under_clear && !d.testable) ++tal.te_untested_epochs;
            const GrossLosEdge edge =
                networkGrossLosStep(st, d, dec_epochs, clr_need, se.time.tow, allow, tested_edges);
            if (edge == GrossLosEdge::Suppressed) {
                if (!mature)        ++tal.suppressed_warmup;
                else if (sat_down)  ++tal.sat_los_suppressed;
                else                ++tal.suppressed_station;
                continue;
            }

            if (edge == GrossLosEdge::Declare) {
                ++tal.declared;
                ++n_declared_ep;
                ++tal.declared_by_station[stations[i].name];
                ++tal.declared_by_sat[sat];
                // --- The response (decoupling edge) --------------------------
                // Deferred here and applied by @ref networkGrossLosAct.  The
                // Full phase calls it at the end of this same pass (byte-identical to
                // the unsplit screen); the split phases call it after the carry
                // harvest.  Either way it runs after the harvest, because a
                // carried level (net::ArcState::amb) erased or frozen before the harvest would be
                // re-stashed.
                gross_ev.gl_act_declare.push_back({ static_cast<int>(i), sat });
                // Per-episode latency, in over-bar screened epochs, from the
                // first epoch over the bar to the declaration.
                const long long lat = static_cast<long long>(st.first_over_age_ep);
                tal.declare_latency_sum_ep += lat;
                if (lat > tal.declare_latency_max_ep) tal.declare_latency_max_ep = lat;
                std::string detail =
                    fmt::format("n_over={};n_rows={};min_rows_eff={};"
                                "v_abs_max_m={:.3f};sigs={};episode={};"
                                "deweight_sigma_x={:g};response={};latency_ep={};"
                                "first_over_tow={:.1f};wire_latency_ep={}",
                                d.n_over, d.n_rows, d.min_rows_eff, d.v_abs_max,
                                d.signals.empty() ? "-" : d.signals,
                                st.n_declared, ctx.knobs.gl_deweight,
                                gl_bound ? "hold" : "erase", lat,
                                st.first_over_tow, gl_emit_excl ? 0 : 1);
                if (tested_edges)
                    detail += glTestedDeclare(st, now_s, clr_epochs, handed.count(key) != 0,
                                              tal, handed_declared, key);
                emitEvent("gross_los_declare", sat, stations[i].name, d.r_max, k, "declare", detail);
                st.first_over_age_ep = 0;
            } else if (edge == GrossLosEdge::Clear && st.cold) {
                // The re-coupling edge of a cold declaration: the
                // screen's release test passed, and the carried ambiguity is erased once
                // more, because it was harvested while the fault was in the line of
                // sight's rows; the line of sight reconnects on a fresh ambiguity.
                st.cold = false;
                ++tal.cold_released;
                ++n_cold_edges_ep;
                gross_ev.gl_act_release.push_back({ static_cast<int>(i), sat });
                gross_ev.gl_act_cold_refloat.push_back({ static_cast<int>(i), sat });
                std::string detail =
                    fmt::format("n_rows={};v_abs_max_m={:.3f};declared_tow={:.1f};"
                                "episode={};reseed=erase",
                                d.n_rows, d.v_abs_max, st.declared_tow, st.n_declared);
                if (tested_edges) detail += glTestedRelease(st, now_s, clr_need);
                emitEvent("gross_los_cold_release", sat, stations[i].name, d.r_max, clear_sigma,
                          "release", detail);
            } else if (edge == GrossLosEdge::Clear) {
                ++tal.cleared;
                ++n_cleared_ep;
                gross_ev.gl_act_release.push_back({ static_cast<int>(i), sat });
                std::string detail =
                    fmt::format("n_rows={};v_abs_max_m={:.3f};declared_tow={:.1f};"
                                "episode={}",
                                d.n_rows, d.v_abs_max, st.declared_tow, st.n_declared);
                if (tested_edges) detail += glTestedRelease(st, now_s, clr_need);
                emitEvent("gross_los_clear", sat, stations[i].name, d.r_max, clear_sigma,
                          "clear", detail);
            }
        }
    }

    // A line of sight the within-epoch tier left out that the screen did not then declare (a guard
    // read the re-solve differently): left out for one epoch, and counted.
    if (tested_edges)
        tal.te_left_not_declared += static_cast<long long>(handed.size() - handed_declared.size());

    // --- Absence: the streak reset and the absent-satellite edge ----------------
    // Standing invariant #1: a declared line of sight that stops being observed does
    // not keep its response indefinitely.  The next sighting is a new arc with a new
    // ambiguity, and the old evidence does not apply to it.  Past
    // gross_los_max_gap_s, every unseen entry is erased; a declared one first
    // expires with its own event.
    net::eraseIf(los_rows, &net::LosState::gross_los, [&](const LosId& id, GrossLosState& gs) {
        const std::pair<int, std::string> key = net::losPair(id);
        const bool here = seen.count(key) != 0;
        if (here) return false;
        gs.over_streak  = 0;   // absence is not evidence either way
        // Under network.gross_los_tested_edges an absent epoch is an untested one: it neither counts
        // toward a release nor resets it.
        if (tested_edges && gs.gross) {
            ++gs.untested_ep;
            ++tal.te_untested_epochs;
        } else {
            gs.clear_streak = 0;
        }
        const double gap = now_s - gs.last_seen_s;
        if (gap <= max_gap_s) return false;
        if (gs.gross && gs.cold) {
            // The cold path's absent-satellite exit, with the same
            // re-seed as its release: whatever carry the line of sight still holds was
            // harvested while the fault was in its rows.
            ++tal.cold_expired;
            ++n_cold_edges_ep;
            const std::size_t si = static_cast<std::size_t>(key.first);
            emitEvent("gross_los_cold_expire", key.second,
                      si < stations.size() ? stations[si].name : std::string(),
                      gap, max_gap_s, "expire",
                      fmt::format("unseen_s={:.1f};declared_tow={:.1f};episode={};reseed=erase",
                                  gap, gs.declared_tow, gs.n_declared));
            gross_ev.gl_act_release.push_back(key);
            gross_ev.gl_act_cold_refloat.push_back(key);
        } else if (gs.gross) {
            ++tal.expired;
            const std::size_t si = static_cast<std::size_t>(key.first);
            emitEvent("gross_los_expire", key.second,
                      si < stations.size() ? stations[si].name : std::string(),
                      gap, max_gap_s, "expire",
                      fmt::format("unseen_s={:.1f};declared_tow={:.1f};episode={}",
                                  gap, gs.declared_tow, gs.n_declared));
            // The expiry is the other exit from a declaration, so it drops the hold too
            // (network.gross_los_bound); otherwise a frozen prior would stay on a line of sight the
            // screen has stopped tracking (standing invariant #1's absent-satellite edge).
            gross_ev.gl_act_release.push_back(key);
        }
        return true;
    });

    long long now_gross = 0;
    net::forEach(los_rows, &net::LosState::gross_los,
                 [&](const LosId&, const GrossLosState& gs) { if (gs.gross) ++now_gross; });
    tal.currently_gross = now_gross;
    if (now_gross > tal.max_concurrent) tal.max_concurrent = now_gross;

    // --- The emission's contributor set (network.gross_los_emit_exclude) ----------------
    // In the Full phase the screen runs after the emit seams, so a declaration first
    // affects the wire one epoch later, and the rows that triggered it have already
    // been emitted.  With the seam split, this pass runs before the emission, and a
    // declared line of sight (or every line of sight of a declared station) leaves
    // its satellite's contributor set at every screened epoch the declaration
    // stands, starting with the epoch it declares.
    //
    // Scope limit: the emitted clock and code bias are joint-solve shared states
    // (NetworkEstimator::toSolutionEpoch copies x_s(c) straight into clock_c0_m /
    // code_bias_m), so there is no per-contributor decomposition to subtract and no
    // aggregate to re-average.  Changing the emitted value without the line of sight
    // would take a second network solve of the epoch, which this knob does not do.
    // Instead, a satellite whose remaining contributors fall below
    // network.gross_los_sat_min_stations has its records withheld; otherwise its
    // records are emitted with the producer's existing per-satellite discontinuity
    // mark, so the consumer is told the contributor set changed instead of seeing an
    // unsignalled step.
    if (gl_emit_excl) {
        // Under network.gross_los_emit_edges the mark lands at the edges of a declaration only:
        // an onset (a line of sight leaves the contributor set) and a re-seed of the
        // carried ambiguity (the cold bound's edges).  Off, every excluded epoch is marked.
        const bool edges = ctx.knobs.gl_emit_edges;
        std::map<std::string, int> contrib, excluded, onset;
        std::set<std::string> reseed, released;
        if (edges) {
            for (const auto& [si, sat] : gross_ev.gl_act_cold_refloat) { (void)si; reseed.insert(sat); }
            for (const auto& [si, sat] : gross_ev.gl_act_release)      { (void)si; released.insert(sat); }
        }
        for (const auto& pass : passes) {
            const int si = static_cast<int>(pass.i);
            const bool sta_down_here =
                gl_sta_tier && stationDeclaredGross(ctx, si);
            for (const auto& [sat, d] : pass.verdicts) {
                (void)d;
                ++contrib[sat];
                const GrossLosState* sit = net::getLos(los_rows, si, sat, &net::LosState::gross_los);
                const bool out = sta_down_here || (sit != nullptr && sit->gross);
                if (out)
                    ++excluded[sat];
                if (edges && networkGrossLosEmitOnset(
                                 net::putLos(entities, si, sat, &net::LosState::gross_los), out)) {
                    // A line of sight whose code rows the within-epoch code test left out at this epoch or the one
                    // before (network.raim_postfit_code) left the contributor set's code without a product step:
                    // its declaration owes no mark, and is counted.
                    const std::pair<int, std::string> los{si, sat};
                    const bool code_out = std::find(we_code_los.begin(), we_code_los.end(), los) != we_code_los.end()
                                          || pfc_prev_left.count(los) != 0;
                    if (code_out) ++pfc_quiet_onsets;
                    else ++onset[sat];
                }
            }
        }
        std::set<std::string> marked_now;
        for (const auto& [sat, n_ex] : excluded) {
            if (n_ex <= 0) continue;
            ++tal.emit_excluded;
            const int n_left = contrib[sat] - n_ex;
            const bool has_onset = onset.count(sat) != 0;
            const bool has_reseed = reseed.count(sat) != 0;
            if (n_left >= gl2_min_sta
                && networkGrossLosEmitMark(edges, has_onset, has_reseed)
                       == GrossLosEmitMark::Standing) {
                ++tal.emit_mark_standing;
                continue;
            }
            if (edges && n_left >= gl2_min_sta) {
                marked_now.insert(sat);
                if (has_onset) ++tal.emit_mark_onset; else ++tal.emit_mark_reseed;
            }
            if (n_left < gl2_min_sta) {
                gross_ev.gl_emit_withhold.insert(sat);
                if (edges && (has_onset || has_reseed)) {
                    // The edge falls in an epoch the satellite is withheld: its mark goes to the
                    // product's mark queue now and lands at the satellite's next emission (the
                    // drain keeps an absent satellite queued), instead of being lost to the
                    // standing epochs that follow, which are unmarked under this key.
                    net::markSat(entities, sat, net::Disc::UraRetro);
                    marked_now.insert(sat);
                    ++tal.emit_mark_queued_withheld;
                    emitEvent("gross_los_emit_owed", sat, "", static_cast<double>(n_left),
                              static_cast<double>(gl2_min_sta), "queued",
                              fmt::format("reason=edge_in_withheld_epoch;edge={}",
                                          has_onset ? "onset" : "reseed"));
                }
                emitEvent("gross_los_emit_withhold", sat, "",
                          static_cast<double>(n_left),
                          static_cast<double>(gl2_min_sta), "drop_sat",
                          fmt::format("n_contrib={};n_excluded={};epoch_still_emits=1;"
                                      "reason=declared_los_left_contributor_set",
                                      contrib[sat], n_ex));
            } else {
                gross_ev.gl_emit_disc.insert(sat);
                emitEvent("gross_los_emit_disc", sat, "",
                          static_cast<double>(n_left),
                          static_cast<double>(gl2_min_sta), "declare_step",
                          edges ? fmt::format("n_contrib={};n_excluded={};"
                                              "reason=declared_los_left_contributor_set;edge={}",
                                              contrib[sat], n_ex, has_onset ? "onset" : "reseed")
                                : fmt::format("n_contrib={};n_excluded={};"
                                              "reason=declared_los_left_contributor_set",
                                              contrib[sat], n_ex));
            }
        }
        if (edges) {
            // A re-seed at an epoch the satellite has no excluded line of sight left (the cold
            // release or expiry): the emitted values step there, so it is marked.
            // With too few contributors or none this epoch the mark goes to the queue directly,
            // which lands it at the satellite's next emission.
            for (const std::string& sat : reseed) {
                if (excluded.count(sat) || marked_now.count(sat)) continue;
                const auto c = contrib.find(sat);
                const int n_c = c == contrib.end() ? 0 : c->second;
                marked_now.insert(sat);
                ++tal.emit_mark_reseed;
                if (n_c >= gl2_min_sta) {
                    gross_ev.gl_emit_disc.insert(sat);
                    emitEvent("gross_los_emit_disc", sat, "", static_cast<double>(n_c),
                              static_cast<double>(gl2_min_sta), "declare_step",
                              fmt::format("n_contrib={};n_excluded=0;"
                                          "reason=reseed_at_release;edge=reseed", n_c));
                } else {
                    net::markSat(entities, sat, net::Disc::UraRetro);
                    ++tal.emit_mark_queued_withheld;
                    emitEvent("gross_los_emit_owed", sat, "", static_cast<double>(n_c),
                              static_cast<double>(gl2_min_sta), "queued",
                              fmt::format("reason=reseed_few_contributors;n_contrib={}", n_c));
                }
            }
            // The latch: a mark owed from the last decided epoch is handed to the queue now (the
            // re-seed's response reaches this epoch's solve), and this epoch's re-seeds owe one
            // at the next decided epoch.  The queue lands each at the satellite's first emission.
            const std::set<std::string> owed_in =
                net::satSet(ctx.entities.sats, &net::SatelliteState::gl_mark_owed);
            std::set<std::string> touched = owed_in;
            touched.insert(reseed.begin(), reseed.end());
            std::set<std::string> owed_out;
            for (const std::string& sat : touched) {
                const bool edge_now = marked_now.count(sat) != 0;
                const GrossLosMarkLatchStep st =
                    networkGrossLosMarkLatch(owed_in.count(sat) != 0, edge_now, reseed.count(sat) != 0);
                if (st.late) {
                    net::markSat(entities, sat, net::Disc::UraRetro);
                    ++tal.emit_mark_late;
                    emitEvent("gross_los_emit_owed", sat, "", std::nullopt, std::nullopt, "handed",
                              edge_now ? "reason=reseed_response_epoch;also_edge_now=1"
                                       : "reason=reseed_response_epoch");
                }
                if (st.owed_after) {
                    owed_out.insert(sat);
                    ++tal.emit_mark_owed_set;
                }
            }
            net::assignSatFlags(entities, &net::SatelliteState::gl_mark_owed, owed_out);
            // The re-coupling edge of the emission exclusion (standing invariant 7): one row per
            // released satellite, stating whether its release epoch carries a mark.
            for (const std::string& sat : released) {
                const bool m = marked_now.count(sat) != 0;
                if (m) ++tal.emit_release_marked; else ++tal.emit_release_unmarked;
                emitEvent("gross_los_emit_release", sat, "", std::nullopt, std::nullopt,
                          m ? "marked" : "unmarked",
                          m ? "reason=reseed_or_onset" : "reason=ordinary_release_no_step");
            }
        }
    }

    // Republish the assembly's code-scale map from the set this epoch leaves
    // behind.  Serial and immediately after the decision, so the next epoch's
    // parallel produce reads a settled map (the phase_sigma_scale contract).
    networkGrossLosPublishScales(ctx, stations);

    // The Full phase applies the deferred response here, at the
    // post-harvest site, so its ordering matches the unsplit screen.  When split, the
    // Act half runs from its own call after the harvest.
    if (phase == GrossLosPhase::Full)
        networkGrossLosAct(ctx, log, stations, asm_res, events);

    if (n_declared_ep > 0 || n_cleared_ep > 0)
        log->info("Network (gross-LOS screen) TOW {:.1f}: {} declared, {} cleared, "
                  "{} currently gross (run-max standardized code residual so far {:.1f} sigma)",
                  se.time.tow, n_declared_ep, n_cleared_ep, now_gross, tal.r_max);
    if (n_cold_edges_ep > 0)
        log->info("Network (gross-LOS, cold bound {:g} m) TOW {:.1f}: {} cold edge(s) "
                  "or re-erase(s) this epoch; run totals {} declared, {} re-erased, {} released, "
                  "{} expired.",
                  cold_bound, se.time.tow, n_cold_edges_ep, tal.cold_declared,
                  tal.cold_refloats, tal.cold_released, tal.cold_expired);
}

// ---------------------------------------------------------------------------
// The deferred response: the post-harvest half
// ---------------------------------------------------------------------------

void networkGrossLosAct(NetworkRunContext& ctx,
                        const std::shared_ptr<spdlog::logger>& log,
                        std::vector<NetStation>& stations,
                        const std::vector<StationAssembly>& asm_res, EpochEvents& events) {
    net::NetworkEntities& entities = ctx.entities;   // written: arcs los
    EpochEvents::Gross& gross_ev = events.gross;
    if (!ctx.knobs.gl_on) return;
    auto& tal      = ctx.counters.gross_los;
    const bool gl_bound = ctx.knobs.gl_bound;

    // --- The per-LOS response.  The two forms are exclusive.  With
    //     network.gross_los_bound off it is the erase (a full rebirth of the LOS's
    //     states); with it on it is the hold, which bounds what the freed states can
    //     accumulate (standing invariant #7's decoupling edge).  The erase has a
    //     measured cost: with only a folded code row left to determine them, the freed
    //     states re-level from an under-determined epoch, the folded row's residual
    //     can grow to hundreds of metres, and the clear test then never passes, so
    //     such a declaration ends by expiry rather than release (2 of 7 when
    //     this was measured).
    const auto respond = [&](int si, const std::string& sat) {
        const std::size_t i = static_cast<std::size_t>(si);
        if (i >= stations.size() || i >= asm_res.size()) return;
        const StationAssembly& R = asm_res[i];
        int n_amb = 0;
        for (const auto& pa : (R.qc_amb.empty() ? R.pl_amb : R.qc_amb)) {
            if (pa.sat != sat) continue;
            const auto lk = std::make_tuple(si, pa.sat, pa.signal);
            if (gl_bound) {
                const auto lit = net::getArc(ctx.entities.arcs, lk, &net::ArcState::amb);
                if (lit != nullptr) {
                    const LocalCarry h = glFreeze((*lit));
                    net::putArc(entities, lk, &net::ArcState::gl_hold_amb) = h;
                    (*lit) = h;
                    ++tal.bound_amb_held;
                    prmRespond(ctx.counters.prm_resp,
                               ResponseSite::AmbGrossHold);
                }
                // No pending-reseed under the hold: the state is pinned, not
                // refloated.  Marking it would give the next assembly a free column,
                // which is what the hold exists to prevent.
            } else {
                if (net::dropArc(entities.arcs, lk, &net::ArcState::amb)) {
                    ++ctx.counters.n_cr_gross_los;
                    prmRespond(ctx.counters.prm_resp,
                               ResponseSite::AmbGrossErase);
                }
                // Under carry_invariant this mark is bookkeeping; on the
                // phase-leveling vehicle it is the actuator (the same asymmetry the
                // RAIM erase documents).
                markPendingReseed(stations[i].params, pa.amb_key);
            }
            // The gross-LOS writer of the arc-ledger reason buffer.
            // The screen's published action is a code-row deweight (a cap, not a
            // drop: the rows still fold), so the arc is recorded with the `deweight`
            // bit, which kArcReasonGapMask excludes from every gap mask.  The `gross`
            // bit records a removal of carried state, so it is written on the erase
            // path only; a held arc keeps its state, and a gap mask must not read it
            // as gone.  This runs inside SB_RAIM, before the roster's audit pass folds
            // the buffer (arcReasonBeginEpoch opens it at the roster build), so both
            // bits reach the fold of their own epoch and need no kArcReasonLateMask
            // carry.
            arcReasonRecord(ctx.reasons,
                            ArcLedger::Key{ si, pa.sat, pa.signal }, kArcReasonDeweight);
            if (!gl_bound)
                arcReasonRecord(ctx.reasons,
                                ArcLedger::Key{ si, pa.sat, pa.signal }, kArcReasonGross);
            ++n_amb;
        }
        tal.amb_refloated += n_amb;
        // The LOS's slant iono was estimated jointly with a level this screen has just
        // declared untrusted, and the code residual the screen fired on is the channel
        // that feeds it, so the iono carry is not trusted either.  Under the hold it is
        // frozen for the same reason as the level: a re-drawn iono would have to be
        // determined by the folded code row, which cannot do it.
        net::LosTable& los = ctx.entities.los;
        if (gl_bound) {
            if (LocalCarry* it2 = net::getLos(los, si, sat, &net::LosState::iono_blk)) {
                const LocalCarry h = glFreeze(*it2);
                net::putLos(entities, si, sat, &net::LosState::gl_hold_iono_blk) = h;
                *it2 = h;
                ++tal.bound_iono_held;
                prmRespond(ctx.counters.prm_resp,
                           ResponseSite::IonoGrossHold);
            }
        } else {
            // Each erase that removed an entry is counted.
            if (net::dropLos(los, si, sat, &net::LosState::iono_blk)) {
                ++tal.iono_erased;
                prmRespond(ctx.counters.prm_resp, ResponseSite::IonoGrossErase);
            }
            // A gross line of sight's phase-colour entry re-starts from its
            // birth prior as well (the gross phase rows wrote into it).
            if (net::dropLos(los, si, sat, &net::LosState::pc)) {
                ++ctx.counters.n_pc_erase_gross;
                prmRespond(ctx.counters.prm_resp, ResponseSite::PcGrossErase);
            }
        }
    };

    for (const auto& [si, sat] : gross_ev.gl_act_declare) respond(si, sat);
    // A station declaration applies the same response to every satellite the station
    // was last seen screening, as one verdict rather than N sequential ones.
    // A station release queues a release for each of those satellites.
    for (const auto& [si, declared] : gross_ev.gl_act_station) {
        const auto* sit = net::get(ctx.entities.stations, StationId{si}, &net::StationState::gross_los);
        if (sit == nullptr) continue;
        if (declared) {
            for (const auto& sat : sit->sats) respond(si, sat);
        } else {
            for (const auto& sat : sit->sats)
                gross_ev.gl_act_release.push_back({ si, sat });
        }
    }
    // --- The cold-start bound's erase: at the declaration, at each
    //     epoch the bound is exceeded again, and as the re-seed at the release or the
    //     expiry.  The screen's own erase (the bound is resolved off under the hold, so
    //     respond is the erase here), followed by a sweep of any other carried ambiguity
    //     of the line of sight that is not in this epoch's assembly (a signal absent this
    //     epoch, or a line of sight that has expired), so no carried level harvested
    //     while the fault was in the rows survives the response.
    for (const auto& [si, sat] : gross_ev.gl_act_cold_refloat) {
        const std::size_t n_before = net::present(ctx.entities.arcs, &net::ArcState::amb);
        respond(si, sat);
        for (auto it = net::arcsFrom(ctx.entities.arcs, si, sat);   // the line of sight's arcs (O8)
             it != ctx.entities.arcs.end() && net::arcOfLos(it->first, si, sat); ++it)
            it->second.amb.reset();
        tal.cold_amb_erased +=
            static_cast<long long>(n_before - net::present(ctx.entities.arcs, &net::ArcState::amb));
    }
    // --- The re-coupling edge: a release or an expiry drops the hold, and the states
    //     continue from the values they were held at.  Idempotent.
    for (const auto& [si, sat] : gross_ev.gl_act_release) {
        net::dropLos(entities.los, si, sat, &net::LosState::gl_hold_iono_blk);
        for (auto it = net::arcsFrom(ctx.entities.arcs, si, sat);   // the line of sight's arcs (O8)
             it != ctx.entities.arcs.end() && net::arcOfLos(it->first, si, sat); ++it)
            it->second.gl_hold_amb.reset();
    }
    // --- Re-apply the hold over whatever the harvest re-stashed (network.gross_los_bound).  This
    //     makes the prior fixed with zero process noise; without it, the harvest would
    //     re-level the held column from the same under-determined epoch as the erase,
    //     and the bound would have no effect.  The held iono entries are re-applied
    //     only in the same pass, i.e. only while at least one carried level is held.
    if (gl_bound && net::present(ctx.entities.arcs, &net::ArcState::gl_hold_amb) > 0) {
        std::set<std::pair<int, std::string>> los_held;
        net::ArcTable& arcs = ctx.entities.arcs;
        net::forEach(arcs, &net::ArcState::gl_hold_amb, [&](const ArcId& id, const LocalCarry& h) {
            net::put(arcs, id, &net::ArcState::amb) = h;   // the row exists: no insert
            los_held.insert({id.station.index, net::satKey(id.sat)});
        });
        net::LosTable& los = ctx.entities.los;
        net::forEach(los, &net::LosState::gl_hold_iono_blk, [&](const LosId& id, const LocalCarry& h) {
            net::put(los, id, &net::LosState::iono_blk) = h;
        });
        tal.bound_los_epochs += static_cast<long long>(los_held.size());
    }
    if (log && !gross_ev.gl_act_declare.empty())
        log->debug("Network (gross-LOS, RF-3b): applied {} declaration response(s) as {}; "
                   "{} carried level(s) and {} iono carr(ies) currently held.",
                   gross_ev.gl_act_declare.size(), gl_bound ? "HOLD" : "erase",
                   net::present(ctx.entities.arcs, &net::ArcState::gl_hold_amb),
                   net::present(ctx.entities.los, &net::LosState::gl_hold_iono_blk));
}

// ---------------------------------------------------------------------------
// Run-end readout of the cold-start bound
// ---------------------------------------------------------------------------

void networkGrossLosColdBoundRunEnd(const NetworkRunContext& ctx,
                                    const GnssConfig& config_,
                                    const std::shared_ptr<spdlog::logger>& log) {
    const double configured = config_.networkGrossLosColdBoundM();
    if (!log || !(configured > 0.0)) return;   // off: nothing to report
    const NetworkConfig& nc = config_.getNetworkConfig();
    const double bound = ctx.knobs.gl_cold_bound_m;
    if (!(bound > 0.0)) {
        log->warn("Network (gross-LOS, cold bound): INERT.  "
                  "network.gross_los_cold_bound_m = {:g} m was set but resolved off "
                  "(network.gross_los_screen {}, network.gross_los_bound {}); the run is the "
                  "unarmed run.",
                  configured, nc.gross_los_screen ? "on" : "off",
                  nc.gross_los_bound ? "on" : "off");
        return;
    }
    const auto& g = ctx.counters.gross_los;
    long long standing = 0;
    net::forEach(ctx.entities.los, &net::LosState::gross_los, [&](const LosId&, const GrossLosState& gs) {
        if (gs.gross && gs.cold) ++standing;
    });

    log->info("Network (gross-LOS, cold bound {:g} m): {} LOS-epoch(s) screened inside "
              "the maturity horizon ({} emitted epochs), {} over the bound.  Largest post-fit "
              "code |v| over the bound {:.2f} m; largest under it on a line of sight not "
              "declared {:.2f} m, the bound's margin on this run (x{:.2f}).",
              bound, g.cold_los_screened, nc.gross_los_warmup_epochs, g.cold_los_over,
              g.cold_v_over_max_m, g.cold_v_under_max_m,
              g.cold_v_under_max_m > 0.0 ? bound / g.cold_v_under_max_m : 0.0);
    log->info("Network (gross-LOS, cold bound): {} declaration(s) (decoupling edges), "
              "{} release(s) and {} expiry(ies) (re-coupling edges, each re-seeding the "
              "carried ambiguity), {} still declared at run end; {} re-erase(s) of a standing "
              "declaration whose bound was exceeded again ({} after the horizon opened); {} "
              "carried ambiguity entr(ies) removed by these erases.  The cold station guard "
              "fired on {} station-epoch(s) and held {} LOS-epoch(s) over the bound.",
              g.cold_declared, g.cold_released, g.cold_expired, standing, g.cold_refloats,
              g.cold_refloats_after_hold, g.cold_amb_erased, g.cold_standdowns,
              g.cold_held_station);
    if (g.cold_declared == 0) {
        const char* why =
            (g.cold_los_screened == 0)
                ? "the seam never screened a line of sight inside the horizon (no code rows "
                  "reached it, or the horizon is 0)"
            : (g.cold_los_over == 0)
                ? "ZERO OPPORTUNITY: no line of sight reached the bound inside the horizon; a "
                  "clean window, not a demonstration"
                : "every line of sight over the bound was held by the cold station guard";
        log->info("Network (gross-LOS, cold bound): INERT on this run: {}.", why);
    }
    if (!g.cold_declared_by_los.empty()) {
        std::string line;
        for (const auto& [los, n] : g.cold_declared_by_los)
            line += fmt::format("{}{}={}", line.empty() ? "" : " ", los, n);
        log->info("Network (gross-LOS, cold bound): declarations by line of sight: {}",
                  line);
    }
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

/**
 * @brief Run-end section: the gross line-of-sight screen.
 *
 * The gross line-of-sight screen: denominators, declarations and releases, the
 * guards, the response, the lines of the sub-rules, the satellite stand-downs and the
 * identity tables. The folded-row count is summed from the stations into a local copy of
 * the tallies (it was summed into the run context).
 *
 * Gate: `ctx.knobs.gl_on`; with the screen off nothing prints.  Inside it each part has its own condition:
 * always; `g.epochs > 0 && g.rows_screened == 0`; `g.los_screened > 0 && g.los_over == 0`, else
 * `g.los_over > 0 && g.declared == 0`; `ctx.knobs.amb_float_kf`; always (a block);
 * `g.declared > 0 && g.rows_deweighted == 0`; `g.los_screened > 0`; `ctx.knobs.gl2_on`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkGrossLosScreenRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const std::vector<NetStation>& stations = v.setup.stations;

    // --- Gross line-of-sight screen run-end telemetry ---------------------------
    // (docs/record/SPEC_event_harness.md §24.18.)  These counters are the ON-path
    // telemetry (invariant #4).  The denominators come first so that four outcomes that
    // all look like "the screen found nothing" stay distinguishable: the seam never
    // ran, no code row reached it, nothing cleared the bar, or the evidence never
    // persisted.  The per-station and per-satellite declaration tables come last; they
    // are the identities the grade needs (invariant #7: an edge without an identity is
    // not an event).
    if (ctx.knobs.gl_on) {
        // The fold runs inside the parallel produce phase, so its row count is kept per
        // station (as si_rows_demoted is); it is summed here, once, before the block
        // reads it.
        auto gross_los = ctx.counters.gross_los;   // a local copy: the folded-row sum below is this report's own
        gross_los.rows_deweighted = 0;
        for (const auto& st : stations) gross_los.rows_deweighted += st.gl_rows_deweighted;
        const auto& g = gross_los;
        log->info("Network (gross-LOS screen): {} seam pass(es), {} station-epoch(s) with "
                  "code rows, {} LOS-epoch(s) screened over {} code row(s).",
                  g.epochs, g.stations_screened, g.los_screened, g.rows_screened);
        if (g.epochs > 0 && g.rows_screened == 0)
            log->warn("Network (gross-LOS screen): DEAD WIRING — the seam ran {} time(s) and "
                      "NO code row ever reached it.  The classification is the same one "
                      "networkPostfitSigma0 uses (a DATA row that is not phase and touches a "
                      "CB: or CLK: shared column); an empty census means the posture "
                      "registers neither, so check the shared-column labels before reading "
                      "this run as clean.",
                      g.epochs);
        log->info("Network (gross-LOS screen): {} LOS-epoch(s) over the {:.1f}σ bar on ≥ {} "
                  "row(s); worst standardized code residual {:.1f}σ, worst |v| {:.2f} m.",
                  g.los_over, config_.getNetworkConfig().gross_los_k,
                  config_.getNetworkConfig().gross_los_min_rows, g.r_max, g.v_abs_max_m);
        if (g.los_screened > 0 && g.los_over == 0)
            log->info("Network (gross-LOS screen): ZERO OPPORTUNITY — it screened real code "
                      "residuals and nothing cleared the bar.  A clean window, not a "
                      "demonstration: the screen's power is unproven until it is graded "
                      "against a window that carries a known gross line of sight.");
        else if (g.los_over > 0 && g.declared == 0)
            log->warn("Network (gross-LOS screen): {} LOS-epoch(s) cleared the bar but NOTHING "
                      "was declared on it: the evidence did not persist {} consecutive "
                      "epoch(s), or a guard held the declaration (the lines on the guards "
                      "count those), or the line of sight was declared otherwise (by the "
                      "cold-start bound, or before a warm resume).  In the first case it is "
                      "the persistence gate doing its job on heavy tails, or the gate "
                      "starving a real fault that flickers; the |v|/σ distribution in "
                      "network_pf_rows.csv (network.trace_postfit_rows) is what separates the "
                      "two.",
                      g.los_over, config_.getNetworkConfig().gross_los_epochs);
        log->info("Network (gross-LOS screen) GUARDS: {} LOS-epoch(s) held by the MATURITY "
                  "horizon ({} emitted epochs) and {} by the WHOLE-STATION stand-down, which "
                  "fired on {} station-epoch(s).  A held LOS-epoch is a COMPLETE declaration a "
                  "guard refused — never a silent one.",
                  g.suppressed_warmup, config_.getNetworkConfig().gross_los_warmup_epochs,
                  g.suppressed_station, g.standdowns);
        log->info("Network (gross-LOS screen): {} declaration(s), {} release(s), {} "
                  "expiry(ies) on the absent-satellite edge; {} currently gross at run end, "
                  "{} the largest simultaneous set.",
                  g.declared, g.cleared, g.expired, g.currently_gross, g.max_concurrent);
        log->info("Network (gross-LOS screen): the RESPONSE moved {} carried level entry(ies) "
                  "(erase + pending-reseed), {} per-LOS iono carry entry(ies), and folded {} "
                  "CODE row(s) at σ × {:g}.  Nothing here withheld an epoch — the screen is "
                  "adapt-and-emit by construction.",
                  g.amb_refloated, g.iono_erased, g.rows_deweighted,
                  config_.getNetworkConfig().gross_los_deweight);
        log->info("Network (gross-LOS screen): of those, {} were leveling-carry entries erased "
                  "(retirement census family [C], the same one-solve refloat the T4 attribution "
                  "erase performs — the arc stays tracked and the next harvest re-stashes it).",
                  ctx.counters.n_cr_gross_los);
        if (ctx.knobs.amb_float_kf)
            log->info("Network (gross-LOS screen): on the float vehicle the T4 attribution "
                      "drops a carried arc instead of erasing it, so the gross screen's erase is "
                      "the stronger response of the two.");
        // --- Per-rule readout (docs/record/refound/RF-3_code_row_qc_2026-09-22.md §4 B5).
        //     The lines of min_rows_rule, bound, emit_exclude and station_tier print in both states of
        //     their key; the two lines of gross_los_emit_edges print only with it on.  The populations
        //     a rule targets (the short-row count over the bar, the largest folded |v|, releases and
        //     expiries) are counted in both states, so an arm that leaves a rule off still states the
        //     population it would have reached (invariant #4).  The counts of a rule's own actions
        //     (holds, emission exclusions, station declarations) move only with it on.
        {
            const NetworkConfig& gnc3 = config_.getNetworkConfig();
            const bool mrr_av = gnc3.gross_los_min_rows_rule
                                    == NetworkGrossLosMinRowsRule::Available;
            log->info("Network (gross-LOS, RF-3b B1 min_rows rule = {}): {} LOS-epoch(s) "
                      "cleared the AVAILABLE bar while the line of sight had FEWER than {} "
                      "code rows.  That population is UNREACHABLE under the fixed rule and "
                      "is exactly where four of the six largest episodes of the RF-3 read "
                      "live (a line of sight whose station has lost every signal but one "
                      "band-1 code).  {} of the run's {} declaration(s) were taken at a "
                      "reduced bar.",
                      mrr_av ? "available" : "fixed", g.los_over_short,
                      gnc3.gross_los_min_rows,
                      mrr_av ? "Some" : "None", g.declared);
            log->log((g.expired > 0) ? spdlog::level::warn : spdlog::level::info,
                     "Network (gross-LOS, RF-3b B2 bound = {}): {} release(s) against {} "
                     "expiry(ies) — RELEASE is the intended exit and EXPIRY the exception, "
                     "because an expiry means the clear test could never fire.  The largest "
                     "|v| any FOLDED row reached was {:.3f} m (the F2 alarm: 445.48 m on "
                     "runs/_rap_rf3_gl1 with the bound off).  The hold froze {} carried "
                     "level(s) and {} iono carr(ies) and was re-applied over {} "
                     "LOS-epoch(s).",
                     gnc3.gross_los_bound ? "on" : "off", g.cleared, g.expired,
                     g.folded_v_abs_max_m, g.bound_amb_held, g.bound_iono_held,
                     g.bound_los_epochs);
            log->info("Network (gross-LOS, RF-3b B3 emit_exclude = {}): {} satellite-epoch(s) "
                      "lost a declared line of sight from their contributor set at the "
                      "DECLARING epoch — {} withheld for want of {} contributing stations, "
                      "{} emitted with a per-satellite discontinuity mark.  ⚠ The emitted "
                      "clock and code bias are joint-solve states, so the VALUE is not "
                      "re-solved without the line of sight; what lands on the declaring "
                      "epoch is the contributor-set exclusion and its declaration.",
                      gnc3.gross_los_emit_exclude ? "on" : "off", g.emit_excluded,
                      g.emit_withheld, gnc3.gross_los_sat_min_stations,
                      g.emit_disc_marked);
            if (gnc3.gross_los_emit_edges)
                log->info("Network (gross-LOS, emit marks at the edges only, "
                          "network.gross_los_emit_edges = on): {} mark(s) at an onset, {} at a "
                          "re-seed, {} satellite-epoch(s) of a standing declaration emitted "
                          "unmarked; releases: {} at a marked epoch, {} unmarked (ordinary "
                          "clear).  0 standing epochs with declarations present means no "
                          "declaration outlived its onset epoch.",
                          g.emit_mark_onset, g.emit_mark_reseed, g.emit_mark_standing,
                          g.emit_release_marked, g.emit_release_unmarked);
            if (gnc3.gross_los_emit_edges)
                log->info("Network (gross-LOS, emit marks owed): {} edge mark(s) queued at an "
                          "epoch the satellite was withheld or had too few contributors, {} "
                          "owed for a re-seed's response epoch, {} handed late; each lands at "
                          "the satellite's next emission through the product's mark queue.",
                          g.emit_mark_queued_withheld, g.emit_mark_owed_set, g.emit_mark_late);
            log->info("Network (gross-LOS, RF-3b B4 station_tier = {}): {} STATION "
                      "declaration(s), {} release(s), {} station-epoch(s) spent declared, "
                      "against {} whole-station guard firing(s).  With the tier off a guard "
                      "firing only defers: the next epoch declares the same lines of sight "
                      "one by one on the same evidence.",
                      gnc3.gross_los_station_tier ? "on" : "off", g.sta_declared,
                      g.sta_released, g.sta_los_epochs, g.standdowns);
            if (g.declared > 0)
                log->info("Network (gross-LOS, RF-3b B5 latency): per-episode, the "
                          "declaration landed a median-free mean of {:.2f} screened epoch(s) "
                          "after the first row over the bar (max {}).  The wire's own "
                          "latency is {} epoch(s) by construction on this arm.",
                          static_cast<double>(g.declare_latency_sum_ep)
                              / static_cast<double>(g.declared),
                          g.declare_latency_max_ep,
                          gnc3.gross_los_emit_exclude ? 0 : 1);
            if (!g.sta_declared_by_station.empty()) {
                std::string sline;
                for (const auto& [nm, n] : g.sta_declared_by_station)
                    sline += fmt::format("{}{}={}", sline.empty() ? "" : " ", nm, n);
                log->info("Network (gross-LOS, RF-3b B4): station declarations by station: {}",
                          sline);
            }
        }
        if (g.declared > 0 && g.rows_deweighted == 0)
            log->warn("Network (gross-LOS screen): {} declaration(s) but ZERO code rows were "
                      "ever folded at the deweighted σ.  The actuator lives in "
                      "networkSplitStation and keys on em.signal_types / em.satellite_ids; a "
                      "zero here means the declared lines of sight never returned, or the "
                      "publish half did not reach the assembly.",
                      g.declared);
        if (g.los_screened > 0) {
            const double frac = 100.0 * static_cast<double>(g.los_over)
                              / static_cast<double>(g.los_screened);
            if (frac > 5.0)
                log->warn("Network (gross-LOS screen): {:.2f} % of LOS-epochs cleared the bar "
                          "— above the 5 % line §24.18 froze as 'the threshold is wrong'.  "
                          "Report the |v|/σ distribution over all lines of sight before "
                          "touching network.gross_los_k; do NOT tune it blind.", frac);
            else
                log->info("Network (gross-LOS screen): {:.3f} % of LOS-epochs cleared the bar "
                          "(§24.18's threshold sanity line is 5 %).", frac);
        }
        // Identity tables: which stations and satellites were declared, and where the
        // screen stood down instead (invariant #7: an edge without an identity is not an
        // event).
        auto topTable = [&](const char* what, const char* axis,
                            const std::map<std::string, long long>& m) {
            if (m.empty()) return;
            std::vector<std::pair<std::string, long long>> v(m.begin(), m.end());
            std::sort(v.begin(), v.end(), [](const auto& a2, const auto& b2) {
                return a2.second != b2.second ? a2.second > b2.second : a2.first < b2.first;
            });
            std::string line;
            std::size_t n = 0;
            for (const auto& kv : v) {
                if (n++ >= 12) { line += " …"; break; }
                line += fmt::format("{}{}={}", line.empty() ? "" : " ", kv.first, kv.second);
            }
            log->info("Network (gross-LOS screen): {} by {} ({} distinct): {}",
                      what, axis, v.size(), line);
        };
        // --- Whole-satellite stand-down (§24.19) -------------------------
        if (ctx.knobs.gl2_on) {
            log->info("Network (gross-LOS, GL-2 whole-SATELLITE stand-down): {} satellite "
                      "stand-down edge(s) and {} release(s) over {} epoch(s) with at least "
                      "one satellite down ({} the most simultaneously); it refused {} "
                      "per-LOS declaration(s) and RELEASED {} standing one(s), and the wire "
                      "withhold pruned {} satellite-epoch(s) from an emission.",
                      g.sat_standdowns, g.sat_released, g.sat_epochs, g.sat_epoch_max,
                      g.sat_los_suppressed, g.sat_los_released, g.sat_wire_withheld);
            if (g.sat_standdowns == 0)
                log->info("Network (gross-LOS, GL-2): ZERO OPPORTUNITY — no satellite was "
                          "ever over the {:.1f}σ bar at {} or more stations in one epoch.  "
                          "A clean window, not a demonstration: the guard's power is "
                          "unproven until a window that carries a satellite-level fault "
                          "grades it (runs/_gl_on6 at TOW 271200 carries one, G17 at ten "
                          "stations).",
                          config_.getNetworkConfig().gross_los_k,
                          config_.getNetworkConfig().gross_los_sat_min_stations);
            if (g.sat_standdowns > 0 && g.sat_wire_withheld == 0
                && config_.getNetworkConfig().gross_los_sat_wire_withhold)
                log->warn("Network (gross-LOS, GL-2): {} satellite(s) stood down but NOTHING "
                          "was ever pruned from an emission, though the wire withhold is "
                          "armed.  The prune lives in networkSolPrep and keys on "
                          "ctx.carry.gl2_wire_pending; a zero here means the stood-down "
                          "satellites were never in a solution, or the pending set did not "
                          "reach the emit seam.",
                          g.sat_standdowns);
            if (g.sat_epochs > 0) {
                const double per_hour = static_cast<double>(g.sat_standdowns)
                                      / std::max(1.0, static_cast<double>(g.epochs) / 120.0);
                if (per_hour > 2.0)
                    log->warn("Network (gross-LOS, GL-2): {:.2f} satellite stand-down(s) per "
                              "hour — above the 2/hour line §24.19 froze.  Satellite-level "
                              "faults are COMMON on this bed, and the wire's per-satellite "
                              "EMISSION POLICY (not this screen) is the next step; report "
                              "the satellites and the hours.", per_hour);
                else
                    log->info("Network (gross-LOS, GL-2): {:.2f} satellite stand-down(s) per "
                              "hour (§24.19's line is 2/hour).", per_hour);
            }
            topTable("GL-2 satellite stand-downs", "satellite", g.sat_standdown_by_sat);
        }
        topTable("declarations", "station", g.declared_by_station);
        topTable("declarations", "satellite", g.declared_by_sat);
        topTable("stand-down station-epochs", "station", g.standdown_by_station);
    }
    return 0;
}

/**
 * @brief Run-end section: the gross line-of-sight screen's cold-start bound.
 *
 * The second section of the subsystem's one row (networkGrossLosRunEnd below); the report is the
 * overload above, which a unit test calls directly.
 *
 * Gate: none of its own: the section calls the report above on every run, and that report
 * applies its own.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkGrossLosColdBoundRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    networkGrossLosColdBoundRunEnd(ctx, config_, log);
    return 0;
}

/**
 * @brief Run-end section: the tested edges of the gross line-of-sight screen
 *        (@c network.gross_los_tested_edges).
 *
 * The declaring epoch's leave-out (left out, declared on it, held by a guard, declared with the rows in,
 * failed re-solves, a spent budget), the untested epochs of standing declarations, the re-declarations
 * inside the window and the longest hold-off.  With network.raim_within_epoch off a warning says what still acts.
 *
 * Gate: @c network.gross_los_tested_edges set in the configuration; silent otherwise.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkGrossLosTestedEdgesRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    if (!log || !config_.getNetworkConfig().gross_los_tested_edges) return 0;
    if (!ctx.knobs.gl_tested_edges) {
        log->warn("Network (gross-LOS, tested edges): INERT.  network.gross_los_tested_edges was set "
                  "while network.gross_los_screen is off; the run is the unarmed run.");
        return 0;
    }
    const auto& g = ctx.counters.gross_los;
    log->info("Network (gross-LOS, tested edges): {} line(s) of sight left out of their declaring epoch "
              "in {} within-epoch re-solve(s); {} of them declared on the verdict handed over, {} held "
              "by a guard on the re-solve (left out for one epoch).  {} declaration(s) with the rows "
              "still in the declaring epoch's solve (a cold carry, network.raim_within_epoch off, a "
              "failed re-solve or a decision that differed); {} failed re-solve(s) undone; {} epoch(s) "
              "with the tier's re-solve budget spent before this class.",
              g.te_left_out, g.te_resolves, g.te_left_declared, g.te_left_not_declared,
              g.te_declared_in_solve, g.te_resolve_failed, g.te_budget_left);
    log->info("Network (gross-LOS, tested edges): {} untested epoch(s) of standing declarations "
              "(neither counted nor reset); {} re-declaration(s) within {:g} s of a release; longest "
              "hold-off {} tested epoch(s).",
              g.te_untested_epochs, g.te_redeclared, kGrossLosRedeclareWindow_s, g.te_holdoff_max_ep);
    if (!config_.networkRaimWithinEpoch())
        log->warn("Network (gross-LOS, tested edges): network.raim_within_epoch is off, so no declaring "
                  "epoch is re-solved; the tested release and the hold-off still act.");
    return 0;
}

// Run-end report of this subsystem: its sections in print order (
// declared in network/qc/GrossLos.hpp).
int networkGrossLosRunEnd(const NetworkRunEndView& v) {
    return networkRunEndSections(v, {
        networkGrossLosScreenRunEnd,
        networkGrossLosColdBoundRunEnd,
        networkGrossLosTestedEdgesRunEnd
    });
}

// ---- End of the run-end reports ----

} // namespace GnssProcessor
