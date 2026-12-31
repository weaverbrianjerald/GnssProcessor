// A question to a station that stays in: the count of refused links asks, the station's own position answers.
// The file comment of include/network/qc/StationAsk.hpp states the rule and its reasons.

#include "network/qc/StationAsk.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"   // TimeUtils::continuousGpsSeconds (the verdict's clock)
#include "network/ar/FixedCycles.hpp"      // chi2Quantile
#include "network/ar/RingFix.hpp"          // NetworkRingFix (the links that hold)
#include "network/ar/RingFixHold.hpp"      // networkRingFixReleaseStationSince
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"        // NetworkEpoch
#include "network/driver/Run.hpp"          // NetworkRun
#include "network/driver/RunTypes.hpp"     // NetStation
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationBar.hpp"       // stationBarWindow, stationBarBegin
#include "network/qc/StationQuestion.hpp"  // stationQuestionBeginAfresh
#include "network/qc/StationReturn.hpp"    // StationUser, makeStationUser, stationUserEpoch
#include "network/qc/StationVerdict.hpp"   // StationVerdictCounters, stationVerdictOutByAnswer
#include "network/runend/RunEnd.hpp"
#include "network/solve/ChainFrame.hpp"     // ChainEpochObs, chainDatumReceiverOf
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <string_view>
#include <utility>

namespace GnssProcessor {

namespace {

/// Of a station's links held at this epoch, those that still hold.
int linksStillHeld(const NetworkRun& run, const StationAskTally& tally, int station) {
    const NetworkRingFix* rf = run.ctx.carry.ring_fix.get();
    if (rf == nullptr) return 0;
    return static_cast<int>(std::count_if(tally.epoch.begin(), tally.epoch.end(), [&](const StationAskTally::Row& r) {
        return r.station == station && r.held && std::any_of(rf->links.begin(), rf->links.end(), [&](const auto& l) {
                   return l.first.station == station && l.first.sat == r.sat && l.second.held;
               });
    }));
}

/// The probability of @p k or more refused links of @p n.
double upperTail(int n, int k, const StationAskRate& rate) {
    const std::vector<double> pmf = stationAskPmf(n, rate);
    return std::min(1.0, std::accumulate(pmf.begin() + k, pmf.end(), 0.0));
}

/// The other stations' (links, refused), all constellations together or one alone.
std::vector<std::pair<int, int>> countsOf(const std::vector<StationAskLinks>& others, std::optional<char> system) {
    std::vector<std::pair<int, int>> out;
    out.reserve(others.size());
    for (const StationAskLinks& o : others) {
        std::pair<int, int> sum{0, 0};
        for (const auto& [letter, nk] : o)
            if (!system || *system == letter) {
                sum.first += nk.first;
                sum.second += nk.second;
            }
        if (sum.first > 0) out.push_back(sum);
    }
    return out;
}

/// Every link together, each refused one weighed by the log-odds against a refusal in its constellation: the exact
/// upper tail of that sum when each constellation's count is a beta-binomial at the other stations' rate.
double weightedTail(const StationAskLinks& own, const std::vector<StationAskLinks>& others) {
    std::vector<std::pair<double, double>> dist{{0.0, 1.0}};   // (sum, probability)
    double observed = 0.0;
    bool formed = false;
    for (const auto& [letter, nk] : own) {
        const std::vector<std::pair<int, int>> o = countsOf(others, letter);
        if (static_cast<int>(o.size()) < StationAskRule::kMinOthers) continue;
        StationAskRate rate = stationAskRate(o);
        rate.mean = std::min(rate.mean, 0.5);   // a constellation refused more often than not speaks for nothing
        const double weight = std::log((1.0 - rate.mean) / rate.mean);
        const std::vector<double> pmf = stationAskPmf(nk.first, rate);
        std::vector<std::pair<double, double>> next;
        next.reserve(dist.size() * pmf.size());
        for (const auto& [sum, p] : dist)
            for (std::size_t k = 0; k < pmf.size(); ++k)
                next.emplace_back(sum + weight * static_cast<double>(k), p * pmf[k]);
        dist = std::move(next);
        observed += weight * nk.second;
        formed = true;
    }
    if (!formed) return 1.0;
    double tail = 0.0;
    for (const auto& [sum, p] : dist)
        if (sum >= observed - 1e-9) tail += p;
    return std::min(1.0, tail);
}

/// The end of a station's bar on new integers and datum roles.
void endBar(NetworkRun& run, const GnssTime& time, bool topo, int station, net::StationAskState& q, const char* cause) {
    if (topo)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_bar_ended", "", run.setup.stations[static_cast<std::size_t>(station)].name,
                             (TimeUtils::continuousGpsSeconds(time) - q.barred_s) / 60.0, std::nullopt, "recouple",
                             fmt::format("cause={};question={}", cause, q.open() ? "stands" : "answered"));
    q.barred_s = -1.0;
}

}  // namespace

void stationAskEnd(NetworkRun& run, const GnssTime& time, bool topo, int station, net::StationVerdictRecord& rec,
                   const char* cause) {
    if (topo)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_ask_ended", "", run.setup.stations[static_cast<std::size_t>(station)].name,
                             (TimeUtils::continuousGpsSeconds(time) - rec.ask.open_s) / 60.0, std::nullopt, "drop",
                             fmt::format("cause={};epochs={}", cause, rec.ask.epochs));
    run.setup.station_users.asked.erase(station);
    if (rec.first_proof.standsFor(rec.ask.open_s)) rec.first_proof = {};   // written down for this question
    const int asked = rec.ask.asked;
    const double p_ask = rec.ask.p_ask, ordinary_s = rec.ask.ordinary_s, fresh_s = rec.ask.fresh_s;
    // The bar outlives only "not moved": every other end hands the station to someone else or starts its windows anew.
    const double barred_s = std::string_view(cause) == "not_moved" ? rec.ask.barred_s : -1.0;
    // Closed at the held place, the links of its bar come back one an epoch.
    const bool held = std::string_view(cause) == "held";
    const double easing_s = held ? rec.ask.easing_s : -1.0;
    const std::string bar_of = held && rec.ask.easing() ? rec.ask.bar_of : std::string();
    rec.ask = net::StationAskState{};
    rec.ask.barred_s = barred_s;
    rec.ask.easing_s = easing_s;
    rec.ask.bar_of = bar_of;
    rec.ask.asked = asked;
    rec.ask.p_ask = p_ask;
    rec.ask.ordinary_s = ordinary_s;
    rec.ask.fresh_s = fresh_s;
}

std::optional<StationAskForm> stationAskFormOf(const std::string& name) {
    if (name == "off") return StationAskForm::Off;
    if (name == "links") return StationAskForm::Links;
    if (name == "by_system") return StationAskForm::BySystem;
    return std::nullopt;
}

std::map<int, StationAskLinks> stationAskCount(const StationAskTally& tally, bool leave_shared_out, long long* left_out) {
    using Link = StationAskTally::Link;
    const auto speaks = [&tally](const Link& l) { return 2 * (l.refused + l.held) >= tally.epochs; };
    const auto refuses = [&tally](const Link& l) { return 2 * l.refused >= tally.epochs; };
    std::map<std::string, std::pair<int, int>> says;   // satellite -> its links that have a say, and those that refuse
    if (leave_shared_out)
        for (const auto& [station, sats] : tally.window)
            for (const auto& [sat, l] : sats) {
                if (!speaks(l)) continue;
                std::pair<int, int>& nk = says[sat];
                ++nk.first;
                if (refuses(l)) ++nk.second;
            }
    std::map<int, StationAskLinks> links;
    for (const auto& [station, sats] : tally.window)
        for (const auto& [sat, l] : sats) {
            if (2 * l.rows < tally.epochs || sat.empty()) continue;
            if (leave_shared_out) {
                const auto it = says.find(sat);
                auto [n, k] = it != says.end() ? it->second : std::pair<int, int>{0, 0};
                if (speaks(l)) {   // the station's own link has no say about itself
                    --n;
                    if (refuses(l)) --k;
                }
                if (n >= StationAskRule::kSharedLinks && 2 * k > n) {
                    if (left_out != nullptr) ++*left_out;
                    continue;
                }
            }
            std::pair<int, int>& nk = links[station][sat.front()];
            ++nk.first;
            if (2 * l.refused >= l.rows) ++nk.second;
        }
    return links;
}

StationAskRate stationAskRate(const std::vector<std::pair<int, int>>& links) {
    StationAskRate r;
    double total = 0.0, refused = 0.0, squares = 0.0;
    for (const auto& [n, k] : links) {
        if (n <= 0) continue;
        ++r.stations;
        total += n;
        refused += k;
        squares += static_cast<double>(n) * n;
    }
    if (total <= 0.0) return r;
    const double raw = refused / total;
    r.mean = std::clamp(raw, 0.5 / total, 1.0 - 0.5 / total);
    const double groups = r.stations;
    if (raw <= 0.0 || raw >= 1.0 || groups < 2.0 || total <= groups) return r;
    double between = 0.0, within = 0.0;
    for (const auto& [n, k] : links) {
        if (n <= 0) continue;
        const double share = static_cast<double>(k) / n;
        between += n * (share - raw) * (share - raw);
        within += k * (1.0 - share);
    }
    between /= groups - 1.0;
    within /= total - groups;
    const double n0 = (total - squares / total) / (groups - 1.0);
    const double denominator = between + (n0 - 1.0) * within;
    r.rho = denominator > 0.0 ? std::clamp((between - within) / denominator, 0.0, 0.95) : 0.0;
    return r;
}

std::vector<double> stationAskPmf(int n, const StationAskRate& rate) {
    std::vector<double> pmf(static_cast<std::size_t>(std::max(n, 0)) + 1, 0.0);
    const bool binomial = rate.rho < 1e-6;
    const double scale = binomial ? 0.0 : (1.0 - rate.rho) / rate.rho;
    const double a = rate.mean * scale, b = (1.0 - rate.mean) * scale;
    for (int k = 0; k <= n; ++k) {
        const double choose = std::lgamma(n + 1.0) - std::lgamma(k + 1.0) - std::lgamma(n - k + 1.0);
        const double body = binomial
            ? k * std::log(rate.mean) + (n - k) * std::log1p(-rate.mean)
            : std::lgamma(k + a) + std::lgamma(n - k + b) - std::lgamma(n + a + b)
                  - (std::lgamma(a) + std::lgamma(b) - std::lgamma(a + b));
        pmf[static_cast<std::size_t>(k)] = std::exp(choose + body);
    }
    return pmf;
}

double stationAskProbability(StationAskForm form, const StationAskLinks& own, const std::vector<StationAskLinks>& others) {
    int n = 0, k = 0;
    for (const auto& [letter, nk] : own) {
        n += nk.first;
        k += nk.second;
    }
    if (form == StationAskForm::Off || k == 0) return 1.0;
    if (form == StationAskForm::BySystem) return weightedTail(own, others);
    const std::vector<std::pair<int, int>> o = countsOf(others, std::nullopt);
    if (static_cast<int>(o.size()) < StationAskRule::kMinOthers) return 1.0;
    return upperTail(n, k, stationAskRate(o));
}

std::string stationAskSystems(const StationAskLinks& own, const std::vector<StationAskLinks>& others) {
    std::string out;
    char least = 0;
    double p_least = std::numeric_limits<double>::infinity();
    for (const auto& [letter, nk] : own) {
        const double p = stationAskProbability(StationAskForm::BySystem, {{letter, nk}}, others);
        if (p <= StationAskRule::kOrdinary) out += letter;
        if (p < p_least) {
            p_least = p;
            least = letter;
        }
    }
    return out.empty() && least != 0 ? std::string(1, least) : out;
}

StationAskAnswer stationAskStep(net::StationAskState& q, const StationUserEpoch& e, double& p) {
    using R = StationAskRule;
    ++q.epochs;
    q.held_run = e.held ? q.held_run + 1 : 0;
    q.misfit.emplace_back(e.phase_z2, e.phase_n);
    while (static_cast<int>(q.misfit.size()) > R::kAnswerEpochs) q.misfit.pop_front();
    double z2 = 0.0;
    long long rows = 0;
    for (const auto& [sum, count] : q.misfit) {
        z2 += sum;
        rows += count;
    }
    // The receiver's own variance factor.  Never under 1: a small misfit does not show that its error is small.
    const double factor = rows > 0 ? std::max(1.0, z2 / static_cast<double>(rows)) : 1.0;
    p = 1.0;
    const double se = e.sigma_enu.x(), sn = e.sigma_enu.y();
    if (se > 0.0 && sn > 0.0 && std::isfinite(se) && std::isfinite(sn)) {
        const double te = e.offset_enu.x() / se, tn = e.offset_enu.y() / sn;
        p = std::exp(-0.5 * (te * te + tn * tn) / factor);   // chi-square with 2 degrees of freedom
    }
    // Without integers the receiver says nothing: a float takes its error into the ambiguities and states too little.
    const bool contradicts = p < R::kAnswerLevel;
    q.moved_run = contradicts && e.held ? q.moved_run + 1 : 0;
    // "Not moved" only from a receiver that would have seen a move: the level's bound at its stated sigma.
    const double bound = std::sqrt(-2.0 * std::log(R::kAnswerLevel) * factor) * std::max(se, sn);
    const bool sees = se > 0.0 && sn > 0.0 && std::isfinite(bound) && bound <= R::kSeenM;
    q.clear_run = !contradicts && sees ? q.clear_run + 1 : 0;
    if (q.moved_run >= R::kAnswerEpochs) return StationAskAnswer::Moved;
    if (q.held_run >= R::kHeldEpochs && q.clear_run >= R::kAnswerEpochs) return StationAskAnswer::NotMoved;
    return StationAskAnswer::None;
}

StationAskShift stationAskCommonShift(const std::vector<StationAskTally::Row>& rows) {
    using R = StationAskRule;
    std::map<char, std::vector<const StationAskTally::Row*>> free_of;
    std::map<char, std::pair<int, int>> held_refused;
    for (const StationAskTally::Row& r : rows) {
        if (r.sat.empty()) continue;
        std::pair<int, int>& hr = held_refused[r.sat.front()];
        if (r.held) ++hr.first;
        if (r.refused) ++hr.second;
        if (!r.held && std::isfinite(r.frac) && r.sigma > 0.0) free_of[r.sat.front()].push_back(&r);
    }
    StationAskShift best;
    for (const auto& [letter, links] : free_of) {
        const int n = static_cast<int>(links.size());
        if (n < R::kShiftLinks || held_refused[letter].second < R::kShiftRefused) continue;
        int others_held = 0, others_refused = 0;
        for (const auto& [other, hr] : held_refused)
            if (other != letter) {
                others_held += hr.first;
                others_refused += hr.second;
            }
        if (others_refused > 0 || others_held < R::kShiftOthersHeld) continue;
        // The fractions live on a circle: each link in turn opens it, and the best agreement counts.
        double misfit = std::numeric_limits<double>::infinity(), shift = 0.0, var = 0.0;
        for (const StationAskTally::Row* from : links) {
            double sw = 0.0, swf = 0.0;
            for (const StationAskTally::Row* r : links) {
                const double f = r->frac - std::round(r->frac - from->frac), w = 1.0 / (r->sigma * r->sigma);
                sw += w;
                swf += w * f;
            }
            const double c = swf / sw;
            double t = 0.0;
            for (const StationAskTally::Row* r : links) {
                const double f = r->frac - std::round(r->frac - from->frac);
                t += (f - c) * (f - c) / (r->sigma * r->sigma);
            }
            if (t < misfit) {
                misfit = t;
                shift = c - std::round(c);
                var = 1.0 / sw;
            }
        }
        if (misfit > fcyc::chi2Quantile(n - 1, 1.0 - R::kShiftLevel)) continue;
        if (shift * shift / var < fcyc::chi2Quantile(1, 1.0 - R::kShiftLevel)) continue;
        if (n > best.links) best = {letter, shift, misfit, n};
    }
    return best;
}

void stationAskTallyLink(StationAskTally& tally, int station, const std::string& sat, bool refused, bool held, double frac,
                         double sigma) {
    tally.epoch.push_back({station, sat, refused, held, frac, sigma});
}

void stationAskWindow(NetworkRun& run, const NetworkEpoch& ep, const std::vector<bool>& shielded) {
    NetworkRunContext& ctx = run.ctx;
    if (ctx.knobs.station_ask == StationAskForm::Off) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    const double pl_now_s = ep.clock.pl_now_s;
    StationAskTally& tally = ctx.carry.station_ask;         // written
    StationAskCounters& n = ctx.counters.ask;               // written
    const GnssTime& time = ep.se.time;
    const long long now_window = ctx.carry.verdict_windows.open;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // Answered by the return's own proof (network/qc/StationQuestion.hpp): shared satellites left out, by constellation,
    // and its bar has ends of its own (network/qc/StationBar.hpp).
    const bool proof = ctx.knobs.station_question != StationQuestionForm::Off;
    const bool bars = stationQuestionBars(ctx.knobs.station_question);
    // ---- End of the bindings ----
    using R = StationAskRule;
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    // The earthquake response has the station: its opening stands, or its shield does.  It is the one that acts there.
    const auto openedByResponse = [&sta_rows, &shielded, pl_now_s](int station) {
        const net::StationPositionCarry* pc = net::get(sta_rows, StationId{station}, &net::StationState::pos);
        return (pc != nullptr && pc->opening && pc->opening->standsAt(pl_now_s))
               || (static_cast<std::size_t>(station) < shielded.size() && shielded[static_cast<std::size_t>(station)]);
    };
    // A station answered "not moved" whose links go on being refused by one shift: its first link is a wrong one.
    std::map<int, std::vector<StationAskTally::Row>> answered;
    for (const StationAskTally::Row& r : tally.epoch) {
        const net::StationVerdictRecord* rec = net::get(sta_rows, StationId{r.station}, &net::StationState::verdict);
        if (rec != nullptr && !rec->ask.open() && now_s < rec->ask.again_s && !rec->ask.opened_first
            && rec->state != net::StationVerdictState::Out && rec->final_out == net::StationVerdictFinal::None
            && !openedByResponse(r.station))
            answered[r.station].push_back(r);
    }
    // An epoch at which the test is not read ends its run of epochs.
    for (int si = 0; si < static_cast<int>(stations.size()); ++si) {
        const net::StationVerdictRecord* rec = net::get(sta_rows, StationId{si}, &net::StationState::verdict);
        if (rec != nullptr && rec->ask.shift_run > 0 && answered.count(si) == 0)
            net::put(sta_rows, StationId{si}, &net::StationState::verdict).ask.shift_run = 0;
    }
    for (const auto& [station, rows] : answered) {
        net::StationAskState& q = net::put(sta_rows, StationId{station}, &net::StationState::verdict).ask;
        const StationAskShift s = stationAskCommonShift(rows);
        q.shift_run = s.system != 0 && (q.shift_run == 0 || s.system == q.shift_system) ? q.shift_run + 1 : s.system != 0 ? 1 : 0;
        q.shift_system = s.system;
        if (q.shift_run < R::kAnswerEpochs) continue;
        q.shift_run = 0;
        q.opened_first = true;
        q.restart_system = s.system;
        tally.window.erase(station);   // its refusals so far belong to the arcs that end here: they ask nothing
        ++n.first_links;
        const std::string& name = stations[static_cast<std::size_t>(station)].name;
        ctx.counters.sv_report.push_back(fmt::format("FIRST LINK {} at tow {:.1f}: not moved, yet {} free link(s) of {} share "
                                                     "a shift of {:.3f} cycle (chi-square {:.1f}) for {} epochs in a row; its "
                                                     "arcs of that constellation start anew", name, time.tow, s.links, s.system,
                                                     s.shift, s.misfit, R::kAnswerEpochs));
        if (topo)
            run.traces.emitEvent(time, "TOPOLOGY", "sta_first_link", "", name, s.shift, std::nullopt, "restart",
                                 fmt::format("system={};links={};misfit={:.2f}", s.system, s.links, s.misfit));
    }
    if (tally.open >= 0 && now_window > tally.open && tally.epochs > 0) {
        ++n.windows;
        const std::map<int, StationAskLinks> links = stationAskCount(tally, proof, &ctx.counters.question.shared);
        for (const auto& [station, own] : links) {
            const net::StationVerdictRecord* seen = net::get(sta_rows, StationId{station}, &net::StationState::verdict);
            if (seen == nullptr || seen->state == net::StationVerdictState::Out
                || seen->final_out != net::StationVerdictFinal::None || seen->return_pending)
                continue;
            std::vector<StationAskLinks> others;
            others.reserve(links.size());
            for (const auto& [other, l] : links)
                if (other != station) others.push_back(l);
            const double p = stationAskProbability(ctx.knobs.station_ask, own, others);
            if (p > R::kOrdinary) {
                net::StationAskState& q = net::put(sta_rows, StationId{station}, &net::StationState::verdict).ask;
                q.ordinary_s = now_s;
                // While the question stands one refused link is enough to go on: a station that stands wrong comes close to
                // an ordinary count, and what it fixed then would be wrong.
                const bool refused_none = std::all_of(own.begin(), own.end(), [](const auto& c) { return c.second.second == 0; });
                if (!proof && q.barred() && (!q.open() || refused_none)) {
                    ++n.bars_quiet;
                    endBar(run, time, topo, station, q, "ordinary");
                }
            }
            if (bars) stationBarWindow(run, ep, station, own, p);
            // Read as rule K reads a station: from its seventh window with rows in a row.
            if (seen->k_present <= StationVerdictRule::kFractionFirstWindows) continue;
            ++n.read;
            const std::string& name = stations[static_cast<std::size_t>(station)].name;
            if (p < n.smallest_p) {
                n.smallest_p = p;
                n.smallest_at = fmt::format("{} at tow {:.1f}", name, time.tow);
            }
            if (p > R::kAskLevel) continue;
            ++n.under;
            const bool waiting = now_s < seen->ask.again_s;
            // Within the wait only a less probable count asks again, and none while one shift explains the refused links:
            // a new question would end the first link's test every time.
            if (seen->ask.open() || (waiting && (p >= seen->ask.p_ask || seen->ask.shift_run > 0))) {
                ++n.repeated;
                // While the question stands its trouble bars again, and another constellation's the whole station.
                if (bars && seen->ask.open()) stationBarBegin(run, ep, station, stationAskSystems(own, others), "again");
                continue;
            }
            if (waiting) ++n.asked_again;
            if (openedByResponse(station)) {
                ++n.not_asked_shield;
                continue;
            }
            std::string counts;
            for (const auto& [letter, nk] : own)
                counts += fmt::format("{}{}:{}/{}", counts.empty() ? "" : ",", letter, nk.second, nk.first);
            net::StationVerdictRecord& rec = net::put(sta_rows, StationId{station}, &net::StationState::verdict);
            // A question asked past the wait begins a new row of questions: what an old fresh start did is forgotten.
            if (!waiting && now_s - rec.ask.fresh_s >= R::kAgainS) rec.ask.fresh_s = -1.0;
            // The integers decided since its last ordinary window were decided in the same trouble (none yet: all of them).
            const std::string systems = proof ? stationAskSystems(own, others) : std::string();
            const long long given_up = networkRingFixReleaseStationSince(run, ep, station, rec.ask.ordinary_s, systems);
            n.given_up += given_up;
            // Refused again under the easing its closing at the held place left it with, and no link left that holds: no second
            // proof of the same place, it begins afresh now.  A datum receiver takes the question's way (out with its data).
            // Nor after a closing without a proof: nothing says there that the place is right, so it is asked in full.
            if (bars && waiting && !rec.ask.unproven && rec.ask.fresh_s < 0.0 && rec.ask.easesSince(rec.ask.again_s - R::kAgainS)
                && chainDatumReceiverOf(ep.events.phase_datum.chain.get(), name).empty() && linksStillHeld(run, tally, station) == 0
                && !stationCarriedPlace(ctx, station)) {
                const int asked = rec.ask.asked;
                const double ordinary_s = rec.ask.ordinary_s;
                rec.ask = net::StationAskState{};
                rec.ask.asked = asked;
                rec.ask.ordinary_s = ordinary_s;
                rec.ask.p_ask = p;
                rec.ask.again_s = now_s + R::kAgainS;
                ++ctx.counters.question.fresh_at_once;
                // Its proof settled minutes ago, so its place is known to the settle test's bars at least.
                stationQuestionBeginAfresh(run, ep, station, rec,
                                           {StationUserRule::kSigmaHM, StationUserRule::kSigmaHM, StationUserRule::kSigmaUM},
                                           fmt::format("asked_again;refused={};p={:.1e}", counts, p));
                continue;
            }
            // And every link decided in the hour before, whatever its constellation: what makes the links refused now may have
            // been there when they were decided.
            const long long young = bars ? networkRingFixReleaseStationSince(run, ep, station, now_s - kStationQuestionYoungS) : 0;
            n.given_up += young;
            ctx.counters.question.young_links += young;
            const int asked = rec.ask.asked + 1;
            const bool unproven = waiting && rec.ask.unproven;
            const double ordinary_s = rec.ask.ordinary_s, fresh_s = rec.ask.fresh_s;
            const double barred_s = rec.ask.barred() ? rec.ask.barred_s : proof ? -1.0 : now_s;
            const std::string bar_of = rec.ask.barred() ? rec.ask.bar_of : std::string();   // a return's bar goes on
            const StationBarBy bar_by = rec.ask.barred() ? rec.ask.bar_by : StationBarBy::Question;
            rec.ask = net::StationAskState{};
            rec.ask.barred_s = barred_s;
            rec.ask.bar_of = bar_of;
            rec.ask.bar_by = bar_by;
            rec.ask.ordinary_s = ordinary_s;
            rec.ask.fresh_s = fresh_s;
            rec.ask.again = waiting && fresh_s < 0.0;   // never twice in a row: a fresh start that did not help is not repeated
            rec.ask.unproven = unproven;
            rec.ask.open_s = now_s;
            rec.ask.p_ask = p;
            rec.ask.asked = asked;
            ++n.opened;
            ctx.counters.sv_report.push_back(fmt::format("ASKED {} at tow {:.1f}: refused links {} ({:.1e} at the other "
                                                         "stations' rate, at or under {:g}); {} integer(s) decided since its "
                                                         "last ordinary window given up; it stays in, {}",
                                                         name, time.tow, counts, p, R::kAskLevel, given_up,
                                                         proof ? "and its own still receiver proves its place beside the network"
                                                               : "with no new integer and no datum role, until its own "
                                                                 "receiver answers"));
            if (topo)
                run.traces.emitEvent(time, "TOPOLOGY", "sta_asked", "", name, p, R::kAskLevel, "ask",
                                     fmt::format("refused={};question={};given_up={};young={};ordinary={:.1f}{}", counts, asked,
                                                 given_up, young, ordinary_s < 0.0 ? -1.0 : std::fmod(ordinary_s, 604800.0),
                                                 proof ? ";systems=" + systems : std::string()));
            if (bars) stationBarBegin(run, ep, station, systems, "question");
        }
        tally.window.clear();
        tally.epochs = 0;
    }
    if (now_window != tally.open) {
        tally.open = now_window;
        tally.window.clear();
        tally.epochs = 0;
    }
    if (!tally.epoch.empty()) ++tally.epochs;
    for (const StationAskTally::Row& r : tally.epoch) {
        StationAskTally::Link& l = tally.window[r.station][r.sat];
        ++l.rows;
        if (r.refused) ++l.refused;
        if (r.held) ++l.held;
        if (r.held || r.refused || std::isfinite(r.frac)) ++l.tested;
    }
    tally.epoch.clear();
}

void networkStationAsk(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (ctx.knobs.station_ask == StationAskForm::Off || ctx.knobs.station_question != StationQuestionForm::Off) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    StationUserSet& user_set = run.setup.station_users;     // written: the receivers of the questions
    StationAskCounters& n = ctx.counters.ask;               // written
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const NetworkSolutionEpoch& sol = ep.prep.sol;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // ---- End of the bindings ----
    using R = StationAskRule;
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int si = static_cast<int>(i);
        const net::StationVerdictRecord* seen = net::get(sta_rows, StationId{si}, &net::StationState::verdict);
        if (seen == nullptr) continue;
        if (!seen->ask.open() && seen->ask.barred()) {   // answered "not moved", its links still refused
            const net::StationPositionCarry* carry = net::get(sta_rows, StationId{si}, &net::StationState::pos);
            const char* cause = seen->state == net::StationVerdictState::Out || seen->final_out != net::StationVerdictFinal::None
                                        || seen->return_pending ? "out_by_another"
                                : carry != nullptr && carry->opening && carry->opening->standsAt(ep.clock.pl_now_s) ? "station_opened"
                                : ctx.carry.station_ask.restart ? "network_gap"
                                : now_s >= seen->ask.again_s    ? "limit"
                                                                : nullptr;
            if (cause != nullptr) {
                ++n.bars_other;
                endBar(run, se.time, topo, si, net::put(sta_rows, StationId{si}, &net::StationState::verdict).ask, cause);
            }
        }
        if (!seen->ask.open()) continue;
        net::StationVerdictRecord& rec = net::put(sta_rows, StationId{si}, &net::StationState::verdict);
        const std::string& name = stations[i].name;
        // One actor at a time: a station out belongs to the return, an opened one to the earthquake response.
        if (rec.state == net::StationVerdictState::Out || rec.final_out != net::StationVerdictFinal::None
            || rec.return_pending) {
            ++n.overtaken;
            stationAskEnd(run, se.time, topo, si, rec, "out_by_another");
            continue;
        }
        const net::StationPositionCarry* pc = net::get(sta_rows, StationId{si}, &net::StationState::pos);
        if (pc != nullptr && pc->opening && pc->opening->standsAt(ep.clock.pl_now_s)) {
            ++n.ended_opening;
            stationAskEnd(run, se.time, topo, si, rec, "station_opened");
            continue;
        }
        if (ctx.carry.station_ask.restart) {
            ++n.ended_gap;
            stationAskEnd(run, se.time, topo, si, rec, "network_gap");
            continue;
        }
        const double minutes = (now_s - rec.ask.open_s) / 60.0;
        if (now_s - rec.ask.open_s >= R::kLimitS - 1e-6) {
            ++n.no_answer;
            const long long epochs = rec.ask.epochs;
            const int held = rec.ask.held_run;
            stationAskEnd(run, se.time, topo, si, rec, "no_answer");
            stationVerdictOutByAnswer(run, se.time, si,
                                      fmt::format("no answer: its own receiver had none {:.0f} min after the question "
                                                  "({} epoch(s) with a solution, integers held at the last {})",
                                                  minutes, epochs, held),
                                      now_s, R::kLimitS);
            continue;
        }
        const auto obs = se.by_station.find(name);
        if (obs == se.by_station.end() || obs->second.empty()) continue;
        std::unique_ptr<StationUser>& slot = user_set.asked[si];
        if (!slot) {
            slot = makeStationUser(run, stations[i], now_s, /*still=*/false);
            if (!slot->engine) ++n.receivers_failed;
        }
        const std::optional<StationUserEpoch> e = stationUserEpoch(*slot, obs->second, sol);
        if (!e) {
            rec.ask.moved_run = rec.ask.clear_run = rec.ask.held_run = 0;   // "in a row" ends at an epoch without a solution
            continue;
        }
        ++n.receiver_epochs;
        double p = 1.0;
        const StationAskAnswer answer = stationAskStep(rec.ask, *e, p);
        const double off = std::hypot(e->offset_enu.x(), e->offset_enu.y());
        const std::string at = fmt::format("enu={:.4f};{:.4f};{:.4f};sigma={:.4f};{:.4f};{:.4f};minutes={:.1f};held_run={};"
                                           "moved_run={};clear_run={}",
                                           e->offset_enu.x(), e->offset_enu.y(), e->offset_enu.z(), e->sigma_enu.x(),
                                           e->sigma_enu.y(), e->sigma_enu.z(), minutes, rec.ask.held_run,
                                           rec.ask.moved_run, rec.ask.clear_run);
        if (answer == StationAskAnswer::None) {
            if (topo && rec.ask.epochs % R::kAnswerEpochs == 0)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_ask_window", "", name, p, R::kAnswerLevel, "measure_only", at);
            continue;
        }
        if (topo)
            traces.emitEvent(se.time, "TOPOLOGY", "sta_answered", "", name, p, R::kAnswerLevel,
                             answer == StationAskAnswer::Moved ? "decouple" : "keep",
                             fmt::format("answer={};{}", answer == StationAskAnswer::Moved ? "moved" : "not_moved", at));
        const std::string where = fmt::format("E {:.4f} N {:.4f} m off its held coordinate (stated {:.4f} {:.4f} m)",
                                              e->offset_enu.x(), e->offset_enu.y(), e->sigma_enu.x(), e->sigma_enu.y());
        if (answer == StationAskAnswer::Moved) {
            ++n.moved;
            stationAskEnd(run, se.time, topo, si, rec, "moved");
            stationVerdictOutByAnswer(run, se.time, si,
                                      fmt::format("its own position: {}, contradicted at {:g} for {} epochs in a row, "
                                                  "{:.0f} min after the question", where, R::kAnswerLevel,
                                                  R::kAnswerEpochs, minutes),
                                      off, StationUserRule::kFloorHM);
            continue;
        }
        ++n.not_moved;
        ctx.counters.sv_report.push_back(fmt::format("NOT MOVED {} at tow {:.1f}: {}, {:.0f} min after the question; it "
                                                     "stays in, no new question for {:.0f} min", name, se.time.tow, where,
                                                     minutes, R::kAgainS / 60.0));
        stationAskEnd(run, se.time, topo, si, rec, "not_moved");   // opened_first is cleared with it: one opening an answer
        rec.ask.again_s = now_s + R::kAgainS;
    }
    ctx.carry.station_ask.restart = false;
}

int networkStationAskRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (ctx.knobs.station_ask == StationAskForm::Off || ctx.knobs.station_question != StationQuestionForm::Off) return 0;
    const StationAskCounters& n = ctx.counters.ask;
    long long standing = 0;
    std::string names;
    for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
        const net::StationVerdictRecord* rec =
            net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
        if (rec == nullptr || !rec->ask.open()) continue;
        ++standing;
        names += (names.empty() ? "" : " ") + v.setup.stations[i].name;
    }
    v.log->info("Network (station verdict, the question): ARMED, form {} (network.station_verdict_ask); rule K takes nobody "
                "out.  {} window(s) closed, {} station-window(s) read, {} at or under {:g} (smallest {:.1e}{}): {} "
                "question(s) opened ({} within two hours of an answer, at a less probable count), {} repeated at a standing or just answered "
                "question, {} not opened at a station the "
                "earthquake response had opened.  Answers: {} moved (out), {} not moved, {} none within {:.0f} min (out); {} "
                "ended by another out edge, {} by an opening, {} by a network-wide gap; {} stand at the end{}{}.  {} "
                "receiver epoch(s), {} receiver(s) failed to start.  {} integer(s) given up at the questions, {} link(s) that "
                "left the tree under a bar kept none; {} bar(s) ended at an ordinary window, {} otherwise; {} wrong first "
                "link(s) opened after \"not moved\".  Rule K's own bar named {} time(s) and took nobody out.  0 read is "
                "inert wiring.",
                ctx.knobs.station_ask == StationAskForm::BySystem ? "by_system" : "links", n.windows, n.read, n.under,
                StationAskRule::kAskLevel, n.smallest_p, n.smallest_at.empty() ? "" : ", " + n.smallest_at, n.opened,
                n.asked_again, n.repeated, n.not_asked_shield, n.moved, n.not_moved, n.no_answer, StationAskRule::kLimitS / 60.0,
                n.overtaken, n.ended_opening, n.ended_gap, standing, names.empty() ? "" : ": ", names, n.receiver_epochs,
                n.receivers_failed, n.given_up, n.not_inherited, n.bars_quiet, n.bars_other, n.first_links, n.k_not_acting);
    return 0;
}

}  // namespace GnssProcessor
