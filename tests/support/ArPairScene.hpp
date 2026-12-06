#pragma once
/**
 * @file ArPairScene.hpp
 * @brief GPS and Galileo scenes for the conditions of the user's pair form, driven through resolveWlConstrained.
 *
 * A scene is a float state and covariance built from chosen integers and fractions (@c ArScene), so the pivots, fractions
 * and covariance the resolver hands to the conditions are its own.
 */

#include "support/ArWlcStageAccess.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace gnss_test {

/// State variance [m^2] of a narrow-lane sigma of 0.10 cycle (L1/L2 and, within 1 %, E1/E5a).
constexpr double kVarTenthCycle = 8.37e-4;

/// The pair form with its common-fraction and small-call conditions; wide gates ahead of them.
inline GnssProcessor::AmbiguityResolverConfig pairFormConfig() {
    GnssProcessor::AmbiguityResolverConfig c;
    c.ar_mode                 = 1;
    c.wl_from_float           = true;
    c.wl_max_frac             = 1.0;
    c.ratio_threshold         = 2.0;
    c.min_success_rate        = 0.99;
    c.no_ratio_upper_bound    = true;
    c.nl_pair_sigma_test      = true;
    c.nl_pair_common_test     = true;
    c.nl_pair_small_call_odds = true;
    return c;
}

/// One constellation's pairs at the given narrow-lane fractions (the wide lane on its integer), the reference known.
inline ArScene constellation(GnssProcessor::System sys, const std::vector<double>& frac,
                             double var_m2 = kVarTenthCycle) {
    const bool gps = sys == GnssProcessor::System::GPS;
    std::vector<ArSceneSat> sats;
    for (std::size_t k = 0; k < frac.size(); ++k) {
        const double n = 7.0 + static_cast<double>(k);
        sats.push_back({ (gps ? "G2" : "E2") + std::to_string(k), n + frac[k], n - 3.0 + frac[k] });
    }
    ArScene s(gps ? "G12" : "E05", sats, sys, "L1C", gps ? "L2W" : "L5Q", kFL1, gps ? kFL2 : kFL5, var_m2);
    s.P(0, 0) = s.P(1, 1) = 1e-9;   // the reference's two signals
    return s;
}

/// Two constellations in one call, the second's states after the first's.
inline ArScene joined(const ArScene& a, const ArScene& b) {
    ArScene out = a;
    const int na = static_cast<int>(a.x.size()), nb = static_cast<int>(b.x.size());
    out.x.resize(na + nb);
    out.x << a.x, b.x;
    out.P = Eigen::MatrixXd::Zero(na + nb, na + nb);
    out.P.topLeftCorner(na, na)     = a.P;
    out.P.bottomRightCorner(nb, nb) = b.P;
    for (auto p : b.pairs) {
        p.state_idx_i += na;
        p.state_idx_ref += na;
        out.pairs.push_back(p);
    }
    out.obs.insert(out.obs.end(), b.obs.begin(), b.obs.end());
    return out;
}

/// The resolver on a scene.
inline GnssProcessor::AmbiguityResolution resolve(ArStageRig& rig, const ArScene& s) {
    return GnssProcessor::ArWlcStageTestAccess::run(*rig.resolver, s.pairs, s.x, s.P, s.obs);
}

/// True when @p what is in @p text.
inline bool contains(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }

} // namespace gnss_test
