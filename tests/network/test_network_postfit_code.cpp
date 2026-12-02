/**
 * @file test_network_postfit_code.cpp
 * @brief The post-fit code test's arithmetic (include/network/qc/PostFitCode.hpp): a line of sight with a gross code
 *        row is identified against the same epoch's code rows; rows the gross line-of-sight screen already deweights,
 *        and lines of sight already left out, are neither tested nor referenced; a later pass replaces the epoch's
 *        values in the pool.
 */

#include <gtest/gtest.h>

#include "network/qc/PostFitCode.hpp"

#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

std::string satName(int k) { return (k < 10 ? "G0" : "G") + std::to_string(k); }

/// 30 stations x 8 satellites at 40 degrees, two code signals each, residuals of 0.2 to 0.8 m of varied sign.
std::vector<PostFitCodeRow> rows() {
    std::vector<PostFitCodeRow> v;
    for (int s = 0; s < 30; ++s)
        for (int k = 1; k <= 8; ++k)
            for (const char* sig : {"C1C", "C2W"}) {
                PostFitCodeRow r;
                r.sta = s;
                r.sat = satName(k);
                r.signal = sig;
                r.elev_deg = 40.0;
                r.r_m = 0.2 * (1.0 + ((s * 7 + k * 3 + (sig[1] == '1' ? 0 : 1)) % 4)) * (((s + k) % 2) ? 1.0 : -1.0);
                r.w = 1.0;
                v.push_back(r);
            }
    return v;
}

}  // namespace

TEST(PostFitCode, AGrossCodeRowIsIdentifiedAgainstTheEpochsCodeRows) {
    PostFitCodeState st;
    std::vector<PostFitCodeRow> v = rows();
    for (auto& r : v)
        if (r.sta == 5 && r.sat == "G06" && r.signal == "C1C") r.r_m = 40.0;   // a 40 m code error
    const PostFitCodeCross cs = postFitCodeCrossSection(st, v, {}, true);
    ASSERT_TRUE(cs.formed);
    EXPECT_EQ(cs.los.size(), 240u);
    const auto pick = postFitCodeSelect(cs);
    ASSERT_TRUE(pick.has_value());
    EXPECT_EQ(pick->sta, 5);
    EXPECT_EQ(pick->sat, "G06");
    EXPECT_EQ(pick->signal, "C1C");
    // Without it nothing is identified.
    PostFitCodeState st2;
    EXPECT_FALSE(postFitCodeSelect(postFitCodeCrossSection(st2, rows(), {}, true)).has_value());
}

TEST(PostFitCode, ScreenedRowsAndLeftOutLinesOfSightAreNeitherTestedNorReferenced) {
    PostFitCodeState st;
    std::vector<PostFitCodeRow> v = rows();
    for (auto& r : v) {
        if (r.sta == 5 && r.sat == "G06") { r.r_m = 40.0; r.w = 1e-4; }   // already deweighted by the screen
        if (r.sta == 7 && r.sat == "G02") r.r_m = 30.0;                    // already left out this epoch
    }
    const std::set<std::pair<int, std::string>> left = {{7, "G02"}};
    const PostFitCodeCross cs = postFitCodeCrossSection(st, v, left, true);
    EXPECT_EQ(cs.screened, 2);
    EXPECT_EQ(cs.los.size(), 238u);
    EXPECT_FALSE(postFitCodeSelect(cs).has_value());
}

TEST(PostFitCode, ALaterPassReplacesTheEpochsValuesInThePool) {
    PostFitCodeState st;
    postFitCodeCrossSection(st, rows(), {}, true);
    postFitCodeCrossSection(st, rows(), {}, false);
    EXPECT_EQ(st.pool.epochs.size(), 1u);
}
