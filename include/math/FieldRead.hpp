#pragma once
/**
 * @file FieldRead.hpp
 * @brief How the stations of a dense network moved during a stop, where neighbours moved alike but not by the same amount.
 *
 * An earthquake moves the ground by an amount that falls off with distance and turns about the fault.  A search for sets that
 * moved by one displacement (math/PatchScan.hpp) reads such a field in part.  Here every station has a displacement of its own,
 * and stations near each other have nearly the same one.
 *
 * ## The model
 *
 * What the values of the stop (math/PatchModel.hpp) show of a station is the sum of
 *   - **the field**: normal, with a size s across (half of it up) and the correlation exp(-distance / L).  Six sizes from 1 to 32 cm
 *     and five lengths L from 50 to 800 km are each weighed by their evidence;
 *   - **the network's own place**: one displacement common to all, which the satellites know to 8 mm across and 16 mm up after an
 *     hour (216 quiet sides of real stops stand within 6 mm in half and 27 mm at most).  Without it a quiet stop opened 13 stations;
 *   - **a station alone**: at a price a station that no answer bears gets a displacement of its own.
 *
 * Every answer is one linear solve: with K the covariance of that sum and (a, B) the averaged model, the evidence beside
 * "everybody at rest" is a' (K^-1 + B)^-1 a / 2 - ln det(1 + B K) / 2.  Nothing is searched but the stations alone, one after the other.
 *
 * ## The rule
 *
 * 1. **Dense.**  Only stations with @ref kFieldNear others within @ref kFieldReachM are read, and only where they are most of the
 *    network and @ref kFieldStations or more (@ref fieldNetwork).  Between stations 2,000 km apart there is nothing smooth to read, and
 *    their satellites' parts differ: there the form opened 84 of 4,730 stations at rest.
 * 2. **The field** has to be worth ln(1 / level) more than "everybody at rest".
 * 3. **The price** of a station alone is ln(N / level), and there are at most @ref kFieldAlone of them.
 * 4. **The satellites.**  With parts spread by over @ref kFieldPartSpreadM nothing is read.
 * 5. **Moved** is a station whose displacement in the field is shown to be over @ref kFieldToleranceM, by 3.09 sigma.  A station alone is
 *    not read here (one station by itself is route D's) unless two of its three nearest neighbours moved and its own displacement is
 *    not far above theirs: then it is a part of the field that the field does not bear, and it goes with its own displacement.
 * 6. **At rest** is a station shown to stand within @ref kPatchToleranceM of its place.  Between the two nothing is said.
 *
 * ## What it does not see
 *
 * Everybody moved by 3 to 5 cm: it looks like the satellites' own error.  A station close to the fault, which stands far above its
 * neighbours.  A move of 1 to 3 cm.
 */

#include "math/PatchModel.hpp"

#include <Eigen/Dense>

#include <cstdint>
#include <vector>

namespace GnssProcessor {

/// A station is read with this many others ...
inline constexpr int kFieldNear = 3;
/// ... within this distance (m).  Of 8 stations drawn from a network of 45 across Oregon, the thinnest the form was tried on, the
/// third neighbour is at most 591 km away.
inline constexpr double kFieldReachM = 6.0e5;
/// The fewest stations read, and the least share of the network they are.
inline constexpr int    kFieldStations = 8;
inline constexpr double kFieldDenseShare = 0.75;

/// A displacement under this is not asked about (m).
inline constexpr double kFieldToleranceM = 0.005;
/// Satellites' parts spread by more than this (m) leave nothing to read.
inline constexpr double kFieldPartSpreadM = 0.10;
/// Most stations that stand alone.
inline constexpr int kFieldAlone = 6;

/// What a stop was found to be.
enum class FieldVerdict : std::uint8_t {
    Moved,       ///< A field moved stations.
    Nothing,     ///< No field is worth its price.
    Satellites,  ///< The satellites' parts are too large.
    NotDense,    ///< Too few stations have others near by: not read.
    NoValues,    ///< No arc has a value over the stop: nothing to read.
};

/// @return The verdict's name for the events.
const char* fieldVerdictName(FieldVerdict v);

/// What a station was found to be, where a field moved.
enum class FieldStationVerdict : std::uint8_t {
    Moved,       ///< Its displacement in the field is over the tolerance.
    MovedBeside, ///< The field does not bear it, and its neighbours moved: it moved by its own displacement.
    AtRest,      ///< It stands at its place.
    Between,     ///< Neither is shown.
    Alone,       ///< The field does not bear it, and its neighbours do not say that it is a part of it.
};

/// @return The verdict's name for the events.
const char* fieldStationVerdictName(FieldStationVerdict v);

/// One station that was read.
struct FieldStationRead {
    int                 station{-1};
    FieldStationVerdict verdict{FieldStationVerdict::Between};
    Eigen::Vector3d     move{Eigen::Vector3d::Zero()};   ///< East, north, up (m): the field's; of a station alone its own.
    double              sigma_across_m{0.0};             ///< The larger sigma of the field's across; 0 for a station alone.
    /// -log10 of the chance that its displacement is under the tolerance; of a station alone what its own is worth, in powers of ten.
    double              evidence{0.0};
    double              needed{0.0};                     ///< What @c evidence has to reach.

    /// @return Whether it goes to route D.
    bool moved() const { return verdict == FieldStationVerdict::Moved || verdict == FieldStationVerdict::MovedBeside; }
};

/// What was read of a stop.
struct FieldReading {
    FieldVerdict verdict{FieldVerdict::NotDense};
    int    stations{0};          ///< Stations that took part.
    int    arcs{0};              ///< Their arcs.
    int    in_reach{0};          ///< Stations with others near by.
    int    out_of_reach{0};      ///< Those without: left out.
    double gain{0.0};            ///< What the best field is worth over "everybody at rest" (ln).
    double needed{0.0};          ///< What it has to be worth.
    double size_m{0.0};          ///< The best field's size across (one sigma).
    double length_m{0.0};        ///< ... and its length.
    double part_spread_m{0.0};   ///< The spread of the satellites' parts.
    std::vector<FieldStationRead> read;   ///< Every station that took part, where a field moved; else empty.
};

/// Which stations of a network have others near by.
struct FieldNetwork {
    PatchSet in_reach;        ///< One entry a station: 1 where it has.
    int      count{0};        ///< How many.
    bool     dense{false};    ///< Enough of them: these are read.
};

/**
 * @brief The stations of a network that have others near by, for the field's reading.
 *
 * A station with fewer than @ref kFieldNear others within @ref kFieldReachM is left out, and the rest are asked again until nobody goes.
 * @param position The stations, Earth-fixed (m).
 * @return The stations left, and whether they are enough: @ref kFieldStations of them, and @ref kFieldDenseShare of the network.
 */
FieldNetwork fieldNetwork(const std::vector<Eigen::Vector3d>& position);

/// One answer: what a field of one size and length is worth, and the displacements it gives.
struct FieldAnswer {
    double evidence{0.0};              ///< ln of the values' likelihood over that with every displacement known to be zero; the stations alone paid.
    Eigen::MatrixXd  field;            ///< The field's displacements (stations that count x 3; m).
    Eigen::MatrixXd  total;            ///< ... with the network's own place and those of the stations alone.
    std::vector<Eigen::Matrix3d> covariance;   ///< Of the field's, each station's (m^2); empty for size 0.
    std::vector<int> alone;            ///< The stations alone, by place among those that count.
};

/**
 * @brief One answer over an averaged model (@ref patchAverage).
 * @param m        The model.
 * @param length_s The stop's length (s).
 * @param size_m   The field's size across; 0: everybody at rest.
 * @param length_m Its length.
 * @param price    What a station alone costs (ln).
 * @return The answer.
 */
FieldAnswer fieldAnswer(const PatchModel& m, double length_s, double size_m, double length_m, double price);

/**
 * @brief Reads a stop.
 * @param in      The values.
 * @param level   The chance of a wrong answer accepted at each step (above 0, below 1).
 * @param threads Threads for the answers, which do not depend on it (1 or more).
 * @return The verdict and, where a field moved, every station that took part.
 */
FieldReading fieldRead(const PatchInput& in, double level, int threads = 1);

}  // namespace GnssProcessor
