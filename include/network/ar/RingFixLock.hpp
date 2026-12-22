#pragma once
/**
 * @file RingFixLock.hpp
 * @brief The lock alarm of the ring fix (@c network.ring_fix.lock_alarm), measure only: the
 *        satellites whose float links all sit at one common fraction of a cycle that their
 *        stated sigma calls impossible.
 *
 * A satellite whose phase bias carries a wrong level (a level the first holds of other
 * satellites locked against it) shows the same fraction on every station's float of its
 * links: the float filter cannot move it, because the held integers of the other links fix
 * the level.  Each epoch, after the ring fix's readings, the alarm reads every float (not
 * held) link of the pair families with a gate reading: its signed fraction n_if - n1 (the
 * ionosphere-free float less its nearest integer, in [-0.5, 0.5] cycle) and its stated sigma
 * sigma_if.  A satellite with at least @ref kRingFixLockMinLinks such links is LOCKED when
 *
 *   - the circular mean m of its fractions has |m| >= @ref kRingFixLockMinFracCyc,
 *   - at least @ref kRingFixLockShare of its fractions lie within @ref kRingFixLockNearCyc of m
 *     (wrapped), and
 *   - at least @ref kRingFixLockShare of them exceed @ref kRingFixLockSigmas times their sigma.
 *
 * The fraction is signed: a spread of floats to both sides of an integer (a common wet-delay
 * error maps to a different fraction at every station) is not one common fraction, and an
 * unsigned reading would fold it into one (2026-12-17, Oregon day 316: on a run whose wet
 * delay walked, the unsigned reading flags 434 of 714 epochs, the signed one 1; on a run with
 * a locked level both flag the same satellites).  The rule's bounds are those of a desk tool outside this repository
 * (gates/live_apriori_2026-12-17/locked_sats.py), which reads the unsigned fraction of the trace.
 *
 * Writes RINGFIX lock_on / lock_off events at both edges of a satellite's lock, the count in
 * the live record ("lock") and a run-end line.  Nothing is released and no product changes.
 * Off (default): nothing is read or written.
 */

#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;
struct NetworkEpoch;
struct RingFixDecideReadings;   // network/ar/RingFixDecide.hpp
struct RingFixDecideAudit;      // network/ar/RingFixDecide.hpp

/// The fewest float links a satellite needs before it is read.
inline constexpr std::size_t kRingFixLockMinLinks = 8;
/// The least |circular mean| of the fractions of a locked satellite (cycles).
inline constexpr double kRingFixLockMinFracCyc = 0.2;
/// The wrapped distance from the mean within which a fraction counts as near it (cycles).
inline constexpr double kRingFixLockNearCyc = 0.1;
/// The least share of the fractions near the mean, and of the fractions beyond their sigma bound.
inline constexpr double kRingFixLockShare = 0.8;
/// The sigma multiple a fraction must exceed to count as impossible under its stated sigma.
inline constexpr double kRingFixLockSigmas = 3.0;

/// One float link of a satellite as the alarm reads it.
struct RingFixLockFloat {
    double frac_cyc{0.0};    ///< n_if - n1: the signed fraction of the ionosphere-free float (cycles, [-0.5, 0.5]).
    double sigma_cyc{0.0};   ///< Its stated sigma, sigma_if (cycles).
};

/// The alarm's reading of one satellite at one epoch.
struct RingFixLockVerdict {
    bool        read{false};        ///< The satellite had at least kRingFixLockMinLinks float links.
    bool        locked{false};      ///< The three conditions hold.
    double      mean_cyc{0.0};      ///< The circular mean of the fractions (cycles, (-0.5, 0.5]).
    double      near_share{0.0};    ///< The share of fractions within kRingFixLockNearCyc of the mean.
    double      over_share{0.0};    ///< The share of fractions beyond kRingFixLockSigmas times their sigma.
    std::size_t n{0};               ///< The float links read.
};

/**
 * @brief The alarm's reading of one satellite's float links.
 * @param floats The satellite's float links at this epoch.
 * @return The verdict; @c read is false (and @c locked false) with fewer than
 *         kRingFixLockMinLinks links.
 */
RingFixLockVerdict ringFixLockVerdict(const std::vector<RingFixLockFloat>& floats);

/// One satellite the alarm has found locked at least once.
struct RingFixLockSat {
    double    first_s{-1.0};   ///< The first epoch it was locked (continuous GPS seconds).
    double    last_s{-1.0};    ///< The last epoch it was locked (continuous GPS seconds).
    long long epochs{0};       ///< The epochs it was locked.
    long long episodes{0};     ///< The times it became locked.
    double    frac_cyc{0.0};   ///< Its mean fraction at the last locked epoch (cycles).
    bool      now{false};      ///< Locked at the last epoch the alarm read.
};

/// The alarm's state and counters (NetworkRingFix::lock).
struct RingFixLockAlarm {
    std::map<std::string, RingFixLockSat> sats;           ///< Every satellite locked at least once.
    std::vector<std::pair<std::string, double>> now;      ///< The last read epoch's locked satellites and mean fractions.
    double    now_s{-1.0};             ///< The continuous GPS seconds of the last read epoch (-1: none yet).
    long long epochs_read{0};          ///< Epochs the alarm read.
    long long sat_epochs_read{0};      ///< Satellite-epochs with at least kRingFixLockMinLinks float links.
    long long epochs_locked{0};        ///< Epochs with at least one satellite locked.
    std::size_t max_count{0};          ///< The largest count of locked satellites at one epoch.
    double    max_count_s{-1.0};       ///< The first epoch at that count (continuous GPS seconds).
    double    step_s{0.0};             ///< The smallest positive epoch step seen (s): turns epochs into minutes.
};

/// An edge of one satellite's lock: it became locked (@c on) or stopped being locked.
struct RingFixLockEdge {
    std::string sat;          ///< The satellite.
    bool        on{false};    ///< True: became locked; false: no longer locked.
    double      frac_cyc{0.0};///< Its mean fraction (at the edge on; the last locked epoch's at the edge off).
    std::size_t n{0};         ///< Its float links at the edge (at an edge off also under kRingFixLockMinLinks, or 0).
};

/**
 * @brief One epoch of the alarm: the verdict of every satellite, the counters and the edges.
 * @param a        The alarm's state (written).
 * @param now_s    The epoch's continuous GPS seconds.
 * @param step_s   The epoch step (s); the smallest positive one is kept.
 * @param floats   Every satellite's float links at this epoch.
 * @return The edges of this epoch, satellites in id order (on edges and off edges).
 */
std::vector<RingFixLockEdge> ringFixLockUpdate(RingFixLockAlarm& a, double now_s, double step_s,
                                               const std::map<std::string, std::vector<RingFixLockFloat>>& floats);

/**
 * @brief The alarm's run-end line, without the log's prefix.
 * @param a The alarm's state at the run's end.
 * @return The line: epochs read, epochs with a lock and their minutes, the largest count and
 *         when, the count at the end, and every satellite ever locked with its first and last
 *         locked epoch (GPS time of day, HH:MM), its epochs, its episodes and its last fraction.
 */
std::string ringFixLockRunEndText(const RingFixLockAlarm& a);

/**
 * @brief The alarm's epoch step, called in the ring fix's decision seam after the readings
 *        and the audit: reads every float pair link with a gate reading, updates the state
 *        and writes the RINGFIX lock_on / lock_off events.  Measure only.
 * @param run      The run (written: the alarm's state; the events).
 * @param ep       The epoch.
 * @param readings The ring fix's readings of this epoch (the links and their gate readings).
 * @param audit    The audit of this epoch (which links were held before the decisions).
 */
void networkRingFixLockAlarm(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings,
                             const RingFixDecideAudit& audit);

}  // namespace GnssProcessor
