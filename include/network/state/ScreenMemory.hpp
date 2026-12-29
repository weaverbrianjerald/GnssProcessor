#pragma once
/**
 * @file ScreenMemory.hpp
 * @brief What the station coordinate screen and the earthquake response remember, in the saved state, as lines of the station section.
 *
 *  - @c KS,<running robust variance>,<effective stations>,<stations>: the screen's own scale (network.congruence_screen).  A resumed network that
 *    began it anew read every station against a scale of 1 until 200 stations were swept, 40 to 50 minutes at 40 to 50 stations a sweep; the
 *    station verdict and the earthquake response decide on that reading.
 *  - @c KO,<epochs left>,<the event's time>,<n>,<station>...: the window after an earthquake in which every epoch is swept, with the stations of the
 *    event's group (route B, network.station_open_response).  Written only while it is open.  Without it a network stopped in the epoch of an
 *    earthquake did not look for the stations the event's own epoch had missed.
 *
 * The screen's medians by station and the counters serve the report at a run's end and begin anew.
 */

#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;

/// The lines, read, before they are put back.
struct ScreenMemory {
    struct Scale {
        double    variance{0.0};   ///< The running robust variance (NetworkCarryVce::Estimate::robust_floor).
        double    n_eff{0.0};      ///< The effective number of stations behind it.
        long long n_rows{0};       ///< The stations behind it, for the report.
    };
    struct Window {
        long long                left{0};         ///< Epochs left after the writer's last.
        double                   event_s{-1.0};   ///< The epoch the window opened at (continuous GPS seconds).
        std::vector<std::string> group;           ///< The stations of the event's group, by name.
    };
    std::optional<Scale>  scale;
    std::optional<Window> window;
};

/**
 * @brief Writes the lines: the scale with the screen alone, the window while it is open.
 * @param run The run, after an epoch.
 * @param os  The section being written.
 * @return The lines written.
 */
long long screenMemoryWrite(const NetworkRun& run, std::ostream& os);

/// @brief Whether a line is one of them.
/// @param tag The line's first field.
/// @return True for @c KS and @c KO.
bool isScreenMemoryLine(const std::string& tag);

/**
 * @brief Reads one line.
 * @param f The line's fields.
 * @param m Written: what is read so far, untouched by a malformed line.
 * @return False when the line is malformed.
 */
bool screenMemoryRead(const std::vector<std::string>& f, ScreenMemory& m);

/**
 * @brief Puts the scale and the open window back, before the first epoch.
 * @param run Written: the screen's scale, the earthquake response's window and group (a station this run does not have is left out).
 * @param m   What was read.
 * @return The lines put back.
 */
long long screenMemoryRestore(NetworkRun& run, const ScreenMemory& m);

}  // namespace GnssProcessor
