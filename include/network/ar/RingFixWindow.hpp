#pragma once
/**
 * @file RingFixWindow.hpp
 * @brief The windowed residual monitor of held ring-fix links (network.ring_fix.window_monitor): measure only,
 *        nothing released, no product changed.
 *
 * For every held link with a post-fit ionosphere-free residual r(t) the monitor forms, each epoch:
 *   - the scaled sums S+(t) = max(0, S+(t-1) + r/s - d/s), S-(t) = max(0, S-(t-1) - r/s - d/s) with two class
 *     choices: the station class (the link's station, system and signal pair) and the network class (the station's
 *     receiver class, system and pair).  s is the robust scale (1.4826 times the MAD about the median) of the other
 *     links' residuals of the class over the trailing hour; the link's own residuals never enter it.  d is half the
 *     residual a one-cycle (1, 1) error leaves on a held link of the pair.  While any link of the class is in an
 *     episode of the form, each link's scale stays at its last value.  With fewer than kRingFixWindowMinOthers other
 *     links behind the class, the sums are not formed and the link-epoch is counted unscaled (no floor);
 *   - the fixed forms O2b, O1 and O2a (RingFixWindowForm) beside them (the 30 mm rule stays, in the decision step);
 *   - share_sta and share_sat: the share of the other held links at the station (and of the satellite at other
 *     stations) whose mean residual over at least 30 min of overlap with the hold reaches 4 mm.
 * An episode of a form opens at its first trip and closes at the first epoch at which the link is no held chord (a
 * release, a tree entry, or a tracking gap the hold outlives; the statistics start anew) or at a new hold of the link.
 *
 * The residual enters at the resolution of network_ring_fix.csv (five decimals of a metre), so an offline replay of
 * that trace reproduces every episode.  Sums start from zero before the hold's first row with a
 * residual; a held row without a residual leaves every statistic unchanged.
 *
 * The sign statistic (network.ring_fix.sign_release) is the monitor's second
 * part, run with that key alone: per held link the narrow-lane projection b of its two post-fit phase residuals (each
 * at five decimals of a metre, the resolution of network_pf_rows.csv), its trailing 30-minute mean within the hold
 * (kRingFixSignMinRows rows), the mean's elevation band (from the window's mean elevation), and z = mean / scale with
 * scale 1.4826 times the median |mean| of the other held links of the band over the trailing hour.  A hold whose run
 * of |z| past kRingFixSignZ reaches kRingFixSignEpochs consecutive held epochs opens one episode: on a hold decided at
 * network.ring_fix.sign_release_min_frac or more, on a link not marked physical, it sets the residual monitor's trip
 * with the sign as trigger, so the release step releases it at the next epoch (cause Monitor).
 */

#include "network/ar/RingFix.hpp"   // RingFixWindowMonitor, RingFixWindowForm, RingFixLinkId

#include <array>
#include <deque>
#include <string>
#include <tuple>
#include <vector>

namespace GnssProcessor {

struct NetworkRun;              // network/driver/Run.hpp
struct NetworkEpoch;            // network/driver/Epoch.hpp
struct RingFixDecideReadings;   // network/ar/RingFixDecide.hpp
struct RingFixDecideAudit;      // network/ar/RingFixDecide.hpp

/// One held link as the monitor reads it in an epoch (the residual forms).
struct RingFixWindowObs {
    RingFixLinkId id;           ///< The link.
    long long n1{0};            ///< Its held band-1 integer.
    long long n2{0};            ///< Its held band-2 integer.
    double hold_s{-1.0};        ///< Its decision time (decided_s): another value than the watched one is a new hold.
    double lambda1{0.0};        ///< Band-1 wavelength (m).
    double lambda2{0.0};        ///< Band-2 wavelength (m).
    bool   have_r{false};       ///< A residual was formed this epoch.
    double r{0.0};              ///< The residual at the trace's resolution (m).
};

/// An episode's edge.
struct RingFixWindowEdge {
    bool        open{true};     ///< True at the open, false at the close.
    RingFixWindowForm form{RingFixWindowForm::O2b};   ///< The form.
    RingFixLinkId id;           ///< The link.
    long long   n1{0};          ///< Its held band-1 integer.
    long long   n2{0};          ///< Its held band-2 integer.
    double      value{0.0};     ///< The statistic at the edge (scaled sums in scales, O2b in m-epochs, O1 in m, O2a in epochs).
    double      scale{0.0};     ///< The scaled forms: the scale used (m); 0 otherwise.
    int         scale_n{0};     ///< The scaled forms: the other links behind it.
    double      share_sta{-1.0};   ///< share_sta (-1: no neighbour with enough overlap).
    int         n_sta{0};       ///< The station neighbours with enough overlap.
    double      share_sat{-1.0};   ///< share_sat (-1: none).
    int         n_sat{0};       ///< The satellite neighbours with enough overlap.
    double      age_s{0.0};     ///< At the open: since the decision; at the close: the episode's length (s).
    const char* cause{""};      ///< At the close: "end" (no held chord this epoch) or "new_hold".
};

/// One held link-epoch's row of network_ring_fix_window.csv.
struct RingFixWindowRow {
    RingFixLinkId id;           ///< The link.
    bool   have_r{false};       ///< A residual was formed.
    double r{0.0};              ///< The residual used (m).
    bool   formed[2]{false, false};   ///< Per class choice: the sums were formed this epoch.
    double scale[2]{0.0, 0.0};  ///< Per class choice: the scale used (m).
    int    scale_n[2]{0, 0};    ///< Per class choice: the other links behind it.
    double s_plus[2]{0.0, 0.0}; ///< Per class choice: S+.
    double s_minus[2]{0.0, 0.0};   ///< Per class choice: S-.
    double o2b_plus{0.0};       ///< O2b S+ (m-epochs).
    double o2b_minus{0.0};      ///< O2b S- (m-epochs).
    bool   o1_valid{false};     ///< O1's window is inside the hold and covered.
    double o1_mean{0.0};        ///< O1's window mean (m).
    int    o2a_run{0};          ///< O2a's signed run (positive: positive residuals).
    double share_sta{-1.0};     ///< share_sta (-1: none).
    int    n_sta{0};            ///< Station neighbours with enough overlap.
    double share_sat{-1.0};     ///< share_sat (-1: none).
    int    n_sat{0};            ///< Satellite neighbours with enough overlap.
};

/**
 * @brief The receiver class of each roster station: its receiver type when at least kRingFixWindowMinOthers
 *        stations of the roster share it, otherwise its manufacturer (the type's first word); "unknown" when empty.
 * @param receiver_types Per roster station: the receiver type of its file header (trimmed).
 * @return Per roster station: its class.
 */
std::vector<std::string> ringFixWindowRxClasses(const std::vector<std::string>& receiver_types);

/**
 * @brief The residual at the resolution of network_ring_fix.csv (the value its five-decimal cell reads back as).
 * @param r_m The residual (m).
 * @return The value of fmt "{:.5f}" of @p r_m read back as a double.
 */
double ringFixWindowResolution(double r_m);

/**
 * @brief The reference d of a link: half of kRingFixWindowFootprintShare of the ionosphere-free footprint of a
 *        (1, 1) error on its pair, lambda1 lambda2 / (lambda1 + lambda2).
 * @param lambda1 Band-1 wavelength (m).
 * @param lambda2 Band-2 wavelength (m).
 * @return d (m).
 */
double ringFixWindowReference(double lambda1, double lambda2);

/**
 * @brief The robust scale of the class's trailing-hour residuals of the links other than @p own.
 * @param buf     The class's (time, link index, residual) entries.
 * @param members The class's link index -> entries in @p buf.
 * @param own     The tested link's index (its entries are skipped).
 * @param scale   Written: 1.4826 times the MAD about the median (m), when formed.
 * @param n       Written: the other links behind it.
 * @return True when at least kRingFixWindowMinOthers other links have entries and the MAD is above zero.
 */
bool ringFixWindowScale(const std::deque<std::tuple<double, int, double>>& buf, const std::map<int, int>& members,
                        int own, double& scale, int& n);

/**
 * @brief One epoch of the monitor over this epoch's held links.
 * @param W       The monitor's state. Written: the links' statistics, the class buffers, the counters.
 * @param held    This epoch's held links (the links held before this epoch's decisions), in the links' order.
 * @param now_s   The epoch (continuous GPS seconds).
 * @param dt_s    The epoch interval (s): O1's coverage and the shares' overlap count rows of it.
 * @param rows    Written when not null: one row per held link.
 * @return The episodes' edges of this epoch: the closes first, then the opens, each in the links' order.
 */
std::vector<RingFixWindowEdge> ringFixWindowStep(RingFixWindowMonitor& W, const std::vector<RingFixWindowObs>& held,
                                                 double now_s, double dt_s, std::vector<RingFixWindowRow>* rows);

/// One held link as the sign statistic reads it in an epoch.
struct RingFixSignObs {
    RingFixLinkId id;           ///< The link.
    long long n1{0};            ///< Its held band-1 integer.
    long long n2{0};            ///< Its held band-2 integer.
    double hold_s{-1.0};        ///< Its decision time (decided_s): another value than the watched one is a new hold.
    double frac{-1.0};          ///< Its decision fraction (read at a new hold only; -1: none).
    double sigma{-1.0};         ///< Its decision sigma_if (read at a new hold only; -1: none).
    bool   physical{false};     ///< Marked physical in this arc: an episode trips nothing.
    bool   have_b{false};       ///< Both bands' post-fit phase residuals were formed this epoch.
    double b_m{0.0};            ///< The narrow-lane projection b (m).
    double elev_deg{0.0};       ///< The line of sight's elevation (degrees), with b.
};

/// The sign statistic's reading of one held link in an epoch.
struct RingFixSignReading {
    RingFixLinkId id;           ///< The link.
    bool   formed{false};       ///< The trailing mean was formed.
    double mean_m{0.0};         ///< The trailing mean of b (m).
    double elev_deg{0.0};       ///< The window's mean elevation (degrees).
    bool   have_z{false};       ///< A band scale was behind the mean.
    double z{0.0};              ///< mean / scale.
    double scale_m{0.0};        ///< The scale (m).
    int    scale_n{0};          ///< The other links behind it.
    int    run{0};              ///< The run of |z| past the limit after this epoch.
};

/// An episode of the sign statistic (one per hold): the epoch its run reached kRingFixSignEpochs.
struct RingFixSignEpisode {
    RingFixLinkId id;           ///< The link.
    long long n1{0};            ///< Its held band-1 integer.
    long long n2{0};            ///< Its held band-2 integer.
    RingFixSignAction action{RingFixSignAction::Trip};   ///< What it did.
    double z{0.0};              ///< z at the episode.
    double mean_m{0.0};         ///< The trailing mean (m).
    double scale_m{0.0};        ///< The scale (m).
    int    scale_n{0};          ///< The other links behind it.
    double elev_deg{0.0};       ///< The window's mean elevation (degrees).
    double frac{-1.0};          ///< The hold's decision fraction.
    double sigma{-1.0};         ///< The hold's decision sigma_if.
    double age_s{0.0};          ///< Since the decision (s).
};

/**
 * @brief The narrow-lane projection of a held link's two post-fit phase residuals, b = (r1 - gamma r2) /
 *        (1 + gamma^2) with gamma = (lambda1 / lambda2)^2 (GPS L1/L2 0.6071, Galileo E1/E5a
 *        0.5576).
 * @param r1      Band-1 post-fit phase residual (m).
 * @param r2      Band-2 post-fit phase residual (m).
 * @param lambda1 Band-1 wavelength (m).
 * @param lambda2 Band-2 wavelength (m).
 * @return b (m, on band 1).
 */
double ringFixSignNarrowLane(double r1, double r2, double lambda1, double lambda2);

/**
 * @brief The elevation band of the sign statistic's null scale.
 * @param elev_deg The elevation (degrees).
 * @return 0 for [0, 20), 1 for [20, 35), 2 for [35, 50), 3 for [50, 90.1); -1 outside.
 */
int ringFixSignBand(double elev_deg);

/**
 * @brief The median of a multiset less a sub-multiset, both sorted (the null scale without the link's own entries).
 * @param all  Every entry, sorted ascending.
 * @param own  The entries to leave out, sorted ascending; each must be an entry of @p all.
 * @return The median of the rest (the mean of the two middle values for an even count); NaN when nothing is left.
 */
double ringFixSignMedianExcluding(const std::vector<double>& all, const std::vector<double>& own);

/**
 * @brief One epoch of the sign statistic over this epoch's held links.
 *
 * Per link: a new hold restarts its window and run; b (with its elevation) enters the window; rows at or before
 * now - kRingFixSignWindowS leave it; with kRingFixSignMinRows rows the mean of b and of the elevation are formed.
 * Then every formed mean enters its band's buffer as |mean| (entries at or before now - kRingFixSignScaleS leave), and
 * each formed link's scale is 1.4826 times the median of its band's entries less its own, when at least
 * kRingFixWindowMinOthers other links are behind them.  The run counts consecutive held epochs with |z| past
 * kRingFixSignZ (an epoch without z restarts it); its kRingFixSignEpochs-th epoch opens the hold's one episode.
 *
 * @param S         The statistic's state. Written: the links' windows and runs, the band buffers, the counters.
 * @param held      This epoch's held links, in the links' order.
 * @param now_s     The epoch (continuous GPS seconds).
 * @param min_frac  network.ring_fix.sign_release_min_frac: an episode of a hold decided under it trips nothing.
 * @param readings  Written when not null: one reading per held link.
 * @return The episodes of this epoch, in the links' order.
 */
std::vector<RingFixSignEpisode> ringFixSignStep(RingFixSignMonitor& S, const std::vector<RingFixSignObs>& held,
                                                double now_s, double min_frac,
                                                std::vector<RingFixSignReading>* readings);

/// The class scales of one held link's trailing mean of b (network.ring_fix.trace_sign; measure only).
struct RingFixSignClassScale {
    bool   formed[2]{false, false};   ///< Per choice (0 station class, 1 network receiver class): a scale was formed.
    double scale_m[2]{0.0, 0.0};      ///< Per choice: 1.4826 times the median |mean| of the other links (m).
    int    n[2]{0, 0};                ///< Per choice: the other links behind it.
};

/**
 * @brief One epoch of the sign statistic's class scales, for its trace: the robust scale of each formed trailing mean
 *        of b over the other held links of its station class and of its network receiver class.
 *
 * Run after ringFixSignStep in the same epoch with its readings.  Each class buffer drops entries at or before
 * now - kRingFixSignScaleS; every formed reading with a valid elevation band (the entries the band buffers take)
 * enters its two classes as |mean|; a link's scale per choice is kRingFixWindowMadToSigma times the median of its
 * class's entries less its own trailing-hour entries (RingFixSignLink::own), when at least kRingFixWindowMinOthers
 * other links are behind them.  No floor.  Reads and writes only the class buffers: the release is unchanged.
 *
 * @param S         The statistic's state (after ringFixSignStep of this epoch). Written: cls_buf, cls_members.
 * @param readings  This epoch's readings from ringFixSignStep, in its order.
 * @param keys      Per reading: its station-class key and its network-receiver-class key.
 * @param now_s     The epoch (continuous GPS seconds).
 * @return One entry per reading, in its order (nothing formed for a reading without a mean).
 */
std::vector<RingFixSignClassScale> ringFixSignClassStep(RingFixSignMonitor& S,
                                                        const std::vector<RingFixSignReading>& readings,
                                                        const std::vector<std::array<std::string, 2>>& keys,
                                                        double now_s);

/**
 * @brief The monitor's seam in the decide epoch (after the audit, before the decisions): reads the held links and
 *        their residuals, runs ringFixWindowStep, writes network_ring_fix_window.csv and the RINGFIX window_open /
 *        window_close events (network.ring_fix.window_monitor); before them runs ringFixSignStep, sets the residual
 *        monitor's trip of each episode that trips, writes the RINGFIX sign_open events (network.ring_fix.sign_release)
 *        and network_ring_fix_sign.csv (network.ring_fix.trace_sign).  Returns at once with the first two keys off.
 * @param run      The run. Written: run.ctx.carry.ring_fix->window, the links' monitor trips (the sign), run.traces.
 *                 Read: the ring fix's links, run.setup.stations.
 * @param ep       The epoch: ep.se.time, ep.clock.
 * @param readings This epoch's chord readings (the residuals).
 * @param audit    This epoch's audit (held_before: the links held before this epoch's decisions).
 */
void networkRingFixWindowMonitor(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings,
                                 const RingFixDecideAudit& audit);

}  // namespace GnssProcessor
