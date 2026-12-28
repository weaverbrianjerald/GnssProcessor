/**
 * @file ProcessTime.cpp
 * @brief The processor time of this process (network/driver/ProcessTime.hpp).
 */

#include "network/driver/ProcessTime.hpp"

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX            // keep windows.h from clobbering std::min/std::max
#  endif
#  include <windows.h>
#else
#  include <ctime>
#endif

namespace GnssProcessor {

double processCpuMs() {
#ifdef _WIN32
    FILETIME created{}, ended{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user)) return 0.0;
    const auto ms = [](const FILETIME& f) {   // units of 100 ns
        return (static_cast<double>(f.dwHighDateTime) * 4294967296.0 + static_cast<double>(f.dwLowDateTime)) * 1.0e-4;
    };
    return ms(kernel) + ms(user);
#else
    timespec t{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t) != 0) return 0.0;
    return static_cast<double>(t.tv_sec) * 1.0e3 + static_cast<double>(t.tv_nsec) * 1.0e-6;
#endif
}

}  // namespace GnssProcessor
