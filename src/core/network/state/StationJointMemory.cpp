/**
 * @file StationJointMemory.cpp
 * @brief The stations' joint covariances in the saved state (network/state/StationJointMemory.hpp).
 */

#include "network/state/StationJointMemory.hpp"

#include "common/GnssIdentity.hpp"                    // LosId, ArcId, SatId
#include "network/carry/SharedHistory.hpp"            // sharedHistoryMarginalVar
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/driver/RunTypes.hpp"                // LocalCarry, PlHarvestBlock, makeRestoredLocalCarry
#include "network/state/CouplingSnapshotTerm.hpp"
#include "network/state/Entities.hpp"
#include "network/state/MemoryLines.hpp"
#include "network/state/RunContext.hpp"

#include <Eigen/Dense>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

using namespace memory_lines;

namespace {

constexpr const char* kHeader = "JCMEM,v1";

/// One carried value of a station: its kind (a letter of the section), the station's roster index and its keys below the station.
template <class Carry>
struct Carried {
    char        kind;
    int         station;
    std::string key1, key2;
    Carry*      carry;
};

/// Every carried value of the stations that enters their blocks, in one fixed order.
template <class Entities, class Visit>
void forEachStationValue(Entities& entities, const Visit& visit) {
    net::forEach(entities.arcs, &net::ArcState::amb, [&](const ArcId& id, auto& lc) {
        const auto [station, sat, signal] = net::arcTuple(id);
        visit('A', station, sat, signal, lc);
    });
    net::forEach(entities.stations, &net::StationState::zwd, [&](const StationId& id, auto& lc) { visit('Z', id.index, "", "", lc); });
    net::forEach(entities.stations, &net::StationState::pos, [&](const StationId& id, auto& pos) {
        for (std::size_t a = 0; a < 3; ++a)
            if (pos.enu[a]) visit('P', id.index, std::to_string(a), "", *pos.enu[a]);
    });
    net::forEach(entities.stations, &net::StationState::signals, &net::StationSignalState::rx_cb,
                 [&](const StationId& id, const std::string& key, auto& lc) { visit('T', id.index, key, "", lc); });
    net::forEach(entities.stations, &net::StationState::signals, &net::StationSignalState::rpb,
                 [&](const StationId& id, const std::string& key, auto& lc) { visit('B', id.index, key, "", lc); });
    net::forEach(entities.los, &net::LosState::pc, [&](const LosId& id, auto& lc) { visit('H', id.station.index, net::satKey(id.sat), "", lc); });
}

/// Whether the section holds the value itself (else its place alone: another part of the state holds it).
bool isWhole(char kind) { return kind == 'T' || kind == 'B' || kind == 'H'; }

/// Whether this run carries the kind in the stations' blocks.
bool runCarries(const NetworkKnobs& k, char kind) {
    switch (kind) {
        case 'A': return k.pl_blk_on;
        case 'Z': return k.zwd_blk_on;
        case 'P': return k.pos_prior_on;
        case 'T': return k.rxcb_blk_on;
        case 'B': return k.rpb_blk_on;
        case 'H': return k.pc_on;
        default: return false;
    }
}

/// The numbers 0 to 5, 7 and 9 as "0-5;7;9".
std::string rangesOf(const std::vector<std::pair<int, double>>& terms) {
    std::string out;
    for (std::size_t k = 0; k < terms.size();) {
        std::size_t end = k + 1;
        while (end < terms.size() && terms[end].first == terms[end - 1].first + 1) ++end;
        if (!out.empty()) out += ';';
        out += end - k > 1 ? fmt::format("{}-{}", terms[k].first, terms[end - 1].first) : std::to_string(terms[k].first);
        k = end;
    }
    return out;
}

/// The reverse of @ref rangesOf; false when it is malformed or names a number that is not under @p n.
bool parseRanges(const std::string& text, std::size_t n, std::vector<int>& ids) {
    ids.clear();
    if (text.empty()) return true;
    std::istringstream is(text);
    for (std::string part; std::getline(is, part, ';');) {
        const std::size_t dash = part.find('-');
        long long first = 0, last = 0;
        if (!parseInt(part.substr(0, dash), first) || !parseInt(dash == std::string::npos ? part : part.substr(dash + 1), last)) return false;
        if (first < 0 || last < first || static_cast<std::size_t>(last) >= n) return false;
        for (long long k = first; k <= last; ++k) ids.push_back(static_cast<int>(k));
    }
    return true;
}

/// One line @c JP or @c JE, read.
struct SavedValue {
    char        kind{'?'};
    std::string station, key1, key2;
    double      var_birth{0.0};
    int         matrix{-1}, row{-1};
    LocalCarry  carry{};                                ///< @c JE alone.
    std::vector<int>    ids;                            ///< @c JE alone: the regression's parameters...
    std::vector<double> coeff;                          ///< ...and coefficients.
};

struct SavedSection {
    std::vector<NetworkStateSnapshot::CouplingCol>  params;
    std::map<int, std::shared_ptr<PlHarvestBlock>>  matrices;
    std::vector<SavedValue>                         values;
};

/// Take one line; false when it is malformed or refers to what the lines before it do not hold.
bool readLine(const std::vector<std::string>& f, SavedSection& s) {
    FieldReader r(f, 1);
    if (f[0] == "JQ") {
        NetworkStateSnapshot::CouplingCol& q = s.params.emplace_back();
        q.kind     = static_cast<int>(r.whole());
        q.sat      = r.text();
        q.signal   = r.text();
        q.sh_n     = static_cast<int>(r.whole());
        q.sh_m     = static_cast<int>(r.whole());
        q.sh_trig  = static_cast<int>(r.whole());
        q.sh_layer = static_cast<int>(r.whole());
        q.s_prev   = r.number();
        q.p_prev   = r.number();
        return r.atEnd() && q.p_prev >= 0.0;
    }
    if (f[0] == "JM") {
        const int number = static_cast<int>(r.whole());
        r.text();   // the station, for a reader of the file
        auto      block = std::make_shared<PlHarvestBlock>();
        block->stamp_s  = r.number();
        const long long n = r.whole();
        std::vector<double> c;
        if (!r.ok || n < 1 || n > 100000 || !parsePacked(r.text(), c) || !r.atEnd() || c.size() != static_cast<std::size_t>(n) * static_cast<std::size_t>(n))
            return false;
        block->C = Eigen::Map<const Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>>(c.data(), n, n);
        return s.matrices.emplace(number, std::move(block)).second;
    }
    const bool whole = f[0] == "JE";
    if (!whole && f[0] != "JP") return false;
    SavedValue& v = s.values.emplace_back();
    const std::string kind = r.text();
    v.station = r.text();
    v.key1    = r.text();
    v.key2    = r.text();
    if (kind.size() != 1 || isWhole(kind[0]) != whole) return false;
    v.kind = kind[0];
    if (whole) {
        const double value = r.number(), var = r.number(), seen_s = r.number(), var_first = r.number();
        if (!r.ok || !(var > 0.0)) return false;
        v.carry = makeRestoredLocalCarry(value, var, seen_s, var_first);
    }
    v.var_birth = r.number();
    v.matrix    = static_cast<int>(r.whole());
    v.row       = static_cast<int>(r.whole());
    if (whole && (!parseRanges(r.text(), s.params.size(), v.ids) || !parsePacked(r.text(), v.coeff) || v.ids.size() != v.coeff.size())) return false;
    if (!r.atEnd()) return false;
    if (v.matrix < 0) return whole;   // a place without a matrix is none
    const auto m = s.matrices.find(v.matrix);
    return m != s.matrices.end() && v.row >= 0 && v.row < m->second->C.rows();
}

/// The value a place belongs to; nullptr when the run has none.
LocalCarry* carriedValue(net::ArcTable& arcs, net::StationTable& rows, const SavedValue& v, int station) {
    const StationId id{station};
    if (v.kind == 'A') return net::getArc(arcs, net::ArcTuple{station, v.key1, v.key2}, &net::ArcState::amb);
    if (v.kind == 'Z') return net::get(rows, id, &net::StationState::zwd);
    net::StationPositionCarry* pos = net::get(rows, id, &net::StationState::pos);
    if (pos == nullptr || v.key1.size() != 1 || v.key1[0] < '0' || v.key1[0] > '2') return nullptr;
    std::optional<LocalCarry>& axis = pos->enu[static_cast<std::size_t>(v.key1[0] - '0')];
    return axis ? &*axis : nullptr;
}

}  // namespace

std::string networkStationJointMemoryWrite(const NetworkRun& run, long long& n_records, long long* n_untied) {
    n_records = 0;
    if (n_untied != nullptr) *n_untied = 0;
    if (!run.ctx.knobs.pl_blk_on) return {};
    const std::vector<NetStation>& stations = run.setup.stations;
    std::vector<Carried<const LocalCarry>> values;
    forEachStationValue(run.ctx.entities, [&](char kind, int station, std::string key1, std::string key2, const LocalCarry& lc) {
        if (station < 0 || static_cast<std::size_t>(station) >= stations.size() || !runCarries(run.ctx.knobs, kind)) return;
        values.push_back({kind, station, std::move(key1), std::move(key2), &lc});
    });
    // The matrices the values refer to, numbered as they are met, each with the rows that are still referred to.
    struct Matrix {
        int                number{0};
        int                station{0};
        std::map<int, int> row;   ///< Its own row to the one in the section.
    };
    std::map<const PlHarvestBlock*, Matrix> matrices;
    std::vector<const PlHarvestBlock*>      in_order;
    const auto placed = [](const LocalCarry& lc) { return lc.blk && lc.blk_idx >= 0 && lc.blk_idx < lc.blk->C.rows() && lc.blk->C.cols() == lc.blk->C.rows(); };
    for (const Carried<const LocalCarry>& v : values) {
        if (!placed(*v.carry)) continue;
        const auto [it, fresh] = matrices.try_emplace(v.carry->blk.get());
        if (fresh) {
            it->second.number  = static_cast<int>(in_order.size());
            it->second.station = v.station;
            in_order.push_back(it->first);
        }
        it->second.row[v.carry->blk_idx] = 0;
    }
    std::ostringstream lines;
    for (const PlHarvestBlock* block : in_order) {
        Matrix& m = matrices.at(block);
        std::vector<int> rows;
        for (auto& [own, saved] : m.row) {
            saved = static_cast<int>(rows.size());
            rows.push_back(own);
        }
        std::vector<double> c;
        c.reserve(rows.size() * rows.size());
        for (const int i : rows)
            for (const int j : rows) c.push_back(block->C(i, j));   // both halves: each comes from a solve of its own
        lines << fmt::format("JM,{},{},{},{},{}\n", m.number, stations[static_cast<std::size_t>(m.station)].name, block->stamp_s, rows.size(), packed(c));
        ++n_records;
    }
    CouplingSnapshotDict                           dict;
    std::vector<NetworkStateSnapshot::CouplingCol> params;
    std::vector<std::pair<int, double>>            terms;
    std::vector<double>                            coeff;
    for (const Carried<const LocalCarry>& v : values) {
        const LocalCarry& lc = *v.carry;
        const bool        in_matrix = placed(lc);
        if (!in_matrix && !isWhole(v.kind)) continue;
        const Matrix* m = in_matrix ? &matrices.at(lc.blk.get()) : nullptr;
        const int number = m != nullptr ? m->number : -1, row = m != nullptr ? m->row.at(lc.blk_idx) : -1;
        const std::string& name = stations[static_cast<std::size_t>(v.station)].name;
        if (!isWhole(v.kind)) {
            lines << fmt::format("JP,{},{},{},{},{},{},{}\n", v.kind, name, v.key1, v.key2, lc.var_birth, number, row);
        } else {
            if (!couplingSnapshotPack(lc.coupling, dict, params, terms)) terms.clear();
            // A regression with a number that is not finite is not written.  The matrix is conditional on the parameters it names, so the value then
            // has no place in it either: it comes back with its own variance and no tie, as the restore does with the other kinds.
            const bool untied = in_matrix && terms.empty() && !lc.coupling.empty();
            if (untied && n_untied != nullptr) ++*n_untied;
            coeff.clear();
            for (const auto& [id, value] : terms) coeff.push_back(value);
            lines << fmt::format("JE,{},{},{},{},{},{},{},{},{},{},{},{},{}\n", v.kind, name, v.key1, v.key2, lc.value_abs, sharedHistoryMarginalVar(lc),
                                 lc.last_seen_s, lc.var_first, lc.var_birth, untied ? -1 : number, untied ? -1 : row, rangesOf(terms), packed(coeff));
        }
        ++n_records;
    }
    std::ostringstream os;
    os << kHeader << '\n';
    for (const NetworkStateSnapshot::CouplingCol& q : params)
        os << fmt::format("JQ,{},{},{},{},{},{},{},{},{}\n", q.kind, q.sat, q.signal, q.sh_n, q.sh_m, q.sh_trig, q.sh_layer, q.s_prev, q.p_prev);
    os << lines.str() << "JCEND\n";
    return os.str();
}

void networkStationJointMemoryRestore(NetworkRun& run) {
    const std::vector<NetStation>& stations = run.setup.stations;
    net::NetworkEntities&          entities = run.ctx.entities;                     // written: arcs los stations
    std::string&                   staged   = run.ctx.carry.resume.station_joint;   // written: consumed here
    auto&                          counters = run.ctx.counters;                     // written
    const std::shared_ptr<spdlog::logger>& log = run.log;
    // ---- End of the bindings ----
    const std::string text = std::exchange(staged, std::string{});
    if (text.empty() || !run.ctx.knobs.pl_blk_on) return;
    const auto refuse = [&](const std::string& why) {
        ++counters.station_joint_refused;
        log->warn("Network (stations' joint covariance restore): the section is left: {}.  The stations' values come back without their ties.", why);
    };
    if (!run.ctx.knobs.resume_coupling_restore)
        return refuse("the ambiguities' regressions are not put back in this run (network.resume_coupling_restore)");
    SavedSection       s;
    std::istringstream is(text);
    std::string        line;
    if (!std::getline(is, line) || line != kHeader) return refuse(fmt::format("its header '{}' is not this build's", line.substr(0, 40)));
    while (std::getline(is, line) && line != "JCEND")
        if (!readLine(splitFields(line), s)) return refuse(fmt::format("a line is damaged ('{}')", line.substr(0, 60)));
    std::map<std::string, int> index_of;
    for (std::size_t i = 0; i < stations.size(); ++i) index_of[stations[i].name] = static_cast<int>(i);
    long long places = 0, whole = 0, no_station = 0, no_kind = 0, unfit = 0;
    for (SavedValue& v : s.values) {
        const auto at = index_of.find(v.station);
        if (at == index_of.end()) { ++no_station; continue; }
        if (!runCarries(run.ctx.knobs, v.kind)) { ++no_kind; continue; }
        const std::shared_ptr<const PlHarvestBlock> block = v.matrix >= 0 ? s.matrices.at(v.matrix) : nullptr;
        LocalCarry* lc = nullptr;
        if (isWhole(v.kind)) {
            v.carry.coupling.reserve(v.ids.size());
            for (std::size_t k = 0; k < v.ids.size(); ++k)
                v.carry.coupling.push_back(coupledSharedFromSnapshot(s.params[static_cast<std::size_t>(v.ids[k])], v.coeff[k], counters, log.get()));
            const StationId id{at->second};
            if (v.kind == 'H') lc = &net::putLos(entities, at->second, v.key1, &net::LosState::pc);
            else lc = &net::put(entities.stations, id, &net::StationState::signals, v.key1, v.kind == 'T' ? &net::StationSignalState::rx_cb : &net::StationSignalState::rpb);
            *lc = std::move(v.carry);
            ++whole;
        } else {
            lc = carriedValue(entities.arcs, entities.stations, v, at->second);
            // The value has to be the one of the matrix's epoch, with its regression: the matrix is conditional on the satellites' parameters.
            if (lc == nullptr || !block || lc->last_seen_s != block->stamp_s || lc->coupling.empty()) { ++unfit; continue; }
        }
        lc->var_birth = v.var_birth;
        if (!block) continue;
        lc->blk     = block;
        lc->blk_idx = v.row;
        ++places;
    }
    counters.station_joint_matrices  = static_cast<long long>(s.matrices.size());
    counters.station_joint_places    = places;
    counters.station_joint_whole     = whole;
    counters.station_joint_left_out  = no_station + no_kind + unfit;
    log->log(unfit + no_kind + no_station > 0 ? spdlog::level::warn : spdlog::level::info,
             "Network (stations' joint covariance restore): {} matri(x|ces) with {} place(s); {} receiver bias(es) and phase colour(s) put back whole.  Left "
             "out: {} of a station this run does not have, {} of a kind it does not carry, {} whose value is not of the matrix's epoch.",
             s.matrices.size(), places, whole, no_station, no_kind, unfit);
}

}  // namespace GnssProcessor
