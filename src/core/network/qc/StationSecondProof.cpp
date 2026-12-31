// No station is adopted at a new place on one proof alone.  The file comment of
// include/network/qc/StationSecondProof.hpp states the rule.

#include "network/qc/StationSecondProof.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"   // TimeUtils::continuousGpsSeconds (the verdict's clock)
#include "network/diag/RunTraces.hpp"
#include "network/driver/Run.hpp"          // NetworkRun
#include "network/driver/RunTypes.hpp"     // NetStation
#include "network/driver/SetupResult.hpp"
#include "network/qc/StationQuestion.hpp"  // kStationQuestionFarSigmas
#include "network/qc/StationReturn.hpp"    // StationUser, makeStationUser
#include "network/qc/StationReturnChecks.hpp"   // StationReturnCheckSinks
#include "network/qc/StationVerdict.hpp"   // stationVerdictTowOf, StationVerdictCounters
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "realtime/RealTimeEngine.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

namespace GnssProcessor {

namespace {

Eigen::Vector3d placeOf(const net::StationFirstProof& p) { return {p.place_ecef[0], p.place_ecef[1], p.place_ecef[2]}; }
Eigen::Vector3d sigmaOf(const net::StationFirstProof& p) { return {p.sigma_enu[0], p.sigma_enu[1], p.sigma_enu[2]}; }

/// The event of a receiver's word on the proof written down.
void emitWord(NetworkRun& run, const GnssTime& time, const std::string& name, const char* action,
              const net::StationFirstProof& first, const StationPlacesApart& d, const StationUser& u) {
    if (!run.config.getNetworkConfig().trace_topology) return;
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    const Eigen::Vector3d &o = u.proof.at.offset_enu, &s = u.proof.at.sigma_enu;
    run.traces.emitEvent(time, "TOPOLOGY", "sta_second_proof", "", name, d.across_m, d.across_bar_m, action,
                         fmt::format("up={:.4f};up_bar={:.4f};enu={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f},{:.4f};first={:.1f};"
                                     "minutes={:.1f};proofs={};code_worst={:.1f};first_code_worst={:.1f};settled={}",
                                     d.up_m, d.up_bar_m, o.x(), o.y(), o.z(), s.x(), s.y(), s.z(),
                                     stationVerdictTowOf(first.settled_s), (now_s - first.settled_s) / 60.0, first.proofs + 1,
                                     u.proof.code_worst, first.code_worst, u.proof.fail == 0u ? 1 : 0));
}

}  // namespace

StationPlacesApart stationPlacesAgree(const Eigen::Vector3d& first, const Eigen::Vector3d& first_enu,
                                      const Eigen::Vector3d& later, const Eigen::Vector3d& later_enu) {
    const Eigen::Vector3d d = Coordinates::ecefToEnu(later - first, Coordinates::ecefToLlh(first));
    const auto across = [](const Eigen::Vector3d& s) { return std::max(s.x(), s.y()); };
    StationPlacesApart a;
    a.across_m = std::hypot(d.x(), d.y());
    a.up_m = std::abs(d.z());
    a.across_bar_m = kStationQuestionFarSigmas * std::hypot(across(first_enu), across(later_enu));
    a.up_bar_m = kStationQuestionFarSigmas * std::hypot(first_enu.z(), later_enu.z());
    return a;
}

double stationWordMoved(const StationUserProof& p, const StationUserEpoch& e) {
    double worst = 0.0;
    for (const StationUserMark& m : p.marks)
        if (m.sigma_across > 0.0)
            worst = std::max(worst, std::hypot(e.offset_enu.x() - m.offset_enu.x(), e.offset_enu.y() - m.offset_enu.y()) / m.sigma_across);
    return worst;
}

bool stationWordStands(const StationReturnCheckSinks& sinks, const std::string& name, StationUser& u, const StationUserEpoch& e) {
    const double moved = stationWordMoved(u.proof, e);
    if (moved <= kStationQuestionFarSigmas) return true;
    u.proof.settled = false;
    u.proof.fail |= kStationUserBarStill;
    ++sinks.counters.rc_word_withheld;
    const Eigen::Vector3d& o = e.offset_enu;
    sinks.report.push_back(fmt::format("WORD WITHHELD {} at tow {:.1f}: its receiver stands at E {:.4f} N {:.4f} m and has moved by {:.1f} of "
                                       "its stated sigmas within half an hour (at most {:g}); a new receiver begins", name, sinks.time.tow, o.x(),
                                       o.y(), moved, kStationQuestionFarSigmas));
    if (sinks.topo)
        sinks.traces.emitEvent(sinks.time, "TOPOLOGY", "sta_word_withheld", "", name, moved, kStationQuestionFarSigmas, "prove",
                               fmt::format("enu={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f},{:.4f};held_run={}", o.x(), o.y(), o.z(),
                                           e.sigma_enu.x(), e.sigma_enu.y(), e.sigma_enu.z(), u.proof.held_run));
    return false;
}

bool stationReceiverDrifts(const StationUserProof& p, const StationUserEpoch& e) {
    return p.window_closed && (p.fail & kStationUserBarIntegers) == 0 && stationWordMoved(p, e) > kStationQuestionFarSigmas;
}

Eigen::Vector3d stationSettledPlace(const StationUser& u) {
    return u.held_arp + Coordinates::enuToEcef(u.proof.at.offset_enu, Coordinates::ecefToLlh(u.held_arp));
}

void stationFirstProofWrite(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                            const StationUser& u) {
    StationVerdictCounters& c = run.ctx.counters;   // written
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    const Eigen::Vector3d x = stationSettledPlace(u);
    const Eigen::Vector3d &o = u.proof.at.offset_enu, &s = u.proof.at.sigma_enu;
    const bool in = rec.ask.open();   // the question of a station that stays in; a station out has none
    const double of_s = in ? rec.ask.open_s : rec.out_s;
    const int before = rec.first_proof.standsFor(of_s) ? rec.first_proof.proofs : 0;
    rec.first_proof.settled_s = now_s;
    rec.first_proof.of_out_s = of_s;
    rec.first_proof.place_ecef = {x.x(), x.y(), x.z()};
    rec.first_proof.sigma_enu = {s.x(), s.y(), s.z()};
    rec.first_proof.code_worst = u.proof.code_worst;
    rec.first_proof.proofs = before + 1;
    ++(in ? c.question.near_asked : c.question.second_asked);
    c.sv_report.push_back(fmt::format("SECOND PROOF ASKED {} at tow {:.1f}: its receiver settled at E {:.4f} N {:.4f} U {:.4f} m "
                                      "(sigma {:.4f} {:.4f} {:.4f}), {:.0f} min after its start; it stays {} until a receiver begun "
                                      "now settles there too, or at the held place", name, time.tow, o.x(), o.y(), o.z(), s.x(),
                                      s.y(), s.z(), (now_s - u.start_s) / 60.0, in ? "in, without new integers," : "out"));
    if (run.config.getNetworkConfig().trace_topology)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_second_proof", "", name, std::hypot(o.x(), o.y()),
                             StationUserRule::kFloorHM, "prove",
                             fmt::format("enu={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f},{:.4f};minutes={:.1f};proofs={};"
                                         "code_worst={:.1f}", o.x(), o.y(), o.z(), s.x(), s.y(), s.z(),
                                         (now_s - u.start_s) / 60.0, rec.first_proof.proofs, u.proof.code_worst));
}

void stationProofBeginNew(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                          const char* cause) {
    // ---- From the run ----
    const NetStation& sta = run.setup.stations[static_cast<std::size_t>(station)];
    StationUserSet& user_set = run.setup.station_users;   // written: users
    StationVerdictCounters& c = run.ctx.counters;         // written
    // ---- End of the bindings ----
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    std::unique_ptr<StationUser> fresh = makeStationUser(run, sta, now_s);
    fresh->from_question = true;
    ++c.sv_users_started;
    if (!fresh->engine) ++c.sv_user_init_failed;
    // Its settle limit counts from here: by the receiver's start with the way back, else by the time out it does not count.
    rec.gap_s = run.ctx.knobs.station_way_back ? 0.0 : now_s - rec.out_s;
    rec.way.proof_s = run.ctx.knobs.station_way_back ? now_s : -1.0;
    if (run.config.getNetworkConfig().trace_topology)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_user_started", "", sta.name, std::nullopt, std::nullopt,
                             fresh->engine ? "prove" : "init_failed",
                             fmt::format("out_since={:.1f};held_arp={:.4f},{:.4f},{:.4f};cause={}", stationVerdictTowOf(rec.out_s),
                                         fresh->held_arp.x(), fresh->held_arp.y(), fresh->held_arp.z(), cause));
    user_set.users[station] = std::move(fresh);
}

bool stationSecondProofAgrees(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                              const StationUser& u) {
    StationQuestionCounters& q = run.ctx.counters.question;   // written
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    if (rec.first_proof.standsFor(rec.out_s)) {
        const StationPlacesApart d = stationPlacesAgree(placeOf(rec.first_proof), sigmaOf(rec.first_proof), stationSettledPlace(u),
                                                        u.proof.at.sigma_enu);
        emitWord(run, time, name, d.agree() ? "agrees" : "differs", rec.first_proof, d, u);
        if (d.agree()) {
            ++q.second_agreed;
            if (u.proof.fail != 0u) ++q.second_agreed_early;
            q.second_minutes += (TimeUtils::continuousGpsSeconds(time) - rec.first_proof.settled_s) / 60.0;
            return true;
        }
        ++q.second_differed;
        run.ctx.counters.sv_report.push_back(
            fmt::format("TWO PROOFS DIFFER {} at tow {:.1f}: {:.4f} m across and {:.4f} m up from each other, agreeing up to {:.4f} "
                        "and {:.4f}", name, time.tow, d.across_m, d.up_m, d.across_bar_m, d.up_bar_m));
    }
    stationFirstProofWrite(run, time, station, rec, u);
    stationProofBeginNew(run, time, station, rec, "second_proof");   // the receiver that settled is gone: u ends here
    return false;
}

static_assert(kStationNearSecondSigmaM * kStationQuestionFarSigmas <= StationUserRule::kFloorHM + 1e-12,
              "a second receiver has to exclude the held place from the smallest move on");

bool stationNearHolds(StationUser& u, const StationUserEpoch& e, bool second) {
    const double level_sigma_m = second ? kStationNearSecondSigmaM : StationUserRule::kSigmaHM;
    const std::uint32_t lacks = u.proof.fail & ~static_cast<std::uint32_t>(kStationUserBarSigma | kStationUserBarPlace);
    Eigen::Vector3d sigma = e.sigma_enu;
    if (!u.place_sigma_enu.isZero(0.0)) sigma = (sigma.cwiseAbs2() + u.place_sigma_enu.cwiseAbs2()).cwiseSqrt();   // against a carried place
    const bool holds = lacks == 0u && u.proof.epochs > 0 && std::max(e.sigma_enu.x(), e.sigma_enu.y()) <= level_sigma_m
                       && stationUserMoveOf(e.offset_enu, sigma).adopt && stationPlaceAsked(e.offset_enu);
    if (!holds) u.near_epoch = -1;
    else if (u.near_epoch < 0) u.near_epoch = u.proof.epochs;
    return holds;
}

bool stationNearStands(const StationUser& u, long long epochs) {
    return u.near_epoch >= 0 && u.proof.epochs - u.near_epoch >= epochs;
}

StationNearWord stationNearProofWord(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                                     const StationUser& u, bool at_limit) {
    StationQuestionCounters& q = run.ctx.counters.question;   // written
    const bool stands = stationNearStands(u);   // one of the two as well as the other; at the limit two windows do for the second
    if (!rec.first_proof.standsFor(rec.ask.open_s)) {
        if (!stands) return StationNearWord::Open;
        stationFirstProofWrite(run, time, station, rec, u);
        return StationNearWord::WrittenDown;
    }
    // What the second one states over the settle test's bar lets it speak, and does not widen what agrees.
    Eigen::Vector3d own = u.proof.at.sigma_enu;
    own.head<2>() = own.head<2>().cwiseMin(StationUserRule::kSigmaHM);
    const StationPlacesApart d = stationPlacesAgree(placeOf(rec.first_proof), sigmaOf(rec.first_proof), stationSettledPlace(u), own);
    if (!stands && !(at_limit && d.agree() && stationNearStands(u, kStationNearAtLimitEpochs))) return StationNearWord::Open;
    StationNearWord word = StationNearWord::Differs;
    if (d.agree()) {
        const StationAdoptedPlace mean = stationTwoProofsPlace(rec.first_proof, u);
        // The move is read once more, at the place that would be adopted; the height waits until the two know it as one full proof does.
        if (!stationUserMoveOf(mean.offset_enu - u.place_enu, mean.sigma_enu).adopt) word = StationNearWord::MeanHeld;
        else if (!at_limit && mean.sigma_enu.z() > StationUserRule::kSigmaUM) return StationNearWord::Open;
        else word = StationNearWord::Agrees;
    }
    emitWord(run, time, run.setup.stations[static_cast<std::size_t>(station)].name,
             word == StationNearWord::Agrees ? "agrees" : word == StationNearWord::MeanHeld ? "mean_held" : "differs", rec.first_proof, d, u);
    ++(word == StationNearWord::Agrees ? q.near_adopted : word == StationNearWord::MeanHeld ? q.near_mean_held : q.near_differed);
    return word;
}

StationAdoptedPlace stationTwoProofsPlace(const net::StationFirstProof& p, const StationUser& u) {
    const StationAdoptedPlace first = stationFirstProofPlace(p, u.held_arp);
    const Eigen::Array3d w1 = first.sigma_enu.array().square().inverse(), w2 = u.proof.at.sigma_enu.array().square().inverse();
    const Eigen::Vector3d off = ((first.offset_enu.array() * w1 + u.proof.at.offset_enu.array() * w2) / (w1 + w2)).matrix();
    return {u.held_arp + Coordinates::enuToEcef(off, Coordinates::ecefToLlh(u.held_arp)), off + u.place_enu,
            (w1 + w2).inverse().sqrt().matrix()};
}

bool stationSecondProofAgreesNow(const net::StationVerdictRecord& rec, const StationUser& u, const StationUserEpoch& e) {
    const StationUserProof& p = u.proof;
    if (!p.window_closed || p.fail != kStationUserBarSigma || !rec.first_proof.standsFor(rec.out_s)) return false;
    // The two places it could stand at: the held one is excluded and the first proof's is not, by one measure.
    const double across = std::hypot(e.offset_enu.x(), e.offset_enu.y());
    if (!stationUserMoveOf(e.offset_enu, e.sigma_enu).adopt
        || across <= kStationQuestionFarSigmas * std::max(e.sigma_enu.x(), e.sigma_enu.y()))
        return false;
    if (stationWordMoved(p, e) > kStationQuestionFarSigmas) return false;
    const Eigen::Vector3d first = sigmaOf(rec.first_proof);
    const StationPlacesApart d =
        stationPlacesAgree(placeOf(rec.first_proof), first,
                           u.held_arp + Coordinates::enuToEcef(e.offset_enu, Coordinates::ecefToLlh(u.held_arp)), e.sigma_enu);
    // Across, what two full proofs like the first may differ by before the rule calls it a move: the second's own, wider sigma
    // does not widen it.  No is no loss, it goes on to settle.
    return d.agree() && d.across_m <= StationUserRule::kMovedSigmas * std::sqrt(2.0) * std::max(first.x(), first.y());
}

StationAdoptedPlace stationFirstProofPlace(const net::StationFirstProof& p, const Eigen::Vector3d& held_arp) {
    const Eigen::Vector3d x = placeOf(p);
    return {x, Coordinates::ecefToEnu(x - held_arp, Coordinates::ecefToLlh(held_arp)), sigmaOf(p)};
}

void stationSecondProofHeld(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                            const StationUser& u) {
    if (!rec.first_proof.standsFor(rec.out_s)) return;
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    const StationPlacesApart d = stationPlacesAgree(placeOf(rec.first_proof), sigmaOf(rec.first_proof), stationSettledPlace(u),
                                                    u.proof.at.sigma_enu);
    ++run.ctx.counters.question.second_held;
    emitWord(run, time, name, "held", rec.first_proof, d, u);
    run.ctx.counters.sv_report.push_back(
        fmt::format("NOT MOVED AFTER ALL {} at tow {:.1f}: the receiver begun after the first proof settled at the held place, {:.4f} m "
                    "across from where the one before it had", name, time.tow, d.across_m));
    rec.first_proof = {};
}

}  // namespace GnssProcessor
