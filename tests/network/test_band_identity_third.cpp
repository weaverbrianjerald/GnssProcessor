/**
 * @file test_band_identity_third.cpp
 * @brief The third-band trigger of the band identity check: a third carrier says whether the two modelled ones are what
 *        the file calls them.
 *
 *   1. the figure: the slope is zero for sound columns, and the difference of two factors for a wrong one;
 *   2. the stretch: what ends it, how often a pair is kept, how long it must be, how certain the slope must be;
 *   3. the station: three satellites, and which band is wrong;
 *   4. the runs of epochs: a fire parks at once;
 *   5. the seam: the park, the report of a wrong third column, the return, the report at the run's end.
 *
 * Suites: ThirdBandFigure, ThirdBandStretches, ThirdBandVerdicts, ThirdBandStep, ThirdBandSeam (one file owns all five).
 */
#include <gtest/gtest.h>

#include "config/BandIdentityConfig.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "model/PppModel.hpp"
#include "network/assembly/BandIdentity.hpp"
#include "network/assembly/BandIdentityThird.hpp"
#include "network/driver/RunGroups.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/runend/Teardown.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "products/ProductParser.hpp"
#include "rinex/MultiRinexSync.hpp"
#include "rinex/RinexParser.hpp"
#include "../support/NetworkTestRun.hpp"
#include "../support/TestTempDir.hpp"
#include "ConfigLoadCapture.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;
namespace fs = std::filesystem;
using Cfg = NetworkBandIdentityConfig;

namespace {

// The carriers as multiples of 10.23 MHz.
constexpr double kE1 = 154.0, kE5a = 115.0, kE5b = 118.0, kE5 = 116.5, kE6 = 125.0;

/// The ionospheric factor of a carrier against E1.
double g(double carrier) { return (kE1 / carrier) * (kE1 / carrier); }

/// The phase, in cycles of the column's carrier, that a column holds when it carries @p carrier.
double phase(double column, double carrier, double range_m, double iono_m) {
    return (range_m - g(carrier) * iono_m) * column * 10.23e6 / 299792458.0;
}

/// What a satellite's columns carry.
struct Columns {
    double e5a{ kE5a };   ///< The E5a column.
    double e5{ kE5 };     ///< The E5 column (0: there is none).
    double e5b{ 0.0 };    ///< The E5b column (0: there is none).
    bool   doppler{ false };   ///< Sound Dopplers on E1 and E5a.
};

/// A Galileo record at @p t seconds.  The ionosphere changes by @p rate metres a second.
RinexObservation record(const std::string& sat, double t, const Columns& c, double rate = 1.0e-3) {
    const double range = 2.4e7 + 480.0 * t, iono = 4.0 + rate * t;
    RinexObservation o;
    o.satellite = sat;
    o.system = System::Galileo;
    o.measurements["L1C"] = phase(kE1, kE1, range, iono) + 17.0;
    o.measurements["L5Q"] = phase(kE5a, c.e5a, range, iono) - 4021.0;
    if (c.e5 > 0.0) o.measurements["L8Q"] = phase(kE5, c.e5, range, iono) + 250.0;
    if (c.e5b > 0.0) o.measurements["L7Q"] = phase(kE5b, c.e5b, range, iono) + 99.0;
    if (c.doppler) {
        o.measurements["D1C"] = -1500.0;
        o.measurements["D5Q"] = -1500.0 * kE5a / kE1;
    }
    return o;
}

/// A stretch of @p n epochs of @p dt seconds, read on E5, or E5b where there is no E5.
ThirdBandStretch stretchOf(const Columns& c, int n, double dt = 30.0, double rate = 1.0e-3) {
    ThirdBandStretch s;
    const std::string third = c.e5 > 0.0 ? "L8Q" : "L7Q";
    for (int k = 0; k < n; ++k) {
        const auto p = thirdBandPair(record("E11", k * dt, c, rate), "L1C", "L5Q", third);
        if (p) thirdBandAdd(s, third, k * dt, *p);
    }
    return s;
}

}  // namespace

// ---------------------------------------------------------------------------
// 1. The figure
// ---------------------------------------------------------------------------

TEST(ThirdBandFigure, SoundColumnsGiveNoSlopeOnEitherThirdBand) {
    Columns e5b;
    e5b.e5 = 0.0;
    e5b.e5b = kE5b;
    for (const Columns& c : {Columns{}, e5b}) {
        const auto s = thirdBandSlope(stretchOf(c, 30));
        ASSERT_TRUE(s.has_value());
        EXPECT_NEAR(s->d, 0.0, 1e-5);
        EXPECT_TRUE(s->judged());
    }
}

TEST(ThirdBandFigure, AColumnThatCarriesAnotherSignalGivesTheDifferenceOfTheFactors) {
    const struct { double carrier, d; } cases[] = {{kE6, -0.275}, {kE5b, -0.090}, {kE5, -0.046}, {kE1, -0.793}};
    for (const auto& x : cases) {
        Columns c;
        c.e5a = x.carrier;
        const auto s = thirdBandSlope(stretchOf(c, 30));
        ASSERT_TRUE(s.has_value());
        EXPECT_NEAR(s->d, x.d, 1e-3) << x.carrier;
        EXPECT_NEAR(s->d, g(x.carrier) - g(kE5a), 1e-5) << x.carrier;
    }
}

TEST(ThirdBandFigure, AMissingOrZeroPhaseGivesNoPair) {
    EXPECT_TRUE(thirdBandPair(record("E11", 0.0, {}), "L1C", "L5Q", "L8Q"));
    EXPECT_FALSE(thirdBandPair(record("E11", 0.0, {}), "L1C", "L5Q", "L7Q")) << "no such column";
    EXPECT_FALSE(thirdBandPair(record("E11", 0.0, {}), "L1X", "L5Q", "L8Q"));
    EXPECT_FALSE(thirdBandPair(record("E11", 0.0, {}), "L1C", "L5Q", "L5Q")) << "the second band is no third one";
    RinexObservation zero = record("E11", 0.0, {});
    zero.measurements["L8Q"] = 0.0;
    EXPECT_FALSE(thirdBandPair(zero, "L1C", "L5Q", "L8Q"));
}

// ---------------------------------------------------------------------------
// 2. The stretch
// ---------------------------------------------------------------------------

TEST(ThirdBandStretches, TenMinutesAreJudgedAndHalfAnHourIsKept) {
    EXPECT_FALSE(thirdBandSlope(stretchOf({}, 19)));
    EXPECT_TRUE(thirdBandSlope(stretchOf({}, 20)));
    EXPECT_EQ(stretchOf({}, 60).samples.size(), 60u);
    const ThirdBandStretch s = stretchOf({}, 100);
    EXPECT_EQ(s.samples.size(), 60u);
    EXPECT_DOUBLE_EQ(s.samples.back().t_s - s.samples.front().t_s, 1770.0);
}

TEST(ThirdBandStretches, AtAFasterRateAPairIsKeptEveryThirtySeconds) {
    EXPECT_FALSE(thirdBandSlope(stretchOf({}, 570, 1.0)));
    const ThirdBandStretch s = stretchOf({}, 571, 1.0);   // 0 to 570 s: twenty pairs
    EXPECT_EQ(s.samples.size(), 20u);
    EXPECT_TRUE(thirdBandSlope(s));
    EXPECT_EQ(stretchOf({}, 4000, 1.0).samples.size(), 60u);
}

TEST(ThirdBandStretches, AMissingEpochASteppedPhaseOrAnotherSignalEndsIt) {
    const ThirdBandPair p{4.0, 1.0};
    const auto begun = [&p] {
        ThirdBandStretch s;
        for (int k = 0; k < 5; ++k) thirdBandAdd(s, "L8Q", 30.0 * k, p);
        return s;
    };
    ThirdBandStretch s = begun();
    thirdBandAdd(s, "L8Q", 150.0, {4.14, 1.04});
    EXPECT_EQ(s.samples.size(), 6u) << "a change under both steps continues it";
    s = begun();
    thirdBandAdd(s, "L8Q", 180.0, p);
    EXPECT_EQ(s.samples.size(), 1u) << "one epoch of 30 s missing";
    s = begun();
    thirdBandAdd(s, "L8Q", 150.0, {4.0, 1.06});
    EXPECT_EQ(s.samples.size(), 1u) << "e steps";
    s = begun();
    thirdBandAdd(s, "L8Q", 150.0, {3.84, 1.0});
    EXPECT_EQ(s.samples.size(), 1u) << "I steps";
    s = begun();
    thirdBandAdd(s, "L8X", 150.0, p);
    EXPECT_EQ(s.samples.size(), 1u) << "another signal";
    s = begun();
    thirdBandAdd(s, "L8Q", 121.0, {4.0, 1.06});
    EXPECT_EQ(s.samples.size(), 1u) << "a step between two kept pairs";
    EXPECT_DOUBLE_EQ(s.samples.front().t_s, 121.0);
}

TEST(ThirdBandStretches, ASlopeThatIsNotCertainIsNotJudged) {
    Columns wrong;
    wrong.e5a = kE6;
    const auto flat = thirdBandSlope(stretchOf(wrong, 30, 30.0, 1.0e-5));   // the ionosphere changes by 9 mm
    ASSERT_TRUE(flat.has_value());
    EXPECT_FALSE(flat->judged());
    ThirdBandStretch rough;   // the change of ionosphere that the other cases are judged on, and 2.4 cm of noise
    for (int k = 0; k < 20; ++k) thirdBandAdd(rough, "L8Q", 30.0 * k, {4.0 + 0.03 * k, k % 2 == 0 ? 0.024 : -0.024});
    ASSERT_EQ(rough.samples.size(), 20u);
    ASSERT_TRUE(thirdBandSlope(rough));
    EXPECT_FALSE(thirdBandSlope(rough)->judged());
    ThirdBandStretch still;
    for (int k = 0; k < 20; ++k) thirdBandAdd(still, "L8Q", 30.0 * k, {4.0, 0.0});
    EXPECT_FALSE(thirdBandSlope(still)) << "no change at all";
}

// ---------------------------------------------------------------------------
// 3. The station
// ---------------------------------------------------------------------------

namespace {

/// Eight satellites over twenty epochs, of which the first @p bad carry E6 in the E5a column: the last epoch's reading.
ThirdBandStation station(int bad, Columns sound = {}, int n = 20) {
    ThirdBandStore store;
    ThirdBandStation out;
    for (int k = 0; k < n; ++k) {
        std::vector<RinexObservation> recs;
        for (int s = 0; s < 8; ++s) {
            Columns c = sound;
            if (s < bad) c.e5a = kE6;
            recs.push_back(record("E" + std::to_string(11 + s), 30.0 * k, c, 1.0e-3 + 1.0e-4 * s));
        }
        std::vector<const RinexObservation*> ptrs;
        for (const RinexObservation& o : recs) ptrs.push_back(&o);
        out = thirdBandStation(store, ptrs, {"L1C", "L5Q"}, 30.0 * k, Cfg{});
    }
    return out;
}

ThirdBandReading reading(char digit, int judged, int over) {
    ThirdBandReading r;
    r.digit = digit;
    r.up = r.judged = judged;
    r.over = over;
    return r;
}

}  // namespace

TEST(ThirdBandVerdicts, ThreeOfEightWrongSatellitesFireAndTwoDoNot) {
    const ThirdBandStation two = station(2), three = station(3), none = station(0);
    EXPECT_EQ(none.main.judged, 8);
    EXPECT_TRUE(none.main.passes());
    EXPECT_NEAR(none.main.d3, 0.0, 1e-4);
    EXPECT_EQ(two.main.over, 2);
    EXPECT_FALSE(two.main.fires());
    EXPECT_FALSE(two.main.passes()) << "neither: one wrong satellite is enough to withhold the pass";
    EXPECT_TRUE(three.main.fires());
    EXPECT_NEAR(three.main.d3, 0.275, 1e-3);
}

TEST(ThirdBandVerdicts, E5IsReadWhereTheStationHasItAndE5bBesideIt) {
    Columns both;
    both.e5b = kE5b;
    Columns e5b_alone = both;
    e5b_alone.e5 = 0.0;
    const ThirdBandStation a = station(3, both), b = station(3, e5b_alone), c = station(3);
    EXPECT_EQ(a.main.digit, '8');
    EXPECT_EQ(a.other.digit, '7');
    EXPECT_TRUE(a.other.fires()) << "E5a is wrong, and both say so";
    EXPECT_EQ(b.main.digit, '7');
    EXPECT_EQ(b.other.digit, 0);
    EXPECT_TRUE(b.main.fires());
    EXPECT_EQ(c.other.digit, 0);
    ThirdBandStore store;
    EXPECT_EQ(thirdBandStation(store, {}, {"L1C"}, 0.0, Cfg{}).main.digit, 0) << "the model has not chosen two bands";
}

TEST(ThirdBandVerdicts, WhichBandIsWrong) {
    const ThirdBandReading none, fires = reading('8', 6, 3), passes = reading('8', 3, 0), unclear = reading('8', 6, 2);
    const ThirdBandReading b_pass = reading('7', 3, 0), b_fire = reading('7', 6, 4), b_unclear = reading('7', 6, 1);
    const struct {
        ThirdBandReading main, other;
        int judged, failed;   // the Doppler's
        BandIdentityThird says;
        const char* witness;
    } table[] = {
        {none, none, 0, 0, BandIdentityThird::Silent, ""},
        {unclear, none, 0, 0, BandIdentityThird::Silent, ""},
        {reading('8', 2, 0), none, 0, 0, BandIdentityThird::Silent, ""},
        {passes, none, 0, 0, BandIdentityThird::Pass, ""},
        {passes, b_fire, 0, 0, BandIdentityThird::Pass, ""},   // the E5b column is wrong: E5 is the one that speaks
        {fires, none, 0, 0, BandIdentityThird::Fire, "not_told"},
        {fires, b_unclear, 0, 0, BandIdentityThird::Fire, "not_told"},
        {fires, none, 2, 0, BandIdentityThird::Fire, "not_told"},   // the Doppler judges two satellites: no word
        {fires, b_fire, 0, 0, BandIdentityThird::Fire, "E5b"},
        {fires, none, 6, 1, BandIdentityThird::Fire, "doppler"},
        {fires, none, 3, 0, BandIdentityThird::Cleared, "doppler"},
        {fires, b_fire, 3, 0, BandIdentityThird::Cleared, "doppler"},
        {fires, b_pass, 0, 0, BandIdentityThird::Cleared, "E5b"},
        {fires, b_pass, 6, 1, BandIdentityThird::Cleared, "E5b"},   // the Doppler trigger parks by its own rule
    };
    for (std::size_t k = 0; k < std::size(table); ++k) {
        const ThirdBandVerdict v = thirdBandVerdict({table[k].main, table[k].other}, table[k].judged, table[k].failed);
        EXPECT_EQ(static_cast<int>(v.says), static_cast<int>(table[k].says)) << k;
        EXPECT_STREQ(v.witness, table[k].witness) << k;
    }
}

// ---------------------------------------------------------------------------
// 4. The runs of epochs
// ---------------------------------------------------------------------------

namespace {

Cfg parking() {
    Cfg c;
    c.response = BandIdentityResponse::Park;
    c.third_band = true;
    return c;
}

}  // namespace

TEST(ThirdBandStep, AFireParksAtOnceAndAClearedOneDoesNot) {
    net::BandIdentityMemo m;
    EXPECT_EQ(bandIdentityStep(m, 0, 0, 1000.0, parking(), BandIdentityThird::Cleared), BandIdentityEdge::None);
    EXPECT_EQ(bandIdentityStep(m, 0, 0, 1030.0, parking(), BandIdentityThird::Fire), BandIdentityEdge::Park);
    EXPECT_EQ(bandIdentityStep(m, 0, 0, 1060.0, parking(), BandIdentityThird::Fire), BandIdentityEdge::None);
    Cfg trace = parking();
    trace.response = BandIdentityResponse::Off;
    net::BandIdentityMemo n;
    EXPECT_EQ(bandIdentityStep(n, 0, 0, 1000.0, trace, BandIdentityThird::Fire), BandIdentityEdge::None);
    EXPECT_LT(n.parked_from_s, 0.0);
}

TEST(ThirdBandStep, TheReturnIsSixHundredSecondsOfPasses) {
    for (const BandIdentityThird clean : {BandIdentityThird::Pass, BandIdentityThird::Cleared}) {
        net::BandIdentityMemo m;
        m.parked_from_s = 500.0;
        for (int k = 0; k < 10; ++k) bandIdentityStep(m, 0, 0, 1000.0 + 30.0 * k, parking(), clean);
        bandIdentityStep(m, 0, 0, 1300.0, parking(), BandIdentityThird::Silent);   // starts again
        for (int k = 0; k < 20; ++k)
            EXPECT_EQ(bandIdentityStep(m, 0, 0, 1330.0 + 30.0 * k, parking(), clean), BandIdentityEdge::None) << k;
        EXPECT_EQ(bandIdentityStep(m, 0, 0, 1930.0, parking(), clean), BandIdentityEdge::Return);
    }
}

TEST(ThirdBandStep, AFailingDopplerIsNoCleanEpochWhateverTheThirdBandSays) {
    net::BandIdentityMemo m;
    m.parked_from_s = 500.0;
    bandIdentityStep(m, 0, 0, 1000.0, parking(), BandIdentityThird::Pass);
    EXPECT_DOUBLE_EQ(m.clean_from_s, 1000.0);
    bandIdentityStep(m, 6, 1, 1030.0, parking(), BandIdentityThird::Pass);
    EXPECT_LT(m.clean_from_s, 0.0);
}

// ---------------------------------------------------------------------------
// 5. The seam
// ---------------------------------------------------------------------------

namespace {

std::string keys(const std::string& more) {
    return "    \"trace_events\": true,\n    \"band_identity\": { \"third_band\": true, " + more + " },\n";
}

/// A station whose model has chosen Galileo L1C and L5Q, with eight satellites; GPS without a second band beside them.
struct Rig {
    TestSupport::LoadedConfig        loaded;
    LogManager                       lm;
    std::unique_ptr<ProductParser>   pp;
    std::unique_ptr<RinexParser>     rp;
    fs::path                         trace_dir;
    std::ostringstream               text;
    std::shared_ptr<spdlog::logger>  log;
    std::unique_ptr<NetworkTestRun>  fx;
    SyncedEpoch                      in, scratch;
    int                              epoch{ 0 };

    Rig(const std::string& tag, const std::string& extra) : loaded(TestSupport::loadNetworkConfigCapturing("bi3_" + tag, extra)) {
        EXPECT_TRUE(loaded.ok) << loaded.text;
        const GnssConfig& cfg = loaded.config;
        log = std::make_shared<spdlog::logger>("bi3_" + tag, std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
        trace_dir = gnss_test::tempDir() / ("bi3_" + tag);
        fs::create_directories(trace_dir);
        fx = std::make_unique<NetworkTestRun>(cfg, log, trace_dir);
        fx->traces().openAll(cfg, cfg.getNetworkConfig(), cfg.getGlobalVtecShConfig(), /*sh_model=*/nullptr,
                             /*cl_trace_armed=*/false, log);
        pp = std::make_unique<ProductParser>(cfg, lm);
        rp = std::make_unique<RinexParser>(cfg, lm, *pp);
        auto& st = fx->setup().stations;
        st.resize(1);
        st[0].name = "AAAA";
        st[0].model = std::make_unique<PppModel>(cfg, *pp, lm, *rp);
        EXPECT_EQ(st[0].model->restoreCanonicalSignals({{"Galileo", "E1", 'L', "L1C"}, {"Galileo", "E5a", 'L', "L5Q"}}), 2u);
    }

    /// The next epoch, 30 s after the last: the first @p bad satellites' columns are @p wrong, the others' @p sound.
    const SyncedEpoch& step(int bad, const Columns& wrong, const Columns& sound = {}) {
        in = SyncedEpoch{};
        const double t = 30.0 * epoch++;
        in.time = GnssTime{2313, 259200.0 + t};
        for (int s = 0; s < 8; ++s)
            in.by_station["AAAA"].push_back(record("E" + std::to_string(11 + s), t, s < bad ? wrong : sound, 1.0e-3 + 1.0e-4 * s));
        RinexObservation gps;
        gps.satellite = "G05";
        gps.system = System::GPS;
        gps.measurements["L1C"] = 1.2e8;
        in.by_station["AAAA"].push_back(gps);
        return networkBandIdentity(fx->run(), in, scratch);
    }

    bool parked() {
        const auto& rows = fx->ctx().entities.stations;
        const auto it = rows.find(StationId{0});
        if (it == rows.end()) return false;
        const auto mit = it->second.band_identity.find(System::Galileo);
        return mit != it->second.band_identity.end() && mit->second.parked_from_s >= 0.0;
    }

    const ThirdBandTally& tally() { return fx->ctx().counters.bid.at({0, System::Galileo}).third; }

    int events(const std::vector<std::string>& parts) {
        fx->traces().closeAll();
        std::ifstream f(trace_dir / "network_events.csv");
        int n = 0;
        for (std::string line; std::getline(f, line);) {
            bool all = true;
            for (const std::string& p : parts) all = all && line.find(p) != std::string::npos;
            n += all ? 1 : 0;
        }
        return n;
    }

    std::string runEnd() {
        NetworkRun& run = fx->run();
        const NetworkRunEndInputs inputs{run.engines, run.emit, run.timing, run.closed_loop};
        const NetworkRunEndView view{fx->ctx(), fx->config(), log, fx->traces(), fx->setup(), inputs, /*loop_ms=*/0.0};
        EXPECT_EQ(networkBandIdentityRunEnd(view), 0);
        log->flush();
        return text.str();
    }
};

Columns e6() {
    Columns c;
    c.e5a = kE6;
    return c;
}

}  // namespace

TEST(ThirdBandSeam, AWrongSecondBandParksTheStationsGalileoWhenTenMinutesAreRead) {
    Rig r("park", keys("\"trace\": true, \"response\": \"park\""));
    for (int k = 0; k < 19; ++k) EXPECT_EQ(&r.step(4, e6()), &r.in) << k;
    const SyncedEpoch& out = r.step(4, e6());   // the twentieth epoch
    EXPECT_TRUE(r.parked());
    ASSERT_EQ(out.by_station.at("AAAA").size(), 1u) << "its GPS stays";
    EXPECT_EQ(out.by_station.at("AAAA")[0].satellite, "G05");
    EXPECT_EQ(r.in.by_station.at("AAAA").size(), 9u);
    EXPECT_EQ(r.tally().parks, 1);
    EXPECT_EQ(r.tally().epochs_fired, 1);
    EXPECT_EQ(r.events({"band_identity_third_fire", "AAAA", "band3=E5;judged=8;over=4;bands=not_told"}), 1);
    EXPECT_EQ(r.events({"band_identity_park", "AAAA", "cons=Galileo;whole_station=0;trigger=third_band", "bands=not_told"}), 1);
    const std::string text = r.runEnd();
    EXPECT_TRUE(TestSupport::contains(text, "AAAA Galileo FIRED by its third band (E5) at 1 of 1 judged epoch(s)")) << text;
    EXPECT_TRUE(TestSupport::contains(text, "parked by the Doppler 0, by the third band 1")) << text;
    EXPECT_TRUE(TestSupport::contains(text, "AAAA E5 5% 0.27")) << text;   // one judged epoch of twenty
    EXPECT_TRUE(TestSupport::contains(text, "not told")) << text;
}

TEST(ThirdBandSeam, AsAnInstrumentItWithholdsNothing) {
    Rig r("trace", keys("\"trace\": true"));
    for (int k = 0; k < 30; ++k) EXPECT_EQ(&r.step(4, e6()), &r.in) << k;
    EXPECT_FALSE(r.parked());
    EXPECT_EQ(r.tally().epochs_fired, 11);
    EXPECT_EQ(r.events({"band_identity_third_fire"}), 1) << "one row where it starts";
}

TEST(ThirdBandSeam, ASoundStationPassesAndIsNotNamed) {
    Rig r("sound", keys("\"response\": \"park\""));
    for (int k = 0; k < 40; ++k) EXPECT_EQ(&r.step(2, e6()), &r.in) << k;   // two wrong satellites are not three
    EXPECT_EQ(r.tally().epochs_judged, 21);
    EXPECT_EQ(r.tally().epochs_fired, 0);
    const std::string text = r.runEnd();
    EXPECT_TRUE(TestSupport::contains(text, "1 of 1 station(s) judged, 0 fired")) << text;
    EXPECT_TRUE(TestSupport::contains(text, "Galileo: the Doppler does not judge 1 of 1 station(s): AAAA; NOT COVERED by the "
                                            "third band either: none.")) << text;
    EXPECT_TRUE(TestSupport::contains(text, "GPS: the Doppler does not judge 1 of 1 station(s): AAAA; NOT COVERED: AAAA.")) << text;
    EXPECT_FALSE(TestSupport::contains(text, "FIRED")) << text;
    EXPECT_FALSE(TestSupport::contains(text, "EDGES")) << text;
    EXPECT_EQ(r.events({"band_identity"}), 0);
}

TEST(ThirdBandSeam, AStationTheThirdBandHardlyJudgesIsNamedAsNotCovered) {
    Rig r("blind", keys("\"trace\": true"));
    for (int k = 0; k < 24; ++k) r.step(0, e6());   // judged from the twentieth epoch
    EXPECT_EQ(r.tally().epochs_judged, 5);
    EXPECT_TRUE(TestSupport::contains(r.runEnd(), "NOT COVERED by the third band either: AAAA 21%.")) << r.text.str();
    Rig off("blind_off", keys("\"trace\": true, \"doppler\": false"));
    Columns none;   // no third band
    none.e5 = 0.0;
    for (int k = 0; k < 24; ++k) off.step(0, e6(), none);
    EXPECT_TRUE(TestSupport::contains(off.runEnd(), "Galileo: the Doppler (off) does not judge 1 of 1 station(s): AAAA; NOT "
                                                    "COVERED by the third band either: AAAA.")) << off.text.str();
}

TEST(ThirdBandSeam, AWrongThirdColumnIsReportedAndNothingIsWithheld) {
    Columns e5_wrong;   // the E5 column carries E6; E5a and E5b are sound
    e5_wrong.e5 = kE6;
    e5_wrong.e5b = kE5b;
    Rig r("third", keys("\"response\": \"park\""));
    for (int k = 0; k < 30; ++k) EXPECT_EQ(&r.step(8, e5_wrong), &r.in) << k;
    EXPECT_FALSE(r.parked());
    EXPECT_EQ(r.tally().epochs_fired, 11);
    EXPECT_EQ(r.tally().epochs_cleared, 11);
    EXPECT_EQ(r.events({"band_identity_third_fire", "bands=cleared_by_E5b"}), 1);
    const std::string text = r.runEnd();
    EXPECT_TRUE(TestSupport::contains(text, "its E5 column is not E5")) << text;
    EXPECT_TRUE(TestSupport::contains(text, "at 11 of them the two modelled bands were cleared")) << text;
}

TEST(ThirdBandSeam, TheDopplerClearsTheModelledBandsOnlyWhereItIsOn) {
    Columns wrong;   // the E5 column carries E6, no E5b; the Dopplers are sound
    wrong.e5 = kE6;
    wrong.doppler = true;
    Rig on("dop_on", keys("\"response\": \"park\""));
    Rig off("dop_off", keys("\"response\": \"park\", \"doppler\": false"));
    for (int k = 0; k < 20; ++k) {
        on.step(8, wrong);
        off.step(8, wrong);
    }
    EXPECT_FALSE(on.parked());
    EXPECT_EQ(on.events({"band_identity_third_fire", "bands=cleared_by_doppler"}), 1);
    EXPECT_TRUE(off.parked()) << "nothing else can say which band is wrong";
}

TEST(ThirdBandSeam, TheStationReturnsAfterSixHundredSecondsOfPasses) {
    Rig r("return", keys("\"trace\": true, \"response\": \"park\", \"doppler\": false"));
    for (int k = 0; k < 24; ++k) r.step(4, e6());
    ASSERT_TRUE(r.parked());
    // The columns carry E5a again.  The four stretches begin again, and the four sound satellites pass the station.
    int n = 0;
    while (r.parked() && n < 100) {
        r.step(0, e6());
        ++n;
    }
    EXPECT_EQ(n, 21) << "the clean run is 600 s old twenty epochs after its first";
    EXPECT_EQ(r.fx->ctx().counters.bid.at({0, System::Galileo}).returns, 1);
    EXPECT_EQ(r.events({"band_identity_return", "AAAA", "third_judged=8;clean_s=600"}), 1);
    EXPECT_EQ(r.events({"band_identity_third_pass"}), 0) << "the park and the return are the record";
}

TEST(ThirdBandSeam, OffItKeepsNoStretch) {
    Rig r("off", "    \"trace_events\": true,\n    \"band_identity\": { \"response\": \"park\" },\n");
    for (int k = 0; k < 30; ++k) EXPECT_EQ(&r.step(8, e6()), &r.in);
    EXPECT_TRUE(r.fx->ctx().entities.stations.empty());
    EXPECT_EQ(r.tally().digit, 0);
    EXPECT_FALSE(TestSupport::contains(r.runEnd(), "third band,")) << r.text.str();
}
