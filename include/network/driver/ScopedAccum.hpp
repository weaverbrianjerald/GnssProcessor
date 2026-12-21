#pragma once
/**
 * @file ScopedAccum.hpp
 * @brief The run timers' scoped wall-clock accumulator.
 */
#include <chrono>

namespace GnssProcessor {

/// Adds the elapsed wall time (ms) to @p acc on scope exit when @p on is set.  No clock reads when off.
struct ScopedAccum {
    bool on;
    double* acc;
    std::chrono::steady_clock::time_point t0;
    ScopedAccum(bool on_, double* acc_) : on(on_), acc(acc_) {
        if (on) t0 = std::chrono::steady_clock::now();
    }
    ~ScopedAccum() {
        if (on)
            *acc += std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0).count();
    }
};

} // namespace GnssProcessor
