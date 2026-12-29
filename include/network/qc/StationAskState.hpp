#pragma once
/**
 * @file StationAskState.hpp
 * @brief The plain state of a question to a station that stays in (network/qc/StationAsk.hpp), held apart so that the
 *        entity table and the verdict's counters can carry it without the module.
 */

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
    Proof,   ///< "proof": the question starts the proof beside the network; the station is not barred.
};

namespace net {

/// A station's question: open while its own receiver answers and the station stays in.  With
/// @c network.station_verdict_ask it is not in the snapshot: after a warm resume no question stands, and the count asks
/// again.  With @c network.station_verdict_question the station memory carries it (line SQ, network/state/StationMemory.hpp).
struct StationAskState {
    double open_s{-1.0};      ///< When the question was opened (continuous GPS seconds; -1: none stands).
    double barred_s{-1.0};    ///< Since when it gets no new integer and no datum role (continuous GPS seconds; -1: not barred).
    double again_s{-1.0};     ///< Before this epoch a new question only at a less probable count (continuous GPS seconds).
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
};

}  // namespace net

/// The links the ring fix read, by station and satellite, for the count behind a question.
struct StationAskTally {
    /// One link's rows in the open window.
    struct Link {
        int rows = 0;      ///< Rows.
        int refused = 0;   ///< Of them, refused for their fraction.
        int held = 0;      ///< Of them, held or decided.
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
    long long adopted = 0;            ///< Closed at another place, taken: the station enters cold there.
    long long elsewhere = 0;          ///< Proofs that settled at another place not taken: the station stays in, the proof goes on.
    long long again_limit = 0;        ///< Proofs begun again: not settled within the limit.
    long long again_gap = 0;          ///< Proofs begun again: a network-wide gap.
    long long restored = 0;           ///< Questions' states a warm resume put back.
    double    held_minutes = 0.0;     ///< Minutes from the question to its closing at the held place, summed.
};

}  // namespace GnssProcessor
