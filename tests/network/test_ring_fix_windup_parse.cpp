/**
 * @file test_ring_fix_windup_parse.cpp
 * @brief The ring fix's truth wind-up reader (ringFixParseWindupCsv) against the stringstream + std::stod reader it
 *        replaced, kept here as the reference: the same map, double for double, and the same exception text.
 *
 * The real rows are an evenly spaced sample (every 450th row, plus the first and last twelve) of
 * runs/simnet60_quiet_col_24h/S01000SIM/truth_windup.csv.  The edge cases cover what the block reader must read as
 * the getline reader did: CRLF, blank lines, a last line without a newline, repeated and out-of-order epochs, extra
 * columns, fields std::from_chars does not take (a leading space or '+', trailing text, inf, a subnormal value),
 * and the malformed and bad-number rows.
 */
#include "network/ar/RingFix.hpp"

#include <gtest/gtest.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace GnssProcessor;

namespace {

// The reader as it stood before the block read (RingFix.cpp at 42e7742), unchanged.
std::map<std::string, std::map<double, double>> referenceParse(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("ring fix truth: cannot open '" + path + "'");
    std::string line;
    if (!std::getline(in, line)) throw std::runtime_error("ring fix truth: '" + path + "' is empty");
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.rfind("week,tow_s,satellite,windup_cycles", 0) != 0)
        throw std::runtime_error("ring fix truth: '" + path
                                 + "': the header must begin week,tow_s,satellite,windup_cycles");
    std::map<std::string, std::map<double, double>> out;
    long long row = 1;
    while (std::getline(in, line)) {
        ++row;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string week, tow, sat, wu;
        if (!std::getline(ss, week, ',') || !std::getline(ss, tow, ',') || !std::getline(ss, sat, ',')
            || !std::getline(ss, wu, ','))
            throw std::runtime_error("ring fix truth: '" + path + "': malformed row " + std::to_string(row));
        try {
            out[sat][std::stod(tow)] = std::stod(wu);
        } catch (...) {
            throw std::runtime_error("ring fix truth: '" + path + "': bad number in row " + std::to_string(row));
        }
    }
    return out;
}

constexpr const char* kHeader = "week,tow_s,satellite,windup_cycles";

constexpr const char* kRealRows = R"ROWS(2313,259230.000,G03,-0.466429
2313,259230.000,G06,-0.479462
2313,259230.000,G11,0.357275
2313,259230.000,G12,0.442815
2313,259230.000,G17,-0.373971
2313,259230.000,G19,-0.418129
2313,259230.000,G25,0.458308
2313,259230.000,G28,0.496107
2313,259230.000,E02,0.469737
2313,259230.000,E07,-0.493048
2313,259230.000,E10,0.465722
2313,259230.000,E11,0.330632
2313,259980.000,G12,0.448018
2313,260730.000,G12,0.453418
2313,261450.000,E11,0.439838
2313,262170.000,G20,-0.107005
2313,262800.000,G06,-0.405031
2313,263430.000,G28,0.511990
2313,264090.000,E25,0.482188
2313,264810.000,G25,0.483662
2313,265500.000,G25,0.486026
2313,266130.000,E19,-0.378249
2313,266760.000,E18,0.668875
2313,267390.000,G31,-0.447310
2313,268020.000,G04,-0.388013
2313,268620.000,E19,-0.364453
2313,269280.000,G11,0.667519
2313,269970.000,G29,0.615514
2313,270750.000,G01,-0.427451
2313,271470.000,E19,-0.339786
2313,272190.000,G07,-0.327096
2313,272820.000,G13,-0.269822
2313,273420.000,E11,0.706913
2313,274020.000,E09,-0.252152
2313,274650.000,G13,-0.271082
2313,275280.000,E30,-0.400486
2313,275970.000,G20,-0.283828
2313,276630.000,G13,-0.264975
2313,277290.000,G18,0.738847
2313,277980.000,E34,0.727617
2313,278700.000,E04,-0.254759
2313,279390.000,E15,-0.404333
2313,280140.000,E27,-0.332878
2313,280860.000,E15,-0.325717
2313,281580.000,G13,-0.222704
2313,282330.000,G13,-0.213704
2313,283050.000,G27,-0.217821
2313,283770.000,G13,-0.195169
2313,284520.000,G13,-0.185035
2313,285300.000,G23,-0.177334
2313,286080.000,G24,-0.183182
2313,286860.000,G14,-0.197500
2313,287550.000,G13,-0.143120
2313,288180.000,E21,-0.243700
2313,288900.000,E31,-0.119661
2313,289650.000,G02,-0.183319
2313,290400.000,G02,-0.152529
2313,291150.000,G02,-0.127534
2313,291930.000,G21,-0.096026
2313,292710.000,E13,-0.090104
2313,293520.000,E14,-0.032394
2313,294330.000,G02,-0.066780
2313,295050.000,G19,-0.133826
2313,295770.000,E24,-0.048274
2313,296490.000,E15,-0.100611
2313,297180.000,E05,-0.029712
2313,297840.000,G21,-0.057632
2313,298500.000,G19,-0.059361
2313,299190.000,E08,-0.042572
2313,299940.000,G31,-0.064724
2313,300720.000,E24,-0.031650
2313,301530.000,E26,0.012465
2313,302310.000,E07,-0.003048
2313,303000.000,G03,0.003564
2313,303660.000,G26,0.067143
2313,304350.000,E07,0.013588
2313,305070.000,G03,0.016704
2313,305730.000,G31,0.041906
2313,306450.000,G06,0.074177
2313,307110.000,E02,0.076889
2313,307770.000,G01,0.075317
2313,308400.000,G11,0.107943
2313,309030.000,E30,0.127788
2313,309720.000,E30,0.127347
2313,310410.000,G28,0.055436
2313,311070.000,E30,0.128987
2313,311760.000,G29,0.100092
2313,312480.000,G29,0.121035
2313,313230.000,G26,0.107311
2313,313980.000,G04,0.136404
2313,314700.000,G31,0.085983
2313,315420.000,G27,0.134145
2313,316110.000,G18,0.136528
2313,316830.000,G26,0.126415
2313,317490.000,E11,0.221286
2313,318150.000,G09,0.177853
2313,318810.000,E11,0.237353
2313,319530.000,G05,0.201904
2313,320280.000,G18,0.259635
2313,321030.000,E02,0.184566
2313,321750.000,E34,0.093909
2313,322530.000,G08,0.186708
2313,323310.000,G13,0.228257
2313,324060.000,G23,0.345700
2313,324780.000,G23,0.339369
2313,325560.000,E27,0.238657
2313,326310.000,E04,0.271279
2313,327000.000,G23,0.329189
2313,327630.000,E30,0.256619
2313,328290.000,G15,0.283292
2313,328920.000,E19,0.285795
2313,329550.000,G14,0.280252
2313,330180.000,E04,0.306066
2313,330840.000,E19,0.302327
2313,331530.000,G24,0.315193
2313,332160.000,E04,0.325996
2313,332790.000,G15,0.331943
2313,333450.000,E13,0.186997
2313,334140.000,E14,0.444905
2313,334950.000,G24,0.358294
2313,335760.000,E15,0.435365
2313,336570.000,G14,0.334637
2313,337320.000,E14,0.531685
2313,338130.000,G06,0.216170
2313,338850.000,G32,0.422855
2313,339570.000,G21,0.489680
2313,340290.000,E14,0.585038
2313,341040.000,E14,0.595575
2313,341850.000,G24,0.369430
2313,342630.000,E31,0.429186
2313,343440.000,G24,0.354896
2313,344220.000,E15,0.530378
2313,345120.000,G28,0.490974
2313,345570.000,G12,0.440936
2313,345570.000,G17,0.629256
2313,345570.000,G19,0.585205
2313,345570.000,G25,0.456672
2313,345570.000,G28,0.494619
2313,345570.000,E03,-0.479734
2313,345570.000,E05,0.491861
2313,345570.000,E13,0.556617
2313,345570.000,E21,0.856574
2313,345570.000,E26,0.482618
2313,345570.000,E31,0.449386
2313,345570.000,E33,0.288182)ROWS";

std::string writeFile(const std::string& tag, const std::string& bytes) {
    const std::filesystem::path p =
        std::filesystem::temp_directory_path() / ("ring_fix_windup_parse_" + tag + ".csv");
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << bytes;
    return p.string();
}

struct Outcome {
    bool threw{ false };
    std::string what;
    std::map<std::string, std::map<double, double>> value;
};

template <class F>
Outcome run(F f, const std::string& path) {
    Outcome o;
    try {
        o.value = f(path);
    } catch (const std::exception& e) {
        o.threw = true;
        o.what = e.what();
    }
    return o;
}

// Exact equality: the same satellites, epochs and values, compared bit for bit.
void expectSame(const std::string& tag, const std::string& bytes) {
    const std::string path = writeFile(tag, bytes);
    const Outcome a = run(referenceParse, path);
    const Outcome b = run(ringFixParseWindupCsv, path);
    ASSERT_EQ(a.threw, b.threw) << tag << ": " << a.what << " | " << b.what;
    EXPECT_EQ(a.what, b.what) << tag;
    ASSERT_EQ(a.value.size(), b.value.size()) << tag;
    for (auto ia = a.value.begin(), ib = b.value.begin(); ia != a.value.end(); ++ia, ++ib) {
        ASSERT_EQ(ia->first, ib->first) << tag;
        ASSERT_EQ(ia->second.size(), ib->second.size()) << tag << " " << ia->first;
        for (auto ja = ia->second.begin(), jb = ib->second.begin(); ja != ia->second.end(); ++ja, ++jb) {
            EXPECT_EQ(0, std::memcmp(&ja->first, &jb->first, sizeof(double))) << tag << " " << ia->first;
            EXPECT_EQ(0, std::memcmp(&ja->second, &jb->second, sizeof(double))) << tag << " " << ia->first;
        }
    }
    std::filesystem::remove(path);
}

std::string withNewline(const std::string& rows, const char* nl) {
    std::string out;
    std::istringstream in(rows);
    std::string line;
    while (std::getline(in, line)) out += line + nl;
    return out;
}

}  // namespace

TEST(RingFixWindupParse, RealRowsSameMapBitForBit) {
    const std::string body = std::string(kHeader) + "\n" + kRealRows + "\n";
    expectSame("real", body);
    const std::string path = writeFile("real_count", body);
    const auto m = ringFixParseWindupCsv(path);
    std::size_t n = 0;
    for (const auto& [sat, series] : m) n += series.size();
    EXPECT_EQ(n, 145u);
    std::filesystem::remove(path);
}

TEST(RingFixWindupParse, LineEndingsAndBlankLines) {
    expectSame("crlf", withNewline(std::string(kHeader) + "\n" + kRealRows, "\r\n"));
    expectSame("no_final_newline", std::string(kHeader) + "\n" + kRealRows);
    expectSame("blank_lines", std::string(kHeader) + "\n\n2313,259230.000,G03,-0.466429\n\r\n\n"
                                  "2313,259260.000,G03,-0.466000\n\n");
    expectSame("header_only", std::string(kHeader) + "\n");
    expectSame("header_crlf_only", std::string(kHeader) + "\r\n");
}

TEST(RingFixWindupParse, RepeatedOutOfOrderAndExtraColumns) {
    expectSame("repeat", std::string(kHeader) + "\n2313,259230.000,G03,-0.466429\n2313,259230.000,G03,0.25\n"
                             "2313,259200.000,G03,0.125\n2313,259260.000,G03,1e-3\n");
    expectSame("extra_columns", std::string(kHeader) + ",extra\n2313,259230.000,G03,-0.466429,7,8\n");
    expectSame("empty_sat", std::string(kHeader) + "\n2313,259230.000,,0.5\n");
}

TEST(RingFixWindupParse, FieldsFromCharsDoesNotTake) {
    expectSame("leading_space", std::string(kHeader) + "\n2313, 259230.000,G03, -0.466429\n");
    expectSame("plus_sign", std::string(kHeader) + "\n2313,+259230.000,G03,+0.5\n");
    expectSame("trailing_text", std::string(kHeader) + "\n2313,259230.000x,G03,0.5 cycles\n");
    expectSame("inf", std::string(kHeader) + "\n2313,259230.000,G03,inf\n");
    expectSame("subnormal", std::string(kHeader) + "\n2313,259230.000,G03,1e-310\n");
    expectSame("overflow", std::string(kHeader) + "\n2313,259230.000,G03,1e400\n");
    expectSame("hex", std::string(kHeader) + "\n2313,259230.000,G03,0x1p-2\n");
    expectSame("zero_and_negative_zero", std::string(kHeader) + "\n2313,0,G03,-0.0\n2313,30,G03,0.000\n");
}

TEST(RingFixWindupParse, ErrorsMatch) {
    expectSame("empty_file", "");
    expectSame("newline_only", "\n");
    expectSame("bad_header", "week,tow,satellite,windup_cycles\n");
    expectSame("three_fields", std::string(kHeader) + "\n2313,259230.000,G03\n");
    expectSame("third_comma_last", std::string(kHeader) + "\n2313,259230.000,G03,\n");
    expectSame("two_commas_then_empty", std::string(kHeader) + "\n2313,,G03,0.5\n");
    expectSame("empty_value_then_more", std::string(kHeader) + "\n2313,259230.000,G03,,9\n");
    expectSame("no_comma", std::string(kHeader) + "\nnonsense\n");
    expectSame("bad_number", std::string(kHeader) + "\n2313,259230.000,G03,abc\n");
    expectSame("bad_row_late", std::string(kHeader) + "\n2313,259230.000,G03,0.5\n\n2313,259260.000,G03\n");
    EXPECT_THROW(ringFixParseWindupCsv("Z:/no/such/dir/truth_windup.csv"), std::runtime_error);
}
