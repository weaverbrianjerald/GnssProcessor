// Unit test of the process's processor time (include/network/driver/ProcessTime.hpp).

#include "network/driver/ProcessTime.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>

using namespace GnssProcessor;

TEST(ProcessTime, WorkCostsProcessorTime) {
    const double before = processCpuMs();
    EXPECT_GT(before, 0.0);
    volatile double x = 1.0;
    const auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(300))
        for (int k = 0; k < 1000; ++k) x = std::sqrt(x + 1.0);
    const double spent = processCpuMs() - before;
    EXPECT_GT(spent, 30.0);      // a busy machine gives a thread less than the wall
    EXPECT_LT(spent, 5000.0);
}
