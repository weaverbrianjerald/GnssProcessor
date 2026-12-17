/**
 * @file test_group_delay_latch_start.cpp
 * @brief The broadcast group delay latched from what a producer started live holds at its start
 *        (network.sat_gf_latch = start).
 *
 * Each satellite takes the record in force at the producer's start among the records already
 * transmitted by then (the transmission time, else the clock epoch): the healthy ones first,
 * Galileo's F/NAV ones preferred, the latest of those.  A satellite with no record by then is
 * latched at its first record.  No later record enters, so the latch does not depend on how long
 * the run is.  The key defaults to the window rule and refuses a typo.
 */
#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "network/ConfigLoadCapture.hpp"
#include "network/solve/Sbasis.hpp"
#include "products/BroadcastEphemerisTypes.hpp"

#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

constexpr int    kWeek = 2444;
constexpr double kDay  = 3.0 * 86400.0;   // Wednesday 00:00 GPS, seconds of week

double gpsSeconds(double sow) { return kWeek * 604800.0 + sow; }

/// A record with its clock epoch and group delay; @p tx_sow, when not negative, is its transmission time.
BroadcastEphemeris rec(const std::string& sat, double toc_sow, double tgd_ns, double tx_sow = -1.0, int health = 0,
                       int data_source = -1) {
    BroadcastEphemeris e;
    e.satellite = sat;
    e.system = sat[0] == 'E' ? System::Galileo : sat[0] == 'C' ? System::BeiDou : System::GPS;
    e.health = health;
    e.data_source = data_source;
    e.kepler.toc = GnssTime{kWeek, toc_sow};
    e.kepler.toe = GnssTime{kWeek, toc_sow};
    e.kepler.tgd0 = tgd_ns * 1e-9;
    if (tx_sow >= 0.0) {
        e.transmission_time = GnssTime{kWeek, tx_sow};
        e.has_transmission_time = true;
    }
    return e;
}

constexpr int kFnav = 258;   // F/NAV E5a-I, clock (E5a, E1)
constexpr int kInav = 517;   // I/NAV E1-B + E5b-I, clock (E5b, E1)

}  // namespace

// An upload after the start never enters: the value in force at the start holds, where the window
// rule over the same day takes the later value of most of the window.
TEST(GroupDelayLatchStart, TheRecordInForceAtTheStartIgnoresLaterUploads) {
    std::vector<BroadcastEphemeris> nav;
    for (int k = 0; k < 6; ++k) nav.push_back(rec("E21", kDay + 600.0 * k, 0.0, -1.0, 0, kFnav));
    for (int k = 6; k < 144; ++k) nav.push_back(rec("E21", kDay + 600.0 * k, -2.328, -1.0, 0, kFnav));
    const auto L = NetworkSbasis::latchBroadcastGroupDelaysAtStart(nav, gpsSeconds(kDay + 1800.0));
    ASSERT_EQ(L.sats.count("E21"), 1u);
    const auto& g = L.sats.at("E21");
    EXPECT_EQ(g.value_s, 0.0);
    EXPECT_EQ(g.reason, NetworkSbasis::GroupDelayLatchReason::AtStart);
    EXPECT_EQ(L.n_in_force, 1);
    EXPECT_EQ(L.not_yet_transmitted, 140);
    const auto W = NetworkSbasis::latchBroadcastGroupDelays(nav, gpsSeconds(kDay + 1800.0), gpsSeconds(kDay + 86400.0));
    EXPECT_DOUBLE_EQ(W.sats.at("E21").value_s, -2.328e-9);   // the window rule reads ahead
}

// The latch over a file cut at the start equals the latch over the whole file: nothing after the start enters.
TEST(GroupDelayLatchStart, RecordsAfterTheStartChangeNothing) {
    std::vector<BroadcastEphemeris> before;
    before.push_back(rec("G05", kDay - 7200.0, -11.176, kDay - 9000.0));
    before.push_back(rec("G05", kDay, -11.642, kDay - 1800.0));
    before.push_back(rec("E11", kDay - 600.0, 0.466, kDay - 500.0, 0, kFnav));
    std::vector<BroadcastEphemeris> whole = before;
    whole.push_back(rec("G05", kDay + 7200.0, -9.313, kDay + 5400.0));
    whole.push_back(rec("E11", kDay + 600.0, 1.164, kDay + 700.0, 0, kFnav));
    const double t0 = gpsSeconds(kDay);
    const auto A = NetworkSbasis::latchBroadcastGroupDelaysAtStart(before, t0);
    const auto B = NetworkSbasis::latchBroadcastGroupDelaysAtStart(whole, t0);
    ASSERT_EQ(A.sats.size(), B.sats.size());
    for (const auto& [sat, g] : A.sats) {
        EXPECT_EQ(B.sats.at(sat).value_s, g.value_s) << sat;
        EXPECT_EQ(B.sats.at(sat).reason, g.reason) << sat;
    }
    EXPECT_DOUBLE_EQ(A.sats.at("G05").value_s, -11.642e-9);   // the latest transmitted by the start
    EXPECT_EQ(B.not_yet_transmitted, 2);
}

// The transmission time, not the clock epoch, says when a record is held: a record whose clock epoch
// lies at the start but which is transmitted after it is not held.  Without a transmission time the
// clock epoch stands in.
TEST(GroupDelayLatchStart, TheTransmissionTimeSaysWhenARecordIsHeld) {
    std::vector<BroadcastEphemeris> nav;
    nav.push_back(rec("E19", kDay - 600.0, 1.0, kDay - 500.0, 0, kFnav));
    nav.push_back(rec("E19", kDay, 2.0, kDay + 120.0, 0, kFnav));
    const auto L = NetworkSbasis::latchBroadcastGroupDelaysAtStart(nav, gpsSeconds(kDay));
    EXPECT_DOUBLE_EQ(L.sats.at("E19").value_s, 1.0e-9);
    EXPECT_EQ(L.not_yet_transmitted, 1);

    std::vector<BroadcastEphemeris> no_tx;
    no_tx.push_back(rec("E19", kDay - 600.0, 1.0, -1.0, 0, kFnav));
    no_tx.push_back(rec("E19", kDay, 2.0, -1.0, 0, kFnav));
    const auto M = NetworkSbasis::latchBroadcastGroupDelaysAtStart(no_tx, gpsSeconds(kDay));
    EXPECT_DOUBLE_EQ(M.sats.at("E19").value_s, 2.0e-9);
    EXPECT_EQ(M.not_yet_transmitted, 0);
}

// A satellite with no record by the start is latched at its first sighting, and holds that value.
TEST(GroupDelayLatchStart, ASatelliteFirstSeenLaterTakesItsFirstRecord) {
    std::vector<BroadcastEphemeris> nav;
    nav.push_back(rec("G01", kDay - 3600.0, -4.0, kDay - 5400.0));
    nav.push_back(rec("G30", kDay + 3600.0, 5.0, kDay + 1800.0));
    nav.push_back(rec("G30", kDay + 7200.0, 6.0, kDay + 5400.0));
    const auto L = NetworkSbasis::latchBroadcastGroupDelaysAtStart(nav, gpsSeconds(kDay));
    const auto& g = L.sats.at("G30");
    EXPECT_DOUBLE_EQ(g.value_s, 5.0e-9);
    EXPECT_EQ(g.reason, NetworkSbasis::GroupDelayLatchReason::FirstSighting);
    EXPECT_EQ(L.n_first_sighting, 1);
    EXPECT_EQ(L.n_in_force, 1);
    EXPECT_EQ(L.sats.at("G01").reason, NetworkSbasis::GroupDelayLatchReason::AtStart);
}

// Health and Galileo's F/NAV are judged over the records held at the start only.
TEST(GroupDelayLatchStart, HealthAndFnavAmongTheHeldRecords) {
    std::vector<BroadcastEphemeris> nav;
    nav.push_back(rec("E05", kDay - 1200.0, 1.0, kDay - 1100.0, 0, kFnav));
    nav.push_back(rec("E05", kDay - 600.0, 2.0, kDay - 500.0, 0, kInav));
    nav.push_back(rec("E05", kDay - 300.0, 3.0, kDay - 200.0, 1, kFnav));
    const auto L = NetworkSbasis::latchBroadcastGroupDelaysAtStart(nav, gpsSeconds(kDay));
    EXPECT_DOUBLE_EQ(L.sats.at("E05").value_s, 1.0e-9);
    EXPECT_EQ(L.dropped_unhealthy, 1);
    EXPECT_EQ(L.dropped_inav, 1);
}

// No healthy record held at the start: the latest held record, counted apart; a healthy record
// transmitted after the start does not enter.
TEST(GroupDelayLatchStart, NoHealthyRecordHeldTakesTheLatestHeld) {
    std::vector<BroadcastEphemeris> nav;
    nav.push_back(rec("G10", kDay - 1200.0, 1.0, kDay - 1300.0, 1));
    nav.push_back(rec("G10", kDay - 600.0, 2.0, kDay - 700.0, 1));
    nav.push_back(rec("G10", kDay + 600.0, 3.0, kDay + 500.0, 0));
    const auto L = NetworkSbasis::latchBroadcastGroupDelaysAtStart(nav, gpsSeconds(kDay));
    const auto& g = L.sats.at("G10");
    EXPECT_DOUBLE_EQ(g.value_s, 2.0e-9);
    EXPECT_EQ(g.reason, NetworkSbasis::GroupDelayLatchReason::AllUnhealthyAtStart);
    EXPECT_EQ(L.n_all_unhealthy, 1);
}

// A satellite whose broadcast value never changes gets the same bits under both rules.
TEST(GroupDelayLatchStart, ASteadySatelliteGivesTheWindowRulesBits) {
    std::vector<BroadcastEphemeris> nav;
    for (int k = 0; k < 12; ++k) nav.push_back(rec("G02", kDay + 7200.0 * k, -17.695128917, kDay + 7200.0 * k - 1800.0));
    const double t0 = gpsSeconds(kDay + 10800.0);
    const auto S = NetworkSbasis::latchBroadcastGroupDelaysAtStart(nav, t0);
    const auto W = NetworkSbasis::latchBroadcastGroupDelays(nav, t0, t0 + 3600.0);
    EXPECT_EQ(S.sats.at("G02").value_s, W.sats.at("G02").value_s);
    EXPECT_EQ(S.sats.at("G02").value_s, nav.front().kepler.tgd0);
}

// The key: the window rule by default, start on request, and a typo refused.
TEST(GroupDelayLatchStart, TheKeyDefaultsToTheWindowAndRefusesATypo) {
    using TestSupport::loadNetworkConfigCapturing;
    const auto def = loadNetworkConfigCapturing("sgl_default", "");
    ASSERT_TRUE(def.ok) << def.text;
    EXPECT_EQ(def.config.getNetworkConfig().sat_gf_latch, NetworkSatGfLatch::Window);
    const auto start = loadNetworkConfigCapturing("sgl_start", "    \"sat_gf_latch\": \"start\",\n");
    ASSERT_TRUE(start.ok) << start.text;
    EXPECT_EQ(start.config.getNetworkConfig().sat_gf_latch, NetworkSatGfLatch::Start);
    const auto typo = loadNetworkConfigCapturing("sgl_typo", "    \"sat_gf_latch\": \"begin\",\n");
    EXPECT_FALSE(typo.ok);
    EXPECT_NE(typo.text.find("network.sat_gf_latch"), std::string::npos) << typo.text;
}
