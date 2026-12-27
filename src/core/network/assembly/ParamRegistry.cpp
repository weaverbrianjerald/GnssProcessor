/**
 * @file ParamRegistry.cpp
 * @brief The network parameter registry (see ParamRegistry.hpp).
 */
#include "network/assembly/ParamRegistry.hpp"

#include "network/state/RunContext.hpp"     // NetworkKnobs
#include "config/GnssConfig.hpp"
#include "network/assembly/Responses.hpp"   // the declared response sites
#include "network/driver/RunTypes.hpp"    // kRxCbMaxGapS

#include <fmt/format.h>

#include <cmath>
#include <limits>
#include <stdexcept>

// The run-end reports at the end of this file:
#include "network/runend/RunEnd.hpp"
#include <map>
#include <memory>
#include <spdlog/spdlog.h>

namespace GnssProcessor {

namespace {

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

/// The route of a border key: the dense information block when C1 is armed, else the
/// diagonal D2 prior.
ParamRoute borderRoute(const NetworkKnobs& k) {
    return k.fullcov_on ? ParamRoute::DenseBorder : ParamRoute::DiagonalBorder;
}

/// The route of a carried local column that is not in the whitened block: a conditional
/// coupling row with the border when the conditional coupling is armed, else a diagonal station prior.
ParamRoute localRowRoute(const NetworkKnobs& k) {
    return k.carry_cpl_cond ? ParamRoute::ConditionalRow : ParamRoute::DiagonalStationPrior;
}

std::string num(double v) {
    return std::isfinite(v) ? fmt::format("{:.3g}", v) : std::string("-");
}

std::string jnum(double v) {
    return std::isfinite(v) ? fmt::format("{:.17g}", v) : std::string("null");
}

} // namespace

NetworkParamKind paramKindOf(SharedParamKind kind) {
    switch (kind) {
        case SharedParamKind::Clock:     return NetworkParamKind::SatClock;
        case SharedParamKind::PhaseBias: return NetworkParamKind::SatPhaseBias;
        case SharedParamKind::CodeBias:  return NetworkParamKind::SatCodeBias;
        case SharedParamKind::VtecSh:    return NetworkParamKind::VtecSh;
    }
    return NetworkParamKind::SatClock;
}

const char* paramQRuleName(ParamQRule rule) {
    switch (rule) {
        case ParamQRule::None:                return "none";
        case ParamQRule::RandomWalk:          return "rw";
        case ParamQRule::RandomWalkPerDegree: return "rw_per_degree";
        case ParamQRule::AnchorElapsed:       return "anchor_elapsed";
        case ParamQRule::RandomWalkPerEpoch:  return "rw_per_epoch";
        case ParamQRule::GaussMarkov:         return "gauss_markov";
    }
    return "?";
}

const char* paramRouteName(ParamRoute route) {
    switch (route) {
        case ParamRoute::NotCarried:           return "not_carried";
        case ParamRoute::DenseBorder:          return "dense_border";
        case ParamRoute::DiagonalBorder:       return "diagonal_border";
        case ParamRoute::LocalBlock:           return "local_block";
        case ParamRoute::ConditionalRow:       return "conditional_row";
        case ParamRoute::DiagonalStationPrior: return "diagonal_station_prior";
        case ParamRoute::PriorRow:             return "prior_row";
    }
    return "?";
}

NetworkParamRegistry NetworkParamRegistry::build(const NetworkKnobs& k, const GnssConfig& config) {
    NetworkParamRegistry r;
    auto set = [&](NetworkParamKind kind, ParamSpec s) {
        s.kind = kind;
        s.name = paramKindName(kind);
        r.specs_[static_cast<std::size_t>(kind)] = std::move(s);
    };

    // --- Border kinds: carried whenever estimated (D2 / C1); the code bias and the SH field have their own keys. ---
    {
        ParamSpec s;
        s.estimated = s.carried = true;
        s.q = k.q_clock;
        s.q_rule = k.cta_on ? ParamQRule::AnchorElapsed : ParamQRule::RandomWalk;
        if (k.cta_on) s.q_anchored = k.cta_q;
        s.var_floor_m2 = k.cta_on ? k.cta_var_floor : 0.0;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = kNaN;   // a border kind: a departed column is READMIT's park, not a prune
        s.route = borderRoute(k);
        s.source = "filter.process_noise.sat_clock_q";
        if (k.cta_on)
            s.source += "; anchored at network.clock_anchor_q, floor network.clock_anchor_var_floor_m2";
        if (!k.cta_q_classes.empty())
            s.source += "; anchored rate by satellite where network.clock_anchor_q_classes names one";
        if (k.clk_model_on)
            s.source += "; network.clock_model: the two-state oscillator carries the clock, "
                        "not this fold";
        set(NetworkParamKind::SatClock, std::move(s));
    }
    {
        ParamSpec s;
        s.estimated = s.carried = true;
        s.q = k.q_pb;
        s.q_rule = ParamQRule::RandomWalk;
        s.var_floor_m2 = k.pb_var_floor;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = kNaN;
        s.route = borderRoute(k);
        s.source = "filter.process_noise.sat_phase_bias_q; floor network.shared_carry_var_floor_pb_m2";
        set(NetworkParamKind::SatPhaseBias, std::move(s));
    }
    {
        ParamSpec s;
        s.estimated = s.carried = config.estimateNetworkSatCodeBias();
        s.q = k.q_cb;
        s.q_rule = s.carried ? ParamQRule::RandomWalk : ParamQRule::None;
        s.var_floor_m2 = k.cb_var_floor;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = kNaN;
        s.route = s.carried ? borderRoute(k) : ParamRoute::NotCarried;
        s.source = "filter.process_noise.sat_code_bias_q; floor network.shared_carry_var_floor_cb_m2; "
                   "network.estimate_sat_code_bias";
        set(NetworkParamKind::SatCodeBias, std::move(s));
    }
    {
        ParamSpec s;
        s.estimated = s.carried = config.estimateNetworkIonoSh();
        s.q = config.getGlobalVtecShConfig().q_per_degree;
        s.q_units = "TECU^2/s";
        s.q_rule = s.carried ? ParamQRule::RandomWalkPerDegree : ParamQRule::None;
        s.var_floor_m2 = 0.0;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = kNaN;
        s.route = s.carried ? ParamRoute::DiagonalBorder : ParamRoute::NotCarried;
        s.source = "estimation.global_vtec_sh.q_per_degree; network.estimate_iono_sh";
        set(NetworkParamKind::VtecSh, std::move(s));
    }

    // --- Station-local kinds. ---
    {
        ParamSpec s;
        s.estimated = true;
        s.carried = k.pl_on && !k.carry_invariant;
        s.q = k.pl_q_amb;
        s.q_rule = s.carried ? ParamQRule::RandomWalk : ParamQRule::None;
        s.var_floor_m2 = k.pl_var_floor;
        s.birth_var_m2 = k.amb_birth_var_floor;
        // Phase 3b: the gap prune's horizon (and the leveling vehicle's inject
        // skip's), the knob snapshot's double whether or not the kind is carried.
        s.gap_horizon_s = k.pl_max_gap_s;
        if (!s.carried)
            s.route = ParamRoute::NotCarried;
        else if (k.pl_local_block && k.carry_cpl_cond)
            s.route = ParamRoute::LocalBlock;
        else
            s.route = localRowRoute(k);
        s.source = "network.phase_leveling_q_amb; floor network.phase_leveling_var_floor_m2; "
                   "birth network.amb_float_birth_var_m2; gap network.phase_leveling_max_gap_s";
        if (k.carry_invariant)
            s.source += "; network.carry_invariant: the invariant DD carry, not this route";
        set(NetworkParamKind::Ambiguity, std::move(s));
    }
    {
        ParamSpec s;
        s.estimated = true;
        s.carried = k.zwd_on;
        s.q = k.zwd_q;
        s.q_rule = s.carried ? ParamQRule::RandomWalk : ParamQRule::None;
        s.var_floor_m2 = 0.0;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = k.pl_max_gap_s;   // the ZWD carry rides the leveling carry's horizon
        s.route = !s.carried ? ParamRoute::NotCarried
                : k.zwd_in_block ? ParamRoute::LocalBlock : localRowRoute(k);
        s.source = "network.zwd_carry_q; network.carry_zwd, network.carry_zwd_in_block; "
                   "gap network.phase_leveling_max_gap_s";
        set(NetworkParamKind::Zwd, std::move(s));
    }
    {
        // The horizon declared here is the in-block carry's; its prune reads it.
        ParamSpec s;
        s.estimated = true;
        s.carried = k.iono_blk;
        if (k.iono_blk) {
            s.q = k.iono_blk_q_m2;
            s.q_units = "m^2/epoch";
            s.q_rule = ParamQRule::RandomWalkPerEpoch;
            s.var_floor_m2 = 0.0;
            s.gap_horizon_s = k.iono_blk_max_gap_s;
            s.route = ParamRoute::LocalBlock;
            s.source = "network.carry_iono_in_block_q_m2 (L1 slant delay); "
                       "gap network.carry_iono_in_block_max_gap_s";
        } else {
            s.q = 0.0;
            s.q_rule = ParamQRule::None;
            s.var_floor_m2 = 0.0;
            s.gap_horizon_s = kNaN;
            s.route = ParamRoute::NotCarried;
            s.source = "network.carry_iono_in_block (off)";
        }
        s.birth_var_m2 = kNaN;
        set(NetworkParamKind::SlantIono, std::move(s));
    }
    {
        ParamSpec s;
        s.estimated = true;
        s.carried = k.rxclk_blk;
        s.q = k.rxclk_q_m2;
        s.q_units = "m^2/epoch";
        s.q_rule = s.carried ? ParamQRule::RandomWalkPerEpoch : ParamQRule::None;
        s.var_floor_m2 = 0.0;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = k.rxclk_max_gap_s;
        s.route = s.carried ? ParamRoute::LocalBlock : ParamRoute::NotCarried;
        s.source = "network.carry_rx_clock_q_m2; network.carry_rx_clock_in_block; "
                   "gap network.carry_rx_clock_max_gap_s";
        set(NetworkParamKind::RxClock, std::move(s));
    }
    {
        ParamSpec s;
        s.estimated = k.phase_datum_eq34;
        s.carried = k.phase_datum_eq34 && !k.carry_invariant && k.eq34_rpb_q > 0.0;
        s.q = k.eq34_rpb_q;
        s.q_rule = s.carried ? ParamQRule::RandomWalk : ParamQRule::None;
        s.var_floor_m2 = 0.0;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = k.pl_max_gap_s;   // the RPB carry rides the leveling carry's horizon
        s.route = !s.carried ? ParamRoute::NotCarried
                : k.rpb_blk_on ? ParamRoute::LocalBlock : ParamRoute::PriorRow;
        s.source = "network.phase_datum_eq34_rpb_q_m2s; network.phase_datum_eq34, "
                   "network.phase_datum_eq34_rpb_in_block; gap network.phase_leveling_max_gap_s";
        set(NetworkParamKind::RxPhaseBias, std::move(s));
    }
    {
        ParamSpec s;
        s.estimated = true;
        s.carried = k.rx_cb_on;
        s.q = k.rx_cb_q;
        s.q_rule = s.carried ? ParamQRule::RandomWalk : ParamQRule::None;
        s.var_floor_m2 = 0.0;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = kRxCbMaxGapS;   // a constant (SPEC_rx_cb_carry section 3), not a knob
        s.route = !s.carried ? ParamRoute::NotCarried
                : k.rxcb_blk ? ParamRoute::LocalBlock : ParamRoute::DiagonalStationPrior;
        s.source = "network.rx_cb_carry_q; network.carry_rx_code_bias, "
                   "network.carry_rx_code_bias_in_block; gap kRxCbMaxGapS (fixed)";
        if (k.rx_ebd_q > 0.0) s.source += "; the IFB columns' q: network.rx_extra_band_delay_q";
        set(NetworkParamKind::RxCodeBias, std::move(s));
    }
    {
        // The registry's first new kind.  q is the stationary variance at the
        // zenith; the elevation law and the time constant complete the model.
        ParamSpec s;
        s.estimated = s.carried = k.pc_on;
        s.q = k.pc_sigma_zen * k.pc_sigma_zen;
        s.q_units = "m^2";
        s.q_rule = k.pc_on ? ParamQRule::GaussMarkov : ParamQRule::None;
        s.tau_s = k.pc_on ? k.pc_tau_s : kNaN;
        s.var_floor_m2 = 0.0;
        s.birth_var_m2 = k.pc_on ? s.q : kNaN;
        s.gap_horizon_s = k.pc_max_gap_s;
        s.route = k.pc_on ? ParamRoute::LocalBlock : ParamRoute::NotCarried;
        s.source = "network.phase_colour_sigma_zen_m, network.phase_colour_tau_s; sigma(e) = "
                   "sigma_zen / sin(max(e, network.phase_colour_elev_floor_deg)); "
                   "network.phase_colour_state; gap network.phase_colour_max_gap_s";
        set(NetworkParamKind::PhaseColour, std::move(s));
    }
    {
        // The station coordinates are slots of every station's parameter set
        // that networkSplitStation keeps out of the local block (the network holds
        // each station at its roster coordinate; the split's linearity guard throws if one
        // reaches A_r).  Declared here so the parameter inventory's Pinned instances have
        // a kind; nothing about the solve is read from this entry.
        //
        // With network.station_position_prior the coordinate slots become local columns of the
        // station's block, east, north and up offsets about the roster coordinate, carried in
        // the block (network/carry/StationPositionPrior).  The q and birth stated are the
        // horizontal axes'; up has its own (the source names both).  A position outlives a data
        // gap, so the carry has no horizon: the gap adds q times its length.
        ParamSpec s;
        s.estimated = s.carried = k.pos_prior_on;
        s.q = k.pos_prior_on ? k.pos_q_h : 0.0;
        s.q_units = "m^2/s";
        s.q_rule = k.pos_prior_on ? ParamQRule::RandomWalk : ParamQRule::None;
        s.var_floor_m2 = 0.0;
        s.birth_var_m2 = k.pos_prior_on ? k.pos_sigma_h_m * k.pos_sigma_h_m : kNaN;
        s.gap_horizon_s = k.pos_prior_on ? std::numeric_limits<double>::infinity() : kNaN;
        s.route = k.pos_prior_on ? ParamRoute::LocalBlock : ParamRoute::NotCarried;
        s.source = k.pos_prior_on
            ? "network.station_position_prior: east, north, up offsets in the station block; birth "
              "network.station_position_sigma_h_m, network.station_position_sigma_u_m (0: up held); q "
              "network.station_position_q_h_m2_s, network.station_position_q_u_m2_s; no gap horizon; frame "
              "network.station_position_frame"
            : "held at the roster coordinate (networkSplitStation; network.station_marker_to_arp "
              "reduces it to the antenna reference point)";
        if (k.pos_prior_on && !k.pos_sigma_by_station.empty())
            s.source += "; own birth sigmas at " + std::to_string(k.pos_sigma_by_station.size())
                        + " station(s), out of the frame condition (network.station_position_sigma_by_station)";
        set(NetworkParamKind::RxPosition, std::move(s));
    }
    {
        // The troposphere gradients: two local columns per station, estimated afresh every
        // epoch (uncarried, unlike the goldens' wet delay) under a zero-mean prior row each.
        ParamSpec s;
        s.estimated = k.tgrad_on;
        s.carried = false;
        s.q = 0.0;
        s.q_rule = ParamQRule::None;
        s.var_floor_m2 = 0.0;
        s.birth_var_m2 = kNaN;
        s.gap_horizon_s = kNaN;
        s.route = ParamRoute::NotCarried;
        s.source = "network.estimate_tropo_gradients (uncarried; a zero-mean prior row per "
                   "column and epoch, network.tropo_gradient_prior_sigma_m; the single-receiver "
                   "flag estimation.estimate_tropo_gradients sets the consumer's layout)";
        set(NetworkParamKind::TropoGradient, std::move(s));
    }

    // Phase 3a: the responses armed per kind and event.  A declared response site
    // (network/assembly/Responses.hpp) whose own gate holds on this snapshot contributes its
    // policy to its kind's event; an armed datum mechanism contributes
    // Stransform to the handover of every kind whose carried value it moves (a border kind
    // through prev_carry, a station-local kind through its value site, the owed value sites
    // included under network.carry_rebase_complete).
    for (int i = 0; i < kResponseSites; ++i) {
        const auto site = static_cast<ResponseSite>(i);
        if (!responseSiteArmed(site, k, config)) continue;
        const ResponseSiteSpec& rs = responseSiteSpec(site);
        r.specs_[static_cast<std::size_t>(rs.kind)].on[static_cast<std::size_t>(rs.event)] |=
            responsePolicyBit(rs.policy);
    }
    const auto onHandover = [&](NetworkParamKind kind) -> std::uint32_t& {
        return r.specs_[static_cast<std::size_t>(kind)]
            .on[static_cast<std::size_t>(ParamEvent::Handover)];
    };
    for (int m = 0; m < kCarryMechanisms; ++m) {
        const auto mech = static_cast<CarryMechanism>(m);
        if (!carryMechanismArmed(mech, k, config)) continue;
        const std::uint32_t border = carryMechanismBorderKinds(mech, k);
        for (int b = 0; b < 4; ++b)
            if (border & (std::uint32_t{1} << b))
                onHandover(paramKindOf(static_cast<SharedParamKind>(b))) |=
                    responsePolicyBit(ResponsePolicy::Stransform);
        for (int c = 0; c < kCarrySites; ++c) {
            NetworkParamKind lk;
            if (carryMechanismMoves(mech, static_cast<CarrySite>(c), k.rebase_complete)
                && carrySiteLocalKind(static_cast<CarrySite>(c), lk))
                onHandover(lk) |= responsePolicyBit(ResponsePolicy::Stransform);
        }
    }
    return r;
}

static std::string paramPolicyList(std::uint32_t mask, const char* sep) {
    std::string out;
    for (std::size_t p = 0; p < kResponsePolicies; ++p)
        if (mask & (std::uint32_t{1} << p))
            out += fmt::format("{}{}", out.empty() ? "" : sep,
                               responsePolicyName(static_cast<ResponsePolicy>(p)));
    return out;
}

std::vector<std::string> NetworkParamRegistry::responseTable() const {
    std::vector<std::string> out;
    for (const auto& s : specs_) {
        std::string line = fmt::format("{:<15}", s.name);
        bool any = false;
        for (std::size_t e = 0; e < kParamEvents; ++e) {
            if (!s.on[e]) continue;
            line += fmt::format("{}{}: {}", any ? "; " : " ",
                                paramEventName(static_cast<ParamEvent>(e)),
                                paramPolicyList(s.on[e], "+"));
            any = true;
        }
        if (!any) line += " none";
        out.push_back(std::move(line));
    }
    return out;
}

double NetworkParamRegistry::q(SharedParamKind kind) const {
    return spec(paramKindOf(kind)).q;
}

std::vector<std::string> NetworkParamRegistry::modelTable() const {
    std::vector<std::string> out;
    out.push_back(fmt::format("{:<15} {:>3} {:>3} {:>10} {:<9} {:<14} {:>10} {:>6} {:>9} {:>9} {:>7} {:<22} {}",
                              "kind", "est", "car", "q", "units", "q_rule", "q_anchored",
                              "tau_s", "floor_m2", "birth_m2", "gap_s", "route", "source"));
    for (const auto& s : specs_) {
        out.push_back(fmt::format("{:<15} {:>3} {:>3} {:>10} {:<9} {:<14} {:>10} {:>6} {:>9} {:>9} {:>7} {:<22} {}",
                                  s.name, s.estimated ? "yes" : "no", s.carried ? "yes" : "no",
                                  num(s.q), s.q_units, paramQRuleName(s.q_rule),
                                  num(s.q_anchored), num(s.tau_s), num(s.var_floor_m2),
                                  num(s.birth_var_m2), num(s.gap_horizon_s),
                                  paramRouteName(s.route), s.source));
    }
    return out;
}

std::string NetworkParamRegistry::modelJson() const {
    auto esc = [](const std::string& v) {
        std::string o;
        o.reserve(v.size() + 4);
        for (char c : v) {
            if (c == '\\' || c == '"') o.push_back('\\');
            o.push_back(c);
        }
        return o;
    };
    std::string j = "{\"record\":\"param_model\",\"kinds\":[";
    for (std::size_t i = 0; i < specs_.size(); ++i) {
        const auto& s = specs_[i];
        j += fmt::format("{}{{\"kind\":\"{}\",\"estimated\":{},\"carried\":{},\"q\":{},"
                         "\"q_units\":\"{}\",\"q_rule\":\"{}\",\"q_anchored\":{},\"tau_s\":{},"
                         "\"var_floor_m2\":{},\"birth_var_m2\":{},\"gap_horizon_s\":{},"
                         "\"route\":\"{}\",\"source\":\"{}\",\"on\":{{",
                         i ? "," : "", s.name, s.estimated ? "true" : "false",
                         s.carried ? "true" : "false", jnum(s.q), s.q_units,
                         paramQRuleName(s.q_rule), jnum(s.q_anchored), jnum(s.tau_s),
                         jnum(s.var_floor_m2), jnum(s.birth_var_m2), jnum(s.gap_horizon_s),
                         paramRouteName(s.route), esc(s.source));
        // Phase 3a: the armed response policies per event.
        for (std::size_t e = 0; e < kParamEvents; ++e) {
            std::string list;
            for (std::size_t p = 0; p < kResponsePolicies; ++p)
                if (s.on[e] & (std::uint32_t{1} << p))
                    list += fmt::format("{}\"{}\"", list.empty() ? "" : ",",
                                        responsePolicyName(static_cast<ResponsePolicy>(p)));
            j += fmt::format("{}\"{}\":[{}]", e ? "," : "",
                             paramEventName(static_cast<ParamEvent>(e)), list);
        }
        j += "}}";
    }
    j += "]}";
    return j;
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

// Run-end report: the parameter model as armed.
int networkParamModelRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // The parameter model as armed, run-end tail: the registry's table again, then the
    // carried instances of each kind but the phase colour and the station position, counted
    // from the border carry and the entity tables that hold them.
    std::map<SharedParamKind, long long> nb;
    for (const CarryPrior& cp : ctx.carry.prev_carry) ++nb[cp.kind];
    for (const auto& line : ctx.params.modelTable())
        log->info("Network (param model, run end): {}", line);
    // The diagonal slant-iono vehicle holds no state (its count is the constant 0 in the
    // text); the line keeps its wording.
    log->info("Network (param model, run end): carried instances: sat_clock {}, "
              "sat_phase_bias {}, sat_code_bias {}, vtec_sh {}, ambiguity {}, zwd {}, "
              "slant_iono 0 (diagonal) + {} (in block), rx_clock {}, rx_phase_bias {}, "
              "rx_code_bias {}",
              nb[SharedParamKind::Clock], nb[SharedParamKind::PhaseBias],
              nb[SharedParamKind::CodeBias], nb[SharedParamKind::VtecSh],
              net::present(ctx.entities.arcs, &net::ArcState::amb),
              net::present(ctx.entities.stations, &net::StationState::zwd),
              net::present(ctx.entities.los, &net::LosState::iono_blk),
              net::present(ctx.entities.stations, &net::StationState::signals,
                           &net::StationSignalState::rx_clk),
              net::present(ctx.entities.stations, &net::StationState::signals,
                           &net::StationSignalState::rpb),
              net::present(ctx.entities.stations, &net::StationState::signals,
                           &net::StationSignalState::rx_cb));
    return 0;
}

// ---- End of the run-end reports ----

} // namespace GnssProcessor
