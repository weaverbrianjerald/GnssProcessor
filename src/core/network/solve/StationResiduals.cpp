/**
 * @file StationResiduals.cpp
 * @brief Every station's post-fit residuals on one shared solution (see the header).
 */

#include "network/solve/StationResiduals.hpp"

#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/RunTypes.hpp"   // StationAssembly
#include "network/driver/SetupResult.hpp"
#include "network/solve/Estimator.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <stdexcept>

namespace GnssProcessor {

const Eigen::VectorXd* StationResiduals::read(std::size_t i, const NetworkNormalEquations& kernel) const {
    if (!held) throw std::logic_error("StationResiduals::read: no residuals are held for the solve that stands");
    if (i >= slots.size() || slots[i].at == At::Absent) return nullptr;
    if (kernel.perfTiming()) kernel.accumulateCovConsumer(0.0);
    return slots[i].at == At::Formed ? &slots[i].v : nullptr;
}

/// One station's slot.  Reads the kernel, the station's block and the solution; writes @p slot alone.
static void formStationSlot(const NetworkNormalEquations& kernel, const StationAssembly& R, int est_idx,
                            const Eigen::VectorXd& x_s, StationResiduals::Slot& slot) {
    if (est_idx < 0 || R.A_s.cols() != x_s.size()) return;
    slot.at = StationResiduals::At::NoSolution;
    Eigen::VectorXd x_r;
    try { x_r = kernel.reconstructStation(static_cast<std::size_t>(est_idx), x_s); }
    catch (...) { return; }
    if (x_r.size() != R.A_r.cols()) return;
    slot.v = R.y - R.A_s * x_s - R.A_r * x_r;
    slot.at = StationResiduals::At::Formed;
}

void networkFormStationResiduals(const NetworkRun& run, const NetworkEpoch& ep,
                                 const std::vector<int>& est_index_of, const Eigen::VectorXd& x_s,
                                 StationResiduals& out) {
    // ---- From the run and the epoch ----
    const NetworkNormalEquations& kernel = run.engines.est.normals();
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::size_t n_sta = run.setup.stations.size();
    const bool parallel_on = run.setup.parallel_on;
    const int n_threads = run.setup.n_threads;
    // ---- End of the bindings ----
    out.drop();
    out.slots.assign(n_sta, StationResiduals::Slot{});
    const int n = static_cast<int>(std::min({n_sta, asm_res.size(), est_index_of.size()}));
    std::vector<std::exception_ptr> errors(static_cast<std::size_t>(n));
    #pragma omp parallel for schedule(dynamic) num_threads(n_threads) if(parallel_on)
    for (int i = 0; i < n; ++i) {
        const std::size_t k = static_cast<std::size_t>(i);
        try {
            formStationSlot(kernel, asm_res[k], est_index_of[k], x_s, out.slots[k]);
        } catch (...) {
            errors[k] = std::current_exception();   // must not leave the parallel region
        }
    }
    for (const std::exception_ptr& e : errors)
        if (e) std::rethrow_exception(e);
    out.x_s = x_s;
    out.held = true;
}

/// Whether two solutions have the same bytes.
static bool sameSolution(const Eigen::VectorXd& a, const Eigen::VectorXd& b) {
    return a.size() == b.size()
           && (a.size() == 0 || std::memcmp(a.data(), b.data(), static_cast<std::size_t>(a.size()) * sizeof(double)) == 0);
}

const StationResiduals& networkStationResidualsOn(const NetworkRun& run, const NetworkEpoch& ep,
                                                  const std::vector<int>& est_index_of,
                                                  const Eigen::VectorXd& x_s, StationResiduals& resid,
                                                  long long& stale) {
    if (resid.held && !sameSolution(resid.x_s, x_s)) {
        resid.drop();
        ++stale;
    }
    if (!resid.held) networkFormStationResiduals(run, ep, est_index_of, x_s, resid);
    return resid;
}

}  // namespace GnssProcessor
