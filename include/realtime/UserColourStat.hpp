/**
 * @file UserColourStat.hpp
 * @brief The run statistics of the user's phase-colour column, one record a satellite
 *        (RealTimeEngine::accumulateUserColourState_ and logUserColourStateSummary_, RealTimeEngineEstimate.cpp).
 */
#pragma once


namespace GnssProcessor {

/// The phase-colour column of one satellite over the run.
struct UserColourStat {
    long long n{ 0 };                                   ///< Epochs carried.
    double sum{ 0.0 }, sumsq{ 0.0 }, last{ 0.0 };       ///< Over the epochs carried (m).
    long long n_held{ 0 };                              ///< Of those, epochs whose solution was held.
    double sum_held{ 0.0 }, sumsq_held{ 0.0 };          ///< Over the held epochs (m).
};

} // namespace GnssProcessor
