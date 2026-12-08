/**
 * @file GfJumpWitness.cpp
 * @brief The user's geometry-free jump test asks the satellite's other phases (@ref GfJumpWitness.hpp).
 */

#include "slip/GfJumpWitness.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "network/slip/ThreeCarrier.hpp"   // the combination of three carriers

#include <cmath>
#include <fmt/format.h>
#include <utility>

namespace GnssProcessor {

namespace {

/// L2C and L5 as receivers give them: the first one observed is read.
constexpr std::array<const char*, 3> kL2cSignals{ "L2S", "L2L", "L2X" };
constexpr std::array<const char*, 3> kL5Signals{ "L5Q", "L5X", "L5I" };

/// A phase as observed (cycles); NaN when the satellite does not have it.
double observedPhase(const PppObservation& obs, const std::string& signal) {
    const auto it = obs.raw_observed.find(signal);
    return it != obs.raw_observed.end() ? it->second : std::numeric_limits<double>::quiet_NaN();
}

/// The first of the signals that the satellite has; empty when it has none.
std::string firstObserved(const PppObservation& obs, const std::array<const char*, 3>& signals) {
    for (const char* signal : signals)
        if (std::isfinite(observedPhase(obs, signal))) return signal;
    return {};
}

/// A GPS satellite whose L1C and L2W the user takes.
bool takesPhases(const PppObservation& obs) {
    if (systemOfSat(obs.satellite) != System::GPS) return false;
    for (const char* signal : kGfJumpWitnessTaken)
        if (!obs.observed.count(signal) || !std::isfinite(observedPhase(obs, signal))) return false;
    return true;
}

/// The sum of the counts, and their list as text: " (no L2C 3, no L5 1)"; empty when there are none.
std::pair<long long, std::string> totalAndList(const std::map<std::string, long long>& counts) {
    long long   total = 0;
    std::string list;
    for (const auto& [reason, n] : counts) {
        total += n;
        list += fmt::format("{}{} {}", list.empty() ? " (" : ", ", reason, n);
    }
    return { total, list.empty() ? list : list + ")" };
}

} // namespace

bool GfJumpReading::quiet() const {
    return read() && std::abs(l2_cyc) < kGfJumpWitnessPairCyc && std::abs(carriers_m) < kGfJumpWitnessCarriersM
        && !(std::abs(l1_cyc) >= kGfJumpWitnessPairCyc);   // NaN (no L1W) is quiet
}

std::string GfJumpReading::text() const {
    if (!read()) return unread;
    return fmt::format("L2W less L2C {:+.3f} cycle, three carriers {:+.1f} mm", l2_cyc, 1e3 * carriers_m)
         + (std::isfinite(l1_cyc) ? fmt::format(", L1C less L1W {:+.3f} cycle", l1_cyc) : std::string());
}

GfJumpWitness::Phases GfJumpWitness::phasesOf(const PppObservation& obs, int lli_mask) {
    Phases p;
    p.l2c_signal = firstObserved(obs, kL2cSignals);
    p.l5_signal  = firstObserved(obs, kL5Signals);
    p.l1c = observedPhase(obs, "L1C");
    p.l1w = observedPhase(obs, "L1W");
    p.l2w = observedPhase(obs, "L2W");
    p.l2c = observedPhase(obs, p.l2c_signal);
    p.l5  = observedPhase(obs, p.l5_signal);
    for (const std::string& signal : std::vector<std::string>{ "L1C", "L1W", "L2W", p.l2c_signal, p.l5_signal }) {
        const auto it = obs.lli_flags.find(signal);
        if (it != obs.lli_flags.end() && (it->second & lli_mask) != 0 && std::isfinite(observedPhase(obs, signal)))
            p.lock_lost = signal;
    }
    return p;
}

const GfJumpWitness::Phases* GfJumpWitness::find(const Epoch& epoch, const std::string& satellite) {
    const auto it = epoch.find(satellite);
    return it != epoch.end() ? &it->second : nullptr;
}

GfJumpReading GfJumpWitness::between(const Phases* from, const Phases* to) {
    GfJumpReading r;
    if (!to)                                                         r.unread = "no L1C or L2W";
    else if (!from)                                                  r.unread = "no epoch before";
    else if (to->l2c_signal.empty())                                 r.unread = "no L2C";
    else if (to->l5_signal.empty())                                  r.unread = "no L5";
    else if (to->l2c_signal != from->l2c_signal)                     r.unread = "L2C not at both epochs";
    else if (to->l5_signal != from->l5_signal)                       r.unread = "L5 not at both epochs";
    else if (std::isfinite(to->l1w) != std::isfinite(from->l1w))     r.unread = "L1W not at both epochs";
    else if (!to->lock_lost.empty())                                 r.unread = "loss-of-lock bit on " + to->lock_lost;
    if (!r.read()) return r;

    const double l1c = to->l1c - from->l1c, l1w = to->l1w - from->l1w;   // the steps (cycles)
    const double l2w = to->l2w - from->l2w, l2c = to->l2c - from->l2c;
    const double l5  = to->l5 - from->l5;
    r.l2_cyc     = l2w - l2c;
    r.carriers_m = threeCarrierCombination(l1c * Constants::GPS_L1_WAVELENGTH, l2c * Constants::GPS_L2_WAVELENGTH,
                                           l5 * Constants::GPS_L5_WAVELENGTH, Constants::GPS_L1_FREQ,
                                           Constants::GPS_L2_FREQ, Constants::GPS_L5_FREQ);
    r.l1_cyc     = l1c - l1w;
    return r;
}

GfJumpReading GfJumpWitness::stepBack(const std::string& satellite, int back) const {
    const std::size_t to = static_cast<std::size_t>(back);
    if (back < 0 || to + 1 >= epochs_.size()) return between(nullptr, nullptr);
    return between(find(epochs_[to + 1], satellite), find(epochs_[to], satellite));
}

void GfJumpWitness::advance(const std::vector<PppObservation>& observations, double t_s, double dt_s, bool gap,
                            int lli_mask) {
    const bool in_a_row = !gap && std::abs(t_s - t_s_ - dt_s) < 1e-3;   // false at the first epoch (NaN)
    t_s_ = t_s;
    for (std::size_t i = epochs_.size() - 1; i > 0; --i) epochs_[i] = in_a_row ? std::move(epochs_[i - 1]) : Epoch{};
    Epoch& now = epochs_[0];
    now.clear();
    for (const PppObservation& obs : observations)
        if (takesPhases(obs)) now[obs.satellite] = phasesOf(obs, lli_mask);

    second_looks_.clear();
    for (const auto& [satellite, before_flag] : due_) {
        GfJumpSecondLook look{ satellite, {} };
        if (in_a_row) look.reading = between(&before_flag, find(now, satellite));
        else          look.reading.unread = "a gap";
        if (!look.reading.read())     ++counters_.later_unread[look.reading.unread];
        else if (look.reading.quiet()) ++counters_.later_quiet;
        else                           ++counters_.later_stepped;
        second_looks_.push_back(std::move(look));
    }
    due_.clear();
}

GfJumpVerdict GfJumpWitness::judge(const std::string& satellite, const std::string& sig1, const std::string& sig2,
                                   int compared_back, const SlipReset& met) {
    const Phases* const now = find(epochs_[0], satellite);
    if (now && !now->l2c_signal.empty() && !now->l5_signal.empty()) ++counters_.readable;

    GfJumpVerdict v;
    v.reading = stepBack(satellite, 0);
    for (const GfJumpSecondLook& look : second_looks_)
        if (look.satellite == satellite && look.reading.stepped()) v.reading = look.reading;
    if (sig1 != kGfJumpWitnessTaken[0] || sig2 != kGfJumpWitnessTaken[1]) {
        v.reading        = GfJumpReading{};
        v.reading.unread = "the test is on " + sig1 + "/" + sig2;
    }

    if (v.reading.quiet()) v.compared = stepBack(satellite, compared_back);

    if (!v.reading.read()) {
        ++counters_.unread[v.reading.unread];
    } else if (v.reading.stepped()) {
        ++counters_.stepped;
    } else if (!v.compared->read()) {
        ++counters_.compared_unread[v.compared->unread];
    } else if (v.compared->stepped()) {
        ++counters_.compared_stepped;
    } else {
        v.withheld = true;
        ++counters_.withheld;
        counters_.withheld_held       += met.held;
        counters_.withheld_pivot      += met.pivot;
        counters_.withheld_with_other += met.with_other;
        due_[satellite] = *find(epochs_[1], satellite);   // it is there: the flagged step was read
    }
    return v;
}

std::string GfJumpWitness::summary() const {
    const GfJumpWitnessCounters& c = counters_;
    const auto [unread, unread_list]                   = totalAndList(c.unread);
    const auto [compared_unread, compared_unread_list] = totalAndList(c.compared_unread);
    const auto [later_unread, later_unread_list]       = totalAndList(c.later_unread);
    return fmt::format("{} flag(s): {} reset, another phase stepped; {} reset, nothing could tell{}; {} reset, the compared "
                       "step moved; {} reset, the compared step not read{}; {} reset(s) withheld (held {}, pivot {}, reset "
                       "by another test at the epoch {}); of these one epoch later {} quiet, {} reset late, {} not read{}, "
                       "{} not reached",
                       c.stepped + unread + c.compared_stepped + compared_unread + c.withheld, c.stepped, unread,
                       unread_list, c.compared_stepped, compared_unread, compared_unread_list, c.withheld,
                       c.withheld_held, c.withheld_pivot, c.withheld_with_other, c.later_quiet, c.later_stepped,
                       later_unread, later_unread_list, due_.size());
}

bool GfJumpWitness::neverRead() const {
    const GfJumpWitnessCounters& c = counters_;
    const long long read = c.stepped + c.compared_stepped + totalAndList(c.compared_unread).first + c.withheld;
    return c.readable > 0 && read == 0;
}

} // namespace GnssProcessor
