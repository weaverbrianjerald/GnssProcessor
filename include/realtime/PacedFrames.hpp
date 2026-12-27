#pragma once
/**
 * @file PacedFrames.hpp
 * @brief The user's side of a live rehearsal: an SBF file's blocks passed on when the shared clock reaches their time.
 *
 * The live path reads its primary input file as fast as it can.  In a rehearsal (@c network.pace.*) each SBF block is
 * held until the clock reaches its time (TOW and WNc, bytes 8 to 13 of every block), so the receiver's observations
 * arrive at the pace of the producer's epochs.  A block older than the clock at the first release (a user started
 * after the data's start, or the part of the day file before the rehearsal's window) is passed over and counted, as a
 * receiver connected now would never see it.  A block without a time (TOW or WNc "do not use") keeps the time of the
 * block before it.  Plain value and free functions; the live path owns one.
 */
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

    /**
     * @brief The time of an SBF block.
     * @param block A complete block from its sync bytes (as @c SbfStreamReader::nextFrame returns it).
     * @param seconds Written: continuous GPS seconds (WNc x 604800 + TOW / 1000).
     * @return False when the block is shorter than its time stamp or its TOW or WNc reads "do not use".
     */
    bool sbfBlockSeconds(const std::vector<uint8_t>& block, double& seconds);

    /**
     * @brief The block number of an SBF block (its ID less the revision bits).
     * @param block A complete block from its sync bytes (as @c SbfStreamReader::nextFrame returns it).
     * @return The number, else 0 (no sync bytes, or shorter than the 8-byte header).
     */
    int sbfBlockNumber(const std::vector<uint8_t>& block);

    /// What the pace did with the blocks of one run.
    struct PacedFrameCounts {
        long long held{ 0 };           ///< Blocks taken from the file.
        long long released{ 0 };       ///< Blocks passed on to the engine.
        long long passed_over{ 0 };    ///< Blocks older than the clock at the first release: never passed on.
        long long without_time{ 0 };   ///< Blocks without a time stamp (given the time of the block before).
        double start_s{ 0.0 };         ///< The clock at the first release (continuous GPS seconds).
    };

    /// The blocks read and not yet passed on, in file order, with their times.
    struct PacedFrames {
        std::deque<std::pair<double, std::vector<uint8_t>>> held;   ///< (time, block), in file order.
        bool started{ false };          ///< The first release has happened (the start is fixed).
        bool have_time{ false };        ///< A block with a time has been seen.
        double last_time_s{ 0.0 };      ///< The time of the last block with one.
        PacedFrameCounts counts;        ///< The counts.
        std::string unit{ "SBF blocks" };   ///< What the frames are, for the run-end line.
    };

    /**
     * @brief Hold a block read from the file.
     * @param p     The held blocks (written).
     * @param block The block.
     */
    void pacedHold(PacedFrames& p, std::vector<uint8_t> block);

    /**
     * @brief Hold a frame whose time the caller read (an RTCM message: an MSM's epoch, no time for the others).
     * @param p      The held frames (written).
     * @param frame  The frame.
     * @param timed  Whether @p t_s is its time; a frame without one takes the time of the frame before it (before
     *               any time: passed on at once).
     * @param t_s    Its time (continuous GPS seconds).
     */
    void pacedHoldAt(PacedFrames& p, std::vector<uint8_t> frame, bool timed, double t_s);

    /**
     * @brief Whether the file should be read further now: true while fewer than @p lookahead_s of data are held
     *        beyond the clock, so the held blocks stay few.
     * @param p           The held blocks.
     * @param clock_s     The clock now (data time).
     * @param lookahead_s Data seconds held beyond the clock before reading stops.
     * @return True to read.
     */
    bool pacedWantsMore(const PacedFrames& p, double clock_s, double lookahead_s = 2.0);

    /**
     * @brief Pass on every held block the clock has reached, in file order.
     *
     * At the first call the clock fixes the start: a block older than the start by more than @p tol_s is passed over
     * (counted), then and later; a block read before any block with a time is passed on.
     *
     * @param p       The held blocks (written).
     * @param clock_s The clock now (data time).
     * @param feed    Called with each block passed on.
     * @param tol_s   The tolerance of the start (data seconds).
     * @return The number of blocks passed on.
     */
    template <typename Feed>
    std::size_t pacedRelease(PacedFrames& p, double clock_s, Feed&& feed, double tol_s = 0.5) {
        if (!p.started) {
            p.started = true;
            p.counts.start_s = clock_s;
        }
        std::size_t n = 0;
        while (!p.held.empty() && p.held.front().first <= clock_s) {
            const double t = p.held.front().first;   // below 0: a block before any time stamp, passed on
            if (t >= 0.0 && t < p.counts.start_s - tol_s) {
                ++p.counts.passed_over;
            } else {
                feed(p.held.front().second);
                ++p.counts.released;
                ++n;
            }
            p.held.pop_front();
        }
        return n;
    }

    /**
     * @brief The run-end line of the paced input.
     * @param p     The held blocks.
     * @param speed The clock's speed.
     * @return The line.
     */
    std::string pacedRunEndLine(const PacedFrames& p, double speed);

}  // namespace GnssProcessor
