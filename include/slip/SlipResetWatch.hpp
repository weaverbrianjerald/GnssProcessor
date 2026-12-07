#pragma once

/**
 * @file SlipResetWatch.hpp
 * @brief The resets of one of the user's slip tests: what each met, and what they do to the set of held satellites.
 *
 * A reset takes the satellite's integers out of the held set.  Two things are followed from there: the other satellites
 * that left the set at the epoch after (a reset must not release the holds of others), and how long a held satellite that
 * was reset took to be held again.  One watch per slip test; each epoch runs
 *
 *     begin(held set)   what happened since the last resets
 *     add(reset)        each reset of this epoch
 *     end(held set)
 */

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

/// One reset of a satellite by a slip test, and what it met.
struct SlipReset {
    std::string satellite;             ///< The satellite.
    bool        held{ false };         ///< It was held.
    bool        reference{ false };    ///< It is the reference of a held pair of the last accepted fix.
    bool        pivot{ false };        ///< It is the between-satellite pivot.
    bool        with_other{ false };   ///< Another test resets it at this epoch too.
    int         ambiguities{ 0 };      ///< Ambiguities reset.

    /**
     * @brief The reset as text, for its log line.
     * @param other What @ref with_other means for this test, for example "a mandate".
     * @return For example "held, pivot, with a mandate, 2 ambiguities reset".
     */
    std::string text(const char* other) const;
};

/// The run counts of a slip test's resets.
struct SlipResetCounts {
    long long held{ 0 };           ///< Of a held satellite.
    long long reference{ 0 };      ///< Of a reference satellite.
    long long pivot{ 0 };          ///< Of the pivot.
    long long with_other{ 0 };     ///< Of a satellite another test resets at the same epoch.
    long long ambiguities{ 0 };    ///< Ambiguities reset.
    long long none_live{ 0 };      ///< Resets that found no live ambiguity.
    long long left_float{ 0 };     ///< Others that left the held set after resets of satellites that were not held.
    long long left_held{ 0 };      ///< Others that left it after a reset of one that was.
    long long back{ 0 };           ///< Satellites held again.
    long long back_epochs{ 0 };    ///< The epochs they took, summed.
    long long not_back{ 0 };       ///< Satellites not held again yet.

    /**
     * @brief The counts as text, for a run-end line.
     * @param other What @ref with_other means for this test, for example "an MW or LLI mandate".
     * @return The text.
     */
    std::string text(const char* other) const;
};

/// The resets of one slip test.
class SlipResetWatch {
public:
    /// What the held set shows at the start of an epoch.
    struct Census {
        std::string                      reset;   ///< The satellites reset at the epoch before, a space between them.
        std::vector<std::string>         left;    ///< Held at that epoch, not reset, and held no more.
        std::map<std::string, long long> back;    ///< Reset while held and held again: the epochs it took.
    };

    /**
     * @brief Start an epoch.
     * @param held The satellites held now.
     * @return What happened since the last resets.
     */
    Census begin(const std::set<std::string>& held);

    /**
     * @brief Count a reset of this epoch.
     * @param reset The reset.
     */
    void add(const SlipReset& reset);

    /**
     * @brief End the epoch.
     * @param held The satellites held at its resets.
     */
    void end(const std::set<std::string>& held);

    /// @brief The counts so far. @return The counts.
    SlipResetCounts counts() const;

private:
    long long epoch_{ 0 };                       ///< Epochs started.
    std::set<std::string> reset_;                ///< The satellites reset at the last epoch, if any.
    bool reset_held_{ false };                   ///< One of them was held.
    std::set<std::string> held_;                 ///< The satellites held at that epoch.
    std::map<std::string, long long> waiting_;   ///< Reset while held and not held since: the epoch of the reset.
    SlipResetCounts counts_;                     ///< The counts, @c not_back apart.
};

} // namespace GnssProcessor
