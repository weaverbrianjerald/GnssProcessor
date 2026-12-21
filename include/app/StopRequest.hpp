#pragma once
/**
 * @file StopRequest.hpp
 * @brief The cooperative stop of a streaming run (Ctrl+C, console close): one flag, and the handler that sets it.
 *
 * Used by the poll loops of @c Application::runRealTime and @c Application::runClosedLoopLive.
 */
#include <atomic>

namespace GnssProcessor {

/// Set by the handler, read by the poll loops; a run clears it before it installs the handler.
extern std::atomic<bool> g_stop_requested;

/// Install the handler that sets @c g_stop_requested: Ctrl+C, Ctrl+Break and console close, or SIGINT and SIGTERM.
void installStopHandler();

/// Remove the handler that @c installStopHandler installed.
void removeStopHandler();

} // namespace GnssProcessor
