/**
 * @file SatClockError.cpp
 * @brief Implementation of the synthetic satellite-clock error channel.
 *
 * See SatClockError.hpp for the determinism contract and the injection-site
 * hazards; this file only realizes it.
 */

#include "sim/SatClockError.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <random>
#include <set>

#include "common/Constants.hpp"

namespace GnssProcessor {
namespace sim {

namespace {

/// splitmix64, the same mixer the simulator's other self-contained hashes use.
std::uint64_t mix(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

/// Per-satellite stream seed, derived from (base seed, satellite id) alone.  A
/// satellite's realization is therefore independent of which other satellites are
/// present and of their iteration order, which lets N station processes agree
/// bit-for-bit on the satellite side.
std::uint64_t satSeed(std::uint64_t base, const std::string& sat) {
    std::uint64_t h = mix(base ^ 0x5A7C10CBull);
    for (unsigned char ch : sat) h = mix(h ^ static_cast<std::uint64_t>(ch));
    return h;
}

/// The added key of the bounded process's stream, so that a satellite's walk is the same with it and without.
constexpr std::uint64_t kBoundedStream = 0xB0D3DC10Cull;

/// The stationary second-order process of SimConfig::SatClock::SatelliteForm, unit sigma, on a grid of step
/// h = interval / tau.  The state is (value, rate times tau), its stationary covariance the identity, its
/// transition exp(-h) [1 + h, h; -h, 1 - h]; the noise of a step is what keeps that covariance, exactly, for any h.
class BoundedClock {
public:
    BoundedClock(double h, std::uint64_t seed) : h_(h), decay_(std::exp(-h)), rng_(seed) {
        const double e2 = decay_ * decay_;
        const double q11 = 1.0 - e2 * (1.0 + 2.0 * h + 2.0 * h * h);
        const double q12 = 2.0 * h * h * e2;
        const double q22 = 1.0 - e2 * (1.0 - 2.0 * h + 2.0 * h * h);
        l11_ = std::sqrt(std::max(q11, 0.0));
        l21_ = l11_ > 0.0 ? q12 / l11_ : 0.0;
        l22_ = std::sqrt(std::max(q22 - l21_ * l21_, 0.0));
        value_ = g_(rng_);
        rate_ = g_(rng_);
    }
    double value() const { return value_; }
    void step() {
        const double a = g_(rng_), b = g_(rng_);
        const double v = decay_ * ((1.0 + h_) * value_ + h_ * rate_) + l11_ * a;
        rate_ = decay_ * (-h_ * value_ + (1.0 - h_) * rate_) + l21_ * a + l22_ * b;
        value_ = v;
    }

private:
    double h_, decay_, l11_{ 0.0 }, l21_{ 0.0 }, l22_{ 0.0 }, value_{ 0.0 }, rate_{ 0.0 };
    std::mt19937_64 rng_;
    std::normal_distribution<double> g_{ 0.0, 1.0 };
};

/// Elapsed seconds from @p a to @p b across a possible week rollover.
double elapsed(const GnssTime& a, const GnssTime& b) {
    return (b.week - a.week) * 604800.0 + (b.tow - a.tow);
}

} // namespace

bool SatClockError::build(const SimConfig::SatClock& cfg,
                          const std::vector<std::string>& sats,
                          const GnssTime& t0, double interval_s, int n_epochs,
                          std::string* err) {
    auto fail = [&](const std::string& msg) {
        if (err) *err = msg;
        return false;
    };

    table_.clear();
    active_ = false;
    t0_ = t0;
    interval_s_ = interval_s;
    n_epochs_ = n_epochs;

    if (interval_s <= 0.0) return fail("SatClockError: interval_s must be > 0");
    if (n_epochs <= 0) return fail("SatClockError: n_epochs must be > 0");

    const bool stochastic = (cfg.bias0_sigma_m > 0.0) || (cfg.rate_sigma_mps > 0.0) ||
                            (cfg.rw_q_m2ps > 0.0) || !cfg.by_satellite.empty();
    if (!stochastic && cfg.steps.empty()) return true;   // inactive; metres() == 0.0

    // A scripted step naming a satellite that is not generated would inject nothing
    // while the event matrix still lists it, and an event that injects nothing is
    // graded as an undetected event, i.e. a false guard failure.  It is an error.
    const std::set<std::string> known(sats.begin(), sats.end());
    for (const auto& ev : cfg.steps)
        if (!known.count(ev.sat))
            return fail("SatClockError: sat_clock.steps names satellite '" + ev.sat +
                        "' which is not in this run's signal plan — the step would inject "
                        "nothing and grade as an undetected event");

    for (const auto& [sat, form] : cfg.by_satellite)
        if (!known.count(sat))
            return fail("SatClockError: sat_clock.by_satellite names satellite '" + sat +
                        "' which is not in this run's signal plan");

    for (const auto& sat : sats) {
        std::vector<double> series(static_cast<std::size_t>(n_epochs), 0.0);

        if (stochastic) {
            std::mt19937_64 rng(satSeed(cfg.seed, sat));
            std::normal_distribution<double> g(0.0, 1.0);

            // Drawn once per satellite, in a fixed order, from that satellite's own
            // stream, so adding a satellite to the plan does not change another
            // satellite's realization.
            const double bias0 = cfg.bias0_sigma_m > 0.0 ? cfg.bias0_sigma_m * g(rng) : 0.0;
            const double rate = cfg.rate_sigma_mps > 0.0 ? cfg.rate_sigma_mps * g(rng) : 0.0;
            // Random walk: sigma per step = sqrt(q * dt), the same convention the
            // producer's filter.process_noise.sat_clock_q uses, so the injected truth and
            // the estimator's stochastic model are directly comparable.  The first epoch
            // is undisturbed (w_0 = 0), matching the receiver-clock walk.
            const auto own = cfg.by_satellite.find(sat);
            const double rw_q = own != cfg.by_satellite.end() ? own->second.rw_q_m2ps : cfg.rw_q_m2ps;
            const double rw_step = rw_q > 0.0 ? std::sqrt(rw_q * interval_s) : 0.0;
            double walk = 0.0;
            for (int k = 0; k < n_epochs; ++k) {
                if (k > 0 && rw_step > 0.0) walk += rw_step * g(rng);
                series[static_cast<std::size_t>(k)] = bias0 + rate * (k * interval_s) + walk;
            }
            if (own != cfg.by_satellite.end() && own->second.bounded_sigma_m > 0.0) {
                BoundedClock b(interval_s / own->second.bounded_tau_s, satSeed(cfg.seed ^ kBoundedStream, sat));
                for (double& v : series) {
                    v += own->second.bounded_sigma_m * b.value();
                    b.step();
                }
            }
        }

        // Scripted steps, layered on top.  A step is held for the remainder of the arc
        // (a step, not an impulse); ramp_mps accumulates from the step epoch onward.
        for (const auto& ev : cfg.steps) {
            if (ev.sat != sat) continue;
            const int k0 = ev.epoch - 1;                       // config is 1-based
            for (int k = std::max(0, k0); k < n_epochs; ++k)
                series[static_cast<std::size_t>(k)] +=
                    ev.step_m + ev.ramp_mps * ((k - k0) * interval_s);
        }

        table_.emplace(sat, std::move(series));
    }

    active_ = true;
    return true;
}

double SatClockError::metres(const std::string& sat, const GnssTime& t) const {
    if (!active_) return 0.0;
    const auto it = table_.find(sat);
    if (it == table_.end()) return 0.0;
    const auto& s = it->second;
    if (s.empty()) return 0.0;

    const double x = elapsed(t0_, t) / interval_s_;
    if (x <= 0.0) return s.front();                              // emission time of epoch 1
    const double last = static_cast<double>(s.size() - 1);
    if (x >= last) return s.back();

    const std::size_t k = static_cast<std::size_t>(x);
    const double f = x - static_cast<double>(k);
    return s[k] * (1.0 - f) + s[k + 1] * f;
}

double SatClockError::peakAbsMetres() const {
    double peak = 0.0;
    for (const auto& [sat, s] : table_)
        for (double v : s) peak = std::max(peak, std::abs(v));
    return peak;
}

bool SatClockError::writeTruth(const std::filesystem::path& path) const {
    if (!active_) return true;   // absent file == "channel not simulated"
    std::ofstream out(path);
    if (!out) return false;
    out << "week,tow_s,satellite,clk_err_m,clk_err_s\n" << std::fixed;
    const double c = Constants::SPEED_OF_LIGHT;
    for (int k = 0; k < n_epochs_; ++k) {
        GnssTime t = t0_;
        t.tow += k * interval_s_;
        while (t.tow >= 604800.0) { t.tow -= 604800.0; ++t.week; }
        for (const auto& [sat, s] : table_) {
            if (static_cast<std::size_t>(k) >= s.size()) continue;
            out << t.week << "," << std::setprecision(3) << t.tow << "," << sat << ","
                << std::setprecision(9) << s[static_cast<std::size_t>(k)] << ","
                << std::setprecision(15) << (s[static_cast<std::size_t>(k)] / c) << "\n";
        }
    }
    return true;
}

} // namespace sim
} // namespace GnssProcessor
