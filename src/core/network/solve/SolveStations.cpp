/**
 * @file SolveStations.cpp
 * @brief The stations that enter the solve: the consume and the in-solve track.
 */

#include "network/solve/SolveStations.hpp"
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/solve/Estimator.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "rinex/MultiRinexSync.hpp"
#include <spdlog/spdlog.h>
#include <fmt/format.h>
#include <cmath>   // std::isfinite (the rank-test floor's closest admitted block)
#include "network/assembly/ParamInventory.hpp"
#include "network/assembly/MultiGnss.hpp"
#include "network/solve/StationEntry.hpp"
#include "network/carry/CouplingAbsent.hpp"   // stationReturnRows (network.trace_station_return)

namespace GnssProcessor {

// ---- PASS B serial stages ----

bool networkStationsFormedAhead(const NetworkRun& run) {
    return run.config.getNetworkConfig().parallel_station_normals && run.setup.parallel_on && run.setup.n_threads > 1;
}

bool networkCarriedPriorsInstalled(bool carry_warm, bool rx_cb_on, bool rx_cb_datum,
                                   const StationAssembly& R) {
    return (carry_warm || rx_cb_on || rx_cb_datum || R.opin_rows > 0)
           && !R.carry_cols.empty();
}

bool networkAssemblyConsume(NetworkRun& run, const NetworkEpoch& ep, EpochPassA& pass_a,
                            EpochAssembly& assembly) {
    // ---- From the run and the epoch. Reads bind through `ep`; writes bind through
    //      the output parameters and are marked `// written`. ----
    const SyncedEpoch& se = ep.se;
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    NetworkSetupResult& setup = run.setup;
    NetworkRunTraces& traces = run.traces;
    NetworkEstimator& est = run.engines.est;
    bool carry_warm = ep.clock.carry_warm;
    const std::vector<std::vector<PppObservation>>& modeled = pass_a.modeled;
    std::vector<bool>& present = pass_a.present;  // written
    std::vector<StationAssembly>& asm_res = assembly.asm_res;  // written
    std::vector<int>& est_index_of = assembly.est_index_of;  // written
    int& total_pins = assembly.total_pins;  // written
    // ---- End of the bindings ----
    const auto& nc = config_.getNetworkConfig();
    auto& stations = setup.stations;
    const bool phase_datum_prioritized = ctx.knobs.phase_datum_prioritized;
    const bool   rx_cb_on      = ctx.knobs.rx_cb_on;             // rx-CB carry
    const bool   rx_cb_datum  = ctx.knobs.rx_cb_datum;           // zero-mean-over-receivers DCB datum; shares the pl_cb walk with the carry

    // --- Name the null column behind each addStation PD rejection ---
    // The drop below removes a station for the epoch without network_epoch_status.csv
    // reporting it (n_present still counts the station), and its only other record is
    // a warn line naming a pivot magnitude, with no parameter.  Counting is
    // unconditional (free, no output); the knob (trace_station_pd_null) arms the
    // kernel's eigen read and these event rows.
    const bool pd_null_on = nc.trace_station_pd_null;
    const bool pd_floor_on = nc.station_pd_rank_floor > 0.0;
    int  n_pd_dropped_ep  = 0;
    auto pdDropEvent = [&](const NetStation& sta, const StationAssembly& RA,
                           const char* action) {
        ++ctx.counters.pd_drop_total;
        ++n_pd_dropped_ep;
        // network.station_pd_rank_floor: the refusals the floor adds to the pivot test.
        if (pd_floor_on && est.normals().lastStationPdFailure().by_floor)
            ++ctx.counters.pd_floor_refused;
        if (!pd_null_on) return;
        const auto& f = est.normals().lastStationPdFailure();
        if (!f.valid) {
            // Armed but no record: the throw came from a different addStation guard
            // (dimension / symmetry / non-finite LDLᵀ), not the PD test.  The event
            // says so rather than carrying no direction.
            traces.emitEvent(se.time, "TOPOLOGY", "sta_pd_dropped", "", sta.name,
                             std::nullopt, std::nullopt, action, "no_pd_record");
            return;
        }
        // Local column -> state label, through the assembly's own h2local map (the
        // same inverse network.neq_export_epoch uses).  The kernel has no label
        // vocabulary, so the naming must happen here.
        std::vector<std::string> names(static_cast<std::size_t>(f.n_local), "?");
        {
            for (const auto& kv : RA.h2local) {
                const auto lc = static_cast<std::size_t>(kv.second);
                const auto k  = static_cast<std::size_t>(kv.first);
                if (kv.second >= 0 && lc < names.size() && kv.first >= 0
                    && k < sta.params.slots.size())
                    names[lc] = stateLabel(sta.params.slots[k], k);
            }
        }
        // Top-5 |weight| entries of the null eigenvector, descending.
        std::vector<Eigen::Index> ord;
        ord.reserve(static_cast<std::size_t>(f.null_vec.size()));
        for (Eigen::Index k = 0; k < f.null_vec.size(); ++k) ord.push_back(k);
        const std::size_t topn = std::min<std::size_t>(5, ord.size());
        std::partial_sort(ord.begin(), ord.begin() + static_cast<std::ptrdiff_t>(topn),
                          ord.end(), [&](Eigen::Index a, Eigen::Index b) {
                              const double fa = std::abs(f.null_vec(a));
                              const double fb = std::abs(f.null_vec(b));
                              if (fa != fb) return fa > fb;
                              return a < b;              // determinism on ties
                          });
        // Style of the estimability trace's DIR rows: FAMILY|SAT|SIG=weight.  The state
        // labels' key delimiters (':' after the family tag, the first '_' inside the
        // key) become '|'; an iono-free signal combo keeps its own underscore
        // (AMB|G01|L1C_L5Q).
        auto dirName = [](std::string s) {
            const auto c = s.find(':');
            if (c != std::string::npos) {
                s[c] = '|';
                const auto u = s.find('_', c + 1);
                if (u != std::string::npos) s[u] = '|';
            }
            return s;
        };
        std::string cols;
        for (std::size_t k = 0; k < topn; ++k) {
            if (k) cols += ' ';
            cols += fmt::format("{}={:.4f}", dirName(names[static_cast<std::size_t>(ord[k])]),
                                f.null_vec(ord[k]));
        }
        // The null vector can be spread almost evenly over a whole family (every L2W
        // ambiguity at ~0.285), so a top-5 slice under-reports the families that
        // carry real mass in the tail, above all the receiver code bias.  The full
        // eigenvector's per-family mass Σw² (summing to 1) is carried beside the
        // top-5, so the census does not depend on where the cut fell.
        std::map<std::string, double> fam_mass;
        for (Eigen::Index k = 0; k < f.null_vec.size(); ++k) {
            const std::string& lb = names[static_cast<std::size_t>(k)];
            const auto c = lb.find(':');
            fam_mass[c != std::string::npos ? lb.substr(0, c)
                                            : (lb == "?" ? std::string("other") : lb)]
                += f.null_vec(k) * f.null_vec(k);
        }
        std::string fam_s;
        for (const auto& [k, v] : fam_mass) {
            if (!fam_s.empty()) fam_s += ' ';
            fam_s += fmt::format("{}:{:.4f}", k, v);
            ctx.counters.pd_drop_family_mass[k] += v;
        }
        if (topn > 0) {
            std::string fam = names[static_cast<std::size_t>(ord[0])];
            const auto c = fam.find(':');
            fam = (c != std::string::npos) ? fam.substr(0, c)
                                           : (fam == "?" ? std::string("other") : fam);
            ++ctx.counters.pd_drop_family[fam];
            if (ctx.knobs.entry_cold || ctx.knobs.single_band_park)
                ctx.counters.sen_refuse_family_ep[sta.name] = fam;
        }
        ++ctx.counters.pd_drop_named;
        // A refusal by the rank-test floor names its ratio and the column of its pivot; any
        // other rejection's detail is unchanged.
        if (f.by_floor) {
            const auto fc = static_cast<std::size_t>(f.floor_col);
            cols += fmt::format(";floor_ratio={:.3e};floor_col={}", f.floor_ratio,
                                (f.floor_col >= 0 && fc < names.size()) ? dirName(names[fc])
                                                                       : std::string("?"));
        }
        traces.emitEvent(se.time, "TOPOLOGY", "sta_pd_dropped", "", sta.name,
                         f.ev_min, f.d_ref, action,
                         // `statistic` carries ev_min too, but emitEvent formats every
                         // numeric column as {:.6f}: a 1e-10 eigenvalue prints as
                         // 0.000000 there and its sign is lost, so the headline number
                         // of this row would read as zero on every rejection.  It is
                         // repeated in the detail in scientific notation, which is the
                         // copy to read when grading.
                         fmt::format("evmin={:.6e};dmin={:.6e};dmax={:.6e};evmax={:.6e};"
                                     "neig={};nlocal={};fam={};cols={}",
                                     f.ev_min, f.d_min, f.d_max, f.ev_max, f.n_eig_below,
                                     static_cast<long long>(f.n_local), fam_s, cols));
    };

    // network.parallel_station_normals: every station the loop below adds is formed first
    // (its normal blocks, checks and LDLᵀ factor), in parallel, each into its own slot of the
    // estimator's form pool; the loop then commits the slots in its own order, so the border
    // receives the same additions in the same order as the serial add.  The predicate is the
    // loop's own: a station is formed exactly when the loop reaches its add.  A station formed
    // after an epoch-ending break is never committed (its slot is simply left).
    std::vector<int> form_slot(stations.size(), -1);
    std::vector<NetworkNormalEquations::StationPrior> form_priors;
    if (networkStationsFormedAhead(run)) {
        std::vector<NetworkNormalEquations::StationObservations> form_in;
        std::vector<std::size_t> form_station;
        for (size_t i = 0; i < stations.size(); ++i) {
            if (!present[i]) continue;
            const StationAssembly& R = asm_res[i];
            if (R.empty_innov || R.state_mismatch || R.threw || !R.ok) continue;
            form_slot[i] = static_cast<int>(form_station.size());
            form_station.push_back(i);
        }
        form_priors.reserve(form_station.size());   // stable addresses for the inputs below
        for (const std::size_t i : form_station) {
            const StationAssembly& R = asm_res[i];
            form_priors.push_back(NetworkNormalEquations::StationPrior{
                R.prior_cols, R.prior_dNrr, R.prior_dur});
            form_in.push_back({&R.A_s, &R.A_r, &R.w, &R.y, &form_priors.back()});
        }
        est.formStations(form_in, setup.n_threads);
    }

    // Serial consume: scatter each station's block into the shared arrowhead
    // in deterministic station order.
    total_pins = 0;
    bool epoch_ok   = true;
    for (size_t i = 0; i < stations.size() && epoch_ok; ++i) {
        if (!present[i]) continue;
        NetStation&      st = stations[i];
        StationAssembly& R  = asm_res[i];

        if (R.empty_innov) { present[i] = false; continue; }
        if (R.state_mismatch) {
            log->warn("Network: station '{}' H/state mismatch ({})", st.name, R.err);
            // Legacy: the single pivot carries the whole datum, so its loss skips
            // the epoch.  Prioritized: the gauge is distributed across anchors, so
            // this station is dropped like any other; a phase bias it pinned is soft-anchored by
            // the rank gate's heal, or the epoch is withheld, and the next epoch recovers on its own.
            if (!phase_datum_prioritized && st.is_pivot) { epoch_ok = false; break; }
            present[i] = false;
            continue;
        }
        if (R.threw || !R.ok) {
            // A station step of the produce (kStationBuildSteps) threw.  Under threads the
            // exception must be caught inside the produce loop, so its disposition
            // is decided here, matching the addStation policy below: a failed pivot
            // (legacy datum) skips the epoch, any other station is dropped.
            const std::string why = R.err.empty() ? "no usable block" : R.err;
            if (!phase_datum_prioritized && st.is_pivot) {
                log->warn("Network: PIVOT '{}' assembly failed ({}); skipping epoch",
                          st.name, why);
                epoch_ok = false;
                break;
            }
            log->warn("Network: station '{}' assembly failed ({}); dropping it this epoch",
                      st.name, why);
            if (ctx.knobs.entry_cold || ctx.knobs.single_band_park)
                ctx.counters.sen_refuse_family_ep[st.name] = "assembly";
            present[i] = false;
            continue;
        }

        total_pins += R.np;

        try {
            // Hand addStation this station's own datum rows, so the
            // PD test judges the block the solve uses.  R.prior_* is empty unless
            // network.station_prior_before_pd is armed; the kernel then takes no
            // copy of N_rr and folds nothing, so the off path is byte-identical.
            // The failure path is unchanged by construction: addStation builds and
            // validates the whole local block before it touches the shared border,
            // so a rejected station still leaves N_ss_/u_s_ untouched and there is
            // nothing to roll back (which is why the prior goes into addStation
            // rather than into a two-phase add + validate).
            est_index_of[i] = static_cast<int>(
                form_slot[i] >= 0
                    ? est.commitStation(static_cast<std::size_t>(form_slot[i]))
                    : est.addStation(R.A_s, R.A_r, R.w, R.y,
                                     NetworkNormalEquations::StationPrior{
                                         R.prior_cols, R.prior_dNrr, R.prior_dur}));
        } catch (const std::exception& ex) {
            // network.station_single_band_park: the refused block's free directions, measured
            // (counts, and rows under network.trace_topology).  Changes nothing.
            networkStationNullDiagnostic(ctx, st, R, nc.trace_topology ? &traces : nullptr, &se.time);
            // One station's rank-deficient / ill-conditioned local block must not
            // cost the whole epoch in a large heterogeneous network: the station is
            // dropped and the rest are kept (the null-space gate still guards the
            // result).  On the legacy path the pivot is the exception: it carries
            // the S-basis, so without it the epoch has no datum and is skipped.
            // Prioritized: the gauge is distributed, so the pivot is dropped too (a
            // phase bias it pinned is soft-anchored by the rank gate's heal; only when that
            // fails is the epoch withheld, and the next epoch recovers).
            if (!phase_datum_prioritized && st.is_pivot) {
                log->warn("Network: PIVOT '{}' addStation rejected ({}); skipping epoch",
                          st.name, ex.what());
                ++ctx.counters.pd_drop_pivot_abort;   // the epoch-skipping case
                pdDropEvent(st, R, "epoch_sunk");
                epoch_ok = false;
                break;
            }
            log->warn("Network: station '{}' addStation rejected ({}); dropping it this epoch",
                      st.name, ex.what());
            pdDropEvent(st, R, "dropped");            // name the null column
            // A station whose epoch holds rows of a non-GPS system and no GPS row has
            // its receiver clock and inter-system bias collinear, so this rejection is
            // structural.  Counted here, at the one drop site.
            if (i < modeled.size() && networkStationNonGpsOnly(modeled[i]))
                ++ctx.counters.mgnss.nongps_only_pd_drops;
            present[i] = false;
            continue;

        }
        // network.station_pd_rank_floor: how close an admitted block came to the floor.
        if (pd_floor_on) {
            const double r = est.normals().stationPivotRoundingRatio(
                static_cast<std::size_t>(est_index_of[i]));
            auto& c = ctx.counters;
            if (std::isfinite(r) && (c.pd_floor_min_admitted < 0.0 || r < c.pd_floor_min_admitted)) {
                c.pd_floor_min_admitted = r;
                c.pd_floor_min_station  = st.name;
                c.pd_floor_min_tow      = se.time.tow;
            }
        }

        // Phase-leveling carry: fold this station's diagonal carried prior into its
        // local block now (after addStation, before the gate/solve trigger reduce), so
        // the single arrowhead solve already reflects it.  The pivot's ambiguity
        // columns are gauge-pinned (never carried) under the single-pivot datum, but its wet delay
        // (network.carry_zwd) and receiver code biases may be carried, and under the prioritized or chain datum
        // so may its unpinned ambiguities (carry prior, ring-fix hold, oracle pin).  So the gate is a non-empty
        // R.carry_cols, not !is_pivot; an empty one makes no call (byte-identical).  A rejection here drops only
        // this station's carry, not the station; its data is already in the system.
        // rx-CB carry: rx_cb_on joins the gate.  When carry_warm is
        // false the legacy inject paths (inside legacy_local_inject = carry_warm && …)
        // build nothing, so the extended gate folds the rx-CB rows, and
        // rx_cb_on=false remains byte-identical.
        // rx_cb_datum joins it for the same reason, and has to, because this is the
        // install site: widening only the build gate would produce rows that are
        // coalesced into R.carry_cols and then dropped here, and the gauge counter
        // would then report folds that never reached the normal equations.  Both edges
        // of the datum move together or neither does.
        // Under network.station_prior_before_pd the rx_cb_datum rows
        // are not in R.carry_cols: they went to addStation above and were folded
        // before the PD test.  They must not be folded a second time here
        // (addStationPrior adds to N_rr, so they would count twice), and
        // they are not, because the routing is exclusive at the emplace.
        // `rx_cb_datum` stays in the gate below because on a datum-only run with the
        // knob on, R.carry_cols is then empty and the second conjunct already
        // suppresses the call.
        // The oracle pin joins the install gate for the same reason as rx_cb_datum: its
        // rows are coalesced into R.carry_cols by the produce (networkStationPriorFinalize), and
        // a gate that built them and then dropped them would leave the run-end clause reporting
        // folds that never reached the normal equations.  Both edges move together or neither does.
        if (networkCarriedPriorsInstalled(carry_warm, rx_cb_on, rx_cb_datum, R)) {
            try {
                est.addStationPrior(static_cast<std::size_t>(est_index_of[i]),
                                    R.carry_cols, R.carry_dNrr, R.carry_dur);
                R.carry_prior_folded = true;   // its entries count as folded
            } catch (const std::exception& ex) {
                log->warn("Network[phase-leveling]: station '{}' carry inject rejected "
                          "({}); proceeding without its carry this epoch", st.name, ex.what());
            }
        }
    }

    // The committed stations' shared blocks, formed and added together while their rows stand as they were formed from.
    est.addDueBorders();

    // Roll this epoch's PD-drop count up.  The denominator is every epoch
    // that reached the consume loop, so "0 dropped" is distinguishable from "the loop
    // never ran".
    ++ctx.counters.pd_drop_epochs;
    if (n_pd_dropped_ep > ctx.counters.pd_drop_max_ep) {
        ctx.counters.pd_drop_max_ep     = n_pd_dropped_ep;
        ctx.counters.pd_drop_max_ep_tow = se.time.tow;
    }
    return epoch_ok;
}

void networkSolveStationsTrack(NetworkRun& run, const NetworkEpoch& ep,
                               const EpochAssembly& assembly, bool epoch_ok) {
    // ---- From the run and the epoch. Reads bind through `ep`; writes bind through
    //      the output parameters and are marked `// written`. ----
    const SyncedEpoch& se = ep.se;
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    NetworkSetupResult& setup = run.setup;
    NetworkRunTraces& traces = run.traces;
    const std::vector<StationAssembly>& asm_res = assembly.asm_res;
    const std::vector<int>& est_index_of = assembly.est_index_of;
    const net::StationTable& sta_rows = ctx.entities.stations;   // the absence records (read)
    // ---- End of the bindings ----
    const auto& nc = config_.getNetworkConfig();
    auto& stations = setup.stations;
    const bool   sta_prior_pre_pd = ctx.knobs.sta_prior_pre_pd;   // route the rx_cb_datum rows to the pre-PD fold

    // --- In-solve count and the re-coupling edge ----
    // network_epoch_status.csv reports `n_present`, the roster that reached the consume
    // loop, not the set that entered the arrowhead: a station dropped here is still
    // counted present.  Record what actually went into the solve, per epoch, and mark
    // every return, so a station's re-entry is never read as a first sighting (the
    // decoupling edge is already instrumented by `sta_pd_dropped`).  Counting is
    // unconditional and free; the event rows need network.trace_topology.
    // Skipped on an aborted epoch (a pivot rejection breaks the loop early),
    // where the later stations were never judged and an absence would be an artifact
    // of the break.
    if (!epoch_ok) return;
    auto& cnt = ctx.counters;
    int n_in_solve_ep = 0;
    for (size_t i = 0; i < stations.size(); ++i) {
        const bool in_solve = (est_index_of[i] >= 0);
        if (in_solve) ++n_in_solve_ep;
        const std::string& nm = stations[i].name;
        auto& tr = cnt.sta_solve_track[nm];
        if (in_solve) {
            if (tr.ever_in_solve && tr.absent_streak > 0) {
                ++cnt.sta_readmit_events;
                if (tr.absent_streak > cnt.sta_readmit_max_gap_ep)
                    cnt.sta_readmit_max_gap_ep = tr.absent_streak;
                if (nc.trace_topology)
                    traces.emitEvent(se.time, "TOPOLOGY", "sta_readmitted", "", nm,
                                     static_cast<double>(tr.absent_streak), std::nullopt,
                                     "readmitted",
                                     fmt::format("epochs_absent={};prior_rows={};"
                                                 "pre_pd_prior={}",
                                                 tr.absent_streak,
                                                 asm_res[i].prior_cols.size(),
                                                 sta_prior_pre_pd ? 1 : 0));
                // The returning station's carried rows by route (network.trace_station_return):
                // PASS B's route counts of this epoch and the absent update's record of the absence.
                if (ctx.knobs.trace_station_return) {
                    const CouplingExactCounters& X = asm_res[i].cxu;
                    const StationReturnRows rr = stationReturnRows(
                        X.rows_exact, X.rows_stale, X.rows_unfactored,
                        net::get(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::coupling_absent),
                        tr.absent_streak);
                    ++cnt.ret_events;
                    cnt.ret_rows += rr.rows;
                    cnt.ret_rows_exact += rr.exact;
                    cnt.ret_rows_scalar += rr.scalar;
                    cnt.ret_rows_fallback += rr.fallback;
                    cnt.ret_absent_updates += rr.absent_updates;
                    traces.emitEvent(se.time, "TOPOLOGY", "sta_return_rows", "", nm,
                                     static_cast<double>(rr.rows), std::nullopt, "return",
                                     stationReturnRowsDetail(rr));
                }
            }
            tr.ever_in_solve  = true;
            tr.absent_streak  = 0;
        } else {
            ++tr.absent_streak;
        }
    }
    ++cnt.sta_in_solve_epochs;
    cnt.sta_in_solve_ep.push_back(n_in_solve_ep);
    // The station-entry track (network.station_single_band_park, network.station_entry_cold):
    // the park episodes and the refusal and return of each station.  A station is refused when it
    // had an assembled block (or its assembly failed) and did not enter the solve.
    if (ctx.knobs.single_band_park || ctx.knobs.entry_cold) {
        std::vector<char> in_solve_of(stations.size(), 0), refused_of(stations.size(), 0);
        std::vector<int> parked_of(stations.size(), 0);
        std::vector<std::string> families_of(stations.size());
        std::vector<std::vector<std::string>> keys_of(stations.size());
        for (size_t i = 0; i < stations.size(); ++i) {
            const StationAssembly& R = asm_res[i];
            in_solve_of[i] = est_index_of[i] >= 0 ? 1 : 0;
            const bool had_block = (R.ok && !R.empty_innov) || R.threw || R.state_mismatch;
            refused_of[i] = (had_block && est_index_of[i] < 0) ? 1 : 0;
            parked_of[i] = static_cast<int>(stations[i].held_rpb_keys.size());
            families_of[i] = parked_of[i] > 0 ? std::string("RPB") : std::string();
            keys_of[i] = stations[i].held_rpb_keys;
        }
        networkStationEntryTrack(run, ep, in_solve_of, refused_of, parked_of, families_of, keys_of);
    }
    if (cnt.sta_in_solve_min < 0 || n_in_solve_ep < cnt.sta_in_solve_min) {
        cnt.sta_in_solve_min     = n_in_solve_ep;
        cnt.sta_in_solve_min_tow = se.time.tow;
    }
}

// ---- End of the PASS B serial stages ----

} // namespace GnssProcessor
