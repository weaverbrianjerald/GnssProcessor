/**
 * @file SolveHandOver.cpp
 * @brief What one finished network solve hands on (include/network/solve/SolveHandOver.hpp).
 */
#include "network/solve/SolveHandOver.hpp"

#include "math/TimeUtils.hpp"                   // continuousGpsSeconds
#include "model/PppModel.hpp"                   // the station's wind-up accumulator
#include "network/ar/RingFix.hpp"               // the pairs held at whole numbers
#include "network/assembly/Contributions.hpp"   // RowTag, ContributionKind
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"          // NetStation, StationAssembly, LocalCarry
#include "network/driver/SetupResult.hpp"
#include "network/solve/SolveHandOverFile.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/solve/Estimator.hpp"          // sharedColumnLabel, reconstructStation, normals
#include "network/solve/PhaseDatum.hpp"         // networkIsGaugePinned
#include "network/state/Entities.hpp"           // net::get
#include "network/state/RunContext.hpp"
#include "network/state/StationParams.hpp"      // LocalSlot, pendingReseed
#include "products/NetworkProductEmitter.hpp"   // NetworkSolutionEpoch

#include <Eigen/Dense>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <tuple>

#include <spdlog/spdlog.h>

namespace GnssProcessor {

namespace {

/// Every 10th hand-over gives its ionosphere-free sigmas to the run-end line.
constexpr long long kSigmaEvery = 10;

bool isAmbiguity(const ParamRef& r) { return r.kind == NetworkParamKind::Ambiguity && r.form == ParamForm::None; }

/// Whether a local state is free at every epoch, so that no hand-over holds it.
bool freeAtEveryEpoch(const ParamRef& r) {
    return r.kind == NetworkParamKind::SlantIono || (r.kind == NetworkParamKind::RxClock && r.form == ParamForm::None);
}

/// Whether the station entered the epoch's solve with local columns.
bool inSolve(const NetworkEpoch& ep, std::size_t i) {
    const EpochAssembly& a = ep.assembly;
    return i < a.asm_res.size() && i < a.est_index_of.size() && a.est_index_of[i] >= 0 && a.asm_res[i].ok
        && a.asm_res[i].A_r.cols() > 0;
}

/// Takes the marks off a solution that hold for its own emission only: the steps it declares.
void clearOneTimeMarks(NetworkSolutionEpoch& sol) {
    for (NetworkSatSolution& s : sol.sats) {
        s.record_step_m = 0.0;
        s.level_step_m = 0.0;
        s.cb_level_step_m.clear();
    }
}

void addOnce(std::vector<SignalId>& list, const SignalId& s) {
    if (std::find(list.begin(), list.end(), s) == list.end()) list.push_back(s);
}

/// The lines of sight of one station in the solve: their covariances and signals, and the deviations of its values.
void stationSights(const NetStation& st, const StationAssembly& R, const NetworkNormalEquations& kernel, std::size_t slot_index,
                   std::map<ParamRef, HandOverValue, ParamRefLess>& values, std::map<SatId, HandOverSight>& sights) {
    struct Own {
        std::vector<Eigen::Index> col;   // the held states' columns, then the ionosphere's
        std::vector<ParamRef>     ref;   // the held states
        std::vector<Eigen::Index> iono;
    };
    std::map<SatId, Own> own;
    std::vector<Eigen::Index> common_col;
    std::vector<ParamRef> common_ref;
    for (const auto& [slot, col] : R.h2local) {
        const ParamRef& ref = st.params.slots[static_cast<std::size_t>(slot)].ref;
        if (ref.sat.valid()) {
            Own& o = own[ref.sat];
            if (freeAtEveryEpoch(ref)) { o.iono.push_back(col); continue; }
            o.col.push_back(col);
            o.ref.push_back(ref);
        } else if (!freeAtEveryEpoch(ref)) {
            common_col.push_back(col);
            common_ref.push_back(ref);
        }
    }

    const Eigen::VectorXd common_var = kernel.stationConditionalVarianceDiag(slot_index, common_col);
    for (std::size_t k = 0; k < common_ref.size() && static_cast<Eigen::Index>(k) < common_var.size(); ++k)
        if (const double v = common_var(static_cast<Eigen::Index>(k)); v > 0.0 && std::isfinite(v))
            if (const auto it = values.find(common_ref[k]); it != values.end()) it->second.sigma = std::sqrt(v);

    const Eigen::MatrixXd N = kernel.stationLocalNormals(slot_index);
    for (auto& [sat, o] : own) {
        HandOverSight& s = sights[sat];
        s.ref = std::move(o.ref);
        const std::size_t held = o.col.size();
        o.col.insert(o.col.end(), o.iono.begin(), o.iono.end());
        const Eigen::Index n = static_cast<Eigen::Index>(o.col.size()), nh = static_cast<Eigen::Index>(held);
        Eigen::MatrixXd block(n, n);
        for (Eigen::Index a = 0; a < n; ++a)
            for (Eigen::Index b = 0; b < n; ++b)
                block(a, b) = N(o.col[static_cast<std::size_t>(a)], o.col[static_cast<std::size_t>(b)]);
        const Eigen::LLT<Eigen::MatrixXd> llt(block);
        if (nh > 0 && llt.info() == Eigen::Success) {
            const Eigen::MatrixXd inverse = llt.solve(Eigen::MatrixXd::Identity(n, nh)).topRows(nh);
            if (inverse.allFinite() && inverse.diagonal().minCoeff() > 0.0) s.cov = 0.5 * (inverse + inverse.transpose());
        }
        for (std::size_t k = 0; k < s.ref.size(); ++k) {
            if (isAmbiguity(s.ref[k])) s.arcs.push_back(HandOverArc{s.ref[k].signal, -1.0, false});
            if (s.cov.size() == 0) continue;
            if (const auto it = values.find(s.ref[k]); it != values.end())
                it->second.sigma = std::sqrt(s.cov(static_cast<Eigen::Index>(k), static_cast<Eigen::Index>(k)));
        }
    }
    for (Eigen::Index r = 0; r < R.n_data_rows && static_cast<std::size_t>(r) < R.row_tags.size(); ++r) {
        const RowTag& tag = R.row_tags[static_cast<std::size_t>(r)];
        const auto it = sights.find(tag.sat);
        if (it == sights.end()) continue;
        const bool code = tag.kind == ContributionKind::DataCode || tag.kind == ContributionKind::DataCodeCompanion;
        const bool phase = tag.kind == ContributionKind::DataPhase || tag.kind == ContributionKind::DataPhaseSecond;
        if (code) addOnce(it->second.code, tag.signal);
        else if (phase) addOnce(it->second.phase, tag.signal);
    }
}

/// When a pinned arc's admitted run began, by the arc ledger; -1 when it is not known.  A resumed run's ledger begins
/// empty and admits every arc at the first epoch: that is the start of its book, not of the arc.
double admittedRunStartS(const NetworkRunContext& ctx, const ArcRecord* r) {
    if (r == nullptr || r->t_adm_run_start_s < 0.0) return -1.0;
    if (ctx.carry.resume.adm && r->t_adm_run_start_s <= ctx.counters.sho_first_s) return -1.0;
    return r->t_adm_run_start_s;
}

/// When a carried arc was last re-levelled; -1 when before this run.
double carriedStartS(const LocalCarry& c) { return c.relevel_s > 0.0 ? c.relevel_s : c.birth_s > 0.0 ? c.birth_s : -1.0; }

/// The start and the release of a station's arcs, and its wind-up, from their owners.
void stationArcs(const NetworkRunContext& ctx, const std::vector<NetStation>& stations, int station,
                 std::map<SatId, HandOverSight>& sights) {
    const NetStation& st = stations[static_cast<std::size_t>(station)];
    const net::ArcTable& arc_rows = ctx.entities.arcs;
    const std::map<ArcId, double>& freed_s = ctx.counters.sho_freed_s;
    for (auto& [sat, s] : sights)
        for (HandOverArc& a : s.arcs) {
            const ArcId id{StationId{station}, sat, a.signal};
            const auto row = arc_rows.find(id);
            const net::ArcState* const arc = row != arc_rows.end() ? &row->second : nullptr;
            const bool pinned = networkIsGaugePinned(stations, ctx.knobs.phase_datum_prioritized, static_cast<std::size_t>(station),
                                                     net::satKey(sat), net::signalKey(a.signal));
            const bool carried = arc != nullptr && arc->amb.has_value();
            a.released = (!pinned && !carried) || pendingReseed(st.params, SatSignalId{sat, a.signal});
            if (pinned) a.start_s = admittedRunStartS(ctx, arc != nullptr && arc->ledger ? &*arc->ledger : nullptr);
            else if (carried) a.start_s = carriedStartS(*arc->amb);
            if (const auto f = freed_s.find(id); f != freed_s.end()) a.start_s = std::max(a.start_s, f->second);
        }
    if (!st.model) return;
    for (const auto& [name, arc] : st.model->antenna().windUpArcs()) {
        const std::optional<SatId> sat = SatId::parse(name);
        const auto it = sat ? sights.find(*sat) : sights.end();
        if (it == sights.end()) continue;
        it->second.windup_cyc = arc.cycles;
        it->second.windup_s = arc.epoch_s;
    }
}

/// The pairs the ring fix holds now.
std::vector<HandOverLink> heldLinks(const NetworkRingFix* rf) {
    std::vector<HandOverLink> out;
    if (rf == nullptr) return out;
    for (const auto& [id, link] : rf->links) {
        if (!link.held) continue;
        const std::optional<SatId> sat = SatId::parse(id.sat);
        if (!sat) continue;
        const std::optional<SignalId> s1 = SignalId::fromObsCode(sat->sys, id.sig1), s2 = SignalId::fromObsCode(sat->sys, id.sig2);
        if (s1 && s2) out.push_back(HandOverLink{id.station, *sat, *s1, *s2, link.n1, link.n2, link.decided_s});
    }
    return out;
}

/// The bytes of numbers in a hand-over (its labels and the solution left out).
double handOverBytes(const SolveHandOver& L) {
    double n = 8.0 * static_cast<double>(L.shared_value.size()) + static_cast<double>(L.links.size() * sizeof(HandOverLink));
    for (const auto& m : L.local) n += static_cast<double>(m.size() * (sizeof(ParamRef) + sizeof(HandOverValue)));
    for (const auto& m : L.sights)
        for (const auto& [sat, s] : m)
            n += static_cast<double>(sizeof(HandOverSight) + s.ref.size() * sizeof(ParamRef) + s.arcs.size() * sizeof(HandOverArc)
                                     + (s.code.size() + s.phase.size()) * sizeof(SignalId))
               + 8.0 * static_cast<double>(s.cov.size());
    return n;
}

/// Writes a hand-over into the folder of network.solve_hand_over_dir and counts; the first failure is said at once.
void writeToFolder(const std::string& dir, const SolveHandOver& hand_over, const std::vector<NetStation>& stations, spdlog::logger& log,
                   SolveHandOverCounters& c) {
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::string> names;
    names.reserve(stations.size());
    for (const NetStation& st : stations) names.push_back(st.name);
    std::error_code ec;
    if (c.sho_files + c.sho_files_failed == 0) std::filesystem::create_directories(dir, ec);
    std::string why;
    if (writeSolveHandOver(std::filesystem::path(dir) / solveHandOverFileName(hand_over.t_s), hand_over, names, why)) ++c.sho_files;
    else if (++c.sho_files_failed == 1) log.warn("Network (solve hand-over): not written: {}.  Said once; the run end counts.", why);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    c.sho_file_ms += ms;
    c.sho_max_file_ms = std::max(c.sho_max_file_ms, ms);
}

/// The largest difference of a station's data rows between the handed values, put back by name, and the solve's.
double largestRowDifference(const NetworkEstimator& est, const NetStation& st, const StationAssembly& R, const Eigen::VectorXd& x_s,
                            const Eigen::VectorXd& x_r, const SolveHandOver& L,
                            const std::map<ParamRef, HandOverValue, ParamRefLess>& held) {
    Eigen::VectorXd d_s(x_s.size()), d_r = Eigen::VectorXd::Zero(x_r.size());
    for (Eigen::Index c = 0; c < x_s.size(); ++c)
        d_s(c) = L.shared_value[static_cast<std::size_t>(L.shared_place.at(est.sharedColumnLabel(c)))] - x_s(c);
    for (const auto& [slot, col] : R.h2local) {
        const LocalSlot& s = st.params.slots[static_cast<std::size_t>(slot)];
        if (!freeAtEveryEpoch(s.ref)) d_r(col) = held.at(s.ref).value - s.x_lin - x_r(col);
    }
    if (R.n_data_rows <= 0) return 0.0;
    return (R.A_s.topRows(R.n_data_rows) * d_s + R.A_r.topRows(R.n_data_rows) * d_r).cwiseAbs().maxCoeff();
}

}  // namespace

bool ParamRefLess::operator()(const ParamRef& a, const ParamRef& b) const {
    const auto key = [](const ParamRef& r) {
        return std::tie(r.kind, r.form, r.sys, r.sat, r.signal, r.signal_b, r.band, r.band_b, r.glo_slot, r.axis, r.core);
    };
    return key(a) < key(b);
}

void handOverValues(const NetworkRun& run, const NetworkEpoch& ep, SolveHandOver& hand_over) {
    const NetworkEstimator& est = run.engines.est;
    const std::vector<NetStation>& stations = run.setup.stations;
    const Eigen::VectorXd& x_emit = ep.x_emit();
    hand_over.valid = false;
    hand_over.complete = false;
    hand_over.sights.clear();
    hand_over.links.clear();
    if (x_emit.size() != est.numShared()) return;

    const std::size_t n_sh = static_cast<std::size_t>(est.numShared());
    hand_over.shared_label.resize(n_sh);
    hand_over.shared_value.resize(n_sh);
    hand_over.shared_place.clear();
    for (std::size_t c = 0; c < n_sh; ++c) {
        hand_over.shared_label[c] = est.sharedColumnLabel(static_cast<Eigen::Index>(c));
        hand_over.shared_value[c] = x_emit(static_cast<Eigen::Index>(c));
        hand_over.shared_place.emplace(hand_over.shared_label[c], static_cast<int>(c));
    }
    hand_over.local.assign(stations.size(), {});
    for (std::size_t i = 0; i < stations.size(); ++i) {
        if (!inSolve(ep, i)) continue;
        const StationAssembly& R = ep.assembly.asm_res[i];
        const Eigen::VectorXd x_r = est.reconstructStation(static_cast<std::size_t>(ep.assembly.est_index_of[i]), x_emit);
        if (x_r.size() != R.A_r.cols()) continue;
        for (const auto& [slot_index, col] : R.h2local) {
            const LocalSlot& slot = stations[i].params.slots[static_cast<std::size_t>(slot_index)];
            if (!freeAtEveryEpoch(slot.ref))
                hand_over.local[i].emplace(slot.ref, HandOverValue{slot.x_lin + x_r(col), slot.x_lin});
        }
    }
    auto kept = std::make_shared<NetworkSolutionEpoch>(ep.prep.sol);
    clearOneTimeMarks(*kept);
    hand_over.sol = std::move(kept);
    hand_over.sigma0 = ep.solve.sigma0_adapt;
    hand_over.t_s = ep.clock.pl_now_s;
    hand_over.valid = true;
}

void handOverSights(const NetworkRun& run, const NetworkEpoch& ep, SolveHandOver& hand_over) {
    const std::vector<NetStation>& stations = run.setup.stations;
    const NetworkNormalEquations& kernel = run.engines.est.normals();
    if (!hand_over.valid || hand_over.t_s != ep.clock.pl_now_s || hand_over.local.size() != stations.size()) return;
    hand_over.sights.assign(stations.size(), {});
    #pragma omp parallel for schedule(dynamic) num_threads(run.setup.n_threads) if(run.setup.parallel_on)
    for (int i = 0; i < static_cast<int>(stations.size()); ++i) {
        const std::size_t si = static_cast<std::size_t>(i);
        if (!inSolve(ep, si) || hand_over.local[si].empty()) continue;
        try {
            stationSights(stations[si], ep.assembly.asm_res[si], kernel, static_cast<std::size_t>(ep.assembly.est_index_of[si]),
                          hand_over.local[si], hand_over.sights[si]);
            stationArcs(run.ctx, stations, i, hand_over.sights[si]);
        } catch (const std::exception&) {
            hand_over.sights[si].clear();   // a reader finds the station's values without a sigma, and holds none of them
        }
    }
    hand_over.links = heldLinks(run.ctx.carry.ring_fix.get());
    hand_over.complete = true;
}

double handOverIonoFreeSigma(const HandOverSight& sight, const SignalId& signal_1, const SignalId& signal_2, double gamma) {
    if (sight.cov.rows() != static_cast<Eigen::Index>(sight.ref.size()) || sight.ref.empty() || !(gamma > 1.0)) return -1.0;
    Eigen::VectorXd a = Eigen::VectorXd::Zero(sight.cov.rows());
    int found = 0;
    for (std::size_t k = 0; k < sight.ref.size(); ++k) {
        const ParamRef& r = sight.ref[k];
        double& c = a(static_cast<Eigen::Index>(k));
        if (r.kind == NetworkParamKind::PhaseColour) c = 1.0;   // one state for every band of the line of sight
        else if (isAmbiguity(r) && r.signal == signal_1) { c = gamma / (gamma - 1.0); ++found; }
        else if (isAmbiguity(r) && r.signal == signal_2) { c = -1.0 / (gamma - 1.0); ++found; }
    }
    const double var = a.dot(sight.cov * a);
    return found == 2 && var >= 0.0 ? std::sqrt(var) : -1.0;
}

void networkSolveHandOverNote(NetworkRun& run, const NetworkEpoch& ep) {
    const NetworkKnobs& knobs = run.ctx.knobs;
    if (!knobs.trace_hand_over && !knobs.trace_fast_solve && run.config.getNetworkConfig().solve_hand_over_dir.empty()) return;
    // ---- From the run and the epoch ----
    SolveHandOverCounters& c = run.ctx.counters;   // written
    const std::set<std::pair<int, std::string>>& freed = ep.events.slip.relevel.free_ambs;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (c.sho_first_s < 0.0) c.sho_first_s = now_s;
    for (const auto& [station, amb_key] : freed)
        if (const std::optional<ArcId> arc = net::arcKey(station, amb_key)) c.sho_freed_s[*arc] = now_s;
}

void networkSolveHandOverCheck(NetworkRun& run, const NetworkEpoch& ep) {
    const std::string& dir = run.config.getNetworkConfig().solve_hand_over_dir;
    if (!run.ctx.knobs.trace_hand_over && dir.empty()) return;
    // ---- From the run and the epoch ----
    SolveHandOverCounters& c = run.ctx.counters;   // written
    const NetworkEstimator& est = run.engines.est;
    const std::vector<NetStation>& stations = run.setup.stations;
    const Eigen::VectorXd& x_emit = ep.x_emit();
    // ---- End of the bindings ----
    const auto t0 = std::chrono::steady_clock::now();
    SolveHandOver hand_over;
    handOverValues(run, ep, hand_over);
    handOverSights(run, ep, hand_over);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (!hand_over.complete) return;
    if (!dir.empty()) writeToFolder(dir, hand_over, stations, *run.log, c);
    if (!run.ctx.knobs.trace_hand_over) return;

    c.sho_wall_ms += ms;
    c.sho_max_wall_ms = std::max(c.sho_max_wall_ms, ms);
    c.sho_max_bytes = std::max(c.sho_max_bytes, handOverBytes(hand_over));
    c.sho_links += static_cast<long long>(hand_over.links.size());
    const bool sigmas = c.sho_taken % kSigmaEvery == 0;
    ++c.sho_taken;
    for (std::size_t i = 0; i < stations.size(); ++i) {
        c.sho_values += static_cast<long long>(hand_over.local[i].size());
        for (const auto& [sat, s] : hand_over.sights[i]) {
            ++c.sho_sights;
            if (s.cov.size() == 0) ++c.sho_sights_no_cov;
            if (std::abs(s.windup_s - hand_over.t_s) > 1e-3) ++c.sho_sights_no_windup;
            for (const HandOverArc& a : s.arcs) {
                ++c.sho_arcs;
                if (networkIsGaugePinned(stations, run.ctx.knobs.phase_datum_prioritized, i, net::satKey(sat), net::signalKey(a.signal)))
                    ++c.sho_arcs_pinned;
                if (a.released) ++c.sho_arcs_released;
                else if (a.start_s < 0.0) ++c.sho_arcs_before;
                else if (a.start_s >= hand_over.t_s) ++c.sho_arcs_new;
            }
            if (!sigmas || s.arcs.size() < 2) continue;
            const double f1 = s.arcs[0].signal.frequencyHz(0), f2 = s.arcs[1].signal.frequencyHz(0);
            const bool in_order = f1 > f2;
            const double q = in_order ? f1 / f2 : f2 / f1;
            const double sigma = handOverIonoFreeSigma(s, s.arcs[in_order ? 0 : 1].signal, s.arcs[in_order ? 1 : 0].signal, q * q);
            if (sigma >= 0.0) c.sho_if_sigma_m.push_back(sigma);
        }
        if (hand_over.local[i].empty()) continue;
        const StationAssembly& R = ep.assembly.asm_res[i];
        const Eigen::VectorXd x_r = est.reconstructStation(static_cast<std::size_t>(ep.assembly.est_index_of[i]), x_emit);
        c.sho_max_row_m = std::max(c.sho_max_row_m, largestRowDifference(est, stations[i], R, x_emit, x_r, hand_over, hand_over.local[i]));
        c.sho_rows += static_cast<long long>(R.n_data_rows);
    }
}

int networkSolveHandOverRunEnd(const NetworkRunEndView& v) {
    const SolveHandOverCounters& c = v.ctx.counters;
    spdlog::logger& log = *v.log;
    const std::string& dir = v.config.getNetworkConfig().solve_hand_over_dir;
    if (!dir.empty())
        log.log(c.sho_files > 0 && c.sho_files_failed == 0 ? spdlog::level::info : spdlog::level::warn,
                "Network (solve hand-over): {} written to {} (network.solve_hand_over_dir), {} failed; {:.2f} ms each, {:.2f} at most.",
                c.sho_files, dir, c.sho_files_failed, c.sho_file_ms / static_cast<double>(std::max<long long>(c.sho_files, 1)),
                c.sho_max_file_ms);
    if (!v.ctx.knobs.trace_hand_over) return 0;
    if (c.sho_taken == 0) {
        log.warn("Network (solve hand-over): ARMED (network.trace_solve_hand_over) and none taken: no epoch reached the observer "
                 "with an accepted solve.");
        return 0;
    }
    std::vector<double> s = c.sho_if_sigma_m;
    std::sort(s.begin(), s.end());
    const auto at = [&](double q) { return s.empty() ? -1.0 : 1000.0 * s[static_cast<std::size_t>(q * static_cast<double>(s.size() - 1))]; };
    const double n = static_cast<double>(c.sho_taken);
    log.info("Network (solve hand-over): {} solves taken, each {:.0f} local values, {:.0f} lines of sight, {:.0f} arcs, {:.0f} pairs "
             "at whole numbers; {:.1f} MB at most; {:.2f} ms each, {:.2f} at most.  Put back by name into {} data rows: the largest "
             "difference from the solve {:.2e} m.",
             c.sho_taken, static_cast<double>(c.sho_values) / n, static_cast<double>(c.sho_sights) / n,
             static_cast<double>(c.sho_arcs) / n, static_cast<double>(c.sho_links) / n, c.sho_max_bytes / 1.0e6, c.sho_wall_ms / n,
             c.sho_max_wall_ms, c.sho_rows, c.sho_max_row_m);
    log.info("Network (solve hand-over): of {} arcs, {} are pinned edges of the phase tree, {} started at the solve's epoch, {} were let go by a screen after it, {} are older "
             "than the run; of {} lines of sight, {} without a covariance and {} without the epoch's wind-up; the ionosphere-free sigma of {} held phase pairs: median "
             "{:.1f} mm, 95 % {:.1f}, 99 % {:.1f}, largest {:.1f}.",
             c.sho_arcs, c.sho_arcs_pinned, c.sho_arcs_new, c.sho_arcs_released, c.sho_arcs_before, c.sho_sights,
             c.sho_sights_no_cov, c.sho_sights_no_windup, s.size(), at(0.5),
             at(0.95), at(0.99), at(1.0));
    return 0;
}

}  // namespace GnssProcessor
