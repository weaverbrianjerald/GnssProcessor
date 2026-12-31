/**
 * @file RingFixDecide.cpp
 * @brief The ring fix's decision after the solve as named stages (see network/ar/RingFixDecide.hpp
 *        for their order; networkRingFixDecide in RingFixSeams.cpp calls them).
 */

#include "network/ar/RingFixDecide.hpp"
#include "network/emit/LinkIono.hpp"   // the link-ionosphere wire's integer flag

#include "common/GnssIdentity.hpp"            // constellationKey, systemOfSat
#include "config/GnssConfig.hpp"              // getNetworkConfig (network.parallel_ring_fix_readings)
#include "network/ar/ArcGraph.hpp"            // arcgraph::Dsu, CycleTerm, CycleLattice
#include "network/ar/RingFixHold.hpp"           // networkRingFixTraceResumeEdges (the suspensions' second edges)
#include "network/ar/RingFixScreen.hpp"         // the link ionosphere screen
#include "network/ar/RingFixTruthTree.hpp"      // ringFixTruthDecisions (simulation only)
#include "network/ar/RingFixWindow.hpp"         // ringFixSignNarrowLane, ringFixWindowResolution (the sign release)
#include "network/assembly/Contributions.hpp" // ContributionKind (the phase rows of a residual)
#include "network/assembly/RowClassify.hpp"   // rowTagAt, rowClassOfKind, rowObservationCode (the guard's code rows)
#include "network/qc/CrossSectionTest.hpp"       // crossSectionStandardize, crossSectionTailPooled (the cascade settle test)
#include "network/qc/StationAsk.hpp"             // stationAskTallyLink (the count behind a question to a station)
#include "network/qc/StationVerdict.hpp"         // stationVerdictTallyLink (rule K of the station verdict)
#include "network/diag/LiveRecord.hpp"        // LiveHolds (the live record's held links)
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"        // NetStation, StationAssembly, RelevelEpochState
#include "network/solve/ChainChordTable.hpp"  // chainAmbColumns, chainStationChordRows, chainChordFloats, chainWavelengthM
#include "network/solve/ChainFrame.hpp"       // ChainEpochObs, ChainChordCycle
#include "network/solve/Estimator.hpp"
#include "network/state/RunContext.hpp"
#include "rinex/MultiRinexSync.hpp"           // SyncedEpoch

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <optional>
#include <string_view>
#include <tuple>
#include <unordered_map>

namespace GnssProcessor {

// ---- The chord floats offered to the chain frame (RingFixChordFloats) ----------------------------

void ringFixChordFloatsOpen(RingFixChordFloats& m, int week, double tow) {
    m.have = true;
    m.week = week;
    m.tow = tow;
    m.by_station.clear();
}

void ringFixChordFloatsRecord(RingFixChordFloats& m, int station, std::size_t est_idx,
                              const std::vector<ChainChordRow>& rows, bool ok, const std::vector<char>& filled) {
    RingFixChordFloats::Station& s = m.by_station[station];
    s.est_idx = est_idx;
    s.ok = ok;
    s.filled = filled;
    s.keys.clear();
    s.vals.clear();
    s.keys.reserve(rows.size());
    s.vals.reserve(rows.size());
    for (const ChainChordRow& r : rows) {
        s.keys.emplace_back(r.sat, r.sig1, r.sig2);
        s.vals.push_back({r.float_cyc_1, r.float_cyc_2, r.q11, r.q12, r.q22});
    }
}

bool ringFixChordFloatsRecall(const RingFixChordFloats& m, int week, double tow, int station, std::size_t est_idx,
                              std::vector<ChainChordRow>& rows, std::vector<char>& filled, bool& ok) {
    if (!m.have || m.week != week || m.tow != tow) return false;
    const auto it = m.by_station.find(station);
    if (it == m.by_station.end()) return false;
    const RingFixChordFloats::Station& s = it->second;
    if (s.est_idx != est_idx || s.keys.size() != rows.size() || s.filled.size() != rows.size()) return false;
    for (std::size_t k = 0; k < rows.size(); ++k) {
        const auto& [sat, sig1, sig2] = s.keys[k];
        if (rows[k].sat != sat || rows[k].sig1 != sig1 || rows[k].sig2 != sig2) return false;
    }
    // The same request: what the call writes, written from the record (a row the call left unfilled keeps its values).
    for (std::size_t k = 0; k < rows.size(); ++k) {
        if (!s.filled[k]) continue;
        ChainChordRow& r = rows[k];
        r.float_cyc_1 = s.vals[k][0];
        r.float_cyc_2 = s.vals[k][1];
        r.q11 = s.vals[k][2];
        r.q12 = s.vals[k][3];
        r.q22 = s.vals[k][4];
    }
    filled = s.filled;
    ok = s.ok;
    return true;
}

namespace {

/// The post-fit residual (m) of the observation phase row on an ambiguity column, if one exists.
std::optional<double> phaseResidual(const StationAssembly& R, const Eigen::VectorXd& resid, Eigen::Index col) {
    if (col < 0 || col >= R.A_r.cols()) return std::nullopt;
    const Eigen::Index n = std::min<Eigen::Index>(R.A_r.rows(), static_cast<Eigen::Index>(R.row_tags.size()));
    for (Eigen::Index k = 0; k < n && k < resid.size(); ++k) {
        const ContributionKind kind = R.row_tags[static_cast<std::size_t>(k)].kind;
        if (kind != ContributionKind::DataPhase && kind != ContributionKind::DataPhaseSecond) continue;
        if (std::abs(R.A_r(k, col)) > 0.5) return resid(k);
    }
    return std::nullopt;
}

/// The post-fit residual (m) and the weight (1/m^2) of a station's data code rows, by satellite.
struct StationCodeRows {
    std::map<std::pair<std::string, std::string>, std::pair<double, double>> by_code;   ///< By code name.
    std::map<std::pair<std::string, char>, std::pair<double, double>>        by_band;   ///< By band digit, the first row.
};

/// The code rows of one station's assembly from its post-fit residuals (observed minus computed).
StationCodeRows stationCodeRows(const StationAssembly& R, const Eigen::VectorXd& resid) {
    StationCodeRows out;
    for (Eigen::Index row = 0; row < resid.size(); ++row) {
        const RowTag& tag = rowTagAt(R, row);
        const double w = row < R.w.size() ? R.w(row) : 1.0;
        if (rowClassOfKind(tag.kind, w) != NetRowClass::ObsCode || !tag.sat.valid()) continue;
        const std::string code = rowObservationCode(tag);
        if (code.size() < 2) continue;
        const std::string sat = tag.sat.str();
        out.by_code.emplace(std::make_pair(sat, code), std::make_pair(resid(row), w));
        out.by_band.emplace(std::make_pair(sat, code[1]), std::make_pair(resid(row), w));
    }
    return out;
}

/// The code row behind a phase signal: the code tracked with it ("L1C" -> "C1C"), else the first of its band.
std::optional<std::pair<double, double>> codeRowOf(const StationCodeRows& rows, const std::string& sat,
                                                   const std::string& phase) {
    if (phase.size() < 2) return std::nullopt;
    const auto exact = rows.by_code.find({sat, "C" + phase.substr(1)});
    if (exact != rows.by_code.end()) return exact->second;
    const auto band = rows.by_band.find({sat, phase[1]});
    if (band != rows.by_band.end()) return band->second;
    return std::nullopt;
}

const char* auditName(RingFixAudit a) {
    switch (a) {
        case RingFixAudit::Right:    return "right";
        case RingFixAudit::Wrong:    return "wrong";
        case RingFixAudit::Unlisted: return "unlisted";
    }
    return "?";
}

// ---- The re-attachment of untied satellites (network.ring_fix.reattach) ----

/// The parents in one band's trees this epoch, for the test that a station hangs below a satellite.
struct BandParents {
    std::map<std::string, int> sat_parent;       ///< Satellite -> the station its tree edge hangs it under.
    std::map<int, std::string> station_parent;   ///< Station (roster index) -> the satellite its tree edge hangs it under.
};

BandParents bandParents(const ChainEpochObs& obs, const std::string& ck, const std::string& signal) {
    BandParents p;
    for (const ChainEdgeObs& e : obs.edges) {
        if (e.signal != signal || constellationKey(systemOfSat(e.sat)) != ck) continue;
        if (e.sat_is_child) p.sat_parent[e.sat] = e.station;
        else                p.station_parent[e.station] = e.sat;
    }
    return p;
}

/// Whether a station hangs below a satellite in one band's trees: its chain of parents reaches the satellite.
bool hangsBelow(const BandParents& p, int station, const std::string& sat) {
    int cur = station;
    for (int step = 0; step < 1024; ++step) {
        const auto ps = p.station_parent.find(cur);
        if (ps == p.station_parent.end()) return false;
        if (ps->second == sat) return true;
        const auto pp = p.sat_parent.find(ps->second);
        if (pp == p.sat_parent.end()) return false;
        cur = pp->second;
    }
    return false;
}

/// This epoch's refused keeps (a re-host onto a held link whose entry check refused it) as events; cleared.
void reportKeepRefusals(NetworkRingFix& rf, const std::vector<NetStation>& stations, const GnssTime& t,
                        NetworkRunTraces& traces) {
    for (const auto& [id, v] : rf.keep_refusals) {
        const std::string sta = id.station >= 0 && static_cast<std::size_t>(id.station) < stations.size()
                                    ? stations[static_cast<std::size_t>(id.station)].name : std::string("none");
        const RingFixLink* L = nullptr;
        if (const auto it = rf.links.find(id); it != rf.links.end()) L = &it->second;
        traces.emitEvent(t, "RINGFIX", "keep_refused", id.sat, sta, std::nullopt, std::nullopt,
                         ringFixEntryVerdictName(v),
                         fmt::format("sig1={} sig2={} n1={} n2={}", id.sig1, id.sig2, L ? L->n1 : 0, L ? L->n2 : 0));
    }
    rf.keep_refusals.clear();
}

/// The election's outcomes of this epoch's moves as events, the applied moves into the watch, and every move the
/// election did not reach (its family not elected, or the satellite gone) counted as missed.
void reportUntiedOutcomes(NetworkRingFix& rf, const std::vector<NetStation>& stations, double now_s,
                          const GnssTime& t, NetworkRunTraces& traces) {
    const auto name = [&](int s) {
        return s >= 0 && static_cast<std::size_t>(s) < stations.size() ? stations[static_cast<std::size_t>(s)].name
                                                                       : std::string("none");
    };
    for (const RingFixUntiedOutcome& o : rf.untied_outcomes) {
        traces.emitEvent(t, "RINGFIX", o.applied ? "untied_applied" : "untied_missed", o.sat, name(o.station),
                         std::nullopt, std::nullopt, "chain",
                         fmt::format("family={} sig={} taken={}", o.family, o.signal, name(o.taken)));
        if (o.applied) rf.untied_moved_s[{o.family, o.sat}] = now_s;
    }
    rf.untied_outcomes.clear();
    for (const auto& [key, m] : rf.untied_moves) {
        ++rf.counters.untied_missed;
        traces.emitEvent(t, "RINGFIX", "untied_missed", key.second, name(m.station), std::nullopt, std::nullopt,
                         "chain", fmt::format("family={} sig={} taken=none (not elected)", m.family, key.first));
    }
    rf.untied_moves.clear();
}

/// One held family's re-attachment at one epoch, after its settled set: the watch on the moved satellites, the
/// dwell of the untied ones, and a move for every untied satellite past the dwell whose candidates agree.
/// @p rule_set is the settled rule's set before the wait (its components are the flagged piece), @p flagged the
/// set after the wait (the stream's flags).
void requestUntiedMoves(NetworkRingFix& rf, const std::string& ck, const std::string& s1, const std::string& s2,
                        const std::vector<std::pair<int, std::string>>& certified,
                        const std::map<std::string, int>& root_of_sat, const std::set<std::string>& rule_set,
                        const std::set<std::string>& flagged, const std::vector<RingFixDecideObs>& links,
                        const ChainEpochObs& obs, const std::vector<NetStation>& stations, double now_s,
                        const GnssTime& t, NetworkRunTraces& traces) {
    const std::string fam = ck + ":" + s1 + "/" + s2;
    for (auto it = rf.untied_moved_s.begin(); it != rf.untied_moved_s.end();) {
        if (it->first.first != fam) {
            ++it;
        } else if (flagged.count(it->first.second) != 0) {
            ++rf.counters.untied_flagged_after;
            it = rf.untied_moved_s.erase(it);
        } else if (now_s - it->second >= kRingFixReattachWatchS) {
            ++rf.counters.untied_unflagged_after;
            it = rf.untied_moved_s.erase(it);
        } else {
            ++it;
        }
    }
    // The ties and the flagged piece over the settled rule's graph (stations keep their roster index as id).
    arcgraph::Dsu dsu;
    std::map<std::string, int> sat_id;
    std::set<int> tied_stations;
    int next_id = 1 << 20;
    for (const auto& [sta, sat] : certified) {
        auto f = sat_id.find(sat);
        if (f == sat_id.end()) f = sat_id.emplace(sat, next_id++).first;
        arcgraph::dsuUnite(dsu, sta, f->second);
        tied_stations.insert(sta);
    }
    std::set<int> piece;
    for (const std::string& s : rule_set)
        if (const auto f = sat_id.find(s); f != sat_id.end()) piece.insert(arcgraph::dsuFind(dsu, f->second));
    const auto inPiece = [&](int sta) {
        return tied_stations.count(sta) != 0 && piece.count(arcgraph::dsuFind(dsu, sta)) != 0;
    };
    const BandParents p1 = bandParents(obs, ck, s1);
    const BandParents p2 = bandParents(obs, ck, s2);
    for (auto it = rf.untied_since_s.begin(); it != rf.untied_since_s.end();)
        it = it->first.first == fam && root_of_sat.count(it->first.second) == 0 ? rf.untied_since_s.erase(it)
                                                                                 : std::next(it);
    for (const auto& [sat, root] : root_of_sat) {
        (void)root;
        const std::pair<std::string, std::string> key{fam, sat};
        if (rule_set.count(sat) != 0 || sat_id.count(sat) != 0) {   // settled, or tied
            rf.untied_since_s.erase(key);
            continue;
        }
        auto since = rf.untied_since_s.emplace(key, now_s).first;
        if (now_s - since->second < kRingFixReattachDwellS) continue;
        if (const auto lm = rf.untied_last_move_s.find(key);
            lm != rf.untied_last_move_s.end() && now_s - lm->second < kRingFixReattachHoldoffS) {
            ++rf.counters.untied_held_off;   // moved within the hold-off: its links' window and persistence first
            continue;
        }
        std::vector<RingFixReattachCand> cands;
        for (const RingFixDecideObs& o : links) {
            if (o.id.sat != sat || o.id.sig1 != s1 || o.id.sig2 != s2 || !o.have_float) continue;
            if (!inPiece(o.id.station) || hangsBelow(p1, o.id.station, sat) || hangsBelow(p2, o.id.station, sat))
                continue;
            const auto L = rf.links.find(o.id);
            if (L == rf.links.end()) continue;
            const auto lt = rf.last_tree_s.find({o.id.station, o.id.sat});
            const double last_tree =
                lt == rf.last_tree_s.end() ? -std::numeric_limits<double>::infinity() : lt->second;
            if (!ringFixWindowOk(L->second, o, last_tree, now_s, rf.window_s)) continue;
            const RingFixGate g = ringFixGate(o.f1, o.f2, o.q11, o.q12, o.q22, o.lambda1, o.lambda2);
            if (!g.valid || g.sigma_if > kRingFixMaxSigmaCyc) continue;
            cands.push_back({o.id.station, g.n_if - static_cast<double>(g.n1),
                             (o.f1 - o.f2) - static_cast<double>(g.wl)});
        }
        const RingFixReattachPick pk = ringFixReattachChoice(cands);
        if (!pk.ok) {
            ++(pk.n < kRingFixReattachMinLinks ? rf.counters.untied_few
               : pk.converging                 ? rf.counters.untied_converging
                                               : rf.counters.untied_spread);
            continue;
        }
        const int station = cands[static_cast<std::size_t>(pk.index)].station;
        rf.untied_moves[{s1, sat}] = RingFixUntiedMove{station, fam};
        rf.untied_moves[{s2, sat}] = RingFixUntiedMove{station, fam};
        since->second = now_s;   // the dwell restarts after a move
        rf.untied_last_move_s[key] = now_s;
        ++rf.counters.untied_requests;
        const auto host = [&](const BandParents& p) {
            const auto h = p.sat_parent.find(sat);
            return h == p.sat_parent.end() ? std::string("-") : stations[static_cast<std::size_t>(h->second)].name;
        };
        traces.emitEvent(t, "RINGFIX", "untied_move", sat, stations[static_cast<std::size_t>(station)].name, std::nullopt,
                         std::nullopt, "chain",
                         fmt::format("family={} from={}/{} n={} med_if={:+.3f} med_wl={:+.3f} sd_if={:.3f} "
                                     "sd_wl={:.3f}",
                                     fam, host(p1), host(p2), pk.n, pk.med_if, pk.med_wl, pk.sd_if, pk.sd_wl));
    }
}

/// One family's settled set before and after the wait (settledSetOf).
struct SettledPick {
    std::set<std::string> rule_set;   ///< The rule's set (root or largest), before the wait.
    std::set<std::string> settled;    ///< The flagged set, after the wait.
    std::size_t open{0};              ///< Satellites of the rule's set told open: not flagged (network.ring_fix.open_level_unsettled).
    bool      switched{false};        ///< Rule largest: another component replaced a non-empty incumbent.
    long long side_changes{0};        ///< Rule largest, at a switch: the satellites in one of the two sets only.
};

/// The settled set of one family, the one rule of the pair and the cascade families: its tree's satellites tied to their
/// root (rule root) or the largest tied set (rule largest, followed through the incumbent under @p key), then the wait
/// on the raise (network.ring_fix.settled_wait_emissions, its run counts under @p key).  A satellite told open does not
/// reach the wait (network.ring_fix.open_level_unsettled); the rule's set and its incumbent keep it.
SettledPick settledSetOf(NetworkRingFix& rf, const std::string& key, const std::vector<std::pair<int, std::string>>& ties,
                         const std::map<std::string, int>& root_of_sat) {
    SettledPick out;
    if (!rf.settled_largest) {
        out.rule_set = ringFixSettledSats(ties, root_of_sat);
    } else {
        std::set<std::string> tree_sats;
        for (const auto& [sat, root] : root_of_sat) { (void)root; tree_sats.insert(sat); }
        std::set<std::string>& inc = rf.settled_incumbent[key];
        RingFixLargestSet pick = ringFixLargestSettledSet(ties, tree_sats, inc, kRingFixSettledMinSats,
                                                          kRingFixSettledHysteresis);
        out.switched = pick.switched;
        out.side_changes = pick.side_changes;
        inc = pick.sats;
        out.rule_set = std::move(pick.sats);
    }
    const std::set<std::string> in_set = ringFixWithoutOpenLevels(out.rule_set, rf.open_level.sats);
    out.open = out.rule_set.size() - in_set.size();
    out.settled = rf.settled_wait > 0 ? ringFixSettledWait(in_set, rf.settled_run[key], rf.settled_wait) : in_set;
    return out;
}

// ---- The cascades (network.ring_fix.cascade) ----

/// The cascade rows of one station: one per cascade and pair link held in this epoch's solve whose third and
/// reference signals have columns at the station and whose third band's arc is no tree edge, with the cascade and
/// the cascade link's identity beside each row (@p meta).
void cascadeStationRows(const NetworkRingFix& rf, int ii, const std::string& station_name, const ChainAmbColumns& cols,
                        const std::map<RingFixLinkId, bool>& held_before, const std::set<net::ArcTuple>& tree_arcs,
                        std::vector<ChainChordRow>& rows,
                        std::vector<std::pair<const RingFixCascade*, RingFixLinkId>>& meta) {
    for (const RingFixCascade& c : rf.cascades)
        for (const auto& [pid, P] : rf.links) {
            if (pid.station != ii || pid.sig1 != c.s1 || pid.sig2 != c.s2 || !P.held) continue;
            if (pid.sat.empty() || pid.sat[0] != c.letter) continue;
            const auto hb = held_before.find(pid);
            if (hb == held_before.end() || !hb->second) continue;   // held in this epoch's solve
            if (cols.count({pid.sat, c.s3}) == 0 || cols.count({pid.sat, c.ref}) == 0) continue;
            if (tree_arcs.count({ii, pid.sat, c.s3}) != 0) continue;   // a tree edge: the chain pins it
            ChainChordRow r;
            r.family = c.name;
            r.sig1 = c.ref;
            r.sig2 = c.s3;
            r.station = ii;
            r.station_name = station_name;
            r.sat = pid.sat;
            rows.push_back(r);
            meta.emplace_back(&c, RingFixLinkId{ii, pid.sat, c.ref, c.s3});
        }
}

/// Held cascade links not read this epoch: a tree edge of the third band leaves the held set (the chain pins it),
/// any other is absent (its gap runs).
void cascadeLinksNotRead(NetworkRingFix& rf, NetworkRunTraces& traces, const std::vector<NetStation>& stations,
                         const GnssTime& t, double now_s, const std::set<net::ArcTuple>& tree_arcs,
                         const std::set<RingFixLinkId>& cascade_seen) {
    for (auto& [id, CL] : rf.cascade_links) {
        if (!CL.held || cascade_seen.count(id) != 0) continue;
        const RingFixCascade* c = rf.cascadeOf(id);
        if (c == nullptr) continue;
        if (tree_arcs.count({id.station, id.sat, id.sig2}) != 0) {
            CL.held = false;
            ++rf.cascade_counters[c->name].to_tree;
            if (rf.settled_flags_on) rf.certified_edges.insert({id.station, id.sat, id.sig2});
            traces.emitEvent(t, "RINGFIX", "cascade_to_tree", id.sat, stations[static_cast<std::size_t>(id.station)].name,
                             std::nullopt, std::nullopt, "chain",
                             fmt::format("cascade={} n3={}", c->name, CL.n3));
            continue;
        }
        if (CL.absent_since_s < 0.0) CL.absent_since_s = now_s;
    }
}

/// Stamps the epoch on the links that are tree edges of it (their event window opens when they leave the tree).
/// Only a tree edge of the link's own bands counts: an arc that is a tree edge of another
/// family (a third band's one-band tree) is not a tree link of the pair, and stamping it would refuse the
/// pair link on that arc for as long as the other tree keeps it.  With every chain family a considered
/// pair (dual frequency), every edge stamps.
void stampTreeEdges(NetworkRingFix& rf, const ChainEpochObs& obs, double now_s) {
    for (const ChainEdgeObs& e : obs.edges)
        if (rf.signalOfConsideredPair(e.sys, e.signal)) rf.last_tree_s[{e.station, e.sat}] = now_s;
}

}  // namespace

void networkRingFixDecideReports(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the untied moves and outcomes, the refused keeps
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX untied and keep_refused events
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (rf.reattach) reportUntiedOutcomes(rf, stations, now_s, t, traces);
    if (!rf.keep_refusals.empty()) reportKeepRefusals(rf, stations, t, traces);
}

void networkRingFixWithheldEpoch(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    const ChainEpochObs* obs = ep.events.phase_datum.chain.get();
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (!run.ctx.carry.ring_fix || obs == nullptr || !obs->armed) return;
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the last tree and chord times, the counter
    stampTreeEdges(rf, *obs, now_s);
    std::set<net::ArcTuple> tree_arcs;
    for (const ChainEdgeObs& e : obs->edges) tree_arcs.insert({e.station, e.sat, e.signal});
    std::vector<std::optional<ChainAmbColumns>> cols(asm_res.size());   // formed at a station's first link
    rf.counters.withheld_links_kept += ringFixPresentAtWithheldEpoch(rf, now_s, [&](const RingFixLinkId& id) {
        if (id.station < 0 || static_cast<std::size_t>(id.station) >= asm_res.size()) return false;
        if (tree_arcs.count({id.station, id.sat, id.sig1}) != 0 || tree_arcs.count({id.station, id.sat, id.sig2}) != 0)
            return false;
        std::optional<ChainAmbColumns>& c = cols[static_cast<std::size_t>(id.station)];
        if (!c) c = chainAmbColumns(asm_res[static_cast<std::size_t>(id.station)]);
        return c->count({id.sat, id.sig1}) != 0 && c->count({id.sat, id.sig2}) != 0;
    });
}

RingFixDecideChain networkRingFixDecideChain(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the last tree times
    const ChainEpochObs& obs = *ep.events.phase_datum.chain;
    const RelevelEpochState& relevel = ep.events.slip.relevel;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    RingFixDecideChain chain;
    std::set<net::ArcTuple>& tree_arcs = chain.tree_arcs;
    std::set<std::string>& chain_signals = chain.chain_signals;
    std::map<std::string, std::map<std::string, std::string>>& root_of = chain.root_of;
    std::map<net::ArcTuple, const ChainChordCycle*>& cyc_of = chain.cyc_of;
    std::map<std::string, RingFixTree> trees;
    for (const ChainEdgeObs& e : obs.edges) {
        tree_arcs.insert({e.station, e.sat, e.signal});
        chain_signals.insert(e.sys + "|" + e.signal);
        trees[e.group].edges.emplace_back(e.child, e.parent, e.depth);
        root_of[e.group][e.child] = e.r1;
        root_of[e.group][e.parent] = e.r1;
    }
    stampTreeEdges(rf, obs, now_s);
    for (const ChainChordCycle& c : obs.chords) {
        cyc_of[{c.station, c.sat, c.signal}] = &c;
        trees[ringFixGroupOf(c.sat, c.signal)].chords.emplace_back(chainVertexKey(c.station), chainVertexKey(c.sat));
    }
    std::map<std::string, std::set<std::pair<std::string, std::string>>> held_by_group;
    for (const auto& [id, L] : rf.links)
        if (L.held)
            held_by_group[ringFixGroupOf(id.sat, id.sig1)].insert({chainVertexKey(id.station), chainVertexKey(id.sat)});
    for (const auto& [g, tree] : trees) chain.rings[g] = ringFixRings(tree, held_by_group[g]);
    chain.latched = ringFixLatchedArcs(relevel);
    return chain;
}

namespace {

/// The keys and values of one chord triple (satellite, band-1 signal, band-2 signal) that do not depend on the
/// station: built at the triple's first row in the epoch and read by every station's row of it, in place of
/// rebuilding them row by row.  Each is the value the row computed before: the same function of the same texts.
struct RingFixRowKeys {
    std::string sys_key;               ///< constellationKey(systemOfSat(sat)) ("G").
    std::string family;                ///< The pair family "G:L1C/L2W", the key of the pair counters.
    bool        considered{false};     ///< rf.pairConsidered(sys_key, sig1, sig2).
    long long*  pair_count{nullptr};   ///< Its pair_link_epochs counter, fetched (and created) at its first
                                       ///< considered row, as the row's operator[] did.
    double      lambda1{0.0};          ///< chainWavelengthM(sat, sig1).
    double      lambda2{0.0};          ///< chainWavelengthM(sat, sig2).
    std::string sat_vertex;            ///< chainVertexKey(sat).
    /// rings.find(ringFixGroupOf(sat, sig1)).
    decltype(RingFixDecideChain::rings)::const_iterator ring_group;
    /// root_of.find(ringFixGroupOf(sat, sig1)).
    decltype(RingFixDecideChain::root_of)::const_iterator root_group;
};

/// The epoch's keys of a chord row's triple, built at the triple's first row.
/// @param keys    The epoch's keys by triple (filled here).
/// @param scratch Storage for the lookup text (overwritten).
/// @param r       The chord row.
/// @param rf      The ring fix (its pair list).
/// @param chain   The chain this epoch (its rings and roots, unchanged while the readings run).
/// @return The triple's keys.
RingFixRowKeys& ringFixRowKeysOf(std::unordered_map<std::string, RingFixRowKeys>& keys, std::string& scratch,
                                 const ChainChordRow& r, const NetworkRingFix& rf, const RingFixDecideChain& chain) {
    scratch.assign(r.sat);
    scratch += '|';
    scratch += r.sig1;
    scratch += '|';
    scratch += r.sig2;
    const auto found = keys.find(scratch);
    if (found != keys.end()) return found->second;
    RingFixRowKeys k;
    k.sys_key = constellationKey(systemOfSat(r.sat));
    k.family = k.sys_key + ":" + r.sig1 + "/" + r.sig2;
    k.considered = rf.pairConsidered(k.sys_key, r.sig1, r.sig2);
    k.lambda1 = chainWavelengthM(r.sat, r.sig1);
    k.lambda2 = chainWavelengthM(r.sat, r.sig2);
    k.sat_vertex = chainVertexKey(r.sat);
    const std::string g = ringFixGroupOf(r.sat, r.sig1);
    k.ring_group = chain.rings.find(g);
    k.root_group = chain.root_of.find(g);
    return keys.emplace(scratch, std::move(k)).first->second;
}

/// True when the readings loop takes every station's chord readings computed ahead in parallel: the key
/// network.parallel_ring_fix_readings, with the per-station parallel path active (more than one thread) and
/// Eigen pinned to one thread for the epoch.
/// @param run The run (its configuration and setup).
bool ringFixReadingsParallel(const NetworkRun& run) {
    return run.config.getNetworkConfig().parallel_ring_fix_readings && run.setup.parallel_on
           && run.setup.n_threads > 1 && Eigen::nbThreads() == 1;
}

}  // namespace

RingFixDecideReadings networkRingFixDecideReadings(NetworkRun& run, const NetworkEpoch& ep,
                                                   const RingFixDecideChain& chain) {
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the excluded-chord and audit-file counters, the chord-float record
    const std::vector<NetStation>& stations = run.setup.stations;
    const NetworkEstimator& est = run.engines.est;
    const net::ArcTable& arc_rows = run.ctx.entities.arcs;
    const net::SatTable& sat_rows = run.ctx.entities.sats;
    const arcgraph::CycleLattice& lattice = run.ctx.carry.ar_lattice.lattice;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::set<net::ArcTuple>& tree_arcs = chain.tree_arcs;
    const std::set<std::string>& chain_signals = chain.chain_signals;
    const std::map<std::string, std::map<std::string, std::string>>& root_of = chain.root_of;
    const std::map<net::ArcTuple, const ChainChordCycle*>& cyc_of = chain.cyc_of;
    const auto& rings = chain.rings;
    const std::set<net::ArcTuple>& latched = chain.latched;
    const std::vector<std::vector<PppObservation>>& modeled = ep.pass_a.modeled;   // elevations: sign, post-fit monitor
    const bool readings_ahead = ringFixReadingsParallel(run);   // network.parallel_ring_fix_readings, active
    const int n_threads = run.setup.n_threads;
    // ---- End of the bindings ----
    RingFixDecideReadings out;
    std::vector<RingFixDecideObs>& links = out.links;
    std::map<RingFixLinkId, RingFixGate>& gate_of = out.gate_of;   // the trace's gate reading of every link with a float
    // Each station's chord floats are recorded for the chain frame's chord table of this epoch, which asks the
    // same of the same estimator after the solve (network/ar/RingFix.hpp, RingFixChordFloats).
    ringFixChordFloatsOpen(rf.chord_floats, t.week, t.tow);
    const ChainConfiguredPairs* extra_pairs = rf.formedPairs();
    // network.parallel_ring_fix_readings: every station's chord rows, reconstruction and chord floats computed
    // ahead in parallel, each into its own slot, on the kernel and a datum frame built once; the loop below
    // reads the slots in station order and keeps every write (the record, the counters, the readings).
    const NetworkNormalEquations& kernel = est.normals();
    std::vector<ChainChordStationAhead> ahead;
    if (readings_ahead) {
        Eigen::MatrixXd frame_scratch;
        const ChainChordAheadInputs in{kernel, est.datumFrameShared(plan.shared_datum, frame_scratch), x_s, stations,
                                       asm_res, est_index_of, tree_arcs, chain_signals, extra_pairs};
        chainChordStationsAhead(in, n_threads, ahead);
    }
    // The keys of each chord triple, built once in the epoch (at its first row) and read by every station.
    std::unordered_map<std::string, RingFixRowKeys> row_keys;
    std::string row_key_text;
    for (std::size_t i = 0; i < stations.size() && i < asm_res.size() && i < est_index_of.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const int ii = static_cast<int>(i);
        const std::string station_vertex = chainVertexKey(ii);
        const StationAssembly& R = asm_res[i];
        ChainAmbColumns cols;
        std::vector<ChainChordRow> rows;
        std::vector<char> filled;
        Eigen::VectorXd xr;
        bool station_ok = false;
        if (readings_ahead) {
            ChainChordStationAhead& a = ahead[i];
            ++rf.counters.readings_ahead_stations;
            // The kernel calls in the section timers' count; the region's wall stays in the block's net.
            if (kernel.perfTiming())
                for (int c = 0; c < a.kernel_calls; ++c) kernel.accumulateCovConsumer(0.0);
            if (a.error) std::rethrow_exception(a.error);
            cols = std::move(a.cols);
            rows = std::move(a.rows);
            if (rows.empty()) continue;
            filled = std::move(a.filled);
            xr = std::move(a.xr);
            station_ok = a.ok;
        } else {
            cols = chainAmbColumns(R);
            rows = chainStationChordRows(ii, stations[i].name, cols, tree_arcs, chain_signals, extra_pairs);
            if (rows.empty()) continue;
            station_ok = chainChordFloats(est, static_cast<std::size_t>(est_index_of[i]), x_s, plan.shared_datum,
                                          cols, rows, filled, &xr);
        }
        ringFixChordFloatsRecord(rf.chord_floats, ii, static_cast<std::size_t>(est_index_of[i]), rows, station_ok,
                                 filled);
        // A question bars the station's new integers to its first ordinary window (network.station_verdict_ask).
        const net::StationVerdictRecord* verdict =
            run.ctx.knobs.station_ask != StationAskForm::Off
                ? net::get(run.ctx.entities.stations, StationId{ii}, &net::StationState::verdict)
                : nullptr;
        Eigen::VectorXd resid;
        bool resid_formed = false;
        // Near-null code rows (network.ring_fix.nn_guard, monitor, re-validation): (satellite, band) -> O - C (m).
        std::map<std::pair<std::string, char>, double> code_resid;
        bool code_formed = false;
        // The window test's code rows (network.ring_fix.wl_window_test), formed at the station's first link that asks.
        std::optional<StationCodeRows> window_codes;
        for (std::size_t r_i = 0; r_i < rows.size(); ++r_i) {
            const ChainChordRow& r = rows[r_i];
            RingFixRowKeys& k = ringFixRowKeysOf(row_keys, row_key_text, r, rf, chain);
            if (!k.considered) {
                ++rf.counters.excluded_link_epochs;   // never decided, held or traced
                rf.counters.excluded_families.add(k.family);
                continue;
            }
            if (!rf.pairs.empty()) {
                if (k.pair_count == nullptr) k.pair_count = &rf.counters.pair_link_epochs[k.family];
                ++*k.pair_count;
            }
            RingFixDecideObs o;
            o.id = {ii, r.sat, r.sig1, r.sig2};
            o.asked = verdict != nullptr && !r.sat.empty() && verdict->ask.barredFor(r.sat.front());
            o.one_an_epoch = verdict != nullptr && !r.sat.empty() && verdict->ask.easing() && verdict->ask.names(r.sat.front());
            o.lambda1 = k.lambda1;
            o.lambda2 = k.lambda2;
            o.have_float = station_ok && filled[r_i] != 0;
            if (o.have_float) {
                o.f1 = r.float_cyc_1; o.f2 = r.float_cyc_2;
                o.q11 = r.q11; o.q12 = r.q12; o.q22 = r.q22;
                gate_of[o.id] = ringFixGate(o.f1, o.f2, o.q11, o.q12, o.q22, o.lambda1, o.lambda2,
                                            rf.sigma_scale, rf.max_frac_cyc);
            }
            if (k.ring_group != rings.end()) {
                const auto ri = k.ring_group->second.find({station_vertex, k.sat_vertex});
                if (ri != k.ring_group->second.end()) { o.ring = ri->second.ring; o.candidate = ri->second.candidate; }
            }
            if (k.root_group != root_of.end()) {
                const auto v = k.root_group->second.find(station_vertex);
                if (v != k.root_group->second.end()) o.root = v->second;
            }
            const auto cy1 = cyc_of.find({ii, r.sat, r.sig1});
            if (cy1 != cyc_of.end()) o.have_lat1 = chainLatticeChordInteger(lattice, *cy1->second, o.lat1);
            const auto cy2 = cyc_of.find({ii, r.sat, r.sig2});
            if (cy2 != cyc_of.end()) o.have_lat2 = chainLatticeChordInteger(lattice, *cy2->second, o.lat2);
            if (rf.truth) {
                long long n1 = 0, n2 = 0;
                const auto trueOf = [&](const std::string& sig, long long& n) {
                    const auto cy = cyc_of.find({ii, r.sat, sig});
                    if (cy == cyc_of.end()) return false;
                    std::vector<std::tuple<int, std::string, std::string, int>> terms;
                    for (const arcgraph::CycleTerm& term : cy->second->cycle.terms)
                        terms.emplace_back(term.arc.station.index, term.arc.sat.str(), sig, term.coeff);
                    return ringFixTruthFrameInteger(*rf.truth, terms, cy->second->pin_sum_cyc,
                                                    cy->second->pins_integer, now_s, t.tow, n);
                };
                const bool h1 = trueOf(r.sig1, n1), h2 = trueOf(r.sig2, n2);
                o.have_truth = h1 && h2;
                o.truth1 = n1;
                o.truth2 = n2;
                if (!rf.audit.empty()) {
                    const auto check = [&](bool have, const std::string& sig, long long n) {
                        if (!have) return;
                        const auto f = rf.audit.find({stations[i].name, r.sat, sig});
                        if (f == rf.audit.end()) return;
                        ++rf.counters.truth_file_checked;
                        if (f->second != n) ++rf.counters.truth_file_mismatch;
                    };
                    check(h1, r.sig1, n1);
                    check(h2, r.sig2, n2);
                }
            }
            const LocalCarry* lc1 = net::getArc(arc_rows, net::ArcTuple{ii, r.sat, r.sig1}, &net::ArcState::amb);
            const LocalCarry* lc2 = net::getArc(arc_rows, net::ArcTuple{ii, r.sat, r.sig2}, &net::ArcState::amb);
            o.carry_ok = lc1 != nullptr && lc2 != nullptr;
            o.relevel1_s = lc1 != nullptr ? lc1->relevel_s : 0.0;
            o.relevel2_s = lc2 != nullptr ? lc2->relevel_s : 0.0;
            o.latched = latched.count({ii, r.sat, r.sig1}) > 0 || latched.count({ii, r.sat, r.sig2}) > 0;
            if (const double* ce = net::getSat(sat_rows, r.sat, &net::SatelliteState::code_ref_event_s))
                o.code_event_s = *ce;
            const auto held_it = rf.links.find(o.id);
            if (held_it != rf.links.end() && held_it->second.held && station_ok
                && R.A_s.cols() == x_s.size() && xr.size() == R.A_r.cols()) {
                if (!resid_formed) {
                    resid = R.y - R.A_s * x_s - R.A_r * xr;   // post-fit O - C
                    resid_formed = true;
                }
                const std::optional<double> r1 = phaseResidual(R, resid, cols.at({r.sat, r.sig1}).first);
                const std::optional<double> r2 = phaseResidual(R, resid, cols.at({r.sat, r.sig2}).first);
                if (r1 && r2 && o.lambda2 > o.lambda1 && o.lambda1 > 0.0) {
                    const double l1s = o.lambda1 * o.lambda1, l2s = o.lambda2 * o.lambda2;
                    o.have_resid = true;
                    o.resid_if_m = (l2s * *r1 - l1s * *r2) / (l2s - l1s);
                    // The sign release's narrow-lane projection, from the residuals at the resolution of
                    // network_pf_rows.csv, and the elevation, which the post-fit monitor reads as well.
                    if ((rf.sign_release || rf.postfit_monitor) && i < modeled.size()) {
                        for (const PppObservation& m : modeled[i]) {
                            if (m.satellite != r.sat) continue;
                            o.have_b = true;
                            o.b_m = ringFixSignNarrowLane(ringFixWindowResolution(*r1), ringFixWindowResolution(*r2),
                                                          o.lambda1, o.lambda2);
                            o.elev_deg = m.elevation;
                            break;
                        }
                    }
                }
                if (rf.nn_guard || rf.entry_revalidate || rf.nn_monitor) {
                    if (!code_formed) {
                        for (Eigen::Index row = 0; row < resid.size(); ++row) {
                            const RowTag& tag = rowTagAt(R, row);
                            const double w = row < R.w.size() ? R.w(row) : 1.0;
                            if (rowClassOfKind(tag.kind, w) != NetRowClass::ObsCode || !tag.sat.valid()) continue;
                            const std::string code = rowObservationCode(tag);
                            if (code.size() < 2) continue;
                            code_resid.emplace(std::make_pair(tag.sat.str(), code[1]), resid(row));
                        }
                        code_formed = true;
                    }
                    const auto c1 = code_resid.find({r.sat, r.sig1.size() > 1 ? r.sig1[1] : '?'});
                    const auto c2 = code_resid.find({r.sat, r.sig2.size() > 1 ? r.sig2[1] : '?'});
                    if (c1 != code_resid.end() && c2 != code_resid.end() && o.lambda2 > o.lambda1 && o.lambda1 > 0.0) {
                        const double g = (o.lambda2 * o.lambda2) / (o.lambda1 * o.lambda1);   // f1^2 / f2^2
                        o.have_code = true;
                        o.code_gf_m = c1->second - c2->second;
                        o.code_if_m = (g * c1->second - c2->second) / (g - 1.0);
                    }
                }
            }
            // The window test (network.ring_fix.wl_window_test): the wide lane this epoch's two codes give a link by
            // themselves, for every link with a float that is not held.
            if (rf.wl_window.mode != RingFixWlWindowMode::Off && o.have_float
                && (held_it == rf.links.end() || !held_it->second.held) && R.A_s.cols() == x_s.size()
                && xr.size() == R.A_r.cols()) {
                if (!resid_formed) {
                    resid = R.y - R.A_s * x_s - R.A_r * xr;   // post-fit O - C
                    resid_formed = true;
                }
                if (!window_codes) window_codes = stationCodeRows(R, resid);
                const auto c1 = codeRowOf(*window_codes, r.sat, r.sig1);
                const auto c2 = codeRowOf(*window_codes, r.sat, r.sig2);
                if (c1 && c2)
                    o.wl_epoch = ringFixWlEpoch(o.f1, o.f2, o.lambda1, o.lambda2, c1->first, c1->second, c2->first,
                                                c2->second);
            }
            links.push_back(o);
        }
    }
    return out;
}

RingFixDecideAudit networkRingFixDecideAudit(NetworkRun& run, const RingFixDecideReadings& readings) {
    // ---- From the run ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the links' audit flags, the audit counters
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<RingFixDecideObs>& links = readings.links;
    // ---- End of the bindings ----
    RingFixDecideAudit out;
    std::map<RingFixLinkId, RingFixAudit>& truth_of = out.truth_of;
    std::map<RingFixLinkId, RingFixAudit>& audit_of = out.audit_of;
    std::map<RingFixLinkId, bool>& held_before = out.held_before;
    if (rf.truth) {
        std::map<RingFixLinkId, const RingFixDecideObs*> obs_of;
        for (const RingFixDecideObs& o : links) obs_of[o.id] = &o;
        for (auto& [id, L] : rf.links) {
            if (!L.held) continue;
            const auto o = obs_of.find(id);
            if (o == obs_of.end() || !o->second->have_truth) { ++rf.counters.truth_none; continue; }
            const bool right = o->second->trueAt(L.n1, L.n2);
            truth_of[id] = right ? RingFixAudit::Right : RingFixAudit::Wrong;
            if (right) ++rf.counters.truth_right;
            else ++rf.counters.truth_wrong;
            if (!right && o->second->truth_tied) ++rf.counters.truth_tied;
        }
    }
    for (auto& [id, L] : rf.links) {
        if (!L.held) continue;
        const std::string name = ringFixStationName(stations, id.station);
        const RingFixAudit a = rf.audit.empty() ? RingFixAudit::Unlisted
                                                : ringFixAuditLink(rf.audit, name, id, L.n1, L.n2);
        audit_of[id] = a;
        L.wrong_now = a == RingFixAudit::Wrong;
        if (a == RingFixAudit::Right) ++rf.counters.audit_right;
        else if (a == RingFixAudit::Wrong) ++rf.counters.audit_wrong;
        else ++rf.counters.audit_unlisted;
    }
    for (const RingFixDecideObs& o : links) {
        const auto it = rf.links.find(o.id);
        held_before[o.id] = it != rf.links.end() && it->second.held;
    }
    return out;
}

void networkRingFixDecideLiveHolds(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings,
                                   const RingFixDecideAudit& audit) {
    // ---- From the run and the epoch ----
    NetworkRunTraces& traces = run.traces;   // written: the live record's held-links note
    const GnssTime& t = ep.se.time;
    const std::vector<RingFixDecideObs>& links = readings.links;
    const std::map<RingFixLinkId, bool>& held_before = audit.held_before;
    // ---- End of the bindings ----
    if (!traces.live_record.on()) return;
    LiveHolds holds;
    for (const RingFixDecideObs& o : links) {
        if (!o.have_float) continue;
        const auto h = held_before.find(o.id);
        holds.add(o.id.sat.substr(0, 1) + "|" + o.id.sig1 + "+" + o.id.sig2, o.id.station, o.id.sat,
                  h != held_before.end() && h->second);
    }
    traces.live_record.noteHolds(t, std::move(holds));
}

std::vector<RingFixEvent> networkRingFixDecideLinks(NetworkRun& run, const NetworkEpoch& ep,
                                                    const RingFixDecideReadings& readings) {
    if (!run.ctx.carry.ring_fix) return {};   // the gate, before the bindings read the ring fix's state
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the links, the decision counters
    NetworkRunTraces& traces = run.traces;          // written: hold, would_hold, wl_window_wait, sign_physical, bar_end
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const std::vector<RingFixDecideObs>& links = readings.links;
    // ---- End of the bindings ----
    std::vector<RingFixResumeEdge> resume_edges;   // network.ring_fix.resume_response "revalidate": cleared suspensions
    RingFixScreenEpoch screen = networkRingFixScreenOpen(run, ep);   // network.ring_fix.link_iono_screen; off: empty
    std::vector<RingFixEvent> events = ringFixDecideStep(rf, links, now_s, &resume_edges, &screen);
    networkRingFixTraceResumeEdges(run, ep, resume_edges);
    networkRingFixScreenAct(run, ep, screen, events);
    const std::map<RingFixLinkId, bool> right = ringFixTruthDecisions(rf, readings, events);   // simulation only, else empty
    for (const RingFixEvent& ev : events) {
        if (ev.wl_due)   // network.ring_fix.wl_window_test: a decision due by the other tests starts to wait
            traces.emitEvent(t, "RINGFIX", "wl_window_wait", ev.id.sat, ringFixStationName(stations, ev.id.station),
                             ev.wl_window.log_odds, rf.wl_window.min_log_odds, "wait",
                             fmt::format("sig1={} sig2={} n1={} n2={} wl={} sigma_wl={:.3f} wl_window={} wl_epochs={}",
                                         ev.id.sig1, ev.id.sig2, ev.gate.n1, ev.gate.n2, ev.gate.wl, ev.gate.sigma_wl,
                                         ringFixWlVerdictText(ev.wl_window), ev.wl_window.epochs));
        if (ev.kind != RingFixEvent::Kind::Hold) continue;
        const std::string name = ringFixStationName(stations, ev.id.station);
        const RingFixAudit a = rf.audit.empty() ? RingFixAudit::Unlisted
                                                : ringFixAuditLink(rf.audit, name, ev.id, ev.gate.n1, ev.gate.n2);
        if (!ev.log_only) {
            if (a == RingFixAudit::Wrong) ++rf.counters.decided_wrong;
            else if (a == RingFixAudit::Right) ++rf.counters.decided_right;
        }
        std::string truth_tok;
        if (rf.truth) {
            const auto r = right.find(ev.id);
            const bool known = r != right.end();
            const bool off = known && !r->second;
            if (ev.log_only) {
                if (known) ++(off ? rf.counters.log_truth_wrong : rf.counters.log_truth_right);
            } else if (off) {
                ++rf.counters.decided_truth_wrong;
            }
            truth_tok = !known ? " truth=none" : off ? " truth=WRONG" : " truth=right";
        }
        traces.emitEvent(t, "RINGFIX", ev.log_only ? "would_hold" : "hold", ev.id.sat, name, ev.gate.sigma_if,
                         kRingFixMaxSigmaCyc, ev.oracle ? "oracle" : "decide",
                         fmt::format("sig1={} sig2={} ring={} n1={} n2={} wl={} frac_if={:.3f} sigma_if={:.3f} "
                                     "frac_wl={:.3f} rule={} audit={}",
                                     ev.id.sig1, ev.id.sig2, rf.links.at(ev.id).ring, ev.gate.n1, ev.gate.n2,
                                     ev.gate.wl, ev.gate.frac_if, ev.gate.sigma_if, ev.gate.frac_wl,
                                     ringFixRuleName(rf.rule), auditName(a))
                             + (rf.order == RingFixOrder::Certain ? " order=certain" : "")
                             + (rf.gate_rule == RingFixGateRule::Odds
                                    ? fmt::format(" gate=odds log_odds_if={:.2f} log_odds_wl={:.2f}",
                                                  ev.gate.log_odds_if, ev.gate.log_odds_wl)
                                    : std::string())
                             + (rf.wl_window.mode == RingFixWlWindowMode::Off || ev.oracle
                                    ? std::string()
                                    : fmt::format(" wl_window={} wl_epochs={}{}", ringFixWlVerdictText(ev.wl_window),
                                                  ev.wl_window.epochs,
                                                  rf.wl_window.mode == RingFixWlWindowMode::Count
                                                      ? (ev.wl_ready ? " wl_ready=1" : " wl_ready=0")
                                                      : ev.wl_waited_s < 0.0
                                                          ? std::string()
                                                          : fmt::format(" wl_waited={:.0f} wl_lane={}", ev.wl_waited_s,
                                                                        ev.wl_other_lane ? "other" : "same")))
                             + truth_tok
                             + (ev.after_sign == RingFixAfterSign::None ? std::string()
                                : ev.after_sign == RingFixAfterSign::Same ? std::string(" after_sign=same")
                                                                         : std::string(" after_sign=other")));
        if (ev.after_sign == RingFixAfterSign::Same)
            traces.emitEvent(t, "RINGFIX", "sign_physical", ev.id.sat, name, std::nullopt, std::nullopt, "physical",
                             fmt::format("sig1={} sig2={} n1={} n2={} frac_if={:.3f} sigma_if={:.3f}{}", ev.id.sig1,
                                         ev.id.sig2, ev.gate.n1, ev.gate.n2, ev.gate.frac_if, ev.gate.sigma_if,
                                         truth_tok));
    }
    // The sign release's bars that ran out this epoch (network.ring_fix.sign_release): each once, with whether the
    // link is held on other integers and whether its next decision is still to come.
    if (rf.sign_release) {
        for (auto& [id, L] : rf.links) {
            if (!L.sign_bar || now_s < L.barred_until_s) continue;
            L.sign_bar = false;
            ++rf.window.sign.bars_ended;
            traces.emitEvent(t, "RINGFIX", "bar_end", id.sat, ringFixStationName(stations, id.station), std::nullopt,
                             std::nullopt, L.held ? "held_other" : (L.sign_pending ? "pending" : "decided"),
                             fmt::format("sig1={} sig2={} bar={}/{}{}", id.sig1, id.sig2, L.barred_n1, L.barred_n2,
                                         L.held ? fmt::format(" held={}/{}", L.n1, L.n2) : std::string()));
        }
    }
    return events;
}

namespace {

/// The cut certification (network.ring_fix.cascade_cut_certify), after the cascade decisions of the epoch: the
/// crossing links each cut released at the hold stage, read in this solve with their carries re-open, test the moved
/// side's step (ringFixCutCertify).  Certified, every link read is held again at its integers at once and its trace row
/// becomes "decided" with cause "certified"; otherwise the links stay released and decide as any released link.
/// Both edges are RINGFIX events (cascade_cut_certify / cascade_cut_refused) naming the cut's entry edge, its links
/// with their departures, k, its standard error and the statistics.
template <class TrueOf3>
void certifyCascadeCuts(NetworkRingFix& rf, NetworkRunTraces& traces, const std::vector<NetStation>& stations,
                        const GnssTime& t, double now_s, const net::ArcTable& arc_rows, const TrueOf3& trueOf3,
                        std::vector<RingFixCascadeTraceRow>& cascade_trace) {
    std::map<RingFixLinkId, std::size_t> trace_of;
    for (std::size_t k = 0; k < cascade_trace.size(); ++k) trace_of[cascade_trace[k].id] = k;
    std::map<std::pair<int, std::string>, std::vector<RingFixLinkId>> groups;   // (cut, cascade) -> its links
    for (const auto& [id, cand] : rf.cut_cands)
        if (const RingFixCascade* c = rf.cascadeOf(id)) groups[{cand.cut, c->name}].push_back(id);
    for (const auto& [key, ids] : groups) {
        const RingFixCascade& c = *rf.cascadeOf(ids.front());
        RingFixCascadeCounters& CC = rf.cascade_counters[c.name];
        const RingFixCutCandidate& head = rf.cut_cands.at(ids.front());
        std::vector<RingFixLinkId> read;
        std::vector<double> d, sg;
        for (const RingFixLinkId& id : ids) {
            const auto ti = trace_of.find(id);
            if (ti == trace_of.end() || rf.cascade_links.at(id).held) continue;   // not read, or decided again
            const RingFixCascadeTraceRow& tr = cascade_trace[ti->second];
            if (!tr.have_float || !tr.gate.valid) continue;
            read.push_back(id);
            d.push_back((tr.f_ref - tr.f3) - static_cast<double>(tr.n_ref - rf.cut_cands.at(id).n3));
            sg.push_back(tr.gate.sigma);
        }
        const RingFixCutCertify v = ringFixCutCertify(d, sg, rf.sigma_scale, rf.cascade_cut_alpha);
        ++CC.cut_cert_cuts;
        std::string links;
        for (std::size_t j = 0; j < read.size(); ++j)
            links += fmt::format("{}{}/{}:{:.3f}", j == 0 ? "" : ";",
                                 stations[static_cast<std::size_t>(read[j].station)].name, read[j].sat, d[j]);
        const std::string entry = head.entry_station >= 0
                                      ? stations[static_cast<std::size_t>(head.entry_station)].name
                                      : std::string();
        const std::string detail = fmt::format("cascade={} row={} released={} read={} k={:.4f} se={:.4f} "
                                               "chi2={:.2f} chi2_crit={:.2f} links={}",
                                               c.name, head.row, ids.size(), v.n, v.k, v.se, v.chi2,
                                               v.chi2_crit, links);
        if (!v.certified) {
            const std::string why = v.reason;
            ++(why == "few_links" ? CC.cut_cert_few : why == "odds" ? CC.cut_cert_odds : CC.cut_cert_consistency);
            traces.emitEvent(t, "RINGFIX", "cascade_cut_refused", head.entry_sat, entry, v.log_odds,
                             kRingFixMinLogOdds, v.reason, detail);
            continue;
        }
        ++CC.cut_cert_certified;
        for (const RingFixLinkId& id : read) {
            RingFixCascadeLink& CL = rf.cascade_links.at(id);
            RingFixCascadeTraceRow& tr = cascade_trace[trace_of.at(id)];
            const long long n3 = rf.cut_cands.at(id).n3;
            CL.held = true;
            CL.n3 = n3;
            CL.n_ref = tr.n_ref;
            CL.lambda3 = chainWavelengthM(id.sat, c.s3);
            CL.decided_s = now_s;
            CL.streak = 0;
            CL.monitor_bad = 0;
            CL.monitor_trip = false;
            CL.absent_since_s = -1.0;
            const LocalCarry* lc3 = net::getArc(arc_rows, net::ArcTuple{id.station, id.sat, c.s3}, &net::ArcState::amb);
            CL.stamp3 = lc3 != nullptr ? lc3->relevel_s : 0.0;
            ++CC.cut_cert_relinked;
            long long truth3 = 0;
            const bool have_truth = trueOf3(id.station, id.sat, c.s3, truth3);
            if (have_truth && truth3 != n3) ++CC.cut_cert_truth_wrong;
            tr.state = "decided";
            tr.cause = "certified";
            tr.n3 = n3;
            tr.have_n3 = true;
            tr.streak = 0;
            if (have_truth) tr.audit = truth3 == n3 ? "right" : "WRONG";
        }
        traces.emitEvent(t, "RINGFIX", "cascade_cut_certify", head.entry_sat, entry, v.log_odds, kRingFixMinLogOdds,
                         "certified", detail);
    }
}

}  // namespace

RingFixDecideCascades networkRingFixDecideCascades(NetworkRun& run, const NetworkEpoch& ep,
                                                   const RingFixDecideChain& chain, const RingFixDecideAudit& audit) {
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the cascade links and counters, the certified edges
    NetworkRunTraces& traces = run.traces;          // written: RINGFIX cascade_hold, cascade_to_tree, cascade_cut_*
    const std::vector<NetStation>& stations = run.setup.stations;
    const NetworkEstimator& est = run.engines.est;
    const net::ArcTable& arc_rows = run.ctx.entities.arcs;
    const net::StationTable& station_rows = run.ctx.entities.stations;
    const bool ask_on = run.ctx.knobs.station_ask != StationAskForm::Off;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::set<net::ArcTuple>& tree_arcs = chain.tree_arcs;
    const std::map<net::ArcTuple, const ChainChordCycle*>& cyc_of = chain.cyc_of;
    const std::map<RingFixLinkId, bool>& held_before = audit.held_before;
    // ---- End of the bindings ----
    RingFixDecideCascades out;
    std::vector<RingFixCascadeTraceRow>& cascade_trace = out.cascade_trace;
    std::set<RingFixLinkId>& cascade_seen = out.cascade_seen;
    if (rf.cascades.empty()) return out;
    const auto trueOf3 = [&](int sta, const std::string& sat, const std::string& sig, long long& n) {
        const auto cy = cyc_of.find({sta, sat, sig});
        if (!rf.truth || cy == cyc_of.end()) return false;
        std::vector<std::tuple<int, std::string, std::string, int>> terms;
        for (const arcgraph::CycleTerm& term : cy->second->cycle.terms)
            terms.emplace_back(term.arc.station.index, term.arc.sat.str(), sig, term.coeff);
        return ringFixTruthFrameInteger(*rf.truth, terms, cy->second->pin_sum_cyc, cy->second->pins_integer,
                                        now_s, t.tow, n);
    };
    // The decision of one cascade link (the hold), shared by the direct path and the settle test's deferred one.
    const auto holdCascade = [&](RingFixCascadeLink& CL, const RingFixCascade& c, const RingFixLinkId& id,
                                 RingFixCascadeTraceRow& tr, long long n3, bool have_truth, long long truth3) {
        RingFixCascadeCounters& CC = rf.cascade_counters[c.name];
        CL.held = true;
        CL.n3 = n3;
        CL.n_ref = tr.n_ref;
        CL.lambda3 = chainWavelengthM(id.sat, c.s3);
        CL.decided_s = now_s;
        CL.streak = 0;
        CL.monitor_bad = 0;
        CL.monitor_trip = false;
        const LocalCarry* lc3 = net::getArc(arc_rows, net::ArcTuple{id.station, id.sat, c.s3}, &net::ArcState::amb);
        CL.stamp3 = lc3 != nullptr ? lc3->relevel_s : 0.0;
        ++CC.decided;
        if (have_truth && truth3 != n3) ++CC.decided_truth_wrong;
        tr.state = "decided";
        if (have_truth) tr.audit = truth3 == n3 ? "right" : "WRONG";
        traces.emitEvent(t, "RINGFIX", "cascade_hold", id.sat, stations[static_cast<std::size_t>(id.station)].name,
                         tr.gate.sigma, kRingFixMaxSigmaCyc, "cascade",
                         fmt::format("cascade={} ref={} n_ref={} n3={} d={} frac={:.3f} sigma={:.3f} "
                                     "log_odds={:.2f}{}", c.name, c.ref, tr.n_ref, n3, tr.gate.d,
                                     tr.gate.frac, tr.gate.sigma, tr.gate.log_odds,
                                     have_truth ? (truth3 == n3 ? " truth=right" : " truth=WRONG")
                                                : std::string()));
    };
    // network.ring_fix.cascade_settle_test: the decisions that reached their persistence this epoch, tested after
    // the loop against the epoch's other cascade candidates.
    struct CascadePending {
        RingFixCascadeLink* CL;
        const RingFixCascade* c;
        RingFixLinkId id;
        std::size_t trace;   // index into cascade_trace
        long long n3;
        long long s_idx;     // index into settle_now, -1: no s
        bool have_truth;
        long long truth3;
    };
    std::vector<CascadePending> pending;
    std::vector<double> settle_now;
    // network.ring_fix.cascade_postfit_monitor: this epoch's held third signals with a residual.
    struct CascadeHeldRow {
        RingFixCascadeLink* CL;
        const RingFixCascade* c;
        RingFixLinkId id;
        double r;
    };
    std::vector<CascadeHeldRow> held_rows;
    for (std::size_t i = 0; i < stations.size() && i < asm_res.size() && i < est_index_of.size(); ++i) {
        if (est_index_of[i] < 0) continue;
        const int ii = static_cast<int>(i);
        const StationAssembly& R = asm_res[i];
        const ChainAmbColumns cols = chainAmbColumns(R);
        std::vector<ChainChordRow> rows;
        std::vector<std::pair<const RingFixCascade*, RingFixLinkId>> meta;
        cascadeStationRows(rf, ii, stations[i].name, cols, held_before, tree_arcs, rows, meta);
        if (rows.empty()) continue;
        // A question bars the station's new integers to its first ordinary window, third signals too (network.station_verdict_ask).
        const net::StationVerdictRecord* verdict =
            ask_on ? net::get(station_rows, StationId{ii}, &net::StationState::verdict) : nullptr;
        std::vector<char> filled;
        Eigen::VectorXd xr;
        const bool ok = chainChordFloats(est, static_cast<std::size_t>(est_index_of[i]), x_s, plan.shared_datum,
                                         cols, rows, filled, &xr);
        Eigen::VectorXd resid;
        bool resid_formed = false;
        for (std::size_t k = 0; k < rows.size(); ++k) {
            const RingFixCascade& c = *meta[k].first;
            const RingFixLinkId& id = meta[k].second;
            cascade_seen.insert(id);
            RingFixCascadeLink& CL = rf.cascade_links[id];
            RingFixCascadeCounters& CC = rf.cascade_counters[c.name];
            const RingFixLink& P = rf.links.at(RingFixLinkId{ii, id.sat, c.s1, c.s2});
            RingFixCascadeTraceRow tr;
            tr.id = id;
            tr.n_ref = c.ref == c.s1 ? P.n1 : P.n2;
            CL.absent_since_s = -1.0;
            long long truth3 = 0;
            const bool have_truth = trueOf3(ii, id.sat, c.s3, truth3);
            tr.have_float = ok && filled[k] != 0;
            if (tr.have_float) {
                tr.f_ref = rows[k].float_cyc_1;
                tr.f3 = rows[k].float_cyc_2;
                tr.gate = ringFixCascadeGate(tr.f_ref, tr.f3, rows[k].q11, rows[k].q12, rows[k].q22, rf.sigma_scale,
                                             !rf.cascade_gate_odds);
            }
            if (CL.held) {
                ++CC.held_link_epochs;
                tr.state = "held";
                tr.n3 = CL.n3;
                tr.have_n3 = true;
                if (ok && R.A_s.cols() == x_s.size() && xr.size() == R.A_r.cols()) {
                    if (!resid_formed) {
                        resid = R.y - R.A_s * x_s - R.A_r * xr;   // post-fit O - C
                        resid_formed = true;
                    }
                    const std::optional<double> r3 = phaseResidual(R, resid, cols.at({id.sat, c.s3}).first);
                    if (r3) {
                        tr.have_resid = true;
                        tr.resid_m = *r3;
                        if (rf.cascade_postfit_monitor) {
                            held_rows.push_back({&CL, &c, id, *r3});   // tested after the loop (the t tiers)
                        } else if (std::abs(*r3) > kRingFixMonitorBoundM) {
                            if (++CL.monitor_bad >= kRingFixMonitorEpochs) CL.monitor_trip = true;
                        } else {
                            CL.monitor_bad = 0;
                        }
                    }
                }
                if (have_truth) {
                    ++(truth3 == CL.n3 ? CC.truth_right : CC.truth_wrong);
                    tr.audit = truth3 == CL.n3 ? "right" : "WRONG";
                }
            } else if (!tr.have_float || !tr.gate.valid) {
                CL.streak = 0;
                ++CC.refused_no_float;
                tr.state = "refused";
                tr.cause = "no_float";
            } else if (!tr.gate.pass) {
                CL.streak = 0;
                const bool frac_out = !rf.cascade_gate_odds && tr.gate.frac > kRingFixCascadeMaxFracCyc;
                ++(frac_out ? CC.refused_fraction : CC.refused_odds);
                tr.state = "refused";
                tr.cause = frac_out ? "fraction" : "odds";
            } else if (rf.cascade_consistency_crit > 0.0 && tr.gate.sigma * rf.sigma_scale > 0.0
                       && tr.gate.frac / (tr.gate.sigma * rf.sigma_scale) > rf.cascade_consistency_crit) {
                // The integer-consistency test: the fraction is too large for the float's own sigma.
                CL.streak = 0;
                ++CC.refused_consistency;
                tr.state = "refused";
                tr.cause = "consistency";
            } else if (verdict != nullptr && !id.sat.empty() && verdict->ask.barredFor(id.sat.front())) {
                CL.streak = 0;
                ++CC.refused_asked;
                tr.state = "refused";
                tr.cause = "asked";
            } else {
                const long long n3 = tr.n_ref - tr.gate.d;
                if (CL.streak > 0 && CL.streak_n3 == n3) {
                    ++CL.streak;
                } else {
                    CL.streak = 1;
                    CL.streak_n3 = n3;
                    CL.settle_w0 = tr.f_ref - tr.f3;
                    CL.settle_sig0 = tr.gate.sigma;
                }
                long long s_idx = -1;
                if (rf.cascade_settle_test && CL.streak >= 2) {
                    // The float difference's change over the run against what two nested estimates of a constant allow.
                    const double var = CL.settle_sig0 * CL.settle_sig0 - tr.gate.sigma * tr.gate.sigma;
                    if (var > 0.0) {
                        settle_now.push_back(((tr.f_ref - tr.f3) - CL.settle_w0) / std::sqrt(var));
                        s_idx = static_cast<long long>(settle_now.size()) - 1;
                    }
                }
                tr.n3 = n3;
                tr.have_n3 = true;
                if (CL.streak >= rf.persist_epochs && rf.cascade_log) {
                    // The log mode: the decision is traced at every epoch it stands, never held.
                    ++CC.would_hold;
                    if (have_truth && truth3 != n3) ++CC.would_truth_wrong;
                    tr.state = "would_hold";
                    if (have_truth) tr.audit = truth3 == n3 ? "right" : "WRONG";
                } else if (CL.streak >= rf.persist_epochs && rf.cascade_settle_test) {
                    tr.state = "pending";   // the settle test after the loop decides or defers it
                    pending.push_back({&CL, &c, id, cascade_trace.size(), n3, s_idx, have_truth, truth3});
                } else if (CL.streak >= rf.persist_epochs) {
                    holdCascade(CL, c, id, tr, n3, have_truth, truth3);
                } else {
                    ++CC.refused_persist;
                    tr.state = "refused";
                    tr.cause = "persist";
                }
            }
            tr.streak = CL.streak;
            cascade_trace.push_back(std::move(tr));
        }
    }
    if (rf.cascade_settle_test && !pending.empty()) {
        // Each deferred decision's s against the epoch's other cascade candidates; beyond the critical value it waits
        // (refusal settle, the persistence count kept), otherwise it is held as without the test.
        const std::vector<double> v = crossSectionStandardize(settle_now, std::vector<int>(settle_now.size(), 0), 1, 0);
        const CrossSectionTail tail = crossSectionTailPooled(rf.cascade_settle.pool, v, kRingFixSettleFitP2,
                                                             kRingFixSettleAlpha);
        RingFixSettle& S = rf.cascade_settle;
        for (CascadePending& p : pending) {
            RingFixCascadeTraceRow& tr = cascade_trace[p.trace];
            const double vv = p.s_idx >= 0 ? v[static_cast<std::size_t>(p.s_idx)]
                                           : std::numeric_limits<double>::quiet_NaN();
            if (tail.formed && std::isfinite(vv)) {
                ++S.tested;
                if (vv > tail.crit) {
                    ++S.held;
                    if (p.CL->released_s >= 0.0) ++S.held_after_release;
                    S.max_v = std::max(S.max_v, vv);
                    ++rf.cascade_counters[p.c->name].refused_settle;
                    tr.state = "refused";
                    tr.cause = "settle";
                    continue;
                }
            } else {
                ++S.untested;
            }
            holdCascade(*p.CL, *p.c, p.id, tr, p.n3, p.have_truth, p.truth3);
            tr.streak = p.CL->streak;
        }
    }
    if (rf.cascade_cut_certify && !rf.cut_cands.empty()) certifyCascadeCuts(rf, traces, stations, t, now_s, arc_rows,
                                                                          trueOf3, cascade_trace);
    if (rf.cascade_postfit_monitor) {
        // The held third signals against each other (ringFixPostfitTiers, the pair's monitor test), one elevation band;
        // the fixed rule stands where the cross-section is not usable, and acts beside a cold one, as for the pair.
        constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
        RingFixPostfitMonitor& M = rf.cascade_postfit;
        std::vector<RingFixPostfitRow> mrows;
        for (const CascadeHeldRow& h : held_rows) {
            ++M.link_epochs;
            RingFixPostfitLink& P = M.links[h.id];
            if (P.hold_s != h.CL->decided_s || P.last_s < 0.0 || P.last_s != M.prev_epoch_s) {
                P.r.clear();
                P.gross_run = 0;
                P.level_run = 0;
                P.hold_s = h.CL->decided_s;
            }
            P.last_s = now_s;
            P.r.push_back(h.r);
            while (P.r.size() > kRingFixPostfitLevelEpochs) P.r.pop_front();
            double mean = kNaN;
            if (P.r.size() == kRingFixPostfitLevelEpochs) {
                mean = 0.0;
                for (double x : P.r) mean += x;
                mean /= static_cast<double>(P.r.size());
            }
            mrows.push_back({&P, h.id.station, h.r, mean, 0});
        }
        M.prev_epoch_s = now_s;
        const std::vector<RingFixPostfitVerdict> v = ringFixPostfitTiers(M, mrows, now_s);
        const bool fixed_acts = v.empty() || M.cold_now;
        for (std::size_t k = 0; k < held_rows.size(); ++k) {
            RingFixCascadeLink& CL = *held_rows[k].CL;
            RingFixCascadeCounters& CC = rf.cascade_counters[held_rows[k].c->name];
            if (!v.empty() && (v[k].gross || v[k].level) && !CL.monitor_trip) {
                CL.monitor_trip = true;
                ++(v[k].gross ? CC.monitor_trips_gross : CC.monitor_trips_level);
            }
            if (fixed_acts) {
                if (std::abs(held_rows[k].r) > kRingFixMonitorBoundM) {
                    if (++CL.monitor_bad >= kRingFixMonitorEpochs && !CL.monitor_trip) {
                        CL.monitor_trip = true;
                        ++CC.monitor_trips_fixed;
                    }
                } else {
                    CL.monitor_bad = 0;
                }
            } else {
                CL.monitor_bad = 0;
            }
        }
    }
    cascadeLinksNotRead(rf, traces, stations, t, now_s, tree_arcs, cascade_seen);
    return out;
}

/// The ring-fix trace's state of one link at this epoch: "held" (held before this epoch), "decided" or "would_hold"
/// (a hold decided now, log-only for the latter) or "refused".  One rule for network_ring_fix.csv and for the
/// link-ionosphere wire's integer flag, so the two cannot disagree.
static const char* ringFixLinkState(bool held_before, const RingFixEvent* ev) {
    if (held_before) return "held";
    if (ev != nullptr && ev->kind == RingFixEvent::Kind::Hold) return ev->log_only ? "would_hold" : "decided";
    return "refused";
}

/// A state the user's ionosphere reads as the network holding the link's integers.
static bool ringFixStateInteger(const std::string& state) { return state == "held" || state == "decided"; }

namespace {

/// A text cell appended as it is.
void appendText(std::string& b, std::string_view s) { b.append(s.data(), s.size()); }

/// An integer cell appended in decimal: the bytes of the stream's default (operator<< on an int) and of
/// std::to_string.
void appendInt(std::string& b, long long v) { fmt::format_to(std::back_inserter(b), "{}", v); }

/// A double cell appended in fixed notation at @p digits, nothing when it is not finite: the formatter of
/// the trace's cells since they were written cell by cell (fmt::format into a new string, then the stream).
void appendFixed(std::string& b, double v, int digits) {
    if (std::isfinite(v)) fmt::format_to(std::back_inserter(b), "{:.{}f}", v, digits);
}

/// The week and the time of week, the first two cells of every row, each followed by its comma.
void appendTime(std::string& b, int week, double tow) {
    appendInt(b, week);
    b += ',';
    fmt::format_to(std::back_inserter(b), "{:.3f}", tow);
    b += ',';
}

}  // namespace

void ringFixTraceLinkRowAppend(std::string& b, int week, double tow, const std::string& station,
                               const RingFixDecideObs& o, RingFixOrder order, const char* state,
                               const std::string& cause, const RingFixGate& gr, const RingFixLink& L,
                               const std::string& audit_cell) {
    const bool integers = L.held || gr.valid;
    appendTime(b, week, tow);
    appendText(b, station);     b += ',';
    appendText(b, o.id.sat);    b += ',';
    appendText(b, o.id.sig1);   b += ',';
    appendText(b, o.id.sig2);   b += ',';
    appendInt(b, o.ring);       b += ',';
    appendInt(b, (order == RingFixOrder::Certain ? o.have_float : o.candidate) ? 1 : 0);
    b += ',';
    appendText(b, state);       b += ',';
    appendText(b, cause);       b += ',';
    if (o.have_float) appendFixed(b, o.f1, 4);
    b += ',';
    if (o.have_float) appendFixed(b, o.f2, 4);
    b += ',';
    if (gr.valid) appendFixed(b, gr.n_if, 4);
    b += ',';
    if (gr.valid) appendFixed(b, gr.sigma_if, 4);
    b += ',';
    if (gr.valid) appendFixed(b, gr.frac_if, 4);
    b += ',';
    if (gr.valid) appendInt(b, gr.wl);
    b += ',';
    if (gr.valid) appendFixed(b, gr.frac_wl, 4);
    b += ',';
    if (integers) appendInt(b, L.held ? L.n1 : gr.n1);
    b += ',';
    if (integers) appendInt(b, L.held ? L.n2 : gr.n2);
    b += ',';
    if (o.have_lat1) appendInt(b, o.lat1);
    b += ',';
    if (o.have_lat2) appendInt(b, o.lat2);
    b += ',';
    if (o.have_resid) appendFixed(b, o.resid_if_m, 5);
    b += ',';
    appendInt(b, L.streak);     b += ',';
    appendText(b, audit_cell);  b += '\n';
}

void ringFixTraceCascadeRowAppend(std::string& b, int week, double tow, const std::string& station,
                                  const RingFixCascadeTraceRow& tr) {
    appendTime(b, week, tow);
    appendText(b, station);     b += ',';
    appendText(b, tr.id.sat);   b += ',';
    appendText(b, tr.id.sig1);  b += ',';
    appendText(b, tr.id.sig2);  appendText(b, ",-1,1,");
    appendText(b, tr.state);    b += ',';
    appendText(b, tr.cause);    b += ',';
    if (tr.have_float) appendFixed(b, tr.f_ref, 4);
    b += ',';
    if (tr.have_float) appendFixed(b, tr.f3, 4);
    appendText(b, ",,");
    if (tr.gate.valid) appendFixed(b, tr.gate.sigma, 4);
    appendText(b, ",,");
    if (tr.gate.valid) appendInt(b, tr.gate.d);
    b += ',';
    if (tr.gate.valid) appendFixed(b, tr.gate.frac, 4);
    b += ',';
    appendInt(b, tr.n_ref);     b += ',';
    if (tr.have_n3) appendInt(b, tr.n3);
    appendText(b, ",,,");
    if (tr.have_resid) appendFixed(b, tr.resid_m, 5);
    b += ',';
    appendInt(b, tr.streak);    b += ',';
    appendText(b, tr.audit);    b += '\n';
}

void networkRingFixDecideTrace(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideReadings& readings,
                               const RingFixDecideAudit& audit, const std::vector<RingFixEvent>& decisions,
                               const RingFixDecideCascades& cascades) {
    // ---- From the run and the epoch ----
    const NetworkRingFix& rf = *run.ctx.carry.ring_fix;
    NetworkRunTraces& traces = run.traces;          // written: network_ring_fix.csv
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    const std::vector<RingFixDecideObs>& links = readings.links;
    const std::map<RingFixLinkId, RingFixGate>& gate_of = readings.gate_of;
    const std::map<RingFixLinkId, RingFixAudit>& truth_of = audit.truth_of;
    const std::map<RingFixLinkId, RingFixAudit>& audit_of = audit.audit_of;
    const std::map<RingFixLinkId, bool>& held_before = audit.held_before;
    const std::vector<RingFixCascadeTraceRow>& cascade_trace = cascades.cascade_trace;
    const bool wire_on = run.ctx.knobs.emit_link_iono;
    NetworkLinkIonoWire& link_iono = run.setup.link_iono;   // written: the links held or decided
    StationVerdictCounters& verdict_tally = run.ctx.counters;   // written: rule K's tally of the epoch
    StationAskTally& ask_tally = run.ctx.carry.station_ask;     // written: the question's tally of the epoch
    const bool fraction_on = run.ctx.knobs.station_verdict_fraction;
    const bool ask_on = run.ctx.knobs.station_ask != StationAskForm::Off;
    // Answered by the return's proof (network.station_verdict_question) the count reads the pairs alone.
    const bool ask_third = ask_on && run.ctx.knobs.station_question == StationQuestionForm::Off;
    // ---- End of the bindings ----
    std::map<RingFixLinkId, const RingFixEvent*> event_of;
    for (const RingFixEvent& ev : decisions) event_of[ev.id] = &ev;
    const auto eventOf = [&event_of](const RingFixLinkId& id) -> const RingFixEvent* {
        const auto it = event_of.find(id);
        return it != event_of.end() ? it->second : nullptr;
    };
    // The link-ionosphere wire's integer flag: the links this trace writes as held or decided, by the same rule.
    if (wire_on) {
        linkIonoOpenEpoch(link_iono, linkIonoEpochSeconds(t.week, t.tow));
        for (const RingFixDecideObs& o : links)
            if (ringFixStateInteger(ringFixLinkState(held_before.at(o.id), eventOf(o.id))))
                link_iono.ring_integer.emplace(o.id.station, o.id.sat);
        for (const RingFixCascadeTraceRow& tr : cascade_trace)
            if (ringFixStateInteger(tr.state)) link_iono.ring_integer.emplace(tr.id.station, tr.id.sat);
    }
    // Rule K of the station verdict (network.station_verdict_fraction): every row this trace writes, by station, and
    // those refused for fraction (the trace's state "refused" with cause "fraction") and those held or decided; tallied
    // whether or not the trace is open, and read by the verdict at the same epoch.
    if (fraction_on) {
        for (const RingFixDecideObs& o : links) {
            const RingFixEvent* ev = eventOf(o.id);
            const bool fraction = !held_before.at(o.id) && ev != nullptr && ev->kind != RingFixEvent::Kind::Hold
                                  && ev->refuse == RingFixRefuse::Fraction;
            stationVerdictTallyLink(verdict_tally, o.id.station, fraction,
                                    ringFixStateInteger(ringFixLinkState(held_before.at(o.id), ev)));
            if (ask_on) {
                // Its float's signed distance from the next integer, where the tests before the fraction passed.
                double frac = std::numeric_limits<double>::quiet_NaN(), sigma = 0.0;
                const auto g = gate_of.find(o.id);
                const bool early = ev != nullptr && ev->kind != RingFixEvent::Kind::Hold
                                   && (ev->refuse == RingFixRefuse::NotCandidate || ev->refuse == RingFixRefuse::NoFloat
                                       || ev->refuse == RingFixRefuse::Window || ev->refuse == RingFixRefuse::CodeEvent);
                if (g != gate_of.end() && g->second.valid && !early) {
                    frac = g->second.n_if - static_cast<double>(g->second.n1);
                    sigma = g->second.sigma_if;
                }
                stationAskTallyLink(ask_tally, o.id.station, o.id.sat, fraction,
                                    ringFixStateInteger(ringFixLinkState(held_before.at(o.id), ev)), frac, sigma);
            }
        }
        for (const RingFixCascadeTraceRow& tr : cascade_trace) {
            const bool fraction = tr.state == "refused" && tr.cause == "fraction";
            stationVerdictTallyLink(verdict_tally, tr.id.station, fraction, ringFixStateInteger(tr.state));
            if (ask_third) stationAskTallyLink(ask_tally, tr.id.station, tr.id.sat, fraction, ringFixStateInteger(tr.state));
        }
    }
    if (!traces.ring_fix_trace.is_open()) return;
    // The trace's row buffer: kept across rows and epochs so a row allocates nothing once it has grown, and
    // cleared at each row's start.
    thread_local std::string ring_fix_row;
    for (const RingFixDecideObs& o : links) {
        const RingFixLink& L = rf.links.at(o.id);
        const RingFixEvent* ev = eventOf(o.id);
        const char* state = ringFixLinkState(held_before.at(o.id), ev);
        std::string cause;
        if (!held_before.at(o.id) && ev != nullptr && ev->kind != RingFixEvent::Kind::Hold)
            cause = ringFixRefuseName(ev->refuse);
        const auto g = gate_of.find(o.id);
        const RingFixGate gr = g != gate_of.end() ? g->second : RingFixGate{};
        const auto au = audit_of.find(o.id);
        const auto tr = truth_of.find(o.id);
        std::string audit_cell;
        if (tr != truth_of.end()) audit_cell = auditName(tr->second);
        else if (au != audit_of.end()) audit_cell = auditName(au->second);
        else if (state[0] == 'd' && !rf.audit.empty())
            audit_cell = auditName(ringFixAuditLink(rf.audit, stations[static_cast<std::size_t>(o.id.station)].name,
                                                    o.id, L.n1, L.n2));
        // The row is formatted into the trace's buffer and written whole: the stream receives the same bytes
        // in the same order as cell by cell.
        ring_fix_row.clear();
        ringFixTraceLinkRowAppend(ring_fix_row, t.week, t.tow, stations[static_cast<std::size_t>(o.id.station)].name,
                                  o, rf.order, state, cause, gr, L, audit_cell);
        traces.ring_fix_trace.write(ring_fix_row.data(), static_cast<std::streamsize>(ring_fix_row.size()));
    }
    for (const RingFixCascadeTraceRow& tr : cascade_trace) {
        ring_fix_row.clear();
        ringFixTraceCascadeRowAppend(ring_fix_row, t.week, t.tow,
                                     stations[static_cast<std::size_t>(tr.id.station)].name, tr);
        traces.ring_fix_trace.write(ring_fix_row.data(), static_cast<std::streamsize>(ring_fix_row.size()));
    }
}

void networkRingFixDecideSettled(NetworkRun& run, const NetworkEpoch& ep, const RingFixDecideChain& chain,
                                 const RingFixDecideReadings& readings, const RingFixDecideCascades& cascades) {
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the certified edges, the settled sets, waits and counters,
                                                    // the re-attachment's state
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX untied_move events
    const std::vector<NetStation>& stations = run.setup.stations;
    const ChainEpochObs& obs = *ep.events.phase_datum.chain;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    const std::set<net::ArcTuple>& tree_arcs = chain.tree_arcs;
    const std::vector<RingFixDecideObs>& links = readings.links;
    const std::set<RingFixLinkId>& cascade_seen = cascades.cascade_seen;
    // ---- End of the bindings ----
    if (!rf.settled_flags_on) return;
    std::set<RingFixLinkId> considered;
    for (const RingFixDecideObs& o : links) considered.insert(o.id);
    for (auto it = rf.certified_edges.begin(); it != rf.certified_edges.end();)
        it = tree_arcs.count({std::get<0>(*it), std::get<1>(*it), std::get<2>(*it)}) ? std::next(it)
                                                                                : rf.certified_edges.erase(it);
    std::map<std::string, int> index_of;
    for (std::size_t i = 0; i < stations.size(); ++i) index_of[stations[i].name] = static_cast<int>(i);
    std::map<std::pair<std::string, std::string>, bool> now;
    for (const auto& [ck, s1, s2] : rf.pairs) {
        std::vector<std::pair<int, std::string>> certified;
        for (const auto& [id, L] : rf.links)
            if (L.held && considered.count(id) != 0 && id.sig1 == s1 && id.sig2 == s2
                && constellationKey(systemOfSat(id.sat)) == ck)
                certified.emplace_back(id.station, id.sat);
        for (const auto& [sta, sat, sig] : rf.certified_edges)
            if (sig == s1 && constellationKey(systemOfSat(sat)) == ck) certified.emplace_back(sta, sat);
        std::map<std::string, int> root_of_sat;
        for (const ChainEdgeObs& e : obs.edges) {
            if (e.signal != s1 || constellationKey(systemOfSat(e.sat)) != ck) continue;
            const auto r = index_of.find(e.r1);
            if (r != index_of.end()) root_of_sat[e.sat] = r->second;
        }
        const SettledPick sp = settledSetOf(rf, ck + ":" + s1 + "/" + s2, certified, root_of_sat);
        if (sp.switched) {
            ++rf.counters.settled_identity_changes;
            rf.counters.settled_side_changes += sp.side_changes;
        }
        if (rf.settled_wait > 0)
            rf.counters.settled_wait_held += 2 * static_cast<long long>(sp.rule_set.size() - sp.open - sp.settled.size());
        rf.open_level.counters.kept_down += static_cast<long long>(sp.open);
        const std::set<std::string>& settled = sp.settled;
        if (rf.reattach)
            requestUntiedMoves(rf, ck, s1, s2, certified, root_of_sat, sp.rule_set, settled, links, obs, stations,
                               now_s, t, traces);
        for (const auto& [sat, root] : root_of_sat) {
            (void)root;
            const bool f = settled.count(sat) != 0;
            for (const std::string& sig : {s1, s2}) {
                if (rf.flags_per_family) {
                    const auto nw = now.find({sat, sig});
                    if (nw == now.end()) now[{sat, sig}] = f;
                    else nw->second = nw->second && f;   // flagged only while every family flags it
                } else {
                    now[{sat, sig}] = f;
                }
                ++(f ? rf.counters.settled_signal_epochs : rf.counters.unsettled_signal_epochs);
                const auto p0 = rf.settled.find({sat, sig});
                if (p0 != rf.settled.end() && p0->second != f) ++rf.counters.settled_flips;
            }
        }
    }
    // The cascade families: the third signal's set from its held cascade links and the tree edges of its band that
    // entered as held cascade links, by the same rule and wait as the pairs'.
    for (const RingFixCascade& c : rf.cascades) {
        std::vector<std::pair<int, std::string>> certified;
        for (const auto& [id, CL] : rf.cascade_links)
            if (CL.held && cascade_seen.count(id) != 0 && id.sig1 == c.ref && id.sig2 == c.s3
                && !id.sat.empty() && id.sat[0] == c.letter)
                certified.emplace_back(id.station, id.sat);
        for (const auto& [sta, sat, sig] : rf.certified_edges)
            if (sig == c.s3 && !sat.empty() && sat[0] == c.letter) certified.emplace_back(sta, sat);
        std::map<std::string, int> root_of_sat;
        for (const ChainEdgeObs& e : obs.edges) {
            if (e.signal != c.s3 || e.sat.empty() || e.sat[0] != c.letter) continue;
            const auto r = index_of.find(e.r1);
            if (r != index_of.end()) root_of_sat[e.sat] = r->second;
        }
        const std::set<std::string> settled = settledSetOf(rf, c.name, certified, root_of_sat).settled;
        for (const auto& [sat, root] : root_of_sat) {
            (void)root;
            const bool f = settled.count(sat) != 0;
            const auto nw = now.find({sat, c.s3});
            if (nw == now.end()) now[{sat, c.s3}] = f;
            else nw->second = nw->second && f;
            ++(f ? rf.counters.settled_signal_epochs : rf.counters.unsettled_signal_epochs);
        }
    }
    rf.settled = std::move(now);
}

void networkRingFixDecideNearNull(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;   // written: the moved links, the re-opens, the guard counters
    NetworkRunTraces& traces = run.traces;          // written: the RINGFIX nn_move and nn_release events
    const std::vector<NetStation>& stations = run.setup.stations;
    const GnssTime& t = ep.se.time;
    // ---- End of the bindings ----
    if (!rf.nn_guard) return;
    const std::vector<RingFixNearNullIn> nn_in = ringFixNearNullInputs(rf);
    for (const RingFixNearNullVerdict& v : ringFixNearNullVerdicts(nn_in, rf.nn_tol_gf_m, rf.nn_max_if_m)) {
        ++rf.counters.nn_link_checks;
        if (v.refused_if) ++rf.counters.nn_refused_if;
        if (!v.act) continue;
        ++rf.counters.nn_flagged;
        RingFixLink& L = rf.links.at(v.id);
        // The release form (network.ring_fix.nn_guard_release) releases at the first flag; the move form at a
        // second flag during the same hold.
        if (L.nn_moved || rf.nn_guard_release) {
            L.monitor_trip = true;   // the next release step releases it, before PASS B
            ++rf.counters.nn_releases;
            traces.emitEvent(t, "RINGFIX", "nn_release", v.id.sat, ringFixStationName(stations, v.id.station),
                             v.dev_gf_m, rf.nn_tol_gf_m, "release",
                             fmt::format("sig1={} sig2={} n1={} n2={} k={} dev_gf={:.3f} dev_if={:.3f}", v.id.sig1,
                                         v.id.sig2, L.n1, L.n2, v.k, v.dev_gf_m, v.dev_if_m));
            continue;
        }
        const long long o1 = L.n1, o2 = L.n2;
        L.n1 -= static_cast<long long>(v.a) * v.k;   // (3, 4) for Galileo E1/E5a; a listed family's own pair
        L.n2 -= static_cast<long long>(v.b) * v.k;
        L.nn_moved = true;
        L.nn_n = 0;
        L.nn_gf_m = 0.0;
        L.nn_if_m = 0.0;
        rf.nn_reopen.push_back(v.id);
        ++rf.counters.nn_moves;
        if (std::abs(v.k) == 1) ++rf.counters.nn_moves_one;
        traces.emitEvent(t, "RINGFIX", "nn_move", v.id.sat, ringFixStationName(stations, v.id.station), v.dev_gf_m,
                         rf.nn_tol_gf_m, "move",
                         fmt::format("sig1={} sig2={} n1={}->{} n2={}->{} k={} dev_gf={:.3f} dev_if={:.3f}", v.id.sig1,
                                     v.id.sig2, o1, L.n1, o2, L.n2, v.k, v.dev_gf_m, v.dev_if_m));
    }
}

} // namespace GnssProcessor
