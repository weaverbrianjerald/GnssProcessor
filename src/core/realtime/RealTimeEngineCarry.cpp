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
#include "math/TimeUtils.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>

namespace GnssProcessor {

namespace {

    /// Seconds within which an observation time is a network epoch.
    constexpr double kEpochTol = 0.25;

    /// The SSR age window of the carry's model (GnssCorrections::ScopedSsrAgeWindowFloor): the longest span the
    /// carry or its span trace reads (the outage bound, or four anchors back), plus one interval for a record newer
    /// than the anchor.  Both ends of a carried second then use one record: past processing.ssr_max_age_s (30 s)
    /// the current end would otherwise lose the clock overlay that the anchor end keeps.
    double carrySsrWindow(const UserCarryConfig& cfg) {
        return std::max(cfg.outage_after_s, 4.0 * cfg.network_interval_s) + cfg.network_interval_s;
    }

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
    carry_cfg_ = config_.getNetworkConfig().closed_loop.carry;
    if (!carry_cfg_) carry_cfg_ = std::make_shared<const UserCarryConfig>();
    if (!carry_cfg_->atNetworkEpochs()) return;
    if (config_.enableObsSsrSync())
        throw std::runtime_error("network.closed_loop.cadence \"network_epochs\" with processing.enable_obs_ssr_sync: "
                                 "the observation-SSR hold re-times epochs the cadence must keep; arm one of the two");
    std::error_code ec;
    const std::filesystem::path log_dir{ "logs" };
    std::filesystem::create_directories(log_dir, ec);
    carry_trace_.open(log_dir / "closed_loop_carry.csv");
    if (carry_trace_) carry_trace_ << kCarryTraceHeader;
    if (carry_cfg_->trace_spans) {
        carry_span_trace_.open(log_dir / "closed_loop_carry_spans.csv");
        if (carry_span_trace_) carry_span_trace_ << kCarrySpanTraceHeader;
    }
    log_manager_.getLogger("rt_engine")->info(
        "User cadence: the filter runs at the network epochs (every {:.0f} s); the 1 s carry gives the seconds between "
        "(residual bound {:.1f}, outage after {:.0f} s, geometry-free bound by elevation {} m){}",
        carry_cfg_->network_interval_s, carry_cfg_->residual_k, carry_cfg_->outage_after_s,
        joined(carry_cfg_->gf_max_m, "/"),
        carry_cfg_->trace_spans ? "; spans traced" : "");
}

bool RealTimeEngine::cadenceAtNetworkEpochs() const {
    return carry_cfg_ && carry_cfg_->atNetworkEpochs();
}

bool RealTimeEngine::isNetworkEpoch_(const GnssTime& t) const {
    const double iv = carry_cfg_ ? carry_cfg_->network_interval_s : 30.0;
    const double r = std::fmod(t.tow, iv);
    return r < kEpochTol || iv - r < kEpochTol;
}

void RealTimeEngine::cadenceGuard_(const std::vector<RinexObservation>& obs) {
    if (cadence_guard_warned_ || obs.empty()) return;
    const double t = TimeUtils::continuousGpsSeconds(obs.front().time);
    const double iv = carry_cfg_ ? carry_cfg_->network_interval_s : 30.0;
    if (cadence_guard_prev_s_ >= 0.0) {
        const double dt = t - cadence_guard_prev_s_;
        if (dt > 0.0 && dt < iv - 0.5) {
            cadence_guard_warned_ = true;
            log_manager_.getLogger("rt_engine")->warn(
                "Observations every {:.1f} s, faster than the network's interval of {:.0f} s, with the filter at every "
                "epoch (network.closed_loop.cadence \"every_epoch\"): the stated accuracy is not valid here. Measured "
                "on COVL at 1 s: the float's NEES 14 times that of the same receiver at 30 s, 238 minutes beyond "
                "three sigmas in 14 h (USER_AT_ONE_SECOND_SPEC.md section 6). The cadence \"network_epochs\" runs the "
                "filter at the network's epochs and carries the seconds between.",
                dt, iv);
        }
    }
    cadence_guard_prev_s_ = t;
}

RealTimeEngine::CadenceStep RealTimeEngine::submitObservationEpoch(const std::vector<RinexObservation>& obs) {
    if (!cadenceAtNetworkEpochs()) {
        cadenceGuard_(obs);
        return processEpoch(obs) ? CadenceStep::Update : CadenceStep::UpdateRefused;
    }
    if (obs.empty()) return CadenceStep::Carried;
    ++carry_counters_.seconds;
    cadence_buffer_.push(obs);
    CarryOutputRow exits;
    carryContinuity_(obs, exits);

    const GnssTime t = obs.front().time;
    CadenceStep step = CadenceStep::Carried;
    if (isNetworkEpoch_(t)) {
        const auto taken = cadence_buffer_.takeNetworkEpoch(t, kEpochTol);
        const bool ok = taken && processEpoch(*taken);
        step = ok ? CadenceStep::Update : CadenceStep::UpdateRefused;
        if (ok) {
            ++carry_counters_.updates;
            if (carry_cfg_->trace_spans) carrySpans_(obs);
            carryAnchor_(obs);
        } else {
            ++carry_counters_.update_refused;
        }
    } else {
        cadence_buffer_.trim(carry_cfg_->outage_after_s + carry_cfg_->network_interval_s);
    }
    carry_counters_.exit_lli += exits.out_lli;
    carry_counters_.exit_gap += exits.out_gap;
    carry_counters_.exit_gf += exits.out_gf;
    carryWrite_(obs, step, exits);
    return step;
}

RealTimeEngine::CadenceStep RealTimeEngine::skipNetworkEpoch(const std::vector<RinexObservation>& obs) {
    if (!cadenceAtNetworkEpochs()) return CadenceStep::UpdateRefused;
    if (obs.empty()) return CadenceStep::Carried;
    ++carry_counters_.seconds;
    cadence_buffer_.push(obs);
    CarryOutputRow exits;
    carryContinuity_(obs, exits);
    cadence_buffer_.skipNetworkEpoch(obs.front().time, kEpochTol);
    carry_counters_.exit_lli += exits.out_lli;
    carry_counters_.exit_gap += exits.out_gap;
    carry_counters_.exit_gf += exits.out_gf;
    carryWrite_(obs, CadenceStep::Carried, exits);
    return CadenceStep::Carried;
}

void RealTimeEngine::bufferOutsideWindow(const std::vector<RinexObservation>& obs) {
    if (!cadenceAtNetworkEpochs() || obs.empty()) return;
    cadence_buffer_.push(obs);
    const GnssTime t = obs.front().time;
    if (isNetworkEpoch_(t)) (void)cadence_buffer_.takeNetworkEpoch(t, kEpochTol);
    else cadence_buffer_.trim(carry_cfg_->outage_after_s + carry_cfg_->network_interval_s);
}

// ---------------------------------------------------------------------------
// Continuity: loss of lock, a missing second, the geometry-free step
// ---------------------------------------------------------------------------

void RealTimeEngine::carryContinuity_(const std::vector<RinexObservation>& obs, CarryOutputRow& row) {
    const double t_s = TimeUtils::continuousGpsSeconds(obs.front().time);
    if (carry_prev_t_s_ >= 0.0) {
        const double dt = t_s - carry_prev_t_s_;
        if (dt > 0.0 && (carry_min_dt_s_ <= 0.0 || dt < carry_min_dt_s_)) carry_min_dt_s_ = dt;
    }
    carry_prev_t_s_ = t_s;
    const double gap_limit = 1.5 * (carry_min_dt_s_ > 0.0 ? carry_min_dt_s_ : 1.0);
    const int mask = config_.getCycleSlipConfig().lli_slip_mask;
    const PppUtils& u = ppp_model_->pppUtils();

    std::set<std::string> ok_now;
    std::map<std::string, int> why;   // 1 loss of lock, 2 a missing second, 3 the geometry-free step
    for (const auto& o : obs) {
        const auto [c1, c2] = carryPairCodes(o);
        if (c1.empty()) continue;
        const double gf = u.getWavelength(o.system, c1, o.satellite) * value(o, c1)
                        - u.getWavelength(o.system, c2, o.satellite) * value(o, c2);
        int w = 0;
        const auto prev = carry_prev_gf_.find(o.satellite);
        if (((flag(o, c1) | flag(o, c2)) & mask) != 0) {
            w = 1;
        } else if (prev == carry_prev_gf_.end() || t_s - prev->second.first > gap_limit) {
            w = 2;
        } else {
            const auto el = carry_elev_.find(o.satellite);
            const double bound = carryGfBound(*carry_cfg_, el != carry_elev_.end() ? el->second : 90.0);
            if (std::abs(gf - prev->second.second) > bound) w = 3;
        }
        carry_prev_gf_[o.satellite] = { t_s, gf };
        if (w == 0) ok_now.insert(o.satellite);
        else why[o.satellite] = w;
    }
    for (std::size_t k = 0; k < carry_anchors_.size(); ++k) {
        CarryAnchor& a = carry_anchors_[k];
        for (auto it = a.alive.begin(); it != a.alive.end();) {
            if (ok_now.count(*it)) { ++it; continue; }
            if (k == 0) {
                const auto r = why.find(*it);
                const int w = r != why.end() ? r->second : 2;
                if (w == 1) ++row.out_lli; else if (w == 3) ++row.out_gf; else ++row.out_gap;
            }
            it = a.alive.erase(it);
        }
    }
}

// ---------------------------------------------------------------------------
// The model of one satellite at one end
// ---------------------------------------------------------------------------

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

    const auto& n = config_.getDefaultMeasurementNoise();
    const double def_var = n.phase_std_m * n.phase_std_m;
    const StochasticModelWeight& sm = ppp_model_->stochasticModel();
    const double v1 = sm.computeVariance(p.sig1, o.measurements, el, def_var, o.satellite, ant.getAntennas());
    const double v2 = sm.computeVariance(p.sig2, o.measurements, el, def_var, o.satellite, ant.getAntennas());

    constexpr double c = Constants::SPEED_OF_LIGHT;
    out.m_m = range - sclk * c - rel * c + zhd * mf_d + st.troposphere_zwd * mf_w + shap + otl + apl + solid
            + p.a1 * ant1 + p.a2 * ant2;
    out.wu_angle_rad = angle;
    out.var_if_m2 = p.a1 * p.a1 * v1 + p.a2 * p.a2 * v2;
    out.elevation_deg = el;
    out.los = los;
    out.mf_w = mf_w;
    return std::isfinite(out.m_m);
}

// ---------------------------------------------------------------------------
// One carried position from an anchor
// ---------------------------------------------------------------------------

CarrySolution RealTimeEngine::carryFrom_(CarryAnchor& a, const std::vector<RinexObservation>& obs, Eigen::Vector3d& x,
                                         int& model_failed, std::vector<std::string>* exited) {
    const UserCarryConfig& cfg = *carry_cfg_;
    const GnssCorrections::ScopedSsrAgeWindowFloor one_record(ppp_model_->getGeometry().getCorrections(),
                                                              carrySsrWindow(cfg));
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

    const bool colour = config_.userPhaseColourState();
    const double sz = config_.userColourSigmaZenM(), tau = config_.userColourTauS();
    const double floor_deg = config_.userColourElevFloorDeg();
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
            carry_elev_[sat] = mt.elevation_deg;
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
            double var = mt.var_if_m2 + ma.var_if_m2;
            if (colour && tau > 0.0) {
                const double s = std::sin(std::max(mt.elevation_deg, floor_deg) * Constants::PI / 180.0);
                const double sig = s > 0.0 ? sz / s : sz;
                var += (p.a1 * p.a1 + p.a2 * p.a2) * 2.0 * sig * sig * (1.0 - std::exp(-std::abs(dt) / tau));
            }
            const double rms30 = ot.system == System::Galileo ? cfg.clock_rms_30s_gal_m : cfg.clock_rms_30s_gps_m;
            var += std::pow(rms30 * std::abs(dt) / 30.0, 2);
            var += cfg.zwd_walk_m2_per_s * std::abs(dt) * mt.mf_w * mt.mf_w;
            r.var_m2 = var;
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

void RealTimeEngine::carryAnchor_(const std::vector<RinexObservation>& obs) {
    CarryAnchor a;
    a.time = obs.front().time;
    a.t_s = TimeUtils::continuousGpsSeconds(a.time);
    a.x = getPosition();
    a.P = getPositionCovariance();
    a.zwd_m = getTroposphereZwd();
    const GnssCorrections::ScopedSsrAgeWindowFloor one_record(ppp_model_->getGeometry().getCorrections(),
                                                              carrySsrWindow(*carry_cfg_));
    PppState st = ppp_state_;
    st.position = a.x;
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
        if (!carryModel_(o, p, st, mv)) { ++carry_counters_.model_failed; continue; }
        carry_elev_[o.satellite] = mv.elevation_deg;
        a.obs[o.satellite] = o;
        a.pairs[o.satellite] = p;
        a.alive.insert(o.satellite);
    }
    carry_anchors_.push_front(std::move(a));
    const std::size_t keep = carry_cfg_->trace_spans ? 5 : 1;
    while (carry_anchors_.size() > keep) carry_anchors_.pop_back();
}

void RealTimeEngine::carrySpans_(const std::vector<RinexObservation>& obs) {
    if (!carry_span_trace_.is_open()) return;
    const Eigen::Vector3d x_up = getPosition();
    const Eigen::Matrix3d P_up = getPositionCovariance();
    for (std::size_t k = 0; k < carry_anchors_.size() && k < 4; ++k) {
        CarryAnchor a = carry_anchors_[k];   // a copy: the span never moves the live anchor
        a.has_last = false;
        Eigen::Vector3d x;
        int failed = 0;
        const CarrySolution sol = carryFrom_(a, obs, x, failed, nullptr);
        if (!sol.ok) continue;
        CarrySpanRow r;
        r.week = obs.front().time.week;
        r.tow = obs.front().time.tow;
        r.anchors_back = static_cast<int>(k) + 1;
        r.anchor_tow = a.time.tow;
        r.span_s = TimeUtils::continuousGpsSeconds(obs.front().time) - a.t_s;
        r.n_used = sol.n_used;
        r.x_carry = x;
        r.x_update = x_up;
        r.sig_carry_3d_m = std::sqrt(std::max(0.0, sol.cov_dx.trace()));
        r.sig_anchor_3d_m = std::sqrt(std::max(0.0, a.P.trace()));
        r.sig_update_3d_m = std::sqrt(std::max(0.0, P_up.trace()));
        carry_span_trace_ << formatCarrySpanRow(r);
        ++carry_counters_.span_rows;
    }
}

void RealTimeEngine::carryWrite_(const std::vector<RinexObservation>& obs, CadenceStep step,
                                 const CarryOutputRow& exits) {
    const UserCarryConfig& cfg = *carry_cfg_;
    const GnssTime t = obs.front().time;
    const double t_s = TimeUtils::continuousGpsSeconds(t);
    CarryOutputRow row = exits;   // the continuity exits of this second, counted on the anchor before the step
    row.week = t.week;
    row.tow = t.tow;

    if (step == CadenceStep::Update) {
        if (carry_in_outage_) { carry_in_outage_ = false; ++carry_counters_.outage_exits; }
        const CarryAnchor& a = carry_anchors_.front();
        row.source = "update";
        row.anchor_tow = a.time.tow;
        row.n_alive = static_cast<int>(a.alive.size());
        row.x = a.x;
        row.sig_anchor_3d_m = std::sqrt(std::max(0.0, a.P.trace()));
        row.sig_3d_m = row.sig_anchor_3d_m;
        row.dominant = "anchor";
        ++carry_counters_.dominant_anchor;
    } else if (carry_anchors_.empty()) {
        ++carry_counters_.no_anchor;
    } else {
        CarryAnchor& a = carry_anchors_.front();
        row.anchor_tow = a.time.tow;
        row.span_s = t_s - a.t_s;
        if (row.span_s > cfg.outage_after_s) {
            row.source = "outage";
            row.marks = "outage";
            ++carry_counters_.outage_seconds;
            if (!carry_in_outage_) { carry_in_outage_ = true; ++carry_counters_.outage_entries; }
        } else {
            for (const auto& o : obs)
                if (a.alive.count(o.satellite)) ++row.n_alive;
            Eigen::Vector3d x;
            int failed = 0;
            std::vector<std::string> exited;
            const CarrySolution sol = carryFrom_(a, obs, x, failed, &exited);
            row.out_model = failed;
            row.out_residual = static_cast<int>(exited.size());
            carry_counters_.model_failed += failed;
            carry_counters_.exit_residual += static_cast<long long>(exited.size());
            if (!sol.ok) {
                ++carry_counters_.not_solved;
            } else {
                ++carry_counters_.carried;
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
                ++(ta >= tc ? carry_counters_.dominant_anchor : carry_counters_.dominant_carry);
                std::vector<std::string> marks;
                if (sol.n_used < cfg.min_sats_mark) { marks.push_back("low_sats"); ++carry_counters_.mark_low_sats; }
                if (sol.pdop > cfg.pdop_mark) { marks.push_back("pdop"); ++carry_counters_.mark_pdop; }
                if (sol.n_used <= 3 + sol.n_clocks) {
                    marks.push_back("no_redundancy");
                    ++carry_counters_.mark_no_redundancy;
                }
                row.marks = joined(marks, "|");
            }
        }
    }
    if (carry_trace_.is_open()) carry_trace_ << formatCarryRow(row);
}

void RealTimeEngine::logCarrySummary(const char* tag) const {
    if (!cadenceAtNetworkEpochs()) return;
    const auto log = log_manager_.getLogger("rt_engine");
    const CarryCounters& c = carry_counters_;
    const ObsEpochBuffer::Counters& b = cadence_buffer_.counters();
    log->info("[{}] user cadence (network epochs): {} seconds, {} updates ({} refused), {} carried, {} before the "
              "first anchor, {} not solved; outage {} seconds in {} entries ({} exits)",
              tag, c.seconds, c.updates, c.update_refused, c.carried, c.no_anchor, c.not_solved, c.outage_seconds,
              c.outage_entries, c.outage_exits);
    log->info("[{}] user carry exits: loss of lock {}, missing second {}, geometry-free step {}, residual {}; model "
              "failed {} satellite-seconds; marks: fewer than {} satellites {}, PDOP over {:.0f} {}, no redundancy "
              "{}; stated accuracy led by the anchor {} and by the carry {} seconds; span rows {}",
              tag, c.exit_lli, c.exit_gap, c.exit_gf, c.exit_residual, c.model_failed, carry_cfg_->min_sats_mark,
              c.mark_low_sats, carry_cfg_->pdop_mark, c.mark_pdop, c.mark_no_redundancy, c.dominant_anchor,
              c.dominant_carry, c.span_rows);
    log->info("[{}] user buffer: {} epochs pushed, {} network epochs taken, {} skipped, {} folded; flags {} pending, "
              "{} applied, {} raised a handed epoch's flag",
              tag, b.pushed, b.taken, b.skipped, b.folded, b.flags_pending, b.flags_applied, b.flags_raised);
}

}  // namespace GnssProcessor
