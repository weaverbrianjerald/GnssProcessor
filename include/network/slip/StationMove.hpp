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
 * whose reference changed at the epoch, because the detector then moved the chain by a median of its own.  Over a stop of the
 * network, where half of the chains or more change their reference, that amount is put back: it is the new reference's own
 * value with its sign turned.  The offset is then free only where the new reference was not tracked before the stop.  A step
 * the detector's reference gate has taken out of a chain is put back first, so the reference is tested like every other arc.
 * With the satellites' own steps out of the values (below) their share of that step is not put back; it is known when the
 * reference's own step was read, and where it was not the offset is free.
 *
 * ## The decision
 *
 * One function, @ref GnssProcessor::stationMoveDecide "stationMoveDecide", decides on every station of the epoch.
 *
 * At a station the displacement's weighted sum of squares over 3 is divided by the variance of what the same fit leaves.
 * With nothing moved the ratio follows F with 3 and the fit's degrees of freedom, so the station is measured by its own
 * noise at that epoch and by nothing learned from other days.  Slips on several arcs, a step of the reference satellite
 * and noise do not look like a displacement: they stay in the residuals and the ratio is small.  With few rows left over
 * the critical value is large by itself: no least number of rows is set beyond a fit that can be solved and leaves one.
 *
 * Rows that slipped on top of a move (an arc, or a chain's reference) are found by reading the ratio with no row left
 * out, with one and with two, each time the one whose leaving out helps most.  Each reading pays for its choice: its
 * probability is multiplied by the number of readings and by the number of ways the rows can be chosen.  The smallest is
 * the station's.
 *
 * Over the epoch's n stations the probabilities are sorted, and all up to the largest r with p(r) <= r level / n are
 * moves (the step-up of Benjamini and Hochberg).  With nothing moved the chance of any opening is the level; with
 * several stations moved each makes the next easier to see.  The level follows from one key, the false openings a day
 * accepted over the whole network, and the time the epoch covers (@ref GnssProcessor::stationMoveLevel
 * "stationMoveLevel").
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
 * from the stations not read as moved (a moved station would be read as steps of its satellites); then the moves again on
 * the values without the satellites' steps.  A station read as moved by either has moved, so the two share the epoch's
 * level; the second reading is taken where it reads one too, so that a satellite's own step is not left in the station's
 * values as a slip.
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
    /// The offset has no prior: the reference changed at the epoch and what the detector moved the chain by is not put back
    /// (@ref ref_known), or the gate moved the chain, its values have lost the satellites' steps and the reference's own step
    /// was not read.  Its reference is then not tested.
    bool        free{false};
    bool        fired{false};       ///< The detector's reference gate fired on it at the epoch.
    bool        ref_known{false};   ///< Its reference changed over a stop, and what the detector moved it by is put back.
};

/// @brief One arc of a station at one epoch.
struct StationMoveRow {
    std::string     sat;              ///< The satellite.
    std::string     pair;             ///< Its signal pair.
    int             chain{-1};        ///< Its chain (index into @ref StationMoveInput::chains).
    Eigen::Vector3d design{Eigen::Vector3d::Zero()};   ///< -(e_sat - e_ref): what a displacement of 1 m does to the value.
    double          y_m{0.0};         ///< The value about the pool's median, with what the detector took out of the chain put back (m).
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

/// @brief The fit of one station's displacement, with some rows left out.
struct StationMoveFit {
    Eigen::Vector3d     d{Eigen::Vector3d::Zero()};   ///< The displacement (m), in the axes of the lines of sight.
    bool                solved{false};  ///< The geometry determines d and a row is left over; else d is zero.
    double              move_sum{0.0};  ///< d' N d, N the information of d: the displacement's weighted sum of squares.
    double              left_sum{0.0};  ///< The residuals' weighted sum of squares, the offsets' priors included.
    int                 dof{0};         ///< Rows in the fit less the unknowns.
    int                 tested{0};      ///< Rows in the fit and references with a prior: what can have slipped on top.
    double              rms_m{0.0};     ///< The residuals' rms over the rows in the fit (m).
    double              worst{0.0};     ///< The largest residual in units of its bar, the tested references included.
    std::vector<double> left_m;         ///< Per row: the value less the displacement and its chain's offset (m).
    /// What leaving an entry out takes off @c left_sum: per row in the fit, and per chain whose reference is tested;
    /// zero for the others.
    std::vector<double> arc_gain, ref_gain;
    StationMoveOut      out;            ///< What was left out.

    /// @return The post-fit variance factor; infinity when d is not determined.
    double s02() const;
    /// @return The chance of residuals this large if the slip test's scales were right (chi-square); 1 when d is not
    ///         determined.  Printed with a move, not a condition of it.
    double globalP() const;
};

/// @brief Why a station's values are not read as a move.
enum class StationMoveCause : std::uint8_t {
    None,             ///< They are.
    NoDisplacement,   ///< No displacement stands out from what it leaves.
    FewRows,          ///< The fit cannot be solved, or leaves no row to measure it by.
};

/// @return The cause's name for the events ("none", "no_displacement", "few_rows").
const char* stationMoveCauseName(StationMoveCause c);

/// @brief What a station's displacement was read from.
enum class StationMoveReadBy : std::uint8_t {
    Itself,   ///< Its own values.
    Block,    ///< Its group's (network/slip/StationMoveBlock.hpp): the fit's displacement is the group's.
    Field,    ///< The field of the network's displacements (network/slip/StationMoveField.hpp).
};

/// @brief The decision on one station's values at one epoch.
struct StationMoveDecision {
    StationMoveFit   fit;          ///< The fit of its smallest probability, the slips on top left out.
    double           stat{0.0};    ///< -log10 of that probability, its choice of rows paid for.
    double           bar{0.0};     ///< What @c stat had to reach at the epoch (the step-up over its stations).
    StationMoveCause cause{StationMoveCause::NoDisplacement};
    StationMoveReadBy by{StationMoveReadBy::Itself};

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

/// @brief The new place that a reading of the whole network gives a station (network/slip/StationMovePlace.hpp).
struct StationMovePlace {
    bool            known{false};                    ///< False: opened about its old place at the response's opened sigmas.
    Eigen::Vector3d move{Eigen::Vector3d::Zero()};   ///< From the old place: east, north, up (m).
    double          sigma_across_m{0.0};             ///< Its stated sigma, one axis across (m).
    bool            read{true};                      ///< False: it had no reading over the stop, and nobody knows whether it moved.
};

/// @brief What the PASS A stages hand on (empty with @c network.station_open_move off).
struct StationMoveEpoch {
    bool                armed{false};
    StationMoveReadings read;
    std::set<int>       displaced;   ///< Stations read as moved on the values as they are.
    /// The stations opened without asking the frame's floor, with their new places (@c network.station_open_field_place); else empty.
    std::map<int, StationMovePlace> places;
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
 * @brief The same with the displacement known: only the chains' offsets are read.
 * @param in     The station's arcs and chains.
 * @param d_ecef The displacement (m), in the axes of the lines of sight.
 * @param out    The rows and references to leave out.
 * @return The fit; @c solved with a row in it, its degrees of freedom without the displacement's three.
 */
StationMoveFit stationMoveFitAt(const StationMoveInput& in, const Eigen::Vector3d& d_ecef, const StationMoveOut& out = {});

/**
 * @brief Adds to @p out the row or the reference whose leaving out takes most off the residuals of @p f.
 * @param in  The station's arcs and chains.
 * @param f   A fit of them.
 * @param out Written: the rows and references left out so far, with one more.
 * @return False when nothing is left to take out.
 */
bool stationMoveLeaveOneMore(const StationMoveInput& in, const StationMoveFit& f, StationMoveOut& out);

/**
 * @brief The level of one reading of an epoch: the chance of any false opening it may take.
 * @param false_per_day False openings a day accepted over the whole network (@c network.station_open_move_false_per_day).
 * @param dt_s          Seconds since the epoch before (0 at the first: nothing is read there).  An epoch after a gap has
 *                      the gap's share, so the levels of a day add up to the key at any epoch interval.
 * @param readings      Readings the epoch takes, which share its level.
 * @return The level, at most 1.  It counts epochs as independent; how far those of 1 s are is not measured.
 */
double stationMoveLevel(double false_per_day, double dt_s, int readings);

/**
 * @brief The decision: which stations' values at one epoch are a displacement, and which rows slipped on top of it.
 *
 * The one place that decides; the file's head states the rule.  The fit, the order of the readings, the opening and the
 * events do not depend on it.
 *
 * @param station Every station of the epoch by index: @c in is read, @c say written.  A station whose fit cannot be
 *                solved is not one of the epoch's n.
 * @param level   The chance of any false opening in this reading (@ref stationMoveLevel).
 */
void stationMoveDecide(std::map<int, StationMoveReading>& station, double level);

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
 * @param level       The level of this reading (@ref stationMoveLevel).
 * @param over_stop   The values span a stop of the network: a chain whose reference changed gets back what the detector
 *                    moved it by.  Only on the values as they are (@p steps null).
 * @return The readings.
 */
StationMoveReadings stationMoveReadings(const std::vector<NetStation>& stations, const std::vector<bool>& present,
                                        const std::vector<std::vector<PppObservation>>& modeled, int i_lo,
                                        int n_sta_total, const GnssConfig& config, const SatelliteStepEpoch* steps,
                                        double level, bool over_stop = false);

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
