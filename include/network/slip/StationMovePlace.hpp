#pragma once
/**
 * @file StationMovePlace.hpp
 * @brief Where a stop of the network moved most stations: each is opened about its new place, and the network is asked later whether
 *        the reading was right (@c network.station_open_field_place).
 *
 * The smooth field read over a stop (network/slip/StationMoveField.hpp) names the stations that it shows to have moved.  Where they are
 * more than the frame's floor lets leave, none is opened: the moved stations stay held at their old places at a millimetre, pull against
 * the ones at rest, and wrong integers follow.  The harm comes from the stations that are kept, not from the number that leaves.  So here
 * nobody is kept.
 *
 * ## When it acts
 *
 * Where the field reads a move and a large share of the stations read (@c network.station_open_field_place_share) is estimated to have
 * moved: a station counts when its displacement across is over a multiple of the estimate's stated sigma
 * (@c network.station_open_field_place_sigmas).  Under that share the field answers as without the key, its stand-back at the frame's floor included.
 *
 * ## What it opens
 *
 * Every station that was read, the ones shown at rest too.  One that the field bears is opened about its old place plus the estimate, at the
 * estimate's stated sigma across and @ref kPlaceSigmaUpM up.  One that the field does not bear (read beside it, or alone) has no place given: it is opened
 * about its old place at the response's opened sigmas.  The frame's floor is not asked for these stations; for any other that route D opens
 * at the same epoch it holds on the stations that remain in the frame.
 *
 * ## The judge
 *
 * A wrong reading has no floor behind it: a field read where nothing moved carries the whole network off.  The held integers keep the network's
 * own shape, though, and draw the stations back to it.  So some time after the return (@c network.station_open_field_place_judge_min) the network is asked which places its
 * shape fits better, the old ones or the given ones: the stations' distances across from either, the common part (the median) taken out, each at
 * most @ref kPlaceShapeCapM.  The two mean squares differ by a multiple of what the estimates state (two axes of the stated sigma); over the margin
 * (@c network.station_open_field_place_judge_margin) either way the judge has decided, else it asks again at its next time.  At the last one without a decision the given places
 * stand and an event says so.  Where the old places fit better every station with a given place goes back to its old one, at the prior's own sigmas.
 * One opened without a place stands about its old place already and is left to settle.
 *
 * It cannot see a false reading that is one shift common to all stations, nor one on top of a true move.
 *
 * ## State and edges
 *
 * What the judge needs stands in the station's own opening (net::StationPositionGiven), so it ends with the opening: a station opened again by another
 * event, re-born, or taken out by the station verdict takes no part.  It is written into the saved state with the opening
 * (network/state/StationPositionMemory.hpp): a restart between the return and the decision keeps it.
 *
 * Events, all under STATION_OPEN: @c field_place (the count at each stop with a field, whether it acts), @c field_place_open (each station's place and
 * sigma), @c field_judge (each time asked: both numbers and what follows), @c field_place_back (each station that goes back).  The way back into the frame is
 * the response's own (@c position_settled, @c frame_joined).
 *
 * Off (the default) nothing is read or written and every output is unchanged to the byte.
 */

#include "math/FieldRead.hpp"

#include <Eigen/Dense>

#include <cstdint>
#include <memory>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

struct GnssTime;
struct NetStation;
struct NetworkKnobs;
struct NetworkRunContext;
struct NetworkRunTraces;
struct StationMovePlace;
namespace net { struct StationPositionCarry; }

/// The sigma up of a station opened about a given place (m).  The field reads the up too small by about a centimetre in the middle.
inline constexpr double kPlaceSigmaUpM = 0.020;

/// The most one station's distance counts in the network's shape (m): one far off does not decide for all.
inline constexpr double kPlaceShapeCapM = 0.05;

/// How many stations of a stop count as moved, and whether that is enough.
struct FieldPlaceCount {
    int  read{0};       ///< Stations read.
    int  moved{0};      ///< Of them, over the limit.
    int  needed{0};     ///< How many it takes.
    bool acts{false};   ///< A field moved, and they are enough.
};

/**
 * @brief Counts the stations that the field estimates to have moved.
 * @param r      The reading.
 * @param sigmas The limit across, in stated sigmas of the estimate.
 * @param share  The share of the stations read that has to be over it.
 * @return The count.  A station without a stated sigma (beside the field or alone) is read and never counts as moved.
 */
FieldPlaceCount fieldPlaceCount(const FieldReading& r, double sigmas, double share);

/// @return The place given to one station that was read: unknown for one that the field does not bear.
StationMovePlace fieldPlaceOf(const FieldStationRead& s);

/// How well a set of stations fits a set of places.
struct PlaceShape {
    double          rms_m{0.0};                       ///< Across, the common part out.
    Eigen::Vector2d common{Eigen::Vector2d::Zero()};  ///< The common part (east, north; m).
};

/**
 * @brief The network's shape about a set of places.
 * @param off Each station's distance from its place (east, north; m).
 * @return The rms and the common part; zero without a station.
 */
PlaceShape placeShape(const std::vector<Eigen::Vector2d>& off);

/// What the judge says.
enum class PlaceVerdict : std::uint8_t {
    Undecided,   ///< Neither set of places fits better by the margin.
    Given,       ///< The given places do: they stand.
    Old,         ///< The old places do: the reading was wrong.
};

/// The judge's answer with its numbers.
struct PlaceJudgement {
    PlaceVerdict verdict{PlaceVerdict::Undecided};
    PlaceShape   old_places, given_places;
    double       noise_m{0.0};   ///< What the estimates state (rms of two axes).
    double       lead{0.0};      ///< (given^2 - old^2) / noise^2: above 0 the old places fit better.
};

/**
 * @brief Which of two sets of places the network's shape fits better.
 * @param from_old   Each station's distance from its old place (east, north; m).
 * @param from_given ... from its given place, in the same order.
 * @param sigma_m    ... the stated sigma of its estimate, one axis (m).
 * @param margin     The least lead that decides, either way.
 * @return The judgement; undecided with fewer than @ref kFieldStations stations.
 */
PlaceJudgement placeJudge(const std::vector<Eigen::Vector2d>& from_old, const std::vector<Eigen::Vector2d>& from_given,
                          const std::vector<double>& sigma_m, double margin);

/**
 * @brief Puts a station that is being opened about its given place: the opening's sigmas and record, and the carried offsets moved by the estimate.
 *
 * The step is independent of everything carried, so the variances grow by the opening's (network/carry/StationPositionPrior.hpp) and the cross terms stay.
 * @param k     The knobs (whether the up is estimated).
 * @param pc    The station's position with its new opening; written.
 * @param place Its place; nothing is done when it is not known.
 */
void stationPlaceTake(const NetworkKnobs& k, net::StationPositionCarry& pc, const StationMovePlace& place);

/**
 * @brief Ends the judge's question about an earlier reading, because a new one takes its place.
 * @param ctx      The run context (the station table, the counters: written).
 * @param stations The roster.
 * @param traces   The event trace.
 * @param time     The epoch's time.
 */
void networkStationPlaceOvertake(NetworkRunContext& ctx, const std::vector<NetStation>& stations, NetworkRunTraces& traces, const GnssTime& time);

/**
 * @brief The judge, at the first epoch from each of its times on.  In PASS A, before the epoch's block reads the carried positions.
 * @param ctx      The run context (the station table, the counters: written).
 * @param stations The roster.
 * @param traces   The event trace.
 * @param time     The epoch's time.
 * @param now_s    The epoch (continuous GPS seconds).
 */
void networkStationPlaceJudge(NetworkRunContext& ctx, const std::vector<NetStation>& stations, NetworkRunTraces& traces, const GnssTime& time,
                              double now_s);

/**
 * @brief The lines of the run's end (part of @ref networkStationOpenRunEnd); no-op without the key.
 * @param ctx      The run context.
 * @param stations The roster.
 * @param log      The run's log.
 */
void networkStationPlaceRunEnd(const NetworkRunContext& ctx, const std::vector<NetStation>& stations, const std::shared_ptr<spdlog::logger>& log);

}  // namespace GnssProcessor
