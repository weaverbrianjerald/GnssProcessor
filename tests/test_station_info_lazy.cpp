/**
 * @file test_station_info_lazy.cpp
 * @brief The SIF registry's load (one syntax pass, each record built at its first lookup) against the whole-document
 *        load it replaced (StationInfoFile::loadWhole_, kept as the reference): every record of the real SIF files
 *        field by field with every double bit for bit, the three indexes, the counts; and the same on synthetic files
 *        (repeated keys, METADATA after STATIONS, odd element types, CRLF, a BOM, trailing text, syntax errors).
 *
 * The real files are data/static/sif/igs20_SIF.json and ncn20_SIF.json (GNSS_TEST_DATA_DIR); the real-file case
 * skips when they are absent.  The error text of a failed load is the parser's message in both forms (the scan runs
 * the same parser, non-strict as `f >> doc` is); this suite checks the return values and records, the standalone
 * check of the round compared the log lines.
 */
#include <gtest/gtest.h>

#include "logging/LogManager.hpp"
#include "products/StationInfoFile.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#ifndef GNSS_TEST_DATA_DIR
#define GNSS_TEST_DATA_DIR ""
#endif

namespace GnssProcessor {

/// The test's access to the registry's private store (a friend of StationInfoFile).
struct StationInfoFileLazyProbe {
    static std::size_t whole(StationInfoFile& r, const std::filesystem::path& p) { return r.loadWhole_(p); }
    static std::size_t slots(const StationInfoFile& r) { return r.stations_.size(); }
    static const StationInfo& at(const StationInfoFile& r, std::size_t i) { return r.record_(i); }
    static bool sameIndexes(const StationInfoFile& a, const StationInfoFile& b) {
        return a.by_id_ == b.by_id_ && a.by_id4_ == b.by_id4_ && a.by_domes_ == b.by_domes_;
    }
};

}  // namespace GnssProcessor

namespace {

// Field-by-field equality of two StationInfo records, every double compared bit for bit (memcmp), every string and
// flag exactly.  Returns the first difference ("" when equal).
namespace sifcmp {

using namespace GnssProcessor;

inline bool same(double a, double b) { return std::memcmp(&a, &b, sizeof(double)) == 0; }

template <class M> bool sameM(const M& a, const M& b) {
    for (Eigen::Index i = 0; i < a.size(); ++i)
        if (!same(a.data()[i], b.data()[i])) return false;
    return true;
}

inline bool sameV(const std::vector<double>& a, const std::vector<double>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!same(a[i], b[i])) return false;
    return true;
}

inline bool samePsd(const SifPsdComponent& a, const SifPsdComponent& b) {
    return sameV(a.aexp, b.aexp) && sameV(a.texp, b.texp) && sameV(a.alog, b.alog) && sameV(a.tlog, b.tlog);
}

inline std::string diff(const StationInfo& a, const StationInfo& b) {
    if (a.id != b.id) return "id";
    if (a.domes != b.domes) return "domes";
    if (a.description != b.description) return "description";
    if (!sameM(a.approximate_coordinates, b.approximate_coordinates)) return "approximate_coordinates";
    if (a.reference_frame != b.reference_frame) return "reference_frame";
    if (!same(a.reference_epoch_year, b.reference_epoch_year)) return "reference_epoch_year";
    for (std::size_t k = 0; k < a.otl.size(); ++k) {
        const auto& x = a.otl[k];
        const auto& y = b.otl[k];
        if (!same(x.up_amp, y.up_amp) || !same(x.east_amp, y.east_amp) || !same(x.north_amp, y.north_amp)
            || !same(x.up_phase, y.up_phase) || !same(x.east_phase, y.east_phase) || !same(x.north_phase, y.north_phase))
            return "otl";
    }
    if (a.has_otl != b.has_otl) return "has_otl";
    if (!same(a.opt.north_real, b.opt.north_real) || !same(a.opt.north_imag, b.opt.north_imag)
        || !same(a.opt.east_real, b.opt.east_real) || !same(a.opt.east_imag, b.opt.east_imag)
        || !same(a.opt.up_real, b.opt.up_real) || !same(a.opt.up_imag, b.opt.up_imag) || a.opt.valid != b.opt.valid)
        return "opt";
    if (a.antennas.size() != b.antennas.size()) return "antennas.size";
    for (std::size_t i = 0; i < a.antennas.size(); ++i) {
        const auto& x = a.antennas[i];
        const auto& y = b.antennas[i];
        if (!same(x.start_year, y.start_year) || !same(x.end_year, y.end_year) || x.type != y.type
            || x.serial != y.serial || !sameM(x.arp_minus_grp_enu, y.arp_minus_grp_enu)
            || !same(x.orientation_deg, y.orientation_deg) || x.do_not_use != y.do_not_use)
            return "antennas";
    }
    if (a.receivers.size() != b.receivers.size()) return "receivers.size";
    for (std::size_t i = 0; i < a.receivers.size(); ++i) {
        const auto& x = a.receivers[i];
        const auto& y = b.receivers[i];
        if (!same(x.start_year, y.start_year) || !same(x.end_year, y.end_year) || x.type != y.type
            || x.firmware != y.firmware || x.satellite_systems != y.satellite_systems || x.do_not_use != y.do_not_use)
            return "receivers";
    }
    if (a.occupations.size() != b.occupations.size()) return "occupations.size";
    for (std::size_t i = 0; i < a.occupations.size(); ++i) {
        const auto& x = a.occupations[i];
        const auto& y = b.occupations[i];
        if (!same(x.start_year, y.start_year) || !same(x.end_year, y.end_year)
            || !same(x.reference_epoch_year, y.reference_epoch_year) || !sameM(x.coordinates, y.coordinates)
            || !sameM(x.coord_sigmas, y.coord_sigmas) || !sameM(x.velocity, y.velocity)
            || !sameM(x.velocity_sigmas, y.velocity_sigmas) || !sameM(x.covariance, y.covariance)
            || x.has_covariance != y.has_covariance || x.do_not_use != y.do_not_use)
            return "occupations";
    }
    if (a.periodic.size() != b.periodic.size()) return "periodic.size";
    for (std::size_t i = 0; i < a.periodic.size(); ++i) {
        const auto& x = a.periodic[i];
        const auto& y = b.periodic[i];
        if (!same(x.start_year, y.start_year) || !same(x.end_year, y.end_year)
            || !same(x.reference_epoch_year, y.reference_epoch_year) || x.freqs.size() != y.freqs.size())
            return "periodic";
        for (std::size_t j = 0; j < x.freqs.size(); ++j) {
            const auto& f = x.freqs[j];
            const auto& g = y.freqs[j];
            if (!same(f.period_yr, g.period_yr) || !same(f.x_cos, g.x_cos) || !same(f.x_sin, g.x_sin)
                || !same(f.y_cos, g.y_cos) || !same(f.y_sin, g.y_sin) || !same(f.z_cos, g.z_cos)
                || !same(f.z_sin, g.z_sin))
                return "periodic.freqs";
        }
    }
    if (a.psd.size() != b.psd.size()) return "psd.size";
    for (std::size_t i = 0; i < a.psd.size(); ++i) {
        const auto& x = a.psd[i];
        const auto& y = b.psd[i];
        if (!same(x.event_year, y.event_year) || !samePsd(x.east, y.east) || !samePsd(x.north, y.north)
            || !samePsd(x.up, y.up))
            return "psd";
    }
    return "";
}

}  // namespace sifcmp

using namespace GnssProcessor;
using Probe = StationInfoFileLazyProbe;

GnssProcessor::LogManager& logs() {
    static GnssProcessor::LogManager lm;   // bare: getLogger falls back to a console logger
    return lm;
}

/// Load @p files into two registries, one per form, and compare everything.
void expectSameRegistries(const std::vector<std::string>& files, const std::string& tag) {
    StationInfoFile a(logs()), b(logs());
    std::vector<std::size_t> na, nb;
    for (const auto& f : files) {
        na.push_back(a.load(f));
        nb.push_back(Probe::whole(b, f));
    }
    EXPECT_EQ(na, nb) << tag;
    ASSERT_EQ(Probe::slots(a), Probe::slots(b)) << tag;
    EXPECT_EQ(a.size(), b.size()) << tag;
    EXPECT_TRUE(Probe::sameIndexes(a, b)) << tag;
    for (std::size_t i = 0; i < Probe::slots(a); ++i)
        EXPECT_EQ(sifcmp::diff(Probe::at(a, i), Probe::at(b, i)), "") << tag << " record " << i << " "
                                                                      << Probe::at(b, i).id;
}

std::string writeFile(const std::string& name, const std::string& bytes) {
    const auto p = std::filesystem::temp_directory_path() / ("station_info_lazy_" + name + ".json");
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << bytes;
    return p.string();
}

}  // namespace

TEST(StationInfoLazy, EveryRecordOfTheRealFilesAsTheWholeDocumentLoad) {
    const std::string data_dir = GNSS_TEST_DATA_DIR;
    const std::filesystem::path sif = std::filesystem::path(data_dir) / "static" / "sif";
    const std::string igs = (sif / "igs20_SIF.json").string(), ncn = (sif / "ncn20_SIF.json").string();
    if (data_dir.empty() || !std::filesystem::exists(igs) || !std::filesystem::exists(ncn))
        GTEST_SKIP() << "igs20_SIF.json / ncn20_SIF.json not present";
    expectSameRegistries({ igs, ncn }, "igs + ncn");
    expectSameRegistries({ ncn }, "ncn");
}

TEST(StationInfoLazy, SyntheticFilesAsTheWholeDocumentLoad) {
    const std::string st1 = R"({"ID":"AAAA00XXX","DOMES":"12345M001","APPROXIMATE_COORDINATES":[1e6,2e6,3e6]})";
    const std::string st2 = R"({"ID":"BBBB00XXX","DOMES":"12345M002","DESCRIPTION":"b"})";
    const std::vector<std::pair<std::string, std::string>> cases = {
        { "plain", R"({"METADATA":{"REFERENCE_EPOCH":2015.0,"REFERENCE_FRAME":"ITRF2014"},"STATIONS":[)" + st1 + "," + st2 + "]}" },
        { "crlf", "{\r\n \"METADATA\" : {\"REFERENCE_FRAME\":\"F\"},\r\n \"STATIONS\":[\r\n" + st1 + "\r\n]\r\n}\r\n" },
        { "meta_after", R"({"STATIONS":[)" + st1 + R"(],"METADATA":{"REFERENCE_EPOCH":2010.5}})" },
        { "meta_twice", R"({"METADATA":{"REFERENCE_EPOCH":2010.5},"STATIONS":[)" + st1 + R"(],"METADATA":{"REFERENCE_FRAME":"X"}})" },
        { "meta_not_object", R"({"METADATA":[1,2],"STATIONS":[)" + st1 + "]}" },
        { "meta_object_then_scalar", R"({"METADATA":{"REFERENCE_EPOCH":2010.5},"METADATA":3,"STATIONS":[)" + st1 + "]}" },
        { "stations_twice", R"({"STATIONS":[)" + st1 + R"(],"STATIONS":[)" + st2 + "]}" },
        { "stations_then_scalar", R"({"STATIONS":[)" + st1 + R"(],"STATIONS":null})" },
        { "no_stations", R"({"METADATA":{}})" },
        { "stations_object", R"({"STATIONS":{"ID":"AAAA00XXX"}})" },
        { "root_array", R"([{"STATIONS":[)" + st1 + "]}]" },
        { "root_scalar", "42" },
        { "mixed_elements", R"({"STATIONS":[1,"x",null,[)" + st1 + "]," + st1 + R"(,{},{"ID":""},{"ID":7},{"ID":"  "}]})" },
        { "id_repeated", R"({"STATIONS":[{"ID":"AAAA00XXX","ID":"CCCC00XXX","DOMES":{"x":1},"DOMES":"9M"}]})" },
        { "id_then_object", R"({"STATIONS":[{"ID":"AAAA00XXX","ID":{"a":"b"}},{"ID":"DDDD00XXX","X":{"ID":"EEEE00XXX"}}]})" },
        { "duplicate_ids", R"({"STATIONS":[)" + st1 + "," + st1 + R"(,{"ID":"aaaa00yyy"},{"ID":"x"}]})" },
        { "nested_keys", R"({"X":{"STATIONS":[1]},"STATIONS":[{"Y":{"ID":"ZZZZ00XXX"},"ID":"QQQQ00XXX"}]})" },
        { "numbers_ints", R"({"STATIONS":[{"ID":"A1","APPROXIMATE_COORDINATES":[1,-2,30000000000000000000]}]})" },
        { "trailing_text", R"({"STATIONS":[)" + st1 + "]} trailing garbage" },
        { "bom", "\xEF\xBB\xBF" + std::string(R"({"STATIONS":[)") + st1 + "]}" },
        { "escapes", R"({"STATIONS":[{"ID":"A\u0041AA00XXX","DESCRIPTION":"tab\there \"q\""}]})" },
        { "error_missing_brace", R"({"STATIONS":[)" + st1 },
        { "error_bad_literal", R"({"STATIONS":[{"ID":tru}]})" },
        { "error_number_overflow", R"({"STATIONS":[{"ID":"A","X":1e999}]})" },
        { "error_control_char", "{\"STATIONS\":[{\"ID\":\"A\rB\"}]}" },
        { "error_empty", "" },
        { "error_comment", "{// c\n\"STATIONS\":[]}" },
    };

    for (const auto& [name, bytes] : cases) expectSameRegistries({ writeFile(name, bytes) }, name);
    expectSameRegistries({ writeFile("plain", cases[0].second), writeFile("stations_twice", cases[6].second) },
                         "two files");
    expectSameRegistries({ "Z:/no/such/dir/sif.json" }, "missing file");
}

TEST(StationInfoLazy, LookupsBuildTheRecordOnce) {
    const std::string body =
        R"({"METADATA":{"REFERENCE_EPOCH":2015.0,"REFERENCE_FRAME":"ITRF2014"},"STATIONS":[)"
        R"({"ID":"AAAA00XXX","DOMES":"12345M001","APPROXIMATE_COORDINATES":[4075580.0,931854.0,4801568.0]}]})";
    StationInfoFile r(logs());
    ASSERT_EQ(r.load(writeFile("lookup", body)), 1u);
    const StationInfo* by_id = r.find("aaaa00xxx");
    ASSERT_NE(by_id, nullptr);
    EXPECT_EQ(by_id, r.find("12345M001"));   // the same object by DOMES
    EXPECT_EQ(by_id, r.find("AAAA"));        // and by a bare prefix
    EXPECT_EQ(by_id->reference_frame, "ITRF2014");
    EXPECT_EQ(by_id->reference_epoch_year, 2015.0);
    EXPECT_EQ(by_id->approximate_coordinates.z(), 4801568.0);
    EXPECT_EQ(r.find("BBBB00XXX"), nullptr);
}
