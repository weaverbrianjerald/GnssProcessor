/**
 * @file CouplingExact.cpp
 * @brief The exact conditional time update of the carried coupling rows; the
 *        derivation and the index spaces are in the header.
 */

#include "network/carry/CouplingExact.hpp"
#include "network/solve/Estimator.hpp"   // SharedParamKind (the typed key)

#include <algorithm>
#include <cmath>
#include <tuple>
#include <type_traits>   // the plain-value check of CarriedId
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

// The run-end reports at the end of this file:
#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "network/runend/RunEnd.hpp"
#include <memory>
#include <spdlog/spdlog.h>
#include <string>

namespace GnssProcessor {

namespace {

/// Whether the column blocks (@p width a multiple of 4, then @p last) get the panels of the whole
/// solve from Eigen's blocking heuristic for a triangular solve (see ldltInverseColumns).
///
/// Eigen's triangular solve with a matrix right-hand side walks the depth in panels of @c kc, solves
/// each panel's triangle in strips of max(@c mr, @c nr) rows, and updates the rows below with the
/// blocked kernel over row panels of @c mc and column tiles of @c nr.  Every one of those cuts is a
/// property of the rows (the order n and the panels), except the column tiles: a column's arithmetic
/// depends on the tile of @c nr columns it falls in, not on how many columns share the call.  The
/// blocks start at multiples of 4, so with @c nr = 4 each column keeps its tile, and the solve over a
/// block equals the whole solve's columns when the block gets the whole solve's @c kc and @c mc.  This
/// holds for either accepted tile: SSE2 doubles (@c mr = 4, `GNSS_ARCH=SSE2`) and AVX2 with fused multiply-add
/// (@c mr = 12, `/arch:AVX2`, the default build).  tests/network/test_harvest_coupling_parallel.cpp checks
/// it against the whole solve on the tile of the build it runs in.
bool inverseSplitExact(Eigen::Index n, Eigen::Index width, Eigen::Index last) {
    using Traits = Eigen::internal::gebp_traits<double, double>;
    if (Traits::nr != 4 || width % Traits::nr != 0 || width < 8 || last < 8) return false;
    const auto panels = [n](Eigen::Index cols, Eigen::Index& kc, Eigen::Index& mc) {
        kc = n;
        mc = n;
        Eigen::Index nc = cols;
        Eigen::internal::computeProductBlockingSizes<double, double, 4>(kc, mc, nc, Eigen::Index(1));
    };
    Eigen::Index kc0, mc0, kc1, mc1, kc2, mc2;
    panels(n, kc0, mc0);
    panels(width, kc1, mc1);
    panels(last, kc2, mc2);
    return kc0 == kc1 && kc0 == kc2 && mc0 == mc1 && mc0 == mc2;
}

}  // namespace

Eigen::MatrixXd ldltInverseColumns(const Eigen::LDLT<Eigen::MatrixXd>& f, Eigen::Index n,
                                   int n_threads, bool* split) {
    if (split) *split = false;
#ifdef _OPENMP
    if (n_threads > 1 && n >= 16 && Eigen::nbThreads() == 1 && !omp_in_parallel()) {
        // Column blocks: a width that is a multiple of 4 (at least 8) and gives about one block per
        // thread; a remainder narrower than 8 joins the last block.
        Eigen::Index width = (n + n_threads - 1) / n_threads;
        width = std::max<Eigen::Index>(8, (width + 3) & ~Eigen::Index(3));
        Eigen::Index n_blocks = (n + width - 1) / width;
        Eigen::Index last = n - (n_blocks - 1) * width;
        if (last < 8 && n_blocks > 1) {
            --n_blocks;
            last += width;
        }
        if (n_blocks >= 2 && inverseSplitExact(n, width, last)) {
            Eigen::MatrixXd out(n, n);
            std::vector<char> failed(static_cast<std::size_t>(n_blocks), 0);
            // The epoch's one team size, also when there are fewer blocks than threads: under
            // MSVC's OpenMP runtime a region of another size rebuilds the team (about 9 ms of wall
            // per change).
            #pragma omp parallel for schedule(dynamic) num_threads(n_threads)
            for (long long b = 0; b < static_cast<long long>(n_blocks); ++b) {
                const Eigen::Index c0 = static_cast<Eigen::Index>(b) * width;
                const Eigen::Index w = (static_cast<Eigen::Index>(b) + 1 < n_blocks) ? width : last;
                try {
                    out.middleCols(c0, w) = f.solve(Eigen::MatrixXd::Identity(n, n).middleCols(c0, w));
                } catch (...) {
                    failed[static_cast<std::size_t>(b)] = 1;
                }
            }
            if (std::find(failed.begin(), failed.end(), char(1)) == failed.end()) {
                if (split) *split = true;
                return out;
            }
        }
    }
#else
    (void)n_threads;
#endif
    return f.solve(Eigen::MatrixXd::Identity(n, n));
}

namespace {

// ---- The rows' sums M_S - F g, over tiles of F ----

/// A packet of the build's instruction set: four values under AVX2, two under SSE2.
using Lane = Eigen::internal::packet_traits<double>::type;
constexpr Eigen::Index kLane      = Eigen::internal::packet_traits<double>::size;
constexpr Eigen::Index kTile      = 3 * kLane;   ///< Values of a row held in registers together.
constexpr Eigen::Index kTileDepth = 128;         ///< Columns of F per pass: a tile's part stays in the first cache.
constexpr int          kTileRows  = 4;           ///< Rows updated together.

/// F cut into tiles of kTile rows, each stored column after column; the last tile is filled up with zeros.
void tilesOfF(CouplingExactEpoch& ep) {
    const Eigen::Index n = ep.F.rows(), n_tiles = (n + kTile - 1) / kTile;
    ep.f_tiles.assign(static_cast<std::size_t>(n_tiles * kTile * n), 0.0);
    for (Eigen::Index b = 0; b < n_tiles; ++b) {
        const Eigen::Index j0 = b * kTile, height = std::min(kTile, n - j0);
        for (Eigen::Index s = 0; s < n; ++s)
            for (Eigen::Index j = 0; j < height; ++j)
                ep.f_tiles[static_cast<std::size_t>(j0 * n + s * kTile + j)] = ep.F(j0 + j, s);
    }
}

/// K rows over one pass of one tile: m_k(j) = m_k(j) - F(j,s) g_k(s), for s ascending.  A product and a
/// difference, each rounded, as the update of a whole row by one column of F after the other rounds them.
template <int K>
void subtractTile(const double* f, Eigen::Index depth, const double* const* g, double* const* m) {
    using namespace Eigen::internal;
    Lane a[K][3];
    for (int k = 0; k < K; ++k)
        for (int l = 0; l < 3; ++l) a[k][l] = ploadu<Lane>(m[k] + l * kLane);
    for (Eigen::Index s = 0; s < depth; ++s, f += kTile)
        for (int k = 0; k < K; ++k) {
            const Lane gk = pset1<Lane>(g[k][s]);
            a[k][0] = psub(a[k][0], pmul(ploadu<Lane>(f), gk));
            a[k][1] = psub(a[k][1], pmul(ploadu<Lane>(f + kLane), gk));
            a[k][2] = psub(a[k][2], pmul(ploadu<Lane>(f + 2 * kLane), gk));
        }
    for (int k = 0; k < K; ++k)
        for (int l = 0; l < 3; ++l) pstoreu(m[k] + l * kLane, a[k][l]);
}

/// Up to kTileRows rows over one pass of tile @p b.  The last tile may reach past the rows' end: it works on copies.
void subtractTileRows(const double* f, Eigen::Index depth, const double* const* g, double* const* m, int n_rows,
                      Eigen::Index height) {
    double copy[kTileRows][kTile];
    double* at[kTileRows];
    for (int k = 0; k < n_rows; ++k) {
        at[k] = m[k];
        if (height == kTile) continue;
        at[k] = copy[k];
        std::fill(copy[k], copy[k] + kTile, 0.0);
        std::copy(m[k], m[k] + height, copy[k]);
    }
    switch (n_rows) {
        case 1: subtractTile<1>(f, depth, g, at); break;
        case 2: subtractTile<2>(f, depth, g, at); break;
        case 3: subtractTile<3>(f, depth, g, at); break;
        default: subtractTile<kTileRows>(f, depth, g, at); break;
    }
    if (height == kTile) return;
    for (int k = 0; k < n_rows; ++k) std::copy(copy[k], copy[k] + height, m[k]);
}

/// m_k = m_k - F g_k for every row of @p rows (the first @p n_rows).
void subtractFg(const CouplingExactEpoch& ep, CouplingExactRow* rows, std::size_t n_rows) {
    const Eigen::Index n = ep.nS();
    for (Eigen::Index s0 = 0; s0 < n; s0 += kTileDepth) {
        const Eigen::Index depth = std::min(kTileDepth, n - s0);
        for (Eigen::Index j0 = 0; j0 < n; j0 += kTile) {
            const double* f = ep.f_tiles.data() + j0 * n + s0 * kTile;
            for (std::size_t k0 = 0; k0 < n_rows; k0 += kTileRows) {
                const int here = static_cast<int>(std::min<std::size_t>(kTileRows, n_rows - k0));
                const double* g[kTileRows];
                double* m[kTileRows];
                for (int k = 0; k < here; ++k) {
                    g[k] = rows[k0 + static_cast<std::size_t>(k)].g.data() + s0;
                    m[k] = rows[k0 + static_cast<std::size_t>(k)].m_new.data() + j0;
                }
                subtractTileRows(f, depth, g, m, here, std::min(kTile, n - j0));
            }
        }
    }
}

// ---- End of the rows' sums ----

}  // namespace

bool couplingExactFactor(CouplingExactEpoch& ep, int solve_threads) {
    ep.ok = false;
    ep.inverse_split = false;
    ep.f_tiles.clear();
    const Eigen::Index n = ep.nS();
    if (ep.q_s.size() != n || ep.shat_s.size() != n
        || static_cast<Eigen::Index>(ep.col_of_s.size()) != n)
        return false;
    if (n == 0) {            // nothing carried with a finite inflation: every term re-attributes to nothing
        ep.F.resize(0, 0);
        ep.ok = true;
        return true;
    }
    Eigen::MatrixXd A(n, n);
    for (Eigen::Index a = 0; a < n; ++a) {
        const int pa = ep.p_of_s[static_cast<std::size_t>(a)];
        for (Eigen::Index b = 0; b < n; ++b) {
            const int pb = ep.p_of_s[static_cast<std::size_t>(b)];
            A(a, b) = 0.5 * (ep.P(pa, pb) + ep.P(pb, pa));
        }
        A(a, a) += ep.q_s(a);
    }
    for (const auto& [a, b, v] : ep.q_off)   // a seam's level noise, the pivot's walk two clocks share
        if (a >= 0 && b >= 0 && a < n && b < n) A(a, b) += v;
    if (!A.allFinite()) return false;
    // Correlation scaling, as the dense fold inverts its block: the matrix mixes
    // phase-stiff entries (~1e-9 m^2) with loose clock entries (~1e-2 m^2).
    Eigen::VectorXd dinv(n);
    for (Eigen::Index a = 0; a < n; ++a) {
        if (!(A(a, a) > 0.0)) return false;
        dinv(a) = 1.0 / std::sqrt(A(a, a));
    }
    const Eigen::MatrixXd C = dinv.asDiagonal() * A * dinv.asDiagonal();
    const Eigen::LDLT<Eigen::MatrixXd> f(C);
    if (f.info() != Eigen::Success || !f.isPositive()) return false;
    // A zero pivot slips through isPositive() on a semidefinite matrix.
    const Eigen::VectorXd dvec = f.vectorD();
    const double dmax = dvec.cwiseAbs().maxCoeff();
    if (!(dmax > 0.0) || !(dvec.minCoeff() > 1e-14 * dmax)) return false;
    const Eigen::MatrixXd Cinv = ldltInverseColumns(f, n, solve_threads, &ep.inverse_split);
    ep.F = dinv.asDiagonal() * Cinv * dinv.asDiagonal();
    ep.F = 0.5 * (ep.F + ep.F.transpose()).eval();
    if (!ep.F.allFinite()) return false;
    tilesOfF(ep);
    ep.ok = true;
    return true;
}

namespace {

// The packing of CarryKey: every field fits its bits (the header's layout).
static_assert(static_cast<int>(SharedParamKind::Clock) == 0 && static_cast<int>(SharedParamKind::CodeBias) == 1
                  && static_cast<int>(SharedParamKind::PhaseBias) == 2,
              "CarryKey packs the kind plus 1 into two bits");
static_assert(static_cast<unsigned>(System::Unknown) < 256u, "CarryKey packs the constellation into eight bits");
static_assert(sizeof(char) == 1 && sizeof(ObsType) == 1, "CarryKey packs each observable character into eight bits");

}  // namespace

std::optional<CarryKey> carryKeyOf(SharedParamKind kind, const SatId& sat,
                                   const std::optional<ObservableId>& signal) {
    if (kind != SharedParamKind::Clock && kind != SharedParamKind::CodeBias && kind != SharedParamKind::PhaseBias)
        return std::nullopt;
    if (!sat.valid()) return std::nullopt;   // PRN 1 to 99: eight bits
    std::uint64_t k = (static_cast<std::uint64_t>(static_cast<int>(kind) + 1) << 48)
                    | (static_cast<std::uint64_t>(static_cast<unsigned>(sat.sys)) << 40)
                    | (static_cast<std::uint64_t>(sat.prn) << 32);
    if (kind != SharedParamKind::Clock && signal) {
        k |= (std::uint64_t{1} << 24)
           | (static_cast<std::uint64_t>(static_cast<unsigned char>(signal->type)) << 16)
           | (static_cast<std::uint64_t>(static_cast<unsigned char>(signal->signal.digit)) << 8)
           |  static_cast<std::uint64_t>(static_cast<unsigned char>(signal->signal.attribute));
    }
    return CarryKey{k};
}

std::optional<CarryKey> carryKeyOf(SharedParamKind kind, std::string_view sat, std::string_view signal) {
    const std::optional<SatId> s = SatId::parse(sat);
    if (!s || s->str() != sat) return std::nullopt;   // canonical renderings only: one text, one key
    std::optional<ObservableId> o;
    if (kind != SharedParamKind::Clock && !signal.empty()) {
        o = ObservableId::parse(s->sys, signal);
        if (!o || o->str() != signal) return std::nullopt;
    }
    return carryKeyOf(kind, *s, o);
}

static_assert(std::is_trivially_copyable_v<CarriedId> && std::is_trivially_destructible_v<CarriedId>,
              "a carried term's identity is a plain value");

std::string CarriedId::satText() const { return sat ? sat->str() : std::string(); }

std::string CarriedId::signalText() const { return signal ? signal->str() : std::string(); }

std::optional<CarriedId> carriedIdOf(std::string_view sat, std::string_view signal) {
    CarriedId id;
    if (!sat.empty()) {
        const std::optional<SatId> s = SatId::parse(sat);
        if (!s || s->str() != sat) return std::nullopt;   // canonical renderings only
        id.sat = *s;
    }
    if (!signal.empty()) {
        if (!id.sat) return std::nullopt;                  // a signal names a satellite's observable
        const std::optional<ObservableId> o = ObservableId::parse(id.sat->sys, signal);
        if (!o || o->str() != signal) return std::nullopt;
        id.signal = *o;
    }
    return id;
}

std::optional<CarryKey> carryKeyOf(SharedParamKind kind, const CarriedId& id) {
    if (!id.sat) return std::nullopt;
    return carryKeyOf(kind, *id.sat, id.signal);
}

std::optional<CarryKey> carryKeyCounted(SharedParamKind kind, std::string_view sat, std::string_view signal,
                                        CouplingExactRunCounters& c, spdlog::logger* log) {
    const std::optional<CarryKey> k = carryKeyOf(kind, sat, signal);
    if (k) return k;
    ++c.cxu_keys_no_identity;
    if (log && !c.cxu_keys_no_identity_warned) {
        c.cxu_keys_no_identity_warned = true;
        log->warn("Network (exact coupling update): a carried entry has no typed identity (kind {}, satellite "
                  "'{}', signal '{}'); the exact update treats it as not stashed. Further ones are counted "
                  "in the run-end report.",
                  static_cast<int>(kind), sat, signal);
    }
    return std::nullopt;
}

CarriedId carriedIdCounted(SharedParamKind kind, std::string_view sat, std::string_view signal,
                           CouplingExactRunCounters& c, spdlog::logger* log) {
    const std::optional<CarriedId> id = carriedIdOf(sat, signal);
    if (id) return *id;
    ++c.cpl_terms_no_identity;
    if (log && !c.cpl_terms_no_identity_warned) {
        c.cpl_terms_no_identity_warned = true;
        log->warn("Network (carried terms): a coupling term built from texts has no typed identity (kind {}, "
                  "satellite '{}', signal '{}'); it is kept without one (no key, no column: a departed "
                  "term). Further ones are counted in the run-end report.",
                  static_cast<int>(kind), sat, signal);
    }
    return CarriedId{};
}

namespace {

/// The per-row temporaries of exactRowBegin, one set per thread, reused row to row: each is
/// cleared or assigned whole at the row's start before it is read.
struct ExactRowTemps {
    /// The D terms in the order met, with that order (the stable order of the sort by P row).
    std::vector<std::tuple<int, int, double>> md;
    /// Clock-family sums per constellation letter, ascending by letter (a handful of letters).
    std::vector<std::pair<char, double>> clk_old;
};

/// A row's update up to its sums: the terms sorted into S and D, the harvested clock-family sums, g = Q_S M_S,
/// and m_new at M_S.
void exactRowBegin(const CouplingExactEpoch& ep, const std::vector<std::pair<int, double>>& terms,
                   CouplingExactRow& r) {
    // Every field from its default first: nothing of the row this storage held before is read.
    const Eigen::Index nS = ep.nS();
    r.ok = false;
    r.m_s.setZero(nS);
    r.u_d.setZero(nS);
    r.z.setZero(nS);
    r.g.setZero(nS);
    r.m_d.clear();
    r.var_add = 0.0;
    r.var_raw = 0.0;
    r.clk_deficit.clear();
    r.n_s = 0;
    for (int& n : r.n_d_route) n = 0;
    if (!ep.ok) {
        r.m_new.resize(0);   // as a new row holds it
        return;
    }
    thread_local ExactRowTemps w;
    // The D terms in the order met; a repeated P row is summed below, from 0.0 in that order,
    // and the rows come out ascending (what a std::map<int, double> would hold).
    std::vector<std::tuple<int, int, double>>& md = w.md;
    md.clear();
    // Clock-family sums per constellation letter, ascending by letter, each from 0.0 in the
    // order met (a handful of letters).
    std::vector<std::pair<char, double>>& clk_old = w.clk_old;
    clk_old.clear();
    for (const auto& [p, c] : terms) {
        if (p < 0 || p >= static_cast<int>(ep.s_of_p.size()) || c == 0.0 || !std::isfinite(c))
            continue;
        if (ep.clk_p[static_cast<std::size_t>(p)]) {
            const char cc = ep.cc_p[static_cast<std::size_t>(p)];
            auto it = std::lower_bound(clk_old.begin(), clk_old.end(), cc,
                                       [](const auto& e, char k) { return e.first < k; });
            if (it == clk_old.end() || it->first != cc) it = clk_old.insert(it, {cc, 0.0});
            it->second += c;
        }
        const int s = ep.s_of_p[static_cast<std::size_t>(p)];
        if (s >= 0) {
            r.m_s(s) += c;
            ++r.n_s;
        } else {
            md.emplace_back(p, static_cast<int>(md.size()), c);   // (P row, order met, coefficient)
            const int route = ep.route_p[static_cast<std::size_t>(p)];
            if (route >= 0 && route < kCouplingExactRoutes) ++r.n_d_route[route];
        }
    }
    // By P row, then by the order met: the order of a stable sort by P row, without its buffer.
    std::sort(md.begin(), md.end(), [](const auto& x, const auto& y) {
        return std::get<0>(x) != std::get<0>(y) ? std::get<0>(x) < std::get<0>(y)
                                                : std::get<1>(x) < std::get<1>(y);
    });
    for (const auto& [p, seq, c] : md) {
        if (r.m_d.empty() || r.m_d.back().first != p) r.m_d.emplace_back(p, 0.0);
        r.m_d.back().second += c;
    }
    // g = Q_S M_S; Q_S is diagonal except for the pairs of q_off: a switch-on seam's level noise (a satellite's
    // clock and phase-bias columns) and the pivot's walk two clocks share (network.clock_pivot_frame_q).
    // Every formula below holds for a general symmetric Q_S.
    r.g = ep.q_s.cwiseProduct(r.m_s);
    for (const auto& [a, b, v] : ep.q_off)
        if (a >= 0 && b >= 0 && a < nS && b < nS) r.g(a) += v * r.m_s(b);
    r.m_new = r.m_s;
    // The clock-family deficit starts at the harvested sums; exactRowEnd takes the new coefficients off.
    for (const auto& [cc, s0] : clk_old) r.clk_deficit[cc] += s0;
}

/// A row's update from its sums on (m_new holds M_S - F g): the D terms' share, the inflation, the clock-family
/// deficit.
void exactRowEnd(const CouplingExactEpoch& ep, CouplingExactRow& r) {
    const Eigen::Index nS = ep.nS();
    // m_new = M_S - F g + z, with z = F u_d and u_d = P_{S,D} M_D.
    if (!r.m_d.empty() && nS > 0) {
        for (const auto& [p, c] : r.m_d)
            for (Eigen::Index a = 0; a < nS; ++a)
                r.u_d(a) += ep.P(ep.p_of_s[static_cast<std::size_t>(a)], p) * c;
        r.z.noalias() = ep.F * r.u_d;
        r.m_new += r.z;
    }
    // M'BM = m_new'g + g'z + (M_D' P_DD M_D - u_d'z)
    double t = 0.0;
    for (Eigen::Index s = 0; s < nS; ++s) t += (r.m_new(s) + r.z(s)) * r.g(s);
    double dd = 0.0;
    for (const auto& [p1, c1] : r.m_d)
        for (const auto& [p2, c2] : r.m_d) dd += c1 * c2 * ep.P(p1, p2);
    if (nS > 0) dd -= r.u_d.dot(r.z);
    r.var_raw = t + dd;
    r.var_add = std::max(0.0, r.var_raw);
    // The clock-family deficit per constellation (the pinned pivot takes it).
    for (Eigen::Index s = 0; s < nS; ++s) {
        const int p = ep.p_of_s[static_cast<std::size_t>(s)];
        if (ep.clk_p[static_cast<std::size_t>(p)])
            r.clk_deficit[ep.cc_p[static_cast<std::size_t>(p)]] -= r.m_new(s);
    }
    r.ok = r.m_new.allFinite() && r.z.allFinite() && std::isfinite(r.var_raw);
}

}  // namespace

void couplingExactRow(const CouplingExactEpoch& ep, const std::vector<std::pair<int, double>>& terms,
                      CouplingExactRow& r) {
    exactRowBegin(ep, terms, r);
    if (!ep.ok) return;
    subtractFg(ep, &r, 1);
    exactRowEnd(ep, r);
}

CouplingExactRow couplingExactRow(const CouplingExactEpoch& ep,
                                  const std::vector<std::pair<int, double>>& terms) {
    CouplingExactRow r;
    couplingExactRow(ep, terms, r);
    return r;
}

void couplingExactRows(const CouplingExactEpoch& ep, const std::vector<std::vector<std::pair<int, double>>>& terms,
                       std::vector<CouplingExactRow>& rows, std::size_t n) {
    for (std::size_t k = 0; k < n; ++k) exactRowBegin(ep, terms[k], rows[k]);
    if (!ep.ok) return;
    subtractFg(ep, rows.data(), n);
    for (std::size_t k = 0; k < n; ++k) exactRowEnd(ep, rows[k]);
}

double couplingExactCross(const CouplingExactEpoch& ep, const CouplingExactRow& a,
                          const CouplingExactRow& b) {
    if (!a.ok || !b.ok) return 0.0;
    // M_a'BM_b = m_new,a'g_b + g_a'z_b + (M_D,a' P_DD M_D,b - u_d,a'z_b)
    double t = 0.0;
    for (Eigen::Index s = 0; s < ep.nS(); ++s) t += a.m_new(s) * b.g(s);
    for (Eigen::Index s = 0; s < ep.nS(); ++s) t += b.z(s) * a.g(s);
    double dd = 0.0;
    for (const auto& [p1, c1] : a.m_d)
        for (const auto& [p2, c2] : b.m_d) dd += c1 * c2 * ep.P(p1, p2);
    if (ep.nS() > 0) dd -= a.u_d.dot(b.z);
    return t + dd;
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

// Run-end report: the exact coupling time update.
int networkCouplingExactRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;

    // Printed only when the count is not zero, and before the exact update's gate: the harvest and
    // the warm-resume restore build terms with the exact update off too.
    if (ctx.counters.cpl_terms_no_identity > 0)
        log->warn("Network (carried terms): {} coupling term(s) built from texts had no typed identity (a "
                  "satellite or signal text that is not a canonical rendering), counted once per descriptor "
                  "and epoch at the harvest and once per term at the warm-resume restore; each was kept "
                  "without one (no key, no column).",
                  ctx.counters.cpl_terms_no_identity);
    if (!ctx.knobs.carry_cpl_exact) return 0;
    // Run-end telemetry (invariant 4).  `rows exact = 0` means the rule never
    // ran and every row took the scalar kappa, however clean the rest reads.  The rows
    // and the fold read one decision per key; the fold line counts
    // what a clock-pivot handover changed after the rows were built.
    const auto& c  = ctx.counters;
    const auto& X  = c.cxu;
    using Rt = CouplingExactDRoute;
    const auto d = [&](Rt r) { return X.terms_d[static_cast<int>(r)]; };
    const auto kd = [&](Rt r) { return c.cxu_keys_d[static_cast<int>(r)]; };
    if (c.cxu_keys_no_identity > 0)
        log->warn("Network (exact coupling time update): {} carried entr(ies), counted once per epoch, had "
                  "no typed identity (satellite or signal text not a canonical rendering); the exact update "
                  "treated them as not stashed.",
                  c.cxu_keys_no_identity);
    log->info("Network (exact coupling time update): {} epoch(s), {} built, "
              "{} unfactored, {} without a valid stash; keys {} in S, D {} departed / {} "
              "reinit / {} reref / {} skipped; {} negative inflation(s) clamped.",
              c.cxu_epochs, c.cxu_epochs_built, c.cxu_epochs_unfactored,
              c.cxu_epochs_nostash, c.cxu_keys_s, kd(Rt::Departed), kd(Rt::Reinit),
              kd(Rt::Reref), kd(Rt::Skipped), c.cxu_q_negative);
    log->info("Network: rows {} exact, {} stale (coupling-carry route), {} on an "
              "unbuilt epoch; terms {} updated in S, re-attributed {} departed / {} reinit "
              "/ {} reref / {} skipped, {} pinned, {} scalar outside the block, {} "
              "marginalized outside, {} SH; {} coefficient(s) written; clock-family "
              "deficit {} to the pivot, {} spread over present clocks (pivot left), {} ORPHAN; inflation "
              "mass {:.4e} m^2 ({} clamped); |M - M_new| mass {:.4e}; s_prev mismatches {}.",
              X.rows_exact, X.rows_stale, X.rows_unfactored, X.terms_s,
              d(Rt::Departed), d(Rt::Reinit), d(Rt::Reref), d(Rt::Skipped), X.terms_pinned,
              X.terms_out_scalar, X.terms_out_departed, X.terms_out_sh, X.terms_emitted,
              X.gauge_held, X.gauge_spread, X.gauge_orphan, X.var_add_sum, X.var_negative,
              X.shrink_abs_sum, X.sprev_mismatch);
    log->info("Network: the rows and the fold read one decision per key"
              "; {} handover epoch(s), on which {} key(s) in S were folded on "
              "a variance the S-transform re-expressed after the rows were built and {} "
              "key(s) in S were retired; {} dense-fold diagonal fallback(s), {} epoch(s) "
              "with no recorded clock pivot.",
              c.cxu_fold_handover_epochs, c.cxu_fold_reexpressed_in_s,
              c.cxu_fold_retired_in_s, c.cxu_fold_diag_fallback, c.cxu_pivot_missing);
    if (X.rows_exact == 0)
        log->warn("Network: network.carry_coupling_exact_update is ARMED but no "
                  "row took the exact route: the exact update is INERT for this run.");
    if (ctx.knobs.carry_cpl_exact_cross) {
        // The within-station bracket, its reach and its size.
        const auto hist = [&X](int cls) {
            std::string s;
            for (int b = 0; b < CouplingExactCounters::kCrossRhoBins; ++b)
                s += (b ? " " : "") + std::to_string(X.cross_rho_hist[cls][b]);
            return s;
        };
        log->info("Network (within-station bracket): {} block(s), {} pair(s) took "
                  "M_i'BM_k, {} pair(s) skipped (a row off the exact route); |M_i'BM_k| mass "
                  "{:.4e} m^2; |rho| against the pair's diagonal by bin (<0.01 <0.03 <0.1 <0.2 "
                  "<0.3 <0.5 <0.8 >=0.8): ambiguity pairs [{}] max {:.3f}, pairs with a "
                  "receiver code bias [{}] max {:.3f}.",
                  X.cross_blocks, X.cross_pairs, X.cross_pairs_skipped, X.cross_abs_sum,
                  hist(0), X.cross_rho_max[0], hist(1), X.cross_rho_max[1]);
        if (X.cross_pairs == 0)
            log->warn("Network: network.carry_coupling_exact_cross is ARMED but no "
                      "pair took the term (no whitened local block, or no two exact rows in "
                      "one): the knob is INERT for this run.");
    }
    // The absent update of an absent station's rows, and the returning station's rows by route.
    if (ctx.knobs.coupling_absent)
        log->info("Network (absent update, network.coupling_absent_update): {} absent station-epoch(s) with "
                  "carried rows; rows {} exact, {} fallback ({} on an unbuilt epoch, {} refused by the exact "
                  "route), {} left (harvested before the stash), {} left (no stash), {} handed back at the "
                  "horizon; {} epoch(s) stood aside (clock clones or shared history armed).",
                  c.abs_station_epochs, c.abs_rows_exact, c.abs_rows_fb_unfactored + c.abs_rows_fb_refused,
                  c.abs_rows_fb_unfactored, c.abs_rows_fb_refused, c.abs_rows_left_stale,
                  c.abs_rows_left_nostash, c.abs_rows_expired, c.abs_unsupported_epochs);
    if (ctx.knobs.coupling_absent && c.abs_station_epochs > 0 && c.abs_rows_exact == 0)
        log->warn("Network: network.coupling_absent_update is ARMED and stations were absent with carried "
                  "rows, but no row took the exact route: the update is INERT for this run.");
    if (ctx.knobs.trace_station_return)
        log->info("Network (station returns, network.trace_station_return): {} return(s); rows at the return "
                  "{}: {} exact, {} scalar, {} written by the absent update's fallback; {} absent update(s) "
                  "over those absences.",
                  c.ret_events, c.ret_rows, c.ret_rows_exact, c.ret_rows_scalar, c.ret_rows_fallback,
                  c.ret_absent_updates);
    networkClockCloneRunEnd(ctx, log);   // the clock clone's run-end line and INERT warning; no-op off
    networkSharedHistoryRunEnd(ctx, log);   // the shared history's run-end line and INERT warning; no-op off
    if (c.cxu_fold_reexpressed_in_s > 0 || c.cxu_fold_retired_in_s > 0)
        log->warn("Network: at a clock-pivot handover the fold folded {} key(s) "
                  "of S on a re-expressed variance and retired {}, after the coupling rows "
                  "were built on the decided ones; those rows were not conditioned on the "
                  "fold's Q at that epoch (the rows' re-expression at a handover is owed to "
                  "parameter-registry phase 2).",
                  c.cxu_fold_reexpressed_in_s, c.cxu_fold_retired_in_s);
    return 0;
}

// ---- End of the run-end reports ----

// ---- PASS B serial tallies (the produce wrote each station's slot; these fold the slots into the run) ----

void networkCouplingExactTally(NetworkRunContext& ctx,
                               const std::vector<StationAssembly>& asm_res) {
    // Fold each station's exact-update counts into the run totals (serial; the
    // produce wrote only its own slot).
    if (ctx.knobs.carry_cpl_exact)
        for (const StationAssembly& Rc : asm_res) ctx.counters.cxu.add(Rc.cxu);

}

// ---- End of the PASS B serial tallies ----

}  // namespace GnssProcessor
