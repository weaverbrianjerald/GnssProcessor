#pragma once
/**
 * @file RingFixWideLaneWindows.hpp
 * @brief The window test of a ring-fix decision's wide lane (network.ring_fix.wl_window_test): the wide lane's variance
 *        read from the link's own arc, in place of the code's formal sigma.
 *
 * The slant ionosphere is free at every epoch, so only the code measures a link's wide lane: the network's wide-lane
 * float is the weighted mean, since the ambiguities were born, of the lanes the single epochs give, and its formal
 * sigma counts every epoch as new.  Code errors at low elevation last for tens of minutes.  A mean over the first
 * half hour can then stand a whole lane off at a formal sigma of a tenth of a lane, and the odds formed with that
 * sigma promise a million to one.  A wrong lane of Galileo E1/E5a leaves 0.05 cycle in the ionosphere-free row, which
 * no test of the phase sees.
 *
 * The test reads the variance of the mean from the arc itself: the spread of the means of kRingFixWlWindows windows of
 * equal length (batch means), with one degree of freedom less than windows.  The pairs of integers near the float are
 * scored by the ionosphere-free row (Gaussian, its formal sigma) and by the wide lane (Student's t with the windows'
 * variance) together, and the decision's own pair passes when it beats every other one by the odds asked for.  The
 * frequencies then decide where the test bites: a wrong lane of GPS L1/L2 leaves half a cycle in the ionosphere-free
 * row, so a GPS decision is hardly ever touched.
 *
 * Pure functions and the running sums of one link; the state and the counters are in network/ar/RingFix.hpp.
 */

#include <cstdint>
#include <string>
#include <vector>

namespace GnssProcessor {

/// What the window test does (network.ring_fix.wl_window_test).
enum class RingFixWlWindowMode : std::uint8_t {
    Off,     ///< Not formed.
    Count,   ///< Formed and counted beside the decision; nothing changes.
    Refuse,  ///< A decision it does not pass is refused (cause wl_window) and asked again at the next epoch.
};

/**
 * @brief The name of a mode ("off", "count", "refuse").
 * @param m The mode.
 * @return Its name as a static string; "?" for a value outside the enum.
 */
const char* ringFixWlWindowModeName(RingFixWlWindowMode m);

/// Windows of the arc.  Five keep the odds near their promise on observed days: more windows see less of an error
/// that lasts, fewer ask for a much longer arc.
inline constexpr int kRingFixWlWindows = 5;
/// Epochs a window needs: an arc with fewer than kRingFixWlWindows times this many is too young and never passes.
inline constexpr int kRingFixWlWindowMinEpochs = 2;
/// Pairs of sums a link keeps (even).  Every epoch stands alone for the first 128, about an hour at 30 s, in which
/// nearly all decisions fall; after that neighbouring sums are merged two by two.
inline constexpr int kRingFixWlSums = 128;
/// Lanes on each side of the float's nearest one that compete with the decision's pair.
inline constexpr int kRingFixWlLanesAside = 4;

/// The wide lane one epoch's two codes give a link by themselves.
struct RingFixWlEpoch {
    bool   ok{false};     ///< Both codes were in the solve with a positive weight and a finite residual.
    double lane{0.0};     ///< f1 - f2 less the lanes the two code residuals ask for (cycles).
    double weight{0.0};   ///< Its information under the code rows' own weights (1/cycles^2).
};

/**
 * @brief One epoch's own wide lane of a link.
 *
 * The phases fix a link with known geometry up to the level of its slant ionosphere.  With g = (lambda2 / lambda1)^2
 * the two code residuals move that level by d = (w1 v1 + g w2 v2) / (w1 + g^2 w2) metres on band 1, which is
 * c = g / lambda2 - 1 / lambda1 cycles of wide lane a metre.  The lane is f1 - f2 - c d, its weight
 * (w1 + g^2 w2) / c^2.
 *
 * @param f1      Band-1 float (cycles).
 * @param f2      Band-2 float (cycles).
 * @param lambda1 Band-1 wavelength (m).
 * @param lambda2 Band-2 wavelength (m), longer than band 1's.
 * @param v1      Post-fit residual, observed minus computed, of the band-1 code (m).
 * @param w1      Its weight (1/m^2).
 * @param v2      Post-fit residual of the band-2 code (m).
 * @param w2      Its weight (1/m^2).
 * @return The lane; @c ok false for a non-finite input, a weight not above zero or wavelengths that do not order.
 */
RingFixWlEpoch ringFixWlEpoch(double f1, double f2, double lambda1, double lambda2, double v1, double w1, double v2,
                              double w2);

/// The running sums of one link's arc: weight and weight times lane over runs of @ref per epochs.
struct RingFixWlSums {
    std::vector<double> w;    ///< Weight of each run (1/cycles^2); empty until the first epoch.
    std::vector<double> wx;   ///< Weight times lane of each run (1/cycles).
    int    per{1};            ///< Epochs a run holds.
    int    n{0};              ///< Epochs entered.
    double since_s{-1.0};     ///< The first of them (continuous GPS seconds; -1: none).

    /// True when no epoch has entered.
    bool empty() const { return n == 0; }

    /// Forgets the arc and gives its memory back.
    void clear();

    /**
     * @brief Enters one epoch and shifts the earlier ones so that the weighted mean is the network's float.
     *
     * What the epoch's code does not explain of the float's change is a move of the frame (another tree, a cut) or the
     * share of the other unknowns.  The epoch itself is already in the new frame, so the earlier epochs move and it
     * does not.  The test then has the same centre as the decision's gate, and a whole-cycle move of the frame leaves
     * the windows' spread as it was.  The first epoch takes the float as it stands.
     *
     * @param e     The epoch's own lane (its @c ok true).
     * @param mean  The network's wide-lane float f1 - f2 at the epoch (cycles).
     * @param now_s The epoch (continuous GPS seconds).
     * @return The shift applied to the earlier epochs (cycles; 0 for the first).
     */
    double add(const RingFixWlEpoch& e, double mean, double now_s);

    /**
     * @brief The variance of the weighted mean from windows of equal length, their edges on the nearest run's edge.
     * @param windows Number of windows (at least 2).
     * @return The variance (cycles^2); infinity when a window would hold fewer than kRingFixWlWindowMinEpochs epochs.
     */
    double varianceOfMean(int windows) const;
};

/// What the window test says about one decision.
struct RingFixWlVerdict {
    bool   formed{false};    ///< The windows could be read (the arc is old enough).
    bool   pass{false};      ///< The decision's pair beats every other one by the odds asked for.
    int    epochs{0};        ///< Epochs in the arc's sums.
    double sigma{0.0};       ///< The wide lane's sigma from the windows (cycles; 0 when not formed).
    double log_odds{0.0};    ///< ln of the odds of the decision's pair against the best other one (0 when not formed).
};

/**
 * @brief A verdict in the words of the RINGFIX events: "pass", "fail" or "young", with the sigma and the odds.
 * @param v The verdict.
 * @return "pass:<sigma>:<log odds>", "fail:<sigma>:<log odds>", or "young" for an arc too short to be read.
 */
std::string ringFixWlVerdictText(const RingFixWlVerdict& v);

/**
 * @brief The window test of a decision's pair of integers.
 *
 * Every pair (z, n) near the float scores -(n_if(z) - n)^2 / (2 sigma_if^2) - (k / 2) ln(1 + (w - z)^2 / ((k - 1) V))
 * with k windows, V their variance of the mean, w = f1 - f2 and n_if(z) the ionosphere-free row with the wide lane z.
 *
 * @param s            The link's sums.
 * @param f1           Band-1 float (cycles).
 * @param f2           Band-2 float (cycles).
 * @param lambda1      Band-1 wavelength (m).
 * @param lambda2      Band-2 wavelength (m), longer than band 1's.
 * @param sigma_if     Sigma of the ionosphere-free row the decision uses (cycles of band 1).
 * @param wl           The decision's wide lane.
 * @param n1           The decision's band-1 integer.
 * @param min_log_odds The odds asked for, as a natural logarithm.
 * @return The verdict; an arc too young to be read never passes.
 */
RingFixWlVerdict ringFixWlWindowTest(const RingFixWlSums& s, double f1, double f2, double lambda1, double lambda2,
                                     double sigma_if, long long wl, long long n1, double min_log_odds);

}  // namespace GnssProcessor
