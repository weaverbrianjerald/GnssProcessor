#pragma once

/**
 * @file GfJumpWitness.hpp
 * @brief The user's geometry-free jump test asks the satellite's other phases whether anything broke.
 *
 * The geometry-free test reads L1C against L2W, and a rough ionosphere moves that difference as a slip does.  A GPS
 * satellite has further phases.  Three combinations of them hold no range, no clock and no first-order ionosphere, so they
 * stand still unless a phase breaks:
 *
 *     a = L2W - L2C                     cycles
 *     b = IF(L1C, L2C) - IF(L1C, L5)    metres
 *     c = L1C - L1W                     cycles; only where the receiver gives L1W
 *
 * The test flags a step that differs from the satellite's last unflagged one, which ends one epoch before it, or two at the
 * second flag in a row.  That one may be the break, and the flag then only its echo.  So a, b and c are read over both, the
 * flagged step and the compared one:
 *
 * | a, b and c                                                                 | what happens            |
 * |----------------------------------------------------------------------------|-------------------------|
 * | quiet over both: a under 0.35 cycle, b under 27 mm, c, if read, under 0.35 | the reset is withheld   |
 * | one at its bound or over, over either                                      | reset, as without this  |
 * | one of the two not readable                                                | the same                |
 *
 * A step is not readable without L2C or L5, with another signal of them or L1W at one of its two epochs only, or with a
 * loss-of-lock bit at its end on a phase that is read.
 *
 * A withheld satellite gets a second look at the next epoch: a, b and c from the epoch before its flag.  One at its bound
 * resets the satellite then, one epoch late.  If they cannot be read there, the matter ends unread.
 *
 * What the steps do not see:
 *  - an equal slip on every carrier (b moves by 2 mm a cycle);
 *  - 7 cycles on L1C with 1 on L2W and L2C (2 mm; the wide-lane test sees 6 cycles);
 *  - without L1W, half a cycle on L1C: 27.1 mm, at the bound, so the noise decides.
 *
 * The witness owns the readings and their counts.  The response is the engine's: @c RealTimeEngine::gfJumpRespond_,
 * src/core/realtime/RealTimeEngineSlipQc.cpp.
 */

#include "common/PppObservation.hpp"
#include "config/GnssConfigTypes.hpp"
#include "slip/SlipResetWatch.hpp"

#include <array>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

/// The phases the geometry-free test must be on, which are also the ones a late reset resets.
inline constexpr std::array<const char*, 2> kGfJumpWitnessTaken{ "L1C", "L2W" };

/// The bound of two phases of one frequency (a and c), cycles: the bound the pair-step test is armed at.
inline constexpr double kGfJumpWitnessPairCyc = 0.35;

/// The bound of the three carriers (b), metres: half of the 54 mm by which one cycle of L1C, the least of them, moves b.
inline constexpr double kGfJumpWitnessCarriersM = 0.027;

/// The steps of a satellite's other phases between two epochs.
struct GfJumpReading {
    std::string unread;                                              ///< Why they cannot be read; empty when they can.
    double l2_cyc{ std::numeric_limits<double>::quiet_NaN() };       ///< a: the step of L2W less L2C (cycles).
    double carriers_m{ std::numeric_limits<double>::quiet_NaN() };   ///< b: the step of the three carriers (m).
    double l1_cyc{ std::numeric_limits<double>::quiet_NaN() };       ///< c: the step of L1C less L1W (cycles); NaN: no L1W.

    /// @brief Whether the steps could be read. @return true when they could.
    bool read() const { return unread.empty(); }

    /// @brief Whether nothing broke. @return true when the steps were read and each is under its bound.
    bool quiet() const;

    /// @brief Whether a phase broke. @return true when the steps were read and one is at its bound or over.
    bool stepped() const { return read() && !quiet(); }

    /// @brief The reading as text. @return For example "L2W less L2C -0.012 cycle, three carriers +3.1 mm".
    std::string text() const;
};

/// What becomes of a flag of the geometry-free test.
struct GfJumpVerdict {
    bool          withheld{ false };         ///< The reset is withheld.
    GfJumpReading reading;                   ///< The flagged step; or the second look, where that shows a break.
    std::optional<GfJumpReading> compared;   ///< The step the test compares it with; read only if the flagged one is quiet.

    /// @brief What was said of the compared step. @return "; compared step: ..."; empty when it was not read.
    std::string comparedText() const { return compared ? "; compared step: " + compared->text() : std::string(); }
};

/// The second look at a satellite, one epoch after its reset was withheld.
struct GfJumpSecondLook {
    std::string   satellite;   ///< The satellite.
    GfJumpReading reading;     ///< The steps from the epoch before its flag.
};

/// What became of the flags.  Every flag is in one of the first five, every withheld reset in one of the last three or, at
/// the run's last epoch, still to be looked at.
struct GfJumpWitnessCounters {
    long long                        stepped{ 0 };          ///< Flags: reset, another phase stepped too.
    std::map<std::string, long long> unread;                ///< Flags: reset, nothing could tell; by the reason.
    long long                        compared_stepped{ 0 }; ///< Flags: reset, a phase stepped in the compared step.
    std::map<std::string, long long> compared_unread;       ///< Flags: reset, the compared step not read; by the reason.
    long long                        withheld{ 0 };         ///< Flags: the reset withheld.
    long long                        withheld_held{ 0 };    ///< ... of a held satellite.
    long long                        withheld_pivot{ 0 };   ///< ... of the pivot.
    long long                        withheld_with_other{ 0 };   ///< ... of a satellite another test resets at that epoch.
    long long                        later_quiet{ 0 };      ///< Second looks: nothing broke.
    long long                        later_stepped{ 0 };    ///< Second looks: a phase broke, reset late.
    std::map<std::string, long long> later_unread;          ///< Second looks: not read; by the reason.
    long long                        readable{ 0 };         ///< Flags of a satellite with L2C and L5 at that epoch.
};

/// The witness, with the phases of this epoch and the three before.
class GfJumpWitness {
public:
    /**
     * @brief Whether the geometry-free test asks.
     * @param config The slip keys.
     * @return true with @c gf_jump_witness and the test itself (@c gf_jump_m).
     */
    static bool armed(const CycleSlipConfig& config) { return config.gf_jump_m > 0 && config.gf_jump_witness; }

    /**
     * @brief Take in an epoch, and look again at the satellites withheld at the one before.
     *
     * @param observations The epoch's observations, as the user takes them.
     * @param t_s          The epoch's time (s, continuous).
     * @param dt_s         The measured time since the receiver's epoch before (s): an epoch that did not come here breaks
     *                     the row of epochs like a gap.
     * @param gap          A data gap lies before this epoch.
     * @param lli_mask     The loss-of-lock bits that count (@c lli_slip_mask).
     */
    void advance(const std::vector<PppObservation>& observations, double t_s, double dt_s, bool gap, int lli_mask);

    /**
     * @brief Judge a flag of the geometry-free test at this epoch.
     *
     * A satellite whose second look at this epoch shows a break is not withheld again.
     *
     * @param satellite     The satellite.
     * @param sig1          The L1 phase the test read.
     * @param sig2          The L2 phase it read.
     * @param compared_back How many epochs before this one the step ends that the test compares the flagged one with.
     * @param met           What a reset meets (counted with a withheld one).
     * @return Whether the reset is withheld, and the readings.
     */
    GfJumpVerdict judge(const std::string& satellite, const std::string& sig1, const std::string& sig2, int compared_back,
                        const SlipReset& met);

    /// @brief This epoch's second looks. @return One for every satellite withheld at the epoch before.
    const std::vector<GfJumpSecondLook>& secondLooks() const { return second_looks_; }

    /// @brief The counters of the run. @return The counters.
    const GfJumpWitnessCounters& counters() const { return counters_; }

    /// @brief The counters as text, for the run-end line. @return The text, whose numbers add up.
    std::string summary() const;

    /// @brief Whether nothing was ever read though flagged satellites had L2C and L5. @return true for dead wiring.
    bool neverRead() const;

private:
    /// A satellite's phases at one epoch (cycles, as observed); NaN where there is none.
    struct Phases {
        double      l1c{ std::numeric_limits<double>::quiet_NaN() };
        double      l1w{ std::numeric_limits<double>::quiet_NaN() };
        double      l2w{ std::numeric_limits<double>::quiet_NaN() };
        double      l2c{ std::numeric_limits<double>::quiet_NaN() };
        double      l5{ std::numeric_limits<double>::quiet_NaN() };
        std::string l2c_signal;   ///< The signal of @ref l2c; empty: none.
        std::string l5_signal;    ///< The signal of @ref l5; empty: none.
        std::string lock_lost;    ///< One of these phases with a loss-of-lock bit; empty: none.
    };
    using Epoch = std::map<std::string, Phases>;   ///< By satellite.

    static Phases        phasesOf(const PppObservation& obs, int lli_mask);
    static const Phases* find(const Epoch& epoch, const std::string& satellite);
    static GfJumpReading between(const Phases* from, const Phases* to);
    GfJumpReading        stepBack(const std::string& satellite, int back) const;   ///< The step that ends @p back epochs ago.

    std::array<Epoch, 4> epochs_;   ///< This epoch, the one before it, and so on; empty beyond a gap.
    Epoch                due_;      ///< The satellites to look at again, with their phases of the epoch before the flag.
    double               t_s_{ std::numeric_limits<double>::quiet_NaN() };   ///< The time of this epoch (s).
    std::vector<GfJumpSecondLook> second_looks_;
    GfJumpWitnessCounters         counters_;
};

} // namespace GnssProcessor
