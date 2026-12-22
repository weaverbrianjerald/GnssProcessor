/**
 * @file test_satellite_pcv_azimuth.cpp
 * @brief The azimuth at which a satellite's PCV table is read (model_corrections.satellite_pcv_azimuth_from_y).
 *
 * The ANTEX 1.4 format counts a satellite antenna's azimuth from the body Y axis toward the X axis: 0 along +Y,
 * 90 along +X.  With the key on, Antenna::getAntennaCorrection reads the table at that angle.  With it off (the
 * default) the angle is counted from X toward Y, the mirror image, so the +X and +Y directions swap their values.
 *
 * The table is E11's own on E5a (igs20.atx, a Galileo IOV satellite), its rows at 0, 90, 180 and 270 degrees as
 * printed there.  The geometry is laid so that the body axes are axes of the Earth-fixed frame: the satellite on
 * the +X axis of the frame, the Sun far along +Z, hence body Z = -X, body X = +Z, body Y = +Y.
 *
 * A network's products say which reading they were made with (satpcvaz=y on the S line, written only with the key on),
 * and a user on the other reading is warned, in both directions.
 *
 * Suite: SatellitePcvAzimuth.
 *
 * @see test_antenna_model.cpp  Antenna::interpolatePcv and the ATX parser
 */

#include <gtest/gtest.h>

#include "app/ClosedLoopUser.hpp"
#include "common/Constants.hpp"
#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "model/Antenna.hpp"
#include "network/solve/Sbasis.hpp"          // kWindUpYawModelId
#include "network/state/RunContext.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

#include <spdlog/sinks/ostream_sink.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

/// One ANTEX line: the text padded to column 60, then the label.
std::string line(std::string text, const std::string& label) {
    text.resize(60, ' ');
    return text + label + "\n";
}

/// The ATX text of two satellites: E11 with its own E5a rows, E12 with a table that has no azimuth sectors.
std::string atxText() {
    std::string s;
    s += line("     1.4            M", "ANTEX VERSION / SYST");
    s += line("A", "PCV TYPE / REFANT");
    s += line("", "END OF HEADER");
    s += line("", "START OF ANTENNA");
    s += line("GALILEO-1           E11                 E101      2011-060A", "TYPE / SERIAL NO");
    s += line("    90.0", "DAZI");
    s += line("     0.0  15.0   1.0", "ZEN1 / ZEN2 / DZEN");
    s += line("     1", "# OF FREQUENCIES");
    s += line("  2011    10    21     0     0    0.0000000", "VALID FROM");
    s += line("   E05", "START OF FREQUENCY");
    s += line("   -169.80     25.85    947.58", "NORTH / EAST / UP");
    s += "   NOAZI   -0.28   -0.26   -0.21   -0.14   -0.05    0.03    0.11    0.16    0.20    0.20    0.18    0.13"
         "    0.06   -0.05   -0.19   -0.33\n";
    s += "     0.0   -0.28   -0.28   -0.25   -0.22   -0.18   -0.14   -0.11   -0.09   -0.07   -0.06   -0.06   -0.07"
         "   -0.09   -0.12   -0.18   -0.24\n";
    s += "    90.0   -0.28   -0.25   -0.15    0.05    0.37    0.79    1.29    1.87    2.51    3.18    3.89    4.63"
         "    5.41    6.22    7.08    7.94\n";
    s += "   180.0   -0.28   -0.25   -0.19   -0.10    0.00    0.11    0.20    0.28    0.32    0.32    0.29    0.21"
         "    0.10   -0.05   -0.22   -0.39\n";
    s += "   270.0   -0.28   -0.26   -0.25   -0.29   -0.42   -0.65   -0.99   -1.45   -2.02   -2.70   -3.48   -4.35"
         "   -5.32   -6.39   -7.55   -8.71\n";
    s += "   360.0   -0.28   -0.28   -0.25   -0.22   -0.18   -0.14   -0.11   -0.09   -0.07   -0.06   -0.06   -0.07"
         "   -0.09   -0.12   -0.18   -0.24\n";
    s += line("   E05", "END OF FREQUENCY");
    s += line("", "END OF ANTENNA");
    s += line("", "START OF ANTENNA");
    s += line("GALILEO-1           E12                 E102      2011-060B", "TYPE / SERIAL NO");
    s += line("     0.0", "DAZI");
    s += line("     0.0  15.0   5.0", "ZEN1 / ZEN2 / DZEN");
    s += line("     1", "# OF FREQUENCIES");
    s += line("  2011    10    21     0     0    0.0000000", "VALID FROM");
    s += line("   E05", "START OF FREQUENCY");
    s += line("   -169.80     25.85    947.58", "NORTH / EAST / UP");
    s += "   NOAZI    0.50    1.50    2.50    3.50\n";
    s += line("   E05", "END OF FREQUENCY");
    s += line("", "END OF ANTENNA");
    return s;
}

/// The configuration of @p json_text.
void load(GnssConfig& cfg, LogManager& lm, const std::string& json_text) {
    const auto path = gnss_test::tempDir() / "satellite_pcv_azimuth.json";
    { std::ofstream(path) << json_text; }
    ASSERT_TRUE(cfg.loadFromJson(path, lm));
}

/// An Antenna on the two tables above with the satellite PCV as the one correction left on, the key at @p from_y.
struct Rig {
    LogManager lm;
    GnssConfig cfg;
    std::unique_ptr<ProductParser> pp;
    std::unique_ptr<RinexParser> rp;
    std::unique_ptr<Antenna> ant;

    explicit Rig(bool from_y) {
        const auto dir = gnss_test::tempDir() / "gnss_satellite_pcv_azimuth";
        std::filesystem::create_directories(dir);
        for (const char* n : {"gnss_processor", "antenna", "antenna_model", "product_parser", "product_cache"})
            spdlog::drop(n);
        lm.initialize(dir, LogLevel::Warn);
        load(cfg, lm, std::string("{ \"model_corrections\": { \"enable_satellite_pco\": false, "
                                  "\"enable_receiver_pco\": false, \"enable_receiver_pcv\": false, "
                                  "\"enable_phase_windup\": false, \"satellite_pcv_azimuth_from_y\": ")
                              + (from_y ? "true" : "false") + " } }\n");
        const auto atx = dir / "two_satellites.atx";
        { std::ofstream(atx) << atxText(); }
        cfg.setProductPaths({ atx });
        pp = std::make_unique<ProductParser>(cfg, lm);
        rp = std::make_unique<RinexParser>(cfg, lm, *pp);
        ProductCache& cache = ProductCache::getInstance();
        cache.clearCache();
        pp->loadProducts();
        EXPECT_TRUE(cache.loadProducts(*pp, lm));
        ant = std::make_unique<Antenna>(cfg, *pp, lm, *rp);
    }
    ~Rig() {
        ant.reset();                                  // it refers to the cache's list
        ProductCache::getInstance().clearCache();
    }

    /// The correction (mm) of a signal that leaves @p sat at @p nadir_deg toward the body direction @p bx, @p by.
    double mm(const std::string& sat, double nadir_deg, double bx, double by) {
        const double n = nadir_deg * Constants::PI / 180.0, h = std::hypot(bx, by);
        const Eigen::Vector3d sat_pos(29600.0e3, 0.0, 0.0);
        const Eigen::Vector3d dir(-std::cos(n), std::sin(n) * by / h, std::sin(n) * bx / h);
        GnssTime t;
        t.week = 2420;
        t.tow  = 86400.0;
        return 1000.0 * ant->getAntennaCorrection(sat, "C5Q", System::Galileo, sat_pos + 24000.0e3 * dir, sat_pos,
                                                  Eigen::Vector3d(0.0, 3600.0, 0.0), 45.0, 10.0, "", t,
                                                  Eigen::Vector3d(0.0, 0.0, 1.5e11), false);
    }
};

/// The snapshot fingerprint of @p cfg (one station, the pivot).
std::uint64_t fingerprint(const GnssConfig& cfg) {
    NetworkRunContext ctx(cfg, cfg.getNetworkConfig());
    ctx.carry.snap_path = "state_snapshot.snap";      // the builder does nothing without a path
    std::vector<NetStation> st(1);
    st[0].name = "AAAA";
    st[0].is_pivot = true;
    networkSnapshotFingerprint(ctx, cfg, st);
    return ctx.carry.live_fingerprint;
}

/// The header a network with the contract @p c writes, as text, and the contract read back from it in @p parsed.
std::string header(const SbasisContract& c, SbasisContract& parsed) {
    const std::string path = gnss_test::tempPath("satellite_pcv_azimuth_products.txt").string();
    { NetworkProductWriter w(path, c); EXPECT_TRUE(w.good()); }
    bool ok = false;
    NetworkProductReader::read(path, &parsed, &ok);
    EXPECT_TRUE(ok);
    EXPECT_TRUE(parsed.present);
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

/// The contract of a network whose tables were read at @p from_y, on the wind-up of @p user so that nothing else differs.
SbasisContract contractOf(const GnssConfig& user, bool from_y) {
    SbasisContract c;
    c.present                    = true;
    c.decl.reference_receiver_id = "REF100XXX";
    c.decl.windup_yaw_model_id   = kWindUpYawModelId;
    c.windup_mode                = windUpModeOf(user);
    c.apriori_product_id         = "TESTPRODUCT";
    c.disc_threshold_m           = 0.05;
    c.sat_pcv_azimuth_from_y     = from_y;
    return c;
}

/// @p text without the one occurrence of @p part, which must be there.
std::string without(std::string text, const std::string& part) {
    const std::size_t at = text.find(part);
    EXPECT_NE(at, std::string::npos) << part;
    if (at != std::string::npos) text.erase(at, part.size());
    return text;
}

}  // namespace

// The angle itself on the four axis directions and halfway between X and Y, where both counts agree.
TEST(SatellitePcvAzimuth, TheAngleOnTheBodyAxes) {
    struct Case { double x, y, from_y, from_x; };
    for (const Case& c : { Case{ 0, 1, 0, 90 }, Case{ 1, 0, 90, 0 }, Case{ 0, -1, 180, 270 }, Case{ -1, 0, 270, 180 },
                           Case{ 1, 1, 45, 45 }, Case{ -1, -1, 225, 225 } }) {
        const Eigen::Vector3d los(0.1 * c.x, 0.1 * c.y, 0.99);
        EXPECT_NEAR(Antenna::satellitePcvAzimuth(los, true), c.from_y, 1e-10) << c.x << " " << c.y;
        EXPECT_NEAR(Antenna::satellitePcvAzimuth(los, false), c.from_x, 1e-10) << c.x << " " << c.y;
    }
}

// The key on: a signal toward the body's +X reads E11's row at 90 degrees, one toward +Y the row at 0.
TEST(SatellitePcvAzimuth, OnReadsTheTableAsTheFormatDefinesIt) {
    Rig rig(true);
    EXPECT_NEAR(rig.mm("E11", 10.0, 1, 0), 3.89, 1e-6);
    EXPECT_NEAR(rig.mm("E11", 10.0, 0, 1), -0.06, 1e-6);
    EXPECT_NEAR(rig.mm("E11", 10.0, -1, 0), -3.48, 1e-6);
    EXPECT_NEAR(rig.mm("E11", 10.0, 0, -1), 0.29, 1e-6);
}

// The key off: the mirror image.  +X and +Y swap their values, and so do -X and -Y.
TEST(SatellitePcvAzimuth, OffReadsTheMirrorImage) {
    Rig rig(false);
    EXPECT_NEAR(rig.mm("E11", 10.0, 1, 0), -0.06, 1e-6);
    EXPECT_NEAR(rig.mm("E11", 10.0, 0, 1), 3.89, 1e-6);
    EXPECT_NEAR(rig.mm("E11", 10.0, -1, 0), 0.29, 1e-6);
    EXPECT_NEAR(rig.mm("E11", 10.0, 0, -1), -3.48, 1e-6);
}

// Halfway between +X and +Y both counts read the same value, and a table without azimuth sectors always does.
TEST(SatellitePcvAzimuth, WhereTheTwoReadingsAgree) {
    double mid[2], flat_x[2], flat_y[2];
    for (const bool on : { false, true }) {
        Rig rig(on);
        mid[on]    = rig.mm("E11", 10.0, 1, 1);
        flat_x[on] = rig.mm("E12", 10.0, 1, 0);
        flat_y[on] = rig.mm("E12", 10.0, 0, 1);
    }
    EXPECT_NEAR(mid[0], 0.5 * (3.89 - 0.06), 1e-6);
    EXPECT_NEAR(mid[1], mid[0], 1e-9);
    EXPECT_NEAR(flat_x[0], 2.5, 1e-6);
    EXPECT_EQ(flat_x[1], flat_x[0]);
    EXPECT_NEAR(flat_y[0], 2.5, 1e-6);
    EXPECT_EQ(flat_y[1], flat_y[0]);
}

// Off unless the file asks for it.  A state snapshot is not resumed across the key, and naming the default keeps the
// fingerprint of a file without the key.
TEST(SatellitePcvAzimuth, TheKeyAndTheSnapshotFingerprint) {
    LogManager lm;
    GnssConfig absent, off, on;
    load(absent, lm, "{ \"model_corrections\": { \"enable_satellite_pcv\": true } }\n");
    load(off, lm, "{ \"model_corrections\": { \"satellite_pcv_azimuth_from_y\": false } }\n");
    load(on, lm, "{ \"model_corrections\": { \"satellite_pcv_azimuth_from_y\": true } }\n");
    EXPECT_FALSE(absent.getModelCorrections().satellite_pcv_azimuth_from_y);
    EXPECT_FALSE(off.getModelCorrections().satellite_pcv_azimuth_from_y);
    EXPECT_TRUE(on.getModelCorrections().satellite_pcv_azimuth_from_y);
    EXPECT_EQ(fingerprint(off), fingerprint(absent));
    EXPECT_NE(fingerprint(on), fingerprint(off));
}

// With the key on the S line carries the word and the legend names it.  Without it the file is byte for byte the one
// before the word existed.
TEST(SatellitePcvAzimuth, TheProductsSayWhichReadingTheyWereMadeWith) {
    LogManager lm;
    GnssConfig cfg;
    load(cfg, lm, "{ \"model_corrections\": { \"enable_satellite_pcv\": true } }\n");
    SbasisContract on, off;
    const std::string with = header(contractOf(cfg, true), on);
    const std::string bare = header(contractOf(cfg, false), off);
    EXPECT_TRUE(on.sat_pcv_azimuth_from_y);
    EXPECT_FALSE(off.sat_pcv_azimuth_from_y);
    EXPECT_EQ(bare.find("satpcvaz"), std::string::npos);
    EXPECT_EQ(without(without(with, "[,satpcvaz=y]"), ",satpcvaz=y"), bare);
}

// A user on the other reading is warned whichever side has the key, and a user on the same reading is not.
TEST(SatellitePcvAzimuth, AUserOnTheOtherReadingIsWarnedInBothDirections) {
    LogManager lm;
    for (const bool user_on : { false, true }) {
        GnssConfig user;
        load(user, lm, std::string("{ \"model_corrections\": { \"satellite_pcv_azimuth_from_y\": ")
                           + (user_on ? "true" : "false") + " } }\n");
        for (const bool network_on : { false, true }) {
            SbasisContract file;
            header(contractOf(user, network_on), file);
            std::ostringstream text;
            spdlog::logger log("satellite_pcv_azimuth", std::make_shared<spdlog::sinks::ostream_sink_mt>(text));
            log.set_pattern("%l %v");
            EXPECT_TRUE(closedLoopUserCheckContract(user, file, "products.txt", "Replay", log));
            log.flush();
            const bool warned = text.str().find("warning Replay: S-basis contract MISMATCH") != std::string::npos;
            EXPECT_EQ(warned, user_on != network_on) << text.str();
            EXPECT_EQ(text.str().find("sat_pcv_azimuth_from_y") != std::string::npos, user_on != network_on) << text.str();
        }
    }
}

// A run that applies no satellite PCV declares no reading of its own.
TEST(SatellitePcvAzimuth, ARunWithoutSatellitePcvDeclaresNoReading) {
    LogManager lm;
    GnssConfig on, none;
    load(on, lm, "{ \"model_corrections\": { \"satellite_pcv_azimuth_from_y\": true } }\n");
    load(none, lm, "{ \"model_corrections\": { \"satellite_pcv_azimuth_from_y\": true, "
                   "\"enable_satellite_pcv\": false } }\n");
    EXPECT_TRUE(satellitePcvAzimuthFromY(on));
    EXPECT_FALSE(satellitePcvAzimuthFromY(none));
}
