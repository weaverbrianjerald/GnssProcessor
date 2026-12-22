/**
 * @file DetachedHold.hpp
 * @brief Run state of the user's detached hold (estimation.ambiguity_resolution.detached_hold) and of the bar on fixing
 *        that empties it (RealTimeEngineDetachedHold.cpp).
 *
 * The memory of the held integers, the rows it puts on the float, its test and its counters are filter/HeldMemory.hpp.
 */
#pragma once

#include "filter/HeldMemory.hpp"
#include <Eigen/Dense>
#include <map>
#include <vector>

namespace GnssProcessor {

/// Run state of the bar on fixing.
struct FixingBarState {
    bool barred{ false };                  ///< A refused product contract bars fixing (setFixingBarred).
    bool released{ false };                ///< The holds were released under the current bar.
    long long epochs{ 0 };                 ///< Epochs that reached the integer step under the bar.
    long long released_satellites{ 0 };    ///< Satellites whose holds the bar released.
};

/// A released set awaiting its satellites' return (after_same / after_other).
struct HeldReleaseOpen {
    char constellation{ 'G' };   ///< Constellation released.
    double t_s{ 0.0 };           ///< Continuous GPS seconds of the release.
    HeldMemory released;         ///< The groups released.
    double t_first_member{ -1.0 };   ///< First epoch with a member of that constellation again (-1: none yet).
};

/// Run state of the detached hold; touched only when it is armed.
struct DetachedHoldState {
    HeldMemory memory;                       ///< The detached hold's integers (the only record of a fix).
    Eigen::VectorXd fix_x;                   ///< The epoch's output: the float conditioned on the memory.
    Eigen::MatrixXd fix_P;                   ///< Its covariance.
    bool fix_valid{ false };                 ///< True once an output was formed.
    std::vector<HeldTestTraceRow> test_rows; ///< This epoch's rows of the test trace.
    DetachedHoldCounters counters;           ///< Run counters of the detached hold.
    std::map<char, int> above_run;           ///< Consecutive epochs above the level, per constellation.
    std::vector<HeldReleaseOpen> releases_open;   ///< Releases whose return is not yet classified.
};

} // namespace GnssProcessor
