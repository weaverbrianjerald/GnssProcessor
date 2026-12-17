/**
 * @file test_network_regional_wire.cpp
 * @brief The regional pair on the wire (card RGW): the W record and its tokens, the seed's table filled from product
 *        records against the file reader, the filler's events (re-anchor marks, withheld epochs, a posture change),
 *        the counters at both edges, the station events and the loader.
 *
 * Cases:
 *  - the W record round-trips, its text is the trace's text of the same numbers, and the tokens zwd=1 and tropo= are
 *    read back;
 *  - with the key off the header carries no token and no W or K line; the key's header is the off header plus exactly
 *    those; with both regional keys the K line names the L and W records;
 *  - the seed's table from the records equals NetworkZwdFile::read on the traces of the same values, double for
 *    double (stations, frame, every epoch's rows), the user's own station and a sigma of 0 left out alike;
 *  - the table grown record by record equals the whole table at every epoch read so far;
 *  - the filler marks re-anchors by cause (R, a code counter step but not its first value, E datum_changed scoped to
 *    the constellations it names) and keeps the withheld epochs of the heartbeats;
 *  - a posture change stops the W records from its epoch on and is counted;
 *  - the pair ends at a K block that differs from the first (a station moved by more than 1 m, gone or new) or at an S
 *    posture that differs (liono, zwd, tropo): no L or W row from that record on, one event naming what differed; a
 *    repeated K block, a move under 1 m and S re-broadcasts that change only the reference, the pivots or other
 *    fields keep it;
 *  - the seed's wire source refuses a product without zwd=1, without K, or without W;
 *  - the re-anchor counter counts a mark at an active correction, and whether the correction was left active;
 *  - the station events count absences, returns, entries, departures and stations never present;
 *  - the tropo token parses into its three fields and refuses other shapes;
 *  - the loader takes network.closed_loop.zwd_prior_source "wire" without zwd_prior_logs, refuses it in a network file
 *    whose network.emit_zwd is off, still needs the logs for "file", refuses any other source, and reads
 *    network.emit_zwd.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "config/UserZwdPriorConfig.hpp"
#include "logging/LogManager.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/NetworkRegionalWire.hpp"
#include "realtime/NetworkZwdPrior.hpp"
#include "network/ConfigLoadCapture.hpp"
#include "support/TestTempDir.hpp"

#include <fmt/format.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

constexpr int kWeek = 2420;
const std::vector<double> kTows = { 97200.0, 97230.0, 97260.0 };

/// Ten stations around 44.5 N, 122.5 W, nine-character names as the network writes them.
const std::vector<std::pair<std::string, std::array<double, 3>>>& tenStations() {
    static const std::vector<std::pair<std::string, std::array<double, 3>>> s = {
        { "S0100XXX0", { -2448355.876412, -3843148.906833, 4447958.280719 } },
        { "S0200XXX0", { -2421219.052211, -3856503.008944, 4451801.477133 } },
        { "S0300XXX0", { -2461896.516422, -3817888.022311, 4462262.685977 } },
        { "S0400XXX0", { -2453366.350633, -3869780.271988, 4423640.951166 } },
        { "S0500XXX0", { -2489689.286844, -3833147.991055, 4433645.729344 } },
        { "S0600XXX0", { -2395610.764355, -3843832.192622, 4476947.090711 } },
        { "S0700XXX0", { -2437924.893366, -3808255.554933, 4483602.878399 } },
        { "S0800XXX0", { -2403447.188377, -3884916.286944, 4438233.059388 } },
        { "S0900XXX0", { -2485422.665388, -3789957.968455, 4472874.529577 } },
        { "S1000XXX0", { -2422282.201699, -3839407.965266, 4466166.297855 } },
    };
    return s;
}

/// A wet delay and its sigma with more digits than either text keeps; station 3 has sigma 0 at epoch 1.
double zwdOf(int e, int s) { return 0.08 + 0.0041234567 * s + 0.000317 * e; }
double sdOf(int e, int s) { return (e == 1 && s == 3) ? 0.0 : 0.0051234567 + 0.0001 * s + 0.00002 * e; }
/// Station 7 has no row at epoch 1 (an absence and a return).
bool rowOf(int e, int s) { return !(e == 1 && s == 7); }

fs::path freshDir(const std::string& tag) {
    const fs::path dir = gnss_test::tempDir() / ("regional_wire_test_" + tag);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

std::vector<std::string> linesOf(const fs::path& path) {
    std::vector<std::string> out;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) out.push_back(line);
    return out;
}

SbasisContract contractOf(bool link_iono, bool zwd, const std::string& tropo = "gpt3/nmf/off") {
    SbasisContract c;
    c.decl.reference_receiver_id = "S0100XXX0";
    c.decl.clock_pivot_sat["G"] = "G01";
    c.link_iono = link_iono;
    c.zwd = zwd;
    if (zwd) c.tropo = tropo;
    c.present = true;
    return c;
}

/// The traces of the grid as the network writes them (network_stations.csv, network_zwd.csv).
void writeTraces(const fs::path& dir) {
    std::ofstream st(dir / "network_stations.csv");
    std::ofstream zw(dir / "network_zwd.csv");
    st << "station,role,ecef_x,ecef_y,ecef_z\n";
    for (const auto& [name, p] : tenStations())
        st << fmt::format("{},network,{:.4f},{:.4f},{:.4f}\n", name, p[0], p[1], p[2]);
    zw << "week,tow,station,zwd_m,std_m,carried\n";
    for (std::size_t e = 0; e < kTows.size(); ++e)
        for (std::size_t s = 0; s < tenStations().size(); ++s) {
            const int ie = static_cast<int>(e), is = static_cast<int>(s);
            if (!rowOf(ie, is)) continue;
            zw << fmt::format("{},{:.3f},{},{:.6f},{:.6e},{}\n", kWeek, kTows[e], tenStations()[s].first,
                              zwdOf(ie, is), sdOf(ie, is), 0);
        }
}

/// The product of the grid: each epoch's E line, its K records (first epoch) and its W records.
void writeProduct(const fs::path& path, const SbasisContract& contract) {
    NetworkProductWriter w(path.string(), contract);
    ASSERT_TRUE(w.good());
    for (std::size_t e = 0; e < kTows.size(); ++e) {
        NetworkSolutionEpoch sol;
        sol.epoch_time = GnssTime{ kWeek, kTows[e] };
        w.write(sol);
        std::vector<NetworkProductSite> sites;
        if (e == 0)
            for (const auto& [name, p] : tenStations()) sites.push_back({ name, p });
        w.writeLinkIono(sites, {});
        std::vector<NetworkProductZwd> rows;
        for (std::size_t s = 0; s < tenStations().size(); ++s) {
            const int ie = static_cast<int>(e), is = static_cast<int>(s);
            if (rowOf(ie, is)) rows.push_back({ tenStations()[s].first, zwdOf(ie, is), sdOf(ie, is) });
        }
        w.writeZwd(rows);
    }
}

double secondsOf(std::size_t e) { return kWeek * 604800.0 + kTows[e]; }

/// Every epoch of two tables equal, value for value (station index, zwd, sigma), up to @p upto (excluded).
void expectSameRows(const NetworkZwdFile& a, const NetworkZwdFile& b, double upto) {
    const auto ea = a.epochsBetween(0.0, upto);
    const auto eb = b.epochsBetween(0.0, upto);
    ASSERT_EQ(ea.size(), eb.size());
    for (std::size_t k = 0; k < ea.size(); ++k) {
        EXPECT_EQ(ea[k].first, eb[k].first);
        ASSERT_EQ(ea[k].second->size(), eb[k].second->size());
        for (std::size_t i = 0; i < ea[k].second->size(); ++i) {
            EXPECT_EQ((*ea[k].second)[i].station, (*eb[k].second)[i].station);
            EXPECT_EQ((*ea[k].second)[i].zwd_m, (*eb[k].second)[i].zwd_m);
            EXPECT_EQ((*ea[k].second)[i].sigma_m, (*eb[k].second)[i].sigma_m);
        }
    }
}

}  // namespace

TEST(NetworkRegionalWire, TheWRecordRoundTripsAtTheTracesText) {
    const fs::path dir = freshDir("roundtrip");
    const fs::path path = dir / "products.txt";
    writeProduct(path, contractOf(false, true));
    SbasisContract c;
    bool ok = false;
    const auto records = NetworkProductReader::read(path.string(), &c, &ok);
    ASSERT_TRUE(ok);
    EXPECT_TRUE(c.zwd);
    EXPECT_EQ(c.tropo, "gpt3/nmf/off");
    EXPECT_TRUE(c.decl.clock_pivot_sat.count("G"));
    EXPECT_EQ(c.decl.clock_pivot_sat.size(), 1u);   // the posture token is not a pivot entry
    ASSERT_EQ(records.size(), kTows.size());
    EXPECT_EQ(records[0].link_sites.size(), tenStations().size());
    ASSERT_EQ(records[2].zwd.size(), tenStations().size());
    const NetworkProductZwd& w = records[2].zwd[4];
    EXPECT_EQ(w.station, tenStations()[4].first);
    EXPECT_EQ(w.zwd_m, std::stod(fmt::format("{:.6f}", zwdOf(2, 4))));
    EXPECT_EQ(w.std_m, std::stod(fmt::format("{:.6e}", sdOf(2, 4))));
    // The W line is the trace's station, zwd_m and std_m fields of the same numbers.
    bool found = false;
    for (const std::string& line : linesOf(path))
        if (line.rfind("W," + tenStations()[4].first + ",", 0) == 0) {
            EXPECT_EQ(line, fmt::format("W,{},{:.6f},{:.6e}", tenStations()[4].first, zwdOf(0, 4), sdOf(0, 4)));
            found = true;
            break;
        }
    EXPECT_TRUE(found);
}

TEST(NetworkRegionalWire, TheHeaderDeclaresKAndWOnlyWhenArmed) {
    const fs::path dir = freshDir("legend");
    { NetworkProductWriter w((dir / "off.txt").string(), contractOf(false, false)); ASSERT_TRUE(w.good()); }
    { NetworkProductWriter w((dir / "on.txt").string(), contractOf(false, true)); ASSERT_TRUE(w.good()); }
    { NetworkProductWriter w((dir / "both.txt").string(), contractOf(true, true)); ASSERT_TRUE(w.good()); }
    const auto off = linesOf(dir / "off.txt");
    const auto on = linesOf(dir / "on.txt");
    for (const std::string& line : off) {
        EXPECT_EQ(line.find("zwd="), std::string::npos) << line;
        EXPECT_EQ(line.find("tropo="), std::string::npos) << line;
        EXPECT_NE(line.rfind("# K,", 0), 0u) << line;
        EXPECT_NE(line.rfind("# W,", 0), 0u) << line;
    }
    std::vector<std::string> stripped;
    for (std::string line : on) {
        if (line.rfind("# K,", 0) == 0 || line.rfind("# W,", 0) == 0) continue;
        for (const std::string tok : { std::string("[,zwd=1][,tropo=<a priori>/<mapping>/<gradients>]"),
                                       std::string(",zwd=1"), std::string(",tropo=gpt3/nmf/off") }) {
            const auto p = line.find(tok);
            if (p != std::string::npos) line.erase(p, tok.size());
        }
        stripped.push_back(line);
    }
    EXPECT_EQ(stripped, off);
    EXPECT_EQ(on.size(), off.size() + 2);
    int k_lines = 0;
    for (const std::string& line : linesOf(dir / "both.txt"))
        if (line.rfind("# K,", 0) == 0) {
            ++k_lines;
            EXPECT_NE(line.find("of the L and W records"), std::string::npos) << line;
        }
    EXPECT_EQ(k_lines, 1);
}

TEST(NetworkRegionalWire, TheSeedTableFromRecordsEqualsTheFileReadDoubleForDouble) {
    const fs::path dir = freshDir("equal");
    writeTraces(dir);
    writeProduct(dir / "products.txt", contractOf(false, true));
    bool ok = false;
    const auto records = NetworkProductReader::read((dir / "products.txt").string(), &ok);
    ASSERT_TRUE(ok);
    for (const std::string exclude : { std::string(), tenStations()[2].first }) {
        std::string error;
        const NetworkZwdFile file = NetworkZwdFile::read(dir.string(), exclude, error);
        ASSERT_TRUE(error.empty()) << error;
        NetworkZwdWireCounts counts;
        const NetworkZwdFile wire = networkZwdFileFromProducts(records, exclude, counts, error);
        ASSERT_TRUE(error.empty()) << error;
        ASSERT_EQ(file.stations().size(), wire.stations().size());
        for (std::size_t i = 0; i < file.stations().size(); ++i) {
            EXPECT_EQ(file.stations()[i].name, wire.stations()[i].name);
            EXPECT_EQ(file.stations()[i].e_km, wire.stations()[i].e_km);
            EXPECT_EQ(file.stations()[i].n_km, wire.stations()[i].n_km);
            EXPECT_EQ(file.stations()[i].h_km, wire.stations()[i].h_km);
        }
        EXPECT_EQ(file.epochCount(), wire.epochCount());
        EXPECT_EQ(file.rowCount(), wire.rowCount());
        expectSameRows(file, wire, secondsOf(kTows.size() - 1) + 1.0);
        // The user's own station and the row with sigma 0 are dropped alike.
        EXPECT_EQ(counts.rows, wire.rowCount());
        EXPECT_EQ(counts.rows_dropped, exclude.empty() ? 1u : 1u + kTows.size());
        EXPECT_EQ(counts.stations, exclude.empty() ? 10u : 9u);
    }
}

TEST(NetworkRegionalWire, TheTableGrownRecordByRecordEqualsTheWholeTable) {
    const fs::path dir = freshDir("grown");
    writeProduct(dir / "products.txt", contractOf(false, true));
    bool ok = false;
    const auto records = NetworkProductReader::read((dir / "products.txt").string(), &ok);
    ASSERT_TRUE(ok);
    std::string error;
    NetworkZwdWireCounts counts;
    const NetworkZwdFile whole = networkZwdFileFromProducts(records, "", counts, error);
    ASSERT_TRUE(error.empty());
    NetworkZwdFile grown;
    RegionalWireFill fill;
    fill.zwd = &grown;
    for (std::size_t e = 0; e < records.size(); ++e) {
        regionalAddEpoch(records[e], fill);
        expectSameRows(grown, whole, secondsOf(e) + 0.5);
        EXPECT_EQ(grown.epochsBetween(0.0, 1e12).size(), e + 1);
    }
}

TEST(NetworkRegionalWire, TheFillerMarksReanchorsByCauseAndKeepsWithheldEpochs) {
    std::vector<NetworkProductRecord> records(4);
    for (std::size_t e = 0; e < records.size(); ++e) {
        records[e].epoch.epoch_time = GnssTime{ kWeek, 97200.0 + 30.0 * static_cast<double>(e) };
        for (const char* sat : { "G01", "G02", "E05" }) records[e].epoch.sats.emplace_back().sat = sat;
    }
    records[0].serialized_disc.code = { { "G01|C1C", 3 }, { "G02|C1C", 7 } };   // first values: no step
    records[1].serialized_disc.code = { { "G01|C1C", 3 }, { "G02|C1C", 8 } };   // G02 steps
    records[1].retro_sats = { "E05" };
    records[2].datum_changed = true;
    records[2].datum_consts = { 'E' };                                          // Galileo only
    records[3].datum_changed = true;                                            // no constellation: all
    RegionalWireFill fill;
    for (const auto& r : records) regionalAddEpoch(r, fill);
    const auto& ev = fill.events;
    EXPECT_EQ(ev.reanchorAt(secondsOf(0)), nullptr);
    const auto* m1 = ev.reanchorAt(kWeek * 604800.0 + 97230.0);
    ASSERT_NE(m1, nullptr);
    EXPECT_EQ(m1->size(), 2u);
    EXPECT_EQ(m1->at("G02"), static_cast<unsigned>(kReanchorCode));
    EXPECT_EQ(m1->at("E05"), static_cast<unsigned>(kReanchorRetro));
    const auto* m2 = ev.reanchorAt(kWeek * 604800.0 + 97260.0);
    ASSERT_NE(m2, nullptr);
    EXPECT_EQ(m2->size(), 1u);
    EXPECT_EQ(m2->at("E05"), static_cast<unsigned>(kReanchorDatum));
    const auto* m3 = ev.reanchorAt(kWeek * 604800.0 + 97290.0);
    ASSERT_NE(m3, nullptr);
    EXPECT_EQ(m3->size(), 3u);

    NetworkProducerStatus ok_st, held;
    ok_st.time = GnssTime{ kWeek, 97320.0 };
    ok_st.state = NetworkProducerStatus::State::Ok;
    held.time = GnssTime{ kWeek, 97350.0 };
    held.state = NetworkProducerStatus::State::WithheldSigma0;
    regionalAddStatus(ok_st, fill);
    regionalAddStatus(held, fill);
    EXPECT_FALSE(fill.events.withheldAt(kWeek * 604800.0 + 97320.0));
    EXPECT_TRUE(fill.events.withheldAt(kWeek * 604800.0 + 97350.0));
    EXPECT_TRUE(fill.events.withheldAt(kWeek * 604800.0 + 97350.04));   // the epoch's key is its tenth of a second
}

TEST(NetworkRegionalWire, APostureChangeStopsTheWetDelaysAndIsCounted) {
    const fs::path dir = freshDir("posture");
    const fs::path path = dir / "products.txt";
    {
        NetworkProductWriter w(path.string(), contractOf(false, true));
        ASSERT_TRUE(w.good());
        for (std::size_t e = 0; e < kTows.size(); ++e) {
            if (e == 2) w.writeContract(contractOf(false, true, "gpt3/vmf3/off"));   // a re-broadcast with another mapping
            NetworkSolutionEpoch sol;
            sol.epoch_time = GnssTime{ kWeek, kTows[e] };
            w.write(sol);
            std::vector<NetworkProductSite> sites;
            if (e == 0)
                for (const auto& [name, p] : tenStations()) sites.push_back({ name, p });
            w.writeLinkIono(sites, {});
            w.writeZwd({ { tenStations()[0].first, zwdOf(0, 0), sdOf(0, 0) } });
        }
    }
    bool ok = false;
    const auto records = NetworkProductReader::read(path.string(), &ok);
    ASSERT_TRUE(ok);
    NetworkZwdFile t;
    RegionalWireFill fill;
    fill.zwd = &t;
    for (const auto& r : records) regionalAddEpoch(r, fill);
    EXPECT_EQ(fill.events.tropo, "gpt3/nmf/off");
    EXPECT_EQ(fill.events.posture_changes, 1);
    EXPECT_EQ(fill.events.posture_changed_s, secondsOf(2));
    EXPECT_EQ(fill.zwd_counts.rows, 2u);
    EXPECT_EQ(fill.zwd_counts.rows_after_posture, 1u);
    EXPECT_EQ(t.epoch(secondsOf(2)), nullptr);
}

namespace {

/// A product of six 30 s epochs with K at the first, L rows of two listed receivers and W rows of three stations at
/// every epoch; @p at_epoch(e, writer) writes what the case changes before epoch e's E line or after it (K).
template <typename F>
std::vector<NetworkProductRecord> pairProduct(const std::string& tag, const SbasisContract& head, F&& at_epoch) {
    const fs::path path = freshDir(tag) / "products.txt";
    {
        NetworkProductWriter w(path.string(), head);
        EXPECT_TRUE(w.good());
        for (int e = 0; e < 6; ++e) {
            std::vector<NetworkProductSite> sites;
            SbasisContract refresh;
            at_epoch(e, refresh, sites);
            if (refresh.present) w.writeContract(refresh);
            NetworkSolutionEpoch sol;
            sol.epoch_time = GnssTime{ kWeek, kTows[0] + 30.0 * e };
            w.write(sol);
            if (e == 0)
                for (const auto& [name, p] : tenStations()) sites.push_back({ name, p });
            std::vector<NetworkProductLinkIono> links;
            for (int s = 0; s < 2; ++s) links.push_back({ tenStations()[s].first, "G05", 45.0, 2.5 + 0.01 * e, true });
            w.writeLinkIono(sites, links);
            std::vector<NetworkProductZwd> rows;
            for (int s = 0; s < 3; ++s) rows.push_back({ tenStations()[s].first, zwdOf(e, s), sdOf(0, s) });
            w.writeZwd(rows);
        }
    }
    bool ok = false;
    auto records = NetworkProductReader::read(path.string(), &ok);
    EXPECT_TRUE(ok);
    return records;
}

double pairSeconds(int e) { return kWeek * 604800.0 + kTows[0] + 30.0 * e; }

/// The fill of both tables over every record.
struct PairFill {
    NetworkIonoFile iono;
    NetworkZwdFile zwd;
    RegionalWireFill fill;
    explicit PairFill(const std::vector<NetworkProductRecord>& records) {
        fill.iono = &iono;
        fill.iono_stations = { tenStations()[0].first, tenStations()[1].first };
        fill.zwd = &zwd;
        for (const auto& r : records) regionalAddEpoch(r, fill);
    }
};

std::vector<NetworkProductSite> tenSites(const std::string& moved = "", double by_m = 0.0,
                                         const std::string& gone = "", const std::string& added = "") {
    std::vector<NetworkProductSite> sites;
    for (const auto& [name, p] : tenStations()) {
        if (name == gone) continue;
        auto q = p;
        if (name == moved) q[0] += by_m;
        sites.push_back({ name, q });
    }
    if (!added.empty()) sites.push_back({ added, { -2440000.0, -3840000.0, 4450000.0 } });
    return sites;
}

}  // namespace

TEST(NetworkRegionalWire, AChangedKBlockEndsThePairFromItsRecordOn) {
    // A repeat of the first block at epoch 2 and a 0.5 m move at epoch 3 keep the pair; at epoch 4 S0500 moves 10 m,
    // S1000 is gone and S1100 is new: the pair ends there.
    const auto records = pairProduct("kchange", contractOf(true, true), [](int e, SbasisContract&, auto& sites) {
        if (e == 2) sites = tenSites();
        if (e == 3) sites = tenSites("S0300XXX0", 0.5);
        if (e == 4) sites = tenSites("S0500XXX0", 10.0, "S1000XXX0", "S1100XXX0");
    });
    PairFill p(records);
    const RegionalWireEvents& ev = p.fill.events;
    ASSERT_TRUE(ev.pair_ended);
    EXPECT_EQ(ev.pair_ended_s, pairSeconds(4));
    EXPECT_EQ(ev.pair_end_what, "K: S0500XXX0 moved 10.00 m; S1100XXX0 new; S1000XXX0 gone");
    for (int e = 0; e < 4; ++e) {
        EXPECT_NE(p.iono.epochAt(pairSeconds(e)), nullptr) << e;
        EXPECT_NE(p.zwd.epoch(pairSeconds(e)), nullptr) << e;
    }
    for (int e = 4; e < 6; ++e) {
        EXPECT_EQ(p.iono.epochAt(pairSeconds(e)), nullptr) << e;
        EXPECT_EQ(p.zwd.epoch(pairSeconds(e)), nullptr) << e;
    }
    EXPECT_EQ(p.fill.iono_counts.rows_after_end, 2u * 2u);
    EXPECT_EQ(p.fill.zwd_counts.rows_after_end, 2u * 3u);
    EXPECT_EQ(p.fill.zwd_counts.k_blocks, 4u);
    const std::string line = regionalPairEndLine(ev);
    EXPECT_NE(line.find("S0500XXX0 moved 10.00 m"), std::string::npos) << line;
    EXPECT_NE(line.find(fmt::format("tow {:.1f}", kTows[0] + 120.0)), std::string::npos) << line;
    RegionalWireUserCounts counts;
    counts.plane_after_end = 7;
    EXPECT_NE(regionalWireRunEndLine(ev, counts, true, true).find("the pair ended"), std::string::npos);
    EXPECT_NE(regionalGrowingRunEndLine(p.fill).find("4 L rows and 6 W rows after it not used"), std::string::npos);
    // Without the change the lines keep their text (a run without the event is unchanged).
    PairFill same(pairProduct("ksame", contractOf(true, true), [](int e, SbasisContract&, auto& sites) {
        if (e == 2) sites = tenSites();
    }));
    EXPECT_FALSE(same.fill.events.pair_ended);
    EXPECT_EQ(regionalWireRunEndLine(same.fill.events, counts, true, true).find("pair"), std::string::npos);
    EXPECT_EQ(same.fill.iono_counts.rows_after_end, 0u);
}

TEST(NetworkRegionalWire, AnSPostureChangeEndsThePairOtherSFieldsDoNot) {
    // Re-broadcasts at every epoch that change the reference receiver and the GPS pivot (as a datum re-broadcast does
    // all day) keep the pair.
    const auto kept = pairProduct("sother", contractOf(true, true), [](int e, SbasisContract& s, auto&) {
        if (e == 0) return;
        s = contractOf(true, true);
        s.decl.reference_receiver_id = e % 2 ? "S0200XXX0" : "S0300XXX0";
        s.decl.clock_pivot_sat["G"] = e % 2 ? "G06" : "G10";
    });
    PairFill k(kept);
    EXPECT_FALSE(k.fill.events.pair_ended);
    EXPECT_NE(k.iono.epochAt(pairSeconds(5)), nullptr);
    // liono gone, zwd gone, or another tropo posture: the pair ends at that record.
    for (int which = 0; which < 3; ++which) {
        const auto ended = pairProduct(fmt::format("sposture{}", which), contractOf(true, true),
                                       [which](int e, SbasisContract& s, auto&) {
                                           if (e != 3) return;
                                           s = contractOf(which != 0, which != 1,
                                                          which == 2 ? "gpt3/vmf3/off" : "gpt3/nmf/off");
                                       });
        PairFill p(ended);
        ASSERT_TRUE(p.fill.events.pair_ended) << which;
        EXPECT_EQ(p.fill.events.pair_ended_s, pairSeconds(3)) << which;
        EXPECT_EQ(p.fill.events.pair_end_what.rfind("S posture liono=1 zwd=1 tropo=gpt3/nmf/off became ", 0), 0u)
            << p.fill.events.pair_end_what;
        EXPECT_EQ(p.iono.epochAt(pairSeconds(3)), nullptr) << which;
        EXPECT_NE(p.iono.epochAt(pairSeconds(2)), nullptr) << which;
    }
}

TEST(NetworkRegionalWire, TheSeedWireSourceRefusesAProductWithoutItsRecords) {
    const fs::path dir = freshDir("refuse");
    std::string error;
    NetworkZwdWireCounts counts;
    // zwd=1 absent: the producer ran without network.emit_zwd.
    writeProduct(dir / "nozwd.txt", contractOf(false, false));
    bool ok = false;
    auto records = NetworkProductReader::read((dir / "nozwd.txt").string(), &ok);
    networkZwdFileFromProducts(records, "", counts, error);
    EXPECT_NE(error.find("no zwd=1"), std::string::npos) << error;
    // Declared, but the user's own station is the only K record.
    writeProduct(dir / "zwd.txt", contractOf(false, true));
    records = NetworkProductReader::read((dir / "zwd.txt").string(), &ok);
    for (auto& r : records) r.link_sites.resize(r.link_sites.empty() ? 0 : 1);
    networkZwdFileFromProducts(records, tenStations()[0].first, counts, error);
    EXPECT_NE(error.find("no K record"), std::string::npos) << error;
    // Declared with stations, but no W record.
    records = NetworkProductReader::read((dir / "zwd.txt").string(), &ok);
    for (auto& r : records) r.zwd.clear();
    networkZwdFileFromProducts(records, "", counts, error);
    EXPECT_NE(error.find("no W record"), std::string::npos) << error;
}

TEST(NetworkRegionalWire, TheReanchorCounterCountsAMarkAtAnActiveCorrectionAndItsFate) {
    RegionalWireEvents ev;
    const double t = kWeek * 604800.0 + 97230.0;
    ev.reanchor[RegionalWireEvents::keyOf(t)] = { { "G01", static_cast<unsigned>(kReanchorRetro | kReanchorCode) },
                                                   { "G02", static_cast<unsigned>(kReanchorDatum) },
                                                   { "G03", static_cast<unsigned>(kReanchorCode) } };
    RegionalWireUserCounts c;
    // G01 active before and after (left active), G02 active before and released, G03 not active.
    regionalCountReanchor(ev, t, { "G01", "G02", "G04" }, { "G01", "G04" }, c);
    EXPECT_EQ(c.marks[0], 1);
    EXPECT_EQ(c.marks[1], 2);
    EXPECT_EQ(c.marks[2], 1);
    EXPECT_EQ(c.active[0], 1);
    EXPECT_EQ(c.active[1], 1);
    EXPECT_EQ(c.active[2], 1);
    EXPECT_EQ(c.left_active[0], 1);
    EXPECT_EQ(c.left_active[1], 1);
    EXPECT_EQ(c.left_active[2], 0);
    EXPECT_EQ(c.active_any, 2);
    EXPECT_EQ(c.left_active_any, 1);
    // An epoch without marks counts nothing.
    regionalCountReanchor(ev, t + 30.0, { "G01" }, { "G01" }, c);
    EXPECT_EQ(c.active_any, 2);
    const std::string line = regionalWireRunEndLine(ev, c, true, false);
    EXPECT_NE(line.find("at an active correction 2 (R 1, B 1, E 1), of them left active 1"), std::string::npos)
        << line;
}

TEST(NetworkRegionalWire, TheStationEventsCountAbsencesReturnsEntriesAndDepartures) {
    const std::vector<std::string> roster = { "A", "B", "C", "D", "E" };
    // A always; B absent at 1 and 2, back at 3; C enters at 2; D leaves after 1; E never.
    const std::vector<std::vector<std::string>> presence = {
        { "A", "B", "D" }, { "A", "D" }, { "A", "C" }, { "A", "B", "C" } };
    const RegionalStationEvents ev = regionalStationEvents(roster, presence);
    EXPECT_EQ(ev.epochs, 4u);
    EXPECT_EQ(ev.absent, (std::map<std::string, int>{ { "B", 2 }, { "D", 2 } }));
    EXPECT_EQ(ev.returns, (std::map<std::string, int>{ { "B", 1 } }));
    EXPECT_EQ(ev.entered, (std::vector<std::string>{ "C" }));
    EXPECT_EQ(ev.left, (std::vector<std::string>{ "D" }));
    EXPECT_EQ(ev.never, (std::vector<std::string>{ "E" }));
    const std::string line = regionalStationEventsLine("seed", ev);
    EXPECT_NE(line.find("absent after a first row: B 2, D 2; returns: B 1; entered after the start: C; left before "
                        "the end: D; never present: E"),
              std::string::npos)
        << line;
}

TEST(NetworkRegionalWire, TheTropoTokenParsesIntoItsThreeFields) {
    ZwdTroposphere t;
    ASSERT_TRUE(regionalParseTropo("gpt3/nmf/off", t));
    EXPECT_EQ(t.apriori, "gpt3");
    EXPECT_EQ(t.mapping, "nmf");
    EXPECT_EQ(t.gradients, "off");
    EXPECT_TRUE(regionalParseTropo("standard_atmosphere/vmf3/on", t));
    EXPECT_FALSE(regionalParseTropo("gpt3/nmf", t));
    EXPECT_FALSE(regionalParseTropo("gpt3/nmf/off/x", t));
    EXPECT_FALSE(regionalParseTropo("gpt3//off", t));
    EXPECT_FALSE(regionalParseTropo("", t));
}

// ---------------------------------------------------------------------------------------------------------------
// The troposphere posture: a priori and mapping refuse, a gradient difference is stated (both sources)
// ---------------------------------------------------------------------------------------------------------------

namespace {

/// A network run's gnss_config.log as the two-system reference files write it: the single receiver's key on, the
/// stations' key off; @p stations_line false writes a log of an engine before the stations' line.
std::string writePostureLog(const std::string& tag, bool stations_line) {
    const fs::path dir = gnss_test::tempDir() / ("regional_wire_posture_" + tag);
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::ofstream f(dir / "gnss_config.log");
    f << "[info] Troposphere a priori: source=gpt3, mapping=nmf, gpt3_grid_path=<unset>\n"
      << "[info] Toggles: tropo_grad=on, relin_geom=off, smoother=off\n";
    if (stations_line)
        f << "[info] Network stations: tropo_grad=off (network.estimate_tropo_gradients: the stations' gradient "
             "columns; the Toggles line's tropo_grad is the single receiver's key)\n";
    return dir.string();
}

}  // namespace

TEST(NetworkRegionalWire, ThePostureRefusesAPrioriAndMappingAndStatesGradientsOnBothSources) {
    std::string error;
    const ZwdTroposphere from_file = readZwdTroposphere(writePostureLog("new", true), error);
    ASSERT_TRUE(error.empty()) << error;
    EXPECT_EQ(from_file.gradients, "off");   // the stations' line, not the Toggles line
    EXPECT_NE(from_file.gradients_from.find("'Network stations: tropo_grad=' line"), std::string::npos)
        << from_file.gradients_from;
    ZwdTroposphere from_wire;
    ASSERT_TRUE(regionalParseTropo("gpt3/nmf/off", from_wire));
    EXPECT_EQ(from_wire.gradients_from, "the product file's tropo= token");

    const std::vector<std::pair<std::string, ZwdTroposphere>> sources = { { "file", from_file },
                                                                          { "wire", from_wire } };
    for (const auto& [name, net] : sources) {
        SCOPED_TRACE(name);
        const ZwdPostureCheck equal = zwdPostureCheck(net, { "gpt3", "nmf", "off" }, "W");
        EXPECT_TRUE(equal.refusal.empty()) << equal.refusal;
        EXPECT_FALSE(equal.gradients_differ);
        EXPECT_NE(equal.line.find("a priori gpt3, mapping nmf, gradients off (equal; the network's gradients from "
                                  + net.gradients_from + ")"),
                  std::string::npos)
            << equal.line;

        const ZwdPostureCheck grad = zwdPostureCheck(net, { "gpt3", "nmf", "on" }, "W");
        EXPECT_TRUE(grad.refusal.empty()) << grad.refusal;
        EXPECT_TRUE(grad.gradients_differ);
        EXPECT_NE(grad.line.find("gradients: network off, user on: accepted, the seed is the zenith value"),
                  std::string::npos)
            << grad.line;

        const ZwdPostureCheck apriori = zwdPostureCheck(net, { "saastamoinen", "nmf", "off" }, "W");
        EXPECT_NE(apriori.refusal.find("a priori saastamoinen"), std::string::npos) << apriori.refusal;
        EXPECT_TRUE(apriori.line.empty());

        const ZwdPostureCheck mapping = zwdPostureCheck(net, { "gpt3", "vmf3", "on" }, "W");
        EXPECT_NE(mapping.refusal.find("mapping vmf3"), std::string::npos) << mapping.refusal;
        EXPECT_NE(mapping.refusal.find("; W)"), std::string::npos) << mapping.refusal;
        EXPECT_TRUE(mapping.line.empty());
    }

    // A log of an engine before the stations' line: the Toggles line is read, and the line says so.
    const ZwdTroposphere older = readZwdTroposphere(writePostureLog("old", false), error);
    ASSERT_TRUE(error.empty()) << error;
    EXPECT_EQ(older.gradients, "on");
    EXPECT_NE(older.gradients_from.find("an older log: the single receiver's key"), std::string::npos)
        << older.gradients_from;
    EXPECT_NE(zwdPostureCheck(older, { "gpt3", "nmf", "on" }, "W").line.find("an older log"), std::string::npos);
}

TEST(NetworkRegionalWire, TheLoaderStatesTheStationsGradientsUnderANameOfTheirOwn) {
    using TestSupport::contains;
    const auto on = TestSupport::loadNetworkConfigCapturing("rgw_grad_on", "    \"estimate_tropo_gradients\": true,\n");
    ASSERT_TRUE(on.ok) << on.text;
    EXPECT_TRUE(contains(on.text, "Network stations: tropo_grad=on (network.estimate_tropo_gradients")) << on.text;
    EXPECT_TRUE(contains(on.text, "Toggles: tropo_grad=off")) << on.text;   // the single receiver's key

    const auto off = TestSupport::loadNetworkConfigCapturing("rgw_grad_off", "");
    ASSERT_TRUE(off.ok) << off.text;
    EXPECT_TRUE(contains(off.text, "Network stations: tropo_grad=off")) << off.text;

    // A replay run has no stations of its own and prints no such line.
    const auto replay = TestSupport::loadNetworkConfigCapturing(
        "rgw_grad_replay", "    \"closed_loop\": {\"replay_products_path\": \"D:/no/such/products.txt\"},\n");
    ASSERT_TRUE(replay.ok) << replay.text;
    EXPECT_FALSE(contains(replay.text, "Network stations: tropo_grad=")) << replay.text;
}

namespace {

/// Load a network configuration whose closed loop arms the seed with @p source and @p logs, and @p emit_zwd at the
/// producer; false on a refusal (thrown or returned).
bool loadsZwdSource(const std::string& source, const std::string& logs, bool emit_zwd, std::string& got,
                    bool& emit_got) {
    LogManager log;
    GnssConfig config;
    const fs::path p = gnss_test::tempDir() / "regional_wire_loader.json";
    {
        std::ofstream f(p);
        f << R"({"processing": {"mode": "ppp-rtk-network", "active_systems": ["GPS"],
                                 "signal_priorities": {"GPS": "WC"}},
                 "network": {"clock_datum_station": "AAAA", "emit_zwd": )" << (emit_zwd ? "true" : "false") << R"(,
                             "stations": [{"name": "AAAA", "position_ecef": [-2493304.99, -4655214.79, 3565497.67]},
                                          {"name": "BBBB", "position_ecef": [-2281621.75, -1453585.08, 5756964.89]}],
                             "closed_loop": {"zwd_prior": "seed", "zwd_prior_source": ")" << source
          << R"(", "zwd_prior_logs": ")" << logs << R"("}}})";
    }
    bool ok = false;
    try {
        ok = config.loadFromJson(p, log);
    } catch (const std::exception&) {
        ok = false;
    }
    std::error_code ec;
    fs::remove(p, ec);
    if (ok && config.getNetworkConfig().closed_loop.zwd_prior) {
        got = config.getNetworkConfig().closed_loop.zwd_prior->source;
        emit_got = config.getNetworkConfig().emit_zwd;
    }
    return ok;
}

}  // namespace

TEST(NetworkRegionalWire, TheLoaderTakesTheWireSourceWithoutLogsAndRefusesAnUnknownSource) {
    std::string got;
    bool emit = false;
    EXPECT_TRUE(loadsZwdSource("wire", "", true, got, emit));
    EXPECT_EQ(got, "wire");
    EXPECT_TRUE(emit);
    EXPECT_TRUE(loadsZwdSource("file", "D:/some/logs", false, got, emit));
    EXPECT_EQ(got, "file");
    EXPECT_FALSE(emit);
    EXPECT_FALSE(loadsZwdSource("wire", "", false, got, emit));    // a network file whose product has no W records
    EXPECT_FALSE(loadsZwdSource("file", "", false, got, emit));    // the file source still needs its logs folder
    EXPECT_FALSE(loadsZwdSource("tiles", "", false, got, emit));   // not a source
}
