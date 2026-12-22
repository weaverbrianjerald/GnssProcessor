/**
 * @file StopRequest.cpp
 * @brief The cooperative stop of a streaming run (see app/StopRequest.hpp).
 */

#include "app/StopRequest.hpp"

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX            // keep windows.h from clobbering std::min/std::max (Eigen)
#  endif
#  include <windows.h>
#else
#  include <csignal>
#endif

namespace GnssProcessor {

// Cooperative stop flag for the real-time poll loop.  A live TCP/NTRIP stream
// never reaches EOF, so an interrupt is the only way to end the session; this
// flag lets Ctrl+C unwind the loop normally (flush the final epoch, close trace
// files, shut down logging) instead of killing the process.  It is set from an
// async handler, so it must remain a plain atomic and nothing more.
std::atomic<bool> g_stop_requested{ false };

namespace {

#ifdef _WIN32
// Console control handler (runs on its own OS-spawned thread).  Catches Ctrl+C,
// Ctrl+Break, and console-window close, logoff and shutdown.  std::signal does
// not see the close case, a common way to stop a console app, which would lose
// the trace tail.  Returning TRUE marks the event handled so the default
// terminator does not fire; a second Ctrl+C/Break (flag already set) returns
// FALSE so the default handler kills the process, the usual escalation.
BOOL WINAPI realtimeConsoleHandler(DWORD ctrl_type) {
    switch (ctrl_type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
        return g_stop_requested.exchange(true) ? FALSE : TRUE;
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        g_stop_requested.store(true, std::memory_order_relaxed);
        return TRUE;
    default:
        return FALSE;
    }
}
#else
// POSIX: the handler performs one action, the atomic store, which is async-signal-safe.
void realtimeSignalHandler(int /*sig*/) {
    g_stop_requested.store(true, std::memory_order_relaxed);
}
#endif

} // namespace

// Install/remove the cooperative-stop handler around the poll loop.
void installStopHandler() {
#ifdef _WIN32
    SetConsoleCtrlHandler(realtimeConsoleHandler, TRUE);
#else
    std::signal(SIGINT,  realtimeSignalHandler);
    std::signal(SIGTERM, realtimeSignalHandler);
#endif
}
void removeStopHandler() {
#ifdef _WIN32
    SetConsoleCtrlHandler(realtimeConsoleHandler, FALSE);
#else
    std::signal(SIGINT,  SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);
#endif
}

} // namespace GnssProcessor
