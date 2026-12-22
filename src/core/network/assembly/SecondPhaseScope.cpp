/**
 * @file SecondPhaseScope.cpp
 * @brief Implementation of the second-phase-channel primitives and of the epoch
 *        tail.  See the header for the contract and for which
 *        seam consumes each one.
 */
#include "network/assembly/SecondPhaseScope.hpp"

#include "network/state/RunContext.hpp"
#include "common/GnssIdentity.hpp"   // obsTypeOf
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/Entities.hpp"   // net::satSignalKey
#include "filter/StateKeySchema.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

// The run-end reports at the end of this file:
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include <memory>
#include <spdlog/spdlog.h>
#include <string>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "rinex/MultiRinexSync.hpp"

namespace GnssProcessor {

bool secondPhaseAllowEntryValid(const std::string& entry, std::string* why) {
    const auto refuse = [&](const char* reason) {
        if (why) *why = reason;
        return false;
    };
    if (entry.size() != 3)
        return refuse("not a 3-character RINEX observation code");
    if (obsTypeOf(entry) != ObsType::Phase)
        return refuse("not a PHASE type (must start with 'L'); a code type belongs "
                      "to the second code channel");
    if (entry[1] != '1')
        return refuse("not on band 1 (band 2 belongs to phase 6b, which lifts the "
                      "channel_mode interlock instead of working around it)");
    if (why) why->clear();
    return true;
}

std::vector<std::string> secondPhaseCompanions(
    const std::set<std::string>& reported_phases,
    const std::string& selected_phase,
    const std::vector<std::string>& allow_list) {

    std::vector<std::string> out;
    // With no latched phase this epoch the band has no canonical row, so there is
    // nothing for a phase to be second to.  An allow-listed phase that arrives is the
    // fallback case: it is not added, and the PASS A slip scan counts it.
    if (selected_phase.empty()) return out;
    for (const std::string& sig : allow_list) {
        if (sig == selected_phase) continue;                  // the canonical phase itself
        if (!reported_phases.count(sig)) continue;            // the station does not track it
        if (std::find(out.begin(), out.end(), sig) != out.end()) continue;  // duplicate entry
        out.push_back(sig);
    }
    return out;
}

void secondPhaseCellEdges(const std::set<std::string>& prev,
                          const std::set<std::string>& cur,
                          std::vector<std::string>* opened,
                          std::vector<std::string>* closed) {
    if (opened) {
        opened->clear();
        std::set_difference(cur.begin(), cur.end(), prev.begin(), prev.end(),
                            std::back_inserter(*opened));
    }
    if (closed) {
        closed->clear();
        std::set_difference(prev.begin(), prev.end(), cur.begin(), cur.end(),
                            std::back_inserter(*closed));
    }
}

double secondPhaseWitness(double latched_cyc, double second_cyc) {
    return latched_cyc - second_cyc;
}

void networkSecondPhaseEpochTail(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch. Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    const GnssConfig& config_ = run.config;
    const std::vector<NetStation>& stations = run.setup.stations;
    const RelevelEpochState& relevel_ev = ep.events.slip.relevel;
    // ---- End of the bindings ----
    if (!config_.networkSecondPhaseRowsActive()) return;   // unarmed: one flag test
    auto& C = ctx.counters.second_phase;

    // (1) Slip census by cause.  `relevel.free_cause` is the free-epoch latch: per arc, what
    //     PASS A's drains freed it for this epoch.  RAIM's refloats act after the solve and
    //     do not write it.  A second-phase arc is one whose (satellite, signal) cell is open
    //     at that station this epoch.
    for (const auto& [key, bits] : relevel_ev.free_cause) {
        const int sta = key.first;
        if (sta < 0 || sta >= static_cast<int>(stations.size())) continue;
        const auto id = net::satSignalKey(key.second);
        if (!id) continue;
        if (!stations[static_cast<std::size_t>(sta)].spc_cells.count(
                StateKeys::makeSatPhaseBiasKey(net::satKey(id->sat), net::signalKey(id->signal))))
            continue;
        ++C.slip_arcs;
        latchCauseCount(bits, C.slip_by_cause);
    }

    // (2) Anchor census.  A second-phase arc is a phase-datum candidate like any
    //     other; this counts, per epoch, the seated anchors that are second-phase arcs.
    //     `anchor_incumbent` holds the incumbent anchor station's name per
    //     (satellite, signal).
    net::forEach(ctx.entities.sat_signals, &net::SatSignalState::anchor_incumbent,
                 [&](const SatSignalId& id, const std::string& name) {
        if (id.sat == SatId{} || id.signal == SignalId{}) return;   // an anchor names a satellite and a signal
        const std::string cell =
            StateKeys::makeSatPhaseBiasKey(net::satKey(id.sat), net::signalKey(id.signal));
        for (const auto& st : stations) {
            if (st.name != name) continue;
            if (st.spc_cells.count(cell)) ++C.anchors;
            break;
        }
    });
}

// ---- Run-end reports ----

// Run-end report: the second phase channel.
int networkSecondPhaseScopeRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const std::vector<NetStation>& stations = v.setup.stations;

    // ---- Second phase channel (network.second_phase_channel) ------
    // Run-end line, printed only when armed.  The contributions table counts the
    // second-phase rows (data_phase_second) and the events trace names each cell's edges (tier
    // SPC); how many satellite columns reach the registration bar only through them is
    // stated here alone.  The row count accumulates inside the parallel produce
    // phase and is kept per station; it is summed here, before the block reads it.
    if (!config_.networkSecondPhaseRowsActive()) return 0;
    auto C = ctx.counters.second_phase;   // a local copy: the row sum below is this report's own
    C.rows = 0;
    for (const auto& st : stations) C.rows += st.spc_rows;
    if (C.rows == 0 && C.cells == 0) {
        log->warn("Network (SECOND PHASE CHANNEL): ARMED but NO "
                  "second-phase row was ever added — no station reported a second "
                  "allow-listed band-1 phase besides its latched canonical one, so "
                  "this run exercised nothing and is byte-equivalent to the unarmed "
                  "posture (standing invariant #4).  A single-band-1-phase bed (every "
                  "simulated file as delivered) reads this way by construction; on the "
                  "field roster it means the allow-list names phases the stations do "
                  "not track.");
    } else {
        log->info("Network (SECOND PHASE CHANNEL): {} second-phase "
                  "cell-epoch(s) over {} opening(s) and {} closing(s) (standing "
                  "invariant #7's two edges) at {} distinct arc(s), folding {} phase "
                  "row(s) at sigma x {:.3f}; peak {} cell(s) alive at {} station(s) in "
                  "one epoch.  {} row(s) took the FALLBACK path (an allow-listed "
                  "band-1 phase reported with no latched phase of that band beside it "
                  "— NOT added, and a finding about the latch rather than about this "
                  "channel).  {} (satellite, signal) column-epoch(s) reached the "
                  "two-station registration bar ONLY through second phases: that "
                  "number is the channel's thesis, and a zero means the channel added "
                  "rows without ever widening a family's roster.  Phase-datum anchor "
                  "incumbency-epochs seated ON a second-phase arc: {}.",
                  C.cells, C.cell_open, C.cell_close, C.arcs_born, C.rows,
                  config_.networkSecondPhaseSigmaScale(), C.arcs_live_max,
                  C.stations_max, C.fallback_rows, C.cols_via_second, C.anchors);
        // A second-phase arc needs a wired slip response beyond the post-fit
        // attribution, and this line says whether it has one.  A slip test reading zero
        // here while arcs exist does not screen second-phase rows.  Of the two gap tiers,
        // the row-level one frees every open cell of the satellite on the two bands that
        // broke, and the per-signal one answers a gap of one signal of a tracked satellite.
        const SlipQcConfig& sq = config_.getNetworkConfig().slip_qc;
        log->info("Network (SECOND PHASE CHANNEL): slip census on "
                  "second-phase arcs — {} arc-epoch(s) in the free-epoch latch: {}.  A "
                  "slip test at zero with arcs alive does NOT screen these rows "
                  "(standing invariant #1); RAIM's refloats act after the solve and are "
                  "not in the latch.  A gap of the whole satellite is answered with its "
                  "row (network.cycle_slip.gap_reentry_relevel, {}), a gap of one signal "
                  "alone by the per-signal tier only "
                  "(network.cycle_slip.gap_reentry_per_signal, {}).",
                  C.slip_arcs, latchCauseWords(C.slip_by_cause),
                  sq.gap_reentry ? "armed" : "NOT armed",
                  sq.gap_reentry_per_signal ? "armed" : "NOT armed");
        if (C.slip_arcs == 0)
            log->warn("Network (SECOND PHASE CHANNEL): second-phase "
                      "arcs exist and NONE was ever in the free-epoch latch.  Either the bed "
                      "is quiet or every response before the solve is blind to them; check the "
                      "counts by cause against the same tests' totals for the canonical arcs.");
        if (config_.getNetworkConfig().second_phase_warn_no_per_signal)
            log->warn("Network (SECOND PHASE CHANNEL): this run was "
                      "armed WITHOUT network.cycle_slip.gap_reentry_per_signal, so a gap "
                      "of one second-phase signal, its satellite tracked on, had no response "
                      "but the post-fit T4 attribution (the load-time warning, restated here).");
        if (config_.getNetworkConfig().second_phase_warn_iftd_pairs)
            log->warn("Network (SECOND PHASE CHANNEL): this run was "
                      "armed with the IF-TD tier on and if_phase_td_pairs NOT 'all', so "
                      "that tier's single pair was degenerate for every satellite with "
                      "two band-1 phases (the load-time warning, restated here).");
        // Between-channel witness: observatory only, no action taken.
        log->info("Network (SECOND PHASE CHANNEL, R8): the "
                  "between-channel WITNESS — {} consecutive-epoch pair(s) of the two "
                  "band-1 phases compared, {} with a change above 0.5 cycle(s); largest "
                  "{:.3f} cycle(s) at {}.  A slip on ONE channel is an integer here and "
                  "a slip common to both cancels, so this counts the exact-integer "
                  "single-channel events the latched arc alone cannot see.  Measure "
                  "only: nothing acts on it.",
                  C.witness_pairs, C.witness_jumps, C.witness_max,
                  C.witness_max_id.empty() ? std::string("(none)") : C.witness_max_id);
    }
    return 0;
}

// ---- End of the run-end reports ----

}  // namespace GnssProcessor
