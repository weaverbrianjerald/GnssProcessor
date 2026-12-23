#pragma once
/**
 * @file StationSplit.hpp
 * @brief One station's data rows: its births, its rows and their split into the shared border and the local block.
 *
 * A family file of PASS B's station build: the steps of the family in
 * kStationBuildSteps / kStationCarrySteps (network/assembly/StationBuild.hpp), cut from
 * networkPassB_'s produce loop (scripts/nom_pb1b_cut.py) and edited by hand since.
 */

#include <cstdint>
#include "network/driver/RunTypes.hpp"
#include "network/assembly/ParamInventory.hpp"
#include "network/assembly/Contributions.hpp"
#include "network/assembly/StationRows.hpp"   // StationDataRows
#include <Eigen/Dense>
#include <map>
#include <set>
#include <vector>

namespace GnssProcessor {

// ---- PASS B station steps, declarations ----

struct StationBuild;                       // network/assembly/StationBuild.hpp
struct StationCarryFrame;                  // network/assembly/StationBuild.hpp
enum class StationStep : std::uint8_t;     // network/assembly/StationBuild.hpp
class GnssConfig;
class NetworkEstimator;
struct StationParams;
class SphericalHarmonicIonosphere;
class GlobalIonosphereMap;
struct GlobalVtecShConfig;

/**
 * @brief The station's births, its data rows and their split.
 *
 * Step `data_rows` of kStationBuildSteps (network/assembly/StationBuild.hpp); its kinds: DataCode,
 * DataCodeCompanion, DataPhase, DataPhaseSecond. Records: A_s, A_r, w, y, row_tags, h2local,
 * n_data_rows, param_inv; Done on empty innovations or an H/state mismatch (empty_innov,
 * state_mismatch). Cut from networkPassB_'s produce loop, and edited since.
 * @param build One station's build: the station and its slot writable, the run read only.
 * @return StationStep::Done on empty innovations or an H/state mismatch, else
 * StationStep::Next.
 */
StationStep networkStationDataRows(StationBuild& build);

/**
 * @brief The split of station @p st's data rows: each slot's disposition, and the rows'
 *        Jacobian entries written straight into the shared border @p A_s (clock, phase-bias
 *        and code-bias columns) and the local nuisance block @p A_r.
 *
 * Decides, per slot of the station's set, the disposition it takes (@p col_disp: border, local block, held
 * coordinate, held at its seed by @p ifb_rule or by network.station_single_band_park, or unobserved), which
 * the parameter inventory records, and fills the slot → A_r-column map @p h2local.  A slot that no row with
 * weight reads with a nonzero entry is unobserved.  Each entry of @p rows then goes to its slot's border or
 * local column; no dense matrix of rows by slots is formed.  With network.station_position_prior the position
 * slots (up only with a birth sigma above 0) are local columns holding east, north and up offsets; a held one
 * that survives into A_r throws (linearity invariant), and the try/catch of the PASS-B produce loop catches it.
 *
 * @param ifb_rule The run's receiver IFB rule (@c ctx.param_inventory.rx_ifb,
 *                 built once per run by @c networkRxIfbRule): which receiver
 *                 IFB columns are left out of the local block.
 * @param[out] tags One contribution tag per data row: @c DataCode or
 *                 @c DataPhase with the row's satellite and signal
 *                 (@c tagDataRows), changed to @c DataCodeCompanion or
 *                 @c DataPhaseSecond by the weight pass that scales the row, so a
 *                 tag and a weight cannot disagree.
 *
 * A free function (formerly Application::networkSplitStation_), so the station
 * steps in the family files can call it; @p config_ is the run's configuration.
 *
 * @param config_  The run's configuration (the single-band hold, the position prior and the extra-band,
 *                 second-code and second-phase scales read it; the other weight passes read @p st alone).
 * @param[in,out] st The station: its parameter set, sigma maps and signal cells are read; its row counters
 *                 are incremented, its receiver IFB state (@c l5b) advanced, and with
 *                 network.station_single_band_park its list of held receiver phase biases rebuilt.
 * @param est      The network estimator: the shared-border width and the border column of each
 *                 satellite clock, phase bias and code bias.
 * @param rows     The station's data rows in sparse form (Jacobian entries per row, slot count,
 *                 innovations, observation variances, row identities).
 * @param[out] A_s Shared-border design block, @c rows.rows() by the border width, reassigned.
 * @param[out] A_r Local design block, @c rows.rows() by the number of local columns, reassigned.
 * @param[out] w   Row information weights (1 / variance, after the weight passes), reassigned.
 * @param[out] y   Row innovations, reassigned from @c rows.
 * @param[in,out] h2local Station slot index to A_r column of the local block; one entry is added per
 *                 local column.
 * @param[out] col_disp Disposition of each slot of the station's set (pinned, border, local,
 *                 held at seed, unobserved), indexed by slot and reassigned.
 */
void networkSplitStation(const GnssConfig& config_, NetStation& st, const NetworkEstimator& est,
                         const StationDataRows& rows, const RxIfbRule& ifb_rule,
                         Eigen::MatrixXd& A_s, Eigen::MatrixXd& A_r, Eigen::VectorXd& w,
                         Eigen::VectorXd& y, std::map<int, int>& h2local,
                         std::vector<ParamDisposition>& col_disp, std::vector<RowTag>& tags);

/**
 * @brief The extra-band code rows of a station that the split excludes (zero weight)
 *        because the knob estimates the receiver IFB, with the station's
 *        counts and edge state kept.
 *
 * An extra-band code row carries the satellite's extra-band code bias.  When that bias
 * is a shared column this epoch the column takes it, and the row informs the receiver
 * IFB.  When it is not (the satellite's key is held by fewer than two stations, so the column registration
 * pruned it, or the code-pair admission, network.cb_admission, keeps it station-local) the row carries the
 * whole satellite bias, metres, with nothing to take it up: an estimated, carried IFB
 * would integrate a share of it and push it onto the station's other extra-band rows
 * and their ionosphere, and with the IFB term held instead the row closes the
 * station's geometry-free level direction with that bias (the ionosphere, the receiver
 * DCB and the ambiguities move with it).  Neither is information, so the row is
 * excluded: the split sets its weight to zero, and a local column that then has no
 * weighted row (the IFB itself, or a station-local satellite code bias) is left out of the block.  A zero weight is
 * a defined case for every reader of the row weights (the block cofactor check counts
 * such a block as not checkable; the standardized residuals read zero).
 *
 * Called by @ref GnssProcessor::networkSplitStation "networkSplitStation" only when @ref GnssProcessor::RxIfbRule::estimated_by_knob "RxIfbRule::estimated_by_knob", inside the
 * parallel produce phase: it reads the station's parameter set and data rows and
 * writes only the station's own @p s (the rows excluded, the governed columns left with no
 * weighted row, the registration edges, and the family signals).  The set holds the columns of
 * this epoch's rows; the split has not yet decided their dispositions.
 *
 * @param s           The station's state of the estimated receiver IFBs, of any extra band (written).
 * @param set         The station's parameter set (governed columns, satellite code-bias
 *                    columns).
 * @param rows        The station's data rows (their entries and the row identities
 *                    @c satellite_ids / @c signal_types).
 * @param shared_cols The slots the split writes into the shared border.
 * @return The data rows to exclude, ascending.
 */
std::vector<int> rxIfbExcludedRows(RxIfbStationState& s, const StationParams& set,
                                   const StationDataRows& rows, const std::set<int>& shared_cols);

// ---- End of the PASS B station steps, declarations ----

} // namespace GnssProcessor
