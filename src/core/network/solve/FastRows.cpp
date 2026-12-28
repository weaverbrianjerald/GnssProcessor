/**
 * @file FastRows.cpp
 * @brief One epoch's fast solve on the network's own types (include/network/solve/FastRows.hpp).
 */
#include "network/solve/FastRows.hpp"

#include "common/Constants.hpp"              // SPEED_OF_LIGHT
#include "network/driver/RunTypes.hpp"       // NetStation, StationAssembly
#include "network/solve/SolveHandOver.hpp"    // SolveHandOver
#include "network/state/RunContext.hpp"      // NetworkKnobs
#include "network/state/StationParams.hpp"   // LocalSlot

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>

namespace GnssProcessor {

namespace {

constexpr const char kClockLabel[] = "CLK:";   // NetworkEstimator::sharedColumnLabel
constexpr double kHalfAnEpochS = 0.5;          // two epochs of 1 s data are still told apart

/// A column of a station's local block in the fast solve.
struct Column {
    enum class Kind : unsigned char { None, Receiver, Iono, Own, Wide, Out };
    Kind   kind{Kind::None};
    int    index{-1};      ///< @c Own: the state within its line of sight.  @c Wide: the station's value.
    double held{0.0};      ///< The held value less the linearization point (m).
    long long FastRowsOut::* why{nullptr};   ///< @c Out: the reason its rows are counted under.
};

/// A line of sight's held states carried to the epoch.
struct Sight {
    Eigen::MatrixXd cov;
    std::map<ParamRef, int, ParamRefLess> index;   ///< Held state -> its row of @c cov.
    double colour_phi{0.0};                         ///< The phase colour's transition since the solve.
};

/// The states of a line of sight at the solve, its phase colour carried on by @p dt_s: the colour's value and covariances
/// shrink by the transition, its variance returns to the stationary one, and it stays tied to the ambiguities it stood on.
Sight carried(const HandOverSight& s, const NetworkKnobs& knobs, double elevation_deg, double dt_s) {
    Sight out;
    if (s.cov.rows() != static_cast<Eigen::Index>(s.ref.size()) || s.ref.empty()) return out;
    out.cov = s.cov;
    out.colour_phi = std::exp(-std::max(dt_s, 0.0) / knobs.pc_tau_s);
    for (std::size_t k = 0; k < s.ref.size(); ++k) {
        const Eigen::Index i = static_cast<Eigen::Index>(k);
        out.index.emplace(s.ref[k], static_cast<int>(k));
        if (s.ref[k].kind != NetworkParamKind::PhaseColour) continue;
        out.cov.row(i) *= out.colour_phi;
        out.cov.col(i) *= out.colour_phi;
        out.cov(i, i) += knobs.pcStationaryVar(elevation_deg) * (1.0 - out.colour_phi * out.colour_phi);
    }
    return out;
}

/// The arc of an ambiguity in the hand-over, or null.
const HandOverArc* arcOf(const HandOverSight& s, const SignalId& signal) {
    for (const HandOverArc& a : s.arcs)
        if (a.signal == signal) return &a;
    return nullptr;
}

/// Whether the solve had the signal of data row @p r on its line of sight.
bool usedBySolve(const std::map<SatId, HandOverSight>& sights, const std::vector<RowTag>& tags, Eigen::Index r) {
    if (static_cast<std::size_t>(r) >= tags.size()) return false;
    const RowTag& tag = tags[static_cast<std::size_t>(r)];
    const auto s = sights.find(tag.sat);
    if (s == sights.end()) return false;
    const bool phase = tag.kind == ContributionKind::DataPhase || tag.kind == ContributionKind::DataPhaseSecond;
    const std::vector<SignalId>& used = phase ? s->second.phase : s->second.code;
    return std::find(used.begin(), used.end(), tag.signal) != used.end();
}

}  // namespace

void FastRowsOut::add(const FastRowsOut& o) {
    no_shared += o.no_shared;
    no_local += o.no_local;
    born_again += o.born_again;
    released += o.released;
    opened += o.opened;
    only_here += o.only_here;
    returned += o.returned;
    other_signal += o.other_signal;
    no_windup += o.no_windup;
    no_variance += o.no_variance;
}

FastClockIndex fastClockIndex(const SolveHandOver& hand_over) {
    FastClockIndex out;
    out.clock_of_place.assign(hand_over.shared_label.size(), -1);
    for (std::size_t p = 0; p < hand_over.shared_label.size(); ++p) {
        const std::string& label = hand_over.shared_label[p];
        if (label.rfind(kClockLabel, 0) != 0) continue;
        const std::optional<SatId> sat = SatId::parse(label.substr(sizeof(kClockLabel) - 1));
        if (!sat) continue;
        out.clock_of_place[p] = static_cast<int>(out.sat.size());
        out.place_of_clock.push_back(static_cast<int>(p));
        out.sat.push_back(*sat);
    }
    return out;
}

FastStation fastStation(const NetworkKnobs& knobs, const NetStation& st, const StationAssembly& R,
                        const std::vector<int>& place_of_col, const SolveHandOver& hand_over, const FastClockIndex& clocks,
                        int station, double now_s, const FastReader& reader) {
    FastStation out;
    const std::size_t si = static_cast<std::size_t>(station);
    if (!hand_over.complete || si >= hand_over.local.size() || si >= hand_over.sights.size() || hand_over.local[si].empty()
        || R.n_data_rows <= 0 || R.A_s.cols() != static_cast<Eigen::Index>(place_of_col.size()))
        return out;
    const auto& held = hand_over.local[si];
    const auto& sights = hand_over.sights[si];
    static const std::map<SatSignalId, double> kNoBreak;
    static const std::map<SatId, int> kNoTurns;
    static const std::map<SatSignalId, FastTracked> kNotTracked;
    const auto& broken = reader.broken != nullptr && si < reader.broken->size() ? (*reader.broken)[si] : kNoBreak;
    const auto& turns = reader.turns != nullptr && si < reader.turns->size() ? (*reader.turns)[si] : kNoTurns;
    const auto& tracked = reader.tracked != nullptr && si < reader.tracked->size() ? (*reader.tracked)[si] : kNotTracked;

    // ---- What each local column is ----
    std::map<SatId, Sight> sight_of;
    std::vector<Column> column(static_cast<std::size_t>(R.A_r.cols()));
    const auto leaveOut = [](long long FastRowsOut::* why) {
        Column c;
        c.kind = Column::Kind::Out;
        c.why = why;
        return c;
    };
    const auto sightOf = [&](const LocalSlot& slot) -> Sight& {
        const auto [it, fresh] = sight_of.try_emplace(slot.ref.sat);
        if (fresh)
            if (const auto s = sights.find(slot.ref.sat); s != sights.end()) {
                const auto colour = st.params.colour.find(slot.ref.sat);
                const double elevation = colour != st.params.colour.end()
                                             ? st.params.slots[static_cast<std::size_t>(colour->second)].elevation_deg
                                             : std::numeric_limits<double>::quiet_NaN();
                it->second = carried(s->second, knobs, elevation, now_s - hand_over.t_s);
            }
        return it->second;
    };
    for (const auto& [slot_index, col] : R.h2local) {
        if (slot_index < 0 || static_cast<std::size_t>(slot_index) >= st.params.slots.size() || col < 0 || col >= R.A_r.cols()) continue;
        const LocalSlot& slot = st.params.slots[static_cast<std::size_t>(slot_index)];
        Column& c = column[static_cast<std::size_t>(col)];
        if (slot.ref.kind == NetworkParamKind::SlantIono) { c.kind = Column::Kind::Iono; continue; }
        if (slot.ref.kind == NetworkParamKind::RxClock && slot.ref.form == ParamForm::None) { c.kind = Column::Kind::Receiver; continue; }
        const auto value = held.find(slot.ref);
        if (slot.ref.kind == NetworkParamKind::PhaseColour) {
            Sight& s = sightOf(slot);
            auto at = s.index.find(slot.ref);
            if (at == s.index.end()) {   // born since the solve: its stationary prior
                const Eigen::Index n = s.cov.rows();
                s.cov.conservativeResize(n + 1, n + 1);
                s.cov.row(n).setZero();
                s.cov.col(n).setZero();
                s.cov(n, n) = knobs.pcStationaryVar(slot.elevation_deg);
                at = s.index.emplace(slot.ref, static_cast<int>(n)).first;
            }
            c.kind = Column::Kind::Own;
            c.index = at->second;
            c.held = (value != held.end() ? s.colour_phi * value->second.value : 0.0) - slot.x_lin;
            continue;
        }
        if (value == held.end()) { c = leaveOut(&FastRowsOut::no_local); continue; }
        if (!reader.apart && value->second.x_lin != slot.x_lin) { c = leaveOut(&FastRowsOut::born_again); continue; }
        c.held = value->second.value - slot.x_lin;
        if (slot.ref.kind != NetworkParamKind::Ambiguity) {
            if (!(value->second.sigma >= 0.0)) { c = leaveOut(&FastRowsOut::no_variance); continue; }
            c.kind = Column::Kind::Wide;
            c.index = static_cast<int>(out.station.wide_var.size());
            out.station.wide_var.push_back(value->second.sigma * value->second.sigma);
            continue;
        }
        const auto sight = sights.find(slot.ref.sat);
        const HandOverArc* arc = sight != sights.end() ? arcOf(sight->second, slot.ref.signal) : nullptr;
        if (arc == nullptr) { c = leaveOut(&FastRowsOut::no_local); continue; }
        if (arc->released) { c = leaveOut(&FastRowsOut::released); continue; }
        if (reader.apart) {
            const SatSignalId id{slot.ref.sat, slot.ref.signal};
            const auto b = broken.find(id);
            if (b != broken.end() && arc->start_s < b->second) {
                c = leaveOut(b->second > hand_over.t_s + kHalfAnEpochS ? &FastRowsOut::opened : &FastRowsOut::only_here);
                continue;
            }
            if (reader.tracked != nullptr) {
                const auto k = tracked.find(id);
                if (k == tracked.end() || k->second.since_s > hand_over.t_s + kHalfAnEpochS) { c = leaveOut(&FastRowsOut::returned); continue; }
            }
            const auto t = turns.find(slot.ref.sat);
            if (t == turns.end()) { c = leaveOut(&FastRowsOut::no_windup); continue; }
            // The wind-up is added to the modelled phase: a turn the reader counts more has left the ambiguity.
            c.held -= t->second * Constants::SPEED_OF_LIGHT / slot.ref.signal.frequencyHz(0);
        }
        Sight& s = sightOf(slot);
        const auto at = s.index.find(slot.ref);
        if (at == s.index.end()) { c = leaveOut(&FastRowsOut::no_variance); continue; }
        c.kind = Column::Kind::Own;
        c.index = at->second;
    }

    // ---- The rows, one group per line of sight ----
    std::map<SatId, std::size_t> group;
    for (Eigen::Index r = 0; r < R.n_data_rows; ++r) {
        if (!(R.w(r) > 0.0) || !std::isfinite(R.w(r)) || !std::isfinite(R.y(r))) continue;
        FastSolve::Row row;
        row.w = R.w(r);
        row.y = R.y(r);
        row.receiver = 0.0;
        int clock = -1;
        long long FastRowsOut::* why = nullptr;
        for (Eigen::Index j = 0; j < R.A_s.cols() && why == nullptr; ++j) {
            const double a = R.A_s(r, j);
            if (a == 0.0) continue;
            const int place = place_of_col[static_cast<std::size_t>(j)];
            if (place < 0) { why = &FastRowsOut::no_shared; break; }
            row.y -= a * hand_over.shared_value[static_cast<std::size_t>(place)];
            if (const int k = clocks.clock_of_place[static_cast<std::size_t>(place)]; k >= 0) { clock = k; row.clock = a; }
        }
        for (Eigen::Index j = 0; j < R.A_r.cols() && why == nullptr; ++j) {
            const double a = R.A_r(r, j);
            if (a == 0.0) continue;
            const Column& c = column[static_cast<std::size_t>(j)];
            switch (c.kind) {
                case Column::Kind::None:     break;   // no parameter of the station's set
                case Column::Kind::Receiver: row.receiver = a; break;
                case Column::Kind::Iono:     row.iono = a; break;
                case Column::Kind::Own:      row.own.emplace_back(c.index, a); break;
                case Column::Kind::Wide:     row.wide.emplace_back(c.index, a); break;
                case Column::Kind::Out:      why = c.why; break;
            }
            row.y -= a * c.held;
        }
        if (why == nullptr && clock < 0) why = &FastRowsOut::no_shared;
        if (why == nullptr && reader.apart && !usedBySolve(sights, R.row_tags, r)) why = &FastRowsOut::other_signal;
        if (why != nullptr) { ++(out.out.*why); continue; }
        const SatId sat = clocks.sat[static_cast<std::size_t>(clock)];
        const auto [g, fresh] = group.emplace(sat, out.station.los.size());
        if (fresh) {
            out.station.los.emplace_back();
            out.station.los.back().clock = clock;
            if (const auto s = sight_of.find(sat); s != sight_of.end()) out.station.los.back().cov = s->second.cov;
            out.sat.push_back(sat);
        }
        out.station.los[g->second].rows.push_back(std::move(row));
        ++out.rows;
    }
    return out;
}

FastEpoch fastSolveEpoch(const NetworkKnobs& knobs, const std::vector<NetStation>& stations,
                         const std::vector<StationAssembly>& asm_res, const std::vector<int>& place_of_col,
                         const SolveHandOver& hand_over, const FastClockIndex& clocks, double now_s, bool with_states,
                         int n_threads, const FastReader& reader) {
    FastEpoch out;
    const int n = static_cast<int>(std::min(stations.size(), asm_res.size()));
    out.stations.resize(static_cast<std::size_t>(n));
    std::vector<FastSolve::StationNormals> normals(static_cast<std::size_t>(n));
    #pragma omp parallel for schedule(dynamic) num_threads(n_threads) if(n_threads > 1)
    for (int i = 0; i < n; ++i) {
        const std::size_t si = static_cast<std::size_t>(i);
        if (!asm_res[si].ok) continue;
        out.stations[si] = fastStation(knobs, stations[si], asm_res[si], place_of_col, hand_over, clocks, i, now_s, reader);
        normals[si] = FastSolve::reduceStation(out.stations[si].station);
    }
    out.clocks = FastSolve::solveClocks(normals, static_cast<int>(clocks.sat.size()));
    for (int i = 0; i < n; ++i) {
        const std::size_t si = static_cast<std::size_t>(i);
        out.out.add(out.stations[si].out);
        if (!normals[si].used) continue;
        ++out.n_stations;
        out.rows += out.stations[si].rows;
    }
    if (!with_states) return out;
    out.states.resize(static_cast<std::size_t>(n));
    #pragma omp parallel for schedule(dynamic) num_threads(n_threads) if(n_threads > 1)
    for (int i = 0; i < n; ++i) {
        const std::size_t si = static_cast<std::size_t>(i);
        out.states[si] = FastSolve::stationStates(out.stations[si].station, normals[si], out.clocks);
    }
    return out;
}

}  // namespace GnssProcessor
