/**
 * @file SatelliteStep.cpp
 * @brief Implementation of the satellites' own between-epoch steps declared in SatelliteStep.hpp.
 */

#include "network/slip/SatelliteStep.hpp"

#include "math/StudentT.hpp"
#include "math/TimeUtils.hpp"              // SECONDS_IN_DAY
#include "network/driver/RunTypes.hpp"      // NetStation
#include "network/qc/RobustStats.hpp"       // medianCopy (upper middle), medianMidMean
#include "slip/IfPhaseSlipDetector.hpp"     // the published jumps and the reference gate's record

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace GnssProcessor {

namespace {

/// The constellation letter of a satellite id; '?' for an empty one (as @ref ifTdSatCentreRow).
char systemLetter(const std::string& sat) { return sat.empty() ? '?' : sat[0]; }

/// The median satellite part of each constellation.
std::map<char, double> medianPartBySystem(const std::map<std::string, double>& part) {
    std::map<char, std::vector<double>> by_sys;
    for (const auto& [sat, p] : part) by_sys[systemLetter(sat)].push_back(p);
    std::map<char, double> out;
    for (auto& [sys, v] : by_sys) out[sys] = medianMidMean(std::move(v));
    return out;
}

/// The sum of the sizes' squares, a size over @p held counted as that; all as they are where half of them and more are nothing
/// (a scale of nothing says nothing of the others).
double sumOfSquaresHeldAt(const std::vector<double>& sizes, double held) {
    double sum = 0.0;
    for (const double size : sizes) sum += std::pow(held > 0.0 ? std::min(size, held) : size, 2);
    return sum;
}

}  // namespace

SatelliteStepFit satelliteStepFit(const std::vector<IfTdCentreSample>& samples,
                                  const std::map<int, double>& moved, const std::set<int>& left_out,
                                  const std::set<int>& new_reference, bool for_clocks) {
    SatelliteStepFit out;
    out.gate_m = moved;
    if (left_out.empty()) {
        out.fit = ifTdSatCentreFit(samples, kSatelliteStepMinStations);
    } else {
        std::vector<IfTdCentreSample> read;
        for (const auto& s : samples)
            if (!left_out.count(s.sta)) read.push_back(s);
        out.fit = ifTdSatCentreFit(read, kSatelliteStepMinStations);
    }
    std::map<std::string, double>& part = out.fit.col;
    if (part.empty()) return out;

    // Per station chain: its reference, its fitted satellites' parts, and what is left of its values without them.
    std::map<int, std::string>         reference;
    std::map<int, std::vector<double>> chain_parts, chain_left;
    for (const auto& s : samples) {
        const int row = ifTdSatCentreRow(s);
        if (s.is_ref) { reference[row] = s.sat; continue; }
        const auto it = part.find(s.sat);
        if (it == part.end()) continue;
        chain_parts[row].push_back(it->second);
        chain_left[row].push_back(s.dd - it->second);
    }

    // A satellite that is only ever a reference: minus the median station part of the stations that share it.  The
    // gate's median is added back first on a chain the gate has moved.
    std::map<std::string, std::vector<double>> shared;
    std::map<std::string, double>              free;   // the degrees of freedom of each satellite's misfits, before its own part
    for (const auto& [row, left] : chain_left) {
        if (left_out.count(row >> 8) || new_reference.count(row)) continue;   // the row key's high part is the station
        const auto rit = reference.find(row);
        if (rit == reference.end() || part.count(rit->second)) continue;
        const auto mit = moved.find(row);
        shared[rit->second].push_back(medianCopy(left) + (mit != moved.end() ? mit->second : 0.0));
        free[rit->second] += 1.0;
    }
    if (for_clocks)   // the few stations that have such a satellite as an ordinary one tell of it as well
        for (const auto& s : samples) {
            if (s.is_ref || left_out.count(s.sta) || part.count(s.sat)) continue;
            const auto cit = chain_left.find(ifTdSatCentreRow(s));
            if (cit == chain_left.end()) continue;
            shared[s.sat].push_back(medianCopy(cit->second) - s.dd);
            free[s.sat] += 1.0;
        }
    for (const auto& [sat, left] : shared) {
        if (static_cast<int>(left.size()) < kSatelliteStepMinStations) continue;
        part[sat]          = -medianCopy(left);
        out.fit.n_obs[sat] = static_cast<int>(left.size());
        out.reference_only.insert(sat);
        for (const double value : left) out.misfit[sat].push_back(value + part[sat]);
    }

    std::map<int, double> chain;   // each chain's own part
    for (const auto& [row, left] : chain_left) chain[row] = medianCopy(left);
    for (const auto& s : samples) {
        if (s.is_ref || left_out.count(s.sta) || out.reference_only.count(s.sat)) continue;
        const auto it = part.find(s.sat);
        if (it == part.end()) continue;
        const int row = ifTdSatCentreRow(s);
        out.misfit[s.sat].push_back(s.dd - it->second - chain.at(row));
        free[s.sat] += 1.0 - 1.0 / static_cast<double>(chain_left.at(row).size());   // the chain's part has taken one of its values
    }

    out.for_clocks = for_clocks;
    if (for_clocks) {   // the parts' standard errors, each value held at three times the larger of its satellite's scale and all satellites'
        std::vector<double> all;
        for (const auto& [sat, off] : out.misfit)
            for (const double m : off) all.push_back(std::abs(m));
        const double common = all.empty() ? 0.0 : 1.4826 * medianMidMean(std::move(all));
        for (const auto& [sat, off] : out.misfit) {
            std::vector<double> sizes;
            for (const double m : off) sizes.push_back(std::abs(m));
            const double left = free[sat] - 1.0;   // the satellite's own part takes one
            if (!(left > 1e-9)) continue;
            const double held = 3.0 * std::max(common, 1.4826 * medianMidMean(sizes));
            out.se_m[sat]     = 1.2533 * std::sqrt(sumOfSquaresHeldAt(sizes, held) / left / static_cast<double>(off.size()));
            out.se_free[sat]  = left;
        }
    }

    const std::map<char, double> typical = medianPartBySystem(part);
    for (const auto& [row, parts] : chain_parts) {
        if (moved.count(row)) {
            out.put_back[row] = medianMidMean(parts);
            continue;
        }
        const auto rit = reference.find(row);
        const auto pit = rit != reference.end() ? part.find(rit->second) : part.end();
        // The row key's low byte is the constellation letter.
        out.put_back[row] = pit != part.end() ? pit->second
                                              : typical.at(static_cast<char>(row & 0xFF));
    }
    return out;
}

double satelliteStepTakenOut(const SatelliteStepFit& f, const IfTdCentreSample& s) {
    if (s.is_ref) return s.dd;
    const auto pit = f.fit.col.find(s.sat);
    // A satellite below the least number of non-reference samples that was read as a reference elsewhere keeps its raw
    // value: the fit did not use this sample.
    if (pit == f.fit.col.end() || f.reference_only.count(s.sat)) return s.dd;
    const auto bit = f.put_back.find(ifTdSatCentreRow(s));
    return bit == f.put_back.end() ? s.dd : s.dd - pit->second + bit->second;
}

std::optional<double> satelliteStepGateBack(const SatelliteStepFit& f, const IfTdCentreSample& ref, double gate_m) {
    const auto bit = f.put_back.find(ifTdSatCentreRow(ref));
    if (bit == f.put_back.end()) return gate_m;
    const auto pit = f.fit.col.find(ref.sat);
    if (pit == f.fit.col.end()) return std::nullopt;
    return gate_m - bit->second + pit->second;   // the chain got its satellites' median part back; its reference's is due
}

std::vector<double> satelliteStepLinkOwn(const SatelliteStepFit& f, const std::vector<IfTdCentreSample>& samples) {
    const double kNone = std::numeric_limits<double>::quiet_NaN();
    std::vector<double> own(samples.size(), kNone);
    std::map<int, std::vector<std::size_t>> chains;   // station and constellation -> its samples
    for (std::size_t k = 0; k < samples.size(); ++k) chains[ifTdSatCentreRow(samples[k])].push_back(k);
    for (const auto& [row, members] : chains) {
        // A value with what its chain gets back and its satellite's step out.  A step that was not read stays in; one read
        // from the stations that have the satellite as reference is out as well.
        const auto put     = f.put_back.find(row);
        const auto stepped = [&](const IfTdCentreSample& s) {
            const auto part = f.fit.col.find(s.sat);
            return s.dd - (part != f.fit.col.end() ? part->second : 0.0) + (put != f.put_back.end() ? put->second : 0.0);
        };
        // The chain's values as the gate found them, the reference with its 0.
        double     back = 0.0;
        bool       reference_known = true;
        const auto gate = f.gate_m.find(row);
        for (const std::size_t k : members) {
            if (!samples[k].is_ref || gate == f.gate_m.end()) continue;
            const std::optional<double> b = satelliteStepGateBack(f, samples[k], gate->second);
            reference_known = b.has_value();
            back            = b.value_or(0.0);
        }
        std::vector<std::pair<std::size_t, double>> value;
        for (const std::size_t k : members) {
            if (samples[k].is_ref && !reference_known) continue;
            value.emplace_back(k, samples[k].is_ref ? 0.0 : stepped(samples[k]) + back);
        }
        for (const auto& [k, v] : value) {
            std::vector<double> others;
            for (const auto& [j, u] : value)
                if (j != k) others.push_back(u);
            if (others.size() >= kLinkOwnStepMinOthers) own[k] = v - medianMidMean(std::move(others));
            else if (!samples[k].is_ref) own[k] = stepped(samples[k]);
        }
    }
    return own;
}

SatelliteStepEpoch satelliteStepEpoch(const std::vector<NetStation>& stations,
                                      const std::vector<bool>& present, int i_lo, int n_sta_total,
                                      bool all_pairs, const std::set<int>& left_out,
                                      std::optional<double> since_s, const std::set<std::pair<int, std::string>>& flagged) {
    const auto forEachJump = [all_pairs](const IfPhaseSlipDetector& det, const auto& take) {
        if (all_pairs)
            for (const auto& [key, jp] : det.getLastIfJumpsAllPairs()) take(key.first, jp);
        else
            for (const auto& [sat, jp] : det.getLastIfJumps()) take(sat, jp);
    };
    const auto hasValue = [](const IfPhaseSlipDetector::IfJumpInfo& jp) {
        return jp.valid && std::isfinite(jp.delta_grad_m) && !jp.sig1.empty() && !jp.sig2.empty();
    };
    const bool for_clocks = since_s.has_value();
    std::map<std::string, std::vector<IfTdCentreSample>> pool;
    std::map<std::string, std::map<int, double>>         moved;
    std::map<std::string, std::set<int>>                 new_reference;
    for (int i = i_lo; i < n_sta_total; ++i) {
        const auto k = static_cast<std::size_t>(i);
        if (!present[k] || !stations[k].if_slip) continue;
        const IfPhaseSlipDetector& det = *stations[k].if_slip;
        forEachJump(det, [&](const std::string& sat, const IfPhaseSlipDetector::IfJumpInfo& jp) {
            if (for_clocks && jp.since_s != *since_s) return;   // over another span
            if (!flagged.empty() && flagged.count({ i, sat })) return;
            const bool bare_reference = for_clocks && jp.is_reference && !jp.sig1.empty() && !jp.sig2.empty();
            if (!hasValue(jp) && !bare_reference) return;
            const std::string pair = jp.sig1 + "_" + jp.sig2;
            pool[pair].push_back({ i, sat, hasValue(jp) ? jp.delta_grad_m : 0.0, jp.is_reference });
            if (for_clocks && det.getLastRefChanged().count(jp.state_key))
                new_reference[pair].insert(ifTdSatCentreRow({ i, sat, 0.0, false }));
        });
        for (const std::string& key : det.getLastRefRebased()) {
            std::string sat, sig1, sig2;
            const auto mit = det.getLastRefFireMedians().find(key);
            if (mit == det.getLastRefFireMedians().end() || !parseIfPairResetKey(key, sat, sig1, sig2))
                continue;
            moved[sig1 + "_" + sig2][ifTdSatCentreRow({ i, sat, 0.0, true })] = mit->second;
        }
    }
    SatelliteStepEpoch out;
    for (const auto& [pair, samples] : pool)
        out.pair[pair] = satelliteStepFit(samples, moved[pair], left_out, new_reference[pair], for_clocks);
    return out;
}

std::map<std::string, SatelliteStepRead> satelliteStepReads(const SatelliteStepEpoch& e) {
    std::map<std::string, SatelliteStepRead> out;
    for (const auto& [pair, f] : e.pair) {
        const std::map<char, double> typical = medianPartBySystem(f.fit.col);
        for (const auto& [sat, part] : f.fit.col) {
            const int  n  = f.fit.n_obs.at(sat);
            const auto it = out.find(sat);
            if (it != out.end() && n <= it->second.n) continue;
            const auto se = f.se_m.find(sat);
            if (f.for_clocks && se == f.se_m.end()) continue;
            const double step  = part - typical.at(systemLetter(sat));
            const auto   mit   = f.misfit.find(sat);
            double       share = 0.0;
            if (mit != f.misfit.end() && !mit->second.empty()) {
                const auto agree = std::count_if(mit->second.begin(), mit->second.end(),
                                                 [step](double off) { return std::abs(off) <= 0.5 * std::abs(step); });
                share = static_cast<double>(agree) / static_cast<double>(mit->second.size());
            }
            SatelliteStepRead& read = out[sat] = SatelliteStepRead{ step, n, f.reference_only.count(sat) > 0, share };
            if (se != f.se_m.end()) {
                read.se_m    = se->second;
                read.se_free = f.se_free.at(sat);
            }
        }
    }
    return out;
}

SatelliteStepVerdict satelliteStepTest(std::vector<double>& sizes, double step_m, double floor_m,
                                       double k) {
    SatelliteStepVerdict v;
    if (sizes.size() >= kSatelliteStepMinHistory) v.ordinary_m = 1.4826 * medianMidMean(sizes);
    v.bar_m   = std::max(floor_m, k * v.ordinary_m);
    v.release = std::abs(step_m) > v.bar_m;
    sizes.push_back(std::abs(step_m));
    if (sizes.size() > kSatelliteStepWindow) sizes.erase(sizes.begin());
    return v;
}

ClockStepNoise clockStepNoise(const std::vector<double>& sizes, double se_m, double se_free, double epochs) {
    if (sizes.empty() || !(se_free > 0.0)) return {};
    const double held  = 3.0 * std::max(1.4826 * medianMidMean(sizes), se_m);
    const double m     = static_cast<double>(sizes.size());
    const double o2    = sumOfSquaresHeldAt(sizes, held) / m * std::max(1.0, epochs);
    const double s2    = se_m * se_m;
    const double terms = o2 * o2 / m + s2 * s2 / se_free;
    return { std::sqrt(o2 + s2), terms > 0.0 ? std::min(m, (o2 + s2) * (o2 + s2) / terms) : m };
}

double clockStepLevel(double dt_s, int tests) {
    return std::clamp(kClockStepFalsePerDay * dt_s / static_cast<double>(TimeUtils::SECONDS_IN_DAY), 0.0, 0.5)
           / std::max(1, tests);
}

bool isClockStep(double step_m, const ClockStepNoise& noise, double level) {
    if (!(noise.nu > 0.0) || !(noise.size_m > 0.0)) return false;
    return StudentT::twoSidedTail(std::abs(step_m) / noise.size_m, noise.nu) < level;
}

double clockStepBar(const ClockStepNoise& noise, double level) {
    if (!(noise.nu > 0.0) || !(noise.size_m > 0.0) || !(level > 0.0)) return std::numeric_limits<double>::infinity();
    return noise.size_m * StudentT::twoSidedQuantile(level, noise.nu);
}

}  // namespace GnssProcessor
