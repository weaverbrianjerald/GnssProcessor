#include "filter/PostFitScreenTrace.hpp"

#include <cmath>
#include <set>
#include <utility>

#include <fmt/format.h>

namespace GnssProcessor {

const char* postFitScreenActionName(PostFitScreenAction action) {
    switch (action) {
        case PostFitScreenAction::CodeExcluded:   return "code_excluded";
        case PostFitScreenAction::CodeReadmitted: return "code_readmitted";
        case PostFitScreenAction::PhaseReset:     return "phase_reset";
        case PostFitScreenAction::PhaseExcluded:  return "phase_excluded";
        case PostFitScreenAction::HuberInflated:  return "huber_inflated";
        case PostFitScreenAction::CompleteReset:  return "complete_reset";
    }
    return "?";
}

namespace {

std::string postFitScreenNumber(double v, int decimals) {
    return std::isfinite(v) ? fmt::format("{:.{}f}", v, decimals) : std::string();
}

} // namespace

std::string formatPostFitScreenRow(int week, double tow, const PostFitScreenRow& row) {
    return fmt::format("{},{:.3f},{},{},{},{},{},{},{},{},{}\n", week, tow, row.sat, row.sig,
                       postFitScreenActionName(row.action), row.rule, postFitScreenNumber(row.sres, 3),
                       postFitScreenNumber(row.residual_m, 4), postFitScreenNumber(row.sigma_m, 4), row.held ? 1 : 0, row.streak);
}

std::vector<PostFitScreenRow> PostFitScreenLedger::closeEpoch(std::vector<PostFitScreenRow> filter_rows,
                                                              const std::vector<PostFitCommittedRow>& committed) {
    // The first edge: every code exclusion of the epoch extends (or opens) its run.
    std::set<std::string> excluded_now;
    for (PostFitScreenRow& r : filter_rows) {
        if (r.action != PostFitScreenAction::CodeExcluded) continue;
        const std::string key = r.sat + "_" + r.sig;
        if (excluded_now.insert(key).second) ++pending[key];
        r.streak = pending[key];
    }
    // The second edge: a pending row not excluded now and carried by the committed update is back.
    std::map<std::string, const PostFitCommittedRow*> carried;
    for (const PostFitCommittedRow& c : committed) carried.emplace(c.sat + "_" + c.sig, &c);
    for (auto it = pending.begin(); it != pending.end();) {
        const auto found = carried.find(it->first);
        if (excluded_now.count(it->first) || found == carried.end()) { ++it; continue; }
        const PostFitCommittedRow& c = *found->second;
        PostFitScreenRow back;
        back.sat = c.sat;
        back.sig = c.sig;
        back.action = PostFitScreenAction::CodeReadmitted;
        back.rule = "re-test";
        back.sres = c.sres;
        back.residual_m = c.residual_m;
        back.sigma_m = c.sigma_m;
        back.streak = it->second;
        filter_rows.push_back(std::move(back));
        it = pending.erase(it);
    }
    for (const PostFitScreenRow& r : filter_rows) ++counts[static_cast<std::size_t>(r.action)];
    if (!filter_rows.empty()) ++epochs_with_rows;
    return filter_rows;
}

std::string PostFitScreenLedger::runEndLine() const {
    long long total = 0;
    for (long long n : counts) total += n;
    auto n = [this](PostFitScreenAction a) { return counts[static_cast<std::size_t>(a)]; };
    return fmt::format(
        "Post-fit screen trace (filter.trace_postfit_screen): {} rows in {} epochs: code excluded {}, code "
        "re-admitted {}, phase reset {}, phase excluded {}, Huber inflated {}, complete resets {}; code rows still "
        "out at the end {}; hold releases by the post-fit screen {} (telemetry only: the held memory is kept)",
        total, epochs_with_rows, n(PostFitScreenAction::CodeExcluded), n(PostFitScreenAction::CodeReadmitted),
        n(PostFitScreenAction::PhaseReset), n(PostFitScreenAction::PhaseExcluded),
        n(PostFitScreenAction::HuberInflated), n(PostFitScreenAction::CompleteReset), pending.size(),
        held_releases);
}

} // namespace GnssProcessor
