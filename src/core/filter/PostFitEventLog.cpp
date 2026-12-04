#include "filter/PostFitEventLog.hpp"

#include <fmt/format.h>

namespace GnssProcessor {

const char* postFitRuleName(PostFitRule rule) {
    switch (rule) {
        case PostFitRule::Identification:     return "identification";
        case PostFitRule::IdentificationPair: return "identification pair";
        case PostFitRule::PivotHandover:      return "pivot handover";
        case PostFitRule::OldPivot:           return "old pivot";
        case PostFitRule::WorstRow:           return "worst-row";
        case PostFitRule::WorstRowCorrelated: return "worst-row correlated";
        case PostFitRule::Floor:              return "sub-cycle floor";
        case PostFitRule::HeldLeftOut:        return "held left out";
        case PostFitRule::CoherentPivot:      return "coherent pivot";
        case PostFitRule::NonPivotSlip:       return "non-pivot multi-band slip";
    }
    return "?";
}

void PostFitEventLog::note(PostFitRule rule, bool reset, const std::string& sat,
                           const std::vector<std::string>& signals, const std::string& detail) {
    const auto r = static_cast<std::size_t>(rule);
    ++(reset ? resets[r] : exclusions[r]);
    std::string sigs;
    for (const std::string& s : signals) {
        sigs += " " + s;
        out[sat + "_" + s] = rule;
    }
    lines.push_back(fmt::format("Post-fit phase {} by the {} rule: {}{}{}{}", reset ? "reset" : "exclusion",
                                postFitRuleName(rule), sat, sigs, detail.empty() ? "" : "; ", detail));
}

void PostFitEventLog::noteReturns(const std::vector<std::string>& row_sats,
                                  const std::vector<std::string>& row_signals) {
    if (out.empty()) return;
    for (std::size_t i = 0; i < row_sats.size() && i < row_signals.size(); ++i) {
        const std::string& id = row_sats[i];
        const std::size_t dash = id.find('-');
        const std::string ends[2] = { id.substr(0, dash), dash == std::string::npos ? std::string() : id.substr(dash + 1) };
        for (const std::string& sat : ends) {
            if (sat.empty()) continue;
            const auto it = out.find(sat + "_" + row_signals[i]);
            if (it == out.end()) continue;
            ++returns;
            lines.push_back(fmt::format("Post-fit phase row back: {} {} (out by the {} rule)", sat, row_signals[i],
                                        postFitRuleName(it->second)));
            out.erase(it);
        }
    }
}

std::vector<std::string> PostFitEventLog::take() {
    std::vector<std::string> taken;
    taken.swap(lines);
    return taken;
}

std::string PostFitEventLog::runEndLine() const {
    std::string text = "Post-fit phase-row events by rule (resets / exclusions):";
    for (std::size_t r = 0; r < kPostFitRuleCount; ++r)
        text += fmt::format("{} {} {} / {}", r == 0 ? "" : ";", postFitRuleName(static_cast<PostFitRule>(r)),
                            resets[r], exclusions[r]);
    text += fmt::format("; rows back {}, still out at the end {}", returns, out.size());
    return text;
}

} // namespace GnssProcessor
