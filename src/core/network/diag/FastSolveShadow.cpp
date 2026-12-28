/**
 * @file FastSolveShadow.cpp
 * @brief The fast solve beside the network solve of the same epoch (include/network/diag/FastSolveShadow.hpp).
 */
#include "network/diag/FastSolveShadow.hpp"

#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/SolveHandOver.hpp"
#include "network/state/Entities.hpp"        // net::satKey
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"          // SyncedEpoch

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

namespace GnssProcessor {

namespace {

constexpr double kHalfAnEpochS = 0.5;       // two epochs of 1 s data are still told apart
constexpr double kFarM = 0.005;

}  // namespace

std::map<SatId, double> fastClocksOf(const SolveHandOver& hand_over, const FastClockIndex& index) {
    std::map<SatId, double> out;
    for (std::size_t k = 0; k < index.sat.size(); ++k)
        out[index.sat[k]] = hand_over.shared_value[static_cast<std::size_t>(index.place_of_clock[k])];
    return out;
}

std::map<SatId, double> fastSolvedClocks(const FastEpoch& fast, const SolveHandOver& hand_over, const FastClockIndex& index) {
    std::map<SatId, double> out = fastClocksOf(hand_over, index);
    for (std::size_t k = 0; k < index.sat.size(); ++k)
        if (fast.clocks.solved[k]) out[index.sat[k]] += fast.clocks.change(static_cast<Eigen::Index>(k));
        else out.erase(index.sat[k]);
    return out;
}

std::vector<int> fastPhaseStations(const FastEpoch& fast, std::size_t n_clocks) {
    std::vector<int> out(n_clocks, 0);
    for (const FastStation& st : fast.stations)
        for (const FastSolve::LineOfSight& l : st.station.los)
            if (std::any_of(l.rows.begin(), l.rows.end(), [](const FastSolve::Row& r) { return !r.own.empty(); }))
                ++out[static_cast<std::size_t>(l.clock)];
    return out;
}

std::vector<int> fastPlacesOfColumns(const NetworkEstimator& est, const SolveHandOver& hand_over) {
    std::vector<int> out(static_cast<std::size_t>(est.numShared()), -1);
    for (std::size_t c = 0; c < out.size(); ++c) {
        const auto it = hand_over.shared_place.find(est.sharedColumnLabel(static_cast<Eigen::Index>(c)));
        if (it != hand_over.shared_place.end()) out[c] = it->second;
    }
    return out;
}

std::map<SatId, double> fastClockDifferences(const std::map<SatId, double>& a, const std::map<SatId, double>& b) {
    std::map<System, std::vector<double>> by_system;
    for (const auto& [sat, v] : a) {
        const auto it = b.find(sat);
        if (it != b.end() && std::isfinite(v) && std::isfinite(it->second)) by_system[sat.sys].push_back(v - it->second);
    }
    std::map<System, double> median;
    for (auto& [sys, d] : by_system) {
        if (d.size() < 3) continue;
        std::sort(d.begin(), d.end());
        const std::size_t h = d.size() / 2;
        median[sys] = d.size() % 2 == 1 ? d[h] : 0.5 * (d[h - 1] + d[h]);
    }
    std::map<SatId, double> out;
    for (const auto& [sat, v] : a) {
        const auto it = b.find(sat);
        const auto m = median.find(sat.sys);
        if (it != b.end() && m != median.end() && std::isfinite(v) && std::isfinite(it->second)) out[sat] = v - it->second - m->second;
    }
    return out;
}

void scoreFastClocks(const FastEpoch& fast, const SolveHandOver& hand_over, const FastClockIndex& index,
                     const std::map<SatId, double>& network, const GnssTime& time, double age_s, FastSolveShadowAge& s,
                     std::ofstream& trace) {
    ++s.epochs;
    s.rows += fast.rows;
    s.out.add(fast.out);
    if (!fast.clocks.ok) { ++s.failed; return; }
    for (const FastSolve::StationStates& st : fast.states)
        for (std::size_t j = 0; j < st.chi2.size(); ++j) {
            s.chi2 += st.chi2[j];
            s.freedom += st.freedom[j];
        }
    s.freedom -= fast.n_stations + static_cast<long long>(std::count(fast.clocks.solved.begin(), fast.clocks.solved.end(), char{1})) - 1;

    const std::vector<int> n_stations = fastPhaseStations(fast, index.sat.size());
    const std::map<SatId, double> diff = fastClockDifferences(fastSolvedClocks(fast, hand_over, index), network);
    const std::map<SatId, double> held_diff = fastClockDifferences(fastClocksOf(hand_over, index), network);
    for (std::size_t k = 0; k < index.sat.size(); ++k) {
        const SatId& sat = index.sat[k];
        const auto d = diff.find(sat);
        if (d == diff.end()) continue;
        ++s.clocks;
        s.sum_sq_m2 += d->second * d->second;
        if (n_stations[k] < kFastSolveShadowFewStations) {
            ++s.few;
            s.few_sum_sq_m2 += d->second * d->second;
        }
        if (std::abs(d->second) > kFarM) ++s.over_5mm;
        if (std::abs(d->second) > s.max_m) {
            s.max_m = std::abs(d->second);
            s.max_at = fmt::format("{} at {:.0f}", net::satKey(sat), time.tow);
        }
        if (!trace.is_open()) continue;
        const auto hd = held_diff.find(sat);
        trace << fmt::format("{},{:.3f},{:.0f},{},{:.3f},{:.3f},{:.3f},{:.3f},{}\n", time.week, time.tow, age_s, net::satKey(sat),
                             1e3 * d->second, 1e3 * fast.clocks.sigma(static_cast<Eigen::Index>(k)),
                             hd != held_diff.end() ? 1e3 * hd->second : std::nan(""),
                             1e3 * fast.clocks.change(static_cast<Eigen::Index>(k)), n_stations[k]);
    }
}

void logFastScore(spdlog::logger& log, const std::string& title, const FastSolveShadowAge& s) {
    const double many = static_cast<double>(std::max<long long>(s.clocks - s.few, 1));
    const double n = static_cast<double>(std::max<long long>(s.clocks, 1)), e = static_cast<double>(std::max<long long>(s.epochs, 1));
    log.info("Network ({}): {} epoch(s), {} not solved; {} clock(s) against the network's, "
             "between satellites: rms {:.2f} mm, {} beyond 5 mm ({:.2f} %), largest {:.1f} mm ({}); without the {} clock(s) seen "
             "in phase by fewer than {} stations: rms {:.2f} mm; data rows {} used, {} left out "
             "(no shared value {}, no station value {}, born again {}, let go {}, broken since the solve {}, broken unseen by the solve {}, back "
             "since the solve {}, other signal {}, no wind-up {}, no variance {}); "
             "residuals {:.2f} in units of their sigma; {:.1f} ms an epoch.",
             title, s.epochs, s.failed, s.clocks, 1e3 * std::sqrt(s.sum_sq_m2 / n), s.over_5mm,
             100.0 * static_cast<double>(s.over_5mm) / n, 1e3 * s.max_m, s.max_at.empty() ? "none" : s.max_at, s.few,
             kFastSolveShadowFewStations, 1e3 * std::sqrt(std::max(s.sum_sq_m2 - s.few_sum_sq_m2, 0.0) / many), s.rows,
             s.out.total(), s.out.no_shared, s.out.no_local, s.out.born_again, s.out.released, s.out.opened, s.out.only_here,
             s.out.returned, s.out.other_signal,
             s.out.no_windup, s.out.no_variance, std::sqrt(s.chi2 / static_cast<double>(std::max<long long>(s.freedom, 1))), s.wall_ms / e);
}

void networkFastSolveShadow(NetworkRun& run, const NetworkEpoch& ep) {
    if (!run.ctx.knobs.trace_fast_solve) return;
    // ---- From the run and the epoch ----
    const NetworkKnobs& knobs = run.ctx.knobs;
    FastSolveShadowCounters& counters = run.ctx.counters;   // written
    std::ofstream& trace = run.traces.fast_solve_trace;     // written
    const NetworkEstimator& est = run.engines.est;
    const std::vector<NetStation>& stations = run.setup.stations;
    const int n_threads = run.setup.parallel_on ? run.setup.n_threads : 1;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const SyncedEpoch& se = ep.se;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    auto taken = std::make_shared<SolveHandOver>();
    handOverValues(run, ep, *taken);
    handOverSights(run, ep, *taken);
    if (!taken->complete) return;
    counters.fss_kept.push_front(taken);
    while (counters.fss_kept.back()->t_s < now_s - kFastSolveShadowAgesS.back() - kHalfAnEpochS) counters.fss_kept.pop_back();
    const std::map<SatId, double> network = fastClocksOf(*taken, fastClockIndex(*taken));

    for (std::size_t a = 0; a < kFastSolveShadowAgesS.size(); ++a) {
        const auto held = std::find_if(counters.fss_kept.begin(), counters.fss_kept.end(), [&](const auto& h) {
            return std::abs(now_s - h->t_s - kFastSolveShadowAgesS[a]) < kHalfAnEpochS;
        });
        if (held == counters.fss_kept.end()) continue;
        const SolveHandOver& h = **held;
        FastSolveShadowAge& s = counters.fss_age[a];
        const auto t0 = std::chrono::steady_clock::now();
        const FastClockIndex index = fastClockIndex(h);
        const FastEpoch fast = fastSolveEpoch(knobs, stations, asm_res, fastPlacesOfColumns(est, h), h, index, now_s, true, n_threads);
        s.wall_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        scoreFastClocks(fast, h, index, network, se.time, kFastSolveShadowAgesS[a], s, trace);
    }
}

int networkFastSolveShadowRunEnd(const NetworkRunEndView& v) {
    if (!v.ctx.knobs.trace_fast_solve) return 0;
    const FastSolveShadowCounters& c = v.ctx.counters;
    for (std::size_t a = 0; a < kFastSolveShadowAgesS.size(); ++a)
        logFastScore(*v.log, fmt::format("fast solve, held values {:.0f} s old", kFastSolveShadowAgesS[a]), c.fss_age[a]);
    return 0;
}

}  // namespace GnssProcessor
