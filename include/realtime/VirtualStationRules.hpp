#pragma once
/**
 * @file VirtualStationRules.hpp
 * @brief Which satellites a virtual station writes, and what it does when the corrections step.
 *
 * A virtual station turns the network's corrections into the observations of a base station at a chosen place, for an
 * RTK rover that cannot read the corrections.  Such a rover keeps its integers from epoch to epoch and knows nothing of
 * the network's own marks.  So the station has to answer them first:
 *
 *  - A satellite is written only while the network holds both phases of its pair as integers, after a wait
 *    (@ref VirtualStationRule::wait_s): most of a satellite's steps fall in the first minutes after its integer mark.
 *  - A step of the phase correction by whole cycles is taken into a kept whole number per satellite and band: the
 *    written phase does not move.
 *  - Any other step sets the loss-of-lock mark of that satellite once, so the rover restarts it alone.
 *  - A new solution of the network, or a pause, sets the mark of every satellite once.
 *
 * What is read is the whole correction the written phase takes from the network, per band and in cycles: the phase
 * bias less the clock, less the band's part of the slant ionosphere.  A relabelling of the network's integers moves its
 * three parts together and leaves whole cycles in the sum.  The correction also drifts, because the ionosphere does: by
 * more than a tenth of a cycle an epoch at a low satellite in a disturbed hour.  So a step is what is left after the
 * satellite's own drift of the epoch before.  The part that all satellites of a constellation share (a change of the
 * clock datum, of the ionosphere's level) is taken out as the median of what is left: a rover differences between
 * satellites and does not see it.  Steps and drifts are read between epochs with both integer marks only: before that
 * the stream moves a phase freely.  A satellite whose drift is not known yet is not written.
 *
 * Two things keep whole steps from being read where nobody made one.  The whole number of a step is read against the
 * satellite's usual step, the median of its last five as they came, with nothing taken off: a whole number taken off
 * by mistake would otherwise become part of the drift and be taken off again at every epoch.  And the drifts of a
 * constellation are kept against their median: over a day they all change the same way, and what they share would grow
 * until a new satellite is a whole cycle away from the others.
 *
 * Plain values, no filter, no files.  The epoch loop that fills the inputs is app/ApplicationVirtualStation.cpp.
 */

#include <array>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The numbers of the publication rule.
struct VirtualStationRule {
    double wait_s{ 780.0 };        ///< Time both phases must have been marked as integers without a break (s).
    double max_leverage{ 0.2 };    ///< Largest leverage of the ionosphere surface at the place.
    double max_gap_s{ 60.0 };      ///< A pause of the network longer than this marks every satellite once (s).
    double step_cyc{ 0.1 };        ///< A step whose distance to a whole number of cycles is above this is no whole step.
                                   ///< Read against the satellite's own drift.
};

/// One satellite of an epoch, as the network gives it at the place.
struct VirtualSatInput {
    std::string sat;                          ///< Satellite identifier; the first letter is its constellation.
    bool integer{ false };                    ///< Both phases of the pair are marked as integers on the wire.
    bool has_ionosphere{ false };             ///< The network gives the slant ionosphere at the place.
    double leverage{ 0.0 };                   ///< Leverage of the ionosphere surface at the place.
    std::array<double, 2> correction_cyc{};   ///< The network's part of the phase, per band of the pair (cycles).
};

/// What is written of one satellite.
struct VirtualSatOutput {
    std::array<long long, 2> whole{};   ///< Whole cycles to take off the phase, per band.
    bool lost_lock{ false };            ///< The loss-of-lock mark of this epoch.
};

/// Why a satellite is not written.
enum class VirtualSatRefusal {
    NotInteger,     ///< A phase of the pair is not marked as an integer.
    NoIonosphere,   ///< The network gives no slant ionosphere at the place.
    Outside,        ///< The place lies too far out for this satellite (@ref VirtualStationRule::max_leverage).
    Waiting         ///< The integer mark is younger than @ref VirtualStationRule::wait_s, or the drift is not known.
};

/// The run's counts, for the run-end line.
struct VirtualStationCounters {
    long long epochs{ 0 };             ///< Epochs with at least one satellite written.
    long long written{ 0 };            ///< Satellite-epochs written.
    std::map<VirtualSatRefusal, long long> refused;   ///< Satellite-epochs not written, by reason.
    long long whole_steps{ 0 };        ///< Steps by whole cycles taken into the kept numbers.
    long long marked_steps{ 0 };       ///< Loss-of-lock marks set by a step that was not whole.
    long long restarts{ 0 };           ///< Times every satellite was marked (a new solution, a pause).
};

/**
 * @brief The publication rule over the epochs of a run.
 *
 * Epochs are given in order.  An epoch the network did not give is not given here either: the next one then shows the
 * pause.
 */
class VirtualStationPublisher {
public:
    /**
     * @brief A publisher at the start of a run.
     * @param rule The rule's numbers.
     */
    explicit VirtualStationPublisher(const VirtualStationRule& rule) : rule_(rule) {}

    /**
     * @brief One epoch: the satellites to write.
     * @param now_s      The epoch (continuous GPS seconds).
     * @param generation The network's solution identifier; a change marks every satellite once.
     * @param sats       The satellites of the epoch.
     * @return The satellites to write, with their kept whole numbers and marks.
     */
    std::map<std::string, VirtualSatOutput> step(double now_s, long long generation,
                                                 const std::vector<VirtualSatInput>& sats);

    /**
     * @brief The run's counts.
     * @return The counters.
     */
    const VirtualStationCounters& counters() const { return counters_; }

private:
    /// What all satellites of a constellation share of an epoch's steps, per band.
    using SharedSteps = std::map<char, std::array<double, 2>>;
    /// What is kept of a satellite between the epochs.
    struct Kept {
        double integer_since_s{ -1.0 };           ///< Start of the unbroken time with both integer marks (-1: none).
        double integer_last_s{ -1.0 };            ///< Last epoch with both integer marks.
        double last_s{ -1.0 };                    ///< Last epoch with a correction and both integer marks (-1: none).
        std::array<double, 2> correction_cyc{};   ///< The correction then (cycles).
        /// The correction's drift, less what all share (cycles per second); empty before two epochs in a row.
        std::optional<std::array<double, 2>> drift;
        /// The last steps, less what all share (cycles per second), whole cycles left in; the newest last.
        std::vector<std::array<double, 2>> raw_steps;
        /// After a mark: the drift the marked step would mean, if it was no step but a new drift.
        std::optional<std::array<double, 2>> other_drift;
        std::array<long long, 2> whole{};         ///< The kept whole numbers.
        bool written{ false };                    ///< Written at that epoch.
    };

    /// The shared part of the epoch's steps: the median over the satellites whose drift is known, or over all of them
    /// where fewer than three have one.
    SharedSteps sharedSteps_(double now_s, const std::vector<VirtualSatInput>& sats) const;
    /// The usual step of a satellite (cycles per second): the median of the last ones.  Of one or two the smaller, and
    /// nothing where it is half a cycle or more over @p dt_s: it could be a whole step.
    static std::optional<std::array<double, 2>> usualStep_(const std::vector<std::array<double, 2>>& raw, double dt_s);
    /// Reads one satellite's step: whole cycles beside its usual step go to the kept numbers, the rest renews the drift.
    /// @return True where the rest is a step of its own (the mark).
    bool readStep_(Kept& k, const VirtualSatInput& in, const std::array<double, 2>& shared, double dt_s);
    /// Takes the median of the epoch's drifts out of the drifts of each constellation.
    void centerDrifts_(const std::vector<VirtualSatInput>& sats);

    VirtualStationRule rule_;
    VirtualStationCounters counters_;
    std::map<std::string, Kept> kept_;
    double last_epoch_s_{ -1.0 };
    long long generation_{ 0 };
};

/**
 * @brief Holds the level of the slant ionosphere still, per constellation.
 *
 * The network's ionosphere has no level of its own: each constellation's values are given against one satellite, and a
 * change of that satellite moves them all.  A rover differences the shift away, but a slip test on the base's own phases
 * sees every satellite jump.  The shift returned here takes the shared step out again.
 */
class VirtualIonosphereLevel {
public:
    /**
     * @brief The epoch's shift of a constellation.
     * @param system  The constellation letter.
     * @param value_m Satellite -> slant ionosphere as given (m).
     * @return What to add to every value of the constellation (m): the running sum that keeps the median step of the
     *         satellites of both epochs at zero.  Fewer than three such satellites leave the shift as it was.
     */
    double shift(char system, const std::map<std::string, double>& value_m);

private:
    /// What is kept of a constellation: the last epoch's values and the shift so far.
    struct Kept {
        std::map<std::string, double> value_m;
        double shift_m{ 0.0 };
    };
    std::map<char, Kept> kept_;
};

/**
 * @brief The median of the steps the satellites of a constellation make in one band: what they share.
 * @param steps The steps (cycles); fewer than three share nothing that could be told from a step of their own.
 * @return The median, or 0 with fewer than three.
 */
double virtualStationSharedStep(std::vector<double> steps);

}  // namespace GnssProcessor
