// One epoch's own word on a station's place (network.station_verdict_place_test).  The file comment of
// include/network/qc/StationPlaceTest.hpp states the test.

#include "network/qc/StationPlaceTest.hpp"

#include "common/Constants.hpp"
#include "realtime/ConsumerSatTrace.hpp"   // ConsumerSatRow

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>

namespace GnssProcessor {

namespace {

/// The weighted sum of squares left by @p A, its solution and the cofactor's diagonal; false when @p A is rank deficient.
struct Fit {
    bool            ok = false;
    double          sse = 0.0;
    Eigen::VectorXd x;
    Eigen::MatrixXd cofactor;
};

Fit fitOf(const Eigen::MatrixXd& A, const Eigen::VectorXd& y) {
    Fit f;
    const Eigen::ColPivHouseholderQR<Eigen::MatrixXd> qr(A);
    if (qr.rank() < A.cols()) return f;
    f.x = qr.solve(y);
    f.sse = (y - A * f.x).squaredNorm();
    f.cofactor = (A.transpose() * A).ldlt().solve(Eigen::MatrixXd::Identity(A.cols(), A.cols()));
    f.ok = f.x.allFinite() && std::isfinite(f.sse) && f.cofactor.allFinite();
    return f;
}

}  // namespace

std::vector<StationPlaceRow> stationPlaceRows(const std::vector<ConsumerSatRow>& rows, const Eigen::Vector3d& offset_enu) {
    std::vector<StationPlaceRow> out;
    std::map<System, int> held;   // satellites held to their constellation's reference
    for (std::size_t i = 0; i < rows.size();) {
        std::size_t end = i;
        while (end < rows.size() && rows[end].sat == rows[i].sat) ++end;
        // The satellite's first two usable signals on different carriers.
        const ConsumerSatRow *a = nullptr, *b = nullptr;
        for (std::size_t k = i; k < end; ++k) {
            const ConsumerSatRow& r = rows[k];
            if (!r.omc.usable) continue;
            if (a == nullptr) a = &r;
            else if (b == nullptr && r.omc.freq_hz != a->omc.freq_hz) b = &r;
        }
        i = end;
        if (a == nullptr || b == nullptr) continue;
        const double fa = a->omc.freq_hz * a->omc.freq_hz, fb = b->omc.freq_hz * b->omc.freq_hz;
        const double ca = fa / (fa - fb), cb = -fb / (fa - fb);
        const double e = a->elev_deg * Constants::PI / 180.0, z = a->omc.azim_deg * Constants::PI / 180.0;
        const Eigen::Vector3d los(std::cos(e) * std::sin(z), std::cos(e) * std::cos(z), std::sin(e));
        StationPlaceRow p;
        p.system = a->omc.system;
        // The range grows by the line of sight times the way back from the engine's position to the held coordinate.
        p.misfit_m = ca * a->omc.value_m + cb * b->omc.value_m - los.dot(offset_enu);
        p.azim_deg = a->omc.azim_deg;
        p.elev_deg = a->elev_deg;
        p.mf_wet = a->omc.mf_wet;
        p.var_m2 = ca * ca * a->omc.var_m2 + cb * cb * b->omc.var_m2 + a->omc.colour_var_m2;
        if (!std::isfinite(p.misfit_m) || !(p.var_m2 > 0.0)) continue;
        if (!a->omc.reference) ++held[p.system];
        out.push_back(p);
    }
    out.erase(std::remove_if(out.begin(), out.end(), [&](const StationPlaceRow& p) { return held[p.system] == 0; }), out.end());
    return out;
}

StationPlaceReading stationPlaceTest(const std::vector<StationPlaceRow>& rows) {
    StationPlaceReading out;
    out.n = static_cast<int>(rows.size());
    std::map<System, int> clock;   // constellation -> its clock's column
    for (const StationPlaceRow& r : rows) clock.emplace(r.system, 0);
    int col = 0;
    for (auto& [sys, c] : clock) c = col++;
    const int n_free = col + 4;   // the clocks, the wet delay, its two gradients, the height
    out.dof = out.n - n_free - 2;
    if (out.dof < 1) return out;

    Eigen::MatrixXd A = Eigen::MatrixXd::Zero(out.n, n_free + 2);
    Eigen::VectorXd y(out.n);
    for (int i = 0; i < out.n; ++i) {
        const StationPlaceRow& r = rows[static_cast<std::size_t>(i)];
        const double e = r.elev_deg * Constants::PI / 180.0, z = r.azim_deg * Constants::PI / 180.0;
        const double mf_grad = 1.0 / (std::sin(e) * std::tan(e) + 0.0032);   // the equation's own (ObservationEquation.cpp)
        A(i, clock.at(r.system)) = 1.0;
        A(i, col) = r.mf_wet;
        A(i, col + 1) = mf_grad * std::cos(z);
        A(i, col + 2) = mf_grad * std::sin(z);
        A(i, col + 3) = -std::sin(e);
        A(i, col + 4) = -std::cos(e) * std::sin(z);
        A(i, col + 5) = -std::cos(e) * std::cos(z);
        const double w = 1.0 / std::sqrt(r.var_m2);
        A.row(i) *= w;
        y(i) = w * r.misfit_m;
    }
    const Fit held = fitOf(A.leftCols(n_free), y);
    const Fit moved = fitOf(A, y);
    if (!held.ok || !moved.ok || !(held.sse > 0.0)) return out;
    out.read = true;
    out.chance = std::pow(std::min(1.0, moved.sse / held.sse), 0.5 * out.dof);
    out.scale = std::sqrt(moved.sse / out.dof);
    out.move_en = moved.x.tail<2>();
    out.sigma_en = out.scale * moved.cofactor.diagonal().tail<2>().cwiseMax(0.0).cwiseSqrt();
    return out;
}

}  // namespace GnssProcessor
