/**
 * @file test_network_fast_rows.cpp
 * @brief Unit tests of the fast solve on the network's types (network/solve/FastRows.hpp): the clocks of an epoch from
 *        the stations' data rows and a hand-over, the rows a missing or broken value costs, the phase colour carried on
 *        from the solve; and of the shadow's comparison (network/diag/FastSolveShadow.hpp).
 */
#include <gtest/gtest.h>

#include "network/assembly/Contributions.hpp"
#include "network/diag/FastSolveShadow.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/FastRows.hpp"
#include "network/solve/SolveHandOver.hpp"
#include "network/state/Entities.hpp"        // net::signalKey
#include "network/state/RunContext.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/ReferenceConfigCache.hpp"
#include "../support/StationParamsBuilder.hpp"
#include "../support/TestTempDir.hpp"
#include "logging/LogManager.hpp"

#include <Eigen/Dense>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr double kT0 = 1.0e9;      // the solve (continuous GPS seconds)

/// The simulator's reference configuration, loaded once: the phase colour's numbers are the network's own.
const NetworkKnobs& knobs() {
    static const GnssConfig cfg = [] {
        const nlohmann::json j = gnss_test::referenceConfigWithRosterStationInfo("golden/golden_sim_refound.json");
        const fs::path p = gnss_test::tempDir() / "fast_rows_config.json";
        { std::ofstream f(p); f << j.dump(); }
        LogManager log;
        GnssConfig c;
        EXPECT_TRUE(c.loadFromJson(p, log));
        std::error_code ec;
        fs::remove(p, ec);
        return c;
    }();
    static NetworkTestRun fx(cfg);
    return fx.ctx().knobs;
}

struct Sat {
    std::string id;
    std::vector<std::string> phases;
    double iono2;       ///< The second band's ionosphere partial over the first's.
};
const std::vector<Sat> kSatellites = {{"G05", {"L1C", "L2W"}, 1.647}, {"G12", {"L1C", "L2W"}, 1.647}, {"G25", {"L1C", "L2W"}, 1.647},
                                      {"E11", {"L1C", "L5Q"}, 1.793}, {"E24", {"L1C", "L5Q"}, 1.793}, {"E31", {"L1C", "L5Q"}, 1.793}};

const std::map<std::string, std::string> kCodeOfPhase = {{"L1C", "C1C"}, {"L2W", "C2W"}, {"L5Q", "C5Q"}};

/// Stations whose data have no noise: the truth of every value is given, and the rows are exact at it.
struct Scene {
    std::vector<NetStation> stations;
    std::vector<std::map<int, double>> truth;    ///< Per station: slot -> truth.
    std::vector<std::string> label;              ///< The hand-over's shared values.
    std::vector<double> shared;                  ///< Their truth.
    std::map<std::string, int> clock_place;

    explicit Scene(int n = 4) : stations(static_cast<std::size_t>(n)), truth(static_cast<std::size_t>(n)) {
        for (const Sat& s : kSatellites) {
            clock_place[s.id] = static_cast<int>(label.size());
            add("CLK:" + s.id, 2.0 + 0.3 * static_cast<double>(label.size()));
            for (const std::string& p : s.phases) add("PB:" + s.id + ":" + p, 0.04 * static_cast<double>(label.size()));
        }
        for (int i = 0; i < n; ++i) {
            StationParams& set = stations[static_cast<std::size_t>(i)].params;
            std::map<int, double>& t = truth[static_cast<std::size_t>(i)];
            t[gnss_test::bornParam(set, rxClockRef(), 40.0)] = 40.2 + i;
            t[gnss_test::bornParam(set, zwdRef(), 0.10)] = 0.13 + 0.01 * i;
            t[gnss_test::bornParam(set, isbRef(System::Galileo), 5.0)] = 5.2;
            for (const Sat& s : kSatellites) {
                t[gnss_test::bornSlantIono(set, s.id, 2.0)] = 2.6 + 0.1 * i;
                t[gnss_test::bornPhaseColour(set, s.id, elevation(i, s.id))] = 0.0;
                for (const std::string& p : s.phases) t[gnss_test::bornAmbiguity(set, s.id, p, -4.0)] = -3.6 + 0.2 * i;
            }
        }
    }
    void add(const std::string& l, double v) { label.push_back(l); shared.push_back(v); }
    static double elevation(int i, const std::string& sat) { return 20.0 + 11.0 * ((i + sat[2]) % 6); }
    int amb(int i, const std::string& sat, const std::string& phase) const {
        const SatId s = gnss_test::satOf(sat);
        return stations[static_cast<std::size_t>(i)].params.amb.at(SatSignalId{s, gnss_test::signalOf(s.sys, phase)});
    }
    int colour(int i, const std::string& sat) const { return stations[static_cast<std::size_t>(i)].params.colour.at(gnss_test::satOf(sat)); }

    /// A station's rows with the satellites' clocks @p moved from the truth of the hand-over; its receiver clock and
    /// ionospheres anywhere.
    StationAssembly rows(int i, const std::map<std::string, double>& moved, double anywhere) const {
        const NetStation& st = stations[static_cast<std::size_t>(i)];
        const std::map<int, double>& t = truth[static_cast<std::size_t>(i)];
        StationAssembly R;
        const auto see = [&](int slot) { R.h2local.emplace(slot, static_cast<int>(R.h2local.size())); };
        for (std::size_t k = 0; k < st.params.slots.size(); ++k) see(static_cast<int>(k));
        const Eigen::Index m = 4 * static_cast<Eigen::Index>(kSatellites.size());
        R.A_s = Eigen::MatrixXd::Zero(m, static_cast<Eigen::Index>(label.size()));
        R.A_r = Eigen::MatrixXd::Zero(m, static_cast<Eigen::Index>(R.h2local.size()));
        R.w.resize(m);
        R.y.resize(m);
        Eigen::Index r = 0;
        for (const Sat& s : kSatellites) {
            const int clk = clock_place.at(s.id), ion = st.params.iono.at(gnss_test::satOf(s.id));
            const double sin_e = std::sin(elevation(i, s.id) * 3.14159265358979 / 180.0);
            const auto it = moved.find(s.id);
            for (int band = 0; band < 2; ++band)
                for (const bool phase : {false, true}) {
                    const double f = band == 0 ? 1.0 : s.iono2;
                    R.A_s(r, clk) = -1.0;
                    if (phase) R.A_s(r, clk + 1 + band) = 1.0;
                    const auto at = [&](int slot) -> double& { return R.A_r(r, R.h2local.at(slot)); };
                    at(st.params.clock) = 1.0;
                    at(st.params.zwd) = 1.0 / sin_e;
                    if (s.id[0] == 'E') at(st.params.isb.at(System::Galileo)) = 1.0;
                    at(ion) = phase ? -f : f;
                    if (phase) {
                        at(colour(i, s.id)) = 1.0;
                        at(amb(i, s.id, s.phases[static_cast<std::size_t>(band)])) = 1.0;
                    }
                    R.w(r) = sin_e * sin_e * (phase ? 1.0 / 4e-6 : 1.0 / 0.09);
                    double y = it != moved.end() ? -it->second : 0.0;
                    for (std::size_t c = 0; c < shared.size(); ++c) y += R.A_s(r, static_cast<Eigen::Index>(c)) * shared[c];
                    for (const auto& [slot, col] : R.h2local) {
                        double x = t.at(slot) - st.params.slots[static_cast<std::size_t>(slot)].x_lin;
                        if (slot == st.params.clock) x += anywhere;
                        if (slot == ion) x -= 3.0 * anywhere;
                        y += R.A_r(r, col) * x;
                    }
                    R.y(r) = y;
                    const std::string& signal = s.phases[static_cast<std::size_t>(band)];
                    R.row_tags.push_back(makeRowTag(phase ? ContributionKind::DataPhase : ContributionKind::DataCode, s.id,
                                                    phase ? signal : kCodeOfPhase.at(signal)));
                    ++r;
                }
        }
        R.n_data_rows = m;
        R.ok = true;
        return R;
    }
    std::vector<StationAssembly> epoch(const std::map<std::string, double>& moved = {}) const {
        std::vector<StationAssembly> out;
        for (std::size_t i = 0; i < stations.size(); ++i) out.push_back(rows(static_cast<int>(i), moved, 0.5 + static_cast<double>(i)));
        return out;
    }

    /// The hand-over of a solve that found the truth, every ambiguity known to 3 mm with its colour.
    SolveHandOver handOver() const {
        SolveHandOver h;
        h.valid = h.complete = true;
        h.t_s = kT0;
        h.shared_label = label;
        h.shared_value = shared;
        for (std::size_t c = 0; c < label.size(); ++c) h.shared_place[label[c]] = static_cast<int>(c);
        h.local.resize(stations.size());
        h.sights.resize(stations.size());
        for (std::size_t i = 0; i < stations.size(); ++i)
            for (const auto& [slot, v] : truth[i]) {
                const LocalSlot& s = stations[i].params.slots[static_cast<std::size_t>(slot)];
                if (s.ref.kind == NetworkParamKind::SlantIono || slot == stations[i].params.clock) continue;
                h.local[i].emplace(s.ref, HandOverValue{v, s.x_lin, 0.003});
                if (!s.ref.sat.valid()) continue;
                HandOverSight& g = h.sights[i][s.ref.sat];
                g.ref.push_back(s.ref);
                if (s.ref.kind == NetworkParamKind::Ambiguity) {
                    g.arcs.push_back(HandOverArc{s.ref.signal, kT0 - 3600.0, false});
                    g.phase.push_back(s.ref.signal);
                    g.code.push_back(gnss_test::signalOf(s.ref.sat.sys, kCodeOfPhase.at(net::signalKey(s.ref.signal))));
                }
                g.cov = 9e-6 * Eigen::MatrixXd::Identity(static_cast<Eigen::Index>(g.ref.size()), static_cast<Eigen::Index>(g.ref.size()));
            }
        return h;
    }
    std::vector<int> places() const {
        std::vector<int> out(label.size());
        for (std::size_t c = 0; c < out.size(); ++c) out[c] = static_cast<int>(c);
        return out;
    }
    FastEpoch solve(const SolveHandOver& h, const std::vector<StationAssembly>& e, double age_s = 30.0) const {
        return fastSolveEpoch(knobs(), stations, e, places(), h, fastClockIndex(h), kT0 + age_s, true, 1);
    }
};

/// Every satellite's wind-up counted as the solve did.
std::vector<std::map<SatId, int>> noTurns(const Scene& s) {
    std::vector<std::map<SatId, int>> out(s.stations.size());
    for (auto& m : out)
        for (const Sat& sat : kSatellites) m[gnss_test::satOf(sat.id)] = 0;
    return out;
}

double clockOf(const FastEpoch& e, const SolveHandOver& h, const std::string& sat) {
    const FastClockIndex index = fastClockIndex(h);
    for (std::size_t k = 0; k < index.sat.size(); ++k)
        if (index.sat[k] == gnss_test::satOf(sat)) return e.clocks.change(static_cast<Eigen::Index>(k));
    ADD_FAILURE() << sat;
    return 0.0;
}

}  // namespace

TEST(NetworkFastRows, TheClocksThatMovedAreFound) {
    const Scene s;
    const SolveHandOver h = s.handOver();
    const std::map<std::string, double> moved{{"G05", 0.012}, {"G12", -0.020}, {"E11", 0.005}, {"E31", 0.030}};
    const FastEpoch e = s.solve(h, s.epoch(moved));
    ASSERT_TRUE(e.clocks.ok);
    EXPECT_EQ(e.n_stations, 4);
    EXPECT_EQ(e.rows, 4 * 24);
    EXPECT_EQ(e.out.total(), 0);
    // Between satellites: the level is the solve's own.
    for (const auto& [sat, v] : moved)
        EXPECT_NEAR(clockOf(e, h, sat) - clockOf(e, h, "G25"), v, 1e-7) << sat;
    EXPECT_NEAR(clockOf(e, h, "E24") - clockOf(e, h, "G25"), 0.0, 1e-7);
    // Exact data leave nothing.
    for (const FastSolve::StationStates& st : e.states)
        for (const double c : st.chi2) EXPECT_LT(c, 1e-6);
}

TEST(NetworkFastRows, HeldValuesMayBeAnyValuesTheRowsAreEvaluatedAt) {
    // The linearization points of the hand-over's values are the rows' own: a value held off the truth shows, and only it.
    const Scene s;
    SolveHandOver h = s.handOver();
    h.local[0].at(zwdRef()).value += 0.5;
    h.local[0].at(zwdRef()).sigma = 1.0;        // and said to be unsure: the rows find it
    const FastEpoch e = s.solve(h, s.epoch());
    for (const char* sat : {"G05", "G12", "E11", "E24", "E31"}) EXPECT_NEAR(clockOf(e, h, sat) - clockOf(e, h, "G25"), 0.0, 1e-3) << sat;
}

TEST(NetworkFastRows, AnAmbiguityBornAgainCostsTheRowsOfItsSignalOnly) {
    Scene s;
    const SolveHandOver h = s.handOver();
    const int slot = s.amb(1, "G12", "L1C");
    s.truth[1][slot] += 7.0;                                                         // a slip
    s.stations[1].params.slots[static_cast<std::size_t>(slot)].x_lin += 6.5;         // and its new linearization point
    const FastEpoch e = s.solve(h, s.epoch({{"G12", 0.010}}));
    EXPECT_EQ(e.out.born_again, 1);
    EXPECT_EQ(e.out.total(), 1);
    EXPECT_EQ(e.rows, 4 * 24 - 1);
    EXPECT_NEAR(clockOf(e, h, "G12") - clockOf(e, h, "G25"), 0.010, 1e-7);
}

TEST(NetworkFastRows, AnArcTheEngineLetGoIsNotRead) {
    const Scene s;
    SolveHandOver h = s.handOver();
    for (HandOverArc& a : h.sights[2].at(gnss_test::satOf("E11")).arcs) a.released = true;
    const FastEpoch e = s.solve(h, s.epoch());
    EXPECT_EQ(e.out.released, 2);
    EXPECT_EQ(e.out.total(), 2);
}

TEST(NetworkFastRows, ABreakTheReaderSawNeedsAnArcThatBeganAfterIt) {
    const Scene s;
    SolveHandOver h = s.handOver();
    const SatId sat = gnss_test::satOf("G05");
    std::vector<std::map<SatSignalId, double>> broken(s.stations.size());
    broken[0][SatSignalId{sat, gnss_test::signalOf(sat.sys, "L1C")}] = kT0 - 12.0;
    const std::vector<std::map<SatId, int>> turns = noTurns(s);
    const FastReader reader{true, &broken, &turns};
    const std::vector<StationAssembly> e = s.epoch();
    const FastClockIndex index = fastClockIndex(h);
    // The solve is newer than the break, but its arc is older: the engine did not see it.
    FastStation f = fastStation(knobs(), s.stations[0], e[0], s.places(), h, index, 0, kT0 + 30.0, reader);
    EXPECT_EQ(f.out.only_here, 1);
    EXPECT_EQ(f.out.total(), 1);
    EXPECT_EQ(f.rows, 23);
    // A break after the solve's epoch waits for the next one.
    broken[0].begin()->second = kT0 + 12.0;
    f = fastStation(knobs(), s.stations[0], e[0], s.places(), h, index, 0, kT0 + 30.0, reader);
    EXPECT_EQ(f.out.opened, 1);
    EXPECT_EQ(f.out.total(), 1);
    broken[0].begin()->second = kT0 - 12.0;
    // Cut by the engine too: its value is the new arc's.
    for (HandOverArc& a : h.sights[0].at(sat).arcs) a.start_s = kT0 - 12.0;
    f = fastStation(knobs(), s.stations[0], e[0], s.places(), h, index, 0, kT0 + 30.0, reader);
    EXPECT_EQ(f.out.total(), 0);
    EXPECT_EQ(f.rows, 24);
}

TEST(NetworkFastRows, AnAmbiguityIsCarriedOverUnbrokenTrackingOnly) {
    const Scene s;
    const SolveHandOver h = s.handOver();
    const FastClockIndex index = fastClockIndex(h);
    const std::vector<StationAssembly> e = s.epoch();
    const std::vector<std::map<SatId, int>> turns = noTurns(s);
    std::vector<std::map<SatSignalId, FastTracked>> tracked(s.stations.size());
    for (std::size_t i = 0; i < tracked.size(); ++i)
        for (const auto& [sat, sight] : h.sights[i])
            for (const HandOverArc& a : sight.arcs) tracked[i][SatSignalId{sat, a.signal}] = FastTracked{kT0 - 600.0, kT0 + 30.0};
    const FastReader reader{true, nullptr, &turns, &tracked};
    const auto left_out = [&] { return fastSolveEpoch(knobs(), s.stations, e, s.places(), h, index, kT0 + 30.0, false, 1, reader).out; };
    EXPECT_EQ(left_out().total(), 0);
    const SatId sat = gnss_test::satOf("G05");
    FastTracked& t = tracked[1].at(SatSignalId{sat, gnss_test::signalOf(sat.sys, "L1C")});
    t.since_s = kT0;            // back at the solve's own epoch: the solve has it as it is now
    EXPECT_EQ(left_out().total(), 0);
    t.since_s = kT0 + 1.0;      // back a second later: nobody has said whether it slipped
    EXPECT_EQ(left_out().returned, 1);
    EXPECT_EQ(left_out().total(), 1);
    tracked[1].clear();         // a station whose tracking is not known: its phases, not its codes
    EXPECT_EQ(left_out().returned, 12);
    EXPECT_EQ(left_out().total(), 12);
}

TEST(NetworkFastRows, AReaderApartDoesNotLookAtTheLinearizationPoint) {
    Scene s;
    const SolveHandOver h = s.handOver();
    for (NetStation& st : s.stations)       // another process: every parameter of its own was born elsewhere
        for (LocalSlot& slot : st.params.slots)
            if (slot.ref.kind != NetworkParamKind::PhaseColour) slot.x_lin += 0.37;
    const std::vector<StationAssembly> e = s.epoch({{"G12", 0.010}});
    const FastClockIndex index = fastClockIndex(h);
    const std::vector<std::map<SatId, int>> turns = noTurns(s);
    const FastEpoch inside = fastSolveEpoch(knobs(), s.stations, e, s.places(), h, index, kT0 + 30.0, false, 1);
    EXPECT_EQ(inside.rows, 0);
    const FastEpoch apart = fastSolveEpoch(knobs(), s.stations, e, s.places(), h, index, kT0 + 30.0, false, 1, FastReader{true, nullptr, &turns});
    EXPECT_EQ(apart.out.total(), 0);
    EXPECT_NEAR(clockOf(apart, h, "G12") - clockOf(apart, h, "G25"), 0.010, 1e-7);
}

TEST(NetworkFastRows, WholeTurnsOfWindUpAreMovedIntoTheAmbiguity) {
    // The reader counts two turns more on one satellite and one fewer on another, at every station: the modelled phases of
    // those satellites are longer and shorter by whole wavelengths, their innovations the other way.
    const Scene s;
    const SolveHandOver h = s.handOver();
    std::vector<StationAssembly> e = s.epoch();
    std::vector<std::map<SatId, int>> turns = noTurns(s);
    const std::map<std::string, int> more{{"G05", 2}, {"E11", -1}};
    for (std::size_t i = 0; i < e.size(); ++i)
        for (const auto& [sat, n] : more) {
            turns[i][gnss_test::satOf(sat)] = n;
            for (std::size_t r = 0; r < e[i].row_tags.size(); ++r) {
                const RowTag& tag = e[i].row_tags[r];
                if (tag.kind != ContributionKind::DataPhase || tag.sat != gnss_test::satOf(sat)) continue;
                e[i].y(static_cast<Eigen::Index>(r)) -= n * 299792458.0 / tag.signal.frequencyHz(0);
            }
        }
    const FastClockIndex index = fastClockIndex(h);
    const FastEpoch matched = fastSolveEpoch(knobs(), s.stations, e, s.places(), h, index, kT0 + 30.0, true, 1, FastReader{true, nullptr, &turns});
    for (const char* sat : {"G05", "G12", "E11", "E24", "E31"}) EXPECT_NEAR(clockOf(matched, h, sat) - clockOf(matched, h, "G25"), 0.0, 1e-7) << sat;
    for (const FastSolve::StationStates& st : matched.states)
        for (const double c : st.chi2) EXPECT_LT(c, 1e-6);
    // Not matched, the clocks go astray.
    const std::vector<std::map<SatId, int>> none = noTurns(s);
    const FastEpoch astray = fastSolveEpoch(knobs(), s.stations, e, s.places(), h, index, kT0 + 30.0, false, 1, FastReader{true, nullptr, &none});
    EXPECT_GT(std::abs(clockOf(astray, h, "G05") - clockOf(astray, h, "G25")), 0.1);
    // A satellite whose count cannot be compared keeps its codes only.
    for (auto& m : turns) m.erase(gnss_test::satOf("G05"));
    const FastEpoch unknown = fastSolveEpoch(knobs(), s.stations, e, s.places(), h, index, kT0 + 30.0, false, 1, FastReader{true, nullptr, &turns});
    EXPECT_EQ(unknown.out.no_windup, 2 * 4);
    EXPECT_EQ(unknown.out.total(), 2 * 4);
}

TEST(NetworkFastRows, ASignalTheSolveDidNotUseIsLeftOutByAReaderApart) {
    const Scene s;
    SolveHandOver h = s.handOver();
    h.sights[1].at(gnss_test::satOf("G12")).code = {gnss_test::signalOf(System::GPS, "C1W"), gnss_test::signalOf(System::GPS, "C2W")};
    h.sights[2].erase(gnss_test::satOf("E24"));                                     // a line of sight the solve had out
    for (auto it = h.local[2].begin(); it != h.local[2].end();) it = it->first.sat == gnss_test::satOf("E24") ? h.local[2].erase(it) : std::next(it);
    const std::vector<std::map<SatId, int>> turns = noTurns(s);
    const FastEpoch e = fastSolveEpoch(knobs(), s.stations, s.epoch(), s.places(), h, fastClockIndex(h), kT0 + 30.0, false, 1,
                                       FastReader{true, nullptr, &turns});
    EXPECT_EQ(e.out.other_signal, 1 + 2);   // one code of G12; the two codes of E24
    EXPECT_EQ(e.out.no_local, 2);           // and its two phases
}

TEST(NetworkFastRows, ABandsSecondSignalIsTheSolvesToo) {
    const Scene s;
    const SignalId c1w = gnss_test::signalOf(System::GPS, "C1W"), l1w = gnss_test::signalOf(System::GPS, "L1W");
    const SatId g12 = gnss_test::satOf("G12");
    std::vector<StationAssembly> e = s.epoch();
    int changed = 0;
    for (RowTag& tag : e[1].row_tags) {   // the first band's rows as those of a second code and a second phase
        if (!(tag.sat == g12) || tag.signal.digit != '1') continue;
        const bool phase = tag.kind == ContributionKind::DataPhase;
        tag.kind = phase ? ContributionKind::DataPhaseSecond : ContributionKind::DataCodeCompanion;
        tag.signal = phase ? l1w : c1w;
        ++changed;
    }
    ASSERT_EQ(changed, 2);
    const std::vector<std::map<SatId, int>> turns = noTurns(s);
    SolveHandOver h = s.handOver();
    const auto left_out = [&] {
        return fastSolveEpoch(knobs(), s.stations, e, s.places(), h, fastClockIndex(h), kT0 + 30.0, false, 1, FastReader{true, nullptr, &turns}).out;
    };
    EXPECT_EQ(left_out().other_signal, 2);   // the solve had neither
    h.sights[1].at(g12).code.push_back(c1w);
    EXPECT_EQ(left_out().other_signal, 1);
    h.sights[1].at(g12).phase.push_back(l1w);
    EXPECT_EQ(left_out().total(), 0);
}

TEST(NetworkFastRows, ASatelliteTheSolveDidNotHaveWaitsForTheNext) {
    const Scene s;
    const SolveHandOver h = s.handOver();
    std::vector<int> places = s.places();
    for (int k = 0; k < 3; ++k) places[static_cast<std::size_t>(s.clock_place.at("E24") + k)] = -1;   // its columns have no value
    const FastEpoch e = fastSolveEpoch(knobs(), s.stations, s.epoch(), places, h, fastClockIndex(h), kT0 + 30.0, false, 1);
    EXPECT_EQ(e.out.no_shared, 4 * 4);
    EXPECT_TRUE(e.states.empty());
    ASSERT_TRUE(e.clocks.ok);
    int solved = 0;
    for (const char c : e.clocks.solved) solved += c;
    EXPECT_EQ(solved, 5);
}

TEST(NetworkFastRows, AValueWithoutAVarianceIsNotTakenAsExact) {
    const Scene s;
    SolveHandOver h = s.handOver();
    h.sights[3].at(gnss_test::satOf("G05")).cov.resize(0, 0);
    EXPECT_EQ(s.solve(h, s.epoch()).out.no_variance, 2);      // its phases; its codes stay
    h.local[1].at(zwdRef()).sigma = -1.0;                     // read by every row of the station
    EXPECT_EQ(s.solve(h, s.epoch()).out.no_variance, 2 + 24);
}

TEST(NetworkFastRows, AStationOrAHandOverThatIsNotCompleteGivesNothing) {
    const Scene s;
    SolveHandOver h = s.handOver();
    h.local[2].clear();
    h.sights[2].clear();
    EXPECT_EQ(s.solve(h, s.epoch()).n_stations, 3);
    h.complete = false;
    const FastEpoch e = s.solve(h, s.epoch());
    EXPECT_EQ(e.n_stations, 0);
    EXPECT_FALSE(e.clocks.ok);
}

TEST(NetworkFastRows, ThePhaseColourIsCarriedOnFromTheSolve) {
    // At the solve the ambiguity and its colour are known in sum, each by itself to 5 mm: right after it a phase is as good
    // as the sum; an hour later the colour is another and only the ambiguity is left.
    const Scene s;
    SolveHandOver h = s.handOver();
    for (auto& station : h.sights)
        for (auto& [sat, g] : station) {
            const double v = 2.5e-5;
            g.cov.setConstant(v);
            for (Eigen::Index a = 0; a < g.cov.rows(); ++a)
                for (Eigen::Index b = 0; b < g.cov.rows(); ++b)
                    if ((g.ref[static_cast<std::size_t>(a)].kind == NetworkParamKind::PhaseColour)
                        != (g.ref[static_cast<std::size_t>(b)].kind == NetworkParamKind::PhaseColour))
                        g.cov(a, b) = -v;
            g.cov.diagonal().array() += 1e-8;
        }
    const auto sigma = [&](double age) { return s.solve(h, s.epoch(), age).clocks.sigma(0); };
    const double young = sigma(1.0), half_minute = sigma(30.0), old = sigma(3600.0);
    EXPECT_LT(young, half_minute);
    EXPECT_LT(half_minute, old);
    // Right after the solve a phase has its white noise only, 6 mm over sin e free of the ionosphere; an hour later the ambiguity's
    // 5 mm and the colour's 5 mm over sin e stand beside it.  Elevations of 20 to 75 degrees: a ratio of 0.65 to 0.76.
    EXPECT_GT(young, 0.65 * old);
    EXPECT_LT(young, 0.76 * old);
    // Its value at the solve decays with it: a colour of 8 mm on every phase of one satellite is taken off the rows.
    SolveHandOver with_colour = s.handOver();
    for (std::size_t i = 0; i < s.stations.size(); ++i) with_colour.local[i].at(phaseColourRef(gnss_test::satOf("G05"))).value = 0.008;
    const FastEpoch e = s.solve(with_colour, s.epoch(), 1.0);
    EXPECT_NEAR(clockOf(e, with_colour, "G05") - clockOf(e, with_colour, "G25"), 0.008 * std::exp(-1.0 / knobs().pc_tau_s), 3e-4);
}

TEST(NetworkFastRows, TheResultDoesNotDependOnTheThreads) {
    const Scene s(9);
    const SolveHandOver h = s.handOver();
    const std::vector<StationAssembly> rows = s.epoch({{"G05", 0.012}});
    const FastClockIndex index = fastClockIndex(h);
    const FastEpoch a = fastSolveEpoch(knobs(), s.stations, rows, s.places(), h, index, kT0 + 30.0, true, 1);
    const FastEpoch b = fastSolveEpoch(knobs(), s.stations, rows, s.places(), h, index, kT0 + 30.0, true, 4);
    for (Eigen::Index k = 0; k < a.clocks.change.size(); ++k) {
        EXPECT_EQ(a.clocks.change(k), b.clocks.change(k));
        EXPECT_EQ(a.clocks.sigma(k), b.clocks.sigma(k));
    }
}

TEST(NetworkFastSolveShadow, DifferencesAreBetweenSatellitesOfAConstellation) {
    std::map<SatId, double> a, b;
    const std::vector<std::string> sats{"G01", "G02", "G03", "E01", "E02", "E03", "E04", "R01"};
    for (std::size_t k = 0; k < sats.size(); ++k) {
        b[gnss_test::satOf(sats[k])] = 10.0 * static_cast<double>(k);
        a[gnss_test::satOf(sats[k])] = 10.0 * static_cast<double>(k) + (sats[k][0] == 'G' ? 0.5 : -2.0);   // a level of each constellation
    }
    a[gnss_test::satOf("G02")] += 0.004;
    a[gnss_test::satOf("E05")] = 1.0;   // in one set only
    const std::map<SatId, double> d = fastClockDifferences(a, b);
    EXPECT_EQ(d.size(), 7u);            // the constellation with one satellite has no difference
    EXPECT_NEAR(d.at(gnss_test::satOf("G02")), 0.004, 1e-12);
    EXPECT_NEAR(d.at(gnss_test::satOf("G01")), 0.0, 1e-12);
    EXPECT_NEAR(d.at(gnss_test::satOf("E03")), 0.0, 1e-12);
    EXPECT_EQ(d.count(gnss_test::satOf("E05")), 0u);
}
