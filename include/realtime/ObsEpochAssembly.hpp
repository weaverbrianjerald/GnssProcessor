#pragma once
/**
 * @file ObsEpochAssembly.hpp
 * @brief The observation blocks of one receiver joined into epochs by time, for the live user of a network-mode file
 *        (app/ClosedLoopUser.hpp).
 *
 * A Septentrio receiver logs one epoch in several blocks: Meas3Ranges every second (one per antenna; the auxiliary
 * antenna's decodes to nothing) and MeasEpoch at its own interval, at the same time as a Meas3Ranges block.  The blocks
 * of one time are joined into one epoch: a satellite's first block gives its values, a later block adds the
 * observables it lacks and ORs the loss-of-lock flags of the ones both hold (Meas3Ranges derives the loss of lock from
 * the lock time; MeasEpoch carries only the half-cycle flag).
 *
 * An epoch is handed on as soon as the receiver has sent its last block, so that a 1 s output is not one second old
 * by construction.  The last block is known in one of three ways, the first that applies:
 *  1. **The end-of-epoch block** (SBF EndOfMeas, @ref kSbfEndOfMeas; on RTCM, the MSM whose multiple-message bit
 *     is clear) closes the epoch of its time.  Once one has been seen, only the end block closes an epoch on its own.
 *     The receiver of a field system should be set to send it.  A block of an epoch the end block closed means the
 *     receiver marks something else (an RTCM receiver that clears the bit at the end of each system's messages):
 *     from then on end blocks are counted and ignored, and rules 2 and 3 close the epochs.
 *  2. **The block set of the epochs before it:** a block kind (the SBF block number) that ended at least
 *     @ref ObsEpochAssembly::learn_epochs epochs and was never followed by another block of the same time closes the
 *     epoch it ends.  With MeasEpoch every fifth second before the Meas3Ranges of the same second, Meas3Ranges ends
 *     every epoch and MeasEpoch never does.  A block of an epoch already closed (the set has changed) is dropped and
 *     counted, and its kind no longer closes an epoch.
 *  3. **Otherwise** a block of a later time completes the epoch, or the time-out (@ref ObsEpochAssembly::timeout_s,
 *     on the caller's clock): a lost block costs one late epoch, not a stuck one.
 */

#include "rinex/RinexParser.hpp"

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

/// SBF EndOfMeas: the receiver's mark that the measurement blocks of an epoch are all sent.
constexpr int kSbfEndOfMeas = 5922;

/// The time-out of an open epoch on a timed input (a live stream, or a paced file): a few tenths of a second.
constexpr double kObsEpochCloseTimeoutS = 0.3;

/// What the epochs before taught about one block kind.
struct ObsBlockKind {
    long long ended{ 0 };       ///< Epochs it was the last block of.
    long long followed{ 0 };    ///< Times a block of the same time came after it.
};

/// One epoch being joined, what the epochs before it taught, and the counts.
struct ObsEpochAssembly {
    // Settings.
    double timeout_s{ 0.0 };    ///< An epoch open this long on the caller's clock is closed (0: never, a file read
                                ///< unpaced, whose blocks are not timed).
    long long learn_epochs{ 3 };   ///< Epochs a block kind must end, never followed, before it closes the epoch.
    std::string end_block_name{ "end-of-epoch block (SBF EndOfMeas, 5922)" };   ///< For the run-end words.

    // The open epoch.
    bool open{ false };                     ///< An epoch is being joined.
    GnssTime time;                          ///< Its time.
    std::vector<RinexObservation> obs;      ///< Its observations, one per satellite.
    int last_kind{ 0 };                     ///< The kind of its latest block (0: not known).
    double opened_s{ 0.0 };                 ///< The caller's clock when its first block came.

    // The epoch handed on last, and what was learnt.
    bool closed_any{ false };               ///< An epoch has been handed on.
    double closed_s{ 0.0 };                 ///< Its time (continuous GPS seconds).
    int closed_last_kind{ 0 };              ///< The kind of its last block.
    bool end_block_seen{ false };           ///< The receiver sends the end-of-epoch block.
    bool closed_by_end_block_last{ false }; ///< The epoch handed on last was closed by the end block.
    bool end_block_distrusted{ false };     ///< A block came after an epoch the end block closed: end blocks are
                                            ///< ignored from then on.
    std::map<int, ObsBlockKind> kinds;      ///< By block kind.

    // Counts.
    long long blocks{ 0 };                  ///< Blocks with observations added.
    long long epochs{ 0 };                  ///< Epochs completed.
    long long joined_blocks{ 0 };           ///< Blocks added to an epoch already open (the same time).
    long long joined_values{ 0 };           ///< Observables a later block of the same time added.
    long long repeated_values{ 0 };         ///< Observables both blocks held (the first value kept, flags OR-ed).
    long long late_blocks{ 0 };             ///< Blocks older than the epoch open or handed on last (dropped).
    long long after_close{ 0 };             ///< Blocks of the epoch handed on last, come after it (dropped).
    long long closed_by_end_block{ 0 };     ///< Epochs closed by the end-of-epoch block.
    long long closed_by_last_kind{ 0 };     ///< Epochs closed by a block kind that ends epochs.
    long long closed_by_next{ 0 };          ///< Epochs completed by a block of a later time.
    long long closed_by_timeout{ 0 };       ///< Epochs closed by the time-out.
    long long closed_at_end{ 0 };           ///< The epoch still open at the end of the stream.
    long long end_blocks_ignored{ 0 };      ///< End blocks ignored once distrusted.
};

/// One completed epoch.
struct ObsEpoch {
    GnssTime time;                          ///< The epoch.
    std::vector<RinexObservation> obs;      ///< Its observations.
};

/**
 * @brief Add one block's observations (all of one time).
 * @param a      The assembly.
 * @param block  The block's observations (empty: no block, nothing changes).
 * @param kind   The block's kind (the SBF block number; 0: not known, never closes an epoch).
 * @param now_s  The caller's clock (the time-out's), when the block came.
 * @return The epochs completed, in order: none, the one a block of a later time completed, the one this block ended,
 *         or both.
 */
std::vector<ObsEpoch> obsEpochAdd(ObsEpochAssembly& a, std::vector<RinexObservation> block, int kind = 0,
                                  double now_s = 0.0);

/**
 * @brief The receiver's end-of-epoch block (on RTCM: an MSM with the multiple-message bit clear, after its
 *        observations were added, whether or not its system is used).
 * @param a      The assembly.
 * @param time_s The block's time (continuous GPS seconds).
 * @return The open epoch of that time, closed; else nothing (none open, another time, or end blocks distrusted).
 */
std::optional<ObsEpoch> obsEpochEndBlock(ObsEpochAssembly& a, double time_s);

/**
 * @brief The open epoch whose time-out has passed.
 * @param a      The assembly.
 * @param now_s  The caller's clock.
 * @return It, closed; else nothing (no epoch open, no time-out, or not yet).
 */
std::optional<ObsEpoch> obsEpochDue(ObsEpochAssembly& a, double now_s);

/**
 * @brief The epoch still open at the end of the stream.
 * @param a The assembly.
 * @return It, else nothing.
 */
std::optional<ObsEpoch> obsEpochFlush(ObsEpochAssembly& a);

/**
 * @brief Whether a block kind closes the epoch it ends (rule 2 of the file's description).
 * @param a    The assembly.
 * @param kind The block kind.
 * @return True when no end-of-epoch block has been seen and the kind ended enough epochs, never followed.
 */
bool obsBlockKindEndsEpochs(const ObsEpochAssembly& a, int kind);

/**
 * @brief The run-end words on how the epochs were closed, with the line for the field system when the receiver sent
 *        no end-of-epoch block or its end blocks were distrusted.
 * @param a The assembly.
 * @return The words.
 */
std::string obsEpochClosingLine(const ObsEpochAssembly& a);

} // namespace GnssProcessor
