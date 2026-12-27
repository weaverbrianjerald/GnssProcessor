/**
 * @file test_coupling_snapshot_term.cpp
 * @brief A carried regression term (@ref GnssProcessor::CoupledShared "CoupledShared") and its
 *        warm-resume snapshot record (@c NetworkStateSnapshot::CouplingCol, the @c QS line):
 *        the write renders the term's typed identity into the texts the term's strings held,
 *        and the restore gives the term back (network/state/CouplingSnapshotTerm.hpp).
 *
 * The cases:
 *   - the write of a phase-bias term (a signal), a clock term (no signal), a code-bias term whose
 *     signal is empty and an SH-VTEC term (no satellite) gives the texts byte for byte and every
 *     other field as held;
 *   - the restore of each record gives back the term (identity and fields), counts nothing, and
 *     its write gives back the record field for field;
 *   - the snapshot of a small carry (three rows sharing columns, through couplingSnapshotPack and
 *     the serializer) writes QS and QL lines byte for byte those of the string form: the
 *     dictionary built, as before the typed identity, from the texts themselves;
 *   - a record whose text is not a canonical rendering is counted at the restore (and warned once
 *     with a logger), kept with no identity (no key), and written back with empty texts: the one
 *     place where the typed term can differ from the strings, never reached by a snapshot this
 *     producer wrote.
 *
 * Suite name @c CouplingSnapshotTerm is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "network/carry/CouplingExact.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/solve/Estimator.hpp"   // SharedParamKind
#include "network/state/CouplingSnapshotTerm.hpp"
#include "../support/CarriedTerms.hpp"   // coupledShared, testCarriedId

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

/// Every field of two records equal (the texts byte for byte).
void expectSameRecord(const NetworkStateSnapshot::CouplingCol& a, const NetworkStateSnapshot::CouplingCol& b) {
    EXPECT_EQ(a.kind, b.kind);
    EXPECT_EQ(a.sat, b.sat);
    EXPECT_EQ(a.signal, b.signal);
    EXPECT_EQ(a.sh_n, b.sh_n);
    EXPECT_EQ(a.sh_m, b.sh_m);
    EXPECT_EQ(a.sh_trig, b.sh_trig);
    EXPECT_EQ(a.sh_layer, b.sh_layer);
    EXPECT_EQ(a.s_prev, b.s_prev);
    EXPECT_EQ(a.p_prev, b.p_prev);
}

/// The four terms: a signal, no signal (clock), an empty bias signal, no satellite (SH-VTEC).
std::vector<CoupledShared> terms() {
    return {gnss_test::coupledShared(SharedParamKind::PhaseBias, "G05", "L1C", 0, 0, 'C', 0, 0.25, 1.5, 0.01),
            gnss_test::coupledShared(SharedParamKind::Clock, "E12", "", 0, 0, 'C', 0, -0.75, 3.25, 0.0),
            gnss_test::coupledShared(SharedParamKind::CodeBias, "C21", "", 0, 0, 'C', 0, 0.125, -2.0, 0.03),
            gnss_test::coupledShared(SharedParamKind::VtecSh, "", "", 2, 1, 'S', 1, 0.05, 4.0, 0.04)};
}

/// One term of the small carry, by its texts (the string form's own fields).
struct TermText {
    SharedParamKind kind;
    std::string sat, signal;
    int n, m;
    char trig;
    int sh_layer;
    double coeff, s_prev, p_prev;
};

/// The small carry: three ambiguity rows (key: station, satellite, signal) whose terms share
/// columns, a column whose value pair differs between rows (an older stash), and every text shape.
std::vector<std::pair<std::tuple<int, std::string, std::string>, std::vector<TermText>>> smallCarry() {
    using K = SharedParamKind;
    const TermText pb05{K::PhaseBias, "G05", "L1C", 0, 0, 'C', 0, 0.25, 1.5, 0.01};
    const TermText clk12{K::Clock, "E12", "", 0, 0, 'C', 0, -0.75, 3.25, 0.0};
    const TermText cb21{K::CodeBias, "C21", "", 0, 0, 'C', 0, 0.125, -2.0, 0.03};
    const TermText sh21{K::VtecSh, "", "", 2, 1, 'S', 1, 0.05, 4.0, 0.04};
    TermText clk12_old = clk12;   // the same column with an older value pair: its own record
    clk12_old.s_prev = 3.0;
    clk12_old.coeff  = 0.5;
    TermText pb05_b = pb05;       // the same column in another row: one record, another coefficient
    pb05_b.coeff = -0.375;
    return {{{0, "G05", "L1C"}, {pb05, clk12, sh21}},
            {{1, "E12", "L5Q"}, {clk12_old, cb21, pb05_b}},
            {{2, "G05", "L2W"}, {sh21, pb05, {K::PhaseBias, "E07", "L5Q", 0, 0, 'C', 0, 0.0625, 0.5, 0.02}}}};
}

/// The QS and QL lines of a serialized snapshot, in file order.
std::vector<std::string> qsQlLines(const NetworkStateSnapshot& snap) {
    std::ostringstream os;
    NetworkStateSnapshotIO::serialize(os, snap);
    std::istringstream is(os.str());
    std::vector<std::string> out;
    for (std::string ln; std::getline(is, ln);)
        if (ln.rfind("QS,", 0) == 0 || ln.rfind("QL,", 0) == 0) out.push_back(ln);
    return out;
}

}  // namespace

TEST(CouplingSnapshotTerm, TheWriteRendersTheTexts) {
    const std::vector<CoupledShared> t = terms();
    const NetworkStateSnapshot::CouplingCol pb  = couplingSnapshotCol(t[0]);
    const NetworkStateSnapshot::CouplingCol clk = couplingSnapshotCol(t[1]);
    const NetworkStateSnapshot::CouplingCol cb  = couplingSnapshotCol(t[2]);
    const NetworkStateSnapshot::CouplingCol sh  = couplingSnapshotCol(t[3]);
    EXPECT_EQ(pb.kind, static_cast<int>(SharedParamKind::PhaseBias));
    EXPECT_EQ(pb.sat, "G05");
    EXPECT_EQ(pb.signal, "L1C");
    EXPECT_EQ(pb.s_prev, 1.5);
    EXPECT_EQ(pb.p_prev, 0.01);
    EXPECT_EQ(clk.sat, "E12");
    EXPECT_EQ(clk.signal, "");
    EXPECT_EQ(clk.p_prev, 0.0);   // datum-pinned: a meaningful 0
    EXPECT_EQ(cb.kind, static_cast<int>(SharedParamKind::CodeBias));
    EXPECT_EQ(cb.sat, "C21");
    EXPECT_EQ(cb.signal, "");
    EXPECT_EQ(sh.sat, "");
    EXPECT_EQ(sh.signal, "");
    EXPECT_EQ(sh.sh_n, 2);
    EXPECT_EQ(sh.sh_m, 1);
    EXPECT_EQ(sh.sh_trig, static_cast<int>('S'));
    EXPECT_EQ(sh.sh_layer, 1);
}

TEST(CouplingSnapshotTerm, TheRestoreGivesTheTermBack) {
    CouplingExactRunCounters c;
    for (const CoupledShared& t : terms()) {
        const NetworkStateSnapshot::CouplingCol q = couplingSnapshotCol(t);
        const CoupledShared r = coupledSharedFromSnapshot(q, t.coeff, c, nullptr);
        EXPECT_EQ(r.kind, t.kind);
        EXPECT_EQ(r.id, t.id) << q.sat << " " << q.signal;
        EXPECT_EQ(r.n, t.n);
        EXPECT_EQ(r.m, t.m);
        EXPECT_EQ(r.trig, t.trig);
        EXPECT_EQ(r.sh_layer, t.sh_layer);
        EXPECT_EQ(r.coeff, t.coeff);
        EXPECT_EQ(r.s_prev, t.s_prev);
        EXPECT_EQ(r.p_prev, t.p_prev);
        expectSameRecord(couplingSnapshotCol(r), q);   // the next snapshot writes the same record
    }
    EXPECT_EQ(c.cpl_terms_no_identity, 0);
    EXPECT_FALSE(c.cpl_terms_no_identity_warned);
}

TEST(CouplingSnapshotTerm, ATextThatIsNotARenderingIsCountedAtTheRestore) {
    NetworkStateSnapshot::CouplingCol q;
    q.kind   = static_cast<int>(SharedParamKind::PhaseBias);
    q.sat    = "G5";    // not the canonical "G05"
    q.signal = "L1C";
    q.s_prev = 1.0;
    q.p_prev = 0.5;
    CouplingExactRunCounters c;
    const CoupledShared r = coupledSharedFromSnapshot(q, 0.3, c, nullptr);
    EXPECT_EQ(c.cpl_terms_no_identity, 1);
    EXPECT_FALSE(c.cpl_terms_no_identity_warned);   // no logger: counted, not warned
    EXPECT_FALSE(r.id.sat.has_value());
    EXPECT_FALSE(r.id.signal.has_value());
    EXPECT_FALSE(carryKeyOf(r.kind, r.id).has_value());   // no key: a departed term
    EXPECT_EQ(r.coeff, 0.3);
    EXPECT_EQ(r.p_prev, 0.5);
    EXPECT_EQ(couplingSnapshotCol(r).sat, "");      // the documented difference: written back empty

    const auto log = std::make_shared<spdlog::logger>("cst", std::make_shared<spdlog::sinks::null_sink_mt>());
    q.signal = "l1c";
    q.sat    = "G05";
    coupledSharedFromSnapshot(q, 0.3, c, log.get());
    EXPECT_EQ(c.cpl_terms_no_identity, 2);
    EXPECT_TRUE(c.cpl_terms_no_identity_warned);     // warned once, at the resume
}

TEST(CouplingSnapshotTerm, ASmallCarryWritesTheQsAndQlLinesOfTheStringForm) {
    // The string form: the dictionary keyed and filled from the texts themselves, as the snapshot
    // write did while the term held strings.
    NetworkStateSnapshot ref;
    {
        using Key = std::tuple<int, std::string, std::string, int, int, int, int, double, double>;
        std::map<Key, int> id_of;
        for (const auto& [row, ts] : smallCarry()) {
            std::vector<std::pair<int, double>> ents;
            for (const TermText& t : ts) {
                const Key k{static_cast<int>(t.kind), t.sat, t.signal, t.n, t.m,
                            static_cast<int>(t.trig), t.sh_layer, t.s_prev, t.p_prev};
                auto it = id_of.find(k);
                if (it == id_of.end()) {
                    NetworkStateSnapshot::CouplingCol q;
                    q.kind = static_cast<int>(t.kind);
                    q.sat = t.sat;
                    q.signal = t.signal;
                    q.sh_n = t.n;
                    q.sh_m = t.m;
                    q.sh_trig = static_cast<int>(t.trig);
                    q.sh_layer = t.sh_layer;
                    q.s_prev = t.s_prev;
                    q.p_prev = t.p_prev;
                    it = id_of.emplace(k, static_cast<int>(ref.coupling_dict.size())).first;
                    ref.coupling_dict.push_back(q);
                }
                ents.emplace_back(it->second, t.coeff);
            }
            ref.coupling_rows[row] = ents;
        }
    }
    // The typed form: the terms with their identities, through the snapshot write's own pack.
    NetworkStateSnapshot typed;
    CouplingSnapshotDict dict;
    std::vector<std::pair<int, double>> ents;
    for (const auto& [row, ts] : smallCarry()) {
        std::vector<CoupledShared> cpl;
        for (const TermText& t : ts)
            cpl.push_back(gnss_test::coupledShared(t.kind, t.sat, t.signal, t.n, t.m, t.trig, t.sh_layer,
                                                   t.coeff, t.s_prev, t.p_prev));
        ASSERT_TRUE(couplingSnapshotPack(cpl, dict, typed.coupling_dict, ents));
        typed.coupling_rows[row] = ents;
    }
    const std::vector<std::string> a = qsQlLines(ref), b = qsQlLines(typed);
    EXPECT_EQ(b, a);
    // Every record and row is written: one QS line per dictionary column, one QL line per row.
    EXPECT_EQ(a.size(), ref.coupling_dict.size() + ref.coupling_rows.size());
    // The shared columns were hoisted once: fewer records than terms (counted from the table).
    std::size_t n_terms = 0;
    for (const auto& r : smallCarry()) n_terms += r.second.size();
    EXPECT_LT(ref.coupling_dict.size(), n_terms);
}
