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
 * Where the field reads a move and a large share of the network's stations (@c network.station_open_field_place_share) is estimated to have
 * moved: a station counts when its displacement across is over a multiple of the estimate's stated sigma
 * (@c network.station_open_field_place_sigmas).  The share is of every station that would be opened, read or not: after a long stop few can be
 * read, and a false field over 17 of 44 had carried all 44 off.
 *
 * A reading that reaches the share among the stations read and not among all is wide and the network cannot confirm it.  It is no local move, and
 * it is not trusted: the field opens nobody at that stop, and the other routes answer as without the field.  Under the share among the stations
 * read as well the field answers as without the key, its stand-back at the frame's floor included.
 *
 * ## What it opens
 *
 * Every station that was read, the ones shown at rest too.  One that the field bears is opened about its old place plus the estimate, at the
 * estimate's stated sigma across and @ref kPlaceSigmaUpM up.  One that the field does not bear (read beside it, or alone) has no place given: it is opened
 * about its old place at the response's opened sigmas.  The frame's floor is not asked for these stations; for any other that route D opens
 * at the same epoch it holds on the stations that remain in the frame.
 *
 * A station with a carried position that has no reading (no record or no value at the first epoch after the stop, out of the field's reach, or too few
 * satellites for one) is opened like
 * one read alone: nobody knows whether it moved.  While it is not seen its opening begins anew, so that it finds itself open when it comes back.
 *
 * With @c network.station_open_field_place_hold_one one station stays held at its old place: of those that hold the frame the one whose
 * estimate across is the smallest in its stated sigmas, if it is under the limit above (@ref fieldPlaceLeastMoved).  One station strains
 * nothing; if it did move, it draws the network by its own error at the most.
 *
 * ## The judge
 *
 * A wrong reading has no floor behind it: a field read where nothing moved carries the whole network off.  The held integers keep the network's
 * own shape, though, and draw the stations back to it.  So some time after the return (@c network.station_open_field_place_judge_min) the network is asked which places its
 * shape fits better, the old ones or the given ones: the stations' distances across from either, the common part (the median) taken out, each at
 * most @ref kPlaceShapeCapM.  The two mean squares differ by a multiple of what the estimates state (two axes of the stated sigma); over the margin
 * (@c network.station_open_field_place_judge_margin) for the old places the stations go back, at whichever time.  A lead for the given places closes nothing before the last time: they
 * stand anyway, and a false field may still look right early (one led for the wrong side at 20 minutes and for the right one at 45).  At the last time the
 * judge says that they are kept, or that it is undecided.  Where the old places fit better every station with a given place goes back to its old one, at the prior's own sigmas.
 *
 * A give-back hands the whole frame back.  The frame's condition holds the mean of the stations in the frame, whatever they are: with the
 * given ones out, a few opened without a place would hold it alone.  Such a station passes the test for the frame at a stated sigma of
 * centimetres, since that sigma is the test's own tolerance, and goes on settling by as much; with its mean held, the whole network walks by
 * that amount instead (80 mm at one stop).
 *
 * A station that goes back takes its state with it.  Most of its links were given up at the opening, so its wet delay and its float
 * ambiguities were learned from nearly nothing, at a place that is not its own.  At one station of 357 the wet delay stood 93 mm off at a
 * stated 16, the floats up to two cycles at two tenths; it decided nine wrong integers and walked 14 cm in height.  So the place is known to the
 * prior's own sigma again, without its ties, the wet delay is erased, and every carried ambiguity that is not fixed begins anew, as after a
 * slip on each (@ref passAStationFloatArcs, event @c pos_restart, @c form=floats): new links wait until these have settled at the old place.
 * The same for the edge from which a satellite hangs alone in the phase datum's tree.  That satellite's phase bias was learned through
 * this station: carried on, it brought the wrong wet delay back within one epoch, and a neighbour had fixed a wrong link to it before the
 * give-back.  The cut gives the bias up, and the satellite hangs anew, from a held link where there is one.  The other edges stay, and so do
 * the held links, those decided since the return as well: of some 2,400 at ten give-backs of the simulator the one that was wrong was that neighbour's.
 *
 * So a station that could not be read goes back too.  It was opened only because of the field, and the judge has just said that nobody moved: it
 * stands at its old place again, at the sigma it was known to before the opening and the prior's own.  The ties of its loose position to its other
 * parameters go; those keep what they are worth without the position.  A station that was opened for a reason of its own (read beside the
 * field or alone, or by route D's reading of its own values), or that was still open from before the stop, leaves the frame with the others at the offset and variance it has, and
 * while one that went back is still settling (two hours at the most) nobody but those that went back enters the frame, by the test or by the limit.
 * Still open from before: a station that has been away since an earlier, true stop.  It carries millimetres about the place before that stop,
 * since an opening's looseness is added only when the station is used again, so that place is not one to go back to.
 *
 * A station that was read, but was still open from an earlier stop, had a place that was only half settled.  It goes back there with the others,
 * at the sigma that place had when it was opened anew (@ref stationPlaceKnownTo), not at the prior's own: it settles from there and enters the
 * frame by the test.
 *
 * A station that went back is to the station verdict's question as if it had never been opened (@ref stationCarriedPlace): it is read from its held
 * coordinate and may begin afresh there, unless its old place is itself one that an earlier move had carried away from that coordinate.
 *
 * Its minutes are minutes with data: a further stop (a step of more than @ref kPlaceStopS) defers the times still ahead, a restart's gap as well.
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
 * sigma; @c place, @c loose or @c unread), @c field_place_held (the one that stays), @c field_judge (each time asked: both numbers and what follows), @c field_place_back (each station that goes back; @c back, or @c back_unread for one that could not be read).  The way back into the frame is
 * the response's own (@c position_settled, @c frame_joined).  At a give-back @c field_place_rest names each station opened for a reason of its
 * own: it @c leaves the frame or @c waits outside it.
 *
 * Off (the default) nothing is read or written and every output is unchanged to the byte.
 */

#include "math/FieldRead.hpp"

#include <Eigen/Dense>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

struct GnssTime;
struct NetStation;
struct NetworkKnobs;
struct NetworkRunContext;
struct NetworkRunTraces;
struct StationMovePlace;
namespace net { struct StationPositionCarry; struct StationPositionOpening; }

/// The sigma up of a station opened about a given place (m).  The field reads the up too small by about a centimetre in the middle.
inline constexpr double kPlaceSigmaUpM = 0.020;

/// The most one station's distance counts in the network's shape (m): one far off does not decide for all.
inline constexpr double kPlaceShapeCapM = 0.05;

/// A step between epochs longer than this (s) is a stop to the judge: its times are minutes with data.
inline constexpr double kPlaceStopS = 300.0;

/// How many stations of a stop count as moved, and whether that is enough.
struct FieldPlaceCount {
    int  read{0};       ///< Stations read.
    int  all{0};        ///< Stations of the network at the stop, read or not: the share is of these.
    int  moved{0};      ///< Of them, over the limit.
    int  needed{0};     ///< How many it takes.
    int  needed_of_read{0};    ///< The same share of the stations read.
    bool acts{false};          ///< A field moved, and they are enough.
    bool unconfirmed{false};   ///< A field moved, they are enough of the stations read and not of the network: the field opens nobody.
};

/**
 * @brief Counts the stations that the field estimates to have moved.
 * @param r      The reading.
 * @param sigmas The limit across, in stated sigmas of the estimate.
 * @param share  The share of the network's stations that has to be over it.
 * @param all    The network's stations at the stop: those read and those with a carried position that could not be read.
 * @return The count.  A station without a stated sigma (beside the field or alone) is read and never counts as moved.
 */
FieldPlaceCount fieldPlaceCount(const FieldReading& r, double sigmas, double share, int all);

/**
 * @brief The station that stays held: the smallest estimate across in its stated sigmas.
 * @param r      The reading.
 * @param sigmas The limit over which a station counts as moved: one over it is not held.
 * @param may    Whether a station of the reading (its @c station) can be held: it holds the frame.
 * @return Its @c station; -1: none.
 */
int fieldPlaceLeastMoved(const FieldReading& r, double sigmas, const std::function<bool(int)>& may);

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
 *        One that could not be read keeps its offsets and the opened sigmas, and its record says so.
 *
 * The step is independent of everything carried, so the variances grow by the opening's (network/carry/StationPositionPrior.hpp) and the cross terms stay.
 * @param k     The knobs (whether the up is estimated).
 * @param pc    The station's position with its new opening; written.
 * @param place Its place; nothing is done for one that was read and has none.
 * @param open_known_m Where an earlier opening still stood when this one replaced it: how well the place was known then
 *                 (@ref stationPlaceKnownTo); absent otherwise.  A station that was read keeps it for a give-back.  One that could not be read
 *                 has no known place to go back to then, and its record says so (net::StationPositionGiven::sigma_across_m stays 0).
 */
void stationPlaceTake(const NetworkKnobs& k, net::StationPositionCarry& pc, const StationMovePlace& place,
                      const std::optional<std::array<double, 3>>& open_known_m);

/**
 * @brief How well a station's carried place is known at an epoch, before a new opening replaces the one that stands.
 * @param k       The knobs.
 * @param pc      The station's position with the opening that still stands.
 * @param station Its name.
 * @param now_s   The epoch (continuous GPS seconds).
 * @return The stated sigma of each axis (east, north, up; m), with the looseness of an opening that the station has not been used since; 0 where
 *         nothing is carried.
 */
std::array<double, 3> stationPlaceKnownTo(const NetworkKnobs& k, const net::StationPositionCarry& pc, const std::string& station, double now_s);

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

/// @return Whether an opening is the one a station went back to its old place with.
bool stationPlaceWentBack(const net::StationPositionOpening& o);

/**
 * @brief Whether a station that went back to its old place is still settling there: until none is, only those that went back enter the frame.
 * @param ctx      The run context.
 * @param stations The roster.
 * @param now_s    The epoch (continuous GPS seconds).
 * @return False without the key.
 */
bool networkStationPlaceSettlesBack(const NetworkRunContext& ctx, const std::vector<NetStation>& stations, double now_s);

/**
 * @brief The lines of the run's end (part of @ref networkStationOpenRunEnd); no-op without the key.
 * @param ctx      The run context.
 * @param stations The roster.
 * @param log      The run's log.
 */
void networkStationPlaceRunEnd(const NetworkRunContext& ctx, const std::vector<NetStation>& stations, const std::shared_ptr<spdlog::logger>& log);

}  // namespace GnssProcessor
