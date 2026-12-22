#pragma once
/**
 * @file StationMove.hpp
 * @brief A station's own displacement between two epochs, read from the IF-TD slip test's values: the arcs of a station
 *        that moved are not restarted, and the station is opened at the epoch of the move
 *        (@c network.station_open_move, route D of the earthquake response).
 *
 * ## What is read
 *
 * The slip test's value of satellite i at a station is the between-epoch change of its ionosphere-free phase less that of
 * its chain's reference satellite.  A displacement d of the station moves every one of them together:
 *
 *     dd_i = -(e_i - e_ref) . d + (the reference's own change) + noise,
 *
 * with e the unit vector from the station to a satellite.  Read arc by arc, a move of a few centimetres is a slip on
 * several arcs at once: they are restarted and their held integers released, and what is left cannot tell the move from
 * the new integers.  Read together, three numbers explain all of them.
 *
 * ## The fit
 *
 * Per station and epoch: the displacement (3 unknowns) and one offset per chain, by least squares with the slip test's
 * own scales (@ref GnssProcessor::ifTdShrunkScale "ifTdShrunkScale" times the elevation map).  The offset is the
 * reference satellite's own change, common to its chain, with the reference's own scale as its prior; it is free on a chain
 * whose reference changed at the epoch, because the detector then moved the chain by a median of its own.  A step the
 * detector's reference gate has taken out of a chain is put back first, so the reference is tested like every other arc.
 *
 * ## The decision
 *
 * One function, @ref GnssProcessor::stationMoveDecide "stationMoveDecide", takes a station's fit and the fits of every
 * station at the epoch and says whether the values show a displacement, whether that displacement explains them, which
 * rows slipped on top of it (an arc, or a chain's reference, one at a time), and otherwise the cause.  Slips on several
 * arcs, a step of the reference satellite and noise do not look like a displacement: the residuals say so.  Whatever its
 * bars, enough rows must be left over to tell a displacement from a burst of slips of one size:
 * @ref GnssProcessor::kStationMoveMinDof "kStationMoveMinDof", or
 * @ref GnssProcessor::kStationMoveMinDofLeftOut "kStationMoveMinDofLeftOut" with a row left out.
 *
 * ## What follows
 *
 * At a station whose move is read and which the response can open (network/qc/StationOpen.hpp, route D) every arc's value
 * becomes what the fit left, about the pool's median.  The common-band preview, the slip test, its witnesses and its
 * station scale read that value: an arc of a station that only moved is not restarted and keeps its integer, an arc that
 * slipped as well is over its bar by its slip alone.  At every other station nothing changes.
 *
 * ## With the satellites' own steps (network/slip/SatelliteStep.hpp)
 *
 * The two readings share the values, so they are taken in turn: the moves on the values as they are; the satellites' steps
 * from the stations that show no displacement (a moved station would be read as steps of its satellites); then the
 * moves again on the values without the satellites' steps.  A station read as moved by either has moved; the second
 * reading is taken where it reads one too, so that a satellite's own step is not left in the station's values as a slip.
 */

#include <Eigen/Dense>

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetStation;
struct PppObservation;
struct SatelliteStepEpoch;
class GnssConfig;

/// Fewest rows left over after the unknowns for a move to be read, with every row in the fit.
inline constexpr int kStationMoveMinDof = 5;

/// The same with one or two rows left out: leaving rows out makes a burst of slips look more like a displacement.
inline constexpr int kStationMoveMinDofLeftOut = 7;

/// Most rows (arcs or references) a fit leaves out.
inline constexpr int kStationMoveMaxLeftOut = 2;

/// Arcs of one station over their bars in one epoch that ask for an explanation: fewer are ordinary slips.
inline constexpr int kStationMoveTriggerArcs = 3;

/// @brief One gradient chain of a station: a constellation's arcs of one signal pair, differenced against one reference.
struct StationMoveChain {
    std::string key;                ///< The detector's chain name.
    std::string ref_sat;            ///< Its reference satellite.
    std::string pair;               ///< The reference's signal pair ("L1C_L2W").
    double      ref_sigma_m{0.0};   ///< The reference's own scale (m): the prior of the chain's offset.
    double      ref_thr_m{0.0};     ///< The reference's own bar (m).
    bool        first{true};        ///< The satellites' first pair: the chain the fit reads.
    /// The offset has no prior: the reference changed at the epoch, or the gate moved the chain and its values have lost
    /// the satellites' steps.  Its reference is then not tested.
    bool        free{false};
    bool        fired{false};       ///< The detector's reference gate fired on it at the epoch.
};

/// @brief One arc of a station at one epoch.
struct StationMoveRow {
    std::string     sat;              ///< The satellite.
    std::string     pair;             ///< Its signal pair.
    int             chain{-1};        ///< Its chain (index into @ref StationMoveInput::chains).
    Eigen::Vector3d design{Eigen::Vector3d::Zero()};   ///< -(e_sat - e_ref): what a displacement of 1 m does to the value.
    double          y_m{0.0};         ///< The value about the pool's median, the reference gate's step put back (m).
    double          seen_m{0.0};      ///< The value about the pool's median as the slip test has it (m).
    double          sigma_m{0.0};     ///< The arc's scale (m).
    double          thr_m{0.0};       ///< The arc's bar in the slip test (m).
};

/// @brief One station's arcs and chains at one epoch.
struct StationMoveInput {
    std::vector<StationMoveChain> chains;
    std::vector<StationMoveRow>   rows;
    int over_bar{0};                  ///< Arcs over their bar as the slip test has them.
};

/// @brief The rows a fit leaves out: the slips on top of a move.
struct StationMoveOut {
    std::set<int>         arcs;   ///< Rows (index into @ref StationMoveInput::rows).
    std::set<std::string> refs;   ///< Reference satellites, out of every chain they are the reference of.

    /// @return How many rows and references are out.
    int size() const { return static_cast<int>(arcs.size() + refs.size()); }
};

/// @brief One row or reference read as a slip of its own: what the fit without it says.
struct StationMoveSlip {
    double gain{0.0};    ///< What leaving it out takes off the weighted sum of squares (its standardized residual squared).
    double alone{0.0};   ///< Its residual against the fit without it, in units of its own bar in the slip test.
};

/// @brief The fit of one station's displacement, with some rows left out.
struct StationMoveFit {
    Eigen::Vector3d     d{Eigen::Vector3d::Zero()};   ///< The displacement (m), in the axes of the lines of sight.
    bool                solved{false};  ///< The geometry determines d; else d is zero.
    double              move_sum{0.0};  ///< d' N d, N the information of d: the displacement's weighted sum of squares.
    double              left_sum{0.0};  ///< The residuals' weighted sum of squares, the offsets' priors included.
    int                 dof{0};         ///< Rows in the fit less the unknowns.
    double              rms_m{0.0};     ///< The residuals' rms over the rows in the fit (m).
    double              worst{0.0};     ///< The largest residual in units of its bar, the tested references included.
    std::vector<double> left_m;         ///< Per row: the value less the displacement and its chain's offset (m).
    std::vector<StationMoveSlip> arc;   ///< Per row in the fit; zero for the others.
    std::vector<StationMoveSlip> ref;   ///< Per chain whose reference is tested; zero for the others.
    StationMoveOut      out;            ///< What was left out.

    /// @return The post-fit variance factor; infinity when d is not determined.
    double s02() const;
};

/// @brief Why a station's values are not read as a move.
enum class StationMoveCause : std::uint8_t {
    None,             ///< They are.
    NoDisplacement,   ///< They show none.
    Residuals,        ///< They show one, and it leaves too much unexplained.
    FewRows,          ///< One explains them, on too few rows to tell it from a burst of slips.
};

/// @return The cause's name for the events ("none", "no_displacement", "residuals", "few_rows").
const char* stationMoveCauseName(StationMoveCause c);

/// @brief The decision on one station's values at one epoch.
struct StationMoveDecision {
    StationMoveFit   fit;                 ///< The fit it ends with, the slips on top left out.
    double           stat{0.0};           ///< The statistic of the displacement.
    bool             displaced{false};    ///< The values show a displacement, explained by it or not.
    StationMoveCause cause{StationMoveCause::NoDisplacement};

    /// @return The displacement explains the values: the station moved.
    bool moved() const { return cause == StationMoveCause::None; }
};

/// @brief One station's reading: its rows and the decision on them.
struct StationMoveReading {
    StationMoveInput    in;
    StationMoveDecision say;
    bool                steps_out{false};    ///< Read on the values without the satellites' steps.
};

/// @brief Every station's reading at one epoch, with the medians of the pools it was taken about.
struct StationMoveReadings {
    std::map<int, StationMoveReading> station;   ///< By station index; a station without an arc has none.
    std::map<std::string, double>     median_m;  ///< By signal pair.
};

/// @brief What the PASS A stages hand on (empty with @c network.station_open_move off).
struct StationMoveEpoch {
    bool                armed{false};
    StationMoveReadings read;
    std::set<int>       displaced;   ///< Stations that show a displacement on the values as they are.
    /// The values the slip test reads in place of its own, by (station index, satellite, signal pair) (m).
    std::map<std::tuple<int, std::string, std::string>, double> left_m;
};

/**
 * @brief Fit one station's displacement.  Decides nothing.
 * @param in  The station's arcs and chains; the rows of its @c first chains enter the fit.
 * @param out The rows and references to leave out.
 * @return The fit; every row of @p in has its value left, the rows left out and the further chains included.
 */
StationMoveFit stationMoveFit(const StationMoveInput& in, const StationMoveOut& out = {});

/**
 * @brief The decision: whether a station's values at one epoch are a displacement, and which rows slipped on top of it.
 *
 * The one place that holds the bars.  What it holds now is a FIRST FORM, to be replaced by one whose critical values
 * follow from a stated level, the station's own residuals and the other stations of the same epoch (@p epoch, which the
 * first form does not read).  The fit, the order of the readings, the opening and the events do not depend on the form.
 *
 * @param in    The station's arcs and chains.
 * @param whole Its fit with every row in.
 * @param epoch The same fit of every station at the epoch, this one's included, by station index.
 */
StationMoveDecision stationMoveDecide(const StationMoveInput& in, const StationMoveFit& whole,
                                      const std::map<int, StationMoveFit>& epoch);

/**
 * @brief Read every present station at one epoch from the detectors' published values.
 *
 * The pools, their medians and scales and the arcs' bars are the slip test's own.
 *
 * @param stations    The roster (the detectors and the stations' scales are read).
 * @param present     Station present this epoch.
 * @param modeled     The epoch's modelled rows by station (their lines of sight).
 * @param i_lo        First station of the scan.
 * @param n_sta_total Station count.
 * @param config      The slip test's keys.
 * @param steps       The satellites' own steps to take out of the values first, or nullptr.
 * @return The readings.
 */
StationMoveReadings stationMoveReadings(const std::vector<NetStation>& stations, const std::vector<bool>& present,
                                        const std::vector<std::vector<PppObservation>>& modeled, int i_lo,
                                        int n_sta_total, const GnssConfig& config, const SatelliteStepEpoch* steps);

/**
 * @brief Settle the epoch's readings with the ones taken without the satellites' steps: every station takes the second,
 *        but one that only the first reads as moved, and the medians are the second's (the slip test's pools have lost
 *        the satellites' steps too).
 * @param first  The readings on the values as they are; written.
 * @param second The readings on the values without the satellites' steps.
 */
void stationMoveSettle(StationMoveReadings& first, StationMoveReadings second);

/**
 * @brief The slip test's value of one arc: what the station's move left of it, or its own.
 * @param moves The epoch's readings, or nullptr.
 * @param sta   Station index.
 * @param sat   Satellite.
 * @param pair  Signal pair.
 * @param own_m The slip test's own value (m).
 * @param taken Written: true when the value is what a move left.
 */
double stationMoveValue(const StationMoveEpoch* moves, int sta, const std::string& sat, const std::string& pair,
                        double own_m, bool* taken = nullptr);

/**
 * @brief The reference resets of a station whose move is taken: a reference the gate fired on and the fit explains is not
 *        reset, one the fit left out is, whether the gate fired or not.  A reference that was not tested keeps its reset.
 * @param r    The station's reading.
 * @param keys The detector's reference reset keys of the epoch; written.
 * @return References kept, references added.
 */
std::pair<int, int> stationMoveResets(const StationMoveReading& r, std::vector<std::string>& keys);

}  // namespace GnssProcessor
