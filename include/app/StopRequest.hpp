#pragma once
/**
 * @file StopRequest.hpp
 * @brief The cooperative stop of a streaming run (Ctrl+C, console close): one flag, and the handler that sets it.
 *
 * Used by the poll loops of @c Application::runRealTime and @c Application::runClosedLoopLive.
 */
#include <atomic>

namespace GnssProcessor {

/// True when the run is to end: set by the handler, and by runRealTime when the network's product file declares an a priori
/// that the live path cannot follow.  Read by the poll loops; a run clears it before it installs the handler.
extern std::atomic<bool> g_stop_requested;

/// Install the handler that sets @c g_stop_requested: Ctrl+C, Ctrl+Break, console close, logoff and shutdown, or SIGINT
/// and SIGTERM.
void installStopHandler();

/// Remove the handler that @c installStopHandler installed.
void removeStopHandler();

} // namespace GnssProcessor
