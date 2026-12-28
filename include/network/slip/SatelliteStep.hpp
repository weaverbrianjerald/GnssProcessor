#pragma once
/**
 * @file SatelliteStep.hpp
 * @brief Each satellite's own between-epoch step as the network's phase sees it, read once per epoch and used by the
 *        IF-TD slip test, its common-band preview, the stations' moves, the geometry-free jump test and the satellite
 *        clock anchor's release.
 *
 * ## What is read
 *
 * The between-epoch IF phase double difference of satellite s at station i is
 *
 *     dd_i(s) = e_s - e_ref(i) + (what is station i's alone) + noise,
 *
 * with e the change of a satellite's a priori clock error (and of its orbit's common part).  The station x satellite
 * fit of the pool (@ref GnssProcessor::ifTdSatCentreFit "ifTdSatCentreFit", five sweeps of a median polish over the
 * satellites with at least @ref GnssProcessor::kSatelliteStepMinStations "kSatelliteStepMinStations" non-reference
 * samples) gives e_s as the satellite's own part, up to one constant per constellation.  A satellite with fewer, or
 * with none because it is always a station's reference, is read as minus the median station part of the stations
 * that share it as reference, when there are at least that many.
 *
 * ## Its uses
 *
 *   - **The slip test, its preview and the stations' moves** (@c network.cycle_slip.if_phase_td_sat_centre, value
 *     @c satellite): a value loses its satellite's part and gets its reference satellite's part back.  The station's
 *     part is NOT taken out: it can be that station's own slip of its reference, which the @c true form swallows.
 *   - **The jump test's ionosphere-free reading** (@c network.cycle_slip.gf_arc_jump_hybrid_m and @c gf_arc_jump_joint_bar,
 *     network/slip/GfArcJump.hpp): the link's own step (@ref GnssProcessor::satelliteStepLinkOwn "satelliteStepLinkOwn"),
 *     which is without the station's part as well, whatever the slip test itself pools.
 *   - **The release of the clock anchor** (@c network.clock_anchor_step_release): a satellite whose step about its
 *     constellation's median is beyond the larger of a floor and a multiple of its own ordinary step goes into
 *     @c EpochEvents::Slip::sat_clock_step, the event the anchor already answers.
 *
 * ## A chain the reference gate has moved
 *
 * When the detector's reference gate fires coherently it takes the chain's median out of every value before the pool
 * sees them, so the reference's part is out already, and with it the median part of the station's satellites.  Only the
 * latter is put back there.  For the reading of a reference-only satellite the gate's median is added back first.  The
 * reading of a station's move puts the rest of the gate's median back as well (@ref
 * GnssProcessor::satelliteStepGateBack "satelliteStepGateBack"): the station's move is in it.
 *
 * ## A station that moved
 *
 * A move of a station (network/slip/StationMove.hpp) is in every value of its arcs, and several moved stations would be
 * read as steps of their satellites.  Such stations are left out of the reading; their values still lose the parts read
 * from the others.  Where no station's move is read, the share of the readings that bear a step out tells the two
 * apart: a clock steps by the same amount at every station, a move that neighbours share does not.
 *
 * ## A step that is applied to the clock itself
 *
 * (network/solve/ClockStepMove.hpp.)  Such a reading must hold what the clock did since the epoch its kept value stands
 * for, no more and no less.  So it is taken from the station chains whose differences run from that very epoch: the
 * values of a chain that was not there then run over its absence, a step that is applied already included, and those of
 * a chain that came later miss a part.  A satellite that fewer than @ref GnssProcessor::kSatelliteStepMinStations
 * "kSatelliteStepMinStations" stations have as an ordinary one is read from those and the ones that have it as their
 * reference together.  A reference counts also when it has no value of its own, as in the epoch after its gate has
 * fired; without it a satellite that the stations have as reference only is not read in the epoch after its step.  And
 * a chain whose reference has just changed says nothing of that reference: its values have lost their common part.
 *
 * Such a reading is a step when it is larger than its own noise allows; no fixed size enters.  The noise is the root of two
 * estimated variances: o^2, the mean square of the satellite's last m readings (at most 60; for a reading that runs over
 * several epochs, across a stop of the network as well, times their number), and s^2, the squared standard error of this
 * one, from what its stations leave of it with f degrees of freedom.  So the reading over its noise follows Student's t with
 * the degrees of freedom of such a sum (Welch and Satterthwaite), taken as m at the most,
 *
 *     nu = min(m, (o^2 + s^2)^2 / (o^4 / m + s^4 / f)),
 *
 * and it is a step beyond that t at one accepted rate of false steps (@ref GnssProcessor::kClockStepFalsePerDay
 * "kClockStepFalsePerDay").  The m is there because a few earlier readings can all be small by chance, and the sum would
 * then take the stations' word alone.  With few earlier readings or few stations nu is small and the bar high, so no least
 * number of either is set.  Nothing is a step without any earlier reading, because nothing is known of what this clock
 * does anyway, or where the noise comes out as nothing; and a satellite whose stations leave no degree of freedom (chains
 * with one satellite beside the reference) is not read for its clock.  Values that stand out (a station's slip, an earlier
 * step) enter both variances held at three times the median-based scale.  The reading's error is in both variances, on the
 * safe side.
 *
 * Checked, not fitted: 587,253 ordinary readings of eighteen observed networks, from each satellite's second on, stay inside
 * the derived curve (beyond its 5 % level there are 0.4, beyond 1 % 0.04, beyond 0.1 % 0.002, beyond 0.01 % 0.0003).  At the
 * level used one reaches its bar, 3.5 mm over 3.4 mm, of a satellite that five stations saw and that was no pivot.  Of the
 * 31 steps of 2 cm and more at two changes of the daily clock file 25 are found.  Not checked on a broadcast a priori.
 *
 * ## What it cannot see
 *
 * A step common to a whole constellation (it is the same for a satellite and its reference), and a satellite with fewer
 * than @ref GnssProcessor::kSatelliteStepMinStations "kSatelliteStepMinStations" readings.
 */

#include "network/slip/SlipQc.hpp"   // IfTdCentreSample, IfTdSatCentre

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetStation;

/// Fewest readings of a satellite (stations that track it other than as reference, or that share it as reference) for
/// its step to be read.  At 5 every synthetic slip of 21 cm and more is still seen.
inline constexpr int kSatelliteStepMinStations = 5;

/// Fewest other satellites of a station and constellation for the middle that @ref satelliteStepLinkOwn takes out.
inline constexpr std::size_t kLinkOwnStepMinOthers = 3;

/// A satellite's ordinary step is read from its last this many steps (30 minutes at 30 s).
inline constexpr std::size_t kSatelliteStepWindow = 60;

/// Fewest earlier steps for an ordinary step; with fewer the release bar is its floor alone.
inline constexpr std::size_t kSatelliteStepMinHistory = 10;

/// Least share of a satellite's readings that lie nearer to its step than to none, for the step to be its clock's.
inline constexpr double kSatelliteStepShare = 0.75;

/// False steps a day accepted over all the clocks that are tested, the network's pivots: one in a hundred days.  A false
/// one moves a pivot's value by about a centimetre and has it followed for ten epochs, which no user sees.  A real one is
/// found from this size on, with a precise a priori (the middle, and what 95 % of the readings need less than):
/// 14 and 29 mm where ten stations and more see the satellite, 24 and 61 mm where seven to nine do, 40 and 159 mm where five
/// or six do.  From about 5 cm on a step does harm (network/solve/ClockStepMove.hpp), so with five or six stations one that
/// does can be missed; then it stays in the pivot's links, as without this answer.
inline constexpr double kClockStepFalsePerDay = 0.01;

/// @brief The satellites' own parts of one IF-TD signal pair's pool at one epoch.
struct SatelliteStepFit {
    /// The pool's station x satellite fit.  @c col holds every satellite read this epoch, the ones read as a reference
    /// only included, and @c n_obs their number of readings.
    IfTdSatCentre         fit;
    /// What a value of a station chain gets back (m), keyed by @ref GnssProcessor::ifTdSatCentreRow "ifTdSatCentreRow": the
    /// reference satellite's part (its constellation's median part when the reference was not read), or, on a chain the
    /// reference gate has moved, the median part of the chain's satellites.
    std::map<int, double> put_back;
    /// The satellites of @c fit.col that were read from the stations that have them as reference (for the clocks, with the
    /// few others beside them), not by the fit.
    std::set<std::string> reference_only;
    /// The chains the reference gate has moved, with the median it took out of their values (m), by the same key.
    std::map<int, double> gate_m;
    /// How far each reading of a satellite of @c fit.col is off its part (m): a sample less its satellite's and its
    /// station chain's part, or a sharing chain's part plus the one of a satellite read as a reference only.
    std::map<std::string, std::vector<double>> misfit;
    bool for_clocks{ false };   ///< Read for the clocks themselves (the head of this file).
    /// Read for the clocks: the standard error of a satellite's part (m), that of a median: 1.2533 times the root mean square
    /// of its misfits over the root of their number, over the degrees of freedom that the chains' own parts leave.  A
    /// satellite without one has no degree of freedom left.
    std::map<std::string, double> se_m;
    std::map<std::string, double> se_free;   ///< Those degrees of freedom, by the satellites of @c se_m.
};

/// @brief The epoch's fits, by signal pair ("L1C_L2W"); empty when nothing that reads them is armed.
struct SatelliteStepEpoch {
    std::map<std::string, SatelliteStepFit> pair;
};

/// @brief One satellite's step this epoch.
struct SatelliteStepRead {
    double step_m{ 0.0 };           ///< Its part less its constellation's median part (m).
    int    n{ 0 };                  ///< The readings behind it.
    bool   reference_only{ false }; ///< Read from the stations that have it as reference.
    double share{ 0.0 };            ///< Share of the readings that lie nearer to the step than to none.
    double since_s{ 0.0 };          ///< The epoch the differences behind it run from, when it is read for the clocks (continuous-GPS s).
    double se_m{ 0.0 };             ///< Its standard error when it is read for the clocks (m).
    double se_free{ 0.0 };          ///< The degrees of freedom behind that error.
};

/// @brief The release test of one satellite's step.
struct SatelliteStepVerdict {
    bool   release{ false };   ///< |step| is beyond the bar.
    double bar_m{ 0.0 };       ///< The larger of the floor and k times the ordinary step (m).
    /// 1.4826 times the median size of the earlier steps (m); 0 with fewer than @ref kSatelliteStepMinHistory of them.
    double ordinary_m{ 0.0 };
};

/**
 * @brief Read the satellites' own parts from one signal pair's pool.
 *
 * @param samples The pair's samples from every present station, reference samples included.
 * @param moved   The chains whose reference gate moved the values this epoch, with the median it took out (m), keyed by
 *                @ref ifTdSatCentreRow.
 * @param left_out Stations whose samples are not read (they have a @c put_back like any other).
 * @param new_reference Chains that say nothing of their reference: it has just changed (keyed by @ref ifTdSatCentreRow).
 * @param for_clocks    Read for the clocks themselves: a satellite with too few non-reference samples for the fit is read
 *                      from those and the chains that share it as reference together.
 * @return The fit; empty parts when no satellite has @ref kSatelliteStepMinStations non-reference samples.
 */
SatelliteStepFit satelliteStepFit(const std::vector<IfTdCentreSample>& samples,
                                  const std::map<int, double>& moved,
                                  const std::set<int>& left_out = {}, const std::set<int>& new_reference = {},
                                  bool for_clocks = false);

/**
 * @brief A sample's value with the satellites' own steps taken out: dd - part(satellite) + what the chain gets back.
 *
 * A reference's own sample, and one of a satellite without a part or read as a reference only, return their raw value.
 *
 * @param f The pair's fit.
 * @param s The sample.
 * @return The value the slip test pools (m).
 */
double satelliteStepTakenOut(const SatelliteStepFit& f, const IfTdCentreSample& s);

/**
 * @brief What the reference gate took out of a chain, less the satellites' steps in it: added to the chain's values with
 *        the steps taken out, it gives the values of a chain the gate has not moved.
 *
 * @param f      The pair's fit.
 * @param ref    The chain's reference sample (its station and satellite).
 * @param gate_m The median the gate took out (m).
 * @return The amount (m), which is the median itself when no satellite's step was taken out of the chain; nothing when the
 *         reference's own part was not read (fewer than @ref kSatelliteStepMinStations readings of it).
 */
std::optional<double> satelliteStepGateBack(const SatelliteStepFit& f, const IfTdCentreSample& ref, double gate_m);

/**
 * @brief Each link's own between-epoch step.
 *
 * With the satellites' steps out, a value of station i is n_i(s) - n_i(ref): the link's own step less that of the
 * station's reference satellite, whose noise and slips every value of the station so carries with the opposite sign.
 * The median of the station's OTHER satellites of the constellation, the reference with its 0, takes n_i(ref) out; its
 * own link is left out of it, or the satellite in the middle would always read 0.  The reference satellite has a step of
 * its own in the same way.  On a chain the reference gate has moved, what the gate took out is put back first
 * (@ref satelliteStepGateBack).
 *
 * A step that most of a station's satellites share (a move of the station straight up, a reset of the receiver's phase)
 * is taken out with the reference's: it is no slip of one link.
 *
 * @param f       The pair's fit.
 * @param samples The pair's samples, reference samples included.
 * @return One step a sample (m), in their order.  With fewer than @ref kLinkOwnStepMinOthers others the value without the
 *         satellites' steps, and NaN for a reference; NaN also for the reference of a moved chain whose own step was not
 *         read, where the gate's median cannot be told from a step of the satellite's clock.
 */
std::vector<double> satelliteStepLinkOwn(const SatelliteStepFit& f, const std::vector<IfTdCentreSample>& samples);

/**
 * @brief The epoch's fits from the detectors' published jumps (the samples the IF-TD driver pools).
 *
 * @param stations    The roster; a station without a detector has no sample.
 * @param present     Station present this epoch.
 * @param i_lo        First station of the scan.
 * @param n_sta_total Station count.
 * @param all_pairs   Every band pair (@c network.cycle_slip.if_phase_td_pairs = all) or the first one per satellite.
 * @param left_out    Stations whose samples are not read.
 * @param since_s     Set, the steps are read for the clocks themselves (see the head of this file): from the chains whose
 *                    differences run from this epoch (@c IfPhaseSlipDetector::IfJumpInfo::since_s) alone, every
 *                    reference counted.  Empty: from every chain, as the slip test pools them.
 * @param flagged     Arcs (station, satellite) whose samples are not read: the slip tests have flagged them in this epoch.
 * @return The fits by signal pair.
 */
SatelliteStepEpoch satelliteStepEpoch(const std::vector<NetStation>& stations,
                                      const std::vector<bool>& present, int i_lo, int n_sta_total,
                                      bool all_pairs, const std::set<int>& left_out = {},
                                      std::optional<double> since_s = {},
                                      const std::set<std::pair<int, std::string>>& flagged = {});

/**
 * @brief One step per satellite: from the pair with the most readings (the first pair on a tie), about the median part of
 *        its constellation in that pair.  Read for the clocks, a pair without a standard error for the satellite is passed over.
 * @param e The epoch's fits.
 * @return Satellite to its step.
 */
std::map<std::string, SatelliteStepRead> satelliteStepReads(const SatelliteStepEpoch& e);

/**
 * @brief Test one satellite's step against its bar and add its size to the satellite's history.
 *
 * The history is read before the step joins it, and keeps the last @ref kSatelliteStepWindow sizes.  A released step joins
 * it too: the ordinary step is a median.
 *
 * @param sizes   The satellite's earlier step sizes, oldest first (m); updated.
 * @param step_m  Its step this epoch (m).
 * @param floor_m Smallest step that is a release (m).
 * @param k       Multiple of the ordinary step.
 * @return The verdict.
 */
SatelliteStepVerdict satelliteStepTest(std::vector<double>& sizes, double step_m, double floor_m,
                                       double k);

/// @brief The noise of a reading that is applied to a clock (this file's head).
struct ClockStepNoise {
    double size_m{ 0.0 };   ///< The root of the two estimated variances (m).
    double nu{ 0.0 };       ///< Their degrees of freedom together; 0 when one of the two is not known.
};

/**
 * @brief The noise of a reading, from the satellite's earlier ones and from its stations.
 * @param sizes  The sizes of the satellite's earlier readings (m), @ref kSatelliteStepWindow at most.
 * @param se_m   The reading's standard error (m).
 * @param se_free The degrees of freedom behind that error.
 * @param epochs The epochs it runs over (1 unless it is read late or across a stop).
 * @return The noise; @c nu is 0 without an earlier reading or without a degree of freedom.
 */
ClockStepNoise clockStepNoise(const std::vector<double>& sizes, double se_m, double se_free, double epochs);

/**
 * @brief The level of one reading: its share of @ref kClockStepFalsePerDay.
 * @param dt_s  Seconds the epoch covers (since the epoch before), so the rate holds at every epoch interval.
 * @param tests The clocks tested in the epoch; fewer than one counts as one.
 * @return The two-sided level.
 */
double clockStepLevel(double dt_s, int tests);

/**
 * @brief Whether a reading is more than its own noise allows.
 * @param step_m The reading (m).
 * @param noise  Its noise.
 * @param level  The two-sided level (@ref clockStepLevel).
 * @return True beyond Student's t at that level; false where the noise is not known or nothing.
 */
bool isClockStep(double step_m, const ClockStepNoise& noise, double level);

/**
 * @brief What a reading of this noise has to exceed to be a step.
 * @param noise The noise.
 * @param level The two-sided level.
 * @return The size (m); infinite where the noise is not known or nothing.
 */
double clockStepBar(const ClockStepNoise& noise, double level);

}  // namespace GnssProcessor
