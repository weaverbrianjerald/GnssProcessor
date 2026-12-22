/*!
 * \file PppModel.cpp
 * \brief Implementation of PppModel: PPP/PPP-RTK observation modelling and corrections.
 *
 * Initializes PPP state, computes satellite/receiver geometry, applies corrections
 * (orbits, clocks, tides, troposphere, ionosphere, antenna) and forms the
 * observations the estimator consumes: iono-free combinations, or per-signal
 * rows on the uncombined path (processing.uncombined_enabled, forced on for the
 * PPP-RTK family and the baseline modes).
 *
 * Decomposed into focused helpers:
 *  - Signal selection:   buildFrequencyBandMap, selectUncombinedSignals,
 *                        selectIonoFreePairs, selectSingleSignalFallback.
 *  - Shared corrections: computeBaseModeledValue, computePoleTideProjection.
 *  - Observation paths:  processIonoFreeObservation / processIonoFreePair,
 *                        processUncombinedObservation.
 *
 * External data come from ProductParser and RinexParser.
 */

#include "config/GnssConfig.hpp"
#include "model/PppModel.hpp"
#include "common/PppTypes.hpp"
#include "rinex/RinexParser.hpp"
#include "products/ProductParser.hpp"
#include "products/StationInfoFile.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "math/Coordinates.hpp"
#include "measurement/MeasurementModel.hpp"
#include "measurement/StateInitializer.hpp"    // systemToClockRefChar
#include "math/TimeUtils.hpp"
#include "products/ProductCache.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "network/assembly/SecondCodeScope.hpp"   // secondCodeCompanions
#include "network/assembly/SecondPhaseScope.hpp"  // secondPhaseCompanions
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace GnssProcessor {

namespace {

/**
 * @brief True for a raw code or phase observation key ("C1C", "L2W"): at least two
 *        characters, observation type code or phase (@c obsTypeOf), and not an
 *        ionosphere-free pair label (@c isIonoFreePairLabel).
 *
 * The keys an uncombined observation keeps in @c raw_observed, and the ones the
 * signal selection may strip from @c observed.
 *
 * @param key The observation key.
 * @return True for a raw code or phase key.
 */
bool isRawCodeOrPhaseKey(const std::string& key) {
    const ObsType type = obsTypeOf(key);
    return key.size() >= 2 && (type == ObsType::Code || type == ObsType::Phase)
        && !isIonoFreePairLabel(key);
}

} // anonymous namespace

    /**
     * @brief Construct a PppModel instance.
     *
     * Builds the internal geometry, ionosphere, antenna and corrections helpers.
     */
    PppModel::PppModel(const GnssConfig& config, ProductParser& product_parser,
        LogManager& log_manager, const RinexParser& rinex_parser)
        : config_(config),
        product_parser_(product_parser),
        log_manager_(log_manager),
        rinex_parser_(rinex_parser),
        ppp_utils_(log_manager),
        // Pass cache reference to geometry
        geometry_(config, ProductCache::getInstance(), rinex_parser, log_manager),
        // GnssCorrections shares the single cached copy (no per-instance duplication)
        gnss_corrections_(log_manager, config,
            ProductCache::getInstance().getClocksShared(),
            ProductCache::getInstance().getErpsShared(),
            ProductCache::getInstance().getBiasesShared(),
            rinex_parser),
        // ionosphere_ is a std::optional, constructed in the body below
        // only when the Klobuchar fallback is enabled.
        antenna_(config, product_parser, log_manager, rinex_parser),
        stochastic_model_(config, log_manager),
        signal_priorities_(config.getSignalPriorities()),
        // Initialize reference from cache
        klobuchar_coeffs_(ProductCache::getInstance().getKlobucharCoeffs())
    {
        // Wire the antenna model into Geometry so its emission-time
        // refinement can subtract the IF-combined satellite + receiver
        // ATX LOS projection from the seed pseudorange.  Both antenna_
        // and geometry_ are members of this PppModel instance, so the
        // pointer Geometry stores is valid for the lifetime of *this.
        geometry_.setAntennaModel(antenna_);

        // Wind-up gap bridge (default off): the accumulator walks across a short data
        // gap through virtual epochs, and reads the satellite there from this model's
        // own orbit products.  geometry_ is a member, so the pointer stays valid for
        // the lifetime of *this, as for the antenna pointer above.
        if (config.phaseWindUpGapBridge()) {
            antenna_.setWindUpSatStateProvider(
                [g = &geometry_](const std::string& sat, const GnssTime& t, const Eigen::Vector3d& rx,
                                 Eigen::Vector3d& pos, Eigen::Vector3d& vel, Eigen::Vector3d& sun) {
                    return g->getLookBackState(sat, t, rx, pos, vel, sun);
                });
        }

        // Optional Klobuchar ionospheric-delay model.  Skipped (along with
        // its inner Geometry construction and coefficient parse) for the
        // common configs where it would be a no-op anyway: iono-free
        // combinations, DD short-baseline, and PPP-RTK uncombined (per-
        // satellite slant iono states).  Set
        // model_corrections.enable_klobuchar_ionosphere=true for single-
        // frequency PPP runs that genuinely need the fallback.
        if (config.getModelCorrections().enable_klobuchar_ionosphere) {
            ionosphere_.emplace(config, log_manager, product_parser, rinex_parser);
        }

        // Ocean pole tide (IERS 2010 Sec. 7.1.5 / Desai 2002): interpolate the
        // six per-station load coefficients from the global opole grid into
        // gnss_corrections_, the instance whose computePoleTideCorrection
        // computePoleTideProjection calls each epoch.  The Geometry-owned
        // GnssCorrections that handles OTL and solid tide is a separate object
        // and does not compute the pole tide.  Gated by enable_ocean_pole_tide;
        // with it off (the default) the grid is never read and runs are
        // byte-identical.
        if (config.getModelCorrections().enable_ocean_pole_tide) {
            auto log = log_manager_.getLogger("ppp_model");
            const Eigen::Vector3d opt_ecef = rinex_parser_.getApproxPositionXyz();

            // Prefer per-station SIF Desai coefficients when the station-info
            // subsystem is enabled and the station resolves.  These are the
            // authoritative values the opole grid is sampled from, so they
            // carry no bilinear-interpolation error.  SifOceanPoleTide is laid
            // out in exactly the [N_R, N_I, E_R, E_I, U_R, U_I] order
            // setOceanPoleTideCoefficients expects.  The RINEX APPROX position
            // confirms a 4-char prefix match (find() ignores it when unusable).
            bool from_sif = false;
            if (config.enableStationInfo()) {
                if (const auto sif = config.getStationInfo()) {
                    const std::string key = rinex_parser_.getHeader().marker_name;
                    if (const StationInfo* si = sif->find(key, &opt_ecef); si && si->opt.valid) {
                        gnss_corrections_.setOceanPoleTideCoefficients(
                            { si->opt.north_real, si->opt.north_imag,
                              si->opt.east_real,  si->opt.east_imag,
                              si->opt.up_real,    si->opt.up_imag });
                        log->info("Ocean pole tide: per-station SIF coefficients for marker '{}' "
                                  "(matched {})", key, si->id);
                        log_manager_.getLogger("main_log")->info(
                            "Ocean pole tide source: SIF per-station coefficients (marker '{}' -> {})",
                            key, si->id);
                        from_sif = true;
                    }
                }
            }

            if (!from_sif) {
                std::filesystem::path opt_grid = config.getOptGridPath();
                if (opt_grid.empty()) {
                    opt_grid = config.getInternalDataRoot() / "static" / "opole"
                             / "opoleloadcoefcmcor.txt";
                }
                if (opt_ecef.allFinite() && opt_ecef.norm() > 1e6
                    && !opt_grid.empty() && std::filesystem::exists(opt_grid)) {
                    if (gnss_corrections_.loadOceanPoleTideFromGrid(opt_grid.string(), opt_ecef))
                        log->info("Ocean pole tide: coefficients loaded from '{}'", opt_grid.string());
                    else
                        log->warn("Ocean pole tide: grid load failed for '{}'; OPT disabled",
                                  opt_grid.string());
                } else {
                    log->warn("Ocean pole tide enabled but grid not found ('{}') or station ECEF "
                              "invalid; OPT disabled. Place opoleloadcoefcmcor.txt under "
                              "<data>/static/opole/.",
                              opt_grid.empty() ? "<unset>" : opt_grid.string());
                }
            }
        }

        // Connect GLONASS frequency slots from RINEX parser to PppUtils
        ppp_utils_.setGlonassSlots(rinex_parser_.getGlonassFreqSlots());
        log_manager_.getLogger("ppp_model")->info(
            "PppModel initialized: mode={}, elev_mask={}°, klobuchar_coeffs={}",
            config.getProcessingMode() == ProcessingMode::PPP ? "PPP" : "PPP-RTK",
            config.getElevationMaskDeg(),
            klobuchar_coeffs_.size());
    }

    /**
     * @brief Initialize a PppState with default values from RINEX and the configuration.
     *
     * Populates position (a configured reference position, or the RINEX marker position with
     * the receiver antenna H/E/N offset applied), epoch time, clock bias and troposphere ZWD.
     * No zenith ionosphere state is set: in PPP-RTK mode, MeasurementModel creates per-satellite
     * slant ionosphere states as satellites appear.  A state whose position is nonzero, free of
     * NaN and within 1e9 m of the geocentre, with a 5-row core covariance, is left unchanged.
     */
    void PppModel::initializeState(PppState& state) {
        size_t core_size = 5; // Position(3) + Clock(1) + Tropo(1) for both PPP and PPP-RTK
        if (state.position.norm() == 0.0 || state.position.norm() > 1e9 || state.position.hasNaN() ||
            state.covariance.rows() != static_cast<long>(core_size)) {
            // If a user-supplied reference position is configured, use it directly
            // (bypasses RINEX APPROX POSITION and antenna offset). This is intended
            // for fixed-station residual analysis with zero position process noise.
            if (config_.hasReferencePosition()) {
                // Propagate the fixed a-priori to the observation epoch via the
                // configured ITRF station velocity (no-op when disabled/unset).
                const GnssTime t_obs = rinex_parser_.getTimeOfFirstObs();
                const auto rp = config_.getReferencePositionEcefAtEpoch(t_obs);
                state.position = Eigen::Vector3d(rp[0], rp[1], rp[2]);
                if (config_.enableItrfVelocity()) {
                    const auto& r0 = config_.getReferencePositionEcef();
                    log_manager_.getLogger("ppp_model")->info(
                        "Using user-supplied reference position (ITRF-velocity propagated): "
                        "({:.4f}, {:.4f}, {:.4f}) m [r0=({:.4f}, {:.4f}, {:.4f}), "
                        "shift=({:+.4f}, {:+.4f}, {:+.4f}) m]",
                        rp[0], rp[1], rp[2], r0[0], r0[1], r0[2],
                        rp[0] - r0[0], rp[1] - r0[1], rp[2] - r0[2]);
                }
                else {
                    log_manager_.getLogger("ppp_model")->info(
                        "Using user-supplied reference position: ({:.4f}, {:.4f}, {:.4f}) m",
                        state.position.x(), state.position.y(), state.position.z());
                }
            }
            else if (Eigen::Vector3d marker_pos = rinex_parser_.getApproxPositionXyz();
                     marker_pos.norm() > 1e3 && !marker_pos.hasNaN()) {
                // Apply the antenna H/E/N offset to move from the marker to the ARP.
                // RINEX APPROX POSITION XYZ is the marker position.
                // ANTENNA: DELTA H/E/N gives the offset from marker to ARP in the local frame
                // (H = Up, E = East, N = North).
                Eigen::Vector3d hen = rinex_parser_.getAntennaDeltaHen();

                if (hen.norm() > 1e-6) {
                    // Coordinates owns the (H,E,N) -> ENU reorder and the rotation.
                    const Coordinates::Llh marker_llh = Coordinates::ecefToLlh(marker_pos);
                    state.position = Coordinates::markerToArp(marker_pos, hen);

                    log_manager_.getLogger("ppp_model")->info(
                        "Applied antenna H/E/N offset ({:.4f}, {:.4f}, {:.4f}) m to marker position, "
                        "ARP ECEF: ({:.3f}, {:.3f}, {:.3f}) m, lat={:.6f}°, lon={:.6f}°",
                        hen(0), hen(1), hen(2),
                        state.position.x(), state.position.y(), state.position.z(),
                        marker_llh.lat_rad * 180.0 / Constants::PI,
                        marker_llh.lon_rad * 180.0 / Constants::PI);
                }
                else {
                    state.position = marker_pos;
                    log_manager_.getLogger("ppp_model")->info(
                        "Initialized position from RINEX marker (no antenna offset): ({:.3f}, {:.3f}, {:.3f}) m",
                        marker_pos.x(), marker_pos.y(), marker_pos.z());
                }
            }
            else if (!config_.hasReferencePosition()) {
                state.position = Eigen::Vector3d::Zero();
                log_manager_.getLogger("ppp_model")->warn("Invalid or zero RINEX approximate position, using default: (0, 0, 0) m");
            }

            GnssTime init_time = rinex_parser_.getTimeOfFirstObs();
            if (init_time.tow > 0.0 && init_time.week > 0) {
                state.epoch_time = init_time;
                log_manager_.getLogger("ppp_model")->info("Initialized state epoch time from RINEX: week {}, TOW {:.3f}",
                    init_time.week, init_time.tow);
            }
            else {
                state.epoch_time = GnssTime{ 0, 0.0 };
                log_manager_.getLogger("ppp_model")->warn("Invalid RINEX time of first observation, using default: TOW 0.0");
            }

            state.clock_bias = 0.0;
            // Initialize ZWD to a climatological a priori value.
            // Typical ZWD at sea level ranges from ~0.05 m (dry/cold) to ~0.35 m (humid/tropical).
            // A reasonable mid-latitude default is ~0.1 m. The filter will refine this estimate.
            state.troposphere_zwd = 0.1;
            log_manager_.getLogger("ppp_model")->info("Initialized troposphere ZWD to climatological default: {:.3f} m", state.troposphere_zwd);
            if (config_.getProcessingMode() == ProcessingMode::PPP_RTK) {
                // Per-satellite slant ionosphere states are created dynamically
                // in MeasurementModel as satellites become visible. No single
                // zenith iono state is needed.
                log_manager_.getLogger("ppp_model")->info("PPP-RTK mode: per-satellite ionosphere states will be created dynamically");
            }
        }
        else {
            log_manager_.getLogger("ppp_model")->debug("State position already initialized: ({:.3f}, {:.3f}, {:.3f}) m, norm: {:.3f}",
                state.position.x(), state.position.y(), state.position.z(), state.position.norm());
        }
    }

    bool PppModel::computeModels(const std::vector<RinexObservation>& observations,
                                 PppState& state,
                                 std::vector<PppObservation>& modeled_obs,
                                 std::map<std::string, DropReason>* drop_reasons) {
        // Record a drop reason for `sat` if the caller supplied a map.  If the
        // same sat fails on a different signal later in the loop, the last reason
        // wins: callers read the map as the final disposition of each sat for
        // this epoch.
        auto note_drop = [&](const std::string& sat, DropReason r) {
            if (drop_reasons && !sat.empty() && r != DropReason::None) {
                (*drop_reasons)[sat] = r;
            }
        };
        if (observations.empty()) {
            log_manager_.getLogger("ppp_model")->error("No observations provided for PPP modeling");
            return false;
        }

        // Decide the canonical (band, type) → signal map for each constellation
        // at the first epoch it is seen, from how many of its satellites observe
        // each priority-list signal (under the default count rule the
        // most-observed signal wins).  Later epochs skip decided constellations.
        // See the cache member doc for the rationale.
        decideConstellationCanonicals(observations);

        modeled_obs.clear();
        modeled_obs.reserve(observations.size());

        for (const auto& obs : observations) {
            // --- Compute satellite geometry & corrections ---
            SatGeometry geom;
            DropReason drop_reason = DropReason::None;
            bool geom_ok = geometry_.computeSatelliteGeometry(
                obs, state,
                geom.sat_pos, geom.rx_pos, geom.elevation, geom.azimuth,
                geom.los, geom.range, geom.tropo_zhd,
                geom.sat_clock, geom.shapiro_delay, geom.sagnac_corr,
                geom.otl_corr, geom.apl_corr, geom.relativistic_corr, geom.solid_tide,
                geom.mf_w, geom.mf_d, geom.sat_vel,
                geom.broadcast_only,
                drop_reason);

            if (!geom_ok) {
                log_manager_.getLogger("ppp_model")->debug("Geometry failed for {} at TOW {:.3f}", obs.satellite, obs.time.tow);
                note_drop(obs.satellite, drop_reason);
                continue;
            }

            // --- Populate base PppObservation fields ---
            PppObservation ppp_obs;
            ppp_obs.satellite = obs.satellite;
            ppp_obs.system = obs.system;
            ppp_obs.time = obs.time;
            ppp_obs.observed = obs.measurements.toStdMap();
            ppp_obs.variances = obs.variances.toStdMap();
            ppp_obs.lli_flags = obs.lli_flags.toStdMap();

            ppp_obs.sat_pos = geom.sat_pos;
            ppp_obs.sat_vel = geom.sat_vel;
            ppp_obs.rx_pos_linearization = geom.rx_pos;
            ppp_obs.elevation = geom.elevation;
            ppp_obs.azimuth = geom.azimuth;
            ppp_obs.los = geom.los;
            ppp_obs.range = geom.range;
            ppp_obs.mf_w = geom.mf_w;
            ppp_obs.mf_d = geom.mf_d;

            log_manager_.getLogger("ppp_model")->trace(
                "Stored geometry for {} at TOW {:.3f}: sat_pos=({:.3f}, {:.3f}, {:.3f}) m, "
                "elevation={:.3f} deg, azimuth={:.3f} deg, los=({:.3f}, {:.3f}, {:.3f}), range={:.3f} m",
                obs.satellite, obs.time.tow,
                geom.sat_pos.x(), geom.sat_pos.y(), geom.sat_pos.z(),
                geom.elevation, geom.azimuth,
                geom.los.x(), geom.los.y(), geom.los.z(), geom.range);

            // --- Validate system ---
            std::string system_str = systemName(obs.system);
            if (system_str == "Unknown") {
                log_manager_.getLogger("ppp_model")->warn("Unknown system for satellite {} at TOW {:.3f}", obs.satellite, obs.time.tow);
                note_drop(obs.satellite, DropReason::NoModel);
                continue;
            }

            auto obs_types = selectObservationTypes(obs.measurements, obs.system, system_str);
            if (obs_types.empty()) {
                log_manager_.getLogger("ppp_model")->warn("No valid observation types for system {} for satellite {}", system_str, obs.satellite);
                note_drop(obs.satellite, DropReason::NoModel);
                continue;
            }

            // --- Signal selection ---
            // Failure here (the E11/E12 case) means the sat passed geometry (above
            // the mask, with products and observations) but no usable
            // (BIA-covered, ATX-covered, canonical-band) signal pair could be
            // assembled for positioning.  Reported as NoModel.
            std::vector<std::pair<std::string, std::string>> selected_signals;
            bool is_iono_free;
            std::string comb_type;
            // The companion codes and second phases
            // this call adds, if any, are recorded on the observation so
            // downstream consumers can tell those rows from canonical ones (the
            // Melbourne-Wubbena guard, R4; the sigma scale, R5; the cell telemetry,
            // R7).  The sets stay empty unless network.second_code_channel,
            // network.second_phase_channel or channel_mode "all" applies on the
            // network path.
            if (!selectSignals(obs, system_str, selected_signals, is_iono_free, comb_type,
                               &ppp_obs.companion_codes, &ppp_obs.second_phases)) {
                note_drop(obs.satellite, DropReason::NoModel);
                continue;
            }

            // --- Process observation ---
            if (config_.isUncombinedEnabled()) {
                // Build the set of signal keys that were actually selected for
                // positioning so that observed only contains those signals.
                // The KF measurement model must not see unselected bands.
                std::set<std::string> selected_keys;
                for (const auto& sp : selected_signals) {
                    if (!sp.first.empty())  selected_keys.insert(sp.first);
                    if (!sp.second.empty()) selected_keys.insert(sp.second);
                }

                // Keep every raw RINEX code and phase measurement in raw_observed,
                // whatever the signal_mode.  The MW cycle-slip detector forms all
                // dual-frequency MW pairs from raw_observed, so multi-frequency
                // slip detection (e.g. L1/L2/L5) works even when signal_mode
                // restricts the KF to two frequencies.
                for (const auto& [key, val] : ppp_obs.observed) {
                    if (isRawCodeOrPhaseKey(key)) {
                        ppp_obs.raw_observed[key] = val;
                    }
                }

                if (!processUncombinedObservation(obs, state, ppp_obs, system_str, selected_signals, geom)) {
                    note_drop(obs.satellite, DropReason::NoModel);
                    continue;
                }

                // Strip observed of any raw RINEX keys that were not selected,
                // so the KF measurement model only sees signals that match the
                // configured signal_mode for positioning.
                for (auto it = ppp_obs.observed.begin(); it != ppp_obs.observed.end(); ) {
                    const auto& k = it->first;
                    if (isRawCodeOrPhaseKey(k) && !selected_keys.count(k)) {
                        it = ppp_obs.observed.erase(it);
                    } else {
                        ++it;
                    }
                }
            }

            if (is_iono_free && !config_.isUncombinedEnabled()) {
                if (!processIonoFreeObservation(obs, state, ppp_obs, system_str, selected_signals, comb_type, geom)) {
                    note_drop(obs.satellite, DropReason::NoModel);
                    continue;
                }
            }

            // --- Model Doppler observables (range-rate in m/s) ---
            if (config_.estimateVelocity()) {
                const double range_rate_sat = geom.los.dot(geom.sat_vel);
                for (const auto& [key, val] : obs.measurements) {
                    if (obsTypeOf(key) != ObsType::Doppler) continue;
                    const double wavelength = ppp_utils_.getWavelength(obs.system, key, obs.satellite);
                    if (wavelength <= 0.0) continue;

                    // Convert RINEX Doppler (Hz) to range-rate (m/s).
                    // Positive Doppler in RINEX = approaching = decreasing range.
                    const double observed_rr = -val * wavelength;

                    ppp_obs.observed[key] = observed_rr;
                    ppp_obs.modeled[key] = range_rate_sat;

                    // Variance: default Doppler variance converted to (m/s)^2.
                    const auto& n = config_.getDefaultMeasurementNoise();
                    const double default_var = (n.doppler_std_m * wavelength) * (n.doppler_std_m * wavelength);
                    const double fallback_var = obs.variances.count(key) ? obs.variances.at(key) * wavelength * wavelength : default_var;
                    const double zenith_var = stochastic_model_.computeVariance(key, obs.measurements, 90.0, fallback_var);
                    const double var = stochastic_model_.computeVariance(key, obs.measurements, geom.elevation, fallback_var);
                    ppp_obs.variances[key] = var;
                    ppp_obs.zenith_variances[key] = zenith_var;

                    log_manager_.getLogger("ppp_model")->trace(
                        "Doppler {} for {}: obs_rr={:.4f} m/s, mod_rr={:.4f} m/s, var={:.6f}",
                        key, obs.satellite, observed_rr, range_rate_sat, var);
                }
            }

            // --- Broadcast-grade gate: code-only ---
            // With a metre-level range model (broadcast clock, no precise CLK, no
            // SSR clock) the float ambiguity cannot be separated from the clock and
            // orbit error, so phase cannot improve the position, and modelling it
            // at phase noise makes the filter inconsistent.  Drop every phase
            // observable (raw "L1C" and IF "L1C_L2W") so the KF sees code only and
            // creates no ambiguity states.  raw_observed stays intact for the MW
            // slip detector's bookkeeping.
            ppp_obs.broadcast_only = geom.broadcast_only;
            // Ephemeris freshness for the real-time BSSD pivot selector (inert /
            // 0 in post-processing, where the live store is empty so this returns
            // nullopt).  Signed age (obs epoch − toe); the selector takes |age| as
            // the broadcast extrapolation magnitude.
            if (auto age = LiveEphemerisStore::getInstance().toeAgeSeconds(obs.satellite, obs.time))
                ppp_obs.eph_toe_age_s = *age;
            // Whether the orbit came from the live broadcast store, for the real-time
            // broadcast-baseline jump response (recorded only while it is armed).
            ppp_obs.live_orbit = geometry_.liveOrbitUsed(obs.satellite);
            if (geom.broadcast_only && !broadcast_phase_gate_suppressed_) {
                for (std::map<std::string, double>* m :
                         { &ppp_obs.observed, &ppp_obs.modeled,
                           &ppp_obs.variances, &ppp_obs.zenith_variances }) {
                    for (auto it = m->begin(); it != m->end(); ) {
                        if (obsTypeOf(it->first) == ObsType::Phase) it = m->erase(it);
                        else ++it;
                    }
                }
                if (sats_phase_gated_.insert(obs.satellite).second) {
                    log_manager_.getLogger("ppp_model")->info(
                        "Broadcast-grade clock for {} — using code-only (carrier phase "
                        "excluded; phase at mm precision is inconsistent with metre-level "
                        "broadcast products)", obs.satellite);
                }
            } else if (geom.broadcast_only && broadcast_phase_gate_suppressed_) {
                // brdc_rts network producer: the satellite's a-priori clock is
                // broadcast-grade, but the network estimates the clock (Δδtˢ
                // against that a-priori), so carrier phase is informative and is
                // kept; the code-only erase above is skipped.  Logged once per
                // satellite, so the mode is visible without a line per epoch.
                if (sats_phase_retained_.insert(obs.satellite).second) {
                    log_manager_.getLogger("ppp_model")->info(
                        "Broadcast-grade clock for {} — carrier phase RETAINED (brdc_rts "
                        "network producer estimates the satellite clock; phase gate "
                        "suppressed)", obs.satellite);
                }
            }

            if (!ppp_obs.modeled.empty()) {
                modeled_obs.push_back(ppp_obs);
            } else {
                // Reached when selectSignals succeeded but neither the uncombined
                // nor the iono-free path populated ppp_obs.modeled.  Dominant case
                // is the PPP single-signal fallback: selectIonoFreePairs fails,
                // selectSignals picks single signals, and with no
                // processSingleSignalObservation the sat falls through empty.
                // Report NoModel with context instead of dropping the sat silently,
                // so the sat-status trace carries the reason.
                note_drop(obs.satellite, DropReason::NoModel);
                log_manager_.getLogger("ppp_model")->debug(
                    "Sat {} {} dropped with empty modeled set: "
                    "is_iono_free={}, uncombined={}, comb_type={}, "
                    "n_selected={} -- check selectIonoFreePairs / "
                    "frequency_mode interaction",
                    obs.satellite, system_str,
                    is_iono_free, config_.isUncombinedEnabled(),
                    comb_type, selected_signals.size());
            }
        }

        if (modeled_obs.empty()) {
            log_manager_.getLogger("ppp_model")->error("No valid PPP observations modeled");
            return false;
        }
        log_manager_.getLogger("ppp_model")->info("Modeled {} PPP observations for mode {}", modeled_obs.size(),
            config_.getProcessingMode() == ProcessingMode::PPP ? "PPP" : "PPP-RTK");
        return true;
    }

    // --- Shared correction helpers ---

    double PppModel::computePoleTideProjection(const Eigen::Vector3d& rx_pos,
        const GnssTime& time,
        const Eigen::Vector3d& los) const {
        if (!config_.getModelCorrections().enable_pole_tide)
            return 0.0;
        const Eigen::Vector3d pole_tide_ecef = gnss_corrections_.computePoleTideCorrection(rx_pos, time);
        return pole_tide_ecef.dot(-los);
    }

    double PppModel::phaseAtxSubstitutionVarInflation(const std::string& signal,
        const std::string& satellite,
        System system,
        double elevation_deg) const {
        const double s = config_.getModelCorrections().atx_substitution_phase_std_m;
        if (s <= 0.0) return 0.0;                                 // feature disabled (default)
        if (obsTypeOf(signal) != ObsType::Phase) return 0.0;  // carrier-phase rows only
        if (!antenna_.wasAtxSubstituted(satellite, signal, system)) return 0.0;
        // 1/sin² elevation amplification, matching the phase thermal term, so the
        // inflation keeps its weight against the (also 1/sin²-scaled) thermal
        // variance at low elevation, where the substituted-PCV residual and its
        // ZWD/height aliasing are largest.  sin(el) is clamped at 0.05 (about 2.9°)
        // to bound the factor; the elevation mask removes such rows upstream anyway.
        double sin_el = std::sin(elevation_deg * Constants::PI / 180.0);
        constexpr double kMinSin = 0.05;
        if (sin_el < kMinSin) sin_el = kMinSin;
        return (s * s) / (sin_el * sin_el);
    }

    double PppModel::computeBaseModeledValue(const RinexObservation& obs,
        const PppObservation& ppp_obs,
        const SatGeometry& geom,
        const std::string& signal_type) const {

        const double slant_dry_delay = geom.tropo_zhd * ppp_obs.mf_d;

        const std::string rx_antenna_type = rinex_parser_.getReceiverAntennaType();
        // Under realtime.honor_ssr_reference_point, skip the satellite-PCO range
        // term for satellites whose applied SSR orbit correction this epoch is
        // APC-referenced (legacy-SSR dialect): the corrected orbit already points
        // at the phase center, so the CoM->APC PCO would count 0.6-2.6 m along
        // the LOS twice.  Geometry records the per-satellite flag where the orbit
        // overlay is applied; with the toggle off (the default) nothing is
        // recorded and this is always false (RTB-5(c)).
        const bool skip_sat_pco =
            config_.getRealTimeConfig().honor_ssr_reference_point
            && geometry_.ssrOrbitApcApplied(obs.satellite);
        const double antenna_corr = antenna_.getAntennaCorrection(
            obs.satellite, signal_type, obs.system,
            geom.rx_pos, geom.sat_pos, geom.sat_vel,
            geom.elevation, geom.azimuth, rx_antenna_type, obs.time,
            geometry_.getCachedSunPosition(), skip_sat_pco);

        const double bias_corr = config_.getModelCorrections().enable_code_phase_bias
            ? gnss_corrections_.getBiasCorrection(obs.satellite, signal_type, obs.time)
            : 0.0;

        return geom.range
            - (geom.sat_clock * Constants::SPEED_OF_LIGHT)
            - (geom.relativistic_corr * Constants::SPEED_OF_LIGHT)
            + slant_dry_delay
            + antenna_corr
            + bias_corr
            + geom.shapiro_delay
            + geom.otl_corr
            + geom.apl_corr
            + geom.solid_tide;
    }

    // ===================================================================
    // Iono-free observation processing
    // ===================================================================

    bool PppModel::processIonoFreePair(const RinexObservation& obs, PppObservation& ppp_obs,
        const std::string& system_str,
        const std::pair<std::string, std::string>& sig_pair,
        char meas_type,
        const SatGeometry& geom,
        double pole_tide_corr,
        const std::string& comb_type) {

        const std::string ref_type = sig_pair.first + "_" + sig_pair.second;

        std::vector<double> modeled_obs(2, 0.0);
        std::vector<double> variances(2, 0.0);
        std::vector<double> frequencies(2, 0.0);
        std::vector<double> wavelengths(2, 0.0);

        if (meas_type == 'L') {
            wavelengths[0] = ppp_utils_.getWavelength(obs.system, sig_pair.first, obs.satellite);
            wavelengths[1] = ppp_utils_.getWavelength(obs.system, sig_pair.second, obs.satellite);
            if (wavelengths[0] <= 0.0 || wavelengths[1] <= 0.0) {
                log_manager_.getLogger("ppp_model")->warn(
                    "Invalid wavelength for pair {} on system {} for satellite {}: wl1={:.3f}, wl2={:.3f} m",
                    ref_type, system_str, obs.satellite, wavelengths[0], wavelengths[1]);
                return false;
            }
        }

        for (size_t j = 0; j < 2; ++j) {
            const std::string& type = (j == 0 ? sig_pair.first : sig_pair.second);

            frequencies[j] = ppp_utils_.getFrequency(type, obs.system, obs.satellite);
            if (frequencies[j] <= 0.0) {
                log_manager_.getLogger("ppp_model")->warn("Invalid frequency for type {} on system {} for satellite {}", type, system_str, obs.satellite);
                return false;
            }

            // Per-signal higher-order ionosphere correction (I₂ + I₃),
            // applied before the IF combination so the IF-residual term
            // c₁·I_h(f₁) + c₂·I_h(f₂) enters the modeled value instead of
            // being absorbed by the first-order iono state or the float
            // ambiguity.  No-op unless
            // model_corrections.enable_higher_order_ionosphere is on and a
            // GIM is loaded; see PppModel::setGim and
            // computeHigherOrderIonoCorrection.
            const double i_h_corr = computeHigherOrderIonoCorrection(
                obs.time, geom.rx_pos, geom.sat_pos, frequencies[j], meas_type);

            modeled_obs[j] = computeBaseModeledValue(obs, ppp_obs, geom, type)
                + pole_tide_corr + i_h_corr;

            const auto& n = config_.getDefaultMeasurementNoise();
            const double fallback_var = obs.variances.count(type) ? obs.variances.at(type)
                : (meas_type == 'C' ? n.code_std_m * n.code_std_m : n.phase_std_m * n.phase_std_m);
            variances[j] = stochastic_model_.computeVariance(type, obs.measurements, geom.elevation, fallback_var,
                obs.satellite, antenna_.getAntennas());
            // Phase-only inflation for a substituted receiver ATX, placed before
            // the IF combination so the c₁²/c₂² propagation would carry it into
            // the combined variance (no-op unless atx_substitution_phase_std_m > 0).
            // Not applied on the iono-free path: the call below is commented out.
            //variances[j] += phaseAtxSubstitutionVarInflation(type, obs.satellite, obs.system, geom.elevation); // not needed
            // Per-signal zenith variance, stored for MwSlipDetector although the
            // iono-free aggregation below stores only the combined variance under
            // ref_type.  Without it, MW slip detection in iono-free PPP mode has no
            // per-signal noise prior and falls back to the global default zenith
            // variance.
            ppp_obs.zenith_variances[type] = stochastic_model_.computeVariance(
                type, obs.measurements, 90.0, fallback_var,
                obs.satellite, antenna_.getAntennas());
        }

        const double f1_sq = frequencies[0] * frequencies[0];
        const double f2_sq = frequencies[1] * frequencies[1];
        const double denom = (f1_sq - f2_sq);
        if (!std::isfinite(denom) || std::abs(denom) < 1e-12) {
            log_manager_.getLogger("ppp_model")->warn("Invalid denominator for iono-free pair {} for {}", ref_type, obs.satellite);
            return false;
        }

        const double c1 = f1_sq / denom;
        const double c2 = -f2_sq / denom;
        if (!std::isfinite(c1) || !std::isfinite(c2)) {
            log_manager_.getLogger("ppp_model")->warn("Non-finite coefficients for dual-frequency pair {} for {}", ref_type, obs.satellite);
            return false;
        }

        const double modeled_value = c1 * modeled_obs[0] + c2 * modeled_obs[1];
        double variance_value = c1 * c1 * variances[0] + c2 * c2 * variances[1];

        double observed_value = 0.0;
        for (size_t j = 0; j < 2; ++j) {
            const std::string& type = (j == 0 ? sig_pair.first : sig_pair.second);
            double meas = obs.measurements.at(type);
            if (meas_type == 'L') {
                meas *= wavelengths[j];
            }
            observed_value += (j == 0 ? c1 : c2) * meas;
        }

        ppp_obs.observed[ref_type] = observed_value;
        ppp_obs.modeled[ref_type] = modeled_value;
        ppp_obs.variances[ref_type] = variance_value;

        log_manager_.getLogger("ppp_model")->trace(
            "Iono-free {} for {} ({}): observed={:.3f} m, modeled={:.3f} m, variance={:.6f}, comb_type={}, mode={}",
            ref_type, obs.satellite, (meas_type == 'C' ? "CODE" : "PHASE"),
            observed_value, modeled_value, variance_value, comb_type,
            config_.getProcessingMode() == ProcessingMode::PPP ? "PPP" : "PPP-RTK");

        return true;
    }

    bool PppModel::processIonoFreeObservation(const RinexObservation& obs, PppState& state,
        PppObservation& ppp_obs, const std::string& system_str,
        const std::vector<std::pair<std::string, std::string>> selected_signals,
        const std::string& comb_type, const SatGeometry& geom) {

        if (comb_type != "dual" && comb_type != "triple") {
            log_manager_.getLogger("ppp_model")->warn("Invalid combination type {} for {}", comb_type, obs.satellite);
            return false;
        }

        if (selected_signals.size() < 2) {
            log_manager_.getLogger("ppp_model")->warn(
                "Too few signal pairs for {} combination for {} (got {})",
                comb_type, obs.satellite, selected_signals.size());
            return false;
        }

        // Validate signal pairs and split into code / phase.
        std::vector<std::pair<std::string, std::string>> code_pairs;
        std::vector<std::pair<std::string, std::string>> phase_pairs;
        code_pairs.reserve(selected_signals.size());
        phase_pairs.reserve(selected_signals.size());

        for (const auto& pair : selected_signals) {
            if (pair.first.empty() || pair.second.empty()) {
                log_manager_.getLogger("ppp_model")->warn(
                    "Empty signal in selected pair for {} {}: first={}, second={}",
                    obs.satellite, system_str, pair.first, pair.second);
                return false;  // programming error in selectIonoFreePairs
            }
            // Skip individual pairs whose measurements are not present for
            // this sat instead of aborting the whole sat.  selectIonoFreePairs
            // already guards its candidates against the per-sat measurement
            // set; this branch is a second guard for a caller that proposes a
            // pair the canonical map names but this sat did not measure.  If
            // both code_pairs and phase_pairs end up empty, the post-loop
            // check below catches it.
            if (!obs.measurements.count(pair.first) || !obs.measurements.count(pair.second)) {
                log_manager_.getLogger("ppp_model")->debug(
                    "Skipping pair for {} {}: {} present={}, {} present={}",
                    obs.satellite, system_str,
                    pair.first, obs.measurements.count(pair.first),
                    pair.second, obs.measurements.count(pair.second));
                continue;
            }
            if (obsTypeOf(pair.first) == ObsType::Code && obsTypeOf(pair.second) == ObsType::Code) {
                code_pairs.push_back(pair);
            } else if (obsTypeOf(pair.first) == ObsType::Phase && obsTypeOf(pair.second) == ObsType::Phase) {
                phase_pairs.push_back(pair);
            } else {
                log_manager_.getLogger("ppp_model")->warn(
                    "Invalid mixed signal pair for {} {}: {} / {}",
                    obs.satellite, system_str, pair.first, pair.second);
                return false;  // programming error
            }
        }

        if (code_pairs.empty() && phase_pairs.empty()) {
            log_manager_.getLogger("ppp_model")->warn("No valid iono-free signal pairs for {} {}", obs.satellite, system_str);
            return false;
        }

        const double pole_tide_corr = computePoleTideProjection(geom.rx_pos, obs.time, ppp_obs.los);

        bool success = false;
        for (const auto& p : code_pairs) {
            success = processIonoFreePair(obs, ppp_obs, system_str, p, 'C', geom, pole_tide_corr, comb_type) || success;
        }
        for (const auto& p : phase_pairs) {
            success = processIonoFreePair(obs, ppp_obs, system_str, p, 'L', geom, pole_tide_corr, comb_type) || success;
        }

        // Move raw RINEX measurements to raw_observed; only combined keys (containing '_') stay.
        for (auto it = ppp_obs.observed.begin(); it != ppp_obs.observed.end(); ) {
            if (!isIonoFreePairLabel(it->first)) {
                ppp_obs.raw_observed[it->first] = it->second;
                it = ppp_obs.observed.erase(it);
            } else {
                ++it;
            }
        }

        return success;
    }

    // Each signal gets the same corrections as the iono-free path (range, sat
    // clock, relativistic, hydrostatic tropo, antenna, bias, Shapiro, solid,
    // ocean and pole tide, atmospheric loading, higher-order ionosphere) but
    // forms no dual-frequency combination.  The first-order ionosphere is not
    // modelled here: the modeled value is geometry plus corrections, and
    // MeasurementModel adds the per-satellite slant iono state scaled by the
    // frequency coefficient.
    bool PppModel::processUncombinedObservation(const RinexObservation& obs, PppState& state,
        PppObservation& ppp_obs, const std::string& system_str,
        const std::vector<std::pair<std::string, std::string>>& selected_signals,
        const SatGeometry& geom) {

        const double pole_tide_corr = computePoleTideProjection(geom.rx_pos, obs.time, ppp_obs.los);

        const auto& n = config_.getDefaultMeasurementNoise();
        const double default_code_var = n.code_std_m * n.code_std_m;
        const double default_phase_var = n.phase_std_m * n.phase_std_m;

        bool success = false;

        for (const auto& sig_pair : selected_signals) {
            const std::string& type = sig_pair.first.empty() ? sig_pair.second : sig_pair.first;
            if (type.empty()) continue;

            if (!obs.measurements.count(type)) {
                log_manager_.getLogger("ppp_model")->trace(
                    "Missing measurement for {} on {} in uncombined mode", type, obs.satellite);
                continue;
            }

            // Skip code signals that have no BIA product entry when
            // estimation.require_bia_for_signals is set and biases are applied
            // (model_corrections.enable_code_phase_bias).  Phase measurements are
            // always kept: the float ambiguity absorbs any time-constant satellite
            // phase bias left by missing BIA coverage.  With estimate_sat_biases
            // on, code signals are also kept, because a per-satellite bias state
            // absorbs the uncorrected delay.  MW slip detection is unaffected (it
            // uses raw_observed).
            if (obsTypeOf(type) == ObsType::Code
                && config_.requireBiaForSignals()
                && !config_.estimateSatBiases()
                && config_.getModelCorrections().enable_code_phase_bias
                && !gnss_corrections_.hasBiasEntry(obs.satellite, type)) {
                log_manager_.getLogger("ppp_model")->debug(
                    "Skipping code {} on {} — no BIA entry (require_bia_for_signals=true)",
                    type, obs.satellite);
                continue;
            }

            // Skip signals without strict ATX coverage when
            // @c model_corrections.require_atx_coverage is set.  Both the
            // satellite and the receiver antenna entries must supply a
            // finite PCO and a populated PCV for this signal's exact
            // frequency, with no fallback chain.  This makes the ATX file
            // an authoritative allowlist when "all" signals are requested
            // but only an ATX-curated subset should be processed.
            if (config_.getModelCorrections().require_atx_coverage
                && !antenna_.hasFullAtxCoverage(obs.satellite, type, obs.system)) {
                log_manager_.getLogger("ppp_model")->debug(
                    "Skipping {} on {} — no strict ATX coverage (require_atx_coverage=true)",
                    type, obs.satellite);
                continue;
            }

            const ObsType sig_type = obsTypeOf(type);
            if (sig_type != ObsType::Code && sig_type != ObsType::Phase) continue;
            const char meas_type = static_cast<char>(sig_type);  // 'C' or 'L', as the I2/I3 term takes it

            const double freq = ppp_utils_.getFrequency(type, obs.system, obs.satellite);
            if (freq <= 0.0) {
                log_manager_.getLogger("ppp_model")->warn(
                    "Invalid frequency for {} on {} {}", type, obs.satellite, system_str);
                continue;
            }

            // Per-signal higher-order ionosphere correction (I₂ + I₃).
            // In uncombined / PPP-RTK mode the first-order ionosphere is
            // estimated as a per-satellite slant state; modelling I_h here
            // keeps higher-order content out of that state, so it
            // represents I₁ only.  No-op when disabled or when no GIM is
            // set; see PppModel::computeHigherOrderIonoCorrection.
            const double i_h_corr = computeHigherOrderIonoCorrection(
                obs.time, geom.rx_pos, geom.sat_pos, freq, meas_type);

            const double modeled_value = computeBaseModeledValue(obs, ppp_obs, geom, type)
                + pole_tide_corr + i_h_corr;

            double observed_value = obs.measurements.at(type);
            if (sig_type == ObsType::Phase) {
                const double wavelength = ppp_utils_.getWavelength(obs.system, type, obs.satellite);
                if (wavelength <= 0.0) {
                    log_manager_.getLogger("ppp_model")->warn(
                        "Invalid wavelength for {} on {} {}", type, obs.satellite, system_str);
                    continue;
                }
                observed_value *= wavelength;
            }

            const double fallback_var = obs.variances.count(type) ? obs.variances.at(type)
                : (sig_type == ObsType::Code ? default_code_var : default_phase_var);
            // Zenith pass (elevation_deg=90 → sin²=1 neutralizes elevation amplification,
            // preserving block/band/attribute/SNR scaling).  Consumed by MwSlipDetector
            // as a pair-aware noise floor that doesn't scale with line-of-sight geometry.
            const double zenith_variance = stochastic_model_.computeVariance(
                type, obs.measurements, 90.0, fallback_var,
                obs.satellite, antenna_.getAntennas());
            double variance = stochastic_model_.computeVariance(
                type, obs.measurements, geom.elevation, fallback_var,
                obs.satellite, antenna_.getAntennas());
            // Phase-only inflation for a substituted receiver ATX (no-op unless
            // atx_substitution_phase_std_m > 0).  Applied to the elevation-scaled
            // KF variance only; the zenith variance feeding MwSlipDetector is left
            // unchanged, because the slowly varying PCV bias cancels in epoch
            // differencing and inflating it there would desensitise slip detection.
            variance += phaseAtxSubstitutionVarInflation(type, obs.satellite, obs.system, geom.elevation);

            ppp_obs.observed[type] = observed_value;
            ppp_obs.modeled[type] = modeled_value;
            ppp_obs.variances[type] = variance;
            ppp_obs.zenith_variances[type] = zenith_variance;

            log_manager_.getLogger("ppp_model")->trace(
                "Uncombined {} for {} ({}): observed={:.3f} m, modeled={:.3f} m, variance={:.6f}, freq={:.3f} MHz",
                type, obs.satellite, (sig_type == ObsType::Code ? "CODE" : "PHASE"),
                observed_value, modeled_value, variance, freq / 1e6);

            success = true;
        }

        return success;
    }

    // -----------------------------------------------------------------------
    // Higher-order ionosphere (I₂ + I₃)
    // -----------------------------------------------------------------------

    double PppModel::computeHigherOrderIonoCorrection(const GnssTime& time,
                                                      const Eigen::Vector3d& rx_pos,
                                                      const Eigen::Vector3d& sat_pos,
                                                      double frequency_hz,
                                                      char meas_type) const {
        if (!config_.getModelCorrections().enable_higher_order_ionosphere) return 0.0;
        if (gim_ == nullptr || !gim_->isLoaded()) return 0.0;
        if (frequency_hz <= 0.0) return 0.0;

        const GimQuery q = gim_->slantIonoDelay(time, rx_pos, sat_pos, frequency_hz);
        if (!q.valid) return 0.0;

        return higher_order_iono_.slantHigherOrderDelay(
            rx_pos, sat_pos,
            q.ipp_lat_rad, q.ipp_lon_rad, q.ipp_radius_m,
            q.stec_tecu, frequency_hz, meas_type);
    }

    // Returns 0 when the first two (or three) priority-list signals are all
    // measured, i.e. an iono-free combination is available and removes the
    // delay.  Otherwise returns the Klobuchar delay, or 0 when the Klobuchar
    // model is disabled or its eight coefficients are missing.
    double PppModel::computeIonosphericDelay(const GnssTime& time,
        const Eigen::Vector3d& rx_pos,
        const Eigen::Vector3d& sat_pos,
        const std::string& freq_type,
        System system,
        const std::map<std::string, double>& measurements) const {
        double freq = ppp_utils_.getFrequency(freq_type, system, "");
        if (freq <= 0.0) {
            log_manager_.getLogger("ppp_model")->warn("Invalid frequency for {} on system {}", freq_type, static_cast<int>(system));
            return 0.0;
        }

        std::string system_str = ppp_utils_.getSystemString(system);
        auto it = signal_priorities_.find(system_str);
        if (it == signal_priorities_.end()) {
            log_manager_.getLogger("ppp_model")->warn("No signal priorities defined for system {}", system_str);
            return 0.0;
        }
        const auto& signals = it->second;

        if (signals.size() >= 3 && measurements.count(signals[0]) && measurements.count(signals[1]) && measurements.count(signals[2])) {
            log_manager_.getLogger("ppp_model")->trace("Triple-frequency iono-free combination available for {}: ionospheric delay=0.0 m", freq_type);
            return 0.0; // Ionosphere-free, no delay
        }
        if (signals.size() >= 2 && measurements.count(signals[0]) && measurements.count(signals[1])) {
            log_manager_.getLogger("ppp_model")->trace("Dual-frequency iono-free combination available for {}: ionospheric delay=0.0 m", freq_type);
            return 0.0; // Ionosphere-free, no delay
        }
        if (!ionosphere_.has_value()) {
            // Klobuchar is disabled in model_corrections
            // (enable_klobuchar_ionosphere), so a row that needs a
            // single-frequency a-priori delay gets 0.  The iono-free, DD and
            // uncombined PPP-RTK paths do not call this function.
            return 0.0;
        }
        if (klobuchar_coeffs_.size() != 8) {
            log_manager_.getLogger("ppp_model")->warn("No Klobuchar coefficients available for {}", freq_type);
            return 0.0;
        }
        double delay = ionosphere_->computeKlobucharDelay(time, rx_pos, sat_pos, freq);
        log_manager_.getLogger("ppp_model")->trace("Computed Klobuchar ionospheric delay for {}: {:.3f} m", freq_type, delay);
        return delay;
    }

    // Forms the LC combination from two measurements with frequency-dependent
    // coefficients; returns 0.0 on error.
    double PppModel::computeIonoFreeCombination(const std::map<std::string, double>& measurements,
        System system,
        const std::string& signal1,
        const std::string& signal2) const {
        if (!measurements.count(signal1) || !measurements.count(signal2)) {
            log_manager_.getLogger("ppp_model")->warn("Missing measurements for signals {} or {} in iono-free combination", signal1, signal2);
            return 0.0;
        }

        double freq1 = ppp_utils_.getFrequency(signal1, system, "");
        double freq2 = ppp_utils_.getFrequency(signal2, system, "");
        if (freq1 <= 0.0 || freq2 <= 0.0 || std::abs(freq1 - freq2) < 1e-6) {
            log_manager_.getLogger("ppp_model")->warn("Invalid or identical frequencies for {} ({:.3f} MHz) and {} ({:.3f} MHz)",
                signal1, freq1 / 1e6, signal2, freq2 / 1e6);
            return 0.0;
        }

        double f1_sq = freq1 * freq1, f2_sq = freq2 * freq2;
        double c1 = f1_sq / (f1_sq - f2_sq);
        double c2 = -f2_sq / (f1_sq - f2_sq);
        if (!std::isfinite(c1) || !std::isfinite(c2)) {
            log_manager_.getLogger("ppp_model")->warn("Non-finite coefficients for iono-free combination: c1={:.3f}, c2={:.3f}", c1, c2);
            return 0.0;
        }

        double combination = c1 * measurements.at(signal1) + c2 * measurements.at(signal2);
        if (!std::isfinite(combination)) {
            log_manager_.getLogger("ppp_model")->warn("Non-finite iono-free combination for signals {} and {}: {:.3f}",
                signal1, signal2, combination);
            return 0.0;
        }

        log_manager_.getLogger("ppp_model")->trace("Computed iono-free combination for signals {} and {}: value={:.3f} m, "
            "freqs=[{:.3f}, {:.3f}] MHz, coeffs=[{:.3f}, {:.3f}]",
            signal1, signal2, combination, freq1 / 1e6, freq2 / 1e6, c1, c2);
        return combination;
    }

    // GLONASS is FDMA, so a cycle count depends on the satellite's channel
    // frequency.  Returns @p observed_data × f_k / f_ref, with f_k the satellite's
    // channel frequency for @p freq_type and f_ref the channel-0 base frequency
    // (PppUtils::getReferenceFrequency).  The ratio is dimensionless, so the result
    // has the input's unit: cycles, as the trace line labels them (a range in
    // metres does not depend on the carrier frequency).  For cycles this converts a
    // count at f_ref into a count at f_k; the opposite direction is f_ref / f_k.
    // Returns the input unchanged for non-GLONASS systems, empty inputs or invalid
    // frequencies.
    double PppModel::rescaleGlonassObservation(double observed_data, const std::string& freq_type,
        System system, const std::string& satellite) const {
        if (system != System::GLONASS) {
            return observed_data;
        }

        if (freq_type.empty() || satellite.empty()) {
            log_manager_.getLogger("ppp_model")->warn("Invalid inputs for GLONASS rescaling: freq_type='{}', satellite='{}'",
                freq_type, satellite);
            return observed_data;
        }

        double actual_freq = ppp_utils_.getFrequency(freq_type, system, satellite);
        double ref_freq = ppp_utils_.getReferenceFrequency(freq_type, system);
        if (actual_freq <= 0.0 || ref_freq <= 0.0 || !std::isfinite(actual_freq) || !std::isfinite(ref_freq)) {
            log_manager_.getLogger("ppp_model")->warn("Cannot rescale GLONASS observation for type {}, satellite {}: actual_freq={:.3f} MHz, ref_freq={:.3f} MHz",
                freq_type, satellite, actual_freq / 1e6, ref_freq / 1e6);
            return observed_data;
        }

        double scaled_data = observed_data * (actual_freq / ref_freq);
        log_manager_.getLogger("ppp_model")->trace("Rescaled GLONASS observation for type {}, satellite {}: from {:.3f} to {:.3f} cycles, actual_freq={:.3f} MHz, ref_freq={:.3f} MHz",
            freq_type, satellite, observed_data, scaled_data, actual_freq / 1e6, ref_freq / 1e6);
        return scaled_data;
    }

    /**
     * @brief Accessor for the RinexParser used by this model.
     * @return Const reference to the configured RinexParser.
     */
    const RinexParser& PppModel::getRinexParser() const {
        return rinex_parser_;
    }

} // namespace GnssProcessor
//#endif//#endif