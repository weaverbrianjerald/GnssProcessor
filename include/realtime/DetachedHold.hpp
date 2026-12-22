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

/// Run state of the detached hold: written only when it is armed, but for @c memory, which the bar on fixing empties in
/// any case.
struct DetachedHoldState {
    HeldMemory memory;                       ///< The detached hold's integers (the only record of a fix).
    Eigen::VectorXd fix_x;                   ///< The epoch's output: the float conditioned on the memory.
    Eigen::MatrixXd fix_P;                   ///< Its covariance.
    bool fix_valid{ false };                 ///< True once an output was formed.
    /// Rows of the test trace, from the last epoch that reached the integer step and was not barred; at an epoch under
    /// the bar, or one that ends before that step, they are an earlier epoch's.
    std::vector<HeldTestTraceRow> test_rows;
    DetachedHoldCounters counters;           ///< Run counters of the detached hold.
    std::map<char, int> above_run;           ///< Consecutive epochs above the level, per constellation.
    std::vector<HeldReleaseOpen> releases_open;   ///< Releases whose return is not yet classified.
};

} // namespace GnssProcessor
