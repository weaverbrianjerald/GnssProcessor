/**
 * @file RingFixScreen.cpp
 * @brief The link ionosphere screen of the ring fix (@c network.ring_fix.link_iono_screen): what it reads, what it does
 *        with a named link and its run-end report (see network/ar/RingFixScreen.hpp).
 */
#include "network/ar/RingFixScreen.hpp"

#include "common/Constants.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"      // NetStation
#include "network/emit/LinkIono.hpp"        // the link-ionosphere wire's marks
#include "network/runend/RunEnd.hpp"
#include "network/solve/ChainFrame.hpp"     // ChainEpochObs, ChainEdgeObs
#include "network/state/RunContext.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <stdexcept>

namespace GnssProcessor {

const char* ringFixScreenRoleName(RingFixScreenRole r) {
    switch (r) {
        case RingFixScreenRole::Held:      return "held";
        case RingFixScreenRole::Tree:      return "tree";
        case RingFixScreenRole::Candidate: return "candidate";
    }
    return "?";
}

void ringFixArmLinkIonoScreen(NetworkRingFix& rf, const NetworkConfig& nc, bool slip_row, std::size_t stations,
                              const std::shared_ptr<spdlog::logger>& log) {
    rf.link_iono_screen = nc.ring_fix.link_iono_screen;
    rf.link_iono_screen_false_per_day = nc.ring_fix.link_iono_screen_false_per_day;
    rf.link_iono_screen_refuse_at_zero = nc.ring_fix.link_iono_screen_refuse_at_zero;
    if (!rf.link_iono_screen) return;
    if (nc.ring_fix.rule != "gated" || nc.ring_fix.order != "certain")
        throw std::runtime_error("network.ring_fix.link_iono_screen reads all of an epoch's decisions together: it needs "
                                 "network.ring_fix.rule \"gated\" and network.ring_fix.order \"certain\".");
    if (!slip_row)
        throw std::runtime_error("network.ring_fix.link_iono_screen cuts a named tree edge through the chain's slip row: "
                                 "it needs network.phase_datum_eq34 with \"slip\" in "
                                 "network.phase_datum_eq34_event_rows.");
    log->warn("Network (ring fix): LINK IONOSPHERE SCREEN: every epoch, the slant ionosphere of every link with a whole "
              "pair (held, a tree edge, or about to be decided) against the surface of its neighbours on the same "
              "satellite, the link left out; Student's t from the epoch's own scatter at {:g} refusal(s) a day over the "
              "network; named only when a whole step of the pair fits as well. A named pair is refused before its "
              "decision, a held one released, a tree edge cut at the next election; no pair is moved. Which of the {} "
              "station(s) can be tested follows from each epoch's scatter against the step: the first epoch with a "
              "tested link and the run end say how many. Stations without neighbours are left as they are.",
              rf.link_iono_screen_false_per_day, stations);
    if (rf.link_iono_screen_refuse_at_zero)
        log->warn("Network (ring fix): LINK IONOSPHERE SCREEN: a decision is refused as soon as zero is refused and a "
                  "whole step fits, also where the scatter cannot tell half a step. Held links and tree edges are "
                  "named as without this setting.");
}

void ringFixScreenAdd(RingFixScreenEpoch& s, const RingFixDecideObs& o, RingFixScreenRole role, long long n1,
                      long long n2) {
    const auto it = s.iono.find({o.id.station, o.id.sat});
    if (it == s.iono.end()) {
        ++s.without_iono;
        return;
    }
    RingFixScreenLink l;
    l.id = o.id;
    l.role = role;
    l.lambda1 = o.lambda1;
    l.lambda2 = o.lambda2;
    l.n1 = n1;
    l.n2 = n2;
    l.iono_m = it->second.first;
    l.elevation_deg = it->second.second;
    if (role == RingFixScreenRole::Candidate)
        l.iono_m += linkIonoPairMove(o.lambda1, o.lambda2, Constants::GPS_L1_WAVELENGTH, o.f1 - static_cast<double>(n1),
                                     o.f2 - static_cast<double>(n2));
    l.have_truth = o.have_truth;
    l.right = o.have_truth && o.truth1 == n1 && o.truth2 == n2;
    s.links.push_back(std::move(l));
}

void ringFixScreenStep(RingFixScreenEpoch& s) {
    if (!s.on || s.links.empty()) return;
    const double alpha = linkIonoLevel(s.false_per_day, s.dt_s, s.links.size());
    s.expected = alpha * static_cast<double>(s.links.size());
    std::map<char, std::vector<std::size_t>> by_system;
    for (std::size_t i = 0; i < s.links.size(); ++i) by_system[s.links[i].id.sat.front()].push_back(i);
    for (const auto& [system, index] : by_system) {
        std::vector<LinkIonoRow> rows;
        std::vector<std::vector<double>> steps;
        std::map<std::pair<double, double>, int> steps_of;   // the pair's wavelengths -> its list
        std::map<std::string, int> sat_no;
        for (const std::size_t i : index) {
            const RingFixScreenLink& l = s.links[i];
            const auto [st, is_new] = steps_of.emplace(std::make_pair(l.lambda1, l.lambda2), static_cast<int>(steps.size()));
            if (is_new)
                steps.push_back(linkIonoSteps(l.lambda1, l.lambda2, Constants::GPS_L1_WAVELENGTH, kRingFixMaxFracCyc));
            const int sat = sat_no.emplace(l.id.sat, static_cast<int>(sat_no.size())).first->second;
            rows.push_back({l.id.station, sat, l.iono_m, l.elevation_deg, st->second});
        }
        const LinkIonoScreen r = linkIonoScreen(rows, s.ecef, steps, alpha);
        for (std::size_t k = 0; k < index.size(); ++k) {
            RingFixScreenLink& l = s.links[index[k]];
            l.reading = r.links[k];
            // A decision put off costs minutes and a wrong one hours, so it need not wait for half a step to show.
            if (!s.refuse_at_zero || l.role != RingFixScreenRole::Candidate || l.reading.wide_step_m == 0.0) continue;
            l.reading.state = LinkIonoState::Named;
            l.reading.step_m = l.reading.wide_step_m;
            l.at_zero = true;
        }
        s.refused += r.refused;
    }
}

namespace {

/// The slant ionosphere of one station's satellites as solved (m on the reference band), with their elevations.
void stationIonosphere(const NetworkRun& run, const NetworkEpoch& ep, std::size_t i, RingFixScreenEpoch& out) {
    Eigen::VectorXd x_r;
    try {
        x_r = run.engines.est.normals().reconstructStation(static_cast<std::size_t>(ep.assembly.est_index_of[i]),
                                                           ep.solve.x_s);
    } catch (...) {
        return;   // no local solution this epoch: the station's links are counted as without an ionosphere
    }
    std::map<std::string, double> elevation;
    for (const PppObservation& o : ep.pass_a.modeled[i]) elevation.emplace(o.satellite, o.elevation);
    const std::map<int, int>& h2local = ep.assembly.asm_res[i].h2local;
    const StationParams& params = run.setup.stations[i].params;
    for (const auto& [sat, slot] : params.iono) {
        const auto local = h2local.find(slot);
        if (local == h2local.end() || local->second < 0 || static_cast<Eigen::Index>(local->second) >= x_r.size())
            continue;
        const std::string name = sat.str();
        const auto el = elevation.find(name);
        if (el == elevation.end()) continue;
        const double iono = params.slots[static_cast<std::size_t>(slot)].x_lin + x_r(local->second);
        if (std::isfinite(iono)) out.iono[{static_cast<int>(i), name}] = {iono, el->second};
    }
}

/// The chain's tree edges pinned on both bands of a considered pair, as links at the whole numbers of their pins.
void addTreeEdges(const NetworkRingFix& rf, const ChainEpochObs& chain, RingFixScreenEpoch& out) {
    std::map<std::pair<int, std::string>, std::vector<const ChainEdgeObs*>> bands;
    for (const ChainEdgeObs& e : chain.edges)
        if (e.family == "pair" && e.lambda_m > 0.0 && rf.signalOfConsideredPair(e.sys, e.signal))
            bands[{e.station, e.sat}].push_back(&e);
    for (auto& [link, edges] : bands) {
        if (edges.size() != 2) continue;   // pinned on one band alone: its pair is not whole
        if (edges[0]->lambda_m > edges[1]->lambda_m) std::swap(edges[0], edges[1]);
        const auto it = out.iono.find(link);
        if (it == out.iono.end()) {
            ++out.without_iono;
            continue;
        }
        RingFixScreenLink l;
        l.id = {link.first, link.second, edges[0]->signal, edges[1]->signal};
        l.role = RingFixScreenRole::Tree;
        l.group = edges[0]->group;
        l.lambda1 = edges[0]->lambda_m;
        l.lambda2 = edges[1]->lambda_m;
        l.n1 = std::llround(edges[0]->target_m / edges[0]->lambda_m);
        l.n2 = std::llround(edges[1]->target_m / edges[1]->lambda_m);
        l.iono_m = it->second.first;
        l.elevation_deg = it->second.second;
        out.links.push_back(std::move(l));
    }
}

}  // namespace

RingFixScreenEpoch networkRingFixScreenOpen(const NetworkRun& run, const NetworkEpoch& ep) {
    RingFixScreenEpoch out;
    if (!run.ctx.carry.ring_fix || !run.ctx.carry.ring_fix->link_iono_screen) return out;   // the gate
    // ---- From the run and the epoch ----
    const NetworkRingFix& rf = *run.ctx.carry.ring_fix;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::size_t n_built = std::min({stations.size(), est_index_of.size(), ep.assembly.asm_res.size(),
                                          ep.pass_a.modeled.size()});
    const ChainEpochObs* chain = ep.events.phase_datum.chain.get();
    const double dt = ep.clock.dt;
    // ---- End of the bindings ----
    out.on = dt > 0.0;
    out.false_per_day = rf.link_iono_screen_false_per_day;
    out.refuse_at_zero = rf.link_iono_screen_refuse_at_zero;
    out.dt_s = dt;
    if (!out.on) return out;
    out.ecef.reserve(stations.size());
    for (const NetStation& st : stations) out.ecef.push_back(st.ecef);
    for (std::size_t i = 0; i < n_built; ++i)
        if (est_index_of[i] >= 0) stationIonosphere(run, ep, i, out);
    if (chain != nullptr && chain->armed) addTreeEdges(rf, *chain, out);
    return out;
}

void networkRingFixScreenAct(NetworkRun& run, const NetworkEpoch& ep, const RingFixScreenEpoch& s,
                             const std::vector<RingFixEvent>& decisions) {
    if (!run.ctx.carry.ring_fix || !run.ctx.carry.ring_fix->link_iono_screen) return;   // the gate
    // ---- From the run and the epoch ----
    NetworkRingFix& rf = *run.ctx.carry.ring_fix;             // written: the tree-edge cut requests
    RingFixScreenTally& tally = run.ctx.counters.link_screen;   // written
    NetworkRunTraces& traces = run.traces;                    // written: the RINGFIX screen_* events
    NetworkLinkIonoWire& wire = run.setup.link_iono;          // written: the marks withdrawn
    const bool wire_on = run.ctx.knobs.emit_link_iono;
    const std::vector<NetStation>& stations = run.setup.stations;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    const GnssTime& t = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    // A named link's next decision closes its case.  Its numbers alone do not say whether the pair is another one: an
    // arc that restarts is numbered afresh.  Whether the new pair stood the test at this epoch does not depend on them.
    for (const RingFixEvent& ev : decisions) {
        if (ev.kind != RingFixEvent::Kind::Hold) continue;
        const auto it = tally.pending.find(ev.id);
        if (it == tally.pending.end()) continue;
        ++(it->second == std::make_pair(ev.gate.n1, ev.gate.n2) ? tally.again_same : tally.again_other);
        tally.again_stood += std::any_of(s.links.begin(), s.links.end(), [&ev](const RingFixScreenLink& l) {
            return l.role == RingFixScreenRole::Candidate && l.reading.state == LinkIonoState::Stands
                   && !(l.id < ev.id) && !(ev.id < l.id);
        });
        tally.pending.erase(it);
    }
    // The cuts older than the ring fix's event window are forgotten, so an edge named again is cut again.  Under the
    // tree-edge test's own cut mode that test keeps and closes its records.
    RingFixTreeEdgeTest& T = rf.tree_edge;
    if (rf.tree_edge_mode != RingFixTreeEdgeMode::Cut)
        for (auto it = T.cut.begin(); it != T.cut.end();)
            it = it->second.screen && now_s - it->second.cut_s >= rf.window_s ? T.cut.erase(it) : std::next(it);
    if (!s.on || s.links.empty()) return;

    ++tally.epochs;
    tally.without_iono += static_cast<long long>(s.without_iono);
    tally.refused += static_cast<long long>(s.refused);
    tally.expected += s.expected;
    if (wire_on) linkIonoOpenEpoch(wire, linkIonoEpochSeconds(t.week, t.tow));
    for (const RingFixScreenLink& l : s.links) {
        const std::size_t role = static_cast<std::size_t>(l.role);
        ++tally.links[role];
        ++tally.states[static_cast<std::size_t>(l.reading.state)];
        if (l.reading.state == LinkIonoState::Stands || l.reading.state == LinkIonoState::Named)
            tally.stations_tested.insert(l.id.station);
        if (l.reading.state != LinkIonoState::Named) continue;
        ++tally.named[role];
        tally.named_at_zero += l.at_zero;
        tally.named_links[role].add({l.id.station, l.id.sat, l.id.sig1 + "/" + l.id.sig2, -1});
        if (l.have_truth) ++(l.right ? tally.truth_right : tally.truth_wrong);
        if (wire_on && l.role != RingFixScreenRole::Candidate) wire.withdrawn.emplace(l.id.station, l.id.sat);
        const char* event = "screen_refuse";
        const char* action = "refuse";
        if (l.role == RingFixScreenRole::Held) {
            event = "screen_release";
            action = "release";
        } else if (l.role == RingFixScreenRole::Tree) {
            const net::ArcTuple edge{l.id.station, l.id.sat, l.id.sig1};
            if (T.requests.count(edge) != 0) continue;   // asked for already: the tree-edge test or the test after a stop
            if (T.cut.count(edge) != 0) {                // cut a moment ago: the chain's answer has the event window
                ++tally.cut_waiting;
                continue;
            }
            RingFixTreeEdgeCut c;
            c.group = l.group;
            c.sig2 = l.id.sig2;
            c.flag_s = now_s;
            c.request_s = now_s;
            c.screen = true;
            T.requests[edge] = c;
            ++T.requested;
            ++tally.cut_requested;
            event = "screen_cut";
            action = "cut_at_next_election";
        }
        // A tree edge's pair is the datum's zero, not a decision: its return is no "same" or "other" pair.
        if (l.role != RingFixScreenRole::Tree) tally.pending[l.id] = {l.n1, l.n2};
        traces.emitEvent(t, "RINGFIX", event, l.id.sat, ringFixStationName(stations, l.id.station), l.reading.off_m,
                         std::nullopt, action,
                         fmt::format("sig1={} sig2={} n1={} n2={} role={} off_m={:.3f} sigma_m={:.4f} step_m={:.3f}{}{}",
                                     l.id.sig1, l.id.sig2, l.n1, l.n2, ringFixScreenRoleName(l.role), l.reading.off_m,
                                     l.reading.sigma_m, l.reading.step_m, l.at_zero ? " at_zero" : "",
                                     l.have_truth ? (l.right ? " truth=right" : " truth=WRONG") : ""));
    }
    if (tally.first_tested_s < 0.0 && !tally.stations_tested.empty()) {
        tally.first_tested_s = now_s;
        log->info("Network (ring fix, link ionosphere screen): the first epoch with a tested link: {} of {} station(s) "
                  "have one.", tally.stations_tested.size(), stations.size());
    }
}

std::vector<std::string> ringFixScreenRunEndText(const RingFixScreenTally& t, const std::vector<std::string>& stations) {
    const auto state = [&t](LinkIonoState s) { return t.states[static_cast<std::size_t>(s)]; };
    const auto role = [](RingFixScreenRole r) { return static_cast<std::size_t>(r); };
    const long long read = t.links[0] + t.links[1] + t.links[2];
    const long long tested = state(LinkIonoState::Stands) + state(LinkIonoState::Named);
    std::vector<std::string> out;
    out.push_back(fmt::format(
        "{} epoch(s), {} link-epoch(s) with a whole pair: {} held, {} tree edges, {} about to be decided ({} more without an "
        "ionosphere state). Tested {} ({:.1f} %); not tested: three links or fewer on the satellite {}, no other link at "
        "the station {}, a scatter too wide for a step to show {}, not told from another link {}, a station or satellite "
        "split evenly {}.",
        t.epochs, read, t.links[role(RingFixScreenRole::Held)], t.links[role(RingFixScreenRole::Tree)],
        t.links[role(RingFixScreenRole::Candidate)], t.without_iono, tested,
        read > 0 ? 100.0 * static_cast<double>(tested) / static_cast<double>(read) : 0.0, state(LinkIonoState::FewLinks),
        state(LinkIonoState::LoneStation), state(LinkIonoState::WideScale), state(LinkIonoState::NotTold),
        state(LinkIonoState::Split)));
    if (t.stations_tested.empty()) {
        out.push_back(fmt::format("0 of {} station(s) ever had a link tested: no neighbours close enough for a step to "
                                  "show. Nothing was refused, released or cut.", stations.size()));
        return out;
    }
    std::string never;
    for (std::size_t i = 0; i < stations.size(); ++i)
        if (t.stations_tested.count(static_cast<int>(i)) == 0) never += (never.empty() ? "" : ", ") + stations[i];
    out.push_back(fmt::format("{} of {} station(s) had a link tested{}{}.", t.stations_tested.size(), stations.size(),
                              never.empty() ? "" : "; never: ", never));
    out.push_back(fmt::format(
        "Named: {} decision(s) refused, {} held link(s) released, {} tree-edge-epoch(s) with {} cut(s) asked (moved to "
        "another edge {}, released in place {}, gone before the election {}) and {} within the event window of the last "
        "cut. Decided again: {} at the numbers named, {} at others (another pair, or an arc numbered afresh since); {} "
        "of them stood the test, {} could not be tested; {} not since.",
        t.named[role(RingFixScreenRole::Candidate)], t.named[role(RingFixScreenRole::Held)],
        t.named[role(RingFixScreenRole::Tree)], t.cut_requested, t.cut_deseated, t.cut_in_place, t.cut_gone,
        t.cut_waiting, t.again_same, t.again_other, t.again_stood, t.again_same + t.again_other - t.again_stood,
        t.pending.size()));
    if (t.named_at_zero > 0)
        out.push_back(fmt::format("Of the decisions refused, {} because zero is refused, where the scatter could not tell "
                                  "half a step.", t.named_at_zero));
    out.push_back(fmt::format("Refused at zero: {} link-epoch(s), named or not, where the levels allow for {:.1f} with "
                              "nothing wrong; the rest is the ionosphere's own structure, passed over because no whole "
                              "step fits it.", t.refused, t.expected));
    if (t.truth_right + t.truth_wrong > 0)
        out.push_back(fmt::format("Simulation: named at the true pair {} (false), at another {}.", t.truth_right,
                                  t.truth_wrong));
    for (std::size_t r = 0; r < kRingFixScreenRoleCount; ++r) {
        if (t.named_links[r].empty()) continue;
        out.push_back(fmt::format("The first links named, {}: {}.", ringFixScreenRoleName(static_cast<RingFixScreenRole>(r)),
                                  t.named_links[r].text([&stations](const RingFixNamedLink& l) {
                                      return ringFixNamedLinkText(l, stations);
                                  })));
    }
    return out;
}

int networkRingFixScreenRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // ---- End of the bindings ----
    if (!ctx.carry.ring_fix || !ctx.carry.ring_fix->link_iono_screen) return 0;
    std::vector<std::string> names;
    names.reserve(v.setup.stations.size());
    for (const NetStation& st : v.setup.stations) names.push_back(st.name);
    for (const std::string& line : ringFixScreenRunEndText(ctx.counters.link_screen, names))
        log->warn("Network (ring fix, link ionosphere screen): {}", line);
    return 0;
}

}  // namespace GnssProcessor
