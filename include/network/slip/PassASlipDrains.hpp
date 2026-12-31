#pragma once
/**
 * @file PassASlipDrains.hpp
 * @brief The serial slip tests and responses of PASS A as named stages: the MW refloat with the datum re-reference
 *        queues, the IF-phase driver, the satellites' steps and the clock anchor's release, the arc-scoped GF jump,
 *        the three-carrier test, the wind-up restart, the gap re-entry pair, the injected free_epoch response, the
 *        earthquake response (a station's own move, the latch of routes B and C) and the simulation's slip mask.
 *
 * A stage calls its seam (SlipQc.hpp, GfArcJump.hpp, ThreeCarrier.hpp, SatelliteStep.hpp, StationMove.hpp; the slip
 * mask and the station latch are written here) and says why it sits at its place in the epoch. The bridge pends, the
 * re-level state pointer and the common-band pointer are the values the drains share; they are explicit parameters.
 * Called by `Application::networkPassASlipScan_`, in the order of its body and not of this file.
 */

#include "network/qc/StationOpen.hpp"         // StationOpenDecision
#include "network/slip/PassASlipScan.hpp"
#include "network/slip/SatelliteStep.hpp"
#include "network/slip/StationMove.hpp"

#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace GnssProcessor {

/**
 * @brief MW-detect / LLI refloat drain with the datum re-reference queues and the bridge
 *        pends it works on. Returns the epoch's bridge pends, which the later drains keep
 *        filling and the driver writes back.
 *
 * @param v               The PASS A view of the epoch.  The drain writes through it to the stations
 *                        (pending-reseed marks), the slipped-ambiguity set and the slip-QC channel.
 * @param mw_carry_warm   True when a wide-lane step may refloat the carry; false (a cold carry, or the
 *                        first epochs after a warm resume) makes that answer diagnostic-only.  The
 *                        receiver's own loss-of-lock flag follows the view's @c carry_warm.
 * @param datum_detect_on True when the datum-station slip detect is armed: the drain then also takes
 *                        the datum re-reference queues (copied in from the satellite table and
 *                        written back after the drain), the reference-satellite mark set and the
 *                        leveling carry.
 * @param relevel_ptr     The epoch's free-epoch latch, or nullptr when
 *                        @c network.cycle_slip.relevel_free_epoch is off.
 * @param common_band_ptr The epoch's common-band scope verdicts, or nullptr when the scope is not
 *                        armed (every signal may then be freed).
 * @return The epoch's bridge pends, keyed by (station index, satellite, signal pair), copied in from
 *         the lines of sight and updated by this drain; empty when none are outstanding.  The later
 *         stages take it by reference.
 */
std::map<net::ArcTuple, RelevelPend> passAMwRefloatStage(const PassAView& v, bool mw_carry_warm,
                                                         const bool datum_detect_on,
                                                         RelevelEpochState* relevel_ptr,
                                                         const CommonBandEpoch* common_band_ptr);

/**
 * @brief IF-phase triple-difference slip driver.
 *
 * @param v                The PASS A view of the epoch (presence is read; the stations, the slip funnel, the slip-QC
 *                         channel, the pair tally and the flag-rate counter are written through it).
 * @param relevel_ptr      The epoch's free-epoch latch, or nullptr when
 *                         @c network.cycle_slip.relevel_free_epoch is off.
 * @param relevel_pend     The epoch's bridge pends, updated in place: a flagged pair creates or
 *                         refreshes its pend and a fresh free voids a stale one.  Left untouched
 *                         when @p relevel_ptr is null.
 * @param common_band_ptr  The epoch's common-band scope verdicts, or nullptr when the scope is not
 *                         armed (the pair refloat then frees both bands).
 * @param sat_clock_ptr The satellite clock event sink (the epoch's
 *                      @c EpochEvents::Slip::sat_clock_step and the run's slip-QC
 *                      counters), non-null only when
 *                      @c network.cycle_slip.if_phase_td_sat_clock_event is armed.
 * @param sat_centre_ptr The two-way centring sink (its minimum column size, the run's slip-QC counters, the epoch's
 *                      columns for @c network.apriori_clock_track and the satellites' steps of the value
 *                      @c "satellite"), non-null only when @c network.cycle_slip.if_phase_td_sat_centre is armed.
 * @param station_moves The stations' own moves (@ref passAStationMoveSettleStage), non-null only when
 *                      @c network.station_open_move is armed.
 * @param satellite_steps The satellites' own steps (@ref passASatelliteStepStage), taken out of what the jump test's
 *                      joint and hybrid forms read; nullptr leaves them in.
 */
void passAIfTdStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                    std::map<net::ArcTuple, RelevelPend>& relevel_pend,
                    const CommonBandEpoch* common_band_ptr,
                    IfTdSatClockSink* sat_clock_ptr,
                    IfTdSatCentreSink* sat_centre_ptr = nullptr,
                    const StationMoveEpoch* station_moves = nullptr,
                    const SatelliteStepEpoch* satellite_steps = nullptr);

/**
 * @brief Reads every station's own displacement since the epoch before from the slip test's values
 *        (@c network.station_open_move; network/slip/StationMove.hpp).
 *
 * Sited first of the readings of those values: a station read as moved is left out of the
 * satellites' steps (@ref passASatelliteStepStage).  Nothing is acted on here.
 *
 * @param v         The PASS A view of the epoch (the detectors' published jumps and the modelled rows are read).
 * @param over_stop The jumps span a stop of the network (@ref stationMoveReadings).
 * @return The readings and the stations read as moved; empty, not @c armed, with the key off.
 */
StationMoveEpoch passAStationMoveReadStage(const PassAView& v, bool over_stop = false);

/**
 * @brief Settles the epoch's moves and answers them: route D of the earthquake response.
 *
 * With the satellites' steps taken out of the slip test, the stations are read again on those values
 * (@ref stationMoveSettle).  A station read as moved is opened at this epoch (@ref networkStationOpenRouteD); at an opened station the
 * slip test then reads what the move left of every arc.  A reference the fit tested is reset only when the fit left it
 * out, gate or no gate; one it did not test keeps the gate's reset.  A station that cannot be opened keeps the slip
 * test's own answer, and so do three or more arcs over their bars that no move explains; both are counted by cause.
 * Writes the openings, the reference resets, the STATION_OPEN events @c station_move, @c station_move_refused and
 * @c arcs_unexplained, and the run-end counters.  Sited before the common-band verdict, whose preview reads the values.
 *
 * @param v     The PASS A view of the epoch.
 * @param steps The satellites' steps when the slip test takes them out, else nullptr.
 * @param moves The epoch's readings (@ref passAStationMoveReadStage); written: settled, with the values left.
 * @return Route D's decision: the stations opened and the refusals.
 */
StationOpenDecision passAStationMoveSettleStage(const PassAView& v, const SatelliteStepEpoch* steps, StationMoveEpoch& moves);

/**
 * @brief Reads the stations of a stop together with their neighbours and hands those that moved to route D
 *        (@c network.station_open_move_block; network/slip/StationMoveBlock.hpp).
 *
 * Sited between route D's reading over a stop and its settling.  Reads the epoch's values over the stop.  Writes the readings of
 * the stations named, one @c block_read event a group, one @c block_station event for each station of a group that is not the one at
 * rest, and the run-end counters.
 *
 * @param v     The PASS A view of the epoch.
 * @param moves Route D's readings over the stop; written: the stations named, as read.
 * @return The stations named; none with the key off or without values.
 */
std::set<int> passAStationMoveBlockStage(const PassAView& v, StationMoveEpoch& moves);

/**
 * @brief Reads the stations of a stop as one smooth field of displacements and hands those that moved to route D
 *        (@c network.station_open_move_field; network/slip/StationMoveField.hpp).
 *
 * Sited where @ref passAStationMoveBlockStage is; one of the two keys is on.  Writes the readings of the stations that moved, one
 * @c field_read event, one @c field_station event for each station that moved or stands alone, and the run-end counters.
 *
 * With @c network.station_open_field_place, and enough stations estimated to have moved, every station read is handed over with its new place
 * (@c StationMoveEpoch::places, network/slip/StationMovePlace.hpp), beside a @c field_place event at each stop with a field.
 *
 * @param v     The PASS A view of the epoch.
 * @param moves Route D's readings over the stop; written: the stations handed over, as read, and their new places.
 * @return Those stations; none with the key off, without values, or where the network is not dense.
 */
std::set<int> passAStationMoveFieldStage(const PassAView& v, StationMoveEpoch& moves);

/**
 * @brief At the first epoch after a stop of the whole network: route D reads the stations' moves over the stop.
 *
 * With the test of the held integers the slip detectors start anew there (@ref networkStopReturn), and the epoch's own
 * readings are empty.  The detectors as they were before the stop are run on the epoch's observations, the moves are read from
 * them and answered as at any other epoch (@ref passAStationMoveSettleStage), and the copies are dropped.  A chain whose
 * reference changed over the stop gets back what the detector moved it by (@ref stationMoveReadings).  Only the openings
 * and their records stay: the stations' own detectors, their resets and the epoch's readings are left as they were, so no
 * arc is restarted for a difference that spans the stop.  The test of the held integers takes the stations opened here as
 * moved (network/ar/RingFixStopStation.hpp).
 *
 * With @c network.station_open_move_block the stations are read together with their neighbours in between, and those of a group
 * that moved are answered as read, with the group's displacement (network/slip/StationMoveBlock.hpp).  With
 * @c network.station_open_move_field in its place they are read as one smooth field, each with a displacement of its own
 * (network/slip/StationMoveField.hpp).  The judge of an earlier stop's places (@ref networkStationPlaceJudge) is asked first, at every epoch.
 *
 * @param v The PASS A view of the epoch.
 */
void passAStopMoveStage(const PassAView& v);

/**
 * @brief Reads each satellite's own between-epoch step from the IF-TD pools as the slip test sees it, once per epoch: the
 *        common-band preview, the IF-TD driver and the jump test take the same numbers.
 *
 * Gate: @c network.cycle_slip.if_phase_td is on, and one of three: @c network.cycle_slip.if_phase_td_sat_centre is
 * @c "satellite"; the jump test's joint or hybrid form is armed; @c network.clock_anchor_step_release is armed in a run that
 * does not apply measured steps to its clocks, whose release takes this reading (@ref passAClockStepReadStage).  Sited
 * before the common-band verdict, whose preview reads it (under the first of the three only).
 *
 * @param v        The PASS A view of the epoch (the detectors' published jumps are read).
 * @param left_out Stations not read: the ones that moved (@ref passAStationMoveReadStage).
 * @return The fits by signal pair; empty when nothing reads them.
 */
SatelliteStepEpoch passASatelliteStepStage(const PassAView& v, const std::set<int>& left_out);

/**
 * @brief Reads the satellites' steps for the clocks themselves and for the release of the clock anchor.
 *
 * Where the run applies measured steps to its clocks (@c NetworkKnobs::cta_step_move) each step is read over the span the
 * clock's value stands for (network/slip/SatelliteStep.hpp): since the last epoch whose steps were applied
 * (@c NetworkCarryState::clock_steps_s) or, for a satellite that was not read in that one, since its own last reading
 * (@c net::SatelliteState::clock_read_s), when enough chains run from there.  Over more than the anchor's longest gap
 * (network.clock_anchor_max_gap_s) nothing is read: no clock is held that long without news, and the phase differences
 * then hold more than the clocks.  Elsewhere the release takes the slip test's reading.  Sited beside that one, before the
 * IF-TD driver restarts gradients.
 *
 * @param v        The PASS A view of the epoch (the detectors' published jumps and the run's state are read).
 * @param steps    The slip test's reading (@ref passASatelliteStepStage).
 * @param left_out Stations not read: the ones that moved (@ref passAStationMoveReadStage).
 * @return Satellite to its step; empty when neither reads them.
 */
std::map<std::string, SatelliteStepRead> passAClockStepReadStage(const PassAView& v, const SatelliteStepEpoch& steps,
                                                                 const std::set<int>& left_out);

/**
 * @brief The same reading for the clocks that follow their steps (@c network.clock_anchor_follow, network/solve/ClockFollow.hpp).
 *
 * After all slip stages, and without the arcs they have freed in this epoch; the published differences stand until the next epoch.
 * Fills the epoch's @c clock_follow_read.  No-op with the key off.
 * @param v        The PASS A view of the epoch.
 * @param left_out Stations not read: the ones that moved (@ref passAStationMoveReadStage).
 */
void passAClockFollowReadStage(const PassAView& v, const std::set<int>& left_out);

/**
 * @brief The release of the satellite clock anchor on a step of the satellite's clock
 *        (@c network.clock_anchor_step_release).
 *
 * A satellite whose step is beyond its bar (@ref satelliteStepTest) goes into the epoch's
 * @c sat_clock_step, which the fold and the anchor's guard read; a step the pooled clock event rule has
 * already written there stays.  After the IF-TD driver on purpose: the driver keeps a reference reset of a
 * satellite it finds in that map, and this release must not change what the driver decides.  Writes the
 * satellites' step histories, a @c clock_step_release event row each and the run-end counters.
 *
 * Where the run applies measured clock steps to its clocks (@c NetworkKnobs::cta_step_move) every step read also
 * goes into the epoch's @c sat_step_seen, with its own noise, whether it is more than that allows (@ref isClockStep at the
 * level of the network's pivots), and whether its stations bear it out (@ref kSatelliteStepShare).  That test is not the
 * release's own;
 * without the release nothing else is written then but the histories.
 *
 * @param v     The PASS A view of the epoch.
 * @param steps The satellites' steps (@ref passAClockStepReadStage).
 */
void passAClockStepReleaseStage(const PassAView& v, const std::map<std::string, SatelliteStepRead>& steps);

/**
 * @brief Arc-scoped GF jump trigger, then the AR search's suspect-corner stamps for every
 *        GF flag.
 *
 * @param v               The PASS A view of the epoch (presence is read; the stations, the slip funnel, the slip-QC
 *                        channel and the AR search's suspect-corner mask are written through it).
 * @param relevel_ptr     The epoch's free-epoch latch, or nullptr when
 *                        @c network.cycle_slip.relevel_free_epoch is off.
 * @param relevel_pend    The epoch's bridge pends, updated in place (a fresh free voids a stale
 *                        pend); left untouched when @p relevel_ptr is null.
 * @param common_band_ptr The epoch's common-band scope verdicts, or nullptr when the scope is not
 *                        armed.
 */
void passAGfArcJumpStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                         std::map<net::ArcTuple, RelevelPend>& relevel_pend,
                         const CommonBandEpoch* common_band_ptr);

/**
 * @brief The three-carrier slip test's test stage (network/slip/ThreeCarrier.hpp): D, its step, its test, the
 *        resolution of the previous epoch's holds and this epoch's hold sigmas.  Sited before the common-band
 *        verdict, whose code-outlier rule reads its results.  No-op unless network.cycle_slip.three_carrier_m.
 *
 * @param v The PASS A view of the epoch (stations and slip-QC channel are written through it).
 */
void passAThreeCarrierTestStage(const PassAView& v);

/**
 * @brief The three-carrier slip test's response stage (network/slip/ThreeCarrier.hpp): the identification response
 *        of every link the test stage reported.  Sited after the GF jump trigger: its L1/L2 detectors are the IF-TD
 *        and loss-of-lock frees of the drains before it (not the MW frees, not the GF flags), and a band already
 *        freed takes only the cause bit.  No-op unless network.cycle_slip.three_carrier_m.
 *
 * @param v               The PASS A view of the epoch (the stations, the slip funnel and the slip-QC channel
 *                        are written through it).
 * @param relevel_ptr     The epoch's free-epoch latch, or nullptr when
 *                        @c network.cycle_slip.relevel_free_epoch is off.
 * @param relevel_pend    The epoch's bridge pends, updated in place (a fresh free voids a stale
 *                        pend); left untouched when @p relevel_ptr is null.
 * @param common_band_ptr The epoch's common-band scope verdicts, or nullptr when the scope is not
 *                        armed.
 */
void passAThreeCarrierStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                            std::map<net::ArcTuple, RelevelPend>& relevel_pend,
                            const CommonBandEpoch* common_band_ptr);

/**
 * @brief Wind-up accumulator-restart response: refloats the arcs whose accumulator
 *        restarted this epoch.
 *
 * @param v            The PASS A view of the epoch (stations, presence, slip-QC counters and the
 *                     leveling carry are read or written through it).
 * @param relevel_ptr  The epoch's free-epoch latch, or nullptr when
 *                     @c network.cycle_slip.relevel_free_epoch is off.
 * @param relevel_pend The epoch's bridge pends; a restart is a model step, so the pends of a
 *                     restarted (station, satellite) are voided.
 */
void passAWindupRestartStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                             std::map<net::ArcTuple, RelevelPend>& relevel_pend);

/**
 * @brief Gap re-entry refloat, row-level then per signal, over the arc ledger's
 *        re-entry population when the ledger is armed.
 *
 * @param v            The PASS A view of the epoch (stations, presence, slip-QC channel, the
 *                     leveling carry and the epoch's slip events are used through it).
 * @param relevel_ptr  The epoch's free-epoch latch, or nullptr when
 *                     @c network.cycle_slip.relevel_free_epoch is off.
 * @param relevel_pend The epoch's bridge pends, updated in place (a fresh mark voids a pend on the
 *                     same station and satellite); left untouched when @p relevel_ptr is null.
 */
void passAGapReentryStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                          std::map<net::ArcTuple, RelevelPend>& relevel_pend);

/**
 * @fn void passAInjectedFreeStage(const PassAView&, RelevelEpochState*, std::map<net::ArcTuple, RelevelPend>&)
 * @brief Injected free_epoch arc response of the event harness (the function is declared below, after
 *        passASlipMaskApplyStage). Does nothing unless the injector staged a free_epoch directive.
 *
 * @param v            The PASS A view of the epoch (stations, presence and the slipped-ambiguity
 *                     set are used through it).
 * @param relevel_ptr  The epoch's free-epoch latch, or nullptr when @c network.cycle_slip.relevel_free_epoch
 *                     is off (the mark alone cannot then deliver the free epoch).
 * @param relevel_pend The epoch's bridge pends, updated in place; left untouched when
 *                     @p relevel_ptr is null.
 */
/**
 * @brief Simulation only (@c network.ring_fix.mask_slip_*): the masked arc's carried ambiguity
 *        entries before this epoch's slip drains.
 */
struct SlipMaskSnapshot {
    bool active{false};   ///< The mask applies at this epoch.
    /// Every phase signal of the masked (station, satellite) in the arc table, with its carried
    /// ambiguity entry before the drains (empty optional: none).
    std::vector<std::pair<net::ArcTuple, std::optional<LocalCarry>>> amb;
};

/**
 * @brief Take the masked arc's carried entries before the epoch's slip drains (simulation only).
 *
 * Active while the ring fix's slip mask is armed, this epoch is at or after its first masked epoch
 * and fewer than its epoch count have been masked.
 *
 * @param v The PASS A view of the epoch (the run context and the arc table are read through it).
 * @return The snapshot; inactive otherwise (and always when the mask is off).
 */
SlipMaskSnapshot passASlipMaskSnapStage(const PassAView& v);

/**
 * @brief Undo the epoch's slip response on the masked arc (simulation only), so that its phase
 *        steps under a hold with no latch.
 *
 * Restores the arc's carried entries to the snapshot and takes every phase signal of the arc out of the free-epoch
 * latch (with its cause) and the slip funnel; writes one RINGFIX @c mask_slip event and the ring fix's mask counters.
 * The arc's pending-reseed marks stay, and so does a bridge pend (keyed by signal pair, erased by single signal).
 * The detectors' own traces and counters keep what they saw.  A no-op when @p snap is inactive.
 *
 * @param v            The PASS A view of the epoch (the arc table, the slip funnel and the traces).
 * @param relevel_ptr  The epoch's free-epoch latch, or nullptr when the latch is off.
 * @param relevel_pend The epoch's bridge pends (the erase by single signal finds none of them).
 * @param snap         The snapshot taken before the drains.
 */
void passASlipMaskApplyStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                             std::map<net::ArcTuple, RelevelPend>& relevel_pend, const SlipMaskSnapshot& snap);

void passAInjectedFreeStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                            std::map<net::ArcTuple, RelevelPend>& relevel_pend);

/**
 * @brief Whether an arc's carried entry was born, or re-levelled (by the free-epoch latch or the float's drop), at or
 *        after @p event_s: an arc born since the event, in the earthquake response's rule.
 * @param lc      The arc's carried entry.
 * @param event_s The event's epoch (continuous GPS seconds).
 * @return True when @c max(birth_s, relevel_s) is at or after @p event_s.  A restored entry (birth_s -1, relevel_s 0)
 *         never is, unless @c network.resume_chain_restore put its re-level time back.
 */
bool passAArcBornSince(const LocalCarry& lc, double event_s);

/**
 * @brief The phase arcs of one station born since an event (@ref passAArcBornSince): the earthquake response's arcs to
 *        be born again at an opening's first epoch.
 * @param i        The station's roster index.
 * @param params   The station's parameter set (its ambiguity columns, in their order).
 * @param arc_rows The leveling carry (each arc's carried entry).
 * @param event_s  The event's epoch (continuous GPS seconds).
 * @return The arcs' keys ("G05_L1C"), in the order of the parameter set; an arc without a carried entry is not listed.
 */
std::vector<std::string> passAStationOpenArcsSince(int i, const StationParams& params, const net::ArcTable& arc_rows,
                                                   double event_s);

/**
 * @brief Lends the slip tests of the first epoch after a warm resume the arcs of the last epoch before it.
 *
 * A slip test answers for the live ambiguity columns of its station.  After a warm resume there are none until the epoch
 * builds them, which it does after the scan, so without this a slip at that epoch is reported with the action "no_arc" and
 * the carried level and the held integers of the arc stay, wrong by the slip.  The columns an uninterrupted run would have
 * are the last epoch's: the arcs whose leveling carry was last stashed then, and the pinned edges of the phase datum's
 * tree, which are never carried.  They enter the stations' ambiguity maps without a slot (index @ref kLentAmbiguity) and
 * must be taken back before anything but the tests reads the maps (@ref passATakeBackResumedArcs).
 *
 * Consumes @c ctx.carry.resume.slip_arcs, so it does nothing on any other epoch and in a run that was not resumed.  The
 * wind-up restart and the gap re-entry find a missing column's arc by its carry themselves and run without the loan.
 * @param ctx      The run context (written: the resume's hand-off, the counter).
 * @param stations The stations (written: their ambiguity maps).
 * @return The arcs lent.
 */
int passALendResumedArcs(NetworkRunContext& ctx, std::vector<NetStation>& stations);

/// The slot index of an arc @ref passALendResumedArcs lent: no slot.
inline constexpr int kLentAmbiguity = -1;

/// @brief Takes the lent arcs out of the stations' ambiguity maps again.  A reseed mark a test set on one stays, and the
///        birth of its column at this epoch consumes it, as in any epoch.
/// @param stations The stations (written: their ambiguity maps).
void passATakeBackResumedArcs(std::vector<NetStation>& stations);

/**
 * @brief Latches the phase arcs of one station (every one, or the listed ones) as a detected slip on each of them is
 *        latched, under the cause @c RelevelEpochState::kCauseStationOpen (the earthquake response).
 *
 * Each ambiguity column of the station's parameter set (or of @p only) goes into the invariant carry's slip funnel
 * under @p carry_invariant.  With the carry warm it is also marked pending-reseed and, when the latch is on, latched
 * with its cause, and the bridge pends are voided: every pend of the station, or with @p only the pends of the
 * satellites of the arcs latched (a fresh mark makes their pre-slip capture stale).  Cold, nothing carried is stale
 * and only the funnel is fed, as for the slip detectors.
 *
 * @param i                  The station's roster index.
 * @param params             The station's parameter set (written: pending-reseed marks).
 * @param carry_invariant    The invariant carry vehicle is armed.
 * @param carry_warm         The phase-leveling carry is warm.
 * @param carry_slipped_ambs The raw-detector slip funnel (written under @p carry_invariant).
 * @param relevel            The free-epoch latch, or nullptr when @c network.cycle_slip.relevel_free_epoch is
 *                           off.
 * @param relevel_pend       The epoch's bridge pends, or nullptr (written: the pends voided).
 * @param only               The arcs to latch ("G05_L1C"), or nullptr for every ambiguity column.
 * @return The arcs answered: the station's ambiguity columns, or the listed ones.
 */
int passAStationOpenLatch(int i, StationParams& params, bool carry_invariant, bool carry_warm,
                          std::set<std::pair<int, std::string>>& carry_slipped_ambs, RelevelEpochState* relevel,
                          std::map<net::ArcTuple, RelevelPend>* relevel_pend,
                          const std::vector<std::string>* only = nullptr);

/**
 * @brief A station's arcs carried as floats: a carried ambiguity that is in no held link and is no edge of the phase datum's tree.  With them
 *        the edges from which a satellite hangs alone (no other station has an edge to it): its phase bias is known through this station.
 * @param i        The station's roster index.
 * @param params   The station's parameter set.
 * @param arc_rows The arcs' records.
 * @param rf       The ring fix's record, or nullptr (no link is held then).
 * @return Their keys ("G05_L1C").
 */
std::vector<std::string> passAStationFloatArcs(int i, const StationParams& params, const net::ArcTable& arc_rows, const NetworkRingFix* rf);

/**
 * @brief A wrong first link opened (network.station_verdict_ask, network/qc/StationAsk.hpp): the station's arcs of the
 *        named constellation are latched by @ref passAStationOpenLatch at its next epoch with data, so that this epoch's
 *        inject, the float vehicle's drop, the ring fix and the chain read them as slipped, and its flag is cleared.
 *        A no-op with the key off.
 * @param v            The PASS A view of the epoch.
 * @param relevel_ptr  The epoch's free-epoch latch, or nullptr when the latch is off.
 * @param relevel_pend The epoch's bridge pends, updated in place.
 */
void passAStationAskRestartStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                                 std::map<net::ArcTuple, RelevelPend>& relevel_pend);

/**
 * @brief The earthquake response at PASS A (network/qc/StationOpen.hpp): at the first epoch from its opening, a
 *        station route C restarts has every arc latched by @ref passAStationOpenLatch, and a station opened by route
 *        B or C under the rule for arcs born since the event has those arcs latched
 *        (@ref passAStationOpenArcsSince), and a station that went back to its old place at a give-back has those carried
 *        as floats latched (@ref passAStationFloatArcs), each with one STATION_OPEN @c pos_restart event and its flag cleared.
 *
 * Sited with the other PASS-A drains, after the detectors' own, so that this epoch's PASS-B inject, the float
 * vehicle's drop, the ring fix and the chain read the latch as they read a detected slip.  A station absent at
 * that epoch keeps its flag until its next record.  On the legacy pivot datum the pivot station's ambiguities
 * are gauge-pinned and are not latched (the event says so).  A no-op with the response off.
 *
 * @param v            The PASS A view of the epoch (the stations' position records, the stations, presence,
 *                     the slip funnel, the slip-QC counters and the traces are used through it).
 * @param relevel_ptr  The epoch's free-epoch latch, or nullptr when the latch is off.
 * @param relevel_pend The epoch's bridge pends, updated in place.
 */
void passAStationOpenRestartStage(const PassAView& v, RelevelEpochState* relevel_ptr,
                                  std::map<net::ArcTuple, RelevelPend>& relevel_pend);

} // namespace GnssProcessor
