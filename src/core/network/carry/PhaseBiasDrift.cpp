/**
 * @file PhaseBiasDrift.cpp
 * @brief The in-run estimate of each GPS satellite's band-5 phase-bias drift (network/carry/PhaseBiasDrift.hpp).
 */

#include "network/carry/PhaseBiasDrift.hpp"

#include "common/Constants.hpp"
#include "common/GnssTypes.hpp"
#include "common/PppObservation.hpp"
#include "filter/FixingGateForms.hpp"   // normalUpperQuantile
#include "math/StudentT.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/slip/LossOfLock.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"       // SyncedEpoch (the epoch's time)

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace GnssProcessor {

namespace {

// The GPS frequencies and the combination's coefficients (file banner, "The statistic").
constexpr double kF1 = Constants::GPS_L1_FREQ;
constexpr double kF2 = Constants::GPS_L2_FREQ;
constexpr double kF5 = Constants::GPS_L5_FREQ;
constexpr double kG12 = kF1 * kF1 / (kF1 * kF1 - kF2 * kF2);
constexpr double kG15 = kF1 * kF1 / (kF1 * kF1 - kF5 * kF5);
constexpr double kA1 = kG12 - kG15;
constexpr double kA2 = -(kG12 - 1.0);
constexpr double kA5 = kG15 - 1.0;

/// The phase signal of a band in the preference order of card L5T (band 1: C; band 2: W, L, X, S; band 5: Q, X, I).
std::string pickPhase(const PppObservation& o, char band) {
    static const std::map<char, std::string> kPref = {{'1', "C"}, {'2', "WLXS"}, {'5', "QXI"}};
    const auto it = kPref.find(band);
    if (it == kPref.end()) return {};
    for (char a : it->second) {
        const std::string k{'L', band, a};
        const auto f = o.raw_observed.find(k);
        if (f != o.raw_observed.end() && std::isfinite(f->second) && f->second != 0.0) return k;
    }
    return {};
}

/// Whether signal @p k reports a loss of lock (@p bits: the bits of the digit that count).
bool lockLostOn(const PppObservation& o, const std::string& k, int bits) {
    const auto it = o.lli_flags.find(k);
    return it != o.lli_flags.end() && lossOfLock(it->second, bits);
}

double medianOf(std::vector<double> v) {
    if (v.empty()) return std::numeric_limits<double>::quiet_NaN();
    const std::size_t m = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(m), v.end());
    if (v.size() % 2 == 1) return v[m];
    const double hi = v[m];
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(m - 1), v.end());
    return 0.5 * (hi + v[m - 1]);
}

/// One arc's step this epoch, waiting for its satellite's screen.
struct PendingStep {
    int    station;
    double y_m;
};

}  // namespace

double pbDriftCombination(double p1_m, double p2_m, double p5_m) {
    return (kA1 * p1_m + kA2 * p2_m + kA5 * p5_m) / kA5;
}

double pbDriftNoiseFactor() { return std::sqrt(kA1 * kA1 + kA2 * kA2 + kA5 * kA5) / kA5; }

std::vector<bool> pbDriftScreen(const std::vector<double>& dev_m, double scale_m) {
    const double crit = normalUpperQuantile(0.5 * kPbDriftStepAlpha);
    std::vector<bool> ok(dev_m.size(), false);
    if (!(scale_m > 0.0)) return ok;
    for (std::size_t k = 0; k < dev_m.size(); ++k) ok[k] = std::abs(dev_m[k]) / scale_m <= crit;
    return ok;
}

PbDriftWindowStat pbDriftWindowStat(const std::vector<double>& changes_m, double sigma_null_m) {
    PbDriftWindowStat s;
    s.n = static_cast<int>(changes_m.size());
    if (changes_m.size() < kPbDriftMinLinks || !(sigma_null_m > 0.0)) return s;
    double sum = 0.0;
    for (double c : changes_m) sum += c;
    const double n = static_cast<double>(changes_m.size());
    s.change_m = sum / n;
    double ss = 0.0;
    for (double c : changes_m) ss += (c - s.change_m) * (c - s.change_m);
    s.scatter_m = std::sqrt(ss / (n - 1.0));
    const double se0 = sigma_null_m / std::sqrt(n);
    const double se_meas = s.scatter_m / std::sqrt(n);
    s.measured = se_meas > se0;
    s.se_m = s.measured ? se_meas : se0;
    const double nu = s.measured ? n - 1.0 : StudentT::kStudentTNormalNu;
    s.p = StudentT::twoSidedTail(std::abs(s.change_m) / s.se_m, nu);
    s.formed = true;
    return s;
}

double pbDriftRate(const PbDriftWindowStat& s, double window_s, double q_stiff) {
    if (!s.formed || !(window_s > 0.0)) return q_stiff;
    const double u = std::abs(s.change_m) + s.se_m;
    return std::max(q_stiff, u * u / window_s);
}

int pbDriftStep(PbDriftSat& st, const PbDriftWindowStat& s, const PbDriftParams& P, double now_s) {
    int edge = 0;
    const bool reject = s.formed && s.p < P.level;
    if (s.formed) {
        st.n = s.n;
        st.change_m = s.change_m;
        st.se_m = s.se_m;
        st.p = s.p;
    }
    if (reject) {
        st.last_reject_s = now_s;
        if (!st.drifting) {
            st.drifting = true;
            st.entered_s = now_s;
            ++st.entries;
            edge = 1;
        }
    }
    if (st.drifting) {
        if (s.formed) {
            st.q_m2ps = pbDriftRate(s, P.window_s, P.q_stiff);
            st.q_max_m2ps = std::max(st.q_max_m2ps, st.q_m2ps);
        }
        if (!reject && now_s - st.last_reject_s >= P.window_s) {
            st.drifting = false;
            st.q_m2ps = 0.0;
            edge = -1;
        }
    }
    if (st.drifting) ++st.epochs_drifting;
    return edge;
}

void networkPhaseBiasDriftEpoch(NetworkRun& run, const NetworkEpoch& ep) {
    if (!run.ctx.knobs.pb_drift.enable) return;   // the arming gate
    // ---- From the run and the epoch ----
    const NetworkKnobs& k = run.ctx.knobs;
    net::NetworkEntities& entities = run.ctx.entities;            // written: los sats (pb_drift_arc, pb_drift)
    PhaseBiasDriftCounters& cnt = run.ctx.counters;               // written: the run counters
    NetworkRunTraces& traces = run.traces;                        // written: the PBDRIFT event rows
    const std::vector<NetStation>& stations = run.setup.stations;
    const long long epoch_idx = run.engines.slip_qc.epoch_idx;
    const int lli_bits = run.engines.slip_qc.params.lli_bits;
    const std::vector<std::vector<PppObservation>>& modeled = ep.pass_a.modeled;
    const std::vector<bool>& present = ep.pass_a.present;
    const double now_s = ep.clock.pl_now_s;
    const GnssTime& t = ep.se.time;
    // ---- End of the bindings ----
    const PbDriftParams P{k.pb_drift.enable, k.pb_drift.window_s, k.pb_drift.level, k.pb_drift_phase_std_m, k.q_pb};
    const double sigma_step = std::sqrt(2.0) * P.phase_std_m * pbDriftNoiseFactor();   // one 30 s step under the null

    // 1. Each three-band GPS arc: its combination, its step against its last epoch, or a restart.
    std::map<std::string, std::vector<PendingStep>> pending;   // satellite -> this epoch's steps, in station order
    std::set<std::string> seen;
    for (std::size_t i = 0; i < stations.size() && i < modeled.size() && i < present.size(); ++i) {
        if (!present[i]) continue;
        const int ii = static_cast<int>(i);
        for (const PppObservation& o : modeled[i]) {
            if (o.system != System::GPS) continue;
            const std::string s1 = pickPhase(o, '1'), s2 = pickPhase(o, '2'), s5 = pickPhase(o, '5');
            if (s1.empty() || s2.empty() || s5.empty()) continue;
            seen.insert(o.satellite);
            const double d = pbDriftCombination(o.raw_observed.at(s1) * Constants::GPS_L1_WAVELENGTH,
                                                o.raw_observed.at(s2) * Constants::GPS_L2_WAVELENGTH,
                                                o.raw_observed.at(s5) * Constants::GPS_L5_WAVELENGTH);
            PbDriftArc& a = net::putLos(entities, ii, o.satellite, &net::LosState::pb_drift_arc);
            const bool lli = lockLostOn(o, s1, lli_bits) || lockLostOn(o, s2, lli_bits) || lockLostOn(o, s5, lli_bits);
            const bool continues = a.last_epoch == epoch_idx - 1 && a.sig1 == s1 && a.sig2 == s2 && a.sig5 == s5;
            if (continues && !lli) {
                pending[o.satellite].push_back({ii, d - a.d_m});
            } else {
                if (a.last_epoch >= 0) ++cnt.pbd_arcs_reset;
                a.steps.clear();
                a.start_s = now_s;
                a.sig1 = s1;
                a.sig2 = s2;
                a.sig5 = s5;
            }
            a.last_epoch = epoch_idx;
            a.d_m = d;
        }
    }

    // 2. The step screen, per satellite against its median step; the pooled scale over the epoch's deviations.
    std::vector<double> pool;
    std::map<std::string, double> med;
    for (const auto& [sat, v] : pending) {
        if (v.size() < kPbDriftMinLinks) continue;
        std::vector<double> y;
        for (const PendingStep& p : v) y.push_back(p.y_m);
        med[sat] = medianOf(y);
        for (double x : y) pool.push_back(std::abs(x - med[sat]));
    }
    const double pooled = pool.empty() ? 0.0 : 1.4826 * medianOf(pool);
    for (const auto& [sat, v] : pending) {
        const auto m = med.find(sat);
        std::vector<bool> ok(v.size(), false);
        if (m != med.end()) {
            const double n = static_cast<double>(v.size());
            const double scale = std::max(sigma_step, pooled) * std::sqrt(1.0 + std::acos(-1.0) / (2.0 * n));
            std::vector<double> dev;
            for (const PendingStep& p : v) dev.push_back(p.y_m - m->second);
            ok = pbDriftScreen(dev, scale);
        }
        for (std::size_t q = 0; q < v.size(); ++q) {
            PbDriftArc& a = net::putLos(entities, v[q].station, sat, &net::LosState::pb_drift_arc);
            ++cnt.pbd_steps;
            if (ok[q]) {
                a.steps.emplace_back(now_s, v[q].y_m);
            } else {
                ++cnt.pbd_steps_cut;
                a.steps.clear();
                a.start_s = now_s;
            }
            while (!a.steps.empty() && a.steps.front().first <= now_s - P.window_s) a.steps.pop_front();
        }
    }

    // 3. Each GPS satellite's window statistic and state step (the satellites seen this epoch and the drifting ones).
    for (int prn = 1; prn <= 63; ++prn) {
        const std::string sat = fmt::format("G{:02d}", prn);
        const PbDriftSat* prev = net::getSat(entities.sats, sat, &net::SatelliteState::pb_drift);
        if (seen.count(sat) == 0 && (prev == nullptr || !prev->drifting)) continue;
        std::vector<double> changes;
        for (std::size_t i = 0; i < stations.size(); ++i) {
            const PbDriftArc* a = net::getLos(entities.los, static_cast<int>(i), sat, &net::LosState::pb_drift_arc);
            if (a == nullptr || a->last_epoch != epoch_idx || a->start_s > now_s - P.window_s + 1e-6) continue;
            double c = 0.0;
            for (const auto& [ts, y] : a->steps) c += y;
            changes.push_back(c);
        }
        const PbDriftWindowStat s = pbDriftWindowStat(changes, sigma_step);
        PbDriftSat& st = net::putSat(entities, sat, &net::SatelliteState::pb_drift);
        if (s.formed) {
            ++cnt.pbd_sat_epochs_tested;
            if (s.p < P.level) ++cnt.pbd_rejects;
        }
        const int edge = pbDriftStep(st, s, P, now_s);
        if (st.drifting) ++cnt.pbd_sat_epochs_drift;
        if (edge == 0) continue;
        (edge > 0 ? cnt.pbd_entries : cnt.pbd_leaves) += 1;
        traces.emitEvent(t, "PBDRIFT", edge > 0 ? "enter" : "leave", sat, "",
                         s.formed ? std::optional<double>(s.change_m / s.se_m) : std::nullopt, P.level,
                         edge > 0 ? "free_band5" : "stiff",
                         fmt::format("n={} change_mm={:.2f} se_mm={:.2f} p={:.3g} measured={} q_m2ps={:.3g}", s.n,
                                     1e3 * s.change_m, 1e3 * s.se_m, s.p, s.measured ? 1 : 0, st.q_m2ps));
    }
}

bool networkPhaseBiasDriftEnteredNow(const NetworkRun& run, const std::string& sat, double now_s) {
    if (!run.ctx.knobs.pb_drift.enable) return false;
    const PbDriftSat* d = net::getSat(run.ctx.entities.sats, sat, &net::SatelliteState::pb_drift);
    return d != nullptr && d->drifting && d->entered_s == now_s;
}

int networkPhaseBiasDriftRunEnd(const NetworkRunEndView& v) {
    const NetworkKnobs& k = v.ctx.knobs;
    const PhaseBiasDriftCounters& c = v.ctx.counters;
    const net::NetworkEntities& e = v.ctx.entities;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    if (!k.pb_drift.enable) return 0;
    log->info("Network (band-5 phase-bias drift, network.sat_phase_bias_drift): window {:.0f} s, level {:.3g}, "
              "stated phase sigma {:.4f} m; satellite-epochs tested {}, rejected {}, in the drifting state {}; "
              "entries {}, leaves {}; arc steps screened {}, cut {}; arcs restarted {}; held band-5 cascade links "
              "released at an entry {}",
              k.pb_drift.window_s, k.pb_drift.level, k.pb_drift_phase_std_m, c.pbd_sat_epochs_tested, c.pbd_rejects,
              c.pbd_sat_epochs_drift, c.pbd_entries, c.pbd_leaves, c.pbd_steps, c.pbd_steps_cut, c.pbd_arcs_reset,
              c.pbd_revalidated);
    std::string line;
    for (int prn = 1; prn <= 63; ++prn) {
        const std::string sat = fmt::format("G{:02d}", prn);
        const PbDriftSat* d = net::getSat(e.sats, sat, &net::SatelliteState::pb_drift);
        if (d == nullptr || d->entries == 0) continue;
        line += fmt::format(" {} (entries {}, epochs {}, q max {:.3g})", sat, d->entries, d->epochs_drifting,
                            d->q_max_m2ps);
    }
    log->info("Network (band-5 phase-bias drift): satellites that entered the state:{}", line.empty() ? " none" : line);
    return 0;
}

}  // namespace GnssProcessor
