/**
 * @file ChainFrame.cpp
 * @brief The frame observatory of the eq34 chain datum (see the header).
 */

#include "network/solve/ChainFrame.hpp"
#include "network/solve/ChainChordTable.hpp"  // the chord rows, their floats and lattice integers, chainWavelengthM

#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "filter/IlsCore.hpp"               // ils::ilsFixDecorrelatedPartial
#include "filter/StateKeySchema.hpp"        // StateKeys::makeAmbiguityKey
#include "network/ar/RingFix.hpp"           // RingFixChordFloats, ringFixChordFloatsRecall (the chord table's reuse)
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/solve/Estimator.hpp"
#include "network/state/CarrySites.hpp"     // the chain shift's per-site moved tallies
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"         // SyncedEpoch

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <set>

namespace GnssProcessor {

// ---- The chain-event table ----------------------------------------------------------------------

const std::array<ChainEventSpec, kChainEventRowCount> kChainEventSpec = {{
    {ChainEventRow::Kept, "Kept", "kept", "kept",
     "keyed on parent identity; a flip takes target minus a stale carry",
     "arc identity plus life stamp; target frozen; no prune fallback to 0",
     ChainStep::Zero, ChainCarry::Keep, ChainWire::None, true},
    {ChainEventRow::Birth, "Birth", "", "",
     "0, or lambda round(float) under seed-round",
     "unchanged (seed-round by decision D-S)",
     ChainStep::New, ChainCarry::Keep, ChainWire::NewKey, false},
    {ChainEventRow::Returning, "Returning", "returning", "returning",
     "baseline 0: pinmove lambda round(carry), marked known",
     "certified from its own previous carries; else cut release and treated as a birth",
     ChainStep::ZeroOrCutRelease, ChainCarry::KeepOrCutRelease, ChainWire::NoneOrDeclareMoved, true},
    {ChainEventRow::RehostCertified, "RehostCertified", "rehost", "rehost",
     "pinmove = target minus carry (a fraction)",
     "the chord's integer from the previous chord table, jointly certified; no shift",
     ChainStep::Zero, ChainCarry::Keep, ChainWire::None, false, true},
    {ChainEventRow::RehostUncertified, "RehostUncertified", "rehost", "rehost",
     "pinmove = target minus carry (a fraction)",
     "rounded integer target, cut release, declaration",
     ChainStep::CutRelease, ChainCarry::CutRelease, ChainWire::DeclareMoved, true},
    {ChainEventRow::RootHandover, "RootHandover", "root", "root_handover",
     "unknown step: the component's carries erased",
     "the new root's receiver phase bias pinned at its carried value",
     ChainStep::Zero, ChainCarry::Keep, ChainWire::None, true},
    {ChainEventRow::TreeEdgeSlip, "TreeEdgeSlip", "slip", "slip_deseat",
     "read from carry_slipped_ambs (empty on the float vehicle): the slipped edge stays",
     "read the free-epoch latch with its cause bits, de-seat at the slip epoch, re-host from previous values",
     ChainStep::ZeroOrCutRelease, ChainCarry::ReleaseArc, ChainWire::NoneOrDeclareMoved, true},
    {ChainEventRow::Merge, "Merge", "merge_split", "merge",
     "none",
     "cut release of the absorbed side",
     ChainStep::CutRelease, ChainCarry::CutRelease, ChainWire::ComponentChange, true},
    {ChainEventRow::Split, "Split", "merge_split", "split",
     "none",
     "the split-off root pinned at its carried receiver phase bias; the component change declared",
     ChainStep::Zero, ChainCarry::Keep, ChainWire::ComponentChange, true},
}};

const ChainEventSpec& chainEventSpec(ChainEventRow r) {
    return kChainEventSpec[static_cast<std::size_t>(r)];
}

std::vector<std::string> chainEventRowEntries() {
    std::vector<std::string> entries;
    for (const ChainEventSpec& s : kChainEventSpec) {
        const std::string entry = s.rows_entry;
        if (!entry.empty() && std::find(entries.begin(), entries.end(), entry) == entries.end())
            entries.push_back(entry);
    }
    return entries;
}

bool chainEventRowEntryBuilt(const std::string& entry) {
    bool any_built = false;
    for (const ChainEventSpec& s : kChainEventSpec) {
        if (entry != s.rows_entry) continue;
        if (!s.built && !s.held) return false;
        if (s.built) any_built = true;
    }
    return any_built;
}

bool chainEventRowArmed(const NetworkKnobs& k, ChainEventRow r) {
    switch (r) {
        case ChainEventRow::Kept:      return k.eq34_row_kept;
        case ChainEventRow::Returning: return k.eq34_row_returning;
        case ChainEventRow::RehostCertified:
        case ChainEventRow::RehostUncertified: return k.eq34_row_rehost;
        case ChainEventRow::RootHandover: return k.eq34_row_root;
        case ChainEventRow::TreeEdgeSlip: return k.eq34_row_slip;
        case ChainEventRow::Merge:
        case ChainEventRow::Split:     return k.eq34_row_merge_split;
        default:                       return false;   // the birth row has no integer rule of its own
    }
}

double chainKeptAsBuiltStep(const ChainEdgeObs& e, const double* remembered) {
    if (!e.legacy_known) return std::numeric_limits<double>::quiet_NaN();
    if (e.incumbent_flipped || remembered == nullptr) return e.legacy_pinmove_m;
    return e.legacy_target_m - *remembered;
}

bool chainKeptEdgeMoved(const ChainEdgeObs& e, const double* remembered) {
    if (!e.row_armed) return false;
    if (e.incumbent_flipped || !e.legacy_known) return true;
    return chainKeptAsBuiltStep(e, remembered) != 0.0;
}

const char* chainStepName(ChainStep s) {
    switch (s) {
        case ChainStep::Zero:             return "Zero";
        case ChainStep::New:              return "New";
        case ChainStep::ZeroOrCutRelease: return "ZeroOrCutRelease";
        case ChainStep::CutRelease:       return "CutRelease";
    }
    return "?";
}

const char* chainCarryName(ChainCarry c) {
    switch (c) {
        case ChainCarry::Keep:             return "Keep";
        case ChainCarry::KeepOrCutRelease: return "KeepOrCutRelease";
        case ChainCarry::CutRelease:       return "CutRelease";
        case ChainCarry::ReleaseArc:       return "ReleaseArc";
    }
    return "?";
}

const char* chainWireName(ChainWire w) {
    switch (w) {
        case ChainWire::None:               return "None";
        case ChainWire::NewKey:             return "NewKey";
        case ChainWire::NoneOrDeclareMoved: return "NoneOrDeclareMoved";
        case ChainWire::DeclareMoved:       return "DeclareMoved";
        case ChainWire::ComponentChange:    return "ComponentChange";
    }
    return "?";
}

const char* chainLegacyCauseName(ChainLegacyCause c) {
    switch (c) {
        case ChainLegacyCause::SameEdge:      return "same_edge";
        case ChainLegacyCause::FirstSighting: return "first_sighting";
        case ChainLegacyCause::RehostCarry:   return "rehost_carry";
        case ChainLegacyCause::RehostFramed:  return "rehost_framed";
        case ChainLegacyCause::RehostCold:    return "rehost_cold";
        case ChainLegacyCause::SeedDeferred:  return "seed_deferred";
        case ChainLegacyCause::SeedStep:      return "seed_step";
        case ChainLegacyCause::RootHandover:  return "root_handover";
    }
    return "?";
}

const char* chainReleaseRowName(ChainReleaseRow r) {
    switch (r) {
        case ChainReleaseRow::Returning: return "returning";
        case ChainReleaseRow::Rehost:    return "rehost";
        case ChainReleaseRow::Slip:      return "slip";
        case ChainReleaseRow::Merge:     return "merge";
    }
    return "?";
}

const char* chainRootOutcomeName(ChainRootOutcome o) {
    switch (o) {
        case ChainRootOutcome::Pinned:     return "pinned";
        case ChainRootOutcome::NotVertex:  return "not_vertex";
        case ChainRootOutcome::NotKeeper:  return "not_keeper";
        case ChainRootOutcome::NoCarry:    return "no_carry";
    }
    return "?";
}

const char* chainCertSourceName(ChainCertSource s) {
    switch (s) {
        case ChainCertSource::None:    return "none";
        case ChainCertSource::Pair:    return "pair";
        case ChainCertSource::Lattice: return "lattice";
    }
    return "?";
}

// ---- The certification of one chord -------------------------------------------------------------

void chainCertifyChord(double f1, double f2, double q11, double q12, double q22,
                       double min_success_rate, double ratio_threshold,
                       double ratio_upper_bound, double max_frac, ChainChordRow& row) {
    row.have_int_1 = row.have_int_2 = false;
    const double s2 = kChainCertSigmaScale * kChainCertSigmaScale;
    Eigen::Vector2d a(f1, f2);
    Eigen::Matrix2d Q;
    Q << s2 * q11, s2 * q12, s2 * q12, s2 * q22;
    if (!(a.allFinite() && Q.allFinite()) || !(Q(0, 0) > 0.0) || !(Q(1, 1) > 0.0)
        || !(Q.determinant() > 0.0))
        return;
    ils::IlsGateConfig gates;
    gates.min_success_rate     = min_success_rate;
    gates.ratio_threshold      = ratio_threshold;
    gates.ratio_upper_bound    = ratio_upper_bound;
    gates.nl_max_per_pair_frac = max_frac;
    const ils::IlsResult r =
        ils::ilsFixDecorrelatedPartial(a, Q, gates, kChainCertDeterminedSigmaCyc);
    for (std::size_t k = 0; k < r.kept.size(); ++k) {
        const long long v = static_cast<long long>(std::llround(r.afix(static_cast<Eigen::Index>(k))));
        if (r.kept[k] == 0) { row.have_int_1 = true; row.int_1 = v; }
        if (r.kept[k] == 1) { row.have_int_2 = true; row.int_2 = v; }
    }
}

namespace {

// ---- Helpers ----------------------------------------------------------------------------------

/// True when x is within 1e-6 of an integer.
bool nearInteger(double x) { return std::isfinite(x) && std::abs(x - std::round(x)) <= 1e-6; }

/// The CHAIN event names of a cut release (the frame grader reads both).
constexpr const char* kChainCutReleaseEvent   = "cut_release";
constexpr const char* kChainDeclaredKeysEvent = "declared_keys";

/// A blank cell for NaN, else the value with @p digits decimals.
std::string cell(double v, int digits) {
    if (!std::isfinite(v)) return std::string();
    return fmt::format("{:.{}f}", v, digits);
}

/// Appends the text of cell(v, digits) to a trace row, without a temporary string.
void appendCell(fmt::memory_buffer& row, double v, int digits) {
    if (std::isfinite(v)) fmt::format_to(std::back_inserter(row), "{:.{}f}", v, digits);
}

/// Appends an integer cell to a trace row: the text of std::to_string(v) when @p have, nothing otherwise.
template <class Int>
void appendOptionalInt(fmt::memory_buffer& row, bool have, Int v) {
    if (have) fmt::format_to(std::back_inserter(row), "{}", v);
}

/// Writes one formatted trace row to its stream in one call and empties the buffer for the next row.  The trace
/// streams are default std::ofstream objects (no format flags, the classic locale), so "{}" of an integer or a
/// string gives the same text as operator<<, and every number with decimals was already formatted by fmt.
void writeRow(std::ofstream& os, fmt::memory_buffer& row) {
    os.write(row.data(), static_cast<std::streamsize>(row.size()));
    row.clear();
}

/// The printable name of a vertex key (a receiver's station name, a satellite's name; the key itself otherwise).
std::string vertexName(const std::string& key, const std::vector<NetStation>& stations) {
    const std::optional<ChainVertex> v = chainVertexOfKey(key);
    if (!v) return key;
    if (v->is_sat) return v->sat.empty() ? key : v->sat;
    const int i = v->station;
    if (i >= 0 && static_cast<std::size_t>(i) < stations.size()) return stations[static_cast<std::size_t>(i)].name;
    return key;
}

// ---- One epoch's classification ---------------------------------------------------------------

/// The components of one group at the last observed epoch and now, for the component events.
struct GroupChange {
    std::map<int, std::set<int>> prev_of_comp;   ///< Component now -> the previous components of its vertices.
    std::map<int, std::set<int>> comps_of_prev;  ///< Previous component -> the components now holding its vertices.
    std::set<int>                split_pieces;   ///< Components now that split off a previous component.
    std::set<int>                root_changed;   ///< Components now whose root differs from their predecessor's.
    std::map<int, int>           dominant_prev;  ///< Component now -> the previous component holding most of its vertices.
};

GroupChange groupChange(const ChainFrameMemory& mem, const std::string& g,
                        const std::vector<const ChainComponentObs*>& comps) {
    GroupChange c;
    if (!mem.have) return c;
    const auto vit = mem.vertex_comp.find(g);
    if (vit == mem.vertex_comp.end()) return c;
    const std::map<std::string, int>& prev = vit->second;
    for (const ChainComponentObs* k : comps) {
        std::map<int, int> votes;
        auto vote = [&](const std::string& key) {
            const auto p = prev.find(key);
            if (p != prev.end()) {
                c.prev_of_comp[k->comp].insert(p->second);
                c.comps_of_prev[p->second].insert(k->comp);
                ++votes[p->second];
            }
        };
        for (int s : k->stations) vote(chainVertexKey(s));
        for (const std::string& s : k->sats) vote(chainVertexKey(s));
        int best = -1, best_n = 0;
        for (const auto& [pc, n] : votes)
            if (n > best_n) { best = pc; best_n = n; }
        if (best >= 0) c.dominant_prev[k->comp] = best;
    }
    const auto rit = mem.comp_root.find(g);
    for (const auto& [pc, now] : c.comps_of_prev) {
        if (now.size() < 2) continue;
        // The piece that keeps the old root is the continuation; every other piece split off.
        std::string old_root;
        if (rit != mem.comp_root.end()) {
            const auto r = rit->second.find(pc);
            if (r != rit->second.end()) old_root = r->second;
        }
        int keeper = -1;
        for (const ChainComponentObs* k : comps)
            if (now.count(k->comp) && k->r1 == old_root) keeper = k->comp;
        if (keeper < 0) {   // the old root left: the largest piece continues
            std::size_t best = 0;
            for (const ChainComponentObs* k : comps)
                if (now.count(k->comp) && k->stations.size() + k->sats.size() > best) {
                    best = k->stations.size() + k->sats.size();
                    keeper = k->comp;
                }
        }
        for (int piece : now)
            if (piece != keeper) c.split_pieces.insert(piece);
    }
    for (const ChainComponentObs* k : comps) {
        const auto d = c.dominant_prev.find(k->comp);
        if (d == c.dominant_prev.end() || rit == mem.comp_root.end()) continue;
        const auto r = rit->second.find(d->second);
        if (r != rit->second.end() && r->second != k->r1 && !c.split_pieces.count(k->comp))
            c.root_changed.insert(k->comp);
    }
    return c;
}

/// Classify one edge into its table row (the header's rules, in precedence order).
void classifyEdge(ChainEdgeObs& e, const ChainFrameMemory& mem, const GroupChange& change,
                  const std::set<std::pair<int, std::string>>& free_ambs,
                  const std::map<std::pair<int, std::string>, std::uint16_t>& free_cause) {
    const std::pair<int, std::string> amb{e.station, StateKeys::makeAmbiguityKey(e.sat, e.signal)};
    const auto fc = free_cause.find(amb);
    const bool slipped = free_ambs.count(amb) != 0;
    if (fc != free_cause.end()) e.slip_cause = fc->second;

    const std::map<std::string, int>* prev = nullptr;
    if (mem.have) {
        const auto vit = mem.vertex_comp.find(e.group);
        if (vit != mem.vertex_comp.end()) prev = &vit->second;
    }
    auto prevComp = [&](const std::string& key) -> int {
        if (prev == nullptr) return -1;
        const auto p = prev->find(key);
        return p == prev->end() ? -1 : p->second;
    };
    const int cc = prevComp(e.child), pc = prevComp(e.parent);

    if (e.merge_released) {
        e.row = ChainEventRow::Merge;
    } else if (slipped) {
        e.row = ChainEventRow::TreeEdgeSlip;
    } else if (e.incumbent_same || e.incumbent_flipped) {
        e.row = ChainEventRow::Kept;
    } else if (e.had_parent) {
        e.row = ChainEventRow::RehostUncertified;   // certified below when the chord table says so
    } else if (cc >= 0 && pc >= 0 && cc != pc) {
        e.row = ChainEventRow::Merge;
    } else if (cc < 0) {
        bool seen = false;
        if (mem.have) {
            const auto lit = mem.last_seen_s.find(e.group);
            seen = lit != mem.last_seen_s.end() && lit->second.count(e.child) != 0;
        }
        e.returning = seen;
        e.row = seen ? ChainEventRow::Returning : ChainEventRow::Birth;
    } else {
        // Present at the last epoch without a parent edge: it was a root there.
        e.row = ChainEventRow::RootHandover;
    }
    if (e.row == ChainEventRow::Kept && e.root_unknown && !e.absorbed)
        e.row = change.split_pieces.count(e.comp) ? ChainEventRow::Split : ChainEventRow::RootHandover;
}

/// Certify a re-host from the chord table of the last observed epoch.
void certifyRehost(ChainEdgeObs& e, const ChainFrameMemory& mem, ChainFrameCounters& cnt) {
    ++cnt.cf_rehosts;
    const auto it = mem.chords.find({e.station, e.sat, e.signal});
    if (it == mem.chords.end()) {
        ++cnt.cf_cert_missing;
        ++cnt.cf_cert[static_cast<std::size_t>(ChainCertSource::None)];
        return;
    }
    const ChainChordRow& c = it->second.first;
    const int band = it->second.second;
    const bool have_pair = band == 1 ? c.have_int_1 : c.have_int_2;
    const bool have_lat  = band == 1 ? c.have_lat_1 : c.have_lat_2;
    const long long vp = band == 1 ? c.int_1 : c.int_2;
    const long long vl = band == 1 ? c.lat_1 : c.lat_2;
    const double f = band == 1 ? c.float_cyc_1 : c.float_cyc_2;
    e.conflict = have_pair && have_lat && vp != vl;
    if (e.conflict) ++cnt.cf_conflicts;
    if (have_pair && !e.conflict) {
        e.certified   = true;
        e.cert_source = ChainCertSource::Pair;
        e.cert_int    = vp;
        e.row         = ChainEventRow::RehostCertified;
        if (vp != std::llround(f)) ++cnt.cf_wrong_cand;
    }
    ++cnt.cf_cert[static_cast<std::size_t>(e.cert_source)];
}

/// The detail tokens of an edge's CHAIN row (space separated, key=value).
std::string edgeDetail(const ChainEdgeObs& e) {
    return fmt::format("sig={} comp={} row={} cert={} src={} cause={} known={} depth={} "
                       "target_cyc={} r1={}",
                       e.signal, e.comp, chainEventSpec(e.row).name, e.certified ? 1 : 0,
                       chainCertSourceName(e.cert_source), chainLegacyCauseName(e.cause),
                       e.known ? 1 : 0, e.depth,
                       e.lambda_m > 0.0 ? fmt::format("{:.6f}", e.target_m / e.lambda_m) : "",
                       e.r1);
}

}  // namespace

// ---- The classification ---------------------------------------------------------------------------

ChainEpochClass chainClassifyEpoch(const ChainEpochObs& obs, const ChainFrameMemory& mem,
                                   const std::set<std::pair<int, std::string>>& free_ambs,
                                   const std::map<std::pair<int, std::string>, std::uint16_t>& free_cause,
                                   ChainFrameCounters& cnt) {
    ChainEpochClass out;
    out.edges = obs.edges;
    std::map<std::string, std::vector<const ChainComponentObs*>> comps_of;
    for (const ChainComponentObs& k : obs.comps) comps_of[k.group].push_back(&k);
    std::map<std::string, GroupChange> change;
    for (const auto& [g, list] : comps_of) change[g] = groupChange(mem, g, list);

    ++cnt.cf_epochs;
    for (ChainEdgeObs& e : out.edges) {
        classifyEdge(e, mem, change[e.group], free_ambs, free_cause);
        if (e.row == ChainEventRow::RehostUncertified) certifyRehost(e, mem, cnt);
        const std::size_t r = static_cast<std::size_t>(e.row);
        ++cnt.cf_edges;
        ++cnt.cf_rows[r];
        if (e.row_armed) ++cnt.cf_rows_armed[r];
        if (!e.known) ++cnt.cf_rows_unknown[r];
        else if (e.lambda_m > 0.0 && e.pinmove_m != 0.0 && !nearInteger(e.pinmove_m / e.lambda_m))
            ++cnt.cf_rows_frac[r];
        if (e.lambda_m > 0.0 && !nearInteger(e.target_m / e.lambda_m)) ++cnt.cf_nonint_targets;
        if (e.incumbent_flipped) ++cnt.cf_flipped;
        if (e.returning) ++cnt.cf_returning;
    }
    for (const ChainComponentObs& k : obs.comps) {
        const GroupChange& gc = change[k.group];
        ChainComponentEvent ev;
        ev.group = k.group;
        ev.signal = k.signal;
        ev.comp = k.comp;
        ev.r1 = k.r1;
        ev.split = gc.split_pieces.count(k.comp) != 0;
        ev.root_changed = gc.root_changed.count(k.comp) != 0;
        const auto pv = gc.prev_of_comp.find(k.comp);
        if (pv != gc.prev_of_comp.end() && pv->second.size() > 1)
            ev.merged = static_cast<int>(pv->second.size() - 1);
        const auto d = gc.dominant_prev.find(k.comp);
        const auto rit = mem.comp_root.find(k.group);
        if (d != gc.dominant_prev.end() && rit != mem.comp_root.end()) {
            const auto rr = rit->second.find(d->second);
            if (rr != rit->second.end()) ev.old_root = rr->second;
        }
        if (ev.root_changed) ++cnt.cf_root_handovers;
        if (ev.split) ++cnt.cf_splits;
        cnt.cf_merges += ev.merged;
        out.comps.push_back(std::move(ev));
    }
    cnt.cf_soft_pins  += obs.soft_pins;
    cnt.cf_bridges    += obs.bridges;
    cnt.cf_gated_keys += obs.gated_keys;
    for (const ChainReleaseObs& r : obs.releases) {
        ++cnt.cf_cut_releases;
        ++(r.row == ChainReleaseRow::Rehost ? cnt.cf_rh_cut_releases
           : r.row == ChainReleaseRow::Slip   ? cnt.cf_sl_cut_releases
           : r.row == ChainReleaseRow::Merge  ? cnt.cf_mg_cut_releases : cnt.cf_ret_cut_releases);
        (r.row == ChainReleaseRow::Rehost ? cnt.cf_rh_declared_keys
         : r.row == ChainReleaseRow::Slip  ? cnt.cf_sl_declared_keys
         : r.row == ChainReleaseRow::Merge ? cnt.cf_mg_declared_keys : cnt.cf_ret_declared_keys)
            += static_cast<long long>(r.sats.size());
        cnt.cf_cut_arcs += r.arcs;
        cnt.cf_cut_pb += r.pb;
        cnt.cf_cut_rpb += r.rpb;
        cnt.cf_declared_keys += static_cast<long long>(r.sats.size());
    }
    for (const ChainRootObs& r : obs.roots) {
        switch (r.outcome) {
            case ChainRootOutcome::Pinned:
                ++cnt.cf_root_pinned;
                if (r.split) ++cnt.cf_split_pinned;
                continue;
            case ChainRootOutcome::NotVertex: ++cnt.cf_root_not_vertex; break;
            case ChainRootOutcome::NotKeeper: ++cnt.cf_root_not_keeper; break;
            case ChainRootOutcome::NoCarry:
                ++cnt.cf_root_no_carry;
                if (r.split) ++cnt.cf_split_no_carry;
                break;
        }
        ++cnt.cf_root_left;
    }
    cnt.cf_sl_deseats += static_cast<long long>(obs.deseats.size());
    for (const auto& [key, s] : obs.shift_sat) {
        ++cnt.cf_known_shifts;
        const double lam = chainWavelengthM(key.first, key.second);
        if (lam > 0.0 && !nearInteger(s / lam)) ++cnt.cf_frac_shifts;
    }
    for (const auto& [g, list] : comps_of) {
        const int n = static_cast<int>(list.size());
        int& mx = cnt.cf_comp_max[g];
        mx = std::max(mx, n);
        cnt.cf_comp_sum[g] += n;
        ++cnt.cf_comp_epochs[g];
    }
    return out;
}

void chainRememberEpoch(const ChainEpochObs& obs, const ChainEpochClass& cls,
                        std::map<std::tuple<int, std::string, std::string>, std::pair<ChainChordRow, int>> chords,
                        int week, double tow, double now_s, ChainFrameCounters& cnt) {
    const std::shared_ptr<ChainFrameMemory> prev = cnt.chain_frame_memory;   // alive until the end
    const ChainFrameMemory none;
    const ChainFrameMemory& mem = prev ? *prev : none;
    ChainFrameMemory next;
    next.have = true;
    next.week = week;
    next.tow  = tow;
    next.last_seen_s = mem.last_seen_s;
    next.last_parent = mem.last_parent;
    next.chords = std::move(chords);
    for (const ChainComponentObs& k : obs.comps) {
        auto& vc = next.vertex_comp[k.group];
        auto& seen = next.last_seen_s[k.group];
        auto& parent = next.last_parent[k.group];
        for (int s : k.stations) { vc[chainVertexKey(s)] = k.comp; seen[chainVertexKey(s)] = now_s; parent[chainVertexKey(s)].clear(); }
        for (const std::string& s : k.sats) { vc[chainVertexKey(s)] = k.comp; seen[chainVertexKey(s)] = now_s; parent[chainVertexKey(s)].clear(); }
        next.comp_root[k.group][k.comp] = k.r1;
    }
    for (const ChainEdgeObs& e : cls.edges) {
        next.vertex_parent[e.group][e.child] = e.parent;
        next.last_parent[e.group][e.child] = e.parent;   // a root keeps the empty parent set above
    }
    // The as-built target of every edge an event row decided, for the next epoch's rows (empty while no
    // row is armed): the realized target for an edge the returning, rehost, slip or merge row released, the as-built
    // draft for every other.  A release erases the old-frame carry the as-built draft read, so from
    // the next election on the as-built rule reads the carry of the released target; remembering the
    // draft would make the kept row report the release itself as an as-built step one election later.
    std::set<std::tuple<int, std::string, std::string>> released;
    for (const ChainReleaseObs& r : obs.releases) released.insert({r.station, r.sat, r.signal});
    for (const ChainEdgeObs& e : cls.edges) {
        if (!e.row_armed) continue;
        const std::tuple<int, std::string, std::string> arc{e.station, e.sat, e.signal};
        next.kept_as_built_target[arc] = released.count(arc) ? e.target_m : e.legacy_target_m;
    }
    if (mem.have)
        for (const auto& [g, vc] : mem.vertex_comp) {
            const auto nit = next.vertex_comp.find(g);
            for (const auto& [v, k] : vc) {
                (void)k;
                if (nit == next.vertex_comp.end() || !nit->second.count(v)) ++cnt.cf_departed;
            }
        }
    cnt.chain_frame_memory = std::make_shared<ChainFrameMemory>(std::move(next));
}

// ---- The observer ---------------------------------------------------------------------------------

namespace {

/// Writes one CHAIN event row at the epoch's time and counts it (the observer's event rows).
struct ChainEventSink {
    NetworkRunTraces&   traces;   ///< The event trace.
    const GnssTime&     t;        ///< The epoch's time.
    ChainFrameCounters& cnt;      ///< The CHAIN row count.
    /// @brief Writes the row.
    /// @param name The event name. @param sat The satellite column. @param station The station column.
    /// @param stat The statistic. @param action The action. @param detail The detail tokens.
    void operator()(const char* name, const std::string& sat, const std::string& station,
                    std::optional<double> stat, const char* action, const std::string& detail) const {
        traces.emitEvent(t, "CHAIN", name, sat, station, stat, std::nullopt, action, detail);
        ++cnt.cf_events;
    }
};

/// network_chain_edges.csv: one row per classified edge, formatted into one buffer kept across the rows and
/// written in one call per row (the same text as a chain of operator<< calls, field by field).
void chainFrameEdgeTrace(NetworkRunTraces& traces, const GnssTime& t, const std::vector<NetStation>& stations,
                         const std::vector<ChainEdgeObs>& edges) {
    fmt::memory_buffer row;
    for (const ChainEdgeObs& e : edges) {
        fmt::format_to(std::back_inserter(row), "{},{:.3f},{},{},{},{},{},{},{},{},{},{},{:.6f},",
                       t.week, t.tow, e.sys, e.family, e.signal, e.comp, e.r1, e.station_name, e.sat,
                       vertexName(e.child, stations), vertexName(e.parent, stations), e.depth, e.target_m);
        if (e.lambda_m > 0.0) fmt::format_to(std::back_inserter(row), "{:.6f}", e.target_m / e.lambda_m);
        row.push_back(',');
        appendCell(row, e.prev_target_m, 6);
        fmt::format_to(std::back_inserter(row), ",{:.6f},{},{},{},{},{},{},{},{},{}\n",
                       e.pinmove_m, e.known ? 1 : 0, chainLegacyCauseName(e.cause), chainEventSpec(e.row).name,
                       e.row_armed ? 1 : 0, e.certified ? 1 : 0, chainCertSourceName(e.cert_source),
                       e.incumbent_flipped ? 1 : 0, e.returning ? 1 : 0, e.life_stamp);
        writeRow(traces.chain_edges_trace, row);
    }
}

/// A re-host's rows, both edges: the parent edge it left and the one it joined.  An edge the rehost row decided
/// (released, or kept on an integer the ring fix holds) also names the as-built facts the row replaced.
void chainFrameRehostEvents(const ChainEventSink& event, const ChainEdgeObs& e, const ChainEventSpec& spec,
                            const std::string& detail, const std::vector<NetStation>& stations,
                            const NetworkKnobs& knobs, ChainFrameCounters& cnt) {
    std::string rehost_detail = detail;
    if (e.row_armed && chainEventRowArmed(knobs, e.row)) {
        ++cnt.cf_rh_pairs;
        const double asbuilt_cyc = e.lambda_m > 0.0 ? e.legacy_pinmove_m / e.lambda_m : 0.0;
        if (!e.legacy_known)                                   ++cnt.cf_rh_asbuilt_unknown;
        else if (e.legacy_pinmove_m == 0.0)                    ++cnt.cf_rh_asbuilt_zero;
        else if (e.lambda_m > 0.0 && nearInteger(asbuilt_cyc)) ++cnt.cf_rh_asbuilt_whole;
        else                                                   ++cnt.cf_rh_asbuilt_other;
        if (e.row == ChainEventRow::RehostCertified) ++cnt.cf_rh_certified_held;
        rehost_detail += fmt::format(
            " legacy_cause={} legacy_known={} legacy_pinmove_m={:.6f} legacy_target_cyc={}",
            chainLegacyCauseName(e.cause), e.legacy_known ? 1 : 0, e.legacy_pinmove_m,
            e.lambda_m > 0.0 ? fmt::format("{:.6f}", e.legacy_target_m / e.lambda_m) : "");
    }
    const std::string old_parent = vertexName(e.prev_parent, stations);
    if (e.sat_is_child) event(spec.event, e.sat, old_parent, std::nullopt, "leave", rehost_detail);
    else                event(spec.event, old_parent, e.station_name, std::nullopt, "leave", rehost_detail);
    event(spec.event, e.sat, e.station_name, e.pinmove_m, "join", rehost_detail);
}

/// A returning edge's rows: the one join row it always has, or, when the returning row released it, both edges of the
/// event with their identities and the as-built facts the release replaced.
void chainFrameReturningEvents(const ChainEventSink& event, const ChainEdgeObs& e, const ChainEventSpec& spec,
                               const std::string& detail, const ChainFrameMemory& mem,
                               const std::vector<NetStation>& stations, const NetworkKnobs& knobs,
                               ChainFrameCounters& cnt, double now_s) {
    double gap = std::numeric_limits<double>::quiet_NaN();
    std::string prev_parent;
    const auto lit = mem.last_seen_s.find(e.group);
    if (lit != mem.last_seen_s.end()) {
        const auto s = lit->second.find(e.child);
        if (s != lit->second.end()) gap = now_s - s->second;
    }
    const auto pit = mem.vertex_parent.find(e.group);
    if (pit != mem.vertex_parent.end()) {
        const auto p = pit->second.find(e.child);
        if (p != pit->second.end()) prev_parent = vertexName(p->second, stations);
    }
    if (!e.row_armed || !chainEventRowArmed(knobs, ChainEventRow::Returning)) {
        event(spec.event, e.sat, e.station_name, e.pinmove_m, "join",
              detail + fmt::format(" gap_s={} prev={}", cell(gap, 1), prev_parent));
        return;
    }
    // The returning row released the edge: both edges of the event with their
    // identities.  The vertex leaves the parent it had when it was last seen
    // (empty: it was a root, or the memory has no parent for it) and joins the
    // parent of this epoch's edge; the as-built facts the release replaced follow.
    std::string last_parent;
    const auto lpit = mem.last_parent.find(e.group);
    if (lpit != mem.last_parent.end()) {
        const auto p = lpit->second.find(e.child);
        if (p != lpit->second.end()) last_parent = vertexName(p->second, stations);
    }
    ++cnt.cf_ret_pairs;
    const double asbuilt_cyc = e.lambda_m > 0.0 ? e.legacy_pinmove_m / e.lambda_m : 0.0;
    if (!e.legacy_known)                                 ++cnt.cf_ret_asbuilt_unknown;
    else if (e.legacy_pinmove_m == 0.0)                  ++cnt.cf_ret_asbuilt_zero;
    else if (e.lambda_m > 0.0 && nearInteger(asbuilt_cyc)) ++cnt.cf_ret_asbuilt_whole;
    else                                                 ++cnt.cf_ret_asbuilt_other;
    const std::string returning_detail = detail + fmt::format(
        " legacy_cause={} legacy_known={} legacy_pinmove_m={:.6f} legacy_target_cyc={} gap_s={}",
        chainLegacyCauseName(e.cause), e.legacy_known ? 1 : 0, e.legacy_pinmove_m,
        e.lambda_m > 0.0 ? fmt::format("{:.6f}", e.legacy_target_m / e.lambda_m) : "",
        cell(gap, 1));
    const std::string child = vertexName(e.child, stations);
    const std::string parent = vertexName(e.parent, stations);
    if (e.sat_is_child)
        event(spec.event, e.sat, last_parent, std::nullopt, "leave",
              returning_detail + fmt::format(" child={} parent={}", child, last_parent));
    else
        event(spec.event, last_parent, e.station_name, std::nullopt, "leave",
              returning_detail + fmt::format(" child={} parent={}", child, last_parent));
    event(spec.event, e.sat, e.station_name, e.pinmove_m, "join",
          returning_detail + fmt::format(" child={} parent={}", child, parent));
}

/// A kept edge's rows, only for an edge the kept row held and the as-built rule would have moved at this election: a
/// difference between the as-built target and the frozen one that persists is one event, at the election the as-built
/// target changed, and the rest of the held edges are the quiet majority.
void chainFrameKeptEvents(const ChainEventSink& event, const ChainEdgeObs& e, const ChainEventSpec& spec,
                          const std::string& detail, const ChainFrameMemory& mem,
                          const std::vector<NetStation>& stations, ChainFrameCounters& cnt) {
    const auto was = mem.kept_as_built_target.find({e.station, e.sat, e.signal});
    const double* remembered = was == mem.kept_as_built_target.end() ? nullptr : &was->second;
    if (!chainKeptEdgeMoved(e, remembered)) return;
    const double step = chainKeptAsBuiltStep(e, remembered);
    const std::string kept_detail = detail + fmt::format(
        " legacy_cause={} legacy_known={} legacy_pinmove_m={:.6f} legacy_step_m={} "
        "legacy_target_cyc={} flipped={}",
        chainLegacyCauseName(e.cause), e.legacy_known ? 1 : 0, e.legacy_pinmove_m,
        cell(step, 6),
        e.lambda_m > 0.0 ? fmt::format("{:.6f}", e.legacy_target_m / e.lambda_m) : "",
        e.incumbent_flipped ? 1 : 0);
    if (!e.incumbent_flipped) {
        event(spec.event, e.sat, e.station_name, e.pinmove_m, "hold", kept_detail);
        if (!e.legacy_known)                                   ++cnt.cf_kept_hold_unknown;
        else if (e.lambda_m > 0.0 && nearInteger(step / e.lambda_m)) ++cnt.cf_kept_hold_whole;
        else                                                   ++cnt.cf_kept_hold_other;
        return;
    }
    ++cnt.cf_kept_reversed;
    // A reversed arc leaves its incumbent orientation (this epoch's parent as the
    // child) and joins this epoch's.  The sat and station columns name the same two
    // endpoints in both rows, so each row says which of them is the child.
    const std::string child = vertexName(e.child, stations);
    const std::string parent = vertexName(e.parent, stations);
    event(spec.event, e.sat, e.station_name, std::nullopt, "leave",
          kept_detail + fmt::format(" child={} parent={}", parent, child));
    event(spec.event, e.sat, e.station_name, e.pinmove_m, "join",
          kept_detail + fmt::format(" child={} parent={}", child, parent));
}

/// A slipped tree edge's rows: the observe row it always has, or, when no other route reached the child so that the
/// slipped arc stayed and the slip row released it, both edges of the event (this arc), with the as-built facts the
/// release replaced.
void chainFrameSlipEvents(const ChainEventSink& event, const ChainEdgeObs& e, const ChainEventSpec& spec,
                          const std::string& detail, const std::vector<NetStation>& stations,
                          ChainFrameCounters& cnt) {
    if (!e.slip_released) {
        event(spec.event, e.sat, e.station_name, e.pinmove_m, "observe",
              detail + fmt::format(" slip_cause={} deseated=0", static_cast<int>(e.slip_cause)));
        return;
    }
    ++cnt.cf_sl_pairs;
    const double asbuilt_cyc = e.lambda_m > 0.0 ? e.legacy_pinmove_m / e.lambda_m : 0.0;
    if (!e.legacy_known)                                   ++cnt.cf_sl_asbuilt_unknown;
    else if (e.legacy_pinmove_m == 0.0)                    ++cnt.cf_sl_asbuilt_zero;
    else if (e.lambda_m > 0.0 && nearInteger(asbuilt_cyc)) ++cnt.cf_sl_asbuilt_whole;
    else                                                   ++cnt.cf_sl_asbuilt_other;
    const std::string released_detail = detail + fmt::format(
        " slip_cause={} deseated=0 readmitted=1 child={} parent={} legacy_cause={} legacy_known={} "
        "legacy_pinmove_m={:.6f} legacy_target_cyc={}",
        static_cast<int>(e.slip_cause), vertexName(e.child, stations), vertexName(e.parent, stations),
        chainLegacyCauseName(e.cause), e.legacy_known ? 1 : 0, e.legacy_pinmove_m,
        e.lambda_m > 0.0 ? fmt::format("{:.6f}", e.legacy_target_m / e.lambda_m) : "");
    event(spec.event, e.sat, e.station_name, std::nullopt, "leave", released_detail);
    event(spec.event, e.sat, e.station_name, e.pinmove_m, "join", released_detail);
}

/// A merge edge's rows: the one join row it always has, or, when the merge and split row released it, both edges of the
/// event with the as-built facts the release replaced: the absorbed tree's old root leaves, and the edge that joins the
/// two trees joins.
void chainFrameMergeEvents(const ChainEventSink& event, const ChainEdgeObs& e, const ChainEventSpec& spec,
                           const std::string& detail, const std::vector<NetStation>& stations,
                           ChainFrameCounters& cnt) {
    if (!e.merge_released) {
        event(spec.event, e.sat, e.station_name, e.pinmove_m, "join", detail);
        return;
    }
    ++cnt.cf_mg_pairs;
    const double asbuilt_cyc = e.lambda_m > 0.0 ? e.legacy_pinmove_m / e.lambda_m : 0.0;
    if (!e.legacy_known)                                   ++cnt.cf_mg_asbuilt_unknown;
    else if (e.legacy_pinmove_m == 0.0)                    ++cnt.cf_mg_asbuilt_zero;
    else if (e.lambda_m > 0.0 && nearInteger(asbuilt_cyc)) ++cnt.cf_mg_asbuilt_whole;
    else                                                   ++cnt.cf_mg_asbuilt_other;
    const std::string merge_detail = detail + fmt::format(
        " old_root={} into_root={} child={} parent={} legacy_cause={} legacy_known={} "
        "legacy_pinmove_m={:.6f} legacy_target_cyc={}",
        e.merge_from, e.merge_into, vertexName(e.child, stations), vertexName(e.parent, stations),
        chainLegacyCauseName(e.cause), e.legacy_known ? 1 : 0, e.legacy_pinmove_m,
        e.lambda_m > 0.0 ? fmt::format("{:.6f}", e.legacy_target_m / e.lambda_m) : "");
    event(spec.event, "", e.merge_from, std::nullopt, "leave", merge_detail);
    event(spec.event, e.sat, e.station_name, e.pinmove_m, "join", merge_detail);
}

/// The tree edges the slip row de-seated, both edges with their identities: the slipped arc leaves, and the old child
/// joins through the edge of the release that took its moved side, through its new parent edge with no release or,
/// when it has no parent edge now (a root, or no vertex of the band's trees), on the arc's own names.
void chainFrameDeseatEvents(const ChainEventSink& event, const ChainEpochObs& obs,
                            const std::vector<NetStation>& stations) {
    for (const ChainDeseatObs& d : obs.deseats) {
        const std::string new_parent = vertexName(d.new_parent, stations);
        const std::string deseat_detail = fmt::format(
            "sig={} comp={} slip_cause={} deseated=1 band_latched={} child={} parent={} prev_target_cyc={} "
            "new_parent={} released_by={}",
            d.signal, d.comp, static_cast<int>(d.cause), d.band_latched ? 1 : 0, vertexName(d.child, stations),
            vertexName(d.parent, stations), d.lambda_m > 0.0 ? cell(d.prev_target_m / d.lambda_m, 6) : "",
            new_parent, d.released ? chainReleaseRowName(d.release_row) : "none");
        // A cut of the tree-edge test names its cause (a token appended only then: off, the rows are unchanged).
        const std::string deseat_detail_cause = d.tree_edge_split ? deseat_detail + " cause=tree_edge_split" : deseat_detail;
        const char* name = chainEventSpec(ChainEventRow::TreeEdgeSlip).event;
        event(name, d.sat, d.station_name, std::nullopt, "leave", deseat_detail_cause);
        if (d.released)
            event(name, d.release_sat, vertexName(chainVertexKey(d.release_station), stations),
                  std::nullopt, "join", deseat_detail_cause + " rejoin=" + vertexName(d.release_vertex, stations));
        else if (d.new_parent.empty())
            event(name, d.sat, d.station_name, std::nullopt, "join", deseat_detail_cause + " rejoin=none");
        else if (d.sat_is_child)
            event(name, d.sat, new_parent, std::nullopt, "join", deseat_detail_cause);
        else
            event(name, new_parent, d.station_name, std::nullopt, "join", deseat_detail_cause);
    }
}

/// The cut releases of the returning, rehost, slip and merge rows: one cut_release row per release, then one
/// declared_keys row per satellite of its moved side (the keys the producer declares moved).
void chainFrameReleaseEvents(const ChainEventSink& event, const ChainEpochObs& obs,
                             const std::vector<NetStation>& stations) {
    for (const ChainReleaseObs& r : obs.releases) {
        const std::string root = vertexName(r.vertex, stations);
        event(kChainCutReleaseEvent, r.sat, vertexName(chainVertexKey(r.station), stations),
              std::nullopt, "release",
              fmt::format("sig={} comp={} root={} arcs={} rpb={} pb={} n_rx={} n_sat={}{}", r.signal, r.comp,
                          root, r.arcs, r.rpb, r.pb, r.stations.size(), r.sats.size(),
                          r.tree_edge_split ? " cause=tree_edge_split" : ""));
        for (const std::string& sat : r.sats)
            event(kChainDeclaredKeysEvent, sat, "", std::nullopt, "declare",
                  fmt::format("sig={} cause={} root={}", r.signal, chainReleaseRowName(r.row), root));
    }
}

/// The component events: a root handover or a split names the old root (leave) and the new root (join), with the
/// outcome of the row that decides it when that row is armed.
void chainFrameComponentEvents(const ChainEventSink& event, const ChainEpochObs& obs, const ChainEpochClass& cls,
                               const NetworkKnobs& knobs) {
    for (const ChainComponentEvent& k : cls.comps) {
        if (!k.root_changed && !k.split) continue;
        const char* name = k.split ? chainEventSpec(ChainEventRow::Split).event
                                   : chainEventSpec(ChainEventRow::RootHandover).event;
        std::string detail = fmt::format("sig={} comp={} old_root={} new_root={}",
                                         k.signal, k.comp, k.old_root, k.r1);
        // With the row that decides it armed, what it did with this handover.
        if (chainEventRowArmed(knobs, k.split ? ChainEventRow::Split : ChainEventRow::RootHandover))
            for (const ChainRootObs& ro : obs.roots) {
                if (ro.group != k.group || ro.comp != k.comp) continue;
                detail += fmt::format(" outcome={}", chainRootOutcomeName(ro.outcome));
                if (ro.outcome == ChainRootOutcome::Pinned)
                    detail += fmt::format(" rpb_target_m={:.6f} rpb_sigma_m={:.6f}", ro.target_m, ro.sigma_m);
                break;
            }
        event(name, "", k.old_root, std::nullopt, "leave", detail);
        event(name, "", k.r1, std::nullopt, "join", detail);
    }
}

}  // namespace

void networkChainFramePinIdentity(NetworkRun& run, const NetworkEpoch& ep, const ChainEpochObs& obs,
                                  const ChainEpochClass& cls) {
    // ---- From the run and the epoch ----
    ChainFrameCounters& cnt = run.ctx.counters;   // written: the pin epochs and the mismatch epochs
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const EpochEvents::PhaseDatum& phase_datum_ev = ep.events.phase_datum;
    const std::vector<ChainEdgeObs>& edges = cls.edges;
    // ---- End of the bindings ----
    std::map<std::string, long long> traced, folded;
    for (const ChainEdgeObs& e : edges) ++traced[e.group];
    for (const ChainComponentObs& k : obs.comps)
        traced[k.group] += 1 + static_cast<long long>(k.bridged.size());
    for (std::size_t i = 0; i < asm_res.size() && i < stations.size(); ++i)
        for (const auto& [grp, a] : asm_res[i].pin_audit) folded[grp] += a[0];
    bool ok = true;
    for (const auto& [grp, decl] : phase_datum_ev.eq34_epoch_declared) {
        const auto b = phase_datum_ev.eq34_epoch_bridged.find(grp);
        const long long bridged = b == phase_datum_ev.eq34_epoch_bridged.end() ? 0 : b->second;
        if (traced[grp] != decl || folded[grp] != decl - bridged) ok = false;
    }
    ++cnt.cf_pin_epochs;
    if (!ok) ++cnt.cf_pin_mismatch_epochs;
}

void networkChainFrameEventRows(NetworkRun& run, const NetworkEpoch& ep, const ChainEpochObs& obs,
                                const ChainEpochClass& cls, const ChainFrameMemory& mem) {
    // ---- From the run and the epoch ----
    const NetworkKnobs& knobs = run.ctx.knobs;
    ChainFrameCounters& cnt = run.ctx.counters;   // written: the CHAIN row counts
    NetworkRunTraces& traces = run.traces;        // written: network_chain_edges.csv and the CHAIN events
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const std::vector<ChainEdgeObs>& edges = cls.edges;
    // ---- End of the bindings ----
    if (traces.chain_edges_trace.is_open()) chainFrameEdgeTrace(traces, t, stations, edges);
    const ChainEventSink event{traces, t, cnt};
    for (const ChainEdgeObs& e : edges) {
        const ChainEventSpec& spec = chainEventSpec(e.row);
        const std::string detail = edgeDetail(e);
        switch (e.row) {
            case ChainEventRow::RehostCertified:
            case ChainEventRow::RehostUncertified:
                chainFrameRehostEvents(event, e, spec, detail, stations, knobs, cnt);
                break;
            case ChainEventRow::Returning:
                chainFrameReturningEvents(event, e, spec, detail, mem, stations, knobs, cnt, now_s);
                break;
            case ChainEventRow::Kept:
                chainFrameKeptEvents(event, e, spec, detail, mem, stations, cnt);
                break;
            case ChainEventRow::TreeEdgeSlip:
                chainFrameSlipEvents(event, e, spec, detail, stations, cnt);
                break;
            case ChainEventRow::Merge:
                chainFrameMergeEvents(event, e, spec, detail, stations, cnt);
                break;
            default:
                break;
        }
    }
    chainFrameDeseatEvents(event, obs, stations);
    chainFrameReleaseEvents(event, obs, stations);
    chainFrameComponentEvents(event, obs, cls, knobs);
}

namespace {

// ---- The chord table's lookup of a chord's fundamental cycle ------------------------------------

/// One chord cycle of the epoch in the chord table's lookup: its key (station, satellite, signal), read in place
/// from the cycle, and its position in ChainEpochObs::chords.
struct ChordCycleRef {
    int                station{-1};
    const std::string* sat{nullptr};
    const std::string* signal{nullptr};
    std::size_t        index{0};
};

/// The order of std::tuple<int, std::string, std::string> on (station, sat, signal): negative, zero or positive.
int chordKeyCompare(int station_a, const std::string& sat_a, const std::string& signal_a, int station_b,
                    const std::string& sat_b, const std::string& signal_b) {
    if (station_a != station_b) return station_a < station_b ? -1 : 1;
    if (const int c = sat_a.compare(sat_b); c != 0) return c;
    return signal_a.compare(signal_b);
}

/**
 * @brief Fill @p refs (cleared first) with the epoch's chord cycles, sorted by key and, within one key, by position.
 *
 * The sort is std::sort on a total order (the key, then the position): no buffer of its own, and the entries of one
 * key end with the last cycle of that key in @p chords, the one a std::map filled by assignment in the order of
 * @p chords keeps.
 */
void chordCycleRefsFill(const std::vector<ChainChordCycle>& chords, std::vector<ChordCycleRef>& refs) {
    refs.clear();
    for (std::size_t k = 0; k < chords.size(); ++k)
        refs.push_back({chords[k].station, &chords[k].sat, &chords[k].signal, k});
    std::sort(refs.begin(), refs.end(), [](const ChordCycleRef& a, const ChordCycleRef& b) {
        const int c = chordKeyCompare(a.station, *a.sat, *a.signal, b.station, *b.sat, *b.signal);
        return c != 0 ? c < 0 : a.index < b.index;
    });
}

/// The last chord cycle of key (station, sat, signal) in @p chords, through @p refs (@ref chordCycleRefsFill);
/// null when the epoch has none.
const ChainChordCycle* chordCycleFind(const std::vector<ChainChordCycle>& chords,
                                      const std::vector<ChordCycleRef>& refs, int station, const std::string& sat,
                                      const std::string& signal) {
    const auto hi = std::upper_bound(refs.begin(), refs.end(), 0, [&](int, const ChordCycleRef& e) {
        return chordKeyCompare(station, sat, signal, e.station, *e.sat, *e.signal) < 0;
    });
    if (hi == refs.begin()) return nullptr;
    const ChordCycleRef& last = *(hi - 1);
    if (chordKeyCompare(station, sat, signal, last.station, *last.sat, *last.signal) != 0) return nullptr;
    return &chords[last.index];
}

}  // namespace

std::map<std::tuple<int, std::string, std::string>, std::pair<ChainChordRow, int>>
networkChainFrameChordTable(NetworkRun& run, const NetworkEpoch& ep, const ChainEpochObs& obs,
                            const ChainEpochClass& cls) {
    // ---- From the run and the epoch ----
    ChainFrameCounters& cnt = run.ctx.counters;   // written: the chord table's counts
    NetworkRunTraces& traces = run.traces;        // written: network_chain_frame.csv
    const std::vector<NetStation>& stations = run.setup.stations;
    const NetworkEstimator& est = run.engines.est;
    const auto& netar = run.nc.ambiguity_resolution;
    const arcgraph::CycleLattice& lattice = run.ctx.carry.ar_lattice.lattice;
    const GnssTime& t = ep.se.time;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<ChainEdgeObs>& edges = cls.edges;
    // The ring fix's chord floats of this epoch (null without the ring fix).
    RingFixChordFloats* const ring_floats =
        run.ctx.carry.ring_fix ? &run.ctx.carry.ring_fix->chord_floats : nullptr;   // written: its reuse counts
    // The ring fix's own families, so that both ask for the same list of a station: with another list its floats of the epoch
    // are not taken and all of the station's are formed again.
    const ChainConfiguredPairs* const families = run.ctx.carry.ring_fix ? run.ctx.carry.ring_fix->formedPairs() : nullptr;
    // ---- End of the bindings ----
    std::set<std::tuple<int, std::string, std::string>> tree_arcs;
    std::set<std::string> chain_signals;
    for (const ChainEdgeObs& e : edges) {
        tree_arcs.insert({e.station, e.sat, e.signal});
        chain_signals.insert(e.sys + "|" + e.signal);
    }
    // The epoch's chord cycles by key, in a buffer reused from call to call: refilled here from this epoch's
    // cycles before any lookup (nothing of an earlier epoch is read).
    thread_local std::vector<ChordCycleRef> chord_cycles;
    chordCycleRefsFill(obs.chords, chord_cycles);
    auto latticeChord = [&](int station, const std::string& sat, const std::string& sig,
                            long long& out) -> bool {
        const ChainChordCycle* const c = chordCycleFind(obs.chords, chord_cycles, station, sat, sig);
        if (c == nullptr) return false;
        return chainLatticeChordInteger(lattice, *c, out);
    };
    std::map<std::tuple<int, std::string, std::string>, std::pair<ChainChordRow, int>> new_chords;
    // One row of network_chain_frame.csv at a time, formatted here and written in one call (the buffer is kept
    // across the rows).
    fmt::memory_buffer row_text;
    // The fill flags of one station's rows, in a buffer reused from station to station and call to call: cleared
    // at each station's start, then written whole by the recall or by chainChordFloats before any read.
    thread_local std::vector<char> filled;
    for (std::size_t i = 0; i < stations.size() && i < asm_res.size() && i < est_index_of.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const ChainAmbColumns cols = chainAmbColumns(asm_res[i]);
        std::vector<ChainChordRow> rows = chainStationChordRows(
            static_cast<int>(i), stations[i].name, cols, tree_arcs, chain_signals, families);
        if (rows.empty()) continue;
        const std::size_t est_idx = static_cast<std::size_t>(est_index_of[i]);
        filled.clear();
        // The ring fix's readings asked the same estimator, shared estimate, datum and assembly for the floats of
        // this epoch (nothing between sol-prep and this stash-tail observer writes them): a station whose request
        // is the same list takes that result, which is the same call on the same inputs.
        bool station_ok = false;
        if (ring_floats != nullptr
            && ringFixChordFloatsRecall(*ring_floats, t.week, t.tow, static_cast<int>(i), est_idx, rows, filled,
                                        station_ok)) {
            ++ring_floats->reused;
        } else {
            if (ring_floats != nullptr) ++ring_floats->recomputed;
            station_ok = chainChordFloats(est, est_idx, x_s, plan.shared_datum, cols, rows, filled);
        }
        if (!station_ok) continue;
        for (std::size_t r_i = 0; r_i < rows.size(); ++r_i) {
            if (!filled[r_i]) continue;
            ChainChordRow& r = rows[r_i];
            chainCertifyChord(r.float_cyc_1, r.float_cyc_2, r.q11, r.q12, r.q22,
                              netar.min_success_rate, netar.ratio_threshold,
                              netar.ratio_upper_bound, netar.nl_max_per_pair_frac, r);
            r.have_lat_1 = latticeChord(r.station, r.sat, r.sig1, r.lat_1);
            r.have_lat_2 = latticeChord(r.station, r.sat, r.sig2, r.lat_2);
            r.conflict = (r.have_int_1 && r.have_lat_1 && r.int_1 != r.lat_1)
                      || (r.have_int_2 && r.have_lat_2 && r.int_2 != r.lat_2);
            ++cnt.cf_chord_rows;
            if (r.have_int_1 || r.have_int_2) ++cnt.cf_chord_pair_det;
            if (r.have_lat_1 || r.have_lat_2) ++cnt.cf_chord_lattice;
            if (r.conflict) ++cnt.cf_chord_conflicts;
            if (traces.chain_frame_trace.is_open()) {
                const char* source = (r.have_int_1 || r.have_int_2) ? "pair" : "none";
                fmt::format_to(std::back_inserter(row_text), "{},{:.3f},{},{},{},{:.6f},{:.6f},{:.6e},{:.6e},{:.6e},",
                               t.week, t.tow, r.family, r.station_name, r.sat, r.float_cyc_1, r.float_cyc_2,
                               r.q11, r.q12, r.q22);
                appendOptionalInt(row_text, r.have_int_1, r.int_1);
                row_text.push_back(',');
                appendOptionalInt(row_text, r.have_int_2, r.int_2);
                fmt::format_to(std::back_inserter(row_text), ",{},{},", source, r.conflict ? 1 : 0);
                appendOptionalInt(row_text, r.have_lat_1, r.lat_1);
                row_text.push_back('/');
                appendOptionalInt(row_text, r.have_lat_2, r.lat_2);
                row_text.push_back('\n');
                writeRow(traces.chain_frame_trace, row_text);
            }
            new_chords[{r.station, r.sat, r.sig1}] = {r, 1};
            new_chords[{r.station, r.sat, r.sig2}] = {r, 2};
        }
    }
    return new_chords;
}

void networkChainFrameRpbStates(NetworkRun& run, const NetworkEpoch& ep, const ChainEpochObs& obs,
                                const std::vector<ChainEdgeObs>& classified) {
    // ---- From the run and the epoch ----
    const bool trace_rpb_states = run.ctx.knobs.trace_rpb_states;
    ChainFrameCounters& cnt = run.ctx.counters;   // written: the time-link NEES terms and the row count
    NetworkRunTraces& traces = run.traces;        // written: network_rpb_states.csv
    const std::vector<NetStation>& stations = run.setup.stations;
    const NetworkEstimator& est = run.engines.est;
    const GnssTime& t = ep.se.time;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    // ---- End of the bindings ----
    if (!(trace_rpb_states && traces.rpb_states_trace.is_open())) return;
    std::map<std::pair<int, std::string>, const ChainEdgeObs*> rx_parent;
    for (const ChainEdgeObs& e : classified.empty() ? obs.edges : classified)
        if (!e.sat_is_child) rx_parent[{e.station, e.signal}] = &e;
    for (std::size_t i = 0; i < stations.size() && i < asm_res.size() && i < est_index_of.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const std::vector<RpbTraceCol>& rc = asm_res[i].rpb_trace;
        if (rc.empty()) continue;
        const std::size_t est_idx = static_cast<std::size_t>(est_index_of[i]);
        std::vector<Eigen::Index> cols;
        for (const RpbTraceCol& c : rc) cols.push_back(c.col);
        Eigen::VectorXd xr, vard;
        try {
            xr = est.reconstructStation(est_idx, x_s);
            vard = est.conditionalLocalVarianceDiag(est_idx, cols, plan.shared_datum);
        } catch (...) { continue; }
        for (std::size_t a = 0; a < rc.size(); ++a) {
            const RpbTraceCol& c = rc[a];
            if (c.col < 0 || c.col >= xr.size()) continue;
            const double value = c.x_lin + xr(c.col);
            const double var = a < static_cast<std::size_t>(vard.size()) ? vard(static_cast<Eigen::Index>(a)) : -1.0;
            const ChainEdgeObs* pe = nullptr;
            {
                const auto p = rx_parent.find({static_cast<int>(i), c.signal});
                if (p != rx_parent.end()) pe = p->second;
            }
            double shift = 0.0;
            {
                const auto s = obs.shift_rpb.find({static_cast<int>(i), c.key});
                if (s != obs.shift_rpb.end()) shift = s->second;
            }
            std::string event;
            int depth = 0, comp = -1;
            std::string parent_sat;
            if (pe != nullptr) {
                parent_sat = pe->sat;
                depth = pe->depth;
                comp = pe->comp;
                if (pe->row != ChainEventRow::Kept) event = chainEventSpec(pe->row).name;
            }
            if (std::isfinite(c.tl_var) && c.tl_var > 0.0 && var > 0.0 && c.tl_var > var
                && std::isfinite(c.tl_value)) {
                const double d = value - c.tl_value;
                cnt.cf_rpb_nees_sum += d * d / (c.tl_var - var);
                ++cnt.cf_rpb_nees_n;
            }
            traces.rpb_states_trace
                << t.week << ',' << fmt::format("{:.3f}", t.tow) << ',' << stations[i].name << ','
                << c.system << ',' << c.signal << ',' << fmt::format("{:.6f}", value) << ','
                << (var > 0.0 ? fmt::format("{:.6f}", std::sqrt(var)) : "") << ','
                << (c.pinned ? 1 : 0) << ',' << cell(c.floor_w, 6) << ','
                << cell(c.tl_var, 9) << ',' << parent_sat << ',' << (pe ? std::to_string(depth) : "")
                << ',' << (comp >= 0 ? std::to_string(comp) : "") << ',' << event << ','
                << fmt::format("{:.6f}", shift) << '\n';
            ++cnt.cf_rpb_rows;
        }
    }
}

void networkChainFrameObserve(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    const bool trace_chain_datum = run.ctx.knobs.trace_chain_datum;
    const bool trace_rpb_states = run.ctx.knobs.trace_rpb_states;
    ChainFrameCounters& cnt = run.ctx.counters;   // written: the observatory's counters and memory
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const EpochEvents::PhaseDatum& phase_datum_ev = ep.events.phase_datum;
    const ChainEpochObs* obs_rec = phase_datum_ev.chain.get();
    const RelevelEpochState& relevel = ep.events.slip.relevel;
    // ---- End of the bindings ----
    // Both knobs resolve to false off an eq34 run (network/driver/Knobs.cpp).
    if (!(trace_chain_datum || trace_rpb_states)) return;
    const ChainEpochObs no_record;   // an epoch the election did not record
    const ChainEpochObs& obs = obs_rec != nullptr ? *obs_rec : no_record;

    std::vector<ChainEdgeObs> classified;   // this epoch's classified edges (the chain trace armed)
    if (trace_chain_datum && obs.armed) {
        // The last observed epoch's memory, held alive here while chainRememberEpoch replaces it.
        const std::shared_ptr<ChainFrameMemory> mem_hold =
            cnt.chain_frame_memory ? cnt.chain_frame_memory : std::make_shared<ChainFrameMemory>();
        const ChainFrameMemory& mem = *mem_hold;
        // 1. Classify and certify against the last observed epoch.
        const ChainEpochClass cls =
            chainClassifyEpoch(obs, mem, relevel.free_ambs, relevel.free_cause, cnt);
        cnt.cf_d4_keys += static_cast<long long>(phase_datum_ev.eq34_reref.size());
        // 2. The pin identity: traced pins (edges, roots, bridges) = declared, folded = declared
        //    minus bridged, per group.
        networkChainFramePinIdentity(run, ep, obs, cls);
        // 3. network_chain_edges.csv and the CHAIN rows.
        networkChainFrameEventRows(run, ep, obs, cls, mem);
        // 4. This epoch's chord table.
        std::map<std::tuple<int, std::string, std::string>, std::pair<ChainChordRow, int>> new_chords =
            networkChainFrameChordTable(run, ep, obs, cls);
        // 5. Replace the memory.
        chainRememberEpoch(obs, cls, std::move(new_chords), t.week, t.tow, now_s, cnt);
        classified = cls.edges;
    }

    // network_rpb_states.csv: each receiver phase bias with its prior and posterior.
    networkChainFrameRpbStates(run, ep, obs, classified);
}

// ---- The run end --------------------------------------------------------------------------------

namespace {

/// The run-end wording of the armed rows that cut and declare.
std::string chainCuttingRowsPhrase(const NetworkKnobs& k) {
    std::vector<std::string> rows;
    if (chainEventRowArmed(k, ChainEventRow::Returning))         rows.push_back("returning");
    if (chainEventRowArmed(k, ChainEventRow::RehostUncertified)) rows.push_back("rehost");
    if (chainEventRowArmed(k, ChainEventRow::TreeEdgeSlip))      rows.push_back("slip");
    if (chainEventRowArmed(k, ChainEventRow::Merge))             rows.push_back("merge and split");
    if (rows.empty()) return "the armed rows cut and declare nothing";
    std::string out = "cut and declared by the ";
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (i > 0) out += i + 1 == rows.size() ? " and " : ", ";
        out += rows[i];
    }
    return out + (rows.size() == 1 ? " row" : " rows");
}

}  // namespace

int networkChainFrameRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const ChainFrameCounters& c = ctx.counters;
    if (!(ctx.knobs.phase_datum_eq34 && ctx.knobs.trace_chain_datum)) return 0;

    if (c.cf_epochs == 0) {
        log->warn("Network (chain frame): ARMED but ZERO epochs observed: the election recorded "
                  "nothing or no epoch reached the observer.  Nothing about the frame is "
                  "measured by this run.");
        return 0;
    }
    // The armed rows' entries of network.phase_datum_eq34_event_rows (two rows may share one).
    std::vector<std::string> armed;
    for (const ChainEventSpec& s : kChainEventSpec)
        if (chainEventRowArmed(ctx.knobs, s.row)
            && std::find(armed.begin(), armed.end(), std::string(s.rows_entry)) == armed.end())
            armed.push_back(s.rows_entry);
    std::string armed_entries;
    for (const std::string& entry : armed) armed_entries += (armed_entries.empty() ? "" : ", ") + entry;
    if (armed_entries.empty())
        log->info("Network (chain frame): {} epoch(s) observed, {} tree edge(s); no event row is "
                  "armed, so the election ran the legacy rule throughout (observe mode).",
                  c.cf_epochs, c.cf_edges);
    else
        log->info("Network (chain frame): {} epoch(s) observed, {} tree edge(s); event row(s) "
                  "armed: {}; the other rows ran the as-built rule.",
                  c.cf_epochs, c.cf_edges, armed_entries);
    for (std::size_t r = 0; r < kChainEventRowCount; ++r) {
        const ChainEventSpec& s = kChainEventSpec[r];
        if (chainEventRowArmed(ctx.knobs, s.row) && s.held)
            log->info("Network (chain frame)   {:<18} {:>8} edge(s), {} under the integer rule: "
                      "HELD, its edges took the rule of the {} entry's built row ({}); realized step "
                      "unknown {}, fractional {}.",
                      s.name, c.cf_rows[r], c.cf_rows_armed[r], s.rows_entry,
                      chainEventSpec(ChainEventRow::RehostUncertified).name, c.cf_rows_unknown[r],
                      c.cf_rows_frac[r]);
        else if (chainEventRowArmed(ctx.knobs, s.row))
            log->info("Network (chain frame)   {:<18} {:>8} edge(s), {} under the integer rule: "
                      "realized step unknown {}, fractional {}; integer rule {} / {} / {}.",
                      s.name, c.cf_rows[r], c.cf_rows_armed[r], c.cf_rows_unknown[r],
                      c.cf_rows_frac[r], chainStepName(s.step), chainCarryName(s.carry),
                      chainWireName(s.wire));
        else
            log->info("Network (chain frame)   {:<18} {:>8} edge(s): legacy step unknown {}, "
                      "fractional {}; integer rule {} / {} / {}.",
                      s.name, c.cf_rows[r], c.cf_rows_unknown[r], c.cf_rows_frac[r],
                      chainStepName(s.step), chainCarryName(s.carry), chainWireName(s.wire));
    }
    if (chainEventRowArmed(ctx.knobs, ChainEventRow::Kept)) {
        const long long holds = c.cf_kept_hold_whole + c.cf_kept_hold_other + c.cf_kept_hold_unknown;
        log->info("Network (chain frame): {} kept row(s) written to the event trace: {} reversed "
                  "arc(s) (a leave and a join row each) and {} hold row(s), the hold rows by the "
                  "as-built step {} of whole cycles, {} other nonzero and {} unknown.  A hold row marks "
                  "the election at which the as-built target changed, so a difference from the frozen "
                  "target that persists is written once.",
                  2 * c.cf_kept_reversed + holds, c.cf_kept_reversed, holds, c.cf_kept_hold_whole,
                  c.cf_kept_hold_other, c.cf_kept_hold_unknown);
    }
    if (chainEventRowArmed(ctx.knobs, ChainEventRow::Returning))
        log->info("Network (chain frame): {} returning row(s) written to the event trace: {} released edge(s) "
                  "(a leave and a join row each; the as-built step was a known zero on {}, whole cycles on "
                  "{}, another nonzero step on {} and unknown on {}), {} cut_release row(s) and {} "
                  "declared_keys row(s).",
                  2 * c.cf_ret_pairs + c.cf_ret_cut_releases + c.cf_ret_declared_keys, c.cf_ret_pairs,
                  c.cf_ret_asbuilt_zero, c.cf_ret_asbuilt_whole, c.cf_ret_asbuilt_other,
                  c.cf_ret_asbuilt_unknown, c.cf_ret_cut_releases, c.cf_ret_declared_keys);
    if (chainEventRowArmed(ctx.knobs, ChainEventRow::RehostUncertified))
        log->info("Network (chain frame): {} rehost row(s) written to the event trace: {} released edge(s) "
                  "(a leave and a join row each; the as-built step was a known zero on {}, whole cycles on "
                  "{}, another nonzero step on {} and unknown on {}; the previous chord table certified {} "
                  "of them and the held certified branch released them anyway), {} cut_release row(s) and "
                  "{} declared_keys row(s).",
                  2 * c.cf_rh_pairs + c.cf_rh_cut_releases + c.cf_rh_declared_keys, c.cf_rh_pairs,
                  c.cf_rh_asbuilt_zero, c.cf_rh_asbuilt_whole, c.cf_rh_asbuilt_other,
                  c.cf_rh_asbuilt_unknown, c.cf_rh_certified_held, c.cf_rh_cut_releases,
                  c.cf_rh_declared_keys);
    if (chainEventRowArmed(ctx.knobs, ChainEventRow::RootHandover))
        log->info("Network (chain frame): {} root handover(s) decided by the root row: {} pinned at a carried "
                  "receiver phase bias and {} left as built (the new root was no vertex of the last tree on {}, "
                  "a split piece that does not keep the old root on {}, no carried bias inside the horizon on "
                  "{}).",
                  c.cf_root_pinned + c.cf_root_left, c.cf_root_pinned, c.cf_root_left, c.cf_root_not_vertex,
                  c.cf_root_not_keeper, c.cf_root_no_carry);
    if (chainEventRowArmed(ctx.knobs, ChainEventRow::TreeEdgeSlip))
        log->info("Network (chain frame): {} slip row(s) written to the event trace: {} de-seated edge(s) and {} "
                  "edge(s) released because no other route reached the child (a leave and a join row each; the "
                  "as-built step of a released edge was a known zero on {}, whole cycles on {}, another nonzero "
                  "step on {} and unknown on {}), {} cut_release row(s) and {} declared_keys row(s) of the slip "
                  "row's releases.",
                  2 * (c.cf_sl_deseats + c.cf_sl_pairs) + c.cf_sl_cut_releases + c.cf_sl_declared_keys,
                  c.cf_sl_deseats, c.cf_sl_pairs, c.cf_sl_asbuilt_zero, c.cf_sl_asbuilt_whole,
                  c.cf_sl_asbuilt_other, c.cf_sl_asbuilt_unknown, c.cf_sl_cut_releases, c.cf_sl_declared_keys);
    if (chainEventRowArmed(ctx.knobs, ChainEventRow::Merge))
        log->info("Network (chain frame): {} merge row(s) written to the event trace: {} edge(s) joining two old "
                  "trees released (a leave and a join row each; the as-built step was a known zero on {}, whole "
                  "cycles on {}, another nonzero step on {} and unknown on {}), {} cut_release row(s) and {} "
                  "declared_keys row(s) of the merges' releases; {} split piece(s) pinned at a carried receiver "
                  "phase bias and {} left as built with no carried bias inside the horizon.",
                  2 * c.cf_mg_pairs + c.cf_mg_cut_releases + c.cf_mg_declared_keys, c.cf_mg_pairs,
                  c.cf_mg_asbuilt_zero, c.cf_mg_asbuilt_whole, c.cf_mg_asbuilt_other, c.cf_mg_asbuilt_unknown,
                  c.cf_mg_cut_releases, c.cf_mg_declared_keys, c.cf_split_pinned, c.cf_split_no_carry);
    const long long n_cert = c.cf_cert[static_cast<std::size_t>(ChainCertSource::Pair)]
                           + c.cf_cert[static_cast<std::size_t>(ChainCertSource::Lattice)];
    log->info("Network (chain frame): {} re-host(s), {} certified ({} by the two-band fix of the "
              "previous chord table, {} by the lattice), {} uncertified ({} of them with no row "
              "in that table); {} pair/lattice conflict(s) counted uncertified; {} "
              "wrong-certification candidate(s) (a certified integer that is not the nearest "
              "integer of the band's own float).",
              c.cf_rehosts, n_cert, c.cf_cert[static_cast<std::size_t>(ChainCertSource::Pair)],
              c.cf_cert[static_cast<std::size_t>(ChainCertSource::Lattice)],
              c.cf_cert[static_cast<std::size_t>(ChainCertSource::None)], c.cf_cert_missing,
              c.cf_conflicts, c.cf_wrong_cand);
    log->info("Network (chain frame): {} non-integer target(s); {} soft pin(s) and {} bridge "
              "pin(s) (no key is claimed); {} legacy re-reference(s) of a (sat, signal) (D4 "
              "erase); {} known shift(s), {} of them fractional (not an integer of cycles).",
              c.cf_nonint_targets, c.cf_soft_pins, c.cf_bridges, c.cf_d4_keys,
              c.cf_known_shifts, c.cf_frac_shifts);
    log->info("Network (chain frame): {} root handover(s), {} merge(s), {} split(s); {} "
              "returning and {} departed vertex(es), {} flipped kept edge(s); {} gated key(s).",
              c.cf_root_handovers, c.cf_merges, c.cf_splits, c.cf_returning, c.cf_departed,
              c.cf_flipped, c.cf_gated_keys);
    // Only the returning, rehost, slip and merge rows cut and declare: the kept row does neither, so these stay 0
    // with it armed alone.
    log->info("Network (chain frame): {} cut-released arc(s), {} phase-bias prior(s) and {} "
              "receiver phase bias(es); {} declared key(s) ({}).",
              c.cf_cut_arcs, c.cf_cut_pb, c.cf_cut_rpb, c.cf_declared_keys,
              armed_entries.empty() ? std::string("all 0 while no event row is armed")
                                    : chainCuttingRowsPhrase(ctx.knobs));
    for (const auto& [g, mx] : c.cf_comp_max) {
        const auto s = c.cf_comp_sum.find(g);
        const auto n = c.cf_comp_epochs.find(g);
        const double mean = (s != c.cf_comp_sum.end() && n != c.cf_comp_epochs.end() && n->second > 0)
                                ? static_cast<double>(s->second) / static_cast<double>(n->second) : 0.0;
        log->info("Network (chain frame)   components of {}: mean {:.2f}, max {}.", g, mean, mx);
    }
    if (c.cf_pin_mismatch_epochs == 0)
        log->info("Network (chain frame): pin identity held in {} of {} epoch(s): traced pins "
                  "(tree edges, roots, bridges) = declared, folded = declared minus bridged, "
                  "every group.", c.cf_pin_epochs, c.cf_pin_epochs);
    else
        log->warn("Network (chain frame): pin identity FAILED in {} of {} epoch(s) (traced, "
                  "declared and folded pins disagree in a group).",
                  c.cf_pin_mismatch_epochs, c.cf_pin_epochs);
    log->info("Network (chain frame): chord table {} row(s): {} with a band determined by the "
              "two-band fix, {} with a band the lattice implies, {} conflict(s).",
              c.cf_chord_rows, c.cf_chord_pair_det, c.cf_chord_lattice, c.cf_chord_conflicts);
    // The chord table's floats taken from the ring fix's readings of the same epoch (zero taken with the ring fix
    // armed would mean the reuse never connected).
    if (ctx.carry.ring_fix) {
        const RingFixChordFloats& rcf = ctx.carry.ring_fix->chord_floats;
        log->info("Network (chain frame): chord floats of {} station-epoch(s) taken from the ring fix's readings of "
                  "the same epoch, {} computed again (no reading, or another request).",
                  rcf.reused, rcf.recomputed);
    }
    {
        const int m = static_cast<int>(CarryMechanism::Eq34Shift);
        std::string sites;
        for (int i = 0; i < kCarrySites; ++i) {
            const long long n = ctx.counters.prm_ref_moved.site[i][m];
            if (n == 0) continue;
            sites += fmt::format("{}{} {}", sites.empty() ? "" : ", ",
                                 carrySiteSpec(static_cast<CarrySite>(i)).name, n);
        }
        log->info("Network (chain frame): values the chain shift moved, by site: {}.",
                  sites.empty() ? std::string("none") : sites);
    }
    if (ctx.knobs.trace_rpb_states) {
        if (c.cf_rpb_nees_n > 0)
            log->info("Network (chain frame): receiver phase-bias time-link NEES {:.3f} over {} "
                      "term(s) ({} trace row(s)).",
                      c.cf_rpb_nees_sum / static_cast<double>(c.cf_rpb_nees_n), c.cf_rpb_nees_n,
                      c.cf_rpb_rows);
        else
            log->info("Network (chain frame): receiver phase-bias time-link NEES: no time-linked "
                      "term ({} trace row(s); network.phase_datum_eq34_rpb_q_m2s is 0).",
                      c.cf_rpb_rows);
    }
    if (ctx.knobs.trace_pb_prehold)
        log->info("Network (chain frame): {} pre-hold phase-bias row(s) written.",
                  c.cf_pb_prehold_rows);
    log->info("Network (chain frame): {} CHAIN event row(s) written.", c.cf_events);
    return 0;
}

std::set<std::pair<std::string, std::string>> chainDeclaredKeys(const ChainEpochObs& obs) {
    std::set<std::pair<std::string, std::string>> out;
    for (const ChainReleaseObs& r : obs.releases)
        for (const std::string& sat : r.sats) out.insert({sat, r.signal});
    return out;
}

std::string chainDatumReceiverOf(const ChainEpochObs* obs, const std::string& station) {
    std::string out;
    if (obs == nullptr || !obs->armed) return out;
    for (const ChainComponentObs& c : obs->comps)
        if (c.r1 == station && c.stations.size() > 1 && !c.sys.empty() && out.find(c.sys.front()) == std::string::npos)
            out += c.sys.front();
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace GnssProcessor
