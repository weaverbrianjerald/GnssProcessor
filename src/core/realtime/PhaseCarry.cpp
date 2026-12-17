/**
 * @file PhaseCarry.cpp
 * @brief The user's 1 s carry: the weighted least-squares solve, the geometry-free bound and the trace rows
 *        (card U1S; the engine's seam is RealTimeEngineCarry.cpp).
 */

#include "realtime/PhaseCarry.hpp"
#include "products/WanderTerm.hpp"   // kWanderStepS, the step the wire's wander term describes

#include <fmt/format.h>

#include <algorithm>
#include <cmath>

namespace GnssProcessor {

    CarrySolution solveCarry(const std::vector<CarryRow>& rows, double residual_k) {
        CarrySolution s;
        s.n_rows = static_cast<int>(rows.size());
        std::vector<std::size_t> idx(rows.size());
        for (std::size_t i = 0; i < rows.size(); ++i) idx[i] = i;

        for (;;) {
            // One clock column per system letter present among the rows still in.
            std::vector<char> systems;
            for (std::size_t i : idx)
                if (std::find(systems.begin(), systems.end(), rows[i].system_letter) == systems.end())
                    systems.push_back(rows[i].system_letter);
            std::sort(systems.begin(), systems.end());
            const int n = static_cast<int>(idx.size());
            const int nc = static_cast<int>(systems.size());
            const int m = 3 + nc;
            s.n_used = n;
            s.n_clocks = nc;
            if (n < m) { s.ok = false; return s; }

            Eigen::MatrixXd H = Eigen::MatrixXd::Zero(n, m);
            Eigen::VectorXd y(n), w(n);
            for (int j = 0; j < n; ++j) {
                const CarryRow& r = rows[idx[j]];
                H.block<1, 3>(j, 0) = -r.los.transpose();
                const int c = static_cast<int>(std::find(systems.begin(), systems.end(), r.system_letter)
                                               - systems.begin());
                H(j, 3 + c) = 1.0;
                y(j) = r.y_m;
                w(j) = r.var_m2 > 0.0 ? 1.0 / r.var_m2 : 0.0;
            }
            const Eigen::MatrixXd HtW = H.transpose() * w.asDiagonal();
            const Eigen::MatrixXd N = HtW * H;
            Eigen::FullPivLU<Eigen::MatrixXd> lu(N);
            if (lu.rank() < m) { s.ok = false; return s; }
            const Eigen::MatrixXd Ninv = lu.inverse();
            const Eigen::VectorXd xhat = Ninv * (HtW * y);
            const Eigen::VectorXd r = y - H * xhat;
            const int redundancy = n - m;

            // Normalized residuals: Qr_ii = var_i - h_i Ninv h_i'.  A row whose system has no other row has
            // Qr_ii = 0 (its clock absorbs it) and is not tested.
            double max_w = 0.0;
            int at = -1;
            if (redundancy >= 1) {
                for (int j = 0; j < n; ++j) {
                    const double var = rows[idx[j]].var_m2;
                    const double qr = var - H.row(j) * Ninv * H.row(j).transpose();
                    if (!(qr > 1e-9 * var)) continue;
                    const double wj = std::abs(r(j)) / std::sqrt(qr);
                    if (wj > max_w) { max_w = wj; at = j; }
                }
            }
            if (at >= 0 && max_w > residual_k) {
                s.dropped.push_back(rows[idx[at]].satellite);
                idx.erase(idx.begin() + at);
                continue;
            }

            s.ok = true;
            s.dx = xhat.head<3>();
            s.cov_dx = Ninv.topLeftCorner<3, 3>();
            Eigen::FullPivLU<Eigen::MatrixXd> lu1(H.transpose() * H);
            s.pdop = lu1.rank() == m ? std::sqrt(lu1.inverse().topLeftCorner<3, 3>().trace()) : 0.0;
            s.sigma0 = redundancy > 0 ? std::sqrt(r.dot(w.asDiagonal() * r) / redundancy) : 0.0;
            s.max_w = max_w;
            return s;
        }
    }

    double carryGfBound(const UserCarryConfig& cfg, double elevation_deg) {
        std::size_t k = 0;
        for (std::size_t i = 0; i < cfg.gf_elev_deg.size(); ++i)
            if (elevation_deg >= cfg.gf_elev_deg[i]) k = i;
        return cfg.gf_max_m[k];
    }

    double carryRowVariance(const UserCarryConfig& cfg, char system_letter, double elevation_deg, double span_s,
                            double tow_anchor, double tow) {
        constexpr double kDeg = 3.14159265358979323846 / 180.0;
        const bool gal = system_letter == 'E';
        std::size_t k = 0;
        for (std::size_t i = 0; i < cfg.gf_elev_deg.size(); ++i)
            if (elevation_deg >= cfg.gf_elev_deg[i]) k = i;
        const std::vector<double>& wv = gal ? cfg.white_gal_m : cfg.white_gps_m;
        const double w = k < wv.size() ? wv[k] : (wv.empty() ? 0.0 : wv.back());
        const double s = std::sin(std::max(elevation_deg, 5.0) * kDeg);
        double var = 2.0 * w * w + (cfg.growth_v0_m2 + cfg.growth_m2_per_s * span_s) / (s * s);
        const double T = cfg.clock_interp_interval_s;
        if (T > 0.0) {
            const double c = gal ? cfg.clock_interp_mid_gal_m : cfg.clock_interp_mid_gps_m;
            for (const double t : { tow_anchor, tow }) {
                double u = std::fmod(t, T);
                if (u < 0.0) u += T;
                const double b = 4.0 * u * (T - u) / (T * T);   // 0 at a knot, 1 in the middle
                var += c * c * b * b;
            }
        }
        return var;
    }

    double carryWanderVariance(const UserCarryConfig& cfg, double wander_m, double span_s) {
        if (!cfg.wander_term || !(wander_m > 0.0) || !std::isfinite(wander_m)) return 0.0;
        const double excess = wander_m * wander_m - cfg.wander_floor_m * cfg.wander_floor_m;
        return excess > 0.0 ? excess * std::abs(span_s) / kWanderStepS : 0.0;
    }

    CarryRefusal carryRefuses(const UserCarryConfig& cfg, const CarrySolution& sol) {
        if (cfg.sigma0_max > 0.0 && sol.sigma0 > cfg.sigma0_max) return CarryRefusal::Sigma0;
        if (3 * static_cast<int>(sol.dropped.size()) > sol.n_rows) return CarryRefusal::Rows;
        return CarryRefusal::None;
    }

    bool isNetworkEpochTow(double tow, double interval_s, double tol) {
        const double r = std::fmod(tow, interval_s);
        return r < tol || interval_s - r < tol;
    }

    bool carryStartsAlive(double break_t_s, double anchor_t_s, double tol) {
        return break_t_s <= anchor_t_s + tol;
    }

    bool carryStartsAlive(const CarryContinuity& c, const std::string& satellite, double anchor_t_s, double tol) {
        const auto it = c.last_break_s.find(satellite);
        return it == c.last_break_s.end() || carryStartsAlive(it->second, anchor_t_s, tol);
    }

    CarryContinuityStep carryContinuityStep(CarryContinuity& c, const UserCarryConfig& cfg, double t_s,
                                            const std::vector<CarrySecond>& seen) {
        if (c.prev_t_s >= 0.0) {
            const double dt = t_s - c.prev_t_s;
            if (dt > 0.0 && (c.min_dt_s <= 0.0 || dt < c.min_dt_s)) c.min_dt_s = dt;
        }
        c.prev_t_s = t_s;
        const double gap_limit = 1.5 * (c.min_dt_s > 0.0 ? c.min_dt_s : 1.0);
        const double bridge_s = std::max(gap_limit, cfg.gap_bridge_max_s);

        CarryContinuityStep out;
        std::set<std::string> seen_now;
        for (const CarrySecond& s : seen) {
            seen_now.insert(s.satellite);
            CarryBreak w = CarryBreak::None;
            bool bridged = false;
            const auto prev = c.prev_gf.find(s.satellite);
            const double since = prev != c.prev_gf.end() ? t_s - prev->second.first : 0.0;
            if (s.lli) {
                w = CarryBreak::LossOfLock;
            } else if (prev == c.prev_gf.end() || since > bridge_s) {
                w = CarryBreak::Gap;
            } else {
                bridged = since > gap_limit;
                const auto el = c.elevation_deg.find(s.satellite);
                const double bound = carryGfBound(cfg, el != c.elevation_deg.end() ? el->second : 90.0)
                                   * (bridged ? cfg.gf_bridge_factor : 1.0);
                if (std::abs(s.gf_m - prev->second.second) > bound) w = CarryBreak::GeometryFree;
            }
            c.prev_gf[s.satellite] = { t_s, s.gf_m };
            if (w == CarryBreak::None) {
                out.continuing.insert(s.satellite);
                if (bridged) ++c.gap_bridged;
            } else {
                out.breaks[s.satellite] = w;
                c.last_break_s[s.satellite] = t_s;
            }
        }
        // Unseen this second: continuing while its last sighting is within the bridge.  With the bridge off it leaves
        // at the first second it is missing, as before the bridge.
        if (cfg.gap_bridge_max_s > gap_limit)
            for (const auto& [sat, last] : c.prev_gf)
                if (!seen_now.count(sat) && t_s - last.first <= cfg.gap_bridge_max_s) out.continuing.insert(sat);
        return out;
    }

    std::pair<std::string, std::string> carryPairCodes(const RinexObservation& obs) {
        const auto has = [&obs](const char* code) {
            const auto it = obs.measurements.find(code);
            return it != obs.measurements.end() && std::isfinite(it->second) && it->second != 0.0;
        };
        static const std::vector<std::pair<const char*, const char*>> kGps{
            { "L1C", "L2W" }, { "L1C", "L2L" }, { "L1C", "L5Q" } };
        static const std::vector<std::pair<const char*, const char*>> kGal{
            { "L1C", "L5Q" }, { "L1C", "L7Q" } };
        const auto* list = obs.system == System::GPS ? &kGps : obs.system == System::Galileo ? &kGal : nullptr;
        if (list)
            for (const auto& [a, b] : *list)
                if (has(a) && has(b)) return { a, b };
        return {};
    }

    const char* const kCarryTraceHeader =
        "week,tow,source,anchor_tow,span_s,n_alive,n_used,n_clocks,x_m,y_m,z_m,"
        "sig_anchor_3d_m,sig_carry_3d_m,sig_3d_m,dominant,pdop,sigma0,max_w,marks,"
        "out_lli,out_gap,out_gf,out_residual,out_model\n";

    std::string formatCarryRow(const CarryOutputRow& r) {
        const bool has_x = r.source == "update" || r.source == "carry";
        const std::string xs = has_x ? fmt::format("{:.4f},{:.4f},{:.4f}", r.x.x(), r.x.y(), r.x.z()) : ",,";
        const std::string sig = has_x ? fmt::format("{:.5f},{:.5f},{:.5f},{}", r.sig_anchor_3d_m, r.sig_carry_3d_m,
                                                    r.sig_3d_m, r.dominant)
                                      : ",,,";
        return fmt::format("{},{:.3f},{},{:.3f},{:.3f},{},{},{},{},{},{:.3f},{:.3f},{:.2f},{},{},{},{},{},{}\n",
                           r.week, r.tow, r.source, r.anchor_tow, r.span_s, r.n_alive, r.n_used, r.n_clocks, xs, sig,
                           r.pdop, r.sigma0, r.max_w, r.marks, r.out_lli, r.out_gap, r.out_gf, r.out_residual,
                           r.out_model);
    }

    const char* const kCarrySpanTraceHeader =
        "week,tow,anchors_back,anchor_tow,span_s,n_used,x_carry_m,y_carry_m,z_carry_m,"
        "x_update_m,y_update_m,z_update_m,sig_carry_3d_m,sig_anchor_3d_m,sig_update_3d_m\n";

    std::string formatCarrySpanRow(const CarrySpanRow& r) {
        return fmt::format("{},{:.3f},{},{:.3f},{:.3f},{},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.4f},{:.5f},{:.5f},"
                           "{:.5f}\n",
                           r.week, r.tow, r.anchors_back, r.anchor_tow, r.span_s, r.n_used, r.x_carry.x(),
                           r.x_carry.y(), r.x_carry.z(), r.x_update.x(), r.x_update.y(), r.x_update.z(),
                           r.sig_carry_3d_m, r.sig_anchor_3d_m, r.sig_update_3d_m);
    }

}  // namespace GnssProcessor
