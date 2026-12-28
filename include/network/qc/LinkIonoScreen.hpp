#pragma once
/**
 * @file LinkIonoScreen.hpp
 * @brief The slant ionosphere of every link of one epoch against the surface of its neighbours: a link held at a
 *        wrong pair of whole numbers stands off by a whole step.
 *
 * Why: a pair of whole numbers can be wrong by a combination that leaves the ionosphere-free phase alone.  For
 * Galileo E1/E5a the pair (3, 4) moves it by 5.6 mm and the ionosphere by 0.565 m, so no phase residual of the
 * link shows it; the ionosphere of the neighbouring stations to the same satellite does.
 *
 * The model of one epoch and one satellite system, weighted by the squared sine of the elevation:
 *
 *   ionosphere(station, satellite) = level(satellite) + east(satellite) e + north(satellite) n + offset(station)
 *
 * with e and n the station's position in the plane that touches the Earth at the stations' centre, and the offset
 * the receiver's own part, one number per station and epoch.  Three freedoms are not determined: a level, an east
 * and a north slope common to all satellites can sit in the offsets as well.  A vanishing ridge takes them up and
 * moves no value the test reads; the degrees of freedom come from the rank of the fit, which leaves them out.
 *
 * The test, on this epoch alone:
 *   1. Every link is compared with the fit made without it, over a scale made without it: Student's t with
 *      n - p - 1 degrees of freedom (n links, p the rank of the fit).  The largest beyond the critical value leaves
 *      the fit, and the rest is read again.
 *   2. Each link that left is read once more against the links that stand.  It is NAMED only when zero is refused
 *      and a whole step of its pair (@ref linkIonoSteps) is not.  A link off the surface by no whole step is the
 *      ionosphere's own structure, and it stands.
 *
 * What is not tested, and why (each counted by its cause, @ref LinkIonoState): nothing below is a set number; each
 * follows from the fit having to exist without the link and to leave something over.
 *   - FewLinks:    the satellite's surface needs three other links;
 *   - LoneStation: the station's offset needs another link;
 *   - WideScale:   the critical value reaches half a step, so one value could pass for zero and for a step alike.
 *                  This is also what limits the reach: over a network whose stations are far apart a flat surface
 *                  leaves metres, and no link is tested;
 *   - NotTold:     with any one other link of its satellite or station let go, the link would no longer be refused:
 *                  the epoch does not say which of the two is wrong;
 *   - Split:       as many links of its station, or of its satellite, are named as stand: which half is right is not
 *                  known from one epoch.
 *
 * Plain values and free functions; no state between epochs.
 */

#include <Eigen/Dense>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace GnssProcessor {

/// Wide lanes a pair is read as being off by: one and two.
inline constexpr int kLinkIonoLanes = 2;

/// What the epoch says of a link.
enum class LinkIonoState : std::uint8_t {
    Stands,       ///< Tested, and not named.
    Named,        ///< Off its neighbours by a whole step of its pair.
    FewLinks,     ///< Not tested: three links or fewer on its satellite.
    LoneStation,  ///< Not tested: no other link at its station.
    WideScale,    ///< Not tested: the critical value reaches half a step.
    NotTold,      ///< Not named: with one other link let go it would no longer be refused, or the fit rests on it.
    Split,        ///< Not named: as many links of its station or satellite named as standing.
};
/// Number of states.
inline constexpr std::size_t kLinkIonoStateCount = 7;

/**
 * @brief The state's name, as events and the run-end lines print it.
 * @param s The state.
 * @return "stands", "named", "few_links", "lone_station", "wide_scale", "not_told" or "split".
 */
const char* linkIonoStateName(LinkIonoState s);

/// One link of the epoch, as the test reads it.
struct LinkIonoRow {
    int    station{0};          ///< Station index (into the positions given with the rows).
    int    sat{0};              ///< Satellite number, any numbering within the system.
    double iono_m{0.0};         ///< Slant ionosphere on the reference band (m), at the link's whole numbers.
    double elevation_deg{0.0};  ///< Elevation of the satellite at the station (degrees).
    int    steps{0};            ///< The link's list of steps (index into the lists given with the rows).
};

/// What the test read on one link.
struct LinkIonoReading {
    LinkIonoState state{LinkIonoState::Stands};   ///< The verdict.
    double        off_m{0.0};     ///< Its distance to the surface of the other links (m).
    double        sigma_m{0.0};   ///< The sigma of that distance (m), from this epoch's own scatter.
    double        step_m{0.0};    ///< Named: the whole step nearest to @c off_m (m, signed); else 0.
    /// WideScale only: zero is refused all the same, this whole step (m, signed) is not, and what else a named link has
    /// to pass holds as well.  The link is off, by a step the scatter cannot set apart from half of one.  Else 0.
    /// Counted with the named links of its station and satellite: 0 where as many are off as stand (Split).
    double        wide_step_m{0.0};
};

/// One epoch and system read.
struct LinkIonoScreen {
    std::vector<LinkIonoReading> links;   ///< One reading per row, in the rows' order.
    std::size_t refused{0};   ///< Links beyond the critical value at zero against the links that stand (named or not).
    double      nu{0.0};      ///< Degrees of freedom of the last scale.
    double      crit{0.0};    ///< Its critical value.
    double      scale_m{0.0}; ///< The scatter of the links that stand, at the zenith (m).
};

/**
 * @brief The move of a link's ionosphere when its pair is taken at other values of the two ambiguities.
 *
 * The geometry-free phase fixes (alpha2 - alpha1) ionosphere + lambda1 N1 - lambda2 N2, alpha the squared ratio of a
 * band's wavelength to the reference band's.  From the ambiguities f to N the ionosphere moves by
 * (lambda1 (f1 - N1) - lambda2 (f2 - N2)) / (alpha2 - alpha1), whatever the ionosphere is.
 *
 * @param lambda1    Wavelength of band 1 (m).
 * @param lambda2    Wavelength of band 2 (m), longer than band 1's.
 * @param lambda_ref Wavelength of the band the ionosphere is stated on (m).
 * @param d1         f1 - N1 (cycles).
 * @param d2         f2 - N2 (cycles).
 * @return The move (m).
 */
double linkIonoPairMove(double lambda1, double lambda2, double lambda_ref, double d1, double d2);

/**
 * @brief The steps of the ionosphere at which a pair can be wrong unseen: the wide lane off by one or two cycles
 *        (@ref kLinkIonoLanes) and band 1 rounded with it.
 *
 * With the wide lane off by w, the band-1 number that leaves the ionosphere-free phase alone is
 * x = w lambda2 / (a lambda1 - lambda2), a = (lambda2 / lambda1)^2.  The pair takes the whole number nearest to x; it can
 * take the one on the other side as well when the two distances differ by less than @p gate_frac, the fraction the
 * ring fix accepts.  Galileo E1/E5a: 0.565 and 1.131 m.  GPS L1/L2: 0.628, 0.711 and 1.338 m.
 *
 * @param lambda1    Wavelength of band 1 (m).
 * @param lambda2    Wavelength of band 2 (m).
 * @param lambda_ref Wavelength of the band the ionosphere is stated on (m).
 * @param gate_frac  The largest fraction of a cycle the decision accepts.
 * @return The sizes of the steps (m), increasing; empty when the wavelengths form no pair.
 */
std::vector<double> linkIonoSteps(double lambda1, double lambda2, double lambda_ref, double gate_frac);

/**
 * @brief The two-sided level of one link's test, from the refusals a day accepted over the whole network.
 *
 * The epoch takes its share of the day by the time it covers, and the share is divided among the links it tests, so
 * the rate is the same at every epoch interval and network size.
 *
 * @param false_per_day Refusals a day accepted with nothing wrong.
 * @param dt_s          Seconds since the epoch before (0 on the first: nothing is tested).
 * @param tests         Links tested at this epoch, over every system.
 * @return The level, in [0, 1].
 */
double linkIonoLevel(double false_per_day, double dt_s, std::size_t tests);

/**
 * @brief Reads one epoch of one satellite system.
 * @param rows  The links (one per station and satellite).
 * @param ecef  Station positions (m, Earth-fixed), indexed by @c LinkIonoRow::station.
 * @param steps Lists of steps (@ref linkIonoSteps), indexed by @c LinkIonoRow::steps; a link with an empty list is
 *              fitted and never named.
 * @param alpha The two-sided level of one test (@ref linkIonoLevel); at 0 or below nothing is read.
 * @return One reading per row.
 */
LinkIonoScreen linkIonoScreen(const std::vector<LinkIonoRow>& rows, const std::vector<Eigen::Vector3d>& ecef,
                              const std::vector<std::vector<double>>& steps, double alpha);

}  // namespace GnssProcessor
