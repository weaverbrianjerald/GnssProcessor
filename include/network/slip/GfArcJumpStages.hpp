#pragma once
/**
 * @file GfArcJumpStages.hpp
 * @brief The stages of the geometry-free jump drain before its answers, with the values they hand on: every station
 *        steps, the network's pool is fitted, every station decides.
 *
 * @ref GnssProcessor::networkSlipDrainGfArcJump "networkSlipDrainGfArcJump" (GfArcJump.hpp, whose file banner states
 * the test and its forms) runs them in this order and then answers the flags station by station:
 *   1. @ref GnssProcessor::gfStepStations "gfStepStations": every present station's arcs take this epoch's sample, in
 *      parallel over the stations;
 *   2. @ref GnssProcessor::gfHybridTerms "gfHybridTerms": the hybrid form's terms, in parallel over the stations,
 *      and then, on one thread, @ref GnssProcessor::gfFitHybridTerms "gfFitHybridTerms": the fit of its cold terms on the
 *      whole network's pool, so no station decides before every station has stepped;
 *   3. @ref GnssProcessor::gfDecideStations "gfDecideStations": each station decides its own lines of sight, in
 *      parallel over the stations.
 * Implemented in GfArcJump.cpp; declared here for the drain and for its unit cases.
 */

#include "network/slip/GfArcJump.hpp"
#include "network/slip/RawObservables.hpp"   // RawSlipObs, SlipQcChannel

#include <cstddef>
#include <exception>
#include <limits>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// One station's dual-band arcs stepped at this epoch; @c arcs is parallel to @c stepped under the joint and the hybrid
/// form (jointArmed), else empty.
struct GfStationStep {
    bool live{false};   ///< The station is present this epoch.
    std::vector<std::pair<const RawSlipObs*, GfArcJumpVerdict>> stepped;   ///< Its dual-band rows with their verdicts.
    std::vector<GfArcJumpArc*> arcs;   ///< The arcs of @c stepped, all of this station's own history.
};

/// One tested line of sight's terms of the hybrid form.
struct GfHybridLink {
    /// Not-a-number: a value or a scale that is absent.
    static constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
    double raw[3]{kNone, kNone, kNone};     ///< r, the MW step, the IF-TD sample (m)
    double unit[3]{1.0, 1.0, 1.0};          ///< M, 1, the elevation map
    double s_own[3]{kNone, kNone, kNone};   ///< the own scale (m)
    double med[3]{kNone, kNone, kNone};     ///< the station's leave-one-out centre (term units)
    double s_cs[3]{kNone, kNone, kNone};    ///< ...and scale (term units)
};

/// The network's pool of the epoch for the fit of the cold terms: the stations in order, each station's tested lines of
/// sight in the order of its rows.
struct GfHybridPool {
    std::vector<double> value[3];     ///< Each term's standardized values.
    std::vector<double> station_if;   ///< The ionosphere-free term's s_cs of every line of sight (own_scale_check).
};

/// The hybrid form's cold terms, fitted on the network's pool of the epoch: each term's degrees of freedom and scale
/// factor (NaN when the pool forms no fit).
struct GfHybridFit {
    double nu[3]{GfHybridLink::kNone, GfHybridLink::kNone, GfHybridLink::kNone};   ///< Degrees of freedom.
    double k[3]{GfHybridLink::kNone, GfHybridLink::kNone, GfHybridLink::kNone};    ///< Scale factor.
    double least_own{0.0};      ///< The least share of an own ionosphere-free scale (gfArcJumpOwnScaleBelieved); 0: every one is believed.
    double network_if{GfHybridLink::kNone};   ///< The network's typical scale of the ionosphere-free term: the median of its lines of sight's s_cs.
};

/// What one station's decisions add to the run's counts of the hybrid form (GfArcJumpCounters::hybrid_*).
struct GfDecisionCounts {
    long long terms_none{0};        ///< Terms absent.
    long long terms_warm{0};        ///< Terms in the line of sight's own variance.
    long long terms_cold{0};        ///< Terms in the station's cross-section.
    long long own_refused{0};       ///< Own ionosphere-free scales not believed.
    long long rejects_no_pair{0};   ///< Steps with p below alpha that no integer pair fits better than no slip.
};

/// The joint or hybrid form's decision per stepped line of sight of one station, parallel to GfStationStep::stepped.
struct GfJointDecisions {
    GfJointDecisions() = default;
    /// @param n The stepped lines of sight, none decided yet.
    explicit GfJointDecisions(std::size_t n)
        : t(n, GfHybridLink::kNone), has_if(n, 0), present(n, 0), pair(n, {0, 0}), p(n, GfHybridLink::kNone) {}
    std::vector<double> t;                    ///< The statistic; NaN without a term
    std::vector<char>   has_if;               ///< The ionosphere-free term was used
    std::vector<char>   present;              ///< The present bar would have flagged it
    std::vector<std::pair<int, int>> pair;    ///< The best integer pair
    std::vector<double> p;                    ///< The hybrid form's p-value
    GfDecisionCounts    counts;               ///< The station's own counts, added to the run's at its answer
    std::exception_ptr  error;                ///< What the station's task threw; rethrown at the station's answer
};

/**
 * @brief Step every present station's dual-band arcs.  The present test (neither form armed) decides and settles here.
 * @param qc      The slip-QC channel: the epoch's rows read; the arcs and the sample count written.
 * @param present Per-station presence.
 * @param n_live  Stations with rows and state.
 * @param now_s   The epoch (continuous GPS seconds).
 * @param parallel_on The stations step in parallel, each its own arcs; the samples are counted after them.
 * @param n_threads   OpenMP thread count.
 * @return One entry per station below @p n_live.  It points into the channel's rows and arcs.
 */
std::vector<GfStationStep> gfStepStations(SlipQcChannel& qc, const std::vector<bool>& present, int n_live,
                                          double now_s, bool parallel_on, int n_threads);

/**
 * @brief The hybrid form's terms (GfArcJump.hpp, "The hybrid form"): each tested line of sight's three values, its own
 *        scale where its history holds m values, and the station's leave-one-out centre and scale.  Each station by its
 *        own task; the pool is joined after them, in station order.
 * @param qc          The slip-QC channel (read: the knobs and the ionosphere-free samples).
 * @param steps       The stepped stations; each verdict receives its history values (@c hyb_val).
 * @param pool        Receives the network's standardized values, in station order.
 * @param parallel_on The stations run in parallel.
 * @param n_threads   OpenMP thread count.
 * @return The terms, parallel to @p steps and to their lines of sight.
 */
std::vector<std::vector<GfHybridLink>> gfHybridTerms(const SlipQcChannel& qc, std::vector<GfStationStep>& steps,
                                                     GfHybridPool& pool, bool parallel_on, int n_threads);

/**
 * @brief The fit of the cold terms' Student t on the network's pool, on the calling thread.
 * @param qc   The slip-QC channel (read: the knobs; written: the fit counts).
 * @param pool The pool of the epoch.
 * @return The epoch's fit.
 */
GfHybridFit gfFitHybridTerms(SlipQcChannel& qc, const GfHybridPool& pool);

/**
 * @brief Every station's decisions under the hybrid or the joint form, each station by its own task.
 *
 * A task reads the knobs, the epoch's rows and samples and the fit, and writes its own station alone: the verdicts, the
 * arcs (each settles on its decision), the joint form's trailing scales and the entry returned.  The run's counts are
 * not touched: the caller adds each entry's @c counts and rethrows its @c error in station order.  The result is the
 * same bytes at any thread count.
 *
 * @param qc          The slip-QC channel (the stations' histories written).
 * @param steps       The stepped stations (verdicts written).
 * @param hyb         The hybrid form's terms; not read under the joint form.
 * @param fit         The epoch's fit; not read under the joint form.
 * @param parallel_on The stations run in parallel.
 * @param n_threads   OpenMP thread count.
 * @return One entry per station; empty entries for absent stations and where neither form is armed.
 */
std::vector<GfJointDecisions> gfDecideStations(SlipQcChannel& qc, std::vector<GfStationStep>& steps,
                                               const std::vector<std::vector<GfHybridLink>>& hyb,
                                               const GfHybridFit& fit, bool parallel_on, int n_threads);

}  // namespace GnssProcessor
