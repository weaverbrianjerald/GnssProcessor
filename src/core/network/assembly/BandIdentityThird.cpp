/**
 * @file BandIdentityThird.cpp
 * @brief The third-band trigger of the band identity check (see the header for the figure).
 */
#include "network/assembly/BandIdentityThird.hpp"

#include "config/BandIdentityConfig.hpp"
#include "network/assembly/BandIdentity.hpp"   // kBandIdentityCleanSats
#include "network/solve/ChainChordTable.hpp"   // chainWavelengthM
#include "rinex/RinexParser.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace GnssProcessor {

namespace {

using Cfg = NetworkBandIdentityConfig;

/// Two epoch times closer than this (s) are one.
constexpr double kTimeTolS = 1e-3;

/// A phase of a record in metres; none when it is missing, zero or not finite.
std::optional<double> phaseM(const RinexObservation& obs, const std::string& signal, double lambda) {
    const auto it = obs.measurements.find(signal);
    if (it == obs.measurements.end() || it->second == 0.0 || !std::isfinite(it->second)) return std::nullopt;
    return it->second * lambda;
}

/// The phase signal of a record on a band: the one with the tracking attribute of @p like ("L5Q": Q), else the first by
/// name.  Empty when the record has none.
std::string phaseOnBand(const RinexObservation& obs, char digit, const std::string& like) {
    const std::string prefix = std::string("L") + digit;
    if (like.size() > 2 && obs.measurements.count(prefix + like.substr(2)) != 0) return prefix + like.substr(2);
    for (const auto& kv : obs.measurements)   // by name
        if (kv.first.compare(0, prefix.size(), prefix) == 0) return kv.first;
    return std::string();
}

/// Reads one third band of a station at one epoch, and adds the epoch to its stretches.
ThirdBandReading readThirdBand(ThirdBandStore& store, char digit, const std::vector<const RinexObservation*>& recs,
                               const std::vector<std::string>& phases, double t_s, double bound) {
    ThirdBandReading r;
    std::vector<double> sizes;   // |d| of the judged satellites
    for (const RinexObservation* obs : recs) {
        const std::string phase3 = phaseOnBand(*obs, digit, phases[1]);
        if (phase3.empty()) continue;
        const std::optional<ThirdBandPair> pair = thirdBandPair(*obs, phases[0], phases[1], phase3);
        if (!pair) continue;
        r.digit = digit;
        ++r.up;
        ThirdBandStretch& stretch = store[{ digit, obs->satellite }];
        thirdBandAdd(stretch, phases[0] + phases[1] + phase3, t_s, *pair);
        const std::optional<ThirdBandSlope> s = thirdBandSlope(stretch);
        if (!s || !s->judged()) continue;
        ++r.judged;
        if (std::abs(s->d) > bound) ++r.over;
        sizes.push_back(std::abs(s->d));
    }
    if (sizes.size() >= static_cast<std::size_t>(Cfg::kThirdSats)) {
        std::nth_element(sizes.begin(), sizes.begin() + (Cfg::kThirdSats - 1), sizes.end(), std::greater<double>());
        r.d3 = sizes[Cfg::kThirdSats - 1];
    }
    return r;
}

}  // namespace

std::optional<ThirdBandPair> thirdBandPair(const RinexObservation& obs, const std::string& phase1,
                                           const std::string& phase2, const std::string& phase3) {
    const double w1 = chainWavelengthM(obs.satellite, phase1);
    const double w2 = chainWavelengthM(obs.satellite, phase2);
    const double w3 = chainWavelengthM(obs.satellite, phase3);
    if (!(w1 > 0.0 && w2 > 0.0 && w3 > 0.0) || w3 == w1 || w3 == w2) return std::nullopt;
    const std::optional<double> l1 = phaseM(obs, phase1, w1);
    const std::optional<double> l2 = phaseM(obs, phase2, w2);
    const std::optional<double> l3 = phaseM(obs, phase3, w3);
    if (!l1 || !l2 || !l3) return std::nullopt;
    const double g2 = (w2 / w1) * (w2 / w1);
    const double g3 = (w3 / w1) * (w3 / w1);
    ThirdBandPair p;
    p.iono_m = (*l1 - *l3) / (g3 - 1.0);
    p.excess_m = (*l2 - *l1) + (g2 - 1.0) * p.iono_m;
    return p;
}

void thirdBandAdd(ThirdBandStretch& stretch, const std::string& signals, double t_s, const ThirdBandPair& pair) {
    if (!stretch.samples.empty()) {
        const ThirdBandSample& last = stretch.samples.back();
        if (stretch.signals != signals || t_s - last.t_s > Cfg::kThirdGapS
            || std::abs(pair.excess_m - last.pair.excess_m) > Cfg::kThirdStepExcessM
            || std::abs(pair.iono_m - last.pair.iono_m) > Cfg::kThirdStepIonoM)
            stretch.samples.clear();
    }
    stretch.signals = signals;
    if (!stretch.samples.empty() && t_s - stretch.samples.back().t_s < Cfg::kThirdSampleS - kTimeTolS) return;
    stretch.samples.push_back({ t_s, pair });
    while (t_s - stretch.samples.front().t_s > Cfg::kThirdWindowS - kTimeTolS) stretch.samples.pop_front();
}

bool ThirdBandSlope::judged() const { return sigma <= Cfg::kThirdSigmaMax; }

std::optional<ThirdBandSlope> thirdBandSlope(const ThirdBandStretch& stretch) {
    const std::deque<ThirdBandSample>& v = stretch.samples;
    if (v.size() < 3) return std::nullopt;
    // Each pair stands for the interval to the next, so twenty at 30 s are the ten minutes.
    if (v.back().t_s - v.front().t_s + Cfg::kThirdSampleS < Cfg::kThirdMinS - kTimeTolS) return std::nullopt;
    const double n = static_cast<double>(v.size());
    double im = 0.0, em = 0.0;
    for (const ThirdBandSample& s : v) {
        im += s.pair.iono_m - v.front().pair.iono_m;   // from the first pair, for the phases' constants are large
        em += s.pair.excess_m - v.front().pair.excess_m;
    }
    im = v.front().pair.iono_m + im / n;
    em = v.front().pair.excess_m + em / n;
    double sxx = 0.0, sxy = 0.0;
    for (const ThirdBandSample& s : v) {
        sxx += (s.pair.iono_m - im) * (s.pair.iono_m - im);
        sxy += (s.pair.iono_m - im) * (s.pair.excess_m - em);
    }
    if (!(sxx > 0.0)) return std::nullopt;
    ThirdBandSlope out;
    out.d = -sxy / sxx;
    double ss = 0.0;
    for (const ThirdBandSample& s : v) {
        const double e = (s.pair.excess_m - em) + out.d * (s.pair.iono_m - im);
        ss += e * e;
    }
    out.sigma = std::max(std::sqrt(ss / (n - 2.0)), Cfg::kThirdSigmaFloorM) / std::sqrt(sxx);
    return out;
}

bool ThirdBandReading::fires() const { return over >= Cfg::kThirdSats; }

bool ThirdBandReading::passes() const { return judged >= Cfg::kThirdSats && over == 0; }

ThirdBandStation thirdBandStation(ThirdBandStore& store, const std::vector<const RinexObservation*>& recs,
                                  const std::vector<std::string>& phases, double t_s,
                                  const NetworkBandIdentityConfig& cfg) {
    ThirdBandStation out;
    if (phases.size() < 2) return out;
    const ThirdBandReading e5 = readThirdBand(store, '8', recs, phases, t_s, cfg.third_band_bound);
    const ThirdBandReading e5b = readThirdBand(store, '7', recs, phases, t_s, cfg.third_band_bound);
    if (e5.digit == 0) {
        out.main = e5b;
        return out;
    }
    out.main = e5;
    out.other = e5b;
    return out;
}

ThirdBandVerdict thirdBandVerdict(const ThirdBandStation& bands, int doppler_judged, int doppler_failed) {
    if (!bands.main.fires())
        return { bands.main.passes() ? BandIdentityThird::Pass : BandIdentityThird::Silent, "" };
    if (doppler_failed == 0 && doppler_judged >= kBandIdentityCleanSats) return { BandIdentityThird::Cleared, "doppler" };
    if (bands.other.passes()) return { BandIdentityThird::Cleared, "E5b" };
    if (doppler_failed > 0) return { BandIdentityThird::Fire, "doppler" };
    if (bands.other.fires()) return { BandIdentityThird::Fire, "E5b" };
    return { BandIdentityThird::Fire, "not_told" };
}

const char* thirdBandName(char digit) { return digit == '8' ? "E5" : digit == '7' ? "E5b" : "none"; }

}  // namespace GnssProcessor
