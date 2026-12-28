// Frozen oracles for network/ar/ArcGraph (AGT-1 to AGT-4): suite NetworkArcGraphOracle.
//
// The module replaces five pieces of legacy graph code.  Before any caller moves (AGT-2 to
// AGT-4), each replacement is proven decision-identical against a frozen verbatim copy of the
// code it replaces, taken from main b5592b6 (the BEGIN FROZEN / END FROZEN blocks below; every
// block is the named line range with only the line endings normalized):
//
//   - the eq34 chain walk, ChainDatum.cpp 351 to 806 (the string union-find, the r1
//     election and the two-queue, two-pass walk), with the lines it reads from earlier in the
//     same function (arcSlipped 135-145, cov 151-154, the vertex names 267-271, arcLife 273-301,
//     the incumbent seed 303-349);
//   - the ARL Prim, ProducerAr.cpp 386 to 478 (the ar_pool loop head and the tree_basis
//     branch) with the DDrow struct 379 to 385, ArRec 323 and reqOf 362 to 370;
//   - the invariant-carry driver's UnionFind (InvariantCarryDriver.cpp 73 to 90) and its pair-group
//     tree completion (674 to 689);
//   - added at AGT-3, when those owners move onto the shared Dsu: the datum-graph census's
//     union-by-size UnionFind and its component reduction (DatumGraph.cpp 54 to 85 and
//     166 to 229, the whole of netDatumGraphComponents), and the emit re-base's string union-find
//     and component ids (EmitStore.cpp 197 to 240).  Their live replacements are called
//     directly: netDatumGraphComponents and networkEmitRebaseComponents;
//   - added at AGT-4, when the chain datum moves onto the module: the whole of the election,
//     networkElectChainDatum (ChainDatum.cpp 99 to 1057), which compiles against the real
//     run context.  The frozen and the live election run side by side over random multi-epoch
//     lineages, and every output is compared after every epoch (the pins, the incumbent maps, the
//     best datum receiver, the re-references, the carry erasures and shifts, the counters).
//
// The live ZComponent (ZStore.hpp) is the oracle of singleTreeOf and fundamentalCycle.
//
// The pair family of the chain datum (network.phase_datum_eq34_family "pair") has no frozen
// predecessor, and the frozen copy above stays as taken: it still proves the signal family, the
// default.  The pair family's cases run the live election.  With both bands on every arc it must
// equal the signal family, outputs and observatory record alike.  With band-only arcs it must
// still pin a full-rank forest, one datum receiver per tree and the same tree edges on both
// bands, and the band extension's work must equal what the arcs alone say it is.  A hand-built
// epoch checks which constellations form a pair family at all.
//
// The AGT-1 to AGT-3 frozen blocks compile against stand-ins for the run context (FakeCtx,
// ChainStation, FakeHygiene).  The stand-ins also observe the walk without editing it: a shared tape records,
// in order, each new_q pop (the operator[] reads of `arcs` and `satrx`), each eligibility test,
// each cold-fallback and slip-readmission count and each pin write (one per recordEdge call).  An
// edge is a new edge when the eligibility test just before it named the same arc; it is a pass-2
// edge when a vertex popped twice before it (pass 2 re-pushes the whole visited set).

#include "network/ar/ArcGraph.hpp"
#include "network/ar/RingFix.hpp"        // NetworkRingFix (a just-decided link that enters the tree)
#include "network/driver/Epoch.hpp"   // EpochEvents
#include "network/ar/ZStore.hpp"      // ZComponent, the live phase-B oracle
#include "network/ar/ArSuspect.hpp"   // ArSuspectCornerState, arSuspectCombine (the frozen DDrow)
#include "network/solve/DatumGraph.hpp"  // netDatumGraphComponents and its types (the census, AGT-3)
#include "filter/StateKeySchema.hpp"     // StateKeys (the frozen chain walk and emit re-base)
#include "network/emit/EmitRebase.hpp" // networkEmitRebaseComponents (the emit re-base, AGT-3)
#include "common/GnssIdentity.hpp"
// The chain election end to end (AGT-4): the real run context, config, census and hygiene.
#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/solve/AnchorHygiene.hpp"
#include "network/solve/ChainDatum.hpp"
#include "network/solve/ChainFrame.hpp"    // ChainEpochObs (the pair family cases compare the observatory's record)
#include "network/ar/ArcLife.hpp"         // ArcLifeStamp, arcLifeStamp (the kept row cases read the pinned life)
#include "network/carry/Coupling.hpp"
#include "network/assembly/Responses.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/CarryDisposition.hpp"   // carryFoldDecide (an old frame's phase bias)
#include "network/state/StationParams.hpp"
#include "logging/LogManager.hpp"

#include <gtest/gtest.h>

#include <Eigen/Dense>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>
#include "../support/TestTempDir.hpp"   // per-process, per-test scratch directory
#include "../support/CarriedTerms.hpp"   // coupledShared: a carried term with its identity
#include "../support/SameDraws.hpp"

namespace GnssProcessor {
namespace {

using namespace arcgraph;

// =====================================================================================
// The invariant-carry driver's union-find and pair completion (frozen).
// =====================================================================================

// ---- BEGIN FROZEN src/core/filter/NetworkInvariantCarryDriver.cpp lines 73-90 @ b5592b6 (verbatim) ----
/// A tiny path-compressing union-find over the (small, per-group) integer vertex set.
class UnionFind {
public:
    int find(int x) {
        auto it = parent_.find(x);
        if (it == parent_.end()) { parent_[x] = x; return x; }
        int r = x;
        while (parent_[r] != r) r = parent_[r];
        while (parent_[x] != r) { int nx = parent_[x]; parent_[x] = r; x = nx; }
        return r;
    }
    void unite(int a, int b) {
        int ra = find(a), rb = find(b);
        if (ra != rb) parent_[ra] = rb;
    }
private:
    std::unordered_map<int, int> parent_;
};
// ---- END FROZEN ----

/// The harness of the frozen pair completion: the group is a pair group and the counter is local.
struct FrozenPairGroup { bool pair{true}; };
struct FrozenDriverCounters { long long pair_tree_promotions{0}; };

/// Run the frozen pair completion on one component's tree edges and chords.
long long frozenPairCompletion(std::vector<ArcKey>& tree_edges, std::vector<ArcKey>& chords) {
    const FrozenPairGroup g;
    FrozenDriverCounters counters_;
// ---- BEGIN FROZEN src/core/filter/NetworkInvariantCarryDriver.cpp lines 674-689 @ b5592b6 (verbatim) ----
            if (g.pair && !chords.empty()) {
                UnionFind tf;
                for (const ArcKey& t : tree_edges) tf.unite(t.u, t.v);
                std::vector<ArcKey> kept;
                kept.reserve(chords.size());
                for (const ArcKey& c : chords) {
                    if (tf.find(c.u) != tf.find(c.v)) {
                        tf.unite(c.u, c.v);
                        tree_edges.push_back(c);   // promoted: completes the forest
                        ++counters_.pair_tree_promotions;
                    } else {
                        kept.push_back(c);
                    }
                }
                chords.swap(kept);
            }
// ---- END FROZEN ----
    return counters_.pair_tree_promotions;
}

/// The roots the chain datum's string union-find gives after a union sequence.
std::map<std::string, std::string> frozenStringUfRoots(
    const std::vector<std::pair<std::string, std::string>>& seq, const std::vector<std::string>& vertices) {
// ---- BEGIN FROZEN src/core/filter/NetworkChainDatum.cpp lines 352-363 @ b5592b6 (verbatim) ----
        std::map<std::string, std::string> uf;
        auto find = [&](std::string v) -> std::string {
            auto it = uf.find(v);
            while (it != uf.end() && it->second != v) { v = it->second; it = uf.find(v); }
            return v;
        };
        auto unite = [&](const std::string& a, const std::string& b) {
            if (!uf.count(a)) uf[a] = a;
            if (!uf.count(b)) uf[b] = b;
            const std::string ra = find(a), rb = find(b);
            if (ra != rb) uf[ra] = rb;
        };
// ---- END FROZEN ----
    for (const auto& [a, b] : seq) unite(a, b);
    std::map<std::string, std::string> roots;
    for (const auto& v : vertices) roots[v] = find(v);
    return roots;
}

// =====================================================================================
// The datum-graph census and the emit re-base (frozen at AGT-3).
// =====================================================================================

/// The frozen census (union by size, the reduction to components and their sort), in a namespace
/// of its own so that its UnionFind and its netDatumGraphComponents meet neither the driver's
/// frozen UnionFind above nor the live function.
namespace frozen_census {
// ---- BEGIN FROZEN src/core/filter/NetworkDatumGraph.cpp lines 54-85 @ b5592b6 (verbatim) ----
class UnionFind {
public:
    int make() {
        parent_.push_back(static_cast<int>(parent_.size()));
        size_.push_back(1);
        return static_cast<int>(parent_.size()) - 1;
    }
    int find(int v) {
        while (parent_[static_cast<std::size_t>(v)] != v) {
            // Path halving: same amortized bound as full compression, one pass,
            // no recursion (the graph can carry a few thousand vertices at 305
            // stations and this runs every epoch).
            parent_[static_cast<std::size_t>(v)] =
                parent_[static_cast<std::size_t>(parent_[static_cast<std::size_t>(v)])];
            v = parent_[static_cast<std::size_t>(v)];
        }
        return v;
    }
    void unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a == b) return;
        if (size_[static_cast<std::size_t>(a)] < size_[static_cast<std::size_t>(b)])
            std::swap(a, b);
        parent_[static_cast<std::size_t>(b)] = a;
        size_[static_cast<std::size_t>(a)] += size_[static_cast<std::size_t>(b)];
    }

private:
    std::vector<int> parent_;
    std::vector<int> size_;
};
// ---- END FROZEN ----

// ---- BEGIN FROZEN src/core/filter/NetworkDatumGraph.cpp lines 166-229 @ b5592b6 (verbatim) ----
std::map<char, NetDatumGraphConsCensus>
netDatumGraphComponents(const std::vector<NetDatumGraphEdge>& edges) {
    // Per constellation: vertex ids for the stations and the satellites that
    // carry an edge.  A vertex with no edge belongs to no component; counting an
    // untracked satellite or a station that folded nothing would inflate k with
    // vertices that carry no datum.
    struct Build {
        UnionFind                  uf;
        std::map<int, int>         sta_v;   // station index  -> vertex
        std::map<std::string, int> sat_v;   // satellite id   -> vertex
        int                        n_edges{0};
    };
    std::map<char, Build> build;

    for (const auto& e : edges) {
        if (e.sat.empty() || e.station < 0) continue;
        Build& b = build[letterOfSat(e.sat)];
        auto its = b.sta_v.find(e.station);
        if (its == b.sta_v.end()) its = b.sta_v.emplace(e.station, b.uf.make()).first;
        auto itv = b.sat_v.find(e.sat);
        if (itv == b.sat_v.end()) itv = b.sat_v.emplace(e.sat, b.uf.make()).first;
        b.uf.unite(its->second, itv->second);
        ++b.n_edges;
    }

    std::map<char, NetDatumGraphConsCensus> out;
    for (auto& [cons, b] : build) {
        NetDatumGraphConsCensus t1;
        t1.cons       = cons;
        t1.n_stations = static_cast<int>(b.sta_v.size());
        t1.n_sats     = static_cast<int>(b.sat_v.size());
        t1.n_edges    = b.n_edges;

        // Reduce to components.  Both source maps are ordered, so the first
        // station / satellite reaching a root is the smallest one in it and the
        // sample identities are deterministic without a second pass.
        std::map<int, NetDatumGraphComponent> comp;
        for (const auto& [sta, v] : b.sta_v) {
            NetDatumGraphComponent& c = comp[b.uf.find(v)];
            ++c.n_stations;
            if (c.sample_station < 0) c.sample_station = sta;
        }
        for (const auto& [sat, v] : b.sat_v) {
            NetDatumGraphComponent& c = comp[b.uf.find(v)];
            ++c.n_sats;
            if (c.sample_sat.empty()) c.sample_sat = sat;
        }
        t1.k = static_cast<int>(comp.size());
        t1.comps.reserve(comp.size());
        for (auto& [root, c] : comp) {
            (void)root;
            t1.comps.push_back(std::move(c));
        }
        std::sort(t1.comps.begin(), t1.comps.end(),
                  [](const NetDatumGraphComponent& a, const NetDatumGraphComponent& b2) {
                      const int sa = a.n_stations + a.n_sats;
                      const int sb = b2.n_stations + b2.n_sats;
                      if (sa != sb) return sa > sb;              // largest first
                      return a.sample_sat < b2.sample_sat;       // deterministic tie-break
                  });
        out.emplace(cons, std::move(t1));
    }
    return out;
}
// ---- END FROZEN ----
}  // namespace frozen_census

/// The ambiguity map the frozen emit re-base walks (the type of StateManager::getAmbiguities).
struct FrozenEmitSm {
    std::map<std::string, size_t> ambs;
    const std::map<std::string, size_t>& getAmbiguities() const { return ambs; }
};
/// A station as the frozen emit re-base reads it (`stations[i].sm->getAmbiguities()`).
struct FrozenEmitStation { std::shared_ptr<FrozenEmitSm> sm; };
/// The inputs step (b) of the emit re-base reads in one epoch.
struct EmitRebaseEpoch {
    std::vector<FrozenEmitStation> stations;
    std::vector<bool>              present;
    std::vector<int>               est_index_of;
    std::set<std::string>          shared_phase_keys;
};

/// Run the frozen step (b) of the emit re-base on one epoch: "sat|signal" -> component id.
std::map<std::string, int> frozenEmitRebaseComponents(const EmitRebaseEpoch& ep) {
    const std::vector<FrozenEmitStation>& stations = ep.stations;
    const std::vector<bool>&              present = ep.present;
    const std::vector<int>&               est_index_of = ep.est_index_of;
    const std::set<std::string>&          shared_phase_keys = ep.shared_phase_keys;
// ---- BEGIN FROZEN src/core/filter/NetworkEmitStore.cpp lines 197-240 @ b5592b6 (verbatim) ----
        // (b) Connected-component partition of the (receiver,satellite) bipartite
        //     graph per (const,signal): the common fractional δ is shared only within
        //     a component (each elects its own datum receiver r1).  Union-find over
        //     this epoch's shared arcs, the same walk buildCarryDdPriors does.
        std::map<std::pair<char, std::string>, std::map<std::string, std::string>> dsu;
        auto findRoot = [](const std::map<std::string, std::string>& p,
                           std::string v) -> std::string {
            auto it = p.find(v);
            while (it != p.end() && it->second != v) { v = it->second; it = p.find(v); }
            return v;
        };
        for (size_t i = 0; i < stations.size(); ++i) {
            if (!present[i] || est_index_of[i] < 0) continue;
            for (const auto& [amb, sidx] : stations[i].sm->getAmbiguities()) {
                (void)sidx;
                const auto parts = StateKeys::parseAmbiguityKey(amb);
                if (!parts || parts->satellite.empty()
                    || systemOfSat(parts->satellite) == System::GLONASS)
                    continue;   // GLONASS FDMA excluded (no common-λ integer DD)
                if (!shared_phase_keys.count(
                        StateKeys::makeSatPhaseBiasKey(parts->satellite, parts->signal)))
                    continue;   // not an eq34 graph arc (gated/legacy lump)
                auto& p = dsu[{letterOfSat(parts->satellite), parts->signal}];
                const std::string rv = "R" + std::to_string(i);
                const std::string sv = "S" + parts->satellite;
                if (!p.count(rv)) p[rv] = rv;
                if (!p.count(sv)) p[sv] = sv;
                p[findRoot(p, rv)] = findRoot(p, sv);   // union
            }
        }
        // (sat,signal) -> global component id (1-based; 0 = unassigned sentinel).
        std::map<std::string, int> comp_of;
        int next_comp = 0;
        for (auto& [g, p] : dsu) {
            std::map<std::string, int> root2id;
            for (const auto& [v, par] : p) {
                (void)par;
                if (v.empty() || v[0] != 'S') continue;   // satellite vertices only
                const std::string root = findRoot(p, v);
                int& id = root2id[root];
                if (id == 0) id = ++next_comp;
                comp_of[v.substr(1) + "|" + g.second] = id;
            }
        }
// ---- END FROZEN ----
    return comp_of;
}

/// The live step (b) up to its call: the same walk and filters as the frozen block (unchanged in
/// EmitStore.cpp at AGT-3), gathering the arcs that networkEmitRebaseComponents partitions.
EmitRebaseArcs liveEmitRebaseArcs(const EmitRebaseEpoch& ep) {
    EmitRebaseArcs arcs;
    for (std::size_t i = 0; i < ep.stations.size(); ++i) {
        if (!ep.present[i] || ep.est_index_of[i] < 0) continue;
        for (const auto& [amb, sidx] : ep.stations[i].sm->getAmbiguities()) {
            (void)sidx;
            const auto parts = StateKeys::parseAmbiguityKey(amb);
            if (!parts || parts->satellite.empty() || systemOfSat(parts->satellite) == System::GLONASS) continue;
            if (!ep.shared_phase_keys.count(StateKeys::makeSatPhaseBiasKey(parts->satellite, parts->signal)))
                continue;
            arcs[{letterOfSat(parts->satellite), parts->signal}].emplace_back(static_cast<int>(i), parts->satellite);
        }
    }
    return arcs;
}

// =====================================================================================
// The ARL Prim (frozen).
// =====================================================================================

/// The stations the frozen Prim names.
struct FrozenArStation { std::string name; };
/// The ambiguity-resolution config the frozen Prim reads.
struct FrozenNetar { bool tree_basis{true}; };
/// One frozen DD row, as the trace would print its identity.
struct FrozenDd {
    std::string sta_r, ref_sta, sat_j, ref_sat;
    double      dd_m{0.0};
};

/// Run the frozen Prim on one (constellation, signal): @p vis is satellite -> station index ->
/// absolute float ambiguity.
std::vector<FrozenDd> frozenPrim(const std::map<std::string, std::map<std::size_t, double>>& vis,
                                 const std::vector<FrozenArStation>& stations, int* n_const_signal_out) {
    const FrozenNetar netar;
// ---- BEGIN FROZEN src/core/filter/NetworkProducerAr.cpp lines 323-323 @ b5592b6 (verbatim) ----
        struct ArRec { double value_m; std::size_t est_id; Eigen::Index col; ArSuspectCornerState suspect; };
// ---- END FROZEN ----
    std::map<std::pair<std::string, std::string>,
             std::map<std::string, std::map<std::size_t, ArRec>>> ar_pool;
    {
        Eigen::Index col = 0;
        for (const auto& [sat, by_sta] : vis)
            for (const auto& [sta, value] : by_sta)
                ar_pool[{"G", "L1C"}][sat][sta] = ArRec{value, sta, col++, ArSuspectCornerState{}};
    }
// ---- BEGIN FROZEN src/core/filter/NetworkProducerAr.cpp lines 362-370 @ b5592b6 (verbatim) ----
        std::vector<std::pair<std::size_t, Eigen::Index>> reqs;
        std::map<std::pair<std::size_t, Eigen::Index>, int> req_idx;
        auto reqOf = [&](const ArRec& r) -> int {
            const std::pair<std::size_t, Eigen::Index> k{r.est_id, r.col};
            auto it = req_idx.find(k);
            if (it != req_idx.end()) return it->second;
            const int idx = static_cast<int>(reqs.size());
            reqs.push_back(k); req_idx[k] = idx; return idx;
        };
// ---- END FROZEN ----
// ---- BEGIN FROZEN src/core/filter/NetworkProducerAr.cpp lines 379-478 @ b5592b6 (verbatim) ----
        struct DDrow {
            int i_rj, i_rp, i_fj, i_fp; double dd_m, lambda;
            std::string cons, signal, sat_j, ref_sat, sta_r, ref_sta;
            ArSuspectCornerState suspect{};
        };
        std::vector<DDrow> dds;
        int n_const_signal = 0;
        for (auto& [cs, satmap] : ar_pool) {
            if (netar.tree_basis) {
                // Card ARL: a greedy spanning tree of station baselines.  Each station is
                // attached to the in-tree station it shares the most satellites with; the
                // baseline contributes one DD per common satellite against the first common
                // one.  Every baseline brings in a new station's ambiguities, so the set is
                // independent by construction.
                const std::optional<SignalId> tsig =
                    SignalId::fromObsCode(systemFromName(cs.first), cs.second);
                const double t_lambda = tsig ? tsig->wavelengthM(0) : 0.0;
                if (!(std::isfinite(t_lambda) && t_lambda > 0.0)) continue;
                // Prim's algorithm on satellite bitmasks: every outside station keeps its
                // best in-tree partner (most common satellites, then the lowest station
                // index), updated once per attachment, so a tree costs O(stations^2)
                // popcounts.  Ties resolve as an exhaustive scan in (station, partner)
                // order would.
                std::vector<std::string> sat_names;                  // lexical (satmap order)
                for (auto& [sat, sm] : satmap) { (void)sm; sat_names.push_back(sat); }
                const std::size_t n_sat = sat_names.size();
                const std::size_t n_words = (n_sat + 63) / 64;
                std::vector<std::size_t> sta_ids;                    // ascending station index
                std::map<std::size_t, std::size_t> pos_of_sta;
                for (auto& [sat, sm] : satmap)
                    for (auto& [sta_i, rec] : sm) { (void)rec; pos_of_sta.emplace(sta_i, 0); }
                for (auto& [sta_i, pp] : pos_of_sta) { pp = sta_ids.size(); sta_ids.push_back(sta_i); }
                const std::size_t n_sta = sta_ids.size();
                if (n_sta < 2) continue;
                std::vector<std::uint64_t> mask(n_sta * n_words, 0);
                std::vector<const ArRec*> rec_of(n_sta * n_sat, nullptr);
                std::vector<std::size_t> n_seen(n_sta, 0);
                {
                    std::size_t k = 0;
                    for (auto& [sat, sm] : satmap) {
                        (void)sat;
                        for (auto& [sta_i, rec] : sm) {
                            const std::size_t r = pos_of_sta[sta_i];
                            mask[r * n_words + k / 64] |= (std::uint64_t{1} << (k % 64));
                            rec_of[r * n_sat + k] = &rec;
                            ++n_seen[r];
                        }
                        ++k;
                    }
                }
                auto n_common = [&](std::size_t a, std::size_t b) {
                    std::size_t c = 0;
                    for (std::size_t w = 0; w < n_words; ++w)
                        c += std::bitset<64>(mask[a * n_words + w] & mask[b * n_words + w]).count();
                    return c;
                };
                std::size_t root = 0;
                for (std::size_t r = 1; r < n_sta; ++r)
                    if (n_seen[r] > n_seen[root]) root = r;
                std::vector<char> in_tree(n_sta, 0);
                std::vector<std::size_t> best_n(n_sta, 0), best_p(n_sta, root);
                in_tree[root] = 1;
                for (std::size_t r = 0; r < n_sta; ++r)
                    if (!in_tree[r]) best_n[r] = n_common(r, root);
                ++n_const_signal;
                for (std::size_t added = 1; added < n_sta; ++added) {
                    std::size_t r_pick = n_sta, n_pick = 0;
                    for (std::size_t r = 0; r < n_sta; ++r)
                        if (!in_tree[r] && best_n[r] > n_pick) { n_pick = best_n[r]; r_pick = r; }
                    if (r_pick == n_sta || n_pick < 2) break;   // the rest share fewer than two satellites
                    const std::size_t p_pick = best_p[r_pick];
                    in_tree[r_pick] = 1;
                    std::vector<std::size_t> c;                  // common satellites, lexical
                    for (std::size_t k = 0; k < n_sat; ++k)
                        if (rec_of[r_pick * n_sat + k] && rec_of[p_pick * n_sat + k]) c.push_back(k);
                    const std::size_t tref = c.front();
                    for (std::size_t q = 1; q < c.size(); ++q) {
                        const ArRec& rj = *rec_of[r_pick * n_sat + c[q]];
                        const ArRec& rp = *rec_of[r_pick * n_sat + tref];
                        const ArRec& fj = *rec_of[p_pick * n_sat + c[q]];
                        const ArRec& fp = *rec_of[p_pick * n_sat + tref];
                        dds.push_back(DDrow{ reqOf(rj), reqOf(rp), reqOf(fj), reqOf(fp),
                                             (rj.value_m - rp.value_m) - (fj.value_m - fp.value_m),
                                             t_lambda, cs.first, cs.second, sat_names[c[q]],
                                             sat_names[tref], stations[sta_ids[r_pick]].name,
                                             stations[sta_ids[p_pick]].name });
                        dds.back().suspect =
                            arSuspectCombine(rj.suspect, rp.suspect, fj.suspect, fp.suspect);
                    }
                    for (std::size_t s2 = 0; s2 < n_sta; ++s2) {
                        if (in_tree[s2]) continue;
                        const std::size_t cn = n_common(s2, r_pick);
                        if (cn > best_n[s2] || (cn == best_n[s2] && r_pick < best_p[s2])) {
                            best_n[s2] = cn;
                            best_p[s2] = r_pick;
                        }
                    }
                }
                continue;
            }
// ---- END FROZEN ----
    }   // HARNESS: closes the ar_pool loop (the star path, 479 onward, is not copied).
    std::vector<FrozenDd> out;
    for (const DDrow& d : dds) out.push_back(FrozenDd{d.sta_r, d.ref_sta, d.sat_j, d.ref_sat, d.dd_m});
    if (n_const_signal_out) *n_const_signal_out = n_const_signal;
    return out;
}

// =====================================================================================
// The chain walk (frozen) and its stand-ins.
// =====================================================================================

/// One observed event of the frozen walk (see the file banner).
struct TapeEvent {
    char        kind{'?'};  ///< 'P' pop, 'E' eligibility test, 'C' cold fallback, 'R' slip readmission, 'T' pin write, 'X' component end.
    std::size_t ri{0};      ///< Station index ('E', 'T').
    std::string key;        ///< Vertex name ('P') or ambiguity key ('E', 'T').
};
struct Tape { std::vector<TapeEvent> ev; };

/// A counter whose increments are taped.
struct TapeCounter {
    long long n{0};
    Tape*     tape{nullptr};
    char      kind{'?'};
    TapeCounter& operator++() {
        ++n;
        if (tape) tape->ev.push_back(TapeEvent{kind, 0, {}});
        return *this;
    }
};

/// A map whose operator[] reads (the walk's new_q pops) are taped.
template <class K, class V>
struct PopTapedMap : std::map<K, V> {
    Tape*       tape{nullptr};
    std::string (*vertex_name)(const K&) = nullptr;
    V& operator[](const K& k) {
        if (tape) tape->ev.push_back(TapeEvent{'P', 0, vertex_name(k)});
        return std::map<K, V>::operator[](k);
    }
};
std::string stationVertexName(const std::size_t& i) { return "R" + std::to_string(i); }
std::string satVertexName(const std::string& s) { return "S" + s; }

/// A pin-target map whose writes (one per recordEdge call) are taped.
struct PinTapedMap {
    std::map<std::string, double> m;
    Tape*       tape{nullptr};
    std::size_t ri{0};
    double& operator[](const std::string& amb) {
        if (tape) tape->ev.push_back(TapeEvent{'T', ri, amb});
        return m[amb];
    }
};

/// The station manager the frozen recordEdge reads under seed-round (never armed here).
struct FakeSm {
    Eigen::VectorXd x;
    int getAmbiguityIndex(const std::string&) const { return -1; }
    const Eigen::VectorXd& getStateVector() const { return x; }
};

/// The NetStation fields the frozen walk reads and writes.
struct ChainStation {
    std::string                   name;
    std::set<std::string>         pinned_rpb_keys;
    PinTapedMap                   pinned_amb_targets;
    std::map<std::string, double> pinned_amb_sigma_scale;
    std::map<std::string, double> pinned_amb_seed_lambda;
    std::shared_ptr<FakeSm>       sm = std::make_shared<FakeSm>();
};

/// AnchorHygiene's predicates, with the eligibility test taped.
struct FakeHygiene {
    bool                                       active{false};
    int                                        min_arc_ep{0};
    std::set<std::string>                      bridged;
    std::map<std::pair<int, std::string>, int> age;
    Tape*                                      tape{nullptr};

    int arcAge(std::size_t sta, const std::string& amb) const {
        const auto it = age.find({static_cast<int>(sta), amb});
        return it == age.end() ? 0 : it->second;
    }
    bool eligibleNoTape(std::size_t sta, const std::string& amb) const {
        return !active || min_arc_ep <= 0 || arcAge(sta, amb) >= min_arc_ep;
    }
    bool eligibleHost(std::size_t sta, const std::string& amb) const {
        if (tape) tape->ev.push_back(TapeEvent{'E', sta, amb});
        return eligibleNoTape(sta, amb);
    }
    bool isBridged(const std::string& amb) const { return active && bridged.count(amb) != 0; }
    double pinSigmaScale(std::size_t, const std::string&) const { return 1.0; }
};

/// The run-context counters and carry the frozen walk touches.
struct FakeHygCounters {
    long long   reattaches{0};
    long long   fresh_pin_ramps{0};
    TapeCounter cold_fallback_pins;
};
struct FakeCounters {
    TapeCounter     eq34_slip_readmitted;
    TapeCounter     eq34_slip_demoted;
    long long       eq34_slip_deseeded{0};
    long long       seed_round_frozen{0};
    long long       seed_round_pins{0};
    double          seed_round_max_abs_y_m{0.0};
    long long       seed_round_rehost_framed{0};
    double          seed_round_rehost_max_step_m{0.0};
    long long       seed_round_rehost_cold{0};
    long long       seed_round_target_steps{0};
    FakeHygCounters hyg;
};
struct FakeCarry {
    std::map<std::string, int> eq34_epoch_declared;
    std::map<std::string, int> eq34_epoch_bridged;
};
struct FakeCtx {
    FakeCounters counters;
    FakeCarry    carry;
};
struct FakeLocalCarry { double value_abs{0.0}; };

/// One random (constellation, signal) group of the chain datum.
struct ChainGroupInput {
    std::vector<std::string>                       names;          ///< Roster index -> station name.
    std::map<std::size_t, std::vector<std::string>> arcs;          ///< Station index -> satellites, in the group's push order.
    std::set<std::string>                          sats;           ///< The group's satellites.
    std::set<std::pair<int, std::string>>          slipped;        ///< carry_slipped_ambs.
    bool                                           slip_aware{false};
    bool                                           longevity{false};
    bool                                           extend_only{false};
    std::vector<std::map<std::string, double>>     sat_el;         ///< Per roster index.
    std::map<std::pair<size_t, std::string>, double> prev_el;
    std::map<char, std::map<std::size_t, int>>     cover;
    FakeHygiene                                    hyg;
    std::map<std::string, std::string>             anchor_incumbent;
    std::map<std::string, std::string>             rx_parent;
    std::map<std::string, std::string>             sat_root;
    std::map<std::string, std::string>             datum_rx;
    std::string                                    pref_rx;
    std::set<std::pair<int, std::string>>          retained;
};

/// One component of the frozen walk.
struct FrozenChainComponent {
    std::string                                      root;     ///< The union-find root's name.
    std::size_t                                      r1{0};    ///< The elected datum receiver.
    std::vector<std::pair<std::string, std::string>> edges;    ///< (child, parent) in attachment order.
    std::size_t                                      visited{0};
};
struct FrozenChainOut {
    std::vector<FrozenChainComponent> comps;
    std::string                       best_datum_rx;
    long long                         cold_fallback_pins{0};
    long long                         slip_readmitted{0};
    long long                         slip_deseeded{0};
};

/// Run the frozen chain walk on one group, taping its events.
FrozenChainOut frozenChainWalk(const ChainGroupInput& in, Tape& tape) {
    // HARNESS: the aliases and group locals the frozen blocks read, as networkElectChainDatum
    // declares them (the shift walk and everything after the two passes are not copied).
    FakeCtx ctx;
    ctx.counters.hyg.cold_fallback_pins.tape = &tape;
    ctx.counters.hyg.cold_fallback_pins.kind = 'C';
    ctx.counters.eq34_slip_readmitted.tape   = &tape;
    ctx.counters.eq34_slip_readmitted.kind   = 'R';
    FakeHygiene hyg_taped = in.hyg;
    hyg_taped.tape = &tape;
    const FakeHygiene& hyg = hyg_taped;
    const bool eq34_slip_aware  = in.slip_aware;
    const bool eq34_longevity   = in.longevity;
    const bool eq34_extend_only = in.extend_only;
    const bool eq34_round       = false;
    const bool eq34_seed_round  = false;
    const bool eq34_seed_rehost = false;
    const std::set<std::pair<int, std::string>>& carry_slipped_ambs = in.slipped;
    const std::set<std::pair<int, std::string>>& eq34_retained_edges = in.retained;
    long long eq34_gap_repin_total = 0;
    const std::map<std::string, std::string>& anchor_incumbent = in.anchor_incumbent;
    const std::map<std::string, std::string>& eq34_rx_parent   = in.rx_parent;
    const std::map<std::string, std::string>& eq34_sat_root    = in.sat_root;
    const std::map<std::string, std::string>& eq34_datum_rx    = in.datum_rx;
    const std::map<std::pair<size_t, std::string>, double>& eq34_prev_el = in.prev_el;
    std::map<std::tuple<int, std::string, std::string>, FakeLocalCarry> local_carry;
    std::map<std::pair<int, std::string>, double> eq34_prev_target;
    std::map<std::string, std::string> this_epoch_anchor;
    std::map<std::string, std::string> new_rx_parent, new_sat_root;
    std::map<std::pair<int, std::string>, double> new_prev_target;
    const std::string eq34_pref_rx = in.pref_rx;
    int eq34_n_pins = 0, eq34_gauge_dim = 0;
    std::vector<ChainStation> stations(in.names.size());
    for (std::size_t i = 0; i < in.names.size(); ++i) {
        stations[i].name                    = in.names[i];
        stations[i].pinned_amb_targets.tape = &tape;
        stations[i].pinned_amb_targets.ri   = i;
    }
// ---- BEGIN FROZEN src/core/filter/NetworkChainDatum.cpp lines 135-145 @ b5592b6 (verbatim) ----
    // Slip-aware election (Card 3/4): true when this arc slipped this epoch.  The
    // funnel is complete here by the ordering contract (every PASS-A drain, signal
    // integrity and measurement admission run before the election).  The key is
    // (station, ambiguity), the same as the C3c membership test, so the election and
    // the DD-prior build agree on which arcs are slipped.
    auto arcSlipped = [&](std::size_t ri, const std::string& sat,
                          const std::string& sig) -> bool {
        return eq34_slip_aware
            && carry_slipped_ambs.count({static_cast<int>(ri),
                                         StateKeys::makeAmbiguityKey(sat, sig)}) != 0;
    };
// ---- END FROZEN ----
    const auto& sat_el = in.sat_el;
    const auto& cover  = in.cover;
// ---- BEGIN FROZEN src/core/filter/NetworkChainDatum.cpp lines 151-154 @ b5592b6 (verbatim) ----
    auto cov = [&](System sys, size_t i) -> int {
        auto it = cover.find(rinexLetter(sys)); if (it == cover.end()) return 0;
        auto jt = it->second.find(i); return jt == it->second.end() ? 0 : jt->second;
    };
// ---- END FROZEN ----
    const System      grp_sys    = System::GPS;
    const std::string grp_sig    = "L1C";
    const bool        roundable  = false;
    const double      grp_lambda = 0.0;
    const std::string rpb_key    = "RPB|L1C";
    const std::string dr_key     = constellationKey(grp_sys) + "|" + grp_sig;
    const std::set<std::string>& sats = in.sats;
    PopTapedMap<std::size_t, std::vector<std::string>> arcs;
    PopTapedMap<std::string, std::vector<std::size_t>> satrx;
    for (const auto& [i, slist] : in.arcs)
        for (const auto& s : slist) {   // untaped fill, in the group's push order
            static_cast<std::map<std::size_t, std::vector<std::string>>&>(arcs)[i].push_back(s);
            static_cast<std::map<std::string, std::vector<std::size_t>>&>(satrx)[s].push_back(i);
        }
    arcs.tape         = &tape;
    arcs.vertex_name  = &stationVertexName;
    satrx.tape        = &tape;
    satrx.vertex_name = &satVertexName;
// ---- BEGIN FROZEN src/core/filter/NetworkChainDatum.cpp lines 267-271 @ b5592b6 (verbatim) ----
        // Graph vertices are named "R<station index>" (a receiver) and "S<sat>" (a
        // satellite); the prefix is the vertex kind, not a constellation letter.
        auto rV = [](size_t i){ return "R" + std::to_string(i); };
        auto sV = [](const std::string& s){ return "S" + s; };
        auto isSatVertex = [](const std::string& v) { return v[0] == 'S'; };
// ---- END FROZEN ----
// ---- BEGIN FROZEN src/core/filter/NetworkChainDatum.cpp lines 273-301 @ b5592b6 (verbatim) ----
        // Longevity score of arc (station ri, sat) (I4): higher means a longer
        // expected life and so a better new tree edge (fewer future deaths,
        // fewer b_s re-references).  A rising arc (elevation grew since last
        // epoch, tracked in eq34_prev_el) will not set soon, so it is lifted
        // above every setting arc (+90°, one quadrant); within a class the
        // higher elevation wins.  Low-elevation setting arcs cause the churn
        // and rank last.  Called only under eq34_longevity (sat_el and
        // eq34_prev_el are valid here).
        auto arcLife = [&](size_t ri, const std::string& sat) -> double {
            auto ei = sat_el[ri].find(sat);
            if (ei == sat_el[ri].end()) return -1e9;   // no elevation (unreachable for a live arc)
            const double el = ei->second;
            auto pe = eq34_prev_el.find({ri, sat});
            const bool rising = (pe != eq34_prev_el.end() && el > pe->second + 1e-6);
            // Slip-aware (Card 3/4): an arc that slipped this epoch is the worst new
            // tree edge at any elevation.  As a tree edge it invalidates every
            // fundamental cycle that closes through it, so the whole dependent chord set
            // refloats instead of the one DD the slip affects.  Demote it below every
            // clean arc (the clean band is [0,180]) and keep the ordering within the
            // slipped set, so that if the graph leaves no alternative the completion
            // picks the most durable slipped arc.  The counter increments on every
            // evaluation, including repeated comparator calls during a sort.
            const double life = el + (rising ? 90.0 : 0.0);
            if (arcSlipped(ri, sat, grp_sig)) {
                ++ctx.counters.eq34_slip_demoted;
                return life - 1000.0;
            }
            return life;
        };
// ---- END FROZEN ----
// ---- BEGIN FROZEN src/core/filter/NetworkChainDatum.cpp lines 303-349 @ b5592b6 (verbatim) ----
        // Sticky-tree seed (spec D2 step 3): the incumbent tree edges
        // (sat-side parents in anchor_incumbent, "sat_signal" → station;
        // receiver-side parents in eq34_rx_parent, "station|c|σ" → sat)
        // that are still live this epoch (station present in this group's
        // arcs and still tracking the satellite).  Both maps are replaced
        // wholesale each election, so together they hold last epoch's tree
        // with each edge in one map.  Any live subset of a tree is a
        // forest, so seeding it cannot close a cycle.
        std::set<std::pair<size_t, std::string>> arc_set;
        std::map<std::string, size_t> name2idx;
        for (const auto& [i, slist] : arcs) {
            name2idx[stations[i].name] = i;
            for (const auto& s : slist) arc_set.insert({i, s});
        }
        std::map<std::string, std::vector<std::string>> inc_adj;
        auto seedEdge = [&](const std::string& sta, const std::string& sat) {
            auto ni = name2idx.find(sta);
            if (ni == name2idx.end() || !arc_set.count({ni->second, sat})) return;
            // Slip-aware (Card 3/4): a slipped incumbent loses its sticky seed.  The
            // incumbent queue drains before the new-edge walk, so a seeded edge is in
            // effect unconditional, and an incumbent that slipped this epoch should
            // leave the tree: every chord whose fundamental cycle runs through it is
            // lost with it.  Dropping the seed does not discard the edge; it moves it to
            // the new-edge walk, where the first pass refuses it (and arcLife ranks it
            // last under longevity), so it is re-admitted only if the component has no
            // other route to the vertex.  The resulting mass refloat is then forced by
            // the topology.
            if (arcSlipped(ni->second, sat, grp_sig)) {
                ++ctx.counters.eq34_slip_deseeded;
                return;
            }
            inc_adj[rV(ni->second)].push_back(sV(sat));
            inc_adj[sV(sat)].push_back(rV(ni->second));
        };
        for (const auto& [amb, sta] : anchor_incumbent) {
            const auto a = StateKeys::parseAmbiguityKey(amb);
            if (!a || systemOfSat(a->satellite) != grp_sys || a->signal != grp_sig) continue;
            seedEdge(sta, a->satellite);
        }
        const std::string rx_suffix =
            "|" + constellationKey(grp_sys) + "|" + grp_sig;
        for (const auto& [rxkey, sat] : eq34_rx_parent) {
            if (rxkey.size() <= rx_suffix.size()
                || rxkey.compare(rxkey.size() - rx_suffix.size(),
                                 rx_suffix.size(), rx_suffix) != 0) continue;
            seedEdge(rxkey.substr(0, rxkey.size() - rx_suffix.size()), sat);
        }
// ---- END FROZEN ----
    FrozenChainOut out;
// ---- BEGIN FROZEN src/core/filter/NetworkChainDatum.cpp lines 351-806 @ b5592b6 (verbatim) ----
        // --- Union-find over vertices "R<idx>" / "S<sat>". ---
        std::map<std::string, std::string> uf;
        auto find = [&](std::string v) -> std::string {
            auto it = uf.find(v);
            while (it != uf.end() && it->second != v) { v = it->second; it = uf.find(v); }
            return v;
        };
        auto unite = [&](const std::string& a, const std::string& b) {
            if (!uf.count(a)) uf[a] = a;
            if (!uf.count(b)) uf[b] = b;
            const std::string ra = find(a), rb = find(b);
            if (ra != rb) uf[ra] = rb;
        };
        for (const auto& [i, slist] : arcs)
            for (const auto& s : slist) unite(rV(i), sV(s));

        std::map<std::string, std::vector<size_t>>      comp_rx;
        std::map<std::string, std::vector<std::string>> comp_sat;
        for (const auto& [i, slist] : arcs)  comp_rx[find(rV(i))].push_back(i);
        for (const auto& s : sats)           comp_sat[find(sV(s))].push_back(s);

        std::string best_datum_rx; size_t best_comp = 0;
        for (auto& [root, rx_list] : comp_rx) {
            std::sort(rx_list.begin(), rx_list.end());   // determinism

            // Elect r1: config pref → per-component sticky (sat-root
            // vote) → group incumbent → highest coverage.
            size_t r1 = static_cast<size_t>(-1);
            if (!eq34_pref_rx.empty())
                for (size_t i : rx_list)
                    if (stations[i].name == eq34_pref_rx) { r1 = i; break; }
            // Per-component stickiness: the component's sats remember
            // last epoch's root (eq34_sat_root); re-elect the station most
            // of them remember, if it is still in this component.  The
            // group-level eq34_datum_rx slot below remembers only the
            // largest component's r1, so without this vote small fragments
            // would re-elect by coverage every epoch, each change a full
            // fragment re-level.  Vote ties break by station name.
            if (r1 == static_cast<size_t>(-1)) {
                std::map<std::string, int> root_votes;
                for (const auto& s : comp_sat[root]) {
                    auto rt = eq34_sat_root.find(StateKeys::makeAmbiguityKey(s, grp_sig));
                    if (rt != eq34_sat_root.end()) ++root_votes[rt->second];
                }
                int best_v = 0; std::string best_name;
                for (const auto& [nm, v] : root_votes)
                    if (v > best_v || (v == best_v && nm < best_name)) {
                        best_v = v; best_name = nm;
                    }
                if (best_v > 0)
                    for (size_t i : rx_list)
                        if (stations[i].name == best_name) { r1 = i; break; }
            }
            if (r1 == static_cast<size_t>(-1)) {
                auto it = eq34_datum_rx.find(dr_key);
                if (it != eq34_datum_rx.end())
                    for (size_t i : rx_list)
                        if (stations[i].name == it->second) { r1 = i; break; }
            }
            if (r1 == static_cast<size_t>(-1)) {
                int best = -1;
                for (size_t i : rx_list) {
                    const int cv = cov(grp_sys, i);
                    if (cv > best
                        || (cv == best && stations[i].name < stations[r1].name)) {
                        best = cv; r1 = i;
                    }
                }
            }
            if (r1 == static_cast<size_t>(-1)) continue;   // empty (unreachable)

            if (rx_list.size() > best_comp) {
                best_comp = rx_list.size();
                best_datum_rx = stations[r1].name;
            }

            // r1's RPB pin: the receiver half of the gauge (δ_{r1,σ}=0).
            stations[r1].pinned_rpb_keys.insert(rpb_key);
            ++eq34_n_pins;
            eq34_gauge_dim += static_cast<int>(rx_list.size()
                            + comp_sat[root].size());   // n_c + m_c
            ctx.carry.eq34_epoch_declared[dr_key] +=
                static_cast<int>(rx_list.size() + comp_sat[root].size());

            // Sticky spanning tree (two-queue BFS from r1).  The
            // incumbent queue drains completely before any new graph edge
            // is explored, so a surviving old subtree, even one detached
            // upstream, is re-attached through its own old edges (one new
            // edge per detached fragment) and is not re-wired vertex by
            // vertex: a tree-edge pin moves only when its arc died (or,
            // under slip-aware election, slipped).  One ambiguity pin per
            // tree edge; each attachment records (child, parent,
            // edge-changed) for the dirty walk below.
            //
            // recordEdge records one tree edge (r,s): pin ambiguity z^s_r
            // at station r.  Target = 0 on a first-sighting edge (unless
            // seed-round applies, below); on a re-pin of an already-lit
            // (sat,σ) (pin-to-round), the |·|-minimizing integer
            // λ·round(carried float/λ), so the emitted-bias frame step is
            // ≈ 0 cyc.  sat_is_child selects which endpoint the edge
            // attaches: the sat (parent edge → this_epoch_anchor) or the
            // receiver (parent edge → new_rx_parent).
            std::set<std::string> visited;
            std::deque<std::string> inc_q, new_q;
            // (child, parent, pinmove, known, frame_shiftable): pinmove =
            // this pin's exact displacement of its pinned float vs last
            // epoch's frame; known = false where the step is not computable
            // (re-pin without a carry; root handover, a common fractional
            // step that no integer transform can express);
            // frame_shiftable (INC-2) = this step came from the new host's
            // own state and may be S-transformed even with the global
            // carry-shift knob off (always false unless INC-2 is armed).
            std::vector<std::tuple<std::string, std::string, double, bool, bool>>
                order;
            auto recordEdge = [&](size_t ri, const std::string& sat,
                                  bool sat_is_child) {
                const std::string amb = StateKeys::makeAmbiguityKey(sat, grp_sig);
                // Slip-aware (Card 3/4): this arc is becoming a tree edge.  If it slipped
                // this epoch, the election could not avoid it (the component has no other
                // route to the vertex), and every cycle through it refloats.  Counted
                // separately so that "deseeded > 0" is not read as "no slipped arc ended
                // up in the tree".
                if (arcSlipped(ri, sat, grp_sig)) ++ctx.counters.eq34_slip_readmitted;
                // Gap re-pin metric (I2): this edge was retained across a gap
                // (its carry outlived the row absence) and is resuming now.
                // The incumbent seed made it a recognized edge, so the
                // pin-to-round below re-pins it to its pre-gap integer
                // (step ~0) instead of the first-sighting 0 a wholesale
                // replace would have used.  Counts these re-pins.
                if (eq34_extend_only
                    && eq34_retained_edges.count({static_cast<int>(ri), amb}))
                    ++eq34_gap_repin_total;
                // Pin target: 0 on first sighting; else λ·round(carry/λ)
                // at the (possibly new) edge station.  carry_val also
                // feeds the pinmove computation below.
                double target = 0.0;
                double carry_val = std::numeric_limits<double>::quiet_NaN();
                if (eq34_round && anchor_incumbent.count(amb)) {
                    auto lc = local_carry.find(std::make_tuple(
                        static_cast<int>(ri), sat, grp_sig));
                    if (lc != local_carry.end() && roundable) {
                        const double lam = grp_lambda;
                        if (std::isfinite(lam) && lam > 0.0) {
                            carry_val = lc->second.value_abs;
                            target = lam * std::round(carry_val / lam);
                        }
                    }
                }
                // Seed-round (docs/SPEC_eq34_seed_round.md) applies when the
                // carry-round above did not engage (first sighting; incumbent whose
                // carry is dead; or every epoch under carry_invariant, where
                // eq34_round is off by the Card-4 design).  The target would then be
                // the cold absolute 0, which puts the seeded phase−code offset into
                // the datum frame (km-scale on the synthetic fixture; SPEC §12.8).
                // Instead, round the value the state holds, so |pin innovation| ≤ λ/2
                // by construction.  When the state does not exist yet (cold start or
                // new arc; PASS B's pre-pass allocates it), defer the rounding to the
                // fold via pinned_amb_seed_lambda; the realized target flows back into
                // eq34_prev_target through the serial consume.  `known` is cleared
                // below for deferred pins.
                bool seed_deferred = false, seed_rounded = false;
                // The new host's pre-pin float (INC-2, SPEC §8.5).  Finite only when
                // the state exists and INC-2 is armed; on a re-host it is this pin's
                // exact frame-step baseline (the pin moves the float from here to
                // `target`, so Δb_s = −(target − seed_x) exactly).
                double seed_x = std::numeric_limits<double>::quiet_NaN();
                bool   frame_shiftable = false;
                auto ambStateValue = [&]() -> double {
                    const int sidx = stations[ri].sm->getAmbiguityIndex(amb);
                    if (sidx < 0) return std::numeric_limits<double>::quiet_NaN();
                    return stations[ri].sm->getStateVector()(sidx);
                };
                if (eq34_seed_round && !std::isfinite(carry_val) && roundable) {
                    // Freeze after first realization (INC-1, SPEC §8.5): a frame is
                    // realized once.  Reuse this (station, amb)'s previously realized
                    // target unchanged (on the same host: pinmove 0, no step, no
                    // reref) and round only on a first realization.  Re-rounding
                    // every epoch ratchets the invariant carry (§13.7).
                    auto ptf = eq34_prev_target.find({static_cast<int>(ri), amb});
                    if (ptf != eq34_prev_target.end()) {
                        target = ptf->second;
                        seed_rounded = true;
                        ++ctx.counters.seed_round_frozen;
                        // A frozen target can still land on a re-hosted edge (the
                        // entry survived through the I2 retention or the fold
                        // feedback), and that step is equally computable, so read the
                        // pre-pin float here too (INC-2).  Only when armed, so with
                        // INC-2 off the freeze branch keeps its single map lookup.
                        if (eq34_seed_rehost) seed_x = ambStateValue();
                    } else {
                    const double lam = grp_lambda;
                    if (std::isfinite(lam) && lam > 0.0) {
                        const int sidx = stations[ri].sm->getAmbiguityIndex(amb);
                        if (sidx >= 0) {
                            const double x =
                                stations[ri].sm->getStateVector()(sidx);
                            if (std::isfinite(x)) {
                                if (eq34_seed_rehost) seed_x = x;   // re-host step baseline (INC-2)
                                target = lam * std::round(x / lam);
                                seed_rounded = true;
                                ++ctx.counters.seed_round_pins;
                                const double y = std::abs(target - x);
                                if (y > ctx.counters.seed_round_max_abs_y_m)
                                    ctx.counters.seed_round_max_abs_y_m = y;
                            }
                        } else {
                            stations[ri].pinned_amb_seed_lambda[amb] = lam;
                            seed_deferred = true;
                        }
                    }
                    }   // end of the freeze else-arm (INC-1)
                }
                double pinmove = 0.0;
                bool known = true;
                bool edge_changed = false;
                if (sat_is_child) {
                    auto ai = anchor_incumbent.find(amb);
                    edge_changed = (ai != anchor_incumbent.end()
                                    && ai->second != stations[ri].name);
                    this_epoch_anchor[amb] = stations[ri].name;
                    // Root handover: the component frame steps by the
                    // datum receivers' fractional δ difference, which is
                    // not an integer and not computable here, so unknown.
                    auto rt = eq34_sat_root.find(amb);
                    if (rt != eq34_sat_root.end()
                        && rt->second != stations[r1].name) known = false;
                    new_sat_root[amb] = stations[r1].name;
                } else {
                    const std::string rxkey = stations[ri].name + rx_suffix;
                    auto rp = eq34_rx_parent.find(rxkey);
                    edge_changed = (rp != eq34_rx_parent.end()
                                    && rp->second != sat);
                    new_rx_parent[rxkey] = sat;
                }
                if (edge_changed) {
                    // Re-pin at a new station: the float there sat at
                    // carry_val and the pin drives it to target, an exact,
                    // known displacement iff the carry exists.
                    if (std::isfinite(carry_val)) pinmove = target - carry_val;
                    // No carry, but under seed-round (INC-2, SPEC §8.5) the
                    // station's own ambiguity state is the pre-pin value, and it
                    // is exact: it is the estimator's own number, not a leveling
                    // carry that can drift (the I1c mechanism that made carry_shift
                    // harmful in the field does not apply).  The frame step is
                    // therefore computable, and the edge stays shiftable even with
                    // the global carry-shift knob off.  That keeps the (sat,σ) out
                    // of eq34_reref, so its carried PB prior is folded
                    // (S-transformed) instead of marginalized for the epoch.
                    else if (eq34_seed_rehost && std::isfinite(seed_x)) {
                        pinmove = target - seed_x;
                        frame_shiftable = true;
                        ++ctx.counters.seed_round_rehost_framed;
                        const double st_abs = std::abs(pinmove);
                        if (st_abs > ctx.counters.seed_round_rehost_max_step_m)
                            ctx.counters.seed_round_rehost_max_step_m = st_abs;
                    } else {
                        known = false;
                        // Counted only when armed, so that with INC-2 off the
                        // run-end block stays byte-identical.
                        if (eq34_seed_rehost) ++ctx.counters.seed_round_rehost_cold;
                    }
                } else {
                    // Same station: its float was hard-pinned at last
                    // epoch's target, so the displacement is exactly the
                    // target difference (no carry noise involved).
                    auto pt = eq34_prev_target.find(
                        {static_cast<int>(ri), amb});
                    pinmove = target
                        - (pt != eq34_prev_target.end() ? pt->second : 0.0);
                }
                // Seed-round bookkeeping: a deferred pin's target is decided at
                // the fold, so no frame step is computable here (the serial
                // consume feeds the realized target back as next epoch's
                // baseline).  An election-side seed target that moved since last
                // epoch (the float crossed a half-integer, or a dropped station
                // lost last epoch's deferred feedback) is a frame re-realization,
                // not a transformable shift: it goes through the validated reref
                // hygiene, not the v2-shift walk.
                // INC-2 exempts the framed re-host: its step is an exactly
                // computed frame move, not a same-station target change, so it
                // takes the shift walk (and its own counter) instead of the reref
                // hygiene.
                if (seed_deferred) known = false;
                else if (seed_rounded && pinmove != 0.0 && !frame_shiftable) {
                    known = false;
                    ++ctx.counters.seed_round_target_steps;
                }
                new_prev_target[{static_cast<int>(ri), amb}] = target;
                stations[ri].pinned_amb_targets[amb] = target;
                ++eq34_n_pins;
                // eq34 reattach hygiene (docs/SPEC_eq34_reattach_hygiene.md): this
                // pin's host arc is (ri, amb) whichever endpoint the edge attaches.
                // Count the reattach (the sat-side host moved; NetworkSolPrep traces
                // this event as PHASE_DATUM/eq34_reattach) and, when the eligible
                // pass could not avoid a fresh host, give the pin fold an INC-3 σ
                // multiplier so the datum row is soft enough for the data to pull
                // the cold ambiguity instead of re-levelling the component onto its
                // code-seeded value.  Inert (no map entry, no counter) when the card
                // is off.
                if (hyg.active) {
                    if (edge_changed && sat_is_child) ++ctx.counters.hyg.reattaches;
                    const double sc = hyg.pinSigmaScale(ri, amb);
                    if (sc > 1.0) {
                        stations[ri].pinned_amb_sigma_scale[amb] = sc;
                        ++ctx.counters.hyg.fresh_pin_ramps;
                    }
                }
                order.emplace_back(sat_is_child ? sV(sat) : rV(ri),
                                   sat_is_child ? rV(ri) : sV(sat),
                                   pinmove, known, frame_shiftable);
            };
            auto attach = [&](const std::string& v) {
                visited.insert(v);
                inc_q.push_back(v);
                new_q.push_back(v);
            };
            attach(rV(r1));
            // eq34 reattach hygiene INC-2: a bridged satellite's gauge is realized on
            // the shared side, by a soft pseudo-obs row holding b_s at its last solved
            // level (networkInjectPinBridgePrior).  It enters the walk already
            // grounded: no parent edge, no ambiguity pin, and the walk may pass
            // through it to reach receivers.  The spanning structure is then a forest
            // rooted at {r1} ∪ {bridged sats}, and the rank arithmetic still closes:
            // 1 RPB pin + B bridge rows + (n_c + m_c − 1 − B) tree edges = n_c + m_c.
            // Bridge rows are counted as pins for that cross-check.
            std::vector<std::string> bridged_roots;
            if (hyg.active && !hyg.bridged.empty()) {
                for (const auto& s : comp_sat[root]) {
                    if (!hyg.isBridged(StateKeys::makeAmbiguityKey(s, grp_sig))) continue;
                    if (visited.count(sV(s))) continue;
                    attach(sV(s));
                    bridged_roots.push_back(sV(s));
                    ++eq34_n_pins;
                    // Audit: a bridge pin is realized on the shared side, so the
                    // station-side fold expectation is declared − bridged.
                    ++ctx.carry.eq34_epoch_bridged[dr_key];
                }
            }
            // A new tree edge is grown only onto an arc whose ambiguity has converged
            // (age ≥ eq34_anchor_min_arc_ep; INC-1).  The walk runs twice: the
            // first pass admits eligible edges only, so a mature host wins over a
            // fresh one regardless of the I4/longevity rank order; if that leaves
            // vertices unreachable (their only connection to the component runs
            // through a fresh arc), the second pass admits everything and counts
            // each unavoidable cold pin.  The incumbent queue is not filtered:
            // keeping the incumbent is not a reattach, and blocking it would cause
            // the handover this card is meant to prevent.
            const std::size_t comp_vertices =
                rx_list.size() + comp_sat[root].size();
            bool allow_cold = !hyg.active || hyg.min_arc_ep <= 0;
            // Slip-aware (Card 3/4): a slipped arc is refused in the first pass on the
            // same terms as a cold host, and admitted in the second.  The refusal is
            // here and not only in the arcLife ranking because arcLife is read only
            // under the longevity election; relying on it would leave slip avoidance
            // inactive wherever longevity is off (its default).
            // Avoiding a slipped tree edge is a correctness preference, not a longevity
            // heuristic, so it has its own second-chance flag.  Without this refusal,
            // de-seeding an incumbent (above) would be worse than no action: the walk
            // would hand the edge straight back and pay a datum handover for it.
            bool allow_slipped = !eq34_slip_aware;
            auto newEdgeOk = [&](size_t ri, const std::string& sat) {
                if (!allow_slipped && arcSlipped(ri, sat, grp_sig)) return false;
                if (hyg.eligibleHost(ri, StateKeys::makeAmbiguityKey(sat, grp_sig))) return true;
                if (!allow_cold) return false;
                ++ctx.counters.hyg.cold_fallback_pins;
                return true;
            };
            for (int pass = 0; pass < 2; ++pass) {
                if (pass == 1) {
                    // Everything reachable through eligible edges is in; anything
                    // left needs the cold fallback.  `visited` is an ordered set, so
                    // the rebuilt frontier is deterministic.  Both refusals share the
                    // pass: a vertex still unreached may be behind a cold host, a
                    // slipped arc, or both, and there is no third pass to separate them.
                    if ((allow_cold && allow_slipped) || visited.size() >= comp_vertices)
                        break;
                    allow_cold = true;
                    allow_slipped = true;
                    for (const auto& v : visited) new_q.push_back(v);
                }
                while (!inc_q.empty() || !new_q.empty()) {
                if (!inc_q.empty()) {
                    const std::string v = inc_q.front(); inc_q.pop_front();
                    auto ia = inc_adj.find(v);
                    if (ia == inc_adj.end()) continue;
                    for (const auto& u : ia->second) {
                        if (visited.count(u)) continue;
                        if (isSatVertex(u))
                            recordEdge(static_cast<size_t>(
                                           std::stoul(v.substr(1))),
                                       u.substr(1), /*sat_is_child=*/true);
                        else
                            recordEdge(static_cast<size_t>(
                                           std::stoul(u.substr(1))),
                                       v.substr(1), /*sat_is_child=*/false);
                        attach(u);
                    }
                } else {
                    const std::string v = new_q.front(); new_q.pop_front();
                    if (!isSatVertex(v)) {
                        const size_t ri =
                            static_cast<size_t>(std::stoul(v.substr(1)));
                        std::vector<std::string> ss = arcs[ri];
                        // Longevity (I4): attach this receiver's
                        // longest-lived unvisited sats first (rising or
                        // high-elevation), so the new edge is picked to
                        // outlive the epoch.  Off: legacy sat-name order
                        // (byte-identical).
                        if (eq34_longevity)
                            std::sort(ss.begin(), ss.end(),
                                      [&](const std::string& a, const std::string& b) {
                                          const double la = arcLife(ri, a),
                                                       lb = arcLife(ri, b);
                                          if (la != lb) return la > lb;
                                          return a < b;   // deterministic tie-break
                                      });
                        else
                            std::sort(ss.begin(), ss.end());
                        for (const auto& s : ss) {
                            if (visited.count(sV(s))) continue;
                            if (!newEdgeOk(ri, s)) continue;   // pass 1 refuses a fresh host or slipped arc (INC-1)
                            recordEdge(ri, s, /*sat_is_child=*/true);
                            attach(sV(s));
                        }
                    } else {
                        const std::string s = v.substr(1);
                        std::vector<size_t> rr = satrx[s];
                        // Longevity (I4): attach this sat through its most
                        // durable unvisited tracker first: highest
                        // per-constellation coverage (the robust receiver,
                        // spec D2 step 3), then the arc's own longevity at
                        // that station.
                        // Off: legacy station-index order (byte-identical).
                        if (eq34_longevity)
                            std::sort(rr.begin(), rr.end(),
                                      [&](size_t a, size_t b) {
                                          const int ca = cov(grp_sys, a),
                                                    cb = cov(grp_sys, b);
                                          if (ca != cb) return ca > cb;
                                          const double la = arcLife(a, s),
                                                       lb = arcLife(b, s);
                                          if (la != lb) return la > lb;
                                          return a < b;   // deterministic tie-break
                                      });
                        else
                            std::sort(rr.begin(), rr.end());
                        for (size_t ri : rr) {
                            if (visited.count(rV(ri))) continue;
                            if (!newEdgeOk(ri, s)) continue;   // pass 1 refuses a fresh host or slipped arc (INC-1)
                            recordEdge(ri, s, /*sat_is_child=*/false);
                            attach(rV(ri));
                        }
                    }
                }
                }
            }
// ---- END FROZEN ----
            // HARNESS: read the component's walk, then close the component loop.
            FrozenChainComponent fc;
            fc.root    = root;
            fc.r1      = r1;
            fc.visited = visited.size();
            for (const auto& e : order) fc.edges.emplace_back(std::get<0>(e), std::get<1>(e));
            out.comps.push_back(std::move(fc));
            tape.ev.push_back(TapeEvent{'X', 0, {}});
            (void)bridged_roots;
        }
    out.best_datum_rx      = best_datum_rx;
    out.cold_fallback_pins = ctx.counters.hyg.cold_fallback_pins.n;
    out.slip_readmitted    = ctx.counters.eq34_slip_readmitted.n;
    out.slip_deseeded      = ctx.counters.eq34_slip_deseeded;
    (void)eq34_n_pins; (void)eq34_gauge_dim; (void)eq34_gap_repin_total;
    return out;
}

// =====================================================================================
// Shared generators.
// =====================================================================================

/// "G01".."G99".
std::string gpsSat(int prn) {
    std::string s = "G";
    if (prn < 10) s += "0";
    return s + std::to_string(prn);
}

/// Uniform integer in [lo, hi].
int uniform(std::mt19937& rng, int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); }
/// True with probability p.
bool chance(std::mt19937& rng, double p) { return gnss_test::uniform_real_distribution<double>(0.0, 1.0)(rng) < p; }

/// A random tree over the given labels (each new vertex hangs off a random earlier one).
std::vector<ArcKey> randomTree(std::mt19937& rng, const std::vector<int>& labels) {
    std::vector<ArcKey> edges;
    for (std::size_t i = 1; i < labels.size(); ++i)
        edges.emplace_back(labels[i], labels[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(i) - 1))]);
    return edges;
}

/// n distinct labels drawn from [0, range).
std::vector<int> randomLabels(std::mt19937& rng, int n, int range) {
    std::vector<int> all(static_cast<std::size_t>(range));
    std::iota(all.begin(), all.end(), 0);
    gnss_test::shuffle(all.begin(), all.end(), rng);
    all.resize(static_cast<std::size_t>(n));
    return all;
}

// =====================================================================================
// Union-find.
// =====================================================================================

TEST(NetworkArcGraphOracle, DsuRootsMatchTheStringAndDriverUnionFinds) {
    std::mt19937 rng(20261010u);
    for (int it = 0; it < 1000; ++it) {
        // A bipartite union sequence (station, satellite), as the chain datum and the driver unite,
        // with interleaved finds (path compression must not move a root).
        const int n_sta = uniform(rng, 1, 25), n_sat = uniform(rng, 1, 20), n_ops = uniform(rng, 0, 80);
        Dsu d;
        UnionFind uf;
        std::vector<std::pair<std::string, std::string>> sseq;
        for (int op = 0; op < n_ops; ++op) {
            const int s = uniform(rng, 0, n_sta - 1), k = uniform(rng, 0, n_sat - 1);
            dsuUnite(d, s, 1000 + k);
            uf.unite(s, 1000 + k);
            sseq.emplace_back("R" + std::to_string(s), "S" + gpsSat(k + 1));
            if (chance(rng, 0.3)) {
                const int v = chance(rng, 0.5) ? uniform(rng, 0, n_sta - 1) : 1000 + uniform(rng, 0, n_sat - 1);
                ASSERT_EQ(dsuFind(d, v), uf.find(v));
            }
        }
        std::vector<std::string> names;
        std::map<int, std::string> name_of;
        for (int s = 0; s < n_sta; ++s) name_of[s] = "R" + std::to_string(s);
        for (int k = 0; k < n_sat; ++k) name_of[1000 + k] = "S" + gpsSat(k + 1);
        for (const auto& [id, nm] : name_of) names.push_back(nm);
        const auto sroots = frozenStringUfRoots(sseq, names);
        for (const auto& [id, nm] : name_of) {
            const int r = dsuFind(d, id);
            ASSERT_EQ(r, uf.find(id)) << "iteration " << it;
            ASSERT_EQ(name_of.at(r), sroots.at(nm)) << "iteration " << it;
        }

        // A general union sequence over one id space.
        Dsu d2;
        UnionFind uf2;
        std::vector<std::pair<std::string, std::string>> gseq;
        const int n_v = uniform(rng, 1, 30);
        for (int op = 0, n = uniform(rng, 0, 60); op < n; ++op) {
            const int a = uniform(rng, 0, n_v - 1), b = uniform(rng, 0, n_v - 1);
            dsuUnite(d2, a, b);
            uf2.unite(a, b);
            gseq.emplace_back("V" + std::to_string(a), "V" + std::to_string(b));
        }
        std::vector<std::string> gnames;
        for (int v = 0; v < n_v; ++v) gnames.push_back("V" + std::to_string(v));
        const auto groots = frozenStringUfRoots(gseq, gnames);
        for (int v = 0; v < n_v; ++v) {
            const int r = dsuFind(d2, v);
            ASSERT_EQ(r, uf2.find(v));
            ASSERT_EQ("V" + std::to_string(r), groots.at("V" + std::to_string(v)));
        }
    }
}

// =====================================================================================
// Trees: singleTreeOf and fundamentalCycle against the live ZComponent.
// =====================================================================================

TEST(NetworkArcGraphOracle, SingleTreeAcceptsAndRejectsAsTheZComponentConstructor) {
    std::mt19937 rng(7u);
    int accepted = 0, rejected = 0;
    for (int it = 0; it < 2000; ++it) {
        const int n_v = uniform(rng, 1, 12);
        const std::vector<int> labels = randomLabels(rng, n_v, 60);
        std::vector<ArcKey> edges;
        switch (it % 6) {
            case 0: edges = randomTree(rng, labels); break;                       // a tree
            case 1:                                                                 // a tree plus one more edge: a cycle
                edges = randomTree(rng, labels);
                if (n_v >= 2)
                    edges.emplace_back(labels[0], labels[static_cast<std::size_t>(uniform(rng, 1, n_v - 1))]);
                break;
            case 2:                                                                 // a duplicate edge
                edges = randomTree(rng, labels);
                if (!edges.empty()) edges.push_back(edges[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(edges.size()) - 1))]);
                break;
            case 3: {                                                               // several fragments
                const std::size_t cut = static_cast<std::size_t>(uniform(rng, 1, std::max(1, n_v - 1)));
                const std::vector<int> a(labels.begin(), labels.begin() + static_cast<std::ptrdiff_t>(std::min(cut, labels.size())));
                const std::vector<int> b(labels.begin() + static_cast<std::ptrdiff_t>(std::min(cut, labels.size())), labels.end());
                edges = randomTree(rng, a);
                const std::vector<ArcKey> eb = randomTree(rng, b);
                edges.insert(edges.end(), eb.begin(), eb.end());
                break;
            }
            case 4: break;                                                          // empty
            default:                                                                // random edges
                for (int e = 0, n = uniform(rng, 1, 2 * n_v); e < n && n_v >= 2; ++e) {
                    const int a = uniform(rng, 0, n_v - 1);
                    int b = uniform(rng, 0, n_v - 2);
                    if (b >= a) ++b;
                    edges.emplace_back(labels[static_cast<std::size_t>(a)], labels[static_cast<std::size_t>(b)]);
                }
                break;
        }
        gnss_test::shuffle(edges.begin(), edges.end(), rng);
        bool z_ok = true;
        ZComponent z;
        try { z = ZComponent(edges); } catch (const std::invalid_argument&) { z_ok = false; }
        const std::optional<IntTree> t = singleTreeOf(edges);
        ASSERT_EQ(t.has_value(), z_ok) << "iteration " << it;
        if (!z_ok) { ++rejected; continue; }
        ++accepted;
        ASSERT_EQ(t->vertices, z.vertices());
        std::set<ArcKey> te;
        for (const auto& [x, nbrs] : t->adj)
            for (int y : nbrs) te.insert(ArcKey(x, y));
        const std::vector<ArcKey> ze = z.treeEdges();
        ASSERT_EQ(te, std::set<ArcKey>(ze.begin(), ze.end()));
    }
    EXPECT_GT(accepted, 500);
    EXPECT_GT(rejected, 500);
    std::cout << "[ NetworkArcGraphOracle ] single tree: accepted " << accepted << ", rejected " << rejected << "\n";
}

TEST(NetworkArcGraphOracle, FundamentalCycleEqualsZComponent) {
    std::mt19937 rng(11u);
    for (int it = 0; it < 500; ++it) {
        const int n_v = uniform(rng, 2, 14);
        const std::vector<int> labels = randomLabels(rng, n_v, 100);
        const std::vector<ArcKey> tree = randomTree(rng, labels);
        const ZComponent z(tree);
        const std::optional<IntTree> t = singleTreeOf(tree);
        ASSERT_TRUE(t.has_value());
        for (int a : labels)
            for (int b : labels) {
                if (a >= b) continue;
                const ArcKey arc(a, b);   // a chord, or a tree edge (held at 0 by both)
                ASSERT_EQ(fundamentalCycle(*t, arc), z.fundamentalCycle(arc)) << "iteration " << it;
            }
        // An endpoint outside the tree: both refuse.
        const ArcKey outside(labels[0], 1000);
        EXPECT_THROW(fundamentalCycle(*t, outside), std::invalid_argument);
        EXPECT_THROW(z.fundamentalCycle(outside), std::invalid_argument);
    }
}

// =====================================================================================
// Pair completion.
// =====================================================================================

TEST(NetworkArcGraphOracle, PromoteBridgingArcsEqualsTheFrozenPairCompletion) {
    std::mt19937 rng(13u);
    long long promoted_total = 0;
    for (int it = 0; it < 3000; ++it) {
        const int n_v = uniform(rng, 2, 16);
        const std::vector<int> labels = randomLabels(rng, n_v, 64);
        // A partial forest: a random tree with some edges removed (its fragments).
        std::vector<ArcKey> tree = randomTree(rng, labels);
        tree.erase(std::remove_if(tree.begin(), tree.end(), [&](const ArcKey&) { return chance(rng, 0.4); }), tree.end());
        std::vector<ArcKey> chords;
        for (int e = 0, n = uniform(rng, 0, 3 * n_v); e < n; ++e) {
            const int a = uniform(rng, 0, n_v - 1);
            int b = uniform(rng, 0, n_v - 2);
            if (b >= a) ++b;
            chords.emplace_back(labels[static_cast<std::size_t>(a)], labels[static_cast<std::size_t>(b)]);
        }
        std::vector<ArcKey> t1 = tree, c1 = chords, t2 = tree, c2 = chords;
        const long long n1 = frozenPairCompletion(t1, c1);
        const long long n2 = promoteBridgingArcs(t2, c2);
        ASSERT_EQ(n1, n2) << "iteration " << it;
        ASSERT_EQ(t1, t2);
        ASSERT_EQ(c1, c2);
        promoted_total += n2;
    }
    EXPECT_GT(promoted_total, 1000);
}

// =====================================================================================
// The ARL Prim.
// =====================================================================================

/// One random visibility matrix: satellites and stations on a circle, a station seeing the
/// satellites within its footprint (with dropouts); some stations are duplicated (count ties) and
/// some see a few random satellites only (disconnected tails).
struct PrimCase {
    int                                                    n_sta{0};
    std::vector<std::size_t>                               index;   ///< Station position -> roster index.
    std::vector<FrozenArStation>                           roster;  ///< Roster index -> name.
    std::map<std::string, std::map<std::size_t, double>>   vis;     ///< Satellite -> roster index -> value.
};

PrimCase randomPrimCase(std::mt19937& rng, int it) {
    PrimCase pc;
    const int n_sta = (it < 10) ? 300 : (it < 40) ? 2 : (it % 50 == 0) ? uniform(rng, 41, 300) : uniform(rng, 2, 40);
    const int n_sat = uniform(rng, 1, 40);
    pc.n_sta = n_sta;
    gnss_test::uniform_real_distribution<double> ang(0.0, 6.283185307179586), val(-1000.0, 1000.0);
    std::vector<double> sat_pos(static_cast<std::size_t>(n_sat));
    for (double& a : sat_pos) a = ang(rng);
    const double width = gnss_test::uniform_real_distribution<double>(0.3, 2.5)(rng);
    const double drop  = gnss_test::uniform_real_distribution<double>(0.0, 0.3)(rng);
    std::vector<std::vector<char>> sees(static_cast<std::size_t>(n_sta), std::vector<char>(static_cast<std::size_t>(n_sat), 0));
    for (int r = 0; r < n_sta; ++r) {
        if (r > 0 && chance(rng, 0.1)) {   // a duplicated station: forced count ties
            sees[static_cast<std::size_t>(r)] = sees[static_cast<std::size_t>(uniform(rng, 0, r - 1))];
            continue;
        }
        if (chance(rng, 0.08)) {           // a disconnected tail: a few random satellites
            for (int q = 0, n = uniform(rng, 0, 2); q < n; ++q)
                sees[static_cast<std::size_t>(r)][static_cast<std::size_t>(uniform(rng, 0, n_sat - 1))] = 1;
            continue;
        }
        const double pos = ang(rng);
        for (int k = 0; k < n_sat; ++k) {
            double dlt = std::abs(pos - sat_pos[static_cast<std::size_t>(k)]);
            dlt = std::min(dlt, 6.283185307179586 - dlt);
            if (dlt < width && !chance(rng, drop)) sees[static_cast<std::size_t>(r)][static_cast<std::size_t>(k)] = 1;
        }
    }
    std::size_t idx = static_cast<std::size_t>(uniform(rng, 0, 3));
    for (int r = 0; r < n_sta; ++r) {
        pc.index.push_back(idx);
        idx += static_cast<std::size_t>(uniform(rng, 1, 3));   // roster gaps: a slot is not a roster index
    }
    pc.roster.resize(idx + 1);
    for (std::size_t i = 0; i < pc.roster.size(); ++i) pc.roster[i].name = "STA" + std::to_string(1000 + i);
    for (int r = 0; r < n_sta; ++r)
        for (int k = 0; k < n_sat; ++k)
            if (sees[static_cast<std::size_t>(r)][static_cast<std::size_t>(k)])
                pc.vis[gpsSat(k + 1)][pc.index[static_cast<std::size_t>(r)]] = val(rng);
    return pc;
}

TEST(NetworkArcGraphOracle, GrowBaselineForestThenParentOnlyReproducesTheFrozenPrim) {
    std::mt19937 rng(17u);
    const ArcFamily family{System::GPS, {*SignalId::fromObsCode(System::GPS, "L1C")}};
    ForestRules legacy;   // tree_basis: min_common 2, stop at the gap, first common, no incumbent
    legacy.band_mask   = 1;
    legacy.min_common  = 2;
    legacy.stop_at_gap = true;
    long long n_dd = 0, n_cut = 0;
    for (int it = 0; it < 5000; ++it) {
        const PrimCase pc = randomPrimCase(rng, it);
        int n_const_signal = 0;
        const std::vector<FrozenDd> frozen = frozenPrim(pc.vis, pc.roster, &n_const_signal);

        std::vector<StationId> station_order;
        for (std::size_t i : pc.index) station_order.push_back(StationId{static_cast<int>(i)});
        std::vector<SatId> sat_order;
        std::vector<ArcRow> rows;
        std::map<std::pair<int, std::string>, double> value;
        for (const auto& [sat, by_sta] : pc.vis) {
            sat_order.push_back(*SatId::parse(sat));
            for (const auto& [sta, v] : by_sta) value[{static_cast<int>(sta), sat}] = v;
        }
        for (const auto& [key, v] : value) {   // rows in (station, satellite) order
            ArcRow row;
            row.station = StationId{key.first};
            row.sat     = *SatId::parse(key.second);
            row.present = 1;
            rows.push_back(row);
        }
        const ArcGraph g = buildArcGraph(family, station_order, sat_order, rows);
        const SpanningForest f = growBaselineForest(g, wholeGraph(g, 1), {}, legacy);
        const CycleBasis b = shortCycleBasis(g, f, BasisCoverage::ParentOnly);

        ASSERT_EQ(b.cycles.size(), frozen.size()) << "iteration " << it;
        for (std::size_t q = 0; q < frozen.size(); ++q) {
            const BasisCycle& bc = b.cycles[q];
            ASSERT_EQ(pc.roster[static_cast<std::size_t>(bc.station.index)].name, frozen[q].sta_r) << "iteration " << it << " dd " << q;
            ASSERT_EQ(pc.roster[static_cast<std::size_t>(bc.partner.index)].name, frozen[q].ref_sta);
            ASSERT_EQ(bc.sat.str(), frozen[q].sat_j);
            ASSERT_EQ(bc.ref_sat.str(), frozen[q].ref_sat);
            ASSERT_EQ(bc.kind, CycleKind::PartnerDd);
            // The cycle is that DD: +(r,j) -(r,ref) -(p,j) +(p,ref).
            ASSERT_EQ(bc.cycle.terms.size(), 4u);
            double dd = 0.0;
            for (const CycleTerm& t : bc.cycle.terms) {
                const bool at_r = t.arc.station == bc.station, at_j = t.arc.sat == bc.sat;
                ASSERT_EQ(t.coeff, (at_r == at_j) ? +1 : -1);
                dd += t.coeff * value.at({t.arc.station.index, t.arc.sat.str()});
            }
            ASSERT_NEAR(dd, frozen[q].dd_m, 1e-9 * (1.0 + std::abs(frozen[q].dd_m)));
        }
        n_dd += static_cast<long long>(frozen.size());
        std::set<std::size_t> seen;
        for (const auto& [sat, by_sta] : pc.vis)
            for (const auto& [sta, v] : by_sta) seen.insert(sta);
        if (seen.size() >= 2 && f.station_order.size() < seen.size()) ++n_cut;
    }
    EXPECT_GT(n_dd, 100000);
    EXPECT_GT(n_cut, 100);   // the stop point was exercised
    std::cout << "[ NetworkArcGraphOracle ] Prim: " << n_dd << " DDs, " << n_cut << " matrices stopped at the gap\n";
}

// =====================================================================================
// The chain walk.
// =====================================================================================

ChainGroupInput randomChainGroup(std::mt19937& rng, int it) {
    ChainGroupInput in;
    const int roster = uniform(rng, 4, 27);
    std::set<std::string> used;
    while (static_cast<int>(in.names.size()) < roster) {
        std::string nm;
        for (int c = 0; c < 4; ++c) nm += static_cast<char>('A' + uniform(rng, 0, 25));
        if (used.insert(nm).second) in.names.push_back(nm);
    }
    in.sat_el.assign(static_cast<std::size_t>(roster), {});
    const bool forced_pass2 = (it % 5 == 0);
    in.slip_aware  = forced_pass2 ? chance(rng, 0.7) : chance(rng, 0.5);
    in.longevity   = chance(rng, 0.5);
    in.extend_only = chance(rng, 0.25);
    in.hyg.active     = forced_pass2 ? true : chance(rng, 0.5);
    in.hyg.min_arc_ep = forced_pass2 ? 3 : uniform(rng, 0, 3);

    // Group stations and satellites, split into one to three blocks (components).
    std::vector<std::size_t> group;
    for (int i = 0; i < roster; ++i) if (chance(rng, 0.7)) group.push_back(static_cast<std::size_t>(i));
    if (group.empty()) group.push_back(static_cast<std::size_t>(uniform(rng, 0, roster - 1)));
    std::vector<int> prns = randomLabels(rng, uniform(rng, 1, 12), 32);
    const int n_blocks = uniform(rng, 1, 3);
    std::map<int, std::vector<std::string>> block_sats;
    for (int prn : prns) block_sats[uniform(rng, 0, n_blocks - 1)].push_back(gpsSat(prn + 1));
    const double p_arc = gnss_test::uniform_real_distribution<double>(0.35, 0.95)(rng);
    for (std::size_t i : group) {
        auto bit = block_sats.find(uniform(rng, 0, n_blocks - 1));
        if (bit == block_sats.end()) bit = block_sats.begin();
        std::vector<std::string> mine;
        for (const std::string& s : bit->second) if (chance(rng, p_arc)) mine.push_back(s);
        if (mine.empty()) mine.push_back(bit->second[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(bit->second.size()) - 1))]);
        gnss_test::shuffle(mine.begin(), mine.end(), rng);   // the group's push order fixes the union order
        in.arcs[i] = mine;
        for (const std::string& s : mine) in.sats.insert(s);
    }

    const double p_slip = forced_pass2 ? 0.3 : 0.1;
    for (const auto& [i, slist] : in.arcs)
        for (const std::string& s : slist) {
            const std::string amb = StateKeys::makeAmbiguityKey(s, "L1C");
            if (chance(rng, p_slip)) in.slipped.insert({static_cast<int>(i), amb});
            if (chance(rng, 0.95)) {
                const double el = 10.0 * uniform(rng, 1, 4);   // few values: forced life ties
                in.sat_el[i][s] = el;
                if (chance(rng, 0.5)) in.prev_el[{i, s}] = el + 5.0 * uniform(rng, -1, 1);
            }
            in.hyg.age[{static_cast<int>(i), amb}] = forced_pass2 ? (chance(rng, 0.6) ? 0 : 5) : uniform(rng, 0, 4);
            if (chance(rng, 0.2)) in.retained.insert({static_cast<int>(i), amb});
        }
    for (std::size_t i : group) in.cover['G'][i] = uniform(rng, 2, 4);
    if (in.hyg.active)
        for (const std::string& s : in.sats) if (chance(rng, 0.15)) in.hyg.bridged.insert(StateKeys::makeAmbiguityKey(s, "L1C"));

    // Incumbents: live, stale (a station that does not track the satellite, or no station), slipped,
    // and entries of another constellation or signal (skipped by the seed).
    for (const std::string& s : in.sats) {
        if (!chance(rng, 0.6)) continue;
        std::vector<std::size_t> trackers;
        for (const auto& [i, slist] : in.arcs)
            if (std::find(slist.begin(), slist.end(), s) != slist.end()) trackers.push_back(i);
        std::string sta;
        const int roll = uniform(rng, 0, 9);
        if (roll < 7 && !trackers.empty()) sta = in.names[trackers[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(trackers.size()) - 1))]];
        else if (roll < 9) sta = in.names[static_cast<std::size_t>(uniform(rng, 0, roster - 1))];
        else sta = "ZZZZZ";
        in.anchor_incumbent[StateKeys::makeAmbiguityKey(s, "L1C")] = sta;
    }
    in.anchor_incumbent["E05_L1C"] = in.names[0];
    in.anchor_incumbent[StateKeys::makeAmbiguityKey(*in.sats.begin(), "L2W")] = in.names[0];
    for (const auto& [i, slist] : in.arcs) {
        if (!chance(rng, 0.5)) continue;
        const std::string sat = chance(rng, 0.8) ? slist[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(slist.size()) - 1))]
                                                 : *std::next(in.sats.begin(), uniform(rng, 0, static_cast<int>(in.sats.size()) - 1));
        in.rx_parent[in.names[i] + "|G|L1C"] = sat;
        if (chance(rng, 0.2)) in.rx_parent[in.names[i] + "|E|L1C"] = "E07";
    }
    for (const std::string& s : in.sats)
        if (chance(rng, 0.4)) in.sat_root[StateKeys::makeAmbiguityKey(s, "L1C")] = in.names[group[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(group.size()) - 1))]];
    if (chance(rng, 0.5)) in.datum_rx["G|L1C"] = in.names[group[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(group.size()) - 1))]];
    if (chance(rng, 0.15)) in.pref_rx = in.names[group[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(group.size()) - 1))]];
    return in;
}

/// One tree edge as the frozen walk produced it (read from `order` and the tape).
struct WalkEdge {
    std::size_t ri{0};
    std::string sat;
    bool        attaches_sat{false};
    bool        from_incumbent{false};
    bool        ineligible_host{false};
    bool        slipped{false};
    int         pass{1};
    bool operator==(const WalkEdge& o) const {
        return ri == o.ri && sat == o.sat && attaches_sat == o.attaches_sat && from_incumbent == o.from_incumbent
            && ineligible_host == o.ineligible_host && slipped == o.slipped && pass == o.pass;
    }
};
std::ostream& operator<<(std::ostream& os, const WalkEdge& e) {
    return os << "(R" << e.ri << ",S" << e.sat << (e.attaches_sat ? " sat" : " rx") << " inc=" << e.from_incumbent
              << " cold=" << e.ineligible_host << " slip=" << e.slipped << " pass=" << e.pass << ")";
}

/// The frozen walk's edges per component, flags read from the tape.
std::vector<std::vector<WalkEdge>> frozenEdges(const FrozenChainOut& out, const Tape& tape) {
    std::vector<std::vector<WalkEdge>> comps;
    std::size_t e = 0;
    for (const FrozenChainComponent& fc : out.comps) {
        std::vector<WalkEdge> edges;
        std::set<std::string> popped;
        bool pass2 = false, cold = false, readmitted = false;
        std::optional<std::pair<std::size_t, std::string>> last_test;
        std::size_t q = 0;
        for (; e < tape.ev.size() && tape.ev[e].kind != 'X'; ++e) {
            const TapeEvent& ev = tape.ev[e];
            if (ev.kind == 'P') { if (!popped.insert(ev.key).second) pass2 = true; }
            else if (ev.kind == 'E') last_test = std::make_pair(ev.ri, ev.key);
            else if (ev.kind == 'C') cold = true;
            else if (ev.kind == 'R') readmitted = true;
            else if (ev.kind == 'T') {
                WalkEdge w;
                const auto& [child, parent] = fc.edges.at(q++);
                w.attaches_sat    = child[0] == 'S';
                w.ri              = static_cast<std::size_t>(std::stoul((w.attaches_sat ? parent : child).substr(1)));
                w.sat             = (w.attaches_sat ? child : parent).substr(1);
                w.from_incumbent  = !(last_test && last_test->first == ev.ri && last_test->second == ev.key);
                w.ineligible_host = cold;
                w.slipped         = readmitted;
                w.pass            = pass2 ? 2 : 1;
                EXPECT_EQ(ev.ri, w.ri);
                EXPECT_EQ(ev.key, StateKeys::makeAmbiguityKey(w.sat, "L1C"));
                edges.push_back(w);
                last_test.reset();
                cold = readmitted = false;
            }
        }
        ++e;   // the component's 'X'
        EXPECT_EQ(q, fc.edges.size());
        comps.push_back(std::move(edges));
    }
    return comps;
}

TEST(NetworkArcGraphOracle, GrowChainForestReproducesTheFrozenChainWalk) {
    std::mt19937 rng(19u);
    const ArcFamily family{System::GPS, {*SignalId::fromObsCode(System::GPS, "L1C")}};
    long long n_edges = 0, n_pass2 = 0, n_incumbent = 0, n_cold = 0, n_slipped = 0, n_multi = 0, n_bridged_roots = 0;
    for (int it = 0; it < 10000; ++it) {
        const ChainGroupInput in = randomChainGroup(rng, it);
        Tape tape;
        const FrozenChainOut frozen = frozenChainWalk(in, tape);
        const std::vector<std::vector<WalkEdge>> want = frozenEdges(frozen, tape);

        // The caller's side (AGT-4's adapter): rows in the group's push order, the slipped bit, the
        // longevity score as arcLife computes it, the hygiene verdict.
        const auto slipped = [&](std::size_t i, const std::string& s) {
            return in.slip_aware && in.slipped.count({static_cast<int>(i), StateKeys::makeAmbiguityKey(s, "L1C")}) != 0;
        };
        const auto life = [&](std::size_t i, const std::string& s) {
            const auto ei = in.sat_el[i].find(s);
            if (ei == in.sat_el[i].end()) return -1e9;
            const auto pe = in.prev_el.find({i, s});
            const bool rising = pe != in.prev_el.end() && ei->second > pe->second + 1e-6;
            const double l = ei->second + (rising ? 90.0 : 0.0);
            return slipped(i, s) ? l - 1000.0 : l;
        };
        std::vector<StationId> station_order;
        for (const auto& [i, slist] : in.arcs) station_order.push_back(StationId{static_cast<int>(i)});
        std::vector<SatId> sat_order;
        for (const std::string& s : in.sats) sat_order.push_back(*SatId::parse(s));
        std::vector<ArcRow> rows;
        for (const auto& [i, slist] : in.arcs)
            for (const std::string& s : slist) {
                ArcRow row;
                row.station       = StationId{static_cast<int>(i)};
                row.sat           = *SatId::parse(s);
                row.present       = 1;
                row.slipped       = slipped(i, s) ? 1 : 0;
                row.durability    = life(i, s);
                row.eligible_host = in.hyg.eligibleNoTape(i, StateKeys::makeAmbiguityKey(s, "L1C"));
                rows.push_back(row);
            }
        const ArcGraph g = buildArcGraph(family, station_order, sat_order, rows);
        const std::vector<int> rank = chainVertexRank(g);
        const std::vector<Component> comps = arcComponents(g, 1, rank);
        ASSERT_EQ(comps.size(), frozen.comps.size()) << "iteration " << it;
        if (comps.size() > 1) ++n_multi;

        // The incumbent seed in seed order: anchor_incumbent, then eq34_rx_parent; live and not slipped.
        std::map<std::string, int> slot_of_name;
        for (std::size_t s = 0; s < g.stations.size(); ++s) slot_of_name[in.names[static_cast<std::size_t>(g.stations[s].index)]] = static_cast<int>(s);
        std::vector<int> incumbent;
        long long deseeded = 0;
        const auto seed = [&](const std::string& sta, const std::string& sat) {
            const auto si = slot_of_name.find(sta);
            const std::optional<SatId> k = SatId::parse(sat);
            if (si == slot_of_name.end() || !k) return;
            const auto kit = std::find(g.sats.begin(), g.sats.end(), *k);
            if (kit == g.sats.end()) return;
            const int a = arcIndex(g, si->second, static_cast<int>(kit - g.sats.begin()));
            if (a < 0) return;
            if (g.rows[static_cast<std::size_t>(a)].slipped) { ++deseeded; return; }
            incumbent.push_back(a);
        };
        for (const auto& [amb, sta] : in.anchor_incumbent) {
            const auto parts = StateKeys::parseAmbiguityKey(amb);
            if (!parts || systemOfSat(parts->satellite) != System::GPS || parts->signal != "L1C") continue;
            seed(sta, parts->satellite);
        }
        for (const auto& [rxkey, sat] : in.rx_parent) {
            const std::string suffix = "|G|L1C";
            if (rxkey.size() <= suffix.size() || rxkey.compare(rxkey.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
            seed(rxkey.substr(0, rxkey.size() - suffix.size()), sat);
        }
        ASSERT_EQ(deseeded, frozen.slip_deseeded);

        ForestRules rules;
        rules.band_mask               = 1;
        rules.refuse_slipped_first    = in.slip_aware;
        rules.refuse_ineligible_first = in.hyg.active && in.hyg.min_arc_ep > 0;
        rules.by_durability           = in.longevity;
        std::vector<int> station_rank;
        for (const StationId& s : g.stations) station_rank.push_back(in.cover.at('G').at(static_cast<std::size_t>(s.index)));
        long long cold_total = 0, slipped_total = 0;
        for (std::size_t ci = 0; ci < comps.size(); ++ci) {
            const Component& c = comps[ci];
            const FrozenChainComponent& fc = frozen.comps[ci];
            ASSERT_EQ("S" + g.sats[static_cast<std::size_t>(c.root - static_cast<int>(g.stations.size()))].str(), fc.root) << "iteration " << it;
            std::vector<int> roots{stationVertex(g, slot_of_name.at(in.names[fc.r1]))};
            if (in.hyg.active && !in.hyg.bridged.empty())
                for (int k : c.sats)
                    if (in.hyg.isBridged(StateKeys::makeAmbiguityKey(g.sats[static_cast<std::size_t>(k)].str(), "L1C"))) {
                        roots.push_back(satVertex(g, k));
                        ++n_bridged_roots;
                    }
            const SpanningForest f = growChainForest(g, c, roots, incumbent, rules, rank, station_rank);
            std::vector<WalkEdge> got;
            for (const TreeEdge& te : f.edges) {
                WalkEdge w;
                w.ri              = static_cast<std::size_t>(g.stations[static_cast<std::size_t>(g.row_station[static_cast<std::size_t>(te.arc)])].index);
                w.sat             = g.sats[static_cast<std::size_t>(g.row_sat[static_cast<std::size_t>(te.arc)])].str();
                w.attaches_sat    = te.attaches_sat;
                w.from_incumbent  = te.from_incumbent;
                w.ineligible_host = te.ineligible_host;
                w.slipped         = te.slipped;
                w.pass            = te.pass;
                got.push_back(w);
                cold_total += te.ineligible_host ? 1 : 0;
                slipped_total += te.slipped ? 1 : 0;
                n_pass2 += te.pass == 2 ? 1 : 0;
                n_incumbent += te.from_incumbent ? 1 : 0;
            }
            ASSERT_EQ(got, want[ci]) << "iteration " << it << " component " << ci;
            ASSERT_EQ(f.edges.size() + roots.size(), fc.visited);
            n_edges += static_cast<long long>(got.size());
        }
        ASSERT_EQ(cold_total, frozen.cold_fallback_pins) << "iteration " << it;
        ASSERT_EQ(slipped_total, frozen.slip_readmitted) << "iteration " << it;
        n_cold += cold_total;
        n_slipped += slipped_total;
    }
    // Every branch the gate names was exercised.
    EXPECT_GT(n_edges, 50000);
    EXPECT_GT(n_pass2, 1000);
    EXPECT_GT(n_incumbent, 5000);
    EXPECT_GT(n_cold, 500);
    EXPECT_GT(n_slipped, 500);
    EXPECT_GT(n_multi, 1000);
    EXPECT_GT(n_bridged_roots, 500);
    std::cout << "[ NetworkArcGraphOracle ] chain walk: " << n_edges << " edges, pass 2 " << n_pass2 << ", incumbent "
              << n_incumbent << ", ineligible " << n_cold << ", slipped " << n_slipped << ", multi-component groups "
              << n_multi << ", bridged roots " << n_bridged_roots << "\n";
}

// =====================================================================================
// The datum-graph census and the emit re-base on the shared Dsu (AGT-3).
// =====================================================================================

/// A satellite id: a constellation letter and a two-digit PRN.
std::string satName(char cons, int prn) {
    std::string s(1, cons);
    if (prn < 10) s += "0";
    return s + std::to_string(prn);
}

/// Clustered visibility over four constellations (GLONASS included), so that a constellation's
/// graph has one to several components: its satellites are dealt to one to four clusters, each
/// station joins one cluster and sees each of that cluster's satellites with a station-specific
/// probability, and, in half the constellations, rarely a satellite of another cluster (which
/// merges two components).  Returns, per constellation letter, station -> the satellites it sees.
std::map<char, std::vector<std::vector<std::string>>> clusteredVisibility(std::mt19937& rng, int n_sta) {
    std::map<char, std::vector<std::vector<std::string>>> vis;
    for (const char cons : {'G', 'E', 'C', 'R'}) {
        if (!chance(rng, 0.8)) continue;
        const int n_sat = uniform(rng, 1, 14), n_cl = uniform(rng, 1, 4);
        std::vector<std::vector<std::string>> cl_sats(static_cast<std::size_t>(n_cl));
        for (int prn : randomLabels(rng, n_sat, 36))
            cl_sats[static_cast<std::size_t>(uniform(rng, 0, n_cl - 1))].push_back(satName(cons, prn + 1));
        const double cross = chance(rng, 0.5) ? 0.0 : 0.03;
        std::vector<std::vector<std::string>>& per_sta = vis[cons];
        per_sta.resize(static_cast<std::size_t>(n_sta));
        for (std::size_t s = 0; s < per_sta.size(); ++s) {
            const int own = uniform(rng, 0, n_cl - 1);
            const double p = 0.2 + 0.7 * gnss_test::uniform_real_distribution<double>(0.0, 1.0)(rng);
            for (int c = 0; c < n_cl; ++c)
                for (const std::string& sat : cl_sats[static_cast<std::size_t>(c)])
                    if (chance(rng, c == own ? p : cross)) per_sta[s].push_back(sat);
            gnss_test::shuffle(per_sta[s].begin(), per_sta[s].end(), rng);
        }
    }
    return vis;
}

/// Field-by-field equality of two census results.
void expectSameCensus(const std::map<char, NetDatumGraphConsCensus>& got,
                      const std::map<char, NetDatumGraphConsCensus>& want, int it) {
    ASSERT_EQ(got.size(), want.size()) << "iteration " << it;
    for (const auto& [cons, w] : want) {
        const auto g = got.find(cons);
        ASSERT_NE(g, got.end()) << "iteration " << it;
        const NetDatumGraphConsCensus& c = g->second;
        ASSERT_EQ(c.cons, w.cons);
        ASSERT_EQ(c.k, w.k) << "iteration " << it;
        ASSERT_EQ(c.n_stations, w.n_stations);
        ASSERT_EQ(c.n_sats, w.n_sats);
        ASSERT_EQ(c.n_edges, w.n_edges);
        ASSERT_EQ(c.comps.size(), w.comps.size());
        for (std::size_t i = 0; i < w.comps.size(); ++i) {
            ASSERT_EQ(c.comps[i].n_stations, w.comps[i].n_stations) << "iteration " << it << " component " << i;
            ASSERT_EQ(c.comps[i].n_sats, w.comps[i].n_sats) << "iteration " << it << " component " << i;
            ASSERT_EQ(c.comps[i].sample_sat, w.comps[i].sample_sat) << "iteration " << it << " component " << i;
            ASSERT_EQ(c.comps[i].sample_station, w.comps[i].sample_station) << "iteration " << it << " component " << i;
        }
    }
}

TEST(NetworkArcGraphOracle, DatumGraphCensusOnDsuEqualsTheFrozenUnionBySize) {
    std::mt19937 rng(20261012u);
    long long n_cons = 0, n_multi = 0, n_edges = 0;
    int max_k = 0;
    for (int it = 0; it < 3000; ++it) {
        const int n_sta = uniform(rng, 1, 40);
        std::vector<NetDatumGraphEdge> edges;
        for (const auto& [cons, per_sta] : clusteredVisibility(rng, n_sta))
            for (std::size_t s = 0; s < per_sta.size(); ++s)
                for (const std::string& sat : per_sta[s]) {
                    edges.push_back({static_cast<int>(s), sat});
                    if (chance(rng, 0.05)) edges.push_back({static_cast<int>(s), sat});   // a duplicate edge
                }
        if (chance(rng, 0.2)) edges.push_back({-1, "G01"});   // refused: no station
        if (chance(rng, 0.2)) edges.push_back({0, ""});       // refused: no satellite
        gnss_test::shuffle(edges.begin(), edges.end(), rng);
        const std::map<char, NetDatumGraphConsCensus> want = frozen_census::netDatumGraphComponents(edges);
        ASSERT_NO_FATAL_FAILURE(expectSameCensus(GnssProcessor::netDatumGraphComponents(edges), want, it));
        // The census depends on the partition alone: another edge order changes nothing.
        gnss_test::shuffle(edges.begin(), edges.end(), rng);
        ASSERT_NO_FATAL_FAILURE(expectSameCensus(GnssProcessor::netDatumGraphComponents(edges), want, it));
        for (const auto& [cons, t] : want) {
            ++n_cons;
            n_multi += t.k > 1 ? 1 : 0;
            max_k = std::max(max_k, t.k);
            n_edges += t.n_edges;
        }
    }
    EXPECT_GT(n_multi, 2000);
    EXPECT_GE(max_k, 4);
    std::cout << "[ NetworkArcGraphOracle ] census: " << n_cons << " constellation censuses, " << n_multi
              << " with k > 1, k up to " << max_k << ", " << n_edges << " edges\n";
}

TEST(NetworkArcGraphOracle, EmitRebaseComponentIdsEqualTheFrozenStringUnionFind) {
    std::mt19937 rng(20261011u);
    const std::map<char, std::vector<std::string>> signals{
        {'G', {"L1C", "L2W", "L5Q"}}, {'E', {"L1C", "L5Q", "L7Q"}}, {'C', {"L2I", "L6I"}}, {'R', {"L1C", "L2C"}}};
    long long n_groups = 0, n_multi = 0, n_keys = 0;
    int max_comps = 0;
    for (int it = 0; it < 3000; ++it) {
        const int n_sta = uniform(rng, 1, 40);
        EmitRebaseEpoch ep;
        ep.stations.resize(static_cast<std::size_t>(n_sta));
        for (FrozenEmitStation& st : ep.stations) st.sm = std::make_shared<FrozenEmitSm>();
        std::set<std::pair<std::string, std::string>> keys_seen;
        std::size_t next_col = 0;
        for (const auto& [cons, per_sta] : clusteredVisibility(rng, n_sta))
            for (std::size_t s = 0; s < per_sta.size(); ++s)
                for (const std::string& sat : per_sta[s])
                    for (const std::string& sig : signals.at(cons))
                        if (chance(rng, 0.8)) {
                            ep.stations[s].sm->ambs[StateKeys::makeAmbiguityKey(sat, sig)] = next_col++;
                            keys_seen.insert({sat, sig});
                        }
        // Keys the walk must refuse: no delimiter, an empty side, an ionosphere-free combination
        // (its phase-bias key is never shared).
        for (FrozenEmitStation& st : ep.stations)
            if (chance(rng, 0.1)) {
                st.sm->ambs["NODELIMITER"] = next_col++;
                st.sm->ambs["_L1C"]        = next_col++;
                st.sm->ambs["G05_"]        = next_col++;
                st.sm->ambs["G07_L1C_L2W"] = next_col++;
            }
        for (int s = 0; s < n_sta; ++s) {
            ep.present.push_back(chance(rng, 0.9));
            ep.est_index_of.push_back(chance(rng, 0.92) ? s : -1);
        }
        for (const auto& [sat, sig] : keys_seen)
            if (chance(rng, 0.9)) ep.shared_phase_keys.insert(StateKeys::makeSatPhaseBiasKey(sat, sig));

        const std::map<std::string, int> want = frozenEmitRebaseComponents(ep);
        EmitRebaseArcs arcs = liveEmitRebaseArcs(ep);
        ASSERT_EQ(networkEmitRebaseComponents(arcs), want) << "iteration " << it;
        // The ids depend on the partition alone: shuffling every group's arcs changes nothing.
        for (auto& [group, group_arcs] : arcs) gnss_test::shuffle(group_arcs.begin(), group_arcs.end(), rng);
        ASSERT_EQ(networkEmitRebaseComponents(arcs), want) << "iteration " << it << " (arcs shuffled)";

        std::map<std::pair<char, std::string>, std::set<int>> ids_of_group;
        for (const auto& [key, id] : want) {
            const std::size_t bar = key.find('|');
            ids_of_group[{key[0], key.substr(bar + 1)}].insert(id);
        }
        for (const auto& [group, ids] : ids_of_group) {
            ++n_groups;
            n_multi += ids.size() > 1 ? 1 : 0;
            max_comps = std::max(max_comps, static_cast<int>(ids.size()));
        }
        n_keys += static_cast<long long>(want.size());
    }
    EXPECT_GT(n_multi, 2000);
    EXPECT_GE(max_comps, 4);
    std::cout << "[ NetworkArcGraphOracle ] emit re-base: " << n_groups << " groups, " << n_multi
              << " with more than one component, up to " << max_comps << ", " << n_keys << " keys\n";
}

// =====================================================================================
// The chain election end to end (AGT-4): the live networkElectChainDatum, whose graph,
// components and spanning forest now come from the module, against the whole frozen function.
// =====================================================================================

/// The receiver phase-bias carry and the receiver-side eq34 parents moved
/// from NetworkCarryState into the station table (network/state/Entities.hpp).  The frozen body
/// keeps their pre-N4a map shapes: this shim converts the tables into those maps at entry, back
/// at exit, and around the one walker call that reads the tables.  A later step moved the
/// eq34 datum receivers into the constellation table's channels, and N4c the eq34 arc elevations
/// into the line-of-sight table; the shim carries their maps too.
struct FrozenStationMaps {
    NetworkRunContext& ctx;
    std::map<std::string, std::string> eq34_datum_rx;                  ///< "<c>|<sigma>" -> receiver (N4b)
    std::map<std::pair<size_t, std::string>, double> eq34_prev_el;     ///< (station, sat) -> elevation (N4c)
    std::map<std::string, std::string> eq34_rx_parent;                 ///< "<name>|<c>|<sigma>" -> sat
    std::map<std::pair<int, std::string>, LocalCarry> rpb_carry;        ///< (station, rpb key)
    std::map<std::string, std::string> anchor_incumbent;               ///< "sat_signal" -> station (N4d)
    std::map<std::string, std::string> eq34_sat_root;                  ///< "sat_signal" -> station (N4e2)
    std::map<net::ArcTuple, LocalCarry> local_carry;                   ///< (station, sat, signal) (N4f1)
    std::map<std::pair<int, std::string>, double> eq34_prev_target;    ///< (station, "sat_signal") (N4f1)
    std::set<std::pair<int, std::string>> eq34_retained_edges;         ///< (station, "sat_signal") (N4f1)
    explicit FrozenStationMaps(NetworkRunContext& c) : ctx(c) { load(); }
    ~FrozenStationMaps() { store(); }
    FrozenStationMaps(const FrozenStationMaps&) = delete;
    FrozenStationMaps& operator=(const FrozenStationMaps&) = delete;
    void load() {
        eq34_rx_parent.clear();
        rpb_carry.clear();
        const net::NetworkEntities& e = ctx.entities;
        eq34_datum_rx = net::channelMap(e.constellations, &net::ChannelState::datum_rx);
        anchor_incumbent = net::sigMap(e.sat_signals, &net::SatSignalState::anchor_incumbent, '_');
        eq34_sat_root = net::sigMap(e.sat_signals, &net::SatSignalState::eq34_sat_root, '_');
        local_carry = net::arcMap(e.arcs, &net::ArcState::amb);
        eq34_prev_target = net::arcAmbMap(e.arcs, &net::ArcState::eq34_prev_target);
        eq34_retained_edges = net::arcAmbSet(e.arcs, &net::ArcState::eq34_retained_edge);
        eq34_prev_el.clear();
        net::forEach(e.los, &net::LosState::eq34_prev_el, [&](const LosId& id, double el) {
            eq34_prev_el[{static_cast<size_t>(id.station.index), net::satKey(id.sat)}] = el;
        });
        net::byStationName(e.stations, e.names, [&](const StationId& id, const net::StationState& row) {
            for (const auto& [family, cell] : row.signals)
                if (cell.eq34_rx_parent)
                    eq34_rx_parent[e.names.names[id.index] + "|" + family] = *cell.eq34_rx_parent;
        });
        net::forEach(e.stations, &net::StationState::signals, &net::StationSignalState::rpb,
                     [&](const StationId& id, const std::string& key, const LocalCarry& lc) {
                         rpb_carry[{id.index, key}] = lc;
                     });
    }
    void store() {
        net::NetworkEntities& e = ctx.entities;
        net::assignSig(e, &net::SatSignalState::anchor_incumbent, anchor_incumbent);
        net::assignSig(e, &net::SatSignalState::eq34_sat_root, eq34_sat_root);
        net::assignArc(e, &net::ArcState::amb, local_carry);
        net::assignArcAmb(e, &net::ArcState::eq34_prev_target, eq34_prev_target);
        net::assignArcAmbFlags(e, &net::ArcState::eq34_retained_edge, eq34_retained_edges);
        net::dropAll(e.los, &net::LosState::eq34_prev_el);
        for (const auto& [key, el] : eq34_prev_el)
            net::putLos(e, static_cast<int>(key.first), key.second, &net::LosState::eq34_prev_el) = el;
        net::dropAll(e.constellations, &net::ConstellationState::channels, &net::ChannelState::datum_rx);
        for (const auto& [key, rx] : eq34_datum_rx) {
            const auto ch = net::channelOfKey(e, key);
            net::put(e.constellations, ch->first, &net::ConstellationState::channels, ch->second,
                     &net::ChannelState::datum_rx) = rx;
        }
        net::dropAll(e.stations, &net::StationState::signals, &net::StationSignalState::eq34_rx_parent);
        net::dropAll(e.stations, &net::StationState::signals, &net::StationSignalState::rpb);
        for (const auto& [rxkey, sat] : eq34_rx_parent) {
            const auto p1 = rxkey.rfind('|', rxkey.rfind('|') - 1);
            net::put(e.stations, *net::stationOfName(e, rxkey.substr(0, p1)),
                     &net::StationState::signals,
                     rxkey.substr(p1 + 1), &net::StationSignalState::eq34_rx_parent) = sat;
        }
        for (const auto& [key, lc] : rpb_carry)
            net::put(e.stations, StationId{key.first}, &net::StationState::signals, key.second,
                     &net::StationSignalState::rpb) = lc;
    }
};

// The frozen election compiles against the real run context: nothing in it is stood in but the
// station maps of FrozenStationMaps.
namespace frozen_eq34 {
// ---- BEGIN FROZEN src/core/filter/NetworkChainDatum.cpp lines 99-1057 @ b5592b6 (verbatim) ----
void networkElectChainDatum(NetworkRunContext& ctx,
                            const GnssConfig& config_,
                            const std::shared_ptr<spdlog::logger>& log,
                            std::vector<NetStation>& stations,
                            const std::vector<bool>& present,
                            const PhaseDatumCandidates& cnd,
                            const AnchorHygiene& hyg,
                            const std::set<std::pair<int, std::string>>& carry_slipped_ambs,
                            std::set<std::string>& shared_phase_keys,
                            EpochEvents& events) {
auto& prev_carry = ctx.carry.prev_carry;
auto& this_epoch_anchor = events.phase_datum.this_epoch_anchor;
FrozenStationMaps station_maps(ctx);   // shim, not in the frozen source
auto& anchor_incumbent = station_maps.anchor_incumbent;   // shim
auto& eq34_datum_rx = station_maps.eq34_datum_rx;   // shim
auto& eq34_rx_parent = station_maps.eq34_rx_parent;
auto& eq34_sat_root = station_maps.eq34_sat_root;   // shim
auto& eq34_prev_el = station_maps.eq34_prev_el;   // shim
auto& eq34_reref_total = ctx.counters.eq34_reref_total;
auto& eq34_erase_total = ctx.counters.eq34_erase_total;
auto& eq34_shift_total = ctx.counters.eq34_shift_total;
auto& eq34_cpl_sprev_total = ctx.counters.eq34_cpl_sprev_total;
auto& eq34_gap_repin_total = ctx.counters.eq34_gap_repin_total;
auto& eq34_mismatch_epochs = ctx.counters.eq34_mismatch_epochs;
auto& eq34_retained_edges = station_maps.eq34_retained_edges;   // shim
auto& eq34_prev_target = station_maps.eq34_prev_target;   // shim
auto& eq34_reref = events.phase_datum.eq34_reref;
auto& local_carry = station_maps.local_carry;   // shim
auto& rpb_carry = station_maps.rpb_carry;
const bool carry_invariant         = ctx.knobs.carry_invariant;
const bool eq34_shift_on = ctx.knobs.eq34_shift_on;
const bool eq34_longevity = ctx.knobs.eq34_longevity;
const bool eq34_extend_only = ctx.knobs.eq34_extend_only;
const bool eq34_slip_aware = ctx.knobs.eq34_slip_aware;
const bool eq34_seed_round = ctx.knobs.eq34_seed_round;
const bool eq34_seed_rehost = ctx.knobs.eq34_seed_round_rehost;

    // Slip-aware election (Card 3/4): true when this arc slipped this epoch.  The
    // funnel is complete here by the ordering contract (every PASS-A drain, signal
    // integrity and measurement admission run before the election).  The key is
    // (station, ambiguity), the same as the C3c membership test, so the election and
    // the DD-prior build agree on which arcs are slipped.
    auto arcSlipped = [&](std::size_t ri, const std::string& sat,
                          const std::string& sig) -> bool {
        return eq34_slip_aware
            && carry_slipped_ambs.count({static_cast<int>(ri),
                                         StateKeys::makeAmbiguityKey(sat, sig)}) != 0;
    };

    const auto& sat_el      = cnd.sat_el;
    const auto& usable_keys = cnd.usable_keys;
    const auto& union_keys  = cnd.union_keys;
    const auto& cover       = cnd.cover;
    auto cov = [&](System sys, size_t i) -> int {
        auto it = cover.find(rinexLetter(sys)); if (it == cover.end()) return 0;
        auto jt = it->second.find(i); return jt == it->second.end() ? 0 : jt->second;
    };

    // Eq-34 / de Jonge single-receiver-chain datum (Card 3).  Per
    // (constellation,signal) connected component of the bipartite
    // (receiver × satellite) observation graph, elect a datum receiver
    // r1 (its RPB is pinned to 0) and pin the ambiguities on the edges
    // of a spanning tree rooted at r1.  Every between-satellite
    // reference is then an integer combination across the whole
    // component, including satellites r1 does not see, because each
    // chain hop contributes only an integer (the hop receiver's
    // fractional bias is its own estimable RPB state δ_{r,σ} and is not
    // part of the pin).  With full visibility (regional case) this is
    // the Odijk Eq-34 star (CC-R).  The shared set is the ungated union
    // (as in the ensemble datum); the chain pins fix the enlarged
    // (receiver+satellite) gauge.  Per (const,σ) component with n_c
    // stations and m_c sats: (n_c+m_c−1) tree-edge ambiguity pins + 1
    // RPB pin = n_c+m_c, the gauge dimension.  Every RPB-carrying
    // station is a tree vertex, so it gets ≥1 pin and its N_rr stays PD
    // (the rank invariant D3c).
    for (auto& st : stations) {
        st.pinned_amb_targets.clear();
        st.pinned_rpb_keys.clear();
        st.pinned_amb_sigma_scale.clear();   // eq34 hygiene INC-3 (empty ⇒ no scaling)
        st.pinned_amb_seed_lambda.clear();   // seed-round fold-deferred (empty ⇒ inert)
    }
    this_epoch_anchor.clear();
    // Chain-pin audit (SPEC_synthetic_minimum_network §14 T1): this epoch's per-group
    // declared gauge dimension + shared-side bridge pins, replaced wholesale
    // exactly like the tree maps.  Read after PASS B's serial consume.
    events.phase_datum.eq34_epoch_declared.clear();
    events.phase_datum.eq34_epoch_bridged.clear();
    shared_phase_keys.clear();
    for (const auto& [amb, pbkey] : union_keys) shared_phase_keys.insert(pbkey);
    // This epoch's receiver-side parent edges + per-sat component roots;
    // they replace eq34_rx_parent / eq34_sat_root wholesale after the
    // election, so the maps always describe one epoch's tree.
    std::map<std::string, std::string> new_rx_parent, new_sat_root;
    // This epoch's pin targets (→ eq34_prev_target) and the carry
    // S-transformation shift maps collected by the per-component shift
    // walk: Δb per (sat,σ), Δδ per (station,cons,σ) / (station,rpb_key).
    std::map<std::pair<int, std::string>, double> new_prev_target;
    std::map<std::pair<std::string, std::string>, double> shift_sat;
    std::map<std::tuple<int, char, std::string>, double>  shift_rxg;
    std::map<std::pair<int, std::string>, double>         shift_rpb;

    const std::string eq34_pref_rx = config_.networkPhaseDatumEq34Receiver();
    // Under carry_invariant (Card 4) pin-to-round is off: the frame is re-realized
    // each epoch and continuity is held by the invariant DD carry.  (Seed-round,
    // below, can still round the targets.)
    const bool        eq34_round   = config_.networkPhaseDatumEq34PinRound()
                                  && !carry_invariant;
    // Group the ungated (sat,σ) keys into (constellation,signal)
    // sub-problems.  Recover (sat,σ) from the pbkey value so the
    // "sat_signal" '_' split is unambiguous.  The groups are visited in
    // (RINEX letter, signal) order.
    struct GKey {
        System sys; std::string signal;
        bool operator<(const GKey& o) const {
            const char a = rinexLetter(sys), b = rinexLetter(o.sys);
            return a != b ? a < b : signal < o.signal;
        }
    };
    std::map<GKey, std::set<std::string>>                      grp_sats;
    std::map<GKey, std::map<size_t, std::vector<std::string>>> grp_arcs;  // group -> station -> sats
    std::map<GKey, std::map<std::string, std::vector<size_t>>> grp_satrx; // group -> sat -> stations
    for (size_t i = 0; i < stations.size(); ++i) {
        if (!present[i]) continue;
        for (const auto& [amb, pbkey] : usable_keys[i]) {
            if (!union_keys.count(amb)) continue;          // gated out
            const auto p = StateKeys::parseSatPhaseBiasKey(pbkey);
            if (!p || p->satellite.empty()) continue;
            const GKey g{ systemOfSat(p->satellite), p->signal };
            grp_sats[g].insert(p->satellite);
            grp_arcs[g][i].push_back(p->satellite);
            grp_satrx[g][p->satellite].push_back(i);
        }
    }

    // Rank bookkeeping (D3, theory ref §7.1): the recorded pins must
    // equal the gauge dimension Σ_components (n_c + m_c).  A cheap
    // always-on cross-check of the W5 null-space gate; logged below.
    int eq34_n_pins = 0, eq34_gauge_dim = 0;
    // Carry hygiene (D4): (sat,σ) whose chain frame stepped and whose
    // step the shift walk below does not transform (unknown, or nonzero
    // with the carry shift off).  The emitted b_s re-references, so the
    // phase-leveling local carries for it are stale and its D2/C1 shared
    // PB prior belongs to the retired frame.  Collected into the member
    // set (cleared here), erased below before PASS B consumes the local
    // carry, and marginalized at the shared-carry consume.
    eq34_reref.clear();
    for (auto& [g, sats] : grp_sats) {
        // Plain locals rather than the structured bindings g/sats, so the
        // recordEdge lambda below can capture them (C++17 does not allow
        // capturing structured bindings).
        const System      grp_sys  = g.sys;
        const std::string grp_sig  = g.signal;
        // The pin-to-round and the seed-round below apply to the CDMA constellations
        // only: a GLONASS (FDMA) or SBAS group keeps the unrounded target.
        const bool        roundable = grp_sys == System::GPS || grp_sys == System::Galileo
                                   || grp_sys == System::BeiDou || grp_sys == System::QZSS;
        // The group signal's carrier wavelength for that rounding, from the band digit
        // alone as PppUtils::getWavelength reads it (BeiDou digit 1 is B1C there, where
        // SignalId::band reads L1I as B1I); 0 where the signal does not parse or the band
        // is unknown.  No FDMA group is rounded, so the slot is 0.
        double grp_lambda = 0.0;
        if (roundable)
            if (const auto signal = SignalId::fromObsCode(grp_sys, grp_sig))
                grp_lambda = wavelengthM(bandOfDigit(grp_sys, signal->digit), /*glo_slot=*/0);
        const std::string sys_str = systemName(grp_sys);
        const std::string rpb_key = StateKeys::makeReceiverPhaseBiasKey(sys_str, grp_sig);
        const std::string dr_key  = constellationKey(grp_sys) + "|" + grp_sig;
        auto& arcs  = grp_arcs[g];
        auto& satrx = grp_satrx[g];
        // Graph vertices are named "R<station index>" (a receiver) and "S<sat>" (a
        // satellite); the prefix is the vertex kind, not a constellation letter.
        auto rV = [](size_t i){ return "R" + std::to_string(i); };
        auto sV = [](const std::string& s){ return "S" + s; };
        auto isSatVertex = [](const std::string& v) { return v[0] == 'S'; };

        // Longevity score of arc (station ri, sat) (I4): higher means a longer
        // expected life and so a better new tree edge (fewer future deaths,
        // fewer b_s re-references).  A rising arc (elevation grew since last
        // epoch, tracked in eq34_prev_el) will not set soon, so it is lifted
        // above every setting arc (+90°, one quadrant); within a class the
        // higher elevation wins.  Low-elevation setting arcs cause the churn
        // and rank last.  Called only under eq34_longevity (sat_el and
        // eq34_prev_el are valid here).
        auto arcLife = [&](size_t ri, const std::string& sat) -> double {
            auto ei = sat_el[ri].find(sat);
            if (ei == sat_el[ri].end()) return -1e9;   // no elevation (unreachable for a live arc)
            const double el = ei->second;
            auto pe = eq34_prev_el.find({ri, sat});
            const bool rising = (pe != eq34_prev_el.end() && el > pe->second + 1e-6);
            // Slip-aware (Card 3/4): an arc that slipped this epoch is the worst new
            // tree edge at any elevation.  As a tree edge it invalidates every
            // fundamental cycle that closes through it, so the whole dependent chord set
            // refloats instead of the one DD the slip affects.  Demote it below every
            // clean arc (the clean band is [0,180]) and keep the ordering within the
            // slipped set, so that if the graph leaves no alternative the completion
            // picks the most durable slipped arc.  The counter increments on every
            // evaluation, including repeated comparator calls during a sort.
            const double life = el + (rising ? 90.0 : 0.0);
            if (arcSlipped(ri, sat, grp_sig)) {
                ++ctx.counters.eq34_slip_demoted;
                return life - 1000.0;
            }
            return life;
        };

        // Sticky-tree seed (spec D2 step 3): the incumbent tree edges
        // (sat-side parents in anchor_incumbent, "sat_signal" → station;
        // receiver-side parents in eq34_rx_parent, "station|c|σ" → sat)
        // that are still live this epoch (station present in this group's
        // arcs and still tracking the satellite).  Both maps are replaced
        // wholesale each election, so together they hold last epoch's tree
        // with each edge in one map.  Any live subset of a tree is a
        // forest, so seeding it cannot close a cycle.
        std::set<std::pair<size_t, std::string>> arc_set;
        std::map<std::string, size_t> name2idx;
        for (const auto& [i, slist] : arcs) {
            name2idx[stations[i].name] = i;
            for (const auto& s : slist) arc_set.insert({i, s});
        }
        std::map<std::string, std::vector<std::string>> inc_adj;
        auto seedEdge = [&](const std::string& sta, const std::string& sat) {
            auto ni = name2idx.find(sta);
            if (ni == name2idx.end() || !arc_set.count({ni->second, sat})) return;
            // Slip-aware (Card 3/4): a slipped incumbent loses its sticky seed.  The
            // incumbent queue drains before the new-edge walk, so a seeded edge is in
            // effect unconditional, and an incumbent that slipped this epoch should
            // leave the tree: every chord whose fundamental cycle runs through it is
            // lost with it.  Dropping the seed does not discard the edge; it moves it to
            // the new-edge walk, where the first pass refuses it (and arcLife ranks it
            // last under longevity), so it is re-admitted only if the component has no
            // other route to the vertex.  The resulting mass refloat is then forced by
            // the topology.
            if (arcSlipped(ni->second, sat, grp_sig)) {
                ++ctx.counters.eq34_slip_deseeded;
                return;
            }
            inc_adj[rV(ni->second)].push_back(sV(sat));
            inc_adj[sV(sat)].push_back(rV(ni->second));
        };
        for (const auto& [amb, sta] : anchor_incumbent) {
            const auto a = StateKeys::parseAmbiguityKey(amb);
            if (!a || systemOfSat(a->satellite) != grp_sys || a->signal != grp_sig) continue;
            seedEdge(sta, a->satellite);
        }
        const std::string rx_suffix =
            "|" + constellationKey(grp_sys) + "|" + grp_sig;
        for (const auto& [rxkey, sat] : eq34_rx_parent) {
            if (rxkey.size() <= rx_suffix.size()
                || rxkey.compare(rxkey.size() - rx_suffix.size(),
                                 rx_suffix.size(), rx_suffix) != 0) continue;
            seedEdge(rxkey.substr(0, rxkey.size() - rx_suffix.size()), sat);
        }

        // --- Union-find over vertices "R<idx>" / "S<sat>". ---
        std::map<std::string, std::string> uf;
        auto find = [&](std::string v) -> std::string {
            auto it = uf.find(v);
            while (it != uf.end() && it->second != v) { v = it->second; it = uf.find(v); }
            return v;
        };
        auto unite = [&](const std::string& a, const std::string& b) {
            if (!uf.count(a)) uf[a] = a;
            if (!uf.count(b)) uf[b] = b;
            const std::string ra = find(a), rb = find(b);
            if (ra != rb) uf[ra] = rb;
        };
        for (const auto& [i, slist] : arcs)
            for (const auto& s : slist) unite(rV(i), sV(s));

        std::map<std::string, std::vector<size_t>>      comp_rx;
        std::map<std::string, std::vector<std::string>> comp_sat;
        for (const auto& [i, slist] : arcs)  comp_rx[find(rV(i))].push_back(i);
        for (const auto& s : sats)           comp_sat[find(sV(s))].push_back(s);

        std::string best_datum_rx; size_t best_comp = 0;
        for (auto& [root, rx_list] : comp_rx) {
            std::sort(rx_list.begin(), rx_list.end());   // determinism

            // Elect r1: config pref → per-component sticky (sat-root
            // vote) → group incumbent → highest coverage.
            size_t r1 = static_cast<size_t>(-1);
            if (!eq34_pref_rx.empty())
                for (size_t i : rx_list)
                    if (stations[i].name == eq34_pref_rx) { r1 = i; break; }
            // Per-component stickiness: the component's sats remember
            // last epoch's root (eq34_sat_root); re-elect the station most
            // of them remember, if it is still in this component.  The
            // group-level eq34_datum_rx slot below remembers only the
            // largest component's r1, so without this vote small fragments
            // would re-elect by coverage every epoch, each change a full
            // fragment re-level.  Vote ties break by station name.
            if (r1 == static_cast<size_t>(-1)) {
                std::map<std::string, int> root_votes;
                for (const auto& s : comp_sat[root]) {
                    auto rt = eq34_sat_root.find(StateKeys::makeAmbiguityKey(s, grp_sig));
                    if (rt != eq34_sat_root.end()) ++root_votes[rt->second];
                }
                int best_v = 0; std::string best_name;
                for (const auto& [nm, v] : root_votes)
                    if (v > best_v || (v == best_v && nm < best_name)) {
                        best_v = v; best_name = nm;
                    }
                if (best_v > 0)
                    for (size_t i : rx_list)
                        if (stations[i].name == best_name) { r1 = i; break; }
            }
            if (r1 == static_cast<size_t>(-1)) {
                auto it = eq34_datum_rx.find(dr_key);
                if (it != eq34_datum_rx.end())
                    for (size_t i : rx_list)
                        if (stations[i].name == it->second) { r1 = i; break; }
            }
            if (r1 == static_cast<size_t>(-1)) {
                int best = -1;
                for (size_t i : rx_list) {
                    const int cv = cov(grp_sys, i);
                    if (cv > best
                        || (cv == best && stations[i].name < stations[r1].name)) {
                        best = cv; r1 = i;
                    }
                }
            }
            if (r1 == static_cast<size_t>(-1)) continue;   // empty (unreachable)

            if (rx_list.size() > best_comp) {
                best_comp = rx_list.size();
                best_datum_rx = stations[r1].name;
            }

            // r1's RPB pin: the receiver half of the gauge (δ_{r1,σ}=0).
            stations[r1].pinned_rpb_keys.insert(rpb_key);
            ++eq34_n_pins;
            eq34_gauge_dim += static_cast<int>(rx_list.size()
                            + comp_sat[root].size());   // n_c + m_c
            events.phase_datum.eq34_epoch_declared[dr_key] +=
                static_cast<int>(rx_list.size() + comp_sat[root].size());

            // Sticky spanning tree (two-queue BFS from r1).  The
            // incumbent queue drains completely before any new graph edge
            // is explored, so a surviving old subtree, even one detached
            // upstream, is re-attached through its own old edges (one new
            // edge per detached fragment) and is not re-wired vertex by
            // vertex: a tree-edge pin moves only when its arc died (or,
            // under slip-aware election, slipped).  One ambiguity pin per
            // tree edge; each attachment records (child, parent,
            // edge-changed) for the dirty walk below.
            //
            // recordEdge records one tree edge (r,s): pin ambiguity z^s_r
            // at station r.  Target = 0 on a first-sighting edge (unless
            // seed-round applies, below); on a re-pin of an already-lit
            // (sat,σ) (pin-to-round), the |·|-minimizing integer
            // λ·round(carried float/λ), so the emitted-bias frame step is
            // ≈ 0 cyc.  sat_is_child selects which endpoint the edge
            // attaches: the sat (parent edge → this_epoch_anchor) or the
            // receiver (parent edge → new_rx_parent).
            std::set<std::string> visited;
            std::deque<std::string> inc_q, new_q;
            // (child, parent, pinmove, known, frame_shiftable): pinmove =
            // this pin's exact displacement of its pinned float vs last
            // epoch's frame; known = false where the step is not computable
            // (re-pin without a carry; root handover, a common fractional
            // step that no integer transform can express);
            // frame_shiftable (INC-2) = this step came from the new host's
            // own state and may be S-transformed even with the global
            // carry-shift knob off (always false unless INC-2 is armed).
            std::vector<std::tuple<std::string, std::string, double, bool, bool>>
                order;
            auto recordEdge = [&](size_t ri, const std::string& sat,
                                  bool sat_is_child) {
                const std::string amb = StateKeys::makeAmbiguityKey(sat, grp_sig);
                // Slip-aware (Card 3/4): this arc is becoming a tree edge.  If it slipped
                // this epoch, the election could not avoid it (the component has no other
                // route to the vertex), and every cycle through it refloats.  Counted
                // separately so that "deseeded > 0" is not read as "no slipped arc ended
                // up in the tree".
                if (arcSlipped(ri, sat, grp_sig)) ++ctx.counters.eq34_slip_readmitted;
                // Gap re-pin metric (I2): this edge was retained across a gap
                // (its carry outlived the row absence) and is resuming now.
                // The incumbent seed made it a recognized edge, so the
                // pin-to-round below re-pins it to its pre-gap integer
                // (step ~0) instead of the first-sighting 0 a wholesale
                // replace would have used.  Counts these re-pins.
                if (eq34_extend_only
                    && eq34_retained_edges.count({static_cast<int>(ri), amb}))
                    ++eq34_gap_repin_total;
                // Pin target: 0 on first sighting; else λ·round(carry/λ)
                // at the (possibly new) edge station.  carry_val also
                // feeds the pinmove computation below.
                double target = 0.0;
                double carry_val = std::numeric_limits<double>::quiet_NaN();
                if (eq34_round && anchor_incumbent.count(amb)) {
                    auto lc = local_carry.find(std::make_tuple(
                        static_cast<int>(ri), sat, grp_sig));
                    if (lc != local_carry.end() && roundable) {
                        const double lam = grp_lambda;
                        if (std::isfinite(lam) && lam > 0.0) {
                            carry_val = lc->second.value_abs;
                            target = lam * std::round(carry_val / lam);
                        }
                    }
                }
                // Seed-round (docs/SPEC_eq34_seed_round.md) applies when the
                // carry-round above did not engage (first sighting; incumbent whose
                // carry is dead; or every epoch under carry_invariant, where
                // eq34_round is off by the Card-4 design).  The target would then be
                // the cold absolute 0, which puts the seeded phase−code offset into
                // the datum frame (km-scale on the synthetic fixture; SPEC §12.8).
                // Instead, round the value the state holds, so |pin innovation| ≤ λ/2
                // by construction.  When the state does not exist yet (cold start or
                // new arc; PASS B's pre-pass allocates it), defer the rounding to the
                // fold via pinned_amb_seed_lambda; the realized target flows back into
                // eq34_prev_target through the serial consume.  `known` is cleared
                // below for deferred pins.
                bool seed_deferred = false, seed_rounded = false;
                // The new host's pre-pin float (INC-2, SPEC §8.5).  Finite only when
                // the state exists and INC-2 is armed; on a re-host it is this pin's
                // exact frame-step baseline (the pin moves the float from here to
                // `target`, so Δb_s = −(target − seed_x) exactly).
                double seed_x = std::numeric_limits<double>::quiet_NaN();
                bool   frame_shiftable = false;
                auto ambStateValue = [&]() -> double {
                    const int sidx = findAmbiguity(stations[ri].params, amb);
                    if (sidx < 0) return std::numeric_limits<double>::quiet_NaN();
                    return stations[ri].params.slots[static_cast<std::size_t>(sidx)].x_lin;
                };
                if (eq34_seed_round && !std::isfinite(carry_val) && roundable) {
                    // Freeze after first realization (INC-1, SPEC §8.5): a frame is
                    // realized once.  Reuse this (station, amb)'s previously realized
                    // target unchanged (on the same host: pinmove 0, no step, no
                    // reref) and round only on a first realization.  Re-rounding
                    // every epoch ratchets the invariant carry (§13.7).
                    auto ptf = eq34_prev_target.find({static_cast<int>(ri), amb});
                    if (ptf != eq34_prev_target.end()) {
                        target = ptf->second;
                        seed_rounded = true;
                        ++ctx.counters.seed_round_frozen;
                        // A frozen target can still land on a re-hosted edge (the
                        // entry survived through the I2 retention or the fold
                        // feedback), and that step is equally computable, so read the
                        // pre-pin float here too (INC-2).  Only when armed, so with
                        // INC-2 off the freeze branch keeps its single map lookup.
                        if (eq34_seed_rehost) seed_x = ambStateValue();
                    } else {
                    const double lam = grp_lambda;
                    if (std::isfinite(lam) && lam > 0.0) {
                        const int sidx = findAmbiguity(stations[ri].params, amb);
                        if (sidx >= 0) {
                            const double x =
                                stations[ri].params.slots[static_cast<std::size_t>(sidx)].x_lin;
                            if (std::isfinite(x)) {
                                if (eq34_seed_rehost) seed_x = x;   // re-host step baseline (INC-2)
                                target = lam * std::round(x / lam);
                                seed_rounded = true;
                                ++ctx.counters.seed_round_pins;
                                const double y = std::abs(target - x);
                                if (y > ctx.counters.seed_round_max_abs_y_m)
                                    ctx.counters.seed_round_max_abs_y_m = y;
                            }
                        } else {
                            stations[ri].pinned_amb_seed_lambda[amb] = lam;
                            seed_deferred = true;
                        }
                    }
                    }   // end of the freeze else-arm (INC-1)
                }
                double pinmove = 0.0;
                bool known = true;
                bool edge_changed = false;
                if (sat_is_child) {
                    auto ai = anchor_incumbent.find(amb);
                    edge_changed = (ai != anchor_incumbent.end()
                                    && ai->second != stations[ri].name);
                    this_epoch_anchor[amb] = stations[ri].name;
                    // Root handover: the component frame steps by the
                    // datum receivers' fractional δ difference, which is
                    // not an integer and not computable here, so unknown.
                    auto rt = eq34_sat_root.find(amb);
                    if (rt != eq34_sat_root.end()
                        && rt->second != stations[r1].name) known = false;
                    new_sat_root[amb] = stations[r1].name;
                } else {
                    const std::string rxkey = stations[ri].name + rx_suffix;
                    auto rp = eq34_rx_parent.find(rxkey);
                    edge_changed = (rp != eq34_rx_parent.end()
                                    && rp->second != sat);
                    new_rx_parent[rxkey] = sat;
                }
                if (edge_changed) {
                    // Re-pin at a new station: the float there sat at
                    // carry_val and the pin drives it to target, an exact,
                    // known displacement iff the carry exists.
                    if (std::isfinite(carry_val)) pinmove = target - carry_val;
                    // No carry, but under seed-round (INC-2, SPEC §8.5) the
                    // station's own ambiguity state is the pre-pin value, and it
                    // is exact: it is the estimator's own number, not a leveling
                    // carry that can drift (the I1c mechanism that made carry_shift
                    // harmful in the field does not apply).  The frame step is
                    // therefore computable, and the edge stays shiftable even with
                    // the global carry-shift knob off.  That keeps the (sat,σ) out
                    // of eq34_reref, so its carried PB prior is folded
                    // (S-transformed) instead of marginalized for the epoch.
                    else if (eq34_seed_rehost && std::isfinite(seed_x)) {
                        pinmove = target - seed_x;
                        frame_shiftable = true;
                        ++ctx.counters.seed_round_rehost_framed;
                        const double st_abs = std::abs(pinmove);
                        if (st_abs > ctx.counters.seed_round_rehost_max_step_m)
                            ctx.counters.seed_round_rehost_max_step_m = st_abs;
                    } else {
                        known = false;
                        // Counted only when armed, so that with INC-2 off the
                        // run-end block stays byte-identical.
                        if (eq34_seed_rehost) ++ctx.counters.seed_round_rehost_cold;
                    }
                } else {
                    // Same station: its float was hard-pinned at last
                    // epoch's target, so the displacement is exactly the
                    // target difference (no carry noise involved).
                    auto pt = eq34_prev_target.find(
                        {static_cast<int>(ri), amb});
                    pinmove = target
                        - (pt != eq34_prev_target.end() ? pt->second : 0.0);
                }
                // Seed-round bookkeeping: a deferred pin's target is decided at
                // the fold, so no frame step is computable here (the serial
                // consume feeds the realized target back as next epoch's
                // baseline).  An election-side seed target that moved since last
                // epoch (the float crossed a half-integer, or a dropped station
                // lost last epoch's deferred feedback) is a frame re-realization,
                // not a transformable shift: it goes through the validated reref
                // hygiene, not the v2-shift walk.
                // INC-2 exempts the framed re-host: its step is an exactly
                // computed frame move, not a same-station target change, so it
                // takes the shift walk (and its own counter) instead of the reref
                // hygiene.
                if (seed_deferred) known = false;
                else if (seed_rounded && pinmove != 0.0 && !frame_shiftable) {
                    known = false;
                    ++ctx.counters.seed_round_target_steps;
                }
                new_prev_target[{static_cast<int>(ri), amb}] = target;
                stations[ri].pinned_amb_targets[amb] = target;
                ++eq34_n_pins;
                // eq34 reattach hygiene (docs/SPEC_eq34_reattach_hygiene.md): this
                // pin's host arc is (ri, amb) whichever endpoint the edge attaches.
                // Count the reattach (the sat-side host moved; NetworkSolPrep traces
                // this event as PHASE_DATUM/eq34_reattach) and, when the eligible
                // pass could not avoid a fresh host, give the pin fold an INC-3 σ
                // multiplier so the datum row is soft enough for the data to pull
                // the cold ambiguity instead of re-levelling the component onto its
                // code-seeded value.  Inert (no map entry, no counter) when the card
                // is off.
                if (hyg.active) {
                    if (edge_changed && sat_is_child) ++ctx.counters.hyg.reattaches;
                    const double sc = hyg.pinSigmaScale(ri, amb);
                    if (sc > 1.0) {
                        stations[ri].pinned_amb_sigma_scale[amb] = sc;
                        ++ctx.counters.hyg.fresh_pin_ramps;
                    }
                }
                order.emplace_back(sat_is_child ? sV(sat) : rV(ri),
                                   sat_is_child ? rV(ri) : sV(sat),
                                   pinmove, known, frame_shiftable);
            };
            auto attach = [&](const std::string& v) {
                visited.insert(v);
                inc_q.push_back(v);
                new_q.push_back(v);
            };
            attach(rV(r1));
            // eq34 reattach hygiene INC-2: a bridged satellite's gauge is realized on
            // the shared side, by a soft pseudo-obs row holding b_s at its last solved
            // level (networkInjectPinBridgePrior).  It enters the walk already
            // grounded: no parent edge, no ambiguity pin, and the walk may pass
            // through it to reach receivers.  The spanning structure is then a forest
            // rooted at {r1} ∪ {bridged sats}, and the rank arithmetic still closes:
            // 1 RPB pin + B bridge rows + (n_c + m_c − 1 − B) tree edges = n_c + m_c.
            // Bridge rows are counted as pins for that cross-check.
            std::vector<std::string> bridged_roots;
            if (hyg.active && !hyg.bridged.empty()) {
                for (const auto& s : comp_sat[root]) {
                    if (!hyg.isBridged(StateKeys::makeAmbiguityKey(s, grp_sig))) continue;
                    if (visited.count(sV(s))) continue;
                    attach(sV(s));
                    bridged_roots.push_back(sV(s));
                    ++eq34_n_pins;
                    // Audit: a bridge pin is realized on the shared side, so the
                    // station-side fold expectation is declared − bridged.
                    ++events.phase_datum.eq34_epoch_bridged[dr_key];
                }
            }
            // A new tree edge is grown only onto an arc whose ambiguity has converged
            // (age ≥ eq34_anchor_min_arc_ep; INC-1).  The walk runs twice: the
            // first pass admits eligible edges only, so a mature host wins over a
            // fresh one regardless of the I4/longevity rank order; if that leaves
            // vertices unreachable (their only connection to the component runs
            // through a fresh arc), the second pass admits everything and counts
            // each unavoidable cold pin.  The incumbent queue is not filtered:
            // keeping the incumbent is not a reattach, and blocking it would cause
            // the handover this card is meant to prevent.
            const std::size_t comp_vertices =
                rx_list.size() + comp_sat[root].size();
            bool allow_cold = !hyg.active || hyg.min_arc_ep <= 0;
            // Slip-aware (Card 3/4): a slipped arc is refused in the first pass on the
            // same terms as a cold host, and admitted in the second.  The refusal is
            // here and not only in the arcLife ranking because arcLife is read only
            // under the longevity election; relying on it would leave slip avoidance
            // inactive wherever longevity is off (its default).
            // Avoiding a slipped tree edge is a correctness preference, not a longevity
            // heuristic, so it has its own second-chance flag.  Without this refusal,
            // de-seeding an incumbent (above) would be worse than no action: the walk
            // would hand the edge straight back and pay a datum handover for it.
            bool allow_slipped = !eq34_slip_aware;
            auto newEdgeOk = [&](size_t ri, const std::string& sat) {
                if (!allow_slipped && arcSlipped(ri, sat, grp_sig)) return false;
                if (hyg.eligibleHost(ri, StateKeys::makeAmbiguityKey(sat, grp_sig))) return true;
                if (!allow_cold) return false;
                ++ctx.counters.hyg.cold_fallback_pins;
                return true;
            };
            for (int pass = 0; pass < 2; ++pass) {
                if (pass == 1) {
                    // Everything reachable through eligible edges is in; anything
                    // left needs the cold fallback.  `visited` is an ordered set, so
                    // the rebuilt frontier is deterministic.  Both refusals share the
                    // pass: a vertex still unreached may be behind a cold host, a
                    // slipped arc, or both, and there is no third pass to separate them.
                    if ((allow_cold && allow_slipped) || visited.size() >= comp_vertices)
                        break;
                    allow_cold = true;
                    allow_slipped = true;
                    for (const auto& v : visited) new_q.push_back(v);
                }
                while (!inc_q.empty() || !new_q.empty()) {
                if (!inc_q.empty()) {
                    const std::string v = inc_q.front(); inc_q.pop_front();
                    auto ia = inc_adj.find(v);
                    if (ia == inc_adj.end()) continue;
                    for (const auto& u : ia->second) {
                        if (visited.count(u)) continue;
                        if (isSatVertex(u))
                            recordEdge(static_cast<size_t>(
                                           std::stoul(v.substr(1))),
                                       u.substr(1), /*sat_is_child=*/true);
                        else
                            recordEdge(static_cast<size_t>(
                                           std::stoul(u.substr(1))),
                                       v.substr(1), /*sat_is_child=*/false);
                        attach(u);
                    }
                } else {
                    const std::string v = new_q.front(); new_q.pop_front();
                    if (!isSatVertex(v)) {
                        const size_t ri =
                            static_cast<size_t>(std::stoul(v.substr(1)));
                        std::vector<std::string> ss = arcs[ri];
                        // Longevity (I4): attach this receiver's
                        // longest-lived unvisited sats first (rising or
                        // high-elevation), so the new edge is picked to
                        // outlive the epoch.  Off: legacy sat-name order
                        // (byte-identical).
                        if (eq34_longevity)
                            std::sort(ss.begin(), ss.end(),
                                      [&](const std::string& a, const std::string& b) {
                                          const double la = arcLife(ri, a),
                                                       lb = arcLife(ri, b);
                                          if (la != lb) return la > lb;
                                          return a < b;   // deterministic tie-break
                                      });
                        else
                            std::sort(ss.begin(), ss.end());
                        for (const auto& s : ss) {
                            if (visited.count(sV(s))) continue;
                            if (!newEdgeOk(ri, s)) continue;   // pass 1 refuses a fresh host or slipped arc (INC-1)
                            recordEdge(ri, s, /*sat_is_child=*/true);
                            attach(sV(s));
                        }
                    } else {
                        const std::string s = v.substr(1);
                        std::vector<size_t> rr = satrx[s];
                        // Longevity (I4): attach this sat through its most
                        // durable unvisited tracker first: highest
                        // per-constellation coverage (the robust receiver,
                        // spec D2 step 3), then the arc's own longevity at
                        // that station.
                        // Off: legacy station-index order (byte-identical).
                        if (eq34_longevity)
                            std::sort(rr.begin(), rr.end(),
                                      [&](size_t a, size_t b) {
                                          const int ca = cov(grp_sys, a),
                                                    cb = cov(grp_sys, b);
                                          if (ca != cb) return ca > cb;
                                          const double la = arcLife(a, s),
                                                       lb = arcLife(b, s);
                                          if (la != lb) return la > lb;
                                          return a < b;   // deterministic tie-break
                                      });
                        else
                            std::sort(rr.begin(), rr.end());
                        for (size_t ri : rr) {
                            if (visited.count(rV(ri))) continue;
                            if (!newEdgeOk(ri, s)) continue;   // pass 1 refuses a fresh host or slipped arc (INC-1)
                            recordEdge(ri, s, /*sat_is_child=*/false);
                            attach(rV(ri));
                        }
                    }
                }
                }
            }
            // Shift walk: the carry S-transformation (spec D4 "v2 =
            // SHIFT", realized at election, where the step is known, so
            // no emit-site plumbing is needed).  A pin displacement
            // propagates down the chain with alternating sign:
            //   Δb_s = −Δδ_parent − pinmove(edge)
            //   Δδ_r = −Δb_parent − pinmove(edge)
            // so the whole subtree's frame move is exact and every
            // carried quantity can be transformed into the new basis
            // (variances untouched, no information lost) instead of
            // erased.  Erase/skip (eq34_reref) remains only where the
            // step is not transformed: a re-pin with no carry, a root
            // handover (common fractional), and, with the shift off,
            // any nonzero step (see the loop).  `order` is in attachment
            // order, parents strictly first, so one forward pass works.
            std::map<std::string, double> vshift;
            std::map<std::string, bool>   vknown;
            vshift[rV(r1)] = 0.0;
            vknown[rV(r1)] = true;
            // A bridged satellite (INC-2) is a further root whose frame does not move
            // (the bridge row holds b_s at its previous value), so it seeds the walk
            // with a known zero shift.  The subtree below it therefore keeps its
            // carries instead of being re-referenced (no eq34_reref entry, no
            // local-carry erase); this is the purpose of the bridge.
            for (const auto& v : bridged_roots) {
                vshift[v] = 0.0;
                vknown[v] = true;
            }
            for (const auto& [v, p, pinmove, known, shiftable] : order) {
                // Shift off (default): any nonzero pin displacement is
                // treated as unknown, so the erase/skip hygiene handles it
                // (the validated B4/B7-class behavior).  Shift on: exact
                // transforms flow to the apply block below.  INC-2 adds a
                // third case for one edge class only, a seed-round re-host
                // whose step came from the new host's own state, and it
                // composes with the walk unchanged: the nonzero vshift it
                // seeds propagates through the (pinmove == 0) frozen edges
                // below it as it would in a shift-on run.
                const bool   k = known && vknown[p]
                              && (eq34_shift_on || pinmove == 0.0 || shiftable);
                const double s = k ? (-vshift[p] - pinmove) : 0.0;
                vshift[v] = s;
                vknown[v] = k;
                if (isSatVertex(v)) {
                    const std::string sat = v.substr(1);
                    if (!k)          eq34_reref.insert({sat, grp_sig});
                    else if (s != 0.0) shift_sat[{sat, grp_sig}] = s;
                } else {
                    const int idx =
                        static_cast<int>(std::stoul(v.substr(1)));
                    if (!k) {
                        // Unknown frame step: the carried δ̂_{r,σ}
                        // belongs to an unrecoverable retired frame.
                        // Card PRM phase 3a: counted only when an entry was erased.
                        if (rpb_carry.erase({idx, rpb_key}) != 0)
                            prmRespond(ctx.counters.prm_resp, ResponseSite::RpbEq34Erase);
                    } else if (s != 0.0) {
                        shift_rxg[std::make_tuple(idx, rinexLetter(grp_sys),
                                                  grp_sig)] = s;
                        shift_rpb[{idx, rpb_key}] = s;
                    }
                }
            }
        }
        if (!best_datum_rx.empty()) eq34_datum_rx[dr_key] = best_datum_rx;
    }
    // Rank cross-check (D3): recorded pins == Σ (n_c + m_c).  A mismatch
    // means a component was mis-pinned before the W5 gate ever runs.
    if (eq34_n_pins != eq34_gauge_dim) {
        ++eq34_mismatch_epochs;
        log->warn("Network[eq34]: pin/gauge mismatch — recorded {} pins vs "
                  "gauge dimension {} (Σ n_c+m_c over components); the W5 "
                  "null-space gate will catch an under/over-constrained datum.",
                  eq34_n_pins, eq34_gauge_dim);
    } else
        log->debug("Network[eq34]: chain datum — {} pins == gauge dim {} "
                   "(1 RPB + tree edges per component).",
                   eq34_n_pins, eq34_gauge_dim);
    // Carry hygiene (D4): erase the phase-leveling local carries for any
    // re-referenced (sat,σ) at every station, before PASS B consumes the
    // carry.  The b_s frame stepped by an amount the shift walk did not
    // transform, so the carried floats are stale.  They refloat next epoch
    // (safe: the realized wire step is usually 0 under pin-to-round, and
    // erasing an already-integer carry costs one epoch of continuity).
    if (!eq34_reref.empty()) {
        eq34_reref_total += static_cast<long long>(eq34_reref.size());
        // The first post-resume epoch's share of that total, the quantity the
        // datum-continuity card is graded on (RS-3, SPEC_event_harness §21.7).
        // Measure-only; the latch is cleared at the emit site, so a withheld first
        // epoch folds into the window.
        if (ctx.carry.resume_datum_first_ep)
            ctx.counters.n_resume_datum_first_reref +=
                static_cast<long long>(eq34_reref.size());
        int n_erased = 0;
        for (auto it = local_carry.begin(); it != local_carry.end();) {
            const auto& key = it->first;   // (station idx, sat, signal)
            if (eq34_reref.count({std::get<1>(key), std::get<2>(key)})) {
                it = local_carry.erase(it);
                ++n_erased;
                ++ctx.counters.n_cr_eq34_reref;   // carry-retirement census: frame step
                prmRespond(ctx.counters.prm_resp, ResponseSite::AmbEq34Erase);   // card PRM phase 3a
            } else {
                ++it;
            }
        }
        eq34_erase_total += n_erased;
        if (n_erased > 0)
            log->debug("Network[eq34]: {} local ambiguity carry(ies) erased for "
                       "{} re-referenced (sat,σ) — refloat next epoch.",
                       n_erased, eq34_reref.size());
    }
    // Carry S-transformation apply: shift every carried quantity into
    // this epoch's frame (Δz = −Δb_s − Δδ_r on the local ambiguity
    // carries; Δδ_r on the RPB carries; Δb_s on the shared PB carried
    // priors).  Variances untouched: this is an exact basis change,
    // not a refloat.  Runs before PASS B consumes any carry.
    //
    // Coupling references move with the carries (docs/record/SPEC_card1_coupling_carry.md
    // §9): D4 shifts `lc.value_abs` below and also every coupling `s_prev` on a
    // shifted PB column (SPEC_card1_coupling_carry §14).  A Card-1 coupling row's RHS is
    // y = (value_abs − x_lin) + Σ_j M_j·ŝ_prev,j , and `CoupledShared::s_prev` and
    // `CarryPrior::value` hold the same number for the same identity (both are
    // `x_s(j)` at harvest: the NetworkRunContext.cpp s_prev assignment and the
    // prev_carry stash).  For a gauge-invariant row the two moves cancel under a
    // known frame step; shifting one reference without the other injects the frame
    // step as row bias.  The same rule holds at Relevel.cpp's Card-6 eph
    // cutover: the row's functional u = r + Mᵀs is frame-consistent only if all
    // carried references move together.
    //
    // The coupling walk sits outside the per-carry `d != 0` guard, because a carry
    // whose own (sat,σ) did not move can still hold coupling terms on other
    // satellites' shifted columns.  Only `shift_sat` participates: SharedParamKind
    // spans satellite-side + SH columns, so the receiver-side maps
    // (`shift_rxg`/`shift_rpb`) have no coupling image.  The D4 erase above does not
    // cover these keys: the erase set (`eq34_reref`) and the shift set (`shift_sat`)
    // are mutually exclusive by construction at the population site, so the shifted
    // keys are exactly those whose carries survive.  With coupling off the stashes
    // are empty and the walk leaves the output byte-identical.
    // The walk is the traversal of carried references (card PRM phase 2): the ambiguities,
    // the receiver phase biases and the satellite phase biases, then the s_prev of the
    // phase-bias coupling terms in the ambiguity, receiver phase-bias and wet-delay carries.
    if (!shift_sat.empty() || !shift_rxg.empty()) {
        CarrySiteCounts prm_cc;
        long long n_shifted = 0, n_cpl = 0;
        station_maps.store();   // shim, not in the frozen source
        eq34ShiftCarry(ctx.carry, ctx.entities, shift_sat, shift_rxg, shift_rpb, n_shifted, n_cpl, &prm_cc,
                       ctx.knobs.rebase_complete);
        station_maps.load();    // shim
        if (!shift_sat.empty()) eq34_cpl_sprev_total += n_cpl;
        eq34_shift_total += n_shifted;
        // Card PRM phase 3b step 2: the held emissions of the shifted families, left in the old
        // frame (PbHold is exempt from the shift).  Measure-only.
        net::forEach(ctx.entities.sat_signals, &net::SatSignalState::pb_hold,   // N4d shim
                     [&](const SatSignalId& id, const net::PbHoldKey&) {
            const auto sh = shift_sat.find({net::satKey(id.sat), net::signalKey(id.signal)});
            if (sh != shift_sat.end() && sh->second != 0.0)
                ++ctx.counters.prm_pbhold_unmoved_at_shift;
        });
        ++ctx.counters.prm_ref_calls[static_cast<int>(CarryMechanism::Eq34Shift)];
        carryTallyMoved(ctx.counters.prm_ref_moved, CarryMechanism::Eq34Shift, prm_cc);
    }
    // Sticky baselines for next epoch: this epoch's tree becomes the
    // incumbent forest (sat parents + receiver parents, replaced
    // wholesale so the pair of maps always describes one tree), each
    // sat remembers its component root for the r1-handover check, and
    // each pin remembers its target for the same-station pinmove.
    // anchor_incumbent doubles as the was-lit gate for pin-to-round
    // (every tree sat has exactly one parent edge).
    //
    // I2 (de Jonge §3.5 extend-only): before the wholesale swap, merge
    // back the identity of any tree edge that was not seen this epoch but
    // whose phase-leveling memory (local_carry) is still alive: its
    // sat-side parent (this_epoch_anchor), receiver-side parent
    // (new_rx_parent), component root (new_sat_root) and pinned integer
    // (new_prev_target).  A momentary row gap then does not count as a
    // dead arc.  The edge sits inert in the incumbent maps (never seeded,
    // because the seed admits live arcs only, so the spanning-forest
    // invariant holds), and in the epoch its arc resumes it is a
    // recognized incumbent whose pin-to-round re-pins to the same integer
    // (emitted-bias step ≈ 0) instead of re-leveling from a first-sighting
    // 0.  local_carry liveness serves as the age stamp: it is gap-pruned at
    // phase_leveling_max_gap_s, and a genuine reroute or handover erases
    // it, so an edge past that horizon (or re-referenced) is dropped and
    // refloats as a first sighting, by which point the peer carries are
    // gone too.  Keys are receiver-indexed pins {receiver idx,
    // "sat_signal"}; the two parent maps hold each edge in one direction.
    if (eq34_extend_only) {
        std::map<std::string, size_t> gname2idx;
        for (size_t i = 0; i < stations.size(); ++i)
            gname2idx[stations[i].name] = i;
        auto carryAlive = [&](size_t idx, const std::string& sat,
                              const std::string& sig) -> bool {
            return local_carry.count(std::make_tuple(
                static_cast<int>(idx), sat, sig)) != 0;
        };
        eq34_retained_edges.clear();
        // Sat-side parents (amb → parent station) + their component roots.
        for (const auto& [amb, sta] : anchor_incumbent) {
            if (this_epoch_anchor.count(amb)) continue;    // re-seen live
            const auto a = StateKeys::parseAmbiguityKey(amb);
            if (!a) continue;
            auto gi = gname2idx.find(sta);
            if (gi == gname2idx.end()
                || !carryAlive(gi->second, a->satellite, a->signal)) continue;  // dead ⇒ drop
            this_epoch_anchor.emplace(amb, sta);
            eq34_retained_edges.emplace(static_cast<int>(gi->second), amb);
            auto sr = eq34_sat_root.find(amb);
            if (sr != eq34_sat_root.end())
                new_sat_root.emplace(amb, sr->second);
        }
        // Receiver-side parents ("<name>|<c>|<σ>" → sat).
        for (const auto& [rxkey, sat] : eq34_rx_parent) {
            if (new_rx_parent.count(rxkey)) continue;
            const auto p2 = rxkey.rfind('|');
            if (p2 == std::string::npos || p2 == 0) continue;
            const auto p1 = rxkey.rfind('|', p2 - 1);
            if (p1 == std::string::npos) continue;
            const std::string name = rxkey.substr(0, p1);
            const std::string sig  = rxkey.substr(p2 + 1);
            auto gi = gname2idx.find(name);
            if (gi == gname2idx.end()
                || !carryAlive(gi->second, sat, sig)) continue;
            new_rx_parent.emplace(rxkey, sat);
            eq34_retained_edges.emplace(static_cast<int>(gi->second),
                                        StateKeys::makeAmbiguityKey(sat, sig));
        }
        // Pinned integers ({receiver idx, "sat_signal"} → target).
        for (const auto& [k, tgt] : eq34_prev_target) {
            if (new_prev_target.count(k)) continue;
            const auto a = StateKeys::parseAmbiguityKey(k.second);
            if (!a) continue;
            if (!carryAlive(static_cast<size_t>(k.first), a->satellite, a->signal)) continue;
            new_prev_target.emplace(k, tgt);
        }
    }
    anchor_incumbent = this_epoch_anchor;
    eq34_rx_parent   = std::move(new_rx_parent);
    eq34_sat_root    = std::move(new_sat_root);
    eq34_prev_target = std::move(new_prev_target);
    // Snapshot this epoch's arc elevations (I4) so next epoch's arcLife
    // can tell a rising arc from a setting one.  Rebuilt wholesale (a
    // pruned arc drops out); skipped when the longevity election is
    // off, so the map stays empty on the B9 baseline.
    if (eq34_longevity) {
        eq34_prev_el.clear();
        for (size_t i = 0; i < stations.size(); ++i) {
            if (!present[i]) continue;
            for (const auto& [sat, el] : sat_el[i])
                eq34_prev_el[{i, sat}] = el;
        }
    }
}
// ---- END FROZEN ----
}  // namespace frozen_eq34

/// The knobs of one chain lineage; the frozen and the live election read the same loaded config.
struct ChainKnobs {
    bool        longevity{false};
    bool        slip_aware{false};
    bool        extend_only{false};
    bool        carry_shift{false};
    bool        pin_round{true};
    std::string preferred;   ///< network.phase_datum_eq34_receiver ("" = none).
    std::string family{"signal"};   ///< network.phase_datum_eq34_family ("signal" or "pair").
    /// network.phase_datum_eq34_family_pairs ("<constellation>:<signal>/<signal>" entries; empty: off).
    std::vector<std::string> family_pairs;
    bool        trace_chain{false}; ///< network.trace_chain_datum (the frame observatory records the tree).
    /// network.phase_datum_eq34_event_rows.  The rows are written for the float vehicle, so a config
    /// that names one is loaded on it.
    std::vector<std::string> rows;
    bool        float_vehicle{false};   ///< Load on the float vehicle with no row armed (the control of an armed twin).
};

/// Load a network config on the chain datum with the given knobs, through the production loader.
std::unique_ptr<GnssConfig> loadChainConfig(LogManager& lm, const ChainKnobs& k, int tag) {
    const auto b = [](bool v) { return std::string(v ? "true" : "false"); };
    std::string float_vehicle;   // the vehicle the event rows are written for, and its prerequisites
    if (k.float_vehicle || !k.rows.empty())
        float_vehicle = "    \"phase_leveling\": true,\n    \"shared_carry_full_cov\": true,\n"
                        "    \"carry_conditional_coupling\": true,\n    \"ambiguity_vehicle\": \"float_kf\",\n";
    std::string family_pairs;
    if (!k.family_pairs.empty()) {
        family_pairs = "    \"phase_datum_eq34_family_pairs\": [";
        for (std::size_t i = 0; i < k.family_pairs.size(); ++i)
            family_pairs += (i ? ", \"" : "\"") + k.family_pairs[i] + "\"";
        family_pairs += "],\n";
    }
    std::string rows;
    if (!k.rows.empty()) {
        rows = "    \"phase_datum_eq34_event_rows\": [";
        for (std::size_t i = 0; i < k.rows.size(); ++i) rows += (i ? ", \"" : "\"") + k.rows[i] + "\"";
        rows += "],\n";
    }
    const std::string json = std::string("{\n")
        + "  \"processing\": { \"mode\": \"ppp-rtk-network\", \"active_systems\": [ \"GPS\" ],\n"
        + "                  \"signal_priorities\": { \"GPS\": \"WC\" } },\n"
        + "  \"network\": {\n"
        + "    \"clock_datum_station\": \"AAAA\",\n"
        + float_vehicle + rows
        + "    \"phase_datum_eq34\": true,\n"
        + "    \"phase_datum_eq34_longevity_election\": " + b(k.longevity) + ",\n"
        + "    \"phase_datum_eq34_slip_aware_election\": " + b(k.slip_aware) + ",\n"
        + "    \"phase_datum_eq34_extend_only\": " + b(k.extend_only) + ",\n"
        + "    \"phase_datum_eq34_carry_shift\": " + b(k.carry_shift) + ",\n"
        + "    \"phase_datum_eq34_pin_round\": " + b(k.pin_round) + ",\n"
        + "    \"phase_datum_eq34_receiver\": \"" + k.preferred + "\",\n"
        + "    \"phase_datum_eq34_family\": \"" + k.family + "\",\n"
        + family_pairs
        + "    \"trace_chain_datum\": " + b(k.trace_chain) + ",\n"
        + "    \"stations\": [\n"
        + "      { \"name\": \"AAAA\", \"position_ecef\": [ -2493304.99, -4655214.79, 3565497.67 ] },\n"
        + "      { \"name\": \"BBBB\", \"position_ecef\": [ -2281621.75, -1453585.08, 5756964.89 ] }\n"
        + "    ]\n"
        + "  }\n"
        + "}\n";
    const std::filesystem::path p =
        gnss_test::tempDir() / ("agt4_chain_oracle_" + std::to_string(tag) + ".json");
    {
        std::ofstream f(p);
        f << json;
    }
    auto cfg = std::make_unique<GnssConfig>();
    const bool ok = cfg->loadFromJson(p, lm);
    std::error_code ec;
    std::filesystem::remove(p, ec);
    if (!ok) return nullptr;
    return cfg;
}

/// The signals of the chain groups: GPS on two signals (the second not at every arc), Galileo on one.
const std::vector<std::pair<char, std::string>> kChainSignals{{'G', "L1C"}, {'G', "L2W"}, {'E', "L1C"}};

/// How a lineage's epochs give the two GPS bands to the arcs.
enum class ChainBands {
    Mixed,     ///< L2W is missing on about 15 % of the arcs; every other draw is independent per band (the AGT-4 case).
    Mirrored,  ///< Every GPS arc carries both bands; its slip, age and gating draws are one per arc, copied to both.
    BandOnly,  ///< Band-only arcs, satellites (for stretches) and stations, and an island whose arcs one band alone carries.
    /// GPS as in Mirrored; Galileo in two tracking modes, each station tracking one (L1C and L5Q, or L1X and
    /// L5X), both bands of an arc with one draw of slip, age and gating.
    TwoModes,
    /// TwoModes with band-only Galileo arcs: a fifth of the stations track band 1 of their mode alone, and an
    /// arc loses its E5a signal on about 15 % of the draws.
    TwoModesBandOnly,
};

/// The signals of the two-mode lineages' groups.
const std::vector<std::pair<char, std::string>> kTwoModeSignals{{'G', "L1C"}, {'G', "L2W"}, {'E', "L1C"},
                                                               {'E', "L5Q"}, {'E', "L1X"}, {'E', "L5X"}};

/// True for the two-mode lineages.
bool twoModes(ChainBands mode) { return mode == ChainBands::TwoModes || mode == ChainBands::TwoModesBandOnly; }

/// A lineage's roster and its sky: each station sees the satellites of its region, and the regions
/// overlap or not (one component or several per group).
struct ChainWorld {
    std::vector<std::string>           names;    ///< Roster index -> station name.
    std::vector<int>                   region;   ///< Roster index -> region.
    std::vector<std::set<std::string>> sky;      ///< Region -> satellites in view (they rise and set).
    std::vector<std::string>           pool;     ///< Every satellite the lineage can see.
    // Band-only lineages (ChainBands::BandOnly); empty otherwise.
    std::vector<char>                  sta_band; ///< Roster index -> 0 both bands, 1 L1C only, 2 L2W only.
    std::map<std::string, int>         sat_band; ///< GPS satellite -> its bands now (0 both, 1 L1C only, 2 L2W only).
    std::map<std::string, int>         sat_left; ///< ... epochs left in its current one-band stretch.
    std::set<int>                      island_sta;  ///< An island: stations that see only the island's satellites ...
    std::set<std::string>              island_sat;  ///< ... which only they see, ...
    int                                island_band{0};  ///< ... on one band alone (1 L1C, 2 L2W; 0: no island).
    std::vector<char>                  sta_emode;   ///< Two-mode lineages: roster index -> Galileo mode (0: L1C and L5Q, 1: L1X and L5X).
};

ChainWorld randomChainWorld(std::mt19937& rng, ChainBands mode = ChainBands::Mixed) {
    ChainWorld w;
    const int n_sta = uniform(rng, 3, 28);
    std::set<std::string> used;
    while (static_cast<int>(w.names.size()) < n_sta) {
        std::string nm;
        for (int c = 0; c < 4; ++c) nm += static_cast<char>('A' + uniform(rng, 0, 25));
        if (used.insert(nm).second) w.names.push_back(nm);
    }
    const int n_regions = uniform(rng, 1, 3);
    for (int i = 0; i < n_sta; ++i) w.region.push_back(uniform(rng, 0, n_regions - 1));
    for (int prn : randomLabels(rng, uniform(rng, 4, 16), 32)) w.pool.push_back(satName('G', prn + 1));
    for (int prn : randomLabels(rng, uniform(rng, 0, 8), 36)) w.pool.push_back(satName('E', prn + 1));
    w.sky.assign(static_cast<std::size_t>(n_regions), {});
    for (auto& sky : w.sky)
        for (const std::string& s : w.pool)
            if (chance(rng, 0.5)) sky.insert(s);
    if (twoModes(mode)) {
        // Galileo in two tracking modes: every station tracks one, and both modes are present; the pool holds at
        // least four Galileo satellites, each in half the skies.
        w.sta_emode.assign(static_cast<std::size_t>(n_sta), 0);
        for (char& m : w.sta_emode) m = chance(rng, 0.5) ? 1 : 0;
        w.sta_emode[0] = 0;
        w.sta_emode[1] = 1;
        if (mode == ChainBands::TwoModesBandOnly) {   // a fifth of the stations track band 1 of their mode alone
            w.sta_band.assign(static_cast<std::size_t>(n_sta), 0);
            for (std::size_t s = 2; s < w.sta_band.size(); ++s) w.sta_band[s] = chance(rng, 0.2) ? 1 : 0;
        }
        int n_gal = 0;
        for (const std::string& s : w.pool) n_gal += s[0] == 'E' ? 1 : 0;
        for (int prn = 1; n_gal < 4 && prn <= 36; ++prn) {
            const std::string s = satName('E', prn);
            if (std::find(w.pool.begin(), w.pool.end(), s) != w.pool.end()) continue;
            w.pool.push_back(s);
            ++n_gal;
            for (auto& sky : w.sky)
                if (chance(rng, 0.5)) sky.insert(s);
        }
        return w;
    }
    if (mode != ChainBands::BandOnly) return w;
    // Band-only lineages: some stations track one band alone, and a part of the lineages has an
    // island, a few stations whose satellites nobody else sees and whose arcs only one band carries
    // (a component of that band's graph with no vertex in any pair tree).
    w.sta_band.assign(static_cast<std::size_t>(n_sta), 0);
    for (char& band : w.sta_band) {
        const double u = gnss_test::uniform_real_distribution<double>(0.0, 1.0)(rng);
        band = static_cast<char>(u < 0.2 ? 1 : (u < 0.3 ? 2 : 0));
    }
    std::vector<std::string> gps;
    for (const std::string& s : w.pool)
        if (s[0] == 'G') gps.push_back(s);
    if (n_sta >= 3 && gps.size() >= 3 && chance(rng, 0.6)) {
        const int n_island = uniform(rng, 1, std::min(3, n_sta - 1));
        while (static_cast<int>(w.island_sta.size()) < n_island) w.island_sta.insert(uniform(rng, 0, n_sta - 1));
        const int m_island = uniform(rng, 2, std::min(4, static_cast<int>(gps.size())));
        while (static_cast<int>(w.island_sat.size()) < m_island)
            w.island_sat.insert(gps[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(gps.size()) - 1))]);
        w.island_band = chance(rng, 0.5) ? 1 : 2;
    }
    return w;
}

/// One epoch's election inputs.  AnchorHygiene::age is pointed at @ref age by the caller.
struct ChainEpoch {
    std::vector<bool>                          present;
    PhaseDatumCandidates                       cnd;
    std::set<std::pair<int, std::string>>      slipped;
    std::map<std::pair<int, std::string>, int> age;
    net::ArcTable                              age_arcs;   ///< @ref age as the arc table (N4f1)
    AnchorHygiene                              hyg;
};

/// Advance the sky one epoch (a few satellites set, a few rise) and draw the epoch's census.
/// @p mode gives the arcs their bands (ChainBands); the default draws the AGT-4 case.
ChainEpoch nextChainEpoch(std::mt19937& rng, ChainWorld& w, const AnchorHygiene& hyg_shape,
                          ChainBands mode = ChainBands::Mixed) {
    for (auto& sky : w.sky)
        for (const std::string& s : w.pool) {
            if (sky.count(s) ? chance(rng, 0.06) : chance(rng, 0.06)) {
                if (sky.count(s)) sky.erase(s);
                else              sky.insert(s);
            }
        }
    if (mode == ChainBands::BandOnly)   // a GPS satellite goes one-band at every station for a stretch
        for (const std::string& s : w.pool) {
            if (s[0] != 'G') continue;
            int& left = w.sat_left[s];
            if (left > 0) {
                if (--left == 0) w.sat_band[s] = 0;
            } else if (chance(rng, 0.04)) {
                left = uniform(rng, 3, 14);
                w.sat_band[s] = chance(rng, 0.7) ? 1 : 2;
            }
        }
    ChainEpoch e;
    const std::size_t n = w.names.size();
    e.present.assign(n, true);
    e.cnd.sat_el.resize(n);
    e.cnd.usable_keys.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        e.present[i] = chance(rng, 0.92);
        e.cnd.cover['G'][i] = uniform(rng, 1, 4);   // few values: coverage ties
        e.cnd.cover['E'][i] = uniform(rng, 1, 4);
        const bool on_island = mode == ChainBands::BandOnly && w.island_band != 0
                            && w.island_sta.count(static_cast<int>(i)) != 0;
        const std::set<std::string>& seen = on_island ? w.island_sat : w.sky[static_cast<std::size_t>(w.region[i])];
        for (const std::string& s : seen) {
            if (mode == ChainBands::BandOnly && w.island_band != 0 && !on_island && w.island_sat.count(s))
                continue;   // nobody but the island sees its satellites
            if (!chance(rng, 0.85)) continue;   // a station-local dropout
            e.cnd.sat_el[i][s] = 10.0 * uniform(rng, 1, 6);   // few values: longevity ties
            if (mode == ChainBands::Mixed) {
                for (const auto& [cons, sig] : kChainSignals) {
                    if (s[0] != cons || (sig == "L2W" && !chance(rng, 0.85))) continue;
                    const std::string amb = StateKeys::makeAmbiguityKey(s, sig);
                    e.cnd.usable_keys[i][amb] = StateKeys::makeSatPhaseBiasKey(s, sig);
                    if (chance(rng, 0.08)) e.slipped.insert({static_cast<int>(i), amb});
                    e.age[{static_cast<int>(i), amb}] = uniform(rng, 0, 6);
                }
                continue;
            }
            const auto addArc = [&](const std::string& sig, bool slip, int age) {
                const std::string amb = StateKeys::makeAmbiguityKey(s, sig);
                e.cnd.usable_keys[i][amb] = StateKeys::makeSatPhaseBiasKey(s, sig);
                if (slip) e.slipped.insert({static_cast<int>(i), amb});
                e.age[{static_cast<int>(i), amb}] = age;
            };
            if (s[0] == 'E' && twoModes(mode)) {   // the station's mode: both bands, one draw of slip and age
                const bool slip = chance(rng, 0.08);
                const int age = uniform(rng, 0, 6);
                const bool combined = w.sta_emode[i] == 1;
                addArc(combined ? "L1X" : "L1C", slip, age);
                if (mode == ChainBands::TwoModes || (w.sta_band[i] != 1 && chance(rng, 0.85)))
                    addArc(combined ? "L5X" : "L5Q", slip, age);
                continue;
            }
            if (s[0] == 'E') {   // Galileo carries one signal
                const bool slip = chance(rng, 0.08);
                addArc("L1C", slip, uniform(rng, 0, 6));
                continue;
            }
            if (mode == ChainBands::Mirrored || twoModes(mode)) {   // both bands, one draw of slip and age for the two
                const bool slip = chance(rng, 0.08);
                const int age = uniform(rng, 0, 6);
                addArc("L1C", slip, age);
                addArc("L2W", slip, age);
                continue;
            }
            // BandOnly: the bands the arc carries follow its station, its satellite's stretch and
            // the island; an unrestricted arc loses L2W on about 15 % and L1C on about 8 %.
            bool l1 = true, l2 = true;
            if (on_island) {
                l1 = w.island_band == 1;
                l2 = w.island_band == 2;
            } else {
                const int sb = w.sat_band[s];
                if (w.sta_band[i] == 1 || sb == 1) l2 = false;
                if (w.sta_band[i] == 2 || sb == 2) l1 = false;
                if (l1 && l2) {
                    if (!chance(rng, 0.85)) l2 = false;
                    else if (chance(rng, 0.1)) l1 = false;
                }
            }
            if (l1) {
                const bool slip = chance(rng, 0.08);
                addArc("L1C", slip, uniform(rng, 0, 6));
            }
            if (l2) {
                const bool slip = chance(rng, 0.08);
                addArc("L2W", slip, uniform(rng, 0, 6));
            }
        }
        if (!e.present[i]) continue;
        if (mode == ChainBands::Mirrored || twoModes(mode)) {
            // The gate keeps or drops an arc whole: one draw per satellite for both of its bands.
            std::map<std::string, bool> kept;
            for (const auto& [amb, pbkey] : e.cnd.usable_keys[i]) {
                const std::string sat = amb.substr(0, amb.find('_'));
                auto it = kept.find(sat);
                if (it == kept.end()) it = kept.emplace(sat, !chance(rng, 0.03)).first;
                if (it->second) e.cnd.union_keys[amb] = pbkey;
            }
        } else {
            for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
                if (!chance(rng, 0.03)) e.cnd.union_keys[amb] = pbkey;   // a few keys gated out
        }
    }
    e.hyg = hyg_shape;
    if (e.hyg.active)
        for (const auto& [amb, pbkey] : e.cnd.union_keys)
            if (chance(rng, 0.08)) e.hyg.bridged.insert(amb);
    return e;
}

/// The same random edit applied to both run contexts: carried values, last pin targets, roots,
/// incumbents and parents that the previous epochs did not leave behind, so that every field of
/// the order tuple (pin displacement, known, root handover, re-host) and every carry the shift
/// walk and the D4 erase touch is exercised.  Keys are drawn from @p a; @p b must equal @p a (the
/// same context may be given twice: every edit is a put or a drop).
///
/// @p mirror_gps gives the two GPS bands the same structure: the L1C key draws for both and the
/// L2W key follows, so the incumbents, roots, parents, remembered datum receiver and the presence
/// of a leveling carry (which the extend-only merge reads) agree between the bands, and only the
/// carried values differ.  Off, every key draws for itself and the draws are the AGT-4 case's.
/// @p mirror_galileo does the same for the two Galileo modes (L5Q follows L1C, L5X follows L1X), the carry
/// value and the previous target included (a step's zero or not, which decides a re-reference with the shift
/// off, must agree between a mode's bands for the families to compare), and
/// @p signals names the groups whose receiver-side cells are drawn (the two-mode lineages' six).
void perturbChainCarry(std::mt19937& rng, const ChainWorld& w, const ChainEpoch& e, NetworkRunContext& a,
                       NetworkRunContext& b, bool mirror_gps = false, bool mirror_galileo = false,
                       const std::vector<std::pair<char, std::string>>& signals = kChainSignals) {
    // The band-2 signal that copies a band-1 signal's structure, and the test for a band-2 signal that does.
    const auto partnerOf = [&](char cons, const std::string& sig) -> std::string {
        if (mirror_gps && cons == 'G' && sig == "L1C") return "L2W";
        if (mirror_galileo && cons == 'E' && sig == "L1C") return "L5Q";
        if (mirror_galileo && cons == 'E' && sig == "L1X") return "L5X";
        return {};
    };
    const auto followsPartner = [&](char cons, const std::string& sig) {
        return (mirror_gps && cons == 'G' && sig == "L2W")
            || (mirror_galileo && cons == 'E' && (sig == "L5Q" || sig == "L5X"));
    };
    const auto both = [&](const std::function<void(NetworkCarryState&)>& f) {
        f(a.carry);
        f(b.carry);
    };
    const auto bothEnt = [&](const std::function<void(net::NetworkEntities&)>& f) {
        f(a.entities);
        f(b.entities);
    };
    for (std::size_t i = 0; i < w.names.size(); ++i) {
        for (const auto& [amb, pbkey] : e.cnd.usable_keys[i]) {
            const auto parts = StateKeys::parseAmbiguityKey(amb);
            const char cons = parts->satellite[0];
            if (followsPartner(cons, parts->signal)) continue;   // drawn with its band-1 key
            std::vector<std::string> sigs{parts->signal};
            if (const std::string p = partnerOf(cons, parts->signal); !p.empty()) sigs.push_back(p);
            const auto ambOf = [&](const std::string& sig) {
                return StateKeys::makeAmbiguityKey(parts->satellite, sig);
            };
            const bool put_carry = chance(rng, 0.25);
            const bool drop_carry = !put_carry && chance(rng, 0.08);
            if (mirror_galileo && cons == 'E' && sigs.size() == 2) {
                // A Galileo mode's two bands take one carry value and one previous target, so that a step's zero or
                // not, which decides a re-reference with the shift off, agrees between them: the value keeps clear
                // of half a wavelength on either band, where one band would round to zero and the other not.
                double v = 0.0;
                if (put_carry) {
                    v = gnss_test::uniform_real_distribution<double>(0.2, 3.0)(rng);
                    if (chance(rng, 0.5)) v = -v;
                }
                for (const std::string& sig : sigs) {
                    const auto key = std::make_tuple(static_cast<int>(i), parts->satellite, sig);
                    if (put_carry) {
                        LocalCarry lc{};
                        lc.value_abs = v;
                        lc.var       = 1e-4;
                        bothEnt([&](net::NetworkEntities& c) { net::putArc(c, key, &net::ArcState::amb) = lc; });
                    } else if (drop_carry) {
                        bothEnt([&](net::NetworkEntities& c) { net::dropArc(c.arcs, key, &net::ArcState::amb); });
                    }
                }
                if (chance(rng, 0.1)) {
                    const double t = chance(rng, 0.5) ? 0.19 * uniform(rng, -3, 3)
                                                      : gnss_test::uniform_real_distribution<double>(-1.0, 1.0)(rng);
                    for (const std::string& sig : sigs)
                        bothEnt([&](net::NetworkEntities& c) {
                            net::putArcAmb(c, static_cast<int>(i), ambOf(sig), &net::ArcState::eq34_prev_target) = t;
                        });
                }
            } else {
                for (const std::string& sig : sigs) {
                    const auto key = std::make_tuple(static_cast<int>(i), parts->satellite, sig);
                    if (put_carry) {
                        LocalCarry lc{};
                        lc.value_abs = gnss_test::uniform_real_distribution<double>(-3.0, 3.0)(rng);
                        lc.var       = 1e-4;
                        bothEnt([&](net::NetworkEntities& c) { net::putArc(c, key, &net::ArcState::amb) = lc; });
                    } else if (drop_carry) {
                        bothEnt([&](net::NetworkEntities& c) { net::dropArc(c.arcs, key, &net::ArcState::amb); });
                    }
                }
                for (const std::string& sig : sigs) {
                    if (chance(rng, 0.1)) {
                        const double t = chance(rng, 0.5) ? 0.19 * uniform(rng, -3, 3)
                                                          : gnss_test::uniform_real_distribution<double>(-1.0, 1.0)(rng);
                        bothEnt([&](net::NetworkEntities& c) {
                            net::putArcAmb(c, static_cast<int>(i), ambOf(sig), &net::ArcState::eq34_prev_target) = t;
                        });
                    }
                }
            }
            if (chance(rng, 0.03)) {
                const std::string sta = chance(rng, 0.9) ? w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))] : "ZZZZ";
                for (const std::string& sig : sigs)
                    bothEnt([&](net::NetworkEntities& c) {
                        net::putSig(c, ambOf(sig), &net::SatSignalState::anchor_incumbent) = sta;
                    });
            }
            if (chance(rng, 0.04)) {
                const std::string sta = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
                for (const std::string& sig : sigs)
                    bothEnt([&](net::NetworkEntities& c) {
                        net::putSig(c, ambOf(sig), &net::SatSignalState::eq34_sat_root) = sta;
                    });
            }
        }
        for (const auto& [cons, sig] : signals) {
            const System sys = cons == 'G' ? System::GPS : System::Galileo;
            const std::string rpb_key = StateKeys::makeReceiverPhaseBiasKey(systemName(sys), sig);
            if (chance(rng, 0.3)) {
                LocalCarry lc{};
                lc.value_abs = gnss_test::uniform_real_distribution<double>(-0.5, 0.5)(rng);
                lc.var       = 1e-4;
                bothEnt([&](net::NetworkEntities& c) {
                    net::put(c.stations, StationId{static_cast<int>(i)}, &net::StationState::signals,
                             rpb_key, &net::StationSignalState::rpb) = lc;
                });
            }
            if (followsPartner(cons, sig)) continue;   // its parent is drawn with its band-1 signal's
            if (chance(rng, 0.04) && !w.pool.empty()) {
                const std::string sat = w.pool[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.pool.size()) - 1))];
                std::vector<std::string> sigs{sig};
                if (const std::string p = partnerOf(cons, sig); !p.empty()) sigs.push_back(p);
                for (const std::string& s2 : sigs)
                    bothEnt([&](net::NetworkEntities& c) {
                        net::put(c.stations, StationId{static_cast<int>(i)}, &net::StationState::signals,
                                 constellationKey(sys) + "|" + s2, &net::StationSignalState::eq34_rx_parent) = sat;
                    });
            }
        }
    }
    if (chance(rng, 0.05)) {
        const std::string sta = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        bothEnt([&](net::NetworkEntities& c) {
            net::put(c.constellations, System::GPS, &net::ConstellationState::channels, "L1C",
                     &net::ChannelState::datum_rx) = sta;
            if (mirror_gps)
                net::put(c.constellations, System::GPS, &net::ConstellationState::channels, "L2W",
                         &net::ChannelState::datum_rx) = sta;
        });
    }
    if (mirror_galileo)   // the Galileo modes' remembered datum receivers, each mode's two bands alike
        for (const auto& [b1, b2] : {std::pair<std::string, std::string>{"L1C", "L5Q"}, {"L1X", "L5X"}}) {
            if (!chance(rng, 0.05)) continue;
            const std::string sta = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
            bothEnt([&](net::NetworkEntities& c) {
                net::put(c.constellations, System::Galileo, &net::ConstellationState::channels, b1,
                         &net::ChannelState::datum_rx) = sta;
                net::put(c.constellations, System::Galileo, &net::ConstellationState::channels, b2,
                         &net::ChannelState::datum_rx) = sta;
            });
        }
    const bool first = chance(rng, 0.1);
    both([&](NetworkCarryState& c) { c.resume_datum_first_ep = first; });
}

/// Every output of the election, from both runs, compared.  Returns the first difference (empty: none).
/// @p compare_deseeded: also compare the count of de-seeded incumbents.  A pair family counts an arc
/// once however many bands' maps named it, so two runs of different families differ there by design.
std::string chainElectionDiff(const NetworkRunContext& f, const NetworkRunContext& l,
                              const EpochEvents& ef, const EpochEvents& el,
                              const std::vector<NetStation>& sf, const std::vector<NetStation>& sl,
                              const std::set<std::string>& shf, const std::set<std::string>& shl,
                              bool compare_deseeded = true) {
    for (std::size_t i = 0; i < sf.size(); ++i) {
        if (sf[i].pinned_amb_targets != sl[i].pinned_amb_targets) return "pinned_amb_targets of " + sf[i].name;
        if (sf[i].pinned_rpb_keys != sl[i].pinned_rpb_keys) return "pinned_rpb_keys of " + sf[i].name;
        if (sf[i].pinned_amb_sigma_scale != sl[i].pinned_amb_sigma_scale) return "pinned_amb_sigma_scale of " + sf[i].name;
        if (sf[i].pinned_amb_seed_lambda != sl[i].pinned_amb_seed_lambda) return "pinned_amb_seed_lambda of " + sf[i].name;
    }
    if (shf != shl) return "shared_phase_keys";
    const NetworkCarryState& a = f.carry;
    const NetworkCarryState& b = l.carry;
    if (net::sigMap(f.entities.sat_signals, &net::SatSignalState::anchor_incumbent, '_')
        != net::sigMap(l.entities.sat_signals, &net::SatSignalState::anchor_incumbent, '_'))
        return "anchor_incumbent";
    if (ef.phase_datum.this_epoch_anchor != el.phase_datum.this_epoch_anchor) return "this_epoch_anchor";
    if (net::channelMap(f.entities.constellations, &net::ChannelState::datum_rx)
        != net::channelMap(l.entities.constellations, &net::ChannelState::datum_rx))
        return "eq34_datum_rx (best_datum_rx)";
    const auto cells = [](const NetworkRunContext& c, auto field) {
        std::vector<std::tuple<int, std::string, double, std::string>> out;
        net::forEach(c.entities.stations, &net::StationState::signals, field,
                     [&](const StationId& id, const std::string& k, const auto& v) {
                         if constexpr (std::is_same_v<std::decay_t<decltype(v)>, std::string>)
                             out.emplace_back(id.index, k, 0.0, v);
                         else
                             out.emplace_back(id.index, k, v.value_abs, std::string());
                     });
        return out;
    };
    if (cells(f, &net::StationSignalState::eq34_rx_parent)
        != cells(l, &net::StationSignalState::eq34_rx_parent)) return "eq34_rx_parent";
    if (net::sigMap(f.entities.sat_signals, &net::SatSignalState::eq34_sat_root, '_')
        != net::sigMap(l.entities.sat_signals, &net::SatSignalState::eq34_sat_root, '_'))
        return "eq34_sat_root";
    const auto prevEl = [](const NetworkRunContext& c) {
        std::map<LosId, double> out;
        net::forEach(c.entities.los, &net::LosState::eq34_prev_el,
                     [&](const LosId& id, double el) { out[id] = el; });
        return out;
    };
    if (prevEl(f) != prevEl(l)) return "eq34_prev_el";
    if (ef.phase_datum.eq34_reref != el.phase_datum.eq34_reref) return "eq34_reref";
    if (net::arcAmbMap(f.entities.arcs, &net::ArcState::eq34_prev_target)
        != net::arcAmbMap(l.entities.arcs, &net::ArcState::eq34_prev_target))
        return "eq34_prev_target";
    if (net::arcAmbSet(f.entities.arcs, &net::ArcState::eq34_retained_edge)
        != net::arcAmbSet(l.entities.arcs, &net::ArcState::eq34_retained_edge))
        return "eq34_retained_edges";
    if (ef.phase_datum.eq34_epoch_declared != el.phase_datum.eq34_epoch_declared) return "eq34_epoch_declared";
    if (ef.phase_datum.eq34_epoch_bridged != el.phase_datum.eq34_epoch_bridged) return "eq34_epoch_bridged";
    if (f.counters.eq34_reref_total != l.counters.eq34_reref_total) return "eq34_reref_total";
    if (f.counters.eq34_erase_total != l.counters.eq34_erase_total) return "eq34_erase_total";
    if (f.counters.eq34_shift_total != l.counters.eq34_shift_total) return "eq34_shift_total";
    if (f.counters.eq34_cpl_sprev_total != l.counters.eq34_cpl_sprev_total) return "eq34_cpl_sprev_total";
    if (f.counters.eq34_gap_repin_total != l.counters.eq34_gap_repin_total) return "eq34_gap_repin_total";
    if (f.counters.eq34_mismatch_epochs != l.counters.eq34_mismatch_epochs) return "eq34_mismatch_epochs";
    const auto lca = net::arcMap(f.entities.arcs, &net::ArcState::amb);
    const auto lcb = net::arcMap(l.entities.arcs, &net::ArcState::amb);
    if (lca.size() != lcb.size()) return "local_carry size";
    for (auto ia = lca.begin(), ib = lcb.begin(); ia != lca.end(); ++ia, ++ib)
        if (ia->first != ib->first || ia->second.value_abs != ib->second.value_abs) return "local_carry entry";
    if (cells(f, &net::StationSignalState::rpb) != cells(l, &net::StationSignalState::rpb))
        return "rpb_carry entry";
    const auto& ca = f.counters;
    const auto& cb = l.counters;
    if (compare_deseeded && ca.eq34_slip_deseeded != cb.eq34_slip_deseeded) return "eq34_slip_deseeded";
    if (ca.eq34_slip_readmitted != cb.eq34_slip_readmitted) return "eq34_slip_readmitted";
    if (ca.hyg.cold_fallback_pins != cb.hyg.cold_fallback_pins) return "hyg.cold_fallback_pins";
    if (ca.hyg.reattaches != cb.hyg.reattaches) return "hyg.reattaches";
    if (ca.hyg.fresh_pin_ramps != cb.hyg.fresh_pin_ramps) return "hyg.fresh_pin_ramps";
    if (ca.n_cr_eq34_reref != cb.n_cr_eq34_reref) return "n_cr_eq34_reref";
    if (ca.n_resume_datum_first_reref != cb.n_resume_datum_first_reref) return "n_resume_datum_first_reref";
    if (ca.seed_round_pins != cb.seed_round_pins || ca.seed_round_frozen != cb.seed_round_frozen
        || ca.seed_round_target_steps != cb.seed_round_target_steps)
        return "seed_round counters";
    if (ca.prm_pbhold_unmoved_at_shift != cb.prm_pbhold_unmoved_at_shift) return "prm_pbhold_unmoved_at_shift";
    for (int k = 0; k < kResponseSites; ++k)
        if (ca.prm_resp[k] != cb.prm_resp[k]) return "prm_resp[" + std::to_string(k) + "]";
    for (int k = 0; k < kCarryMechanisms; ++k)
        if (ca.prm_ref_calls[k] != cb.prm_ref_calls[k]) return "prm_ref_calls[" + std::to_string(k) + "]";
    return {};
}

/// The arcs of this epoch's chain graphs that are slipped: the new eq34_slip_demoted per epoch under
/// the longevity and slip-aware elections.
long long slippedGraphArcs(const ChainEpoch& e) {
    long long n = 0;
    for (std::size_t i = 0; i < e.present.size(); ++i) {
        if (!e.present[i]) continue;
        for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
            if (e.cnd.union_keys.count(amb) && e.slipped.count({static_cast<int>(i), amb})) ++n;
    }
    return n;
}

/// Per group: its component count and whether the largest components tie on station count (the
/// case in which the component order decides best_datum_rx).  A tally of what the lineages reach.
void tallyChainComponents(const ChainEpoch& e, long long& n_multi, long long& n_size_ties) {
    std::map<std::string, std::vector<std::pair<int, int>>> group_arcs;   // group -> (station, satellite vertex)
    std::map<std::string, int> sat_vertex;
    for (std::size_t i = 0; i < e.present.size(); ++i) {
        if (!e.present[i]) continue;
        for (const auto& [amb, pbkey] : e.cnd.usable_keys[i]) {
            if (!e.cnd.union_keys.count(amb)) continue;
            const auto parts = StateKeys::parseAmbiguityKey(amb);
            const auto v = sat_vertex.emplace(amb, 1000 + static_cast<int>(sat_vertex.size())).first->second;
            group_arcs[std::string(1, parts->satellite[0]) + "|" + parts->signal].push_back({static_cast<int>(i), v});
        }
    }
    for (const auto& [group, arcs] : group_arcs) {
        Dsu d;
        for (const auto& [s, k] : arcs) dsuUnite(d, s, k);
        std::map<int, std::set<int>> stations_of_root;
        for (const auto& [s, k] : arcs) stations_of_root[dsuFind(d, s)].insert(s);
        if (stations_of_root.size() < 2) continue;
        ++n_multi;
        std::vector<std::size_t> sizes;
        for (const auto& [root, sta] : stations_of_root) sizes.push_back(sta.size());
        std::sort(sizes.rbegin(), sizes.rend());
        if (sizes[0] == sizes[1]) ++n_size_ties;
    }
}

TEST(NetworkArcGraphOracle, ChainElectionOnTheModuleEqualsTheFrozenElection) {
    std::mt19937 rng(20261012u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("agt4_chain_oracle", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_pins = 0, n_multi = 0, n_size_ties = 0, n_frozen_demoted = 0, n_live_demoted = 0;
    long long n_bridged = 0;
    for (int lineage = 0; lineage < 48; ++lineage) {
        ChainKnobs kn;
        kn.longevity   = chance(rng, 0.5);
        kn.slip_aware  = chance(rng, 0.5);
        kn.extend_only = chance(rng, 0.4);
        kn.carry_shift = chance(rng, 0.5);
        kn.pin_round   = chance(rng, 0.7);
        ChainWorld w = randomChainWorld(rng);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx_f(*cfg, cfg->getNetworkConfig());
        NetworkRunContext ctx_l(*cfg, cfg->getNetworkConfig());
        ctx_f.entities.names.assign(w.names);   // the name keys of the station table (N4a)
        ctx_l.entities.names.assign(w.names);
        ASSERT_EQ(ctx_l.knobs.eq34_longevity, kn.longevity);
        ASSERT_EQ(ctx_l.knobs.eq34_slip_aware, kn.slip_aware);
        ASSERT_EQ(ctx_l.knobs.eq34_extend_only, kn.extend_only);
        ASSERT_EQ(ctx_l.knobs.eq34_shift_on, kn.carry_shift);
        ASSERT_FALSE(ctx_l.knobs.eq34_seed_round);   // the toy stations hold no parameter set here

        AnchorHygiene hyg_shape;   // the lineage's hygiene: inactive, or INC-1 with or without bridges and INC-3
        hyg_shape.active = chance(rng, 0.5);
        if (hyg_shape.active) {
            hyg_shape.min_arc_ep = uniform(rng, 0, 3);
            if (chance(rng, 0.5)) {
                hyg_shape.fresh_pin_scale   = 4.0;
                hyg_shape.fresh_pin_ramp_ep = 3;
            }
        }
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape);
            e.age_arcs = net::arcAmbTableOf(e.age, &net::ArcState::anchor_arc_age);
            e.hyg.age = e.hyg.active ? &e.age_arcs : nullptr;
            perturbChainCarry(rng, w, e, ctx_f, ctx_l);
            std::vector<NetStation> st_f(w.names.size()), st_l(w.names.size());
            for (std::size_t i = 0; i < w.names.size(); ++i) st_f[i].name = st_l[i].name = w.names[i];
            std::set<std::string> sh_f, sh_l;
            const long long demoted_f = ctx_f.counters.eq34_slip_demoted;
            const long long demoted_l = ctx_l.counters.eq34_slip_demoted;
            EpochEvents ev_f, ev_l;   // fresh every epoch, as the epoch builds them
            frozen_eq34::networkElectChainDatum(ctx_f, *cfg, quiet, st_f, e.present, e.cnd, e.hyg, e.slipped, sh_f, ev_f);
            networkElectChainDatum(ctx_l, *cfg, quiet, st_l, e.present, e.cnd, e.hyg, e.slipped, sh_l, ev_l);
            ASSERT_EQ(chainElectionDiff(ctx_f, ctx_l, ev_f, ev_l, st_f, st_l, sh_f, sh_l), "")
                << "lineage " << lineage << " epoch " << ep;
            // The declared move: one count per slipped graph arc and epoch.
            const long long want_demoted = (kn.longevity && kn.slip_aware) ? slippedGraphArcs(e) : 0;
            ASSERT_EQ(ctx_l.counters.eq34_slip_demoted - demoted_l, want_demoted) << "lineage " << lineage << " epoch " << ep;
            n_frozen_demoted += ctx_f.counters.eq34_slip_demoted - demoted_f;
            n_live_demoted += ctx_l.counters.eq34_slip_demoted - demoted_l;
            for (const NetStation& st : st_l) n_pins += static_cast<long long>(st.pinned_amb_targets.size());
            for (const auto& [group, nb] : ev_l.phase_datum.eq34_epoch_bridged) n_bridged += nb;
            tallyChainComponents(e, n_multi, n_size_ties);
            ++n_epochs;
        }
        // Run tallies the lineage reached (summed below).
        const auto& c = ctx_l.counters;
        std::cout << "[ NetworkArcGraphOracle ] chain lineage " << lineage << " (longevity " << kn.longevity
                  << ", slip-aware " << kn.slip_aware << ", extend-only " << kn.extend_only << ", shift "
                  << kn.carry_shift << ", round " << kn.pin_round << ", hygiene " << hyg_shape.active << "/"
                  << hyg_shape.min_arc_ep << "): reref " << ctx_l.counters.eq34_reref_total << ", erased "
                  << ctx_l.counters.eq34_erase_total << ", shifted " << ctx_l.counters.eq34_shift_total << ", gap re-pins "
                  << ctx_l.counters.eq34_gap_repin_total << ", deseeded " << c.eq34_slip_deseeded << ", readmitted "
                  << c.eq34_slip_readmitted << ", cold " << c.hyg.cold_fallback_pins << ", reattaches "
                  << c.hyg.reattaches << ", ramps " << c.hyg.fresh_pin_ramps << "\n";
    }
    EXPECT_GT(n_pins, 50000);
    EXPECT_GT(n_multi, 200);
    EXPECT_GT(n_size_ties, 20);
    EXPECT_GT(n_bridged, 100);
    std::cout << "[ NetworkArcGraphOracle ] chain election: " << n_epochs << " epochs, " << n_pins << " pins, "
              << n_multi << " multi-component groups (" << n_size_ties << " with a tie for the largest), "
              << n_bridged << " bridged roots; eq34_slip_demoted " << n_frozen_demoted
              << " comparator calls (frozen) against " << n_live_demoted << " slipped arcs (live)\n";
}


// ---------------------------------------------------------------------------------------------
// The pair family (network.phase_datum_eq34_family "pair").  One spanning forest per constellation
// over its L1/L2 pair, the same tree edges pinned on both bands, one datum receiver per component
// pinned on both bands' receiver phase biases; the vertices only one band tracks are attached to
// that band afterwards.  Two proofs: with both bands on every arc the pair family is the signal
// family (cases below), and with band-only arcs it still pins one tree per component at full rank.
// ---------------------------------------------------------------------------------------------

/// One live election on one context for one epoch: fresh stations and events, as the epoch builds them.
struct ChainRun {
    std::vector<NetStation> stations;
    std::set<std::string>   shared;
    EpochEvents             events;
};

/// @p freed is the epoch's free-epoch latch, (station, ambiguity key), which the event rows read, and
/// @p cause its cause bits, which the slip row reads.
/// @p now_s is the epoch's continuous GPS seconds, which the root row reads for a carry's age.
ChainRun runLiveChainElection(NetworkRunContext& ctx, const GnssConfig& cfg, const ChainWorld& w,
                              const ChainEpoch& e, const std::shared_ptr<spdlog::logger>& log,
                              const std::set<std::pair<int, std::string>>& freed = {}, double now_s = 0.0,
                              const std::map<std::pair<int, std::string>, std::uint16_t>& cause = {}) {
    ChainRun r;
    r.stations.resize(w.names.size());
    for (std::size_t i = 0; i < w.names.size(); ++i) r.stations[i].name = w.names[i];
    r.events.slip.relevel.free_ambs = freed;
    r.events.slip.relevel.free_cause = cause;
    networkElectChainDatum(ctx, cfg, log, r.stations, e.present, e.cnd, e.hyg, e.slipped, r.shared, r.events,
                           now_s);
    return r;
}

/// A draw of the knobs of a chain lineage, as the AGT-4 case draws them.
ChainKnobs drawChainKnobs(std::mt19937& rng) {
    ChainKnobs kn;
    kn.longevity   = chance(rng, 0.5);
    kn.slip_aware  = chance(rng, 0.5);
    kn.extend_only = chance(rng, 0.4);
    kn.carry_shift = chance(rng, 0.5);
    kn.pin_round   = chance(rng, 0.7);
    return kn;
}

/// The lineage's hygiene: inactive, or INC-1 with or without INC-3 (no bridges: the loader refuses
/// the pin bridge with the pair family, and the epoch generator's bridges are cleared by the caller).
AnchorHygiene drawChainHygiene(std::mt19937& rng) {
    AnchorHygiene hyg_shape;
    hyg_shape.active = chance(rng, 0.5);
    if (hyg_shape.active) {
        hyg_shape.min_arc_ep = uniform(rng, 0, 3);
        if (chance(rng, 0.5)) {
            hyg_shape.fresh_pin_scale   = 4.0;
            hyg_shape.fresh_pin_ramp_ep = 3;
        }
    }
    return hyg_shape;
}

/// Point an epoch's hygiene at its ages and drop the bridges.
void finishPairEpoch(ChainEpoch& e) {
    e.hyg.bridged.clear();
    e.age_arcs = net::arcAmbTableOf(e.age, &net::ArcState::anchor_arc_age);
    e.hyg.age = e.hyg.active ? &e.age_arcs : nullptr;
}

/// Two doubles equal, or both not a number.
bool sameOrNan(double a, double b) { return (std::isnan(a) && std::isnan(b)) || a == b; }

/// The first difference between two epochs' observatory records, the family label aside (empty:
/// none).  The same trees on the same bands must record the same edges, components and chords.
std::string chainObsDiff(const ChainEpochObs& a, const ChainEpochObs& b) {
    if (a.armed != b.armed) return "armed";
    if (a.edges.size() != b.edges.size()) return "edge count";
    for (std::size_t k = 0; k < a.edges.size(); ++k) {
        const ChainEdgeObs &x = a.edges[k], &y = b.edges[k];
        const std::string at = " (edge " + std::to_string(k) + ")";
        if (x.group != y.group || x.sys != y.sys || x.signal != y.signal || x.comp != y.comp) return "group/comp" + at;
        if (x.r1 != y.r1 || x.station != y.station || x.sat != y.sat || x.sat_is_child != y.sat_is_child) return "edge identity" + at;
        if (x.child != y.child || x.parent != y.parent || x.depth != y.depth) return "child/parent/depth" + at;
        if (!sameOrNan(x.lambda_m, y.lambda_m) || !sameOrNan(x.target_m, y.target_m)
            || !sameOrNan(x.prev_target_m, y.prev_target_m) || !sameOrNan(x.carry_m, y.carry_m)
            || !sameOrNan(x.pinmove_m, y.pinmove_m) || !sameOrNan(x.step_m, y.step_m))
            return "targets and steps" + at;
        if (x.known != y.known || x.cause != y.cause || x.root_unknown != y.root_unknown
            || x.edge_changed != y.edge_changed || x.had_parent != y.had_parent)
            return "legacy facts" + at;
        if (x.prev_parent != y.prev_parent || x.incumbent_same != y.incumbent_same
            || x.incumbent_flipped != y.incumbent_flipped || x.from_incumbent != y.from_incumbent
            || x.second_pass != y.second_pass || x.sigma_scale != y.sigma_scale || x.life_stamp != y.life_stamp)
            return "incumbent facts" + at;
    }
    if (a.comps.size() != b.comps.size()) return "component count";
    for (std::size_t k = 0; k < a.comps.size(); ++k) {
        const ChainComponentObs &x = a.comps[k], &y = b.comps[k];
        if (x.group != y.group || x.sys != y.sys || x.signal != y.signal || x.comp != y.comp || x.r1 != y.r1
            || x.r1_station != y.r1_station || x.stations != y.stations || x.sats != y.sats
            || x.bridged != y.bridged || x.declared != y.declared || x.n_edges != y.n_edges)
            return "component " + std::to_string(k);
    }
    if (a.chords.size() != b.chords.size()) return "chord count";
    for (std::size_t k = 0; k < a.chords.size(); ++k) {
        const ChainChordCycle &x = a.chords[k], &y = b.chords[k];
        if (x.station != y.station || x.sat != y.sat || x.signal != y.signal || x.pins_integer != y.pins_integer
            || !sameOrNan(x.pin_sum_cyc, y.pin_sum_cyc) || x.cycle.terms.size() != y.cycle.terms.size())
            return "chord " + std::to_string(k);
        for (std::size_t t = 0; t < x.cycle.terms.size(); ++t)
            if (x.cycle.terms[t].arc != y.cycle.terms[t].arc || x.cycle.terms[t].coeff != y.cycle.terms[t].coeff)
                return "chord term " + std::to_string(k);
    }
    if (a.shift_sat != b.shift_sat || a.shift_rpb != b.shift_rpb) return "shift maps";
    if (a.gated_keys != b.gated_keys || a.soft_pins != b.soft_pins || a.bridges != b.bridges) return "tallies";
    return {};
}

TEST(NetworkArcGraphOracle, ChainPairFamilyEqualsTheSignalFamilyWithBothBands) {
    std::mt19937 rng(20261102u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird3_pair_equal", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_pins = 0, n_multi = 0, n_size_ties = 0, n_reref = 0, n_pair = 0, n_fallback = 0;
    long long n_deseeded_signal = 0, n_deseeded_pair = 0, n_obs_edges = 0;
    for (int lineage = 0; lineage < 16; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        ChainWorld w = randomChainWorld(rng, ChainBands::Mirrored);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        ChainKnobs ks = kn, kp = kn;
        ks.family = "signal";
        kp.family = "pair";
        const std::unique_ptr<GnssConfig> cfg_s = loadChainConfig(lm, ks, 3000 + lineage);
        const std::unique_ptr<GnssConfig> cfg_p = loadChainConfig(lm, kp, 4000 + lineage);
        ASSERT_TRUE(cfg_s && cfg_p) << "lineage " << lineage;
        ASSERT_EQ(cfg_p->networkPhaseDatumEq34Family(), "pair");
        NetworkRunContext ctx_s(*cfg_s, cfg_s->getNetworkConfig());
        NetworkRunContext ctx_p(*cfg_p, cfg_p->getNetworkConfig());
        ctx_s.entities.names.assign(w.names);
        ctx_p.entities.names.assign(w.names);
        ASSERT_FALSE(ctx_s.knobs.eq34_pair_family);
        ASSERT_TRUE(ctx_p.knobs.eq34_pair_family);
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape, ChainBands::Mirrored);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx_s, ctx_p, /*mirror_gps=*/true);
            const long long deseeded_s = ctx_s.counters.eq34_slip_deseeded;
            const long long deseeded_p = ctx_p.counters.eq34_slip_deseeded;
            const ChainRun rs = runLiveChainElection(ctx_s, *cfg_s, w, e, quiet);
            const ChainRun rp = runLiveChainElection(ctx_p, *cfg_p, w, e, quiet);
            ASSERT_EQ(chainElectionDiff(ctx_s, ctx_p, rs.events, rp.events, rs.stations, rp.stations, rs.shared,
                                        rp.shared, /*compare_deseeded=*/false), "")
                << "lineage " << lineage << " epoch " << ep;
            ASSERT_TRUE(rs.events.phase_datum.chain && rp.events.phase_datum.chain);
            ASSERT_EQ(chainObsDiff(*rs.events.phase_datum.chain, *rp.events.phase_datum.chain), "")
                << "lineage " << lineage << " epoch " << ep;
            // A pair family counts a de-seeded arc once however many bands' maps named it; the
            // signal family counts once per map entry.
            const long long d_s = ctx_s.counters.eq34_slip_deseeded - deseeded_s;
            const long long d_p = ctx_p.counters.eq34_slip_deseeded - deseeded_p;
            ASSERT_LE(d_p, d_s) << "lineage " << lineage << " epoch " << ep;
            ASSERT_EQ(d_p == 0, d_s == 0) << "lineage " << lineage << " epoch " << ep;
            n_deseeded_signal += d_s;
            n_deseeded_pair += d_p;
            for (const NetStation& st : rp.stations) n_pins += static_cast<long long>(st.pinned_amb_targets.size());
            n_obs_edges += static_cast<long long>(rp.events.phase_datum.chain->edges.size());
            tallyChainComponents(e, n_multi, n_size_ties);
            ++n_epochs;
        }
        // The pair family's own tallies: every GPS epoch formed one, Galileo (one signal) never could,
        // and the bands never needed an extension.
        EXPECT_EQ(ctx_s.counters.eq34_pair_families, 0);
        EXPECT_EQ(ctx_s.counters.eq34_pair_fallbacks, 0);
        EXPECT_EQ(ctx_p.counters.eq34_pair_ext_edges, 0);
        EXPECT_EQ(ctx_p.counters.eq34_pair_band_only_comps, 0);
        n_pair += ctx_p.counters.eq34_pair_families;
        n_fallback += ctx_p.counters.eq34_pair_fallbacks;
        n_reref += ctx_p.counters.eq34_reref_total;
    }
    EXPECT_GT(n_pins, 15000);
    EXPECT_GT(n_multi, 40);
    EXPECT_GT(n_pair, 400);
    EXPECT_GT(n_fallback, 250);
    EXPECT_GT(n_reref, 4000);
    EXPECT_GT(n_deseeded_signal, 300);
    EXPECT_GT(n_deseeded_pair, 150);
    EXPECT_GT(n_obs_edges, 15000);
    std::cout << "[ NetworkArcGraphOracle ] pair family on both bands: " << n_epochs << " epochs, " << n_pins
              << " pins, " << n_multi << " multi-component groups (" << n_size_ties
              << " with a tie for the largest), " << n_pair << " pair families (" << n_fallback
              << " constellation-epochs without one), " << n_reref << " re-references, " << n_obs_edges
              << " observed edges; de-seeded incumbents " << n_deseeded_signal << " (signal family, per map entry) against "
              << n_deseeded_pair << " (pair family, per arc)\n";
}

/// The arcs of this epoch's chain graphs per (constellation, signal) group, "G|L1C": (station,
/// satellite) over the present stations' ungated keys.
using ChainGroupArcs = std::map<std::string, std::set<std::pair<int, std::string>>>;

ChainGroupArcs chainGroupArcs(const ChainEpoch& e) {
    ChainGroupArcs g;
    for (std::size_t i = 0; i < e.present.size(); ++i) {
        if (!e.present[i]) continue;
        for (const auto& [amb, pbkey] : e.cnd.usable_keys[i]) {
            if (!e.cnd.union_keys.count(amb)) continue;
            const auto parts = StateKeys::parseAmbiguityKey(amb);
            g[std::string(1, parts->satellite[0]) + "|" + parts->signal].insert({static_cast<int>(i), parts->satellite});
        }
    }
    return g;
}

/// One connected component of a set of arcs.
struct ChainArcComponent {
    std::set<int>         stations;
    std::set<std::string> sats;
};

std::vector<ChainArcComponent> chainArcComponents(const std::set<std::pair<int, std::string>>& arcs) {
    Dsu d;
    std::map<std::string, int> sat_vertex;
    const auto vertexOf = [&](const std::string& s) {
        return sat_vertex.emplace(s, 1000 + static_cast<int>(sat_vertex.size())).first->second;
    };
    for (const auto& [i, s] : arcs) dsuUnite(d, i, vertexOf(s));
    std::map<int, ChainArcComponent> by_root;
    for (const auto& [i, s] : arcs) {
        ChainArcComponent& c = by_root[dsuFind(d, i)];
        c.stations.insert(i);
        c.sats.insert(s);
    }
    std::vector<ChainArcComponent> out;
    for (auto& [root, c] : by_root) out.push_back(std::move(c));
    return out;
}

/// The rank properties of one epoch's pins on a group (empty: all hold).  The pinned arcs are arcs
/// of the group and form a forest that reaches every vertex; each of its trees holds exactly one
/// receiver phase-bias pin; so the pins, tree edges plus receiver phase biases, equal the gauge
/// dimension, the sum over the group's components of n_c + m_c, and every component holds a
/// receiver phase-bias pin.  Adds the group's gauge dimension to @p dimension and its trees to @p trees.
std::string chainGroupPinProblem(const std::string& group, const std::set<std::pair<int, std::string>>& arcs,
                                 const std::vector<NetStation>& st, const std::string& rpb_key,
                                 long long& dimension, long long& trees) {
    Dsu d;
    std::map<std::string, int> sat_vertex;
    const auto vertexOf = [&](const std::string& s) {
        return sat_vertex.emplace(s, 1000 + static_cast<int>(sat_vertex.size())).first->second;
    };
    std::set<int> vertices;
    for (const auto& [i, s] : arcs) {
        vertices.insert(i);
        vertices.insert(vertexOf(s));
    }
    std::set<int> covered;
    long long tree_pins = 0, rpb_pins = 0;
    for (std::size_t i = 0; i < st.size(); ++i) {
        for (const auto& [amb, target] : st[i].pinned_amb_targets) {
            const auto parts = StateKeys::parseAmbiguityKey(amb);
            if (std::string(1, parts->satellite[0]) + "|" + parts->signal != group) continue;
            if (!arcs.count({static_cast<int>(i), parts->satellite}))
                return group + ": " + amb + " is pinned at " + st[i].name + ", which is no arc of the group";
            const int a = static_cast<int>(i), b = vertexOf(parts->satellite);
            if (dsuFind(d, a) == dsuFind(d, b)) return group + ": the pinned arcs close a cycle at " + amb;
            dsuUnite(d, a, b);
            covered.insert(a);
            covered.insert(b);
            ++tree_pins;
        }
        if (st[i].pinned_rpb_keys.count(rpb_key)) {
            if (!vertices.count(static_cast<int>(i))) return group + ": a receiver phase-bias pin at " + st[i].name + ", which has no arc";
            ++rpb_pins;
        }
    }
    if (covered != vertices) return group + ": a vertex of the group is on no pinned arc";
    std::map<int, int> rpb_of_tree;
    for (std::size_t i = 0; i < st.size(); ++i)
        if (st[i].pinned_rpb_keys.count(rpb_key)) ++rpb_of_tree[dsuFind(d, static_cast<int>(i))];
    std::set<int> roots;
    for (int v : vertices) roots.insert(dsuFind(d, v));
    for (int r : roots)
        if (rpb_of_tree[r] != 1)
            return group + ": a pinned tree holds " + std::to_string(rpb_of_tree[r]) + " receiver phase-bias pins";
    long long dim = 0;
    for (const ChainArcComponent& c : chainArcComponents(arcs)) {
        dim += static_cast<long long>(c.stations.size() + c.sats.size());
        bool has_rpb = false;
        for (int i : c.stations) has_rpb = has_rpb || st[static_cast<std::size_t>(i)].pinned_rpb_keys.count(rpb_key) != 0;
        if (!has_rpb) return group + ": a component holds no receiver phase-bias pin";
    }
    if (tree_pins + rpb_pins != dim)
        return group + ": " + std::to_string(tree_pins) + " tree pins + " + std::to_string(rpb_pins)
             + " receiver phase-bias pins against a gauge dimension of " + std::to_string(dim);
    dimension += dim;
    trees += static_cast<long long>(roots.size());
    return {};
}

TEST(NetworkArcGraphOracle, ChainPairFamilyPinsOneTreeAtFullRank) {
    std::mt19937 rng(20261103u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird3_pair_rank", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_pair_epochs = 0, n_pins = 0, n_trees = 0, n_components = 0, n_band_only = 0;
    long long n_ext = 0, n_band_only_comps = 0, n_shared_edges = 0, n_obs_edges = 0, n_multi_tree_comps = 0;
    long long n_reref = 0;
    for (int lineage = 0; lineage < 24; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.family = "pair";
        kn.trace_chain = true;
        ChainWorld w = randomChainWorld(rng, ChainBands::BandOnly);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 5000 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_TRUE(ctx.knobs.eq34_pair_family);
        ASSERT_TRUE(ctx.knobs.trace_chain_datum);
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        const std::string l1_rpb = StateKeys::makeReceiverPhaseBiasKey(systemName(System::GPS), "L1C");
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape, ChainBands::BandOnly);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx, ctx);   // the bands' structure independent: any signal-family history
            const long long mismatch0 = ctx.counters.eq34_mismatch_epochs;
            const long long ext0 = ctx.counters.eq34_pair_ext_edges;
            const long long bonly0 = ctx.counters.eq34_pair_band_only_comps;
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_EQ(ctx.counters.eq34_mismatch_epochs, mismatch0) << at;   // (iii)
            const ChainGroupArcs arcs = chainGroupArcs(e);
            // (iv), (v): every group's pins, pair or not, are a full-rank forest with one datum receiver per tree.
            for (const auto& [cons, sig] : kChainSignals) {
                const std::string group = std::string(1, cons) + "|" + sig;
                const auto it = arcs.find(group);
                if (it == arcs.end()) continue;
                const std::string rpb = StateKeys::makeReceiverPhaseBiasKey(
                    systemName(cons == 'G' ? System::GPS : System::Galileo), sig);
                long long dim = 0, trees = 0;
                ASSERT_EQ(chainGroupPinProblem(group, it->second, r.stations, rpb, dim, trees), "") << at;
                n_pins += dim;
                n_trees += trees;
                n_components += static_cast<long long>(chainArcComponents(it->second).size());
            }
            const bool pair = arcs.count("G|L1C") != 0 && arcs.count("G|L2W") != 0;
            if (pair) {
                ++n_pair_epochs;
                const auto& a1 = arcs.at("G|L1C");
                const auto& a2 = arcs.at("G|L2W");
                // (i), (ii): an arc both bands carry is pinned on both or on neither; an arc pinned
                // on one band alone is an arc the other band does not carry.
                for (std::size_t i = 0; i < r.stations.size(); ++i) {
                    std::set<std::string> on1, on2;   // the satellites pinned at the station, per band
                    for (const auto& [amb, target] : r.stations[i].pinned_amb_targets) {
                        const auto parts = StateKeys::parseAmbiguityKey(amb);
                        if (parts->satellite[0] != 'G') continue;
                        (parts->signal == "L1C" ? on1 : on2).insert(parts->satellite);
                    }
                    std::set<std::string> both1, both2;
                    for (const std::string& s : on1) if (a2.count({static_cast<int>(i), s})) both1.insert(s);
                    for (const std::string& s : on2) if (a1.count({static_cast<int>(i), s})) both2.insert(s);
                    ASSERT_EQ(both1, both2) << at << " station " << r.stations[i].name;
                    n_shared_edges += static_cast<long long>(both1.size());
                    for (const std::string& s : on1)
                        if (!on2.count(s)) ASSERT_FALSE(a2.count({static_cast<int>(i), s})) << at << " " << s;
                    for (const std::string& s : on2)
                        if (!on1.count(s)) ASSERT_FALSE(a1.count({static_cast<int>(i), s})) << at << " " << s;
                }
                // The extension's work, counted from the arcs alone: per band, a component of that
                // band's graph that holds vertices no pair tree reaches either hangs them under the
                // pair trees it touches (one edge each) or is a band-only component of its own.
                std::set<int> pair_sta;
                std::set<std::string> pair_sat;
                for (const auto& arc : a1)
                    if (a2.count(arc)) {
                        pair_sta.insert(arc.first);
                        pair_sat.insert(arc.second);
                    }
                long long want_ext = 0, want_comps = 0;
                const auto extension = [&](const std::set<std::pair<int, std::string>>& arcs_b) {
                    for (const ChainArcComponent& c : chainArcComponents(arcs_b)) {
                        long long free_v = 0;
                        for (int i : c.stations) free_v += pair_sta.count(i) ? 0 : 1;
                        for (const std::string& s : c.sats) free_v += pair_sat.count(s) ? 0 : 1;
                        if (free_v == 0) continue;
                        n_band_only += free_v;
                        if (free_v < static_cast<long long>(c.stations.size() + c.sats.size())) want_ext += free_v;
                        else                                                                   ++want_comps;
                    }
                };
                extension(a1);
                extension(a2);
                ASSERT_EQ(ctx.counters.eq34_pair_ext_edges - ext0, want_ext) << at;
                ASSERT_EQ(ctx.counters.eq34_pair_band_only_comps - bonly0, want_comps) << at;
                n_ext += want_ext;
                n_band_only_comps += want_comps;
                // A component of one band that holds several pair trees has several datum receivers.
                for (const ChainArcComponent& c : chainArcComponents(a1)) {
                    long long rpb = 0;
                    for (int i : c.stations) rpb += r.stations[static_cast<std::size_t>(i)].pinned_rpb_keys.count(l1_rpb) ? 1 : 0;
                    n_multi_tree_comps += rpb > 1 ? 1 : 0;
                }
            } else {
                ASSERT_EQ(ctx.counters.eq34_pair_ext_edges, ext0) << at;
                ASSERT_EQ(ctx.counters.eq34_pair_band_only_comps, bonly0) << at;
            }
            // The observatory's identity: per group the recorded edges plus one root pin per component
            // are the declared gauge dimension, and each edge names the family that grew it.
            ASSERT_TRUE(r.events.phase_datum.chain) << at;
            const ChainEpochObs& obs = *r.events.phase_datum.chain;
            for (const auto& [group, declared] : r.events.phase_datum.eq34_epoch_declared) {
                long long edges = 0, comps = 0;
                for (const ChainEdgeObs& o : obs.edges) edges += o.group == group ? 1 : 0;
                for (const ChainComponentObs& k : obs.comps) comps += k.group == group ? 1 : 0;
                ASSERT_EQ(edges + comps, declared) << at << " " << group;
            }
            for (const ChainEdgeObs& o : obs.edges)
                ASSERT_EQ(o.family, (o.group.rfind("G|", 0) == 0 && pair) ? "pair" : "signal") << at << " " << o.group;
            for (const ChainComponentObs& k : obs.comps)
                ASSERT_EQ(k.declared, static_cast<int>(k.stations.size() + k.sats.size())) << at << " " << k.group;
            n_obs_edges += static_cast<long long>(obs.edges.size());
            ++n_epochs;
        }
        n_reref += ctx.counters.eq34_reref_total;
    }
    EXPECT_GT(n_pair_epochs, 600);
    EXPECT_GT(n_pins, 25000);
    EXPECT_GT(n_shared_edges, 6000);
    EXPECT_GT(n_band_only, 4000);          // vertices only one band tracks
    EXPECT_GT(n_ext, 3000);                // ... attached under pair trees
    EXPECT_GT(n_band_only_comps, 250);     // ... and components with no pair vertex at all
    EXPECT_GT(n_multi_tree_comps, 25);     // ... and band components that hold several pair trees
    EXPECT_GT(n_reref, 5000);
    std::cout << "[ NetworkArcGraphOracle ] pair family with band-only arcs: " << n_epochs << " epochs ("
              << n_pair_epochs << " with a pair family), " << n_pins << " pins in " << n_trees << " trees over "
              << n_components << " group components, " << n_shared_edges << " tree edges pinned on both bands, "
              << n_band_only << " band-only vertices (" << n_ext << " extension edges, " << n_band_only_comps
              << " band-only components, " << n_multi_tree_comps << " band components with several pair trees), "
              << n_reref << " re-references, " << n_obs_edges << " observed edges\n";
}


/// A hand-built epoch: every station tracks every satellite on every listed signal of constellation @p cons.
ChainEpoch handChainEpoch(std::size_t n_sta, const std::vector<std::string>& sats,
                          const std::vector<std::string>& signals, char cons = 'G') {
    ChainEpoch e;
    e.present.assign(n_sta, true);
    e.cnd.sat_el.resize(n_sta);
    e.cnd.usable_keys.resize(n_sta);
    for (std::size_t i = 0; i < n_sta; ++i) {
        e.cnd.cover[cons][i] = 1;
        for (const std::string& s : sats) {
            e.cnd.sat_el[i][s] = 45.0;
            for (const std::string& sig : signals) {
                const std::string amb = StateKeys::makeAmbiguityKey(s, sig);
                e.cnd.usable_keys[i][amb] = StateKeys::makeSatPhaseBiasKey(s, sig);
                e.cnd.union_keys[amb] = StateKeys::makeSatPhaseBiasKey(s, sig);
            }
        }
    }
    return e;
}

TEST(NetworkArcGraphOracle, ChainPairFamilyFormsOnlyFromTwoSignalsOfDifferentBands) {
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird3_pair_forms", spdlog::sinks_init_list{});
    ChainWorld w;
    w.names = {"AAAA", "BBBB", "CCCC"};
    const std::vector<std::string> sats{"G01", "G02", "G03", "G04"};
    struct Case {
        std::vector<std::string> signals;
        long long families;   ///< pair families formed with the knob on
        long long fallbacks;  ///< constellation-epochs elected per signal with the knob on
    };
    const std::vector<Case> cases{{{"L1C", "L2W"}, 1, 0},           // two bands: a pair
                                  {{"L1C", "L1W"}, 0, 1},           // two signals of one band: per signal
                                  {{"L1C"}, 0, 1},                  // one signal
                                  {{"L1C", "L1W", "L2W"}, 0, 1}};   // three signals
    int tag = 6000;
    for (const Case& c : cases) {
        const std::string what = c.signals.front() + "+" + (c.signals.size() > 1 ? c.signals[1] : "-")
                               + (c.signals.size() > 2 ? "+" + c.signals[2] : "");
        ChainKnobs kn;
        kn.family = "pair";
        const std::unique_ptr<GnssConfig> cfg_p = loadChainConfig(lm, kn, tag++);
        kn.family = "signal";
        const std::unique_ptr<GnssConfig> cfg_s = loadChainConfig(lm, kn, tag++);
        ASSERT_TRUE(cfg_p && cfg_s);
        NetworkRunContext ctx_p(*cfg_p, cfg_p->getNetworkConfig());
        NetworkRunContext ctx_s(*cfg_s, cfg_s->getNetworkConfig());
        ctx_p.entities.names.assign(w.names);
        ctx_s.entities.names.assign(w.names);
        const ChainEpoch e = handChainEpoch(w.names.size(), sats, c.signals);
        const ChainRun rp = runLiveChainElection(ctx_p, *cfg_p, w, e, quiet);
        const ChainRun rs = runLiveChainElection(ctx_s, *cfg_s, w, e, quiet);
        EXPECT_EQ(ctx_p.counters.eq34_pair_families, c.families) << what;
        EXPECT_EQ(ctx_p.counters.eq34_pair_fallbacks, c.fallbacks) << what;
        EXPECT_EQ(ctx_s.counters.eq34_pair_families, 0) << what;     // the knob off counts nothing
        EXPECT_EQ(ctx_s.counters.eq34_pair_fallbacks, 0) << what;
        EXPECT_EQ(ctx_p.counters.eq34_mismatch_epochs, 0) << what;
        // Every arc carries every signal here, so the pair family has no band-only vertex, and a
        // constellation elected per signal is the signal family whatever the knob says.
        EXPECT_EQ(ctx_p.counters.eq34_pair_ext_edges, 0) << what;
        EXPECT_EQ(ctx_p.counters.eq34_pair_band_only_comps, 0) << what;
        EXPECT_EQ(chainElectionDiff(ctx_p, ctx_s, rp.events, rs.events, rp.stations, rs.stations, rp.shared,
                                    rs.shared), "") << what;
        // One datum receiver (the coverage ties break by name), pinned on every band's receiver
        // phase bias, and a spanning tree per band: 3 stations + 4 satellites - 1 = 6 edges.
        std::set<std::string> rpb_hosts;
        std::size_t edges = 0;
        for (const NetStation& st : rp.stations) {
            if (!st.pinned_rpb_keys.empty()) {
                rpb_hosts.insert(st.name);
                EXPECT_EQ(st.pinned_rpb_keys.size(), c.signals.size()) << what << " " << st.name;
            }
            edges += st.pinned_amb_targets.size();
        }
        EXPECT_EQ(rpb_hosts, std::set<std::string>{"AAAA"}) << what;
        EXPECT_EQ(edges, 6u * c.signals.size()) << what;
        if (c.families == 1)   // a pair: the same tree edges on both bands
            for (const NetStation& st : rp.stations)
                for (const std::string& s : sats)
                    EXPECT_EQ(st.pinned_amb_targets.count(StateKeys::makeAmbiguityKey(s, "L1C")),
                              st.pinned_amb_targets.count(StateKeys::makeAmbiguityKey(s, "L2W")))
                        << st.name << " " << s;
    }
}


// ---- One pair family per configured pair (network.phase_datum_eq34_family_pairs; card NRF section 121) ----------

/// The record with its edges, components and chords ordered by group, each group's own order kept: two runs
/// whose families visit the groups in different orders (one pair family per configured pair against one family
/// per signal) record the same groups in different orders.
ChainEpochObs chainObsByGroup(const ChainEpochObs& o) {
    ChainEpochObs s = o;
    std::stable_sort(s.edges.begin(), s.edges.end(),
                     [](const ChainEdgeObs& a, const ChainEdgeObs& b) { return a.group < b.group; });
    std::stable_sort(s.comps.begin(), s.comps.end(),
                     [](const ChainComponentObs& a, const ChainComponentObs& b) { return a.group < b.group; });
    std::stable_sort(s.chords.begin(), s.chords.end(), [](const ChainChordCycle& a, const ChainChordCycle& b) {
        return std::make_pair(a.sat.substr(0, 1), a.signal) < std::make_pair(b.sat.substr(0, 1), b.signal);
    });
    return s;
}

/// The pinned satellites of a station on one signal of a constellation.
std::set<std::string> pinnedSatsOn(const NetStation& st, char cons, const std::string& signal) {
    std::set<std::string> out;
    for (const auto& [amb, target] : st.pinned_amb_targets) {
        const auto parts = StateKeys::parseAmbiguityKey(amb);
        if (parts && parts->satellite[0] == cons && parts->signal == signal) out.insert(parts->satellite);
    }
    return out;
}

// The formation rule: a constellation that tracks more than two phase signals forms one pair family per configured
// pair it tracks, a signal in no pair is elected per signal (a fallback), an empty list keeps today's rule, and two
// signals keep the pair family's own rule.  Every arc carries every signal here, so the families must give the
// per-signal election's outputs, and a pair pins the same tree edges on its two bands.
TEST(NetworkArcGraphOracle, ChainFamilyPairsFormOneFamilyPerConfiguredPair) {
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("fp_forms", spdlog::sinks_init_list{});
    ChainWorld w;
    w.names = {"AAAA", "BBBB", "CCCC"};
    const std::vector<std::string> sats{"E01", "E02", "E03", "E04"};
    const std::vector<std::string> both{"E:L1C/L5Q", "E:L1X/L5X"};
    struct Case {
        std::vector<std::string> signals;
        std::vector<std::string> pairs;    ///< network.phase_datum_eq34_family_pairs
        long long families;                ///< pair families formed
        long long fallbacks;               ///< constellation-epochs elected per signal, in part or whole
        std::vector<std::string> formed;   ///< the families as counted (the list armed only)
    };
    const std::vector<Case> cases{
        {{"L1C", "L1X", "L5Q", "L5X"}, both, 2, 0, {"E:L1C/L5Q", "E:L1X/L5X"}},              // four signals, two pairs
        {{"L1C", "L1X", "L5Q"}, both, 1, 1, {"E:L1C/L5Q", "E:L1X"}},                         // a pair without its partner
        {{"L1C", "L1X", "L5Q", "L5X"}, {"E:L1C/L5Q"}, 1, 1, {"E:L1C/L5Q", "E:L1X", "E:L5X"}},  // one pair listed
        {{"L1C", "L1X", "L5Q", "L5X"}, {}, 0, 1, {}},                                        // empty: per signal
        {{"L1C", "L5Q"}, {"E:L1X/L5X"}, 1, 0, {"E:L1C/L5Q"}}};                               // two signals: as before
    int tag = 7000;
    for (const Case& c : cases) {
        std::string what;
        for (const std::string& s : c.signals) what += s + " ";
        what += "with [";
        for (const std::string& p : c.pairs) what += p + " ";
        what += "]";
        ChainKnobs kp;
        kp.family = "pair";
        kp.family_pairs = c.pairs;
        ChainKnobs ks;
        ks.family = "signal";
        const std::unique_ptr<GnssConfig> cfg_p = loadChainConfig(lm, kp, tag++);
        const std::unique_ptr<GnssConfig> cfg_s = loadChainConfig(lm, ks, tag++);
        ASSERT_TRUE(cfg_p && cfg_s) << what;
        NetworkRunContext ctx_p(*cfg_p, cfg_p->getNetworkConfig());
        NetworkRunContext ctx_s(*cfg_s, cfg_s->getNetworkConfig());
        ctx_p.entities.names.assign(w.names);
        ctx_s.entities.names.assign(w.names);
        EXPECT_EQ(ctx_p.knobs.eq34_family_pairs.empty(), c.pairs.empty()) << what;
        const ChainEpoch e = handChainEpoch(w.names.size(), sats, c.signals, 'E');
        const ChainRun rp = runLiveChainElection(ctx_p, *cfg_p, w, e, quiet);
        const ChainRun rs = runLiveChainElection(ctx_s, *cfg_s, w, e, quiet);
        EXPECT_EQ(ctx_p.counters.eq34_pair_families, c.families) << what;
        EXPECT_EQ(ctx_p.counters.eq34_pair_fallbacks, c.fallbacks) << what;
        EXPECT_EQ(ctx_p.counters.eq34_mismatch_epochs, 0) << what;
        std::vector<std::string> formed;
        for (const auto& [f, n] : ctx_p.counters.eq34_family_epochs) {
            EXPECT_EQ(n, 1) << what << " " << f;
            formed.push_back(f);
        }
        std::vector<std::string> want = c.formed;
        std::sort(want.begin(), want.end());
        EXPECT_EQ(formed, want) << what;
        EXPECT_EQ(ctx_p.counters.eq34_family_lines, c.pairs.empty() ? 0 : 1) << what;
        EXPECT_EQ(chainElectionDiff(ctx_p, ctx_s, rp.events, rs.events, rp.stations, rs.stations, rp.shared,
                                    rs.shared), "") << what;
        // One datum receiver, pinned on every band's receiver phase bias, and a spanning tree per band:
        // 3 stations + 4 satellites - 1 = 6 edges.
        std::set<std::string> rpb_hosts;
        std::size_t edges = 0;
        for (const NetStation& st : rp.stations) {
            if (!st.pinned_rpb_keys.empty()) {
                rpb_hosts.insert(st.name);
                EXPECT_EQ(st.pinned_rpb_keys.size(), c.signals.size()) << what << " " << st.name;
            }
            edges += st.pinned_amb_targets.size();
        }
        EXPECT_EQ(rpb_hosts, std::set<std::string>{"AAAA"}) << what;
        EXPECT_EQ(edges, 6u * c.signals.size()) << what;
        for (const std::string& f : c.formed) {
            if (f.size() != 9) continue;   // a family of one band
            for (const NetStation& st : rp.stations)
                EXPECT_EQ(pinnedSatsOn(st, 'E', f.substr(2, 3)), pinnedSatsOn(st, 'E', f.substr(6, 3)))
                    << what << " " << f << " " << st.name;
        }
    }
}

// The oracle: on a two-mode Galileo world whose arcs carry both bands of their mode, the two configured pair
// families must give the per-signal election's outputs and observatory record (the family label aside), pin a
// full-rank forest per group and the same tree edges on each pair's two bands, and never fall back.
TEST(NetworkArcGraphOracle, ChainFamilyPairsEqualTheSignalFamilyOnTwoGalileoModes) {
    std::mt19937 rng(20261118u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("fp_equal", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_four = 0, n_pins = 0, n_pair_p = 0, n_fallback_s = 0, n_shared = 0;
    for (int lineage = 0; lineage < 16; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        kn.family = "pair";
        ChainWorld w = randomChainWorld(rng, ChainBands::TwoModes);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        ChainKnobs ks = kn, kp = kn;
        kp.family_pairs = {"E:L1C/L5Q", "E:L1X/L5X"};
        const std::unique_ptr<GnssConfig> cfg_s = loadChainConfig(lm, ks, 7100 + lineage);
        const std::unique_ptr<GnssConfig> cfg_p = loadChainConfig(lm, kp, 7200 + lineage);
        ASSERT_TRUE(cfg_s && cfg_p) << "lineage " << lineage;
        NetworkRunContext ctx_s(*cfg_s, cfg_s->getNetworkConfig());
        NetworkRunContext ctx_p(*cfg_p, cfg_p->getNetworkConfig());
        ctx_s.entities.names.assign(w.names);
        ctx_p.entities.names.assign(w.names);
        ASSERT_TRUE(ctx_s.knobs.eq34_pair_family && ctx_p.knobs.eq34_pair_family);
        ASSERT_TRUE(ctx_s.knobs.eq34_family_pairs.empty());
        ASSERT_EQ(ctx_p.knobs.eq34_family_pairs.count(System::Galileo), 1u);
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape, ChainBands::TwoModes);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx_s, ctx_p, /*mirror_gps=*/true, /*mirror_galileo=*/true, kTwoModeSignals);
            const ChainRun rs = runLiveChainElection(ctx_s, *cfg_s, w, e, quiet);
            const ChainRun rp = runLiveChainElection(ctx_p, *cfg_p, w, e, quiet);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_EQ(chainElectionDiff(ctx_s, ctx_p, rs.events, rp.events, rs.stations, rp.stations, rs.shared,
                                        rp.shared, /*compare_deseeded=*/false), "") << at;
            ASSERT_TRUE(rs.events.phase_datum.chain && rp.events.phase_datum.chain);
            // The same groups, recorded in the families' visit order: compared group by group.
            ASSERT_EQ(chainObsDiff(chainObsByGroup(*rs.events.phase_datum.chain),
                                   chainObsByGroup(*rp.events.phase_datum.chain)), "") << at;
            const ChainGroupArcs arcs = chainGroupArcs(e);
            for (const auto& [cons, sig] : kTwoModeSignals) {
                const auto it = arcs.find(std::string(1, cons) + "|" + sig);
                if (it == arcs.end()) continue;
                const std::string rpb = StateKeys::makeReceiverPhaseBiasKey(
                    systemName(cons == 'G' ? System::GPS : System::Galileo), sig);
                long long dim = 0, trees = 0;
                ASSERT_EQ(chainGroupPinProblem(it->first, it->second, rp.stations, rpb, dim, trees), "") << at;
                n_pins += dim;
            }
            n_four += (arcs.count("E|L1C") && arcs.count("E|L1X")) ? 1 : 0;
            for (const auto& [b1, b2] : {std::pair<std::string, std::string>{"L1C", "L5Q"}, {"L1X", "L5X"}})
                for (const NetStation& st : rp.stations) {
                    const std::set<std::string> on1 = pinnedSatsOn(st, 'E', b1);
                    ASSERT_EQ(on1, pinnedSatsOn(st, 'E', b2)) << at << " " << st.name << " " << b1;
                    n_shared += static_cast<long long>(on1.size());
                }
            ++n_epochs;
        }
        EXPECT_EQ(ctx_p.counters.eq34_pair_fallbacks, 0) << "lineage " << lineage;   // Galileo tracks 0, 2 or 4
        EXPECT_EQ(ctx_p.counters.eq34_pair_ext_edges, 0) << "lineage " << lineage;
        EXPECT_EQ(ctx_p.counters.eq34_pair_band_only_comps, 0) << "lineage " << lineage;
        n_pair_p += ctx_p.counters.eq34_pair_families;
        n_fallback_s += ctx_s.counters.eq34_pair_fallbacks;
    }
    EXPECT_GT(n_four, 300);        // epochs on which Galileo tracks both modes
    EXPECT_GT(n_fallback_s, 300);  // ... which the pair family alone elects per signal
    EXPECT_GT(n_pair_p, 900);
    EXPECT_GT(n_pins, 20000);
    EXPECT_GT(n_shared, 3000);
    std::cout << "[ NetworkArcGraphOracle ] configured pair families on two Galileo modes: " << n_epochs
              << " epochs (" << n_four << " with both modes), " << n_pair_p << " pair families against "
              << n_fallback_s << " per-signal fallbacks without the list, " << n_pins << " pins, " << n_shared
              << " Galileo tree edges pinned on both bands of a mode\n";
}

// With band-only arcs (an arc of either mode loses its E5a signal now and then) every group must still pin a
// full-rank forest, an arc both bands of a configured pair carry is pinned on both or on neither, and the band
// extension's work equals what the arcs alone say it is, summed over every pair family formed.
TEST(NetworkArcGraphOracle, ChainFamilyPairsPinFullRankWithBandOnlyArcs) {
    std::mt19937 rng(20261119u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("fp_rank", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_pins = 0, n_ext = 0, n_band_only_comps = 0, n_shared = 0, n_pair_epochs = 0;
    for (int lineage = 0; lineage < 16; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.family = "pair";
        kn.trace_chain = true;
        kn.family_pairs = {"E:L1C/L5Q", "E:L1X/L5X"};
        ChainWorld w = randomChainWorld(rng, ChainBands::TwoModesBandOnly);
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 7300 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape, ChainBands::TwoModesBandOnly);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx, ctx, /*mirror_gps=*/false, /*mirror_galileo=*/false, kTwoModeSignals);
            const long long mismatch0 = ctx.counters.eq34_mismatch_epochs;
            const long long ext0 = ctx.counters.eq34_pair_ext_edges;
            const long long bonly0 = ctx.counters.eq34_pair_band_only_comps;
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_EQ(ctx.counters.eq34_mismatch_epochs, mismatch0) << at;
            const ChainGroupArcs arcs = chainGroupArcs(e);
            for (const auto& [cons, sig] : kTwoModeSignals) {
                const auto it = arcs.find(std::string(1, cons) + "|" + sig);
                if (it == arcs.end()) continue;
                const std::string rpb = StateKeys::makeReceiverPhaseBiasKey(
                    systemName(cons == 'G' ? System::GPS : System::Galileo), sig);
                long long dim = 0, trees = 0;
                ASSERT_EQ(chainGroupPinProblem(it->first, it->second, r.stations, rpb, dim, trees), "") << at;
                n_pins += dim;
            }
            // The pair families this epoch formed: GPS when it tracks both bands (two signals), and each
            // configured Galileo pair whose two signals Galileo tracks with more than two signals in all, or
            // the only two it tracks.
            std::set<std::string> e_sigs;
            for (const char* s : {"L1C", "L5Q", "L1X", "L5X"})
                if (arcs.count(std::string("E|") + s)) e_sigs.insert(s);
            std::vector<std::pair<std::string, std::string>> fams;   // ("G|L1C", "G|L2W") ...
            if (arcs.count("G|L1C") && arcs.count("G|L2W")) fams.emplace_back("G|L1C", "G|L2W");
            for (const auto& [b1, b2] : {std::pair<std::string, std::string>{"L1C", "L5Q"}, {"L1X", "L5X"}}) {
                const bool tracked = e_sigs.count(b1) && e_sigs.count(b2);
                const bool two_only = e_sigs.size() == 2;   // the pair family's own rule
                if (tracked && (e_sigs.size() > 2 || two_only)) fams.emplace_back("E|" + b1, "E|" + b2);
            }
            long long want_ext = 0, want_comps = 0;
            for (const auto& [g1, g2] : fams) {
                ++n_pair_epochs;
                const auto& a1 = arcs.at(g1);
                const auto& a2 = arcs.at(g2);
                const char cons = g1[0];
                for (const NetStation& st : r.stations) {
                    const std::size_t i = static_cast<std::size_t>(&st - r.stations.data());
                    const std::set<std::string> on1 = pinnedSatsOn(st, cons, g1.substr(2));
                    const std::set<std::string> on2 = pinnedSatsOn(st, cons, g2.substr(2));
                    std::set<std::string> both1, both2;
                    for (const std::string& s : on1) if (a2.count({static_cast<int>(i), s})) both1.insert(s);
                    for (const std::string& s : on2) if (a1.count({static_cast<int>(i), s})) both2.insert(s);
                    ASSERT_EQ(both1, both2) << at << " " << g1 << " station " << st.name;
                    n_shared += static_cast<long long>(both1.size());
                    for (const std::string& s : on1)
                        if (!on2.count(s)) ASSERT_FALSE(a2.count({static_cast<int>(i), s})) << at << " " << g1 << " " << s;
                    for (const std::string& s : on2)
                        if (!on1.count(s)) ASSERT_FALSE(a1.count({static_cast<int>(i), s})) << at << " " << g2 << " " << s;
                }
                std::set<int> pair_sta;
                std::set<std::string> pair_sat;
                for (const auto& arc : a1)
                    if (a2.count(arc)) {
                        pair_sta.insert(arc.first);
                        pair_sat.insert(arc.second);
                    }
                const auto extension = [&](const std::set<std::pair<int, std::string>>& arcs_b) {
                    for (const ChainArcComponent& c : chainArcComponents(arcs_b)) {
                        long long free_v = 0;
                        for (int s : c.stations) free_v += pair_sta.count(s) ? 0 : 1;
                        for (const std::string& s : c.sats) free_v += pair_sat.count(s) ? 0 : 1;
                        if (free_v == 0) continue;
                        if (free_v < static_cast<long long>(c.stations.size() + c.sats.size())) want_ext += free_v;
                        else                                                                   ++want_comps;
                    }
                };
                extension(a1);
                extension(a2);
            }
            ASSERT_EQ(ctx.counters.eq34_pair_ext_edges - ext0, want_ext) << at;
            ASSERT_EQ(ctx.counters.eq34_pair_band_only_comps - bonly0, want_comps) << at;
            n_ext += want_ext;
            n_band_only_comps += want_comps;
            ++n_epochs;
        }
    }
    EXPECT_GT(n_pins, 20000);
    EXPECT_GT(n_shared, 3000);
    EXPECT_GT(n_ext, 300);              // band-only vertices attached under pair trees
    EXPECT_GT(n_pair_epochs, 1500);
    std::cout << "[ NetworkArcGraphOracle ] configured pair families with band-only arcs: " << n_epochs << " epochs, "
              << n_pair_epochs << " pair family-epochs, " << n_pins << " pins, " << n_shared
              << " tree edges pinned on both bands of a pair, " << n_ext << " extension edges, " << n_band_only_comps
              << " band-only components\n";
}


// ---------------------------------------------------------------------------------------------
// The kept row of the chain's event table (network.phase_datum_eq34_event_rows "kept").  An
// incumbent tree edge, in either direction, whose pinned life continues keeps its previous pin
// target and takes no frame step of its own.  Three proofs: random lineages, where the row's five
// conditions decide every pinned edge as stated and a held edge's step passes the shift walk
// exactly; a hand-built re-host that reverses a path of two edges; and a stale leveling carry that
// is pruned between two elections.
// ---------------------------------------------------------------------------------------------

/// The ledger of the epoch's arcs as the roster audit would have left it: an arc not yet admitted is
/// admitted with probability one half (generation 1, the epoch as its run start), and an admitted one
/// is sometimes reborn (the generation steps), starts a new run, goes into a gap or comes back from
/// one, or is flagged.  Applied to a context between two elections, as the audit of the epoch in
/// between.
void perturbChainLedger(std::mt19937& rng, const ChainEpoch& e, NetworkRunContext& ctx, long long epoch) {
    for (std::size_t i = 0; i < e.present.size(); ++i)
        for (const auto& [amb, pbkey] : e.cnd.usable_keys[i]) {
            const std::optional<ArcId> id = net::arcKey(static_cast<int>(i), amb);
            if (!id) continue;
            ArcRecord* r = net::get(ctx.entities.arcs, *id, &net::ArcState::ledger);
            if (r == nullptr) {
                if (!chance(rng, 0.5)) continue;
                ArcRecord& n = net::put(ctx.entities.arcs, *id, &net::ArcState::ledger);
                n.adm_generation       = 1;
                n.adm_state            = GnssProcessor::ArcState::Tracking;
                n.ep_adm_state_changed = epoch;
                n.ep_adm_run_start     = epoch;
                continue;
            }
            if (chance(rng, 0.03)) {   // reborn
                ++r->adm_generation;
                r->adm_state            = GnssProcessor::ArcState::Tracking;
                r->ep_adm_state_changed = epoch;
                r->ep_adm_run_start     = epoch;
            } else if (chance(rng, 0.03)) {   // a new run, or the gap and the return
                r->adm_state = r->adm_state == GnssProcessor::ArcState::Tracking
                                   ? GnssProcessor::ArcState::Gap : GnssProcessor::ArcState::Reentered;
                r->ep_adm_state_changed = epoch;
                if (r->adm_state == GnssProcessor::ArcState::Reentered) r->ep_adm_run_start = epoch + 1;
            }
            if (chance(rng, 0.01)) net::putAmbFlagEp(ctx.entities, static_cast<int>(i), amb) = epoch;
        }
}

/// What the kept row must decide for one pinned edge, in the order its conditions are tested.
enum class KeptWant : int { NotIncumbent = 0, Freed, RootChanged, NoTarget, NoLife, LifeEnded, Held, Count };

/// The state the kept row reads, as it stands before an election.
struct KeptBefore {
    std::map<std::string, std::string>                  anchor;       ///< "<sat>_<signal>" -> the station hosting the satellite
    std::map<std::pair<int, std::string>, std::string>  rx_parent;    ///< (station, "G|L1C") -> the satellite above the station
    std::map<std::string, std::string>                  root;         ///< "<sat>_<signal>" -> the remembered datum receiver
    std::map<std::pair<int, std::string>, double>       prev_target;
    std::map<std::pair<int, std::string>, ArcLifeStamp> pin_life;
    std::map<std::pair<int, std::string>, ArcLifeStamp> now;          ///< the stamp of every arc of the epoch
};

KeptBefore keptBefore(const NetworkRunContext& ctx, const ChainEpoch& e) {
    KeptBefore b;
    b.anchor = net::sigMap(ctx.entities.sat_signals, &net::SatSignalState::anchor_incumbent, '_');
    b.root   = net::sigMap(ctx.entities.sat_signals, &net::SatSignalState::eq34_sat_root, '_');
    net::forEach(ctx.entities.stations, &net::StationState::signals, &net::StationSignalState::eq34_rx_parent,
                 [&](const StationId& id, const std::string& family, const std::string& sat) {
                     b.rx_parent[{id.index, family}] = sat;
                 });
    b.prev_target = net::arcAmbMap(ctx.entities.arcs, &net::ArcState::eq34_prev_target);
    b.pin_life    = net::arcAmbMap(ctx.entities.arcs, &net::ArcState::eq34_pin_life);
    for (std::size_t i = 0; i < e.present.size(); ++i)
        for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
            if (const std::optional<ArcId> id = net::arcKey(static_cast<int>(i), amb))
                b.now[{static_cast<int>(i), amb}] = arcLifeStamp(ctx, *id);
    return b;
}

/// The pinned life of an arc continues (the stated rule, restated apart from the production function).
bool keptLifeContinues(const ArcLifeStamp& at_pin, const ArcLifeStamp& now) {
    if (at_pin.flag_ep != now.flag_ep) return false;
    if (at_pin.adm_generation == now.adm_generation && at_pin.adm_run_start == now.adm_run_start) return true;
    return at_pin.adm_run_start < 0 && now.adm_run_start >= 0 && now.adm_generation >= at_pin.adm_generation;
}

/// The row's decision for an edge of the observatory's record, from the state before the election.
KeptWant keptWant(const KeptBefore& b, const ChainEdgeObs& o, const std::set<std::pair<int, std::string>>& freed) {
    const std::string amb = StateKeys::makeAmbiguityKey(o.sat, o.signal);
    const std::pair<int, std::string> key{o.station, amb};
    const auto a  = b.anchor.find(amb);
    const auto rp = b.rx_parent.find({o.station, o.group});
    const bool was_sat = a != b.anchor.end() && a->second == o.station_name;
    const bool was_rx  = rp != b.rx_parent.end() && rp->second == o.sat;
    if (!was_sat && !was_rx) return KeptWant::NotIncumbent;
    if (freed.count(key)) return KeptWant::Freed;
    if (o.sat_is_child) {
        const auto root = b.root.find(amb);
        if (root != b.root.end() && root->second != o.r1) return KeptWant::RootChanged;
    }
    if (!b.prev_target.count(key)) return KeptWant::NoTarget;
    const auto life = b.pin_life.find(key);
    if (life == b.pin_life.end()) return KeptWant::NoLife;
    if (!keptLifeContinues(life->second, b.now.at(key))) return KeptWant::LifeEnded;
    return KeptWant::Held;
}

/// The kept row's tallies.
struct KeptTally {
    long long held{0}, flipped{0}, unknown{0}, whole{0}, frac{0}, rehost{0};
    long long freed{0}, root{0}, target{0}, life{0}, ended{0};
};

KeptTally keptTally(const NetworkRunContext& ctx) {
    const auto& c = ctx.counters;
    return KeptTally{c.eq34_kept_held, c.eq34_kept_flipped, c.eq34_kept_unknown, c.eq34_kept_step_whole,
                     c.eq34_kept_step_frac, c.eq34_kept_rehost, c.eq34_kept_not_freed, c.eq34_kept_not_root,
                     c.eq34_kept_not_target, c.eq34_kept_not_life, c.eq34_kept_not_ended};
}

KeptTally operator-(const KeptTally& a, const KeptTally& b) {
    return KeptTally{a.held - b.held, a.flipped - b.flipped, a.unknown - b.unknown, a.whole - b.whole,
                     a.frac - b.frac, a.rehost - b.rehost, a.freed - b.freed, a.root - b.root,
                     a.target - b.target, a.life - b.life, a.ended - b.ended};
}

TEST(NetworkArcGraphOracle, KeptRowHoldsAnIncumbentTreeEdgeByArcIdentity) {
    std::mt19937 rng(20261104u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_kept_identity", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_edges = 0, n_held = 0, n_flipped = 0, n_unknown = 0, n_whole = 0, n_frac = 0;
    long long n_rehost = 0, n_reref_passed = 0, n_reref_held = 0, n_rpb_known = 0;
    std::array<long long, static_cast<std::size_t>(KeptWant::Count)> n_want{};
    for (int lineage = 0; lineage < 24; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        kn.rows = {"kept"};
        kn.family = lineage % 2 ? "pair" : "signal";
        const ChainBands mode = lineage % 2 ? ChainBands::BandOnly : ChainBands::Mixed;
        ChainWorld w = randomChainWorld(rng, mode);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 7000 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        ASSERT_TRUE(cfg->networkPhaseDatumEq34EventRowArmed("kept")) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_TRUE(ctx.knobs.eq34_row_kept);
        ASSERT_EQ(ctx.knobs.eq34_pair_family, lineage % 2 == 1);
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape, mode);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx, ctx);
            perturbChainLedger(rng, e, ctx, ep);
            std::set<std::pair<int, std::string>> freed;   // the free-epoch latch of the epoch
            for (std::size_t i = 0; i < e.present.size(); ++i)
                for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
                    if (e.cnd.union_keys.count(amb) && chance(rng, 0.03)) freed.insert({static_cast<int>(i), amb});
            const KeptBefore before = keptBefore(ctx, e);
            const KeptTally tally0 = keptTally(ctx);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet, freed);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_TRUE(r.events.phase_datum.chain) << at;
            const ChainEpochObs& obs = *r.events.phase_datum.chain;
            std::array<long long, static_cast<std::size_t>(KeptWant::Count)> want{};
            KeptTally legacy{};   // the as-built facts of the held edges, as the record states them
            for (const ChainEdgeObs& o : obs.edges) {
                const KeptWant verdict = keptWant(before, o, freed);
                ++want[static_cast<std::size_t>(verdict)];
                ASSERT_EQ(o.incumbent_same || o.incumbent_flipped, verdict != KeptWant::NotIncumbent) << at;
                ASSERT_EQ(o.row_armed, verdict == KeptWant::Held) << at << " " << o.group << " " << o.station_name << " " << o.sat;
                if (verdict != KeptWant::Held) {   // an edge the row does not hold is the as-built edge
                    ASSERT_EQ(o.legacy_known, o.known) << at;
                    ASSERT_TRUE(sameOrNan(o.legacy_pinmove_m, o.pinmove_m)) << at;
                    ASSERT_TRUE(sameOrNan(o.legacy_target_m, o.target_m)) << at;
                    continue;
                }
                const std::string amb = StateKeys::makeAmbiguityKey(o.sat, o.signal);
                const std::pair<int, std::string> key{o.station, amb};
                // The held edge: the previous target, no displacement, a known step, no host change.
                ASSERT_EQ(o.target_m, before.prev_target.at(key)) << at;
                ASSERT_EQ(o.pinmove_m, 0.0) << at;
                ASSERT_TRUE(o.known) << at;
                ASSERT_FALSE(o.edge_changed) << at;
                ASSERT_EQ(r.stations[static_cast<std::size_t>(o.station)].pinned_amb_targets.at(amb), o.target_m) << at;
                // Its child takes the parent's step exactly, and an unknown parent step passes down.
                const ChainEdgeObs* up = nullptr;   // the edge that attached the parent vertex (none: the root)
                for (const ChainEdgeObs& p : obs.edges)
                    if (p.group == o.group && p.child == o.parent) { up = &p; break; }
                const bool parent_known = up == nullptr || !std::isnan(up->step_m);
                ASSERT_EQ(std::isnan(o.step_m), !parent_known) << at;
                if (parent_known) ASSERT_EQ(o.step_m, -(up == nullptr ? 0.0 : up->step_m)) << at;
                if (o.sat_is_child) {
                    const bool reref = r.events.phase_datum.eq34_reref.count({o.sat, o.signal}) != 0;
                    ASSERT_EQ(reref, !parent_known) << at;
                    (reref ? n_reref_passed : n_reref_held) += 1;
                } else {
                    n_rpb_known += parent_known ? 1 : 0;
                }
                // The as-built facts the record keeps, tallied the way the row counts them.
                if (o.incumbent_flipped) ++legacy.flipped;
                if (!o.legacy_known) {
                    ++legacy.unknown;
                } else if (o.legacy_pinmove_m != 0.0) {
                    const double cyc = o.legacy_pinmove_m / o.lambda_m;
                    (std::abs(cyc - std::round(cyc)) <= 1e-6 ? legacy.whole : legacy.frac) += 1;
                }
                const auto a  = before.anchor.find(amb);
                const auto rp = before.rx_parent.find({o.station, o.group});
                const bool changed = o.sat_is_child ? (a != before.anchor.end() && a->second != o.station_name)
                                                    : (rp != before.rx_parent.end() && rp->second != o.sat);
                if (changed) ++legacy.rehost;
            }
            // The tallies account for every incumbent arc of the tree, held or not, by cause.
            const KeptTally d = keptTally(ctx) - tally0;
            ASSERT_EQ(d.held, want[static_cast<std::size_t>(KeptWant::Held)]) << at;
            ASSERT_EQ(d.freed, want[static_cast<std::size_t>(KeptWant::Freed)]) << at;
            ASSERT_EQ(d.root, want[static_cast<std::size_t>(KeptWant::RootChanged)]) << at;
            ASSERT_EQ(d.target, want[static_cast<std::size_t>(KeptWant::NoTarget)]) << at;
            ASSERT_EQ(d.life, want[static_cast<std::size_t>(KeptWant::NoLife)]) << at;
            ASSERT_EQ(d.ended, want[static_cast<std::size_t>(KeptWant::LifeEnded)]) << at;
            ASSERT_EQ(d.flipped, legacy.flipped) << at;
            ASSERT_EQ(d.unknown, legacy.unknown) << at;
            ASSERT_EQ(d.whole, legacy.whole) << at;
            ASSERT_EQ(d.frac, legacy.frac) << at;
            ASSERT_EQ(d.rehost, legacy.rehost) << at;
            ASSERT_EQ(d.held + d.freed + d.root + d.target + d.life + d.ended,
                      static_cast<long long>(obs.edges.size()) - want[static_cast<std::size_t>(KeptWant::NotIncumbent)]) << at;
            // Every pinned edge, held or not, leaves its life stamp for the next election.
            ASSERT_EQ(net::arcAmbMap(ctx.entities.arcs, &net::ArcState::eq34_pin_life).size(), obs.edges.size()) << at;
            n_edges += static_cast<long long>(obs.edges.size());
            for (std::size_t k = 0; k < want.size(); ++k) n_want[k] += want[k];
            n_held += d.held; n_flipped += d.flipped; n_unknown += d.unknown; n_whole += d.whole;
            n_frac += d.frac; n_rehost += d.rehost;
            ++n_epochs;
        }
    }
    // The case bites: edges are held, among them reversed arcs and arcs the as-built rule would have
    // re-referenced, and every cause that keeps an incumbent arc from being held is reached.
    EXPECT_GT(n_held, 15000);
    EXPECT_GT(n_flipped, 1000);
    EXPECT_GT(n_unknown, 800);
    EXPECT_GT(n_whole, 2500);
    EXPECT_GT(n_frac, 2000);
    EXPECT_GT(n_rehost, 1000);
    EXPECT_GT(n_reref_passed, 1000);   // an unknown parent step reaches a held satellite child ...
    EXPECT_GT(n_reref_held, 1800);     // ... and a known one leaves it out of the re-references
    EXPECT_GT(n_rpb_known, 2800);
    for (KeptWant k : {KeptWant::Freed, KeptWant::RootChanged, KeptWant::NoTarget, KeptWant::LifeEnded})
        EXPECT_GT(n_want[static_cast<std::size_t>(k)], 400) << static_cast<int>(k);
    EXPECT_GT(n_want[static_cast<std::size_t>(KeptWant::NoLife)], 100);
    std::cout << "[ NetworkArcGraphOracle ] kept row: " << n_epochs << " epochs, " << n_edges << " pinned edges, " << n_held << " held (" << n_flipped
              << " reversed; as-built step unknown " << n_unknown << ", whole " << n_whole << ", fractional "
              << n_frac << ", host change " << n_rehost << "); not held: freed "
              << n_want[static_cast<std::size_t>(KeptWant::Freed)] << ", root changed "
              << n_want[static_cast<std::size_t>(KeptWant::RootChanged)] << ", no previous target "
              << n_want[static_cast<std::size_t>(KeptWant::NoTarget)] << ", no pin life "
              << n_want[static_cast<std::size_t>(KeptWant::NoLife)] << ", life ended "
              << n_want[static_cast<std::size_t>(KeptWant::LifeEnded)] << "; held satellite children re-referenced "
              << n_reref_passed << " (unknown parent step) and kept " << n_reref_held << "\n";
}

/// A hand-built epoch of one GPS signal: the listed (station, satellite) arcs, every one a graph arc.
ChainEpoch arcsChainEpoch(std::size_t n_sta, const std::vector<std::pair<int, std::string>>& arcs,
                          const std::string& signal = "L1C") {
    ChainEpoch e;
    e.present.assign(n_sta, true);
    e.cnd.sat_el.resize(n_sta);
    e.cnd.usable_keys.resize(n_sta);
    for (std::size_t i = 0; i < n_sta; ++i) e.cnd.cover['G'][i] = 1;
    for (const auto& [i, sat] : arcs) {
        const std::string amb = StateKeys::makeAmbiguityKey(sat, signal);
        e.cnd.sat_el[static_cast<std::size_t>(i)][sat] = 45.0;
        e.cnd.usable_keys[static_cast<std::size_t>(i)][amb] = StateKeys::makeSatPhaseBiasKey(sat, signal);
        e.cnd.union_keys[amb] = StateKeys::makeSatPhaseBiasKey(sat, signal);
    }
    return e;
}

/// One run context for a hand-built case: the chain on the float vehicle, the carry shift on, the
/// first station the datum receiver, with the kept row armed or not.
struct KeptBed {
    std::unique_ptr<GnssConfig>        cfg;
    std::unique_ptr<NetworkRunContext> ctx;
    ChainWorld                         world;
    std::shared_ptr<spdlog::logger>    log = std::make_shared<spdlog::logger>("ird4_kept_bed", spdlog::sinks_init_list{});

    /// One election; @p freed is the epoch's free-epoch latch, (station, ambiguity key); @p now_s the
    /// epoch's continuous GPS seconds.
    ChainRun elect(const ChainEpoch& e, const std::set<std::pair<int, std::string>>& freed = {}, double now_s = 0.0) {
        return runLiveChainElection(*ctx, *cfg, world, e, log, freed, now_s);
    }
};

KeptBed makeKeptBed(LogManager& lm, bool armed, int tag, const std::vector<std::string>& names) {
    ChainKnobs kn;
    kn.trace_chain = true;
    kn.carry_shift = true;
    kn.preferred   = names.front();
    if (armed) kn.rows = {"kept"};
    else       kn.float_vehicle = true;
    KeptBed bed;
    bed.world.names = names;
    bed.cfg = loadChainConfig(lm, kn, tag);
    if (bed.cfg) {
        bed.ctx = std::make_unique<NetworkRunContext>(*bed.cfg, bed.cfg->getNetworkConfig());
        bed.ctx->entities.names.assign(names);
    }
    return bed;
}

/// The leveling carry a chord left on an arc that is a tree edge now.  A pinned arc is never
/// harvested, so such a carry is stale.
void putStaleCarry(NetworkRunContext& ctx, int sta, const std::string& sat, const std::string& sig, double value_abs) {
    LocalCarry lc{};
    lc.value_abs = value_abs;
    lc.var       = 1e-4;
    net::putArc(ctx.entities, std::make_tuple(sta, sat, sig), &net::ArcState::amb) = lc;
}

void putPrevTarget(NetworkRunContext& ctx, int sta, const std::string& sat, const std::string& sig, double target) {
    net::putArcAmb(ctx.entities, sta, StateKeys::makeAmbiguityKey(sat, sig), &net::ArcState::eq34_prev_target) = target;
}

const ChainEdgeObs* keptEdge(const ChainEpochObs& obs, int station, const std::string& sat) {
    for (const ChainEdgeObs& o : obs.edges)
        if (o.station == station && o.sat == sat) return &o;
    return nullptr;
}

TEST(NetworkArcGraphOracle, KeptRowKeepsTheTargetsOfAReversedPathAndTheFragmentTakesTheNewEdgesStep) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const std::string rpb = StateKeys::makeReceiverPhaseBiasKey(systemName(System::GPS), "L1C");
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "kept row on" : "kept row off";
        KeptBed bed = makeKeptBed(lm, armed, 8100 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        ASSERT_EQ(bed.ctx->knobs.eq34_row_kept, armed) << what;
        // Epoch 1: the path A - G01 - B - G02 - C rooted at A.
        const ChainRun r1 = bed.elect(arcsChainEpoch(3, {{0, "G01"}, {1, "G01"}, {1, "G02"}, {2, "G02"}}));
        ASSERT_TRUE(r1.events.phase_datum.chain) << what;
        EXPECT_EQ(r1.events.phase_datum.chain->edges.size(), 4u) << what;
        EXPECT_EQ(net::arcAmbMap(bed.ctx->entities.arcs, &net::ArcState::eq34_pin_life).size(), armed ? 4u : 0u) << what;
        // The pins' integers the history left, and the stale chord carries of the second epoch's arcs.
        putPrevTarget(*bed.ctx, 0, "G01", "L1C", 2.0 * lam);
        putPrevTarget(*bed.ctx, 1, "G01", "L1C", -4.0 * lam);
        putPrevTarget(*bed.ctx, 1, "G02", "L1C", 7.0 * lam);
        putPrevTarget(*bed.ctx, 2, "G02", "L1C", -1.0 * lam);
        putStaleCarry(*bed.ctx, 0, "G02", "L1C", 5.3 * lam);   // the arc that joins the tree
        putStaleCarry(*bed.ctx, 1, "G02", "L1C", 9.2 * lam);   // an arc that is a tree edge, reversed
        putStaleCarry(*bed.ctx, 2, "G02", "L1C", -3.1 * lam);  // an arc that is a tree edge, as before
        // Epoch 2: A loses G01 and sees G02.  The fragment G01 - B - G02 - C re-attaches through the
        // one new edge A - G02, and the path B - G02, G01 - B reverses.
        const ChainRun r2 = bed.elect(arcsChainEpoch(3, {{0, "G02"}, {1, "G01"}, {1, "G02"}, {2, "G02"}}));
        ASSERT_TRUE(r2.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r2.events.phase_datum.chain;
        const ChainEdgeObs* up = keptEdge(obs, 0, "G02");   // the new edge
        const ChainEdgeObs* b2 = keptEdge(obs, 1, "G02");   // reversed: B now hangs under G02
        const ChainEdgeObs* b1 = keptEdge(obs, 1, "G01");   // reversed: G01 now hangs under B
        const ChainEdgeObs* c2 = keptEdge(obs, 2, "G02");   // as before: C under G02
        ASSERT_TRUE(up && b2 && b1 && c2) << what;
        ASSERT_EQ(obs.edges.size(), 4u) << what;
        EXPECT_FALSE(up->incumbent_same || up->incumbent_flipped) << what;
        EXPECT_TRUE(b2->incumbent_flipped && b1->incumbent_flipped && c2->incumbent_same) << what;
        // The new edge is a re-host with its own step in both runs: the target of its chord carry,
        // the displacement the difference of the two.
        EXPECT_TRUE(up->edge_changed && up->known && !up->row_armed) << what;
        EXPECT_NEAR(up->target_m, 5.0 * lam, 1e-12) << what;
        const double m = up->pinmove_m;
        EXPECT_NEAR(m, -0.3 * lam, 1e-12) << what;
        EXPECT_EQ(up->step_m, -m) << what;
        const auto& c = bed.ctx->counters;
        if (!armed) {
            // The as-built rule keys an edge on its child's parent, so a reversed arc reads as a re-host.
            EXPECT_TRUE(b2->edge_changed && b1->edge_changed) << what;
            EXPECT_FALSE(b2->row_armed || b1->row_armed || c2->row_armed) << what;
            // ... which takes its target minus the stale carry, or has no carry and an unknown step ...
            EXPECT_NEAR(b2->target_m, 9.0 * lam, 1e-12) << what;
            EXPECT_NEAR(b2->pinmove_m, -0.2 * lam, 1e-12) << what;
            EXPECT_FALSE(b1->known) << what;
            EXPECT_EQ(b1->target_m, 0.0) << what;
            // ... and the arc that kept its direction re-reads its target from the stale carry too.
            EXPECT_NEAR(c2->target_m, -3.0 * lam, 1e-12) << what;
            EXPECT_NEAR(c2->pinmove_m, -2.0 * lam, 1e-12) << what;
            // The unknown step re-references G01, the subtree below the reversed edge.
            EXPECT_EQ(r2.events.phase_datum.eq34_reref, (std::set<std::pair<std::string, std::string>>{{"G01", "L1C"}})) << what;
            EXPECT_TRUE(net::arcAmbMap(bed.ctx->entities.arcs, &net::ArcState::eq34_pin_life).empty()) << what;
            EXPECT_EQ(c.eq34_kept_held + c.eq34_kept_not_life + c.eq34_kept_not_target, 0) << what;   // nothing moves
        } else {
            // The reversed arcs and the arc that kept its direction hold their targets, with no displacement.
            EXPECT_EQ(b2->target_m, 7.0 * lam) << what;
            EXPECT_EQ(b1->target_m, -4.0 * lam) << what;
            EXPECT_EQ(c2->target_m, -1.0 * lam) << what;
            for (const ChainEdgeObs* h : {b2, b1, c2}) {
                EXPECT_TRUE(h->row_armed) << what;
                EXPECT_EQ(h->pinmove_m, 0.0) << what;
                EXPECT_TRUE(h->known) << what;
                EXPECT_FALSE(h->edge_changed) << what;
            }
            // The observatory still names what the as-built rule would have done to them.
            EXPECT_TRUE(b2->edge_changed == false && b2->legacy_known);
            EXPECT_NEAR(b2->legacy_target_m, 9.0 * lam, 1e-12) << what;
            EXPECT_NEAR(b2->legacy_pinmove_m, -0.2 * lam, 1e-12) << what;
            EXPECT_FALSE(b1->legacy_known) << what;
            EXPECT_EQ(b1->legacy_target_m, 0.0) << what;
            EXPECT_NEAR(c2->legacy_pinmove_m, -2.0 * lam, 1e-12) << what;
            EXPECT_EQ(b2->cause, ChainLegacyCause::RehostCarry) << what;
            EXPECT_EQ(b1->cause, ChainLegacyCause::RehostCold) << what;
            EXPECT_EQ(c2->cause, ChainLegacyCause::SameEdge) << what;
            // (None of the arcs was held at an earlier observed epoch, so the as-built step is the draft's own.)
            EXPECT_TRUE(chainKeptEdgeMoved(*b2, nullptr) && chainKeptEdgeMoved(*b1, nullptr)
                        && chainKeptEdgeMoved(*c2, nullptr)) << what;
            EXPECT_FALSE(chainKeptEdgeMoved(*up, nullptr)) << what;
            // No re-reference comes from them, and the fragment's steps are the new edge's step
            // propagated with alternating signs: G02 -m, B and C +m, G01 -m.
            EXPECT_TRUE(r2.events.phase_datum.eq34_reref.empty()) << what;
            EXPECT_EQ(b2->step_m, m) << what;
            EXPECT_EQ(c2->step_m, m) << what;
            EXPECT_EQ(b1->step_m, -m) << what;
            EXPECT_EQ(obs.shift_sat, (std::map<std::pair<std::string, std::string>, double>{
                {{"G01", "L1C"}, -m}, {{"G02", "L1C"}, -m}}));
            EXPECT_EQ(obs.shift_rpb, (std::map<std::pair<int, std::string>, double>{{{1, rpb}, m}, {{2, rpb}, m}}));
            // The pin lives of this election are remembered for the next, held edges and the new edge alike.
            EXPECT_EQ(net::arcAmbMap(bed.ctx->entities.arcs, &net::ArcState::eq34_pin_life).size(), 4u) << what;
            // The tallies: three incumbent arcs held, two of them reversed, one with an unknown
            // as-built step, one a whole-cycle step and one a fractional step, two read as a host change.
            EXPECT_EQ(c.eq34_kept_held, 3) << what;
            EXPECT_EQ(c.eq34_kept_flipped, 2) << what;
            EXPECT_EQ(c.eq34_kept_unknown, 1) << what;
            EXPECT_EQ(c.eq34_kept_step_whole, 1) << what;
            EXPECT_EQ(c.eq34_kept_step_frac, 1) << what;
            EXPECT_EQ(c.eq34_kept_rehost, 2) << what;
            EXPECT_EQ(c.eq34_kept_not_freed + c.eq34_kept_not_root + c.eq34_kept_not_target + c.eq34_kept_not_life
                      + c.eq34_kept_not_ended, 0) << what;
            // The held targets are what the next election reads as the previous ones.
            EXPECT_EQ(net::arcAmbMap(bed.ctx->entities.arcs, &net::ArcState::eq34_prev_target).at({1, "G02_L1C"}), 7.0 * lam) << what;
        }
        EXPECT_EQ(c.eq34_mismatch_epochs, 0) << what;
    }
}

TEST(NetworkArcGraphOracle, KeptRowHasNoPruneFallbackToZero) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    // The path A - G01 - B - G02, the same three arcs at every election.
    const ChainEpoch e = arcsChainEpoch(2, {{0, "G01"}, {1, "G01"}, {1, "G02"}});
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "kept row on" : "kept row off";
        KeptBed bed = makeKeptBed(lm, armed, 8200 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        const auto prevTarget = [&](int sta, const std::string& sat) {
            return net::arcAmbMap(bed.ctx->entities.arcs, &net::ArcState::eq34_prev_target)
                .at({sta, StateKeys::makeAmbiguityKey(sat, "L1C")});
        };
        bed.elect(e);   // epoch 1
        putPrevTarget(*bed.ctx, 0, "G01", "L1C", 2.0 * lam);
        putPrevTarget(*bed.ctx, 1, "G01", "L1C", 4.0 * lam);
        putPrevTarget(*bed.ctx, 1, "G02", "L1C", -3.0 * lam);
        // A chord left a carry on the arc B - G01 before it became a tree edge, and it is not refreshed.
        putStaleCarry(*bed.ctx, 1, "G01", "L1C", 6.1 * lam);
        const ChainRun r2 = bed.elect(e);
        ASSERT_TRUE(r2.events.phase_datum.chain) << what;
        const ChainEdgeObs* a1 = keptEdge(*r2.events.phase_datum.chain, 0, "G01");
        const ChainEdgeObs* b1 = keptEdge(*r2.events.phase_datum.chain, 1, "G01");
        const ChainEdgeObs* b2 = keptEdge(*r2.events.phase_datum.chain, 1, "G02");
        ASSERT_TRUE(a1 && b1 && b2) << what;
        EXPECT_TRUE(a1->incumbent_same && b1->incumbent_same && b2->incumbent_same) << what;
        if (armed) {
            EXPECT_EQ(b1->target_m, 4.0 * lam) << what;     // the carry's rounded integer is not read
            EXPECT_EQ(b1->pinmove_m, 0.0) << what;
            EXPECT_EQ(a1->target_m, 2.0 * lam) << what;
            EXPECT_EQ(b2->target_m, -3.0 * lam) << what;
        } else {
            EXPECT_NEAR(b1->target_m, 6.0 * lam, 1e-12) << what;     // the target moves to the rounded carry
            EXPECT_NEAR(b1->pinmove_m, 2.0 * lam, 1e-12) << what;
            EXPECT_EQ(a1->target_m, 0.0) << what;                    // an arc with no carry falls to 0
            EXPECT_NEAR(a1->pinmove_m, -2.0 * lam, 1e-12) << what;
        }
        // The carry is pruned (a horizon after its chord became a tree edge); the next election.
        net::dropArc(bed.ctx->entities.arcs, std::make_tuple(1, std::string("G01"), std::string("L1C")), &net::ArcState::amb);
        const ChainRun r3 = bed.elect(e);
        ASSERT_TRUE(r3.events.phase_datum.chain) << what;
        const ChainEpochObs& obs3 = *r3.events.phase_datum.chain;
        b1 = keptEdge(obs3, 1, "G01");
        ASSERT_TRUE(b1) << what;
        if (armed) {
            EXPECT_EQ(b1->target_m, 4.0 * lam) << what;     // stays the previous target
            EXPECT_EQ(b1->pinmove_m, 0.0) << what;
            EXPECT_TRUE(b1->known && b1->row_armed) << what;
            EXPECT_EQ(prevTarget(1, "G01"), 4.0 * lam) << what;
            // Three incumbent arcs held at each election; the as-built steps were whole cycles
            // (the arcs without a carry falling to 0, and the arc with the stale carry moving to it).
            const auto& c = bed.ctx->counters;
            EXPECT_EQ(c.eq34_kept_held, 6) << what;
            EXPECT_EQ(c.eq34_kept_step_whole, 6) << what;
            EXPECT_EQ(c.eq34_kept_step_frac + c.eq34_kept_unknown + c.eq34_kept_flipped + c.eq34_kept_rehost, 0) << what;
        } else {
            EXPECT_EQ(b1->target_m, 0.0) << what;           // the prune fallback: back to the first-sighting 0
            EXPECT_NEAR(b1->pinmove_m, -6.0 * lam, 1e-12) << what;   // a whole integer re-pinned
            EXPECT_TRUE(b1->known) << what;                 // a known step the shift walk passes
            EXPECT_EQ(prevTarget(1, "G01"), 0.0) << what;
            EXPECT_TRUE(net::arcAmbMap(bed.ctx->entities.arcs, &net::ArcState::eq34_pin_life).empty()) << what;
            EXPECT_EQ(bed.ctx->counters.eq34_kept_held, 0) << what;
        }
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

TEST(NetworkArcGraphOracle, KeptRowAndAnEpochWithheldRightAfterAnArcsReturn) {
    // The path A - G01 - B - G02.  The arc B - G02 is away at epochs 4 and 5, back at 6 as a tree edge; the election of
    // 7 runs and the epoch is withheld, so the roster audit never sees it; 8 and 9 are accepted.  The arc's phase never
    // broke after 6: the ledger dates its run once, at the return, and every election holds the edge.  The control
    // dates the run again at 8, where the ledger's state changed, as the stamp read it before: the election of 9 lets
    // the edge go and reads its target again from the carry of the time before the pin.
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const ChainEpoch whole = arcsChainEpoch(2, {{0, "G01"}, {1, "G01"}, {1, "G02"}});
    const ChainEpoch away  = arcsChainEpoch(2, {{0, "G01"}, {1, "G01"}});
    for (const bool from_return : {false, true}) {
        const std::string what = from_return ? "dated once" : "the control, dated twice";
        KeptBed bed = makeKeptBed(lm, true, 8300 + (from_return ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        ASSERT_TRUE(bed.ctx->knobs.eq34_row_kept) << what;
        const auto& c = bed.ctx->counters;
        for (long long ep = 1; ep <= 10; ++ep) {
            const std::string at = what + ", epoch " + std::to_string(ep);
            const double now_s = 30.0 * static_cast<double>(ep);
            const bool out = ep == 4 || ep == 5;
            bed.ctx->arc_ledger.beginEpoch(ep, now_s);
            if (ep == 9) {
                // The integer the edge was pinned at, and the stale chord carry the as-built rule re-reads.
                putPrevTarget(*bed.ctx, 1, "G02", "L1C", 5.0 * lam);
                putStaleCarry(*bed.ctx, 1, "G02", "L1C", 8.2 * lam);
                const auto id = net::arcKey({1, "G02", "L1C"});
                ASSERT_TRUE(id.has_value()) << at;
                ArcRecord& rec = net::put(bed.ctx->entities.arcs, *id, &net::ArcState::ledger);
                EXPECT_EQ(rec.ep_adm_run_start, 7) << at;       // the epoch after the return
                EXPECT_EQ(rec.ep_adm_state_changed, 8) << at;   // Tracking, one accepted epoch late
                if (!from_return) rec.ep_adm_run_start = rec.ep_adm_state_changed;
            }
            const ChainRun r = bed.elect(out ? away : whole, {}, now_s);
            ASSERT_TRUE(r.events.phase_datum.chain) << at;
            const ChainEdgeObs* e = keptEdge(*r.events.phase_datum.chain, 1, "G02");
            ASSERT_EQ(e != nullptr, !out) << at;
            if (ep == 7 || ep == 8) EXPECT_TRUE(e->row_armed) << at;   // the first election after the return holds it
            if (ep == 9) {
                EXPECT_TRUE(e->incumbent_same) << at;
                EXPECT_EQ(e->row_armed, from_return) << at;
                EXPECT_NEAR(e->target_m, (from_return ? 5.0 : 8.0) * lam, 1e-12) << at;
                EXPECT_NEAR(e->pinmove_m, (from_return ? 0.0 : 3.0) * lam, 1e-12) << at;   // three cycles in the frame
                EXPECT_EQ(e->step_m, from_return ? 0.0 : -e->pinmove_m) << at;
                EXPECT_EQ(c.eq34_kept_not_ended, from_return ? 0 : 1) << at;
                EXPECT_EQ(c.eq34_kept_from_return, from_return ? 1 : 0) << at;
            }
            if (ep == 10) EXPECT_TRUE(e->row_armed) << at;   // one election only, in the control too
            if (ep == 7) continue;                           // withheld: no roster audit
            std::set<ArcLedger::Key> admitted{{0, "G01", "L1C"}, {1, "G01", "L1C"}};
            if (!out) admitted.insert({1, "G02", "L1C"});
            std::vector<std::pair<ArcLedger::Key, ArcStep>> steps;
            bed.ctx->arc_ledger.admitEpoch(admitted, steps);
        }
        EXPECT_EQ(c.eq34_kept_not_ended, from_return ? 0 : 1) << what;
        EXPECT_EQ(c.eq34_kept_from_return, from_return ? 1 : 0) << what;
        EXPECT_EQ(c.eq34_mismatch_epochs, 0) << what;
    }
}


// ---------------------------------------------------------------------------------------------
// The returning row of the chain's event table (network.phase_datum_eq34_event_rows "returning").
// A tree edge whose child vertex rejoins the tree after an absence (absent from the last
// election's tree, a vertex of an earlier one, its arc not in the free-epoch latch) takes the cut
// release: the first-sighting target with an unknown step, every carry that touches the vertex and
// its subtree erased, the keys of its subtree declared moved.  Hand-built cases for each condition
// and each effect, the row off against the frozen election, and random lineages where the rule and
// the moved sides are restated apart from the production code.
// ---------------------------------------------------------------------------------------------

using ArcList = std::vector<std::pair<int, std::string>>;

/// The path A - G01 - B - G02 - C: the arcs of three stations and two satellites.
const ArcList kPathArcs{{0, "G01"}, {1, "G01"}, {1, "G02"}, {2, "G02"}};

ArcList arcsPlus(ArcList a, const ArcList& more) {
    a.insert(a.end(), more.begin(), more.end());
    return a;
}

/// A bed (as makeKeptBed) with the given rows of network.phase_datum_eq34_event_rows armed, on the
/// float vehicle: the chain, the carry shift on, the first station the datum receiver.
KeptBed makeRowsBed(LogManager& lm, const std::vector<std::string>& rows, int tag, const std::vector<std::string>& names) {
    ChainKnobs kn;
    kn.trace_chain   = true;
    kn.carry_shift   = true;
    kn.preferred     = names.front();
    kn.float_vehicle = true;
    kn.rows          = rows;
    KeptBed bed;
    bed.world.names = names;
    bed.cfg = loadChainConfig(lm, kn, tag);
    if (bed.cfg) {
        bed.ctx = std::make_unique<NetworkRunContext>(*bed.cfg, bed.cfg->getNetworkConfig());
        bed.ctx->entities.names.assign(names);
    }
    return bed;
}

std::string gpsRpbKey() { return StateKeys::makeReceiverPhaseBiasKey(systemName(System::GPS), "L1C"); }

void putRpbCarry(NetworkRunContext& ctx, int sta) {
    LocalCarry lc{};
    lc.value_abs = 0.07;
    lc.var       = 1e-4;
    net::put(ctx.entities.stations, StationId{sta}, &net::StationState::signals, gpsRpbKey(),
             &net::StationSignalState::rpb) = lc;
}

bool hasRpbCarry(const NetworkRunContext& ctx, int sta) {
    return net::get(ctx.entities.stations, StationId{sta}, &net::StationState::signals, gpsRpbKey(),
                    &net::StationSignalState::rpb) != nullptr;
}

bool hasCarry(const NetworkRunContext& ctx, int sta, const std::string& sat, const std::string& sig = "L1C") {
    return net::getArc(ctx.entities.arcs, std::make_tuple(sta, sat, sig), &net::ArcState::amb) != nullptr;
}

void putPbPrior(NetworkRunContext& ctx, const std::string& sat, const std::string& sig = "L1C") {
    CarryPrior cp{};
    cp.kind   = SharedParamKind::PhaseBias;
    cp.sat    = sat;
    cp.signal = sig;
    cp.value  = 0.1;
    cp.var    = 1e-2;
    ctx.carry.prev_carry.push_back(cp);
}

bool seenSat(const NetworkRunContext& ctx, const std::string& amb) {
    const std::optional<SatSignalId> id = net::satSignalKey(amb);
    return id && net::has(ctx.entities.sat_signals, *id, &net::SatSignalState::eq34_tree_seen);
}

bool seenRx(const NetworkRunContext& ctx, int sta, const std::string& group = "G|L1C") {
    return net::has(ctx.entities.stations, StationId{sta}, &net::StationState::signals, group,
                    &net::StationSignalState::eq34_tree_seen);
}

/// The returning row's election counters, in the order of the struct.
std::array<long long, 12> retCounters(const NetworkRunContext& ctx) {
    const auto& c = ctx.counters;
    return {c.eq34_ret_released,     c.eq34_ret_not_freed,       c.eq34_ret_with_state,
            c.eq34_ret_asbuilt_zero, c.eq34_ret_asbuilt_whole,   c.eq34_ret_asbuilt_frac,
            c.eq34_ret_asbuilt_unknown, c.eq34_ret_asbuilt_pinround, c.eq34_ret_arcs,
            c.eq34_ret_rpb,          c.eq34_ret_pb,              c.eq34_ret_declared};
}

enum RetCounter : std::size_t {
    kRetReleased, kRetNotFreed, kRetWithState, kRetAsZero, kRetAsWhole, kRetAsFrac, kRetAsUnknown,
    kRetAsPinRound, kRetArcs, kRetRpb, kRetPb, kRetDeclared
};

/// Nothing of the returning row has happened: no tally counted and no vertex remembered.
void expectNoReturningTrace(const NetworkRunContext& ctx, const std::string& what) {
    for (long long n : retCounters(ctx)) EXPECT_EQ(n, 0) << what;
    EXPECT_EQ(net::present(ctx.entities.sat_signals, &net::SatSignalState::eq34_tree_seen), 0u) << what;
    EXPECT_EQ(net::present(ctx.entities.stations, &net::StationState::signals,
                           &net::StationSignalState::eq34_tree_seen), 0u) << what;
}

// A satellite that left the tree and returns: its edge is released (an unknown step, the first-sighting
// target 0), its key is re-referenced and declared moved, every carry of the key at every station is
// erased and its carried phase-bias prior is counted.  What does not touch the satellite is left alone.
TEST(NetworkArcGraphOracle, ReturningRowReleasesAReturningSatelliteWithTheCarriesOfItsKeyAndItsPhaseBiasPrior) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "returning row on" : "returning row off";
        KeptBed bed = makeRowsBed(lm, armed ? std::vector<std::string>{"returning"} : std::vector<std::string>{},
                                  8300 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        ASSERT_EQ(bed.ctx->knobs.eq34_row_returning, armed) << what;
        // G03 is born under C at epoch 1, leaves at epoch 2 and returns at epoch 3.
        bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G03"}})));
        const ChainRun away = bed.elect(arcsChainEpoch(3, kPathArcs));
        EXPECT_TRUE(away.events.phase_datum.eq34_reref.empty()) << what;
        EXPECT_EQ(seenSat(*bed.ctx, "G03_L1C"), armed) << what;   // remembered once it was in a tree
        // What the history left: carries of G03 at three stations (two of them on arcs that are gone), carries of
        // two arcs that touch neither G03 nor a tree edge, a phase-bias prior of G03 and one of G02, and a
        // receiver phase-bias carry at C.
        for (int sta : {0, 1, 2}) putStaleCarry(*bed.ctx, sta, "G03", "L1C", (sta + 1) * 1.7 * lam);
        putStaleCarry(*bed.ctx, 2, "G01", "L1C", 3.4 * lam);
        putStaleCarry(*bed.ctx, 0, "G02", "L1C", -2.2 * lam);
        putPbPrior(*bed.ctx, "G03");
        putPbPrior(*bed.ctx, "G02");
        putRpbCarry(*bed.ctx, 2);
        const ChainRun r = bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G03"}})));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        ASSERT_EQ(obs.edges.size(), 5u) << what;
        const ChainEdgeObs* g3 = keptEdge(obs, 2, "G03");
        ASSERT_TRUE(g3) << what;
        EXPECT_TRUE(g3->sat_is_child) << what;
        EXPECT_FALSE(g3->had_parent || g3->incumbent_same || g3->incumbent_flipped) << what;
        EXPECT_EQ(g3->cause, ChainLegacyCause::FirstSighting) << what;
        EXPECT_TRUE(g3->legacy_known) << what;           // the as-built rule: a known zero step, marked known
        EXPECT_EQ(g3->legacy_pinmove_m, 0.0) << what;
        EXPECT_EQ(g3->legacy_target_m, 0.0) << what;
        if (!armed) {
            EXPECT_TRUE(g3->known) << what;
            EXPECT_FALSE(g3->row_armed) << what;
            EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty()) << what;
            for (int sta : {0, 1, 2}) EXPECT_TRUE(hasCarry(*bed.ctx, sta, "G03")) << what << " " << sta;
            EXPECT_TRUE(obs.releases.empty()) << what;
            expectNoReturningTrace(*bed.ctx, what);
            continue;
        }
        // The edge: released, with the draft kept as the as-built facts.
        EXPECT_TRUE(g3->row_armed) << what;
        EXPECT_FALSE(g3->known) << what;
        EXPECT_EQ(g3->target_m, 0.0) << what;
        EXPECT_EQ(g3->pinmove_m, 0.0) << what;
        EXPECT_TRUE(std::isnan(g3->step_m)) << what;
        EXPECT_EQ(r.stations[2].pinned_amb_targets.at("G03_L1C"), 0.0) << what;
        // The satellite is re-referenced, and every carry of its key is erased at every station.
        EXPECT_EQ(r.events.phase_datum.eq34_reref, (std::set<std::pair<std::string, std::string>>{{"G03", "L1C"}})) << what;
        for (int sta : {0, 1, 2}) EXPECT_FALSE(hasCarry(*bed.ctx, sta, "G03")) << what << " " << sta;
        EXPECT_TRUE(hasCarry(*bed.ctx, 2, "G01")) << what;   // touches neither the satellite nor a receiver of the moved side
        EXPECT_TRUE(hasCarry(*bed.ctx, 0, "G02")) << what;
        EXPECT_TRUE(hasRpbCarry(*bed.ctx, 2)) << what;       // C is the satellite's parent, not part of the moved side
        // The counters and the record of the release.
        const auto c = retCounters(*bed.ctx);
        EXPECT_EQ(c[kRetReleased], 1) << what;
        EXPECT_EQ(c[kRetNotFreed], 0) << what;
        EXPECT_EQ(c[kRetWithState], 1) << what;
        EXPECT_EQ(c[kRetAsZero], 1) << what;
        EXPECT_EQ(c[kRetAsWhole] + c[kRetAsFrac] + c[kRetAsUnknown] + c[kRetAsPinRound], 0) << what;
        EXPECT_EQ(c[kRetArcs], 3) << what;
        EXPECT_EQ(c[kRetRpb], 0) << what;
        EXPECT_EQ(c[kRetPb], 1) << what;
        EXPECT_EQ(c[kRetDeclared], 1) << what;
        ASSERT_EQ(obs.releases.size(), 1u) << what;
        const ChainReleaseObs& rel = obs.releases[0];
        EXPECT_EQ(rel.group, "G|L1C") << what;
        EXPECT_EQ(rel.signal, "L1C") << what;
        EXPECT_EQ(rel.station, 2) << what;
        EXPECT_EQ(rel.sat, "G03") << what;
        EXPECT_TRUE(rel.sat_is_child) << what;
        EXPECT_EQ(rel.vertex, "S:G03") << what;
        EXPECT_EQ(rel.sats, std::vector<std::string>{"G03"}) << what;
        EXPECT_TRUE(rel.stations.empty()) << what;
        EXPECT_EQ(rel.arcs, 3) << what;
        EXPECT_EQ(rel.rpb, 0) << what;
        EXPECT_EQ(rel.pb, 1) << what;
        // The prior is left to the re-reference's marginalization: the census only counts it.
        EXPECT_EQ(bed.ctx->carry.prev_carry.size(), 2u) << what;
        // Every vertex of the tree is remembered as seen.
        for (const char* amb : {"G01_L1C", "G02_L1C", "G03_L1C"}) EXPECT_TRUE(seenSat(*bed.ctx, amb)) << what << " " << amb;
        for (int sta : {0, 1, 2}) EXPECT_TRUE(seenRx(*bed.ctx, sta)) << what << " " << sta;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

// A receiver that left the tree and returns onto an arc that still holds an old-frame carry: the as-built
// rule would have read the target from that carry (pin-to-round) with a known whole-cycle step; the release
// takes the first-sighting target 0 instead, drops the receiver's phase-bias carry and erases every carry of
// the receiver on the signal, present or absent satellites alike, and none on another signal.
TEST(NetworkArcGraphOracle, ReturningRowReleasesAReturningReceiverInPlaceOfTheCarryRoundAndErasesItsCarries) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC", "DDDD"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "returning row on" : "returning row off";
        KeptBed bed = makeRowsBed(lm, armed ? std::vector<std::string>{"returning"} : std::vector<std::string>{},
                                  8310 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        // D hangs under G02 at epoch 1, is away at epoch 2 and returns at epoch 3.
        bed.elect(arcsChainEpoch(4, arcsPlus(kPathArcs, {{3, "G02"}})));
        bed.elect(arcsChainEpoch(4, kPathArcs));
        ASSERT_EQ(seenRx(*bed.ctx, 3), armed) << what;
        // The returning arc holds an old-frame carry; D holds two more on the signal (a satellite it no longer
        // tracks, and one it never did) and one on another signal; B and D hold a receiver phase bias.
        putStaleCarry(*bed.ctx, 3, "G02", "L1C", 7.3 * lam);
        putStaleCarry(*bed.ctx, 3, "G07", "L1C", -1.4 * lam);
        putStaleCarry(*bed.ctx, 3, "G01", "L1C", 2.6 * lam);
        putStaleCarry(*bed.ctx, 3, "G02", "L2W", 1.1 * lam);
        putStaleCarry(*bed.ctx, 0, "G02", "L1C", -2.2 * lam);   // touches neither D nor a satellite of the moved side
        putStaleCarry(*bed.ctx, 2, "G01", "L1C", 3.4 * lam);
        putRpbCarry(*bed.ctx, 3);
        putRpbCarry(*bed.ctx, 1);
        const ChainRun r = bed.elect(arcsChainEpoch(4, arcsPlus(kPathArcs, {{3, "G02"}})));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const ChainEdgeObs* d2 = keptEdge(obs, 3, "G02");
        ASSERT_TRUE(d2) << what;
        EXPECT_FALSE(d2->sat_is_child) << what;
        EXPECT_FALSE(d2->had_parent || d2->incumbent_same || d2->incumbent_flipped) << what;
        // The as-built draft reads the old-frame carry: its integer is the target, and the step is known.
        EXPECT_NEAR(d2->carry_m, 7.3 * lam, 1e-12) << what;
        EXPECT_NEAR(d2->legacy_target_m, 7.0 * lam, 1e-12) << what;
        EXPECT_NEAR(d2->legacy_pinmove_m, 7.0 * lam, 1e-12) << what;
        EXPECT_TRUE(d2->legacy_known) << what;
        if (!armed) {
            EXPECT_TRUE(d2->known) << what;
            EXPECT_FALSE(d2->row_armed) << what;
            EXPECT_NEAR(d2->target_m, 7.0 * lam, 1e-12) << what;
            EXPECT_TRUE(hasCarry(*bed.ctx, 3, "G02") && hasCarry(*bed.ctx, 3, "G07") && hasCarry(*bed.ctx, 3, "G01")) << what;
            EXPECT_TRUE(hasRpbCarry(*bed.ctx, 3)) << what;
            EXPECT_TRUE(obs.releases.empty()) << what;
            expectNoReturningTrace(*bed.ctx, what);
            continue;
        }
        // Released: the first-sighting target, not lambda * round(carry); an unknown step.
        EXPECT_TRUE(d2->row_armed) << what;
        EXPECT_FALSE(d2->known) << what;
        EXPECT_EQ(d2->target_m, 0.0) << what;
        EXPECT_EQ(d2->pinmove_m, 0.0) << what;
        EXPECT_EQ(r.stations[3].pinned_amb_targets.at("G02_L1C"), 0.0) << what;
        EXPECT_NEAR(d2->carry_m, 7.3 * lam, 1e-12) << what;   // the draft's fact is still the draft's
        // The receiver's phase-bias carry is dropped, every one of its carries on the signal is erased, the
        // other signal's survives; what touches neither the receiver nor a satellite of the moved side stays.
        EXPECT_FALSE(hasRpbCarry(*bed.ctx, 3)) << what;
        EXPECT_FALSE(hasCarry(*bed.ctx, 3, "G02") || hasCarry(*bed.ctx, 3, "G07") || hasCarry(*bed.ctx, 3, "G01")) << what;
        EXPECT_TRUE(hasCarry(*bed.ctx, 3, "G02", "L2W")) << what;
        EXPECT_TRUE(hasCarry(*bed.ctx, 0, "G02") && hasCarry(*bed.ctx, 2, "G01")) << what;
        EXPECT_TRUE(hasRpbCarry(*bed.ctx, 1)) << what;
        EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty()) << what;   // no satellite is part of the moved side
        const auto c = retCounters(*bed.ctx);
        EXPECT_EQ(c[kRetReleased], 1) << what;
        EXPECT_EQ(c[kRetAsWhole], 1) << what;
        EXPECT_EQ(c[kRetAsPinRound], 1) << what;
        EXPECT_EQ(c[kRetAsZero] + c[kRetAsFrac] + c[kRetAsUnknown], 0) << what;
        EXPECT_EQ(c[kRetArcs], 3) << what;
        EXPECT_EQ(c[kRetRpb], 1) << what;
        EXPECT_EQ(c[kRetPb], 0) << what;
        EXPECT_EQ(c[kRetDeclared], 0) << what;
        EXPECT_EQ(c[kRetWithState], 1) << what;
        ASSERT_EQ(obs.releases.size(), 1u) << what;
        const ChainReleaseObs& rel = obs.releases[0];
        EXPECT_EQ(rel.vertex, "R:3") << what;
        EXPECT_EQ(rel.sat, "G02") << what;
        EXPECT_EQ(rel.station, 3) << what;
        EXPECT_FALSE(rel.sat_is_child) << what;
        EXPECT_TRUE(rel.sats.empty()) << what;
        EXPECT_EQ(rel.stations, std::vector<int>{3}) << what;
        EXPECT_EQ(rel.arcs, 3) << what;
        EXPECT_EQ(rel.rpb, 1) << what;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

// A returning vertex with a subtree: the receivers D, E and F and the satellites G08 and G09 hang below the
// returning receiver D this epoch.  The moved side is D and all of them: every receiver of it loses its carries
// on the signal and its phase-bias carry, every satellite of it is re-referenced, loses its carries at every
// station (A and B included) and is declared; what is outside the side is untouched.
TEST(NetworkArcGraphOracle, ReturningRowReleasesTheWholeSubtreeOfAReturningVertex) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC", "DDDD", "EEEE", "FFFF"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    // D (station 3) sees G02 and G08, E sees G08 and G09, F sees G09: the chain G02 - D - G08 - E - G09 - F.
    const ArcList below{{3, "G02"}, {3, "G08"}, {4, "G08"}, {4, "G09"}, {5, "G09"}};
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "returning row on" : "returning row off";
        KeptBed bed = makeRowsBed(lm, armed ? std::vector<std::string>{"returning"} : std::vector<std::string>{},
                                  8320 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        bed.elect(arcsChainEpoch(6, arcsPlus(kPathArcs, {{3, "G02"}})));   // D is in the tree ...
        bed.elect(arcsChainEpoch(6, kPathArcs));                           // ... leaves ...
        // What the history left: carries on arcs of the side (D's returning arc holds an old-frame one) and
        // outside it, phase-bias carries and priors.
        putStaleCarry(*bed.ctx, 3, "G02", "L1C", 4.4 * lam);   // the released arc
        putStaleCarry(*bed.ctx, 3, "G08", "L1C", 1.3 * lam);   // inside the side
        putStaleCarry(*bed.ctx, 3, "G01", "L1C", 2.6 * lam);   // a receiver of the side, a satellite outside it
        putStaleCarry(*bed.ctx, 4, "G01", "L1C", -3.1 * lam);
        putStaleCarry(*bed.ctx, 5, "G02", "L1C", 0.8 * lam);
        putStaleCarry(*bed.ctx, 0, "G08", "L1C", 5.5 * lam);   // a satellite of the side, a receiver outside it
        putStaleCarry(*bed.ctx, 1, "G09", "L1C", -4.5 * lam);
        putStaleCarry(*bed.ctx, 0, "G02", "L1C", -2.2 * lam);  // outside the side altogether
        putStaleCarry(*bed.ctx, 2, "G01", "L1C", 3.4 * lam);
        putStaleCarry(*bed.ctx, 0, "G07", "L1C", 1.9 * lam);
        for (int sta : {0, 1, 3, 4, 5}) putRpbCarry(*bed.ctx, sta);
        for (const char* sat : {"G08", "G09", "G02"}) putPbPrior(*bed.ctx, sat);
        const ChainRun r = bed.elect(arcsChainEpoch(6, arcsPlus(kPathArcs, below)));   // ... and returns with the rest
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        ASSERT_EQ(obs.edges.size(), 9u) << what;
        const ChainEdgeObs* back = keptEdge(obs, 3, "G02");
        ASSERT_TRUE(back) << what;
        EXPECT_FALSE(back->sat_is_child) << what;
        if (!armed) {
            EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty()) << what;
            EXPECT_TRUE(obs.releases.empty()) << what;
            EXPECT_TRUE(hasCarry(*bed.ctx, 3, "G01") && hasCarry(*bed.ctx, 0, "G08") && hasCarry(*bed.ctx, 1, "G09")) << what;
            expectNoReturningTrace(*bed.ctx, what);
            continue;
        }
        EXPECT_TRUE(back->row_armed && !back->known) << what;
        EXPECT_EQ(back->target_m, 0.0) << what;                // not lambda * round(4.4)
        EXPECT_NEAR(back->legacy_target_m, 4.0 * lam, 1e-12) << what;
        // The side below the released edge: its own edges are the draft's, but their step is unknown.
        for (const auto& [sta, sat] : std::vector<std::pair<int, std::string>>{{3, "G08"}, {4, "G08"}, {4, "G09"}, {5, "G09"}}) {
            const ChainEdgeObs* below_edge = keptEdge(obs, sta, sat);
            ASSERT_TRUE(below_edge) << what << " " << sta << " " << sat;
            EXPECT_FALSE(below_edge->row_armed) << what << " " << sta << " " << sat;   // a birth: no row decided it
            EXPECT_TRUE(std::isnan(below_edge->step_m)) << what << " " << sta << " " << sat;
        }
        // The path above is untouched: known steps, no row.
        for (const auto& [sta, sat] : std::vector<std::pair<int, std::string>>{{0, "G01"}, {1, "G01"}, {1, "G02"}, {2, "G02"}}) {
            const ChainEdgeObs* up = keptEdge(obs, sta, sat);
            ASSERT_TRUE(up) << what << " " << sta << " " << sat;
            EXPECT_FALSE(up->row_armed) << what << " " << sta << " " << sat;
            EXPECT_EQ(up->step_m, 0.0) << what << " " << sta << " " << sat;
        }
        EXPECT_EQ(r.events.phase_datum.eq34_reref,
                  (std::set<std::pair<std::string, std::string>>{{"G08", "L1C"}, {"G09", "L1C"}})) << what;
        // Every carry that touches the side is erased; the rest stay.
        for (const auto& [sta, sat] : std::vector<std::pair<int, std::string>>{
                 {3, "G02"}, {3, "G08"}, {3, "G01"}, {4, "G01"}, {5, "G02"}, {0, "G08"}, {1, "G09"}})
            EXPECT_FALSE(hasCarry(*bed.ctx, sta, sat)) << what << " " << sta << " " << sat;
        for (const auto& [sta, sat] : std::vector<std::pair<int, std::string>>{{0, "G02"}, {2, "G01"}, {0, "G07"}})
            EXPECT_TRUE(hasCarry(*bed.ctx, sta, sat)) << what << " " << sta << " " << sat;
        for (int sta : {3, 4, 5}) EXPECT_FALSE(hasRpbCarry(*bed.ctx, sta)) << what << " " << sta;
        for (int sta : {0, 1}) EXPECT_TRUE(hasRpbCarry(*bed.ctx, sta)) << what << " " << sta;
        const auto c = retCounters(*bed.ctx);
        EXPECT_EQ(c[kRetReleased], 1) << what;                 // the births below it are no returning edges
        EXPECT_EQ(c[kRetNotFreed], 0) << what;
        EXPECT_EQ(c[kRetWithState], 1) << what;
        EXPECT_EQ(c[kRetArcs], 7) << what;                     // 3 by satellite (G08, G09), 4 by receiver
        EXPECT_EQ(c[kRetRpb], 3) << what;
        EXPECT_EQ(c[kRetPb], 2) << what;
        EXPECT_EQ(c[kRetDeclared], 2) << what;
        ASSERT_EQ(obs.releases.size(), 1u) << what;
        const ChainReleaseObs& rel = obs.releases[0];
        EXPECT_EQ(rel.vertex, "R:3") << what;
        EXPECT_EQ(rel.sat, "G02") << what;
        EXPECT_EQ(rel.sats, (std::vector<std::string>{"G08", "G09"})) << what;
        EXPECT_EQ(rel.stations, (std::vector<int>{3, 4, 5})) << what;
        EXPECT_EQ(rel.arcs, 7) << what;
        EXPECT_EQ(rel.rpb, 3) << what;
        EXPECT_EQ(rel.pb, 2) << what;
        // The births in the side are remembered too.
        for (const char* amb : {"G08_L1C", "G09_L1C"}) EXPECT_TRUE(seenSat(*bed.ctx, amb)) << what << " " << amb;
        for (int sta : {3, 4, 5}) EXPECT_TRUE(seenRx(*bed.ctx, sta)) << what << " " << sta;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

// A vertex never seen in a tree is a birth: the row leaves it as built (a known zero step), whether or not
// the row is on, and remembers it for a later return.
TEST(NetworkArcGraphOracle, ReturningRowLeavesAVertexNeverSeenBeforeAsBuilt) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "returning row on" : "returning row off";
        KeptBed bed = makeRowsBed(lm, armed ? std::vector<std::string>{"returning"} : std::vector<std::string>{},
                                  8330 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        bed.elect(arcsChainEpoch(3, kPathArcs));
        // A carry on a satellite the tree has never held: the birth does not take the release.
        putStaleCarry(*bed.ctx, 0, "G05", "L1C", 2.5 * lam);
        putPbPrior(*bed.ctx, "G05");
        ASSERT_FALSE(seenSat(*bed.ctx, "G05_L1C")) << what;
        const ChainRun r = bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G05"}})));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEdgeObs* born = keptEdge(*r.events.phase_datum.chain, 2, "G05");
        ASSERT_TRUE(born) << what;
        EXPECT_FALSE(born->row_armed) << what;
        EXPECT_TRUE(born->known) << what;
        EXPECT_EQ(born->pinmove_m, 0.0) << what;
        EXPECT_EQ(born->target_m, 0.0) << what;
        EXPECT_EQ(born->step_m, 0.0) << what;
        EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty()) << what;
        EXPECT_TRUE(hasCarry(*bed.ctx, 0, "G05")) << what;
        EXPECT_TRUE(r.events.phase_datum.chain->releases.empty()) << what;
        EXPECT_EQ(seenSat(*bed.ctx, "G05_L1C"), armed) << what;   // remembered from now on
        for (long long n : retCounters(*bed.ctx)) EXPECT_EQ(n, 0) << what;
    }
}

// A returning edge whose arc is in the epoch's free-epoch latch is the slip row's case: the returning row
// leaves it as built and counts it.
TEST(NetworkArcGraphOracle, ReturningRowLeavesAReturningEdgeInTheFreeEpochLatchToTheSlipRow) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeRowsBed(lm, {"returning"}, 8340, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G03"}})));
    bed.elect(arcsChainEpoch(3, kPathArcs));
    putStaleCarry(*bed.ctx, 0, "G03", "L1C", 1.7 * lam);
    putPbPrior(*bed.ctx, "G03");
    const std::set<std::pair<int, std::string>> freed{{2, StateKeys::makeAmbiguityKey("G03", "L1C")}};
    const ChainRun r = bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G03"}})), freed);
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEdgeObs* g3 = keptEdge(*r.events.phase_datum.chain, 2, "G03");
    ASSERT_TRUE(g3);
    EXPECT_FALSE(g3->row_armed);
    EXPECT_TRUE(g3->known);
    EXPECT_EQ(g3->pinmove_m, 0.0);
    EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty());
    EXPECT_TRUE(hasCarry(*bed.ctx, 0, "G03"));
    EXPECT_TRUE(r.events.phase_datum.chain->releases.empty());
    const auto c = retCounters(*bed.ctx);
    EXPECT_EQ(c[kRetNotFreed], 1);
    EXPECT_EQ(c[kRetReleased], 0);
    EXPECT_EQ(c[kRetArcs] + c[kRetPb] + c[kRetDeclared] + c[kRetWithState], 0);
    // The same return without the latch is released (the case above): the latch is the only difference.
    KeptBed twin = makeRowsBed(lm, {"returning"}, 8341, names);
    ASSERT_TRUE(twin.cfg && twin.ctx);
    twin.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G03"}})));
    twin.elect(arcsChainEpoch(3, kPathArcs));
    const ChainRun t = twin.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G03"}})));
    EXPECT_EQ(retCounters(*twin.ctx)[kRetReleased], 1);
    EXPECT_EQ(retCounters(*twin.ctx)[kRetNotFreed], 0);
    EXPECT_TRUE(t.events.phase_datum.chain->edges.size() == 5u);
}

// A receiver that was the datum receiver of a component at the last election and is a child of another
// tree now (the components merged) is no returning vertex, although it has no incumbent parent and has been
// in a tree before: that is a change of root, not a return.
TEST(NetworkArcGraphOracle, ReturningRowLeavesAFormerRootThatIsAChildNowToTheRootRow) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC", "DDDD"};
    // Two components: A - G01 - B - G02, and C - G05, G06 - D (rooted at C, the first station by name).
    const ArcList apart{{0, "G01"}, {1, "G01"}, {1, "G02"}, {2, "G05"}, {2, "G06"}, {3, "G06"}};
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "returning row on" : "returning row off";
        KeptBed bed = makeRowsBed(lm, armed ? std::vector<std::string>{"returning"} : std::vector<std::string>{},
                                  8350 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        bed.elect(arcsChainEpoch(4, apart));
        // C is a root: no parent, remembered as the root of G05 and G06, and (armed) seen in a tree.
        EXPECT_EQ(net::get(bed.ctx->entities.stations, StationId{2}, &net::StationState::signals, "G|L1C",
                           &net::StationSignalState::eq34_rx_parent), nullptr) << what;
        ASSERT_NE(net::getSig(bed.ctx->entities.sat_signals, "G05_L1C", &net::SatSignalState::eq34_sat_root), nullptr) << what;
        EXPECT_EQ(*net::getSig(bed.ctx->entities.sat_signals, "G05_L1C", &net::SatSignalState::eq34_sat_root), "CCCC") << what;
        EXPECT_EQ(seenRx(*bed.ctx, 2), armed) << what;
        // B starts to track G05: the components merge under A, and C hangs below G05 (its arc reversed).
        const ChainRun r = bed.elect(arcsChainEpoch(4, arcsPlus(apart, {{1, "G05"}})));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEdgeObs* c5 = keptEdge(*r.events.phase_datum.chain, 2, "G05");
        ASSERT_TRUE(c5) << what;
        EXPECT_FALSE(c5->sat_is_child) << what;             // C is a child now
        EXPECT_TRUE(c5->incumbent_flipped) << what;
        EXPECT_FALSE(c5->row_armed) << what;
        EXPECT_FALSE(c5->legacy_known == false) << what;
        for (const ChainEdgeObs& o : r.events.phase_datum.chain->edges) EXPECT_FALSE(o.row_armed) << what << " " << o.child;
        EXPECT_TRUE(r.events.phase_datum.chain->releases.empty()) << what;
        const auto c = retCounters(*bed.ctx);
        EXPECT_EQ(c[kRetReleased] + c[kRetNotFreed], 0) << what;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

// With the row off the election's outputs are the frozen election's, and the row leaves no trace: no
// vertex remembered, no tally counted.  The random lineages are the AGT-4 case's, so returning vertices
// (stations that drop out, satellites that set and rise) occur in them.
TEST(NetworkArcGraphOracle, ReturningRowOffLeavesTheElectionAsTheFrozenOneAndRemembersNothing) {
    std::mt19937 rng(20261105u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_returning_off", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_pins = 0, n_returning_sightings = 0;
    for (int lineage = 0; lineage < 12; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.float_vehicle = true;   // the vehicle the rows are written for, with no row armed
        ChainWorld w = randomChainWorld(rng);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 9500 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        ASSERT_TRUE(cfg->networkPhaseDatumEq34EventRows().empty()) << "lineage " << lineage;
        NetworkRunContext ctx_f(*cfg, cfg->getNetworkConfig());
        NetworkRunContext ctx_l(*cfg, cfg->getNetworkConfig());
        ctx_f.entities.names.assign(w.names);
        ctx_l.entities.names.assign(w.names);
        ASSERT_FALSE(ctx_l.knobs.eq34_row_returning);
        ASSERT_FALSE(ctx_l.knobs.eq34_seed_round);
        AnchorHygiene hyg_shape;
        hyg_shape.active = chance(rng, 0.5);
        if (hyg_shape.active) hyg_shape.min_arc_ep = uniform(rng, 0, 3);
        std::set<std::string> ever_in_tree, in_tree_last;   // "<sat>_<signal>" the election has put in a tree
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape);
            e.age_arcs = net::arcAmbTableOf(e.age, &net::ArcState::anchor_arc_age);
            e.hyg.age = e.hyg.active ? &e.age_arcs : nullptr;
            perturbChainCarry(rng, w, e, ctx_f, ctx_l);
            std::vector<NetStation> st_f(w.names.size()), st_l(w.names.size());
            for (std::size_t i = 0; i < w.names.size(); ++i) st_f[i].name = st_l[i].name = w.names[i];
            std::set<std::string> sh_f, sh_l;
            EpochEvents ev_f, ev_l;
            frozen_eq34::networkElectChainDatum(ctx_f, *cfg, quiet, st_f, e.present, e.cnd, e.hyg, e.slipped, sh_f, ev_f);
            networkElectChainDatum(ctx_l, *cfg, quiet, st_l, e.present, e.cnd, e.hyg, e.slipped, sh_l, ev_l);
            ASSERT_EQ(chainElectionDiff(ctx_f, ctx_l, ev_f, ev_l, st_f, st_l, sh_f, sh_l), "")
                << "lineage " << lineage << " epoch " << ep;
            expectNoReturningTrace(ctx_l, "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep));
            // The control: how often a key re-enters a tree after an epoch out of it (the vertices the row would see).
            std::set<std::string> now;
            for (const auto& [amb, host] : net::sigMap(ctx_l.entities.sat_signals, &net::SatSignalState::anchor_incumbent, '_')) now.insert(amb);
            for (const std::string& amb : now)
                if (in_tree_last.count(amb) == 0 && ever_in_tree.count(amb) != 0) ++n_returning_sightings;
            ever_in_tree.insert(now.begin(), now.end());
            in_tree_last = std::move(now);
            for (const NetStation& st : st_l) n_pins += static_cast<long long>(st.pinned_amb_targets.size());
            ++n_epochs;
        }
    }
    EXPECT_GT(n_pins, 20000);
    EXPECT_GT(n_returning_sightings, 200);
    std::cout << "[ NetworkArcGraphOracle ] returning row off: " << n_epochs << " epochs, " << n_pins
              << " pins, " << n_returning_sightings << " keys back in a tree after an epoch out of it; identical to "
              << "the frozen election, no vertex remembered, no tally counted\n";
}

/// What the returning row reads, as it stands before an election (the rule is restated from it).
struct ReturningBefore {
    std::map<std::string, std::string>                  anchor;      ///< "<sat>_<signal>" -> the station hosting the satellite
    std::map<std::pair<int, std::string>, std::string>  rx_parent;   ///< (station, "<c>|<signal>") -> the satellite above the station
    std::map<std::string, std::string>                  root;        ///< "<sat>_<signal>" -> the remembered datum receiver
    std::map<std::string, std::string>                  datum;       ///< "<c>|<signal>" -> the remembered datum receiver of the band
    std::set<std::string>                               seen_sat;    ///< "<sat>_<signal>" of the epoch's arcs that were seen in a tree
    std::set<std::pair<int, std::string>>               seen_rx;     ///< (station, "<c>|<signal>") that were seen in a tree
    std::set<net::ArcTuple>                             carries;     ///< (station, satellite, signal) with a leveling carry
    std::set<std::pair<int, std::string>>               rpb;         ///< (station, receiver phase-bias key) with a carry
    std::vector<std::pair<std::string, std::string>>    pb;          ///< (satellite, signal) of the phase-bias priors
};

/// The "<c>|<signal>" group of an ambiguity key "<sat>_<signal>".
std::string groupOfAmb(const std::string& amb) { return amb.substr(0, 1) + "|" + amb.substr(amb.find('_') + 1); }

/// The receiver phase-bias key of a group.
std::string rpbKeyOfGroup(const std::string& group) {
    return StateKeys::makeReceiverPhaseBiasKey(systemName(group[0] == 'E' ? System::Galileo : System::GPS), group.substr(2));
}

ReturningBefore returningBefore(const NetworkRunContext& ctx, const ChainWorld& w, const ChainEpoch& e) {
    ReturningBefore b;
    b.anchor = net::sigMap(ctx.entities.sat_signals, &net::SatSignalState::anchor_incumbent, '_');
    b.root   = net::sigMap(ctx.entities.sat_signals, &net::SatSignalState::eq34_sat_root, '_');
    b.datum  = net::channelMap(ctx.entities.constellations, &net::ChannelState::datum_rx);
    net::forEach(ctx.entities.stations, &net::StationState::signals, &net::StationSignalState::eq34_rx_parent,
                 [&](const StationId& id, const std::string& family, const std::string& sat) {
                     b.rx_parent[{id.index, family}] = sat;
                 });
    for (std::size_t i = 0; i < w.names.size(); ++i) {
        for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
            if (seenSat(ctx, amb)) b.seen_sat.insert(amb);
        for (const auto& [cons, sig] : kChainSignals) {
            const std::string group = std::string(1, cons) + "|" + sig;
            if (seenRx(ctx, static_cast<int>(i), group)) b.seen_rx.insert({static_cast<int>(i), group});
        }
    }
    for (const auto& [key, lc] : net::arcMap(ctx.entities.arcs, &net::ArcState::amb)) b.carries.insert(key);
    net::forEach(ctx.entities.stations, &net::StationState::signals, &net::StationSignalState::rpb,
                 [&](const StationId& id, const std::string& key, const LocalCarry&) { b.rpb.insert({id.index, key}); });
    for (const CarryPrior& cp : ctx.carry.prev_carry)
        if (cp.kind == SharedParamKind::PhaseBias) b.pb.emplace_back(cp.sat, cp.signal);
    return b;
}

/// Random vertices already seen in a tree, and random phase-bias priors, as the history of a long run leaves them.
void perturbReturning(std::mt19937& rng, const ChainWorld& w, const ChainEpoch& e, NetworkRunContext& ctx) {
    ctx.carry.prev_carry.clear();
    for (std::size_t i = 0; i < w.names.size(); ++i) {
        for (const auto& [amb, pbkey] : e.cnd.usable_keys[i]) {
            const auto parts = StateKeys::parseAmbiguityKey(amb);
            if (chance(rng, 0.3))
                if (const std::optional<SatSignalId> id = net::satSignalKey(amb))
                    net::mark(ctx.entities.sat_signals, *id, &net::SatSignalState::eq34_tree_seen);
            if (chance(rng, 0.1)) putPbPrior(ctx, parts->satellite, parts->signal);
        }
        for (const auto& [cons, sig] : kChainSignals)
            if (chance(rng, 0.3))
                net::mark(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::signals,
                          std::string(1, cons) + "|" + sig, &net::StationSignalState::eq34_tree_seen);
    }
}

/// The moved side a release must have, restated.
struct WantRelease {
    std::string              group, signal, vertex, sat;
    int                      station{-1}, comp{0};
    bool                     sat_is_child{true};
    std::vector<std::string> sats;
    std::vector<int>         stations;
    long long                arcs{0}, rpb{0}, pb{0};
};

TEST(NetworkArcGraphOracle, ReturningRowReleasesExactlyTheReturningEdgesAndErasesWhatTouchesTheirMovedSides) {
    std::mt19937 rng(20261106u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_returning_identity", spdlog::sinks_init_list{});
    const auto whole = [](double cyc) { return std::isfinite(cyc) && std::abs(cyc - std::round(cyc)) <= 1e-6; };
    long long n_epochs = 0, n_edges = 0, n_released = 0, n_not_freed = 0, n_in_sides = 0, n_nested = 0;
    long long n_arcs = 0, n_rpb = 0, n_pb = 0, n_declared = 0, n_pinround = 0, n_kept_held = 0, n_receivers = 0;
    long long n_with_subtree = 0;
    for (int lineage = 0; lineage < 24; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        const bool with_kept = lineage % 4 >= 2;
        kn.rows = with_kept ? std::vector<std::string>{"kept", "returning"} : std::vector<std::string>{"returning"};
        kn.family = lineage % 2 ? "pair" : "signal";
        const ChainBands mode = lineage % 2 ? ChainBands::BandOnly : ChainBands::Mixed;
        ChainWorld w = randomChainWorld(rng, mode);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 9000 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        ASSERT_TRUE(cfg->networkPhaseDatumEq34EventRowArmed("returning")) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_TRUE(ctx.knobs.eq34_row_returning);
        ASSERT_EQ(ctx.knobs.eq34_row_kept, with_kept);
        ASSERT_EQ(ctx.knobs.eq34_pair_family, lineage % 2 == 1);
        ASSERT_FALSE(ctx.knobs.eq34_seed_round);   // the first-sighting target is 0
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape, mode);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx, ctx);
            perturbChainLedger(rng, e, ctx, ep);
            perturbReturning(rng, w, e, ctx);
            std::set<std::pair<int, std::string>> freed;   // the free-epoch latch of the epoch
            for (std::size_t i = 0; i < e.present.size(); ++i)
                for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
                    if (e.cnd.union_keys.count(amb) && chance(rng, 0.03)) freed.insert({static_cast<int>(i), amb});
            const KeptBefore kept_before = keptBefore(ctx, e);
            const ReturningBefore before = returningBefore(ctx, w, e);
            const auto counters0 = retCounters(ctx);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet, freed);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_TRUE(r.events.phase_datum.chain) << at;
            const ChainEpochObs& obs = *r.events.phase_datum.chain;
            const auto reref = r.events.phase_datum.eq34_reref;

            // The rule, restated: which edges the row releases, and which it leaves to the slip row.
            std::vector<WantRelease> want;
            std::map<std::pair<std::string, std::string>, std::size_t> release_of;   // (group, vertex key) -> its release
            long long want_not_freed = 0, want_zero = 0, want_whole = 0, want_frac = 0, want_unknown = 0, want_pinround = 0;
            for (const ChainEdgeObs& o : obs.edges) {
                const std::string amb = StateKeys::makeAmbiguityKey(o.sat, o.signal);
                const bool kept_held = with_kept && keptWant(kept_before, o, freed) == KeptWant::Held;
                bool absent = false;
                if (o.sat_is_child) {
                    absent = before.anchor.count(amb) == 0;
                } else {
                    absent = before.rx_parent.count({o.station, o.group}) == 0;
                    const auto datum = before.datum.find(o.group);
                    if (datum != before.datum.end() && datum->second == o.station_name) absent = false;
                    for (const auto& [key, root] : before.root)
                        if (root == o.station_name && groupOfAmb(key) == o.group) absent = false;
                }
                const bool seen = o.sat_is_child ? before.seen_sat.count(amb) != 0
                                                 : before.seen_rx.count({o.station, o.group}) != 0;
                const bool in_latch = freed.count({o.station, amb}) != 0;
                const bool released = !kept_held && absent && seen && !in_latch;
                if (!kept_held && absent && seen && in_latch) ++want_not_freed;
                n_kept_held += kept_held ? 1 : 0;
                ASSERT_EQ(o.row_armed, released || kept_held) << at << " " << o.group << " " << o.station_name << " " << o.sat;
                std::optional<std::size_t> side;   // the release whose moved side this edge's child lies in
                if (released) {
                    // The release replaced the draft: the first-sighting target, no displacement, an unknown step.
                    ASSERT_FALSE(o.known) << at;
                    ASSERT_EQ(o.pinmove_m, 0.0) << at;
                    ASSERT_EQ(o.target_m, 0.0) << at;
                    ASSERT_EQ(r.stations[static_cast<std::size_t>(o.station)].pinned_amb_targets.at(amb), 0.0) << at;
                    ASSERT_TRUE(std::isnan(o.step_m)) << at;
                    if (!o.legacy_known)                                              ++want_unknown;
                    else if (o.legacy_pinmove_m == 0.0)                               ++want_zero;
                    else if (o.lambda_m > 0.0 && whole(o.legacy_pinmove_m / o.lambda_m)) ++want_whole;
                    else                                                              ++want_frac;
                    if (std::isfinite(o.carry_m)) ++want_pinround;
                    want.push_back(WantRelease{o.group, o.signal, o.child, o.sat, o.station, o.comp, o.sat_is_child, {}, {}});
                    side = want.size() - 1;
                    if (release_of.count({o.group, o.parent})) ++n_nested;
                    if (!o.sat_is_child) ++n_receivers;
                } else {
                    if (!kept_held) {   // an edge no row decided is the as-built edge
                        ASSERT_EQ(o.legacy_known, o.known) << at;
                        ASSERT_TRUE(sameOrNan(o.legacy_pinmove_m, o.pinmove_m)) << at;
                        ASSERT_TRUE(sameOrNan(o.legacy_target_m, o.target_m)) << at;
                    }
                    const auto up = release_of.find({o.group, o.parent});
                    if (up != release_of.end()) side = up->second;
                }
                if (!side) continue;
                release_of[{o.group, o.child}] = *side;
                if (o.sat_is_child) want[*side].sats.push_back(o.sat);
                else                want[*side].stations.push_back(o.station);
                ++n_in_sides;
            }

            // The moved sides, and what the release took from them, restated from the state before the election.
            std::map<std::pair<std::string, std::string>, std::size_t> side_of_sat;   // (satellite, signal) -> release
            std::map<std::pair<int, std::string>, std::size_t>         side_of_rx;    // (station, group) -> release
            for (std::size_t k = 0; k < want.size(); ++k) {
                for (const std::string& s : want[k].sats) side_of_sat[{s, want[k].signal}] = k;
                for (int s : want[k].stations) side_of_rx[{s, want[k].group}] = k;
            }
            for (const auto& [key, k] : side_of_sat) ASSERT_TRUE(reref.count(key)) << at;   // a satellite of a side is re-referenced
            for (const net::ArcTuple& carry : before.carries) {
                const int sta = std::get<0>(carry);
                const std::string &sat = std::get<1>(carry), &sig = std::get<2>(carry);
                const auto by_sat = side_of_sat.find({sat, sig});
                const auto by_rx  = side_of_rx.find({sta, sat.substr(0, 1) + "|" + sig});
                const bool in_reref = reref.count({sat, sig}) != 0;
                if (by_sat != side_of_sat.end()) {         // a satellite of a side: erased at every station
                    ++want[by_sat->second].arcs;
                    ASSERT_FALSE(hasCarry(ctx, sta, sat, sig)) << at << " " << sta << " " << sat;
                } else if (by_rx != side_of_rx.end()) {    // a receiver of a side: erased to every satellite
                    if (!in_reref) ++want[by_rx->second].arcs;   // (one a re-reference erased for another reason is not the release's)
                    ASSERT_FALSE(hasCarry(ctx, sta, sat, sig)) << at << " " << sta << " " << sat;
                } else if (!in_reref) {                    // what touches no side survives
                    ASSERT_TRUE(hasCarry(ctx, sta, sat, sig)) << at << " " << sta << " " << sat;
                }
            }
            for (const auto& [key, k] : side_of_rx) {      // a receiver of a side loses its phase-bias carry
                const std::string rpb_key = rpbKeyOfGroup(key.second);
                if (before.rpb.count({key.first, rpb_key}) == 0) continue;
                ++want[k].rpb;
                ASSERT_EQ(net::get(ctx.entities.stations, StationId{key.first}, &net::StationState::signals, rpb_key,
                                   &net::StationSignalState::rpb), nullptr) << at;
            }
            for (const auto& [sat, sig] : before.pb) {     // and the priors of the satellites of a side are counted
                const auto by_sat = side_of_sat.find({sat, sig});
                if (by_sat != side_of_sat.end()) ++want[by_sat->second].pb;
            }

            // The record of the releases.
            ASSERT_EQ(obs.releases.size(), want.size()) << at;
            long long sum_arcs = 0, sum_rpb = 0, sum_pb = 0, sum_declared = 0, n_state = 0;
            for (std::size_t k = 0; k < want.size(); ++k) {
                const ChainReleaseObs& got = obs.releases[k];
                const WantRelease& exp = want[k];
                ASSERT_EQ(got.group, exp.group) << at;
                ASSERT_EQ(got.signal, exp.signal) << at;
                ASSERT_EQ(got.vertex, exp.vertex) << at;
                ASSERT_EQ(got.sat, exp.sat) << at;
                ASSERT_EQ(got.station, exp.station) << at;
                ASSERT_EQ(got.comp, exp.comp) << at;
                ASSERT_EQ(got.sat_is_child, exp.sat_is_child) << at;
                auto sorted = [](auto v) { std::sort(v.begin(), v.end()); return v; };
                ASSERT_EQ(sorted(got.sats), sorted(exp.sats)) << at;
                ASSERT_EQ(sorted(got.stations), sorted(exp.stations)) << at;
                ASSERT_EQ(got.arcs, exp.arcs) << at << " release " << k;
                ASSERT_EQ(got.rpb, exp.rpb) << at << " release " << k;
                ASSERT_EQ(got.pb, exp.pb) << at << " release " << k;
                sum_arcs += exp.arcs;
                sum_rpb += exp.rpb;
                sum_pb += exp.pb;
                sum_declared += static_cast<long long>(exp.sats.size());
                if (exp.arcs + exp.rpb + exp.pb > 0) ++n_state;
                if (exp.sats.size() + exp.stations.size() > 1) ++n_with_subtree;
            }

            // The tallies of the election.
            const auto counters1 = retCounters(ctx);
            const auto delta = [&](RetCounter k) { return counters1[k] - counters0[k]; };
            ASSERT_EQ(delta(kRetReleased), static_cast<long long>(want.size())) << at;
            ASSERT_EQ(delta(kRetNotFreed), want_not_freed) << at;
            ASSERT_EQ(delta(kRetWithState), n_state) << at;
            ASSERT_EQ(delta(kRetAsZero), want_zero) << at;
            ASSERT_EQ(delta(kRetAsWhole), want_whole) << at;
            ASSERT_EQ(delta(kRetAsFrac), want_frac) << at;
            ASSERT_EQ(delta(kRetAsUnknown), want_unknown) << at;
            ASSERT_EQ(delta(kRetAsPinRound), want_pinround) << at;
            ASSERT_EQ(delta(kRetArcs), sum_arcs) << at;
            ASSERT_EQ(delta(kRetRpb), sum_rpb) << at;
            ASSERT_EQ(delta(kRetPb), sum_pb) << at;
            ASSERT_EQ(delta(kRetDeclared), sum_declared) << at;

            // Every vertex of the tree is remembered as seen, and nothing remembered is forgotten.
            for (const ChainEdgeObs& o : obs.edges) {
                ASSERT_TRUE(seenSat(ctx, StateKeys::makeAmbiguityKey(o.sat, o.signal))) << at;
                ASSERT_TRUE(seenRx(ctx, o.station, o.group)) << at;
            }
            for (const ChainComponentObs& k : obs.comps) ASSERT_TRUE(seenRx(ctx, k.r1_station, k.group)) << at;
            for (const std::string& amb : before.seen_sat) ASSERT_TRUE(seenSat(ctx, amb)) << at;
            for (const auto& [sta, group] : before.seen_rx) ASSERT_TRUE(seenRx(ctx, sta, group)) << at;

            n_edges += static_cast<long long>(obs.edges.size());
            n_released += static_cast<long long>(want.size());
            n_not_freed += want_not_freed;
            n_arcs += sum_arcs;
            n_rpb += sum_rpb;
            n_pb += sum_pb;
            n_declared += sum_declared;
            n_pinround += want_pinround;
            ++n_epochs;
        }
    }
    // The case bites: edges are released, receivers among them, some below another release and some with a
    // subtree, the latch holds some back, and the release takes carries, phase-bias carries and priors.
    std::cout << "[ NetworkArcGraphOracle ] returning row: " << n_epochs << " epochs, " << n_edges << " tree edges, "
              << n_released << " released (" << n_receivers << " receivers, " << n_nested << " below another release, "
              << n_with_subtree << " with a side of more than one vertex), " << n_not_freed << " left to the slip row, "
              << n_kept_held << " held by the kept row; the sides hold " << n_in_sides << " vertices; the releases erased "
              << n_arcs << " leveling carries, dropped " << n_rpb << " receiver phase-bias carries, counted " << n_pb
              << " priors and declared " << n_declared << " keys; the as-built rule read a carry on " << n_pinround << "\n";
    EXPECT_GT(n_released, 1500);
    EXPECT_GT(n_receivers, 1200);
    EXPECT_GT(n_not_freed, 40);
    EXPECT_GT(n_arcs, 800);
    EXPECT_GT(n_rpb, 800);
    EXPECT_GT(n_pb, 250);
    EXPECT_GT(n_declared, 400);
    EXPECT_GT(n_pinround, 200);
    EXPECT_GT(n_nested, 150);
    EXPECT_GT(n_with_subtree, 150);
    EXPECT_GT(n_kept_held, 3000);
}

// ---------------------------------------------------------------------------------------------
// The rehost row of the chain's event table (network.phase_datum_eq34_event_rows "rehost").  A
// tree edge whose child had a parent at the last election and whose arc was no tree edge then, in
// either direction, takes the cut release the returning row takes: the rounded integer target the
// as-built rule drafted, an unknown step, every carry that touches the child and its subtree
// erased, the keys of its subtree declared moved.  The row's certified branch is held, so every
// re-host takes this rule.  Hand-built cases for each condition and effect, and random lineages
// where the rule and the moved sides are restated apart from the production code.
// ---------------------------------------------------------------------------------------------

/// The rehost row's election counters, in the order of the struct.
std::array<long long, 13> rhCounters(const NetworkRunContext& ctx) {
    const auto& c = ctx.counters;
    return {c.eq34_rh_released,      c.eq34_rh_not_freed,       c.eq34_rh_with_state,
            c.eq34_rh_carry,         c.eq34_rh_cold,            c.eq34_rh_asbuilt_zero,
            c.eq34_rh_asbuilt_whole, c.eq34_rh_asbuilt_frac,    c.eq34_rh_asbuilt_unknown,
            c.eq34_rh_arcs,          c.eq34_rh_rpb,             c.eq34_rh_pb,
            c.eq34_rh_declared};
}

enum RhCounter : std::size_t {
    kRhReleased, kRhNotFreed, kRhWithState, kRhCarry, kRhCold, kRhAsZero, kRhAsWhole, kRhAsFrac,
    kRhAsUnknown, kRhArcs, kRhRpb, kRhPb, kRhDeclared
};

/// Nothing of the rehost row has happened: no tally counted.
void expectNoRehostTrace(const NetworkRunContext& ctx, const std::string& what) {
    for (long long n : rhCounters(ctx)) EXPECT_EQ(n, 0) << what;
}

// A satellite re-hosts onto a carried arc at another station: the as-built rule steps its pin by a known
// fraction (the target is the rounded carry, the displacement the target less the carry).  The release keeps
// the rounded target, takes an unknown step, re-references the key and erases its carries at every station.
TEST(NetworkArcGraphOracle, RehostRowReleasesASatelliteThatMovesOntoACarriedArcAtAnotherStation) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "rehost row on" : "rehost row off";
        KeptBed bed = makeRowsBed(lm, armed ? std::vector<std::string>{"rehost"} : std::vector<std::string>{},
                                  8400 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        ASSERT_EQ(bed.ctx->knobs.eq34_row_rehost, armed) << what;
        // G03 hangs under C at epoch 1 and under A at epoch 2 (its arc at C is gone).
        bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G03"}})));
        putStaleCarry(*bed.ctx, 0, "G03", "L1C", 5.3 * lam);    // the arc it moves onto
        putStaleCarry(*bed.ctx, 1, "G03", "L1C", 2.2 * lam);    // a carry of its key elsewhere
        putStaleCarry(*bed.ctx, 2, "G03", "L1C", -1.4 * lam);   // ... and at the host it left
        putStaleCarry(*bed.ctx, 2, "G01", "L1C", 3.4 * lam);    // touches neither
        putRpbCarry(*bed.ctx, 1);
        putPbPrior(*bed.ctx, "G03");
        putPbPrior(*bed.ctx, "G02");
        const ChainRun r = bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{0, "G03"}})));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const ChainEdgeObs* g3 = keptEdge(obs, 0, "G03");
        ASSERT_TRUE(g3) << what;
        EXPECT_TRUE(g3->sat_is_child && g3->had_parent) << what;
        EXPECT_FALSE(g3->incumbent_same || g3->incumbent_flipped) << what;
        // The as-built draft: a host change that reads the carry, a known fractional step.
        EXPECT_TRUE(g3->edge_changed) << what;
        EXPECT_EQ(g3->cause, ChainLegacyCause::RehostCarry) << what;
        EXPECT_TRUE(g3->legacy_known) << what;
        EXPECT_NEAR(g3->legacy_target_m, 5.0 * lam, 1e-12) << what;
        EXPECT_NEAR(g3->legacy_pinmove_m, -0.3 * lam, 1e-12) << what;
        if (!armed) {
            EXPECT_TRUE(g3->known && !g3->row_armed) << what;
            EXPECT_NEAR(g3->target_m, 5.0 * lam, 1e-12) << what;
            EXPECT_NEAR(g3->pinmove_m, -0.3 * lam, 1e-12) << what;
            EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty()) << what;
            for (int sta : {0, 1, 2}) EXPECT_TRUE(hasCarry(*bed.ctx, sta, "G03")) << what << " " << sta;
            EXPECT_TRUE(obs.releases.empty()) << what;
            expectNoRehostTrace(*bed.ctx, what);
            continue;
        }
        // Released: the target is the rounded carry the draft took, the step unknown, no displacement.
        EXPECT_TRUE(g3->row_armed) << what;
        EXPECT_FALSE(g3->known) << what;
        EXPECT_NEAR(g3->target_m, 5.0 * lam, 1e-12) << what;
        EXPECT_EQ(g3->target_m, g3->legacy_target_m) << what;
        EXPECT_EQ(g3->pinmove_m, 0.0) << what;
        EXPECT_TRUE(g3->edge_changed) << what;   // the draft's host facts are left as they are
        EXPECT_TRUE(std::isnan(g3->step_m)) << what;
        EXPECT_NEAR(r.stations[0].pinned_amb_targets.at("G03_L1C"), 5.0 * lam, 1e-12) << what;
        // The key is re-referenced and its carries erased at every station; the rest stay.
        EXPECT_EQ(r.events.phase_datum.eq34_reref, (std::set<std::pair<std::string, std::string>>{{"G03", "L1C"}})) << what;
        for (int sta : {0, 1, 2}) EXPECT_FALSE(hasCarry(*bed.ctx, sta, "G03")) << what << " " << sta;
        EXPECT_TRUE(hasCarry(*bed.ctx, 2, "G01")) << what;
        EXPECT_TRUE(hasRpbCarry(*bed.ctx, 1)) << what;
        EXPECT_EQ(bed.ctx->carry.prev_carry.size(), 2u) << what;
        // The counters: the rehost row's, none of the returning row's.
        const auto c = rhCounters(*bed.ctx);
        EXPECT_EQ(c[kRhReleased], 1) << what;
        EXPECT_EQ(c[kRhNotFreed], 0) << what;
        EXPECT_EQ(c[kRhWithState], 1) << what;
        EXPECT_EQ(c[kRhCarry], 1) << what;
        EXPECT_EQ(c[kRhCold], 0) << what;
        EXPECT_EQ(c[kRhAsFrac], 1) << what;
        EXPECT_EQ(c[kRhAsZero] + c[kRhAsWhole] + c[kRhAsUnknown], 0) << what;
        EXPECT_EQ(c[kRhArcs], 3) << what;
        EXPECT_EQ(c[kRhRpb], 0) << what;
        EXPECT_EQ(c[kRhPb], 1) << what;
        EXPECT_EQ(c[kRhDeclared], 1) << what;
        for (long long n : retCounters(*bed.ctx)) EXPECT_EQ(n, 0) << what;
        ASSERT_EQ(obs.releases.size(), 1u) << what;
        const ChainReleaseObs& rel = obs.releases[0];
        EXPECT_EQ(rel.row, ChainReleaseRow::Rehost) << what;
        EXPECT_EQ(rel.vertex, "S:G03") << what;
        EXPECT_EQ(rel.station, 0) << what;
        EXPECT_EQ(rel.sat, "G03") << what;
        EXPECT_EQ(rel.sats, std::vector<std::string>{"G03"}) << what;
        EXPECT_TRUE(rel.stations.empty()) << what;
        EXPECT_EQ(rel.arcs, 3) << what;
        EXPECT_EQ(rel.pb, 1) << what;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

// A satellite re-hosts onto an arc whose link the ring fix decided at the epoch before.  The hold has not pulled the
// carried floats yet: the two bands stand at 27.69 and 14.85 cycles, and the pair decided is 27 and 14.  The pins take
// that pair and not each band's nearest integer (28 and 15), so nothing behind the edge is renumbered by a cycle.
TEST(NetworkArcGraphOracle, ALinkThatEntersTheTreeAsItWasDecidedTakesTheDecidedPair) {
    enum class Link { None, NotHeld, Tripped, Latched, GapUnmeasured, SetFree, Decided, Pulled };
    struct Band { std::string signal; char digit; double carry; double decided; double nearest; };
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    int tag = 8480;
    for (const Band& b : {Band{"L1C", '1', 27.69, 27.0, 28.0}, Band{"L2W", '2', 14.85, 14.0, 15.0}})
        for (const Link link : {Link::None, Link::NotHeld, Link::Tripped, Link::Latched, Link::GapUnmeasured,
                                Link::SetFree, Link::Decided, Link::Pulled}) {
            const std::string what = b.signal + " case " + std::to_string(static_cast<int>(link));
            const double lam = nominalWavelengthOfDigitM(System::GPS, b.digit);
            ASSERT_GT(lam, 0.0) << what;
            KeptBed bed = makeRowsBed(lm, {"rehost"}, tag++, names);
            ASSERT_TRUE(bed.cfg && bed.ctx) << what;
            // G03 hangs under C at epoch 1 and under A at epoch 2 (its arc at C is gone).
            bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{2, "G03"}}), b.signal));
            // Decided at second 30.  The float was last solved then, or an epoch later: with the hold (Pulled), or set
            // free of it by the second solve of that epoch (SetFree), after which the data's own value counts.
            LocalCarry lc{};
            lc.value_abs   = (link == Link::Pulled ? b.decided : b.carry) * lam;
            lc.var         = 1e-4;
            lc.last_seen_s = link == Link::Pulled || link == Link::SetFree ? 60.0 : 30.0;
            net::putArc(bed.ctx->entities, std::make_tuple(0, std::string("G03"), b.signal), &net::ArcState::amb) = lc;
            if (link != Link::None) {
                bed.ctx->carry.ring_fix = std::make_unique<NetworkRingFix>();
                NetworkRingFix& rf = *bed.ctx->carry.ring_fix;
                rf.rehost_keep_carry = true;
                const RingFixLinkId id{0, "G03", "L1C", "L2W"};
                RingFixLink& L = rf.links[id];
                L.n1 = 27;
                L.n2 = 14;
                L.held = link != Link::NotHeld;
                L.decided_s = 30.0;
                L.monitor_trip = link == Link::Tripped;
                if (link == Link::GapUnmeasured) {   // back across a gap this epoch, its pair not measured
                    rf.entry_revalidate = true;
                    rf.keep_evidence[id].resumed = true;
                }
                RingFixLink& other = rf.links[RingFixLinkId{0, "G02", "L1C", "L2W"}];   // another satellite's link
                other.held = true;
                other.n1 = other.n2 = 5;
            }
            std::set<std::pair<int, std::string>> freed;
            if (link == Link::Latched) freed.insert({0, StateKeys::makeAmbiguityKey("G03", b.signal)});
            const ChainRun r = bed.elect(arcsChainEpoch(3, arcsPlus(kPathArcs, {{0, "G03"}}), b.signal), freed);
            ASSERT_TRUE(r.events.phase_datum.chain) << what;
            const ChainEdgeObs* g3 = keptEdge(*r.events.phase_datum.chain, 0, "G03");
            ASSERT_TRUE(g3) << what;
            const bool takes = link == Link::Decided || link == Link::Pulled;
            const double want = (takes ? b.decided : b.nearest) * lam;
            EXPECT_NEAR(g3->target_m, want, 1e-9) << what;
            EXPECT_NEAR(r.stations[0].pinned_amb_targets.at("G03_" + b.signal), want, 1e-9) << what;
            EXPECT_EQ(bed.ctx->counters.eq34_pin_decided, link == Link::Decided ? 1 : 0) << what;
            // The side behind a link that is not pulled yet is released as before; behind a pulled one it is kept.
            EXPECT_EQ(bed.ctx->counters.eq34_rh_released, link == Link::Pulled || link == Link::Latched ? 0 : 1) << what;
        }
}

// A receiver re-hosts cold (no carry at its new host) with two child satellites, a receiver below one of
// them and chords to satellites outside the moved side: the moved side is the receiver, the satellites and
// the receiver below them.  Every carry that relates the side to the rest is erased, the receivers of the
// side lose their phase-bias carries, the satellites are re-referenced and declared.
TEST(NetworkArcGraphOracle, RehostRowReleasesAColdReceiverWithItsSubtreeAndTheChordsOutsideTheMovedSide) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC", "DDDD", "EEEE"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    // D (station 3) hangs under G03 (with C) and carries the satellites G08 and G09; E (station 4) hangs under G08.
    const ArcList before_arcs = arcsPlus(kPathArcs, {{2, "G03"}, {3, "G03"}, {3, "G08"}, {3, "G09"}, {4, "G08"}});
    // At epoch 2 D loses G03 and sees G02: it re-hosts onto G02 with its subtree.
    const ArcList after_arcs = arcsPlus(kPathArcs, {{2, "G03"}, {3, "G02"}, {3, "G08"}, {3, "G09"}, {4, "G08"}});
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "rehost row on" : "rehost row off";
        KeptBed bed = makeRowsBed(lm, armed ? std::vector<std::string>{"rehost"} : std::vector<std::string>{},
                                  8410 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        bed.elect(arcsChainEpoch(5, before_arcs));
        putStaleCarry(*bed.ctx, 3, "G01", "L1C", 2.6 * lam);    // the receiver to a satellite outside the side
        putStaleCarry(*bed.ctx, 3, "G07", "L1C", -1.4 * lam);   // ... and to one that is absent
        putStaleCarry(*bed.ctx, 4, "G01", "L1C", 0.8 * lam);    // the receiver below the satellites
        putStaleCarry(*bed.ctx, 0, "G08", "L1C", 5.5 * lam);    // a satellite of the side at a receiver outside it
        putStaleCarry(*bed.ctx, 1, "G09", "L1C", -4.5 * lam);
        putStaleCarry(*bed.ctx, 0, "G02", "L1C", -2.2 * lam);   // outside the side altogether
        putStaleCarry(*bed.ctx, 2, "G01", "L1C", 3.4 * lam);
        for (int sta : {0, 3, 4}) putRpbCarry(*bed.ctx, sta);
        for (const char* sat : {"G08", "G09", "G02"}) putPbPrior(*bed.ctx, sat);
        const ChainRun r = bed.elect(arcsChainEpoch(5, after_arcs));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const ChainEdgeObs* d2 = keptEdge(obs, 3, "G02");
        ASSERT_TRUE(d2) << what;
        EXPECT_FALSE(d2->sat_is_child) << what;
        EXPECT_TRUE(d2->had_parent && !d2->incumbent_same && !d2->incumbent_flipped) << what;
        EXPECT_EQ(d2->cause, ChainLegacyCause::RehostCold) << what;   // no carry at the new host: an unknown step
        EXPECT_FALSE(d2->legacy_known) << what;
        if (!armed) {
            EXPECT_FALSE(d2->row_armed) << what;
            EXPECT_TRUE(obs.releases.empty()) << what;
            // The as-built unknown step re-references the child satellites (their carries go), but the chords of
            // the receivers of the side to satellites outside it stay: only the release erases them.
            EXPECT_TRUE(hasCarry(*bed.ctx, 3, "G01") && hasCarry(*bed.ctx, 3, "G07") && hasCarry(*bed.ctx, 4, "G01")) << what;
            EXPECT_FALSE(hasCarry(*bed.ctx, 0, "G08")) << what;
            expectNoRehostTrace(*bed.ctx, what);
            continue;
        }
        EXPECT_TRUE(d2->row_armed && !d2->known) << what;
        EXPECT_EQ(d2->target_m, 0.0) << what;                  // the draft's target: a cold re-host
        EXPECT_EQ(d2->pinmove_m, 0.0) << what;
        EXPECT_TRUE(std::isnan(d2->step_m)) << what;
        // The satellites of the side are re-referenced; the births' own edges are the draft's.
        EXPECT_EQ(r.events.phase_datum.eq34_reref,
                  (std::set<std::pair<std::string, std::string>>{{"G08", "L1C"}, {"G09", "L1C"}})) << what;
        for (const auto& [sta, sat] : std::vector<std::pair<int, std::string>>{
                 {3, "G01"}, {3, "G07"}, {4, "G01"}, {0, "G08"}, {1, "G09"}})
            EXPECT_FALSE(hasCarry(*bed.ctx, sta, sat)) << what << " " << sta << " " << sat;
        for (const auto& [sta, sat] : std::vector<std::pair<int, std::string>>{{0, "G02"}, {2, "G01"}})
            EXPECT_TRUE(hasCarry(*bed.ctx, sta, sat)) << what << " " << sta << " " << sat;
        for (int sta : {3, 4}) EXPECT_FALSE(hasRpbCarry(*bed.ctx, sta)) << what << " " << sta;
        EXPECT_TRUE(hasRpbCarry(*bed.ctx, 0)) << what;
        const auto c = rhCounters(*bed.ctx);
        EXPECT_EQ(c[kRhReleased], 1) << what;
        EXPECT_EQ(c[kRhCold], 1) << what;
        EXPECT_EQ(c[kRhCarry], 0) << what;
        EXPECT_EQ(c[kRhAsUnknown], 1) << what;
        EXPECT_EQ(c[kRhAsZero] + c[kRhAsWhole] + c[kRhAsFrac], 0) << what;
        EXPECT_EQ(c[kRhWithState], 1) << what;
        EXPECT_EQ(c[kRhArcs], 5) << what;                      // 2 by satellite (G08, G09), 3 by receiver (D twice, E)
        EXPECT_EQ(c[kRhRpb], 2) << what;
        EXPECT_EQ(c[kRhPb], 2) << what;
        EXPECT_EQ(c[kRhDeclared], 2) << what;
        ASSERT_EQ(obs.releases.size(), 1u) << what;
        const ChainReleaseObs& rel = obs.releases[0];
        EXPECT_EQ(rel.row, ChainReleaseRow::Rehost) << what;
        EXPECT_EQ(rel.vertex, "R:3") << what;
        EXPECT_EQ(rel.sat, "G02") << what;
        EXPECT_EQ(rel.station, 3) << what;
        EXPECT_FALSE(rel.sat_is_child) << what;
        auto sorted = [](auto v) { std::sort(v.begin(), v.end()); return v; };
        EXPECT_EQ(sorted(rel.sats), (std::vector<std::string>{"G08", "G09"})) << what;
        EXPECT_EQ(sorted(rel.stations), (std::vector<int>{3, 4})) << what;
        EXPECT_EQ(rel.arcs, 5) << what;
        EXPECT_EQ(rel.rpb, 2) << what;
        EXPECT_EQ(rel.pb, 2) << what;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

// A flipped kept edge below a re-host: with the kept row armed beside the rehost row, the reversed path and the
// edge that kept its direction hold their frozen targets, and their children are in the moved side of the
// re-host above them (their step is unknown, their satellites re-referenced).
TEST(NetworkArcGraphOracle, RehostRowTakesTheKeptEdgesBelowAReHostIntoItsMovedSideAndTheyKeepTheirTargets) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeRowsBed(lm, {"kept", "rehost"}, 8420, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    ASSERT_TRUE(bed.ctx->knobs.eq34_row_kept && bed.ctx->knobs.eq34_row_rehost);
    // The scene of the kept row's reversed path: A - G01 - B - G02 - C, then A loses G01 and sees G02.
    bed.elect(arcsChainEpoch(3, {{0, "G01"}, {1, "G01"}, {1, "G02"}, {2, "G02"}}));
    putPrevTarget(*bed.ctx, 0, "G01", "L1C", 2.0 * lam);
    putPrevTarget(*bed.ctx, 1, "G01", "L1C", -4.0 * lam);
    putPrevTarget(*bed.ctx, 1, "G02", "L1C", 7.0 * lam);
    putPrevTarget(*bed.ctx, 2, "G02", "L1C", -1.0 * lam);
    putStaleCarry(*bed.ctx, 0, "G02", "L1C", 5.3 * lam);
    putStaleCarry(*bed.ctx, 1, "G02", "L1C", 9.2 * lam);
    putStaleCarry(*bed.ctx, 2, "G02", "L1C", -3.1 * lam);
    const ChainRun r = bed.elect(arcsChainEpoch(3, {{0, "G02"}, {1, "G01"}, {1, "G02"}, {2, "G02"}}));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* up = keptEdge(obs, 0, "G02");   // the new edge: a re-host of G02
    const ChainEdgeObs* b2 = keptEdge(obs, 1, "G02");   // reversed, held
    const ChainEdgeObs* b1 = keptEdge(obs, 1, "G01");   // reversed, held
    const ChainEdgeObs* c2 = keptEdge(obs, 2, "G02");   // as before, held
    ASSERT_TRUE(up && b2 && b1 && c2);
    EXPECT_TRUE(up->row_armed && !up->known);
    EXPECT_NEAR(up->target_m, 5.0 * lam, 1e-12);
    EXPECT_EQ(up->pinmove_m, 0.0);
    // The held edges keep their frozen targets and are the kept row's, not the rehost row's.
    EXPECT_EQ(b2->target_m, 7.0 * lam);
    EXPECT_EQ(b1->target_m, -4.0 * lam);
    EXPECT_EQ(c2->target_m, -1.0 * lam);
    for (const ChainEdgeObs* h : {b2, b1, c2}) {
        EXPECT_TRUE(h->row_armed && h->known && h->pinmove_m == 0.0);
        EXPECT_TRUE(std::isnan(h->step_m));   // the unknown step of the moved side passes down
    }
    EXPECT_EQ(r.stations[1].pinned_amb_targets.at("G02_L1C"), 7.0 * lam);
    EXPECT_EQ(r.events.phase_datum.eq34_reref,
              (std::set<std::pair<std::string, std::string>>{{"G01", "L1C"}, {"G02", "L1C"}}));
    const auto& cnt = bed.ctx->counters;
    EXPECT_EQ(cnt.eq34_kept_held, 3);
    EXPECT_EQ(cnt.eq34_kept_flipped, 2);
    const auto c = rhCounters(*bed.ctx);
    EXPECT_EQ(c[kRhReleased], 1);
    EXPECT_EQ(c[kRhCarry], 1);
    EXPECT_EQ(c[kRhAsFrac], 1);
    EXPECT_EQ(c[kRhArcs], 3);   // the carries of G02 at the three stations
    EXPECT_EQ(c[kRhDeclared], 2);
    // One release: its moved side is G02, G01 and the receivers B and C, listed once.
    ASSERT_EQ(obs.releases.size(), 1u);
    const ChainReleaseObs& rel = obs.releases[0];
    EXPECT_EQ(rel.row, ChainReleaseRow::Rehost);
    EXPECT_EQ(rel.vertex, "S:G02");
    auto sorted = [](auto v) { std::sort(v.begin(), v.end()); return v; };
    EXPECT_EQ(sorted(rel.sats), (std::vector<std::string>{"G01", "G02"}));
    EXPECT_EQ(sorted(rel.stations), (std::vector<int>{1, 2}));
    EXPECT_EQ(rel.arcs, 3);
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// A re-host whose arc is in the epoch's free-epoch latch is the slip row's case: the rehost row leaves it as
// built and counts it.
TEST(NetworkArcGraphOracle, RehostRowLeavesAReHostInTheFreeEpochLatchToTheSlipRow) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const ArcList before_arcs = arcsPlus(kPathArcs, {{2, "G03"}});
    const ArcList after_arcs  = arcsPlus(kPathArcs, {{0, "G03"}});
    const std::set<std::pair<int, std::string>> freed{{0, StateKeys::makeAmbiguityKey("G03", "L1C")}};
    KeptBed bed = makeRowsBed(lm, {"rehost"}, 8430, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(3, before_arcs));
    putStaleCarry(*bed.ctx, 0, "G03", "L1C", 5.3 * lam);
    putPbPrior(*bed.ctx, "G03");
    const ChainRun r = bed.elect(arcsChainEpoch(3, after_arcs), freed);
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEdgeObs* g3 = keptEdge(*r.events.phase_datum.chain, 0, "G03");
    ASSERT_TRUE(g3);
    EXPECT_TRUE(g3->had_parent);
    EXPECT_FALSE(g3->row_armed);
    EXPECT_TRUE(g3->known);                        // the as-built edge: a known fractional step
    EXPECT_NEAR(g3->pinmove_m, -0.3 * lam, 1e-12);
    EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty());
    EXPECT_TRUE(hasCarry(*bed.ctx, 0, "G03"));
    EXPECT_TRUE(r.events.phase_datum.chain->releases.empty());
    const auto c = rhCounters(*bed.ctx);
    EXPECT_EQ(c[kRhNotFreed], 1);
    EXPECT_EQ(c[kRhReleased] + c[kRhArcs] + c[kRhPb] + c[kRhDeclared] + c[kRhWithState], 0);
    // The same move without the latch is released: the latch is the only difference.
    KeptBed twin = makeRowsBed(lm, {"rehost"}, 8431, names);
    ASSERT_TRUE(twin.cfg && twin.ctx);
    twin.elect(arcsChainEpoch(3, before_arcs));
    putStaleCarry(*twin.ctx, 0, "G03", "L1C", 5.3 * lam);
    twin.elect(arcsChainEpoch(3, after_arcs));
    EXPECT_EQ(rhCounters(*twin.ctx)[kRhReleased], 1);
    EXPECT_EQ(rhCounters(*twin.ctx)[kRhNotFreed], 0);
}

// A returning edge and a re-host in one election: each release carries its row, the counters split by row,
// and neither row touches the other's edge.
TEST(NetworkArcGraphOracle, ARehostAndAReturningEdgeInOneElectionAreReleasedUnderTheirOwnRows) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC", "DDDD"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeRowsBed(lm, {"returning", "rehost"}, 8440, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    ASSERT_TRUE(bed.ctx->knobs.eq34_row_returning && bed.ctx->knobs.eq34_row_rehost);
    const ArcList base = arcsPlus(kPathArcs, {{3, "G02"}});
    bed.elect(arcsChainEpoch(4, arcsPlus(base, {{2, "G03"}, {3, "G04"}})));   // G03 under C, G04 under D
    bed.elect(arcsChainEpoch(4, arcsPlus(base, {{3, "G04"}})));               // G03 away
    putStaleCarry(*bed.ctx, 0, "G03", "L1C", 1.7 * lam);
    putStaleCarry(*bed.ctx, 1, "G03", "L1C", -2.2 * lam);
    putStaleCarry(*bed.ctx, 0, "G04", "L1C", 3.3 * lam);
    putStaleCarry(*bed.ctx, 1, "G04", "L1C", 4.6 * lam);
    putStaleCarry(*bed.ctx, 2, "G04", "L1C", -0.4 * lam);
    putPbPrior(*bed.ctx, "G03");
    putPbPrior(*bed.ctx, "G04");
    // G03 returns under C; G04 moves from D onto A.
    const ChainRun r = bed.elect(arcsChainEpoch(4, arcsPlus(base, {{2, "G03"}, {0, "G04"}})));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* g3 = keptEdge(obs, 2, "G03");
    const ChainEdgeObs* g4 = keptEdge(obs, 0, "G04");
    ASSERT_TRUE(g3 && g4);
    EXPECT_TRUE(g3->row_armed && g4->row_armed);
    EXPECT_FALSE(g3->had_parent);
    EXPECT_TRUE(g4->had_parent);
    EXPECT_EQ(g3->target_m, 0.0);                          // the returning row: the first-sighting target
    EXPECT_NEAR(g4->target_m, 3.0 * lam, 1e-12);           // the rehost row: the rounded carry the draft took
    ASSERT_EQ(obs.releases.size(), 2u);
    const ChainReleaseObs* ret = obs.releases[0].vertex == "S:G03" ? &obs.releases[0] : &obs.releases[1];
    const ChainReleaseObs* reh = obs.releases[0].vertex == "S:G04" ? &obs.releases[0] : &obs.releases[1];
    EXPECT_EQ(ret->vertex, "S:G03");
    EXPECT_EQ(reh->vertex, "S:G04");
    EXPECT_EQ(ret->row, ChainReleaseRow::Returning);
    EXPECT_EQ(reh->row, ChainReleaseRow::Rehost);
    EXPECT_EQ(ret->arcs, 2);
    EXPECT_EQ(reh->arcs, 3);
    // The counters split by the row of the release.
    const auto rc = retCounters(*bed.ctx);
    const auto hc = rhCounters(*bed.ctx);
    EXPECT_EQ(rc[kRetReleased], 1);
    EXPECT_EQ(rc[kRetArcs], 2);
    EXPECT_EQ(rc[kRetPb], 1);
    EXPECT_EQ(rc[kRetDeclared], 1);
    EXPECT_EQ(hc[kRhReleased], 1);
    EXPECT_EQ(hc[kRhArcs], 3);
    EXPECT_EQ(hc[kRhPb], 1);
    EXPECT_EQ(hc[kRhDeclared], 1);
    EXPECT_EQ(hc[kRhCarry], 1);
    EXPECT_EQ(rc[kRetAsPinRound], 0);                      // the returning edge had no carry to round
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// With the rehost entry absent the rehost row leaves no trace, whatever else is armed: no tally counted and
// every release comes from the returning row.
TEST(NetworkArcGraphOracle, RehostRowAbsentLeavesNoRehostTraceWithTheKeptAndReturningRowsArmed) {
    std::mt19937 rng(20261107u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_rehost_absent", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_released = 0, n_hosts = 0;
    for (int lineage = 0; lineage < 3; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        kn.rows = {"kept", "returning"};
        ChainWorld w = randomChainWorld(rng);
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 9800 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_FALSE(ctx.knobs.eq34_row_rehost);
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape);
            perturbChainCarry(rng, w, e, ctx, ctx);
            perturbChainLedger(rng, e, ctx, ep);
            perturbReturning(rng, w, e, ctx);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet, {});
            ASSERT_TRUE(r.events.phase_datum.chain);
            for (const ChainReleaseObs& rel : r.events.phase_datum.chain->releases) {
                ASSERT_EQ(rel.row, ChainReleaseRow::Returning) << "lineage " << lineage << " epoch " << ep;
                ++n_released;
            }
            for (const ChainEdgeObs& o : r.events.phase_datum.chain->edges)
                if (o.had_parent && !o.incumbent_same && !o.incumbent_flipped) {
                    ASSERT_FALSE(o.row_armed) << "lineage " << lineage << " epoch " << ep;   // a re-host stays as built
                    ++n_hosts;
                }
            ++n_epochs;
        }
        expectNoRehostTrace(ctx, "lineage " + std::to_string(lineage));
    }
    EXPECT_GT(n_released, 100);
    EXPECT_GT(n_hosts, 100);
    std::cout << "[ NetworkArcGraphOracle ] rehost row absent: " << n_epochs << " epochs, " << n_released
              << " releases (all the returning row's), " << n_hosts << " re-host edges left as built\n";
}

/// The moved side a release must have, restated, with the row that released it.
struct WantRehostRelease : WantRelease {
    ChainReleaseRow row{ChainReleaseRow::Rehost};
};

TEST(NetworkArcGraphOracle, RehostRowReleasesExactlyTheObservatorysReHostsAndErasesWhatTouchesTheirMovedSides) {
    std::mt19937 rng(20261108u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_rehost_identity", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_edges = 0, n_rh = 0, n_ret = 0, n_not_freed = 0, n_nested = 0, n_receivers = 0;
    long long n_arcs = 0, n_rpb = 0, n_pb = 0, n_declared = 0, n_carry = 0, n_cold = 0, n_kept_held = 0;
    long long n_with_subtree = 0, n_kept_in_side = 0, n_flipped = 0;
    for (int lineage = 0; lineage < 8; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        const bool with_kept = lineage % 4 == 1 || lineage % 4 == 3;
        const bool with_ret  = lineage % 4 >= 2;
        kn.rows = {};
        if (with_kept) kn.rows.push_back("kept");
        if (with_ret)  kn.rows.push_back("returning");
        kn.rows.push_back("rehost");
        kn.family = lineage % 2 ? "pair" : "signal";
        const ChainBands mode = lineage % 2 ? ChainBands::BandOnly : ChainBands::Mixed;
        ChainWorld w = randomChainWorld(rng, mode);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 9600 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        ASSERT_TRUE(cfg->networkPhaseDatumEq34EventRowArmed("rehost")) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_TRUE(ctx.knobs.eq34_row_rehost);
        ASSERT_EQ(ctx.knobs.eq34_row_returning, with_ret);
        ASSERT_EQ(ctx.knobs.eq34_row_kept, with_kept);
        ASSERT_EQ(ctx.knobs.eq34_pair_family, lineage % 2 == 1);
        ASSERT_FALSE(ctx.knobs.eq34_seed_round);   // the cold target is 0
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape, mode);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx, ctx);
            perturbChainLedger(rng, e, ctx, ep);
            perturbReturning(rng, w, e, ctx);
            std::set<std::pair<int, std::string>> freed;   // the free-epoch latch of the epoch
            for (std::size_t i = 0; i < e.present.size(); ++i)
                for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
                    if (e.cnd.union_keys.count(amb) && chance(rng, 0.04)) freed.insert({static_cast<int>(i), amb});
            const KeptBefore kept_before = keptBefore(ctx, e);
            const ReturningBefore before = returningBefore(ctx, w, e);
            const auto rh0 = rhCounters(ctx);
            const auto ret0 = retCounters(ctx);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet, freed);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_TRUE(r.events.phase_datum.chain) << at;
            const ChainEpochObs& obs = *r.events.phase_datum.chain;
            const auto reref = r.events.phase_datum.eq34_reref;

            // The observatory's class of each edge against an empty memory: a re-host depends only on the facts
            // the election recorded and the latch, so the memory is not needed.
            ChainFrameCounters sink;
            const ChainFrameMemory none;
            const ChainEpochClass cls = chainClassifyEpoch(obs, none, freed, {}, sink);
            ASSERT_EQ(cls.edges.size(), obs.edges.size()) << at;

            // The rule, restated: which edges the rehost row releases, which the returning row does, and which the
            // rehost row leaves to the slip row.
            std::vector<WantRehostRelease> want;
            std::map<std::pair<std::string, std::string>, std::size_t> release_of;   // (group, vertex key) -> its release
            long long want_not_freed = 0, want_zero = 0, want_whole = 0, want_frac = 0, want_unknown = 0;
            long long want_carry = 0, want_cold = 0;
            for (std::size_t k = 0; k < obs.edges.size(); ++k) {
                const ChainEdgeObs& o = obs.edges[k];
                const std::string amb = StateKeys::makeAmbiguityKey(o.sat, o.signal);
                const bool kept_held = with_kept && keptWant(kept_before, o, freed) == KeptWant::Held;
                // The returning row's rule, restated as in its own oracle.
                bool absent = false;
                if (o.sat_is_child) {
                    absent = before.anchor.count(amb) == 0;
                } else {
                    absent = before.rx_parent.count({o.station, o.group}) == 0;
                    const auto datum = before.datum.find(o.group);
                    if (datum != before.datum.end() && datum->second == o.station_name) absent = false;
                    for (const auto& [key, root] : before.root)
                        if (root == o.station_name && groupOfAmb(key) == o.group) absent = false;
                }
                const bool seen = o.sat_is_child ? before.seen_sat.count(amb) != 0
                                                 : before.seen_rx.count({o.station, o.group}) != 0;
                const bool in_latch = freed.count({o.station, amb}) != 0;
                const bool ret_released = with_ret && !kept_held && absent && seen && !in_latch;
                // The rehost row's rule: the child had a parent at the last election and the arc was no tree edge then.
                const auto host = before.anchor.find(amb);
                const auto rxp = before.rx_parent.find({o.station, o.group});
                const bool had_parent = o.sat_is_child ? host != before.anchor.end() : rxp != before.rx_parent.end();
                const bool was_sat_edge = host != before.anchor.end() && host->second == o.station_name;
                const bool was_rx_edge  = rxp != before.rx_parent.end() && rxp->second == o.sat;
                const bool rehost_cand = !kept_held && !ret_released && had_parent && !was_sat_edge && !was_rx_edge;
                const bool rh_released = rehost_cand && !in_latch;
                if (rehost_cand && in_latch) ++want_not_freed;
                if (kept_held && (o.incumbent_flipped)) ++n_flipped;
                n_kept_held += kept_held ? 1 : 0;
                // The observatory calls exactly these edges re-hosts (a latched one is a slip there).
                const ChainEventRow klass = cls.edges[k].row;
                ASSERT_EQ(klass == ChainEventRow::RehostUncertified || klass == ChainEventRow::RehostCertified,
                          had_parent && !was_sat_edge && !was_rx_edge && !in_latch) << at << " " << o.group << " " << o.sat;
                ASSERT_EQ(o.had_parent, had_parent) << at;
                ASSERT_EQ(o.row_armed, rh_released || ret_released || kept_held)
                    << at << " " << o.group << " " << o.station_name << " " << o.sat;
                std::optional<std::size_t> side;   // the release whose moved side this edge's child lies in
                if (rh_released || ret_released) {
                    ASSERT_FALSE(o.known) << at;
                    ASSERT_EQ(o.pinmove_m, 0.0) << at;
                    ASSERT_TRUE(std::isnan(o.step_m)) << at;
                    if (rh_released) {
                        // The rehost release keeps the draft's rounded integer target.
                        ASSERT_EQ(o.target_m, o.legacy_target_m) << at;
                        ASSERT_EQ(r.stations[static_cast<std::size_t>(o.station)].pinned_amb_targets.at(amb), o.target_m) << at;
                        ASSERT_TRUE(klass == ChainEventRow::RehostUncertified || klass == ChainEventRow::RehostCertified) << at;
                        if (!o.legacy_known)                                              ++want_unknown;
                        else if (o.legacy_pinmove_m == 0.0)                               ++want_zero;
                        else if (o.lambda_m > 0.0 && std::abs(o.legacy_pinmove_m / o.lambda_m
                                     - std::round(o.legacy_pinmove_m / o.lambda_m)) <= 1e-6) ++want_whole;
                        else                                                              ++want_frac;
                        if (std::isfinite(o.carry_m)) ++want_carry; else ++want_cold;
                        ++n_rh;
                    } else {
                        ++n_ret;
                    }
                    WantRehostRelease wr;
                    wr.group = o.group; wr.signal = o.signal; wr.vertex = o.child; wr.sat = o.sat;
                    wr.station = o.station; wr.comp = o.comp; wr.sat_is_child = o.sat_is_child;
                    wr.row = rh_released ? ChainReleaseRow::Rehost : ChainReleaseRow::Returning;
                    want.push_back(wr);
                    side = want.size() - 1;
                    if (release_of.count({o.group, o.parent})) ++n_nested;
                    if (!o.sat_is_child) ++n_receivers;
                } else {
                    if (!kept_held) {   // an edge no row decided is the as-built edge
                        ASSERT_EQ(o.legacy_known, o.known) << at;
                        ASSERT_TRUE(sameOrNan(o.legacy_pinmove_m, o.pinmove_m)) << at;
                        ASSERT_TRUE(sameOrNan(o.legacy_target_m, o.target_m)) << at;
                    }
                    const auto up = release_of.find({o.group, o.parent});
                    if (up != release_of.end()) {
                        side = up->second;
                        if (kept_held) ++n_kept_in_side;
                    }
                }
                if (!side) continue;
                release_of[{o.group, o.child}] = *side;
                if (o.sat_is_child) want[*side].sats.push_back(o.sat);
                else                want[*side].stations.push_back(o.station);
            }

            // The moved sides, and what the releases took from them, restated from the state before the election.
            std::map<std::pair<std::string, std::string>, std::size_t> side_of_sat;   // (satellite, signal) -> release
            std::map<std::pair<int, std::string>, std::size_t>         side_of_rx;    // (station, group) -> release
            for (std::size_t k = 0; k < want.size(); ++k) {
                for (const std::string& s : want[k].sats) side_of_sat[{s, want[k].signal}] = k;
                for (int s : want[k].stations) side_of_rx[{s, want[k].group}] = k;
            }
            for (const auto& [key, k] : side_of_sat) ASSERT_TRUE(reref.count(key)) << at;
            for (const net::ArcTuple& carry : before.carries) {
                const int sta = std::get<0>(carry);
                const std::string &sat = std::get<1>(carry), &sig = std::get<2>(carry);
                const auto by_sat = side_of_sat.find({sat, sig});
                const auto by_rx  = side_of_rx.find({sta, sat.substr(0, 1) + "|" + sig});
                const bool in_reref = reref.count({sat, sig}) != 0;
                if (by_sat != side_of_sat.end()) {
                    ++want[by_sat->second].arcs;
                    ASSERT_FALSE(hasCarry(ctx, sta, sat, sig)) << at << " " << sta << " " << sat;
                } else if (by_rx != side_of_rx.end()) {
                    if (!in_reref) ++want[by_rx->second].arcs;
                    ASSERT_FALSE(hasCarry(ctx, sta, sat, sig)) << at << " " << sta << " " << sat;
                } else if (!in_reref) {
                    ASSERT_TRUE(hasCarry(ctx, sta, sat, sig)) << at << " " << sta << " " << sat;
                }
            }
            for (const auto& [key, k] : side_of_rx) {
                const std::string rpb_key = rpbKeyOfGroup(key.second);
                if (before.rpb.count({key.first, rpb_key}) == 0) continue;
                ++want[k].rpb;
                ASSERT_EQ(net::get(ctx.entities.stations, StationId{key.first}, &net::StationState::signals, rpb_key,
                                   &net::StationSignalState::rpb), nullptr) << at;
            }
            for (const auto& [sat, sig] : before.pb) {
                const auto by_sat = side_of_sat.find({sat, sig});
                if (by_sat != side_of_sat.end()) ++want[by_sat->second].pb;
            }

            // The record of the releases.
            ASSERT_EQ(obs.releases.size(), want.size()) << at;
            std::array<long long, 2> sum_arcs{}, sum_rpb{}, sum_pb{}, sum_declared{}, n_state{}, n_rel{};
            for (std::size_t k = 0; k < want.size(); ++k) {
                const ChainReleaseObs& got = obs.releases[k];
                const WantRehostRelease& exp = want[k];
                ASSERT_EQ(got.row, exp.row) << at << " release " << k;
                ASSERT_EQ(got.group, exp.group) << at;
                ASSERT_EQ(got.signal, exp.signal) << at;
                ASSERT_EQ(got.vertex, exp.vertex) << at;
                ASSERT_EQ(got.sat, exp.sat) << at;
                ASSERT_EQ(got.station, exp.station) << at;
                ASSERT_EQ(got.comp, exp.comp) << at;
                ASSERT_EQ(got.sat_is_child, exp.sat_is_child) << at;
                auto sorted = [](auto v) { std::sort(v.begin(), v.end()); return v; };
                ASSERT_EQ(sorted(got.sats), sorted(exp.sats)) << at;
                ASSERT_EQ(sorted(got.stations), sorted(exp.stations)) << at;
                ASSERT_EQ(got.arcs, exp.arcs) << at << " release " << k;
                ASSERT_EQ(got.rpb, exp.rpb) << at << " release " << k;
                ASSERT_EQ(got.pb, exp.pb) << at << " release " << k;
                const std::size_t row = exp.row == ChainReleaseRow::Rehost ? 1 : 0;
                sum_arcs[row] += exp.arcs;
                sum_rpb[row] += exp.rpb;
                sum_pb[row] += exp.pb;
                sum_declared[row] += static_cast<long long>(exp.sats.size());
                ++n_rel[row];
                if (exp.arcs + exp.rpb + exp.pb > 0) ++n_state[row];
                if (exp.sats.size() + exp.stations.size() > 1) ++n_with_subtree;
            }

            // The tallies of the election, split by the row of the release.
            const auto rh1 = rhCounters(ctx);
            const auto ret1 = retCounters(ctx);
            const auto dh = [&](RhCounter k) { return rh1[k] - rh0[k]; };
            const auto dr = [&](RetCounter k) { return ret1[k] - ret0[k]; };
            ASSERT_EQ(dh(kRhReleased), n_rel[1]) << at;
            ASSERT_EQ(dh(kRhNotFreed), want_not_freed) << at;
            ASSERT_EQ(dh(kRhWithState), n_state[1]) << at;
            ASSERT_EQ(dh(kRhCarry), want_carry) << at;
            ASSERT_EQ(dh(kRhCold), want_cold) << at;
            ASSERT_EQ(dh(kRhAsZero), want_zero) << at;
            ASSERT_EQ(dh(kRhAsWhole), want_whole) << at;
            ASSERT_EQ(dh(kRhAsFrac), want_frac) << at;
            ASSERT_EQ(dh(kRhAsUnknown), want_unknown) << at;
            ASSERT_EQ(dh(kRhArcs), sum_arcs[1]) << at;
            ASSERT_EQ(dh(kRhRpb), sum_rpb[1]) << at;
            ASSERT_EQ(dh(kRhPb), sum_pb[1]) << at;
            ASSERT_EQ(dh(kRhDeclared), sum_declared[1]) << at;
            ASSERT_EQ(dr(kRetReleased), n_rel[0]) << at;
            ASSERT_EQ(dr(kRetWithState), n_state[0]) << at;
            ASSERT_EQ(dr(kRetArcs), sum_arcs[0]) << at;
            ASSERT_EQ(dr(kRetRpb), sum_rpb[0]) << at;
            ASSERT_EQ(dr(kRetPb), sum_pb[0]) << at;
            ASSERT_EQ(dr(kRetDeclared), sum_declared[0]) << at;

            n_edges += static_cast<long long>(obs.edges.size());
            n_not_freed += want_not_freed;
            n_arcs += sum_arcs[1];
            n_rpb += sum_rpb[1];
            n_pb += sum_pb[1];
            n_declared += sum_declared[1];
            n_carry += want_carry;
            n_cold += want_cold;
            ++n_epochs;
        }
    }
    std::cout << "[ NetworkArcGraphOracle ] rehost row: " << n_epochs << " epochs, " << n_edges << " tree edges, "
              << n_rh << " re-hosts released (" << n_carry << " read a carry, " << n_cold << " cold; " << n_receivers
              << " receiver edges among all releases, " << n_nested << " below another release, "
              << n_with_subtree << " sides of more than one vertex), " << n_ret << " returning releases, "
              << n_not_freed << " left to the slip row, " << n_kept_held << " held by the kept row ("
              << n_flipped << " reversed, " << n_kept_in_side << " inside a moved side); the rehost releases erased "
              << n_arcs << " leveling carries, dropped " << n_rpb << " receiver phase-bias carries, counted " << n_pb
              << " priors and declared " << n_declared << " keys\n";
    EXPECT_GT(n_rh, 500);
    EXPECT_GT(n_carry, 100);
    EXPECT_GT(n_cold, 100);
    EXPECT_GT(n_ret, 30);
    EXPECT_GT(n_not_freed, 20);
    EXPECT_GT(n_arcs, 300);
    EXPECT_GT(n_rpb, 100);
    EXPECT_GT(n_pb, 50);
    EXPECT_GT(n_declared, 100);
    EXPECT_GT(n_nested, 30);
    EXPECT_GT(n_with_subtree, 50);
    EXPECT_GT(n_kept_in_side, 5);
}


// ---------------------------------------------------------------------------------------------
// The root row of the chain's event table (network.phase_datum_eq34_event_rows "root").  A
// component whose datum receiver is new (some satellite of it remembers another root) pins the new
// root's receiver phase bias at the value its last solve gave it, instead of 0, when the new root
// was a vertex of the last tree, the component is the one that keeps the old root and the carry is
// inside the horizon.  The satellites that remembered the old root keep their carries: their edges
// are not marked unknown on that account.  A root that stays a root keeps its target, one memory
// per receiver and band replaced at each election.  Hand-built cases for each condition and effect,
// and random lineages where the rule is restated apart from the production code.
// ---------------------------------------------------------------------------------------------

/// The root row's election counters, in the order of the struct.
std::array<long long, 6> rootCounters(const NetworkRunContext& ctx) {
    const auto& c = ctx.counters;
    return {c.eq34_root_handovers, c.eq34_root_pinned,     c.eq34_root_kept_edges,
            c.eq34_root_not_vertex, c.eq34_root_not_keeper, c.eq34_root_not_carry};
}

enum RootCounter : std::size_t {
    kRootHandovers, kRootPinned, kRootKeptEdges, kRootNotVertex, kRootNotKeeper, kRootNotCarry
};

/// The pinned targets the memory holds: every (station, receiver phase-bias key) -> value.
std::map<std::pair<int, std::string>, double> rootMemory(const NetworkRunContext& ctx) {
    std::map<std::pair<int, std::string>, double> m;
    net::forEach(ctx.entities.stations, &net::StationState::signals, &net::StationSignalState::eq34_root_rpb_target,
                 [&](const StationId& id, const std::string& key, const double& v) { m[{id.index, key}] = v; });
    return m;
}

/// Nothing of the root row has happened: no tally counted, no target remembered.
void expectNoRootTrace(const NetworkRunContext& ctx, const std::string& what) {
    for (long long n : rootCounters(ctx)) EXPECT_EQ(n, 0) << what;
    EXPECT_TRUE(rootMemory(ctx).empty()) << what;
}

/// A receiver phase-bias carry (GPS L1C) of @p sta with the given value and stash time.
void putRpbCarryAt(NetworkRunContext& ctx, int sta, double value, double last_seen_s = 0.0, double var = 1e-4) {
    LocalCarry lc{};
    lc.value_abs   = value;
    lc.var         = var;
    lc.last_seen_s = last_seen_s;
    net::put(ctx.entities.stations, StationId{sta}, &net::StationState::signals, gpsRpbKey(),
             &net::StationSignalState::rpb) = lc;
}

const double* rootTargetOf(const NetworkRunContext& ctx, int sta) {
    return net::get(ctx.entities.stations, StationId{sta}, &net::StationState::signals, gpsRpbKey(),
                    &net::StationSignalState::eq34_root_rpb_target);
}

const ChainRootObs* rootRecord(const ChainEpochObs& obs, int comp = 0) {
    for (const ChainRootObs& r : obs.roots)
        if (r.comp == comp) return &r;
    return nullptr;
}

/// The path A - G01 - B - G02 - C, whose root A leaves: B is elected (the first of the equals), its parent
/// satellite G01 remembers A.
const ArcList kRootGone{{1, "G01"}, {1, "G02"}, {2, "G02"}};

// The root of a path leaves and the new root has a carried bias: the bias is pinned at its carried value on the
// band, the satellites that remembered the old root keep their carries (their edges are known, decided by the row,
// where the as-built rule marks them unknown), the receiver below them keeps its bias carry, and the counters count
// one handover and the satellite edges kept.
TEST(NetworkArcGraphOracle, RootRowPinsANewRootAtItsCarriedBiasAndTheSatellitesOfTheOldFrameKeepTheirCarries) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    for (const bool armed : {false, true}) {
        const std::string what = armed ? "root row on" : "root row off";
        KeptBed bed = makeRowsBed(lm, armed ? std::vector<std::string>{"root"} : std::vector<std::string>{},
                                  8600 + (armed ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        ASSERT_EQ(bed.ctx->knobs.eq34_row_root, armed) << what;
        bed.elect(arcsChainEpoch(3, kPathArcs));
        putRpbCarryAt(*bed.ctx, 1, 0.07);
        putRpbCarryAt(*bed.ctx, 2, -0.11);
        putStaleCarry(*bed.ctx, 1, "G01", "L1C", 3.3 * lam);   // B's reversed edge reads it: a known fractional step
        putStaleCarry(*bed.ctx, 0, "G02", "L1C", 1.4 * lam);   // a carry of the satellite at the station that left
        const ChainRun r = bed.elect(arcsChainEpoch(3, kRootGone));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const ChainEdgeObs* g1 = keptEdge(obs, 1, "G01");   // reversed: G01 now hangs under B
        const ChainEdgeObs* g2 = keptEdge(obs, 1, "G02");   // as before, the satellite remembers A
        const ChainEdgeObs* c2 = keptEdge(obs, 2, "G02");   // the receiver below it
        ASSERT_TRUE(g1 && g2 && c2) << what;
        EXPECT_EQ(g1->r1, "BBBB") << what;
        EXPECT_TRUE(g1->root_unknown && g2->root_unknown) << what;
        EXPECT_TRUE(g1->incumbent_flipped && g2->incumbent_same) << what;
        EXPECT_EQ(g2->cause, ChainLegacyCause::RootHandover) << what;
        EXPECT_FALSE(g1->legacy_known || g2->legacy_known) << what;   // the as-built rule marks both unknown
        EXPECT_TRUE(r.stations[1].pinned_rpb_keys.count(gpsRpbKey())) << what;
        if (!armed) {
            EXPECT_TRUE(r.stations[1].pinned_rpb_targets.empty()) << what;
            EXPECT_FALSE(g1->known || g2->known || g1->row_armed || g2->row_armed) << what;
            EXPECT_EQ(r.events.phase_datum.eq34_reref,
                      (std::set<std::pair<std::string, std::string>>{{"G01", "L1C"}, {"G02", "L1C"}})) << what;
            EXPECT_FALSE(hasCarry(*bed.ctx, 0, "G02")) << what;
            EXPECT_FALSE(hasRpbCarry(*bed.ctx, 2)) << what;   // C hangs below an unknown step
            EXPECT_TRUE(obs.roots.empty()) << what;
            expectNoRootTrace(*bed.ctx, what);
            continue;
        }
        // The pin: B's bias at its carried value, on the band, and nothing for any other station.
        ASSERT_EQ(r.stations[1].pinned_rpb_targets.size(), 1u) << what;
        EXPECT_EQ(r.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07) << what;
        EXPECT_TRUE(r.stations[0].pinned_rpb_targets.empty() && r.stations[2].pinned_rpb_targets.empty()) << what;
        // The record of the handover.
        ASSERT_EQ(obs.roots.size(), 1u) << what;
        const ChainRootObs& ro = obs.roots[0];
        EXPECT_EQ(ro.group, "G|L1C") << what;
        EXPECT_EQ(ro.signal, "L1C") << what;
        EXPECT_EQ(ro.comp, 0) << what;
        EXPECT_EQ(ro.old_root, "AAAA") << what;
        EXPECT_EQ(ro.new_root, "BBBB") << what;
        EXPECT_EQ(ro.outcome, ChainRootOutcome::Pinned) << what;
        EXPECT_EQ(ro.target_m, 0.07) << what;
        EXPECT_NEAR(ro.sigma_m, 0.01, 1e-15) << what;
        // The satellite edges keep their frame: known, decided by the row, no displacement of their own where the
        // as-built draft had none.
        EXPECT_TRUE(g1->known && g1->row_armed) << what;
        EXPECT_NEAR(g1->pinmove_m, -0.3 * lam, 1e-12) << what;   // the reversed edge's own carry step, as built
        EXPECT_TRUE(g2->known && g2->row_armed) << what;
        EXPECT_EQ(g2->pinmove_m, 0.0) << what;
        EXPECT_EQ(g2->step_m, 0.0) << what;
        EXPECT_TRUE(c2->known) << what;
        EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty()) << what;
        EXPECT_TRUE(hasCarry(*bed.ctx, 0, "G02")) << what;
        EXPECT_TRUE(hasRpbCarry(*bed.ctx, 2)) << what;
        // The counters and the memory.
        const auto c = rootCounters(*bed.ctx);
        EXPECT_EQ(c[kRootHandovers], 1) << what;
        EXPECT_EQ(c[kRootPinned], 1) << what;
        EXPECT_EQ(c[kRootKeptEdges], 2) << what;
        EXPECT_EQ(c[kRootNotVertex] + c[kRootNotKeeper] + c[kRootNotCarry], 0) << what;
        ASSERT_TRUE(rootTargetOf(*bed.ctx, 1)) << what;
        EXPECT_EQ(*rootTargetOf(*bed.ctx, 1), 0.07) << what;
        EXPECT_EQ(rootMemory(*bed.ctx).size(), 1u) << what;
        // The observatory's class of the edges: both are the root-handover row's, armed.
        ChainFrameCounters sink;
        const ChainFrameMemory none;
        const ChainEpochClass cls = chainClassifyEpoch(obs, none, {}, {}, sink);
        std::size_t n_root_rows = 0;
        for (const ChainEdgeObs& e : cls.edges)
            if (e.row == ChainEventRow::RootHandover && e.row_armed) ++n_root_rows;
        EXPECT_EQ(n_root_rows, 2u) << what;
        EXPECT_EQ(sink.cf_root_pinned, 1) << what;
        EXPECT_EQ(sink.cf_root_left, 0) << what;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

// A root that stays a root keeps its target and counts no handover; the next handover moves the memory: the old
// root's field is dropped and the new root's written.
TEST(NetworkArcGraphOracle, RootRowKeepsTheTargetOfARootThatStaysAndMovesTheMemoryAtTheNextHandover) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    KeptBed bed = makeRowsBed(lm, {"root"}, 8610, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(3, kPathArcs));
    putRpbCarryAt(*bed.ctx, 1, 0.07);
    putRpbCarryAt(*bed.ctx, 2, -0.11);
    const ChainRun r2 = bed.elect(arcsChainEpoch(3, kRootGone));
    ASSERT_EQ(r2.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07);
    ASSERT_EQ(rootCounters(*bed.ctx)[kRootHandovers], 1);
    // B stays the root; its carry is not refreshed while it is pinned, and is anything now: the target is the memory's.
    putRpbCarryAt(*bed.ctx, 1, 9.9);
    const ChainRun r3 = bed.elect(arcsChainEpoch(3, kRootGone));
    ASSERT_EQ(r3.stations[1].pinned_rpb_targets.size(), 1u);
    EXPECT_EQ(r3.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07);
    EXPECT_EQ(rootCounters(*bed.ctx)[kRootHandovers], 1);   // no handover this election
    EXPECT_EQ(rootCounters(*bed.ctx)[kRootPinned], 1);
    ASSERT_TRUE(rootTargetOf(*bed.ctx, 1));
    EXPECT_EQ(*rootTargetOf(*bed.ctx, 1), 0.07);
    EXPECT_TRUE(r3.events.phase_datum.chain->roots.empty());
    // The satellites remember B now: no edge is marked unknown on the root's account.
    for (const ChainEdgeObs& o : r3.events.phase_datum.chain->edges) EXPECT_FALSE(o.root_unknown);
    // B leaves: C is the root, a handover from B, pinned at C's carried value; B's memory is dropped.
    const ChainRun r4 = bed.elect(arcsChainEpoch(3, {{2, "G02"}}));
    ASSERT_EQ(r4.stations[2].pinned_rpb_targets.size(), 1u);
    EXPECT_EQ(r4.stations[2].pinned_rpb_targets.at(gpsRpbKey()), -0.11);
    EXPECT_TRUE(r4.stations[1].pinned_rpb_targets.empty());
    EXPECT_EQ(rootCounters(*bed.ctx)[kRootHandovers], 2);
    EXPECT_EQ(rootCounters(*bed.ctx)[kRootPinned], 2);
    EXPECT_EQ(rootTargetOf(*bed.ctx, 1), nullptr);
    ASSERT_TRUE(rootTargetOf(*bed.ctx, 2));
    EXPECT_EQ(*rootTargetOf(*bed.ctx, 2), -0.11);
    EXPECT_EQ(rootMemory(*bed.ctx).size(), 1u);
    const ChainRootObs* ro = rootRecord(*r4.events.phase_datum.chain);
    ASSERT_TRUE(ro);
    EXPECT_EQ(ro->old_root, "BBBB");
    EXPECT_EQ(ro->new_root, "CCCC");
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// The carried bias of the in-block route (network.phase_datum_eq34_rpb_in_block) is the same entry, with a
// regression on the border and a row of the station's harvest block.  The root row reads its value: the new root
// is pinned at it and the entry, its regression and its block row are left as they are.  With no entry (the time
// link switched off stashes nothing, on either route) the handover is left as built, at the zero target.
TEST(NetworkArcGraphOracle, RootRowPinsANewRootAtTheCarriedBiasOfTheBlockRouteAndAtZeroWithNoCarry) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    for (const bool carried : {true, false}) {
        const std::string what = carried ? "an in-block entry" : "no entry";
        KeptBed bed = makeRowsBed(lm, {"root"}, 8640 + (carried ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        // The election reads the entry, not the route's key: the entry's form is what differs.
        bed.elect(arcsChainEpoch(3, kPathArcs));
        auto blk = std::make_shared<PlHarvestBlock>();
        blk->C = Eigen::MatrixXd::Identity(2, 2) * 4.0;
        if (carried) {
            LocalCarry lc{};
            lc.value_abs   = 12.375;   // a bias in the chain's frame: metres, not a fraction of a cycle
            lc.var         = 4.0;      // the block's own variance, not the collapsed one of the time link
            lc.last_seen_s = 0.0;
            lc.coupling    = {gnss_test::coupledShared(SharedParamKind::PhaseBias, "G02", "L1C", 0, 0, 'C',
                                            /*sh_layer=*/0, /*coeff=*/-1.0, /*s_prev=*/0.25, /*p_prev=*/0.01)};
            lc.blk     = blk;
            lc.blk_idx = 1;
            net::put(bed.ctx->entities.stations, StationId{1}, &net::StationState::signals, gpsRpbKey(),
                     &net::StationSignalState::rpb) = lc;
        }
        const ChainRun r = bed.elect(arcsChainEpoch(3, kRootGone));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        EXPECT_TRUE(r.stations[1].pinned_rpb_keys.count(gpsRpbKey())) << what;   // B is the datum receiver
        const auto c = rootCounters(*bed.ctx);
        EXPECT_EQ(c[kRootHandovers], 1) << what;
        const ChainRootObs* ro = rootRecord(*r.events.phase_datum.chain);
        ASSERT_TRUE(ro) << what;
        if (!carried) {
            EXPECT_TRUE(r.stations[1].pinned_rpb_targets.empty()) << what;   // the pin at zero
            EXPECT_EQ(c[kRootPinned], 0) << what;
            EXPECT_EQ(c[kRootNotCarry], 1) << what;
            EXPECT_EQ(ro->outcome, ChainRootOutcome::NoCarry) << what;
            EXPECT_EQ(rootTargetOf(*bed.ctx, 1), nullptr) << what;
            continue;
        }
        ASSERT_EQ(r.stations[1].pinned_rpb_targets.size(), 1u) << what;
        EXPECT_EQ(r.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 12.375) << what;
        EXPECT_EQ(c[kRootPinned], 1) << what;
        EXPECT_EQ(c[kRootNotCarry], 0) << what;
        EXPECT_EQ(ro->outcome, ChainRootOutcome::Pinned) << what;
        EXPECT_EQ(ro->target_m, 12.375) << what;
        EXPECT_NEAR(ro->sigma_m, 2.0, 1e-15) << what;
        ASSERT_TRUE(rootTargetOf(*bed.ctx, 1)) << what;
        EXPECT_EQ(*rootTargetOf(*bed.ctx, 1), 12.375) << what;
        // The entry is read, not consumed: its value, its regression and its block row stay.
        const LocalCarry* e = net::get(bed.ctx->entities.stations, StationId{1}, &net::StationState::signals,
                                       gpsRpbKey(), &net::StationSignalState::rpb);
        ASSERT_TRUE(e) << what;
        EXPECT_EQ(e->value_abs, 12.375) << what;
        EXPECT_EQ(e->blk, blk) << what;
        EXPECT_EQ(e->blk_idx, 1) << what;
        ASSERT_EQ(e->coupling.size(), 1u) << what;
        EXPECT_EQ(e->coupling[0].coeff, -1.0) << what;
        // The root stays: the target is the memory's, whatever the stale entry reads later.
        const ChainRun r2 = bed.elect(arcsChainEpoch(3, kRootGone));
        ASSERT_EQ(r2.stations[1].pinned_rpb_targets.size(), 1u) << what;
        EXPECT_EQ(r2.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 12.375) << what;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

// A new root with no carried bias (no carry, or one past the horizon) is left as built: no target, the satellites
// unknown, the handover counted by its cause.  A carry exactly at the horizon is inside it.
TEST(NetworkArcGraphOracle, RootRowLeavesAHandoverWithNoCarryInsideTheHorizonAsBuilt) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    struct Case { const char* name; bool carry; double last_seen; double now; bool pinned; };
    // The horizon is the knob's; the carries are stashed at 100 s.
    KeptBed probe = makeRowsBed(lm, {"root"}, 8620, names);
    ASSERT_TRUE(probe.cfg && probe.ctx);
    const double horizon = probe.ctx->knobs.pl_max_gap_s;
    ASSERT_GT(horizon, 0.0);
    const std::vector<Case> cases{
        {"no carry", false, 0.0, 100.0, false},
        {"past the horizon", true, 100.0, 100.0 + horizon + 1.0, false},
        {"at the horizon", true, 100.0, 100.0 + horizon, true},
        {"a carry from the future", true, 100.0, 90.0, false},
    };
    int tag = 8621;
    for (const Case& c : cases) {
        KeptBed bed = makeRowsBed(lm, {"root"}, tag++, names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << c.name;
        bed.elect(arcsChainEpoch(3, kPathArcs), {}, 100.0);
        if (c.carry) putRpbCarryAt(*bed.ctx, 1, 0.07, c.last_seen);
        putRpbCarryAt(*bed.ctx, 2, -0.11, c.last_seen);
        putStaleCarry(*bed.ctx, 0, "G02", "L1C", 1.4 * 0.19);
        const ChainRun r = bed.elect(arcsChainEpoch(3, kRootGone), {}, c.now);
        ASSERT_TRUE(r.events.phase_datum.chain) << c.name;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const auto cnt = rootCounters(*bed.ctx);
        EXPECT_EQ(cnt[kRootHandovers], 1) << c.name;
        const ChainEdgeObs* g2 = keptEdge(obs, 1, "G02");
        ASSERT_TRUE(g2) << c.name;
        if (c.pinned) {
            EXPECT_EQ(r.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07) << c.name;
            EXPECT_EQ(cnt[kRootPinned], 1) << c.name;
            EXPECT_TRUE(g2->known && g2->row_armed) << c.name;
            continue;
        }
        EXPECT_TRUE(r.stations[1].pinned_rpb_targets.empty()) << c.name;
        EXPECT_EQ(cnt[kRootPinned], 0) << c.name;
        EXPECT_EQ(cnt[kRootNotCarry], 1) << c.name;
        EXPECT_EQ(cnt[kRootKeptEdges], 0) << c.name;
        EXPECT_FALSE(g2->known || g2->row_armed) << c.name;   // as built: unknown
        EXPECT_TRUE(g2->root_unknown) << c.name;
        EXPECT_FALSE(hasCarry(*bed.ctx, 0, "G02")) << c.name;   // the satellite is re-referenced
        EXPECT_TRUE(rootMemory(*bed.ctx).empty()) << c.name;
        ASSERT_EQ(obs.roots.size(), 1u) << c.name;
        EXPECT_EQ(obs.roots[0].outcome, ChainRootOutcome::NoCarry) << c.name;
        EXPECT_EQ(obs.roots[0].old_root, "AAAA") << c.name;
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << c.name;
    }
}

// A new root that was no vertex of the last tree on the band (the old root is unknown) is left as built.
TEST(NetworkArcGraphOracle, RootRowLeavesAHandoverToAReceiverThatWasNoVertexOfTheLastTreeAsBuilt) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    KeptBed bed = makeRowsBed(lm, {"root"}, 8630, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    // A and C see G01 under the root A; B sees nothing.  Then A leaves and B appears on G01.
    bed.elect(arcsChainEpoch(3, {{0, "G01"}, {2, "G01"}}));
    putRpbCarryAt(*bed.ctx, 1, 0.07);   // B has a carry, which is not enough
    const ChainRun r = bed.elect(arcsChainEpoch(3, {{1, "G01"}, {2, "G01"}}));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    EXPECT_EQ(obs.comps.at(0).r1, "BBBB");
    const auto c = rootCounters(*bed.ctx);
    EXPECT_EQ(c[kRootHandovers], 1);
    EXPECT_EQ(c[kRootNotVertex], 1);
    EXPECT_EQ(c[kRootPinned] + c[kRootKeptEdges] + c[kRootNotKeeper] + c[kRootNotCarry], 0);
    EXPECT_TRUE(r.stations[1].pinned_rpb_targets.empty());
    EXPECT_TRUE(rootMemory(*bed.ctx).empty());
    ASSERT_EQ(obs.roots.size(), 1u);
    EXPECT_EQ(obs.roots[0].outcome, ChainRootOutcome::NotVertex);
    EXPECT_EQ(obs.roots[0].old_root, "");
    EXPECT_EQ(obs.roots[0].new_root, "BBBB");
    const ChainEdgeObs* g1 = keptEdge(obs, 1, "G01");
    ASSERT_TRUE(g1);
    EXPECT_TRUE(g1->root_unknown);
    EXPECT_FALSE(g1->known || g1->row_armed);   // as built
}

/// Two stations on two satellites each: A with B and C below it, D with E below it; epoch 1 holds the left
/// path A - G01 - B - G02 - C and the right path D - G03 - E - G04 (D and E on a second root: the satellites of the
/// right path remember D), epoch 2 drops A.
const ArcList kRightPath{{3, "G03"}, {4, "G03"}, {4, "G04"}};

// A split: the old root leaves and its network falls into two pieces.  The piece that would keep the old root (here
// the largest, the old root being gone) is pinned; the other piece is left as built and counted as not the keeper.
TEST(NetworkArcGraphOracle, RootRowPinsTheKeeperOfASplitAndLeavesTheOtherPieceAsBuilt) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC", "DDDD"};
    KeptBed bed = makeRowsBed(lm, {"root"}, 8640, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    // One tree rooted at A: G01 and G03 under A, B under G01, D under G03, G02 under B, C under G02, G04 under D.
    const ArcList before = {{0, "G01"}, {1, "G01"}, {1, "G02"}, {2, "G02"}, {0, "G03"}, {3, "G03"}, {3, "G04"}};
    bed.elect(arcsChainEpoch(4, before));
    putRpbCarryAt(*bed.ctx, 1, 0.07);
    putRpbCarryAt(*bed.ctx, 3, 0.31);
    // A leaves; the left piece {B, C, G01, G02} (4 vertices) and the right piece {D, G03, G04} (3) no longer meet.
    const ChainRun r = bed.elect(arcsChainEpoch(4, {{1, "G01"}, {1, "G02"}, {2, "G02"}, {3, "G03"}, {3, "G04"}}));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    ASSERT_EQ(obs.comps.size(), 2u);
    EXPECT_EQ(obs.comps[0].r1, "BBBB");
    EXPECT_EQ(obs.comps[1].r1, "DDDD");
    const auto c = rootCounters(*bed.ctx);
    EXPECT_EQ(c[kRootHandovers], 2);
    EXPECT_EQ(c[kRootPinned], 1);
    EXPECT_EQ(c[kRootNotKeeper], 1);
    EXPECT_EQ(c[kRootNotVertex] + c[kRootNotCarry], 0);
    EXPECT_EQ(r.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07);   // the keeper piece
    EXPECT_TRUE(r.stations[3].pinned_rpb_targets.empty());               // the split-off piece, as built
    ASSERT_EQ(obs.roots.size(), 2u);
    const ChainRootObs* keeper = rootRecord(obs, 0);
    const ChainRootObs* other = rootRecord(obs, 1);
    ASSERT_TRUE(keeper && other);
    EXPECT_EQ(keeper->outcome, ChainRootOutcome::Pinned);
    EXPECT_EQ(other->outcome, ChainRootOutcome::NotKeeper);
    EXPECT_EQ(other->old_root, "AAAA");
    // The left piece's satellite edge is kept, the right piece's is unknown.
    const ChainEdgeObs* left = keptEdge(obs, 1, "G02");
    const ChainEdgeObs* right = keptEdge(obs, 3, "G04");
    ASSERT_TRUE(left && right);
    EXPECT_TRUE(left->known && left->row_armed);
    EXPECT_TRUE(right->root_unknown);
    EXPECT_FALSE(right->known || right->row_armed);
    EXPECT_EQ(rootMemory(*bed.ctx).size(), 1u);
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
    // When the old root stays in the network the piece that holds it is the keeper whatever its size: A with only G01
    // and B is smaller than the right piece, and is the one pinned if it is elected... it is the root itself, so
    // nothing is a handover for it.
}

// A merge under a pinned handover: the satellites of the other old root stay unknown, because their frame is
// not the one the pinned bias carries.
TEST(NetworkArcGraphOracle, RootRowLeavesTheSatellitesOfAMergedRootUnknownUnderAPinnedHandover) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC", "DDDD", "EEEE"};
    KeptBed bed = makeRowsBed(lm, {"root"}, 8650, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    // Two components: the left path under A, the right path D - G03 - E - G04 under D.
    bed.elect(arcsChainEpoch(5, arcsPlus(kPathArcs, kRightPath)));
    putRpbCarryAt(*bed.ctx, 1, 0.07);
    // A leaves and C sees G03: one component, rooted at B (the first of the equals).
    const ArcList after = arcsPlus(arcsPlus(kRootGone, kRightPath), {{2, "G03"}});
    const ChainRun r = bed.elect(arcsChainEpoch(5, after));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    ASSERT_EQ(obs.comps.size(), 1u);
    EXPECT_EQ(obs.comps[0].r1, "BBBB");
    EXPECT_EQ(r.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07);
    const auto c = rootCounters(*bed.ctx);
    EXPECT_EQ(c[kRootHandovers], 1);
    EXPECT_EQ(c[kRootPinned], 1);
    EXPECT_EQ(c[kRootKeptEdges], 1);   // G02: G01 remembers A too, but with no kept row its reversed edge is a re-host with no carry
    // G04 remembers D, not the old root the handover was pinned against: unknown as built.
    const ChainEdgeObs* g4 = keptEdge(obs, 4, "G04");
    ASSERT_TRUE(g4);
    EXPECT_TRUE(g4->root_unknown);
    EXPECT_FALSE(g4->known || g4->row_armed);
    EXPECT_TRUE(r.events.phase_datum.eq34_reref.count({"G04", "L1C"}));
    const ChainEdgeObs* g2 = keptEdge(obs, 1, "G02");
    ASSERT_TRUE(g2);
    EXPECT_TRUE(g2->known && g2->row_armed);
    EXPECT_FALSE(r.events.phase_datum.eq34_reref.count({"G02", "L1C"}));
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// With the kept row armed the reversed and the same-direction satellite edges of the pinned side are held at their
// frozen targets (the root row clears the kept row's exclusion for a satellite that remembers the old root); with
// the rehost row armed the fragment that re-attaches through a new edge is released and the pinned side is untouched.
TEST(NetworkArcGraphOracle, RootRowLetsTheKeptRowHoldThePinnedSideAndTheRehostRowReleasesTheFragmentThatReAttaches) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC", "DDDD"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const ArcList before = {{0, "G01"}, {1, "G01"}, {1, "G02"}, {2, "G02"}, {0, "G03"}, {3, "G03"}, {3, "G04"}};
    // A leaves; C sees G03, which re-attaches the right fragment {G03, D, G04} to the left side.
    const ArcList after = {{1, "G01"}, {1, "G02"}, {2, "G02"}, {3, "G03"}, {3, "G04"}, {2, "G03"}};
    for (const bool root_on : {false, true}) {
        const std::string what = root_on ? "root row on" : "root row off";
        KeptBed bed = makeRowsBed(lm, root_on ? std::vector<std::string>{"kept", "rehost", "root"}
                                              : std::vector<std::string>{"kept", "rehost"}, 8660 + (root_on ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        bed.elect(arcsChainEpoch(4, before));
        putPrevTarget(*bed.ctx, 1, "G01", "L1C", -4.0 * lam);
        putPrevTarget(*bed.ctx, 1, "G02", "L1C", 7.0 * lam);
        putPrevTarget(*bed.ctx, 2, "G02", "L1C", -1.0 * lam);
        putPrevTarget(*bed.ctx, 3, "G03", "L1C", 2.0 * lam);
        putPrevTarget(*bed.ctx, 3, "G04", "L1C", -6.0 * lam);
        putRpbCarryAt(*bed.ctx, 1, 0.07);
        const ChainRun r = bed.elect(arcsChainEpoch(4, after));
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const ChainEdgeObs* g1 = keptEdge(obs, 1, "G01");   // reversed, remembers A
        const ChainEdgeObs* g2 = keptEdge(obs, 1, "G02");   // as before, remembers A
        const ChainEdgeObs* c2 = keptEdge(obs, 2, "G02");   // a receiver edge, as before
        const ChainEdgeObs* up = keptEdge(obs, 2, "G03");   // the new edge: a re-host of G03
        const ChainEdgeObs* d3 = keptEdge(obs, 3, "G03");   // D below G03, as before
        const ChainEdgeObs* g4 = keptEdge(obs, 3, "G04");   // as before, remembers A
        ASSERT_TRUE(g1 && g2 && c2 && up && d3 && g4) << what;
        const auto& cnt = bed.ctx->counters;
        // The re-host is released either way, with its moved side (G03, D, G04).
        EXPECT_TRUE(up->row_armed && !up->known) << what;
        ASSERT_EQ(obs.releases.size(), 1u) << what;
        EXPECT_EQ(obs.releases[0].row, ChainReleaseRow::Rehost) << what;
        EXPECT_EQ(obs.releases[0].vertex, "S:G03") << what;
        EXPECT_EQ(cnt.eq34_rh_released, 1) << what;
        if (!root_on) {
            // The kept row does not hold a satellite that remembers another root.
            for (const ChainEdgeObs* h : {g1, g2, g4}) EXPECT_FALSE(h->row_armed) << what;
            EXPECT_EQ(cnt.eq34_kept_not_root, 3) << what;
            expectNoRootTrace(*bed.ctx, what);
            continue;
        }
        // The pinned side: held at the frozen targets, flips included, the kept row's exclusion cleared.
        EXPECT_EQ(cnt.eq34_kept_not_root, 0) << what;
        EXPECT_EQ(g1->target_m, -4.0 * lam) << what;
        EXPECT_EQ(g2->target_m, 7.0 * lam) << what;
        EXPECT_EQ(c2->target_m, -1.0 * lam) << what;
        for (const ChainEdgeObs* h : {g1, g2}) {
            EXPECT_TRUE(h->row_armed && h->known && h->pinmove_m == 0.0 && !h->legacy_known) << what;
            EXPECT_EQ(h->step_m, 0.0) << what;
        }
        EXPECT_EQ(r.stations[1].pinned_amb_targets.at("G01_L1C"), -4.0 * lam) << what;
        EXPECT_EQ(r.stations[1].pinned_amb_targets.at("G02_L1C"), 7.0 * lam) << what;
        EXPECT_EQ(r.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07) << what;
        // The fragment's edge below the release (D below G03 is held by the kept row; G04 remembers A, so the root
        // row cleared its exclusion too) keeps its frozen target and joins the moved side, whose step is unknown.
        EXPECT_EQ(d3->target_m, 2.0 * lam) << what;
        EXPECT_EQ(g4->target_m, -6.0 * lam) << what;
        EXPECT_TRUE(std::isnan(d3->step_m) && std::isnan(g4->step_m)) << what;
        EXPECT_EQ(r.events.phase_datum.eq34_reref,
                  (std::set<std::pair<std::string, std::string>>{{"G03", "L1C"}, {"G04", "L1C"}})) << what;
        std::vector<std::string> sats = obs.releases[0].sats;
        std::sort(sats.begin(), sats.end());
        EXPECT_EQ(sats, (std::vector<std::string>{"G03", "G04"})) << what;
        const auto c = rootCounters(*bed.ctx);
        EXPECT_EQ(c[kRootPinned], 1) << what;
        EXPECT_EQ(c[kRootKeptEdges], 2) << what;   // G01 and G02: G03's edge is released and G04 hangs below it
        EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0) << what;
    }
}

/// What the root row reads, as it stands before an election (the rule is restated from it).
struct RootBefore {
    std::map<std::string, std::string>                 root;        ///< "<sat>_<signal>" -> the remembered datum receiver
    std::map<std::pair<int, std::string>, std::string> rx_parent;   ///< (station, "<c>|<signal>") -> the satellite above the station
    std::map<std::pair<int, std::string>, LocalCarry>  rpb;         ///< (station, receiver phase-bias key) -> its carry
    std::map<std::pair<int, std::string>, double>      memory;      ///< (station, receiver phase-bias key) -> the pinned target remembered
};

RootBefore rootBefore(const NetworkRunContext& ctx) {
    RootBefore b;
    b.root = net::sigMap(ctx.entities.sat_signals, &net::SatSignalState::eq34_sat_root, '_');
    net::forEach(ctx.entities.stations, &net::StationState::signals, &net::StationSignalState::eq34_rx_parent,
                 [&](const StationId& id, const std::string& family, const std::string& sat) {
                     b.rx_parent[{id.index, family}] = sat;
                 });
    net::forEach(ctx.entities.stations, &net::StationState::signals, &net::StationSignalState::rpb,
                 [&](const StationId& id, const std::string& key, const LocalCarry& lc) { b.rpb[{id.index, key}] = lc; });
    b.memory = rootMemory(ctx);
    return b;
}

/// The receiver phase-bias carries a long run leaves: stashed at random times (some past the horizon), a random
/// remembered target at a few cells, and, at a third of the epochs, every satellite remembering one root: a station of
/// the roster without arcs this epoch or one that is no station, or (one time in four) any station.  The bands'
/// components are then handovers from a root that left, so the keeper, the other pieces and the receivers outside the
/// last tree all occur.
void perturbRoot(std::mt19937& rng, NetworkRunContext& ctx, const ChainWorld& w, const ChainEpoch& e, double now_s,
                 double horizon) {
    if (chance(rng, 0.33)) {
        std::vector<std::string> gone{"ZZZZ"};   // a station with no arc this epoch, or none at all
        for (std::size_t i = 0; i < w.names.size(); ++i)
            if (e.cnd.usable_keys[i].empty()) gone.push_back(w.names[i]);
        const std::string root = chance(rng, 0.25)
            ? w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))]
            : gone[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(gone.size()) - 1))];
        for (const auto& keys : e.cnd.usable_keys)
            for (const auto& [amb, pbkey] : keys) {
                (void)pbkey;
                net::putSig(ctx.entities, amb, &net::SatSignalState::eq34_sat_root) = root;
            }
        // Most stations were a child of the last tree: below a satellite they track, per band.
        for (std::size_t i = 0; i < e.cnd.usable_keys.size(); ++i) {
            std::map<std::string, std::vector<std::string>> by_group;   // "<c>|<signal>" -> satellites
            for (const auto& [amb, pbkey] : e.cnd.usable_keys[i]) {
                (void)pbkey;
                by_group[groupOfAmb(amb)].push_back(amb.substr(0, amb.find('_')));
            }
            for (const auto& [group, sats] : by_group)
                if (chance(rng, 0.7))
                    net::put(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::signals, group,
                             &net::StationSignalState::eq34_rx_parent) =
                        sats[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(sats.size()) - 1))];
        }
    }
    std::vector<std::tuple<int, std::string, LocalCarry>> carries;
    net::forEach(ctx.entities.stations, &net::StationState::signals, &net::StationSignalState::rpb,
                 [&](const StationId& id, const std::string& key, const LocalCarry& lc) {
                     carries.emplace_back(id.index, key, lc);
                 });
    for (auto& [sta, key, lc] : carries) {
        // 70 % inside the horizon, the rest up to twice past it; once exactly on it.
        const double u = gnss_test::uniform_real_distribution<double>(0.0, 1.0)(rng);
        const double gap = u < 0.7 ? u / 0.7 * horizon : (u < 0.72 ? horizon : horizon * (1.0 + (u - 0.72) * 3.5));
        lc.last_seen_s = now_s - gap;
        lc.var = gnss_test::uniform_real_distribution<double>(1e-6, 1e-2)(rng);
        net::put(ctx.entities.stations, StationId{sta}, &net::StationState::signals, key,
                 &net::StationSignalState::rpb) = lc;
        if (chance(rng, 0.15))
            net::put(ctx.entities.stations, StationId{sta}, &net::StationState::signals, key,
                     &net::StationSignalState::eq34_root_rpb_target) = gnss_test::uniform_real_distribution<double>(-1.0, 1.0)(rng);
    }
}

// The rule, restated from the state before each election over random lineages: which components are handovers, the
// old root of each, its keeper, the carry's age, the targets pinned and remembered, the outcome recorded and the
// satellite edges the pinned handovers keep.  Signal families, the kept, returning and rehost rows armed in turn.
TEST(NetworkArcGraphOracle, RootRowPinsExactlyTheKeepersOfTheHandoversWithACarriedRootAndKeepsTheirSatellites) {
    std::mt19937 rng(20261109u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_root_identity", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_comps = 0, n_handovers = 0, n_pinned = 0, n_kept_edges = 0, n_unknown_edges = 0;
    long long n_not_vertex = 0, n_not_keeper = 0, n_not_carry = 0, n_stay = 0, n_stay_target = 0, n_edges = 0;
    long long n_boundary = 0;
    long long n_split_pinned = 0, n_split_no_carry = 0;
    for (int lineage = 0; lineage < 16; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        const bool with_kept = lineage % 4 == 1 || lineage % 4 == 3;
        const bool with_ret  = lineage % 4 >= 2;
        const bool with_rh   = lineage >= 4;
        const bool with_split = lineage >= 8;   // the merge and split row: the other pieces of a split pin too
        kn.rows = {};
        if (with_kept) kn.rows.push_back("kept");
        if (with_ret)  kn.rows.push_back("returning");
        if (with_rh)   kn.rows.push_back("rehost");
        kn.rows.push_back("root");
        if (with_split) kn.rows.push_back("merge_split");
        ChainWorld w = randomChainWorld(rng);
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 9900 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_TRUE(ctx.knobs.eq34_row_root);
        ASSERT_EQ(ctx.knobs.eq34_row_merge_split, with_split);
        ASSERT_FALSE(ctx.knobs.eq34_pair_family);
        ASSERT_FALSE(ctx.knobs.eq34_seed_round);
        const double horizon = ctx.knobs.pl_max_gap_s;
        ASSERT_GT(horizon, 0.0);
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx, ctx);
            perturbChainLedger(rng, e, ctx, ep);
            perturbReturning(rng, w, e, ctx);
            const double now_s = 100000.0 + 30.0 * ep;
            perturbRoot(rng, ctx, w, e, now_s, horizon);
            const RootBefore before = rootBefore(ctx);
            const auto root0 = rootCounters(ctx);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet, {}, now_s);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_TRUE(r.events.phase_datum.chain) << at;
            const ChainEpochObs& obs = *r.events.phase_datum.chain;

            // The roots of the last election, by band.
            std::set<std::pair<std::string, std::string>> prev_roots;
            for (const auto& [amb, root] : before.root) prev_roots.insert({groupOfAmb(amb), root});

            // The rule, component by component.
            struct WantRoot { std::string group, old_root; int comp; ChainRootOutcome outcome; double target, sigma; bool split; };
            std::vector<WantRoot> want;
            std::map<std::pair<std::string, int>, std::string> handed;   // (group, comp) -> the old root a pinned handover is against
            std::map<std::pair<int, std::string>, double> want_memory;
            long long want_pinned = 0, want_not_vertex = 0, want_not_keeper = 0, want_not_carry = 0;
            for (const ChainComponentObs& k : obs.comps) {
                ++n_comps;
                const std::string rpb_key = rpbKeyOfGroup(k.group);
                const std::pair<int, std::string> cell{k.r1_station, rpb_key};
                const std::vector<std::string>& sats = k.sats;
                const auto pinned_it = r.stations[static_cast<std::size_t>(k.r1_station)].pinned_rpb_targets.find(rpb_key);
                const bool has_target = pinned_it != r.stations[static_cast<std::size_t>(k.r1_station)].pinned_rpb_targets.end();
                ASSERT_TRUE(r.stations[static_cast<std::size_t>(k.r1_station)].pinned_rpb_keys.count(rpb_key)) << at;
                if (prev_roots.count({k.group, k.r1})) {   // a root that stays a root keeps its target
                    ++n_stay;
                    const auto mem = before.memory.find(cell);
                    ASSERT_EQ(has_target, mem != before.memory.end()) << at << " " << k.group << " " << k.r1;
                    if (mem != before.memory.end()) {
                        ASSERT_EQ(pinned_it->second, mem->second) << at;
                        want_memory[cell] = mem->second;
                        ++n_stay_target;
                    }
                    continue;
                }
                bool other = false;
                for (const std::string& s : sats) {
                    const auto rt = before.root.find(StateKeys::makeAmbiguityKey(s, k.signal));
                    other = other || (rt != before.root.end() && rt->second != k.r1);
                }
                if (!other) { ASSERT_FALSE(has_target) << at; continue; }
                // A handover.
                WantRoot wr{k.group, "", k.comp, ChainRootOutcome::NotVertex, 0.0, 0.0, false};
                const auto parent = before.rx_parent.find({k.r1_station, k.group});
                std::optional<std::string> old_root;
                if (parent != before.rx_parent.end()) {
                    const auto rt = before.root.find(StateKeys::makeAmbiguityKey(parent->second, k.signal));
                    if (rt != before.root.end()) old_root = rt->second;
                }
                if (!old_root) {
                    ++want_not_vertex;
                } else {
                    wr.old_root = *old_root;
                    // The keeper of the old root among the band's components: the piece that holds its station, else
                    // the largest piece, the first on a tie.
                    const ChainComponentObs* keeper = nullptr;
                    std::vector<const ChainComponentObs*> pieces;
                    for (const ChainComponentObs& k2 : obs.comps) {
                        if (k2.group != k.group) continue;
                        bool holds = false;
                        for (const std::string& s : k2.sats) {
                            const auto rt = before.root.find(StateKeys::makeAmbiguityKey(s, k2.signal));
                            holds = holds || (rt != before.root.end() && rt->second == *old_root);
                        }
                        if (holds) pieces.push_back(&k2);
                    }
                    for (const ChainComponentObs* p : pieces)
                        for (int i : p->stations)
                            if (w.names[static_cast<std::size_t>(i)] == *old_root) keeper = p;
                    if (keeper == nullptr) {
                        std::size_t largest = 0;
                        for (const ChainComponentObs* p : pieces) {
                            const std::size_t size = p->stations.size() + p->sats.size();
                            if (keeper == nullptr || size > largest) { keeper = p; largest = size; }
                        }
                    }
                    // No piece holds a satellite that remembers the old root (the memory the parent satellite names is
                    // not any satellite's of this band's components): no keeper, so not this component.
                    wr.split = keeper != nullptr && keeper->comp != k.comp;
                    if (keeper == nullptr || (wr.split && !with_split)) {
                        wr.outcome = ChainRootOutcome::NotKeeper;
                        ++want_not_keeper;
                    } else {
                        const auto carry = before.rpb.find(cell);
                        const double gap = carry == before.rpb.end() ? 0.0 : now_s - carry->second.last_seen_s;
                        if (carry == before.rpb.end() || !(gap >= 0.0 && gap <= horizon)) {
                            wr.outcome = ChainRootOutcome::NoCarry;
                            ++want_not_carry;
                            if (wr.split) ++n_split_no_carry;
                        } else {
                            wr.outcome = ChainRootOutcome::Pinned;
                            wr.target = carry->second.value_abs;
                            wr.sigma  = std::sqrt(carry->second.var);
                            handed[{k.group, k.comp}] = *old_root;
                            want_memory[cell] = wr.target;
                            ++want_pinned;
                            if (wr.split) ++n_split_pinned;
                            if (gap == horizon) ++n_boundary;
                        }
                    }
                }
                ASSERT_EQ(has_target, wr.outcome == ChainRootOutcome::Pinned) << at << " " << k.group << " " << k.r1;
                if (has_target) ASSERT_EQ(pinned_it->second, wr.target) << at;
                want.push_back(wr);
            }
            // No station holds a target but a datum receiver of a component.
            for (std::size_t i = 0; i < r.stations.size(); ++i)
                for (const auto& [key, target] : r.stations[i].pinned_rpb_targets) {
                    (void)target;
                    ASSERT_TRUE(r.stations[i].pinned_rpb_keys.count(key)) << at;
                }
            // The record of the handovers, in election order.
            ASSERT_EQ(obs.roots.size(), want.size()) << at;
            for (std::size_t k = 0; k < want.size(); ++k) {
                const ChainRootObs& got = obs.roots[k];
                ASSERT_EQ(got.group, want[k].group) << at;
                ASSERT_EQ(got.comp, want[k].comp) << at;
                ASSERT_EQ(got.old_root, want[k].old_root) << at;
                ASSERT_EQ(got.outcome, want[k].outcome) << at;
                ASSERT_EQ(got.split, want[k].split) << at;
                if (got.outcome == ChainRootOutcome::Pinned) {
                    ASSERT_EQ(got.target_m, want[k].target) << at;
                    ASSERT_EQ(got.sigma_m, want[k].sigma) << at;
                }
            }
            // The memory is replaced wholesale by the datum receivers' targets.
            ASSERT_EQ(rootMemory(ctx), want_memory) << at;
            // The satellite edges: kept exactly where the satellite remembers the old root a pinned handover was
            // against, unknown as built where it remembers any other root.
            long long want_kept = 0;
            for (const ChainEdgeObs& o : obs.edges) {
                ++n_edges;
                if (!o.sat_is_child) continue;
                const auto rt = before.root.find(StateKeys::makeAmbiguityKey(o.sat, o.signal));
                const bool unknown_root = rt != before.root.end() && rt->second != o.r1;
                ASSERT_EQ(o.root_unknown, unknown_root) << at;
                if (!unknown_root) continue;
                const auto h = handed.find({o.group, o.comp});
                const bool kept = h != handed.end() && h->second == rt->second;
                if (kept) {
                    // Counted as kept unless a release or another unknown step above it moved its frame.
                    if (!std::isnan(o.step_m)) {
                        ++want_kept;
                        ++n_kept_edges;
                    }
                    ASSERT_TRUE(o.row_armed) << at << " " << o.sat;
                    ASSERT_FALSE(o.legacy_known) << at << " " << o.sat;
                    ASSERT_EQ(o.cause, ChainLegacyCause::RootHandover) << at;
                } else if (!o.absorbed) {
                    ++n_unknown_edges;
                    ASSERT_FALSE(o.known) << at << " " << o.sat;
                }
            }
            // The tallies of the election.
            const auto root1 = rootCounters(ctx);
            const auto d = [&](RootCounter k) { return root1[k] - root0[k]; };
            ASSERT_EQ(d(kRootHandovers), static_cast<long long>(want.size())) << at;
            ASSERT_EQ(d(kRootPinned), want_pinned) << at;
            ASSERT_EQ(d(kRootKeptEdges), want_kept) << at;
            ASSERT_EQ(d(kRootNotVertex), want_not_vertex) << at;
            ASSERT_EQ(d(kRootNotKeeper), want_not_keeper) << at;
            ASSERT_EQ(d(kRootNotCarry), want_not_carry) << at;
            // The observatory's census agrees.
            ChainFrameCounters sink;
            const ChainFrameMemory none;
            chainClassifyEpoch(obs, none, {}, {}, sink);
            ASSERT_EQ(sink.cf_root_pinned, want_pinned) << at;
            ASSERT_EQ(sink.cf_root_left, want_not_vertex + want_not_keeper + want_not_carry) << at;
            ASSERT_EQ(sink.cf_root_not_vertex, want_not_vertex) << at;
            ASSERT_EQ(sink.cf_root_not_keeper, want_not_keeper) << at;
            ASSERT_EQ(sink.cf_root_no_carry, want_not_carry) << at;
            n_handovers += static_cast<long long>(want.size());
            n_pinned += want_pinned;
            n_not_vertex += want_not_vertex;
            n_not_keeper += want_not_keeper;
            n_not_carry += want_not_carry;
            ++n_epochs;
        }
    }
    std::cout << "[ NetworkArcGraphOracle ] root row: " << n_epochs << " epochs, " << n_comps << " components, "
              << n_edges << " tree edges; " << n_handovers << " handovers (" << n_pinned << " pinned, " << n_not_vertex
              << " no vertex, " << n_not_keeper << " not the keeper, " << n_not_carry << " no carry; " << n_boundary
              << " carries exactly on the horizon), " << n_stay << " roots that stayed (" << n_stay_target
              << " with a remembered target); satellite edges kept " << n_kept_edges << ", left unknown " << n_unknown_edges
              << "; " << n_split_pinned << " split pieces pinned, " << n_split_no_carry << " with no carry\n";
    EXPECT_GT(n_split_pinned, 2);
    EXPECT_GT(n_split_no_carry, 2);
    EXPECT_GT(n_pinned, 50);
    EXPECT_GT(n_not_vertex, 50);
    EXPECT_GT(n_not_keeper, 30);
    EXPECT_GT(n_not_carry, 50);
    EXPECT_GT(n_stay_target, 50);
    EXPECT_GT(n_kept_edges, 50);
    EXPECT_GT(n_unknown_edges, 200);
}

// With the root entry absent the root row leaves no trace, whatever else is armed: no tally, no memory, no target,
// and every satellite edge that remembers another root is unknown as built.
TEST(NetworkArcGraphOracle, RootRowAbsentLeavesNoRootTraceWithTheKeptReturningAndRehostRowsArmed) {
    std::mt19937 rng(20261110u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_root_absent", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_unknown = 0;
    for (int lineage = 0; lineage < 3; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        kn.rows = {"kept", "returning", "rehost"};
        ChainWorld w = randomChainWorld(rng);
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 9950 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_FALSE(ctx.knobs.eq34_row_root);
        const AnchorHygiene hyg_shape = drawChainHygiene(rng);
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape);
            perturbChainCarry(rng, w, e, ctx, ctx);
            perturbChainLedger(rng, e, ctx, ep);
            perturbReturning(rng, w, e, ctx);
            const double now_s = 100000.0 + 30.0 * ep;
            perturbRoot(rng, ctx, w, e, now_s, ctx.knobs.pl_max_gap_s);
            // The perturbation's remembered targets are not the row's: clear them, as a run with the row off has none.
            net::dropAll(ctx.entities.stations, &net::StationState::signals,
                         &net::StationSignalState::eq34_root_rpb_target);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet, {}, now_s);
            ASSERT_TRUE(r.events.phase_datum.chain);
            for (const NetStation& st : r.stations) ASSERT_TRUE(st.pinned_rpb_targets.empty());
            ASSERT_TRUE(r.events.phase_datum.chain->roots.empty());
            for (const ChainEdgeObs& o : r.events.phase_datum.chain->edges)
                if (o.sat_is_child && o.root_unknown) {
                    ASSERT_FALSE(o.known) << "lineage " << lineage << " epoch " << ep;   // a handover edge is unknown as built
                    ++n_unknown;
                }
            ++n_epochs;
        }
        expectNoRootTrace(ctx, "lineage " + std::to_string(lineage));
    }
    EXPECT_GT(n_unknown, 100);
    std::cout << "[ NetworkArcGraphOracle ] root row absent: " << n_epochs << " epochs, " << n_unknown
              << " satellite edges that remember another root, all unknown as built\n";
}


// ---------------------------------------------------------------------------------------------
// The slip row of the chain's event table (network.phase_datum_eq34_event_rows "slip").  An arc in
// the epoch's free-epoch latch leaves the tree at the slip epoch: an incumbent edge on it loses its
// seat and a new edge on it is refused while another route exists, on both bands of a pair family.
// The old child re-attaches through a new edge, which is that edge's own row's.  A slipped arc no
// other route can replace stays, and the row releases it.  Hand-built cases for each condition and
// effect, and random lineages where the rule is restated apart from the production code.
// ---------------------------------------------------------------------------------------------

/// The slip row's election counters, in the order of the struct (the cause bits apart).
std::array<long long, 13> slCounters(const NetworkRunContext& ctx) {
    const auto& c = ctx.counters;
    return {c.eq34_sl_deseated,      c.eq34_sl_deseated_family, c.eq34_sl_released, c.eq34_sl_birth,
            c.eq34_sl_with_state,    c.eq34_sl_asbuilt_zero,    c.eq34_sl_asbuilt_whole,
            c.eq34_sl_asbuilt_frac,  c.eq34_sl_asbuilt_unknown, c.eq34_sl_arcs,
            c.eq34_sl_rpb,           c.eq34_sl_pb,              c.eq34_sl_declared};
}

enum SlCounter : std::size_t {
    kSlDeseated, kSlDeseatedFamily, kSlReleased, kSlBirth, kSlWithState, kSlAsZero, kSlAsWhole, kSlAsFrac,
    kSlAsUnknown, kSlArcs, kSlRpb, kSlPb, kSlDeclared
};

/// Nothing of the slip row has happened: no tally counted.
void expectNoSlipTrace(const NetworkRunContext& ctx, const std::string& what) {
    for (long long n : slCounters(ctx)) EXPECT_EQ(n, 0) << what;
    for (long long n : ctx.counters.eq34_sl_by_cause) EXPECT_EQ(n, 0) << what;
}

/// A hand-built bed with the rows armed, on the pair family or not.
KeptBed makeSlipBed(LogManager& lm, const std::vector<std::string>& rows, int tag, const std::vector<std::string>& names,
                    bool pair = false) {
    ChainKnobs kn;
    kn.trace_chain   = true;
    kn.carry_shift   = true;
    kn.preferred     = names.front();
    kn.float_vehicle = true;
    kn.rows          = rows;
    kn.family        = pair ? "pair" : "signal";
    KeptBed bed;
    bed.world.names = names;
    bed.cfg = loadChainConfig(lm, kn, tag);
    if (bed.cfg) {
        bed.ctx = std::make_unique<NetworkRunContext>(*bed.cfg, bed.cfg->getNetworkConfig());
        bed.ctx->entities.names.assign(names);
    }
    return bed;
}

/// An epoch whose arcs carry both GPS bands.
ChainEpoch twoBandChainEpoch(std::size_t n_sta, const ArcList& arcs) {
    ChainEpoch e = arcsChainEpoch(n_sta, arcs, "L1C");
    for (const auto& [i, sat] : arcs) {
        const std::string amb = StateKeys::makeAmbiguityKey(sat, "L2W");
        e.cnd.usable_keys[static_cast<std::size_t>(i)][amb] = StateKeys::makeSatPhaseBiasKey(sat, "L2W");
        e.cnd.union_keys[amb] = StateKeys::makeSatPhaseBiasKey(sat, "L2W");
    }
    return e;
}

/// The latch key of an arc.
std::pair<int, std::string> latchKey(int sta, const std::string& sat, const std::string& sig = "L1C") {
    return {sta, StateKeys::makeAmbiguityKey(sat, sig)};
}

/// A-G01-B, with G02 and G03 at B and C: B holds G02 and G03, and C hangs below G02.  The arc C-G03 is the chord.
const ArcList kSlipArcs{{0, "G01"}, {1, "G01"}, {1, "G02"}, {1, "G03"}, {2, "G02"}, {2, "G03"}};

// The slipped edge leaves the tree at the slip epoch.  Its child's fragment (G02, C) re-attaches through the chord
// C-G03, which the rehost row releases: the moved side is C and G02, and the edge C-G02 reverses inside it.  The
// frame outside the moved side does not step.
TEST(NetworkArcGraphOracle, SlipRowDeseatsASlippedEdgeAndTheRehostRowReleasesTheFragmentThatReAttaches) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeSlipBed(lm, {"kept", "rehost", "slip"}, 8700, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    ASSERT_TRUE(bed.ctx->knobs.eq34_row_slip);
    bed.elect(arcsChainEpoch(3, kSlipArcs));
    putPrevTarget(*bed.ctx, 1, "G02", "L1C", 3.0 * lam);
    putPrevTarget(*bed.ctx, 2, "G02", "L1C", -2.0 * lam);
    putStaleCarry(*bed.ctx, 2, "G03", "L1C", 5.3 * lam);   // the chord
    putStaleCarry(*bed.ctx, 1, "G02", "L1C", 3.1 * lam);   // the slipped arc
    putRpbCarry(*bed.ctx, 2);
    putPbPrior(*bed.ctx, "G02");
    const std::map<std::pair<int, std::string>, std::uint16_t> cause{{latchKey(1, "G02"), std::uint16_t{132}}};
    const ChainRun r = runLiveChainElection(*bed.ctx, *bed.cfg, bed.world, arcsChainEpoch(3, kSlipArcs),
                                            bed.log, {latchKey(1, "G02")}, 0.0, cause);
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    EXPECT_EQ(keptEdge(obs, 1, "G02"), nullptr);                                // the slipped arc is a chord now
    EXPECT_EQ(r.stations[1].pinned_amb_targets.count("G02_L1C"), 0u);
    const ChainEdgeObs* join = keptEdge(obs, 2, "G03");
    const ChainEdgeObs* rev  = keptEdge(obs, 2, "G02");
    ASSERT_TRUE(join && rev);
    EXPECT_EQ(join->child, "R:2");                                              // the new edge: C below G03
    EXPECT_TRUE(join->row_armed && !join->known && !join->slip_released);       // the rehost row's
    EXPECT_NEAR(join->target_m, 5.0 * lam, 1e-12);                              // the rounded chord
    EXPECT_FALSE(join->second_pass);
    EXPECT_TRUE(rev->incumbent_flipped && rev->row_armed && rev->known);        // the kept row holds the reversed edge
    EXPECT_EQ(rev->target_m, -2.0 * lam);
    EXPECT_TRUE(std::isnan(rev->step_m));                                       // ... inside the moved side
    ASSERT_EQ(obs.releases.size(), 1u);
    EXPECT_EQ(obs.releases[0].row, ChainReleaseRow::Rehost);
    EXPECT_EQ(obs.releases[0].vertex, "R:2");
    EXPECT_EQ(obs.releases[0].sats, std::vector<std::string>{"G02"});
    EXPECT_EQ(obs.releases[0].stations, std::vector<int>{2});
    ASSERT_EQ(obs.deseats.size(), 1u);
    const ChainDeseatObs& d = obs.deseats[0];
    EXPECT_EQ(d.group, "G|L1C");
    EXPECT_EQ(d.signal, "L1C");
    EXPECT_EQ(d.station, 1);
    EXPECT_EQ(d.station_name, "BBBB");
    EXPECT_EQ(d.sat, "G02");
    EXPECT_TRUE(d.sat_is_child);
    EXPECT_EQ(d.child, "S:G02");
    EXPECT_EQ(d.parent, "R:1");
    EXPECT_EQ(d.prev_target_m, 3.0 * lam);
    EXPECT_EQ(d.cause, 132);
    EXPECT_TRUE(d.band_latched);
    EXPECT_EQ(d.comp, 0);
    EXPECT_EQ(d.new_parent, "R:2");                                             // G02 hangs under C now
    EXPECT_TRUE(d.released);
    EXPECT_EQ(d.release_row, ChainReleaseRow::Rehost);
    EXPECT_EQ(d.release_station, 2);
    EXPECT_EQ(d.release_sat, "G03");
    EXPECT_EQ(d.release_vertex, "R:2");
    // What moved: the key of the moved side and every carry touching it.  G03 and G01 stay.
    EXPECT_EQ(r.events.phase_datum.eq34_reref, (std::set<std::pair<std::string, std::string>>{{"G02", "L1C"}}));
    EXPECT_FALSE(hasCarry(*bed.ctx, 1, "G02"));
    EXPECT_FALSE(hasCarry(*bed.ctx, 2, "G03"));
    EXPECT_FALSE(hasRpbCarry(*bed.ctx, 2));
    // The tallies: one de-seat with its cause bits, the release under the rehost row, none under the slip row.
    const auto c = slCounters(*bed.ctx);
    EXPECT_EQ(c[kSlDeseated], 1);
    EXPECT_EQ(c[kSlDeseatedFamily], 0);
    EXPECT_EQ(c[kSlReleased] + c[kSlBirth] + c[kSlArcs] + c[kSlRpb] + c[kSlPb] + c[kSlDeclared], 0);
    EXPECT_EQ(bed.ctx->counters.eq34_sl_by_cause[2], 1);                        // IF-TD
    EXPECT_EQ(bed.ctx->counters.eq34_sl_by_cause[7], 1);                        // GF jump
    EXPECT_EQ(bed.ctx->counters.eq34_sl_by_cause[0], 0);
    EXPECT_EQ(rhCounters(*bed.ctx)[kRhReleased], 1);
    EXPECT_EQ(bed.ctx->counters.eq34_kept_not_freed, 0);                        // the slipped arc is no edge to hold
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
    // The next election holds the new tree: no slip, no release.
    const ChainRun next = bed.elect(arcsChainEpoch(3, kSlipArcs));
    ASSERT_TRUE(next.events.phase_datum.chain);
    EXPECT_TRUE(next.events.phase_datum.chain->releases.empty());
    EXPECT_TRUE(next.events.phase_datum.chain->deseats.empty());
    const ChainEdgeObs* held = keptEdge(*next.events.phase_datum.chain, 2, "G03");
    ASSERT_TRUE(held);
    EXPECT_NEAR(held->target_m, 5.0 * lam, 1e-12);
    EXPECT_TRUE(held->row_armed && held->known && held->pinmove_m == 0.0);
}

// The same fragment with no rehost row: the de-seat stands, the new edge runs the as-built rule (its step is the
// chord's fraction, shifted), and the record says no row released the moved side.
TEST(NetworkArcGraphOracle, SlipRowWithNoRehostRowLeavesTheNewEdgeAsBuilt) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeSlipBed(lm, {"kept", "slip"}, 8702, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(3, kSlipArcs));
    putStaleCarry(*bed.ctx, 2, "G03", "L1C", 5.3 * lam);
    const ChainRun r = bed.elect(arcsChainEpoch(3, kSlipArcs), {latchKey(1, "G02")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    EXPECT_EQ(keptEdge(obs, 1, "G02"), nullptr);
    const ChainEdgeObs* join = keptEdge(obs, 2, "G03");
    ASSERT_TRUE(join);
    EXPECT_FALSE(join->row_armed);
    EXPECT_TRUE(join->known);
    EXPECT_NEAR(join->pinmove_m, -0.3 * lam, 1e-12);
    EXPECT_TRUE(obs.releases.empty());
    ASSERT_EQ(obs.deseats.size(), 1u);
    EXPECT_FALSE(obs.deseats[0].released);
    EXPECT_EQ(obs.deseats[0].new_parent, "R:2");
    EXPECT_EQ(obs.deseats[0].release_station, -1);
    EXPECT_EQ(obs.deseats[0].cause, 0);                       // no cause recorded for this latch
    EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty());
    EXPECT_EQ(slCounters(*bed.ctx)[kSlDeseated], 1);
}

// The latch's ninth cause: an arc the earthquake response restarted counts under that cause and under no other.
TEST(NetworkArcGraphOracle, SlipRowCountsAnArcTheEarthquakeResponseFreedUnderThatCause) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const ArcList arcs{{0, "G01"}, {1, "G01"}, {1, "G02"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "returning", "rehost", "slip"}, 8722, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(2, arcs));
    putPrevTarget(*bed.ctx, 1, "G02", "L1C", 7.0 * lam);
    const std::map<std::pair<int, std::string>, std::uint16_t> cause{
        {latchKey(1, "G02"), std::uint16_t{RelevelEpochState::kCauseStationOpen}}};
    runLiveChainElection(*bed.ctx, *bed.cfg, bed.world, arcsChainEpoch(2, arcs), bed.log, {latchKey(1, "G02")}, 0.0,
                         cause);
    EXPECT_EQ(slCounters(*bed.ctx)[kSlReleased], 1);
    LatchCauseCounts want{};
    want[static_cast<std::size_t>(kLatchCauseStationOpen)] = 1;
    EXPECT_EQ(bed.ctx->counters.eq34_sl_by_cause, want);
}

// A slipped arc with no other route stays in the tree (the second pass admits it) and the row releases it: the moved
// side takes the slip, at the arc's previous target.  The as-built draft is kept for the observatory.
TEST(NetworkArcGraphOracle, SlipRowReleasesASlippedEdgeNoOtherRouteCanReplaceAtItsPreviousTarget) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const ArcList arcs{{0, "G01"}, {1, "G01"}, {1, "G02"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "returning", "rehost", "slip"}, 8704, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(2, arcs));
    putPrevTarget(*bed.ctx, 1, "G02", "L1C", 7.0 * lam);
    putStaleCarry(*bed.ctx, 1, "G02", "L1C", 5.3 * lam);
    putPbPrior(*bed.ctx, "G02");
    const std::map<std::pair<int, std::string>, std::uint16_t> cause{{latchKey(1, "G02"), std::uint16_t{64}}};
    const ChainRun r = runLiveChainElection(*bed.ctx, *bed.cfg, bed.world, arcsChainEpoch(2, arcs), bed.log,
                                            {latchKey(1, "G02")}, 0.0, cause);
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    EXPECT_EQ(bed.ctx->counters.eq34_sl_by_cause[6], 1);      // the gap re-entry bit
    const ChainEdgeObs* g2 = keptEdge(obs, 1, "G02");
    ASSERT_TRUE(g2);
    EXPECT_TRUE(g2->slip_released);
    EXPECT_TRUE(g2->row_armed);
    EXPECT_TRUE(g2->second_pass);
    EXPECT_FALSE(g2->known);
    EXPECT_EQ(g2->pinmove_m, 0.0);
    EXPECT_TRUE(std::isnan(g2->step_m));
    EXPECT_EQ(g2->target_m, 7.0 * lam);                       // the arc's previous target
    EXPECT_EQ(r.stations[1].pinned_amb_targets.at("G02_L1C"), 7.0 * lam);
    EXPECT_NEAR(g2->legacy_target_m, 5.0 * lam, 1e-12);       // the as-built draft: the rounded carry
    EXPECT_NEAR(g2->legacy_pinmove_m, -2.0 * lam, 1e-12);
    EXPECT_TRUE(g2->legacy_known);
    EXPECT_TRUE(obs.deseats.empty());                         // it did not leave the tree
    ASSERT_EQ(obs.releases.size(), 1u);
    EXPECT_EQ(obs.releases[0].row, ChainReleaseRow::Slip);
    EXPECT_EQ(obs.releases[0].vertex, "S:G02");
    EXPECT_EQ(obs.releases[0].sats, std::vector<std::string>{"G02"});
    EXPECT_EQ(obs.releases[0].arcs, 1);
    EXPECT_EQ(obs.releases[0].pb, 1);
    EXPECT_EQ(r.events.phase_datum.eq34_reref, (std::set<std::pair<std::string, std::string>>{{"G02", "L1C"}}));
    EXPECT_FALSE(hasCarry(*bed.ctx, 1, "G02"));
    const auto c = slCounters(*bed.ctx);
    EXPECT_EQ(c[kSlReleased], 1);
    EXPECT_EQ(c[kSlDeseated], 0);
    EXPECT_EQ(c[kSlWithState], 1);
    EXPECT_EQ(c[kSlAsWhole], 1);
    EXPECT_EQ(c[kSlArcs], 1);
    EXPECT_EQ(c[kSlPb], 1);
    EXPECT_EQ(c[kSlDeclared], 1);
    // The slip row's release goes to the slip row's tallies and to no other row's.
    EXPECT_EQ(rhCounters(*bed.ctx)[kRhArcs] + rhCounters(*bed.ctx)[kRhDeclared], 0);
    EXPECT_EQ(retCounters(*bed.ctx)[kRetArcs] + retCounters(*bed.ctx)[kRetDeclared], 0);
    EXPECT_EQ(bed.ctx->counters.eq34_kept_not_freed, 1);      // the kept row left it to this row
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
    // A held edge next: the released target stands.
    const ChainRun next = bed.elect(arcsChainEpoch(2, arcs));
    ASSERT_TRUE(next.events.phase_datum.chain);
    const ChainEdgeObs* again = keptEdge(*next.events.phase_datum.chain, 1, "G02");
    ASSERT_TRUE(again);
    EXPECT_FALSE(again->slip_released);
    EXPECT_EQ(again->target_m, 7.0 * lam);
    EXPECT_TRUE(again->known);
    EXPECT_EQ(slCounters(*bed.ctx)[kSlReleased], 1);
}

// A receiver edge no other route can replace: the moved side is the receiver and every satellite only it sees.
TEST(NetworkArcGraphOracle, SlipRowReleasesAReceiverEdgeWithItsSubtree) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const ArcList arcs{{0, "G01"}, {1, "G01"}, {1, "G02"}, {1, "G03"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "rehost", "slip"}, 8706, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(2, arcs));
    putPrevTarget(*bed.ctx, 1, "G01", "L1C", -3.0 * lam);
    putStaleCarry(*bed.ctx, 1, "G02", "L1C", 1.1 * lam);
    putRpbCarry(*bed.ctx, 1);
    const ChainRun r = bed.elect(arcsChainEpoch(2, arcs), {latchKey(1, "G01")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* b = keptEdge(obs, 1, "G01");
    ASSERT_TRUE(b);
    EXPECT_EQ(b->child, "R:1");
    EXPECT_TRUE(b->slip_released);
    EXPECT_EQ(b->target_m, -3.0 * lam);
    ASSERT_EQ(obs.releases.size(), 1u);
    EXPECT_EQ(obs.releases[0].row, ChainReleaseRow::Slip);
    EXPECT_FALSE(obs.releases[0].sat_is_child);
    EXPECT_EQ(obs.releases[0].stations, std::vector<int>{1});
    std::vector<std::string> sats = obs.releases[0].sats;
    std::sort(sats.begin(), sats.end());
    EXPECT_EQ(sats, (std::vector<std::string>{"G02", "G03"}));
    EXPECT_EQ(r.events.phase_datum.eq34_reref,
              (std::set<std::pair<std::string, std::string>>{{"G02", "L1C"}, {"G03", "L1C"}}));
    EXPECT_FALSE(hasRpbCarry(*bed.ctx, 1));
    EXPECT_FALSE(hasCarry(*bed.ctx, 1, "G02"));
    EXPECT_EQ(obs.releases[0].rpb, 1);
    EXPECT_EQ(slCounters(*bed.ctx)[kSlRpb], 1);
    EXPECT_EQ(slCounters(*bed.ctx)[kSlDeclared], 2);
}

// A satellite that returns through latched arcs only: the second pass admits one, and the row releases it, with the
// carries of its key at every station.  The returning row leaves it to this row.
TEST(NetworkArcGraphOracle, SlipRowReleasesAReturningSatelliteThroughALatchedArc) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const ArcList base{{0, "G01"}, {1, "G01"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "returning", "rehost", "slip"}, 8708, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(2, arcsPlus(base, {{0, "G03"}, {1, "G03"}})));   // G03 in the tree
    bed.elect(arcsChainEpoch(2, base));                                       // G03 away
    putStaleCarry(*bed.ctx, 0, "G03", "L1C", 1.7 * lam);
    putStaleCarry(*bed.ctx, 1, "G03", "L1C", -2.2 * lam);
    const ChainRun r = bed.elect(arcsChainEpoch(2, arcsPlus(base, {{0, "G03"}, {1, "G03"}})),
                                 {latchKey(0, "G03"), latchKey(1, "G03")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* g3 = nullptr;
    for (const ChainEdgeObs& o : obs.edges)
        if (o.sat == "G03") { ASSERT_EQ(g3, nullptr); g3 = &o; }
    ASSERT_TRUE(g3);
    EXPECT_TRUE(g3->slip_released);
    EXPECT_TRUE(g3->second_pass);
    EXPECT_EQ(g3->target_m, 0.0);                             // the first-sighting target
    ASSERT_EQ(obs.releases.size(), 1u);
    EXPECT_EQ(obs.releases[0].row, ChainReleaseRow::Slip);
    EXPECT_EQ(obs.releases[0].vertex, "S:G03");
    EXPECT_EQ(obs.releases[0].arcs, 2);
    EXPECT_FALSE(hasCarry(*bed.ctx, 0, "G03"));
    EXPECT_FALSE(hasCarry(*bed.ctx, 1, "G03"));
    EXPECT_EQ(retCounters(*bed.ctx)[kRetNotFreed], 1);
    EXPECT_EQ(retCounters(*bed.ctx)[kRetReleased], 0);
    EXPECT_EQ(slCounters(*bed.ctx)[kSlReleased], 1);
    EXPECT_TRUE(obs.deseats.empty());                         // no incumbent edge: it was away
}

// A receiver that returns through its latched arcs: the as-built draft rounds its old-frame carry (the satellite has a
// parent, so pin-to-round reads the arc), and the row takes the first-sighting target in its place.
TEST(NetworkArcGraphOracle, SlipRowReleasesAReturningReceiverAtTheFirstSightingTargetInPlaceOfTheCarryRound) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    const ArcList base{{0, "G01"}, {1, "G01"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "returning", "rehost", "slip"}, 8709, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(3, arcsPlus(base, {{2, "G01"}})));   // C below G01
    bed.elect(arcsChainEpoch(3, base));                           // C away
    putStaleCarry(*bed.ctx, 2, "G01", "L1C", 1.7 * lam);
    const ChainRun r = bed.elect(arcsChainEpoch(3, arcsPlus(base, {{2, "G01"}})), {latchKey(2, "G01")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* c1 = keptEdge(obs, 2, "G01");
    ASSERT_TRUE(c1);
    EXPECT_EQ(c1->child, "R:2");
    EXPECT_TRUE(c1->slip_released);
    EXPECT_TRUE(c1->second_pass);
    EXPECT_EQ(c1->target_m, 0.0);
    EXPECT_NEAR(c1->legacy_target_m, 2.0 * lam, 1e-12);       // the rounded old-frame carry the row does not trust
    ASSERT_EQ(obs.releases.size(), 1u);
    EXPECT_EQ(obs.releases[0].row, ChainReleaseRow::Slip);
    EXPECT_EQ(obs.releases[0].vertex, "R:2");
    EXPECT_EQ(obs.releases[0].arcs, 1);
    EXPECT_FALSE(hasCarry(*bed.ctx, 2, "G01"));
    EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty());     // a receiver: no key moves
    EXPECT_EQ(retCounters(*bed.ctx)[kRetNotFreed], 1);
    EXPECT_EQ(slCounters(*bed.ctx)[kSlReleased], 1);
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// A vertex never seen in a tree on a latched arc is a birth, and keeps the as-built rule.
TEST(NetworkArcGraphOracle, SlipRowLeavesABirthOnALatchedArcAsBuilt) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const ArcList base{{0, "G01"}, {1, "G01"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "rehost", "slip"}, 8710, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(2, base));
    const ChainRun r = bed.elect(arcsChainEpoch(2, arcsPlus(base, {{1, "G04"}})), {latchKey(1, "G04")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* g4 = keptEdge(obs, 1, "G04");
    ASSERT_TRUE(g4);
    EXPECT_FALSE(g4->slip_released);
    EXPECT_FALSE(g4->row_armed);
    EXPECT_TRUE(g4->known);
    EXPECT_TRUE(obs.releases.empty());
    EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty());
    EXPECT_EQ(slCounters(*bed.ctx)[kSlBirth], 1);
    EXPECT_EQ(slCounters(*bed.ctx)[kSlReleased], 0);
    // Seen now: the next latch on it is a slip.
    const ChainRun again = bed.elect(arcsChainEpoch(2, arcsPlus(base, {{1, "G04"}})), {latchKey(1, "G04")});
    ASSERT_TRUE(again.events.phase_datum.chain);
    EXPECT_EQ(slCounters(*bed.ctx)[kSlReleased], 1);
}

// A vertex that lost its parent edge and has a latched and a clean arc: the row refuses the latched one, which the
// walk would otherwise take first.
TEST(NetworkArcGraphOracle, SlipRowRefusesANewEdgeOnALatchedArcWhileAnotherRouteExists) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    const ArcList path{{0, "G01"}, {1, "G01"}, {1, "G02"}, {2, "G02"}};
    const ArcList before = arcsPlus(path, {{2, "G03"}});            // G03 under C
    const ArcList after  = arcsPlus(path, {{0, "G03"}, {1, "G03"}});   // C lost it; A and B see it
    for (const bool slip_on : {false, true}) {
        const std::string what = slip_on ? "slip row on" : "slip row off";
        KeptBed bed = makeSlipBed(lm, slip_on ? std::vector<std::string>{"kept", "rehost", "slip"}
                                              : std::vector<std::string>{"kept", "rehost"},
                                  8712 + (slip_on ? 1 : 0), names);
        ASSERT_TRUE(bed.cfg && bed.ctx) << what;
        bed.elect(arcsChainEpoch(3, before));
        const ChainRun r = bed.elect(arcsChainEpoch(3, after), {latchKey(0, "G03")});
        ASSERT_TRUE(r.events.phase_datum.chain) << what;
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const ChainEdgeObs* a3 = keptEdge(obs, 0, "G03");
        const ChainEdgeObs* b3 = keptEdge(obs, 1, "G03");
        if (!slip_on) {
            // The walk takes the first station's arc, latched or not, and the rehost row leaves it.
            ASSERT_TRUE(a3) << what;
            EXPECT_EQ(b3, nullptr) << what;
            EXPECT_FALSE(a3->row_armed) << what;
            EXPECT_EQ(rhCounters(*bed.ctx)[kRhNotFreed], 1) << what;
            expectNoSlipTrace(*bed.ctx, what);
            continue;
        }
        EXPECT_EQ(a3, nullptr) << what;
        ASSERT_TRUE(b3) << what;
        EXPECT_FALSE(b3->second_pass) << what;
        EXPECT_TRUE(b3->row_armed && !b3->known && !b3->slip_released) << what;
        ASSERT_EQ(obs.releases.size(), 1u) << what;
        EXPECT_EQ(obs.releases[0].row, ChainReleaseRow::Rehost) << what;
        EXPECT_TRUE(obs.deseats.empty()) << what;   // the latched arc was no incumbent edge
        EXPECT_EQ(rhCounters(*bed.ctx)[kRhNotFreed], 0) << what;
        EXPECT_EQ(slCounters(*bed.ctx)[kSlReleased], 0) << what;
    }
}

// Pair family: a slip on one band takes the arc out of the one tree, so both bands re-attach through the same new
// edge; the band whose arc did not slip names the other band's latch, with no cause of its own.
TEST(NetworkArcGraphOracle, SlipRowOnAPairFamilyMovesBothBandsForASlipOnOne) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB", "CCCC"};
    KeptBed bed = makeSlipBed(lm, {"kept", "rehost", "slip"}, 8714, names, /*pair=*/true);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    ASSERT_TRUE(bed.ctx->knobs.eq34_pair_family);
    bed.elect(twoBandChainEpoch(3, kSlipArcs));
    const std::map<std::pair<int, std::string>, std::uint16_t> cause{{latchKey(1, "G02"), std::uint16_t{1}}};
    const ChainRun r = runLiveChainElection(*bed.ctx, *bed.cfg, bed.world, twoBandChainEpoch(3, kSlipArcs),
                                            bed.log, {latchKey(1, "G02")}, 0.0, cause);
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    std::map<std::string, std::set<std::pair<int, std::string>>> trees;
    for (const ChainEdgeObs& o : obs.edges) trees[o.signal].insert({o.station, o.sat});
    ASSERT_EQ(trees.size(), 2u);
    EXPECT_EQ(trees["L1C"], trees["L2W"]);                    // one tree
    EXPECT_EQ(trees["L1C"].count({1, "G02"}), 0u);
    EXPECT_EQ(trees["L1C"].count({2, "G03"}), 1u);
    ASSERT_EQ(obs.deseats.size(), 2u);
    const ChainDeseatObs& d1 = obs.deseats[0].signal == "L1C" ? obs.deseats[0] : obs.deseats[1];
    const ChainDeseatObs& d2 = obs.deseats[0].signal == "L1C" ? obs.deseats[1] : obs.deseats[0];
    EXPECT_EQ(d1.signal, "L1C");
    EXPECT_TRUE(d1.band_latched);
    EXPECT_EQ(d1.cause, 1);
    EXPECT_EQ(d2.signal, "L2W");
    EXPECT_FALSE(d2.band_latched);
    EXPECT_EQ(d2.cause, 0);
    for (const ChainDeseatObs* d : {&d1, &d2}) {
        EXPECT_EQ(d->station, 1);
        EXPECT_EQ(d->sat, "G02");
        EXPECT_TRUE(d->released);
        EXPECT_EQ(d->release_row, ChainReleaseRow::Rehost);
        EXPECT_EQ(d->release_sat, "G03");
    }
    EXPECT_EQ(obs.releases.size(), 2u);                       // one per band
    EXPECT_EQ(r.events.phase_datum.eq34_reref,
              (std::set<std::pair<std::string, std::string>>{{"G02", "L1C"}, {"G02", "L2W"}}));
    const auto c = slCounters(*bed.ctx);
    EXPECT_EQ(c[kSlDeseated], 2);
    EXPECT_EQ(c[kSlDeseatedFamily], 1);
    EXPECT_EQ(bed.ctx->counters.eq34_sl_by_cause[0], 1);      // the cause bit of the band it names
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// Pair family: when a slip on one band leaves no other route, the arc stays in the one tree.  The latched band is
// released; the other band's pin keeps the frame, and the kept row holds it.
TEST(NetworkArcGraphOracle, SlipRowOnAPairFamilyReleasesOnlyTheLatchedBandOfAnArcThatStays) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const ArcList arcs{{0, "G01"}, {1, "G01"}, {1, "G02"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "rehost", "slip"}, 8716, names, /*pair=*/true);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(twoBandChainEpoch(2, arcs));
    bed.elect(twoBandChainEpoch(2, arcs));
    const ChainRun r = bed.elect(twoBandChainEpoch(2, arcs), {latchKey(1, "G02", "L2W")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* l1 = nullptr;
    const ChainEdgeObs* l2 = nullptr;
    for (const ChainEdgeObs& o : obs.edges)
        if (o.station == 1 && o.sat == "G02") (o.signal == "L1C" ? l1 : l2) = &o;
    ASSERT_TRUE(l1 && l2);
    EXPECT_TRUE(l2->slip_released);
    EXPECT_FALSE(l2->known);
    EXPECT_FALSE(l1->slip_released);
    EXPECT_TRUE(l1->row_armed && l1->known && l1->pinmove_m == 0.0);   // held
    ASSERT_EQ(obs.releases.size(), 1u);
    EXPECT_EQ(obs.releases[0].signal, "L2W");
    EXPECT_EQ(r.events.phase_datum.eq34_reref, (std::set<std::pair<std::string, std::string>>{{"G02", "L2W"}}));
    EXPECT_TRUE(obs.deseats.empty());
}

// An epoch that ends without a stored solution after its election.  The tree is the incumbent all the same, so the next
// election finds no change; the re-reference and the release stay marked until the stash and the emission of a stored
// epoch, and the satellite's carried phase bias, still in the old frame, stays out of the fold.
TEST(NetworkArcGraphOracle, TheMarksOfAnEpochWithoutAStoredSolutionReachTheNextOne) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const ArcList arcs{{0, "G01"}, {1, "G01"}, {1, "G02"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "rehost", "slip"}, 8722, names, /*pair=*/true);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    auto& carry = bed.ctx->carry;
    bed.elect(twoBandChainEpoch(2, arcs));
    bed.elect(twoBandChainEpoch(2, arcs));
    carry.phase_anchor_reref.clear();   // the stash of a stored epoch
    carry.chain_release_keys.clear();   // and its emission
    const std::set<std::pair<std::string, std::string>> key{{"G02", "L2W"}};
    const ChainRun r = bed.elect(twoBandChainEpoch(2, arcs), {latchKey(1, "G02", "L2W")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    ASSERT_EQ(r.events.phase_datum.eq34_reref, key);
    ASSERT_EQ(chainDeclaredKeys(*r.events.phase_datum.chain), key);
    // Neither stash nor emission: the epoch was withheld.
    const ChainRun next = bed.elect(twoBandChainEpoch(2, arcs));
    ASSERT_TRUE(next.events.phase_datum.chain);
    EXPECT_TRUE(next.events.phase_datum.eq34_reref.empty());
    EXPECT_TRUE(chainDeclaredKeys(*next.events.phase_datum.chain).empty());
    EXPECT_EQ(carry.phase_anchor_reref, key);
    EXPECT_EQ(carry.chain_release_keys, key);
    CarryPrior old_frame;
    old_frame.kind   = SharedParamKind::PhaseBias;
    old_frame.sat    = "G02";
    old_frame.signal = "L2W";
    old_frame.value  = 0.3;
    old_frame.var    = 1e-6;
    const auto fold = [&] {
        return carryFoldDecide(*bed.ctx, NetworkEstimator{}, old_frame, 30.0, 0.0, 0.0, next.events).disposition;
    };
    EXPECT_EQ(fold(), CarryDisposition::Reref);
    carry.phase_anchor_reref.clear();   // a stored epoch's stash
    EXPECT_NE(fold(), CarryDisposition::Reref);
}

// A slip on the root's own edge: the child's subtree re-attaches elsewhere and the root stays the root, its pin as it was.
TEST(NetworkArcGraphOracle, SlipRowOnTheRootsOwnEdgeKeepsTheRoot) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const ArcList arcs{{0, "G01"}, {0, "G02"}, {1, "G01"}, {1, "G02"}};   // A holds G01 and G02; B hangs below one, the other a chord
    KeptBed bed = makeSlipBed(lm, {"kept", "rehost", "root", "slip"}, 8718, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(2, arcs));
    const ChainRun r = bed.elect(arcsChainEpoch(2, arcs), {latchKey(0, "G01")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    EXPECT_EQ(keptEdge(obs, 0, "G01"), nullptr);
    ASSERT_EQ(obs.comps.size(), 1u);
    EXPECT_EQ(obs.comps[0].r1, "AAAA");
    EXPECT_EQ(bed.ctx->counters.eq34_root_handovers, 0);
    EXPECT_EQ(r.stations[0].pinned_rpb_keys.size(), 1u);
    ASSERT_EQ(obs.deseats.size(), 1u);
    EXPECT_EQ(obs.deseats[0].parent, "R:0");
    EXPECT_EQ(slCounters(*bed.ctx)[kSlDeseated], 1);
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// Every arc of the root latched: no clean arc leaves the root, so the second pass takes them all and the row releases
// each.  The whole component but the root moves.  (A root handover could keep it; that is not this row's rule.)
TEST(NetworkArcGraphOracle, SlipRowReleasesEveryEdgeOfARootWhoseArcsAllSlipped) {
    LogManager lm;
    const std::vector<std::string> names{"AAAA", "BBBB"};
    const ArcList arcs{{0, "G01"}, {0, "G02"}, {1, "G01"}, {1, "G02"}};
    KeptBed bed = makeSlipBed(lm, {"kept", "rehost", "slip"}, 8720, names);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    bed.elect(arcsChainEpoch(2, arcs));
    const ChainRun r = bed.elect(arcsChainEpoch(2, arcs), {latchKey(0, "G01"), latchKey(0, "G02")});
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    ASSERT_EQ(obs.comps.size(), 1u);
    EXPECT_EQ(obs.comps[0].r1, "AAAA");
    std::set<std::string> released;
    for (const ChainReleaseObs& rel : obs.releases) {
        EXPECT_EQ(rel.row, ChainReleaseRow::Slip);
        released.insert(rel.sat);
    }
    EXPECT_EQ(released, (std::set<std::string>{"G01", "G02"}));
    EXPECT_EQ(r.events.phase_datum.eq34_reref,
              (std::set<std::pair<std::string, std::string>>{{"G01", "L1C"}, {"G02", "L1C"}}));
    EXPECT_EQ(slCounters(*bed.ctx)[kSlReleased], 2);
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// With the slip entry absent a slipped tree edge stays, whatever else is armed: no tally, no record, no release of the
// slip row, and a latched arc is never refused.
TEST(NetworkArcGraphOracle, SlipRowAbsentLeavesNoSlipTraceWithTheOtherRowsArmed) {
    std::mt19937 rng(20261111u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_slip_absent", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_latched_edges = 0;
    for (int lineage = 0; lineage < 3; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        kn.slip_aware  = false;
        kn.rows = {"kept", "returning", "rehost", "root"};
        ChainWorld w = randomChainWorld(rng);
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 9970 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_FALSE(ctx.knobs.eq34_row_slip);
        const AnchorHygiene hyg_shape{};
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape);
            perturbChainCarry(rng, w, e, ctx, ctx);
            std::set<std::pair<int, std::string>> freed;
            for (std::size_t i = 0; i < e.present.size(); ++i)
                for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
                    if (e.cnd.union_keys.count(amb) && chance(rng, 0.1)) freed.insert({static_cast<int>(i), amb});
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet, freed);
            ASSERT_TRUE(r.events.phase_datum.chain);
            const ChainEpochObs& obs = *r.events.phase_datum.chain;
            ASSERT_TRUE(obs.deseats.empty());
            for (const ChainReleaseObs& rel : obs.releases) ASSERT_NE(rel.row, ChainReleaseRow::Slip);
            for (const ChainEdgeObs& o : obs.edges) {
                ASSERT_FALSE(o.slip_released);
                ASSERT_FALSE(o.second_pass);
                if (freed.count({o.station, StateKeys::makeAmbiguityKey(o.sat, o.signal)})) ++n_latched_edges;
            }
            ++n_epochs;
        }
        expectNoSlipTrace(ctx, "lineage " + std::to_string(lineage));
    }
    EXPECT_GT(n_latched_edges, 100);
    std::cout << "[ NetworkArcGraphOracle ] slip row absent: " << n_epochs << " epochs, " << n_latched_edges
              << " tree edges on a latched arc, all in the tree as built\n";
}

/// What a band's tree must show of an incumbent edge that lost its seat, restated.
struct WantDeseat {
    std::string group, signal, sat;
    int         station{-1};
    bool        sat_is_child{true};
    bool operator<(const WantDeseat& o) const {
        return std::tie(group, station, sat, sat_is_child) < std::tie(o.group, o.station, o.sat, o.sat_is_child);
    }
};

/// The arcs of one epoch's graph on a group: (station, satellite) over the present stations' ungated keys.
std::set<std::pair<int, std::string>> arcsOfGroup(const ChainGroupArcs& groups, const std::string& group) {
    const auto it = groups.find(group);
    return it == groups.end() ? std::set<std::pair<int, std::string>>{} : it->second;
}

// The rule restated: every edge on an arc latched on its own band is released unless its child is a birth; an edge in
// the first pass is never on a latched arc of its family; every incumbent edge of a band whose arc is latched on its
// family and that is no tree edge of the band is recorded as de-seated, with where its child hangs now and the release
// that took it; the moved sides and the tallies follow.  Without hygiene a child that clean arcs reach from the root is
// never attached through a latched arc in a one-band family.
TEST(NetworkArcGraphOracle, SlipRowDeseatsAndReleasesExactlyTheLatchedEdgesAndErasesWhatTouchesTheirMovedSides) {
    std::mt19937 rng(20261112u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_slip_identity", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_edges = 0, n_deseats = 0, n_family = 0, n_released = 0, n_births = 0, n_returning = 0;
    long long n_prev_target = 0, n_draft_target = 0, n_rejoin_released = 0, n_rejoin_as_built = 0, n_second_pass = 0;
    long long n_reversed_child = 0;
    for (int lineage = 0; lineage < 8; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        kn.slip_aware  = false;
        const bool with_kept = lineage % 2 == 0;
        const bool with_ret  = lineage % 4 < 2;
        const bool with_rh   = lineage % 4 != 3;
        kn.rows = {};
        if (with_kept) kn.rows.push_back("kept");
        if (with_ret)  kn.rows.push_back("returning");
        if (with_rh)   kn.rows.push_back("rehost");
        kn.rows.push_back("slip");
        const bool pair = lineage >= 4;
        kn.family = pair ? "pair" : "signal";
        const ChainBands mode = pair ? ChainBands::BandOnly : ChainBands::Mixed;
        ChainWorld w = randomChainWorld(rng, mode);
        if (chance(rng, 0.2)) kn.preferred = w.names[static_cast<std::size_t>(uniform(rng, 0, static_cast<int>(w.names.size()) - 1))];
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 9980 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_TRUE(ctx.knobs.eq34_row_slip);
        ASSERT_EQ(ctx.knobs.eq34_row_rehost, with_rh);
        ASSERT_EQ(ctx.knobs.eq34_row_returning, with_ret);
        ASSERT_EQ(ctx.knobs.eq34_row_kept, with_kept);
        ASSERT_EQ(ctx.knobs.eq34_pair_family, pair);
        ASSERT_FALSE(ctx.knobs.eq34_seed_round);   // the first-sighting target is 0
        const AnchorHygiene no_hygiene{};          // the walk's only refusal is the latch
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, no_hygiene, mode);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx, ctx);
            perturbChainLedger(rng, e, ctx, ep);
            perturbReturning(rng, w, e, ctx);
            std::set<std::pair<int, std::string>> freed;
            std::map<std::pair<int, std::string>, std::uint16_t> cause;
            // A dense latch at the first election, where most vertices are births; a sparse one after it.
            const double p_latch = ep == 0 ? 0.5 : 0.08;
            for (std::size_t i = 0; i < e.present.size(); ++i)
                for (const auto& [amb, pbkey] : e.cnd.usable_keys[i])
                    if (e.cnd.union_keys.count(amb) && chance(rng, p_latch)) {
                        freed.insert({static_cast<int>(i), amb});
                        cause[{static_cast<int>(i), amb}] = static_cast<std::uint8_t>(1u << uniform(rng, 0, 7));
                    }
            const KeptBefore kept_before = keptBefore(ctx, e);
            const ReturningBefore before = returningBefore(ctx, w, e);
            const auto sl0 = slCounters(ctx);
            const auto cause0 = ctx.counters.eq34_sl_by_cause;
            const auto rh0 = rhCounters(ctx);
            const auto ret0 = retCounters(ctx);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet, freed, 0.0, cause);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_TRUE(r.events.phase_datum.chain) << at;
            const ChainEpochObs& obs = *r.events.phase_datum.chain;
            const auto reref = r.events.phase_datum.eq34_reref;
            const ChainGroupArcs groups = chainGroupArcs(e);

            // The family of a group this epoch, as the election forms it: GPS on its two bands under the pair family.
            const auto familyGroups = [&](const std::string& group) {
                std::vector<std::string> out{group};
                if (pair && group[0] == 'G' && groups.count("G|L1C") && groups.count("G|L2W")) out = {"G|L1C", "G|L2W"};
                return out;
            };
            const auto latchedInFamily = [&](int sta, const std::string& sat, const std::string& group) {
                for (const std::string& g : familyGroups(group)) {
                    if (!arcsOfGroup(groups, g).count({sta, sat})) continue;
                    if (freed.count({sta, StateKeys::makeAmbiguityKey(sat, g.substr(2))})) return true;
                }
                return false;
            };

            // The edges: which row decides each, and what the slip row does.
            std::vector<WantRehostRelease> want;
            std::map<std::pair<std::string, std::string>, std::size_t> release_of;   // (group, vertex key) -> its release
            long long want_released = 0, want_birth = 0, want_zero = 0, want_whole = 0, want_frac = 0, want_unknown = 0;
            long long want_rh = 0, want_ret = 0;
            std::map<std::string, std::set<std::pair<int, std::string>>> tree_of_group;
            std::map<std::pair<std::string, std::string>, const ChainEdgeObs*> edge_of_child;
            for (const ChainEdgeObs& o : obs.edges) {
                const std::string amb = StateKeys::makeAmbiguityKey(o.sat, o.signal);
                tree_of_group[o.group].insert({o.station, o.sat});
                edge_of_child[{o.group, o.child}] = &o;
                const bool in_latch = freed.count({o.station, amb}) != 0;
                const bool fam_latched = latchedInFamily(o.station, o.sat, o.group);
                // A first-pass edge is never on a latched arc of its family, in the family's own tree.
                if (fam_latched && !o.second_pass) {
                    const auto rows = familyGroups(o.group);
                    const bool both_bands = rows.size() == 1
                        || (arcsOfGroup(groups, rows[0]).count({o.station, o.sat})
                            && arcsOfGroup(groups, rows[1]).count({o.station, o.sat}));
                    // An arc only one band of a pair carries belongs to the band's extension, whose latch is that band's.
                    if (both_bands || in_latch) {
                        ASSERT_TRUE(o.second_pass) << at << " " << o.group << " " << o.station_name << " " << o.sat;
                    }
                }
                if (o.second_pass) ++n_second_pass;
                const KeptWant kw = keptWant(kept_before, o, freed);
                const bool kept_held = with_kept && kw == KeptWant::Held;
                bool absent = false;
                if (o.sat_is_child) {
                    absent = before.anchor.count(amb) == 0;
                } else {
                    absent = before.rx_parent.count({o.station, o.group}) == 0;
                    const auto datum = before.datum.find(o.group);
                    if (datum != before.datum.end() && datum->second == o.station_name) absent = false;
                    for (const auto& [key, root] : before.root)
                        if (root == o.station_name && groupOfAmb(key) == o.group) absent = false;
                }
                const bool seen = o.sat_is_child ? before.seen_sat.count(amb) != 0
                                                 : before.seen_rx.count({o.station, o.group}) != 0;
                const auto host = before.anchor.find(amb);
                const auto rxp = before.rx_parent.find({o.station, o.group});
                const bool had_parent = o.sat_is_child ? host != before.anchor.end() : rxp != before.rx_parent.end();
                const bool was_sat_edge = host != before.anchor.end() && host->second == o.station_name;
                const bool was_rx_edge  = rxp != before.rx_parent.end() && rxp->second == o.sat;
                const bool ret_released = with_ret && !kept_held && absent && seen && !in_latch;
                const bool rh_released = with_rh && !kept_held && !ret_released && had_parent && !was_sat_edge
                                      && !was_rx_edge && !in_latch;
                const bool birth = in_latch && absent && !seen;
                const bool sl_released = in_latch && !birth;
                ASSERT_EQ(o.slip_released, sl_released) << at << " " << o.group << " " << o.station_name << " " << o.sat;
                ASSERT_EQ(o.row_armed, kept_held || ret_released || rh_released || sl_released)
                    << at << " " << o.group << " " << o.station_name << " " << o.sat;
                if (birth) ++want_birth;
                std::optional<std::size_t> side;
                if (ret_released || rh_released || sl_released) {
                    ASSERT_FALSE(o.known) << at;
                    ASSERT_EQ(o.pinmove_m, 0.0) << at;
                    ASSERT_TRUE(std::isnan(o.step_m)) << at;
                    if (sl_released) {
                        ++want_released;
                        const auto prev = kept_before.prev_target.find({o.station, amb});
                        if (absent) {
                            ASSERT_EQ(o.target_m, 0.0) << at;
                            ++n_returning;
                        } else if ((was_sat_edge || was_rx_edge) && prev != kept_before.prev_target.end()) {
                            ASSERT_EQ(o.target_m, prev->second) << at;
                            ++n_prev_target;
                        } else {
                            ASSERT_EQ(o.target_m, o.legacy_target_m) << at;
                            ++n_draft_target;
                        }
                        ASSERT_EQ(r.stations[static_cast<std::size_t>(o.station)].pinned_amb_targets.at(amb), o.target_m) << at;
                        if (!o.legacy_known)                                              ++want_unknown;
                        else if (o.legacy_pinmove_m == 0.0)                               ++want_zero;
                        else if (o.lambda_m > 0.0 && std::abs(o.legacy_pinmove_m / o.lambda_m
                                     - std::round(o.legacy_pinmove_m / o.lambda_m)) <= 1e-6) ++want_whole;
                        else                                                              ++want_frac;
                    } else if (rh_released) {
                        ++want_rh;
                    } else {
                        ++want_ret;
                    }
                    WantRehostRelease wr;
                    wr.group = o.group; wr.signal = o.signal; wr.vertex = o.child; wr.sat = o.sat;
                    wr.station = o.station; wr.comp = o.comp; wr.sat_is_child = o.sat_is_child;
                    wr.row = sl_released ? ChainReleaseRow::Slip
                           : rh_released ? ChainReleaseRow::Rehost : ChainReleaseRow::Returning;
                    want.push_back(wr);
                    side = want.size() - 1;
                } else {
                    const auto up = release_of.find({o.group, o.parent});
                    if (up != release_of.end()) side = up->second;
                }
                if (!side) continue;
                release_of[{o.group, o.child}] = *side;
                if (o.sat_is_child) want[*side].sats.push_back(o.sat);
                else                want[*side].stations.push_back(o.station);
            }

            // The one-band families: a child the clean arcs reach from its root is not attached through a latched arc.
            if (!pair) {
                for (const ChainComponentObs& k : obs.comps) {
                    std::set<std::string> reached{"R:" + std::to_string(k.r1_station)};
                    const auto arcs = arcsOfGroup(groups, k.group);
                    for (bool grew = true; grew;) {
                        grew = false;
                        for (const auto& [sta, sat] : arcs) {
                            if (freed.count({sta, StateKeys::makeAmbiguityKey(sat, k.signal)})) continue;
                            const std::string rv = "R:" + std::to_string(sta), sv = "S:" + sat;
                            if (reached.count(rv) != reached.count(sv)) {
                                reached.insert(rv);
                                reached.insert(sv);
                                grew = true;
                            }
                        }
                    }
                    for (const ChainEdgeObs& o : obs.edges) {
                        if (o.group != k.group || o.comp != k.comp) continue;
                        if (freed.count({o.station, StateKeys::makeAmbiguityKey(o.sat, o.signal)}))
                            ASSERT_EQ(reached.count(o.child), 0u) << at << " " << o.group << " " << o.child;
                    }
                }
            }

            // The de-seats: the incumbent edges of each band whose arc is latched on the family, present on the band,
            // and no tree edge of the band.
            std::set<WantDeseat> want_deseats;
            std::map<std::string, int> index_of_name;
            for (std::size_t i = 0; i < w.names.size(); ++i) index_of_name[w.names[i]] = static_cast<int>(i);
            for (const auto& group_arcs : groups) {
                const std::string& group = group_arcs.first;
                const auto& arcs = group_arcs.second;
                const std::string signal = group.substr(2);
                const auto consider = [&](int sta, const std::string& sat, bool sat_is_child) {
                    if (!arcs.count({sta, sat}) || !latchedInFamily(sta, sat, group)) return;
                    if (tree_of_group[group].count({sta, sat})) return;
                    WantDeseat d;
                    d.group = group; d.signal = signal; d.sat = sat; d.station = sta; d.sat_is_child = sat_is_child;
                    want_deseats.insert(d);
                };
                for (const auto& [amb, name] : before.anchor) {
                    if (groupOfAmb(amb) != group) continue;
                    const auto ix = index_of_name.find(name);
                    if (ix != index_of_name.end()) consider(ix->second, amb.substr(0, amb.find('_')), true);
                }
                for (const auto& [key, sat] : before.rx_parent)
                    if (key.second == group) consider(key.first, sat, false);
            }
            std::set<WantDeseat> got_deseats;
            for (const ChainDeseatObs& d : obs.deseats) {
                WantDeseat g;
                g.group = d.group; g.signal = d.signal; g.sat = d.sat; g.station = d.station; g.sat_is_child = d.sat_is_child;
                got_deseats.insert(g);
                const std::string amb = StateKeys::makeAmbiguityKey(d.sat, d.signal);
                ASSERT_EQ(d.band_latched, freed.count({d.station, amb}) != 0) << at;
                const auto fc = cause.find({d.station, amb});
                ASSERT_EQ(d.cause, fc == cause.end() ? 0 : fc->second) << at;
                const std::string rk = "R:" + std::to_string(d.station), sk = "S:" + d.sat;
                ASSERT_EQ(d.child, d.sat_is_child ? sk : rk) << at;
                ASSERT_EQ(d.parent, d.sat_is_child ? rk : sk) << at;
                // Where the old child hangs now.
                const auto ce = edge_of_child.find({d.group, d.child});
                if (ce != edge_of_child.end()) {
                    ASSERT_EQ(d.new_parent, ce->second->parent) << at;
                    ASSERT_EQ(d.comp, ce->second->comp) << at;
                    if (ce->second->incumbent_flipped) ++n_reversed_child;
                } else {
                    ASSERT_TRUE(d.new_parent.empty()) << at;   // a root, or no vertex of the band's trees
                }
                // The release that took its moved side, if any.
                const auto side = release_of.find({d.group, d.child});
                ASSERT_EQ(d.released, side != release_of.end()) << at;
                if (side != release_of.end()) {
                    const WantRehostRelease& rel = want[side->second];
                    ASSERT_EQ(d.release_row, rel.row) << at;
                    ASSERT_EQ(d.release_station, rel.station) << at;
                    ASSERT_EQ(d.release_sat, rel.sat) << at;
                    ASSERT_EQ(d.release_vertex, rel.vertex) << at;
                    ++n_rejoin_released;
                } else {
                    ++n_rejoin_as_built;
                }
                if (!d.band_latched) ++n_family;
            }
            ASSERT_EQ(got_deseats.size(), obs.deseats.size()) << at;
            ASSERT_EQ(got_deseats.size(), want_deseats.size()) << at;
            for (const WantDeseat& d : want_deseats)
                ASSERT_EQ(got_deseats.count(d), 1u) << at << " " << d.group << " " << d.station << " " << d.sat;

            // The moved sides, and what the releases took from them, restated from the state before the election.
            std::map<std::pair<std::string, std::string>, std::size_t> side_of_sat;   // (satellite, signal) -> release
            std::map<std::pair<int, std::string>, std::size_t>         side_of_rx;    // (station, group) -> release
            for (std::size_t k = 0; k < want.size(); ++k) {
                for (const std::string& s : want[k].sats) side_of_sat[{s, want[k].signal}] = k;
                for (int s : want[k].stations) side_of_rx[{s, want[k].group}] = k;
            }
            for (const auto& [key, k] : side_of_sat) ASSERT_TRUE(reref.count(key)) << at;
            for (const net::ArcTuple& carry : before.carries) {
                const int sta = std::get<0>(carry);
                const std::string &sat = std::get<1>(carry), &sig = std::get<2>(carry);
                const auto by_sat = side_of_sat.find({sat, sig});
                const auto by_rx  = side_of_rx.find({sta, sat.substr(0, 1) + "|" + sig});
                const bool in_reref = reref.count({sat, sig}) != 0;
                if (by_sat != side_of_sat.end()) {
                    ++want[by_sat->second].arcs;
                    ASSERT_FALSE(hasCarry(ctx, sta, sat, sig)) << at << " " << sta << " " << sat;
                } else if (by_rx != side_of_rx.end()) {
                    if (!in_reref) ++want[by_rx->second].arcs;
                    ASSERT_FALSE(hasCarry(ctx, sta, sat, sig)) << at << " " << sta << " " << sat;
                }
            }
            for (const auto& [key, k] : side_of_rx) {
                const std::string rpb_key = rpbKeyOfGroup(key.second);
                if (before.rpb.count({key.first, rpb_key}) == 0) continue;
                ++want[k].rpb;
                ASSERT_EQ(net::get(ctx.entities.stations, StationId{key.first}, &net::StationState::signals, rpb_key,
                                   &net::StationSignalState::rpb), nullptr) << at;
            }
            for (const auto& [sat, sig] : before.pb) {
                const auto by_sat = side_of_sat.find({sat, sig});
                if (by_sat != side_of_sat.end()) ++want[by_sat->second].pb;
            }

            // The record of the releases and the tallies, split by the row of the release.
            ASSERT_EQ(obs.releases.size(), want.size()) << at;
            std::array<long long, 3> sum_arcs{}, sum_rpb{}, sum_pb{}, sum_declared{}, n_state{};
            for (std::size_t k = 0; k < want.size(); ++k) {
                const ChainReleaseObs& got = obs.releases[k];
                const WantRehostRelease& exp = want[k];
                ASSERT_EQ(got.row, exp.row) << at << " release " << k;
                ASSERT_EQ(got.vertex, exp.vertex) << at;
                ASSERT_EQ(got.sat, exp.sat) << at;
                ASSERT_EQ(got.station, exp.station) << at;
                auto sorted = [](auto v) { std::sort(v.begin(), v.end()); return v; };
                ASSERT_EQ(sorted(got.sats), sorted(exp.sats)) << at;
                ASSERT_EQ(sorted(got.stations), sorted(exp.stations)) << at;
                ASSERT_EQ(got.arcs, exp.arcs) << at << " release " << k;
                ASSERT_EQ(got.rpb, exp.rpb) << at << " release " << k;
                ASSERT_EQ(got.pb, exp.pb) << at << " release " << k;
                const auto row = static_cast<std::size_t>(exp.row);
                sum_arcs[row] += exp.arcs;
                sum_rpb[row] += exp.rpb;
                sum_pb[row] += exp.pb;
                sum_declared[row] += static_cast<long long>(exp.sats.size());
                if (exp.arcs + exp.rpb + exp.pb > 0) ++n_state[row];
            }
            const auto sl1 = slCounters(ctx);
            const auto rh1 = rhCounters(ctx);
            const auto ret1 = retCounters(ctx);
            const auto ds = [&](SlCounter k) { return sl1[k] - sl0[k]; };
            const std::size_t kS = static_cast<std::size_t>(ChainReleaseRow::Slip);
            const std::size_t kH = static_cast<std::size_t>(ChainReleaseRow::Rehost);
            const std::size_t kR = static_cast<std::size_t>(ChainReleaseRow::Returning);
            ASSERT_EQ(ds(kSlDeseated), static_cast<long long>(obs.deseats.size())) << at;
            long long want_family = 0;
            LatchCauseCounts want_cause{};
            for (const ChainDeseatObs& d : obs.deseats) {
                if (!d.band_latched) ++want_family;
                for (std::size_t c = 0; c < want_cause.size(); ++c)
                    if ((d.cause >> c) & 1u) ++want_cause[c];
            }
            for (const ChainEdgeObs& o : obs.edges) {   // the released edges count under their bits too
                if (!o.slip_released) continue;
                const auto fc = cause.find({o.station, StateKeys::makeAmbiguityKey(o.sat, o.signal)});
                const unsigned bits = fc == cause.end() ? 0u : fc->second;
                for (std::size_t c = 0; c < want_cause.size(); ++c)
                    if ((bits >> c) & 1u) ++want_cause[c];
            }
            ASSERT_EQ(ds(kSlDeseatedFamily), want_family) << at;
            for (std::size_t c = 0; c < want_cause.size(); ++c)
                ASSERT_EQ(ctx.counters.eq34_sl_by_cause[c] - cause0[c], want_cause[c]) << at;
            ASSERT_EQ(ds(kSlReleased), want_released) << at;
            ASSERT_EQ(ds(kSlBirth), want_birth) << at;
            ASSERT_EQ(ds(kSlAsZero), want_zero) << at;
            ASSERT_EQ(ds(kSlAsWhole), want_whole) << at;
            ASSERT_EQ(ds(kSlAsFrac), want_frac) << at;
            ASSERT_EQ(ds(kSlAsUnknown), want_unknown) << at;
            ASSERT_EQ(ds(kSlWithState), n_state[kS]) << at;
            ASSERT_EQ(ds(kSlArcs), sum_arcs[kS]) << at;
            ASSERT_EQ(ds(kSlRpb), sum_rpb[kS]) << at;
            ASSERT_EQ(ds(kSlPb), sum_pb[kS]) << at;
            ASSERT_EQ(ds(kSlDeclared), sum_declared[kS]) << at;
            ASSERT_EQ(rh1[kRhReleased] - rh0[kRhReleased], want_rh) << at;
            ASSERT_EQ(rh1[kRhArcs] - rh0[kRhArcs], sum_arcs[kH]) << at;
            ASSERT_EQ(rh1[kRhDeclared] - rh0[kRhDeclared], sum_declared[kH]) << at;
            ASSERT_EQ(ret1[kRetReleased] - ret0[kRetReleased], want_ret) << at;
            ASSERT_EQ(ret1[kRetArcs] - ret0[kRetArcs], sum_arcs[kR]) << at;
            ASSERT_EQ(ret1[kRetDeclared] - ret0[kRetDeclared], sum_declared[kR]) << at;

            n_edges += static_cast<long long>(obs.edges.size());
            n_deseats += static_cast<long long>(obs.deseats.size());
            n_released += want_released;
            n_births += want_birth;
            ++n_epochs;
        }
    }
    std::cout << "[ NetworkArcGraphOracle ] slip row: " << n_epochs << " epochs, " << n_edges << " tree edges, " << n_deseats
              << " edges de-seated (" << n_family << " for the other band's latch; " << n_rejoin_released
              << " in a released moved side, " << n_rejoin_as_built << " re-attached with no release, " << n_reversed_child
              << " children reversed), " << n_released << " latched edges released (" << n_returning << " returning at the "
              << "first-sighting target, " << n_prev_target << " at the previous target, " << n_draft_target
              << " at the draft), " << n_births << " births left as built, " << n_second_pass << " second-pass edges\n";
    EXPECT_GT(n_deseats, 200);
    EXPECT_GT(n_family, 20);
    EXPECT_GT(n_rejoin_released, 50);
    EXPECT_GT(n_rejoin_as_built, 20);
    EXPECT_GT(n_released, 30);
    EXPECT_GT(n_returning, 2);
    EXPECT_GT(n_prev_target, 5);
    EXPECT_GT(n_births, 2);
}

// ---------------------------------------------------------------------------------------------
// The merge and split row of the chain's event table (network.phase_datum_eq34_event_rows
// "merge_split").  A piece that splits off without the old root pins its new root's receiver phase
// bias at the carried value, so its frame does not step.  A tree edge that joins two trees of the
// last election is released, whichever other row its arc would fall under, and the edges inside the
// side it attaches keep their targets.  Hand-built cases for each condition and effect, and random
// lineages where the rule is restated apart from the production code.
// ---------------------------------------------------------------------------------------------

/// A bed with the rows armed: the first station is the preferred datum receiver.
KeptBed makeMergeBed(LogManager& lm, const std::vector<std::string>& rows, int tag, const std::vector<std::string>& names,
                     bool pair = false, bool extend_only = false) {
    ChainKnobs kn;
    kn.trace_chain   = true;
    kn.carry_shift   = true;
    kn.preferred     = names.front();
    kn.float_vehicle = true;
    kn.rows          = rows;
    kn.family        = pair ? "pair" : "signal";
    kn.extend_only   = extend_only;
    KeptBed bed;
    bed.world.names = names;
    bed.cfg = loadChainConfig(lm, kn, tag);
    if (bed.cfg) {
        bed.ctx = std::make_unique<NetworkRunContext>(*bed.cfg, bed.cfg->getNetworkConfig());
        bed.ctx->entities.names.assign(names);
    }
    return bed;
}

/// The row's tallies, in a fixed order.
enum MergeCounter { kSplitPinned, kSplitNoCarry, kMgReleased, kMgAbsorbedHeld, kMgWithState, kMgZero, kMgWhole, kMgFrac,
                    kMgUnknown, kMgArcs, kMgRpb, kMgPb, kMgDeclared, kMergeCounterCount };

std::array<long long, kMergeCounterCount> mergeCounters(const NetworkRunContext& ctx) {
    const auto& c = ctx.counters;
    return {c.eq34_split_pinned, c.eq34_split_no_carry, c.eq34_mg_released, c.eq34_mg_absorbed_held, c.eq34_mg_with_state,
            c.eq34_mg_asbuilt_zero, c.eq34_mg_asbuilt_whole, c.eq34_mg_asbuilt_frac, c.eq34_mg_asbuilt_unknown,
            c.eq34_mg_arcs, c.eq34_mg_rpb, c.eq34_mg_pb, c.eq34_mg_declared};
}

/// The memory of the last election's trees.
struct TreeRoots {
    std::map<std::string, std::string>                 sats;   ///< Ambiguity key -> its tree's datum receiver.
    std::map<std::pair<int, std::string>, std::string> rx;     ///< (station, "<c>|<signal>") -> its tree's datum receiver.
    bool operator==(const TreeRoots& o) const { return sats == o.sats && rx == o.rx; }
};

TreeRoots treeRootsOf(const NetworkRunContext& ctx) {
    TreeRoots t;
    net::forEach(ctx.entities.sat_signals, &net::SatSignalState::eq34_tree_root,
                 [&](const SatSignalId& id, const std::string& root) { t.sats[net::ambKey(id)] = root; });
    net::forEach(ctx.entities.stations, &net::StationState::signals, &net::StationSignalState::eq34_tree_root,
                 [&](const StationId& id, const std::string& key, const std::string& root) { t.rx[{id.index, key}] = root; });
    return t;
}

/// Nothing of the row has happened: no tally, no memory.
void expectNoMergeTrace(const NetworkRunContext& ctx, const std::string& what) {
    for (long long n : mergeCounters(ctx)) EXPECT_EQ(n, 0) << what;
    EXPECT_TRUE(treeRootsOf(ctx).sats.empty()) << what;
    EXPECT_TRUE(treeRootsOf(ctx).rx.empty()) << what;
}

/// The two sides of the merge and split cases: A - G01, A - G04 - D on the left (A the preferred datum receiver), and
/// B - G02 - C - G03 on the right.  The bridge B - G01 joins them.
const ArcList kMgLeft{{0, "G01"}, {0, "G04"}, {3, "G04"}};
const ArcList kMgRight{{1, "G02"}, {2, "G02"}, {2, "G03"}};
const ArcList kMgBridge{{1, "G01"}};

ArcList mgWhole() { return arcsPlus(arcsPlus(kMgLeft, kMgRight), kMgBridge); }
ArcList mgApart() { return arcsPlus(kMgLeft, kMgRight); }

const std::vector<std::string> kMgNames{"AAAA", "BBBB", "CCCC", "DDDD"};

/// Elect the whole tree twice and leave targets and carries on the right side: the state the cases split.
void prepareMergeWorld(KeptBed& bed, double lam) {
    bed.elect(arcsChainEpoch(4, mgWhole()));
    bed.elect(arcsChainEpoch(4, mgWhole()));
    putPrevTarget(*bed.ctx, 1, "G02", "L1C", 3.0 * lam);
    putPrevTarget(*bed.ctx, 2, "G02", "L1C", -2.0 * lam);
    putPrevTarget(*bed.ctx, 2, "G03", "L1C", 4.0 * lam);
    putRpbCarryAt(*bed.ctx, 1, 0.07);
    putRpbCarryAt(*bed.ctx, 2, 0.11);
    putRpbCarryAt(*bed.ctx, 3, 0.13);
    putStaleCarry(*bed.ctx, 1, "G02", "L1C", 3.1 * lam);
    putStaleCarry(*bed.ctx, 2, "G03", "L1C", 4.1 * lam);
    putStaleCarry(*bed.ctx, 3, "G04", "L1C", 6.1 * lam);
    putPbPrior(*bed.ctx, "G02");
}

// A piece splits off without the old root: its new root's bias is pinned at the carried value, no key is re-referenced,
// its edges hold their targets with a known zero step and its carries stay.  The next election keeps the target.
TEST(NetworkArcGraphOracle, MergeSplitRowPinsASplitPieceAtItsCarriedBiasAndItsFrameDoesNotStep) {
    LogManager lm;
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeMergeBed(lm, {"kept", "rehost", "root", "merge_split"}, 8800, kMgNames);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    ASSERT_TRUE(bed.ctx->knobs.eq34_row_merge_split);
    prepareMergeWorld(bed, lam);
    const ChainRun r = bed.elect(arcsChainEpoch(4, mgApart()));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    ASSERT_EQ(obs.comps.size(), 2u);
    EXPECT_EQ((std::set<std::string>{obs.comps[0].r1, obs.comps[1].r1}), (std::set<std::string>{"AAAA", "BBBB"}));
    EXPECT_EQ(r.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07);
    EXPECT_TRUE(r.stations[0].pinned_rpb_targets.empty());
    EXPECT_NE(rootTargetOf(*bed.ctx, 1), nullptr);
    ASSERT_EQ(obs.roots.size(), 1u);
    EXPECT_EQ(obs.roots[0].outcome, ChainRootOutcome::Pinned);
    EXPECT_TRUE(obs.roots[0].split);
    EXPECT_EQ(obs.roots[0].old_root, "AAAA");
    EXPECT_EQ(obs.roots[0].new_root, "BBBB");
    EXPECT_EQ(obs.roots[0].target_m, 0.07);
    for (const auto& [sta, sat, target] : std::vector<std::tuple<int, std::string, double>>{
             {1, "G02", 3.0 * lam}, {2, "G02", -2.0 * lam}, {2, "G03", 4.0 * lam}}) {
        const ChainEdgeObs* o = keptEdge(obs, sta, sat);
        ASSERT_TRUE(o) << sta << " " << sat;
        EXPECT_TRUE(o->row_armed && o->known) << sta << " " << sat;
        EXPECT_EQ(o->target_m, target) << sta << " " << sat;
        EXPECT_EQ(o->step_m, 0.0) << sta << " " << sat;
        EXPECT_FALSE(o->absorbed || o->merge_released) << sta << " " << sat;
    }
    EXPECT_TRUE(r.events.phase_datum.eq34_reref.empty());
    EXPECT_TRUE(obs.releases.empty());
    EXPECT_TRUE(hasCarry(*bed.ctx, 1, "G02"));
    EXPECT_TRUE(hasCarry(*bed.ctx, 2, "G03"));
    EXPECT_TRUE(hasRpbCarry(*bed.ctx, 2));
    const auto c = mergeCounters(*bed.ctx);
    EXPECT_EQ(c[kSplitPinned], 1);
    EXPECT_EQ(c[kSplitNoCarry] + c[kMgReleased] + c[kMgArcs] + c[kMgRpb] + c[kMgDeclared], 0);
    EXPECT_EQ(rootCounters(*bed.ctx)[kRootNotKeeper], 0);
    EXPECT_EQ(rootCounters(*bed.ctx)[kRootKeptEdges], 2);
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
    // The memory says which tree each vertex is in now.
    const TreeRoots mem = treeRootsOf(*bed.ctx);
    EXPECT_EQ(mem.sats.at("G01_L1C"), "AAAA");
    EXPECT_EQ(mem.sats.at("G02_L1C"), "BBBB");
    EXPECT_EQ(mem.rx.at({1, "G|L1C"}), "BBBB");
    EXPECT_EQ(mem.rx.at({3, "G|L1C"}), "AAAA");
    // The next election: the root stays a root at the same target, and nothing moves.
    const ChainRun next = bed.elect(arcsChainEpoch(4, mgApart()));
    EXPECT_EQ(next.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07);
    ASSERT_TRUE(next.events.phase_datum.chain);
    EXPECT_TRUE(next.events.phase_datum.chain->roots.empty());
    EXPECT_TRUE(next.events.phase_datum.eq34_reref.empty());
    EXPECT_EQ(mergeCounters(*bed.ctx)[kSplitPinned], 1);
}

// A split piece whose new root has no carried bias inside the horizon runs the as-built rule: an unknown step of the
// piece, counted.  A carry with a stash older than the horizon counts the same.
TEST(NetworkArcGraphOracle, MergeSplitRowLeavesASplitPieceWithNoCarriedBiasAsBuilt) {
    LogManager lm;
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    for (int stale = 0; stale < 2; ++stale) {
        KeptBed bed = makeMergeBed(lm, {"kept", "root", "merge_split"}, 8810 + stale, kMgNames);
        ASSERT_TRUE(bed.cfg && bed.ctx);
        prepareMergeWorld(bed, lam);
        const double now_s = 100000.0;
        if (stale) putRpbCarryAt(*bed.ctx, 1, 0.07, now_s - bed.ctx->knobs.pl_max_gap_s - 30.0);
        else net::drop(bed.ctx->entities.stations, StationId{1}, &net::StationState::signals, gpsRpbKey(),
                       &net::StationSignalState::rpb);
        const ChainRun r = bed.elect(arcsChainEpoch(4, mgApart()), {}, now_s);
        ASSERT_TRUE(r.events.phase_datum.chain);
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        EXPECT_TRUE(r.stations[1].pinned_rpb_targets.empty());
        ASSERT_EQ(obs.roots.size(), 1u);
        EXPECT_EQ(obs.roots[0].outcome, ChainRootOutcome::NoCarry);
        EXPECT_TRUE(obs.roots[0].split);
        const auto c = mergeCounters(*bed.ctx);
        EXPECT_EQ(c[kSplitPinned], 0);
        EXPECT_EQ(c[kSplitNoCarry], 1);
        EXPECT_TRUE(r.events.phase_datum.eq34_reref.count({"G02", "L1C"}));
        EXPECT_TRUE(r.events.phase_datum.eq34_reref.count({"G03", "L1C"}));
    }
}

// A tree edge joins the two trees through a receiver that had a parent: the rehost row does not take it.  The receiver
// and its subtree are the moved side, the reversed edges and the same-direction edge inside it keep their targets, the
// pin keeps the rounded carry, every carry touching the moved side is erased, the old root's target is forgotten and
// the moved keys are declared.  The left side does not move.
TEST(NetworkArcGraphOracle, MergeSplitRowReleasesTheEdgeThatJoinsTwoTreesAndTheAbsorbedSideKeepsItsIntegers) {
    LogManager lm;
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeMergeBed(lm, {"kept", "rehost", "root", "merge_split"}, 8820, kMgNames);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    prepareMergeWorld(bed, lam);
    bed.elect(arcsChainEpoch(4, mgApart()));
    putStaleCarry(*bed.ctx, 2, "G01", "L1C", 7.3 * lam);    // the new edge's arc
    putStaleCarry(*bed.ctx, 2, "G04", "L1C", 1.2 * lam);    // a chord of the moved side to a satellite outside, absent
    putStaleCarry(*bed.ctx, 3, "G01", "L1C", 2.2 * lam);    // a carry outside the moved side
    const ChainRun r = bed.elect(arcsChainEpoch(4, arcsPlus(mgApart(), {{2, "G01"}})));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    ASSERT_EQ(obs.comps.size(), 1u);
    EXPECT_EQ(obs.comps[0].r1, "AAAA");
    const ChainEdgeObs* join = keptEdge(obs, 2, "G01");
    ASSERT_TRUE(join);
    EXPECT_EQ(join->child, "R:2");
    EXPECT_TRUE(join->merge_released && join->row_armed);
    EXPECT_FALSE(join->known || join->absorbed || join->slip_released);
    EXPECT_NEAR(join->target_m, 7.0 * lam, 1e-12);
    EXPECT_EQ(join->merge_from, "BBBB");
    EXPECT_EQ(join->merge_into, "AAAA");
    EXPECT_TRUE(std::isnan(join->step_m));
    for (const auto& [sta, sat, target, flipped] : std::vector<std::tuple<int, std::string, double, bool>>{
             {2, "G02", -2.0 * lam, true}, {1, "G02", 3.0 * lam, true}, {2, "G03", 4.0 * lam, false}}) {
        const ChainEdgeObs* o = keptEdge(obs, sta, sat);
        ASSERT_TRUE(o) << sta << " " << sat;
        EXPECT_TRUE(o->absorbed && o->row_armed && o->known) << sta << " " << sat;
        EXPECT_FALSE(o->merge_released) << sta << " " << sat;
        EXPECT_EQ(o->incumbent_flipped, flipped) << sta << " " << sat;
        EXPECT_EQ(o->target_m, target) << sta << " " << sat;
        EXPECT_TRUE(std::isnan(o->step_m)) << sta << " " << sat;    // inside the moved side
    }
    ASSERT_EQ(obs.releases.size(), 1u);
    const ChainReleaseObs& rel = obs.releases[0];
    EXPECT_EQ(rel.row, ChainReleaseRow::Merge);
    EXPECT_EQ(rel.vertex, "R:2");
    EXPECT_EQ(rel.station, 2);
    EXPECT_EQ(rel.sat, "G01");
    EXPECT_EQ(std::set<std::string>(rel.sats.begin(), rel.sats.end()), (std::set<std::string>{"G02", "G03"}));
    EXPECT_EQ(std::set<int>(rel.stations.begin(), rel.stations.end()), (std::set<int>{1, 2}));
    EXPECT_EQ(r.events.phase_datum.eq34_reref,
              (std::set<std::pair<std::string, std::string>>{{"G02", "L1C"}, {"G03", "L1C"}}));
    EXPECT_FALSE(hasCarry(*bed.ctx, 1, "G02"));
    EXPECT_FALSE(hasCarry(*bed.ctx, 2, "G03"));
    EXPECT_FALSE(hasCarry(*bed.ctx, 2, "G01"));
    EXPECT_FALSE(hasCarry(*bed.ctx, 2, "G04"));
    EXPECT_FALSE(hasRpbCarry(*bed.ctx, 1));
    EXPECT_FALSE(hasRpbCarry(*bed.ctx, 2));
    EXPECT_TRUE(hasCarry(*bed.ctx, 3, "G04"));
    EXPECT_TRUE(hasCarry(*bed.ctx, 3, "G01"));
    EXPECT_TRUE(hasRpbCarry(*bed.ctx, 3));
    EXPECT_TRUE(rootMemory(*bed.ctx).empty());
    EXPECT_TRUE(r.stations[1].pinned_rpb_keys.empty());
    const auto c = mergeCounters(*bed.ctx);
    EXPECT_EQ(c[kMgReleased], 1);
    EXPECT_EQ(c[kMgAbsorbedHeld], 3);
    EXPECT_EQ(c[kMgWithState], 1);
    EXPECT_EQ(c[kMgRpb], 2);
    EXPECT_EQ(c[kMgDeclared], 2);
    EXPECT_EQ(c[kMgPb], 1);
    EXPECT_EQ(c[kMgArcs], 4);
    EXPECT_EQ(c[kMgZero] + c[kMgWhole] + c[kMgFrac] + c[kMgUnknown], 1);
    EXPECT_EQ(rhCounters(*bed.ctx)[kRhReleased], 0);    // the rehost row did not take it
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
    // The next election holds one tree: nothing is released.
    const ChainRun next = bed.elect(arcsChainEpoch(4, arcsPlus(mgApart(), {{2, "G01"}})));
    ASSERT_TRUE(next.events.phase_datum.chain);
    EXPECT_TRUE(next.events.phase_datum.chain->releases.empty());
    const ChainEdgeObs* held = keptEdge(*next.events.phase_datum.chain, 2, "G01");
    ASSERT_TRUE(held);
    EXPECT_NEAR(held->target_m, 7.0 * lam, 1e-12);
    EXPECT_TRUE(held->known && !held->merge_released);
}

// The other kinds of edge that join two trees: the child is the other tree's old root (it had no parent), and the child
// is a satellite.  Each is released, with its side.
TEST(NetworkArcGraphOracle, MergeSplitRowReleasesAnEdgeWhoseChildIsTheOldRootOrASatellite) {
    LogManager lm;
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    {
        KeptBed bed = makeMergeBed(lm, {"kept", "rehost", "root", "merge_split"}, 8830, kMgNames);
        ASSERT_TRUE(bed.cfg && bed.ctx);
        prepareMergeWorld(bed, lam);
        bed.elect(arcsChainEpoch(4, mgApart()));
        const ChainRun r = bed.elect(arcsChainEpoch(4, arcsPlus(mgApart(), {{1, "G04"}})));   // B, the old root, sees G04
        ASSERT_TRUE(r.events.phase_datum.chain);
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const ChainEdgeObs* join = keptEdge(obs, 1, "G04");
        ASSERT_TRUE(join);
        EXPECT_EQ(join->child, "R:1");
        EXPECT_FALSE(join->had_parent);
        EXPECT_TRUE(join->merge_released && !join->known);
        EXPECT_EQ(join->merge_from, "BBBB");
        ASSERT_EQ(obs.releases.size(), 1u);
        EXPECT_EQ(obs.releases[0].vertex, "R:1");
        EXPECT_EQ(std::set<int>(obs.releases[0].stations.begin(), obs.releases[0].stations.end()), (std::set<int>{1, 2}));
        EXPECT_FALSE(hasRpbCarry(*bed.ctx, 1));
    }
    {
        KeptBed bed = makeMergeBed(lm, {"kept", "rehost", "root", "merge_split"}, 8831, kMgNames);
        ASSERT_TRUE(bed.cfg && bed.ctx);
        prepareMergeWorld(bed, lam);
        bed.elect(arcsChainEpoch(4, mgApart()));
        const ChainRun r = bed.elect(arcsChainEpoch(4, arcsPlus(mgApart(), {{3, "G02"}})));   // D sees G02
        ASSERT_TRUE(r.events.phase_datum.chain);
        const ChainEpochObs& obs = *r.events.phase_datum.chain;
        const ChainEdgeObs* join = keptEdge(obs, 3, "G02");
        ASSERT_TRUE(join);
        EXPECT_EQ(join->child, "S:G02");
        EXPECT_TRUE(join->merge_released && !join->known);
        EXPECT_EQ(join->merge_into, "AAAA");
        ASSERT_EQ(obs.releases.size(), 1u);
        EXPECT_EQ(obs.releases[0].vertex, "S:G02");
        EXPECT_EQ(std::set<std::string>(obs.releases[0].sats.begin(), obs.releases[0].sats.end()),
                  (std::set<std::string>{"G02", "G03"}));
        EXPECT_EQ(std::set<int>(obs.releases[0].stations.begin(), obs.releases[0].stations.end()), (std::set<int>{1, 2}));
        EXPECT_FALSE(hasCarry(*bed.ctx, 1, "G02"));
        EXPECT_TRUE(hasRpbCarry(*bed.ctx, 3));
    }
}

// The bridge itself returns: its memory survived the split through the extend-only merge-back, so the arc reads as an
// incumbent of the receiver and the kept row would hold it.  It joins two trees all the same, so the row releases it.
TEST(NetworkArcGraphOracle, MergeSplitRowTakesARetainedBridgeBeforeTheKeptRow) {
    LogManager lm;
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeMergeBed(lm, {"kept", "rehost", "root", "merge_split"}, 8840, kMgNames, false, /*extend_only=*/true);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    prepareMergeWorld(bed, lam);
    putPrevTarget(*bed.ctx, 1, "G01", "L1C", 9.0 * lam);
    putStaleCarry(*bed.ctx, 1, "G01", "L1C", 9.2 * lam);    // keeps the bridge's memory alive
    bed.elect(arcsChainEpoch(4, mgApart()));
    const std::string* parent = net::get(bed.ctx->entities.stations, StationId{1}, &net::StationState::signals,
                                         std::string("G|L1C"), &net::StationSignalState::eq34_rx_parent);
    ASSERT_TRUE(parent);
    EXPECT_EQ(*parent, "G01");
    const ChainRun r = bed.elect(arcsChainEpoch(4, mgWhole()));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* join = keptEdge(obs, 1, "G01");
    ASSERT_TRUE(join);
    EXPECT_TRUE(join->incumbent_same);
    EXPECT_TRUE(join->merge_released && !join->known);
    ASSERT_EQ(obs.releases.size(), 1u);
    EXPECT_EQ(obs.releases[0].row, ChainReleaseRow::Merge);
    ChainFrameCounters sink;
    ChainFrameMemory mem;
    mem.have = true;
    const ChainEpochClass cls = chainClassifyEpoch(obs, mem, {}, {}, sink);
    for (const ChainEdgeObs& e : cls.edges)
        if (e.station == 1 && e.sat == "G01") EXPECT_EQ(e.row, ChainEventRow::Merge);
}

// A pair family: the row acts on both bands, a split piece pinned on each at its own carried value and the edge that
// joins the trees released on each.
TEST(NetworkArcGraphOracle, MergeSplitRowOnAPairFamilyActsOnBothBands) {
    LogManager lm;
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeMergeBed(lm, {"kept", "rehost", "root", "merge_split"}, 8850, kMgNames, /*pair=*/true);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    ASSERT_TRUE(bed.ctx->knobs.eq34_pair_family);
    bed.elect(twoBandChainEpoch(4, mgWhole()));
    bed.elect(twoBandChainEpoch(4, mgWhole()));
    const std::string l2 = StateKeys::makeReceiverPhaseBiasKey(systemName(System::GPS), "L2W");
    putRpbCarryAt(*bed.ctx, 1, 0.07);
    LocalCarry lc{};
    lc.value_abs = 0.17;
    lc.var = 1e-4;
    net::put(bed.ctx->entities.stations, StationId{1}, &net::StationState::signals, l2, &net::StationSignalState::rpb) = lc;
    const ChainRun split = bed.elect(twoBandChainEpoch(4, mgApart()));
    EXPECT_EQ(split.stations[1].pinned_rpb_targets.at(gpsRpbKey()), 0.07);
    EXPECT_EQ(split.stations[1].pinned_rpb_targets.at(l2), 0.17);
    EXPECT_EQ(mergeCounters(*bed.ctx)[kSplitPinned], 2);
    EXPECT_TRUE(split.events.phase_datum.eq34_reref.empty());
    const ChainRun r = bed.elect(twoBandChainEpoch(4, arcsPlus(mgApart(), {{2, "G01"}})));
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    ASSERT_EQ(obs.releases.size(), 2u);
    std::set<std::string> released_signals;
    for (const ChainReleaseObs& rel : obs.releases) {
        EXPECT_EQ(rel.row, ChainReleaseRow::Merge);
        EXPECT_EQ(rel.vertex, "R:2");
        released_signals.insert(rel.signal);
    }
    EXPECT_EQ(released_signals, (std::set<std::string>{"L1C", "L2W"}));
    EXPECT_EQ(r.events.phase_datum.eq34_reref,
              (std::set<std::pair<std::string, std::string>>{{"G02", "L1C"}, {"G02", "L2W"}, {"G03", "L1C"}, {"G03", "L2W"}}));
    EXPECT_EQ(mergeCounters(*bed.ctx)[kMgReleased], 2);
    EXPECT_EQ(bed.ctx->counters.eq34_mismatch_epochs, 0);
}

// A vertex in no tree of the last election passes on the old tree above it: a satellite never seen is a birth, not a
// merge, and an edge below it that reaches the other tree is the merge.
TEST(NetworkArcGraphOracle, MergeSplitRowReadsAVertexInNoTreeAsTheTreeAboveIt) {
    LogManager lm;
    const double lam = nominalWavelengthOfDigitM(System::GPS, '1');
    ASSERT_GT(lam, 0.0);
    KeptBed bed = makeMergeBed(lm, {"kept", "rehost", "root", "merge_split"}, 8860, kMgNames);
    ASSERT_TRUE(bed.cfg && bed.ctx);
    prepareMergeWorld(bed, lam);
    bed.elect(arcsChainEpoch(4, mgApart()));
    const ChainRun r = bed.elect(arcsChainEpoch(4, arcsPlus(mgApart(), {{3, "G09"}, {2, "G09"}})));   // G09 is new
    ASSERT_TRUE(r.events.phase_datum.chain);
    const ChainEpochObs& obs = *r.events.phase_datum.chain;
    const ChainEdgeObs* birth = keptEdge(obs, 3, "G09");
    const ChainEdgeObs* join = keptEdge(obs, 2, "G09");
    ASSERT_TRUE(birth && join);
    EXPECT_FALSE(birth->merge_released || birth->row_armed);
    EXPECT_EQ(join->child, "R:2");
    EXPECT_TRUE(join->merge_released);
    EXPECT_EQ(join->merge_into, "AAAA");
    EXPECT_EQ(join->merge_from, "BBBB");
    ASSERT_EQ(obs.releases.size(), 1u);
    EXPECT_EQ(obs.releases[0].vertex, "R:2");
    // A vertex that has been out of the trees for one election has no memory either: it is no merge on its return.
    KeptBed bed2 = makeMergeBed(lm, {"kept", "root", "merge_split"}, 8861, kMgNames);
    ASSERT_TRUE(bed2.cfg && bed2.ctx);
    bed2.elect(arcsChainEpoch(4, mgWhole()));
    bed2.elect(arcsChainEpoch(4, ArcList{{0, "G01"}, {0, "G04"}, {3, "G04"}, {1, "G01"}, {1, "G02"}, {2, "G02"}}));   // G03 leaves
    EXPECT_EQ(treeRootsOf(*bed2.ctx).sats.count("G03_L1C"), 0u);
    const ChainRun back = bed2.elect(arcsChainEpoch(4, mgWhole()));
    ASSERT_TRUE(back.events.phase_datum.chain);
    EXPECT_TRUE(back.events.phase_datum.chain->releases.empty());
    EXPECT_EQ(mergeCounters(*bed2.ctx)[kMgReleased], 0);
}

// With the entry absent the row leaves no trace, whatever else is armed: no tally, no memory, no merge release, no
// absorbed edge and every split piece left as built.
TEST(NetworkArcGraphOracle, MergeSplitRowAbsentLeavesNoTraceWithTheOtherRowsArmed) {
    std::mt19937 rng(20261113u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_merge_absent", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_multi = 0, n_not_keeper = 0;
    for (int lineage = 0; lineage < 3; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        kn.slip_aware  = false;
        kn.rows = {"kept", "returning", "rehost", "root", "slip"};
        ChainWorld w = randomChainWorld(rng);
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 10010 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_FALSE(ctx.knobs.eq34_row_merge_split);
        const AnchorHygiene hyg_shape{};
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, hyg_shape);
            perturbChainCarry(rng, w, e, ctx, ctx);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet);
            ASSERT_TRUE(r.events.phase_datum.chain);
            const ChainEpochObs& obs = *r.events.phase_datum.chain;
            for (const ChainReleaseObs& rel : obs.releases) ASSERT_NE(rel.row, ChainReleaseRow::Merge);
            for (const ChainEdgeObs& o : obs.edges) ASSERT_FALSE(o.merge_released || o.absorbed);
            for (const ChainRootObs& ro : obs.roots)
                if (ro.outcome == ChainRootOutcome::NotKeeper) ++n_not_keeper;
            if (obs.comps.size() > 1) ++n_multi;
            ++n_epochs;
        }
        expectNoMergeTrace(ctx, "lineage " + std::to_string(lineage));
    }
    EXPECT_GT(n_multi, 10);
    std::cout << "[ NetworkArcGraphOracle ] merge and split row absent: " << n_epochs << " epochs, " << n_multi
              << " with several components, " << n_not_keeper << " split pieces left as built\n";
}

// The rule restated from the memory before each election: along each band's trees, in attachment order, an edge is
// released exactly when its child's old tree differs from the old tree its parent's side carries; an edge with both
// ends in one old tree that the datum receiver does not continue is marked inside the absorbed side and, held, keeps
// its target; the moved sides, the keys, the erased carries and the tallies follow, and the memory is replaced wholesale.
TEST(NetworkArcGraphOracle, MergeSplitRowReleasesExactlyTheEdgesThatJoinOldTreesAndEverythingTouchingTheirSides) {
    std::mt19937 rng(20261114u);
    LogManager lm;
    const auto quiet = std::make_shared<spdlog::logger>("ird4_merge_identity", spdlog::sinks_init_list{});
    long long n_epochs = 0, n_edges = 0, n_released = 0, n_absorbed = 0, n_absorbed_held = 0, n_inherited = 0;
    long long n_arcs_erased = 0, n_keys = 0, n_nested = 0;
    for (int lineage = 0; lineage < 8; ++lineage) {
        ChainKnobs kn = drawChainKnobs(rng);
        kn.trace_chain = true;
        kn.slip_aware  = false;
        const bool with_kept = lineage % 2 == 0;
        const bool with_ret  = lineage % 4 < 2;
        const bool with_rh   = lineage % 4 != 3;
        kn.rows = {};
        if (with_kept) kn.rows.push_back("kept");
        if (with_ret)  kn.rows.push_back("returning");
        if (with_rh)   kn.rows.push_back("rehost");
        kn.rows.push_back("root");
        kn.rows.push_back("merge_split");
        const bool pair = lineage >= 4;
        kn.family = pair ? "pair" : "signal";
        const ChainBands mode = pair ? ChainBands::BandOnly : ChainBands::Mixed;
        ChainWorld w = randomChainWorld(rng, mode);
        const std::unique_ptr<GnssConfig> cfg = loadChainConfig(lm, kn, 10020 + lineage);
        ASSERT_TRUE(cfg) << "lineage " << lineage;
        NetworkRunContext ctx(*cfg, cfg->getNetworkConfig());
        ctx.entities.names.assign(w.names);
        ASSERT_TRUE(ctx.knobs.eq34_row_merge_split);
        ASSERT_EQ(ctx.knobs.eq34_pair_family, pair);
        const AnchorHygiene no_hygiene{};
        for (int ep = 0; ep < 40; ++ep) {
            ChainEpoch e = nextChainEpoch(rng, w, no_hygiene, mode);
            finishPairEpoch(e);
            perturbChainCarry(rng, w, e, ctx, ctx);
            perturbChainLedger(rng, e, ctx, ep);
            const TreeRoots before = treeRootsOf(ctx);
            const auto mg0 = mergeCounters(ctx);
            const ChainRun r = runLiveChainElection(ctx, *cfg, w, e, quiet);
            const std::string at = "lineage " + std::to_string(lineage) + " epoch " + std::to_string(ep);
            ASSERT_TRUE(r.events.phase_datum.chain) << at;
            const ChainEpochObs& obs = *r.events.phase_datum.chain;
            // The old tree each vertex carries, by (group, vertex key); the roots of each band's trees first.
            std::map<std::pair<std::string, std::string>, std::string> carries;
            std::map<std::pair<std::string, int>, std::string> continued;   // (group, comp) -> the root's old tree
            TreeRoots want_after;
            const auto oldOfRx = [&](int sta, const std::string& group) {
                const auto it = before.rx.find({sta, group});
                return it == before.rx.end() ? std::string() : it->second;
            };
            for (const ChainComponentObs& k : obs.comps) {
                const std::string old = oldOfRx(k.r1_station, k.group);
                carries[{k.group, "R:" + std::to_string(k.r1_station)}] = old;
                continued[{k.group, k.comp}] = old;
                want_after.rx[{k.r1_station, k.group}] = k.r1;
            }
            long long want_released = 0, want_declared = 0;
            std::map<std::pair<std::string, std::string>, std::size_t> side;   // (group, vertex key) -> the release it lies in
            std::map<std::pair<std::string, std::string>, std::size_t> release_at;
            for (std::size_t k = 0; k < obs.releases.size(); ++k) release_at[{obs.releases[k].group, obs.releases[k].vertex}] = k;
            std::vector<std::set<std::string>> want_sats(obs.releases.size());
            std::vector<std::set<int>> want_rx(obs.releases.size());
            for (const ChainEdgeObs& o : obs.edges) {
                ++n_edges;
                const std::string amb = StateKeys::makeAmbiguityKey(o.sat, o.signal);
                std::string old;
                if (o.sat_is_child) {
                    const auto it = before.sats.find(amb);
                    if (it != before.sats.end()) old = it->second;
                    want_after.sats[amb] = o.r1;
                } else {
                    old = oldOfRx(o.station, o.group);
                    want_after.rx[{o.station, o.group}] = o.r1;
                }
                ASSERT_TRUE(carries.count({o.group, o.parent})) << at << " " << o.group << " " << o.parent;
                const std::string above = carries.at({o.group, o.parent});
                carries[{o.group, o.child}] = old.empty() ? above : old;
                if (old.empty() && !above.empty()) ++n_inherited;
                const bool joins = !old.empty() && !above.empty() && old != above;
                const std::string& root_old = continued.at({o.group, o.comp});
                const bool absorbed = !old.empty() && !above.empty() && old == above && !root_old.empty() && old != root_old;
                ASSERT_EQ(o.merge_released, joins) << at << " " << o.group << " " << o.station_name << " " << o.sat;
                ASSERT_EQ(o.absorbed, absorbed) << at << " " << o.group << " " << o.station_name << " " << o.sat;
                if (joins) {
                    ++want_released;
                    ASSERT_EQ(o.merge_from, old) << at;
                    ASSERT_EQ(o.merge_into, above) << at;
                    ASSERT_TRUE(o.row_armed && !o.known) << at;
                    ASSERT_EQ(o.pinmove_m, 0.0) << at;
                    ASSERT_TRUE(release_at.count({o.group, o.child})) << at;
                    ASSERT_EQ(obs.releases[release_at.at({o.group, o.child})].row, ChainReleaseRow::Merge) << at;
                }
                if (absorbed) {
                    ++n_absorbed;
                    if (o.row_armed && o.known) {   // the kept row held it
                        ++n_absorbed_held;
                        ASSERT_TRUE(with_kept) << at;
                        ASSERT_EQ(o.target_m, o.prev_target_m) << at;
                        ASSERT_EQ(o.pinmove_m, 0.0) << at;
                    }
                }
                // The moved side: the nearest released vertex above, the child's own edge first.
                const auto own = release_at.find({o.group, o.child});
                const auto up = side.find({o.group, o.parent});
                std::optional<std::size_t> in_side;
                if (own != release_at.end()) in_side = own->second;
                else if (up != side.end()) in_side = up->second;
                if (own != release_at.end() && up != side.end()) ++n_nested;
                if (in_side) {
                    side[{o.group, o.child}] = *in_side;
                    if (o.sat_is_child) want_sats[*in_side].insert(o.sat);
                    else want_rx[*in_side].insert(o.station);
                    ASSERT_TRUE(std::isnan(o.step_m)) << at;
                }
            }
            for (std::size_t k = 0; k < obs.releases.size(); ++k) {
                const ChainReleaseObs& rel = obs.releases[k];
                ASSERT_EQ(std::set<std::string>(rel.sats.begin(), rel.sats.end()), want_sats[k]) << at;
                ASSERT_EQ(std::set<int>(rel.stations.begin(), rel.stations.end()), want_rx[k]) << at;
                if (rel.row == ChainReleaseRow::Merge) {
                    want_declared += static_cast<long long>(want_sats[k].size());
                    n_keys += static_cast<long long>(want_sats[k].size());
                }
                for (const std::string& sat : rel.sats)
                    ASSERT_TRUE(r.events.phase_datum.eq34_reref.count({sat, rel.signal})) << at;
                // No carry touches the moved side, at any station, present or absent.
                net::forEach(ctx.entities.arcs, &net::ArcState::amb, [&](const ArcId& id, const LocalCarry&) {
                    const std::string sig = net::signalKey(id.signal);
                    if (sig != rel.signal || net::satKey(id.sat)[0] != rel.sat[0]) return;
                    ASSERT_FALSE(want_sats[k].count(net::satKey(id.sat))) << at << " " << net::satKey(id.sat);
                    ASSERT_FALSE(want_rx[k].count(id.station.index)) << at << " " << id.station.index;
                });
                const std::string rpb_key = rpbKeyOfGroup(rel.group);
                for (int sta : want_rx[k])
                    ASSERT_EQ(net::get(ctx.entities.stations, StationId{sta}, &net::StationState::signals, rpb_key,
                                       &net::StationSignalState::rpb), nullptr) << at;
                if (rel.row == ChainReleaseRow::Merge) n_arcs_erased += rel.arcs;
            }
            // The memory is replaced wholesale by this election's trees.
            const TreeRoots after = treeRootsOf(ctx);
            ASSERT_EQ(after.sats, want_after.sats) << at;
            ASSERT_EQ(after.rx, want_after.rx) << at;
            // The tallies.
            const auto mg1 = mergeCounters(ctx);
            ASSERT_EQ(mg1[kMgReleased] - mg0[kMgReleased], want_released) << at;
            ASSERT_EQ(mg1[kMgDeclared] - mg0[kMgDeclared], want_declared) << at;
            ASSERT_EQ((mg1[kMgZero] + mg1[kMgWhole] + mg1[kMgFrac] + mg1[kMgUnknown])
                          - (mg0[kMgZero] + mg0[kMgWhole] + mg0[kMgFrac] + mg0[kMgUnknown]), want_released) << at;
            ASSERT_EQ(ctx.counters.eq34_mismatch_epochs, 0) << at;
            n_released += want_released;
            ++n_epochs;
        }
    }
    std::cout << "[ NetworkArcGraphOracle ] merge and split row: " << n_epochs << " epochs, " << n_edges << " tree edges, "
              << n_released << " edges joining two old trees released, " << n_absorbed << " edges inside an absorbed side ("
              << n_absorbed_held << " held at their targets), " << n_inherited << " vertices in no old tree passing on the "
              << "one above, " << n_nested << " releases nested in another, " << n_arcs_erased << " carries erased and "
              << n_keys << " keys declared\n";
    EXPECT_GT(n_released, 20);
    EXPECT_GT(n_absorbed, 15);
    EXPECT_GT(n_absorbed_held, 10);
    EXPECT_GT(n_inherited, 100);
    EXPECT_GT(n_keys, 20);
}

}  // namespace
}  // namespace GnssProcessor
