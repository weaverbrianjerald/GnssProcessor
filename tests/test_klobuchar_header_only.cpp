/**
 * @file test_klobuchar_header_only.cpp
 * @brief ProductParser::parseKlobuchar stops at END OF HEADER and returns what the whole-file loop returned.
 *
 * The reader once kept calling std::getline to the end of the navigation file after END OF HEADER, with every
 * test of a line guarded by the header flag, so nothing after the header was ever used.  It now leaves the loop
 * at that line.  The reference below is the loop of 39d3899, carried verbatim apart from its log calls (which
 * change no value): the whole file read, the header flag, the 'D' exponent normalisation, GPSA / GPSB only, and
 * the size check of exactly eight coefficients.  Two beds:
 *  - a real navigation file: the file named by the environment variable GNSS_KLOBUCHAR_NAV when it is set, else
 *    <project root>/data/2026-145/products/BRDC00IGS_R_20261450000_01D_MN.rnx.  The case skips when neither is
 *    on disk, and a skip means this case DID NOT RUN (a build tree without data/ sets GNSS_KLOBUCHAR_NAV);
 *  - synthetic files: IONOSPHERIC CORR lines after the header, 'D' exponents, a Galileo line, a file without
 *    END OF HEADER (read to its end as before), END OF HEADER inside a comment, a RINEX 4 style body of ION
 *    records (not read before, not read now), CRLF line ends, an empty file.
 * Coefficients are compared through their bits.
 *
 * Suite: KlobucharHeaderOnly.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "products/ProductParser.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifndef GNSS_PROJECT_ROOT
#define GNSS_PROJECT_ROOT ""
#endif

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// The Klobuchar loop of ProductParser::parseKlobuchar at 39d3899, without its log calls: the whole file is
/// read; returns true with eight coefficients, else false with none.
bool referenceKlobuchar(const fs::path& path, std::vector<double>& klobuchar_coeffs) {
    std::ifstream file(path);
    if (!file.is_open()) return false;
    klobuchar_coeffs.clear();
    std::string line;
    bool in_header = true;
    auto parse_coeffs = [&](std::istringstream& iss) {
        double c0, c1, c2, c3;
        if (iss >> c0 >> c1 >> c2 >> c3) {
            if (std::isfinite(c0) && std::isfinite(c1) && std::isfinite(c2) && std::isfinite(c3)) {
                klobuchar_coeffs.push_back(c0);
                klobuchar_coeffs.push_back(c1);
                klobuchar_coeffs.push_back(c2);
                klobuchar_coeffs.push_back(c3);
            }
        }
    };
    while (std::getline(file, line)) {
        if (in_header && line.find("END OF HEADER") != std::string::npos) { in_header = false; continue; }
        if (in_header && line.find("IONOSPHERIC CORR") != std::string::npos) {
            std::string norm = line;
            for (char& c : norm)
                if (c == 'D' || c == 'd') c = 'E';
            std::istringstream iss(norm);
            std::string type;
            iss >> type;
            if (type == "GPSA") parse_coeffs(iss);
            else if (type == "GPSB") parse_coeffs(iss);
        }
    }
    file.close();
    if (klobuchar_coeffs.size() != 8) {
        klobuchar_coeffs.clear();
        return false;
    }
    return true;
}

std::vector<std::uint64_t> bitsOf(const std::vector<double>& v) {
    std::vector<std::uint64_t> b(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) std::memcpy(&b[i], &v[i], sizeof(double));
    return b;
}

/// The parser's result and the reference's on one file: the same return, the same coefficients bit for bit.
void expectSameAsReference(const fs::path& path, const char* what) {
    GnssConfig cfg;
    LogManager log;
    ProductParser parser(cfg, log);
    std::vector<double> got{ -1.0 }, want{ -1.0 };
    const bool ok_got = parser.parseKlobuchar(path, got);
    const bool ok_want = referenceKlobuchar(path, want);
    EXPECT_EQ(ok_got, ok_want) << what;
    EXPECT_EQ(bitsOf(got), bitsOf(want)) << what;
}

fs::path writeFile(const std::string& name, const std::string& text) {
    const fs::path p = gnss_test::tempDir() / name;
    std::ofstream(p, std::ios::binary) << text;
    return p;
}

const char* kVersion = "     3.04           N: GNSS NAV DATA    M: MIXED            RINEX VERSION / TYPE\n";
const char* kGpsa = "GPSA   1.0245E-08  2.2352E-08 -5.9605E-08 -1.1921E-07       IONOSPHERIC CORR\n";
const char* kGpsb = "GPSB   9.0112E+04  1.3107E+05 -6.5536E+04 -5.2429E+05       IONOSPHERIC CORR\n";
const char* kGpsaLate = "GPSA   9.9999E-08  9.9999E-08  9.9999E-08  9.9999E-08       IONOSPHERIC CORR\n";
const char* kEnd = "                                                            END OF HEADER\n";
const char* kBody =
    "G01 2026 05 25 00 00 00 1.234567890123E-04-1.136868377216E-12 0.000000000000E+00\n"
    "     1.300000000000E+01 1.234375000000E+01 4.517688179920E-09 2.115404047025E+00\n";

}  // namespace

TEST(KlobucharHeaderOnly, ARealNavigationFileGivesTheSameCoefficientsAsTheWholeFileLoop) {
    fs::path path;
    if (const char* env = std::getenv("GNSS_KLOBUCHAR_NAV"); env && *env) path = env;
    else path = fs::path(GNSS_PROJECT_ROOT) / "data" / "2026-145" / "products" / "BRDC00IGS_R_20261450000_01D_MN.rnx";
    if (!fs::exists(path))
        GTEST_SKIP() << "NOT RUN: no navigation file at " << path.string() << " (set GNSS_KLOBUCHAR_NAV)";
    std::vector<double> want;
    ASSERT_TRUE(referenceKlobuchar(path, want)) << "the reference finds no eight coefficients in " << path.string();
    expectSameAsReference(path, "real navigation file");
}

TEST(KlobucharHeaderOnly, SyntheticFilesGiveWhatTheWholeFileLoopGave) {
    struct Case { const char* name; std::string text; bool want_ok; };
    const std::string body = std::string(kBody);
    const std::vector<Case> cases = {
        { "plain.rnx", std::string(kVersion) + kGpsa + kGpsb + kEnd + body, true },
        { "late_corr.rnx", std::string(kVersion) + kGpsa + kGpsb + kEnd + body + kGpsaLate + kGpsb + body, true },
        { "d_exponent.rnx", std::string(kVersion) +
              "GPSA   1.0245D-08  2.2352D-08 -5.9605D-08 -1.1921D-07       IONOSPHERIC CORR\n"
              "GPSB   9.0112d+04  1.3107d+05 -6.5536d+04 -5.2429d+05       IONOSPHERIC CORR\n" + kEnd + body, true },
        { "galileo.rnx", std::string(kVersion) +
              "GAL    2.5000E+01  1.5625E-01  1.0742E-02  0.0000E+00       IONOSPHERIC CORR\n" + kGpsa + kGpsb + kEnd +
              body, true },
        { "no_end.rnx", std::string(kVersion) + kGpsa + kGpsb + body + kGpsaLate, false },
        { "no_end_eight.rnx", std::string(kVersion) + body + kGpsa + kGpsb + body, true },
        { "end_in_comment.rnx", std::string(kVersion) +
              "the next block ends at END OF HEADER                        COMMENT\n" + kGpsa + kGpsb + kEnd + body,
              false },
        { "rinex4_ion_records.rnx", std::string("     4.01           N: GNSS NAV DATA    M: MIXED            RINEX VERSION / TYPE\n") +
              kEnd + "> ION G01 LNAV\n    2026 05 25 00 00 00 1.024454832077E-08 2.235174179077E-08\n"
              "    -5.960464477539E-08-1.192092895508E-07 9.011200000000E+04 1.310720000000E+05\n"
              "    -6.553600000000E+04-5.242880000000E+05\n" + kGpsa + kGpsb, false },
        { "crlf.rnx", std::string("     3.04           N: GNSS NAV DATA    M: MIXED            RINEX VERSION / TYPE\r\n"
              "GPSA   1.0245E-08  2.2352E-08 -5.9605E-08 -1.1921E-07       IONOSPHERIC CORR\r\n"
              "GPSB   9.0112E+04  1.3107E+05 -6.5536E+04 -5.2429E+05       IONOSPHERIC CORR\r\n"
              "                                                            END OF HEADER\r\n") + body, true },
        { "empty.rnx", std::string(), false },
    };
    for (const auto& c : cases) {
        const fs::path p = writeFile(c.name, c.text);
        std::vector<double> want;
        EXPECT_EQ(referenceKlobuchar(p, want), c.want_ok) << c.name << " (the reference's own verdict)";
        expectSameAsReference(p, c.name);
    }
}
