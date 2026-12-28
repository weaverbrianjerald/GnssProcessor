#pragma once

#include "filter/StateManager.hpp"
#include "filter/CovarianceAudit.hpp"       // AmbiguityBirthTrace (processing.cov_audit)
#include "measurement/RowRules.hpp"             // RowProducts, PivotSignalMap (the row rules are free functions)
#include "model/PppModel.hpp"
#include "config/GnssConfig.hpp"
#include "common/Constants.hpp"
#include "logging/LogManager.hpp"
#include "common/PppTypes.hpp"
#include "rinex/RinexParser.hpp"
#include "filter/PivotManager.hpp"
#include "filter/DdPivotManager.hpp"
#include "measurement/StateInitializer.hpp"
#include "measurement/BssdTransform.hpp"
#include "measurement/MeasurementBuilder.hpp"
#include "aiding/AidingTypes.hpp"
#include <Eigen/Dense>
#include <memory>
#include <optional>
#include <vector>
#include <string>
#include <set>
#include <map>

namespace GnssProcessor {

    class SsrCorrectionStore;
    struct RxSatCodeBiasStore;
    struct ObsInput;
    struct ObservationEquation;
    class ParamLookup;
    struct ObsEffects;
    struct ObsTermValues;

    /**
     * @file MeasurementModel.hpp
     * @brief Builds measurement vectors, design matrices and covariance used by the Kalman filter.
     *
     * Converts PPP code and phase observations plus the current PPP state into an
     * @c EpochMeasurement.  Queries @c PppModel for corrected modeled values,
     * applies observation selection and masking, assembles the innovation vector,
     * design matrix H and noise R, and offers outlier/quality validation helpers.
     *
     * Heavy sub-tasks are delegated:
     *  - StateInitializer:  the first-epoch seeding latches and the receiver code-bias resolver
     *                       (the seed values are measurement/Seeds.hpp).
     *  - PivotManager:  pivot selection, handover, and state re-referencing.
     *  - BssdTransform:     between-satellite single-difference S-transformation.
     *
     * The implementation is split by concern:
     *  - MeasurementModel.cpp: construction and setters; computeMeasurementUpdate,
     *    the order of an epoch's steps and the row loop; hasValidGeometry;
     *    validateMeasurementUpdate; the BSSD forwarders.
     *  - MeasurementModelStates.cpp: the state pre-pass ensureRequiredStates and
     *    its members, one per state category (the table at ensureRequiredStates).
     *  - MeasurementModelRow.cpp: buildJacobianRow (the observation equation as a
     *    term list, measurement/ObservationEquation.hpp, over the state through
     *    measurement/UserParamView.hpp); also the definitions of the row rules
     *    isUsableMeasurement and the product coverage checks (free functions,
     *    measurement/RowRules.hpp).  A row's decomposition trace is the free
     *    function of measurement/RowTrace.hpp, shared with the network producer.
     *  - MeasurementModelSeeds.cpp: the first-epoch seeding of the single-receiver
     *    state (inter-system biases, phase clock, receiver code biases, the cold
     *    receiver clock) and the ambiguity seed: the values come from
     *    measurement/Seeds.hpp, this file applies them to the @c StateManager.
     *  - MeasurementModelVariance.cpp: the definition of rowVariance, the
     *    variance of one row (a free function, measurement/RowRules.hpp).
     *  - MeasurementModelDd.cpp: the baseline double-difference build, as stages.
     */

    /**
     * @class MeasurementModel
     * @brief Builds the per-epoch measurement update (innovation, design matrix H, noise R) for the Kalman filter.
     *
     * One class serves single-receiver PPP, PPP-RTK (optionally with the BSSD S-transform) and
     * the baseline double-difference build.  It runs the state pre-pass that births and prunes
     * the dynamic states, applies the first-epoch seeding latches, owns the pivot managers, and
     * assembles one row per usable (satellite, signal).  The file banner above lists how the
     * implementation is split across source files.
     */
    class MeasurementModel {
    public:
        /**
         * @brief Construct a MeasurementModel.
         *
         * @param state_manager Kalman filter state manager (owned externally).
         * @param ppp_model     Computes corrections and modeled observables.
         * @param config        Processing configuration.
         * @param log_manager   Diagnostic logging.
         */
        MeasurementModel(StateManager& state_manager,
            const PppModel& ppp_model,
            const GnssConfig& config,
            LogManager& log_manager);

        /**
         * @brief Compute the measurement update for a single epoch (single
         *        receiver: PPP, PPP-RTK and the closed-loop consumer).
         *
         * Runs, in order: the first-epoch inter-system bias and phase-clock
         * seeds (@c StateInitializer), the differencing strategy's pivot pass,
         * the state pre-pass ensureRequiredStates (@c GnssProcessor::MeasurementModel::ensureRequiredStates) (births, seeds and
         * prunes of every dynamic state category), the first-epoch receiver
         * code-bias seed, the strategy's pivot covariance freeze, then one row
         * per usable (satellite, signal): the Jacobian and predicted observable
         * (buildJacobianRow (@c GnssProcessor::MeasurementModel::buildJacobianRow)), the innovation, and the row variance; last,
         * the strategy's differencing transform (BSSD) on the assembled update.
         *
         * @param observations  This epoch's modeled observations (one per satellite).
         * @param current_state Not read: the rows are built against the state
         *        after the pre-pass, read from the @c StateManager.  Kept for the
         *        callers, which pass @c getStateVector() taken before the pre-pass.
         * @param excluded_measurements Row signatures (@c "<sat>_<signal>") that
         *        the Kalman filter's rebuild loop rejected on an earlier pass of
         *        this epoch; copied into the result so the exclusions accumulate.
         * @return The epoch's measurement update.  Its row arrays are empty when
         *         there is no observation, no valid state or no usable signal.
         *         When signals were usable but no row could be built, the
         *         innovation, variance and H arrays keep their allocated size
         *         with no satellite ids, which @ref validateMeasurementUpdate
         *         rejects as a dimension mismatch.
         */
        GnssProcessor::EpochMeasurement computeMeasurementUpdate(const std::vector<PppObservation>& observations,
            const Eigen::VectorXd& current_state,
            const std::set<std::string>& excluded_measurements = {});

        /**
         * @brief Compute a DD measurement update from two per-receiver
         *        PppModel outputs (baseline mode).
         *
         * Used when @c config.isBaselineMode() is true.  Intersects the satellites
         * observed at both receivers, picks per-constellation pivots with sticky
         * hysteresis across epochs, and forms double-differenced innovations plus a
         * full R matrix from the per-receiver residuals and variances.
         *
         * The construction reuses the existing per-receiver correction stack
         * (satellite clock, emission time, Sagnac, Shapiro, solid tide, antenna
         * PCO/PCV, stochastic model), holding the baseline measurement to the same
         * standard as PPP.  DD phase ambiguity states
         * ("DD|cons|sat_i|code|pivot") are added lazily as phase rows appear and
         * pruned when no row of the epoch references them (a satellite set, a
         * code switch, or a pivot change without the handover).  With
         * @c baseline.enable_pivot_handover a pivot change S-transforms them onto
         * the new pivot and renames them instead (@c DdPivotManager).
         *
         * @param rov_modeled  Rover output, one PppObservation per satellite.
         * @param ref_modeled  Reference output.
         * @param current_state The caller's state snapshot, taken before this
         *        call.  Not read for the update: the phase-row innovation
         *        subtracts the ambiguity from the state after this call's pivot
         *        handover, prune and births, the state the KalmanFilter updates.
         *        It is compared with that state only to count the builds it
         *        would have misled (@ref ddStaleSnapshotBuilds).
         * @param excluded_measurements Row signatures to skip, formatted
         *        @c "sat_i_<signal_token>" where the token matches
         *        @c EpochMeasurement::signal_types (@c rov_code when rov/ref agree,
         *        else @c rov/ref).  The caller carries these across rebuild passes
         *        so a row flagged on pass N stays out on pass N+1.
         * @return EpochMeasurement ready for KalmanFilter::update(); empty when too
         *         few DDs could be formed.
         */
        GnssProcessor::EpochMeasurement computeMeasurementUpdate(
            const std::vector<PppObservation>& rov_modeled,
            const std::vector<PppObservation>& ref_modeled,
            const Eigen::VectorXd& current_state,
            const std::set<std::string>& excluded_measurements = {});

        /**
         * @brief Forget DD pivot bookkeeping.  Call on baseline-mode filter
         *        reset.  No-op for PPP / PPP-RTK.  Forwards to
         *        @c DdPivotManager::reset(), which owns the sticky map and the
         *        handover logic.
         */
        void resetBaselinePivots() { dd_pivot_manager_.reset(); }

        /**
         * @brief Force a DD pivot re-rank for one constellation (KF slip).
         *
         * Called by the baseline driver when the coherent pivot-slip detector in
         * @c KalmanFilter flags @p cons.  The next @c buildDdMeasurement re-ranks
         * that constellation's pivot, excluding @p exclude_sats (the offset pivot
         * plus any co-disturbed satellites) so the new pivot is clean; existing DD
         * ambiguities are S-transformed onto it by @c DdPivotManager (integer
         * cycles preserved).  No-op for PPP / PPP-RTK.
         *
         * @param cons         Constellation name (e.g. "GPS") whose pivot is re-ranked.
         * @param exclude_sats Satellite IDs (e.g. "G09") barred from the re-rank candidates.
         */
        void requestBaselinePivotRerank(const std::string& cons,
                                        const std::set<std::string>& exclude_sats) {
            dd_pivot_manager_.requestForcedRerank(cons, exclude_sats);
        }

        /**
         * @brief DD ambiguity keys whose float will not round to integer.
         *
         * A DD ambiguity is integer-cycle only when all four observations
         * (rov_i, rov_p, ref_i, ref_p) use the same RINEX code; in that
         * configuration both the receiver phase bias and the satellite phase
         * bias terms cancel pairwise.  Any other combination (rover/reference
         * mismatch on a row, rover code switching between sat_i and pivot, or
         * reference code switching) leaves a residual IFB / DCB term that the
         * float ambiguity absorbs as a non-integer offset.
         *
         * Populated each epoch by the DD overload of
         * @c computeMeasurementUpdate.  The set is rebuilt from scratch
         * every call; do not cache it across calls.  Consumed by
         * @c AmbiguityResolver::resolveDd to exclude these keys from
         * the integer-fixing candidate set.
         *
         * @return Const reference to the set of DD ambiguity keys that
         *         must remain float (key format
         *         @c "DD|cons|sat_i|rov_code|pivot").
         */
        const std::set<std::string>& getNonIntegerCapableDdAmbiguityKeys() const {
            return non_integer_capable_dd_ambiguity_keys_;
        }

        /**
         * @brief The DD builds whose caller snapshot had the state's size but
         *        not its values after the build's own state writes.
         *
         * Counted by the DD overload of @c computeMeasurementUpdate, one per
         * build (a rebuild pass is a build).  These are the builds whose phase
         * innovations would differ if they read the snapshot instead of the state
         * after the build's own writes (a pivot handover that changes no state
         * size, or a prune balanced by births).  Zero for PPP and PPP-RTK.
         *
         * @return The count since construction.
         */
        size_t ddStaleSnapshotBuilds() const { return dd_stale_snapshot_builds_; }

        /**
         * @brief Validate an @c EpochMeasurement before Kalman processing.
         *
         * Checks that the innovation, variance, H, satellite-id and signal-type
         * dimensions agree with each other and with the state size, and that
         * every innovation, variance and H row is finite with a positive
         * variance.  An innovation above 100 m is logged as a warning and does
         * not fail the check.
         *
         * @param measurement The assembled update.
         * @return True when the update may be passed to the Kalman filter.
         */
        bool validateMeasurementUpdate(const EpochMeasurement& measurement) const;

        /**
         * @brief Set the body-to-ECEF attitude matrix for tightly-coupled Jacobians.
         *
         * @param C_b_e Current body-to-ECEF rotation matrix.
         * @param f_b_corrected Bias-corrected specific force in body frame (m/s²).
         */
        void setImuState(const Eigen::Matrix3d& C_b_e,
                         const Eigen::Vector3d& f_b_corrected);

        /**
         * @brief Append one independent aiding measurement row (ZUPT/baro/...).
         *
         * Grows the finalized @p update's innovation/R_v/H by one row and
         * appends the row's @c label / @c signal to satellite_ids /
         * signal_types, so the dimension invariant holds and KF outlier keys
         * never collide with GNSS rows.  The row's jacobian must span the full
         * state (size == H columns); a size mismatch throws
         * @c std::invalid_argument.  When H has no columns yet, the row's size
         * sets the width.
         *
         * Throws @c std::runtime_error if @p update.R_full is populated (BSSD/DD
         * active): a diagonal append after R_full is set would silently drop the
         * SD cross-covariance via the KF's R_v fallback.  Row-contributing aiding
         * sources are therefore restricted to undifferenced PPP / loosely-coupled
         * GNSS until a block-diagonal R_full augmentation is added.
         *
         * @param update Finalized epoch measurement (grown in place).
         * @param row    Aiding row (jacobian over full state, innovation, variance, label).
         */
        static void appendAidingRow(EpochMeasurement& update,
                                    const AidingMeasurementRow& row);

        /**
         * @brief Register ambiguity keys that must survive the per-epoch
         *        prune even when their signal produced no observation.
         *
         * @c ensureRequiredStates deletes any ambiguity state whose key is
         * absent from this epoch's observations (prune on first miss).  A
         * phase ambiguity held across a short tracking outage by the
         * soft-LLI / gap bridge (@c SoftLliBridge), pending a TurboEdit
         * @c snapshot + dN·λ repair, must be exempt: deleting it and reseeding
         * from the post-gap (possibly slipped) carrier on return would discard
         * the pre-gap state the repair restores.  The protected keys are
         * unioned into the prune keep-set, and their satellites into the
         * ionosphere-state keep-set (uncombined mode), each epoch until the
         * hold resolves.
         *
         * The caller refreshes this set every epoch from
         * @c SoftLliBridge::heldKeys(), the same source that seeds the KF
         * measurement exclusion, so protection and exclusion stay consistent.
         * An empty set (the default, and whenever nothing is held) gives the
         * plain prune behavior.
         *
         * @param keys Ambiguity keys (e.g. @c "G03_L2W") to protect.
         */
        void setProtectedAmbiguityKeys(std::set<std::string> keys) {
            protected_ambiguity_keys_ = std::move(keys);
        }

        /**
         * @brief Factors on the variance of the phase rows of the named satellites, applied to the
         *        undifferenced rows of every @ref computeMeasurementUpdate call until the next set.
         *
         * Written by the real-time engine under @c filter.measurement_noise.float_phase_scale (the
         * receiver's own phase factor on satellites whose ambiguities are float, see
         * realtime/FloatPhaseScale.hpp), before the between-satellite transform, so the transform
         * carries the scaled variances.  An empty map (the default) changes nothing.
         *
         * @param scale Satellite to factor on its phase rows' variance.
         */
        void setPhaseVarianceScale(std::map<std::string, double> scale) {
            phase_variance_scale_ = std::move(scale);
        }

        /**
         * @brief Get the current BSSD pivot satellite for each constellation.
         *
         * @return Const reference to the pivot map, keyed by constellation name (e.g. "GPS"),
         *         valued by the pivot satellite ID (e.g. "G09").  Empty before any pivot is
         *         selected.  A live view: its contents change when pivots are re-selected.
         */
        const std::map<std::string, std::string>& getBssdPivotSatellites() const {
            return pivot_manager_.getPivotSatellites();
        }

        /**
         * @brief Access the pivot manager (for external components that need pivot info).
         *
         * @return Mutable reference to the model's @c PivotManager; owned by this model.
         */
        PivotManager& getPivotManager() { return pivot_manager_; }

        /**
         * @brief Read-only access to the pivot manager.
         *
         * @return Const reference to the model's @c PivotManager; owned by this model.
         */
        const PivotManager& getPivotManager() const { return pivot_manager_; }

        /**
         * @brief Access the state initializer (for shared helpers like resolveReceiverBias).
         *
         * @return Mutable reference to the model's @c StateInitializer; owned by this model.
         */
        StateInitializer& getStateInitializer() { return state_initializer_; }

        /**
         * @brief Read-only access to the state initializer.
         *
         * @return Const reference to the model's @c StateInitializer; owned by this model.
         */
        const StateInitializer& getStateInitializer() const { return state_initializer_; }

        /**
         * @brief The float ambiguity a phase signal of a satellite is born at (m): its
         *        observation less the terms the ambiguity seed knows, at state vector @p x.
         *
         * The seed @c ensureRequiredStates births and re-seeds with, and that the
         * Kalman filter's outlier response, the cycle-slip repair and the pivot
         * handover re-seed with.  Absolute (an undifferenced ambiguity): the caller makes
         * it relative to a pivot or divides it by a wavelength.  See measurement/Seeds.hpp.
         *
         * @param obs      The satellite's modeled observation.
         * @param ref_type The phase signal, or an iono-free pair of phase signals.
         * @param x        The state vector to evaluate the terms at.
         * @return The seed (m); 0 when the signal has no observed or modeled value.
         */
        double ambiguitySeed(const PppObservation& obs, const std::string& ref_type,
                             const Eigen::VectorXd& x) const;

        /**
         * @brief The equation inputs of an ambiguity seed: this model's row inputs with
         *        the GLONASS FDMA bands taken at channel 0, the number the ambiguity seed
         *        has always used, or under @c estimation.seed_full_equation at the
         *        satellite's own channel, as the rows take them.
         *
         * For a caller that re-seeds an ambiguity without holding the model (the pivot
         * handover); pass it to @c seedAmbiguityOfState.
         *
         * @return Non-owning references into this model.
         */
        ObsInput ambiguitySeedInput() const;

        /**
         * @brief The equation inputs of the residual seeds (inter-system bias, cold clock,
         *        phase clock, receiver code biases, slant ionosphere): this model's row
         *        inputs with the frequency helper of the state initializer, whose GLONASS
         *        channels are the default table, the number those seeds have always used, or
         *        under @c estimation.seed_full_equation the rows' own helper.
         * @return Non-owning references into this model.
         */
        ObsInput residualSeedInput() const;

        /**
         * @brief How far this epoch's receiver clock is from the receiver clock of the state
         *        vector as it is now: the clock a satellite code-bias state born after the first
         *        epoch is seeded against (@ref ensureSatCodeBiasStates, undifferenced).
         *
         * measurement/Seeds.hpp's @c seedClockShift over this model's state, with the rows'
         * equation inputs (@ref obsInput, as the innovation a seed is formed from) and the rule
         * @c codeBiasPublished of measurement/RowRules.hpp.  Logs the value at debug level.
         *
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @return The shift (m); 0 when no code row with a published bias had an equation.
         */
        double epochClockShift(const std::vector<PppObservation>& observations,
                               const std::string& epoch_prefix) const;

        /**
         * @brief Inject a non-owning SSR-correction store override (DI seam for
         *        the PPP-RTK closed-loop harness).
         *
         * The SSR satellite code/phase-bias term in @c buildJacobianRow and the
         * @c ssrCoversCodeSignal presence check default to the process-wide
         * @c SsrCorrectionStore singleton (empty in post-processing, so no SSR is
         * applied).  The network closed-loop consumer points this at the store
         * owned by the producer, so a held-out station consumes the network's
         * freshly emitted satellite phase bias.  @c nullptr (the default)
         * restores the singleton; every non-harness caller is byte-identical.
         *
         * @param store Non-owning store pointer (must outlive this object) or
         *        @c nullptr for the singleton.
         */
        void setSsrStore(const SsrCorrectionStore* store) { ssr_store_override_ = store; }

        /**
         * @brief Inject the .BIA clock-reference observables the receiver code biases are
         *        referenced to (the test seam of the receiver code-bias resolver).
         *
         * The resolver, the Jacobian row and the code-bias seed read these per constellation
         * letter; by default they are the process-wide product cache's, which a unit test
         * cannot fill without loading a product.  @c nullptr (the default) restores the cache.
         *
         * @param refs Non-owning map (must outlive this object) or @c nullptr for the cache.
         */
        void setClockRefs(const ClockRefMap* refs) { clock_refs_override_ = refs; }

        /**
         * @brief Give the model the receiver-satellite code-bias store a state is born from.
         *
         * With a store, a receiver-satellite code-bias state whose (satellite, signal) has an
         * entry is born with the entry's value and its sigma grown by the random walk over the
         * entry's age (@c storedRxSatCodeBiasPrior); every other state is born at the prior.
         * The caller has already checked that the store belongs to this receiver and bias
         * source.  @c nullptr (the default): no store.
         *
         * @param store Non-owning store pointer (must outlive this object) or @c nullptr.
         */
        void setRxSatCodeBiasStore(const RxSatCodeBiasStore* store) { rx_sat_store_ = store; }

        /**
         * @brief One code or phase row's prediction on parameters of the caller's choice.
         *
         * The observation equation with this model's inputs (configuration, tables, SSR store), for a caller that
         * has no filter behind it: the network's own values at a place stand in for the states.
         *
         * @param obs     The satellite's modeled observation.
         * @param signal  The signal (a RINEX code).
         * @param params  The caller's parameters.
         * @param effects The terms to add up.
         * @param terms   Out: the value of each term.
         * @return The predicted observable (m), or nothing when the row cannot be built.
         */
        std::optional<double> predictRow(const PppObservation& obs, const std::string& signal, const ParamLookup& params,
                                         ObsEffects effects, ObsTermValues& terms) const;

    private:
        // -------------------------------------------------------------------
        // Core dependencies (non-owning references)
        // -------------------------------------------------------------------

        StateManager& state_manager_;
        const PppModel& ppp_model_;
        const GnssConfig& config_;
        LogManager& log_manager_;

        /// One line per ambiguity seed (processing.cov_audit; measure only).
        AmbiguityBirthTrace amb_birth_;

        /// Non-owning SSR store override; nullptr -> process-wide singleton.
        /// Set via setSsrStore() for the closed-loop consumer (see header).
        const SsrCorrectionStore* ssr_store_override_{ nullptr };

        /// Resolve the active SSR store (override when set, else the singleton).
        /// Defined in the .cpp where the full type is visible.
        const SsrCorrectionStore& ssrStore() const;

        /// Non-owning clock-reference override; nullptr -> the product cache's map.
        /// Set via setClockRefs() (unit tests).
        const ClockRefMap* clock_refs_override_{ nullptr };

        /// Non-owning receiver-satellite code-bias store the births read; nullptr: none.
        /// Set via setRxSatCodeBiasStore().
        const RxSatCodeBiasStore* rx_sat_store_{ nullptr };

        /// Resolve the active clock-reference observables (override when set, else the
        /// product cache's).  Defined in the .cpp.
        const ClockRefMap& clockRefs() const;

        // -------------------------------------------------------------------
        // Delegate components
        // -------------------------------------------------------------------

        /// First-epoch state seeding (ISB, phase clock, DCB/IFB).
        StateInitializer state_initializer_;

        /// BSSD pivot satellite manager (selection, handover, re-referencing).
        PivotManager pivot_manager_;

        /// BSSD S-transformation (differencing operator).  Used by both
        /// PPP-RTK (apply() in place) and baseline DD (the static
        /// differenceBrsd(), called by the row builder).
        BssdTransform bssd_transform_;

        /// Baseline-mode pivot manager.  Owns the per-constellation
        /// sticky map, performs sticky-or-rerank selection each epoch,
        /// and applies the DD pivot-handover S-transform on changes.
        /// The SD path's @c PivotManager is the counterpart for PPP-RTK.
        DdPivotManager dd_pivot_manager_;
        /// DD ambiguity keys (format "DD|cons|sat_i|rov_code|pivot") for
        /// rows that fail strict four-way RINEX-code equality across the
        /// four observations in the DD.  Those rows carry residual
        /// receiver IFB and/or satellite DCB terms that prevent the
        /// float from being integer-cycle.  Rebuilt every DD epoch from
        /// the current row set so the snapshot is always consistent
        /// with the active state.  Consumed by AmbiguityResolver::resolveDd
        /// to keep these ambiguities out of the integer-fixing candidate
        /// set.
        std::set<std::string> non_integer_capable_dd_ambiguity_keys_;

        /// DD builds whose caller snapshot had the state's size but not its
        /// values after the build's state writes (@ref ddStaleSnapshotBuilds).
        size_t dd_stale_snapshot_builds_{ 0 };

        /// Ambiguity keys exempt from the @c ensureRequiredStates prune
        /// while their signal is in a tracking outage, held by the
        /// soft-LLI / gap bridge pending a TurboEdit integer repair.
        /// Refreshed each epoch via @c setProtectedAmbiguityKeys; empty
        /// unless something is held.
        std::set<std::string> protected_ambiguity_keys_;
        /// Satellite to factor on its phase rows' variance (setPhaseVarianceScale); empty = unchanged.
        std::map<std::string, double> phase_variance_scale_;

        /// Measurement-differencing strategy (None / BetweenSatellite /
        /// DoubleDifference), selected once from config via
        /// @c MeasurementBuilderFactory.  Drives the mode-specific pre/post
        /// passes through polymorphic hooks instead of inline config-flag
        /// branches.  The strategies call back into the (private) building
        /// blocks of this class, so they are declared @c friend below.
        std::unique_ptr<MeasurementDifferencingStrategy> differencing_;

        friend class UndifferencedMeasurementBuilder;
        friend class BssdMeasurementBuilder;
        friend class DdMeasurementBuilder;

        // -------------------------------------------------------------------
        // Per-instance helpers
        // -------------------------------------------------------------------

        PppUtils ppp_utils_;  ///< Frequency/wavelength helpers.

        /// Epoch at which the BSSD pivot handover last ran.  Rebuild passes
        /// within the same epoch (outlier-triggered) keep the pivot fixed so
        /// the SD ambiguities stay consistent; the one exception is a pending
        /// forced handover from the KF post-fit residual detector, which
        /// re-enters the handover in forced-only mode.
        GnssTime last_pivot_epoch_{};

        /// Per-constellation set of full RINEX-3 signal codes covered by the
        /// BSSD pivot.  Rebuilt at the start of each computeMeasurementUpdate()
        /// call (in the BSSD pre-pass) from the pivot satellite's observed
        /// signals.
        ///
        /// Per-signal (not per-band) granularity is required by the BSSD
        /// per-signal grouping in @c BssdTransform: a non-pivot's L1C is
        /// SD-eligible only if the pivot also tracks L1C, even when the pivot
        /// tracks L1W on the same band.  A band-level filter would admit the
        /// non-pivot's L1C, leave it singleton at SD time, and leave the
        /// ambiguity state with no measurement update.
        ///
        /// Key: constellation ("GPS"), Value: set of signals
        /// ({"L1W","L1C","C1W","C1C","L2W","C2W",...}).
        PivotSignalMap bssd_pivot_signals_;

        /// Per-satellite NL reference band for the @c StateAmbiguityBasis::NlWl
        /// path.  Cleared and rebuilt by @c ensureRequiredStates every epoch as
        /// the lowest-numbered band observed that epoch, and consumed by
        /// @c buildJacobianRow to resolve which NL state a satellite's phase
        /// observation projects onto (@c BssdTransform re-derives the reference
        /// band from the NL state keys and does not read this map).  The
        /// NL/WL state keys contain the reference band, so a change of reference
        /// band creates new keys and the old states are pruned.  Empty when
        /// basis == PerBand.  Key: satellite ID; Value: RINEX band digit (e.g. '1').
        std::map<std::string, char> nlwl_ref_band_;

        // Tightly-coupled IMU state (set per-epoch via setImuState())
        Eigen::Matrix3d tc_C_b_e_ = Eigen::Matrix3d::Identity();
        Eigen::Vector3d tc_f_b_ = Eigen::Vector3d::Zero();

        // -------------------------------------------------------------------
        // Row rules (free functions of measurement/RowRules.hpp)
        // -------------------------------------------------------------------

        /**
         * @brief The configuration, product tables and SSR store the row rules read
         *        (measurement/RowRules.hpp), resolved now: the store is the override when
         *        one is set, else the process-wide singleton.
         * @return Three non-owning references into this model's dependencies.
         */
        RowProducts rowProducts() const { return RowProducts{config_, ppp_model_, ssrStore()}; }

        // -------------------------------------------------------------------
        // First-epoch seeding (MeasurementModelSeeds.cpp)
        //
        // Each member asks measurement/Seeds.hpp for the values from the first
        // epoch's observations and applies them to the state manager.  The
        // callers latch them (StateInitializer).
        // -------------------------------------------------------------------

        /**
         * @brief Seed the inter-system biases from the first epoch's code residuals.
         *
         * The median code residual of each constellation less the time reference's.
         * Logs the warning that the time reference has no code observation.
         *
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @return True when the time reference had code (the seeds are final); false
         *         to retry next epoch.  Latch on true only: latching on false would
         *         leave every non-reference bias at 0 when the reference joins later.
         */
        bool initializeInterSystemBiases(const std::vector<PppObservation>& observations,
                                         const std::string& epoch_prefix);

        /**
         * @brief Seed the phase-clock offset from the code-minus-phase residual
         *        difference, and tighten its covariance to the seed's accuracy.
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         */
        void initializePhaseClockOffset(const std::vector<PppObservation>& observations,
                                        const std::string& epoch_prefix);

        /**
         * @brief Seed the receiver DCB and IFB states from the cross-band code residual
         *        differences, or from the warm resume's restored linearization points.
         *
         * Must run after ensureRequiredStates (@c GnssProcessor::MeasurementModel::ensureRequiredStates) has created the states and seeded the
         * slant ionosphere.  Counts each covered key of the restore on the state
         * initializer's out-slots.
         *
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         */
        void initializeCodeBiases(const std::vector<PppObservation>& observations,
                                  const std::string& epoch_prefix);

        // -------------------------------------------------------------------
        // State pre-pass (MeasurementModelStates.cpp)
        // -------------------------------------------------------------------

        /**
         * @brief Ensure that every dynamic state the current epoch requires
         *        exists in the StateManager, seeded, and prune the rest.
         *
         * Covers the slant ionosphere, the phase colour (network), the
         * per-band or NL/WL ambiguities (with the BSSD pivot-relative seeds),
         * the receiver code biases and the satellite code biases; also runs
         * the network cold receiver-clock pre-seed, marks the ambiguities AR
         * may not fix, and warns on a band count above the frequency mode.
         * A driver: one member per state category below, called in this
         * order, over one working value (@ref RequiredStates).
         *
         * @par The state pre-pass, in call order
         *
         * Each row is one call of the driver.  "Gate" is what makes the state
         * required this epoch (a required state that does not exist is born; one
         * that is no longer required is pruned by its category's prune); "seed"
         * the value it is born with; "initial variance" the diagonal it is born
         * with.  Rows marked "no state" collect or check and write no state.
         *
         * | # | member                        | category                        | gate                                                        | seed                                                   | initial variance                                   |
         * |---|-------------------------------|---------------------------------|-------------------------------------------------------------|--------------------------------------------------------|----------------------------------------------------|
         * | 1 | collectRequiredStates         | keep sets (no state)            | a code or phase signal the BSSD pivot tracks (a)            |                                                        |                                                    |
         * | 2 | addHoldProtectedKeys          | keep sets (no state)            | a key the soft-LLI / gap bridge holds                       |                                                        |                                                    |
         * | 3 | collectNlWlKeys               | NL/WL keys (no state)           | NL/WL basis                                                 |                                                        |                                                    |
         * | 4 | ensureIonosphereStates        | slant ionosphere                | uncombined; a code or phase row of the satellite            | seedIonosphere (Seeds.hpp), else 0 (b)                 | (initial_std.ionosphere x s)^2 / sin^2(el) (c)     |
         * | 5 | ensurePhaseColourStates       | phase colour (network)          | network.phase_colour_state; an uncombined phase row         | 0                                                      | network.phase_colour_sigma_zen_m^2                 |
         * | 6 | preseedColdReceiverClock      | receiver clock (network)        | network.cold_clock_seed, until a seed succeeds (no birth)   | median GPS code residual (seedColdClock)               | unchanged                                          |
         * | 7 | computePivotSeeds             | BSSD pivot seeds (no state)     | BSSD                                                        | ambiguitySeed per pivot signal                         |                                                    |
         * | 8 | ensurePerBandAmbiguities      | ambiguity, per band             | per-band basis; a phase key, new or pending reseed          | ambiguitySeed, pivot-relative under BSSD (d)           | substituted-ATX override, else 1000 m (e)          |
         * | 9 | ensureNlWlAmbiguities         | ambiguity, NL and WL            | NL/WL basis; as row 8                                       | ambiguitySeed / wavelength, in cycles (d)              | as row 8 (the same number, on a state in cycles)   |
         * | - | pruneAmbiguitiesExcept        | ambiguity prune (in the driver) | a key not in the keep set (rows 1 to 3)                     |                                                        |                                                    |
         * |10 | warnAmbiguityBandCount        | band count (no state)           | per-band basis; Dual or Triple                              |                                                        |                                                    |
         * |11 | markUnresolvableAmbiguities   | AR eligibility flags            | per-band basis (f)                                          |                                                        |                                                    |
         * |12 | ensureReceiverCodeBiasStates  | receiver code bias              | estimate_ifb, uncombined; a code row with a bias key (g)    | 0, then initializeCodeBiases once (seedCodeBias)       | initial_std.code_bias^2                            |
         * |13 | ensureSatCodeBiasStates       | satellite code bias (user path) | estimate_sat_biases, not the network; uncovered code (h)    | the sat-bias cache, else the row's innovation (i)      | the cached variance, else initial_std.sat_bias^2   |
         * |14 | ensureRxSatCodeBiasStates     | receiver-satellite code bias    | estimate_rx_sat_code_bias, not the network; covered code (j)| the store entry (k), else 0                            | the entry's, else initial_std.rx_sat_code_bias^2   |
         *
         * Notes.  (a) GLONASS is skipped under BSSD unless enable_glonass_bssd.
         * (b) The geometry-free code pair with .BIA coverage; on the network the
         * LV-1 seed frame reframes it when installed.  (c) s = 1, or 10 when the
         * seed is 0 for want of a covered pair; sin^2(el) when the elevation is
         * known.  (d) The pivot's own state is 0; the others subtract the pivot's
         * seed of the same signal (row 7).  On a reseed the value is replaced and
         * the variance is the one the reset set.  (e)
         * model_corrections.ambiguity_std_substituted_atx when
         * loosen_amb_q_for_substituted_atx is on and the signal's ATX was
         * substituted, else GnssConfig::getAmbiguityStd() (filter.initial_std.ambiguity,
         * 1000 m by default).  (f) GLONASS under BSSD; a signal without applied
         * phase-bias coverage; an iono-free pair also without receiver ATX.
         * (g) The key from StateInitializer::resolveReceiverBias (DCB, IFB, ISC,
         * or GLONASS per-slot IFB; the GLONASS network keeps per-slot keys only).
         * (h) A raw code (uncombined) or iono-free code pair without .BIA or SSR
         * coverage that the BSSD pivot tracks; an uncombined GLONASS signal with a
         * per-slot IFB key is excluded.  The network producer allocates its
         * satellite code biases itself (network/assembly/SharedAdmission.hpp).  (i) From
         * buildJacobianRow, taken against this epoch's receiver clock (epochClockShift), or
         * under BSSD re-referenced to the pivot's innovation.
         * (j) A raw code (uncombined) of a satellite of a constellation in
         * estimation.rx_sat_code_bias_systems whose published bias is applied (.BIA or SSR
         * coverage, the test of (h) reversed) and that the BSSD pivot tracks; never pruned.
         * A pair that loses its coverage gets the state of row 13 beside this one, until the coverage returns.
         * (k) The store's value, with the store's sigma grown by the random walk over the age
         * of the entry (setRxSatCodeBiasStore).
         *
         * The network producer's own parameters (shared satellite clock, phase bias
         * and code bias, and the station's local states) are not born here: the network
         * station has its own set (network/state/StationParams.hpp).
         *
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix (empty: the log pattern carries the time).
         */
        void ensureRequiredStates(const std::vector<PppObservation>& observations,
            const std::string& epoch_prefix);

        /// The pre-pass's working value: its configuration flags, and the keep
        /// sets and pivot seeds its members collect for the members that follow.
        /// Defined in MeasurementModelStates.cpp, the only file that uses it.
        struct RequiredStates;

        /**
         * @brief Collect what the epoch requires (no state written): the slant
         *        ionosphere satellites, the per-band ambiguity keys, the NL/WL
         *        phase signals and the phase-colour satellites, from the code and
         *        phase signals the BSSD pivot tracks (GLONASS skipped under BSSD
         *        unless enable_glonass_bssd).
         * @param observations This epoch's modeled observations.
         * @param need         The working value (filled).
         */
        void collectRequiredStates(const std::vector<PppObservation>& observations,
                                   RequiredStates& need) const;

        /**
         * @brief Hold-protected ambiguities (soft-LLI / gap bridge): the held keys
         *        join the ambiguity keep set and, uncombined, their satellites the
         *        ionosphere keep set, so the prune keeps the pre-gap states.
         * @param need The working value (keep sets extended).
         */
        void addHoldProtectedKeys(RequiredStates& need) const;

        /**
         * @brief NL/WL ambiguity keys (NL/WL basis): per satellite the reference
         *        band (the lowest band observed, kept in @c nlwl_ref_band_), one
         *        NL key, and one WL key per other band.
         * @param need The working value (ambiguity keep set extended).
         */
        void collectNlWlKeys(RequiredStates& need);

        /**
         * @brief Slant ionosphere (uncombined): born for each satellite with a
         *        code or phase row; seeded from the geometry-free code pair
         *        (@c seedIonosphere, reframed by the
         *        network's LV-1 seed frame when installed), else 0 with ten times
         *        the initial std; pruned to the keep set.
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @param need         The working value.
         */
        void ensureIonosphereStates(const std::vector<PppObservation>& observations,
                                    const std::string& epoch_prefix,
                                    const RequiredStates& need);

        /**
         * @brief Phase colour (network only: network.phase_colour_state):
         *        born for each satellite with an uncombined phase row;
         *        seeded 0 with variance phase_colour_sigma_zen_m squared; pruned
         *        to the keep set.
         * @param need The working value.
         */
        void ensurePhaseColourStates(const RequiredStates& need);

        /**
         * @brief Cold receiver-clock pre-seed (network only:
         *        network.cold_clock_seed, once per station): no birth; seeds the
         *        receiver clock from the median GPS code residual
         *        (@c seedColdClock) before any
         *        ambiguity is seeded.
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         */
        void preseedColdReceiverClock(const std::vector<PppObservation>& observations,
                                      const std::string& epoch_prefix);

        /**
         * @brief BSSD pivot seeds (no state written): each pivot's absolute
         *        ambiguity seed per signal (@ref ambiguitySeed),
         *        in cycles as NL and WL on the NL/WL basis; the non-pivot
         *        ambiguities are seeded relative to them.
         * @param observations This epoch's modeled observations.
         * @param need         The working value (pivot seeds filled).
         */
        void computePivotSeeds(const std::vector<PppObservation>& observations,
                               RequiredStates& need) const;

        /**
         * @brief Per-band ambiguities: born for each phase key of the keep set,
         *        or re-seeded when pending reseed; seeded from
         *        @ref ambiguitySeed (minus the pivot's seed
         *        under BSSD, 0 for the pivot); initial std from the substituted-ATX
         *        override, else the StateManager default.
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @param need         The working value.
         */
        void ensurePerBandAmbiguities(const std::vector<PppObservation>& observations,
                                      const std::string& epoch_prefix,
                                      const RequiredStates& need);

        /**
         * @brief NL/WL ambiguities (NL/WL basis): one NL (cycles on the reference
         *        band) and one WL per other band, born or re-seeded as the
         *        per-band ambiguities; seeded from
         *        @ref ambiguitySeed over the wavelengths
         *        (pivot-relative under BSSD).
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @param need         The working value.
         */
        void ensureNlWlAmbiguities(const std::vector<PppObservation>& observations,
                                   const std::string& epoch_prefix,
                                   const RequiredStates& need);

        /**
         * @brief Band-count check (no state written; per-band basis): warns for a
         *        satellite whose ambiguity keep set has more bands than the
         *        frequency mode admits (Dual 2, Triple 3).
         * @param epoch_prefix Log prefix.
         * @param need         The working value.
         */
        void warnAmbiguityBandCount(const std::string& epoch_prefix,
                                    const RequiredStates& need) const;

        /**
         * @brief AR eligibility (per-band basis): clears the unresolvable marks,
         *        then marks the ambiguities AR may not fix (GLONASS under BSSD; a
         *        signal without applied phase-bias coverage; an iono-free pair
         *        also without receiver ATX on both signals).
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @param need         The working value.
         */
        void markUnresolvableAmbiguities(const std::vector<PppObservation>& observations,
                                         const std::string& epoch_prefix,
                                         const RequiredStates& need);

        /**
         * @brief Receiver code biases (estimate_ifb, uncombined): born for each
         *        code signal whose receiver-bias rule
         *        (@c StateInitializer::resolveReceiverBias) gives a key (the
         *        GLONASS network keeps per-slot IFB keys only); seeded 0, then
         *        once at the first epoch by @c initializeCodeBiases; pruned to the
         *        keep set.
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         */
        void ensureReceiverCodeBiasStates(const std::vector<PppObservation>& observations,
                                          const std::string& epoch_prefix);

        /**
         * @brief Satellite code biases (estimate_sat_biases; user path, the
         *        network producer allocates its own in
         *        network/assembly/SharedAdmission.hpp): born for each code signal (raw,
         *        or iono-free pair) without .BIA or SSR coverage that the BSSD
         *        pivot tracks; restored from the sat-bias cache, else seeded from
         *        the row's innovation taken against this epoch's receiver clock
         *        (@ref epochClockShift; re-referenced to the pivot under BSSD);
         *        pruned to the keep set, into the cache.
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @param need         The working value.
         */
        void ensureSatCodeBiasStates(const std::vector<PppObservation>& observations,
                                     const std::string& epoch_prefix,
                                     const RequiredStates& need);

        /**
         * @brief Receiver-satellite code biases (estimation.estimate_rx_sat_code_bias; user
         *        filter only, uncombined): born, at the first processed epoch of the pair, for
         *        each raw code signal of a satellite of a configured constellation whose
         *        published bias is applied (.BIA or SSR coverage) and that the BSSD pivot
         *        tracks; value 0 and the prior, or the store's value and its aged sigma.
         *        Never pruned.
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @param need         The working value.
         */
        void ensureRxSatCodeBiasStates(const std::vector<PppObservation>& observations,
                                       const std::string& epoch_prefix,
                                       const RequiredStates& need);

        // -------------------------------------------------------------------
        // One row: geometry and the observation equation
        // (MeasurementModelRow.cpp; hasValidGeometry in MeasurementModel.cpp)
        // -------------------------------------------------------------------

        /**
         * @brief The row loop's per-satellite geometry gate: a finite satellite
         *        position beyond Constants::SATELLITE_RADIUS_MIN, a finite range of
         *        at least 1.5e7 m, an elevation at or above the mask, a finite
         *        line of sight of norm at least 0.5, and a finite positive wet
         *        mapping function.
         *
         * Logs the failing check (warn; debug for the elevation mask).  The
         * network producer's shared-parameter admission repeats the five checks
         * without the logs, so the shared columns it allocates are the ones the
         * rows write.
         *
         * @param obs          The satellite's modeled observation.
         * @param epoch_prefix Log prefix.
         * @return True when the satellite's rows may be built.
         */
        bool hasValidGeometry(const PppObservation& obs,
                              const std::string& epoch_prefix) const;

        /**
         * @brief Build one row of H and the predicted observable: the
         *        single-receiver observation equation.
         *
         * Code and phase rows: the term list of the observation equation
         * (@c observationEquation, measurement/ObservationEquation.hpp) over this
         * model's state vector (@c UserParamView), summed for the predicted
         * observable and scattered into the row.  The terms are the a-priori model
         * value, the range correction for the position's offset from the
         * linearization point, and one per estimated or applied quantity: zenith
         * wet delay, receiver clock (no column under BSSD), phase clock (phase
         * rows), troposphere gradients, inter-system bias, slant ionosphere
         * (uncombined; +alpha on code, -alpha on phase), receiver code bias (code,
         * estimate_ifb), satellite code bias (estimate_sat_biases), the network
         * producer's satellite phase bias, receiver phase bias and satellite clock,
         * the SSR satellite bias (no state; not on the network producer), the
         * ambiguity (phase; per band, or lambda_b (NL - s WL) on the NL/WL basis)
         * and the network's phase colour.  Doppler rows (buildDopplerRow (@c GnssProcessor::MeasurementModel::buildDopplerRow)):
         * velocity, clock rate, inter-system rate and the tightly coupled IMU
         * partials.  At trace level a code or phase row prints its decomposition
         * (@c traceRowDecomposition, measurement/RowTrace.hpp).
         *
         * The network producer builds its rows from the same equation over a
         * station's own parameter set (network/assembly/StationRows.hpp), not
         * through this member.
         *
         * @param obs        The satellite's modeled observation.
         * @param ref_type   The signal (a RINEX code, or an iono-free pair "a_b").
         * @param x          The state vector the row is evaluated at.
         * @param state_size The number of state columns (the row's length).
         * @param jacobian   Out: the row of H.
         * @param predicted  Out: the predicted observable (m).
         * @return False when the row cannot be built: a Doppler row without a
         *         velocity state, or a phase row whose ambiguity state (or, on
         *         the NL/WL basis, reference band or wavelength) is missing, or a
         *         row whose satellite or signal text is not a canonical RINEX id
         *         where a state key must be formed from it.
         */
        bool buildJacobianRow(const PppObservation& obs,
            const std::string& ref_type,
            const Eigen::VectorXd& x,
            size_t state_size,
            Eigen::VectorXd& jacobian,
            double& predicted) const;

        /**
         * @brief What the observation equation reads besides the observation and the
         *        state: this model's configuration, tables, SSR store, frequency
         *        helper, receiver-bias resolver and NL/WL reference bands.
         * @return Non-owning references into this model.
         */
        ObsInput obsInput() const;

        /**
         * @brief The Doppler row: velocity, receiver clock rate, inter-system rate and,
         *        with tightly coupled IMU, the attitude and accelerometer-bias partials.
         * @param obs       The satellite's modeled observation.
         * @param ref_type  The Doppler signal.
         * @param x         The state vector the row is evaluated at.
         * @param jacobian  Out: the row of H (sized and zeroed by the caller).
         * @param predicted Out: the predicted Doppler (m/s).
         * @return False without a velocity state.
         */
        bool buildDopplerRow(const PppObservation& obs,
            const std::string& ref_type,
            const Eigen::VectorXd& x,
            Eigen::VectorXd& jacobian,
            double& predicted) const;

        // -------------------------------------------------------------------
        // BSSD delegation (forwarders to PivotManager)
        // -------------------------------------------------------------------

        /**
         * @brief Run the BSSD pivot handover for this epoch
         *        (@c PivotManager::handlePivotHandover).
         * @param observations This epoch's modeled observations.
         * @param epoch_prefix Log prefix.
         * @param forced_only  True on a rebuild pass of the same epoch: only a
         *                     pending forced handover may run.
         */
        void handleBssdPivotHandover(const std::vector<PppObservation>& observations,
                                      const std::string& epoch_prefix,
                                      bool forced_only = false);

        /// Freeze the pivots' ambiguity covariance
        /// (@c PivotManager::freezePivotAmbiguityCovariance).
        void freezePivotAmbiguityCovariance();

        /// Freeze the pivots' ionosphere and bias covariance
        /// (@c PivotManager::freezePivotIonoAndBiasCovariance).
        void freezePivotIonoAndBiasCovariance();

        // -------------------------------------------------------------------
        // Double-difference (baseline) assembly (MeasurementModelDd.cpp)
        // -------------------------------------------------------------------

        /**
         * @brief Assemble the double-differenced measurement (baseline mode).
         *
         * Builds DD rows: @c BrsdTransform::apply per shared (sat, band,
         * obs_type) → @c BssdTransform::differenceBrsd over the
         * @c DdPivotManager pivots.  Invoked via
         * @c DdMeasurementBuilder::buildDoubleDifference; the public two-vector
         * @c computeMeasurementUpdate delegates here through the differencing
         * strategy.  See that overload's documentation for parameter/return
         * semantics.  Owns the process-wide first-call diagnostic flag (a
         * function-local static shared by every instance, reset on every normal
         * exit) and runs the stages through ddRunStages (@c GnssProcessor::MeasurementModel::ddRunStages).
         */
        EpochMeasurement buildDdMeasurement(
            const std::vector<PppObservation>& rov_modeled,
            const std::vector<PppObservation>& ref_modeled,
            const Eigen::VectorXd& current_state,
            const std::set<std::string>& excluded_measurements);

        // DD pivot selection and the S-transform handover live on
        // @c DdPivotManager (member @c dd_pivot_manager_); see its header for
        // the API.  This class orchestrates only: it owns neither the sticky
        // map nor the handover logic.

        /// One satellite tracked by both receivers (its between-receiver
        /// signals and pivot-ranking inputs).  Defined in MeasurementModelDd.cpp.
        struct DdSharedSat;
        /// One double-differenced row.  Defined in MeasurementModelDd.cpp.
        struct DdRow;
        /// The DD build's working value (logger, diagnostic flag, shared
        /// satellites, pivots, rows).  Defined in MeasurementModelDd.cpp.
        struct DdBuild;

        /**
         * @brief The DD stages in order; returns at the first that finds nothing
         *        to build (no input, no shared satellite, no pivot, no row, no
         *        kept row), leaving @p em as built so far.
         * @param rov_modeled           Rover output, one PppObservation per satellite.
         * @param ref_modeled           Reference output.
         * @param current_state         The caller's state snapshot (see ddInnovations (@c GnssProcessor::MeasurementModel::ddInnovations)).
         * @param excluded_measurements The rebuild loop's excluded row signatures.
         * @param dd                    The working value.
         * @param em                    The update being built.
         */
        void ddRunStages(const std::vector<PppObservation>& rov_modeled,
                         const std::vector<PppObservation>& ref_modeled,
                         const Eigen::VectorXd& current_state,
                         const std::set<std::string>& excluded_measurements,
                         DdBuild& dd, EpochMeasurement& em);

        /**
         * @brief First-call diagnostic (only when dd.diag): the two receivers'
         *        satellite counts and the first satellite's observation codes.
         * @param rov_modeled Rover output.
         * @param ref_modeled Reference output.
         * @param dd          The working value.
         */
        void ddLogInputDiagnostic(const std::vector<PppObservation>& rov_modeled,
                                  const std::vector<PppObservation>& ref_modeled,
                                  const DdBuild& dd) const;

        /**
         * @brief The satellites both receivers track (active systems, not
         *        excluded), each with its between-receiver signals
         *        (@c BrsdTransform::apply on the canonical code per band, paired
         *        across tracking attributes when signal_aliasing); keeps the
         *        satellites with at least two.
         * @param rov_modeled Rover output.
         * @param ref_modeled Reference output.
         * @param dd          The working value (satellite maps and by_cons filled).
         * @return False when no satellite is shared.
         */
        bool ddSharedSignals(const std::vector<PppObservation>& rov_modeled,
                             const std::vector<PppObservation>& ref_modeled,
                             DdBuild& dd) const;

        /**
         * @brief State write 1 of 3: the sticky pivot per constellation
         *        (@c DdPivotManager::selectPivots), whose handover S-transforms
         *        and renames the DD ambiguity states on a pivot change.
         * @param dd The working value (pivots filled).
         * @return False when no constellation has a pivot.
         */
        bool ddSelectPivots(DdBuild& dd);

        /**
         * @brief The DD rows: @c BssdTransform::differenceBrsd over the pivots,
         *        without the rebuild loop's excluded rows, each with its
         *        rover-position partial, wet mapping values and R group key.
         * @param excluded_measurements The rebuild loop's excluded row signatures.
         * @param dd                    The working value (rows filled).
         */
        void ddRowsFromBrsd(const std::set<std::string>& excluded_measurements,
                            DdBuild& dd) const;

        /**
         * @brief Iono-free collapse (baseline.use_iono_free): each satellite
         *        pair's per-band rows become one row on the band pair of least
         *        noise amplification K (at most 10), never integer-capable.
         * @param dd The working value (rows replaced).
         */
        void ddCollapseIonoFree(DdBuild& dd) const;

        /**
         * @brief Whether any row remains (with the diagnostic when none does).
         * @param dd The working value.
         * @return False when the build has no row.
         */
        bool ddHasRows(const DdBuild& dd) const;

        /**
         * @brief State write 2 of 3: removes every DD ambiguity state that no row
         *        of this epoch, and no row the rebuild loop excluded under this
         *        epoch's pivot, references.
         * @param excluded_measurements The rebuild loop's excluded row signatures.
         * @param dd                    The working value.
         */
        void ddPruneStaleAmbiguities(const std::set<std::string>& excluded_measurements,
                                     const DdBuild& dd);

        /**
         * @brief The AR exclusion snapshot: the DD ambiguity keys of the phase
         *        rows that are not integer-capable, rebuilt every call
         *        (@ref getNonIntegerCapableDdAmbiguityKeys).
         * @param dd The working value.
         */
        void ddNonIntegerKeys(const DdBuild& dd);

        /**
         * @brief State write 3 of 3 (not code_only): a DD ambiguity state for each
         *        phase row without one, seeded with the row's pre-ambiguity
         *        innovation less the differential wet delay's part, its variance
         *        filter.initial_std.ambiguity squared (1e8 when not positive);
         *        records each row's state column.
         * @param dd The working value (row columns filled).
         */
        void ddEnsureAmbiguities(DdBuild& dd);

        /**
         * @brief The column of the differential zenith wet delay (rover minus
         *        reference) in the state.
         * @return The column, or -1 when the state is not estimated
         *         (baseline.estimate_differential_tropo off).
         */
        Eigen::Index ddWetDelayColumn() const;

        /**
         * @brief Each row's innovation (a phase row minus its ambiguity and the
         *        differential wet delay's part) and the rows kept for the update.
         *
         * The ambiguity is read from the state after the three state writes,
         * which each row's state column indexes and the KalmanFilter updates.
         * @p current_state is only compared with that state: when the sizes
         * agree and a value differs, the build is counted
         * (@ref ddStaleSnapshotBuilds) and a debug line logged.
         *
         * @param current_state The caller's state snapshot, taken before the build.
         * @param dd            The working value (innovations and kept filled).
         * @return False when no row is kept or the state cannot be read.
         */
        bool ddInnovations(const Eigen::VectorXd& current_state, DdBuild& dd);

        /**
         * @brief H (rover position, the ambiguity column, the differential wet
         *        delay on phase rows), the innovations, the variances and R with
         *        the pivot variance shared by the rows of one group, and the row
         *        identities (@c "sat_i-pivot", the rover code or "rov/ref").
         * @param dd The working value.
         * @param em The update (filled).
         */
        void ddAssemble(const DdBuild& dd, EpochMeasurement& em) const;
    };

} // namespace GnssProcessor