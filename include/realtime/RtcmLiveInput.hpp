#pragma once
/**
 * @file RtcmLiveInput.hpp
 * @brief What the live user (network.closed_loop.live) does with a receiver's RTCM stream besides joining its
 *        epochs: the loss-of-lock bits from the MSM lock times, and the receiver's own station messages (1033, 1006)
 *        compared with the station entry.
 *
 * The loss-of-lock bit is always derived on the live user, with one rule beyond RTKLIB's
 * (@ref LockTimeTracker::updateTimed): a lock time shorter than the time since the signal's previous epoch.  A missed
 * slip costs a wrong fix; a false one costs a minute.
 *
 * The station messages are compared, never applied: the antenna, its eccentricity and the a priori are the station
 * entry's (or the RINEX header's).  A difference is logged at the first sight of each different value.
 */

#include "rinex/RinexParser.hpp"       // RinexObservation
#include "rtcm/LockTimeTracker.hpp"
#include "rtcm/RtcmTypes.hpp"          // RtcmStationCoords, RtcmReceiverAntennaDescriptor
#include <Eigen/Dense>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The loss-of-lock bits set from the lock times, by rule.
struct LockLossCounts {
    long long values{ 0 };                  ///< Lock times read.
    long long decreased{ 0 };               ///< The lock time decreased.
    long long zero_twice{ 0 };              ///< The lock time was zero and was zero or unseen before.
    long long shorter_than_interval{ 0 };   ///< The lock time was shorter than the time since the previous epoch.
};

/**
 * @brief Set the loss-of-lock bit (LLI 0x1) of every observable whose lock time says the lock was lost.
 * @param tracker The lock-time history (one per receiver).
 * @param obs     The observations of one message (written: their loss-of-lock bits).
 * @param counts  The counts (written).
 */
void markLockTimeLosses(LockTimeTracker& tracker, std::vector<RinexObservation>& obs, LockLossCounts& counts);

/**
 * @brief The run-end words on the loss-of-lock bits from the lock times.
 * @param c The counts.
 * @return The words.
 */
std::string lockLossLine(const LockLossCounts& c);

/**
 * @brief An antenna type in words: the model and the radome separated by one space, the radome "NONE" when absent.
 * @param type An ANT # / TYPE string or an RTCM antenna descriptor (DF030), for example "LEIAR25.R3      LEIT".
 * @return For example "LEIAR25.R3 LEIT"; empty for an empty or blank type.
 */
std::string antennaTypeWords(const std::string& type);

/// The station entry against the receiver's own station messages.
struct StationStreamCheck {
    std::string antenna;                                  ///< The antenna type the engine uses, in words.
    Eigen::Vector3d arp{ Eigen::Vector3d::Zero() };       ///< The a priori reduced to the antenna reference point.
    double height_m{ 0.0 };                               ///< The antenna height (delta H).
    std::string last_antenna;                             ///< The last 1033 antenna reported.
    std::optional<Eigen::Vector3d> last_arp;              ///< The last 1005 or 1006 position reported.
    std::optional<double> last_height_m;                  ///< The last 1006 height reported.
    long long n_1033{ 0 };                                ///< 1033 messages read.
    long long n_1006{ 0 };                                ///< 1005 and 1006 messages read.
    long long antenna_differs{ 0 };                       ///< 1033 messages whose antenna differed.
    long long position_differs{ 0 };                      ///< 1005 and 1006 messages whose position or height differed.
};

/// A 1005 or 1006 position further than this from the a priori's antenna reference point is reported (m).
constexpr double kStationArpToleranceM = 0.10;
/// A 1006 antenna height further than this from delta H is reported (m).
constexpr double kStationHeightToleranceM = 0.001;

/**
 * @brief Compare a 1033 with the station entry.
 * @param c The check (written: counts and the last value reported).
 * @param d The decoded 1033.
 * @return A line to log loudly at the first sight of each different antenna, else nothing.
 */
std::optional<std::string> stationCheck1033(StationStreamCheck& c, const RtcmReceiverAntennaDescriptor& d);

/**
 * @brief Compare a 1005 or 1006 with the station entry.
 * @param c The check (written: counts and the last value reported).
 * @param s The decoded 1005 or 1006.
 * @return A line to log loudly at the first sight of each different position or height, else nothing.
 */
std::optional<std::string> stationCheck1006(StationStreamCheck& c, const RtcmStationCoords& s);

/**
 * @brief The run-end words on the receiver's station messages.
 * @param c The check.
 * @return The words.
 */
std::string stationCheckLine(const StationStreamCheck& c);

}  // namespace GnssProcessor
