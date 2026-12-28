/**
 * @file FastProduct.cpp
 * @brief The one product of two processes (include/network/emit/FastProduct.hpp).
 */
#include "network/emit/FastProduct.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/SetupResult.hpp"
#include "network/runend/RunEnd.hpp"
#include "network/solve/FastRows.hpp"           // fastClockIndex
#include "network/solve/SolveHandOver.hpp"
#include "network/state/RunContext.hpp"
#include "network/diag/RunTraces.hpp"            // the folder of the run's logs
#include "rinex/MultiRinexSync.hpp"             // SyncedEpoch

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace GnssProcessor {

namespace {

/// An epoch's name among the slow product's: whole seconds, since neither product has two epochs in one second.
long long secondOf(double t_s) { return std::llround(t_s); }

/// The status line of an epoch without clocks.
NetworkProducerStatus withheldStatus(const GnssTime& now) {
    NetworkProducerStatus s;
    s.time = now;
    s.state = NetworkProducerStatus::State::WithheldGate;
    s.withheld = "*";
    return s;
}

/// Joins the marks of the solve taken up, and of every epoch the slow product has between the one before and it, with what still
/// waits.  Which these are goes by the product's own memory: an epoch of this process may have ended before it wrote, and a solve
/// whose hand-over never came still said what it said.
void noteTakenUp(NetworkFastProduct& product, long long taken, FastProductCounters& c) {
    const bool first = !product.out && !product.marks;
    if (!product.marks) product.marks.emplace();
    if (first) {   // the file begins here: what stood before it stands, what happened before it does not matter
        for (const auto& [t, solve] : product.solves)
            if (t < taken) product.marks->add(solve);
        product.marks->onlyStanding();
    } else {
        for (auto it = product.solves.upper_bound(product.taken); it != product.solves.end() && it->first < taken; ++it) {
            product.marks->add(it->second);
            ++c.fp_joined;
        }
    }
    if (const auto it = product.solves.find(taken); it != product.solves.end()) {
        product.marks->add(it->second);
        ++c.fp_taken;
    }
    product.taken = taken;
    product.solves.erase(product.solves.begin(), product.solves.lower_bound(taken));   // an older one is never asked for again
}

}  // namespace

std::map<SatId, FastClockMove> fastClockMoves(const std::vector<FastClock>& clocks, const SolveHandOver& solve) {
    std::map<SatId, double> risen_s;   // the start of a satellite's oldest arc, over all stations
    for (const std::map<SatId, HandOverSight>& station : solve.sights)
        for (const auto& [sat, sight] : station)
            for (const HandOverArc& arc : sight.arcs) {
                const auto [it, fresh] = risen_s.emplace(sat, arc.start_s);
                if (!fresh) it->second = std::min(it->second, arc.start_s);
            }
    const std::map<SatId, double> held = fastClocksOf(solve, fastClockIndex(solve));
    std::map<SatId, FastClockMove> out;
    for (const FastClock& clock : clocks) {
        const auto before = held.find(clock.sat);
        if (before == held.end()) continue;
        const auto risen = risen_s.find(clock.sat);
        const bool young = risen != risen_s.end() && risen->second > solve.t_s - kFastProductYoungS;
        out[clock.sat] = FastClockMove{clock.clock_m - before->second, clock.stations, young};
    }
    return out;
}

void FastProductMarks::add(const NetworkProductRecord& solve) {
    if (solve.datum_changed) {
        datum_changed = true;
        if (solve.datum_consts.empty()) every_constellation = true;
        datum_consts.insert(solve.datum_consts.begin(), solve.datum_consts.end());
    }
    retro_sats.insert(solve.retro_sats.begin(), solve.retro_sats.end());
    for (const NetworkSatSolution& s : solve.epoch.sats) {
        if (s.level_step_m != 0.0) level_step_m[s.sat] += s.level_step_m;
        for (const auto& [signal, step] : s.cb_level_step_m)
            if (step != 0.0) code_step_m[{s.sat, signal}] += step;
    }
    if (solve.contract_refresh.present) contract = solve.contract_refresh;
    if (solve.declaration_refresh) declaration = solve.declaration_refresh;
    brdc_records.insert(brdc_records.end(), solve.brdc_records.begin(), solve.brdc_records.end());
    sites.insert(sites.end(), solve.link_sites.begin(), solve.link_sites.end());
}

void FastProductMarks::onlyStanding() {
    datum_changed = every_constellation = false;
    datum_consts.clear();
    retro_sats.clear();
    level_step_m.clear();
    code_step_m.clear();
}

FastProductEpoch fastProductEpoch(const NetworkProductRecord& solve, const std::map<SatId, FastClockMove>& clocks, const GnssTime& now,
                                  double age_s, const FastProductMarks* marks, const std::map<std::string, double>& owed_level_m) {
    FastProductEpoch out;
    out.epoch = solve.epoch;
    out.epoch.epoch_time = now;
    out.epoch.solve_time = solve.epoch.epoch_time;
    for (NetworkSatSolution& s : out.epoch.sats) {
        s.level_step_m = 0.0;
        s.cb_level_step_m.clear();
        if (marks != nullptr) {
            if (const auto step = marks->level_step_m.find(s.sat); step != marks->level_step_m.end()) s.level_step_m = step->second;
            for (auto step = marks->code_step_m.lower_bound({s.sat, std::string{}});
                 step != marks->code_step_m.end() && step->first.first == s.sat; ++step)
                s.cb_level_step_m[step->first.second] = step->second;
        }
        if (const auto owed = owed_level_m.find(s.sat); owed != owed_level_m.end()) s.level_step_m += owed->second;
        if (!s.has_clock) continue;
        const std::optional<SatId> sat = SatId::parse(s.sat);
        const auto clock = sat ? clocks.find(*sat) : clocks.end();
        const bool few = clock != clocks.end() && clock->second.stations < kFastProductMinStations;
        const bool young = clock != clocks.end() && !few && clock->second.young && age_s > kFastProductYoungLimitS;
        if (clock == clocks.end() || few || young || !std::isfinite(clock->second.change_m)) {
            s.has_clock = s.has_ura = false;
            ++out.n_without;
            if (few) ++out.n_few;
            if (young) ++out.n_young;
            continue;
        }
        s.clock_c0_m += clock->second.change_m;
        if (s.has_ura) s.clock_ura_m = std::sqrt(s.clock_ura_m * s.clock_ura_m + kFastProductClockGrowthM2PerS * age_s);
        ++out.n_clocks;
    }
    return out;
}

bool fastProductSameApriori(const std::string& a, const std::string& b) {
    struct Files { std::set<std::string> all, clocks; };
    const auto files = [](const std::string& list) {
        Files out;
        std::istringstream in(list);
        for (std::string name; std::getline(in, name, '+');) {
            std::string end = name.size() > 4 ? name.substr(name.size() - 4) : std::string{};
            std::transform(end.begin(), end.end(), end.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            out.all.insert(name);
            if (end == ".CLK") out.clocks.insert(name);
        }
        return out;
    };
    const Files fa = files(a), fb = files(b);
    const bool by_clock = !fa.clocks.empty() && !fb.clocks.empty();
    const std::set<std::string>& sa = by_clock ? fa.clocks : fa.all;
    const std::set<std::string>& sb = by_clock ? fb.clocks : fb.all;
    return std::any_of(sa.begin(), sa.end(), [&](const std::string& name) { return sb.count(name) != 0; });
}

FastProductState fastProductState(const NetworkFastProduct& product, double t_s) {
    const long long t = secondOf(t_s);
    if (product.solves.count(t) != 0) return FastProductState::Written;
    return product.newest > t ? FastProductState::Withheld : FastProductState::NotYet;
}

void networkFastProductArm(NetworkRun& run) {
    const NetworkConfig::FastEngine& config = run.config.getNetworkConfig().fast_engine;
    if (config.slow_product.empty() || run.ctx.carry.fast_engine == nullptr) return;
    auto product = std::make_shared<NetworkFastProduct>();
    product->slow = std::make_unique<NetworkProductTail>(config.slow_product);
    run.ctx.carry.fast_engine->product = std::move(product);
    run.log->info("Network (fast product): each epoch's clocks go to {} with everything else from {}.", run.setup.prod_path.string(),
                  config.slow_product);
}

void networkFastProductRead(NetworkRun& run) {
    // ---- From the run ----
    NetworkFastProduct* product = run.ctx.carry.fast_engine->product.get();   // written
    // ---- End of the bindings ----
    if (product == nullptr) return;
    for (NetworkProductRecord& solve : product->slow->poll()) {
        const long long t = secondOf(TimeUtils::continuousGpsSeconds(solve.epoch.epoch_time));
        product->newest = std::max(product->newest, t);
        product->status = product->status || solve.epoch_status.has_value();
        product->solves.insert_or_assign(t, std::move(solve));
    }
    const SbasisContract& contract = product->slow->contract();
    if (product->compared || !contract.present) return;
    product->compared = true;
    const std::string& own = run.setup.pending_contract.apriori_product_id;
    if (!own.empty() && !fastProductSameApriori(own, contract.apriori_product_id))
        throw std::runtime_error(fmt::format("network.fast_engine.slow_product: the slow run stands on the a priori product {}, this one on {}: no clock file "
                                             "is in both.  A clock record is a correction to it, so the clocks would be wrong by the difference",
                                             contract.apriori_product_id, own));
    if (!own.empty() && own != contract.apriori_product_id)
        run.log->warn("Network (fast product): the slow run names the a priori files {}, this one {}: one clock file at least is in both, as it is when "
                      "the two runs meet different days.", contract.apriori_product_id, own);
    if (!contract.epoch_end)
        run.log->warn("Network (fast product): the slow product has no mark at the end of an epoch (network.emit_epoch_end, with "
                      "network.product_flush_per_epoch).  On a finished file nothing is lost.  Beside a running one a solve is taken up only when the "
                      "slow run's next epoch is out.");
}

void networkFastProductWrite(NetworkRun& run, const NetworkEpoch& ep, const FastSolveInUse& in_use, const std::vector<FastClock>& clocks) {
    // ---- From the run and the epoch ----
    const NetworkFastEngineState& state = *run.ctx.carry.fast_engine;
    NetworkFastProduct* product = state.product.get();   // written
    FastProductCounters& c = run.ctx.counters;           // written
    const NetworkConfig& nc = run.config.getNetworkConfig();
    const GnssTime& now = ep.se.time;
    const double now_s = ep.clock.pl_now_s;
    // ---- End of the bindings ----
    if (product == nullptr) return;
    if (in_use.usable() && secondOf(in_use.t_s) != product->taken) noteTakenUp(*product, secondOf(in_use.t_s), c);
    const auto solve = in_use.usable() ? product->solves.find(secondOf(in_use.t_s)) : product->solves.end();
    if (in_use.usable() && solve == product->solves.end()) ++c.fp_no_epoch;

    FastProductEpoch fast;
    if (solve != product->solves.end())
        fast = fastProductEpoch(solve->second, fastClockMoves(clocks, state.held.values), now, now_s - in_use.t_s,
                                product->marks ? &*product->marks : nullptr, product->owed_level_m);
    if (fast.n_clocks == 0) {   // the marks wait for an epoch that can carry them
        if (product->out && product->status) {
            product->out->writeEpochStatus(withheldStatus(now));
            if (nc.product_flush_per_epoch) product->out->flush();
        }
        ++c.fp_withheld;
        return;
    }
    FastProductMarks said = product->marks ? std::move(*product->marks) : FastProductMarks{};
    said.contract.epoch_end = nc.emit_epoch_end;   // the end marks of this file are this run's
    const bool takes_up = product->marks.has_value();
    product->marks.reset();

    if (!product->out) {
        product->out = std::make_unique<NetworkProductWriter>(run.setup.prod_path.string(), said.contract);
        product->out->writeNote("solve=<week>:<tow> on an E line: the epoch of the network solve its biases and flags belong to; the clocks are "
                                "of the line's own epoch (network.fast_engine.slow_product)");
    } else if (said.contract.present) {
        product->out->writeContract(said.contract);
    }
    if (said.contract.present) product->contract = said.contract;
    NetworkProductWriter& out = *product->out;
    if (said.declaration) out.writeSignalDeclaration(*said.declaration);
    if (product->status) {
        NetworkProducerStatus status = solve->second.epoch_status.value_or(NetworkProducerStatus{});
        status.time = now;
        status.n_sats_published = fast.n_clocks;
        out.writeEpochStatus(status);
    }
    for (const BroadcastEphemeris& eph : said.brdc_records) out.writeBrdcRecord(eph);
    if (fast.epoch.generation_time.week != 0) fast.epoch.generation_time = TimeUtils::nowGpsTime();
    const FiledDiscCounters& counters = solve->second.serialized_disc;
    out.write(fast.epoch, said.datum_changed, said.writtenConstellations(), said.retro_sats, nullptr, counters.any() ? &counters : nullptr);
    for (const NetworkSatSolution& s : fast.epoch.sats) {   // a level step stands on the clock record: without one it waits
        if (s.has_clock) product->owed_level_m.erase(s.sat);
        else if (s.level_step_m != 0.0) product->owed_level_m[s.sat] = s.level_step_m;
    }
    for (const auto& [sat, step] : said.level_step_m)      // nor is there a record of a satellite missing in the solve
        if (std::none_of(fast.epoch.sats.begin(), fast.epoch.sats.end(), [&, &name = sat](const NetworkSatSolution& s) { return s.sat == name; }))
            product->owed_level_m[sat] += step;
    if (takes_up) {
        out.writeLinkIono(said.sites, solve->second.link_iono);
        out.writeZwd(solve->second.zwd);
    }
    if (nc.emit_epoch_end) out.writeEpochEnd(now.week, now.tow);
    if (nc.product_flush_per_epoch) out.flush();

    ++c.fp_epochs;
    c.fp_clocks += fast.n_clocks;
    c.fp_without += fast.n_without;
    c.fp_few += fast.n_few;
    c.fp_young += fast.n_young;
    if (said.datum_changed || !said.retro_sats.empty()) ++c.fp_marked;
}

namespace {

/// Closes the file, reads it back and holds it against what was written; the outcome goes to the log and to
/// network_contract_check.csv.
void checkWrittenFile(const NetworkRunEndView& v, NetworkFastProduct& product, long long epochs) {
    std::vector<std::string> wrong;
    const bool any = product.out != nullptr;
    product.out.reset();
    if (any) {
        SbasisContract parsed;
        bool readable = false;
        const std::vector<NetworkProductRecord> records = NetworkProductReader::read(v.setup.prod_path.string(), &parsed, &readable);
        if (!readable) wrong.push_back("a line of the file cannot be read");
        if (static_cast<long long>(records.size()) != epochs)
            wrong.push_back(fmt::format("{} epoch(s) in the file, {} written", records.size(), epochs));
        if (parsed.present != product.contract.present) wrong.push_back("the slow run's contract did not come through");
        else if (parsed.present) (void)NetworkProductReader::checkContract(parsed, product.contract, &wrong);
        if (parsed.decl.clock_pivot_sat != product.contract.decl.clock_pivot_sat) wrong.push_back("the clock pivots did not come through");
    } else {
        wrong.push_back("no epoch was written, so there is no file");
    }
    std::ofstream cc(v.traces.log_dir_ / "network_contract_check.csv");
    if (cc) {
        cc << "check,status,detail\n";
        for (const std::string& w : wrong) cc << "one_product,FAIL," << NetworkProductReader::csvSanitize(w) << '\n';
        cc << "overall," << (wrong.empty() ? "PASS" : "FAIL") << ',' << epochs << " epoch(s) of the one product\n";
    }
    if (wrong.empty()) {
        v.log->info("Network (fast product): {} read back: {} epoch(s), the contract is the slow run's.", v.setup.prod_path.string(), epochs);
        return;
    }
    v.log->warn("Network (fast product): {} does not read back as written:", v.setup.prod_path.string());
    for (const std::string& w : wrong) v.log->warn("    - {}", w);
}

}  // namespace

int networkFastProductRunEnd(const NetworkRunEndView& v) {
    if (v.ctx.carry.fast_engine == nullptr || v.ctx.carry.fast_engine->product == nullptr) return 0;
    const FastProductCounters& c = v.ctx.counters;
    v.log->info("Network (fast product): {} epoch(s) written with {} clock(s), {} without any; {} satellite(s) left out because the fast solve had "
                "no clock for them, {} of them seen in phase by fewer than {} stations and {} just risen at a solve older than {:.0f} s.",
                c.fp_epochs, c.fp_clocks, c.fp_withheld, c.fp_without, c.fp_few, kFastProductMinStations, c.fp_young, kFastProductYoungLimitS);
    v.log->info("Network (fast product): {} solve(s) taken up, {} more never used and their marks joined; {} epoch(s) carried a datum change or "
                "a bump; {} epoch(s) had a solve without an epoch in the slow product.",
                c.fp_taken, c.fp_joined, c.fp_marked, c.fp_no_epoch);
    checkWrittenFile(v, *v.ctx.carry.fast_engine->product, c.fp_epochs);
    return 0;
}

}  // namespace GnssProcessor
