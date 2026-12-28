/**
 * @file Relevel.cpp
 * @brief Implementation of @ref networkEphCutoverRelevel, the ephemeris-cutover re-level, and of
 *        @ref ephCutoverShiftCarry, its walk over the carried references.  The block was cut out of
 *        @ref networkSolveGlue, whose stage 10 (networkPostGatePriors, SolveGlue.cpp) calls it; since the cut
 *        the walk has replaced its hand-written shifts.  The preamble binds the names the
 *        body reads.
 */

#include "network/qc/Relevel.hpp"

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"           // systemOfSat
#include "network/diag/RunTraces.hpp"
#include "network/driver/RunTypes.hpp"        // CarryPrior / CoupledShared / SharedParamKind / ClockOsc
#include "products/LiveEphemerisStore.hpp"

#include <spdlog/spdlog.h>
#include <fmt/format.h>

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// Whether a carried reference to a satellite's clock moves with it.
bool clockReferenceMoves(const CarriedRef& r, bool cpl_cond) {
    switch (r.site) {
        case CarrySite::ClockOsc:
            return r.osc->init;   // the two-state offset (clock_model)
        case CarrySite::AmbiguityCoupling:
        case CarrySite::ZwdCoupling:
        // network.carry_rebase_complete: the clock terms of the other coupling
        // sites, on the same gate.
        case CarrySite::IonoBlockCoupling:
        case CarrySite::HoldAmbiguityCoupling:
        case CarrySite::HoldIonoBlockCoupling:
        case CarrySite::RxClockCoupling:
        case CarrySite::RxPhaseBiasCoupling:
        case CarrySite::RxCodeBiasCoupling:
        case CarrySite::PhaseColourCoupling:
        case CarrySite::RxPositionCoupling:
            return cpl_cond;      // the coupling stash
        default:   // the D2 clock carry, the jump baseline; under the knob the stash's
                   // pivot value and the excursion and hold clock baselines
            return true;
    }
}

}  // namespace

long long ephCutoverShiftCarry(NetworkCarryState& carry, net::NetworkEntities& entities,
                               const std::string& sat, double d,
                               bool cpl_cond, CarrySiteCounts* counts, bool complete) {
    return forEachCarriedReference(
        carry, entities, carryMechanismSiteMask(CarryMechanism::EphRelevel, complete),
        [&](const CarriedRef& r) -> bool {
            if (r.kind != SharedParamKind::Clock || r.sat != sat || !clockReferenceMoves(r, cpl_cond)) return false;
            *r.value -= d;
            return true;
        },
        counts);
}

std::map<std::string, long long> shiftCarriedClocks(NetworkCarryState& carry, net::NetworkEntities& entities,
                                                    const std::map<std::string, double>& shift, bool cpl_cond, bool complete) {
    std::map<std::string, long long> moved;
    if (shift.empty()) return moved;
    std::unordered_map<std::string_view, std::pair<double, long long>> of;   // the shift and the references moved, by satellite
    for (const auto& [sat, d] : shift) of.emplace(sat, std::pair<double, long long>{d, 0});
    forEachCarriedReference(
        carry, entities, carryMechanismSiteMask(CarryMechanism::EphRelevel, complete),
        [&](const CarriedRef& r) -> bool {
            if (r.kind != SharedParamKind::Clock) return false;
            const auto it = of.find(std::string_view(r.sat));
            if (it == of.end() || !clockReferenceMoves(r, cpl_cond)) return false;
            *r.value -= it->second.first;
            ++it->second.second;
            return true;
        },
        nullptr);
    for (const auto& [sat, d] : shift) moved[sat] = of.at(sat).second;
    return moved;
}

void networkEphCutoverRelevel(NetworkRunContext& ctx,
                              const std::shared_ptr<spdlog::logger>& log,
                              NetworkRunTraces& traces,
                              const SyncedEpoch& se,
                              const std::vector<std::string>& registered_clock_sats,
                              bool brdc_rts) {
    net::NetworkEntities& entities = ctx.entities;   // written
    // --- Alias preamble (byte-copies of the SolveGlue run-TU alias block). ---
    const bool carry_cpl_cond = ctx.knobs.carry_cpl_cond;
    auto emitEvent = [&](const char* tier, const char* event,
                         const std::string& sat, const std::string& station,
                         std::optional<double> statistic, std::optional<double> threshold,
                         const char* action, const std::string& detail) {
        traces.emitEvent(se.time, tier, event, sat, station, statistic, threshold,
                         action, detail);
    };

// --- Ephemeris-cutover re-level (RTF-2 / plan D3) ------------------------------
// The producer's estimable per-satellite clock is Δδtˢ = (true satellite clock) −
// (broadcast a-priori clock of the version this epoch's geometry uses).  When that
// broadcast version rolls (old IODE → new IODE), the a-priori jumps by
// Δ_eph(t) = c·(brdc_new(t) − brdc_old(t)); the true clock is continuous, so Δδtˢ must
// jump by −Δ_eph to keep representing the same satellite.  Without a re-base, the
// carried clock prior (the tight two-state clock_osc prediction, or the D2 q_clock
// carry) sits a full Δ_eph out of frame and pulls against the new-frame measurements:
// a slow transient that also trips the two-state NIS / clock-monitor jump test as a
// spurious per-satellite fault.  The block therefore re-bases the carried clock state
// by −Δ_eph, and the solve runs in the new frame.  Emitted C0 stays continuous in
// reconstruction (the consumer forms brdc(new_iode)+C0), with no
// discontinuity bump.
//
// Ordering: the re-base precedes the prior injection (later in networkPostGatePriors) and the solve.  This
// deviates from the plan, which placed it after the solve and before the C1 pass, where
// the emit step stamps clock_iode (after toSolutionEpoch).  After the solve, x_s has been
// estimated against the old-frame prior, so a post-hoc x_s shift is exact only when a
// tight prior dominates, and over-corrects a data-dominated (loose) solve.  Shifting the
// prior is exact for any prior weight; it depends only on the broadcast ephemeris, so it
// is independent of the solve and applies identically on every disposition (emit /
// σ̂0-withhold / solve-fail).  The IODE this epoch uses is read from the shared
// LiveEphemerisStore (the equivalence note: toe granularity ≫ intra-epoch light
// travel, so the query lands on the version the emission path used), so nothing
// depends on the post-solve stamp.
//
// The block sits after the observability gate.  A gate-withheld epoch leaves the carried
// clock state untouched (its post-emit update never runs), so deferring the re-level to
// the next epoch that passes the gate keeps relevel_iode and the carried state in
// lock-step.  On the σ̂0-withhold and solve-fail paths the block has run and the shift
// has landed; the post-emit updates are skipped and leave it in place.  Neither path
// applies the shift twice.
if (brdc_rts) {
    auto& eph_store = LiveEphemerisStore::getInstance();
    for (const std::string& sat : registered_clock_sats) {
        if (sat.empty() || systemOfSat(sat) == System::GLONASS) continue;   // GLONASS out of scope (plan D8)
        const auto now = eph_store.computeSatelliteClock(sat, se.time);
        if (!now) continue;                                  // no eph held → nothing to track
        const int new_iode = now->iode;
        const int* prev = net::getSat(ctx.entities.sats, sat, &net::SatelliteState::relevel_iode);
        if (prev == nullptr) {                               // first sighting: seed, no shift
            net::putSat(entities, sat, &net::SatelliteState::relevel_iode) = new_iode;
            continue;
        }
        if (*prev == new_iode) continue;                     // no roll (the common case)
        const int old_iode = *prev;
        const auto shift = eph_store.ephCutoverShiftMetres(sat, se.time, old_iode);
        net::putSat(entities, sat, &net::SatelliteState::relevel_iode) = new_iode;   // baseline advances regardless
        if (shift) {
            // Re-base the carried clock state by −Δ_eph.  Only the offset / level term
            // moves; the drift (c1) and the 2×2 covariance are frame-invariant.
            const double d = *shift;
            // The satellite's carried clock references through the one traversal of carried references:
            // the oscillator's offset (clock_model), the D2 clock carry, the clock-monitor jump baseline, and
            // under the conditional coupling the s_prev of the clock terms of the ambiguity and wet-delay
            // carries; with network.carry_rebase_complete also the sites the mechanism table exempts as owed.
            // The coupling rows reference this clock through those terms, and a row's functional u = r + Mᵀs
            // is frame-consistent only when all carried references move together.  The cut-over epoch's own
            // rows were built in PASS B, before this point, on the references before the shift (the structure
            // docs/record/refound/PRM_parameter_registry_2026-09-29.md section 15.3 records for the handover);
            // every later epoch reads them moved.  The sites not moved without that key are declared in the
            // mechanism table (docs/record/refound/CLV_clock_level_2026-09-22.md section 6.4 item 6).
            CarrySiteCounts prm_cc;
            ephCutoverShiftCarry(ctx.carry, entities, sat, d, carry_cpl_cond, &prm_cc,
                                 ctx.knobs.rebase_complete);
            ++ctx.counters.prm_ref_calls[static_cast<int>(CarryMechanism::EphRelevel)];
            carryTallyMoved(ctx.counters.prm_ref_moved, CarryMechanism::EphRelevel, prm_cc);
            log->info("Network (ephemeris cutover): {} eph cutover IODE {}->{} — re-leveled carried "
                      "clock by {:.4f} m (−Δ_eph); no discontinuity bump.",
                      sat, old_iode, new_iode, -d);
            emitEvent("RELEVEL", "eph_cutover_relevel", sat, "", -d, std::nullopt,
                      "relevel", fmt::format("iode={}->{}", old_iode, new_iode));
        } else {
            // The prior version is no longer retained, so Δ_eph cannot be computed and
            // the clock stepped by an unknown amount.  Force a per-satellite
            // discontinuity (the consumer resets this satellite's network-corrected
            // ambiguity across the step); NetworkSolPrep lands it at the satellite's next
            // actual emit.  Not expected when the check runs every epoch.
            net::markSat(entities, sat, net::Disc::EphCutover);
            log->warn("Network (ephemeris cutover): {} eph cutover IODE {}->{} but the prior version "
                      "is no longer held — forcing a per-sat discontinuity (Δ_eph "
                      "incomputable).", sat, old_iode, new_iode);
            emitEvent("RELEVEL", "eph_cutover_disc", sat, "", std::nullopt, std::nullopt,
                      "disc", fmt::format("iode={}->{}", old_iode, new_iode));
        }
    }
}
}

} // namespace GnssProcessor
