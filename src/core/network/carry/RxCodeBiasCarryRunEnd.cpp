/**
 * @file RxCodeBiasCarryRunEnd.cpp
 * @brief Run-end report of the receiver code-bias carry family (rx-CB carry, H-wire census sigma0).
 *
 * The carry is folded by its station steps and harvested in network/carry/RxCodeBiasCarry.cpp (on the
 * in-block route the local-block step of network/carry/Coupling.cpp folds it).  The table that orders the
 * reports is network/runend/RunEnd.cpp.
 */

#include "network/carry/RxCodeBiasCarryRunEnd.hpp"

#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/carry/RxCodeBiasCarry.hpp"   // kRxGfHardWeight

#include <fmt/format.h>
#include <memory>
#include <spdlog/spdlog.h>
#include <string>
#include <vector>

namespace GnssProcessor {

// ---- Run-end reports ----

// Run-end report: the receiver code-bias carry family.
int networkRxCodeBiasCarryRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // rx-CB carry: armed-only run-end line.
    if (config_.networkCarryRxCodeBias()) {
        // Stations that carried nothing: printed on every run with the
        // rx-CB carry armed; trace-class, products byte-identical.  The pooled fold/withhold
        // counts in the line below cannot show a station refused on every epoch: the
        // unconditional harvest refreshes it and it is never pruned (< 900 s), so it counts
        // in "N carried at run end" while carrying nothing.  Such stations
        // are named here so the census does not have to be re-derived from the traces.
        constexpr double kRs9WithholdShare = 0.90;
        std::vector<std::string> carried_nothing;
        for (const auto& [name, t] : ctx.counters.rx_cb_sta_tally)
            if (t.first > 0
                && static_cast<double>(t.second) > kRs9WithholdShare * static_cast<double>(t.first))
                carried_nothing.push_back(name);
        std::string nothing_tail;
        if (!carried_nothing.empty()) {
            nothing_tail = fmt::format("; {} station(s) withheld > {:.0f} % of their epochs "
                                       "(carried NOTHING):", carried_nothing.size(),
                                       kRs9WithholdShare * 100.0);
            for (const auto& n : carried_nothing) { nothing_tail += ' '; nothing_tail += n; }
        } else if (!ctx.counters.rx_cb_sta_tally.empty()) {
            nothing_tail = fmt::format("; 0 station(s) withheld > {:.0f} % of their epochs",
                                       kRs9WithholdShare * 100.0);
        }
        log->info("Network (rx-CB carry): {} receiver code-bias prior(s) folded, {} withheld "
                  "by the 10σ innovation gate (receiver-reset response), {} harvest(s); {} "
                  "carried at run end (RW q={} m²/s; harvested outside the phase-leveling "
                  "gate — SPEC_rx_cb_carry){}.",
                  ctx.counters.rx_cb_injected_total, ctx.counters.rx_cb_innov_skips_total,
                  ctx.counters.rx_cb_harvested_total,
                  net::present(ctx.entities.stations, &net::StationState::signals,
                               &net::StationSignalState::rx_cb),
                  config_.networkRxCbCarryQ(), nothing_tail);
        // In-block route (network.carry_rx_code_bias_in_block): its own counts.  Zero
        // block columns on an armed run means the knob never acted.
        if (ctx.knobs.rxcb_blk) {
            const auto& C = ctx.counters;
            log->info("Network (RXCB-IN-BLOCK): {} receiver code-bias column(s) admitted into "
                      "station blocks, {} pushed but NOT folded (non-SPD block, no diagonal "
                      "fallback), {} (rx-CB, other) pair(s) zeroed for a missing cross term; "
                      "harvest: {} stashed with a border regression, {} without a block row, "
                      "{} coupling harvest(s) failed, {} erased by the step test (event "
                      "response).",
                      C.n_pl_blk_rxcb_cols, C.n_pl_blk_rxcb_not_folded,
                      C.n_pl_blk_rxcb_missing_cross, C.n_rxcb_blk_harvested,
                      C.n_rxcb_blk_no_block, C.n_rxcb_blk_harvest_fail,
                      C.n_rxcb_blk_step_reset);
            if (C.n_rxcb_blk_restored_skip > 0 || ctx.carry.ctu_switch_on_resume)
                log->info("Network (RXCB-IN-BLOCK): switch-on warm resume {}; {} "
                          "restored diagonal rx-CB entr(y/ies) kept out of the block and "
                          "re-harvested; exact-update stash stamp rebuilt from the restored "
                          "border {} time(s).",
                          ctx.carry.ctu_switch_on_resume ? "YES" : "no",
                          C.n_rxcb_blk_restored_skip, C.cxu_resume_stash);
            if (C.n_pl_blk_rxcb_cols == 0)
                log->warn("Network (RXCB-IN-BLOCK): ARMED but no receiver code-bias column "
                          "entered a block over the whole run: the knob is inert.");
        }
    }
    // The receiver geometry-free datum (network.rx_gf_datum birth_prior or hard; the record XBD):
    // printed only when armed.  Zero records on an armed run means no receiver DCB column ever
    // existed (the key is then inert, standing invariant 4).
    if (ctx.knobs.rx_gf_datum != NetworkRxGfDatum::PriorRefold) {
        const auto& C = ctx.counters;
        const bool hard = ctx.knobs.rx_gf_datum == NetworkRxGfDatum::Hard;
        log->info("Network (RX_GF_DATUM): {}: {} DCB column-epoch(s), {} carried; {}; placements "
                  "{} at a birth, {} at a return after more than {:.0f} s; {} uncarried "
                  "column-epoch(s) within the horizon ({} re-seed edge(s)); {} release(s){}.",
                  hard ? "hard" : "birth_prior", C.rxgf_records, C.rxgf_carried,
                  hard ? fmt::format("{} hard row(s) placed (weight {:.0e})", C.rxgf_hard_rows,
                                     kRxGfHardWeight)
                       : fmt::format("{} prior row(s) folded, {} refold(s) avoided",
                                     C.rxgf_prior_rows, C.rxgf_carried),
                  C.rxgf_place_birth, C.rxgf_place_return, kRxCbMaxGapS, C.rxgf_reseed_uncarried,
                  C.rxgf_reseed_edges, C.rxgf_releases,
                  hard ? fmt::format("; largest |carried target| {:.3e} m", C.rxgf_max_abs_target)
                       : std::string());
        if (C.rxgf_records == 0)
            log->warn("Network (RX_GF_DATUM): ARMED but no receiver DCB column was seen over the "
                      "whole run: the key is inert.");
    }
    // H-wire census σ̂₀ (network.h_sigma0_prefit_census): run-end line, printed only when armed.
    // A census-fed wire whose pool is empty on every epoch ships the 0.0000 sentinel on
    // every record while its configuration reads as armed; the count of epochs with a
    // usable value is what shows it.
    if (config_.networkHSigma0PrefitCensus()) {
        if (ctx.counters.h_sig0_census_nonzero == 0)
            log->warn("Network (H-rider census σ̂₀): ARMED but NO epoch ever produced a "
                      "usable pooled σ̂₀ — the H wire carried the 0.0000 'unavailable' "
                      "sentinel all run (empty pool: check the class mask '{}' against "
                      "the classified row population; standing invariant #4).",
                      config_.networkHSigma0Classes());
        else
            log->info("Network (H-rider census σ̂₀): pooled prefit σ̂₀ on the H wire for "
                      "{} epoch(s) (classes '{}'; hsig=pc advertised on the S contract; "
                      "last value {:.4f}).  The A4 withhold ceiling still read "
                      "sigma0_adapt, unchanged.",
                      ctx.counters.h_sig0_census_nonzero, config_.networkHSigma0Classes(),
                      ctx.carry.ep_h_sigma0_census);
    }
    return 0;
}

// ---- End of the run-end reports ----

} // namespace GnssProcessor
