/**
 * @file FastEngine.cpp
 * @brief The seams of the fast process (include/network/solve/FastEngine.hpp).
 */
#include "network/solve/FastEngine.hpp"

#include "atmosphere/GlobalIonosphereMap.hpp"   // the station build's member
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "model/PppModel.hpp"                   // the station's wind-up counts
#include "network/assembly/LatchCauses.hpp"     // the names of what freed an arc
#include "network/assembly/StationBuild.hpp"
#include "network/assembly/StationSplit.hpp"    // networkStationDataRows
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/emit/FastProduct.hpp"         // fastProductState
#include "network/runend/RunEnd.hpp"
#include "network/solve/Estimator.hpp"
#include "network/solve/FastRows.hpp"
#include "network/solve/SolveHandOverFile.hpp"
#include "network/state/Entities.hpp"           // net::arcKey
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"
#include "rinex/MultiRinexSync.hpp"             // SyncedEpoch
#include "common/PppObservation.hpp"            // the phases a station tracks

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>

namespace GnssProcessor {

namespace {

constexpr double kOneEpochS = 0.5;       // two epochs of 1 s data are still told apart
constexpr double kNetworkEpochS = 30.0;  // the interval assumed until two epochs are known
constexpr double kWeekS = 604800.0;

/// Reads the hand-over of @p t_s and matches the wind-up with this process's own counts of that epoch.
void takeHandOver(const NetworkConfig::FastEngine& config, const NetworkFastEngineState& state, double t_s, FastHandOver& out,
                  FastEngineCounters& c) {
    out = FastHandOver{};
    const std::filesystem::path file = std::filesystem::path(config.hand_over_dir) / solveHandOverFileName(t_s);
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return;
    const SolveHandOverRead read = readSolveHandOver(file, state.names, out.values);
    if (!read.ok) {
        if (++c.fe_refused == 1) c.fe_refused_why = file.filename().string() + ": " + read.why;
        return;
    }
    out.ok = true;
    out.turns.resize(state.names.size());
    const auto counts = std::find_if(state.windup.begin(), state.windup.end(),
                                     [&](const FastWindUpCounts& w) { return std::abs(w.t_s - t_s) < kOneEpochS; });
    if (counts == state.windup.end()) return;   // before this process began: nothing can be compared
    for (std::size_t i = 0; i < out.turns.size() && i < out.values.sights.size(); ++i)
        for (const auto& [sat, sight] : out.values.sights[i]) {
            const auto here = counts->cycles[i].find(sat);
            if (here == counts->cycles[i].end() || std::abs(sight.windup_s - t_s) > kOneEpochS) continue;
            double part = 0.0;
            const int n = fastWholeTurns(here->second, sight.windup_cyc, part);
            out.turns[i][sat] = n;
            if (n != 0) ++c.fe_turned;
            c.fe_max_part_turn = std::max(c.fe_max_part_turn, part);
        }
}

/// Lists the hand-over files anew.
void listSolves(const std::string& folder, NetworkFastEngineState& state) {
    state.there = solveHandOverEpochs(folder);
    state.spacing_s = 0.0;
    for (std::size_t k = 1; k < state.there.size(); ++k) {
        const double d = state.there[k] - state.there[k - 1];
        if (d > kOneEpochS && (state.spacing_s <= 0.0 || d < state.spacing_s)) state.spacing_s = d;
    }
}

/// Puts the newest solve in use that is old enough at @p now_s and was not looked at before; without one the last goes on.
FastSolveInUse chooseSolve(const NetworkConfig::FastEngine& config, NetworkFastEngineState& state, double now_s, FastEngineCounters& c) {
    const double newest_s = now_s - config.age_s + kOneEpochS;
    const double oldest_s = now_s - config.max_age_s - kOneEpochS;
    // Files appear in the order of their epochs: with one there that is not old enough yet, every older one is there too.
    if (state.there.empty() || state.there.back() <= newest_s) listSolves(config.hand_over_dir, state);
    FastSolveInUse out;
    const double before_s = state.held.ok ? state.held.values.t_s : -1.0;
    const double looked_s = state.looked_s;
    for (auto it = std::upper_bound(state.there.begin(), state.there.end(), newest_s); it != state.there.begin();) {
        const double t_s = *--it;
        if (t_s <= looked_s + kOneEpochS || t_s < oldest_s) break;
        const FastProductState written = state.product ? fastProductState(*state.product, t_s) : FastProductState::Written;
        if (written == FastProductState::NotYet) continue;     // its biases are not there yet: looked at again
        state.looked_s = std::max(state.looked_s, t_s);
        if (written == FastProductState::Withheld) continue;   // the network did not emit it
        FastHandOver next;
        takeHandOver(config, state, t_s, next, c);
        if (!next.ok) continue;   // unreadable: the one before it, or the last
        state.held = std::move(next);
        out.use = FastSolveUse::TakenUp;
        break;
    }
    if (!state.held.ok) return out;
    out.t_s = state.held.values.t_s;
    if (out.use == FastSolveUse::TakenUp) {
        if (before_s >= 0.0)
            for (const double t_s : state.there)
                if (t_s > before_s + kOneEpochS && t_s < out.t_s - kOneEpochS) out.passed_s.push_back(t_s);
        return out;
    }
    const bool next_due = state.spacing_s > 0.0 && out.t_s + state.spacing_s <= newest_s;
    out.use = out.t_s < oldest_s ? FastSolveUse::TooOld : next_due ? FastSolveUse::Missing : FastSolveUse::GoesOn;
    return out;
}

/// Counts what became of the solve in use.
void countUse(const FastSolveInUse& in_use, double now_s, FastEngineCounters& c) {
    switch (in_use.use) {
        case FastSolveUse::None:    ++c.fe_none; break;
        case FastSolveUse::TakenUp: ++c.fe_taken; break;
        case FastSolveUse::GoesOn:  ++c.fe_goes_on; break;
        case FastSolveUse::Missing: ++c.fe_missing; break;
        case FastSolveUse::TooOld:  ++c.fe_too_old; break;
    }
    c.fe_passed += static_cast<long long>(in_use.passed_s.size());
    if (in_use.usable()) c.fe_oldest_s = std::max(c.fe_oldest_s, now_s - in_use.t_s);
}

/// The clocks of an epoch with the stations behind them.
std::vector<FastClock> clocksOf(const FastEpoch& fast, const SolveHandOver& hand_over) {
    const FastClockIndex index = fastClockIndex(hand_over);
    const std::map<SatId, double> clocks = fastSolvedClocks(fast, hand_over, index);
    const std::vector<int> n_stations = fastPhaseStations(fast, index.sat.size());
    std::map<SatId, int> in_solve;
    for (const auto& sights : hand_over.sights)
        for (const auto& [sat, sight] : sights)
            if (!sight.phase.empty()) ++in_solve[sat];
    std::vector<FastClock> out;
    for (std::size_t k = 0; k < index.sat.size(); ++k)
        if (const auto clock = clocks.find(index.sat[k]); clock != clocks.end())
            out.push_back(FastClock{index.sat[k], clock->second, fast.clocks.sigma(static_cast<Eigen::Index>(k)), n_stations[k], in_solve[index.sat[k]]});
    return out;
}

/// One epoch's rows of network_fast_clocks.csv.
void writeFastClocks(const std::vector<FastClock>& clocks, const GnssTime& time, double age_s, std::ofstream& trace) {
    if (!trace.is_open()) return;
    for (const FastClock& c : clocks)
        trace << fmt::format("{},{:.3f},{:.0f},{},{:.5f},{:.3f},{},{}\n", time.week, time.tow, age_s, net::satKey(c.sat), c.clock_m, 1e3 * c.sigma_m,
                             c.stations, c.solve_stations);
}

/// Notes each phase signal of a station's epoch: its stretch goes on, or begins when it was not there at the epoch before.
void noteTracked(const std::vector<PppObservation>& observations, double before_s, double now_s, std::map<SatSignalId, FastTracked>& tracked) {
    for (const PppObservation& o : observations) {
        const std::optional<SatId> sat = SatId::parse(o.satellite);
        if (!sat) continue;
        for (const auto& [code, value] : o.raw_observed) {
            if (code.empty() || code[0] != 'L' || value == 0.0 || !std::isfinite(value)) continue;
            const std::optional<SignalId> signal = SignalId::fromObsCode(sat->sys, code);
            if (!signal) continue;
            FastTracked& t = tracked[SatSignalId{*sat, *signal}];
            if (t.last_s < 0.0 || std::abs(t.last_s - before_s) > kOneEpochS) t.since_s = now_s;
            t.last_s = now_s;
        }
    }
}

/// The epochs from the next one on at which the wide-lane test still waits, @p elapsed_s after this process's first epoch.
int epochsToWait(double wait_s, double elapsed_s, double dt_s) {
    const double left_s = wait_s - elapsed_s - dt_s;
    return left_s > 0.0 ? static_cast<int>(std::ceil(left_s / dt_s - 1e-6)) : 0;
}

/// The names of what freed an arc.
std::string causesOf(std::uint16_t bits) {
    std::string out;
    for (std::size_t i = 0; i < std::size(kLatchCauseRows); ++i)
        if ((bits >> i) & 1u) out += (out.empty() ? "" : "|") + std::string(kLatchCauseRows[i].name);
    return out.empty() ? "none" : out;
}

/// Every break up to the epoch of the solve in use gets its verdict: its arc there began at or after the break, or the break passed
/// unseen.  Without its arc there it gets none, now or later.
void judgeBreaks(NetworkFastEngineState& state, const GnssTime& time, FastEngineCounters& c, NetworkRunTraces& traces) {
    const SolveHandOver& solve = state.held.values;
    for (std::size_t i = 0; i < state.unjudged.size() && i < solve.sights.size(); ++i)
        for (auto it = state.unjudged[i].begin(); it != state.unjudged[i].end();) {
            const auto& [id, broke] = *it;
            if (broke.t_s > solve.t_s + kOneEpochS) { ++it; continue; }   // the solve is older
            const auto sight = solve.sights[i].find(id.sat);
            const HandOverArc* arc = nullptr;
            if (sight != solve.sights[i].end())
                for (const HandOverArc& a : sight->second.arcs)
                    if (a.signal == id.signal) arc = &a;
            if (arc == nullptr) { it = state.unjudged[i].erase(it); continue; }
            const bool shared = arc->start_s >= broke.t_s;
            ++(shared ? c.fe_breaks_shared : c.fe_breaks_alone);
            traces.emitEvent(time, "FAST", shared ? "break_shared" : "break_alone", net::satKey(id.sat), state.names[i], std::nullopt, std::nullopt,
                             shared ? "taken_up" : "left_out",
                             fmt::format("signal={};cause={};broke_tow={:.1f}", net::signalKey(id.signal), causesOf(broke.causes), std::fmod(broke.t_s, kWeekS)));
            it = state.unjudged[i].erase(it);
        }
}

}  // namespace

bool networkFastEngineOn(const NetworkRun& run) { return run.ctx.carry.fast_engine != nullptr; }

void networkFastEngineArm(NetworkRun& run) {
    const NetworkConfig::FastEngine& config = run.config.getNetworkConfig().fast_engine;
    if (config.hand_over_dir.empty()) return;
    run.ctx.carry.fast_engine = std::make_unique<NetworkFastEngineState>();
    NetworkFastEngineState& state = *run.ctx.carry.fast_engine;   // written
    for (const NetStation& st : run.setup.stations) state.names.push_back(st.name);
    state.broken.resize(state.names.size());
    state.unjudged.resize(state.names.size());
    state.tracked.resize(state.names.size());
    // The countdown of a resumed network; the interval is known from the second epoch on (networkFastEngineNote).
    run.ctx.carry.resume_slip_warmup_left = static_cast<int>(std::ceil(config.mw_wait_s / kNetworkEpochS));
    run.log->warn("Network (fast process): this run solves no network.  At every epoch it solves the satellite clocks with everything "
                  "else held at the newest hand-over in {} that is at least {:.0f} s old, and at none older than {:.0f} s.",
                  config.hand_over_dir, config.age_s, config.max_age_s);
}

int fastWholeTurns(double here, double there, double& part) {
    const double turns = std::round(here - there);
    part = std::abs(here - there - turns);
    return static_cast<int>(turns);
}

void networkFastEngineNote(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkFastEngineState& state = *run.ctx.carry.fast_engine;   // written
    FastEngineCounters& c = run.ctx.counters;                     // written
    const double keep_s = run.config.getNetworkConfig().fast_engine.max_age_s + 2.0 * kOneEpochS;   // the oldest solve that may be taken up
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::set<std::pair<int, std::string>>& freed = ep.events.slip.relevel.free_ambs;
    const std::map<std::pair<int, std::string>, std::uint16_t>& causes = ep.events.slip.relevel.free_cause;
    const std::vector<bool>& present = ep.pass_a.present;
    const std::vector<std::vector<PppObservation>>& modeled = ep.pass_a.modeled;
    const double wait_s = run.config.getNetworkConfig().fast_engine.mw_wait_s;
    int& warmup_left = run.ctx.carry.resume_slip_warmup_left;     // written
    const double dt_s = ep.clock.dt;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (state.first_s < 0.0) state.first_s = now_s;
    if (dt_s > 0.0) warmup_left = epochsToWait(wait_s, now_s - state.first_s, dt_s);
    for (std::size_t i = 0; i < state.tracked.size() && i < modeled.size(); ++i)
        if (present[i]) noteTracked(modeled[i], state.before_s, now_s, state.tracked[i]);
    state.before_s = now_s;
    for (const auto& [station, amb_key] : freed) {
        const std::optional<ArcId> arc = net::arcKey(station, amb_key);
        if (!arc || station < 0 || static_cast<std::size_t>(station) >= state.broken.size()) continue;
        const SatSignalId id{arc->sat, arc->signal};
        state.broken[static_cast<std::size_t>(station)][id] = now_s;
        const auto cause = causes.find({station, amb_key});
        state.unjudged[static_cast<std::size_t>(station)].emplace(id, FastBreak{now_s, cause != causes.end() ? cause->second : std::uint16_t{0}});
        ++c.fe_breaks;
    }
    FastWindUpCounts counts;
    counts.t_s = now_s;
    counts.cycles.resize(stations.size());
    for (std::size_t i = 0; i < stations.size(); ++i) {
        if (!present[i] || !stations[i].model) continue;
        for (const auto& [name, arc] : stations[i].model->antenna().windUpArcs()) {
            if (std::abs(arc.epoch_s - now_s) > kOneEpochS) continue;   // not seen at this epoch
            if (const std::optional<SatId> sat = SatId::parse(name)) counts.cycles[i][*sat] = arc.cycles;
        }
    }
    state.windup.push_front(std::move(counts));
    while (state.windup.back().t_s < now_s - keep_s) state.windup.pop_back();
}

FastSolveInUse networkFastEngineTake(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkFastEngineState& state = *run.ctx.carry.fast_engine;   // written
    FastEngineCounters& c = run.ctx.counters;                     // written
    std::vector<NetStation>& stations = run.setup.stations;       // written: receiver phase biases
    NetworkRunTraces& traces = run.traces;                        // written: the verdicts' events
    const NetworkConfig::FastEngine& config = run.config.getNetworkConfig().fast_engine;
    const GnssTime& time = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    ++c.fe_epochs;
    const FastSolveInUse in_use = chooseSolve(config, state, now_s, c);
    countUse(in_use, now_s, c);
    if (in_use.use == FastSolveUse::TakenUp) judgeBreaks(state, time, c, traces);
    takeHandOver(config, state, now_s, state.same, c);
    for (const FastHandOver* h : {&state.held, &state.same}) {
        if (!h->ok) continue;
        for (std::size_t i = 0; i < stations.size() && i < h->values.local.size(); ++i)
            for (const auto& [ref, value] : h->values.local[i]) {
                if (ref.kind != NetworkParamKind::RxPhaseBias || findParam(stations[i].params, ref) >= 0) continue;
                LocalSlot slot;
                slot.ref = ref;
                if (addParam(stations[i].params, slot)) ++c.fe_phase_biases;
            }
    }
    return in_use;
}

void networkFastEngineLayout(NetworkRun& run, const NetworkEpoch& ep, EpochPassA& pass_a) {
    // ---- From the run and the epoch ----
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<bool>& present = ep.pass_a.present;
    std::set<std::string>& shared_phase_keys = pass_a.shared_phase_keys;   // written
    // ---- End of the bindings ----
    shared_phase_keys.clear();
    for (std::size_t i = 0; i < stations.size(); ++i) {
        if (!present[i]) continue;
        for (const auto& kv : stations[i].params.shared.sat_phase_bias) shared_phase_keys.insert(satPhaseBiasText(kv.first));
    }
}

void networkFastEngineRows(NetworkRun& run, const NetworkEpoch& ep, EpochAssembly& assembly) {
    // ---- From the run and the epoch ----
    NetworkSetupResult& setup = run.setup;                     // written: the stations' births
    const NetworkEstimator& est = run.engines.est;
    const std::vector<bool>& present = ep.pass_a.present;
    std::vector<StationAssembly>& asm_res = assembly.asm_res;  // written
    // ---- End of the bindings ----
    std::vector<NetStation>& stations = setup.stations;
    asm_res = std::vector<StationAssembly>(stations.size());
    const int n = static_cast<int>(stations.size());
    static const std::unique_ptr<GlobalIonosphereMap> kNoMap;   // the data rows read no ionosphere map
    #pragma omp parallel for schedule(dynamic) num_threads(setup.n_threads) if(setup.parallel_on)
    for (int i = 0; i < n; ++i) {
        const std::size_t si = static_cast<std::size_t>(i);
        if (!present[si]) continue;
        StationAssembly& R = asm_res[si];
        StationBuild build{run.ctx, run.config, est, setup, ep.se, ep.clock, ep.pass_a, ep.events, kNoMap, i, stations[si], R};
        try {
            R.ok = networkStationDataRows(build) == StationStep::Next;
        } catch (const std::exception& ex) {
            R.ok = false;
            R.threw = true;
            R.err = ex.what();
        }
    }
}

std::vector<FastClock> networkFastEngineSolve(NetworkRun& run, const NetworkEpoch& ep, const FastSolveInUse& in_use) {
    // ---- From the run and the epoch ----
    const NetworkKnobs& knobs = run.ctx.knobs;
    const NetworkFastEngineState& state = *run.ctx.carry.fast_engine;
    FastEngineCounters& c = run.ctx.counters;            // written
    std::ofstream& trace = run.traces.fast_solve_trace;  // written
    std::ofstream& clocks_trace = run.traces.fast_clocks_trace;   // written
    const NetworkEstimator& est = run.engines.est;
    const std::vector<NetStation>& stations = run.setup.stations;
    const int n_threads = run.setup.parallel_on ? run.setup.n_threads : 1;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const GnssTime& time = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const double age_s = now_s - in_use.t_s;
    // ---- End of the bindings ----
    const FastClockIndex network_index = fastClockIndex(state.same.values);
    const std::map<SatId, double> network = state.same.ok ? fastClocksOf(state.same.values, network_index) : std::map<SatId, double>{};
    const auto solve = [&](const FastHandOver& h, double age, FastSolveShadowAge& score) {
        const auto t0 = std::chrono::steady_clock::now();
        const FastClockIndex index = fastClockIndex(h.values);
        const FastReader reader{true, &state.broken, &h.turns, &state.tracked};
        FastEpoch fast = fastSolveEpoch(knobs, stations, asm_res, fastPlacesOfColumns(est, h.values), h.values, index, now_s, true, n_threads, reader);
        score.wall_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        scoreFastClocks(fast, h.values, index, network, time, age, score, trace);
        return fast;
    };
    std::vector<FastClock> clocks;
    if (in_use.usable()) {
        const FastEpoch fast = solve(state.held, age_s, c.fe_age);
        if (fast.clocks.ok) {
            ++c.fe_solved;
            clocks = clocksOf(fast, state.held.values);
            writeFastClocks(clocks, time, age_s, clocks_trace);
        }
    }
    if (state.same.ok) (void)solve(state.same, 0.0, c.fe_same);
    return clocks;
}

void networkFastEngineClose(NetworkRun& run, const NetworkEpoch& ep) {
    run.ctx.counters.prev_week = ep.se.time.week;
    run.ctx.counters.prev_tow = ep.se.time.tow;
}

int networkFastEngineRunEnd(const NetworkRunEndView& v) {
    if (v.ctx.carry.fast_engine == nullptr) return 0;
    const FastEngineCounters& c = v.ctx.counters;
    v.log->info("Network (fast process): {} epoch(s), {} with clocks.  A newer solve was taken up at {}; the last one went on at {}, and at {} "
                "more although the next was due; {} had no clocks because the last one was too old, {} because none had been there yet.  {} "
                "solve(s) were never used; the oldest in use was {:.0f} s old.",
                c.fe_epochs, c.fe_solved, c.fe_taken, c.fe_goes_on, c.fe_missing, c.fe_too_old, c.fe_none, c.fe_passed, c.fe_oldest_s);
    v.log->info("Network (fast process): {} file(s) refused{}; {} line(s) of sight had their wind-up matched by whole turns, the largest part of a "
                "turn left {:.4f}; {} receiver phase bias(es) created from a hand-over.",
                c.fe_refused, c.fe_refused > 0 ? " (" + c.fe_refused_why + ")" : "", c.fe_turned, c.fe_max_part_turn, c.fe_phase_biases);
    v.log->info("Network (fast process): {} break(s) of arcs while tracked: {} the slow engine cut too, {} only this process, {} without a verdict (the "
                "next solve does not have the arc, or none was taken up any more).",
                c.fe_breaks, c.fe_breaks_shared, c.fe_breaks_alone, c.fe_breaks - c.fe_breaks_shared - c.fe_breaks_alone);
    logFastScore(*v.log, "fast process, the network's values of the same epoch", c.fe_same);
    logFastScore(*v.log, fmt::format("fast process, held values at least {:.0f} s old", v.config.getNetworkConfig().fast_engine.age_s), c.fe_age);
    return 0;
}

}  // namespace GnssProcessor
