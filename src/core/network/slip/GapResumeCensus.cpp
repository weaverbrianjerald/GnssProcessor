/**
 * @file GapResumeCensus.cpp
 * @brief The arc-resumption bridge census of one network epoch.
 *
 * The body below the "From ..." preamble was cut from Application::networkProcessEpoch_ (main 7141240) by
 * scripts/nom_ep2_cut.py and has changed since (scripts/nom_ep2_verify.py checks the commit of the
 * cut only).
 */
#include "network/slip/GapResumeCensus.hpp"

#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "common/GnssIdentity.hpp"                 // letterOfSat
#include "network/carry/InvariantCarryDriver.hpp"  // carriedChordValue
#include "network/driver/RunTypes.hpp"
#include "network/ar/ZStore.hpp"                // ArcKey
#include "filter/StateKeySchema.hpp"
#include "network/diag/RunTraces.hpp"
#include "rinex/MultiRinexSync.hpp"                // SyncedEpoch
#include "network/slip/SlipQc.hpp"                  // SlipQcChannel

#include <fmt/format.h>

#include <optional>
#include <string>
#include <tuple>

namespace GnssProcessor {

void networkGapResumeCensus(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch (the bindings, down to the marker that ends them, which
    //      scripts/nom_epoch_lint.py reads). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkSetupResult& setup = run.setup;
    auto& stations = setup.stations;
    NetworkRunContext& ctx = run.ctx;
    NetworkRunTraces& traces = run.traces;
    SlipQcChannel& slip_qc = run.engines.slip_qc;
    const double pl_max_gap_s  = ctx.knobs.pl_max_gap_s;
    const bool carry_invariant         = ctx.knobs.carry_invariant;
    NetworkInvariantCarryDriver& carry_driver = run.engines.carry_driver;
    const net::ConstellationTable& cons_rows = ctx.entities.constellations;   // the carry group ids
    const SyncedEpoch& se = ep.se;
    const std::set<std::pair<int, std::string>>& carry_slipped_ambs = ep.funnel.carry_slipped_ambs;
    const double pl_now_s = ep.clock.pl_now_s;
    const RelevelEpochState& relevel_ev = ep.events.slip.relevel;
    // ---- End of the bindings ----
    // The event-row forwarder the driver held: adds the epoch time.
    auto emitEvent = [&](const char* tier, const char* event,
                         const std::string& sat, const std::string& station,
                         std::optional<double> statistic, std::optional<double> threshold,
                         const char* action, const std::string& detail) {
        traces.emitEvent(se.time, tier, event, sat, station, statistic, threshold,
                         action, detail);
    };
    if (slip_qc.params.collectsResumptions() && !slip_qc.epoch.resumptions.empty()) {
        for (const auto& g : slip_qc.epoch.resumptions) {
            const int i = g.station;
            if (i < 0 || i >= static_cast<int>(stations.size())) continue;
            const char cons =
                g.satellite.empty() ? '\0' : letterOfSat(g.satellite);
            const int* svit = net::getSat(ctx.entities.sats, g.satellite, &net::SatelliteState::carry_vertex);
            for (const std::string& sig : {g.sig1, g.sig2}) {
                if (sig.empty()) continue;
                const std::string amb_key = StateKeys::makeAmbiguityKey(g.satellite, sig);
                // "Marked slipped" covers both vehicles.  carry_slipped_ambs is
                // the invariant-carry C3c funnel, which forces a DD chord to re-tap (as a
                // within-epoch RAIM culprit does later); on the leveling vehicle, what stops the stale value
                // from folding is the free-epoch latch (`relevel.free_ambs`, read
                // by the PASS-B inject site).  A classification that read only
                // the funnel would report a freed leveling arc as
                // `shifted_bridged`, blind to its own response, and the §G3
                // response could not be graded on the lineage it was built for.
                const bool slip_marked =
                    carry_slipped_ambs.count({i, amb_key}) != 0
                    || relevel_ev.free_ambs.count({i, amb_key}) != 0;
                // (a) Legacy phase-leveling carry: a value inside the
                //     max-gap window is exactly what the PASS-B injector
                //     would fold across the break.
                bool pl_bridged = false;
                {
                    const auto cit = net::getArc(ctx.entities.arcs, std::make_tuple(i, g.satellite, sig), &net::ArcState::amb);
                    if (cit != nullptr) {
                        const double gap = pl_now_s - cit->last_seen_s;
                        pl_bridged = (gap >= 0.0 && gap <= pl_max_gap_s);
                    }
                }
                // (b) Invariant DD carry: whether the driver still holds a
                //     carried chord for this arc from before the break.
                //     SatelliteState::carry_vertex already stores the kSatBase-offset vertex
                //     id, so it is used as is; adding the base again would look
                //     up a chord that cannot exist and report "never bridged" for
                //     everything.
                bool dd_bridged = false;
                if (carry_invariant && svit != nullptr && cons != '\0') {
                    // The per-band group of `sig` (one cell: the key is (constellation, signal)).
                    const int* gid = net::get(cons_rows, systemOfSat(g.satellite),
                                              &net::ConstellationState::channels, sig,
                                              &net::ChannelState::group_id);
                    double zg = 0.0, vg = 0.0;
                    if (gid != nullptr && *gid != 0
                        && carry_driver.carriedChordValue(*gid, ArcKey(i, *svit), zg, vg))
                        dd_bridged = true;
                }
                const bool bridged = (pl_bridged || dd_bridged) && !slip_marked;
                // The arc ledger mirrors the resumption's three-way split
                // (shifted / measured and unshifted / unmeasurable), and every
                // cell is counted, so each row closes as bridged + fresh instead
                // of leaving the missing cell to be inferred (H2).  Unmeasurable
                // is kept separate from clean: an arc that bridged a break whose
                // level could not be checked is unknown, not benign, and G3's
                // "shifted-and-bridged ≈ 0 ⇒ defer" ruling holds only as far as
                // that count is small.
                if (g.shifted) {
                    if (bridged) ++slip_qc.counters.gap_shifted_bridged;
                    else         ++slip_qc.counters.gap_shifted_fresh;
                } else if (g.measurable) {
                    if (bridged) ++slip_qc.counters.gap_clean_bridged;
                    else         ++slip_qc.counters.gap_clean_fresh;
                } else {
                    if (bridged) ++slip_qc.counters.gap_unmeas_bridged;
                    else         ++slip_qc.counters.gap_unmeas_fresh;
                }
                // The per-arc event carries the same three-way verdict as the
                // counters above: an unmeasurable resumption is tagged
                // `unmeas_*`, never `clean_*`, and its ΔGF is written blank, as
                // its ΔMW is.  A "dGF=0.0000" on an arc with no pre-gap level
                // would read as "the level did not move", a claim the instrument
                // has no evidence for.
                emitEvent("T0_gap", "arc_resume", g.satellite, stations[i].name,
                          g.measurable ? std::optional<double>(g.d_mw) : std::nullopt,
                          std::nullopt,
                          g.shifted     ? (bridged ? "shifted_bridged" : "shifted_fresh")
                          : g.measurable ? (bridged ? "clean_bridged"   : "clean_fresh")
                                         : (bridged ? "unmeas_bridged"  : "unmeas_fresh"),
                          fmt::format("{};gap_ep={};dGF={};pl={};dd={};slip={}",
                                      sig, g.gap_epochs,
                                      g.measurable ? fmt::format("{:.4f}", g.d_gf)
                                                   : std::string{},
                                      pl_bridged ? 1 : 0, dd_bridged ? 1 : 0,
                                      slip_marked ? 1 : 0));
            }
        }
    }
}

} // namespace GnssProcessor
