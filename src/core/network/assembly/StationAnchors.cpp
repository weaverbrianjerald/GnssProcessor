/**
 * @file StationAnchors.cpp
 * @brief The station's anchor rows: GLONASS local-nuisance anchors, the test-only zero-ionosphere
 *        rows and the troposphere gradients' zero-mean prior.
 */

#include "network/assembly/StationAnchors.hpp"
#include "network/assembly/StationBuild.hpp"   // StationBuild, StationCarryFrame
#include "network/driver/Epoch.hpp"
#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/solve/Estimator.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/StationParams.hpp"   // the station's parameter set: the GLONASS anchor columns
#include "network/state/Entities.hpp"   // net::satKey
#include "network/assembly/Contributions.hpp"
#include "network/carry/Coupling.hpp"
#include "network/assembly/ParamInventory.hpp"
#include "rinex/MultiRinexSync.hpp"
#include <Eigen/Dense>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>
#include "rinex/MultiRinexSync.hpp"
#include "network/solve/Estimator.hpp"
#include "filter/IlsCore.hpp"                 // producer-side network AR: ils::ilsFix
#include "network/solve/Sbasis.hpp"
#include "network/assembly/ExtraBandScope.hpp"  // the extra-band / primary-pair predicates
#include "network/assembly/SecondCodeScope.hpp" // secondCodeCellEdges, the two cell edges
#include "network/assembly/SecondPhaseScope.hpp" // the cell edges + the witness
#include "network/solve/PivotHandover.hpp"   // pivot-handover datum-change detector
#include "network/carry/CarryVce.hpp"        // LS-VCE carry-row variance-component monitor
#include "network/carry/InvariantCarryDriver.hpp"  // DD cycle-basis invariant carry
#include "network/ar/SdEwlAr.hpp"               // the shared EWL band table (sdEwlBands)
#include "network/carry/Coupling.hpp"       // conditional coupling-row builder
#include "network/assembly/ParamInventory.hpp" // the parameter inventory and the receiver IFB rule
#include "network/assembly/Contributions.hpp" // row tags and the contribution tallies
#include "network/qc/PrefitCensus.hpp"   // structural fuse
#include "network/diag/ShDevVtec.hpp"     // networkShDevCarryAge
#include "network/assembly/StationBuild.hpp"  // networkAssemblyTally
#include "network/solve/SolveStations.hpp" // the consume and the in-solve track
#include "network/solve/ChainDatum.hpp"    // networkEq34PinAudit
#include "network/ar/ArSuspect.hpp"      // arSuspectNote: the AR search's suspect-corner stamps
#include "network/driver/RunTypes.hpp"      // run-loop record types: NetStation / StationAssembly / carry PODs
#include "network/qc/RobustStats.hpp"   // median/MAD robust attribution helpers
#include "logging/CsvRotator.hpp"     // size-based rotation of the unbounded service CSVs
#include "network/diag/RunTraces.hpp" // trace-stream ownership + open logic + roster + FlagRate
#include "network/state/RunContext.hpp"    // ctx: knobs + carry state + service counters
#include "network/driver/SetupResult.hpp"   // setup-phase handoff (setup) + navAvailabilityGpsSeconds
#include "slip/MwSlipDetector.hpp"      // phase-leveling slip repair
#include "slip/TurboEditResolver.hpp"   // per-signal MW+GF integer repair
#include "slip/IfPhaseSlipDetector.hpp" // IF-phase between-sat/between-epoch slip detection
#include "network/slip/SlipQc.hpp"       // slip-QC pure helpers: ifElevMap / parseIfPairResetKey
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"    // identity reads (systemOfSat, ObservableId, ...), carriers
#include "common/PppUtils.hpp"        // signal wavelengths for the DD fractional-cycle diagnostic
#include "math/TimeUtils.hpp"
#include "math/Coordinates.hpp"
#include <Eigen/Dense>
#include <Eigen/Core>          // Eigen::setNbThreads / nbThreads: Eigen is pinned to 1 thread inside the per-station OpenMP region, which avoids nested oversubscription and keeps the result deterministic
#include <fmt/format.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <ctime>
#include <deque>
#include <random>
#include <limits>
#include <fstream>
#include <map>
#include <memory>
#include <numeric>             // std::iota
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun

namespace GnssProcessor {

// ---- PASS B station steps ----

StationStep networkGlonassAnchorRows(StationBuild& build) {
    // ---- From the station build ----
    const GnssConfig& config_ = build.config;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    // ---- End of the bindings ----

    // GLONASS local-nuisance anchors (code-only network scope).
    // The per-epoch absolute network solve carries no Kalman prior on the
    // local nuisances, and GLONASS, unlike GPS/Galileo, has a per-FCN-slot
    // receiver IFB on every band, so there is no IFB-free reference-band code
    // to anchor the slant iono.  Two unobservable families make the local
    // block N_rr non-positive-definite (the kernel then drops the whole
    // station, including its valid GPS/Galileo rows):
    //   (1) each GLONASS satellite's slant iono I_s, fully confounded with
    //       that satellite's IFB(band,k) + ambiguity (the code rows determine
    //       only the sum IFB + alpha*I, leaving I_s free);
    //   (2) the {IFB(k)} <-> GLONASS-ISB common mode, unanchored unless a
    //       central-channel k=0 satellite is up (GLONASS has only ~2-3).
    // One loose prior row is appended per GLONASS per-slot IFB column and per
    // GLONASS per-satellite iono column, holding it at its linearization value (its seed),
    // to regularize exactly those directions.  This is product-safe: the emitted satellite clock
    // depends only on the data-determined IFB+alpha*I sum (and the
    // cross-station consensus), never on how this unobservable split is
    // resolved, so anchoring the split at the seeds does not perturb the
    // shared clock.  Weight 1.0 (sigma 1 m) sits well above the kernel's relative PD floor (1e-12 of
    // the largest pivot, ~ the 1e10 ambiguity pins, or of the median pivot under
    // network.station_pd_pin_aware), so even the pivot block stays PD.  Built into the station's own
    // block (no shared write); inert for stations without GLONASS and when
    // the flag is off.
    if (!(config_.enableGlonassNetwork())) return StationStep::Next;
    std::vector<int> anchor_cols;
    std::vector<RowTag> anchor_tag;   // one contribution tag per anchor row
    for (const auto& [cb, sidx] : st.params.rx_cb) {
        if (cb.form != ParamForm::GloSlotIfb) continue;
        const auto hit = h2local.find(sidx);
        if (hit != h2local.end()) {
            anchor_cols.push_back(hit->second);
            anchor_tag.push_back(RowTag{ContributionKind::GloIfbAnchor, {}, {}});
        }
    }
    for (const auto& [sat, sidx] : st.params.iono) {
        if (sat.sys != System::GLONASS) continue;  // GLONASS iono only
        const auto hit = h2local.find(sidx);
        if (hit != h2local.end()) {
            anchor_cols.push_back(hit->second);
            anchor_tag.push_back(makeRowTag(ContributionKind::GloIonoAnchor, net::satKey(sat)));
        }
    }
    const int ni = static_cast<int>(anchor_cols.size());
    if (ni > 0) {
        constexpr double kGloAnchorWeight = 1.0;  // 1/(1 m)^2
        const Eigen::Index m0 = R.A_s.rows();
        networkGrowBlockRows(R.A_s, R.A_r, R.w, R.y, ni);
        for (int k = 0; k < ni; ++k) {
            R.A_r(m0 + k, anchor_cols[k]) = 1.0;
            R.w(m0 + k) = kGloAnchorWeight;
            R.y(m0 + k) = 0.0;  // correction toward 0 (the linearization value)
        }
        R.row_tags.insert(R.row_tags.end(), anchor_tag.begin(), anchor_tag.end());
    }
    return StationStep::Next;
}

StationStep networkSimZeroIonoRows(StationBuild& build) {
    // ---- From the station build ----
    const GnssConfig& config_ = build.config;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    // ---- End of the bindings ----

    // Test-only zero-ionosphere rows (network.sim_zero_iono_sigma_m).
    // A fixture simulated without ionosphere is matched on the estimator side by
    // one row per slant-ionosphere column of this station, +1 on the column, aimed
    // at absolute zero: the column is an increment on the state's linearization
    // value, so the row's target is minus that value.  Off (0) adds nothing.
    if (!(config_.getNetworkConfig().sim_zero_iono_sigma_m > 0.0)) return StationStep::Next;
    const double zi_sig = config_.getNetworkConfig().sim_zero_iono_sigma_m;
    const Eigen::VectorXd& zi_xlin = build.postUpdateState();
    std::vector<int> zi_cols;
    std::vector<double> zi_y;
    std::vector<RowTag> zi_tag;
    for (const auto& [sat, si] : st.params.iono) {
        const auto hit = h2local.find(si);
        if (hit == h2local.end()) continue;
        if (si >= zi_xlin.size() || !std::isfinite(zi_xlin(si))) continue;
        zi_cols.push_back(hit->second);
        zi_y.push_back(-zi_xlin(si));
        zi_tag.push_back(makeRowTag(ContributionKind::SimZeroIono, net::satKey(sat)));
    }
    const int nz = static_cast<int>(zi_cols.size());
    if (nz > 0) {
        const Eigen::Index m0 = R.A_s.rows();
        networkGrowBlockRows(R.A_s, R.A_r, R.w, R.y, nz);
        for (int k = 0; k < nz; ++k) {
            R.A_r(m0 + k, zi_cols[k]) = 1.0;
            R.w(m0 + k) = 1.0 / (zi_sig * zi_sig);
            R.y(m0 + k) = zi_y[k];
        }
        R.row_tags.insert(R.row_tags.end(), zi_tag.begin(), zi_tag.end());
    }
    return StationStep::Next;
}

StationStep networkTropoGradientPriorRows(StationBuild& build) {
    // ---- From the station build ----
    const NetworkKnobs& knobs = build.ctx.knobs;
    NetStation& st = build.st;
    StationAssembly& R = build.R;
    std::map<int, int>& h2local = R.h2local;
    // ---- End of the bindings ----

    // The troposphere gradients' zero-mean prior (network.tropo_gradient_prior_sigma_m).
    // The gradient columns are uncarried, and one epoch of data determines them to only 5 to
    // 7 mm, several times a physical gradient: free, they fit noise and take up station-level
    // steps that the attribution test would otherwise answer.  One row per column holds the
    // gradient toward absolute zero at its physical size.  The column is an increment on the
    // slot's linearization value, so the row's target is minus that value.
    if (!knobs.tgrad_on || !(knobs.tgrad_prior_sigma_m > 0.0)) return StationStep::Next;
    const double weight = 1.0 / (knobs.tgrad_prior_sigma_m * knobs.tgrad_prior_sigma_m);
    std::vector<int> cols;
    std::vector<double> targets;
    for (const int g : st.params.gradient) {
        if (g < 0) continue;
        const auto hit = h2local.find(g);
        if (hit == h2local.end() || hit->second < 0) continue;   // not in this epoch's block
        const double x_lin = slotAt(st.params, g).x_lin;
        if (!std::isfinite(x_lin)) continue;
        cols.push_back(hit->second);
        targets.push_back(-x_lin);
    }
    const int n = static_cast<int>(cols.size());
    if (n == 0) return StationStep::Next;
    const Eigen::Index m0 = R.A_s.rows();
    networkGrowBlockRows(R.A_s, R.A_r, R.w, R.y, n);
    for (int k = 0; k < n; ++k) {
        R.A_r(m0 + k, cols[static_cast<std::size_t>(k)]) = 1.0;
        R.w(m0 + k) = weight;
        R.y(m0 + k) = targets[static_cast<std::size_t>(k)];
        R.row_tags.push_back(RowTag{ContributionKind::TropoGradientPrior, {}, {}});
    }
    return StationStep::Next;
}

// ---- End of the PASS B station steps ----

} // namespace GnssProcessor
