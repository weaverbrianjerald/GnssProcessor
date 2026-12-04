#pragma once

/**
 * @file HeldMemory.hpp
 * @brief The user's held integers kept apart from the float filter: the detached hold
 *        (@c estimation.ambiguity_resolution.detached_hold) and its release and entry test
 *        (@c estimation.ambiguity_resolution.hold_test).
 *
 * With the detached hold the float recursion is never touched by a fix.  The integers the
 * search decided live here, one record per (constellation, signal) group: an anchor satellite
 * and, for every other held satellite of the group, its integer against the anchor,
 * @f$n_s = N_s - N_{anchor}@f$ in cycles.  Any double difference of two members is a
 * subtraction, so neither a change of the search reference nor the reset of one satellite
 * costs the others: a lost anchor is replaced by a surviving member first (@ref heldMemoryForget).
 *
 * The fixed solution is the float conditioned on the memory (@ref conditionOnHeld): one row
 * @f$a_s - a_{anchor} = \lambda n_s@f$ per member, installed with the search's own hold
 * variance, so the state the search and the output read is the state the held run carries,
 * to the numerical floor of card HRT section 6a.
 *
 * Continuity is read from the state manager's ambiguity generations: a member whose ambiguity
 * key is gone, or whose generation moved (birth, reset, re-seed request, translation, repair),
 * leaves the memory.  That is a reset, never a repair.
 *
 * The release and entry test (@ref heldMemoryTest) is the statistic of a constellation's held
 * set against the float with the float's full covariance,
 * @f$T = d^\top Q^{-1} d@f$, @f$d_k = (a_s - a_{anchor})/\lambda - n_s@f$ [cycles],
 * chi-square with the set's number of rows under right integers, at the level alpha.
 *
 * Plain value types and free functions: the engine owns the one memory and the counters.
 */

#include <Eigen/Dense>

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace GnssProcessor {

class StateManager;

/// The level of the release and entry test: alpha on the written chi-square (card HRT, ruling 2).
inline constexpr double kHoldTestAlpha = 1e-5;

/**
 * @brief One held satellite of a group: its integer against the group's anchor.
 */
struct HeldEntry {
    int n{ 0 };                 ///< @f$N_s - N_{anchor}@f$ [cycles].
    uint64_t generation{ 0 };   ///< Generation of the satellite's ambiguity key when the integer was taken.
};

/**
 * @brief One (constellation, signal) group of the memory.
 *
 * Empty when @c anchor is empty.  The anchor's own integer is 0 by definition; @c sats holds
 * every other member.  CDMA signals only (one wavelength per group).
 */
struct HeldGroup {
    char constellation{ 'G' };                ///< Constellation letter.
    std::string signal;                       ///< Signal code, e.g. "L1C".
    double lambda_m{ 0.0 };                   ///< Wavelength of @c signal [m].
    std::string anchor;                       ///< The anchor satellite.
    uint64_t anchor_generation{ 0 };          ///< Generation of the anchor's ambiguity key.
    std::map<std::string, HeldEntry> sats;    ///< Members other than the anchor.

    /// Members, the anchor included (0 for an empty group).
    int members() const { return anchor.empty() ? 0 : 1 + static_cast<int>(sats.size()); }
    /// True when @p sat is a member (the anchor or a held satellite).
    bool holds(const std::string& sat) const { return !anchor.empty() && (sat == anchor || sats.count(sat) > 0); }
    /// @f$N_{sat} - N_{anchor}@f$ of a member (0 for the anchor); call only when @ref holds is true.
    int integerOf(const std::string& sat) const { return sat == anchor ? 0 : sats.at(sat).n; }
};

/**
 * @brief The memory: every group, keyed by @ref heldGroupKey.
 */
struct HeldMemory {
    std::map<std::string, HeldGroup> groups;   ///< By "<constellation>|<signal>".

    /// True when @p sat is a member of the group of its constellation and @p signal.
    bool holds(const std::string& sat, const std::string& signal) const;
    /// Members over every group, anchors included.
    int memberCount() const;
    /// Members of one constellation's groups, anchors included.
    int memberCount(char constellation) const;
    /// Satellites that are members of at least one group.
    std::vector<std::string> satellites() const;
};

/**
 * @brief The key of a group: the constellation letter, a bar and the signal ("G|L1C").
 * @param constellation Constellation letter.
 * @param signal        Signal code.
 * @return The key.
 */
std::string heldGroupKey(char constellation, const std::string& signal);

/**
 * @brief What one forget sweep removed (@ref heldMemoryForget).
 */
struct HeldForget {
    int restarted{ 0 };   ///< Members whose ambiguity generation moved.
    int absent{ 0 };      ///< Members whose ambiguity key left the state.
    int emptied{ 0 };     ///< Anchors left alone in their group, dropped with it.
    int rekeyed{ 0 };     ///< Groups whose anchor was replaced by a surviving member.
    std::vector<std::string> left;   ///< One "sat signal cause" entry per member removed.
};

/**
 * @brief Drop every member the float no longer continues.
 *
 * A member whose ambiguity key is gone (absent) or whose generation moved (restarted) leaves.
 * When the anchor leaves, the group is re-keyed first to the surviving member of the lowest
 * satellite id: @f$n_s \leftarrow n_s - n_{new}@f$ for every other member, so its loss costs no
 * other member.  A group left with its anchor alone is dropped (emptied).
 *
 * @param m  The memory, edited in place.
 * @param sm The float's state manager (keys and generations).
 * @return The counts and the members removed.
 */
HeldForget heldMemoryForget(HeldMemory& m, const StateManager& sm);

/**
 * @brief One conditioning row: @f$a_{sat} - a_{anchor} = \lambda n@f$ [m].
 */
struct HeldRow {
    char constellation{ 'G' };   ///< Constellation letter.
    std::string signal;          ///< Signal code.
    std::string sat;             ///< The member.
    std::string anchor;          ///< Its group's anchor.
    int idx_sat{ -1 };           ///< State index of the member's ambiguity.
    int idx_anchor{ -1 };        ///< State index of the anchor's ambiguity.
    double lambda_m{ 0.0 };      ///< Wavelength [m].
    int n{ 0 };                  ///< @f$N_{sat} - N_{anchor}@f$ [cycles].
};

/**
 * @brief The conditioning rows of the memory, one per member other than an anchor.
 *
 * Rows whose keys are not in the state are skipped (a forget sweep removes them first).
 *
 * @param m             The memory.
 * @param sm            The state manager the indices are read from.
 * @param constellation Only this constellation's rows; 0 for every constellation.
 * @return The rows, in group then satellite order.
 */
std::vector<HeldRow> heldMemoryRows(const HeldMemory& m, const StateManager& sm, char constellation = 0);

/**
 * @brief Condition a state on held rows: the search's own install, once.
 *
 * Joseph-form pseudo-observation update with @f$H@f$ = +1 on the member and -1 on the anchor,
 * innovation @f$\lambda n - (x_s - x_a)@f$ and @f$R = r I@f$.  With no row the outputs equal the
 * inputs.
 *
 * @param x      Float state.
 * @param P      Float covariance.
 * @param rows   Rows from @ref heldMemoryRows.
 * @param r_m2   Row variance [m^2] (the search's @c hold_variance).
 * @param x_out  Conditioned state.
 * @param P_out  Conditioned covariance.
 */
void conditionOnHeld(const Eigen::VectorXd& x, const Eigen::MatrixXd& P, const std::vector<HeldRow>& rows,
                     double r_m2, Eigen::VectorXd& x_out, Eigen::MatrixXd& P_out);

/// The wavelength of a satellite's signal [m], from the caller's model (0 or less: unknown).
using HeldWavelengthFn = std::function<double(const std::string& sat, const std::string& signal)>;

/**
 * @brief What one harvest took (@ref heldMemoryHarvest).
 */
struct HeldHarvest {
    int joined{ 0 };    ///< Members added (a new group's anchor included).
    int changed{ 0 };   ///< Members already held whose integer the fix moved.
    int islands{ 0 };   ///< Satellites at hold scale with each other but not with the group's anchor: not taken.
    std::vector<std::string> joined_sats;   ///< "sat signal" of every member added.
};

/**
 * @brief Take the integers a fix installed into the memory.
 *
 * For every (constellation, signal) group of the state's ambiguities, the satellites whose
 * double differences are at hold scale in (@p x_fix, @p P_fix) (@ref isHeldDdVariance with
 * @p hold_variance) form connected components.  A group with an anchor takes the anchor's
 * component, each member at @f$\mathrm{round}((x_s - x_{anchor})/\lambda)@f$; a new group takes
 * its largest component, anchored at the member of least variance (the frozen BSSD pivot when
 * it is one).  GLONASS is skipped (one wavelength per group).
 *
 * @param m             The memory, edited in place.
 * @param sm            The state manager (keys, indices, generations).
 * @param x_fix         The fixed state the search returned.
 * @param P_fix         Its covariance.
 * @param hold_variance The search's hold variance [m^2].
 * @param lambda        Wavelength lookup.
 * @return The counts.
 */
HeldHarvest heldMemoryHarvest(HeldMemory& m, const StateManager& sm, const Eigen::VectorXd& x_fix,
                              const Eigen::MatrixXd& P_fix, double hold_variance, const HeldWavelengthFn& lambda);

/**
 * @brief The statistic of one constellation's held set against the float.
 */
struct HeldSetTest {
    char constellation{ 'G' };   ///< Constellation letter.
    int rows{ 0 };               ///< Rows of the set (members other than the anchors).
    double T{ 0.0 };             ///< @f$d^\top Q^{-1} d@f$.
    double level{ 0.0 };         ///< Chi-square quantile at 1 - alpha with @c rows degrees of freedom.
    double worst_w{ 0.0 };       ///< The largest |d_k| / sqrt(Q_kk) of the set, signed.
    std::string worst_sat;       ///< Its member.
    std::string worst_signal;    ///< Its signal.
    /// True when the set has rows and T is above the level.
    bool above() const { return rows > 0 && T > level; }
};

/**
 * @brief The held set of every constellation of the memory against a float.
 *
 * @f$d_k = (x_s - x_{anchor})/\lambda - n_s@f$, @f$Q = H P H^\top / (\lambda_k \lambda_l)@f$ with the
 * float's full covariance; @f$T = d^\top Q^{-1} d@f$ (LDLT), the level from the chi-square with the
 * set's rows at 1 - @p alpha.
 *
 * @param m     The memory.
 * @param sm    The state manager (indices).
 * @param x     Float state.
 * @param P     Float covariance.
 * @param alpha Level.
 * @return One entry per constellation with rows, in constellation order.
 */
std::vector<HeldSetTest> heldMemoryTest(const HeldMemory& m, const StateManager& sm, const Eigen::VectorXd& x,
                                        const Eigen::MatrixXd& P, double alpha);

/**
 * @brief The position form: the fixed position against the float's, with the covariance of
 *        their difference under right integers.
 *
 * @f$q = \Delta^\top (P_{f} - P_{c})^{-1} \Delta@f$ over the position block, @f$\Delta = x_c - x_f@f$
 * (the difference of a float and its conditioning has covariance @f$P_f - P_c@f$).  Chi-square
 * with 3 degrees of freedom when the held set constrains the position fully; with fewer
 * independent rows @f$P_f - P_c@f$ is singular and the form is taken over its range (eigenvalues
 * above 1e-9 of the largest), chi-square with that rank.
 *
 * @param x_f     Float state.
 * @param P_f     Float covariance.
 * @param x_c     Conditioned state.
 * @param P_c     Conditioned covariance.
 * @param pos_idx Index of the first position state.
 * @return q; 0 when the difference covariance has no positive eigenvalue (no hold).
 */
double heldPositionForm(const Eigen::VectorXd& x_f, const Eigen::MatrixXd& P_f, const Eigen::VectorXd& x_c,
                        const Eigen::MatrixXd& P_c, int pos_idx);

/**
 * @brief The chi-square quantile at 1 - @p alpha with @p dof degrees of freedom.
 * @param dof   Degrees of freedom (at least 1).
 * @param alpha Level in (0, 1).
 * @return The quantile.
 */
double heldTestLevel(int dof, double alpha);

/**
 * @brief One row of the hold test's trace (@c closed_loop_held_test.csv): one constellation's
 *        held set at one epoch, or one entry test of a fix.
 */
struct HeldTestTraceRow {
    std::string event;           ///< "test" (the set before the search), "release", "entry", "entry_refused".
    char constellation{ 'G' };   ///< Constellation letter.
    int members{ 0 };            ///< Members of the constellation's memory (anchors included).
    int rows{ 0 };               ///< Rows of the set tested.
    double T{ 0.0 };             ///< The set's statistic.
    double level{ 0.0 };         ///< Its level.
    double pos_q{ 0.0 };         ///< The position form of the whole memory (test rows; 0 on entry rows).
    double worst_w{ 0.0 };       ///< The largest standardized difference of one pair, signed.
    std::string worst_sat;       ///< Its member.
    std::string worst_signal;    ///< Its signal.
};

/// The header line of @c closed_loop_held_test.csv (no newline).
std::string heldTestTraceHeader();

/**
 * @brief One line of @c closed_loop_held_test.csv (with the newline).
 * @param week GPS week.
 * @param tow  Seconds of week.
 * @param r    The row.
 * @return The line.
 */
std::string formatHeldTestTraceRow(int week, double tow, const HeldTestTraceRow& r);

/**
 * @brief Run counters of the detached hold and its test (the run-end line).
 *
 * Membership counts are (satellite, signal) members, anchors included, so that at run end
 * joined = left (restart + absent + emptied + release) + held at the end: the closure identity.
 */
struct DetachedHoldCounters {
    long long epochs{ 0 };              ///< Epochs with the output formed.
    long long epochs_any_held{ 0 };     ///< Of them, with a member in the memory.
    long long searches{ 0 };            ///< Searches run on the conditioned float.
    long long fixes_taken{ 0 };         ///< Searches whose fix was taken into the memory.
    long long joined{ 0 };              ///< Members added.
    long long changed{ 0 };             ///< Held members whose integer a later fix moved.
    long long islands{ 0 };             ///< Satellites held with each other but not with the anchor (not taken).
    long long left_restart{ 0 };        ///< Members whose ambiguity restarted.
    long long left_absent{ 0 };         ///< Members whose ambiguity left the state.
    long long left_emptied{ 0 };        ///< Anchors left alone in their group.
    long long left_release{ 0 };        ///< Members released by the test (act).
    long long rekeys{ 0 };              ///< Anchors replaced by a surviving member.
    long long test_evaluations{ 0 };    ///< Held sets tested (constellation-epochs).
    long long test_above{ 0 };          ///< Of them, above the level.
    long long crossings_1{ 0 };         ///< Runs of epochs above the level (one epoch suffices).
    long long crossings_10{ 0 };        ///< Runs that reached ten consecutive epochs above.
    long long releases{ 0 };            ///< Releases (act): a constellation's held set left the memory.
    long long entry_tests{ 0 };         ///< Fixes whose own set was tested.
    long long entry_above{ 0 };         ///< Of them, above the level (refused under act).
    long long after_same{ 0 };          ///< Releases whose satellites returned with the same integers.
    long long after_other{ 0 };         ///< Releases whose satellites returned with other integers.
    double minutes_without_hold{ 0.0 }; ///< Minutes from each release to the constellation's next member, summed.
};

}  // namespace GnssProcessor
