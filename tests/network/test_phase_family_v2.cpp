// Unit tests of the phase-family intake (network.phase_families, RinexParser::setObsCodeRenames) on a RINEX 2 file.
// A RINEX 2 file declares one shared two-character type list; the parser translates each code to the engine's
// three-character form per system (Galileo to the X tracking: L1X, L5X, C1X, C5X) and then applies the intake's
// renames, in one place (RinexParser::v2EngineCodes_).  The cases lock: under the table a Galileo member's phase,
// Doppler and signal strength are read under the identity's names, with their values, loss-of-lock flags and
// variances, and the applied list says so; with the codes shared the codes too; without the table (the held-out
// consumer, read as recorded) nothing changes; GPS and a system the file does not observe are untouched; a rename
// whose new name the file also declares keeps both, as for a RINEX 3 file.

#include "network/assembly/PhaseFamily.hpp"

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "../support/TestTempDir.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

using Renames = std::map<System, std::map<std::string, std::string>>;

/// One observation slot of a RINEX 2 record: F14.3, the loss-of-lock digit (blank for none), a blank strength.
std::string slot(std::optional<double> v, char lli = ' ') {
    if (!v) return std::string(16, ' ');
    char b[24];
    std::snprintf(b, sizeof b, "%14.3f%c ", *v, lli);
    return b;
}

/// The records of one satellite: eight slots, five on the first line and three on the second.
std::string satRecord(const std::vector<std::string>& slots) {
    std::string a, b;
    for (std::size_t i = 0; i < slots.size(); ++i) (i < 5 ? a : b) += slots[i];
    return a + "\n" + b + "\n";
}

/// The shared type list of the fixture, in its columns.
const std::vector<std::string> kTypes{"L1", "L2", "C1", "P2", "L5", "C5", "D1", "S1"};

/// A RINEX 2.11 file, type @p sys_type ("M (MIXED)" or "G (GPS)"), of one epoch: G05 always, E11 when @p galileo.
/// E11: L1 with loss-of-lock 1, L5 with loss-of-lock 2, codes C1 and C5, Doppler D1 and strength S1.
std::filesystem::path writeV2(const std::string& name, const char* sys_type, bool galileo) {
    const auto dir = gnss_test::tempDir() / "gnss_phase_family_v2";
    std::filesystem::create_directories(dir);
    const auto path = dir / name;
    char ver[96];
    std::snprintf(ver, sizeof ver, "     2.11           OBSERVATION DATA    %-20s", sys_type);
    std::ofstream f(path);
    f << ver << "RINEX VERSION / TYPE\n"
      << "PFV2                                                        MARKER NAME\n"
         "  3967283.1000   996406.2000  4970111.4000                  APPROX POSITION XYZ\n"
         "        0.0000        0.0000        0.0000                  ANTENNA: DELTA H/E/N\n"
         "     8    L1    L2    C1    P2    L5    C5    D1    S1      # / TYPES OF OBSERV\n"
         "    30.0000                                                 INTERVAL\n"
         "  2026     5    27     0     0    0.0000000     GPS         TIME OF FIRST OBS\n"
         "                                                            END OF HEADER\n"
      << (galileo ? " 26  5 27  0  0  0.0000000  0  2G05E11\n" : " 26  5 27  0  0  0.0000000  0  1G05\n")
      << satRecord({slot(110000000.125), slot(85714285.250), slot(20900000.375), slot(20900002.500), slot(std::nullopt),
                    slot(std::nullopt), slot(-1500.250), slot(47.000)});
    if (galileo)
        f << satRecord({slot(123456789.250, '1'), slot(std::nullopt), slot(23456789.125), slot(std::nullopt),
                        slot(92345678.500, '2'), slot(23456791.375), slot(-1234.500), slot(45.000)});
    return path;
}

/// A configuration whose observation path is @p obs and which reads all four types (the real loader).
void loadConfig(GnssConfig& cfg, LogManager& lm, const std::filesystem::path& obs) {
    const auto jpath = obs.parent_path() / (obs.stem().string() + ".json");
    std::string fwd = obs.string();
    for (char& c : fwd)
        if (c == '\\') c = '/';
    std::ofstream j(jpath);
    j << "{\n  \"processing\": { \"mode\": \"ppp\", \"rinex_types\": \"CLDS\" },\n  \"files\": { \"observation_path\": \"" << fwd << "\" }\n}\n";
    j.close();
    ASSERT_TRUE(cfg.loadFromJson(jpath, lm));
}

/// The Galileo E1 and E5a families: L1X shares L1C, L5X shares L5Q.
PhaseFamilyTable galileoFamilies() {
    return {{*SignalId::fromObsCode(System::Galileo, "L1X"), *SignalId::fromObsCode(System::Galileo, "L1C")},
            {*SignalId::fromObsCode(System::Galileo, "L5X"), *SignalId::fromObsCode(System::Galileo, "L5Q")}};
}

/// The intake's renames as the network setup builds them: phase, Doppler and strength; the codes with @p codes.
Renames intakeRenames(bool codes) {
    Renames r;
    for (const PhaseFamilyRow& f : galileoFamilies()) {
        for (const ObsType ty : {ObsType::Phase, ObsType::Doppler, ObsType::Snr})
            r[System::Galileo][f.member.obsCode(ty)] = f.identity.obsCode(ty);
        if (codes) r[System::Galileo][f.member.obsCode(ObsType::Code)] = f.identity.obsCode(ObsType::Code);
    }
    return r;
}

/// The parse of a fixture, with the renames when given.
struct Parsed {
    LogManager lm;
    GnssConfig cfg;
    std::unique_ptr<ProductParser> pp;
    std::unique_ptr<RinexParser> rp;
};

std::unique_ptr<Parsed> parse(const std::filesystem::path& obs, const std::optional<Renames>& renames) {
    auto p = std::make_unique<Parsed>();
    loadConfig(p->cfg, p->lm, obs);
    p->pp = std::make_unique<ProductParser>(p->cfg, p->lm);
    p->rp = std::make_unique<RinexParser>(p->cfg, p->lm, *p->pp);
    if (renames) p->rp->setObsCodeRenames(*renames);
    EXPECT_TRUE(p->rp->parse());
    return p;
}

const RinexObservation* find(const RinexParser& rp, const std::string& sat) {
    for (const RinexObservation& o : rp.getObservations())
        if (o.satellite == sat) return &o;
    return nullptr;
}

}  // namespace

TEST(PhaseFamilyIntakeV2, UnderTheTableAGalileoMemberIsReadUnderItsIdentity) {
    const auto p = parse(writeV2("pfv2_table.26o", "M (MIXED)", true), intakeRenames(false));
    const RinexParser& rp = *p->rp;
    const RinexObservation* e = find(rp, "E11");
    ASSERT_NE(e, nullptr);
    EXPECT_DOUBLE_EQ(e->measurements.at("L1C"), 123456789.250);
    EXPECT_DOUBLE_EQ(e->measurements.at("L5Q"), 92345678.500);
    EXPECT_DOUBLE_EQ(e->measurements.at("D1C"), -1234.500);
    EXPECT_DOUBLE_EQ(e->measurements.at("S1C"), 45.000);
    EXPECT_DOUBLE_EQ(e->measurements.at("C1X"), 23456789.125) << "the codes keep their names";
    EXPECT_DOUBLE_EQ(e->measurements.at("C5X"), 23456791.375);
    for (const char* gone : {"L1X", "L5X", "D1X", "S1X", "C1C", "C5Q"}) EXPECT_FALSE(e->measurements.count(gone)) << gone;
    EXPECT_EQ(e->lli_flags.at("L1C"), 1) << "the loss of lock under the new name";
    EXPECT_EQ(e->lli_flags.at("L5Q"), 2);
    EXPECT_FALSE(e->lli_flags.count("L1X"));
    const double phase_var = p->cfg.getDefaultMeasurementNoise().phase_std_m * p->cfg.getDefaultMeasurementNoise().phase_std_m;
    EXPECT_DOUBLE_EQ(e->variances.at("L1C"), phase_var) << "the variance under the new name";
    EXPECT_DOUBLE_EQ(e->variances.at("L5Q"), phase_var);
    EXPECT_DOUBLE_EQ(e->variances.at("S1C"), 1.0);
    EXPECT_FALSE(e->variances.count("L5X"));
    const auto applied = rp.appliedObsCodeRenames();
    ASSERT_EQ(applied.size(), 1u) << "Galileo only";
    EXPECT_EQ(applied.at(System::Galileo), (std::vector<std::pair<std::string, std::string>>{
                                               {"L1X", "L1C"}, {"L5X", "L5Q"}, {"D1X", "D1C"}, {"S1X", "S1C"}}));
    EXPECT_EQ(rp.engineObsCodes(System::Galileo),
              (std::vector<std::string>{"L1C", "L2X", "C1X", "C2W", "L5Q", "C5X", "D1C", "S1C"}));
    EXPECT_EQ(rp.getHeader().obs_types.at(System::Galileo), kTypes) << "the header keeps the file's codes";
}

TEST(PhaseFamilyIntakeV2, GpsIsUntouchedUnderTheGalileoTable) {
    const auto with = parse(writeV2("pfv2_gps_with.26o", "M (MIXED)", true), intakeRenames(true));
    const auto without = parse(writeV2("pfv2_gps_without.26o", "M (MIXED)", true), std::nullopt);
    const RinexObservation* a = find(*with->rp, "G05");
    const RinexObservation* b = find(*without->rp, "G05");
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(a->measurements.size(), b->measurements.size());
    for (const char* code : {"L1C", "L2W", "C1C", "C2W", "D1C", "S1C"}) {
        ASSERT_TRUE(a->measurements.count(code)) << code;
        EXPECT_DOUBLE_EQ(a->measurements.at(code), b->measurements.at(code)) << code;
    }
    EXPECT_EQ(with->rp->engineObsCodes(System::GPS), without->rp->engineObsCodes(System::GPS));
}

TEST(PhaseFamilyIntakeV2, WithTheCodesSharedTheCodesAreRenamedToo) {
    const auto p = parse(writeV2("pfv2_codes.26o", "M (MIXED)", true), intakeRenames(true));
    const RinexObservation* e = find(*p->rp, "E11");
    ASSERT_NE(e, nullptr);
    EXPECT_DOUBLE_EQ(e->measurements.at("C1C"), 23456789.125);
    EXPECT_DOUBLE_EQ(e->measurements.at("C5Q"), 23456791.375);
    EXPECT_FALSE(e->measurements.count("C1X"));
    EXPECT_EQ(p->rp->appliedObsCodeRenames().at(System::Galileo).size(), 6u);
}

TEST(PhaseFamilyIntakeV2, WithoutTheTableNothingChanges) {
    // The held-out consumer is read as recorded: its parser gets no table.
    const auto p = parse(writeV2("pfv2_none.26o", "M (MIXED)", true), std::nullopt);
    const RinexObservation* e = find(*p->rp, "E11");
    ASSERT_NE(e, nullptr);
    EXPECT_DOUBLE_EQ(e->measurements.at("L1X"), 123456789.250);
    EXPECT_DOUBLE_EQ(e->measurements.at("L5X"), 92345678.500);
    EXPECT_EQ(e->lli_flags.at("L1X"), 1);
    EXPECT_FALSE(e->measurements.count("L1C"));
    EXPECT_TRUE(p->rp->appliedObsCodeRenames().empty());
    EXPECT_EQ(p->rp->engineObsCodes(System::Galileo),
              (std::vector<std::string>{"L1X", "L2X", "C1X", "C2W", "L5X", "C5X", "D1X", "S1X"}));
}

TEST(PhaseFamilyIntakeV2, ASystemTheFileDoesNotObserveRecordsNoRename) {
    const auto p = parse(writeV2("pfv2_gpsonly.26o", "G (GPS)", false), intakeRenames(false));
    ASSERT_NE(find(*p->rp, "G05"), nullptr);
    EXPECT_TRUE(p->rp->appliedObsCodeRenames().empty()) << "no Galileo satellite, no Galileo rename";
    EXPECT_TRUE(p->rp->engineObsCodes(System::Galileo).empty());
}

TEST(PhaseFamilyIntakeV2, ARenameWhoseNewNameTheFileAlsoDeclaresKeepsBoth) {
    // C2 and P2 of a GPS file are C2L and C2W: a rename of C2L to C2W meets a declared C2W, so both keep their names.
    Renames r;
    r[System::GPS]["C2L"] = "C2W";
    const auto dir = gnss_test::tempDir() / "gnss_phase_family_v2";
    std::filesystem::create_directories(dir);
    const auto path = dir / "pfv2_both.26o";
    {
        std::ofstream f(path);
        f << "     2.11           OBSERVATION DATA    G (GPS)             RINEX VERSION / TYPE\n"
             "PFV2                                                        MARKER NAME\n"
             "  3967283.1000   996406.2000  4970111.4000                  APPROX POSITION XYZ\n"
             "        0.0000        0.0000        0.0000                  ANTENNA: DELTA H/E/N\n"
             "     3    C1    C2    P2                                    # / TYPES OF OBSERV\n"
             "    30.0000                                                 INTERVAL\n"
             "  2026     5    27     0     0    0.0000000     GPS         TIME OF FIRST OBS\n"
             "                                                            END OF HEADER\n"
             " 26  5 27  0  0  0.0000000  0  1G05\n"
          << slot(20900000.375) << slot(20900001.250) << slot(20900002.500) << "\n";
    }
    const auto p = parse(path, r);
    const RinexObservation* g = find(*p->rp, "G05");
    ASSERT_NE(g, nullptr);
    EXPECT_DOUBLE_EQ(g->measurements.at("C2L"), 20900001.250);
    EXPECT_DOUBLE_EQ(g->measurements.at("C2W"), 20900002.500);
    EXPECT_TRUE(p->rp->appliedObsCodeRenames().empty());
    EXPECT_EQ(p->rp->engineObsCodes(System::GPS), (std::vector<std::string>{"C1C", "C2L", "C2W"}));
}
