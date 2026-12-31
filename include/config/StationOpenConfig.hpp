#pragma once
/**
 * @file StationOpenConfig.hpp
 * @brief The earthquake response: the keys that open a group of stations' positions (@c network.station_open_*).
 *
 * A group of stations that move together (an earthquake) is opened: each station's position is released from the
 * 1 mm prior to the response's own sigma, so the move is absorbed by the stations that made it and not by the states
 * they share with the rest of the network.  Three routes (network/qc/StationOpen.hpp): A, a group at RAIM's station
 * prominence in the epoch that sees it, opened and the epoch solved again; B, the congruence screen run on demand at
 * route A's epoch and the next two, a station beyond A's set opened from the next epoch; C, a group named by the
 * screen's regular sweep, opened and its arcs restarted through the free-epoch latch (or, in the form
 * @c since_event, only those born since the event).  Held in its own header, behind a pointer in
 * @c NetworkConfig, so that a change to these keys recompiles the loader, the response and its tests, not every
 * reader of the network section.
 */
#include <nlohmann/json_fwd.hpp>

#include <memory>
#include <vector>

namespace GnssProcessor {

    /**
     * @brief Settings of the earthquake response (@c network.station_open_*).
     *
     * Off by default: nothing is read or written, and every output is unchanged to the byte.
     */
    struct NetworkStationOpenConfig {
        /// @c network.station_open_response (default false): the response, routes A, B and C.  Needs
        /// @c network.station_position_prior, @c network.raim_within_epoch and @c network.congruence_screen.
        bool response{ false };
        /// @c network.station_open_group_min (default 3): the stations a group needs, at RAIM's bar in one epoch
        /// (route A) or at the screen's bar in one sweep (route C), each past its first 600 s.  A station alone
        /// is never opened by the response (the station verdict takes it).  At least 2.
        int group_min{ 3 };
        /// @c network.station_open_prominence_bar (default 10): RAIM's station prominence at or over which a
        /// station counts toward route A's group; with @ref misfit_test only if its phases misfit.  Above 0.
        double prominence_bar{ 10.0 };
        /// @c network.station_open_screen_bar (default 10): the congruence screen's statistic at or over which a
        /// station is named by route B or is read by route C, whose group counts it only with the screen's
        /// estimate of its horizontal offset past 2 cm as well (the others at the bar are opened with a group
        /// that stands, their arcs not restarted).  Above 0.
        double screen_bar{ 10.0 };
        /// @c network.station_open_route_b_epochs (default 3): the epochs, route A's first, at which the screen is
        /// run on demand for route B.  At least 1.
        int route_b_epochs{ 3 };
        /// @c network.station_open_sigma_h_m (default 0.20): the opened sigma of the east and north offsets (m).
        double sigma_h_m{ 0.20 };
        /// @c network.station_open_sigma_u_m (default 0.20): the opened sigma of the up offset (m); 0 exactly when
        /// @c network.station_position_sigma_u_m is 0 (up held for every station).
        double sigma_u_m{ 0.20 };
        /// @c network.station_open_frame_floor (default 0.5): the share of the stations holding the coordinate
        /// frame that stays in it.  Beyond it the most prominent are opened and the rest refused.  In (0, 1).
        double frame_floor{ 0.5 };
        /// @c network.station_open_route_c_form (default "restart"): what route C does to the arcs of its group's
        /// members past the horizontal floor.  "restart": every arc enters the free-epoch latch at the opening's
        /// first epoch.  "since_event": only the arcs born since the event's epoch do, as at every other opening
        /// by routes B and C (network/qc/StationOpen.hpp).  Any other value refused.
        bool route_c_since_event{ false };
        /// @c network.station_open_route_c_scale (default false): route C's group is read against the sweep's own scale
        /// (network/qc/StationOpen.hpp, stationOpenSweepScale).  A group stands when enough of its members are at the
        /// screen's bar times that scale; it then opens the stations at the bar, as without the key.  Refused without
        /// @c network.station_open_move: where most stations of a small network move the scale rises with the earthquake
        /// and route C stays quiet, and route D is what opens the stations there.
        bool route_c_scale{ false };
        /// @c network.station_open_move (default false): route D.  A station whose displacement since the epoch before
        /// is read from the IF-TD slip test's values (network/slip/StationMove.hpp) is opened at that epoch, and its
        /// arcs are tested on what the move left: they keep their integers unless they slipped as well.  Needs
        /// @c network.station_open_response and @c network.cycle_slip.if_phase_td, and not with
        /// @c network.cycle_slip.if_phase_td_sat_centre true, which takes the station's part out of the values.
        bool move{ false };
        /// @c network.station_open_move_false_per_day (default 0.0288): the false openings a day accepted over the whole
        /// network, route D's one number.  An epoch's level is its share by time: 1e-5 at 30 s.  The misfit test of a
        /// station's phases (stationMisfitLevel, network/qc/Raim.hpp) takes its level from it too, with the response on
        /// or off.  Above 0.
        double move_false_per_day{ 0.0288 };
        /// @c network.station_open_move_block (default false): over a stop of the whole network the stations are also read
        /// together with their neighbours (network/slip/StationMoveBlock.hpp).  A group of neighbours that moved alike by more
        /// than 2 cm is found, and which side of the network is at rest; its stations go to route D as read, with the group's
        /// displacement.  A form for dense networks: a station counts only beside another of its group within 1,000 km.  Costs:
        /// an opened station loses held links for a while.  Limits: a station that moved alone is not read, a field that falls off
        /// with distance is read in part, and with broadcast clocks nothing under about 20 cm.  Needs
        /// @c network.station_open_move, @c network.ring_fix.network_stop_test_stations (the values over a stop) and
        /// @c network.cycle_slip.if_phase_td_wet_delay.  False: byte-identical.
        bool move_block{ false };
        /// @c network.station_open_move_field (default false): over a stop of the whole network the stations are also read as one
        /// smooth field of displacements (network/slip/StationMoveField.hpp): neighbours moved alike, each by its own amount, as an
        /// earthquake moves them.  A station shown to have moved by over 5 mm goes to route D as read, with its own displacement; such stations do not start route B's window.
        /// Where more stations are read as moved than @ref frame_floor lets leave, nobody is opened by it.
        /// Only in a dense network: most stations have three others within 600 km; else nothing is read.  Limits: everybody
        /// moved by 3 to 5 cm is not read, a move of 1 to 3 cm hardly, a station near the fault is left to route D.  Refused
        /// together with @ref move_block, whose needs it shares.  False: byte-identical.
        bool move_field{ false };
        /// @c network.station_open_field_place (default false): where the smooth field of @ref move_field reads a move and a large share of the
        /// stations is estimated to have moved, every station read is opened about its old place plus the field's estimate, at the estimate's
        /// stated sigma, and the frame's floor is not asked (network/slip/StationMovePlace.hpp).  Later the network's own shape is asked whether
        /// it fits the old places better; if so, the stations go back.  Under that share the field answers as without the key; at that share of the stations read alone it opens nobody.  Needs
        /// @ref move_field, refused with @ref move_block.  False: byte-identical.
        bool field_place{ false };
        /// @c network.station_open_field_place_share (default 0.40): the share of the network's stations, read or not, that has to be over the limit.  In (0, 1].
        double field_place_share{ 0.40 };
        /// @c network.station_open_field_place_sigmas (default 1.6): that limit across, in stated sigmas of the estimate.  Above 0.
        double field_place_sigmas{ 1.6 };
        /// @c network.station_open_field_place_judge_min (default 30, 45, 60): when the network's shape is asked, minutes after the return;
        /// at each the stations go back if the old places lead by the margin; only at the last do the given places stand for good.
        /// Ascending, above 0, at most 120 (an opening stands no longer).
        std::vector<double> field_place_judge_min{ 30.0, 45.0, 60.0 };
        /// @c network.station_open_field_place_judge_margin (default 0.50): by how much one set of places has to fit better, the difference
        /// of the two mean squares over the mean square that the estimates state.  Above 0.
        double field_place_judge_margin{ 0.50 };
        /// @c network.station_open_field_place_hold_one (default false): one station stays held at its old place, the one that the field estimates
        /// to have moved least in its stated sigmas, if it is under @ref field_place_sigmas.  False: nobody that was read is held.
        bool field_place_hold_one{ false };
        /// @c network.station_misfit_test (default false): a station that stands far from the others by RAIM's ratio is named
        /// only if its phase residuals are larger than their own stated noise allows (stationMisfitStands,
        /// network/qc/Raim.hpp).  Read by route A of this response and by the station verdict's first rule.  The ratio is over
        /// the spread of all stations' effects, which goes to nothing where nearly every row fits by itself: at the first epoch
        /// after a stop of the network it names 14 to 18 healthy stations of 53.  Needs @c network.station_open_response or
        /// @c network.station_verdict.  Not alone after a stop: it closes the false openings and with them loses an earthquake
        /// inside the stop, which @c network.ring_fix.network_stop_test_stations finds.  False: byte-identical.
        bool misfit_test{ false };

        /// @return True when the response is armed.
        bool armed() const { return response; }
    };

    /**
     * @brief Parse the earthquake response's keys (@c network.station_open_*).
     *
     * Refused (thrown): a group under 2, a bar not above 0, route B's epochs under 1, an opened sigma not above 0
     * (up: below 0), a frame floor outside (0, 1), a route C form other than "restart" and "since_event", route D
     * without the response, its false openings a day not above 0.  The interlocks with the position prior, the in-epoch
     * re-solve, the congruence screen and
     * the IF-TD slip test are checked by the caller, which has them loaded.
     *
     * @param json The whole configuration.
     * @return The settings (off without the keys); never null.
     */
    std::shared_ptr<const NetworkStationOpenConfig> loadNetworkStationOpenConfig(const nlohmann::json& json);

} // namespace GnssProcessor
