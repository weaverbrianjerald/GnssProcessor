/**
 * @file ContractRunningCheck.cpp
 * @brief The running check of the product's S line (see products/ContractRunningCheck.hpp).
 */
#include "products/ContractRunningCheck.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <map>

namespace GnssProcessor {

namespace {

/// Fields 0 to 10 of the S line, named by their place (the writer: NetworkProductWriter::writeSLine_).
constexpr std::array<const char*, 11> kPositional = {
    "S", "reference_receiver", "bias_sign", "windup_yaw_model", "amb_datum", "isb_datum", "emit_code_bias",
    "code_bias_datum", "disc_threshold_m", "emit_clock_disc", "apriori_product_id" };

/// The role of a key, or nullptr when the token is the contract.
const ContractTokenRule* ruleOf(const std::string& key) {
    for (const ContractTokenRule& r : kContractTokenRules)
        if (key == r.key) return &r;
    return nullptr;
}

/// One S line cut into the contract's tokens (by name, sorted values) and the generation's and the run's.
struct CutLine {
    std::map<std::string, std::vector<std::string>> contract;
    std::string generation;
    std::string run;
};

CutLine cut(const std::string& line) {
    CutLine out;
    std::string s = line;
    if (!s.empty() && s.back() == '\r') s.pop_back();
    std::size_t start = 0, index = 0;
    while (start <= s.size()) {
        const std::size_t comma = s.find(',', start);
        const std::string token = s.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
        std::string key, value = token;
        if (index < kPositional.size()) {
            key = kPositional[index];
        } else if (const std::size_t eq = token.find('='); eq != std::string::npos) {
            key = token.substr(0, eq);
            value = token.substr(eq + 1);
        } else if (token.find(':') != std::string::npos) {
            key = ":";
        } else {
            key = "token";   // a key-less token of a shape this reader does not know: compared
        }
        const ContractTokenRule* rule = ruleOf(key);
        if (rule == nullptr) {
            out.contract[key].push_back(value);
        } else if (rule->role == ContractTokenRole::Generation) {
            out.generation += value;
        } else if (rule->role == ContractTokenRole::Run) {
            out.run += key + "=" + value + ";";
        }
        ++index;
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    for (auto& [key, values] : out.contract) std::sort(values.begin(), values.end());
    return out;
}

std::string joined(const std::vector<std::string>& values) {
    std::string out;
    for (const auto& v : values) out += (out.empty() ? "" : "+") + v;
    return out;
}

}  // namespace

ContractLineDiff contractLineDiff(const std::string& before, const std::string& after) {
    const CutLine a = cut(before), b = cut(after);
    ContractLineDiff d;
    std::set<std::string> keys;
    for (const auto& [k, v] : a.contract) keys.insert(k);
    for (const auto& [k, v] : b.contract) keys.insert(k);
    static const std::vector<std::string> kNone;
    for (const std::string& k : keys) {
        const auto ia = a.contract.find(k), ib = b.contract.find(k);
        const std::vector<std::string>& va = ia == a.contract.end() ? kNone : ia->second;
        const std::vector<std::string>& vb = ib == b.contract.end() ? kNone : ib->second;
        if (va == vb) continue;
        d.changed_keys.push_back(k);
        d.changed.push_back(fmt::format("{} '{}' -> '{}'", k, joined(va), joined(vb)));
    }
    d.generation_changed = a.generation != b.generation;
    d.run_changed = a.run != b.run;
    return d;
}

ContractRunningStep contractRunningObserve(ContractRunningCheck& c, const std::string& s_line, double t_s) {
    ContractRunningStep step;
    if (c.accepted.empty()) {
        c.accepted = c.last = s_line;
        step.event = ContractRunningEvent::First;
        return step;
    }
    ++c.n_checked;
    step.diff = contractLineDiff(c.accepted, s_line);
    const ContractLineDiff from_last = contractLineDiff(c.last, s_line);
    step.diff.generation_changed = from_last.generation_changed;
    step.diff.run_changed = from_last.run_changed;
    c.last = s_line;
    if (from_last.generation_changed) ++c.n_generation;
    if (from_last.run_changed) ++c.n_run;
    if (!step.diff.changed.empty()) {
        ++c.n_different;
        c.fields_changed.insert(step.diff.changed_keys.begin(), step.diff.changed_keys.end());
        if (c.refused) {
            step.event = ContractRunningEvent::StillRefused;
        } else {
            c.refused = true;
            c.refused_since_s = t_s;
            step.event = ContractRunningEvent::Refused;
        }
        return step;
    }
    ++c.n_same;
    if (c.refused) {
        c.refused = false;
        c.refused_total_s += std::max(0.0, t_s - c.refused_since_s);
        c.refused_since_s = -1.0;
        ++c.n_restored;
        step.event = ContractRunningEvent::Restored;
    } else if (from_last.generation_changed) {
        step.event = ContractRunningEvent::NewGeneration;
    } else if (from_last.run_changed) {
        step.event = ContractRunningEvent::NewRun;
    } else {
        step.event = ContractRunningEvent::Same;
    }
    return step;
}

std::string contractRunningRunEndLine(const ContractRunningCheck& c, double t_end_s) {
    double refused_s = c.refused_total_s;
    if (c.refused && c.refused_since_s >= 0.0) refused_s += std::max(0.0, t_end_s - c.refused_since_s);
    std::string fields;
    for (const auto& f : c.fields_changed) fields += (fields.empty() ? "" : ",") + f;
    return fmt::format("S lines read {} ({} checked after the first): equal {}, different {}{}; generation changes {}, "
                       "run changes {}; refusals ended {}{}; data seconds under a refused contract {:.0f}",
                       c.accepted.empty() ? 0 : c.n_checked + 1, c.n_checked, c.n_same, c.n_different,
                       fields.empty() ? "" : " (" + fields + ")", c.n_generation, c.n_run, c.n_restored,
                       c.refused ? ", one in force at the end" : "", refused_s);
}

} // namespace GnssProcessor
