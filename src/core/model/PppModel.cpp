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
 * This file: the construction, the state's start, one epoch over all satellites
 * (computeModels) and the corrections both observation paths share
 * (computeBaseModeledValue, computePoleTideProjection).  The other members:
 *  - PppModelSignalSelection.cpp:   which signals of one satellite are used
 *                                   (selectSignals and what it calls).
 *  - PppModelCanonicalSignals.cpp:  which channel stands for a band over the run,
 *                                   and the signals the network declares.
 *  - PppModelObservableForming.cpp: observed and modelled values of the selected
 *                                   signals (processIonoFreeObservation,
 *                                   processUncombinedObservation).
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
#include "products/ProductCache.hpp"
#include "products/LiveEphemerisStore.hpp"
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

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
                                 std::map<std::string, DropReason>* drop_reasons,
                                 std::vector<std::string>* signal_notes) {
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
        decideConstellationCanonicals(observations, signal_notes);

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

    /**
     * @brief Accessor for the RinexParser used by this model.
     * @return Const reference to the configured RinexParser.
     */
    const RinexParser& PppModel::getRinexParser() const {
        return rinex_parser_;
    }

} // namespace GnssProcessor
//#endif//#endif