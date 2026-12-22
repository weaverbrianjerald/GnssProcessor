#pragma once
/**
 * @file ParamInventory.hpp
 * @brief The network producer's parameter inventory: every column of every station's
 *        parameter set, and every shared parameter a gate withheld from it, as a parameter
 *        instance with a declared disposition, and the "parameters as armed"
 *        table (
 *        docs/record/refound/NOM_network_object_model_2026-10-08.md sections 11.2 and 13).
 *
 * ### What it answers
 *
 * The parameter registry (network/assembly/ParamRegistry.hpp) declares each parameter KIND
 * once.  It cannot say what happened to each INSTANCE: whether the receiver's band-5
 * code delay of one station is a column of its local block, held at its seed outside
 * the solve, or not observed this epoch.  A residual census was needed to find
 * that the band-5 receiver delay was dropped from the solve by a substring test whose
 * justification the goldens do not satisfy.  This file makes that a table, written after the first
 * emitted epoch and again at the run end:
 *
 *     receiver IFB, GPS L5   rx_code_bias.ifb   ... held_at_seed 58 ...
 *     WARNING: receiver IFB, GPS L5: held at its first-epoch seed at 58 station(s);
 *     dropped because the satellite code biases are estimated; premise (...) does not
 *     hold on this run (...)
 *
 * ### The vocabulary
 *
 *  - @ref GnssProcessor::ParamDisposition "ParamDisposition": what the network did with one instance on one epoch (the
 *    station split with a column, or a gate with a withheld state: @c Absorbed).  Its
 *    values are exactly the count columns of the table.
 *  - @ref GnssProcessor::ParamClass "ParamClass": one line of the table (registry kind, @ref GnssProcessor::ParamForm "ParamForm", constellation,
 *    signal or band).  @ref GnssProcessor::ParamInstanceId "ParamInstanceId" is a class plus the subject fields a line
 *    sums over (satellite, GLONASS slot, station).
 *  - @ref GnssProcessor::RxIfbRule "RxIfbRule": the declared rule behind the receiver IFB drop.
 *  - @ref GnssProcessor::AbsorbedReason "AbsorbedReason": why a gate withheld a shared satellite parameter from a station,
 *    one value per gate, with its row in the reason table @ref GnssProcessor::absorbedReasonSpec "absorbedReasonSpec" (the rule,
 *    the code site, what takes the withheld parameter up).  A station's withheld parameters
 *    of the epoch are in its set (@c StationShared::withheld, network/state/StationParams.hpp).
 *
 * ### The pieces, in the order a column passes through them
 *
 *  1. Before the split, a gate that withholds a shared satellite parameter (a satellite phase
 *     or code bias) from a station notes it in the station's set
 *     (@c StationShared::withheld): the station never holds the parameter (or the gate
 *     prunes it), so the columns of the set cannot show it.  The gates, in the order they
 *     run in an epoch:
 *      - PASS A, per station, @c networkAdmitSharedStates (network/assembly/SharedAdmission.cpp,
 *        which clears the list at its start): the GLONASS code-only scope, the coverage
 *        allowlist, the legacy pivot allowlist and the code-bias admission census co-gate;
 *      - serial, after the screens that remove observations: the anchored-union coverage
 *        gate (@c networkBuildPhaseDatumCandidates) and the eq34 hygiene block
 *        (@c networkAnchorHygiene), through @c noteWithheldPhaseBias.
 *  2. @c networkSplitStation decides each column's @ref GnssProcessor::ParamDisposition "ParamDisposition" (border,
 *     local block, held coordinate, held at its seed by the run's @ref GnssProcessor::RxIfbRule "RxIfbRule" or by
 *     network.station_single_band_park, read by no weighted row) and reports it.
 *  3. @c settleStationParams gives the set the split's dispositions and sorts the withheld
 *     parameters: one is kept only when the station still holds the column that takes it up
 *     (a satellite phase bias by the float ambiguity of the same satellite and signal, a
 *     satellite code bias by the satellite's clock), and one whose observation left before the
 *     split is counted on an integrity line instead.  A withheld parameter whose identity
 *     the constellation does not carry is listed as unclassified, never dropped.
 *  4. @ref GnssProcessor::recordStationParams "recordStationParams" reads the set inside the parallel produce phase (PASS B),
 *     writing only the station's own @ref GnssProcessor::StationParamSlot "StationParamSlot", and adds the station's absorbed
 *     instances with disposition @c Absorbed and their reason.
 *  5. @ref GnssProcessor::networkParamInventoryDrain "networkParamInventoryDrain" folds the slots serially after PASS B into the
 *     epoch's and the run's @ref GnssProcessor::ParamInventoryTally "ParamInventoryTally"; a station the produce phase
 *     rejected after its split, and a roster station that never reached its split (no usable
 *     observations, no rows, a state size mismatch, an exception), are each counted on their own line,
 *     not in the classes.
 *  6. @ref GnssProcessor::networkParamInventoryEpochTail "networkParamInventoryEpochTail" writes the table once after the first emitted
 *     epoch and @ref GnssProcessor::networkParamInventoryRunEnd "networkParamInventoryRunEnd" again in the run-end tail, each with a
 *     @c param_inventory record in the run manifest.
 *  7. Beside the table, @ref GnssProcessor::networkParamInventoryNoteSatellites "networkParamInventoryNoteSatellites" counts on every
 *     processed epoch the satellite ids of the synced observations whose constellation
 *     the network does not model by its own rule (@ref GnssProcessor::SatIdentityCensus "SatIdentityCensus"), and the
 *     run-end tail prints the count under the table.
 *
 * ### What is withheld but not counted as absorbed
 *
 * Three screens remove a station's observation together with its shared states: the cross-station observability
 * prefilter (a satellite seen by fewer than two stations, @c Application::networkAssemblyPrefilter_), the
 * signal-integrity withhold (@c networkSignalIntegrity) and the measurement-admission withhold
 * (@c networkMeasurementAdmission).  No row is left for another parameter to absorb: PASS B allocates the
 * ambiguities from the observations it is given, so both sides of the table drop together and nothing is counted.
 * Hence, per satellite phase-bias class, the border count plus the absorbed count equals the ambiguity count of the
 * same signal (measured on both goldens, a three-band arm and a GPS+Galileo arm).  A fourth rule keeps the row and
 * is not counted either: without network.cb_admission, @c Application::networkAssemblyRegisterColumns_ prunes a
 * satellite code bias that fewer than two present stations hold.  The code row stays, and the station's clock and slant
 * ionosphere take the bias up (some rows take a known value instead, network.code_pin_single_leg_hold).
 *
 * Trace class: the solve reads none of the tallies.  It reads the rule, built once per run, and with the rule's
 * knob effective each station's @c RxIfbStationState::signals, by which the harvest erases a re-seeded family's
 * entries.  Plain value types, free functions and tables: no behaviour classes, no virtual dispatch.
 */

#include "common/GnssIdentity.hpp"           // System, SatId, SignalId, StationId, FrequencyBand
#include "common/ParamRef.hpp"                  // NetworkParamKind, ParamForm, ParamClass, ParamInstanceId
#include "network/assembly/ParamRegistry.hpp"   // the kind registry
#include "config/NetworkConfigTypes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

    class GnssConfig;
    enum class FrequencyMode;   // config/GnssConfigTypes.hpp
    struct NetworkConfig;
    struct NetworkRunContext;
    struct NetworkRunTraces;
    struct StationAssembly;
    struct StationParams;       // network/state/StationParams.hpp
    struct SyncedEpoch;

    // =======================================================================
    // The disposition of a column
    // =======================================================================

    /**
     * @brief What the network did with one parameter instance (one state column of one
     *        station, or one shared state withheld from it) on one epoch.  The values are
     *        the count columns of the table, in print order.
     *
     * Section 11.2 of the design pre-registered a treatment @c Estimated with a route; the
     * route is folded in here as the two estimated values, so one enum carries the whole
     * decision and indexes the counts.
     */
    enum class ParamDisposition : std::uint8_t {
        EstimatedBorder = 0,  ///< Estimated: a column of the shared border (A_s).
        EstimatedLocal,       ///< Estimated: a column of the station's local block (A_r).
        HeldAtSeed,           ///< In the station's model at a fixed value (its seed), outside the solve.
        Absorbed,             ///< A shared satellite state a gate withheld from the station; another parameter of the station takes it up (@ref AbsorbedReason).
        Pinned,               ///< Position held at the roster (an axis network.station_position_prior does not free).
        Dropped,              ///< Removed from the model with a stated reason (no column is given it yet).
        Unobserved,           ///< In the layout, but no weighted row reads it this epoch, so left out of the block.
    };

    /// Number of @ref ParamDisposition values (the table's count columns).
    inline constexpr std::size_t kParamDispositions = 7;

    /**
     * @brief The name of a disposition: the table's column header and the JSON name.
     * @param d The disposition.
     * @return "estimated_border", "estimated_local", "held_at_seed", "absorbed",
     *         "pinned", "dropped" or "unobserved".
     */
    const char* paramDispositionName(ParamDisposition d);

    // =======================================================================
    // Parameter classes and instances
    // =======================================================================

    /**
     * @brief The human label of a class, e.g. "receiver IFB, GPS L5".
     * @param c The class.
     * @return The label.
     */
    std::string paramClassLabel(const ParamClass& c);

    // =======================================================================
    // Absorbed instances: shared states a gate withheld from a station
    // =======================================================================

    /**
     * @brief Why a shared satellite parameter was withheld from a station: one value per gate.
     *
     * A withheld parameter is an instance with disposition @c Absorbed: the station's
     * observation still builds its row, and another parameter of the station takes the
     * withheld term up.  The reason table @ref GnssProcessor::absorbedReasonSpec "absorbedReasonSpec" gives each value its rule,
     * its code site and what takes the parameter up.  The first four gates sit in
     * @c networkAdmitSharedStates (PASS A, at admission), the last two prune parameters the
     * station had admitted (serial, before PASS B).
     */
    enum class AbsorbedReason : std::uint8_t {
        GlonassCodeOnlyScope = 0,  ///< GLONASS on the network's code-only scope: no satellite phase or code bias under FDMA.
        CoverageGate,              ///< The signal is outside the coverage allowlist (network.phase_bias_min_station_fraction).
        Allowlist,                 ///< Legacy single-pivot datum: the key is not among the pivot station's phase-bias keys.
        CodeCensusCogate,          ///< The code-bias admission census quarantined the signal's companion code pair (network.cb_admission).
        AnchoredUnionCoverage,     ///< Fewer than network.phase_datum_min_stations stations hold the key this epoch.
        AnchorHygieneBlock,        ///< eq34 hygiene: every candidate host arc is younger than network.eq34_anchor_min_arc_ep.
    };

    /// Number of @ref AbsorbedReason values.
    inline constexpr std::size_t kAbsorbedReasons = 6;

    /**
     * @brief One row of the reason table: what a reader needs to know about a gate.
     *
     * Every text was checked against the code it names; where a code comment
     * claims more than the code does, the row says what the code does.
     */
    struct AbsorbedReasonSpec {
        AbsorbedReason reason;    ///< The gate.
        const char*    name;      ///< Its name in the JSON record ("coverage_gate").
        const char*    label;     ///< Its name in the table's note column ("coverage allowlist").
        const char*    rule;      ///< When the gate withholds, with the knob that arms it.
        const char*    site;      ///< The function that holds the gate.
        /// What takes up a withheld satellite phase bias; "" when the gate never withholds one.
        const char*    by_phase;
        /// What takes up a withheld satellite code bias; "" when the gate never withholds one.
        const char*    by_code;
    };

    /**
     * @brief The reason table's row of a reason.
     * @param r The reason.
     * @return The row (static storage).
     */
    const AbsorbedReasonSpec& absorbedReasonSpec(AbsorbedReason r);

    /**
     * @brief The JSON name of a reason.
     * @param r The reason.
     * @return "glonass_code_only_scope", "coverage_gate", "allowlist", "code_census_cogate",
     *         "anchored_union_coverage" or "anchor_hygiene_block".
     */
    const char* absorbedReasonName(AbsorbedReason r);

    /**
     * @brief What takes up a withheld state of a given kind.
     * @param r    The reason.
     * @param kind The withheld state's kind (@c SatPhaseBias or @c SatCodeBias).
     * @return The reason table's @c by_phase or @c by_code text; "" for any other kind.
     */
    const char* absorbedBy(AbsorbedReason r, NetworkParamKind kind);

    // =======================================================================
    // The receiver IFB rule
    // =======================================================================

    /**
     * @brief The declared rule behind the receiver IFB drop of @c networkSplitStation
     *        (network/assembly/StationSplit.cpp).  Built once per run
     *        (@ref networkRxIfbRule, held on @c ctx.param_inventory.rx_ifb) and passed to
     *        the split.
     *
     * When the satellite code biases are estimated (W6), the receiver IFB columns of the
     * bands outside each constellation's clock-reference pair are left out of the
     * station's local block: kept, a non-primary receiver IFB absorbs the code
     * information that separates that band's satellite clock from its phase bias.  The
     * column stays in the station's parameter set at the value its birth seed gave it on
     * its first epoch.  The drop rests on a premise: the GIM ionosphere weighting leaves
     * each station's ionosphere level free, so the band's receiver delay folds into it.
     * Without the weighting (or with the W6 ionosphere constraint @c none) nothing takes
     * the delay up, and the table says so.
     *
     * @c network.estimate_rx_extra_band_code_delay turns the drop off where it
     * can act (@ref rxExtraBandDelayEffective, the one predicate the loader, this rule,
     * the snapshot fingerprint and the run-end report read): @ref drop is then false,
     * @ref estimated_by_knob is true, and the governed columns take the split's ordinary
     * path (estimated in the local block unless no row informs them).  The table's note
     * and the manifest record then name the knob.  Armed where it cannot act, the rule
     * is the unarmed one.
     */
    struct RxIfbRule {
        bool             drop{false};                                ///< IFB columns are dropped on this run (network.estimate_sat_code_bias, unless @ref estimated_by_knob).
        ParamDisposition disposition{ParamDisposition::HeldAtSeed}; ///< The disposition a dropped instance gets.
        const char*      dropped_by{"network.estimate_sat_code_bias"};  ///< The knob whose arming drops the columns.
        /// The drop is turned off by @ref estimated_by on this run
        /// (@ref rxExtraBandDelayEffective): the satellite code biases are estimated (the
        /// drop would apply), the knob is armed and some active constellation tracks a band
        /// outside a two-band pair, so the governed columns are estimated.
        bool             estimated_by_knob{false};
        const char*      estimated_by{"network.estimate_rx_extra_band_code_delay"};  ///< The knob that turns the drop off.
        /// Some active constellation tracks a band outside a two-band pair under the run's
        /// frequency mode (@ref rxExtraBandTracked).  Read only to name why an armed knob is
        /// inert; it changes nothing printed on an unarmed run.
        bool             extra_band_tracked{false};
        const char*      source{"first-epoch seed"};  ///< Where the held value comes from.
        /// The premise the drop rests on.
        const char*      premise{"GIM weighting leaves the station ionosphere level free to "
                                 "absorb the band's receiver delay"};
        bool             iono_weighting{false};  ///< estimation.ionosphere_weighting.enable on this run.
        bool             w6_iono_none{false};    ///< network.w6_iono_constraint is "none" on this run.
        /// The premise holds on this run: ionosphere weighting enabled and the W6
        /// ionosphere constraint not "none".
        bool             premise_holds{false};

        /**
         * @brief Is a class governed by the rule?  The one test of it: the split's drop, the
         *        table's note, the WARNING and the manifest record all read it.
         *
         * Independent of whether the rule drops on this run.  The GLONASS per-slot IFB is
         * a different form and is not governed.
         *
         * @param c The class.
         * @return True for the receiver IFB form (kind rx_code_bias, form Ifb).
         */
        static bool governs(const ParamClass& c) {
            return c.kind == NetworkParamKind::RxCodeBias && c.form == ParamForm::Ifb;
        }

        /**
         * @brief Is a receiver code-bias key governed by the rule?  The same test as
         *        @ref governs for a class, for a column of a station's parameter set.
         *
         * @param k The receiver code-bias key.
         * @return True for the receiver IFB form (form Ifb).
         */
        static bool governs(const RxCbKey& k) { return k.form == ParamForm::Ifb; }

        /**
         * @brief Does the rule drop this instance on this run?
         * @param id The instance.
         * @return @ref drop and the instance's class is governed (@ref governs).
         */
        bool drops(const ParamInstanceId& id) const { return drop && governs(id.cls); }
    };

    /**
     * @brief The receiver IFB rule of this run.
     *
     * @param config The run's configuration.
     * @return The rule: @c estimated_by_knob from @ref GnssProcessor::rxExtraBandDelayEffective "rxExtraBandDelayEffective", @c drop
     *         from @c estimateNetworkSatCodeBias() unless @c estimated_by_knob, the
     *         premise from @c getIonosphereWeightingConfig().enabled and
     *         @c getNetworkConfig().w6_iono_constraint.
     */
    RxIfbRule networkRxIfbRule(const GnssConfig& config);

    /**
     * @brief Does some active constellation track a band outside a two-band pair under a
     *        frequency mode?  The configuration-time answer to "can a receiver IFB column
     *        exist on this run".
     *
     * A constellation counts when it is not FDMA (GLONASS never has a per-band receiver
     * IFB: @c ReceiverBiasResolver::resolveReceiverBias gives it the per-slot form) and the
     * mode admits more than two of its bands (@c getAllowedBandDigits, the band map the
     * station rows read).  It rests on the two bands of @c FrequencyMode::Dual being
     * the constellation's clock-reference pair (GPS L1/L2, Galileo E1/E5a, BeiDou B1I/B3,
     * QZSS L1/L2), which is what the BIA products declare; a product whose clock
     * reference is another pair would leave an IFB column on a dual-band run, and the knob
     * then stays inert on it (the rule holds the column, as unarmed).  SBAS has two bands
     * in every mode.
     *
     * @param mode           @c processing.frequency_mode.
     * @param active_systems @c processing.active_systems (names as the configuration
     *                       writes them; an unknown name counts for nothing).
     * @return True when some active constellation has a third band.
     */
    bool rxExtraBandTracked(FrequencyMode mode, const std::vector<std::string>& active_systems);

    /**
     * @brief Is @c network.estimate_rx_extra_band_code_delay effective on this run?  The
     *        one predicate: the loader's interlocks and posture line, the rule
     *        (@ref GnssProcessor::RxIfbRule::estimated_by_knob "RxIfbRule::estimated_by_knob"), the snapshot fingerprint token and the
     *        run-end report all read it, so none of them can call an armed knob effective
     *        where another calls it inert.
     *
     * @param config The run's configuration.
     * @return The knob armed, @c estimateNetworkSatCodeBias() (otherwise nothing is
     *         dropped) and @ref GnssProcessor::rxExtraBandTracked "rxExtraBandTracked" for the run's frequency mode and active
     *         systems (otherwise no governed column exists).
     */
    bool rxExtraBandDelayEffective(const GnssConfig& config);

    /**
     * @brief One station's state and counts for the receiver IFB columns that
     *        @c network.estimate_rx_extra_band_code_delay estimates: the ON-path
     *        telemetry of standing invariants #4 and #7, and the edge state the split and
     *        the harvest need.
     *
     * A member of @c NetStation (network/driver/RunTypes.hpp), written inside the parallel
     * produce phase by the station's own split and inject, as @c eb_rows_deweighted is,
     * and by the serial harvest; summed by networkRxExtraBandDelayRunEnd (@c GnssProcessor::networkRxExtraBandDelayRunEnd).  Untouched
     * unless @ref RxIfbRule::estimated_by_knob.  The split's dispositions of the governed
     * columns are not counted here: the parameter inventory owns them
     * (@c NetworkParamInventory::whole_run).
     */
    struct RxIfbStationState {
        // --- Counts over the run ---
        /// Station-epochs whose split estimated a governed column in the local block (the
        /// per-station view the zero-fold warning needs; the run's totals are the
        /// inventory's, which also leaves out station-epochs rejected after the split).
        long long est_epochs{0};
        /// Extra-band code rows excluded (zero weight, @c rxIfbExcludedRows): the row's
        /// satellite code bias has no shared column this epoch (held by fewer than two
        /// stations and pruned, or kept as a station-local column), so the row carries an unmodelled
        /// satellite bias of metres.
        long long rows_unregistered{0};
        /// Station-epochs whose governed column had only such rows, so no weighted row
        /// informed it and it was left out of the block (@c ParamDisposition::Unobserved).
        long long cols_unregistered{0};
        long long reg_edges{0};    ///< Governed rows whose satellite column registered since the station's previous split: the row joins the solve (invariant #7, re-coupling edge).
        long long dereg_edges{0};  ///< Governed rows whose satellite column deregistered since the previous split: the row leaves the solve (decoupling edge).
        /// Governed columns estimated again after at least one loop epoch out of the block
        /// while a carry entry was live: the column's re-coupling edge.  The coupling row
        /// of such an entry is gauge-restored per (constellation, kind), not per signal
        /// (@c CouplingRowBuilder::tuGaugeRestore, as for the receiver DCB); this count is
        /// how often that applies.
        long long recouple{0};
        long long blk_folds{0};         ///< Governed columns folded as rows of a factorized station block by the in-block carry (scalar-screen survivors only).
        long long diag_folds{0};        ///< Governed columns folded as diagonal priors (diagonal carry route).
        long long diag_innov_skips{0};  ///< Governed columns the diagonal route's inject screen withheld.
        /// Carry entries erased at the harvest because the satellite sum-to-zero of the
        /// column's family re-seeded this epoch (no veteran satellite): the entry holds the
        /// old level of the family's null direction and the satellite side now realizes
        /// another (reset, not repair).
        long long reseed_erase{0};

        // --- Edge state ---
        /// "<sat>|<signal>" of every governed row at the station's previous split, with
        /// whether its satellite column was registered then.
        std::map<std::string, bool> row_registered;
        /// Governed key -> the code signals of its rows at the latest split that had any:
        /// the station's extra-band code family ("C5Q", "C5X").
        std::map<std::string, std::set<std::string>> signals;
        /// Governed key -> the loop epoch of its latest estimate in the local block.
        std::map<std::string, long long> last_est_epoch;
    };

    /**
     * @brief Did the satellite sum-to-zero of the family a station's receiver IFB column
     *        belongs to re-seed this epoch?
     *
     * @param s               The station's state (its @c signals of @p ifb_key).
     * @param ifb_key         The governed key ("GPS_IFB5").
     * @param reseed_channels The channels whose sum-to-zero row re-seeded this epoch,
     *                        "<constellation letter>|<signal>"
     *                        (@c NetworkSbasis::CodeBiasDatumRows::reseed_channels).
     * @return True when one of the key's signals at this station is such a channel of the
     *         key's constellation.
     */
    bool rxIfbFamilyReseeded(const RxIfbStationState& s, const std::string& ifb_key,
                             const std::set<std::string>& reseed_channels);

    // =======================================================================
    // Per-station slot (written in the parallel produce phase)
    // =======================================================================

    /**
     * @brief One instance's record: the instance and what the network did with it.
     */
    struct StationParamRecord {
        ParamInstanceId  id{};                                ///< The instance (station set).
        ParamDisposition disp{ParamDisposition::Unobserved};  ///< Its disposition this epoch.
        /// The gate that withheld it: set exactly when @ref disp is @c Absorbed.
        std::optional<AbsorbedReason> reason{};
    };

    /**
     * @brief One station's inventory of one epoch.  Lives in @c StationAssembly, so the
     *        parallel produce phase writes only its own station's slot.
     */
    struct StationParamSlot {
        bool                            filled{false};     ///< The station reached the split this epoch.
        /// One per classified column with a disposition, then one per absorbed instance.
        std::vector<StationParamRecord> records;
        /// "absorbed <container>:<key>" of every withheld shared parameter whose identity could
        /// not be typed (@ref StationParams::unclassified).
        std::vector<std::string>        unclassified;
        /// Classified columns the split gave no disposition (its disposition vector is
        /// shorter than the state): a defect, counted and printed, never filled in.
        long long                       no_disposition{0};
        /// Withheld states whose absorbing column the station no longer holds at the split
        /// (@c settleStationParams: the observation left before PASS B).  Counted and
        /// printed, not in the classes.
        long long                       absorbed_no_absorber{0};
    };

    /**
     * @brief Record a station's inventory after its split, from the station's parameter set.
     *
     * One record per slot of @p set with the disposition the split gave it, in column order,
     * then one per withheld shared state (@ref GnssProcessor::StationShared::absorbed "StationShared::absorbed") with disposition
     * @c Absorbed and its reason.  The slot's counters are the set's: the withheld states whose
     * identity could not be typed (@ref GnssProcessor::StationParams::unclassified "StationParams::unclassified", listed, never dropped),
     * the columns past the end of the split's dispositions (counted in @c no_disposition, never
     * given a disposition by default) and the withheld states whose absorbing column the
     * station no longer holds (@ref GnssProcessor::StationShared::absorbed_no_absorber "StationShared::absorbed_no_absorber").  Pure per-station
     * work: reads @p set, writes only @p slot (safe inside the parallel PASS B).
     *
     * @param set     The station's parameter set, settled after its split
     *                (@c settleStationParams).
     * @param station The station's roster index.
     * @param slot    The station's slot (overwritten).
     */
    void recordStationParams(const StationParams& set, int station, StationParamSlot& slot);

    // =======================================================================
    // Tallies and the table
    // =======================================================================

    /**
     * @brief The counts of one class.
     */
    struct ParamClassCount {
        std::array<long long, kParamDispositions> n{};  ///< Instances per disposition.
        /// Absorbed instances per reason (they sum to the @c Absorbed count).
        std::array<long long, kAbsorbedReasons> absorbed_by{};
        std::vector<char> stations;                     ///< stations[i] != 0: station i held an instance.

        /**
         * @brief The count of one disposition.
         * @param d The disposition.
         * @return Instances with that disposition.
         */
        long long count(ParamDisposition d) const { return n[static_cast<std::size_t>(d)]; }

        /**
         * @brief The absorbed count of one reason.
         * @param r The reason.
         * @return Absorbed instances withheld by that gate.
         */
        long long countAbsorbed(AbsorbedReason r) const {
            return absorbed_by[static_cast<std::size_t>(r)];
        }

        /**
         * @brief Number of distinct stations that held an instance.
         * @return The count.
         */
        long long nStations() const;
    };

    /**
     * @brief Counts per class over a set of station slots (one epoch, or a whole run).
     */
    struct ParamInventoryTally {
        std::map<ParamClass, ParamClassCount> classes;   ///< Counts per class.
        long long epochs{0};                             ///< Epochs in which a station reached the split.
        long long station_epochs{0};                     ///< Station slots counted in the classes.
        /// Station slots that reached the split but whose station the produce phase then
        /// rejected (an exception after the split, or no usable block): not counted in the
        /// classes, because the solve never saw them.
        long long station_epochs_rejected{0};
        /// Roster stations of an assembled epoch whose slot was never filled: the station did
        /// not reach its split.  The sum of the four causes below.
        long long station_epochs_unreached{0};
        /// Not assembled in PASS B: no usable observations this epoch (absent from the synced
        /// epoch, or its models refused them in PASS A).
        long long unreached_absent{0};
        long long unreached_no_rows{0};         ///< Assembled, but networkStationRows built no row (@c StationAssembly::empty_innov).
        long long unreached_state_mismatch{0};  ///< Assembled, but H's column count differed from the state size (@c state_mismatch).
        long long unreached_exception{0};       ///< Assembled, but an exception before the split (@c threw), or no flag set.
        std::vector<char> stations;                      ///< stations[i] != 0: station i counted at least once.
        long long unclassified{0};                       ///< Withheld states whose identity could not be typed (the printed line counts them as columns).
        std::map<std::string, long long> unclassified_labels;  ///< "<container>:<key>" -> columns (first 50 labels kept).
        long long no_disposition{0};                     ///< Columns the split gave no disposition (@ref StationParamSlot::no_disposition).
        /// Withheld states without their absorbing column at the split
        /// (@ref StationParamSlot::absorbed_no_absorber).
        long long absorbed_no_absorber{0};
        int    week_first{0};   ///< GPS week of the first epoch folded in.
        double tow_first{0.0};  ///< GPS time of week of the first epoch folded in (s).
        int    week_last{0};    ///< GPS week of the last epoch folded in.
        double tow_last{0.0};   ///< GPS time of week of the last epoch folded in (s).

        /**
         * @brief Fold one station's slot into the classes.
         * @param station The station's roster index.
         * @param slot    Its slot (ignored unless filled).
         */
        void addStation(int station, const StationParamSlot& slot);

        /**
         * @brief Fold another tally (counts summed, station sets united, the time span
         *        extended).  A tally with no epoch and no unreached station is ignored.
         * @param other The tally.
         */
        void merge(const ParamInventoryTally& other);

        /**
         * @brief Number of distinct stations counted.
         * @return The count.
         */
        long long nStations() const;
    };

    /**
     * @brief The "parameters as armed" table.
     *
     * A title line (the scope, the time span, the station and epoch counts), a header,
     * one line per class (label, kind and form, the count per disposition, the number of
     * stations, and the note that explains them: the rule or fixed treatment, and the
     * absorbed count per reason, e.g. "absorbed: coverage allowlist 5"), one line per
     * reason with absorbed instances (its rule, its code site and what takes the withheld
     * state up), one WARNING line per class governed by @p rule whose premise does not
     * hold with instances present, and five integrity lines: the station-epochs that did
     * not reach the split (by cause), the station-epochs rejected after the split, the
     * withheld states without their absorbing column, the columns without a disposition,
     * and the unclassified columns with up to 20 of their labels.
     *
     * @param tally The counts.
     * @param rule  The receiver IFB rule of the run.
     * @param scope The title's scope, e.g. "first emitted epoch" (the tally's time span
     *              follows it).
     * @return The lines, without trailing newlines.
     */
    std::vector<std::string> paramInventoryTable(const ParamInventoryTally& tally,
                                                 const RxIfbRule& rule,
                                                 const std::string& scope);

    /**
     * @brief The same content as one JSON object (the run manifest's @c param_inventory
     *        record): per class the counts per disposition and the non-zero absorbed counts
     *        per reason (@c absorbed_reasons, by @ref GnssProcessor::absorbedReasonName "absorbedReasonName"), the integrity
     *        counts, and the reason table itself (@c reasons).
     *
     * @param tally The counts.
     * @param rule  The receiver IFB rule of the run.
     * @param scope "first_emitted_epoch" or "run".
     * @return The JSON text, one line.
     */
    std::string paramInventoryJson(const ParamInventoryTally& tally, const RxIfbRule& rule,
                                   const std::string& scope);

    // =======================================================================
    // Run state and the seams the driver calls
    // =======================================================================

    /**
     * @brief The satellite ids whose constellation the network does not model by its own
     *        rule, counted over the run.
     *
     * Two readers of a satellite's constellation behave differently since step N0b on
     * inputs the goldens do not contain.  An id whose letter is outside the traits table
     * (IRNSS 'I', a malformed id) reads as @c System::Unknown, and every such id shares
     * the '?' group of the containers keyed by a constellation letter (@ref letterOfSat),
     * where each letter had a group of its own.  An SBAS id has a carrier wavelength at
     * the emit re-base, where it had none.  The census counts the distinct ids of both
     * kinds in the synced observations of every processed epoch, before any model reads
     * them, so a zero on a run states that neither path was reached (on the RINEX path the
     * parser drops an unknown letter, and @c processing.active_systems removes SBAS unless
     * it is listed).
     */
    struct SatIdentityCensus {
        long long             epochs{0};        ///< Processed epochs counted (the denominator).
        long long             records{0};       ///< Satellite records counted, summed over the stations.
        std::set<std::string> unknown_system;   ///< Distinct ids whose @ref systemOfSat is @c System::Unknown.
        std::set<std::string> sbas;             ///< Distinct SBAS ids.
    };

    /**
     * @brief The inventory's run state.  Lives on @c NetworkRunContext beside the
     *        registry (@c ctx.param_inventory).
     */
    struct NetworkParamInventory {
        /**
         * @brief Build with the run's receiver IFB rule.
         * @param rule The rule (@ref networkRxIfbRule).
         */
        explicit NetworkParamInventory(const RxIfbRule& rule) : rx_ifb(rule) {}

        const RxIfbRule     rx_ifb;                      ///< The receiver IFB rule of the run (the split reads it).
        ParamInventoryTally last_epoch;                  ///< The tally of the last epoch PASS B drained.
        ParamInventoryTally whole_run;                   ///< The tally of every drained epoch.
        bool                first_table_written{false};  ///< The first-emitted-epoch table is out.
        SatIdentityCensus   sat_ids;                     ///< The satellite ids of no modelled constellation, and of SBAS.
    };

    struct NetworkRun;              // network/driver/Run.hpp
    struct NetworkEpoch;            // network/driver/Epoch.hpp

    /**
     * @brief Count this epoch's satellite ids into @c inv.sat_ids (serial, once per
     *        processed epoch, after the admission seams and before any model reads the
     *        observations).
     *
     * Epoch form (generated by scripts/nom_ep1_cut.py): the run and the epoch
     * replace the explicit parameters; the definition binds each former parameter in its preamble,
     * under its former name.
     *
     * @param run The run (network/driver/Run.hpp). Written through non-const bindings:
     *            run.ctx.param_inventory (inv).
     * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.se (se).
     *
     * The former parameters, by binding:
     *   - @p inv = run.ctx.param_inventory: The inventory.
     *   - @p se = ep.se: The synced epoch the producer processes.
     */
    void networkParamInventoryNoteSatellites(NetworkRun& run, const NetworkEpoch& ep);

    /**
     * @brief Fold this epoch's station slots (serial, after the parallel PASS B).
     *
     * Replaces @c inv.last_epoch with this epoch's tally and adds it to
     * @c inv.whole_run.  A slot whose station was rejected after the split
     * (@c StationAssembly::ok false, or @c threw) is counted in
     * @c station_epochs_rejected and kept out of the classes.  A station whose slot was not
     * filled never reached its split: it is counted in @c station_epochs_unreached, by
     * cause (not assembled, i.e. absent from @p present; else @c empty_innov,
     * @c state_mismatch, else an exception).
     *
     * @param inv     The inventory.
     * @param asm_res The epoch's per-station assembly slots.
     * @param present The stations PASS B assembled this epoch (index-aligned with
     *                @p asm_res; a shorter vector reads as absent).
     * @param week    GPS week of the epoch.
     * @param tow     GPS time of week of the epoch (s).
     */
    void networkParamInventoryDrain(NetworkParamInventory& inv,
                                    const std::vector<StationAssembly>& asm_res,
                                    const std::vector<bool>& present,
                                    int week, double tow);

    /**
     * @brief Write the table once, after the first emitted epoch.
     *
     * Logs @ref GnssProcessor::paramInventoryTable "paramInventoryTable" of the last epoch's tally (WARNING lines at warn
     * level) and appends its @c param_inventory record to the run manifest; returns at
     * once when the table is out, when @p emitted is false, or when no station was
     * counted on the last epoch.
     *
     * Epoch form (generated by scripts/nom_ep1_cut.py): the run and the epoch
     * replace the explicit parameters; the definition binds each former parameter in its preamble,
     * under its former name.
     *
     * @param run The run (network/driver/Run.hpp). Written through non-const bindings: run.ctx (ctx),
     *            run.traces (traces). Read: run.log (log), run.nc (nc).
     * @param ep The epoch (network/driver/Epoch.hpp), read only. Bindings: ep.emitted (emitted).
     *
     * The former parameters, by binding:
     *   - @p ctx = run.ctx: Run context (@c ctx.param_inventory read and marked).
     *   - @p log = run.log: The run logger.
     *   - @p traces = run.traces: Trace streams (the run manifest).
     *   - @p nc = run.nc: Network configuration (the manifest switch).
     *   - @p emitted = ep.emitted: True when this epoch reached the wire.
     */
    void networkParamInventoryEpochTail(NetworkRun& run, const NetworkEpoch& ep);

    /**
     * @brief Write the run's table in the run-end tail, next to the registry's model
     *        table, with its @c param_inventory record (scope "run"), and under it one
     *        line of the satellite-id census (@ref GnssProcessor::SatIdentityCensus "SatIdentityCensus"; a warning when an
     *        id was counted).
     *
     * @param ctx    Run context (read).
     * @param log    The run logger.
     * @param traces Trace streams (the run manifest).
     * @param nc     Network configuration (the manifest switch).
     */
    void networkParamInventoryRunEnd(const NetworkRunContext& ctx,
                                     const std::shared_ptr<spdlog::logger>& log,
                                     NetworkRunTraces& traces, const NetworkConfig& nc);

    // ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

    struct NetworkRunEndView;

    /**
     * @brief Run-end report: the receiver extra-band code delay, the troposphere gradients, parameters as armed.
     *
     * The subsystem's one row of kNetworkRunEndReports.  Its three sections, defined beside it in
     * ParamInventory.cpp, print in this order; the first two print only with their key on:
     *   - networkRxExtraBandDelayRunEnd: the receiver extra-band code delay.
     *   - networkTropoGradientRunEnd: the troposphere gradients (network.estimate_tropo_gradients).
     *   - networkParamInventoryTableRunEnd: parameters as armed, on every run.
     *
     * @param v The run at its end (network/runend/RunEnd.hpp).
     * @return 0, or the last non-zero verdict of its sections.
     */
    int networkParamInventoryRunEnd(const NetworkRunEndView& v);

    // ---- End of the run-end reports ----

    // ---- Run-end reports added after the cut (hand-written) ----

    /**
     * @brief One line of a report: its text and whether it is logged as a warning.
     */
    struct RxIfbReportLine {
        bool        warn{false};  ///< Logged at warn level (else info).
        std::string text;         ///< The line, without the prefix it is logged under (a warning has another one).
    };

    /**
     * @brief The receiver extra-band code delay report as lines: the content
     *        of networkRxExtraBandDelayRunEnd (@c GnssProcessor::networkRxExtraBandDelayRunEnd), from plain inputs so that a test can
     *        build it.
     *
     * Lines, in order:
     *  1. When the rule did not turn the drop off: one warning naming why the armed knob
     *     was inert (the satellite code biases not estimated, or no band outside a
     *     two-band pair under the frequency mode), and nothing else.
     *  2. Per governed class of @p whole_run (the inventory, the one owner of the split's
     *     dispositions): the station-epochs estimated in the local block, unobserved and
     *     held at the seed, and the stations.  A warning per class with held columns (a
     *     defect with the knob effective), and one when no governed column was estimated
     *     over the run.
     *  3. The rows left out of the receiver IFB for want of a shared satellite column, the
     *     station-epochs whose column had no other row, and the registration edges.
     *  4. The carry: the in-block folds, or the diagonal folds and withholds; the
     *     re-coupling edges and the re-seed erases; a warning naming the stations with a
     *     column estimated on more than one epoch that the carry never folded.
     *  5. Per (governed key, extra-band code family) of the carried values at run end: the
     *     station count, the median (a level the satellite-side datum realizes, so not
     *     gradeable on its own, invariant #5) and the p90 and maximum of
     *     |value - median| (the between-station spread, which the datum does not move).
     *
     * @param rule          The run's receiver IFB rule.
     * @param whole_run     The inventory's run tally.
     * @param stations      Per roster station: its name and its state.
     * @param carried       (roster station, governed key) -> carried absolute value (m).
     * @param carry_on      @c network.carry_rx_code_bias.
     * @param in_block      @c network.carry_rx_code_bias_in_block.
     * @return The lines.
     */
    std::vector<RxIfbReportLine> rxExtraBandDelayReport(
        const RxIfbRule& rule, const ParamInventoryTally& whole_run,
        const std::vector<std::pair<std::string, const RxIfbStationState*>>& stations,
        const std::map<std::pair<int, std::string>, double>& carried,
        bool carry_on, bool in_block);

} // namespace GnssProcessor
