#pragma once
/**
 * @file StationAskState.hpp
 * @brief The plain state of a question to a station that stays in (network/qc/StationAsk.hpp), held apart so that the
 *        entity table and the verdict's counters can carry it without the module.
 */

#include <array>
#include <deque>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

/// How the count behind a question is formed (@c network.station_verdict_ask).
enum class StationAskForm {
    Off,       ///< "off": rule K takes a station out by its own bar.
    Links,     ///< "links": every link of the station against the other stations' rate.
    BySystem,  ///< "by_system": every link against its own constellation's rate at the other stations.
};

/// What a question does when the return's own proof answers it (@c network.station_verdict_question,
/// network/qc/StationQuestion.hpp).
enum class StationQuestionForm {
    Off,     ///< "off": no such question.
    Proof,     ///< "proof": the question starts the proof beside the network; the station is not barred.
    Closing,   ///< "closing": and bars new integers of the constellations that asked, until the proof closes it (network/qc/StationBar.hpp).
    Quiet,     ///< "quiet": that bar also ends at a window with evidence and without a refused link.
};

/// @return Whether a form of the question bars new integers.
inline bool stationQuestionBars(StationQuestionForm f) {
    return f == StationQuestionForm::Closing || f == StationQuestionForm::Quiet;
}

/// What set a station's bar (network/qc/StationBar.hpp).
enum class StationBarBy : int {
    Question = 0,    ///< A question: ended by its form's ends.
    Return = 1,      ///< A return from a removal or to a new place: to the first ordinary window with evidence.
    Elsewhere = 2,   ///< Its proof settled at another place that is not taken: to the closing alone.
};

namespace net {

/// The last proof of a station out that settled away from its held place and has moved nobody yet: a receiver begun after it has
/// to settle there too (network/qc/StationSecondProof.hpp).  In the station memory (line SF).
struct StationFirstProof {
    double settled_s{-1.0};     ///< When it settled (continuous GPS seconds; -1: none is written down).
    double of_out_s{-1.0};      ///< The out edge it belongs to (@c StationVerdictRecord::out_s), or, at a station that stays in, the question (@c StationAskState::open_s): another one begins anew.
    std::array<double, 3> place_ecef{0.0, 0.0, 0.0};   ///< Where it settled (ECEF, antenna reference point, m).
    std::array<double, 3> sigma_enu{0.0, 0.0, 0.0};    ///< Its stated sigma there (east, north, up; m).
    double code_worst{0.0};     ///< Its worst five minutes of codes (@c StationUserProof::code_worst); measured only.
    int    proofs{0};           ///< Proofs settled away from the held place since that out edge, this one among them.

    /// @param out_s The station's out edge, or its question's opening.
    /// @return Whether a proof of that removal, or of that question, is written down.
    bool standsFor(double out_s) const { return settled_s >= 0.0 && of_out_s == out_s; }
};

/// A station's question: open while its own receiver answers and the station stays in.  With
/// @c network.station_verdict_ask it is not in the snapshot: after a warm resume no question stands, and the count asks
/// again.  With @c network.station_verdict_question the station memory carries it (line SQ, network/state/StationMemory.hpp).
struct StationAskState {
    double open_s{-1.0};      ///< When the question was opened (continuous GPS seconds; -1: none stands).
    double barred_s{-1.0};    ///< Since when it gets no new integer and no datum role (continuous GPS seconds; -1: not barred).
    // The bar by constellation (network.station_verdict_question, network/qc/StationBar.hpp); untouched without it.
    std::string bar_of;       ///< The constellations barred, by letter; empty: every one.
    std::string held_back;    ///< The constellations the bar has held back while the question that stands was open, by letter; "*": every one; empty: not known (no bar, or a state saved without it).
    double easing_s{-1.0};    ///< Since when its bar has ended and its links come back one an epoch, its datum roles still given up (continuous GPS seconds; -1: no).
    StationBarBy bar_by{StationBarBy::Question};   ///< What set the bar.
    double again_s{-1.0};     ///< Before this epoch a new question only at a less probable count (continuous GPS seconds).
    double fresh_s{-1.0};     ///< When a closing at the held place last gave it a fresh start: no datum receiver for an hour, as after a return (continuous GPS seconds; -1: none).
    bool   again{false};      ///< The question that stands was asked within the wait after a closing at the held place, and no fresh start was given in this row of questions.
    bool   unproven{false};   ///< The last question closed at the held place without a proof of it (four hours over, or two receivers that did not find it): what is asked within the wait is a whole question, never a fresh start at once.  Kept while that question stands.
    int    dropped{0};        ///< Receivers of the question that stands dropped for moving by more than they state (network/qc/StationSecondProof.hpp).
    double p_ask{1.0};        ///< The count's probability that opened it, kept after its answer.
    int    asked{0};          ///< Questions opened in the run.
    double ordinary_s{-1.0};  ///< The end of its last window with an ordinary count (continuous GPS seconds; -1: none yet).
    int    shift_run{0};      ///< After "not moved": epochs in a row at which its free links share one shift.
    char   shift_system{0};   ///< Of this constellation.
    bool   opened_first{false};   ///< Its first link was opened since the last answer.
    char   restart_system{0};     ///< PASS A starts its arcs of this constellation anew at its next epoch, then clears it.
    int    moved_run{0};      ///< The receiver's epochs in a row, integers held, that contradict the held coordinate.
    int    clear_run{0};      ///< Its epochs in a row that do not and would have seen a move.
    int    held_run{0};       ///< Its epochs in a row with integers held.
    long long epochs{0};      ///< Its epochs with a solution.
    std::deque<std::pair<double, long long>> misfit;   ///< Its phase rows' sum of (residual / sigma)^2 and their number, by epoch (the answer's window).

    /// @return Whether a question stands.
    bool open() const { return open_s >= 0.0; }
    /// @return Whether the station is barred from new integers and datum roles: from a question to its first quiet window
    ///         (network/qc/StationAsk.hpp).
    bool barred() const { return barred_s >= 0.0; }
    /// @return Whether the station's links come back after a bar, one an epoch.
    bool easing() const { return easing_s >= 0.0; }
    /// @param closing_s A closing at the held place (continuous GPS seconds).
    /// @return Whether the easing that closing left still stands: the bar stood at the closing, and no ordinary window came since.
    bool easesSince(double closing_s) const { return easing() && easing_s >= closing_s - 1e-6; }
    /// Notes that the bar holds constellations back.
    /// @param systems Their letters; empty: every one.
    void holdsBack(const std::string& systems) {
        if (systems.empty()) held_back = "*";
        for (const char c : systems)
            if (held_back != "*" && held_back.find(c) == std::string::npos) held_back += c;
    }
    /// @param system A constellation's letter.
    /// @return Whether the bar, or the easing after it, names the constellation.
    bool names(char system) const { return bar_of.empty() || bar_of.find(system) != std::string::npos; }
    /// @return Whether the constellation gets no new integer at the station.
    bool barredFor(char system) const { return barred() && names(system); }
    /// @return Whether the station gives up the constellation's datum roles: under the bar and while it eases.
    bool rolesBarredFor(char system) const { return (barred() || easing()) && names(system); }
};

}  // namespace net

/// The links the ring fix read, by station and satellite, for the count behind a question.
struct StationAskTally {
    /// One link's rows in the open window.
    struct Link {
        int rows = 0;      ///< Rows.
        int refused = 0;   ///< Of them, refused for their fraction.
        int held = 0;      ///< Of them, held or decided.
        int tested = 0;    ///< Of them, come as far as the fraction test: held, decided, or refused there or after it.
    };
    /// One row of this epoch.
    struct Row {
        int         station = -1;      ///< Roster index.
        std::string sat;               ///< Satellite.
        bool        refused = false;   ///< Refused for its fraction.
        bool        held = false;      ///< Held or decided.
        double      frac = std::numeric_limits<double>::quiet_NaN();   ///< Its float's signed distance from the next integer (cycles; NaN: no usable float).
        double      sigma = 0.0;       ///< Its formal sigma (cycles).
    };
    std::vector<Row> epoch;                              ///< This epoch's rows (written by the ring fix's trace, emptied by the verdict).
    std::map<int, std::map<std::string, Link>> window;   ///< The open window's links.
    long long open = -1;                                 ///< The open window's index in the verdict's windows (-1: none yet).
    int       epochs = 0;                                ///< Epochs with rows in it.
    bool      restart = false;                           ///< A network-wide gap at this epoch: every question ends.
};

/// What the questions did in the run.
struct StationAskCounters {
    long long windows = 0;             ///< Windows closed.
    long long read = 0;                ///< Station-windows read.
    long long under = 0;               ///< Of them, at or under the level.
    long long opened = 0;              ///< Questions opened.
    long long repeated = 0;            ///< Station-windows under the level while a question stood or within the wait after one.
    long long asked_again = 0;         ///< Questions opened within the wait, at a less probable count.
    long long given_up = 0;            ///< Integers given up at a question: decided since the station's last ordinary window.
    long long bars_quiet = 0;          ///< Bars ended by an ordinary window.
    long long bars_other = 0;          ///< Bars ended otherwise after "not moved": two hours on, an out edge, an opening, a gap.
    long long not_inherited = 0;       ///< Links that left the tree while a question stood and kept no integer.
    long long first_links = 0;         ///< Wrong first links opened after "not moved".
    long long k_not_acting = 0;        ///< Namings by rule K's own bar, which took nobody out.
    long long not_asked_shield = 0;    ///< Station-windows under the level at a station whose earthquake opening stands.
    long long receivers_failed = 0;    ///< Receivers that did not start.
    long long receiver_epochs = 0;     ///< Their epochs with a solution.
    long long moved = 0;               ///< Answers "moved": out.
    long long not_moved = 0;           ///< Answers "not moved": the question closed, the station in.
    long long no_answer = 0;           ///< No answer within the limit: out.
    long long overtaken = 0;           ///< Ended by another rule's or an operator's out edge.
    long long ended_opening = 0;       ///< Ended by an earthquake opening of the station.
    long long ended_gap = 0;           ///< Ended by a network-wide gap.
    double    smallest_p = 1.0;        ///< The smallest probability read.
    std::string smallest_at;           ///< Its station and window.
};

/// What the proofs of the questions did in the run (@c network.station_verdict_question).
struct StationQuestionCounters {
    long long shared = 0;             ///< Station-links left out of the count: most other stations refuse the satellite too.
    long long proofs = 0;             ///< Proofs begun beside the network, those begun again too.
    long long receivers_failed = 0;   ///< Receivers that did not start.
    long long epochs = 0;             ///< Their epochs with a solution.
    long long held = 0;               ///< Closed at the held place.
    long long settled_out = 0;        ///< Closed at another place: the station goes out, and a second receiver has to agree.
    long long elsewhere = 0;          ///< Proofs that settled at another place not taken: the station stays in, the proof goes on.
    long long near_asked = 0;         ///< Proofs that stood 2 to 4 cm off for half an hour: written down, a second receiver begun, the station still in.
    long long near_adopted = 0;       ///< Second ones that stood at the same place: adopted there.
    long long near_differed = 0;      ///< Second ones that stood there for half an hour at a third place: closed at the held one.
    long long near_mean_held = 0;     ///< Second ones that agreed, the mean of the two within 2 cm: closed at the held one.
    long long limit_closed = 0;       ///< Questions closed at the held place at the limit of a question.
    long long extended = 0;           ///< Proofs that went on past the limit, their receiver holding its integers.
    long long again_limit = 0;        ///< Proofs begun again: not settled within the limit.
    long long again_moved = 0;        ///< Proofs begun again: the receiver moved by more than it states.
    long long again_gap = 0;          ///< Proofs begun again: a network-wide gap.
    long long restored = 0;           ///< Questions' states a warm resume put back.
    long long datum_out = 0;          ///< Asked stations that were a constellation's datum receiver: out, role and data together.
    long long far_out = 0;            ///< Asked stations whose own receiver stood far from the held place, its integers held: out.
    long long no_witness_out = 0;     ///< Asked stations whose second receiver moved by more than it states too: out.
    // The second proof (network/qc/StationSecondProof.hpp).
    long long second_asked = 0;       ///< Proofs settled away from the held place and written down: a new receiver begun.
    long long second_agreed = 0;      ///< New receivers that settled where the one before had: adopted.
    long long second_agreed_early = 0;   ///< Of them, before their own stated sigma had come under the settle test's bar.
    long long second_differed = 0;    ///< New receivers that settled at a third place: written down, one more begun.
    long long second_held = 0;        ///< New receivers that settled at the held place: returned there.
    double    second_minutes = 0.0;   ///< Minutes from the last proof written down to the one that agreed, summed.
    // The bar (network/qc/StationBar.hpp).
    long long bars = 0;               ///< Bars begun: at a question, again while it stands, at a return.
    long long near_links = 0;         ///< Integers decided since a first proof and given back at a closing without a proof.
    long long bars_spared = 0;        ///< Bars a question did not set or widen, a first proof 2 to 4 cm off standing.
    long long bars_widened = 0;       ///< Bars of some constellations made the whole station's: another one asked, or the proof settled elsewhere.
    long long bars_return = 0;        ///< Of the bars, at a return.
    long long bar_given_up = 0;       ///< Integers given back at a bar's begin or widening after the question.
    long long ended_closing = 0;      ///< Bars ended by the closing.
    long long ended_quiet = 0;        ///< Bars ended by a window with evidence and without a refused link.
    long long ended_ordinary = 0;     ///< Bars of a return ended by an ordinary window with evidence.
    long long ended_limit = 0;        ///< Bars of a return ended by their limit.
    long long ended_other = 0;        ///< Bars dropped: an out edge, an opening.
    long long eased = 0;              ///< Easings ended by an ordinary window with evidence.
    double    bar_minutes = 0.0;      ///< Minutes barred, of the bars ended.
    long long closing_links = 0;      ///< Integers let go at a closing at the held place for having been decided while the question stood.
    long long young_links = 0;        ///< Integers let go at a question for having been decided in the hour before it.
    long long fresh_links = 0;        ///< Integers given back at fresh starts.
    long long fresh = 0;              ///< Fresh starts: the station had been asked again within the wait after a closing at the held place.
    long long fresh_at_once = 0;      ///< Of them, given at the asking, without a second question.
    double    held_minutes = 0.0;     ///< Minutes from the question to its closing at the held place, summed.
};

}  // namespace GnssProcessor
