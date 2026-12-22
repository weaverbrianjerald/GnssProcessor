/**
 * @file PppModelObservableForming.cpp
 * @brief Observed and modelled values, with variances, for the signals selected on one satellite.
 *
 * The ionosphere-free path (processIonoFreeObservation, one processIonoFreePair for each code or phase pair) and the
 * uncombined path (processUncombinedObservation, one row for each signal), both on the modelled range that
 * computeBaseModeledValue (PppModel.cpp) gives; and the terms they need: the second- and third-order ionosphere, the
 * Klobuchar delay, the ionosphere-free combination and the GLONASS channel scaling.
 */

#include "model/PppModel.hpp"

#include "atmosphere/GlobalIonosphereMap.hpp"
#include "atmosphere/HigherOrderIonosphere.hpp"
#include "common/GnssIdentity.hpp"           // obsTypeOf, isIonoFreePairLabel
#include "config/GnssConfig.hpp"

#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <Eigen/Dense>

namespace GnssProcessor {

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

} // namespace GnssProcessor
