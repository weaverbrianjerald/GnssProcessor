#pragma once
/**
 * @file OutputAge.hpp
 * @brief The age of every position the user puts out in a live rehearsal (@c logs/output_age.csv).
 *
 * Two kinds of rows: a carried row (a second put out at once, carried from the last anchor there is) and an update
 * row (the filter's update of a network epoch, put out when the epoch is decided).  The age is the shared clock at
 * output, in data time, less the row's epoch: for a carried row the engine's own compute time (the bar: under 0.5 s at
 * speed 1), for an update row also the producer's lateness, the poll and the wait.  Written only when the clock is
 * armed (@c network.pace.*); measure-only, nothing reads it back.
 */
#include "realtime/PaceClock.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace GnssProcessor {

    /// The kind of an output row.
    enum class OutputKind {
        Update,    ///< The filter's update of a network epoch.
        Carried,   ///< A second carried from the last anchor.
    };

    /// @return "update" or "carried".
    const char* outputKindName(OutputKind kind);

    /// The age trace of one run.
    struct OutputAgeTrace {
        PaceClock clock;                        ///< The shared clock (not armed: nothing is written).
        std::ofstream out;                      ///< @c logs/output_age.csv (open when armed).
        std::vector<double> update_ages_s;      ///< The update rows' ages (data seconds).
        std::vector<double> carried_ages_s;     ///< The carried rows' ages (data seconds).
    };

    /**
     * @brief Open the trace when the clock is armed and write its header.
     * @param trace The trace (written).
     * @param clock The shared clock.
     * @param path  The file (@c logs/output_age.csv).
     * @return True when the trace is open.
     */
    bool outputAgeOpen(OutputAgeTrace& trace, const PaceClock& clock, const std::filesystem::path& path);

    /**
     * @brief One row: a position put out now.
     * @param trace    The trace (written; nothing happens when the clock is not armed).
     * @param kind     The kind of the row.
     * @param epoch_s  The row's epoch (continuous GPS seconds).
     * @param anchor_s The anchor epoch a carried row is carried from (an update row: its own epoch).
     * @param wall_s   The wall time of the output (seconds since 1970 UTC).
     */
    void outputAgeNote(OutputAgeTrace& trace, OutputKind kind, double epoch_s, double anchor_s, double wall_s);

    /**
     * @brief The run-end line: by kind, the rows, the median and largest age, in data seconds and in wall seconds,
     *        and the carried rows over the bar of 0.5 wall seconds.
     * @param trace The trace.
     * @return The line (empty when the clock is not armed).
     */
    std::string outputAgeRunEndLine(const OutputAgeTrace& trace);

}  // namespace GnssProcessor
