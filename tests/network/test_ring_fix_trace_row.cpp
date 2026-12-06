/**
 * @file test_ring_fix_trace_row.cpp
 * @brief The ring-fix trace's row writers (@ref GnssProcessor::ringFixTraceLinkRowAppend and
 *        @ref GnssProcessor::ringFixTraceCascadeRowAppend) give, byte for byte, the rows the trace
 *        wrote cell by cell into its stream before them.
 *
 * The writer of the earlier source (RingFixDecide.cpp at 39d3899, networkRingFixDecideTrace) is
 * carried below verbatim, with three substitutions only: the stream @c traces.ring_fix_trace is
 * @c out (a std::ostringstream, the classic locale as the trace's std::ofstream), the station's name
 * @c stations[...].name is @c station, and @c rf.order is @c order. Its helper @c cellOf is carried
 * verbatim too.
 *
 * The cases: a table of rows (negative zero, values that round at the last digit, a large and a tiny
 * value, NaN and both infinities in every double cell, negative integers down to the type's minimum,
 * empty text cells, every flag on and off) through both writers; each row compared alone, and the
 * whole table written into one reused buffer cleared at each row's start against one stream.
 *
 * What this suite does not check: the trace file itself (the round's identity arms compare
 * network_ring_fix.csv byte for byte).
 *
 * Suite name @c RingFixTraceRow is owned solely by this file.
 */

#include <gtest/gtest.h>

#include "math/TimeUtils.hpp"            // GnssTime
#include "network/ar/RingFixDecide.hpp"

#include <fmt/format.h>

#include <climits>
#include <cmath>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace GnssProcessor;

namespace {

// ---- The earlier writer, verbatim (RingFixDecide.cpp at 39d3899) ----

std::string cellOf(double v, int digits) {
    if (!std::isfinite(v)) return std::string();
    return fmt::format("{:.{}f}", v, digits);
}

void oldLinkRow(std::ostream& out, const GnssTime& t, const std::string& station, const RingFixDecideObs& o,
                RingFixOrder order, const char* state, const std::string& cause, const RingFixGate& gr,
                const RingFixLink& L, const std::string& audit_cell) {
        out
            << t.week << ',' << fmt::format("{:.3f}", t.tow) << ','
            << station << ',' << o.id.sat << ',' << o.id.sig1
            << ',' << o.id.sig2 << ',' << o.ring << ','
            << ((order == RingFixOrder::Certain ? o.have_float : o.candidate) ? 1 : 0) << ',' << state << ','
            << cause << ',' << (o.have_float ? cellOf(o.f1, 4) : std::string()) << ','
            << (o.have_float ? cellOf(o.f2, 4) : std::string()) << ','
            << (gr.valid ? cellOf(gr.n_if, 4) : std::string()) << ','
            << (gr.valid ? cellOf(gr.sigma_if, 4) : std::string()) << ','
            << (gr.valid ? cellOf(gr.frac_if, 4) : std::string()) << ','
            << (gr.valid ? std::to_string(gr.wl) : std::string()) << ','
            << (gr.valid ? cellOf(gr.frac_wl, 4) : std::string()) << ','
            << ((L.held || gr.valid) ? std::to_string(L.held ? L.n1 : gr.n1) : std::string()) << ','
            << ((L.held || gr.valid) ? std::to_string(L.held ? L.n2 : gr.n2) : std::string()) << ','
            << (o.have_lat1 ? std::to_string(o.lat1) : std::string()) << ','
            << (o.have_lat2 ? std::to_string(o.lat2) : std::string()) << ','
            << (o.have_resid ? cellOf(o.resid_if_m, 5) : std::string()) << ',' << L.streak << ','
            << audit_cell << '\n';
}

void oldCascadeRow(std::ostream& out, const GnssTime& t, const std::string& station,
                   const RingFixCascadeTraceRow& tr) {
        out
            << t.week << ',' << fmt::format("{:.3f}", t.tow) << ','
            << station << ',' << tr.id.sat << ',' << tr.id.sig1
            << ',' << tr.id.sig2 << ",-1,1," << tr.state << ',' << tr.cause << ','
            << (tr.have_float ? cellOf(tr.f_ref, 4) : std::string()) << ','
            << (tr.have_float ? cellOf(tr.f3, 4) : std::string()) << ",,"
            << (tr.gate.valid ? cellOf(tr.gate.sigma, 4) : std::string()) << ",,"
            << (tr.gate.valid ? std::to_string(tr.gate.d) : std::string()) << ','
            << (tr.gate.valid ? cellOf(tr.gate.frac, 4) : std::string()) << ','
            << std::to_string(tr.n_ref) << ','
            << (tr.have_n3 ? std::to_string(tr.n3) : std::string()) << ",,,"
            << (tr.have_resid ? cellOf(tr.resid_m, 5) : std::string()) << ',' << tr.streak << ','
            << tr.audit << '\n';
}

// ---- The table ----

/// The doubles every double cell takes in turn: negative zero, values that round at the last digit
/// of four and five decimals, a large and a tiny value of both signs, NaN and both infinities.
std::vector<double> doubles() {
    const double inf = std::numeric_limits<double>::infinity();
    return {0.0,     -0.0,     0.12345, 0.99995, -1.99995, 2.000005, 0.000049999, -0.00005,
            1e300,   -1e300,   1e-300,  -1e-300, 123456789.123456789,
            std::numeric_limits<double>::quiet_NaN(), inf, -inf};
}

/// The integers every integer cell takes in turn (negative ones down to the type's minimum).
std::vector<long long> integers() { return {0, 1, -1, 7, -7, 123456789012345LL, -123456789012345LL, LLONG_MAX, LLONG_MIN}; }

/// The int cells' values (the ring, the streak, the week).
std::vector<int> ints() { return {0, 1, -1, 2417, -2, INT_MAX, INT_MIN}; }

/// The times of week, the last of which rounds up at the third decimal.
std::vector<double> tows() { return {0.0, 30.0, 261060.0, 604799.9995, 86400.0005, -0.0}; }

/// One pair link's inputs.
struct LinkCase {
    GnssTime t;
    std::string station;
    RingFixDecideObs o;
    RingFixOrder order{RingFixOrder::Ring};
    const char* state{"refused"};
    std::string cause;
    RingFixGate gr;
    RingFixLink L;
    std::string audit_cell;
};

/// The link table: entry k takes values of each list at its own offset (cyclically) and flags that
/// vary with k; then one entry per double with every flag on and that double in every double cell, and
/// one per integer with every flag on and that integer in every integer cell.
std::vector<LinkCase> linkTable() {
    const std::vector<double> d = doubles();
    const std::vector<long long> n = integers();
    const std::vector<int> i = ints();
    const std::vector<double> tw = tows();
    const std::vector<std::string> texts = {"", "WTZZ00DEU", "G05", "L1C", "L2W", "fraction", "right", "wrong"};
    const char* states[] = {"held", "decided", "would_hold", "refused"};
    const std::size_t rows = 4 * d.size();
    std::vector<LinkCase> out;
    for (std::size_t k = 0; k < rows; ++k) {
        LinkCase c;
        c.t.week = i[k % i.size()];
        c.t.tow = tw[k % tw.size()];
        c.station = texts[k % texts.size()];
        c.o.id = {static_cast<int>(k), texts[(k + 2) % texts.size()], texts[(k + 3) % texts.size()],
                  texts[(k + 4) % texts.size()]};
        c.o.ring = i[(k + 1) % i.size()];
        c.o.candidate = (k & 1) != 0;
        c.o.have_float = (k & 2) != 0 || k % 5 == 0;
        c.o.f1 = d[k % d.size()];
        c.o.f2 = d[(k + 1) % d.size()];
        c.o.have_lat1 = (k & 4) != 0;
        c.o.have_lat2 = (k & 8) != 0;
        c.o.lat1 = n[k % n.size()];
        c.o.lat2 = n[(k + 3) % n.size()];
        c.o.have_resid = (k % 3) != 0;
        c.o.resid_if_m = d[(k + 5) % d.size()];
        c.order = (k / 2) % 2 == 0 ? RingFixOrder::Ring : RingFixOrder::Certain;
        c.state = states[k % 4];
        c.cause = texts[(k + 5) % texts.size()];
        c.gr.valid = (k & 16) == 0;
        c.gr.n_if = d[(k + 2) % d.size()];
        c.gr.sigma_if = d[(k + 3) % d.size()];
        c.gr.frac_if = d[(k + 4) % d.size()];
        c.gr.frac_wl = d[(k + 6) % d.size()];
        c.gr.wl = n[(k + 1) % n.size()];
        c.gr.n1 = n[(k + 2) % n.size()];
        c.gr.n2 = n[(k + 4) % n.size()];
        c.L.held = (k & 32) != 0;
        c.L.n1 = n[(k + 5) % n.size()];
        c.L.n2 = n[(k + 6) % n.size()];
        c.L.streak = i[(k + 2) % i.size()];
        c.audit_cell = texts[(k + 6) % texts.size()];
        out.push_back(c);
    }
    LinkCase all_on;
    all_on.o.have_float = all_on.o.have_lat1 = all_on.o.have_lat2 = all_on.o.have_resid = true;
    all_on.gr.valid = true;
    for (const double v : d) {
        LinkCase c = all_on;
        c.o.f1 = c.o.f2 = c.o.resid_if_m = v;
        c.gr.n_if = c.gr.sigma_if = c.gr.frac_if = c.gr.frac_wl = v;
        out.push_back(c);
    }
    for (std::size_t k = 0; k < n.size(); ++k) {
        LinkCase c = all_on;
        c.L.held = (k & 1) != 0;   // the held integers, or the gate's
        c.o.lat1 = c.o.lat2 = c.gr.wl = c.gr.n1 = c.gr.n2 = c.L.n1 = c.L.n2 = n[k];
        c.t.week = c.o.ring = c.L.streak = i[k % i.size()];
        out.push_back(c);
    }
    return out;
}

/// The cascade table, built the same way.
std::vector<std::pair<GnssTime, std::pair<std::string, RingFixCascadeTraceRow>>> cascadeTable() {
    const std::vector<double> d = doubles();
    const std::vector<long long> n = integers();
    const std::vector<int> i = ints();
    const std::vector<double> tw = tows();
    const std::vector<std::string> texts = {"", "KOKV00USA", "E19", "L1C", "L5Q", "persist", "held", "WRONG"};
    const std::size_t rows = 4 * d.size();
    std::vector<std::pair<GnssTime, std::pair<std::string, RingFixCascadeTraceRow>>> out;
    for (std::size_t k = 0; k < rows; ++k) {
        GnssTime t;
        t.week = i[k % i.size()];
        t.tow = tw[(k + 1) % tw.size()];
        RingFixCascadeTraceRow tr;
        tr.id = {static_cast<int>(k), texts[(k + 2) % texts.size()], texts[(k + 3) % texts.size()],
                 texts[(k + 4) % texts.size()]};
        tr.state = texts[(k + 6) % texts.size()];
        tr.cause = texts[(k + 5) % texts.size()];
        tr.audit = texts[(k + 7) % texts.size()];
        tr.have_float = (k & 1) != 0 || k % 5 == 0;
        tr.f_ref = d[k % d.size()];
        tr.f3 = d[(k + 1) % d.size()];
        tr.gate.valid = (k & 2) != 0;
        tr.gate.d = n[k % n.size()];
        tr.gate.frac = d[(k + 2) % d.size()];
        tr.gate.sigma = d[(k + 3) % d.size()];
        tr.n_ref = n[(k + 1) % n.size()];
        tr.n3 = n[(k + 2) % n.size()];
        tr.have_n3 = (k & 4) != 0;
        tr.have_resid = (k & 8) != 0;
        tr.resid_m = d[(k + 4) % d.size()];
        tr.streak = i[(k + 3) % i.size()];
        out.push_back({t, {texts[k % texts.size()], tr}});
    }
    RingFixCascadeTraceRow all_on;
    all_on.have_float = all_on.gate.valid = all_on.have_n3 = all_on.have_resid = true;
    for (const double v : d) {
        RingFixCascadeTraceRow tr = all_on;
        tr.f_ref = tr.f3 = tr.gate.frac = tr.gate.sigma = tr.resid_m = v;
        out.push_back({GnssTime{}, {std::string(), tr}});
    }
    for (std::size_t k = 0; k < n.size(); ++k) {
        RingFixCascadeTraceRow tr = all_on;
        tr.gate.d = tr.n_ref = tr.n3 = n[k];
        tr.streak = i[k % i.size()];
        out.push_back({GnssTime{}, {std::string(), tr}});
    }
    return out;
}

}  // namespace

TEST(RingFixTraceRow, EveryLinkRowEqualsTheCellByCellRow) {
    const std::vector<LinkCase> table = linkTable();
    std::size_t compared = 0;
    for (const LinkCase& c : table) {
        std::ostringstream old;
        oldLinkRow(old, c.t, c.station, c.o, c.order, c.state, c.cause, c.gr, c.L, c.audit_cell);
        std::string now;
        ringFixTraceLinkRowAppend(now, c.t.week, c.t.tow, c.station, c.o, c.order, c.state, c.cause, c.gr, c.L,
                                  c.audit_cell);
        EXPECT_EQ(now, old.str()) << "row " << compared;
        ++compared;
    }
    EXPECT_EQ(compared, table.size());
    EXPECT_EQ(table.size(), 4 * doubles().size() + doubles().size() + integers().size());
}

TEST(RingFixTraceRow, EveryCascadeRowEqualsTheCellByCellRow) {
    const auto table = cascadeTable();
    std::size_t compared = 0;
    for (const auto& [t, sr] : table) {
        std::ostringstream old;
        oldCascadeRow(old, t, sr.first, sr.second);
        std::string now;
        ringFixTraceCascadeRowAppend(now, t.week, t.tow, sr.first, sr.second);
        EXPECT_EQ(now, old.str()) << "row " << compared;
        ++compared;
    }
    EXPECT_EQ(compared, table.size());
}

TEST(RingFixTraceRow, OneBufferClearedAtEachRowGivesTheStreamOfAllRows) {
    // As the trace writes: links then cascades, one buffer cleared at each row's start, written whole.
    const std::vector<LinkCase> links = linkTable();
    const auto cascades = cascadeTable();
    std::ostringstream old, now;
    std::string buf;
    for (const LinkCase& c : links) {
        oldLinkRow(old, c.t, c.station, c.o, c.order, c.state, c.cause, c.gr, c.L, c.audit_cell);
        buf.clear();
        ringFixTraceLinkRowAppend(buf, c.t.week, c.t.tow, c.station, c.o, c.order, c.state, c.cause, c.gr, c.L,
                                  c.audit_cell);
        now.write(buf.data(), static_cast<std::streamsize>(buf.size()));
    }
    for (const auto& [t, sr] : cascades) {
        oldCascadeRow(old, t, sr.first, sr.second);
        buf.clear();
        ringFixTraceCascadeRowAppend(buf, t.week, t.tow, sr.first, sr.second);
        now.write(buf.data(), static_cast<std::streamsize>(buf.size()));
    }
    EXPECT_EQ(now.str(), old.str());
    std::size_t lines = 0;
    for (const char ch : now.str()) lines += (ch == '\n') ? 1 : 0;
    EXPECT_EQ(lines, links.size() + cascades.size());
}
