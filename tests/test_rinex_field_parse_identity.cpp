/**
 * @file test_rinex_field_parse_identity.cpp
 * @brief The RINEX observation parse gives the same doubles and loss-of-lock flags as the conversion it replaced
 *        (std::stod of the trimmed 14-character field, std::stoi of the flag character), on real lines.
 *
 * Fixtures: the first epoch of NARY3210.23o (RINEX 3.04, 2023 day 321: negative Dopplers, loss-of-lock digits,
 * blank fields, the C, L, D and S types), the first epoch of cit11290.24o (RINEX 2.11, 2024 day 129: five fields a
 * line, 14 types over three lines a satellite) and one synthetic RINEX 3 epoch of the forms the fast path hands to
 * std::stod (a '+', an exponent, inner blanks, trailing characters, a D exponent, a hex form, "-0.000").  The
 * reference re-reads each fixture with the code before the change and every slot of every observation is compared
 * by bit pattern: the measurement (or its absence) and the flag.
 *
 * Suite: RinexFieldParseIdentity.
 */

#include <gtest/gtest.h>

#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "products/ProductParser.hpp"
#include "rinex/RinexParser.hpp"
#include "support/TestTempDir.hpp"

using namespace GnssProcessor;

namespace {

const char* kNaryV3 =
        "     3.04           OBSERVATION DATA    M: MIXED            RINEX VERSION / TYPE\n"
        "NARY                                                        MARKER NAME\n"
        "G   12 C1C L1C D1C S1C C2S L2S D2S S2S C2W L2W D2W S2W      SYS / # / OBS TYPES\n"
        "R    8 C1C L1C D1C S1C C2P L2P D2P S2P                      SYS / # / OBS TYPES\n"
        "E    4 C1C L1C D1C S1C                                      SYS / # / OBS TYPES\n"
        "    15.000                                                  INTERVAL\n"
        "  2023    11    17    18    04    0.0000000     GPS         TIME OF FIRST OBS\n"
        "                                                            END OF HEADER\n"
        "> 2023 11 17 18 04  0.0000000  0 23\n"
        "G02  23183606.620   121830675.11717     -2915.496          46.850                                                                    23183603.500    94932981.27416     -2271.816          38.500  \n"
        "G03  20387414.540   107136585.13818      1157.164          51.100    20387414.160    83483052.30418       901.689          48.100  \n"
        "G04  22040420.640   115823193.10118      2300.312          47.600    22040420.040    90251836.48517      1792.454          46.100  \n"
        "G21  23832035.460   125238190.32517     -3009.734          44.300                                                                    23832033.800    97588192.78416     -2345.250          38.350  \n"
        "G26  23298678.600   122435384.97316      2885.017          40.150    23298682.820    95404204.29116      2248.068          41.450  \n"
        "G28  21567720.540   113339131.91018     -2109.938          49.050    21567718.040    88316201.86217     -1644.106          45.500  \n"
        "G31  20389938.740   107149851.05718      -522.192          50.650    20389935.540    83493378.77817      -406.900          46.850  \n"
        "G32  24642510.580   129497272.56116     -2904.488          38.350    24642514.040   100906978.22516     -2263.238          40.100  \n"
        "R01  20894627.280   111693753.42917     -2106.123          46.200    20894629.720    86872925.79316     -1638.096          38.100  \n"
        "R02  19816608.680   105745221.22718       868.639          50.050    19816609.020    82246288.69617       675.610          44.000  \n"
        "R03  22720183.180   121622922.08717      2988.969          44.250    22720184.300    94595606.29216      2324.754          38.350  \n"
        "R11  21050882.040   112489524.88618     -1232.892          48.450    21050881.660    87491851.75317      -958.917          44.700  \n"
        "R12  20921219.520   111757395.23118      3126.288          49.050    20921220.800    86922426.33117      2431.563          43.500  \n"
        "R17  21779494.160   116546468.19817     -3067.282          45.850    21779495.500    90647257.29217     -2385.667          43.400  \n"
        "R18  21696058.760   115815029.95817       273.982          45.050    21696060.740    90078370.10317       213.099          42.800  \n"
        "E02  26580550.700   139681738.32557      2484.467          47.200  \n"
        "E03  25596275.620   134509334.54758     -1999.405          50.000  \n"
        "E07  25529682.120   134159385.35558      1876.363          50.600  \n"
        "E08  23405917.460   122998925.75058      -141.709          52.600  \n"
        "E13  24691324.420   129753785.25258     -1822.494          51.500  \n"
        "E15  27345920.320   143703780.08457     -3282.416          47.150  \n"
        "E25  26572700.740   139640482.86558       440.109          49.000  \n"
        "E26  25600325.000   134530618.24258      1080.155          49.650  \n";;

const char* kSyntheticV3Epoch =
        "> 2023 11 17 18 04 15.0000000  0  2\n"
        "G02 +23183606.620   1.218306751E817     -2915.496          46.85x          12 3.5          -0.0002             .5              5.         1.5D+03     000123.4560            -.2599          0x1A  \n"
        "G03  20387414.540   107136585.13818      1157.164          51.100                                                             abc    20387414.160    83483000.0004            -1.               9  \n";;

const char* kCit1V2 =
        "     2.11           OBSERVATION DATA    M (MIXED)           RINEX VERSION / TYPE\n"
        "CIT1                                                        MARKER NAME\n"
        " -2491490.2616 -4660803.2317  3559129.0005                  APPROX POSITION XYZ\n"
        "    14    L1    L2    C1    P2    P1    S1    S2    C2    L5# / TYPES OF OBSERV\n"
        "          C5    S5    L7    C7    S7                        # / TYPES OF OBSERV\n"
        "    15.0000                                                 INTERVAL\n"
        "  2024     5     8     0     0    0.0000000     GPS         TIME OF FIRST OBS\n"
        "                                                            END OF HEADER\n"
        " 24  5  8  0  0  0.0000000  0 19G23G26R18R19R03G10G16R04G15G29R17G32\n"
        "                                R05G13G18G27S31S33S35\n"
        " 107456806.465 7  83732660.354 7  20448290.422    20448298.406\n"
        "        45.300          44.900    20448298.547    80243826.296 9  20448301.359\n"
        "        54.700\n"
        " 126551290.801 6  98611276.688 5  24081896.148\n"
        "        39.100          33.200    24081915.711    94502484.267 7  24081916.543\n"
        "        43.700\n"
        " 107470746.416 7  83588422.572 6  20132855.797    20132863.813    20132855.418\n"
        "        44.900          41.200    20132863.004\n"
        "\n"
        " 107927018.344 5  83943250.307 6  20175795.656    20175798.840    20175794.789\n"
        "        35.000          36.800    20175798.766\n"
        "\n"
        " 108635249.134 7  84494126.007 6  20293943.563    20293949.242    20293943.707\n"
        "        44.600          40.500    20293948.730\n"
        "\n"
        " 116196447.746 7  90542779.962 6  22111398.219    22111410.332\n"
        "        45.000          39.800    22111410.086    86770178.471 8  22111409.027\n"
        "        50.900\n"
        " 124167389.015 6                  23628269.805\n"
        "        39.400\n"
        "\n"
        " 103651845.520 7  80618156.069 7  19356204.031    19356209.242    19356203.504\n"
        "        45.500          42.100    19356208.961\n"
        "\n"
        " 113460892.965 7  88411038.153 6  21590813.219    21590822.219\n"
        "        44.200          38.400    21590820.246\n"
        "\n"
        " 118564680.668 6  92388086.256 6  22562092.625    22562104.555\n"
        "        41.600          38.800    22562104.371\n"
        "\n"
        " 124455281.112 6                  23257434.977                    23257434.230\n"
        "        36.000\n"
        "\n"
        " 130710092.214 5                  24873294.844\n"
        "        32.200                                    97608197.834 6  24873325.836\n"
        "        36.100\n"
        " 120521204.752 6  93738820.079 4  22545961.023    22545976.754    22545961.945\n"
        "        38.700          28.800\n"
        "\n"
        " 126045982.850 5                  23985711.633\n"
        "        34.200\n"
        "\n"
        " 109917282.351 7  85649938.574 7  20916515.891    20916524.461\n"
        "        44.300          43.400    20916523.703    82081159.274 9  20916527.859\n"
        "        54.100\n"
        " 122418324.558 6  95390911.698 5  23295427.297\n"
        "        41.000          32.800    23295438.039    91416309.985 7  23295440.043\n"
        "        47.000\n"
        " 194720296.109 7                  37054035.375\n"
        "        43.500                                   145408029.882 7  37054024.844\n"
        "        47.900\n"
        " 195284186.444 7                  37161339.344\n"
        "        44.500                                   145829103.209 7  37161330.609\n"
        "        47.700\n"
        " 194910988.955 7                  37090315.625\n"
        "        42.800                                   145550445.331 8  37090299.703\n"
        "        48.400\n";;

std::uint64_t bitsOf(double v) {
    std::uint64_t b = 0;
    std::memcpy(&b, &v, sizeof b);
    return b;
}

/// One slot of the reference: absent, or the value and the flag.
struct RefSlot {
    bool   present = false;
    double value   = 0.0;
    int    lli     = 0;
};
/// One observation of the reference: the satellite and its slots in the declared order.
struct RefObs {
    std::string          sat;
    std::vector<RefSlot> slots;
};

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream is(text);
    std::string ln;
    while (std::getline(is, ln)) out.push_back(ln);
    return out;
}

/// The RINEX 3 reference: the old field code (substr, erase of " \t", std::stod, std::stoi of a digit flag) over the
/// types each system declares in the header.
std::vector<RefObs> referenceV3(const std::string& text, const std::string& types_letters) {
    std::vector<std::string> lines = splitLines(text);
    std::map<char, std::vector<std::string>> types;
    std::size_t i = 0;
    char cur = 0;
    for (; i < lines.size(); ++i) {
        const std::string& ln = lines[i];
        const std::string lab = ln.size() > 60 ? ln.substr(60) : "";
        if (lab.find("SYS / # / OBS TYPES") != std::string::npos) {
            if (ln[0] != ' ') cur = ln[0];
            std::istringstream is(ln.substr(6, 54));
            std::string t;
            while (is >> t) types[cur].push_back(t);
        }
        if (lab.find("END OF HEADER") != std::string::npos) { ++i; break; }
    }
    std::vector<RefObs> out;
    for (; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        if (line.empty() || line[0] == '>') continue;
        RefObs o;
        o.sat = line.substr(0, 3);
        const auto& ot = types[line[0]];
        bool any = false;
        for (std::size_t j = 0; j < ot.size(); ++j) {
            RefSlot s;
            const std::size_t start_pos = 3 + j * 16;
            if (types_letters.find(ot[j][0]) != std::string::npos && start_pos + 16 <= line.length()) {
                std::string field = line.substr(start_pos, 16);
                std::string value_str = field.substr(0, 14);
                std::string lli_str = field.substr(14, 1);
                value_str.erase(0, value_str.find_first_not_of(" \t"));
                value_str.erase(value_str.find_last_not_of(" \t") + 1);
                if (!value_str.empty()) {
                    try {
                        s.value   = std::stod(value_str);
                        s.present = true;
                        s.lli = (!lli_str.empty() && lli_str.find_first_of("0123456789") != std::string::npos)
                                    ? std::stoi(lli_str) : 0;
                    } catch (const std::exception&) {
                    }
                }
            }
            any = any || s.present;
            o.slots.push_back(s);
        }
        if (any) out.push_back(o);
    }
    return out;
}

/// The RINEX 2 reference: the old block code (lines padded to 80, fields at line * 80 + slot * 16, trim of
/// " \t\r\n", std::stod, zero skipped, the flag digit), in the declared order of the shared type list.
std::vector<RefObs> referenceV2(const std::string& text, const std::string& types_letters) {
    std::vector<std::string> lines = splitLines(text);
    std::vector<std::string> types;
    std::size_t i = 0;
    for (; i < lines.size(); ++i) {
        const std::string& ln = lines[i];
        const std::string lab = ln.size() > 60 ? ln.substr(60) : "";
        if (lab.find("# / TYPES OF OBSERV") != std::string::npos) {
            std::istringstream is(ln.substr(6, 54));
            std::string t;
            while (is >> t) types.push_back(t);
        }
        if (lab.find("END OF HEADER") != std::string::npos) { ++i; break; }
    }
    const std::string& ep = lines[i];
    const int n = std::stoi(ep.substr(29, 3));
    std::vector<std::string> sats;
    std::string satline = ep;
    std::size_t li = i + 1;
    for (std::size_t pos = 32; static_cast<int>(sats.size()) < n; pos += 3) {
        if (pos + 3 > satline.size()) { satline = lines[li++]; pos = 29; continue; }
        sats.push_back(satline.substr(pos, 3));
    }
    const std::size_t per = (types.size() + 4) / 5;
    std::vector<RefObs> out;
    for (const auto& sat : sats) {
        std::string buf;
        for (std::size_t k = 0; k < per; ++k) {
            std::string l = lines[li++];
            if (!l.empty() && l.back() == '\r') l.pop_back();
            if (l.size() < 80) l.resize(80, ' ');
            buf += l;
        }
        RefObs o;
        o.sat = sat;
        bool any = false;
        for (std::size_t j = 0; j < types.size(); ++j) {
            RefSlot s;
            char t = types[j][0];
            if (t == 'P') t = 'C';
            const std::size_t base = (j / 5) * 80 + (j % 5) * 16;
            if (types_letters.find(t) != std::string::npos && base + 16 <= buf.size()) {
                std::string value_str = buf.substr(base, 14);
                const char lli_c = buf[base + 14];
                const auto f = value_str.find_first_not_of(" \t\r\n");
                value_str = f == std::string::npos ? std::string()
                                                   : value_str.substr(f, value_str.find_last_not_of(" \t\r\n") - f + 1);
                if (!value_str.empty()) {
                    try {
                        const double v = std::stod(value_str);
                        if (v != 0.0) {
                            s.present = true;
                            s.value   = v;
                            s.lli     = (lli_c >= '0' && lli_c <= '9') ? lli_c - '0' : 0;
                        }
                    } catch (const std::exception&) {
                    }
                }
            }
            any = any || s.present;
            o.slots.push_back(s);
        }
        if (any) out.push_back(o);
    }
    return out;
}

/// Parse @p text with the RinexParser (types C, L, D and S, zero guard off) and return its observations.
std::vector<RinexObservation> parseWithParser(const std::string& text, const std::string& name) {
    const auto dir = gnss_test::tempDir() / "gnss_rinex_field_identity";
    std::filesystem::create_directories(dir);
    const auto obs = dir / name;
    { std::ofstream f(obs, std::ios::binary); f << text; }
    const auto jpath = dir / (name + ".json");
    std::string obs_fwd = obs.string();
    for (char& c : obs_fwd) if (c == '\\') c = '/';
    { std::ofstream j(jpath);
      j << "{\n  \"processing\": { \"mode\": \"ppp\", \"rinex_types\": \"CLDS\" },\n"
        << "  \"files\": { \"observation_path\": \"" << obs_fwd << "\" }\n}\n"; }
    LogManager lm;
    GnssConfig cfg;
    EXPECT_TRUE(cfg.loadFromJson(jpath, lm));
    ProductParser pp(cfg, lm);
    RinexParser rp(cfg, lm, pp);
    EXPECT_TRUE(rp.parse());
    return rp.getObservations();
}

/// Compare the parser's observations with the reference slot by slot (the layout is the declared order).
void expectSame(const std::vector<RinexObservation>& got, const std::vector<RefObs>& ref, int& slots_present) {
    ASSERT_EQ(got.size(), ref.size());
    for (std::size_t k = 0; k < ref.size(); ++k) {
        const auto& g = got[k];
        const auto& r = ref[k];
        std::string sat = r.sat;
        if (sat[0] == ' ') sat[0] = 'G';
        if (sat[1] == ' ') sat[1] = '0';
        EXPECT_EQ(g.satellite, sat);
        ASSERT_EQ(g.measurements.vals.size(), r.slots.size()) << sat;
        ASSERT_EQ(g.lli_flags.vals.size(), r.slots.size()) << sat;
        for (std::size_t j = 0; j < r.slots.size(); ++j) {
            const double v = g.measurements.vals[j];
            const int    l = g.lli_flags.vals[j];
            if (r.slots[j].present) {
                ++slots_present;
                EXPECT_EQ(bitsOf(v), bitsOf(r.slots[j].value)) << sat << " slot " << j;
                EXPECT_EQ(l, r.slots[j].lli) << sat << " slot " << j;
            } else {
                EXPECT_TRUE(std::isnan(v)) << sat << " slot " << j << " should be absent";
                EXPECT_EQ(l, INT_MIN) << sat << " slot " << j;
            }
        }
    }
}

}  // namespace

TEST(RinexFieldParseIdentity, Rinex3RealLinesGiveTheOldDoubles) {
    const std::string text = kNaryV3;
    int present = 0;
    expectSame(parseWithParser(text, "NARY_identity.rnx"), referenceV3(text, "CLDS"), present);
    EXPECT_GE(present, 140);   // 152 slots hold a value
}

TEST(RinexFieldParseIdentity, Rinex3FormsOutsideTheFastPathGiveTheOldDoubles) {
    const std::string text = std::string(kNaryV3) + kSyntheticV3Epoch;
    int present = 0;
    expectSame(parseWithParser(text, "NARY_identity_syn.rnx"), referenceV3(text, "CLDS"), present);
    EXPECT_GE(present, 160);   // 172
}

TEST(RinexFieldParseIdentity, Rinex2RealLinesGiveTheOldDoubles) {
    const std::string text = kCit1V2;
    int present = 0;
    expectSame(parseWithParser(text, "cit11290_identity.24o"), referenceV2(text, "CLDS"), present);
    EXPECT_GE(present, 120);   // 135
}
