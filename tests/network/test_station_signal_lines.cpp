/**
 * @file test_station_signal_lines.cpp
 * @brief The lines a station's model writes on its choice of signals: taken by the caller, logged in station order.
 *
 * The network models its stations in a parallel loop.  A model that logged there would write in the threads' order
 * and without a time, and two runs of one program would print two different logs.  The model therefore hands its
 * lines to a caller that asks for them, and the scan logs them after its loop.
 *
 * Covered here:
 *   (a) with a list the model writes its lines into it and none into the main log; without one the same lines, word
 *       for word, go to the main log;
 *   (b) a second epoch decides nothing and adds no line; after a resume that restores the choice, the first epoch's
 *       comparison with it (one line a constellation) goes the same way;
 *   (c) the scan itself, twenty-four stations on four threads: nothing is logged inside its loop, and the stage after
 *       it logs the stations in their order, each station's lines in the order its model wrote them; one thread gives
 *       the same log;
 *   (d) the slots below the first scanned station are not read.
 */
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"

#include "common/GnssTypes.hpp"
#include "common/PppObservation.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "model/PppModel.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/slip/PassASlipScan.hpp"
#include "network/slip/RawObservables.hpp"
#include "network/slip/SlipQc.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"

#include <gtest/gtest.h>
#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

/// Two constellations, so a model writes four lines at its first epoch.
std::string configText() {
    return R"({
        "processing": {
            "mode": "ppp-rtk-network",
            "active_systems": ["GPS", "Galileo"],
            "signal_priorities": {
                "GPS": ["C1C", "C1W", "C2W", "L1C", "L1W", "L2W"],
                "Galileo": ["C1C", "C5Q", "L1C", "L5Q"]
            }
        },
        "network": {
            "clock_datum_station": "AAAA",
            "stations": [
                { "name": "AAAA", "position_ecef": [ -2493304.99, -4655214.79, 3565497.67 ] },
                { "name": "BBBB", "position_ecef": [ -2281621.75, -1453585.08, 5756964.89 ] }
            ]
        }
    })";
}

std::string stationName(int i) { return (i < 10 ? "S0" : "S") + std::to_string(i); }

/// @p n_gps GPS and four Galileo satellites on two bands each (the values are placeholders: only presence counts).
std::vector<RinexObservation> observations(int n_gps) {
    std::vector<RinexObservation> out;
    const auto add = [&](const std::string& id, System system, const std::vector<std::string>& signals) {
        RinexObservation o;
        o.satellite = id;
        o.system = system;
        o.time = GnssTime{2444, 367200.0};
        double value = 2.0e7;
        for (const std::string& s : signals) o.measurements[s] = (value += 1.0);
        out.push_back(o);
    };
    for (int k = 1; k <= n_gps; ++k)
        add((k < 10 ? "G0" : "G") + std::to_string(k), System::GPS, {"C1C", "L1C", "C2W", "L2W"});
    for (int k = 1; k <= 4; ++k) add("E0" + std::to_string(k), System::Galileo, {"C1C", "L1C", "C5Q", "L5Q"});
    return out;
}

/// @p n stations with a model each, all on one log manager as in the network, and what reaches the main log.  Every
/// station stands at a zero position: its model chooses the signals and then refuses every satellite, before the
/// geometry reads a product.
struct Net {
    std::ostringstream                             text;   ///< The main log without the prefix (outlives the logger).
    LogManager                                     manager;
    GnssConfig                                     config;
    std::unique_ptr<ProductParser>                 products;
    std::unique_ptr<RinexParser>                   rinex;
    std::shared_ptr<spdlog::logger>                log;
    std::unique_ptr<NetworkTestRun>                fx;
    std::vector<std::vector<PppObservation>>       modeled;
    std::vector<bool>                              present;
    std::set<std::string>                          shared;
    std::set<std::pair<int, std::string>>          slipped;
    SlipQcChannel                                  qc;
    EpochEvents                                    events;
    FlagRate                                       fr;
    std::vector<std::map<std::string, DropReason>> drops;

    explicit Net(int n) : modeled(static_cast<std::size_t>(n)), present(static_cast<std::size_t>(n), false) {
        const std::filesystem::path path = gnss_test::tempPath("station_signal_lines.json");
        {
            std::ofstream out(path);
            out << configText();
        }
        // Only the names this harness creates are dropped (never drop_all()): another live object may hold the others.
        dropNames();
        manager.initialize(gnss_test::tempPath("logs"), LogLevel::Info);
        EXPECT_TRUE(config.loadFromJson(path, manager));
        products = std::make_unique<ProductParser>(config, manager);
        rinex = std::make_unique<RinexParser>(config, manager, *products);
        log = manager.getLogger("main_log");
        auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(text);
        sink->set_pattern("%v");
        log->sinks().push_back(sink);
        fx = std::make_unique<NetworkTestRun>(config, log);
        for (int i = 0; i < n; ++i) {
            fx->setup().stations.emplace_back();
            NetStation& st = fx->setup().stations.back();
            st.name = stationName(i);
            st.model = std::make_unique<PppModel>(config, *products, manager, *rinex);
            st.model->setCanonicalTraceLabel(st.name);
            st.pstate.position.setZero();
        }
        // As the network's setup does: the loggers the parallel loop touches exist before it.
        for (const char* name : {"ppp_model", "geometry"}) (void)manager.getLogger(name);
    }
    ~Net() { dropNames(); }
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;

    static void dropNames() {
        for (const char* name : {"gnss_processor", "gnss_config", "main_log", "ppp_model", "geometry"})
            spdlog::drop(name);
    }

    /// One epoch of station @p i's model alone.
    void model(int i, int n_gps, std::vector<std::string>* notes) {
        NetStation& st = fx->setup().stations[static_cast<std::size_t>(i)];
        std::vector<PppObservation> rows;
        st.model->computeModels(observations(n_gps), st.pstate, rows, nullptr, notes);
        EXPECT_TRUE(rows.empty()) << "the epoch modelled a row; the harness's premise broke";
    }

    /// One epoch of the scan and its stage, station i with 5 + i % 6 GPS satellites.
    /// @param threads The threads of the scan's loop (1: serial).
    /// @param first   The first scanned station.
    /// @return The lines on the choice of signals that were logged before the stage.
    std::size_t scan(int threads, int first = 0) {
        NetworkEpoch& ep = fx->newEpoch(GnssTime{2444, 367200.0});
        std::vector<NetStation>& stations = fx->setup().stations;
        const int n = static_cast<int>(stations.size());
        for (int i = 0; i < n; ++i)
            fx->se().by_station[stations[static_cast<std::size_t>(i)].name] = observations(5 + i % 6);
        PassABuffers pa(stations.size());
        const PassAView v{ep.se, fx->ctx(), fx->traces(), config, log, 30.0, 0.0, /*carry_warm=*/false, stations, modeled,
                          present, shared, slipped, qc, events.slip, n, /*parallel_on=*/threads > 1, threads,
                          /*phase_datum_prioritized=*/true, /*carry_invariant=*/false, false, false,
                          fx->ctx().entities.arcs, fr, nullptr, /*i_lo=*/first, pa, /*sid_screens=*/false, drops};
        // The scan's own order (Application::networkPassASlipScan_).
        passAScanStations(v);
        const std::size_t inside = logged().size();
        passALogSignalNotes(v);
        passAFoldPresent(v);
        return inside;
    }

    /// The main log's lines on the choice of signals.
    std::vector<std::string> logged() const {
        std::vector<std::string> out;
        std::istringstream in(text.str());
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("Canonical ", 0) == 0) out.push_back(line);
        }
        return out;
    }
};

/// How line @p k of a log over stations @p first and on begins: four lines a station, GPS before Galileo.
std::string beginning(std::size_t k, int first = 0) {
    return std::string(k % 2 == 0 ? "Canonical signals decided for " : "Canonical latch for ")
         + (k % 4 < 2 ? "GPS" : "Galileo") + " station '" + stationName(first + static_cast<int>(k / 4)) + "' (";
}

}  // namespace

// (a) one text, two ways out
TEST(StationSignalLines, TheCallersListAndTheMainLogGetTheSameLines) {
    Net net(2);
    std::vector<std::string> notes;
    net.model(0, 7, &notes);
    ASSERT_EQ(notes.size(), 4u);
    for (std::size_t k = 0; k < notes.size(); ++k) EXPECT_EQ(notes[k].rfind(beginning(k), 0), 0u) << notes[k];
    EXPECT_NE(notes[0].find("(7 sats this epoch)"), std::string::npos) << notes[0];
    EXPECT_TRUE(net.logged().empty()) << "a line was handed over and logged as well";

    // The same epoch at another station without a list: the same words but for the station's name.
    net.model(1, 7, nullptr);
    std::vector<std::string> expected = notes;
    for (std::string& line : expected) line.replace(line.find("'S00'"), 5, "'S01'");
    EXPECT_EQ(net.logged(), expected);
}

// (b) the choice is made once
TEST(StationSignalLines, ASecondEpochAddsNoLine) {
    Net net(1);
    std::vector<std::string> notes;
    net.model(0, 5, &notes);
    ASSERT_EQ(notes.size(), 4u);
    net.model(0, 8, &notes);
    EXPECT_EQ(notes.size(), 4u);
}

TEST(StationSignalLines, TheComparisonWithARestoredChoiceGoesTheSameWay) {
    Net net(2);
    std::vector<std::string> notes;
    net.model(0, 6, &notes);
    std::vector<NetStation>& stations = net.fx->setup().stations;
    ASSERT_EQ(stations[1].model->restoreCanonicalSignals(stations[0].model->exportCanonicalSignals()), 8u);
    const std::vector<std::string> before = net.logged();   // the restore writes its own lines, on the main thread

    notes.clear();
    net.model(1, 6, &notes);
    ASSERT_EQ(notes.size(), 2u);
    EXPECT_EQ(notes[0].rfind("Canonical signals audited for GPS station 'S01' (", 0), 0u) << notes[0];
    EXPECT_EQ(notes[1].rfind("Canonical signals audited for Galileo station 'S01' (", 0), 0u) << notes[1];
    EXPECT_EQ(net.logged(), before) << "the comparison was logged inside the model";
}

// (c) the order of the log is the stations', whatever thread models which station first
TEST(StationSignalLines, TheScanLogsItsStationsInTheirOrder) {
    constexpr int kStations = 24;
    std::vector<std::string> parallel;
    {
        Net net(kStations);
        EXPECT_EQ(net.scan(/*threads=*/4), 0u) << "a line was logged inside the loop";
        parallel = net.logged();
        ASSERT_EQ(parallel.size(), static_cast<std::size_t>(4 * kStations));
        for (std::size_t k = 0; k < parallel.size(); ++k)
            EXPECT_EQ(parallel[k].rfind(beginning(k), 0), 0u) << "line " << k << ": " << parallel[k];
        EXPECT_EQ(net.scan(4), static_cast<std::size_t>(4 * kStations)) << "the second epoch logged inside the loop";
        EXPECT_EQ(net.logged(), parallel) << "the second epoch added a line";
    }
    Net serial(kStations);
    EXPECT_EQ(serial.scan(/*threads=*/1), 0u);
    EXPECT_EQ(serial.logged(), parallel);
}

// (d) on the legacy datum the scan begins at the second station
TEST(StationSignalLines, TheSlotsBelowTheFirstScannedStationAreNotRead) {
    Net net(3);
    EXPECT_EQ(net.scan(/*threads=*/1, /*first=*/1), 0u);
    const std::vector<std::string> lines = net.logged();
    ASSERT_EQ(lines.size(), 8u);
    for (std::size_t k = 0; k < lines.size(); ++k)
        EXPECT_EQ(lines[k].rfind(beginning(k, 1), 0), 0u) << "line " << k << ": " << lines[k];
}
