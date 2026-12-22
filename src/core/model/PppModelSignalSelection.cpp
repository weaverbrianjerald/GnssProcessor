/**
 * @file PppModelSignalSelection.cpp
 * @brief Which signals of one satellite the receiver's model uses this epoch: bands, channels, pairs.
 *
 * The band tables (RINEX prefix to band name, frequency mode to bands) and the drop of the sidebands a tracked wideband
 * replaces; the best code and phase of each band (buildFrequencyBandMap); then either every band's signals on the
 * uncombined path (selectUncombinedSignals) or ionosphere-free pairs (selectIonoFreePairs), with one code and one phase
 * as the fallback.  selectSignals calls them in that order; computeModels (PppModel.cpp) calls selectSignals once for
 * each satellite.  Which channel stands for a band over the whole run is decided in PppModelCanonicalSignals.cpp.
 */

#include "model/PppModel.hpp"

#include "common/GnssIdentity.hpp"               // systemFromName, obsTypeOf
#include "config/GnssConfig.hpp"
#include "measurement/StateInitializer.hpp"      // systemToClockRefChar
#include "network/assembly/SecondCodeScope.hpp"  // secondCodeCompanions
#include "network/assembly/SecondPhaseScope.hpp" // secondPhaseCompanions
#include "products/ProductCache.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

// ===========================================================================
// File-scope frequency / band mapping tables
// ===========================================================================

namespace {

/// Map system display name to the single-char key used in ClockRefMap: the RINEX
/// letter of systemFromName, with '\0' (not rinexLetter's '?') for a name outside the
/// traits table.  It differs from the name match it replaced on a one-letter text
/// ("G" reads as GPS), and only names reach it (the caller passes systemName of an
/// observation's system).
char systemNameToClockRefChar(const std::string& sys) {
    return StateInitializer::systemToClockRefChar(systemFromName(sys));
}

/// Maps system name + FrequencyMode to the target frequency bands for pair formation.
const std::map<std::string, std::map<FrequencyMode, std::vector<std::string>>>& getBandMap() {
    // FrequencyMode::Independent uses All's candidate band list; the two differ
    // only in the per-satellite sideband pruning that activeFrequencyBands()
    // applies downstream.  Independent is copied from All below instead of listed
    // separately, so the two lists cannot diverge, and the static coarse filter
    // (getAllowedBandDigits) reads that list as the band-digit superset.
    static const std::map<std::string, std::map<FrequencyMode, std::vector<std::string>>> table = [] {
        std::map<std::string, std::map<FrequencyMode, std::vector<std::string>>> t = {
            {"GPS",     {{FrequencyMode::Dual, {"L1", "L2"}}, {FrequencyMode::Triple, {"L1", "L2", "L5"}}, {FrequencyMode::All, {"L1", "L2", "L5"}}}},
            {"Galileo", {{FrequencyMode::Dual, {"E1", "E5a"}}, {FrequencyMode::Triple, {"E1", "E5a", "E5b"}}, {FrequencyMode::All, {"E1", "E5a", "E5b", "E6", "E5"}}}},
            {"GLONASS", {{FrequencyMode::Dual, {"G1", "G2"}}, {FrequencyMode::Triple, {"G1", "G2", "G3"}}, {FrequencyMode::All, {"G1", "G2", "G3", "G1a", "G2a"}}}},
            {"BeiDou",  {{FrequencyMode::Dual, {"B1I", "B3"}}, {FrequencyMode::Triple, {"B1I", "B3", "B2a"}}, {FrequencyMode::All, {"B1C", "B1I", "B2a", "B2b", "B2ab", "B3"}}}},
            {"QZSS",    {{FrequencyMode::Dual, {"L1", "L2"}}, {FrequencyMode::Triple, {"L1", "L2", "L5"}}, {FrequencyMode::All, {"L1", "L2", "L5", "L6"}}}},
            {"SBAS",    {{FrequencyMode::Dual, {"L1", "L5"}}, {FrequencyMode::Triple, {"L1", "L5"}}, {FrequencyMode::All, {"L1", "L5"}}}}
        };
        for (auto& kv : t) kv.second[FrequencyMode::Independent] = kv.second[FrequencyMode::All];
        return t;
    }();
    return table;
}

/// Human-readable label for a FrequencyMode value.
const char* frequencyModeLabel(FrequencyMode m) {
    switch (m) {
    case FrequencyMode::Dual:        return "Dual";
    case FrequencyMode::Triple:      return "Triple";
    case FrequencyMode::All:         return "All";
    case FrequencyMode::Independent: return "Independent";
    default:                         return "Unknown";
    }
}

/// Drop the E5/B2 sidebands from @p bands when this satellite also reports the
/// coherent wideband (RINEX band 8: Galileo E5 AltBOC, BeiDou B2(a+b)).
/// Implements FrequencyMode::Independent: the wideband is the joint coherent
/// processing of the same sidebands, so keeping all three would feed correlated
/// rows to the diagonal-R filter as independent ones and over-count the band.
/// When the wideband is not observed for this satellite, the sidebands are kept
/// and no band is lost.  No-op for systems without a band-8 wideband (GPS,
/// GLONASS, QZSS, SBAS).
void pruneRedundantSidebands(const std::string& system_str,
                             std::vector<std::string>& bands,
                             const ObsValueMap<double>& measurements) {
    // Logical sideband band-names superseded by the band-8 wideband, per system.
    static const std::map<std::string, std::vector<std::string>> kSidebands = {
        {"Galileo", {"E5a", "E5b"}},   // superseded by "E5"   (alt-BOC, band 8)
        {"BeiDou",  {"B2a", "B2b"}},   // superseded by "B2ab" (band 8)
    };
    const auto sit = kSidebands.find(system_str);
    if (sit == kSidebands.end()) return;

    // Require the wideband phase (a band-8 L observable).  Phase is the
    // precision- and ambiguity-critical observable this redundancy concerns,
    // and the wideband can replace the sidebands only when its carrier is
    // tracked.  With band-8 code (C8) alone, the sidebands are kept so the E5/B2
    // carrier is not lost.
    bool wideband_observed = false;
    for (const auto& kv : measurements) {
        const std::string& sig = kv.first;            // e.g. "L8Q", "L8X"
        if (sig.size() >= 2 && obsTypeOf(sig) == ObsType::Phase && sig[1] == '8') {
            wideband_observed = true;
            break;
        }
    }
    if (!wideband_observed) return;                    // fallback: retain sidebands

    for (const auto& sb : sit->second)
        bands.erase(std::remove(bands.begin(), bands.end(), sb), bands.end());
}

/// Active frequency bands for (system, mode): the static band-map list with
/// FrequencyMode::Independent's per-satellite sideband pruning applied.  The
/// single source of truth used by every band-selection path so the uncombined
/// and iono-free flows stay consistent.
std::vector<std::string> activeFrequencyBands(
        const std::string& system_str, FrequencyMode mode,
        const ObsValueMap<double>& measurements) {
    const auto& band_map = getBandMap();
    const auto it = band_map.find(system_str);
    if (it == band_map.end()) return {};
    const auto mit = it->second.find(mode);
    if (mit == it->second.end()) return {};
    std::vector<std::string> bands = mit->second;      // copy
    if (mode == FrequencyMode::Independent)
        pruneRedundantSidebands(system_str, bands, measurements);
    return bands;
}

} // anonymous namespace

/// Maps RINEX observation code prefixes to frequency band names per system.
const std::map<std::string, std::vector<std::pair<std::string, std::string>>>& getSystemToBands() {
    static const std::map<std::string, std::vector<std::pair<std::string, std::string>>> table = {
        {"GPS",     {{"C1", "L1"}, {"L1", "L1"}, {"C2", "L2"}, {"L2", "L2"}, {"C5", "L5"}, {"L5", "L5"}}},
        {"Galileo", {{"C1", "E1"}, {"L1", "E1"}, {"C5", "E5a"}, {"L5", "E5a"}, {"C7", "E5b"}, {"L7", "E5b"}, {"C6", "E6"}, {"L6", "E6"}, {"C8", "E5"}, {"L8", "E5"}}},
        {"GLONASS", {{"C1", "G1"}, {"L1", "G1"}, {"C2", "G2"}, {"L2", "G2"}, {"C3", "G3"}, {"L3", "G3"}, {"C4", "G1a"}, {"L4", "G1a"}, {"C6", "G2a"}, {"L6", "G2a"}}},
        {"BeiDou",  {{"C1", "B1C"}, {"L1", "B1C"}, {"C2", "B1I"}, {"L2", "B1I"}, {"C5", "B2a"}, {"L5", "B2a"}, {"C7", "B2b"}, {"L7", "B2b"}, {"C8", "B2ab"}, {"L8", "B2ab"}, {"C6", "B3"}, {"L6", "B3"}}},
        {"QZSS",    {{"C1", "L1"}, {"L1", "L1"}, {"C2", "L2"}, {"L2", "L2"}, {"C5", "L5"}, {"L5", "L5"}, {"C6", "L6"}, {"L6", "L6"}}},
        {"SBAS",    {{"C1", "L1"}, {"L1", "L1"}, {"C5", "L5"}, {"L5", "L5"}}}
    };
    return table;
}

    // ===========================================================================
    //  Free function: allowed RINEX band digits for (constellation, FrequencyMode)
    // ===========================================================================
    std::set<char> getAllowedBandDigits(const std::string& constellation, FrequencyMode mode) {
        std::set<char> digits;
        const auto& band_map        = getBandMap();
        const auto& system_to_bands = getSystemToBands();

        auto bit = band_map.find(constellation);
        if (bit == band_map.end()) return digits;
        auto mit = bit->second.find(mode);
        if (mit == bit->second.end()) return digits;

        auto sit = system_to_bands.find(constellation);
        if (sit == system_to_bands.end()) return digits;

        // For each allowed band name (e.g. "L1", "E5b"), find every RINEX
        // prefix mapped to it ("C7", "L7" → digit '7' for Galileo E5b)
        // and collect those digits.  A given band name may have multiple
        // prefixes (code + phase share the same digit), so the set
        // deduplicates naturally.
        for (const auto& band_name : mit->second) {
            for (const auto& [prefix, name] : sit->second) {
                if (name == band_name && prefix.size() >= 2)
                    digits.insert(prefix[1]);
            }
        }
        return digits;
    }

    // --- Signal selection: decomposed helpers ---

    bool PppModel::buildFrequencyBandMap(
        const ObsValueMap<double>& measurements,
        const std::string& system_str,
        const std::vector<std::string>& signals,
        std::map<std::string, std::pair<std::string, std::string>>& freq_band_to_signal,
        std::vector<std::string>& freq_bands) const {

        freq_band_to_signal.clear();
        freq_bands.clear();

        const auto& system_to_bands = getSystemToBands();
        auto bands_it = system_to_bands.find(system_str);
        if (bands_it == system_to_bands.end()) return false;

        const auto& band_map = getBandMap();
        if (band_map.find(system_str) == band_map.end()) return false;

        // Which frequency bands this system may use.
        //
        // On the uncombined path with estimation.lock_signals_to_clock_ref (off by
        // default), only the two bands matching the BIA satellite-clock reference
        // observables are admitted, which avoids extra IFB states and keeps the
        // measurement model consistent with the clock/bias products.  Without the
        // lock, or with no clock-ref info for this system, both the uncombined and
        // the combined path use the band list of the configured frequency_mode
        // (legacy key signal_mode).
        std::vector<std::string> clock_ref_bands;  // populated only when lock is active
        const std::vector<std::string>* allowed_bands_ptr = nullptr;
        // When the clock-ref lock is active, maps each RINEX band digit
        // (e.g. '1', '2') to the required tracking attribute (e.g. 'W')
        // so that only signals matching the clock-reference observables
        // are accepted.  Empty when the lock is inactive.
        std::map<char, char> clock_ref_attr;

        const bool use_clock_ref_lock = config_.isUncombinedEnabled()
                                     && config_.lockSignalsToClockRef();

        if (use_clock_ref_lock) {
            // Try to derive the two allowed bands from the BIA clock-reference signals
            const char sys_char = systemNameToClockRefChar(system_str);
            const auto& clock_refs = ProductCache::getInstance().getClockRefSignals();
            auto crit = clock_refs.find(sys_char);
            if (crit != clock_refs.end()) {
                const auto& ref = crit->second;
                // Build RINEX prefix from the clock-ref signal (e.g. "C1W" → "C1")
                // and look up the band name via the system_to_bands table.
                // Also extract the tracking attribute per band digit so that
                // only signals with a matching attribute are accepted later.
                for (const auto* sig : { &ref.sig1, &ref.sig2 }) {
                    if (sig->size() < 2) continue;
                    const std::string prefix = sig->substr(0, 2); // e.g. "C1"
                    for (const auto& [pat, band] : bands_it->second) {
                        if (pat == prefix) {
                            if (std::find(clock_ref_bands.begin(), clock_ref_bands.end(), band)
                                == clock_ref_bands.end()) {
                                clock_ref_bands.push_back(band);
                            }
                            break;
                        }
                    }
                    // Record required tracking attribute for this band digit
                    // (e.g. "C1W" → band digit '1', attribute 'W').
                    if (sig->size() >= 3) {
                        clock_ref_attr[(*sig)[1]] = (*sig)[2];
                    }
                }
            }
            if (!clock_ref_bands.empty()) {
                allowed_bands_ptr = &clock_ref_bands;
                log_manager_.getLogger("ppp_model")->trace(
                    "Clock-ref lock active for {}: allowed bands = [{}], attributes = [{}]",
                    system_str, [&]{
                        std::string s;
                        for (size_t i = 0; i < clock_ref_bands.size(); ++i) {
                            if (i) s += ", ";
                            s += clock_ref_bands[i];
                        }
                        return s;
                    }(), [&]{
                        std::string s;
                        for (auto it = clock_ref_attr.begin(); it != clock_ref_attr.end(); ++it) {
                            if (it != clock_ref_attr.begin()) s += ", ";
                            s += it->first;
                            s += ':';
                            s += it->second;
                        }
                        return s;
                    }());
            }
        }

        // Fall back to the static band map when clock-ref lock is not active
        // or when no clock-ref info was available for this system.
        // Respect the configured signal_mode so the user can control how many
        // frequency bands enter the filter (dual, triple or all).
        std::vector<std::string> resolved_bands;  // owns the Independent-pruned set when the band-map fallback is used
        if (!allowed_bands_ptr) {
            resolved_bands = activeFrequencyBands(system_str, config_.getFrequencyMode(), measurements);
            allowed_bands_ptr = &resolved_bands;
        }

        const auto& allowed_bands = *allowed_bands_ptr;

        // Populate freq_band_to_signal / freq_bands from the priority-ordered
        // signal list, for every signal passing the band and attribute filters.
        //
        // Where the constellation's canonical map was decided at the first epoch
        // (the common case) use it directly: it reflects what the receiver
        // actually tracks and stays stable, so a brief low-elevation dropout does
        // not switch the KF to another tracking attribute and seed a persistent
        // inter-channel-bias-contaminated ambiguity.  A canonical unobserved this
        // epoch simply means selectUncombinedSignals skips the band for this sat.
        auto cit = constellation_canonical_.find(system_str);
        if (cit != constellation_canonical_.end() && !cit->second.empty()) {
            auto applyCached = [&](const std::map<char, char>& attr_filter) {
                for (const auto& [key, sig] : cit->second) {
                    const std::string& band  = key.first;
                    const char         otype = key.second;
                    if (std::find(allowed_bands.begin(), allowed_bands.end(), band)
                        == allowed_bands.end()) continue;
                    // Honour the clock-ref attribute filter when active.
                    if (!attr_filter.empty() && sig.size() >= 3) {
                        auto ait = attr_filter.find(sig[1]);
                        if (ait != attr_filter.end() && sig[2] != ait->second)
                            continue;
                    }
                    if (freq_band_to_signal.find(band) == freq_band_to_signal.end()) {
                        freq_band_to_signal[band] = { "", "" };
                        freq_bands.push_back(band);
                    }
                    auto& [best_code, best_phase] = freq_band_to_signal[band];
                    if (otype == 'C') best_code  = sig;
                    if (otype == 'L') best_phase = sig;
                }
            };
            applyCached(clock_ref_attr);
            if (freq_bands.empty() && !clock_ref_attr.empty()) {
                log_manager_.getLogger("ppp_model")->debug(
                    "Clock-ref attribute lock rejected cached canonical for {}; "
                    "relaxing to band-only lock", system_str);
                static const std::map<char, char> no_attr;
                applyCached(no_attr);
            }
            return !freq_bands.empty();
        }

        // Fallback when the cache is empty for this constellation
        // (decideConstellationCanonicals didn't run, or found no
        // observations for it).  Use the original priority-list walk
        // with per-epoch measurement filtering as a safety net.
        auto populate = [&](const std::map<char, char>& attr_filter) {
            for (const auto& sig : signals) {
                if (!measurements.count(sig)) continue;
                if (!signalAdmitted(system_str, sig)) continue;   // network coverage gate
                // When an attribute filter is active, reject signals whose
                // tracking attribute does not match the clock-reference
                // observable for the corresponding band digit.
                // Signal format is "{type}{band}{attr}" (e.g. "C1W").
                if (!attr_filter.empty() && sig.size() >= 3) {
                    auto ait = attr_filter.find(sig[1]);
                    if (ait != attr_filter.end() && sig[2] != ait->second)
                        continue;
                }
                for (const auto& [pattern, band] : bands_it->second) {
                    if (std::find(allowed_bands.begin(), allowed_bands.end(), band) == allowed_bands.end())
                        continue;
                    if (sig.find(pattern) != 0) continue;

                    if (freq_band_to_signal.find(band) == freq_band_to_signal.end()) {
                        freq_band_to_signal[band] = { "", "" };
                        freq_bands.push_back(band);
                    }
                    auto& [best_code, best_phase] = freq_band_to_signal[band];
                    if (obsTypeOf(sig) == ObsType::Code && (best_code.empty() ||
                        std::find(signals.begin(), signals.end(), sig) <
                        std::find(signals.begin(), signals.end(), best_code))) {
                        best_code = sig;
                    }
                    if (obsTypeOf(sig) == ObsType::Phase && (best_phase.empty() ||
                        std::find(signals.begin(), signals.end(), sig) <
                        std::find(signals.begin(), signals.end(), best_phase))) {
                        best_phase = sig;
                    }
                }
            }
        };

        // First pass: strict attribute match against clock-ref signals.
        populate(clock_ref_attr);

        // If the strict attribute filter produced no results (the receiver
        // does not track the exact clock-ref tracking mode), retry without
        // the attribute constraint so the system is not excluded entirely.
        // The band restriction is still enforced.
        if (freq_bands.empty() && !clock_ref_attr.empty()) {
            log_manager_.getLogger("ppp_model")->debug(
                "Clock-ref attribute lock produced no signals for {}; "
                "relaxing to band-only lock", system_str);
            static const std::map<char, char> no_attr;
            populate(no_attr);
        }

        return !freq_bands.empty();
    }

    bool PppModel::selectUncombinedSignals(
        const RinexObservation& obs, const std::string& system_str,
        const std::map<std::string, std::pair<std::string, std::string>>& freq_band_to_signal,
        const std::vector<std::string>& freq_bands,
        std::vector<std::pair<std::string, std::string>>& selected_signals,
        std::set<std::string>* companion_out,
        std::set<std::string>* second_phase_out) const {

        selected_signals.clear();
        for (const auto& band : freq_bands) {
            auto band_it = freq_band_to_signal.find(band);
            if (band_it == freq_band_to_signal.end()) continue;
            const auto& [best_code, best_phase] = band_it->second;
            bool found_code = false, found_phase = false;
            if (!best_code.empty() && obs.measurements.count(best_code)) {
                selected_signals.emplace_back(best_code, "");
                found_code = true;
            }
            if (!best_phase.empty() && obs.measurements.count(best_phase)) {
                selected_signals.emplace_back(best_phase, "");
                found_phase = true;
            }
            log_manager_.getLogger("ppp_model")->trace(
                "Uncombined band {} for {} {}: code={} ({}), phase={} ({})",
                band, obs.satellite, system_str,
                best_code, found_code ? "ok" : "missing",
                best_phase, found_phase ? "ok" : "missing");
        }

        // channel_mode "all": add every other tracking-mode channel on the
        // already-selected bands.  buildFrequencyBandMap picks one code and one
        // phase per band; this loop adds the remaining channels (e.g. L1W beside
        // L1C, or C1W beside C1C), each as its own KF row and each phase channel
        // with its own ambiguity state.  Channels whose band is not in
        // @p freq_bands are skipped: only the channel dimension widens, not the
        // band dimension.  No-op for channel_mode "single", which asks for the
        // canonical priority-best selection.
        const bool channel_all = (config_.getChannelMode() == ChannelMode::All);
        // On the network path the widening is the single entry for extra channels
        // and subsumes the second code and second phase channels.  Each
        // extra channel it adds is reported through the same two sets those channels
        // fill, so every downstream reader (the receiver inter-signal code state, the
        // two sigma scales, the Melbourne-Wubbena guard, the cell telemetry and both
        // edges of invariant #7) works unchanged and one predicate serves both
        // mechanisms.  A channel is non-canonical when the band map did not select it
        // for its band, the same test the second code channel's receiver side applies.
        const bool subsume =
            channel_all && config_.getProcessingMode() == ProcessingMode::PPP_RTK_Network;
        if (channel_all) {
            std::set<std::string> already;
            for (const auto& sp : selected_signals) {
                if (!sp.first.empty())  already.insert(sp.first);
                if (!sp.second.empty()) already.insert(sp.second);
            }
            const auto& system_to_bands = getSystemToBands();
            auto stb_it = system_to_bands.find(system_str);
            if (stb_it != system_to_bands.end()) {
                for (const auto& [sig, val] : obs.measurements) {
                    if (sig.empty()) continue;
                    const ObsType sig_type = obsTypeOf(sig);
                    if (sig_type != ObsType::Code && sig_type != ObsType::Phase) continue;
                    if (already.count(sig)) continue;
                    // Network coverage gate: never augment with a non-admitted channel.
                    if (!signalAdmitted(system_str, sig)) continue;
                    for (const auto& [pattern, band] : stb_it->second) {
                        if (sig.find(pattern) != 0) continue;
                        if (std::find(freq_bands.begin(), freq_bands.end(), band)
                            == freq_bands.end()) continue;
                        selected_signals.emplace_back(sig, "");
                        already.insert(sig);
                        if (subsume) {
                            // The added row is a second channel only when the band's
                            // canonical row of the same type is present this epoch.
                            // With it absent this is the fallback case, which the
                            // per-epoch sweep counts and the receiver side routes by
                            // the same signal-against-latch test, so the two agree on
                            // which state a row belongs to.
                            auto bit = freq_band_to_signal.find(band);
                            std::string canon;
                            if (bit != freq_band_to_signal.end())
                                canon = (sig_type == ObsType::Code) ? bit->second.first
                                                                    : bit->second.second;
                            const bool canon_here =
                                !canon.empty() && obs.measurements.count(canon) != 0;
                            if (canon_here && sig_type == ObsType::Code && companion_out)
                                companion_out->insert(sig);
                            if (canon_here && sig_type == ObsType::Phase && second_phase_out)
                                second_phase_out->insert(sig);
                        }
                        log_manager_.getLogger("ppp_model")->trace(
                            "Uncombined band {} for {} {}: extra channel {} added (channel_mode=All)",
                            band, obs.satellite, system_str, sig);
                        break;
                    }
                }
            }
        }

        // --- Second code channel ----------------------------------
        // One canonical code per station and band means a satellite's C1W code bias
        // is supported only by the stations that latched C1W, so the C1C and C1W
        // satellite families compete for the same roster instead of sharing it.
        // Add, as code-only rows, every allow-listed band-1 code this station
        // reports for this satellite besides the one the band map already selected.
        // See docs/record/refound/SCC_second_code_channel_2026-09-21.md (R1).
        //
        // Why not the channel_mode=All widening above: it also adds the phase
        // channels (each with its own ambiguity and phase-bias column) and every
        // admitted tracking attribute, not only the allow-listed ones, while the second code channel
        // adds one extra code row and nothing else.  With channel_mode all the
        // loader keeps this knob armed and the widening subsumes it (last paragraph).
        //
        // Why band 1 only: a band-2 companion would make the network.sat_isc_state
        // bridging roster non-empty for the first time; the loader refuses a band-2
        // allow-list entry and the spec defers it (§4).  The allow-list is validated
        // at load, so membership here already implies a 3-character code type on
        // band 1.
        //
        // The added key goes into selected_signals because the measurement model
        // needs all three of observed / modeled / variances to accept a row, and it
        // is also reported through @p companion_out: that set is what makes a
        // companion row distinguishable downstream, and R4's Melbourne-Wubbena
        // guard and R7's cell telemetry both read it.  raw_observed is filled in
        // computeModels from every raw key and is untouched by this block.
        //
        // Runs only on the network path with network.second_code_channel armed;
        // otherwise the block is skipped whole and the selection is byte-identical.
        //
        // Subsumed under `channel_mode: all`: the widening
        // above has already added every admitted code of every selected band and
        // reported it through @p companion_out, so running this block as well would
        // append a duplicate row for each allow-listed code.  There the allow-list
        // (network.second_code_signals) is ignored by design, and only the sigma
        // scale (network.second_code_sigma_scale) still applies.
        if (config_.networkSecondCodeChannel() && !subsume
            && config_.getProcessingMode() == ProcessingMode::PPP_RTK_Network) {
            for (const auto& band : freq_bands) {
                const auto band_it = freq_band_to_signal.find(band);
                if (band_it == freq_band_to_signal.end()) continue;
                const std::string& best_code = band_it->second.first;
                // Band 1 is the supported scope, tested on the signal's own RINEX band
                // digit: the band name is constellation-specific ("L1" on GPS, "E1" on
                // Galileo, "B1C" on BeiDou), while the allow-list and the receiver-side
                // latch test both use the digit.
                if (best_code.size() < 2 || best_code[1] != '1') continue;
                // The band's selected code must be present this epoch, not only
                // named: without it there is no canonical row for the companion to
                // accompany, and a lone second code is the fallback case, which the
                // receiver side handles and counts separately.
                if (!obs.measurements.count(best_code)) continue;
                // What this station reports for this satellite, filtered by the
                // network coverage gate (the same gate the band map and the
                // channel_mode widening apply), so a non-admitted channel cannot
                // enter through this path either.
                std::set<std::string> reported;
                for (const auto& [sig, val] : obs.measurements) {
                    (void)val;
                    if (sig.size() != 3 || obsTypeOf(sig) != ObsType::Code || sig[1] != '1') continue;
                    if (!signalAdmitted(system_str, sig)) continue;
                    reported.insert(sig);
                }
                for (const auto& sig : secondCodeCompanions(
                         reported, best_code, config_.networkSecondCodeSignals())) {
                    selected_signals.emplace_back(sig, "");
                    if (companion_out) companion_out->insert(sig);
                    log_manager_.getLogger("ppp_model")->trace(
                        "Uncombined band {} for {} {}: companion code {} added beside "
                        "the latched {}",
                        band, obs.satellite, system_str, sig, best_code);
                }
            }
        }

        // --- Second phase channel --------------------------
        // The phase counterpart of the block above.  One carrier phase per station
        // and band means a satellite's L1W phase bias rests only on the stations that
        // latched L1W, which leaves it thinly supported (the coverage figures,
        // including the coverage-gate drop edges, are in docs/record/refound/SID_signal_identity_2026-09-22.md).  Add, as
        // ordinary phase rows, every allow-listed band-1 phase this station reports
        // for this satellite besides the one the latch already selected.  See
        // docs/record/refound/SID_signal_identity_2026-09-22.md section 4 (R1).
        //
        // What the added key becomes: everything downstream of `selected_signals` is
        // per signal.  The measurement model allocates an ordinary float ambiguity
        // "<sat>_<signal>" and the shared per-(satellite, signal) phase-bias state of
        // that signal's existing family, so an L1W row at an L1C station joins the
        // L1W family instead of creating one.  Nothing here allocates a receiver
        // inter-signal phase state, and none may be added: a float ambiguity already
        // absorbs an arbitrary constant per arc, so such a state would sit in the
        // null space of the normal equations (the audit's risk 5).  This is the one
        // structural difference from the second code channel, whose code rows have no such absorber.
        //
        // Why not the channel_mode=All widening above: it widens every selected band
        // to every admitted tracking attribute, code side included, while phase 6a
        // adds a bounded, allow-listed band-1 phase set.  With channel_mode all the
        // loader keeps this knob armed and the widening subsumes it (last paragraph).
        //
        // Why band 1 only: band 2 is left to phase 6b, which lifts the channel_mode
        // interlock instead of working around it.  The allow-list is validated at
        // load, so membership here already implies a 3-character phase type on
        // band 1.
        //
        // The fallback case is not added.  An allow-listed phase with no latched
        // phase of that band beside it is not a second phase: the latch defines what
        // "second" means, and adding the row would silently make it the band's only
        // phase.  The serial PASS-A sweep counts those occurrences
        // (`spc_fallback_rows`) and does nothing else with them.
        //
        // Runs only on the network path with network.second_phase_channel armed;
        // otherwise the block is skipped whole and the selection is byte-identical.
        //
        // Subsumed under `channel_mode: all` for the same
        // reason as the block above: the widening has already added every admitted
        // phase of every selected band and reported it through @p second_phase_out.
        if (config_.networkSecondPhaseChannel() && !subsume
            && config_.getProcessingMode() == ProcessingMode::PPP_RTK_Network) {
            for (const auto& band : freq_bands) {
                const auto band_it = freq_band_to_signal.find(band);
                if (band_it == freq_band_to_signal.end()) continue;
                const std::string& best_phase = band_it->second.second;
                // Band 1 is this phase's scope, tested on the signal's own RINEX band
                // digit: the band name is constellation-specific ("L1" on GPS, "E1" on
                // Galileo), while the allow-list uses the digit.
                if (best_phase.size() < 2 || best_phase[1] != '1') continue;
                // The band's latched phase must be present this epoch, not only
                // named; without it this is the fallback case described above.
                if (!obs.measurements.count(best_phase)) continue;
                // What this station reports for this satellite, filtered by the network
                // coverage gate (the same gate the band map and the channel_mode
                // widening apply), so a non-admitted channel cannot enter here either.
                std::set<std::string> reported;
                for (const auto& [sig, val] : obs.measurements) {
                    (void)val;
                    if (sig.size() != 3 || obsTypeOf(sig) != ObsType::Phase || sig[1] != '1') continue;
                    if (!signalAdmitted(system_str, sig)) continue;
                    reported.insert(sig);
                }
                for (const auto& sig : secondPhaseCompanions(
                         reported, best_phase, config_.networkSecondPhaseSignals())) {
                    selected_signals.emplace_back(sig, "");
                    if (second_phase_out) second_phase_out->insert(sig);
                    log_manager_.getLogger("ppp_model")->trace(
                        "Uncombined band {} for {} {}: second phase {} added beside the "
                        "latched {} (second phase channel)",
                        band, obs.satellite, system_str, sig, best_phase);
                }
            }
        }
        return !selected_signals.empty();
    }

    bool PppModel::selectIonoFreePairs(
        const RinexObservation& obs, const std::string& system_str,
        const std::vector<std::string>& signals,
        const std::map<std::string, std::pair<std::string, std::string>>& freq_band_to_signal,
        const std::vector<std::string>& freq_bands,
        std::vector<std::pair<std::string, std::string>>& selected_signals) const {

        selected_signals.clear();
        const auto& band_map = getBandMap();
        if (!band_map.count(system_str)) return false;

        auto target_bands = activeFrequencyBands(system_str, config_.getFrequencyMode(), obs.measurements);
        std::vector<std::pair<std::string, std::string>> candidate_pairs;

        // Reject IF pairs whose noise amplification factor exceeds this cap.
        // The IF combination noise is sqrt(α₁² + α₂²)·σ where α_i = f_i²/(f_i²−f_j²);
        // typical wide pairs (GPS L1/L2, BeiDou B1I/B3) sit at K ≈ 3, but pairs
        // separated by only ~15 MHz (BeiDou B1C/B1I, B2I/B2b/B2ab variants) yield
        // K ≈ 50–80, which turns ~0.3 m code noise into ~15–25 m IF noise.  The
        // cap is checked once per band pair below; code and phase share the same
        // K because the band frequency does not depend on the tracking attribute.
        constexpr double kMaxIfNoiseFactor = 10.0;
        auto if_noise_factor = [&](const std::string& sig) -> double {
            if (sig.empty()) return std::numeric_limits<double>::quiet_NaN();
            return ppp_utils_.getFrequency(sig, obs.system, obs.satellite);
        };

        for (size_t i = 0; i < target_bands.size(); ++i) {
            for (size_t j = i + 1; j < target_bands.size(); ++j) {
                const auto& b1 = target_bands[i];
                const auto& b2 = target_bands[j];

                // Anchor policy: in triple, all and independent modes, at least one
                // band must be the anchor (the first band).
                const auto sm = config_.getFrequencyMode();
                const bool use_anchor = (sm == FrequencyMode::Triple || sm == FrequencyMode::All || sm == FrequencyMode::Independent) && target_bands.size() >= 2;
                if (use_anchor && b1 != target_bands.front() && b2 != target_bands.front()) {
                    log_manager_.getLogger("ppp_model")->trace(
                        "Skipping non-anchor band pair for {} {}: {} / {} (anchor={})",
                        obs.satellite, system_str, b1, b2, target_bands.front());
                    continue;
                }

                if (!freq_band_to_signal.count(b1) || !freq_band_to_signal.count(b2)) {
                    log_manager_.getLogger("ppp_model")->debug(
                        "Missing band signals for {} {}: band {} present={}, band {} present={}, signal_mode={}",
                        obs.satellite, system_str, b1, freq_band_to_signal.count(b1),
                        b2, freq_band_to_signal.count(b2), frequencyModeLabel(sm));
                    continue;
                }

                const auto& s1 = freq_band_to_signal.at(b1);
                const auto& s2 = freq_band_to_signal.at(b2);

                // Frequency-separation check.  Use the code signal if available,
                // else the phase signal; frequency is band-level, so K is
                // identical for both.
                const std::string check_sig1 = !s1.first.empty() ? s1.first : s1.second;
                const std::string check_sig2 = !s2.first.empty() ? s2.first : s2.second;
                if (!check_sig1.empty() && !check_sig2.empty()) {
                    const double f1 = if_noise_factor(check_sig1);
                    const double f2 = if_noise_factor(check_sig2);
                    if (std::isfinite(f1) && std::isfinite(f2) && f1 > 0 && f2 > 0) {
                        const double f1_sq = f1 * f1;
                        const double f2_sq = f2 * f2;
                        const double denom = f1_sq - f2_sq;
                        const double K = (std::abs(denom) > 1e-3 * f1_sq)
                            ? std::sqrt(f1_sq * f1_sq + f2_sq * f2_sq) / std::abs(denom)
                            : std::numeric_limits<double>::infinity();
                        if (K > kMaxIfNoiseFactor) {
                            log_manager_.getLogger("ppp_model")->debug(
                                "Skipping IF pair for {} {}: bands {}/{} too close — "
                                "noise amplification K={:.1f} exceeds cap {:.1f} "
                                "(f1={:.3f} MHz, f2={:.3f} MHz)",
                                obs.satellite, system_str, b1, b2, K, kMaxIfNoiseFactor,
                                f1 * 1e-6, f2 * 1e-6);
                            continue;
                        }
                    }
                }

                // Per-satellite availability check.  freq_band_to_signal is
                // constellation-wide, so under mixed L5 capability (say 4 of 11
                // GPS sats tracking L5Q) the canonical locks in L5Q and every
                // (L1, L5) candidate names a signal the other sats never measure.
                // Guarding pair construction against the per-sat measurement set
                // gives non-L5 sats only (L1, L2) and L5-capable sats both.
                // processIonoFreeObservation also skips a pair whose measurements
                // are missing, as a second guard.
                const bool code_ok  = !s1.first.empty()  && !s2.first.empty()
                                   && obs.measurements.count(s1.first)
                                   && obs.measurements.count(s2.first);
                const bool phase_ok = !s1.second.empty() && !s2.second.empty()
                                   && obs.measurements.count(s1.second)
                                   && obs.measurements.count(s2.second);
                if (code_ok) {
                    candidate_pairs.emplace_back(s1.first, s2.first);
                    log_manager_.getLogger("ppp_model")->trace(
                        "Selected iono-free code pair for {} {}: {} / {}, bands: {} / {}, signal_mode={}",
                        obs.satellite, system_str, s1.first, s2.first, b1, b2, frequencyModeLabel(sm));
                } else if (!s1.first.empty() && !s2.first.empty()) {
                    log_manager_.getLogger("ppp_model")->debug(
                        "Skipping iono-free code pair for {} {}: bands {}/{} "
                        "canonical {}/{} not all measured this epoch "
                        "(present={}/{}), signal_mode={}",
                        obs.satellite, system_str, b1, b2, s1.first, s2.first,
                        obs.measurements.count(s1.first),
                        obs.measurements.count(s2.first),
                        frequencyModeLabel(sm));
                }
                if (phase_ok) {
                    candidate_pairs.emplace_back(s1.second, s2.second);
                    log_manager_.getLogger("ppp_model")->trace(
                        "Selected iono-free phase pair for {} {}: {} / {}, bands: {} / {}, signal_mode={}",
                        obs.satellite, system_str, s1.second, s2.second, b1, b2, frequencyModeLabel(sm));
                } else if (!s1.second.empty() && !s2.second.empty()) {
                    log_manager_.getLogger("ppp_model")->debug(
                        "Skipping iono-free phase pair for {} {}: bands {}/{} "
                        "canonical {}/{} not all measured this epoch "
                        "(present={}/{}), signal_mode={}",
                        obs.satellite, system_str, b1, b2, s1.second, s2.second,
                        obs.measurements.count(s1.second),
                        obs.measurements.count(s2.second),
                        frequencyModeLabel(sm));
                } else if (s1.second.empty() || s2.second.empty()) {
                    log_manager_.getLogger("ppp_model")->debug(
                        "Missing phase signal canonical for {} {}: band {} phase={}, band {} phase={}, signal_mode={}",
                        obs.satellite, system_str, b1, s1.second, b2, s2.second, frequencyModeLabel(sm));
                }
            }
        }

        if (candidate_pairs.empty()) return false;

        // Score each pair by signal priority (lower is better).
        auto pair_score = [&](const std::pair<std::string, std::string>& p) -> int {
            auto it1 = std::find(signals.begin(), signals.end(), p.first);
            auto it2 = std::find(signals.begin(), signals.end(), p.second);
            int idx1 = (it1 == signals.end()) ? std::numeric_limits<int>::max() / 2 : static_cast<int>(std::distance(signals.begin(), it1));
            int idx2 = (it2 == signals.end()) ? std::numeric_limits<int>::max() / 2 : static_cast<int>(std::distance(signals.begin(), it2));
            return idx1 + idx2;
        };

        std::vector<std::pair<std::string, std::string>> code_cands, phase_cands;
        for (const auto& p : candidate_pairs) {
            if (obsTypeOf(p.first) == ObsType::Code) code_cands.push_back(p);
            else if (obsTypeOf(p.first) == ObsType::Phase) phase_cands.push_back(p);
        }

        // Sort by priority (best first) for deterministic ordering.
        // The first pair is the primary combination used by the MW slip
        // detector; additional pairs provide independent geometry.
        std::sort(code_cands.begin(), code_cands.end(),
            [&](const auto& a, const auto& b) { return pair_score(a) < pair_score(b); });
        std::sort(phase_cands.begin(), phase_cands.end(),
            [&](const auto& a, const auto& b) { return pair_score(a) < pair_score(b); });

        for (const auto& p : code_cands)  selected_signals.push_back(p);
        for (const auto& p : phase_cands) selected_signals.push_back(p);

        return !selected_signals.empty();
    }

    void PppModel::selectSingleSignalFallback(
        const RinexObservation& obs,
        const std::vector<std::string>& signals,
        std::vector<std::pair<std::string, std::string>>& selected_signals) const {

        selected_signals.clear();
        for (const auto& sig : signals) {
            if (obs.measurements.count(sig) && obsTypeOf(sig) == ObsType::Code) {
                selected_signals.emplace_back(sig, "");
                break;
            }
        }
        for (const auto& sig : signals) {
            if (obs.measurements.count(sig) && obsTypeOf(sig) == ObsType::Phase) {
                selected_signals.emplace_back("", sig);
                break;
            }
        }
    }

    // ===================================================================
    // selectSignals: top-level orchestrator
    // ===================================================================

    /**
     * @brief Select candidate signal pairs for one observation.
     *
     * Uses the configured priority lists and band mappings to choose code/phase
     * pairs for iono-free combination or single/uncombined processing.
     *
     * @param obs Input observation record.
     * @param system_str GNSS system string (e.g. "GPS").
     * @param selected_signals Output (signal1, signal2) pairs; one member may be
     *        empty for single/uncombined selections.
     * @param is_iono_free Output; true when a dual or triple IF combination exists.
     * @param comb_type Output: "single", "dual", "triple" or "uncombined".
     * @param companion_out Optional; receives the companion codes the uncombined
     *        selection adds.  See selectUncombinedSignals.
     * @param second_phase_out Optional; receives the second phases the uncombined
     *        selection adds.  See selectUncombinedSignals.
     * @return true if useful signals were selected.
     */
    bool PppModel::selectSignals(const RinexObservation& obs, const std::string& system_str,
        std::vector<std::pair<std::string, std::string>>& selected_signals,
        bool& is_iono_free, std::string& comb_type,
        std::set<std::string>* companion_out,
        std::set<std::string>* second_phase_out) {

        auto it = signal_priorities_.find(system_str);
        const auto& signals = it != signal_priorities_.end() ? it->second : std::vector<std::string>{};
        if (signals.empty()) {
            log_manager_.getLogger("ppp_model")->warn("No signal priorities for system {}, skipping satellite {}", system_str, obs.satellite);
            return false;
        }

        // Build frequency band map from available measurements.
        std::map<std::string, std::pair<std::string, std::string>> freq_band_to_signal;
        std::vector<std::string> freq_bands;
        if (!buildFrequencyBandMap(obs.measurements, system_str, signals, freq_band_to_signal, freq_bands)) {
            log_manager_.getLogger("ppp_model")->warn("No frequency band mappings for system {}, skipping satellite {}", system_str, obs.satellite);
            return false;
        }

        // Log available signals.
        {
            std::string available_signals;
            for (const auto& [band, sig_pair] : freq_band_to_signal) {
                available_signals += band + ":(" + (sig_pair.first.empty() ? "none" : sig_pair.first) + "," +
                    (sig_pair.second.empty() ? "none" : sig_pair.second) + ")";
                if (band != freq_bands.back()) available_signals += ", ";
            }
            // The bracketed list is the per-band code/phase map this
            // satellite's selection starts from.  The mode printed is the
            // configured frequency_mode (legacy signal_mode): band selection
            // follows it (or the clock-ref bands) directly, with no
            // promotion to All on the uncombined path.
            const char* clock_ref_note =
                (config_.isUncombinedEnabled() && config_.lockSignalsToClockRef())
                    ? " (clock-ref-locked)" : "";
            log_manager_.getLogger("ppp_model")->debug("Available signals for {} {}: [{}], signal_mode={}{}",
                obs.satellite, system_str,
                available_signals.empty() ? "none" : available_signals,
                frequencyModeLabel(config_.getFrequencyMode()), clock_ref_note);
        }

        selected_signals.clear();
        is_iono_free = freq_bands.size() >= 2 && !config_.isUncombinedEnabled();
        comb_type = freq_bands.size() >= 3 ? "triple" : freq_bands.size() == 2 ? "dual" : "single";

        if (config_.isUncombinedEnabled()) {
            if (!selectUncombinedSignals(obs, system_str, freq_band_to_signal, freq_bands,
                                         selected_signals, companion_out,
                                         second_phase_out)) {
                log_manager_.getLogger("ppp_model")->warn("No valid signals for {} {} at TOW {:.3f}",
                    obs.satellite, system_str, obs.time.tow);
                return false;
            }
            comb_type = "uncombined";
        } else if (is_iono_free) {
            if (!selectIonoFreePairs(obs, system_str, signals, freq_band_to_signal, freq_bands, selected_signals)) {
                // Silent-fallback gate.  No candidate (band1, band2) pair survived
                // the freq_band_to_signal, noise-factor and code/phase
                // availability checks, so this falls through to the single-signal
                // path.  PPP mode has no processSingleSignalObservation, so the
                // sat drops with an empty modeled set and shows as "NoModel".
                // Logged at info so the fallback is visible without ppp_model
                // debug logging; the per-pair rejection reasons (missing band,
                // noise-K cap, etc.) are logged at debug inside
                // selectIonoFreePairs.
                log_manager_.getLogger("ppp_model")->info(
                    "selectIonoFreePairs failed for {} {} -- falling back to "
                    "single-signal mode (freq_bands=[{}], mode={}).  This "
                    "sat will land in NoModel in the satellite-status trace; "
                    "set ppp_model log level to debug for per-pair rejection "
                    "reasons.",
                    obs.satellite, system_str,
                    [&]{
                        std::string s;
                        for (size_t i = 0; i < freq_bands.size(); ++i) {
                            if (i) s += ",";
                            s += freq_bands[i];
                        }
                        return s;
                    }(),
                    frequencyModeLabel(config_.getFrequencyMode()));
                comb_type = "single";
                is_iono_free = false;
            }
        }

        if (!is_iono_free && selected_signals.empty()) {
            selectSingleSignalFallback(obs, signals, selected_signals);
            comb_type = "single";
        }

        if (selected_signals.empty()) {
            log_manager_.getLogger("ppp_model")->warn("No valid signals for {} {} at TOW {:.3f}", obs.satellite, system_str, obs.time.tow);
            return false;
        }

        // Log final selection.
        std::string signal_list;
        for (size_t i = 0; i < selected_signals.size(); ++i) {
            signal_list += (selected_signals[i].first.empty() ? "" : selected_signals[i].first) +
                (selected_signals[i].second.empty() ? "" : (selected_signals[i].first.empty() ? "" : "/") + selected_signals[i].second);
            if (i < selected_signals.size() - 1) signal_list += ",";
        }
        log_manager_.getLogger("ppp_model")->trace("Selected signals for {} {}: [{}], comb_type={}, is_iono_free={}, mode={}",
            obs.satellite, system_str, signal_list.empty() ? "none" : signal_list, comb_type, is_iono_free,
            config_.getProcessingMode() == ProcessingMode::PPP ? "PPP" : "PPP-RTK");

        return true;
    }

    // Returns the available measurement keys in configured-priority order,
    // including GLONASS channel-specific keys where applicable.  May be empty.
    std::vector<std::string> PppModel::selectObservationTypes(const ObsValueMap<double>& measurements,
        System system,
        const std::string& system_str) const {
        std::vector<std::string> selected_types;
        auto it = signal_priorities_.find(system_str);
        if (it == signal_priorities_.end()) {
            return selected_types;
        }

        if (system == System::GLONASS) {
            for (const auto& signal : it->second) {
                if (measurements.count(signal)) {
                    selected_types.push_back(signal);
                }
                for (int channel = -7; channel <= 7; ++channel) {
                    std::string type = signal + "_k" + (channel >= 0 ? std::to_string(channel) : "m" + std::to_string(-channel));
                    if (measurements.count(type)) {
                        selected_types.push_back(type);
                    }
                }
            }
        }
        else {
            for (const auto& type : it->second) {
                if (measurements.count(type)) {
                    selected_types.push_back(type);
                }
            }
        }
        return selected_types;
    }

} // namespace GnssProcessor
