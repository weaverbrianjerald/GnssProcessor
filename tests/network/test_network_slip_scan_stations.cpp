/**
 * @file test_network_slip_scan_stations.cpp
 * @brief The raw observables, the stepping of the jump test and its terms, station by station in parallel: the same
 *        bytes as on one thread, and what the stations share put together once and in station order.
 *
 * A made-up network of fourteen stations, GPS and Galileo, runs through the stages as an epoch does: raw rows,
 * qualification, stepping, terms.  Its last epoch holds every kind of finding: a return after a gap with and without a
 * shift, a signal that returns while its satellite stayed, a step beside a pair that changed, a slip, loss-of-lock
 * digits, a signal that is not the latched one, an absent station, and GLONASS satellites without a frequency slot,
 * whose lookups write warnings.  The history is built on one thread; the last two epochs then run on a copy at each
 * thread count.  Doubles are compared as bytes.  A second reference runs each station alone: a network's lists are the
 * stations' own, one after the other.  The stage that binds the lookup of the tracker's signals (passARawObservables)
 * runs on the same network, with the lookup that reads the roster and with the one that reads the station's latch.
 */

#include <gtest/gtest.h>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "../support/NetworkTestRun.hpp"

#include "common/PppObservation.hpp"
#include "common/PppUtils.hpp"
#include "logging/LogManager.hpp"
#include "network/assembly/SignalRoster.hpp"
#include "config/GnssConfig.hpp"
#include "model/PppModel.hpp"
#include "network/slip/GfArcJumpStages.hpp"
#include "network/slip/PassASlipScan.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/StationTasks.hpp"
#include "network/state/Entities.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "../support/TestTempDir.hpp"

using namespace GnssProcessor;

namespace {

constexpr double kC = 299792458.0;

constexpr int kStations = 14;
constexpr int kLast     = 16;   ///< The last epoch, the one that holds every finding.
constexpr int kReturns  = 2;    ///< Its G14 returns after two epochs, shifted.
constexpr int kOffLatch = 3;    ///< It reports L1W beside L1C, and its latch names L1W.
constexpr int kSignal   = 4;    ///< L1C and L2W of its G14 return after two epochs; L5Q stayed.
constexpr int kNoSecond = 6;    ///< Its G09 has no L2W in the last epoch.
constexpr int kSlip     = 7;    ///< Its G14 slips by nine cycles on L1C.
constexpr int kLli      = 8;    ///< Loss-of-lock digits on every satellite.
constexpr int kAbsent   = 9;    ///< Not present in the last epoch.
constexpr int kReturns2 = 11;   ///< Its G05 returns after two epochs, not shifted.
const std::vector<int> kGlonass{1, 10, 12};   ///< Stations with GLONASS satellites that have no frequency slot.

/// The provider of wavelengths, with the lines it writes kept in a text.
struct Carriers {
    Carriers() {
        log.initialize(gnss_test::tempDir() / "slip_scan_stations", LogLevel::Info);
        // Another suite of the process may have registered this name: its logger is set aside and put back.
        const std::shared_ptr<spdlog::logger> other = spdlog::get("ppp_utils");
        spdlog::drop("ppp_utils");
        const std::shared_ptr<spdlog::logger> own = log.getLogger("ppp_utils");
        own->sinks() = {std::make_shared<spdlog::sinks::ostream_sink_mt>(text)};
        own->set_pattern("%v");
        spdlog::drop("ppp_utils");
        if (other) spdlog::register_logger(other);
        utils = std::make_unique<PppUtils>(log);
    }
    std::string take() {
        std::string out = text.str();
        text.str({});
        return out;
    }
    std::ostringstream        text;
    LogManager                log;
    std::unique_ptr<PppUtils> utils;
};

Carriers& carriers() {
    static Carriers c;
    return c;
}

double frequency(char system, char band) {
    if (system == 'R') return 1602.0e6;
    return band == '1' ? 1575.42e6 : band == '2' ? 1227.60e6 : band == '5' ? 1176.45e6 : 1207.14e6;
}

PppObservation observe(const std::string& sat, const std::vector<std::string>& signals, int i, int j, int e) {
    PppObservation o;
    o.satellite = sat;
    o.system    = systemOfSat(sat);
    o.elevation = 20.0 + 7.0 * j;
    const double a = 0.7 * j + 1.3 * i;
    for (const std::string& s : signals) {
        const double band  = s[0] - '0';
        const double lam   = kC / frequency(sat[0], s[0]);
        const double range = 2.2e7 + 1000.0 * j + 50.0 * e;
        const double phase = range + 0.003 * band * std::sin(0.8 * e + a) + 0.001 * std::sin(2.1 * e + 1.9 * a + band);
        o.raw_observed["L" + s] = phase / lam + 100.0 * band;
        o.raw_observed["C" + s] = range + 0.05 * std::sin(1.7 * e + a + band);
    }
    return o;
}

using Modeled = std::vector<std::vector<PppObservation>>;

bool presentAt(int i, int e) { return !(i == kAbsent && e == kLast); }

/// Epoch @p e of the network, or of station @p only alone.
Modeled observations(int e, std::vector<bool>& present, int only = -1) {
    static const std::vector<std::string> sats{"G02", "G05", "G14", "G09", "G13", "G21", "E07", "E11"};
    const bool gap = e == kLast - 1 || e == kLast - 2;
    Modeled out(kStations);
    present.assign(kStations, false);
    for (int i = 0; i < kStations; ++i) {
        if (!presentAt(i, e) || (only >= 0 && i != only)) continue;
        present[static_cast<std::size_t>(i)] = true;
        for (int j = 0; j < static_cast<int>(sats.size()); ++j) {
            const std::string& sat = sats[static_cast<std::size_t>(j)];
            if (gap && ((i == kReturns && sat == "G14") || (i == kReturns2 && sat == "G05"))) continue;
            std::vector<std::string> signals = sat[0] == 'G' ? std::vector<std::string>{"1C", "2W", "5Q"}
                                                             : std::vector<std::string>{"1C", "5Q", "7Q"};
            if (i == kOffLatch && sat[0] == 'G') signals.push_back("1W");
            if (gap && i == kSignal && sat == "G14") signals = {"5Q"};
            if (e == kLast && i == kNoSecond && sat == "G09") signals = {"1C", "5Q"};
            PppObservation o = observe(sat, signals, i, j, e);
            if (e == kLast && (i == kReturns || i == kSignal) && sat == "G14") o.raw_observed["L1C"] += 50.0;
            if (e == kLast && i == kSlip && sat == "G14") o.raw_observed["L1C"] += 9.0;
            if (i == kLli && e > kLast - 3) o.lli_flags["L1C"] = 1;
            out[static_cast<std::size_t>(i)].push_back(std::move(o));
        }
        if (std::count(kGlonass.begin(), kGlonass.end(), i))
            for (const int slot : {30, 31})
                out[static_cast<std::size_t>(i)].push_back(observe("R" + std::to_string(slot), {"1C", "2C"}, i, slot - 22, e));
    }
    return out;
}

/// What the lookup of a station's latched signal counts, by station, as the run keeps it.
struct Lookups {
    std::vector<long long> asked = std::vector<long long>(kStations, 0);
    TrackerLatchLookup latch = [this](int i, const std::string& system, char band) -> std::string {
        ++asked[static_cast<std::size_t>(i)];
        if (system != "GPS") return {};
        return band == '1' ? (i == kOffLatch ? "L1W" : "L1C") : band == '2' ? "L2W" : "L5Q";
    };
};

/// One epoch through the stages, and what they left.
struct Epoch {
    std::vector<GfStationStep> steps;
    std::vector<std::vector<GfHybridLink>> hyb;
    GfHybridPool pool;
    GfHybridFit fit;
    std::vector<long long> asked;
    std::string log;
};

Epoch runEpoch(SlipQcChannel& qc, int e, bool parallel_on, int n_threads, int only = -1) {
    std::vector<bool> present;
    const Modeled modeled = observations(e, present, only);
    Lookups look;
    Epoch r;
    carriers().take();
    qc.epoch_idx = e;
    qc.epoch.reset(kStations);
    networkComputeRawObservables(modeled, present, kStations, *carriers().utils, qc.epoch, /*per_signal=*/true,
                                 /*tracker_modeled_first=*/false, &qc.counters, &look.latch, /*band_role_only=*/false,
                                 nullptr, parallel_on, n_threads);
    networkQualifyRawObservables(modeled, present, kStations, e, qc.params, qc.hist, qc.epoch, qc.counters, {},
                                 parallel_on, n_threads);
    for (int i = 0; i < kStations; ++i)
        for (const RawSlipObs& row : qc.epoch.rows[static_cast<std::size_t>(i)])
            if (row.dual && i != 5)   // station 5 has no ionosphere-free samples
                qc.epoch.if_td_sample[{i, row.satellite, row.sig1 + "_" + row.sig2}] = {
                    0.002 * std::sin(1.1 * e + 1.6 * i + row.elev_deg), 0.004};
    r.steps = gfStepStations(qc, present, kStations, 30.0 * e, parallel_on, n_threads);
    r.hyb   = gfHybridTerms(qc, r.steps, r.pool, parallel_on, n_threads);
    r.fit   = gfFitHybridTerms(qc, r.pool);
    // The arcs settle as the drain's decisions would leave them where nothing is flagged.
    for (GfStationStep& S : r.steps)
        for (std::size_t k = 0; k < S.stepped.size(); ++k)
            gfArcJumpSettle(*S.arcs[k], S.stepped[k].second, false, qc.params.gf_jump);
    r.asked = look.asked;
    r.log   = carriers().take();
    return r;
}

void arm(SlipQcParams& p) {
    p.lli_corroborate        = true;
    p.gap_reentry            = true;
    p.gap_reentry_per_signal = true;
    p.band_step_by_signal    = true;
    p.gf_jump.armed           = true;
    p.gf_jump.k               = 6.0;
    p.gf_jump.hybrid_m        = 4;
    p.gf_jump.own_scale_check = true;
}

/// The network's history before its last two epochs, built on one thread.
void warmUp(SlipQcChannel& qc, int only = -1) {
    arm(qc.params);
    qc.hist.resize(kStations);
    for (int e = 0; e < kLast - 1; ++e) runEpoch(qc, e, false, 1, only);
}

/// The channel is not copyable by design; the parts these stages keep are.
void copyHistory(const SlipQcChannel& from, SlipQcChannel& to) {
    to.params    = from.params;
    to.counters  = from.counters;
    to.hist      = from.hist;
    to.epoch_idx = from.epoch_idx;
}

template <class T> void put(std::string& out, const T& v) {
    static_assert(std::is_arithmetic_v<T>);
    out.append(reinterpret_cast<const char*>(&v), sizeof v);
}
void put(std::string& out, const std::string& v) { out += v; out += '|'; }
template <class V> void putAll(std::string& out, const V& v) {
    put(out, v.size());
    for (const double x : v) put(out, x);
}

void put(std::string& out, const RawSlipObs& r) {
    for (const std::string& s : {r.satellite, r.sig1, r.sig2, r.code1, r.code2}) put(out, s);
    for (const double x : {r.elev_deg, r.mw_m, r.gf_m, r.gf_code_m, r.gf_denom, r.lam1_m, r.f1_hz, r.f2_hz, r.l1_c1_m,
                           r.lambda_wl_m}) put(out, x);
    put(out, r.dual);
    put(out, r.lli1);
    put(out, r.lli2);
    for (const RawSigObs& s : r.sigs) {
        put(out, s.sig);
        put(out, s.phase_m);
        put(out, s.code_m);
        put(out, s.lli);
    }
}
void put(std::string& out, const SignalStep& s) {
    put(out, s.station);
    put(out, s.satellite);
    put(out, s.signal);
    put(out, s.step_m);
}
void put(std::string& out, const GapResumption& g) {
    put(out, g.station);
    for (const std::string& s : {g.satellite, g.sig1, g.sig2}) put(out, s);
    put(out, g.gap_epochs);
    put(out, g.measurable);
    put(out, g.shifted);
    put(out, g.d_mw);
    put(out, g.d_gf);
    put(out, g.lli1);
    put(out, g.lli2);
    for (const auto& [sig, step] : g.lmc_step_m) {
        put(out, sig);
        put(out, step);
    }
}
void put(std::string& out, const SigResumption& g) {
    put(out, g.station);
    for (const std::string& s : {g.satellite, g.signal, g.partner}) put(out, s);
    put(out, g.partner_through);
    put(out, g.gap_epochs);
    put(out, g.measurable);
    put(out, g.shifted);
    put(out, g.d_gf);
    put(out, g.gate_gf);
    put(out, g.lli);
    put(out, g.lmc_measured);
    put(out, g.lmc_step_m);
}

/// The epoch's lists that the stations share, in their order.
std::string listsOf(const RawSlipEpoch& ep) {
    std::string out;
    for (const SignalStep& s : ep.signal_steps) put(out, s);
    for (const GapResumption& g : ep.resumptions) put(out, g);
    for (const SigResumption& g : ep.sig_resumptions) put(out, g);
    for (const auto& [i, sat] : ep.stepped) {
        put(out, i);
        put(out, sat);
    }
    return out;
}

std::vector<long long> countsOf(const SlipQcCounters& c) {
    return {c.gap_tracker_key_mismatch, c.lli_credible_epochs, c.lli_demoted_epochs, c.gap_resumptions, c.gap_unmeasurable,
            c.gap_shifted, c.gap_sig_resumptions, c.gap_sig_unmeasurable, c.gap_sig_shifted, c.gap_sig_partner_broken,
            c.gf_jump.samples};
}

std::string bytesOf(const RawSlipEpoch& ep) {
    std::string out = listsOf(ep);
    for (const auto& rows : ep.rows) {
        put(out, rows.size());
        for (const RawSlipObs& r : rows) put(out, r);
    }
    for (const auto& verdicts : ep.verdict)
        for (const auto& [sat, v] : verdicts) {
            put(out, sat);
            for (const bool b : {v.measured, v.stepped, v.mw_step, v.gf_step, v.pair_changed}) put(out, b);
            for (const double x : {v.d_mw, v.d_gf, v.d_l1c1, v.d_gf_code, v.gate_mw, v.gate_gf}) put(out, x);
        }
    for (const char c : ep.lli_credible) put(out, c);
    putAll(out, ep.lli_frac);
    return out;
}

std::string bytesOf(const std::vector<RawSlipHistory>& hist) {
    std::string out;
    for (const RawSlipHistory& h : hist) {
        for (const auto& [sat, was] : h.prev) {
            put(out, was.epoch_idx);
            put(out, was.obs);
        }
        for (const auto& [sat, signals] : h.sig_prev)
            for (const auto& [sig, was] : signals) {
                put(out, sat);
                put(out, sig);
                put(out, was.last_epoch);
                put(out, was.run_start);
                put(out, was.phase_m);
                put(out, was.code_m);
                put(out, was.lli);
                for (const auto& [other, level] : was.gf_snap) {
                    put(out, other);
                    put(out, level);
                }
            }
        for (const double x : {h.lli_frac_ewma, h.mw_step_scale, h.gf_step_scale}) put(out, x);
        for (const long long n : {static_cast<long long>(h.lli_frac_count), static_cast<long long>(h.mw_step_count),
                                  static_cast<long long>(h.gf_step_count), h.lli_demotions, h.lli_promotions}) put(out, n);
        put(out, h.lli_credible);
        for (const auto& [sat, a] : h.gf_arcs) {
            for (const std::string& s : {sat, a.sig1, a.sig2}) put(out, s);
            put(out, a.last_epoch);
            put(out, a.hyb_last_mw_epoch);
            put(out, a.has_ref);
            put(out, a.has_prev_step);
            put(out, a.flag_run);
            for (const double x : {a.last_t_s, a.gf_m, a.ref_step_m, a.ref_span_s, a.prev_step_m, a.hyb_last_mw_m}) put(out, x);
            for (const std::deque<double>* q : {&a.clean_r, &a.steps, &a.mw, &a.mw_joint, &a.hyb_gf, &a.hyb_mw, &a.hyb_if})
                putAll(out, *q);
        }
    }
    return out;
}

std::string bytesOf(const GfHybridPool& p) {
    std::string out;
    for (const auto& v : p.value) putAll(out, v);
    putAll(out, p.station_if);
    return out;
}

std::string bytesOf(const Epoch& r) {
    std::string out = bytesOf(r.pool) + r.log;
    for (std::size_t i = 0; i < r.steps.size(); ++i) {
        put(out, r.steps[i].live);
        for (std::size_t k = 0; k < r.steps[i].stepped.size(); ++k) {
            const GfArcJumpVerdict& v = r.steps[i].stepped[k].second;
            put(out, r.steps[i].stepped[k].first->satellite);
            put(out, v.tested);
            put(out, v.flagged);
            put(out, v.restarted);
            put(out, v.reseeded);
            put(out, v.n_clean);
            for (const double x : {v.step_m, v.ref_step_m, v.r_m, v.thr_m, v.scale_m, v.s_link_m, v.mw_dev_m, v.y2_m,
                                   v.mw_y_m, v.mw_s_m, v.mw_step_m,
                                   v.hyb_val[0], v.hyb_val[1], v.hyb_val[2]}) put(out, x);
            const GfHybridLink& L = r.hyb[i][k];
            for (int t = 0; t < 3; ++t)
                for (const double x : {L.raw[t], L.unit[t], L.s_own[t], L.med[t], L.s_cs[t]}) put(out, x);
        }
    }
    for (int t = 0; t < 3; ++t) {
        put(out, r.fit.nu[t]);
        put(out, r.fit.k[t]);
    }
    put(out, r.fit.least_own);
    put(out, r.fit.network_if);
    for (const long long n : r.asked) put(out, n);
    return out;
}

/// The bytes of the last two epochs from the same history at @p n_threads.
std::string lastTwo(const SlipQcChannel& history, bool parallel_on, int n_threads) {
    SlipQcChannel qc;
    copyHistory(history, qc);
    std::string out;
    for (int e = kLast - 1; e <= kLast; ++e) {
        const Epoch r = runEpoch(qc, e, parallel_on, n_threads);
        out += bytesOf(r) + bytesOf(qc.epoch) + bytesOf(qc.hist);
        for (const long long n : countsOf(qc.counters)) put(out, n);
    }
    return out;
}

/// What passARawObservables leaves for epoch 0 of the network, with the lookup it binds under the key's state.
///
/// Station i with i % 3 == 0 has a roster cell and a latch (station 3's roster names L1W, which its latch does not),
/// with 1 a latch alone, with 2 no model.
struct Stage {
    std::string bytes;            ///< The epoch's rows, verdicts and lists, and the history.
    std::vector<long long> reads; ///< hits, fallback, none of the roster's lookup.
    RosterSiteCount latch;        ///< The latch lookup's reads compared with the roster.
    long long latch_alone{0};     ///< ...answered by the latch alone.
    std::map<std::string, long long> unlike;   ///< ...that disagree, by what disagrees.
};

Stage runStage(bool roster_tracker, bool parallel_on, int n_threads) {
    const auto path = gnss_test::tempPath("slip_scan_stations.json");
    {
        std::ofstream out(path);
        out << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS", "Galileo"]},
                   "network": {"clock_datum_station": "AAAA", "roster_tracker": )" << (roster_tracker ? "true" : "false") << R"(,
                   "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                                {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}]}})";
    }
    LogManager& manager = carriers().log;
    GnssConfig config;
    EXPECT_TRUE(config.loadFromJson(path, manager));
    EXPECT_EQ(config.networkRosterTracker(), roster_tracker);
    ProductParser products(config, manager);
    RinexParser   rinex(config, manager, products);
    const std::shared_ptr<spdlog::logger> log = manager.getLogger("gnss_processor");
    NetworkTestRun fx(config, log);
    SignalRoster& roster = fx.ctx().roster;
    roster.active = true;
    roster.by_station.resize(kStations);
    std::vector<NetStation>& stations = fx.setup().stations;
    for (int i = 0; i < kStations; ++i) {
        stations.emplace_back();
        NetStation& st = stations.back();
        st.name = "STA" + std::to_string(i);
        if (i % 3 == 2) continue;
        st.model = std::make_unique<PppModel>(config, products, manager, rinex);
        EXPECT_EQ(st.model->restoreCanonicalSignals({{"GPS", "L1", 'L', "L1C"}, {"GPS", "L2", 'L', "L2W"},
                                                     {"Galileo", "E1", 'L', "L1C"}, {"Galileo", "E5a", 'L', "L5Q"}}), 4u);
        if (i % 3 == 1) continue;
        auto& cells = roster.by_station[static_cast<std::size_t>(i)];
        cells["GPS"]['1'].modelled_phase     = i == kOffLatch ? "L1W" : "L1C";
        cells["GPS"]['2'].modelled_phase     = "L2W";
        cells["Galileo"]['1'].modelled_phase = "L1C";
        cells["Galileo"]['5'].modelled_phase = "L5Q";
    }
    SlipQcChannel qc;
    arm(qc.params);
    qc.hist.resize(kStations);
    qc.utils = std::make_unique<PppUtils>(manager);
    std::vector<bool> present;
    Modeled modeled = observations(0, present);
    const std::set<std::string> shared;
    std::set<std::pair<int, std::string>> slipped;
    EpochEvents events;
    FlagRate fr;
    std::vector<std::map<std::string, DropReason>> drops;
    PassABuffers pa(stations.size());
    NetworkEpoch& ep = fx.newEpoch(GnssTime{2444, 367200.0});
    const PassAView v{ep.se, fx.ctx(), fx.traces(), config, log, 30.0, 0.0, /*carry_warm=*/false, stations, modeled,
                      present, shared, slipped, qc, events.slip, kStations, parallel_on, n_threads,
                      /*phase_datum_prioritized=*/true, /*carry_invariant=*/false, false, false,
                      fx.ctx().entities.arcs, fr, nullptr, /*i_lo=*/0, pa, /*sid_screens=*/false, drops};
    passARawObservables(v);
    Stage r;
    r.bytes = bytesOf(qc.epoch) + bytesOf(qc.hist);
    for (const long long n : countsOf(qc.counters)) put(r.bytes, n);
    const auto& sid = fx.ctx().counters.sid;
    const std::size_t k = static_cast<std::size_t>(RosterN3bSite::LatchReadTracker);
    r.reads       = {sid.trk_roster_hits, sid.trk_roster_fallback, sid.trk_roster_none};
    r.latch       = sid.n3b.count[k];
    r.latch_alone = sid.n3b.fallback[k];
    r.unlike      = sid.n3b.detail[k];
    return r;
}

/// Why threads cannot be compared here; empty where they can.
std::string noThreadsHere() {
#ifdef _OPENMP
    return omp_get_num_procs() > 1 ? "" : "one processor: a team of more than one thread cannot be shown";
#else
    return "built without OpenMP: the stations run on one thread";
#endif
}

/// The threads a parallel region gets when it asks for @p n_threads as the stages do.
int teamSize(int n_threads) {
    int team = 0;
    #pragma omp parallel num_threads(n_threads) reduction(+ : team)
    team += 1;
    return team;
}

}  // namespace

// The made-up network holds what the other cases compare: without this a missing kind would pass unseen.
TEST(SlipScanStations, TheLastEpochHoldsEveryKindOfFinding) {
    ASSERT_EQ(carriers().log.getLogger("ppp_utils")->name(), "ppp_utils");   // not the stand-in of a name taken twice
    SlipQcChannel qc;
    warmUp(qc);
    runEpoch(qc, kLast - 1, false, 1);
    const SlipQcCounters before = qc.counters;
    const Epoch r = runEpoch(qc, kLast, false, 1);
    const SlipQcCounters& c = qc.counters;
    EXPECT_EQ(c.gap_resumptions - before.gap_resumptions, 2);
    EXPECT_EQ(c.gap_shifted - before.gap_shifted, 1);
    EXPECT_EQ(c.gap_sig_resumptions - before.gap_sig_resumptions, 2);
    EXPECT_GE(c.gap_sig_shifted - before.gap_sig_shifted, 1);
    EXPECT_GT(c.gap_tracker_key_mismatch - before.gap_tracker_key_mismatch, 0);
    EXPECT_GT(c.lli_demoted_epochs - before.lli_demoted_epochs, 0);
    EXPECT_GT(c.lli_credible_epochs - before.lli_credible_epochs, 0);
    EXPECT_FALSE(qc.epoch.signal_steps.empty());
    EXPECT_EQ(qc.epoch.stepped.count({kSlip, "G14"}), 1u);
    EXPECT_FALSE(r.steps[kAbsent].live);
    EXPECT_TRUE(qc.epoch.rows[kAbsent].empty());
    for (const auto& v : r.pool.value) EXPECT_GT(v.size(), 50u);
    EXPECT_GT(r.pool.station_if.size(), 50u);
    for (int t = 0; t < 3; ++t) EXPECT_TRUE(std::isfinite(r.fit.nu[t])) << t;
    EXPECT_NE(r.log.find("R30"), std::string::npos);
    EXPECT_NE(r.log.find("R31"), std::string::npos);
}

TEST(SlipScanStations, EveryStageLeavesTheSameBytesAtAnyThreadCount) {
    if (const std::string why = noThreadsHere(); !why.empty()) GTEST_SKIP() << why;
    SlipQcChannel history;
    warmUp(history);
    const std::string serial = lastTwo(history, false, 1);
    ASSERT_GT(serial.size(), 50000u);
    for (const int n_threads : {1, 2, 4, 10}) {
        if (n_threads > 1) ASSERT_GT(teamSize(n_threads), 1) << n_threads << " threads asked, one ran";
        for (int run = 0; run < 5; ++run)
            ASSERT_TRUE(lastTwo(history, true, n_threads) == serial) << n_threads << " threads, run " << run;
    }
}

// Each station's findings once, and the stations in order: the reference runs every station alone and never joins two.
TEST(SlipScanStations, TheSharedListsAreTheStationsOwnOneAfterTheOther) {
    SlipQcChannel network;
    warmUp(network);
    runEpoch(network, kLast - 1, true, 4);
    const std::vector<long long> before = countsOf(network.counters);
    const Epoch got = runEpoch(network, kLast, true, 4);

    RawSlipEpoch want;
    std::vector<double> value[3], station_if;
    std::vector<long long> counts(before.size(), 0);
    std::string log;
    int givers = 0;   // stations that add to the lists
    for (int i = 0; i < kStations; ++i) {
        SlipQcChannel alone;
        warmUp(alone, i);
        runEpoch(alone, kLast - 1, false, 1, i);
        const std::vector<long long> was = countsOf(alone.counters);
        const Epoch r = runEpoch(alone, kLast, false, 1, i);
        const std::vector<long long> now = countsOf(alone.counters);
        for (std::size_t k = 0; k < counts.size(); ++k) counts[k] += now[k] - was[k];
        const RawSlipEpoch& ep = alone.epoch;
        givers += ep.signal_steps.empty() && ep.resumptions.empty() && ep.sig_resumptions.empty() ? 0 : 1;
        want.signal_steps.insert(want.signal_steps.end(), ep.signal_steps.begin(), ep.signal_steps.end());
        want.resumptions.insert(want.resumptions.end(), ep.resumptions.begin(), ep.resumptions.end());
        want.sig_resumptions.insert(want.sig_resumptions.end(), ep.sig_resumptions.begin(), ep.sig_resumptions.end());
        want.stepped.insert(ep.stepped.begin(), ep.stepped.end());
        // The pool, formed here a second time from the station's terms.
        for (const GfHybridLink& L : r.hyb[static_cast<std::size_t>(i)]) {
            for (int t = 0; t < 3; ++t)
                if (std::isfinite(L.raw[t]) && L.s_cs[t] > 0.0)
                    value[t].push_back(std::abs(L.raw[t] / L.unit[t] - L.med[t]) / L.s_cs[t]);
            if (L.s_cs[2] > 0.0) station_if.push_back(L.s_cs[2]);
        }
        log += r.log;
    }
    ASSERT_GE(givers, 3);
    // By hand, since the reference goes through the same joining: who returned, each once and in station order.
    std::vector<std::string> returned, signals;
    for (const GapResumption& g : network.epoch.resumptions) returned.push_back(std::to_string(g.station) + g.satellite);
    for (const SigResumption& g : network.epoch.sig_resumptions)
        signals.push_back(std::to_string(g.station) + g.satellite + g.signal);
    EXPECT_EQ(returned, (std::vector<std::string>{"2G14", "11G05"}));
    EXPECT_EQ(signals, (std::vector<std::string>{"4G14L1C", "4G14L2W"}));
    std::set<std::string> steps;
    for (const SignalStep& x : network.epoch.signal_steps)
        EXPECT_TRUE(steps.insert(std::to_string(x.station) + x.satellite + x.signal).second) << x.station << x.satellite;
    long long dual = 0;
    for (const auto& rows : network.epoch.rows)
        dual += std::count_if(rows.begin(), rows.end(), [](const RawSlipObs& r) { return r.dual; });
    EXPECT_EQ(countsOf(network.counters).back() - before.back(), dual);
    EXPECT_TRUE(listsOf(network.epoch) == listsOf(want));
    const std::vector<long long> after = countsOf(network.counters);
    for (std::size_t k = 0; k < counts.size(); ++k) EXPECT_EQ(after[k] - before[k], counts[k]) << "count " << k;
    for (int t = 0; t < 3; ++t) {
        ASSERT_EQ(got.pool.value[t].size(), value[t].size()) << t;
        for (std::size_t k = 0; k < value[t].size(); ++k) ASSERT_EQ(got.pool.value[t][k], value[t][k]) << t << " at " << k;
    }
    EXPECT_EQ(got.pool.station_if, station_if);
    EXPECT_FALSE(log.empty());
    EXPECT_EQ(got.log, log);   // the warnings of the stations that wait for their turn
}

// The lookups count from the stations' tasks: every station's counts reach the run's, once.
TEST(SlipScanStations, TheTrackersLookupsCountTheSameAtAnyThreadCount) {
    if (const std::string why = noThreadsHere(); !why.empty()) GTEST_SKIP() << why;
    for (const bool roster_tracker : {true, false}) {
        const Stage one = runStage(roster_tracker, false, 1);
        ASSERT_GT(one.bytes.size(), 10000u);
        if (roster_tracker) {
            for (const long long n : one.reads) EXPECT_GT(n, 0);
            EXPECT_EQ(one.latch.compared + one.latch_alone, 0) << "the latch lookup is not bound under the key";
        } else {
            EXPECT_EQ(one.reads, (std::vector<long long>{0, 0, 0}));
            EXPECT_GT(one.latch.compared, one.latch.disagree);
            EXPECT_GT(one.latch_alone, 0);
            // Station 3's six GPS satellites on band 1.
            EXPECT_EQ(one.latch.disagree, 6);
            EXPECT_EQ(one.unlike, (std::map<std::string, long long>{{"GPS band 1 roster L1W latch L1C", 6}}));
        }
        for (const int n_threads : {1, 2, 4, 10}) {
            if (n_threads > 1) ASSERT_GT(teamSize(n_threads), 1) << n_threads << " threads asked, one ran";
            for (int run = 0; run < 5; ++run) {
                const Stage r = runStage(roster_tracker, true, n_threads);
                ASSERT_TRUE(r.bytes == one.bytes) << n_threads << " threads, run " << run;
                ASSERT_EQ(r.reads, one.reads) << n_threads;
                ASSERT_EQ(r.latch.compared, one.latch.compared) << n_threads;
                ASSERT_EQ(r.latch.disagree, one.latch.disagree) << n_threads;
                ASSERT_EQ(r.latch_alone, one.latch_alone) << n_threads;
                ASSERT_EQ(r.unlike, one.unlike) << n_threads;
            }
        }
    }
}

TEST(SlipScanStations, TheLowestStationsErrorIsRethrownAfterEveryStationRan) {
    for (const bool parallel_on : {false, true}) {
        std::vector<std::atomic<int>> ran(40);
        std::string what;
        try {
            forEachSlipStation(40, parallel_on, 4, [&](int i) {
                ++ran[static_cast<std::size_t>(i)];
                if (i == 7 || i == 31) throw std::runtime_error("station " + std::to_string(i));
            });
        } catch (const std::runtime_error& e) {
            what = e.what();
        }
        EXPECT_EQ(what, "station 7");
        for (const auto& n : ran) EXPECT_EQ(n.load(), 1);
    }
    forEachSlipStation(0, true, 4, [](int) { FAIL() << "no station, no task"; });
}

TEST(SlipScanStations, TheCensusesOfTheStationsAddUp) {
    const RosterN3bSite site = RosterN3bSite::LatchReadTracker;
    const std::size_t k = static_cast<std::size_t>(site);
    RosterN3bCensus run, own;
    signalRosterN3bCount(run, site, false, "a");
    signalRosterN3bCount(own, site, false, "a");
    signalRosterN3bCount(own, site, false, "b");
    signalRosterN3bCount(own, site, true, "");
    own.fallback[k] = 5;
    signalRosterN3bAdd(run, own);
    EXPECT_EQ(run.count[k].compared, 4);
    EXPECT_EQ(run.count[k].disagree, 3);
    EXPECT_EQ(run.fallback[k], 5);
    EXPECT_EQ(run.detail[k], (std::map<std::string, long long>{{"a", 2}, {"b", 1}}));
}
