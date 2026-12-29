#pragma once
/**
 * @file StationAsk.hpp
 * @brief A question to a station that stays in (@c network.station_verdict_ask): the count of refused links asks, the
 *        station's own position answers.
 *
 * Rule K of the station verdict (network/qc/StationVerdict.hpp) reads how many of a station's ring-fix links are refused
 * for their fraction.  The count sees that something is wrong at a station and not what: disturbed air over a good
 * station, one wrong first link and a moved antenna read alike.  With this key on, rule K takes nobody out.  It asks.
 *
 * **The count** (@ref stationAskProbability).  In the verdict's windows of ten minutes, a link counts when it has rows in
 * at least half of the window's epochs, and as refused when at least half of its rows are.  The probability of so many
 * refused links or more is read against the other stations of the same window: a beta-binomial whose mean and
 * correlation are theirs (method of moments), so that no size is fixed.  "links" takes all links together;
 * "by_system" weighs each refused link by how seldom its constellation has one at the other stations, which a
 * constellation refused more often everywhere needs (BeiDou).  At @ref StationAskRule::kAskLevel or less the question
 * opens.  A station is read from its seventh window with rows in a row, as rule K reads it.
 *
 * **At the question** the station gives up the integers it decided since its last window with an ordinary count
 * (@ref StationAskRule::kOrdinary): the same trouble was at work on them.  Older ones stay.
 *
 * **The bar.**  From the question on, to the first window without a refused link while the question stands and to the
 * first with an ordinary count after "not moved", the station gets no new integer (the ring
 * fix refuses with cause "asked", after its fraction test, so the count is not changed by it), and it is neither a
 * component's datum receiver nor a satellite's host while another station can be.  The bar does not end with the answer:
 * a station that has not moved may still have floats that would be fixed wrong, and a sound one is mostly quiet again in
 * the next windows, long before its receiver can answer.  It ends @ref StationAskRule::kAgainS after "not moved" at the
 * latest.  This is part of the form: it contains a fault the position cannot answer (a clock step on the codes).
 *
 * **The answer.**  A receiver of the network's products processes the station's observations beside the network, with a
 * new position at every epoch: a receiver held still averages over hours and states far less than its error, which is
 * nearly constant.  At each epoch T = (east / sigma)^2 + (north / sigma)^2 against the held coordinate, over the
 * receiver's own variance factor of the last @ref StationAskRule::kAnswerEpochs epochs, never under 1; chi-square with 2
 * degrees of freedom.
 * - *moved*: T beyond @ref StationAskRule::kAnswerLevel with integers held, at each of the last
 *   @ref StationAskRule::kAnswerEpochs epochs.  Without integers the receiver says nothing: a float takes its error into
 *   the ambiguities and states too little (8 of 272 good receivers of the record would have "moved", all floating).  The
 *   station goes out by the verdict's out edge, and the return proves it as any station out;
 * - *not moved*: integers held at each of the last @ref StationAskRule::kHeldEpochs epochs, and at each of the last
 *   @ref StationAskRule::kAnswerEpochs T within the level and the stated sigma small enough to have seen a move of
 *   @ref StationAskRule::kSeenM at that level.  The question closes; for @ref StationAskRule::kAgainS a new one opens only
 *   when the count is less probable than the one that asked and no common shift explains it (below);
 * - *no answer* @ref StationAskRule::kLimitS after the question: the station goes out.
 *
 * **One actor at a time.**  A question stands only at a station that is in.  Any out edge (rule F, the pull, rule V, a
 * plant, the operator) ends it: from there the return, the second try and the daily try act, on a station that is out.
 * An earthquake opening ends it too, and none is opened while one stands: the station's position is then the network's to
 * learn.  A network-wide gap ends it.
 *
 * **A wrong first link.**  The first link of a constellation sets the station's level for it: a wrong one refuses the
 * others by one common shift, and the position answers "not moved".  For @ref StationAskRule::kAgainS after that answer
 * the shift is tested at every epoch (@ref stationAskCommonShift), not while the earthquake response has the station open; standing for @ref StationAskRule::kAnswerEpochs in a row
 * it starts the station's arcs of that constellation anew, once, as a detected slip does.
 *
 * Off (the default): rule K takes a station out by its own bar, to the byte.
 */

#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "network/qc/StationAskState.hpp"

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct NetworkRunEndView;
struct StationUserEpoch;   // network/qc/StationReturn.hpp
struct GnssTime;           // math/TimeUtils.hpp
namespace net { struct StationVerdictRecord; }   // network/state/Entities.hpp

/// The question's numbers.
struct StationAskRule {
    static constexpr double kAskLevel = 1e-3;       ///< The count's probability at or under which it asks.
    static constexpr double kAnswerLevel = 1e-3;    ///< The answer's level at one epoch.
    static constexpr int    kAnswerEpochs = 20;     ///< Epochs in a row an answer needs (10 minutes at 30 s).
    static constexpr int    kHeldEpochs = 20;       ///< Epochs in a row with integers held that "not moved" needs (10 minutes at 30 s).
    static constexpr double kLimitS = 10800.0;      ///< No answer this long after the question: out (s).
    static constexpr double kAgainS = 7200.0;       ///< After "not moved" a new question for this long only at a less probable count (s).
    static constexpr double kSeenM = 0.05;          ///< "Not moved" is said only by a receiver that would have seen a move of this size (m).
    static constexpr int    kMinOthers = 10;        ///< Other stations with links a rate needs.
    static constexpr double kOrdinary = 0.05;       ///< A window is ordinary when its count's probability is above this.
    static constexpr double kShiftLevel = 1e-3;     ///< The common shift's two chi-square tests.
    static constexpr int    kShiftLinks = 3;        ///< Free links a common shift needs.
    static constexpr int    kShiftRefused = 2;      ///< Of them, refused for their fraction at the same epoch.
    static constexpr int    kShiftOthersHeld = 2;   ///< Links held in the other constellations that it needs.
    static constexpr int    kSharedLinks = 3;       ///< Links at other stations that a satellite needs to be judged shared (@ref stationAskCount).
};

/// A rate of refused links over stations: a beta-binomial's mean and correlation.
struct StationAskRate {
    double mean = 0.0;   ///< Refused links of all links.
    double rho = 0.0;    ///< Correlation of two links of one station (0: a binomial).
    int    stations = 0; ///< Stations it was formed from.
};

/// A station's links in a window, by constellation letter: (links, refused).
using StationAskLinks = std::map<char, std::pair<int, int>>;

/**
 * @brief The configured form by name.
 * @param name "off", "links" or "by_system".
 * @return The form, or nothing for another name.
 */
std::optional<StationAskForm> stationAskFormOf(const std::string& name);

/**
 * @brief The links of the open window by station and constellation: a link counts with rows in at least half of the
 *        window's epochs, and as refused with at least half of its rows refused for their fraction.
 * @param tally            The window.
 * @param leave_shared_out A satellite that more than half of at least @ref StationAskRule::kSharedLinks links at OTHER
 *                         stations refuse does not count at the station: its trouble is the satellite's.  A link has a
 *                         say when it is held or refused for its fraction in at least half of the window's epochs, and
 *                         refuses when it is refused in at least half.
 * @param left_out         Added to: the station-links left out so (may be null).
 * @return Each station's (links, refused) by constellation; a station without a counted link has no entry.
 */
std::map<int, StationAskLinks> stationAskCount(const StationAskTally& tally, bool leave_shared_out,
                                               long long* left_out = nullptr);

/**
 * @brief The rate of refused links over stations by the method of moments (unequal numbers of links).
 * @param links Each station's (links, refused); stations without a link are passed over.
 * @return The rate; the mean is kept half a link away from 0 and 1.
 */
StationAskRate stationAskRate(const std::vector<std::pair<int, int>>& links);

/**
 * @brief The beta-binomial probabilities of 0 to @p n refused links.
 * @param n    The links.
 * @param rate Their rate.
 * @return n + 1 probabilities.
 */
std::vector<double> stationAskPmf(int n, const StationAskRate& rate);

/**
 * @brief The probability that a station has as many refused links as @p own, or more, at the other stations' rate.
 * @param form   Links or BySystem (Off: 1).
 * @param own    The station's links by constellation.
 * @param others The other stations' links.
 * @return The probability; 1 without a refused link, or without @ref StationAskRule::kMinOthers other stations.
 */
double stationAskProbability(StationAskForm form, const StationAskLinks& own, const std::vector<StationAskLinks>& others);

/**
 * @brief The constellations that ask: those whose own count, read alone by @ref stationAskProbability, is not ordinary
 *        (@ref StationAskRule::kOrdinary or under); where none is, the least probable one.
 * @param own    The station's links by constellation.
 * @param others The other stations' links.
 * @return Their letters in order; empty without a counted link.
 */
std::string stationAskSystems(const StationAskLinks& own, const std::vector<StationAskLinks>& others);

/// What a receiver's epoch did to a question.
enum class StationAskAnswer { None, Moved, NotMoved };

/**
 * @brief Step a question by one epoch of its receiver.
 * @param q The question (written: the runs, the window of the variance factor).
 * @param e The epoch: its offset from the held coordinate, stated sigma, held integers and phase misfit.
 * @param p Written: the epoch's probability that the station is at its held coordinate.
 * @return The answer at this epoch.
 */
StationAskAnswer stationAskStep(net::StationAskState& q, const StationUserEpoch& e, double& p);

/// One shift shared by a station's free links of a constellation.
struct StationAskShift {
    char   system{0};     ///< The constellation (0: none found).
    double shift{0.0};    ///< The shift (cycles).
    double misfit{0.0};   ///< The links' chi-square about it.
    int    links{0};      ///< The free links it was read from.
};

/**
 * @brief Whether a station's free links of one constellation share a shift, the sign of a wrong first link: they agree
 *        with one shift (chi-square, links - 1 degrees of freedom, not refused at @ref StationAskRule::kShiftLevel), at
 *        least @ref StationAskRule::kShiftRefused of them are refused for their fraction, the
 *        shift is not zero (1 degree, significant at the same level), and in the other constellations no link is refused
 *        for its fraction and at least @ref StationAskRule::kShiftOthersHeld are held.  The last point is needed: a moved
 *        station's few links can share a shift as well.
 * @param rows The station's rows of one epoch.
 * @return The shift; system 0 when there is none.
 */
StationAskShift stationAskCommonShift(const std::vector<StationAskTally::Row>& rows);

/**
 * @brief Tallies one ring-fix row of this epoch for the count.
 * @param tally   The count's links (written: its epoch).
 * @param station The station's roster index.
 * @param sat     The satellite.
 * @param refused The row is refused for its fraction.
 * @param held    The row is held or decided.
 * @param frac    The float's signed distance from the next integer (cycles; NaN: no usable float).
 * @param sigma   Its formal sigma (cycles).
 */
void stationAskTallyLink(StationAskTally& tally, int station, const std::string& sat, bool refused, bool held = false,
                         double frac = std::numeric_limits<double>::quiet_NaN(), double sigma = 0.0);

/**
 * @brief The count at one epoch: an epoch of a later window closes the open one, each station read against the others,
 *        and a question opens where the probability is at the level; then this epoch's rows go into the open window.
 *        Runs inside the verdict's step, after its window rules.  Inert with the key off.
 * @param run      The run (written: the station table's questions, the counters, the traces).
 * @param ep       The epoch (its time).
 * @param shielded By roster index: the station's earthquake opening stands.
 */
void stationAskWindow(NetworkRun& run, const NetworkEpoch& ep, const std::vector<bool>& shielded);

/**
 * @brief Ends a question: its receiver dropped, the station's runs emptied; what later questions read stays (how often it
 *        was asked, the last probability, its last ordinary window, after "not_moved" the bar and after "held" the bar's
 *        easing).
 * @param run     The run (written: the receivers of the questions, the traces).
 * @param time    The epoch.
 * @param topo    @c network.trace_topology.
 * @param station The roster index.
 * @param rec     The station's verdict record (written: its question).
 * @param cause   Why, for the event @c sta_ask_ended.
 */
void stationAskEnd(NetworkRun& run, const GnssTime& time, bool topo, int station, net::StationVerdictRecord& rec,
                   const char* cause);

/**
 * @brief The questions that stand, at one epoch: each station's receiver steps with the station's observations on this
 *        epoch's products, and its answer keeps the station in or takes it out.  Runs after the verdict's step.  Gated on
 *        @c ctx.knobs.station_ask, and inert with @c ctx.knobs.station_question, whose proof answers (network/qc/StationQuestion.hpp).
 * @param run The run (written: the station table, the receivers, the counters, the traces).
 * @param ep  The epoch, read: se, prep.sol.
 */
void networkStationAsk(NetworkRun& run, const NetworkEpoch& ep);

/**
 * @brief Run-end readout of the questions.
 * @param v The run-end view.
 * @return 0.
 */
int networkStationAskRunEnd(const NetworkRunEndView& v);

}  // namespace GnssProcessor
