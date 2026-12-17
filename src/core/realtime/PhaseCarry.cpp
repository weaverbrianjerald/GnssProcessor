/**
 * @file PhaseCarry.cpp
 * @brief The user's 1 s carry: the weighted least-squares solve, the geometry-free bound and the trace rows
 *        (card U1S; the engine's seam is RealTimeEngineCarry.cpp).
 */

#include "realtime/PhaseCarry.hpp"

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
