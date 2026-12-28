/**
 * @file GnssConfigCombinations.cpp
 * @brief Settings that do not go together: which of them stop a run, and which get a warning.
 *
 * A section loader sees its own section.  The rules here read the whole configuration, after every section is
 * loaded, because each of them needs two settings or more:
 *
 *   - @c GnssConfig::refusedCombinations : settings with which a run would give wrong results.  The application asks
 *     for them once, before it reads any data, prints all of them and stops (Application::initLoggingAndConfig).
 *     The loader itself accepts the file, so a tool or a test can still read it.
 *   - @c GnssConfig::settleCombinations_ : settings that are only useless or worse together.  The loader names them in
 *     a warning and switches off what cannot act.
 *   - @c GnssConfig::reportSettings_ : settings the program does not know, settings whose main switch is off, and
 *     settings given by an old short name (KnownConfigKeys.hpp).  One warning each; unknown ones stop the run on
 *     request.
 *
 * Each text names the settings by their full keys and says what to change.
 */

#include "config/GnssConfig.hpp"
#include "config/GnssConfigJsonHelpers.hpp"
#include "config/KnownConfigKeys.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/RetiredConfigKeys.hpp"
#include "config/StationReturnConfig.hpp"
#include "logging/LogManager.hpp"

#include <fmt/format.h>
#include <fmt/ranges.h>   // fmt::join

#include <nlohmann/json.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace GnssProcessor {

std::vector<std::string> GnssConfig::refusedCombinations() const {
    std::vector<std::string> refused;
    const bool live = app_mode_ == AppMode::RealTime;
    // The built-in receiver of a network file runs beside the network, on the network's kept products (a replay, or
    // live), and as the test of a station that returns.
    const ClosedLoopConfig& user = network_config_->closed_loop;
    const bool user_runs = isNetworkMode() && (user.enable || !user.replay_products_path.empty()
                                               || network_config_->station_verdict_return);
    // A live receiver on a network's products takes its form from the profile (applyNetworkConsumerProfile).
    const bool on_product = live && !realtime_config_.network_products_path.empty();
    const bool own_differences = on_product && network_consumer_config_.enable
                                     ? !network_consumer_config_.undifferenced
                                     : enable_between_satellite_sd_;
    const bool fixes = isNetworkMode() ? user_runs && user.ar_mode > 0 : ar_mode_ > 0;

    // ---- The phase wind-up in fractions of a cycle, with a reference satellite ----
    // The modelled wind-up then wraps at half a cycle, so the reference satellite's phase steps by a whole cycle in the
    // middle of its pass, and the difference carries the step into every other satellite.
    const bool own_reference       = !isNetworkMode() && !isBaselineMode() && own_differences;
    const bool user_reference      = user_runs && !user.consumer_undifferenced;
    const bool baseline_with_phase = isBaselineMode() && !baseline_config_.code_only;
    if (model_corrections_.enable_phase_windup && !accumulate_phase_windup_
        && (own_reference || user_reference || baseline_with_phase))
        refused.push_back(fmt::format(
            "estimation.accumulate_phase_windup is false (or not in the file) while {}: the modelled phase wind-up "
            "wraps at half a cycle, and the reference satellite carries that step of one cycle into every other one.  "
            "Set estimation.accumulate_phase_windup to true.",
            own_reference    ? "the receiver takes a reference satellite (estimation.between_satellite_sd.enabled, or "
                               "processing.network_consumer.undifferenced false)"
            : user_reference ? "the network's built-in receiver takes a reference satellite "
                               "(network.closed_loop.consumer_undifferenced false)"
                             : "a baseline differences between satellites"));

    // ---- The network's phase biases held, beside the settled flags ----
    if (isNetworkMode() && network_config_->emit_pb_hold && network_config_->ring_fix.enable
        && network_config_->ring_fix.settled_flags)
        refused.push_back(
            "network.emit_pb_hold and network.ring_fix.settled_flags are both on: the hold sends the phase biases of an "
            "earlier epoch, so a user would read a flag that says settled beside a bias whose integers the network has "
            "withdrawn.  Switch network.emit_pb_hold off, or network.ring_fix.settled_flags.");

    // ---- The place test of a returning station, with a receiver without a reference satellite ----
    if (isNetworkMode() && network_config_->station_return && network_config_->station_return->place_test
        && user.consumer_undifferenced)
        refused.push_back(
            "network.station_verdict_place_test and network.closed_loop.consumer_undifferenced are both on: the test "
            "reads the phases held to each constellation's reference satellite, so it could never be read, and a station "
            "that has moved would stay out.  Switch one of the two off.");

    // ---- Fixing a part of the integers, beside the pair test ----
    if (fixes && ar_enable_partial_ar_ && ar_nl_pair_sigma_test_)
        refused.push_back(
            "estimation.ambiguity_resolution.enable_partial_ar and .nl_pair_sigma_test are both on: the search for a "
            "part of the integers does not ask the pair test, so it accepts sets that the test has refused.  Switch "
            "one of the two off (the test is the safer one to keep).");

    // ---- The inertial sensor ----
    if (imu_config_.enabled || aiding_.imu)
        refused.push_back(
            "imu.enabled (or estimation.aiding.imu) is on: the inertial path is not usable yet.  A run over recorded "
            "data passes over the sensor, and a live one would take it in with wrong equations.  Remove the setting.");

    // ---- Satellites below the horizon ----
    if (!(elevation_mask_deg_ > 0.0))
        refused.push_back(fmt::format(
            "processing.elevation_mask_deg is {:g}: a mask of 0 or less lets satellites below the horizon in, at the "
            "weight of a satellite overhead.  Set a mask above 0 degrees (10 is the default).",
            elevation_mask_deg_));

    // ---- The export of the session's sums, beside the phase color ----
    if (enable_neq_export_ && estimation_phase_colour_state_)
        refused.push_back(
            "processing.enable_neq_export and estimation.phase_colour_state are both on: the exported sums take each "
            "satellite's phase color for one constant, which cannot be told from its ambiguities, so the sums cannot "
            "be solved.  Switch one of the two off.");

    // ---- Live runs on a stream of corrections ----
    const auto& stream        = realtime_config_.corrections;
    const bool on_corrections = live && (stream.enabled || on_product);
    if (on_corrections && ar_mode_ > 0 && !uncombined_enabled_ && !isBaselineMode())
        refused.push_back(
            "estimation.ambiguity_resolution.mode is above 0 with ionosphere-free observations on a stream of "
            "corrections: the stream's phase biases belong to single signals and are not applied to the combination, so "
            "the integers would be fixed without them.  Set processing.uncombined_enabled to true, or "
            "estimation.ambiguity_resolution.mode to 0.");
    if (live && realtime_config_.use_precise_orbits && stream.enabled)
        refused.push_back(
            "realtime.use_precise_orbits and realtime.corrections.enabled are both on: the stream's orbit corrections "
            "belong to the broadcast orbit and would be added to the precise one, and a stream without them has its "
            "clocks left out.  Switch one of the two off.");
    // A network's product has clocks for the orbit the receiver already holds, so its clocks may be kept.  The profile can
    // leave them out; then the stream's are used.
    const bool product_clocks = on_product && (!network_consumer_config_.enable || network_consumer_config_.clock);
    if (live && stream.enabled && !product_clocks && stream.accept != "orbit_only" && ssr_clock_stale_hold_factor_ > 1.0)
        refused.push_back(fmt::format(
            "processing.ssr_clock_stale_hold_factor is {:g} on a stream of orbit and clock corrections: a late clock "
            "would be kept after its orbit correction has ended, and it is wrong without it.  Remove the setting.",
            ssr_clock_stale_hold_factor_));

    // ---- Settings the program does not know, on request ----
    if (refuse_unknown_settings_ && !unknown_settings_.empty())
        refused.push_back(fmt::format(
            "{} setting(s) of the file are not known to this program, and processing.config_key_check is \"refuse\": "
            "{}.  Correct or remove them.", unknown_settings_.size(), fmt::join(unknown_settings_, ", ")));
    return refused;
}

void GnssConfig::reportSettings_(const nlohmann::json& json, LogManager& log_manager) {
    const auto log = log_manager.getLogger("gnss_config");
    const std::string check = detail::toLower(
        detail::jval<std::string>(json, "processing.config_key_check", "", std::string("warn")));
    refuse_unknown_settings_ = check == "refuse";
    if (check != "warn" && check != "refuse")
        log->warn("processing.config_key_check \"{}\" is neither \"warn\" nor \"refuse\"; using \"warn\".", check);

    unknown_settings_ = unknownConfigKeys(json);
    std::vector<std::string> unnamed = unknown_settings_;
    if (isNetworkMode())   // the network's loader has named the retired ones, each with its reason
        for (const RetiredKeyHit& hit : findRetiredConfigKeys(json))
            for (const std::string& s : hit.spellings)
                unnamed.erase(std::remove(unnamed.begin(), unnamed.end(), s), unnamed.end());
    if (!unnamed.empty())
        log->warn("{} setting(s) of the file are not known to this program and change nothing (a typing error, or a "
                  "setting of another version): {}.", unnamed.size(), fmt::join(unnamed, ", "));

    const auto short_names = takeShortConfigNames();
    std::vector<std::string> idle;
    for (const auto& [setting, main_switch] : settingsWithoutTheirSwitch(json, short_names))
        idle.push_back(fmt::format("{} (needs {})", setting, main_switch));
    if (!idle.empty())
        log->warn("{} setting(s) of the file change nothing in this run, because the setting they depend on is off: {}.",
                  idle.size(), fmt::join(idle, ", "));

    std::vector<std::string> shortened;
    for (const auto& [short_name, path] : short_names)
        shortened.push_back(fmt::format("{} (now {})", short_name, path));
    if (!shortened.empty())
        log->warn("{} setting(s) of the file are given by an old short name.  They are read; write the full name "
                  "instead: {}.", shortened.size(), fmt::join(shortened, ", "));
}

void GnssConfig::settleCombinations_(LogManager& log_manager) {
    const auto log = log_manager.getLogger("gnss_config");

    if (run_smoother_ && ar_mode_ > 0)
        log->warn("processing.run_smoother with estimation.ambiguity_resolution.mode {}: the smoother goes back over "
                  "states without the fixed integers, so before the first fix its positions are worse than the "
                  "forward ones.  Use the forward solution, or set the mode to 0.",
                  ar_mode_);

    // A phase-color state is born for uncombined observations with one ambiguity per band; without one the switch would
    // be reported as on and do nothing.
    if (estimation_phase_colour_state_
        && (!uncombined_enabled_ || state_ambiguity_basis_ == StateAmbiguityBasis::NlWl)) {
        log->warn("estimation.phase_colour_state is off for this run: the state exists only with processing."
                  "uncombined_enabled true and estimation.state_ambiguity_basis \"per_band\" (here {}, \"{}\").",
                  uncombined_enabled_, state_ambiguity_basis_ == StateAmbiguityBasis::NlWl ? "nl_wl" : "per_band");
        estimation_phase_colour_state_ = false;
        user_phase_colour_armed_       = false;   // what the engine asks
    }
}

} // namespace GnssProcessor
