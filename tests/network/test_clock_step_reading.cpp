/**
 * @file test_clock_step_reading.cpp
 * @brief From the stations' phases to a clock pivot's pinned value, through outages: each step is read over the span the
 *        clock's value stands for (passAClockStepReadStage, network/slip/PassASlipDrains.hpp; networkClockStepMove,
 *        network/solve/ClockStepMove.hpp).
 *
 * Ten stations with real detectors see six GPS and five Galileo satellites.  A step of a satellite's clock is in the
 * phases of every station from then on.  Each epoch runs the slip test's reading, the clocks' reading, the release stage
 * and the seam that moves the clocks.  G01 and E01 are the pivots, pinned at 0; unless a case says so, no station has
 * them as its reference.
 *
 * Covered:
 *   - a step of a pivot moves its pinned value by minus the step, and not the other pivot's;
 *   - three stations miss the epoch of the step: on their return their differences still hold it, and it is not read
 *     again; the slip test's own reading takes them in as before;
 *   - six miss it, and the four that stay are too few: the six tell it when they are back in one epoch, and not when they
 *     come one after another or after more than the anchor's longest gap; the run's end counts what is lost;
 *   - the same for a satellite that has taken the role meanwhile, and for an ordinary one, which the release then names;
 *   - four stations have the pivot as their reference and four as an ordinary satellite: read by all eight;
 *   - all but one miss it, and the lone station's epochs end before the clocks are reached: the same;
 *   - none of the stations of the epoch before is there: nothing is read, no step twice, and what the clock does then is
 *     read when they are back;
 *   - a constellation is missing at one epoch: what its own pivot did meanwhile and a step of the other pivot in the epoch
 *     of the return are both read;
 *   - a stop of the whole network: read across up to the anchor's longest gap, and not beyond it;
 *   - a run that does not apply the steps: the release takes the slip test's reading.
 */

#include <gtest/gtest.h>

#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "math/TimeUtils.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/slip/PassASlipDrains.hpp"
#include "network/slip/PassASlipScan.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/SatelliteStep.hpp"
#include "network/slip/SlipQc.hpp"
#include "network/solve/ClockAnchor.hpp"
#include "network/solve/ClockStepMove.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "slip/IfPhaseSlipDetector.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <Eigen/Dense>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

namespace fs = std::filesystem;

constexpr int    kStations = 10;
constexpr int    kWeek     = 2313;
constexpr double kTow0     = 261000.0;
constexpr double kTol      = 0.003;   ///< The scatter of the phases is up to 0.6 mm.

using Steps = std::map<std::string, double>;

/// Held clocks whose steps are read and applied, with the satellites' centring of the slip test.
const std::string kApplied =
    "    \"clock_temporal_anchor\": true,\n"
    "    \"carry_conditional_coupling\": true,\n"
    "    \"carry_coupling_time_update\": true,\n"
    "    \"shared_carry_full_cov\": true,\n"
    "    \"carry_coupling_exact_update\": true,\n"
    "    \"cycle_slip\": { \"if_phase_td\": true, \"if_phase_td_sat_centre\": \"satellite\" },\n";

/// The clocks stay held through a change of pivot.
const std::string kKeep =
    "    \"scoped_handover_response\": true,\n"
    "    \"handover_stransform\": true,\n"
    "    \"handover_stransform_dense\": true,\n"
    "    \"clock_anchor_datum_keep\": true,\n";

std::set<int> stationsFrom(int first, int last) {
    std::set<int> s;
    for (int i = first; i <= last; ++i) s.insert(i);
    return s;
}

/// The stations and the run's state, epoch by epoch.
struct Net {
    LogManager                      log_manager;
    GnssConfig                      cfg;
    std::shared_ptr<spdlog::logger> log{std::make_shared<spdlog::logger>("clock_step_reading_test",
                                                                          std::make_shared<spdlog::sinks::null_sink_mt>())};
    std::unique_ptr<NetworkTestRun> fx;
    SlipQcChannel                   qc;
    FlagRate                        fr;
    std::vector<std::vector<PppObservation>>       modeled{static_cast<std::size_t>(kStations)};
    std::vector<bool>                              present = std::vector<bool>(kStations, true);
    std::set<std::string>                          shared;
    std::set<std::pair<int, std::string>>          slipped;
    std::vector<std::map<std::string, DropReason>> drops{static_cast<std::size_t>(kStations)};
    std::set<int>                                  pivot_high;       ///< The stations that have G01 as their reference.
    Steps                                          clock;            ///< What each clock has done so far (m, in the range).
    int                                            e{0};             ///< The epochs so far.
    int                                            last_e{-1};       ///< The last one the network saw.
    bool                                           held{true};       ///< The clocks are held after the last epoch.
    std::map<std::string, SatelliteStepRead>       slip_test, clocks;   ///< The last epoch's two readings.

    /// @param tag  Names the configuration's file.
    /// @param keys The run's settings beyond the bed's.
    /// @param high The stations that have G01 as their reference from the first epoch on.
    explicit Net(const std::string& tag, const std::string& keys = kApplied, std::set<int> high = {})
        : pivot_high(std::move(high)) {
        const fs::path p = gnss_test::tempDir() / ("clock_step_reading_" + tag + ".json");
        {
            std::ofstream f(p);
            f << "{\n"
                 "  \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\", \"Galileo\" ],\n"
                 "    \"signal_priorities\": { \"GPS\": \"WC\", \"Galileo\": \"CQX\" } },\n"
                 "  \"network\": {\n"
                 "    \"clock_datum_station\": \"AAAA\",\n"
              << keys
              << "    \"stations\": [\n"
                 "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
                 "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
                 "    ]\n"
                 "  }\n"
                 "}\n";
        }
        EXPECT_TRUE(cfg.loadFromJson(p, log_manager)) << tag;
        std::error_code ec;
        fs::remove(p, ec);
        fx = std::make_unique<NetworkTestRun>(cfg, log);
        for (int i = 0; i < kStations; ++i) {
            fx->setup().stations.emplace_back();
            NetStation& st = fx->setup().stations.back();
            st.name    = "STA" + std::to_string(i);
            st.if_slip = std::make_unique<IfPhaseSlipDetector>(cfg, log_manager);
            st.if_slip->setDeferFlagging(true);
        }
        epoch();   // the first, after which the pivots are pinned
        net::ConstellationTable& cons = fx->ctx().entities.constellations;
        net::put(cons, System::GPS, &net::ConstellationState::cxu_pivot)     = {"G01", 0.0};
        net::put(cons, System::Galileo, &net::ConstellationState::cxu_pivot) = {"E01", 0.0};
        for (int k = 0; k < 11; ++k) epoch();   // the noise of a reading, from eleven earlier ones
        EXPECT_EQ(pinned(System::GPS), 0.0);
        EXPECT_EQ(pinned(System::Galileo), 0.0);
        EXPECT_EQ(counters().cta_step_move_followed, 0) << "none of the quiet readings is a step";
    }

    void pin(const std::string& sat) {
        net::put(fx->ctx().entities.constellations, System::GPS, &net::ConstellationState::cxu_pivot) = {sat, 0.0};
    }
    const ClockAnchorCounters& counters() { return fx->ctx().counters; }
    double pinned(System sys) {
        return net::get(fx->ctx().entities.constellations, sys, &net::ConstellationState::cxu_pivot)->second;
    }

    /// Station @p i's phases, without the constellation @p lost.  G02 or G03 stands highest, and E02.
    std::vector<PppObservation> observe(int i, char lost) const {
        static constexpr double w[8] = {0.0004, -0.0003, 0.0002, 0.0005, -0.0006, 0.0001, -0.0002, 0.0003};
        std::vector<PppObservation> out;
        int k = 0;
        for (const std::string sat : {"G01", "G02", "G03", "G04", "G05", "G06", "E01", "E02", "E03", "E04", "E05"}) {
            ++k;
            if (sat[0] == lost) continue;
            PppObservation o{};
            o.satellite = sat;
            o.system    = sat[0] == 'G' ? System::GPS : System::Galileo;
            o.time      = GnssTime{kWeek, kTow0 + 30.0 * e};
            o.elevation = sat == "G01" && pivot_high.count(i) ? 88.0
                        : sat == "E02" || sat == (i % 2 ? "G02" : "G03") ? 80.0 : 30.0 + 3.0 * k;
            o.los       = Eigen::Vector3d(0.0, 0.0, 1.0);
            o.sat_pos   = Eigen::Vector3d::Zero();
            o.rx_pos_linearization = Eigen::Vector3d::Zero();
            const auto   it = clock.find(sat);
            const double v  = 0.05 * k + w[(3 * e + k + 5 * i) % 8] + (it == clock.end() ? 0.0 : it->second);
            for (const std::string sig : {"L1C", sat[0] == 'G' ? "L2W" : "L5Q"}) {
                o.modeled[sig]  = 0.0;
                o.observed[sig] = v;
            }
            out.push_back(std::move(o));
        }
        return out;
    }

    /// One epoch.
    /// @param steps What the clocks do since the epoch before.
    /// @param away  The stations that miss the epoch.
    /// @param lost  The constellation that no station sees.
    /// @param ends_before_the_clocks The epoch ends early, as one with a single station does.
    void epoch(const Steps& steps = {}, const std::set<int>& away = {}, char lost = ' ', bool ends_before_the_clocks = false) {
        for (const auto& [sat, m] : steps) clock[sat] += m;
        NetworkEpoch& ep = fx->newEpoch(GnssTime{kWeek, kTow0 + 30.0 * e});
        const double  now_s = TimeUtils::continuousGpsSeconds(ep.se.time);
        const double  dt = 30.0 * (last_e < 0 ? 1 : e - last_e);   // from the last epoch the network saw, as in the engine
        last_e   = e;
        ep.clock = EpochClock{dt, now_s, true};
        for (const char* sat : {"G01", "G02", "G03", "G04", "G05", "G06", "E01", "E02", "E03", "E04", "E05"}) {
            ClockAnchorSat& st = fx->ctx().carry.clk_anchor.sat[sat];
            st.anchored = held;
            st.t_last   = now_s - dt;
        }
        std::vector<NetStation>& stations = fx->setup().stations;
        PassABuffers pa(stations.size());
        for (int i = 0; i < kStations; ++i) {
            const std::size_t ui = static_cast<std::size_t>(i);
            present[ui] = away.count(i) == 0;
            if (!present[ui]) continue;
            stations[ui].if_slip->setEpochStamp(now_s);
            pa.sta_if_resets[ui] = stations[ui].if_slip->detect(observe(i, lost));
        }
        const PassAView v{ep.se, fx->ctx(), fx->traces(), cfg, log, dt, now_s, /*carry_warm=*/true, stations, modeled,
                          present, shared, slipped, qc, ep.events.slip, kStations, false, 1, false, false, false, false,
                          fx->ctx().entities.arcs, fr, nullptr, /*i_lo=*/0, pa, false, drops};
        const SatelliteStepEpoch steps_seen = passASatelliteStepStage(v, {});
        slip_test = satelliteStepReads(steps_seen);
        clocks    = passAClockStepReadStage(v, steps_seen, {});
        passAClockStepReleaseStage(v, clocks);
        if (!ends_before_the_clocks) networkClockStepMove(fx->run(), ep);
        ++e;
    }
};

}  // namespace

TEST(ClockStepReading, AStepOfAPivotMovesItsPinnedValue) {
    Net n("plain");
    n.epoch({{"G01", 0.50}});
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    EXPECT_EQ(n.pinned(System::Galileo), 0.0);
    n.epoch();
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    EXPECT_EQ(n.counters().cta_step_move_read, 2 * 13) << "two pivots, every epoch but the first";
    EXPECT_EQ(n.counters().cta_step_move_unread + n.counters().cta_step_move_lost, 0);
}

/// The three that were away bring the step again in their differences; the clocks are read from the others.
TEST(ClockStepReading, StationsBackFromAnAbsenceDoNotBringAStepAgain) {
    Net n("three_away");
    n.epoch({{"G01", 0.50}}, stationsFrom(7, 9));
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    n.epoch();
    EXPECT_EQ(n.clocks.at("G01").n, 7);
    EXPECT_NEAR(n.clocks.at("G01").step_m, 0.0, kTol);
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    EXPECT_EQ(n.slip_test.at("G01").n, kStations) << "the slip test reads every station's difference, whatever its span";
    n.epoch();
    EXPECT_EQ(n.clocks.at("G01").n, kStations);
}

/// Four stations are too few to read the step in its epoch.  The six that were away since the pivot's last reading tell it.
TEST(ClockStepReading, AStepNotReadInItsEpochIsReadWhenEnoughStationsAreBack) {
    Net n("six_away");
    n.epoch({}, stationsFrom(4, 9));
    n.epoch({{"G01", 0.50}}, stationsFrom(4, 9));
    EXPECT_EQ(n.pinned(System::GPS), 0.0);
    n.epoch();
    EXPECT_EQ(n.clocks.at("G01").n, 6);
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    n.epoch();
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    EXPECT_EQ(n.counters().cta_step_move_unread, 2 * 2) << "both pivots, two epochs";
    EXPECT_EQ(n.counters().cta_step_move_lost, 0);
}

/// The six come back three by three: a station's differences run from the pivot's last reading in its own first epoch only,
/// and neither three tell the step.  The pivot is read on, and the loss is counted.
TEST(ClockStepReading, StationsThatComeBackOneAfterAnotherDoNotTellIt) {
    Net n("three_by_three");
    n.epoch({{"G01", 0.50}}, stationsFrom(4, 9));
    n.epoch({}, stationsFrom(7, 9));
    EXPECT_EQ(n.clocks.count("G01"), 0u) << "four stations of one span and three of another";
    n.epoch();
    EXPECT_EQ(n.clocks.at("G01").n, 7);
    EXPECT_EQ(n.pinned(System::GPS), 0.0);
    EXPECT_EQ(n.counters().cta_step_move_lost, 2) << "both pivots were not read twice and are read on";
}

/// Six stations are away for longer than the clocks are held without news, and come back with their phases a cycle off on
/// both bands, as a wind-up count that starts anew leaves them: nothing is moved.
TEST(ClockStepReading, APartialOutageBeyondTheAnchorsGapTellsNothing) {
    Net n("long_outage", kApplied + "    \"clock_anchor_max_gap_s\": 120.0,\n");
    for (int k = 0; k < 4; ++k) n.epoch({}, stationsFrom(4, 9));
    n.epoch({{"G01", 0.107}});
    EXPECT_EQ(n.clocks.count("G01"), 0u);
    EXPECT_EQ(n.pinned(System::GPS), 0.0);
    n.epoch({{"G01", 0.50}});
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol) << "read on from the epoch before";
}

/// G04 takes the role while too few stations are there to read it, and steps in the next epoch.  Its pinned value stands
/// for its clock at its own last reading, from where the six that come back tell the step.
TEST(ClockStepReading, ASatelliteThatTookTheRoleInTheOutageIsReadFromItsOwnLastReading) {
    for (const bool held : {true, false}) {   // through the change, by network.clock_anchor_datum_keep
        Net n("new_role", kApplied + (held ? kKeep : std::string{}));
        n.epoch({}, stationsFrom(4, 9));
        n.pin("G04");
        n.held = held;
        n.epoch({{"G04", 0.06}}, stationsFrom(4, 9));
        n.epoch();
        EXPECT_NEAR(n.pinned(System::GPS), held ? -0.06 : 0.0, held ? kTol : 0.0) << "clocks that were loose have taken it";
    }
}

/// An ordinary satellite steps by 6 cm in the epoch in which six stations are away.  On their return the release names it.
TEST(ClockStepReading, TheReleaseNamesAStepOfTheOutageAtTheReturn) {
    Net n("release", kApplied + "    \"clock_anchor_step_release\": true,\n");
    ASSERT_TRUE(n.fx->ctx().knobs.cta_step_move);
    n.epoch({{"G05", 0.06}}, stationsFrom(4, 9));
    EXPECT_EQ(n.fx->ep().events.slip.sat_clock_step.count("G05"), 0u);
    n.epoch();
    ASSERT_EQ(n.fx->ep().events.slip.sat_clock_step.count("G05"), 1u);
    EXPECT_NEAR(n.fx->ep().events.slip.sat_clock_step.at("G05"), 0.06, kTol);
}

/// Four stations have G01 as their reference and four as an ordinary satellite: neither kind alone is enough.
TEST(ClockStepReading, StationsOfBothKindsReadAPivotTogether) {
    Net n("both_kinds", kApplied, stationsFrom(0, 3));
    n.epoch({}, {8, 9});
    EXPECT_EQ(n.clocks.at("G01").n, 8);
    EXPECT_EQ(n.slip_test.count("G01"), 0u) << "the slip test counts the kinds apart, as before";
    n.epoch({{"G01", 0.50}}, {8, 9});
    EXPECT_NEAR(n.clocks.at("G01").step_m, 0.50, kTol);
    EXPECT_DOUBLE_EQ(n.clocks.at("G01").share, 1.0);
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    n.epoch({}, {8, 9});
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
}

/// If the six never come back, the pivot is read on by the stations there are, and the step is lost.
TEST(ClockStepReading, WithoutThemThePivotIsReadOnFromThere) {
    Net n("never_back");
    n.epoch({{"G01", 0.50}}, stationsFrom(4, 9));
    n.epoch({}, stationsFrom(5, 9));   // station 4 is back alone: five are there, four of them since the epoch before
    EXPECT_EQ(n.pinned(System::GPS), 0.0);
    n.epoch({{"G01", 0.30}}, stationsFrom(5, 9));
    EXPECT_NEAR(n.pinned(System::GPS), -0.30, kTol);
}

/// A station alone in an epoch: its epochs do not reach the clocks, and do not count as the ones before.
TEST(ClockStepReading, ALoneStationsEpochsDoNotHideTheStep) {
    Net n("lone");
    n.epoch({{"G01", 0.50}}, stationsFrom(1, 9), ' ', /*ends_before_the_clocks=*/true);
    n.epoch({}, stationsFrom(1, 9), ' ', true);
    EXPECT_EQ(n.pinned(System::GPS), 0.0);
    n.epoch();
    EXPECT_EQ(n.clocks.at("G01").n, 9);
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
}

/// Half of the network reads the step; in the next epoch only the other half is there, whose differences hold it too.
TEST(ClockStepReading, WithNoStationOfTheEpochBeforeNothingIsReadTwice) {
    Net n("halves");
    n.epoch({{"G01", 0.50}}, stationsFrom(5, 9));
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    n.epoch({{"G01", 0.20}}, stationsFrom(0, 4));
    EXPECT_TRUE(n.clocks.empty());
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    n.epoch();   // the first half saw the pivot last when it was read last
    EXPECT_NEAR(n.pinned(System::GPS), -0.70, kTol);
}

/// Galileo is missing at one epoch, in which its pivot steps; the GPS pivot steps when it is back.
TEST(ClockStepReading, AMissingConstellationHidesNeitherItsOwnStepNorAnothers) {
    Net n("constellation");
    n.epoch({{"E01", -0.40}}, {}, /*lost=*/'E');
    EXPECT_EQ(n.pinned(System::Galileo), 0.0);
    n.epoch({{"G01", 0.50}});
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    EXPECT_NEAR(n.pinned(System::Galileo), 0.40, kTol);
    n.epoch();
    EXPECT_NEAR(n.pinned(System::GPS), -0.50, kTol);
    EXPECT_NEAR(n.pinned(System::Galileo), 0.40, kTol);
}

/// As in the engine, the stash after an epoch without Galileo leaves no record of a pivot that stood at 0.  Back without a step
/// there is still none until the stash writes it; after a step the record is back with the value the step gives it.
TEST(ClockStepReading, AConstellationThatWasAwayHasNoRecordUntilItsPivotSteps) {
    for (const double step : {0.0, -0.40}) {
        Net n("away_record");
        net::ConstellationTable& cons = n.fx->ctx().entities.constellations;
        n.epoch({{"E01", step}}, {}, /*lost=*/'E');
        dropStashedClockPivots(cons, {"G01", "G02"}, /*keep_absent=*/true);
        ASSERT_EQ(net::get(cons, System::Galileo, &net::ConstellationState::cxu_pivot), nullptr);
        n.epoch();
        const auto* back = net::get(cons, System::Galileo, &net::ConstellationState::cxu_pivot);
        EXPECT_EQ(back != nullptr, step != 0.0);
        if (back != nullptr) {
            EXPECT_EQ(back->first, "E01");
            EXPECT_NEAR(back->second, 0.40, kTol);
        }
    }
}

/// The whole network stops and the pivot's phases come back 0.107 m off, a cycle of wind-up on both bands or a step of the
/// clock.  While the clocks are held through the stop it is the clock's; after a longer one they have been let go, and
/// nothing is moved.  The next step is read as ever.
TEST(ClockStepReading, AcrossAStopNothingIsReadBeyondTheAnchorsGap) {
    for (const int missed : {3, 4}) {   // 120 s and 150 s from epoch to epoch
        Net n("stop", kApplied + "    \"clock_anchor_max_gap_s\": 120.0,\n");
        std::map<std::string, std::vector<double>> sizes;   // the satellites' earlier readings
        for (const auto& [sat, seen] : n.fx->ep().events.slip.sat_step_seen)
            sizes[sat] = *net::getSat(n.fx->ctx().entities.sats, sat, &net::SatelliteState::clock_step_sizes);
        n.e += missed;
        n.epoch({{"G01", 0.107}});
        if (missed == 3) {
            int larger = 0;
            for (const auto& [sat, seen] : n.fx->ep().events.slip.sat_step_seen) {
                const SatelliteStepRead& r = n.clocks.at(sat);
                EXPECT_DOUBLE_EQ(seen.noise.size_m, clockStepNoise(sizes.at(sat), r.se_m, r.se_free, 4.0).size_m)
                    << sat << ": four epochs of the clock's own steps, though this one covers them all";
                if (seen.noise.size_m > 1.3 * clockStepNoise(sizes.at(sat), r.se_m, r.se_free, 1.0).size_m) ++larger;
            }
            EXPECT_GT(larger, 0);
        }
        EXPECT_NEAR(n.pinned(System::GPS), missed == 3 ? -0.107 : 0.0, missed == 3 ? kTol : 0.0) << missed;
        EXPECT_EQ(n.clocks.empty(), missed == 4);
        const double before = n.pinned(System::GPS);
        n.epoch({{"G01", 0.50}});
        EXPECT_NEAR(n.pinned(System::GPS), before - 0.50, kTol) << missed;
    }
}

/// In a run that does not apply the steps (here one with a snapshot) the release takes the slip test's reading.
TEST(ClockStepReading, WhereStepsAreNotAppliedTheReleaseTakesTheSlipTestsReading) {
    Net n("not_applied", kApplied + "    \"clock_anchor_step_release\": true,\n"
                                    "    \"state_snapshot_path\": \"clock_step_reading_snapshot.txt\",\n");
    ASSERT_FALSE(n.fx->ctx().knobs.cta_step_move);
    n.epoch({{"G01", 0.50}}, stationsFrom(7, 9));
    ASSERT_EQ(n.fx->ep().events.slip.sat_clock_step.count("G01"), 1u);
    EXPECT_NEAR(n.fx->ep().events.slip.sat_clock_step.at("G01"), 0.50, kTol);
    n.epoch();
    EXPECT_EQ(n.clocks.at("G01").n, kStations);
    EXPECT_TRUE(n.fx->ep().events.slip.sat_step_seen.empty());
    EXPECT_EQ(n.pinned(System::GPS), 0.0);
}
