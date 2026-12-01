/**
 * @file test_antenna_miss_warning.cpp
 * @brief Unit tests for the run-start warning of a receiver antenna with no ATX
 *        entry (Antenna::receiverAntennaMissText).
 *
 * The per-observation correction path records an unmatched receiver antenna at
 * trace level only, so a run with a type missing from the antenna file applies no
 * receiver phase-centre offset or variation without a visible message.  The PPP
 * setup prints this sentence instead.  These tests lock its condition: (1) a type
 * absent from the list yields the sentence with the type and the file, (2) an exact
 * match yields nothing, (3) a match through the radome NONE fallback yields nothing
 * (that station is calibrated), (4) a blank header field yields the sentence with a
 * placeholder.  The type strings are in the form RinexParser hands over: the 20
 * header columns with trailing blanks removed (ADEL's "Unknown" field arrives as
 * "Unknown", a blank field as "").
 */

#include <gtest/gtest.h>

#include "model/Antenna.hpp"
#include "products/ProductTypes.hpp"

#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

// A 20-char RINEX receiver antenna field: a 16-char model region and a 4-char radome.
std::string rxField(const std::string& model, const std::string& radome) {
    std::string s = model.substr(0, std::min<size_t>(16, model.size()));
    s.append(16 - s.size(), ' ');
    std::string r = radome.substr(0, std::min<size_t>(4, radome.size()));
    r.append(4 - r.size(), ' ');
    return s + r;
}

// Receiver entries in the underscore-normalized "<model>_<radome>" form of ProductParser.
std::vector<AntennaData> makeAntennas() {
    std::vector<AntennaData> v;
    AntennaData a; a.type = "JAVRINGANT_G5T_NONE"; v.push_back(a);
    AntennaData b; b.type = "TRM59800.00_NONE";    v.push_back(b);
    return v;
}

const std::string kAtx = "data/static/atx/igs20.atx";

} // namespace

// (1) An antenna type the file does not hold: the sentence names it, the file and the consequence.
TEST(AntennaMissWarning, UnknownTypeWarns) {
    const std::string w = Antenna::receiverAntennaMissText(
        makeAntennas(), "Unknown", /*enable_type_substitution=*/false, kAtx);
    ASSERT_FALSE(w.empty());
    EXPECT_NE(w.find("'Unknown'"), std::string::npos) << w;
    EXPECT_NE(w.find(kAtx), std::string::npos) << w;
    EXPECT_NE(w.find("no receiver phase-centre offset or variation"), std::string::npos) << w;
}

// (2) An exact match: no sentence.
TEST(AntennaMissWarning, ExactMatchIsSilent) {
    EXPECT_TRUE(Antenna::receiverAntennaMissText(
        makeAntennas(), rxField("JAVRINGANT_G5T", "NONE"), false, kAtx).empty());
}

// (3) An uncalibrated radome on a known antenna matches its NONE entry: no sentence.
TEST(AntennaMissWarning, RadomeFallbackMatchIsSilent) {
    EXPECT_TRUE(Antenna::receiverAntennaMissText(
        makeAntennas(), rxField("TRM59800.00", "SCIS"), false, kAtx).empty());
}

// (4) A blank header field: the sentence, with a placeholder for the type.
TEST(AntennaMissWarning, BlankTypeWarns) {
    const std::string w = Antenna::receiverAntennaMissText(
        makeAntennas(), std::string{}, false, kAtx);
    ASSERT_FALSE(w.empty());
    EXPECT_NE(w.find("'<blank>'"), std::string::npos) << w;
}
