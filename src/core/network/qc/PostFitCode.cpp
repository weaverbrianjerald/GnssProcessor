/**
 * @file PostFitCode.cpp
 * @brief The post-fit code test's arithmetic (include/network/qc/PostFitCode.hpp): the pass's cross-section of
 *        lines of sight and the identification.
 */

#include "network/qc/PostFitCode.hpp"

#include "network/ar/RingFix.hpp"            // kRingFixSignBands
#include "network/ar/RingFixWindow.hpp"      // ringFixSignBand (the elevation bands)

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace GnssProcessor {

namespace {

double medianOf(std::vector<double> v) {
    const std::size_t h = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(h), v.end());
    return v[h];
}

}  // namespace

PostFitCodeCross postFitCodeCrossSection(PostFitCodeState& st, const std::vector<PostFitCodeRow>& rows,
                                         const std::set<std::pair<int, std::string>>& excluded, bool first_pass) {
    PostFitCodeCross cs;
    // Per signal: the rows kept (not excluded, not already deweighted by the screen).
    std::map<std::string, std::vector<std::size_t>> by_sig;
    std::map<std::pair<std::string, int>, std::vector<double>> w_band;
    for (std::size_t i = 0; i < rows.size(); ++i)
        w_band[{rows[i].signal, ringFixSignBand(rows[i].elev_deg)}].push_back(rows[i].w);
    std::map<std::pair<std::string, int>, double> w_med;
    for (const auto& [k, v] : w_band) w_med[k] = medianOf(v);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const PostFitCodeRow& r = rows[i];
        if (excluded.count({r.sta, r.sat}) != 0 || !std::isfinite(r.r_m)) continue;
        const int b = ringFixSignBand(r.elev_deg);
        if (r.w < kPostFitCodeScreenedW * w_med[{r.signal, b}]) {
            ++cs.screened;
            continue;
        }
        by_sig[r.signal].push_back(i);
    }
    // Each signal's rows standardized in their bands; a line of sight's statistic is the larger of its rows' v.
    std::map<std::pair<int, std::string>, PostFitCodePick> los;
    for (const auto& [sig, idx] : by_sig) {
        std::vector<double> x;
        std::vector<int> band;
        for (std::size_t i : idx) {
            x.push_back(rows[i].r_m);
            band.push_back(ringFixSignBand(rows[i].elev_deg));
        }
        const std::vector<double> v = crossSectionStandardize(x, band, kRingFixSignBands, kPostFitCodeBandMin);
        for (std::size_t k = 0; k < idx.size(); ++k) {
            if (!std::isfinite(v[k])) continue;
            const PostFitCodeRow& r = rows[idx[k]];
            auto& p = los[{r.sta, r.sat}];
            if (p.sta < 0 || v[k] > p.v) p = PostFitCodePick{r.sta, r.sat, v[k], r.r_m, r.signal};
        }
    }
    std::vector<double> vals;
    for (const auto& [k, p] : los) vals.push_back(p.v);
    if (!vals.empty()) {
        const double med = medianOf(vals);   // the larger of two rows: rescaled to a median of 1
        if (med > 0.0)
            for (auto& [k, p] : los) p.v /= med;
    }
    vals.clear();
    for (const auto& [k, p] : los) {
        cs.los.push_back(p);
        vals.push_back(p.v);
    }
    const CrossSectionTail t = crossSectionTailPooled(st.pool, vals, kPostFitCodeFitP2, kPostFitCodeAlpha,
                                                      kCrossSectionPoolEpochs, !first_pass);
    cs.formed = t.formed;
    cs.cold = t.cold;
    cs.nu = t.nu;
    cs.crit = t.crit;
    return cs;
}

std::optional<PostFitCodePick> postFitCodeSelect(const PostFitCodeCross& cs) {
    if (!cs.formed) return std::nullopt;
    std::optional<PostFitCodePick> best;
    for (const PostFitCodePick& p : cs.los)
        if (std::isfinite(p.v) && p.v > cs.crit && (!best || p.v > best->v)) best = p;
    return best;
}

}  // namespace GnssProcessor
