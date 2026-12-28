/**
 * @file RealTimeEngineCarry.cpp
 * @brief The user's cadence and its 1 s carry (network.closed_loop.cadence, card U1S).
 *
 * Under "every_epoch" (the default) submitObservationEpoch is processEpoch, after a guard that warns once when the
 * observations come faster than the network's interval.  Under "network_epochs" the filter and every gate run only
 * at the network's epochs, on the epoch with the loss-of-lock flags of the seconds in between OR-ed in
 * (ObsEpochBuffer); between them the carry gives the position from the ionosphere-free phase differenced against the
 * last update (PhaseCarry.hpp).  The carry evaluates the filter's own model functions at both ends with the store as
 * it stands, and never touches the filter, its state or the wind-up accumulator.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/Constants.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/UserCarryConfig.hpp"
#include "logging/TraceFile.hpp"
#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"   // the wire's wander term on the clock record

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>

namespace GnssProcessor {

namespace {

    /// Seconds within which an observation time is a network epoch.
    constexpr double kEpochTol = 0.25;

    /// The SSR age window of the carry's model (GnssCorrections::ScopedSsrAgeWindowFloor): unbounded.  Both ends of a
    /// carried second are modelled with the store as it stands now, so they read the same newest record, and the
    /// difference cancels that record's error at any age.  A bounded window drops the record at the current end and
    /// keeps it at the anchor end once its age passes the bound between them: past processing.ssr_max_age_s (30 s)
    /// within a span.  The span itself stays bounded by outage_after_s.
    double carrySsrWindow() { return std::numeric_limits<double>::infinity(); }

    /// The code twin of a phase code ("L2W" -> "C2W"): same band, so the same antenna offsets and variations, and
    /// no wind-up in the antenna model.
    std::string codeTwin(const std::string& phase) {
        std::string c = phase;
        if (!c.empty()) c[0] = 'C';
        return c;
    }

    double value(const RinexObservation& o, const std::string& code) {
        const auto it = o.measurements.find(code);
        return it != o.measurements.end() ? it->second : 0.0;
    }

    int flag(const RinexObservation& o, const std::string& code) {
        const auto it = o.lli_flags.find(code);
        return it != o.lli_flags.end() ? it->second : 0;
    }

    double wrapPi(double a) {
        constexpr double kTwoPi = 2.0 * Constants::PI;
        return a - kTwoPi * std::round(a / kTwoPi);
    }

    char systemLetter(System s) { return s == System::Galileo ? 'E' : s == System::GPS ? 'G' : '?'; }

    template <typename T>
    std::string joined(const std::vector<T>& v, const char* sep) {
        std::string out;
        for (std::size_t i = 0; i < v.size(); ++i) {
            if (i) out += sep;
            out += fmt::format("{}", v[i]);
        }
        return out;
    }

}  // namespace

// ---------------------------------------------------------------------------
// Setup and the entry
// ---------------------------------------------------------------------------

void RealTimeEngine::initCarry_() {
    cadence_.config = config_.getNetworkConfig().closed_loop.carry;
    if (!cadence_.config) cadence_.config = std::make_shared<const UserCarryConfig>();
    if (!cadence_.config->atNetworkEpochs()) return;
    if (config_.enableObsSsrSync())
        throw std::runtime_error("network.closed_loop.cadence \"network_epochs\" with processing.enable_obs_ssr_sync: "
                                 "the observation-SSR hold re-times epochs the cadence must keep; arm one of the two");
    std::error_code ec;
    const std::filesystem::path log_dir{ "logs" };
    std::filesystem::create_directories(log_dir, ec);
    const auto log = log_manager_.getLogger("rt_engine");
    openTraceFile(carry_.trace, log_dir / "closed_loop_carry.csv", *log,
                  "Real-time engine: failed to open the carry's trace", kCarryTraceHeader);
    if (cadence_.config->trace_spans)
        openTraceFile(carry_.span_trace, log_dir / "closed_loop_carry_spans.csv", *log,
                      "Real-time engine: failed to open the carry's span trace", kCarrySpanTraceHeader);
    log->info(
        "User cadence: the filter runs at the network epochs (every {:.0f} s); the 1 s carry gives the seconds between "
        "(residual bound {:.1f}, outage after {:.0f} s, geometry-free bound by elevation {} m, a satellite kept over "
        "a gap up to {:.0f} s at {:.2f} times that bound){}",
        cadence_.config->network_interval_s, cadence_.config->residual_k, cadence_.config->outage_after_s,
        joined(cadence_.config->gf_max_m, "/"), cadence_.config->gap_bridge_max_s, cadence_.config->gf_bridge_factor,
        cadence_.config->trace_spans ? "; spans traced" : "");
    if (cadence_.config->clock_each_second)
        log_manager_.getLogger("rt_engine")->info(
            "User carry: the satellite clocks of every second (network.closed_loop.carry.clock_each_second): within one "
            "network solve the carry follows each clock's motion since the anchor, a whole system or none.");
}

bool RealTimeEngine::cadenceAtNetworkEpochs() const {
    return cadence_.config && cadence_.config->atNetworkEpochs();
}

bool RealTimeEngine::isNetworkEpoch_(const GnssTime& t) const {
    return isNetworkEpochTow(t.tow, cadence_.config ? cadence_.config->network_interval_s : 30.0, kEpochTol);
}

void RealTimeEngine::cadenceGuard_(const std::vector<RinexObservation>& obs) {
    if (cadence_.guard_warned || obs.empty()) return;
    const double t = TimeUtils::continuousGpsSeconds(obs.front().time);
    const double iv = cadence_.config ? cadence_.config->network_interval_s : 30.0;
    if (cadence_.guard_prev_s >= 0.0) {
        const double dt = t - cadence_.guard_prev_s;
        if (dt > 0.0 && dt < iv - 0.5) {
            cadence_.guard_warned = true;
            log_manager_.getLogger("rt_engine")->warn(
                "Observations every {:.1f} s, faster than the network's interval of {:.0f} s, with the filter at every "
                "epoch (network.closed_loop.cadence \"every_epoch\"): the stated accuracy is not valid here. Measured "
                "on COVL at 1 s: the float's NEES 14 times that of the same receiver at 30 s, 238 minutes beyond "
                "three sigmas in 14 h (USER_AT_ONE_SECOND_SPEC.md section 6). The cadence \"network_epochs\" runs the "
                "filter at the network's epochs and carries the seconds between.",
                dt, iv);
        }
    }
    cadence_.guard_prev_s = t;
}

RealTimeEngine::CadenceStep RealTimeEngine::submitObservationEpoch(const std::vector<RinexObservation>& obs) {
    clearFixingReadout_();
    if (!cadenceAtNetworkEpochs()) {
        cadenceGuard_(obs);
        return processEpoch(obs) ? CadenceStep::Update : CadenceStep::UpdateRefused;
    }
    if (obs.empty()) return CadenceStep::Carried;
    ++carry_.counters.seconds;
    cadence_.buffer.push(obs);
    CarryOutputRow exits;
    carryContinuity_(obs, exits);

    const GnssTime t = obs.front().time;
    CadenceStep step = CadenceStep::Carried;
    if (isNetworkEpoch_(t)) {
        const auto taken = cadence_.buffer.takeNetworkEpoch(t, kEpochTol);
        const bool ok = taken && processEpoch(*taken);
        step = ok ? CadenceStep::Update : CadenceStep::UpdateRefused;
        if (ok) {
            ++carry_.counters.updates;
            if (cadence_.config->trace_spans) carrySpans_(*taken);
            carryAnchor_(*taken);
        } else {
            ++carry_.counters.update_refused;
        }
    } else {
        cadence_.buffer.trim(cadenceBufferKeep_());
    }
    carry_.counters.exit_lli += exits.out_lli;
    carry_.counters.exit_gap += exits.out_gap;
    carry_.counters.exit_gf += exits.out_gf;
    carryWrite_(obs, step, exits);
    return step;
}

RealTimeEngine::CadenceStep RealTimeEngine::skipNetworkEpoch(const std::vector<RinexObservation>& obs) {
    if (!cadenceAtNetworkEpochs()) return CadenceStep::UpdateRefused;
    if (obs.empty()) return CadenceStep::Carried;
    ++carry_.counters.seconds;
    cadence_.buffer.push(obs);
    CarryOutputRow exits;
    carryContinuity_(obs, exits);
    cadence_.buffer.skipNetworkEpoch(obs.front().time, kEpochTol);
    carry_.counters.exit_lli += exits.out_lli;
    carry_.counters.exit_gap += exits.out_gap;
    carry_.counters.exit_gf += exits.out_gf;
    carryWrite_(obs, CadenceStep::Carried, exits);
    return CadenceStep::Carried;
}

void RealTimeEngine::bufferOutsideWindow(const std::vector<RinexObservation>& obs) {
    if (!cadenceAtNetworkEpochs() || obs.empty()) return;
    cadence_.buffer.push(obs);
    const GnssTime t = obs.front().time;
    if (isNetworkEpoch_(t)) (void)cadence_.buffer.takeNetworkEpoch(t, kEpochTol);
    else cadence_.buffer.trim(cadenceBufferKeep_());
}

double RealTimeEngine::cadenceBufferKeep_() const {
    const double wait = config_.getNetworkConfig().closed_loop.epoch_wait_s;
    return std::max(cadence_.config->outage_after_s, wait) + cadence_.config->network_interval_s;
}

RealTimeEngine::CadenceStep RealTimeEngine::carryObservationEpoch(const std::vector<RinexObservation>& obs) {
    if (!cadenceAtNetworkEpochs()) return CadenceStep::UpdateRefused;
    if (obs.empty()) return CadenceStep::Carried;
    ++carry_.counters.seconds;
    cadence_.buffer.push(obs);
    CarryOutputRow exits;
    carryContinuity_(obs, exits);
    cadence_.buffer.trim(cadenceBufferKeep_());
    carry_.counters.exit_lli += exits.out_lli;
    carry_.counters.exit_gap += exits.out_gap;
    carry_.counters.exit_gf += exits.out_gf;
    carryWrite_(obs, CadenceStep::Carried, exits);
    return CadenceStep::Carried;
}

RealTimeEngine::CadenceStep RealTimeEngine::updateNetworkEpoch(const GnssTime& t_n) {
    clearFixingReadout_();
    if (!cadenceAtNetworkEpochs()) return CadenceStep::UpdateRefused;
    const auto taken = cadence_.buffer.takeNetworkEpoch(t_n, kEpochTol);
    if (!taken || taken->empty() || !processEpoch(*taken)) {
        ++carry_.counters.update_refused;
        return CadenceStep::UpdateRefused;
    }
    carryLateUpdate_(*taken);
    return CadenceStep::Update;
}

void RealTimeEngine::carryLateUpdate_(const std::vector<RinexObservation>& epoch) {
    if (!cadenceAtNetworkEpochs() || epoch.empty()) return;
    ++carry_.counters.updates;
    ++carry_.counters.late_updates;
    if (cadence_.config->trace_spans) carrySpans_(epoch);
    carryAnchor_(epoch);
    const double late_s = std::max(0.0, carry_.cont.prev_t_s - TimeUtils::continuousGpsSeconds(epoch.front().time));
    carryWrite_(epoch, CadenceStep::Update, CarryOutputRow{}, late_s);
}

void RealTimeEngine::skipNetworkEpochAt(const GnssTime& t_n) {
    if (!cadenceAtNetworkEpochs()) return;
    cadence_.buffer.skipNetworkEpoch(t_n, kEpochTol);
}

// ---------------------------------------------------------------------------
// Continuity: loss of lock, a missing second, the geometry-free step
// ---------------------------------------------------------------------------

void RealTimeEngine::carryContinuity_(const std::vector<RinexObservation>& obs, CarryOutputRow& row) {
    const double t_s = TimeUtils::continuousGpsSeconds(obs.front().time);
    const int mask = config_.getCycleSlipConfig().lli_slip_mask;
    const PppUtils& u = ppp_model_->pppUtils();
    std::vector<CarrySecond> seen;
    seen.reserve(obs.size());
    for (const auto& o : obs) {
        const auto [c1, c2] = carryPairCodes(o);
        if (c1.empty()) continue;
        CarrySecond s;
        s.satellite = o.satellite;
        s.gf_m = u.getWavelength(o.system, c1, o.satellite) * value(o, c1)
               - u.getWavelength(o.system, c2, o.satellite) * value(o, c2);
        s.lli = ((flag(o, c1) | flag(o, c2)) & mask) != 0;
        seen.push_back(std::move(s));
    }
    const long long bridged_before = carry_.cont.gap_bridged;
    const CarryContinuityStep step = carryContinuityStep(carry_.cont, *cadence_.config, t_s, seen);
    carry_.counters.gap_bridged += carry_.cont.gap_bridged - bridged_before;
    for (std::size_t k = 0; k < carry_.anchors.size(); ++k) {
        CarryAnchor& a = carry_.anchors[k];
        for (auto it = a.alive.begin(); it != a.alive.end();) {
            if (step.continuing.count(*it)) { ++it; continue; }
            if (k == 0) {
                const auto r = step.breaks.find(*it);
                const CarryBreak w = r != step.breaks.end() ? r->second : CarryBreak::Gap;
                if (w == CarryBreak::LossOfLock) ++row.out_lli;
                else if (w == CarryBreak::GeometryFree) ++row.out_gf;
                else ++row.out_gap;
            }
            it = a.alive.erase(it);
        }
    }
    if (carry_.step_old)
        for (auto it = carry_.step_old->alive.begin(); it != carry_.step_old->alive.end();)
            it = step.continuing.count(*it) ? std::next(it) : carry_.step_old->alive.erase(it);
}

// ---------------------------------------------------------------------------
// The model of one satellite at one end
// ---------------------------------------------------------------------------

/// The model terms of one satellite at one time and position that the carry differences.
struct RealTimeEngine::CarryModelValue {
    double          m_m{ 0.0 };            ///< The filter's model without wind-up, receiver clock and ambiguity (IF, m).
    double          wu_angle_rad{ 0.0 };   ///< The raw wind-up angle (0 when wind-up is off).
    double          elevation_deg{ 0.0 };
    Eigen::Vector3d los{ Eigen::Vector3d::Zero() };
    double          mf_w{ 0.0 };
};

bool RealTimeEngine::carryModel_(const RinexObservation& o, const CarryPair& p, const PppState& st,
                                 CarryModelValue& out) const {
    const Model::Geometry& g = ppp_model_->getGeometry();
    Eigen::Vector3d sat_pos, rx_pos, los, sat_vel;
    double el = 0, az = 0, range = 0, zhd = 0, sclk = 0, shap = 0, sag = 0, otl = 0, apl = 0, rel = 0, solid = 0;
    double mf_w = 0, mf_d = 0;
    bool broadcast_only = false;
    DropReason dr = DropReason::None;
    if (!g.computeSatelliteGeometry(o, st, sat_pos, rx_pos, el, az, los, range, zhd, sclk, shap, sag, otl, apl, rel,
                                    solid, mf_w, mf_d, sat_vel, broadcast_only, dr))
        return false;
    const Eigen::Vector3d sun = g.getCachedSunPosition();
    const Antenna& ant = ppp_model_->antenna();
    const std::string rx_type = rinex_parser_ ? rinex_parser_->getReceiverAntennaType() : std::string{};
    const bool skip_pco = config_.getRealTimeConfig().honor_ssr_reference_point && g.ssrOrbitApcApplied(o.satellite);
    const double ant1 = ant.getAntennaCorrection(o.satellite, codeTwin(p.sig1), o.system, rx_pos, sat_pos, sat_vel,
                                                 el, az, rx_type, o.time, sun, skip_pco);
    const double ant2 = ant.getAntennaCorrection(o.satellite, codeTwin(p.sig2), o.system, rx_pos, sat_pos, sat_vel,
                                                 el, az, rx_type, o.time, sun, skip_pco);
    if (!std::isfinite(ant1) || !std::isfinite(ant2)) return false;

    double angle = 0.0;
    if (config_.getModelCorrections().enable_phase_windup) {
        const auto law = ant.satelliteTurnLaw(o.system, o.satellite, o.time);
        if (!ppp_model_->getCorrections().rawWindUpAngle(o.satellite, o.system, rx_pos, sat_pos, sun, sat_vel,
                                                         config_.enableSunFrameCorrection(),
                                                         law ? &*law : nullptr, angle))
            return false;
    }

    constexpr double c = Constants::SPEED_OF_LIGHT;
    out.m_m = range - sclk * c - rel * c + zhd * mf_d + st.troposphere_zwd * mf_w + shap + otl + apl + solid
            + p.a1 * ant1 + p.a2 * ant2;
    out.wu_angle_rad = angle;
    out.elevation_deg = el;
    out.los = los;
    out.mf_w = mf_w;
    return std::isfinite(out.m_m);
}

// ---------------------------------------------------------------------------
// One carried position from an anchor
// ---------------------------------------------------------------------------

std::map<std::string, double> RealTimeEngine::carryClocks_(CarryAnchor& a,
                                                           const std::map<std::string, const RinexObservation*>& now,
                                                           std::map<std::string, CarryModelValue>& at_anchor, bool counted) {
    std::map<std::string, char> letters;
    std::map<std::string, CarryClock> clocks;
    for (const auto& [sat, value] : at_anchor) {
        letters[sat] = systemLetter(now.at(sat)->system);
        if (const auto rec = ssrStore().getClockRecord(sat)) clocks[sat] = carryClockOf(*rec);
    }
    const CarryClockMoves moves = carryClockMoves(a.clocks, clocks, letters, a.t_s);
    // The model holds the second's correction with a minus sign: with the shift it holds the anchor's.
    for (const auto& [sat, shift] : moves.shift_m) at_anchor.at(sat).m_m += shift;
    if (counted) {
        CarryCounters& c = carry_.counters;
        for (const auto& [sat, letter] : letters) {
            const bool own = moves.own.count(sat) != 0;
            ++(own ? c.clock_own : moves.shift_m.count(sat) ? c.clock_common : c.clock_default);
            const auto before = a.own_clock.find(sat);
            if (before != a.own_clock.end() && before->second != own) ++(own ? c.clock_back : c.clock_lost);
            a.own_clock[sat] = own;
        }
        c.clock_max_m = std::max(c.clock_max_m, moves.largest_m);
    }
    std::map<std::string, double> record_s;
    for (const std::string& sat : moves.own) record_s[sat] = clocks.at(sat).record_s;
    return record_s;
}

CarrySolution RealTimeEngine::carryFrom_(CarryAnchor& a, const std::vector<RinexObservation>& obs, Eigen::Vector3d& x,
                                         int& model_failed, std::vector<std::string>* exited) {
    const UserCarryConfig& cfg = *cadence_.config;
    const GnssCorrections::ScopedSsrAgeWindowFloor one_record(ppp_model_->getGeometry().getCorrections(),
                                                              carrySsrWindow());
    const double t_s = TimeUtils::continuousGpsSeconds(obs.front().time);
    const double dt = t_s - a.t_s;
    std::map<std::string, const RinexObservation*> now;
    for (const auto& o : obs) now[o.satellite] = &o;

    PppState st = ppp_state_;
    st.troposphere_zwd = a.zwd_m;
    st.position = a.x;

    // The anchor ends, at the anchor's position, with the store as it stands now.
    std::map<std::string, CarryModelValue> at_anchor;
    for (const auto& sat : a.alive) {
        if (!now.count(sat)) continue;
        CarryModelValue mv;
        if (!carryModel_(a.obs.at(sat), a.pairs.at(sat), st, mv)) { ++model_failed; continue; }
        at_anchor[sat] = mv;
    }
    std::map<std::string, double> own_clock_s;   // a satellite whose clock is the second's own: its record's epoch
    if (cfg.clock_each_second) own_clock_s = carryClocks_(a, now, at_anchor, /*counted=*/exited != nullptr);

    // The wire's wander term of each satellite (network.closed_loop.carry.wander_term), from the store as it stands
    // now, as the model above reads it.  Off: never read.
    std::map<std::string, double> wander;
    if (cfg.wander_term)
        for (const auto& kv : at_anchor) wander[kv.first] = ssrStore().getClockWander(kv.first);

    CarrySolution sol;
    Eigen::Vector3d x0 = a.has_last ? a.last_x : a.x;
    for (int it = 0; it < cfg.max_iterations; ++it) {
        st.position = x0;
        std::vector<CarryRow> rows;
        for (const auto& [sat, ma] : at_anchor) {
            const RinexObservation& ot = *now.at(sat);
            const RinexObservation& oa = a.obs.at(sat);
            const CarryPair& p = a.pairs.at(sat);
            CarryModelValue mt;
            if (!carryModel_(ot, p, st, mt)) { if (it == 0) ++model_failed; continue; }
            carry_.cont.elevation_deg[sat] = mt.elevation_deg;
            const double phi_t = p.a1 * p.lambda1 * value(ot, p.sig1) + p.a2 * p.lambda2 * value(ot, p.sig2);
            const double phi_a = p.a1 * p.lambda1 * value(oa, p.sig1) + p.a2 * p.lambda2 * value(oa, p.sig2);
            const double wu_m = (p.a1 * p.lambda1 + p.a2 * p.lambda2) * wrapPi(mt.wu_angle_rad - ma.wu_angle_rad)
                              / (2.0 * Constants::PI);
            CarryRow r;
            r.satellite = sat;
            r.system_letter = systemLetter(ot.system);
            r.y_m = (phi_t - phi_a) - (mt.m_m - ma.m_m) - wu_m;
            r.los = mt.los;
            r.elevation_deg = mt.elevation_deg;
            r.var_m2 = carryRowVariance(cfg, r.system_letter, mt.elevation_deg, std::abs(dt), a.time.tow, ot.time.tow);
            if (cfg.wander_term) {
                const auto w = wander.find(sat);
                const double wnd = w == wander.end() ? 0.0 : w->second;
                // The wander runs from the clock record in use: the anchor's, or the second's own.
                const auto own = own_clock_s.find(sat);
                const double span = own == own_clock_s.end() ? dt : std::min(dt, std::max(0.0, t_s - own->second));
                r.var_m2 += carryWanderVariance(cfg, wnd, span);
                if (it == 0) {
                    if (wnd > 0.0) {
                        ++carry_.counters.wander_rows;
                        if (wnd > cfg.wander_floor_m) ++carry_.counters.wander_rows_above;
                        carry_.counters.wander_last_m[sat] = wnd;
                    } else {
                        ++carry_.counters.wander_rows_none;
                    }
                    carry_.counters.wander_max_m = std::max(carry_.counters.wander_max_m, wnd);
                }
            }
            rows.push_back(std::move(r));
        }
        sol = solveCarry(rows, cfg.residual_k);
        if (!sol.ok) break;
        x0 += sol.dx;
        if (sol.dx.norm() < 1e-4) break;
    }
    x = x0;
    if (sol.ok) {
        a.last_x = x;
        a.has_last = true;
        for (const auto& sat : sol.dropped) {
            a.alive.erase(sat);
            if (exited) exited->push_back(sat);
        }
    }
    return sol;
}

// ---------------------------------------------------------------------------
// Anchors, spans and the trace
// ---------------------------------------------------------------------------

// The anchors the span trace carries from, in updates back: 30 s to 2 min one by one, then 3, 5 and 10 minutes at the
// network's 30 s.
constexpr std::array<std::size_t, 7> kSpanAnchorsBack{ 1, 2, 3, 4, 6, 10, 20 };

void RealTimeEngine::carryAnchor_(const std::vector<RinexObservation>& obs) {
    CarryAnchor a;
    a.time = obs.front().time;
    // Late (the newest second is past the anchor): the elevations of the newest second stay for the geometry-free
    // bound, and a satellite that broke after the anchor's time does not start alive.
    const bool late = carry_.cont.prev_t_s > TimeUtils::continuousGpsSeconds(a.time) + kEpochTol;
    a.t_s = TimeUtils::continuousGpsSeconds(a.time);
    a.x = getPosition();
    a.P = getPositionCovariance();
    a.zwd_m = getTroposphereZwd();
    a.held = last_ar_ran_ && last_ar_result_.success;
    // The output's step is measured only from a position: the old anchor's last row gave one.
    carry_.step_old.reset();
    if (!carry_.anchors.empty() && carry_.last_had_position && !carry_.refused)
        carry_.step_old = carry_.anchors.front();
    const GnssCorrections::ScopedSsrAgeWindowFloor one_record(ppp_model_->getGeometry().getCorrections(),
                                                              carrySsrWindow());
    PppState st = ppp_state_;
    st.position = a.x;
    if (cadence_.config->clock_each_second) {   // the corrections the update has just used, within the filter's window
        const double window = SsrCorrectionStore::clockHoldWindow(config_.getSsrMaxAge(), config_.getSsrClockStaleHoldFactor());
        for (const auto& o : obs)
            if (const auto rec = ssrStore().getClockRecord(o.satellite)) {
                const CarryClock clock = carryClockOf(*rec);
                if (std::abs(a.t_s - clock.record_s) <= window) a.clocks[o.satellite] = clock;
            }
    }
    const PppUtils& u = ppp_model_->pppUtils();
    for (const auto& o : obs) {
        const auto [c1, c2] = carryPairCodes(o);
        if (c1.empty()) continue;
        CarryPair p;
        p.sig1 = c1;
        p.sig2 = c2;
        const double f1 = u.getFrequency(c1, o.system, o.satellite), f2 = u.getFrequency(c2, o.system, o.satellite);
        if (!(f1 > 0.0 && f2 > 0.0) || f1 == f2) continue;
        p.a1 = f1 * f1 / (f1 * f1 - f2 * f2);
        p.a2 = -f2 * f2 / (f1 * f1 - f2 * f2);
        p.lambda1 = u.getWavelength(o.system, c1, o.satellite);
        p.lambda2 = u.getWavelength(o.system, c2, o.satellite);
        CarryModelValue mv;
        if (!carryModel_(o, p, st, mv)) { ++carry_.counters.model_failed; continue; }
        if (!late) carry_.cont.elevation_deg[o.satellite] = mv.elevation_deg;
        a.obs[o.satellite] = o;
        a.pairs[o.satellite] = p;
        if (!carryStartsAlive(carry_.cont, o.satellite, a.t_s, kEpochTol)) {
            ++carry_.counters.anchor_broken_after;
            continue;
        }
        a.alive.insert(o.satellite);
    }
    carry_.anchors.push_front(std::move(a));
    const std::size_t keep = cadence_.config->trace_spans ? kSpanAnchorsBack.back() + 1 : 1;
    while (carry_.anchors.size() > keep) carry_.anchors.pop_back();
}

void RealTimeEngine::carrySpans_(const std::vector<RinexObservation>& obs) {
    if (!carry_.span_trace.is_open()) return;
    const Eigen::Vector3d x_up = getPosition();
    const Eigen::Matrix3d P_up = getPositionCovariance();
    for (const std::size_t back : kSpanAnchorsBack) {
        if (back > carry_.anchors.size()) break;
        CarryAnchor a = carry_.anchors[back - 1];   // a copy: the span never moves the live anchor
        a.has_last = false;
        Eigen::Vector3d x;
        int failed = 0;
        const CarrySolution sol = carryFrom_(a, obs, x, failed, nullptr);
        if (!sol.ok) continue;
        CarrySpanRow r;
        r.week = obs.front().time.week;
        r.tow = obs.front().time.tow;
        r.anchors_back = static_cast<int>(back);
        r.anchor_tow = a.time.tow;
        r.span_s = TimeUtils::continuousGpsSeconds(obs.front().time) - a.t_s;
        r.n_used = sol.n_used;
        r.x_carry = x;
        r.x_update = x_up;
        r.sig_carry_3d_m = std::sqrt(std::max(0.0, sol.cov_dx.trace()));
        r.sig_anchor_3d_m = std::sqrt(std::max(0.0, a.P.trace()));
        r.sig_update_3d_m = std::sqrt(std::max(0.0, P_up.trace()));
        carry_.span_trace << formatCarrySpanRow(r);
        ++carry_.counters.span_rows;
    }
}

void RealTimeEngine::carryWrite_(const std::vector<RinexObservation>& obs, CadenceStep step,
                                 const CarryOutputRow& exits, double late_s) {
    const UserCarryConfig& cfg = *cadence_.config;
    const GnssTime t = obs.front().time;
    const double t_s = TimeUtils::continuousGpsSeconds(t);
    CarryOutputRow row = exits;   // the continuity exits of this second, counted on the anchor before the step
    row.week = t.week;
    row.tow = t.tow;

    std::vector<std::string> edge_marks;
    if (step == CadenceStep::Update) {
        if (carry_.in_outage) { carry_.in_outage = false; ++carry_.counters.outage_exits; }
        if (carry_.refused) {
            carry_.refused = false;
            ++carry_.counters.refused_exits;
            edge_marks.push_back("refuse_exit");
        }
        const CarryAnchor& a = carry_.anchors.front();
        row.source = "update";
        row.anchor_tow = a.time.tow;
        row.n_alive = static_cast<int>(a.alive.size());
        row.x = a.x;
        row.sig_anchor_3d_m = std::sqrt(std::max(0.0, a.P.trace()));
        row.sig_3d_m = row.sig_anchor_3d_m;
        row.dominant = "anchor";
        if (late_s >= 0.0) edge_marks.push_back(fmt::format("late:{:.0f}", late_s));
        if (fixing_bar_.barred) edge_marks.push_back("contract");   // float under a refused product contract
        row.marks = joined(edge_marks, "|");
        // On time, the update is the first position from the new anchor; late, the next carried second is.
        if (late_s < 0.0 && carry_.step_old) carryStep_(obs, a.x);
        ++carry_.counters.dominant_anchor;
    } else if (carry_.anchors.empty()) {
        ++carry_.counters.no_anchor;
    } else {
        CarryAnchor& a = carry_.anchors.front();
        row.anchor_tow = a.time.tow;
        row.span_s = t_s - a.t_s;
        if (row.span_s > cfg.outage_after_s) {
            row.source = "outage";
            row.marks = "outage";
            ++carry_.counters.outage_seconds;
            if (!carry_.in_outage) { carry_.in_outage = true; ++carry_.counters.outage_entries; }
        } else if (carry_.refused) {
            // Refused since an earlier second of this anchor: no position until the next update re-anchors.
            row.source = "refused";
            row.marks = "refused";
            ++carry_.counters.refused_seconds;
        } else {
            for (const auto& o : obs)
                if (a.alive.count(o.satellite)) ++row.n_alive;
            Eigen::Vector3d x;
            int failed = 0;
            std::vector<std::string> exited;
            const CarrySolution sol = carryFrom_(a, obs, x, failed, &exited);
            row.out_model = failed;
            row.out_residual = static_cast<int>(exited.size());
            carry_.counters.model_failed += failed;
            carry_.counters.exit_residual += static_cast<long long>(exited.size());
            const CarryRefusal refusal = sol.ok ? carryRefuses(cfg, sol) : CarryRefusal::None;
            if (!sol.ok) {
                ++carry_.counters.not_solved;
            } else if (refusal != CarryRefusal::None) {
                carry_.refused = true;
                ++carry_.counters.refused_seconds;
                ++(refusal == CarryRefusal::Sigma0 ? carry_.counters.refused_by_sigma0
                                                   : carry_.counters.refused_by_rows);
                row.source = "refused";
                row.marks = refusal == CarryRefusal::Sigma0 ? "refused|refuse_entry:sigma0" : "refused|refuse_entry:rows";
                row.n_used = sol.n_used;
                row.n_clocks = sol.n_clocks;
                row.pdop = sol.pdop;
                row.sigma0 = sol.sigma0;
                row.max_w = sol.max_w;
            } else {
                ++carry_.counters.carried;
                row.source = "carry";
                row.x = x;
                row.n_used = sol.n_used;
                row.n_clocks = sol.n_clocks;
                row.pdop = sol.pdop;
                row.sigma0 = sol.sigma0;
                row.max_w = sol.max_w;
                const double ta = std::max(0.0, a.P.trace()), tc = std::max(0.0, sol.cov_dx.trace());
                row.sig_anchor_3d_m = std::sqrt(ta);
                row.sig_carry_3d_m = std::sqrt(tc);
                row.sig_3d_m = std::sqrt(ta + tc);
                row.dominant = ta >= tc ? "anchor" : "carry";
                ++(ta >= tc ? carry_.counters.dominant_anchor : carry_.counters.dominant_carry);
                std::vector<std::string> marks;
                if (sol.n_used < cfg.min_sats_mark) { marks.push_back("low_sats"); ++carry_.counters.mark_low_sats; }
                if (sol.pdop > cfg.pdop_mark) { marks.push_back("pdop"); ++carry_.counters.mark_pdop; }
                if (sol.n_used <= 3 + sol.n_clocks) {
                    marks.push_back("no_redundancy");
                    ++carry_.counters.mark_no_redundancy;
                }
                if (fixing_bar_.barred) marks.push_back("contract");   // float under a refused product contract
                row.marks = joined(marks, "|");
                // The position is put out: its age on the shared clock of a live rehearsal, measured from the data
                // time of the second, its anchor's time beside it (nothing unless armed).
                if (output_age_.clock.armed()) noteOutput(OutputKind::Carried, t_s, a.t_s);
                if (carry_.step_old) carryStep_(obs, x);
            }
        }
    }
    // A change of anchor whose first row after it gives no position has no step (no output to step from).
    const bool position = row.source == "update" || row.source == "carry";
    if (!position || (step == CadenceStep::Update && late_s < 0.0)) carry_.step_old.reset();
    carry_.last_had_position = position;
    if (carry_.trace.is_open()) carry_.trace << formatCarryRow(row);
}

void RealTimeEngine::carryStep_(const std::vector<RinexObservation>& obs, const Eigen::Vector3d& x_new) {
    CarryAnchor old = std::move(*carry_.step_old);
    carry_.step_old.reset();
    const bool held = !carry_.anchors.empty() && carry_.anchors.front().held;
    // The old anchor's carry of this second, as the output would have given it: no lasting effect (the elevations
    // it writes into the continuity memory are put back).
    const std::map<std::string, double> elevations = carry_.cont.elevation_deg;
    Eigen::Vector3d x_old;
    int failed = 0;
    const CarrySolution sol = carryFrom_(old, obs, x_old, failed, nullptr);
    carry_.cont.elevation_deg = elevations;
    if (!sol.ok || carryRefuses(*cadence_.config, sol) != CarryRefusal::None) {
        ++carry_.counters.step_unmeasured;
        return;
    }
    (held ? carry_.counters.step_held_m : carry_.counters.step_float_m).push_back((x_new - x_old).norm());
}

/**
 * @brief The run-end lines of the cadence, its buffer and the carry; silent under "every_epoch".
 * @param tag Where the lines come from ("end of replay", "end of run").
 */
void RealTimeEngine::logCarrySummary(const char* tag) const {
    if (!cadenceAtNetworkEpochs()) return;
    const auto log = log_manager_.getLogger("rt_engine");
    const CarryCounters& c = carry_.counters;
    const ObsEpochBuffer::Counters& b = cadence_.buffer.counters();
    log->info("[{}] user cadence (network epochs): {} seconds, {} updates ({} refused), {} carried, {} before the "
              "first anchor, {} not solved; outage {} seconds in {} entries ({} exits)",
              tag, c.seconds, c.updates, c.update_refused, c.carried, c.no_anchor, c.not_solved, c.outage_seconds,
              c.outage_entries, c.outage_exits);
    log->info("[{}] user carry exits: loss of lock {}, missing second {}, geometry-free step {}, residual {}; kept over a "
              "short gap {}; model "
              "failed {} satellite-seconds; marks: fewer than {} satellites {}, PDOP over {:.0f} {}, no redundancy "
              "{}; stated accuracy led by the anchor {} and by the carry {} seconds; span rows {}",
              tag, c.exit_lli, c.exit_gap, c.exit_gf, c.exit_residual, c.gap_bridged, c.model_failed,
              cadence_.config->min_sats_mark, c.mark_low_sats, cadence_.config->pdop_mark, c.mark_pdop,
              c.mark_no_redundancy, c.dominant_anchor, c.dominant_carry, c.span_rows);
    log->info("[{}] user buffer: {} epochs pushed, {} network epochs taken, {} skipped, {} folded; flags {} pending, "
              "{} applied, {} raised a handed epoch's flag",
              tag, b.pushed, b.taken, b.skipped, b.folded, b.flags_pending, b.flags_applied, b.flags_raised);
    log->info("[{}] user carry whole-solve test (sigma0 over {:.2f}, or over a third of the rows removed): {} seconds "
              "refused in {} refusals by sigma0 and {} by the rows removed, {} ended by an update",
              tag, cadence_.config->sigma0_max, c.refused_seconds, c.refused_by_sigma0, c.refused_by_rows,
              c.refused_exits);
    const auto median_largest = [](std::vector<double> v) {
        if (v.empty()) return std::pair<double, double>{ 0.0, 0.0 };
        const std::size_t mid = v.size() / 2;
        std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(mid), v.end());
        double med = v[mid];
        if (v.size() % 2 == 0) med = 0.5 * (med + *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(mid)));
        return std::pair<double, double>{ med, *std::max_element(v.begin(), v.end()) };
    };
    const auto [f_med, f_max] = median_largest(c.step_float_m);
    const auto [h_med, h_max] = median_largest(c.step_held_m);
    log->info("[{}] user output step at a change of anchor (3D, the first position from the new anchor less the "
              "old anchor's carry of that second; no smoothing): float {} steps, median {:.1f} mm, largest {:.1f} mm; "
              "held {} steps, median {:.1f} mm, largest {:.1f} mm; {} not measured",
              tag, c.step_float_m.size(), 1e3 * f_med, 1e3 * f_max, c.step_held_m.size(), 1e3 * h_med, 1e3 * h_max,
              c.step_unmeasured);
    if (c.late_updates > 0 || c.anchor_broken_after > 0)
        log->info("[{}] user late updates: {} (the network epoch run after later seconds); satellites left out of a "
                  "late anchor for a break after its time: {}",
                  tag, c.late_updates, c.anchor_broken_after);
    if (cadence_.config->wander_term) {
        const double floor_m = cadence_.config->wander_floor_m;
        std::vector<double> last;
        std::size_t above = 0;
        for (const auto& [sat, w] : c.wander_last_m) {
            last.push_back(w);
            if (w > floor_m) ++above;
        }
        const auto [last_med, last_max] = median_largest(last);
        (void)last_max;
        log->info("[{}] user carry wander term ((wnd^2 - ({:.1f} mm)^2) * span / 30 s, every carry solve): {} rows "
                  "took a token ({} above the floor, widened), {} rows had none; largest token {:.4f} m",
                  tag, 1e3 * floor_m, c.wander_rows, c.wander_rows_above, c.wander_rows_none, c.wander_max_m);
        log->info("[{}] user carry wander term, each satellite's last token (the wire's bare rms): {} satellites, "
                  "median {:.2f} mm, {} above the floor of {:.1f} mm",
                  tag, last.size(), 1e3 * last_med, above, 1e3 * floor_m);
    }
    if (cadence_.config->clock_each_second)
        log->info("[{}] user carry, the clocks of every second: {} rows took their satellite's own motion since the anchor, {} their "
                  "system's common part, {} as by default; within a span {} satellite(s) left their own motion and {} came back to "
                  "it; largest motion less the common part {:.1f} mm",
                  tag, c.clock_own, c.clock_common, c.clock_default, c.clock_lost, c.clock_back, 1e3 * c.clock_max_m);
}

}  // namespace GnssProcessor
