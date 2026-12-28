#pragma once

#include "logging/LogManager.hpp"
#include "common/PppTypes.hpp"
#include "config/GnssConfig.hpp"
#include <Eigen/Dense>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>
#include "math/TimeUtils.hpp"
#include "corrections/GnssCorrections.hpp"
#include "products/ProductParser.hpp"
#include "model/Planetary.hpp"

namespace GnssProcessor {

	/**
	 * @file Antenna.hpp
	 * @brief Antenna phase-center offset/variation and related corrections.
	 *
	 * This header declares the `Antenna` class, which reads the cached antenna
	 * models (PCO/PCV), applies antenna corrections (including phase wind-up),
	 * and exposes helpers that query the receiver antenna metadata from the
	 * RINEX parser.
	 */

	class RinexParser; // forward-declare

	/**
	 * @brief Provides antenna-related corrections and metadata access.
	 *
	 * The `Antenna` class reads the antenna models (PCO/PCV) held by the
	 * ProductCache, interpolates PCV grids, and computes per-satellite antenna
	 * corrections (in meters): phase center offsets, phase center variations
	 * and, for carrier phase, phase wind-up.
	 *
	 * The class depends on `GnssConfig` for configuration, `ProductParser`
	 * for product/auxiliary data, `LogManager` for logging, and a
	 * `RinexParser` reference for receiver metadata.
	 */
	class Antenna {
	public:

		/**
		 * @brief Construct an Antenna helper.
		 *
		 * Binds `antennas_` to the antenna list held by the ProductCache (no
		 * copy, no file parsing) and initializes the internal correction
		 * objects.  The constructor also dumps the matched receiver antenna
		 * model at trace level (@ref dumpAntennaModels).
		 *
		 * @param config Configuration reference (read-only).
		 * @param product_parser Product parser used to access auxiliary files.
		 * @param log_mgr Log manager used for warnings/errors.
		 * @param rinex_parser Reference to the RINEX parser for receiver metadata.
		 */
		Antenna(const GnssConfig& config, ProductParser& product_parser, LogManager& log_mgr, const RinexParser& rinex_parser);

		/**
		 * @brief Bilinearly interpolate an ANTEX PCV grid at a look direction.
		 *
		 * Pure, stateless helper (exposed for unit testing).  The table rows
		 * are zenith/nadir rings, indexed from ZEN1 (the caller subtracts
		 * ZEN1), and the columns are azimuth sectors, or a single column for
		 * an azimuth-independent (NOAZI) table.  Linear in zenith, bilinear in
		 * (zenith, azimuth) for 2-D tables, with circular azimuth wrap.  A
		 * query at or beyond the table's largest zenith ring is held flat
		 * (clamped to the last ring) rather than extrapolated or read out of
		 * bounds.  A negative zenith is clamped to 0; an empty table or
		 * @p dzen <= 0 returns 0.
		 *
		 * @param pcv_table 2-D PCV grid: rows = zenith rings, cols = azimuth sectors (1 = NOAZI).
		 * @param zenith Zenith/nadir angle in degrees, ZEN1-relative (>= 0).
		 * @param azimuth Azimuth angle in degrees [0, 360).
		 * @param dazi Azimuth grid spacing (degrees); ignored for NOAZI tables.
		 * @param dzen Zenith grid spacing (degrees); must be > 0.
		 * @return Interpolated PCV value in the table's units (millimetres as
		 *         stored from the ATX; getAntennaCorrection() scales by 1e-3).
		 */
		static double interpolatePcv(const std::vector<std::vector<double>>& pcv_table,
			double zenith, double azimuth, double dazi, double dzen);

		/**
		 * @brief Correct a measured azimuth for receiver antenna orientation.
		 *
		 * Pure, stateless helper (exposed for unit testing).  Subtracts the
		 * antenna mounting orientation (degrees, clockwise from local North)
		 * from the measured azimuth and wraps the result once in each
		 * direction by 360.  For both inputs in [0, 360) the result is in
		 * [0, 360).  Ported from M-PAGES @c NGS::RxAntenna::correctAzimuth.
		 * Used by getAntennaCorrection() to rotate the azimuth into the
		 * antenna frame before the receiver PCV look-up when
		 * @c GnssConfig::enableRxAntennaOrientation() is set.
		 *
		 * @param azimuth_deg Measured azimuth (degrees, clockwise from North).
		 * @param orientation_deg Antenna mounting orientation (degrees, CW from North).
		 * @return Orientation-corrected azimuth in degrees.
		 */
		static double correctAzimuth(double azimuth_deg, double orientation_deg);

		/**
		 * @brief Azimuth at which a satellite's PCV table is read.
		 *
		 * Pure, stateless helper (exposed for unit testing).  The ANTEX 1.4
		 * format counts the azimuth of a satellite antenna from the body Y axis
		 * toward the X axis (clockwise, looking along the negative Z axis): 0
		 * along +Y, 90 along +X.  Counted from X toward Y the angle is 90 degrees
		 * less the format's, the mirror image; that form is kept for the runs and
		 * the simulated data made with it.
		 *
		 * @param los_body Direction from the satellite to the receiver in the
		 *                 satellite body frame (+Z toward the Earth, +X on the
		 *                 Sun's side, +Y completing the right-handed set).
		 * @param from_y True: from Y toward X, as the format defines it.  False:
		 *               from X toward Y.
		 *               (@c model_corrections.satellite_pcv_azimuth_from_y)
		 * @return Azimuth in degrees, 0 to 360.
		 */
		static double satellitePcvAzimuth(const Eigen::Vector3d& los_body, bool from_y);

		/**
		 * @brief Result of receiver-antenna matching (@ref matchReceiverAntenna).
		 */
		struct ReceiverMatch {
			const AntennaData* entry = nullptr;   ///< Matched entry (nullptr = no match); points into the supplied list.
			bool via_radome_none = false;         ///< Matched only via the always-on type-preserving radome→NONE fallback (Tier 1).
			std::string type_substitution;        ///< Deprecated-code TYPE-remap candidate that hit (empty unless matched via the opt-in table).
			int ambiguous_candidates = 0;         ///< Substring candidates in the winning pass (>1 ⇒ ambiguous; 1 for an exact hit).
			std::string sanitized;                ///< Whitespace-stripped receiver type (diagnostics).
			std::string underscore;               ///< Underscore-normalized receiver type (diagnostics).
		};

		/**
		 * @brief Pure, stateless receiver-antenna matcher (exposed for unit testing).
		 *
		 * The single implementation of receiver-antenna resolution.  Like
		 * @ref interpolatePcv and @ref correctAzimuth it is a side-effect-free
		 * static, so the order-sensitive matching logic can be tested directly on
		 * a hand-built @p antennas list without a ProductCache or RinexParser.
		 * Given the loaded ATX antenna list and a raw RINEX receiver antenna type
		 * it applies, in order: (1) exact, then first-substring, match on the
		 * normalized type; (2) the always-on, type-preserving radome→NONE
		 * fallback (Tier 1), which retries the same antenna type with a "NONE"
		 * radome; (3) only when @p enable_type_substitution is true, the opt-in
		 * deprecated-code TYPE-remap table.  Step (2) never remaps the antenna
		 * type, so an unknown model still resolves to nothing.  Does not log;
		 * @c findReceiverAntennaEntry wraps this and emits the correction-path
		 * ambiguity and substitution warnings.
		 *
		 * @param antennas Loaded ATX antenna models to match against.
		 * @param rx_antenna_type Raw receiver antenna type (RINEX header field, "<16 model><4 radome>").
		 * @param enable_type_substitution Whether the opt-in deprecated-code TYPE-remap table is consulted.
		 * @return A @ref ReceiverMatch; @c entry is nullptr on no match.
		 */
		static ReceiverMatch matchReceiverAntenna(const std::vector<AntennaData>& antennas,
			const std::string& rx_antenna_type,
			bool enable_type_substitution);

		/**
		 * @brief Pure text of the run-start warning for a receiver antenna with no
		 *        ATX entry (exposed for unit testing).
		 *
		 * Runs @ref matchReceiverAntenna (exact, radome→NONE, then the opt-in
		 * TYPE-remap table) and, when nothing matches, returns one sentence naming
		 * the header type, the antenna file and the consequence: the receiver
		 * phase-centre offset and variation are zero on every signal.  The
		 * per-observation correction path records a miss at trace level only, so
		 * this sentence is the visible record of it.
		 *
		 * @param antennas Loaded ATX antenna models to match against.
		 * @param rx_antenna_type Raw receiver antenna type (RINEX header field, "<16 model><4 radome>").
		 * @param enable_type_substitution Whether the opt-in deprecated-code TYPE-remap table is consulted.
		 * @param atx_file The antenna file named in the sentence.
		 * @return The warning sentence, or an empty string when the type matches an entry.
		 */
		static std::string receiverAntennaMissText(const std::vector<AntennaData>& antennas,
			const std::string& rx_antenna_type,
			bool enable_type_substitution,
			const std::string& atx_file);

		/**
		 * @brief The run-start warning for this receiver's antenna (forwards to
		 *        @ref receiverAntennaMissText with the loaded ATX list, the RINEX
		 *        header type and the configured substitution switch).
		 *
		 * @param atx_file The antenna file named in the sentence.
		 * @return The warning sentence, or an empty string when the type matches an entry.
		 */
		std::string receiverAntennaMissWarning(const std::string& atx_file) const;

		/**
		 * @brief Compute antenna correction for a satellite/receiver observation.
		 *
		 * Computes the combined antenna correction (satellite and receiver
		 * phase center offset (PCO), phase center variation (PCV)
		 * interpolation and, for carrier phase, phase wind-up) and returns a
		 * scalar correction in meters.
		 *
		 * @param satellite Satellite identifier string (e.g. "G01", "E11").
		 * @param freq_type RINEX signal code (e.g. "L1C", "C5Q"); the first two
		 *        characters select the ATX frequency key, and a leading 'L' marks
		 *        carrier phase (wind-up is applied only then).
		 * @param system GNSS system enum for the satellite.
		 * @param rx_pos Receiver ECEF position (meters).
		 * @param sat_pos Satellite ECEF position (meters).
		 * @param sat_vel Satellite ECEF velocity (meters/sec).
		 * @param elevation Satellite elevation angle at the receiver, in degrees
		 *        (values outside [0, 90] return 0).
		 * @param azimuth Satellite azimuth angle at the receiver, in degrees
		 *        (values outside [0, 360) return 0).
		 * @param rx_antenna_type Receiver antenna model/type string (from RINEX header or configuration).
		 * @param time Epoch time at which the correction is computed.
		 * @param sun_pos_hint Optional precomputed Sun ECEF position (meters),
		 *        the rigorous per-epoch value cached by Geometry; a norm below
		 *        1e6 m means "compute internally".
		 * @param skip_satellite_pco When true, the satellite PCO range term is
		 *        omitted (satellite PCV, receiver PCO/PCV and wind-up are
		 *        unaffected).  Used by PppModel when the applied SSR orbit
		 *        correction is APC-referenced (legacy-SSR dialect): the
		 *        corrected orbit already points at the antenna phase center, so
		 *        applying the CoM->APC PCO again would double-count its z-offset
		 *        (0.6-2.6 m along the LOS).  Default false; with it false the
		 *        output is unchanged (RTB-5(c)).
		 * @return Antenna correction in meters (0 for non-finite or out-of-range
		 *         inputs, or a signal with no ATX frequency key).  Positive values
		 *         should be applied to measured ranges as defined by the caller's
		 *         convention.
		 */
		double getAntennaCorrection(const std::string& satellite, const std::string& freq_type, System system,
			const Eigen::Vector3d& rx_pos, const Eigen::Vector3d& sat_pos, const Eigen::Vector3d& sat_vel,
			double elevation, double azimuth, const std::string& rx_antenna_type,
			const GnssTime& time,
			const Eigen::Vector3d& sun_pos_hint = Eigen::Vector3d::Zero(),
			bool skip_satellite_pco = false) const;

		/**
		 * @brief Get receiver antenna type from the RINEX header.
		 *
		 * Returns the receiver antenna model/type string parsed from the
		 * observation RINEX file header, with all whitespace removed.  If no
		 * receiver antenna metadata exists, logs a warning and returns an
		 * empty string.
		 *
		 * @return Whitespace-stripped receiver antenna type (e.g. "TRMxxxxx") or empty string if unknown.
		 */
		std::string getReceiverAntennaType() const;

		/**
		 * @brief Enable the phase wind-up diagnostic CSV trace.
		 *
		 * Delegates to the internal GnssCorrections instance that computes
		 * the wind-up correction applied by getAntennaCorrection().
		 *
		 * @param log_dir Directory where windup_trace.csv will be created.
		 * @return True if the trace file was opened successfully.
		 */
		bool enableWindUpTracing(const std::filesystem::path& log_dir);

		/// @brief Arm the per-receiver phase wind-up census (see
		///        GnssCorrections::enableWindUpCensus).  Telemetry only.
		/// @param wu_gap_s    Accumulator continuity horizon in force (s).
		/// @param carry_gap_s Phase-leveling carry horizon (s), used only to bucket gaps
		///                    between the two horizons; 0 disables that bucketing.
		void enableWindUpCensus(double wu_gap_s, double carry_gap_s);
		/// @brief The census counters for this receiver's corrections instance.
		/// @return Reference to the census (all zero unless @c enableWindUpCensus ran);
		///         valid for the lifetime of this object.
		const GnssCorrections::WindUpCensus& windUpCensus() const;
		/// @brief The accumulator-restart ledger (§10.4 response; see
		///        GnssCorrections::wuRestarts).
		/// @return Reference to the ledger, keyed by satellite identifier; empty when no
		///         restart is pending.  Valid for the lifetime of this object.
		const std::map<std::string, GnssCorrections::WuRestart>& wuRestarts() const;
		/// @brief Clear the restart ledger (called when the response consumes it).
		void clearWuRestarts();
		/**
		 * @brief Advance the wind-up accumulator of @p satellite to @p time without a signal: the angle from the given
		 *        state, unwrapped (or restarted, or bridged) as at a modelled epoch, with the satellite's turn law.  The
		 *        waiting user's walk through a skipped network epoch, so that a skip of any length unwraps at the
		 *        network interval.  A walked epoch is traced with wavelength 0 when the wind-up trace is on.
		 * @param satellite Satellite identifier.
		 * @param system    Its constellation.
		 * @param time      The epoch walked through.
		 * @param rx_pos    Receiver ECEF position (m).
		 * @param sat_pos   Satellite ECEF position (m).
		 * @param sat_vel   Satellite ECEF velocity (m/s).
		 * @param sun_pos   Sun ECEF position (m).
		 * @return False, and the accumulator untouched, when the wind-up is off or not accumulated.
		 */
		bool walkWindUp(const std::string& satellite, System system, const GnssTime& time,
			const Eigen::Vector3d& rx_pos, const Eigen::Vector3d& sat_pos, const Eigen::Vector3d& sat_vel,
			const Eigen::Vector3d& sun_pos);
		/// @brief The wind-up accumulator of every satellite seen (see GnssCorrections::windUpArcs).
		/// @return One entry per satellite, sorted by identifier; empty in fractional mode.
		std::vector<std::pair<std::string, GnssCorrections::WindUpArc>> windUpArcs() const;
		/// @brief The wind-up accumulator's entries exactly as kept (see GnssCorrections::windUpRecords).
		/// @return One record per satellite, sorted by identifier; empty in fractional mode.
		std::vector<GnssCorrections::WindUpRecord> windUpRecords() const;
		/// @brief Replace the wind-up accumulator with saved entries, verbatim (a warm resume; see
		///        GnssCorrections::restoreWindUpRecords).
		/// @param records The saved entries.
		/// @return False, and nothing changed, when this receiver keeps no accumulator
		///         (@c estimation.accumulate_phase_windup off: fractional mode); true otherwise.
		bool restoreWindUpRecords(const std::vector<GnssCorrections::WindUpRecord>& records);
		/// @brief Install the satellite-state source of the wind-up gap bridge (see
		///        GnssCorrections::setSatStateProvider); inert unless
		///        @c estimation.phase_windup_gap_bridge is on.
		/// @param provider Callable returning satellite ECEF position and velocity and the
		///                 Sun position at a virtual epoch; an empty function removes it.
		void setWindUpSatStateProvider(GnssCorrections::SatStateProvider provider);
		/// @brief The gap-bridge counters for this receiver's corrections instance.
		/// @return Reference to the counters (all zero unless a bridge ran); valid for the
		///         lifetime of this object.
		const WindUpBridge::Counters& windUpBridgeCounters() const;
		/// @brief The named gap-bridge attempts of this receiver (capped; see WindUpBridge::kMaxEvents).
		/// @return Reference to the attempts, oldest first; empty when none was made.
		///         Valid for the lifetime of this object.
		const std::vector<WindUpBridge::Event>& windUpBridgeEvents() const;

		/**
		 * @brief Dump the receiver antenna model to trace log for ATX comparison.
		 *
		 * Looks up the receiver antenna type from the RINEX header, finds the
		 * AntennaData entry by exact, then substring, match on the normalized
		 * type (the radome→NONE fallback and the TYPE substitution of
		 * @c findReceiverAntennaEntry are not applied here), and logs its type,
		 * validity interval, grid parameters (dazi, dzen, zen1), PCO vectors per
		 * frequency, and PCV table values.  The output is written at trace level
		 * to the "antenna_model" logger so it can be compared side-by-side with
		 * the source .ATX file.  Only the single receiver entry is dumped;
		 * satellite models are already traced per-observation in
		 * getAntennaCorrection().
		 */
		void dumpAntennaModels() const;

		/**
		 * @brief Check whether the receiver antenna model has ATX coverage
		 *        for a given signal.
		 *
		 * Maps the RINEX signal code (e.g. "L5Q") to the ATX frequency
		 * key (e.g. "G05") using the same mapping as getAntennaCorrection(),
		 * then checks whether the matched receiver antenna entry has a PCO
		 * vector for that key.  When
		 * @c enable_receiver_cross_system_atx_fallback is set, a PCO vector for
		 * a key on the receiver cross-system chain (nearest GPS band) also
		 * counts; the in-system @c enable_atx_frequency_fallback chain is not
		 * consulted.
		 *
		 * @param signal  RINEX observation code (e.g. "L5Q", "C7Q").
		 * @param system  GNSS system of the observation.
		 * @return True if the receiver antenna has PCO data for this signal's frequency.
		 */
		bool hasReceiverAtxEntry(const std::string& signal, System system) const;

		/**
		 * @brief The route by which the receiver antenna correction of a signal
		 *        resolves to an ATX frequency.
		 *
		 * Runs the same resolution @c getAntennaCorrection() runs for the receiver
		 * PCO (the same matching, the same in-system frequency chain under
		 * @c enable_atx_frequency_fallback, the same receiver-only cross-system chain
		 * under @c enable_receiver_cross_system_atx_fallback) and names which step
		 * supplied the key.  Measure-only.
		 *
		 * @param signal  RINEX observation code (e.g. "L1C", "C5X").
		 * @param system  GNSS system of the observation.
		 * @param out_key [out, optional] The ATX frequency key the correction uses
		 *                ("E01", "G05", ...), empty when none resolves.
		 * @return "exact" (the requested key), "same_system" (an in-system frequency
		 *         substitute), "cross_system" (the nearest GPS band), or "none" (no
		 *         entry resolves, so the receiver correction of the signal is zero).
		 *         An antenna type unknown to the ANTEX, or a signal with no ATX
		 *         frequency key, also returns "none".
		 */
		std::string receiverAtxFrequencySource(const std::string& signal, System system,
		                                       std::string* out_key = nullptr) const;

		/**
		 * @brief Whether the RINEX receiver antenna type matched an ATX model entry.
		 *
		 * Runs the same receiver-antenna matching as getAntennaCorrection()
		 * (@c findReceiverAntennaEntry on the RINEX-header antenna string, with
		 * the always-on type-preserving radome→NONE fallback and the opt-in TYPE-remap
		 * substitution when @c GnssConfig::enableRxAntennaSubstitution() is set) and
		 * reports whether any entry matched.  A false result means that neither the
		 * antenna type with its own radome nor the same type with radome NONE is in
		 * the loaded ANTEX.  In that case every receiver PCO/PCV correction for this
		 * station is zero without a warning: getAntennaCorrection() returns only the
		 * satellite-side terms and wind-up.  The caller can therefore report it at
		 * startup instead of relying on the per-observation trace.  Emits no
		 * ambiguity warning (the correction path passes @c warn_on_ambiguity=true;
		 * this query passes false) and does not mutate state.  The TYPE-substitution
		 * warning still fires when the opt-in table supplies the entry.
		 *
		 * @return True iff an ATX entry matches the receiver antenna type.
		 */
		bool hasReceiverAntennaMatch() const;

		/**
		 * @brief Whether the receiver antenna resolved only via the always-on
		 *        type-preserving radome→NONE fallback (Tier 1).
		 *
		 * Runs the same matching as @ref hasReceiverAntennaMatch on the
		 * RINEX-header antenna string and reports whether the exact/substring
		 * match missed and the radome→NONE fallback then supplied the entry,
		 * i.e. the station's receiver PCO/PCV comes from the radome-agnostic
		 * "NONE" calibration of the same physical antenna, not from its
		 * uncalibrated radome code.  This is standard IGS/EPN practice
		 * (mm-level); a single startup diagnostic keeps the distinction from an
		 * exact match visible.  Returns false when the exact (type, radome)
		 * matched, or when nothing matched at all (that is
		 * @ref hasReceiverAntennaMatch == false).  Emits no ambiguity warning and
		 * does not mutate state.
		 *
		 * @param out_detail [out,optional] Human-readable description of the
		 *        substitution (the RINEX type, its uncalibrated radome code and the
		 *        NONE ATX entry used) for a caller's WARN; may be nullptr.
		 * @return True iff the receiver antenna matched only through radome→NONE.
		 */
		bool receiverAntennaViaRadomeFallback(std::string* out_detail = nullptr) const;

		/**
		 * @brief Strict ATX coverage check: both satellite and receiver
		 *        antenna entries must supply finite PCO and populated
		 *        PCV grids for the *exact* requested frequency.
		 *
		 * Used when @c model_corrections.require_atx_coverage is true
		 * to filter out observations whose (sat, signal) pair would
		 * otherwise process without proper antenna calibration, and by the
		 * ambiguity resolution's gate when require_atx_coverage_for_ar is.  The
		 * @c enable_atx_frequency_fallback chain is deliberately not
		 * consulted by this query.  The one exception is the receiver half:
		 * when @c enable_receiver_cross_system_atx_fallback is set, a receiver
		 * entry that has finite PCO and populated PCV for a key on the
		 * receiver cross-system chain (nearest GPS band) also counts.  The
		 * satellite entry is the first one whose type contains the PRN; its
		 * validity window is not checked.
		 *
		 * @param satellite Satellite identifier (e.g. "G05", "E11").
		 * @param signal    RINEX-3 observation code (e.g. "L5Q", "C7Q").
		 * @param system    GNSS system enum for the satellite.
		 * @return True iff sat and rx entries each have finite PCO
		 *         and non-empty PCV for the signal's exact frequency
		 *         (or, for the receiver, a cross-system key as above).
		 */
		bool hasFullAtxCoverage(const std::string& satellite,
		                        const std::string& signal,
		                        System system) const;

		/**
		 * @brief Check whether the ATX correction for this (sat, signal)
		 *        is being computed via the @c enable_atx_frequency_fallback
		 *        substitution chain rather than from an exact frequency
		 *        entry on both sides.
		 *
		 * Returns true iff @c hasFullAtxCoverage is false, the fallback is
		 * enabled, and the in-system fallback chain resolves a non-empty
		 * alternate frequency for at least one of the four entries (sat PCO,
		 * sat PCV, rx PCO, rx PCV), so a substitution on either the satellite
		 * side or the receiver side is enough.  In that case the antenna
		 * correction is an approximation derived from a neighbouring
		 * frequency, which matters for downstream uncertainty management
		 * (looser ambiguity process noise, AR exclusion, etc.).
		 *
		 * Returns false when the strict coverage holds, when the fallback is
		 * disabled, or when the (sat, signal) has no entries at all (the
		 * correction is then zero, not "substituted").  The receiver
		 * cross-system chain is not examined here; a receiver covered through
		 * it makes @c hasFullAtxCoverage true and this query false.
		 *
		 * @param satellite Satellite identifier (e.g. "G05").
		 * @param signal    RINEX-3 observation code (e.g. "L5Q").
		 * @param system    GNSS system enum.
		 * @return True when the antenna correction for this (satellite, signal) is derived
		 *         from a neighbouring frequency; false when coverage is strict, the
		 *         fallback is disabled, or the pair has no entries at all.
		 */
		bool wasAtxSubstituted(const std::string& satellite,
		                       const std::string& signal,
		                       System system) const;

		/**
		 * @brief Access the parsed antenna model entries.
		 * @return Const reference to the antenna data vector.
		 */
		const std::vector<AntennaData>& getAntennas() const { return antennas_; }

		/**
		 * @brief ATX satellite antenna type valid for a satellite at an epoch.
		 *
		 * The same selection as the satellite PCO (selectSatelliteEntry()), so the
		 * eclipse exclusion and the attitude read one block per satellite.
		 *
		 * @param satellite Satellite identifier ("G27").
		 * @param time      Epoch.
		 * @return The ATX type ("G27_BLOCKIIF_G066"), or empty when no entry matches.
		 */
		std::string satelliteAntennaType(const std::string& satellite, const GnssTime& time) const;

		/**
		 * @brief The satellite's turn law at an epoch, from its ATX block and the two attitude keys.
		 *
		 * The law the satellite PCO and the phase wind-up of getAntennaCorrection() use;
		 * the simulator's truth wind-up takes it too, so truth and model read one law.
		 *
		 * @param system    GNSS constellation.
		 * @param satellite Satellite identifier ("G27").
		 * @param time      Epoch.
		 * @return The law, or no value when neither part applies (nominal yaw).
		 */
		std::optional<SatAttitude::NoonTurnLaw> satelliteTurnLaw(System system, const std::string& satellite,
			const GnssTime& time) const;

		/**
		 * @brief The satellite ATX entry valid at an epoch.
		 *
		 * The first PRN-matched entry whose validity window covers the epoch; an
		 * entry without a validity start only when no covering entry is found.
		 *
		 * @param antennas          ATX entries.
		 * @param satellite         Satellite identifier ("G27").
		 * @param time              Epoch.
		 * @param id_matches        [out, optional] Number of PRN-matched entries.
		 * @param id_match_summary  [out, optional] The first three candidates' types and windows.
		 * @return The entry (owned by @p antennas), or nullptr.
		 */
		static const AntennaData* selectSatelliteEntry(const std::vector<AntennaData>& antennas,
			const std::string& satellite, const GnssTime& time,
			int* id_matches, std::string* id_match_summary);

		/**
		 * @brief The satellite entries of an antenna list by satellite id: each id's PRN-matched entries,
		 *        in list order.
		 *
		 * The match rule of @ref selectSatelliteEntry, indexed.  An entry matches a satellite id when its
		 * type string starts with the id followed by '_' or holds the id between two '_' ("G04" matches
		 * "G04_BLOCKIIIA_G074", not its last token "G074").  So an entry is listed under the text before
		 * its first '_' and under each text between two '_', once each.  An antenna model builds it once
		 * (@ref indexSatelliteEntries); a query then reads a satellite's few entries, not the whole list.
		 */
		using SatelliteEntryIndex = std::unordered_map<std::string, std::vector<const AntennaData*>>;

		/**
		 * @brief Index the satellite entries of @p antennas (see @ref SatelliteEntryIndex).
		 * @param antennas ATX entries; the index points into it.
		 * @return The index.
		 */
		static SatelliteEntryIndex indexSatelliteEntries(const std::vector<AntennaData>& antennas);

		/**
		 * @brief @ref selectSatelliteEntry through an index of the same list.
		 *
		 * The same entry, count and summary as the scan; a satellite id the index cannot answer (empty,
		 * or holding a '_') goes through the scan.
		 *
		 * @param index             @ref indexSatelliteEntries of @p antennas.
		 * @param antennas          ATX entries.
		 * @param satellite         Satellite identifier ("G27").
		 * @param time              Epoch.
		 * @param id_matches        [out, optional] Number of PRN-matched entries considered.
		 * @param id_match_summary  [out, optional] The first three candidates' types and windows.
		 * @return The entry (owned by @p antennas), or nullptr.
		 */
		static const AntennaData* selectSatelliteEntry(const SatelliteEntryIndex& index,
			const std::vector<AntennaData>& antennas, const std::string& satellite, const GnssTime& time,
			int* id_matches, std::string* id_match_summary);
	private:
		/** @brief Logger for informational and diagnostic messages. */
		LogManager& log_manager_;
		/** @brief Read-only configuration settings. */
		const GnssConfig& config_;
		/** @brief GNSS corrections helper (clocks, ERP, relativistic, etc.); used here for phase wind-up. */
		GnssCorrections gnss_corrections_;
		/** @brief Reference to cached antenna models and PCV/PCO data (zero-copy from ProductCache). */
		const std::vector<AntennaData>& antennas_;
		/** @brief Reference to RINEX parser (for receiver antenna metadata). */
		const RinexParser& rinex_parser_;
		/** @brief Product parser used to find auxiliary files (ATX, etc.). */
		ProductParser& product_parser_;
		/** @brief PPP helper utilities (frequencies, wavelengths, conversions). */
		PppUtils ppp_utils_;
		/** @brief Planetary helper used for Sun position / yaw-steering calculations. */
		Planetary planetary_;
		/** @brief The satellite entries of antennas_ by satellite id, built at construction and read-only after. */
		SatelliteEntryIndex sat_index_;
		/** @brief The RINEX header's receiver antenna type when the model was built. */
		std::string rx_match_type_;
		/** @brief That type's receiver-antenna match, computed at construction (the type is the station's). */
		ReceiverMatch rx_match_;

		/**
		 * @brief Report the cached antenna model count.
		 *
		 * `antennas_` is a reference into the ProductCache, so there is nothing
		 * to load; this method only logs the entry count at debug level.  The
		 * constructor does not call it, and no other code does.
		 */
		void loadAntennaData();

		/**
		 * @brief Match a RINEX receiver antenna type string to an ATX entry.
		 *
		 * The member entry point for receiver-antenna matching, shared by
		 * getAntennaCorrection() and the coverage queries
		 * (hasReceiverAtxEntry / hasFullAtxCoverage / wasAtxSubstituted).  The
		 * matching itself is @ref matchReceiverAntenna.
		 * The raw type is whitespace-sanitized and underscore-normalized,
		 * then matched against @c antennas_ by (1) exact match on either
		 * normalized form, then (2) first substring containment.  On a miss,
		 * (3) an always-on, type-preserving radome→NONE fallback (Tier 1)
		 * retries the same antenna type with a "NONE" radome.  This is the
		 * documented IGS/EPN practice of borrowing a physical antenna's
		 * radome-agnostic calibration when its specific radome code is
		 * uncalibrated (mm-level).  Finally, only when
		 * @c GnssConfig::enableRxAntennaSubstitution() is set, (4) a rule-driven
		 * TYPE-remap substitution (deprecated-code table) is attempted, with a
		 * warning on success.  The radome→NONE step never remaps the antenna
		 * type, so an unknown model still resolves to nothing (zero receiver
		 * correction).  A station that matches at (1) or (2) returns before
		 * steps (3) and (4), so its result does not depend on them.
		 *
		 * @param rx_antenna_type Raw receiver antenna type (RINEX header field).
		 * @param warn_on_ambiguity Emit a warning when >1 substring candidate matches (true only for the correction path).
		 * @param out_sanitized [out,optional] Whitespace-stripped form (for caller diagnostics); may be nullptr.
		 * @param out_underscore [out,optional] Underscore-normalized form (for caller diagnostics); may be nullptr.
		 * @param out_via_radome_none [out,optional] Set true when the exact/substring
		 *        match missed but the always-on type-preserving radome→NONE fallback
		 *        (Tier 1) supplied the entry; false otherwise. May be nullptr.
		 * @return Pointer to the matched AntennaData (owned by @c antennas_), or nullptr.
		 */
		const AntennaData* findReceiverAntennaEntry(const std::string& rx_antenna_type,
			bool warn_on_ambiguity,
			std::string* out_sanitized = nullptr,
			std::string* out_underscore = nullptr,
			bool* out_via_radome_none = nullptr) const;

		/**
		 * @brief The satellite's turn law from its block and the two attitude keys.
		 *
		 * Noon part from @c processing.enable_noon_turn_attitude, shadow part from
		 * @c processing.enable_eclipse_attitude (SatAttitude::blockAttitudeLaw()).
		 *
		 * @param system    GNSS constellation.
		 * @param sat_entry The satellite's ATX entry, or nullptr.
		 * @return The law, or no value when neither part applies (the nominal frame stands).
		 */
		std::optional<SatAttitude::NoonTurnLaw> turnLaw(System system, const AntennaData* sat_entry) const;

		/**
		 * @brief The wind-up gap bridge's options (@c estimation.phase_windup_gap_bridge and its two settings): one
		 *        reading for the antenna correction and the walk.
		 * @param opt Filled when the bridge is on.
		 * @return @p opt when the bridge is on, else a null pointer (the accumulator restarts past its horizon).
		 */
		const WindUpBridge::Options* windUpBridgeOptions(WindUpBridge::Options& opt) const;

	};

}