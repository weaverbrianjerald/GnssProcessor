// A question to a station that stays in, answered by the return's own proof beside the network.
// The file comment of include/network/qc/StationQuestion.hpp states the rule.

#include "network/qc/StationQuestion.hpp"

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "math/TimeUtils.hpp"   // TimeUtils::continuousGpsSeconds (the verdict's clock)
#include "network/ar/RingFixHold.hpp"      // networkRingFixReleaseStationSince
#include "network/ar/RingFixLevelGuard.hpp"   // networkRingFixLevelGuardBegin, networkRingFixLevelGuardProven
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"        // NetworkEpoch
#include "network/driver/Run.hpp"          // NetworkRun
#include "network/driver/RunTypes.hpp"     // NetStation
#include "network/driver/SetupResult.hpp"
#include "network/ar/RingFix.hpp"          // NetworkRingFix (its refusals, for the run end)
#include "network/qc/StationAsk.hpp"       // stationAskEnd, StationAskRule
#include "network/qc/StationBar.hpp"
#include "network/qc/StationReturn.hpp"    // StationUser, stationUserProofStep, stationReturnAdopt
#include "network/qc/StationReturnChecks.hpp"   // stationPlaceProven, stationPlaceWords
#include "network/qc/StationSecondProof.hpp"   // stationFirstProofWrite, stationNearProofWord, stationProofBeginNew, stationWordStands
#include "network/qc/StationVerdict.hpp"   // stationVerdictOutByAnswer, stationVerdictFreshStart, stationVerdictReturned, stationVerdictTowOf, StationVerdictCounters
#include "network/runend/RunEnd.hpp"
#include "network/slip/StationMovePlace.hpp"   // stationPlaceWentBack
#include "network/solve/ChainFrame.hpp"     // ChainEpochObs, chainDatumReceiverOf
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "realtime/ConsumerSatTrace.hpp"
#include "realtime/RealTimeEngine.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <string_view>

namespace GnssProcessor {

namespace {

/// "E 0.0012 N -0.0034 U 0.0100 m (sigma 0.0020 0.0021 0.0060)" of a settled proof.
std::string placeText(const StationUserProof& p) {
    const Eigen::Vector3d &o = p.at.offset_enu, &s = p.at.sigma_enu;
    return fmt::format("E {:.4f} N {:.4f} U {:.4f} m (sigma {:.4f} {:.4f} {:.4f})", o.x(), o.y(), o.z(), s.x(), s.y(), s.z());
}

/// A receiver's sigma against the place it is read from: with the network's own where the station is carried away from its held place.
Eigen::Vector3d sigmaFromPlace(const StationUser& u, const Eigen::Vector3d& sigma_enu) {
    if (u.place_sigma_enu.isZero(0.0)) return sigma_enu;
    return (sigma_enu.cwiseAbs2() + u.place_sigma_enu.cwiseAbs2()).cwiseSqrt();
}

/// "enu=...;sigma=..." of an epoch or a settled proof, for the events.
std::string enuText(const Eigen::Vector3d& o, const Eigen::Vector3d& s) {
    return fmt::format("enu={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f},{:.4f}", o.x(), o.y(), o.z(), s.x(), s.y(), s.z());
}

/// Drops the receiver of a standing question and says so: a new one begins with the station's next observations.
void proofAgain(NetworkRun& run, const GnssTime& time, int station, const char* cause, double asked_s) {
    StationUserSet& user_set = run.setup.station_users;   // written: the receiver dropped
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    const StationUser& u = *user_set.asked.at(station);
    const std::string failing = u.proof.epochs > 0 ? stationUserBarsText(u.proof.fail) : std::string("no_solution");
    run.ctx.counters.sv_report.push_back(
        fmt::format("PROOF AGAIN {} at tow {:.1f} ({}): {} epoch(s) with a solution in {:.0f} min, failing at "
                    "the last: {}; it stays in", name, time.tow, cause, u.proof.epochs, (now_s - u.start_s) / 60.0, failing));
    if (run.config.getNetworkConfig().trace_topology)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_question_again", "", name, (now_s - u.start_s) / 60.0, std::nullopt,
                             "prove", fmt::format("cause={};epochs={};fail={};minutes={:.1f}", cause, u.proof.epochs, failing,
                                                  (now_s - asked_s) / 60.0));
    user_set.asked.erase(station);
}

}  // namespace

std::optional<StationCarriedPlace> stationCarriedPlace(const NetworkRunContext& ctx, int station) {
    if (!ctx.knobs.open_move_field) return std::nullopt;
    const net::StationPositionCarry* pc = net::get(ctx.entities.stations, StationId{station}, &net::StationState::pos);
    if (pc == nullptr || !pc->opening || pc->opening->joined_s < 0.0 || !pc->enu[0] || !pc->enu[1]) return std::nullopt;
    if (pc->opening->open_s < pc->reborn_s) return std::nullopt;   // born again since: its held coordinate is the proven one
    if (stationPlaceWentBack(*pc->opening)) {   // nobody moved: the held coordinate is the station's again, unless an earlier move had left it
        const std::array<double, 3>& old = pc->opening->given->old_enu;
        const StationMovedFloors floors = stationPastMovedFloors(std::hypot(old[0], old[1]), std::abs(old[2]));
        if (!floors.horizontal && !floors.vertical) return std::nullopt;
    }
    StationCarriedPlace p;
    for (std::size_t a = 0; a < 3; ++a) {
        if (!pc->enu[a]) continue;
        p.enu(static_cast<Eigen::Index>(a)) = pc->enu[a]->value_abs;
        p.sigma_enu(static_cast<Eigen::Index>(a)) = std::sqrt(std::max(0.0, pc->enu[a]->var));
    }
    return p;
}

std::optional<StationQuestionForm> stationQuestionFormOf(const std::string& name) {
    if (name == "off") return StationQuestionForm::Off;
    if (name == "proof") return StationQuestionForm::Proof;
    if (name == "closing") return StationQuestionForm::Closing;
    if (name == "quiet") return StationQuestionForm::Quiet;
    return std::nullopt;
}

const char* stationQuestionFormName(StationQuestionForm f) {
    switch (f) {
        case StationQuestionForm::Off: return "off";
        case StationQuestionForm::Proof: return "proof";
        case StationQuestionForm::Closing: return "closing";
        case StationQuestionForm::Quiet: return "quiet";
    }
    return "off";
}

StationProofWord stationQuestionProofRead(const StationReturnCheckSinks& sinks, const std::string& name, StationUser& u,
                                          const StationUserEpoch& e, const std::vector<ConsumerSatRow>& rows,
                                          bool place_test) {
    if (!stationUserProofStep(u.proof, e)) return StationProofWord::Open;
    if (!stationUserMoveOf(u.proof.at.offset_enu, sigmaFromPlace(u, u.proof.at.sigma_enu)).adopt) return StationProofWord::Held;
    if (!stationWordStands(sinks, name, u, e)) return StationProofWord::Moved;
    if (!place_test || stationPlaceProven(sinks, name, u, rows)) return StationProofWord::Adopt;
    if (u.elsewhere) return StationProofWord::Open;
    u.elsewhere = true;
    return StationProofWord::Elsewhere;
}

bool stationQuestionProofOver(const StationUser& u, double now_s) {
    return u.start_s >= 0.0 && now_s - u.start_s >= StationUserRule::kSettleLimitS + u.extended_s - 1e-6;
}

bool stationQuestionProofMayGoOn(const StationUser& u, double now_s) {
    return u.extended_s <= 0.0 && u.proof.epochs > 0 && (u.proof.fail & kStationUserBarHold) == 0
        && u.last_epoch_s >= 0.0 && now_s - u.last_epoch_s <= kStationQuestionFreshS;
}

bool stationQuestionFar(const StationUserProof& p, const StationUserEpoch& e) {
    const double across = std::hypot(e.offset_enu.x(), e.offset_enu.y());
    return p.epochs > 0 && (p.fail & kStationUserBarHold) == 0 && !(p.var_phase > StationUserRule::kVarPhaseMax) && across > kStationQuestionFarM
        && across > kStationQuestionFarSigmas * std::max(e.sigma_enu.x(), e.sigma_enu.y());
}

bool stationQuestionProofExtend(NetworkRun& run, const GnssTime& time, const std::string& name, StationUser& u, double minutes) {
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    if (!stationQuestionProofMayGoOn(u, now_s)) return false;
    u.extended_s = StationUserRule::kSettleLimitS;
    ++run.ctx.counters.question.extended;
    const Eigen::Vector3d& sig = u.proof.last_sigma_enu;
    run.ctx.counters.sv_report.push_back(
        fmt::format("PROOF GOES ON {} at tow {:.1f}: not settled in {:.0f} min, its receiver holds its "
                    "integers for {} epoch(s), failing: {}; it goes on for {:.0f} min at most, once",
                    name, time.tow, (now_s - u.start_s) / 60.0, u.proof.held_run,
                    stationUserBarsText(u.proof.fail), u.extended_s / 60.0));
    if (run.config.getNetworkConfig().trace_topology)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_question_extended", "", name, (now_s - u.start_s) / 60.0,
                             u.extended_s / 60.0, "prove",
                             fmt::format("fail={};held_run={};epochs={};sigma={:.4f},{:.4f},{:.4f};minutes={:.1f}",
                                         stationUserBarsText(u.proof.fail), u.proof.held_run, u.proof.epochs, sig.x(),
                                         sig.y(), sig.z(), minutes));
    return true;
}

void stationQuestionOut(NetworkRun& run, const GnssTime& time, int station, net::StationVerdictRecord& rec,
                        const StationUserEpoch& e, StationQuestionLeaves why) {
    // ---- From the run ----
    StationUserSet& user_set = run.setup.station_users;     // written: the question's receiver dropped, the proof's made
    StationVerdictCounters& c = run.ctx.counters;           // written
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // ---- End of the bindings ----
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    const bool settled = why == StationQuestionLeaves::SettledAway;
    const bool drifts = why == StationQuestionLeaves::NoWitness;
    const char* const cause = settled ? "settled_away" : drifts ? "no_witness" : "far";
    // The receiver that said so goes with the question; what it settled at is written down first.
    std::unique_ptr<StationUser> said;
    if (const auto it = user_set.asked.find(station); it != user_set.asked.end()) said = std::move(it->second);
    const std::string how =
        fmt::format("{} its {} place, {:.0f} min after the question: its own receiver holds its integers for {} epoch(s) "
                    "at E {:.4f} N {:.4f} m (stated {:.4f} {:.4f} m)",
                    settled ? "settled away from"
                    : drifts ? "without a receiver that stands still, the second one dropped, not shown to be at"
                             : "far from",
                    said && !said->place_enu.isZero(0.0) ? "carried" : "held",
                    (now_s - rec.ask.open_s) / 60.0, said ? said->proof.held_run : 0, e.offset_enu.x(), e.offset_enu.y(),
                    e.sigma_enu.x(), e.sigma_enu.y());
    ++(settled ? c.question.settled_out : drifts ? c.question.no_witness_out : c.question.far_out);
    stationBarEnd(run, time, station, rec.ask, cause, false);
    stationAskEnd(run, time, topo, station, rec, cause);
    stationVerdictOutByAnswer(run, time, station, how, std::hypot(e.offset_enu.x(), e.offset_enu.y()),
                              settled ? StationUserRule::kFloorHM : kStationQuestionFarM,
                              settled ? "its own receiver, settled away" : drifts ? "its own receivers, moving" : "its own receiver, far");
    if (settled && said) stationFirstProofWrite(run, time, station, rec, *said);
    if (rec.final_out != net::StationVerdictFinal::None) return;   // no proof now: the way back begins one
    stationProofBeginNew(run, time, station, rec, cause);
}

void stationQuestionBeginAfresh(NetworkRun& run, const NetworkEpoch& ep, int station, net::StationVerdictRecord& rec,
                                const Eigen::Vector3d& sigma_enu, const std::string& cause) {
    // ---- From the run and the epoch ----
    StationAskTally& tally = run.ctx.carry.station_ask;   // written: the station's window
    StationVerdictCounters& c = run.ctx.counters;         // written
    const GnssTime& time = ep.se.time;
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    // ---- End of the bindings ----
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    const long long freed = networkRingFixReleaseStationSince(run, ep, station, -1.0);
    c.ask.given_up += freed;
    c.question.fresh_links += freed;
    ++c.question.fresh;
    tally.window.erase(station);   // its refusals so far belong to that state: they ask nothing
    rec.ask.fresh_s = now_s;
    rec.return_sigma_enu = {sigma_enu.x(), sigma_enu.y(), sigma_enu.z()};   // the position prior's re-birth at the cold entry
    stationVerdictFreshStart(rec);
    c.sv_report.push_back(fmt::format("BEGUN AFRESH {} at tow {:.1f} ({}): {} integer(s) given back", name, time.tow, cause, freed));
    if (run.config.getNetworkConfig().trace_topology)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_fresh_start", "", name, static_cast<double>(freed), std::nullopt, "recouple",
                             fmt::format("cause={};asked={}", cause, rec.ask.asked));
    stationBarOfReturn(run, time, station, rec);
}

void stationQuestionCloseHeld(NetworkRun& run, const NetworkEpoch& ep, int station, net::StationVerdictRecord& rec,
                              const Eigen::Vector3d& sigma_enu, bool proven) {
    const GnssTime& time = ep.se.time;
    const bool barred = rec.ask.barred();
    // Refused again after its place was found right, and refused still: the cause may be the station's own state in the solve.  The
    // second question in a row that ends without a proof needs no bar for it: nobody could say where the station stands.
    const bool afresh = rec.ask.again && (barred || (!proven && rec.ask.unproven)) && !stationCarriedPlace(run.ctx, station);
    // What was decided while the question stood, in a constellation the bar never held back, is decided again with the place proved; a
    // fresh start gives everything back anyway.
    std::string free_all_along;
    for (const char c : std::string_view("GERCJI"))
        if (rec.ask.held_back.find(c) == std::string::npos) free_all_along += c;
    if (!afresh && stationQuestionBars(run.ctx.knobs.station_question) && rec.ask.held_back != "*") {
        const long long again = networkRingFixReleaseStationSince(run, ep, station, rec.ask.open_s, free_all_along);
        run.ctx.counters.ask.given_up += again;
        run.ctx.counters.question.closing_links += again;
        if (run.config.getNetworkConfig().trace_topology)
            run.traces.emitEvent(time, "TOPOLOGY", "sta_links_again", "", run.setup.stations[static_cast<std::size_t>(station)].name,
                                 static_cast<double>(again), std::nullopt, "recouple", "cause=held;decided=while_asked;systems=" + free_all_along);
    }
    // One receiver had put it 2 to 4 cm off and no proof has said otherwise: what was decided since then, in any constellation, was
    // decided at a place that is in doubt (an adoption and a fresh start give everything back).
    if (!proven && !afresh && rec.first_proof.standsFor(rec.ask.open_s)) {
        const long long doubted = networkRingFixReleaseStationSince(run, ep, station, rec.first_proof.settled_s);
        run.ctx.counters.ask.given_up += doubted;
        run.ctx.counters.question.near_links += doubted;
        if (run.config.getNetworkConfig().trace_topology)
            run.traces.emitEvent(time, "TOPOLOGY", "sta_links_again", "", run.setup.stations[static_cast<std::size_t>(station)].name,
                                 static_cast<double>(doubted), std::nullopt, "recouple", "cause=unproven;decided=since_first_proof;systems=all");
    }
    if (barred) stationBarEnd(run, time, station, rec.ask, "closing", !afresh);
    stationAskEnd(run, time, run.config.getNetworkConfig().trace_topology, station, rec, "held");
    rec.ask.again_s = TimeUtils::continuousGpsSeconds(time) + StationAskRule::kAgainS;
    if (afresh) stationQuestionBeginAfresh(run, ep, station, rec, sigma_enu, "held");
}

void stationQuestionCloseUnproven(NetworkRun& run, const NetworkEpoch& ep, int station, net::StationVerdictRecord& rec) {
    using R = StationUserRule;
    stationQuestionCloseHeld(run, ep, station, rec, {R::kFloorHM, R::kFloorHM, R::kFloorUM}, /*proven=*/false);
    rec.ask.unproven = true;   // the next question within the wait is a whole one
}

bool stationQuestionNear(NetworkRun& run, const NetworkEpoch& ep, int station, net::StationVerdictRecord& rec, bool at_limit) {
    // ---- From the run and the epoch ----
    StationUserSet& user_set = run.setup.station_users;   // written: the question's receiver dropped
    StationAskTally& tally = run.ctx.carry.station_ask;   // written: the station's window
    StationVerdictCounters& c = run.ctx.counters;         // written
    const GnssTime& time = ep.se.time;
    const std::string& name = run.setup.stations[static_cast<std::size_t>(station)].name;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    // ---- End of the bindings ----
    const double now_s = TimeUtils::continuousGpsSeconds(time);
    const StationUser& u = *user_set.asked.at(station);
    const double minutes = (now_s - rec.ask.open_s) / 60.0, first_s = rec.first_proof.settled_s;
    const StationNearWord word = stationNearProofWord(run, time, station, rec, u, at_limit);
    if (word == StationNearWord::Open) return false;
    if (word == StationNearWord::WrittenDown) {
        proofAgain(run, time, station, "second_proof", rec.ask.open_s);   // u is gone
        return true;
    }
    const bool agrees = word == StationNearWord::Agrees, differs = word == StationNearWord::Differs;
    const StationAdoptedPlace place = !differs ? stationTwoProofsPlace(rec.first_proof, u)
                                               : StationAdoptedPlace{stationSettledPlace(u), u.proof.at.offset_enu + u.place_enu, u.proof.at.sigma_enu};
    const Eigen::Vector3d &off = place.offset_enu, &sig = place.sigma_enu;   // from the held coordinate
    c.sv_report.push_back(fmt::format("{} {} at tow {:.1f}, {:.0f} min after the question: two receivers stood at {}, {:.0f} min "
                                      "apart, {} E {:.4f} N {:.4f} U {:.4f} m; {}", agrees ? "NEW PLACE" : "NO NEW PLACE", name,
                                      time.tow, minutes, differs ? "two places" : "one place", (now_s - first_s) / 60.0, differs ? "the later at" : "in the mean at",
                                      off.x(), off.y(), off.z(),
                                      agrees ? "adopted, it enters cold at the next epoch" : "closed at its held place"));
    if (topo)
        run.traces.emitEvent(time, "TOPOLOGY", "sta_question_closed", "", name, std::hypot(off.x(), off.y()), StationUserRule::kFloorHM,
                             agrees ? "adopt" : "keep",
                             fmt::format("at={};{};minutes={:.1f};first={:.1f}", agrees ? "new" : differs ? "held_two_places" : "held_mean", enuText(off, sig),
                                         minutes, stationVerdictTowOf(first_s)));
    if (!agrees) {
        stationQuestionCloseUnproven(run, ep, station, rec);   // u is gone
        return true;
    }
    stationReturnAdopt(run, time, station, rec, u, place, (now_s - u.start_s) / 60.0,
                       fmt::format(";proofs=2;first={:.1f};stayed_in=1", stationVerdictTowOf(first_s)));
    // The verdict's windows, the pull's and the count's, were read at the old place, and the station enters cold: as for one that was out, they
    // begin anew, and the count asks from its seventh window on.
    (void)stationVerdictRestart(rec);
    c.ask.given_up += networkRingFixReleaseStationSince(run, ep, station, -1.0);   // decided about the old place, all of them
    tally.window.erase(station);   // its refusals so far belong to the old place: they ask nothing
    stationBarEnd(run, time, station, rec.ask, "adopted", false);
    stationAskEnd(run, time, topo, station, rec, "adopted");   // u is gone
    stationVerdictReturned(rec, now_s);
    stationBarOfReturn(run, time, station, rec);
    return true;
}

void stationQuestionRead(NetworkRun& run, const NetworkEpoch& ep, int si, net::StationVerdictRecord& rec, StationUser& u,
                         const StationUserEpoch& e, const std::vector<ConsumerSatRow>& rows) {
    NetworkRunContext& ctx = run.ctx;
    // ---- From the run and the epoch ----
    StationQuestionCounters& q = ctx.counters.question;          // written
    std::vector<std::string>& report = ctx.counters.sv_report;   // written
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const std::string& name = run.setup.stations[static_cast<std::size_t>(si)].name;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    const bool place_test = ctx.knobs.station_place_test;
    // ---- End of the bindings ----
    const StationReturnCheckSinks checks{ctx.counters, report, traces, se.time, topo};
    const double now_s = TimeUtils::continuousGpsSeconds(se.time), asked_s = rec.ask.open_s;
    const StationProofWord word = stationQuestionProofRead(checks, name, u, e, rows, place_test);
    const double minutes = (now_s - asked_s) / 60.0;
    if (topo && u.proof.window_closed)
        traces.emitEvent(se.time, "TOPOLOGY", "sta_question_window", "", name, u.proof.var_phase,
                         StationUserRule::kVarPhaseMax, "measure_only",
                         fmt::format("{};var_code={:.4f};var_phase={:.4f};fail={};held_run={};epochs={};minutes={:.1f}{}",
                                     enuText(e.offset_enu, e.sigma_enu), u.proof.var_code, u.proof.var_phase,
                                     stationUserBarsText(u.proof.fail), u.proof.held_run, u.proof.epochs, minutes,
                                     stationCarriedPlace(ctx, si) ? ";carried_" + enuText(u.place_enu, u.place_sigma_enu) : std::string()));
    // Far from its held place, its integers held: the coordinate or the receiver is wrong, and a new receiver tells which.
    StationUserEpoch from_place = e;
    from_place.sigma_enu = sigmaFromPlace(u, e.sigma_enu);
    const bool far = word == StationProofWord::Open && u.proof.window_closed
                     && stationQuestionBars(ctx.knobs.station_question) && stationQuestionFar(u.proof, from_place);
    if (far && stationWordStands(checks, name, u, e)) {
        stationQuestionOut(run, se.time, si, rec, e, StationQuestionLeaves::Far);   // the receiver is gone: u and rows end here
        return;
    }
    const bool drifts = !far && word == StationProofWord::Open && stationQuestionBars(ctx.knobs.station_question)
                        && stationReceiverDrifts(u.proof, e);
    if (drifts) (void)stationWordStands(checks, name, u, e);   // says so, as at a word
    if (far || drifts || word == StationProofWord::Moved) {   // one that moves by more than it states is no witness, later either
        ++q.again_moved;
        if (++rec.ask.dropped >= kStationQuestionReceivers && stationQuestionBars(ctx.knobs.station_question)) {
            stationQuestionOut(run, se.time, si, rec, e, StationQuestionLeaves::NoWitness);   // u and rows end here
            return;
        }
        proofAgain(run, se.time, si, "moved", asked_s);          // u and rows end here
        return;
    }
    // 2 to 4 cm off, the settle test lacking at most the height's sigma: two receivers there are an answer.
    if (place_test && word != StationProofWord::Held && word != StationProofWord::Adopt && stationNearHolds(u, e, rec.first_proof.standsFor(asked_s))) {
        u.proof.at = e;   // where it stands, for the limit too, which comes before an epoch's solution
        if (stationNearStands(u) && stationWordMoved(u.proof, e) <= kStationQuestionFarSigmas && stationQuestionNear(run, ep, si, rec))
            return;   // the receiver is gone: u and rows end here
    }
    if (word == StationProofWord::Open) return;
    const Eigen::Vector3d off = u.proof.at.offset_enu, sig = u.proof.at.sigma_enu;   // copies: u is gone at a closing
    const double across = std::hypot(off.x(), off.y());
    const std::string place = placeText(u.proof);
    if (word == StationProofWord::Elsewhere) {
        ++q.elsewhere;
        report.push_back(fmt::format("ELSEWHERE, NOT TAKEN {} at tow {:.1f}: its proof settled at {}, {:.0f} min after the "
                                     "question; the place test does not say moved: it stays in at its held coordinate, "
                                     "the proof goes on", name, se.time.tow, place, minutes));
        if (topo)
            traces.emitEvent(se.time, "TOPOLOGY", "sta_question_elsewhere", "", name, across, StationUserRule::kFloorHM,
                             "keep", fmt::format("{};minutes={:.1f};place_tests={}", enuText(off, sig), minutes,
                                                 u.place_tests));
        stationBarBegin(run, ep, si, {}, "elsewhere");   // the whole station, to the closing
        return;
    }
    const bool away = word == StationProofWord::Adopt;
    const std::string words = place_test ? stationPlaceWords(ctx.counters, u, rows, away) : std::string();
    if (topo)
        traces.emitEvent(se.time, "TOPOLOGY", "sta_question_closed", "", name, across, StationUserRule::kFloorHM,
                         away ? "out" : "keep",
                         fmt::format("at={};{};minutes={:.1f};extended={};var_code={:.4f};var_phase={:.4f}{}",
                                     away ? "away" : "held", enuText(off, sig), minutes, u.extended_s > 0.0 ? 1 : 0,
                                     u.proof.var_code, u.proof.var_phase, words));
    if (away) {   // one proof moves nobody: the station goes out, and a second receiver has to agree
        stationQuestionOut(run, se.time, si, rec, u.proof.at, StationQuestionLeaves::SettledAway);   // the receiver is gone: u and rows end here
        return;
    }
    ++q.held;
    q.held_minutes += minutes;
    networkRingFixLevelGuardProven(run, ep, si);   // no-op without a guard
    report.push_back(fmt::format("AT ITS PLACE {} at tow {:.1f}: its proof settled at {}, {:.0f} min after the question; no "
                                 "new question for {:.0f} min but at a less probable count", name, se.time.tow, place,
                                 minutes, StationAskRule::kAgainS / 60.0));
    stationQuestionCloseHeld(run, ep, si, rec, sig);   // the receiver is gone: u and rows end here
}

void networkStationQuestion(NetworkRun& run, const NetworkEpoch& ep) {
    NetworkRunContext& ctx = run.ctx;
    if (ctx.knobs.station_question == StationQuestionForm::Off) return;
    // ---- From the run and the epoch ----
    net::StationTable& sta_rows = ctx.entities.stations;   // written: stations
    const std::vector<NetStation>& stations = run.setup.stations;
    StationUserSet& user_set = run.setup.station_users;     // written: the receivers of the questions
    StationAskTally& tally = ctx.carry.station_ask;         // written: the gap's mark
    StationAskCounters& n = ctx.counters.ask;               // written
    StationQuestionCounters& q = ctx.counters.question;     // written
    std::vector<std::string>& report = ctx.counters.sv_report;   // written
    NetworkRunTraces& traces = run.traces;
    const SyncedEpoch& se = ep.se;
    const NetworkSolutionEpoch& sol = ep.prep.sol;
    const double pl_now_s = ep.clock.pl_now_s;
    const bool topo = run.config.getNetworkConfig().trace_topology;
    const ChainEpochObs* chain = ep.events.phase_datum.chain.get();
    // A bar that gives up datum roles: a datum receiver that asks leaves with its data.
    const bool roles_leave = ctx.knobs.question_roles && stationQuestionBars(ctx.knobs.station_question);
    // ---- End of the bindings ----
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);
    for (std::size_t i = 0; i < stations.size(); ++i) {
        const int si = static_cast<int>(i);
        const net::StationVerdictRecord* seen = net::get(sta_rows, StationId{si}, &net::StationState::verdict);
        if (seen == nullptr || (!seen->ask.open() && !seen->ask.barred() && !seen->ask.easing())) continue;
        net::StationVerdictRecord& rec = net::put(sta_rows, StationId{si}, &net::StationState::verdict);
        const std::string& name = stations[i].name;
        const net::StationPositionCarry* pc = net::get(sta_rows, StationId{si}, &net::StationState::pos);
        const bool opened = pc != nullptr && pc->opening && pc->opening->standsAt(pl_now_s);
        const bool out = rec.state == net::StationVerdictState::Out || rec.final_out != net::StationVerdictFinal::None;
        if (!rec.ask.open()) {   // the bar of a return, or the easing after a bar
            if (out || opened)
                stationBarEnd(run, se.time, si, rec.ask, out ? "out_by_another" : "station_opened", false);
            else if (rec.ask.barred() && now_s - rec.ask.barred_s >= StationAskRule::kAgainS - 1e-6)
                stationBarEnd(run, se.time, si, rec.ask, "limit", true);
            continue;
        }
        // One actor at a time: a station out belongs to the return, an opened one to the earthquake response.
        if (out || rec.return_pending) {
            ++n.overtaken;
            stationBarEnd(run, se.time, si, rec.ask, "out_by_another", false);
            stationAskEnd(run, se.time, topo, si, rec, "out_by_another");
            continue;
        }
        if (opened) {
            ++n.ended_opening;
            stationBarEnd(run, se.time, si, rec.ask, "station_opened", false);
            stationAskEnd(run, se.time, topo, si, rec, "station_opened");
            continue;
        }
        const double asked_s = rec.ask.open_s;
        const std::string datum = chainDatumReceiverOf(chain, name);
        if (!datum.empty()) networkRingFixLevelGuardBegin(run, ep, si, asked_s);   // no-op without network.ring_fix.level_agreement
        if (roles_leave && !datum.empty()) {
            const double p_ask = rec.ask.p_ask;
            ++q.datum_out;
            stationBarEnd(run, se.time, si, rec.ask, "datum_receiver", false);
            stationAskEnd(run, se.time, topo, si, rec, "datum_receiver");
            stationVerdictOutByAnswer(run, se.time, si,
                                      fmt::format("asked while it was the datum receiver of {}: its role and its data leave "
                                                  "together, {:.0f} min after the question", datum, (now_s - asked_s) / 60.0),
                                      p_ask, StationAskRule::kAskLevel, "a question to a datum receiver");
            continue;
        }
        if (now_s - asked_s >= kStationQuestionLimitS - 1e-6) {   // no answer comes any more: it goes on where it is held
            // Unless its second receiver stands where the first one stood, for two windows at least: that is the answer, the height as
            // well known as it is.
            const auto last = user_set.asked.find(si);
            if (!tally.restart && last != user_set.asked.end() && rec.first_proof.standsFor(asked_s)
                && stationNearStands(*last->second, kStationNearAtLimitEpochs)
                && stationWordMoved(last->second->proof, last->second->proof.at) <= kStationQuestionFarSigmas && now_s - last->second->last_epoch_s <= kStationQuestionFreshS && stationQuestionNear(run, ep, si, rec, /*at_limit=*/true))
                continue;
            ++q.limit_closed;
            report.push_back(fmt::format("NO ANSWER {} at tow {:.1f}: {:.0f} min after the question; it goes on at its held place", name,
                                         se.time.tow, (now_s - asked_s) / 60.0));
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_question_limit", "", name, (now_s - asked_s) / 60.0,
                                 kStationQuestionLimitS / 60.0, "keep", "at=held");
            stationQuestionCloseUnproven(run, ep, si, rec);
            continue;
        }
        // A stop of the whole network says nothing about the station: the question stands, its proof begins again.
        if (const auto it = user_set.asked.find(si); it != user_set.asked.end()) {
            if (tally.restart) {
                ++q.again_gap;
                proofAgain(run, se.time, si, "network_gap", asked_s);
            } else if (StationUser& u = *it->second; stationQuestionProofOver(u, now_s)) {
                if (!stationQuestionProofExtend(run, se.time, name, u, (now_s - asked_s) / 60.0)) {
                    ++q.again_limit;
                    proofAgain(run, se.time, si, "limit", asked_s);
                }
            }
        }
        const auto obs = se.by_station.find(name);
        if (obs == se.by_station.end() || obs->second.empty()) continue;
        std::unique_ptr<StationUser>& slot = user_set.asked[si];
        if (!slot) {
            slot = makeStationUser(run, stations[i], now_s);
            ++q.proofs;
            if (!slot->engine) ++q.receivers_failed;
            if (topo)
                traces.emitEvent(se.time, "TOPOLOGY", "sta_question_proof", "", name, (now_s - asked_s) / 60.0, std::nullopt,
                                 slot->engine ? "prove" : "init_failed",
                                 fmt::format("held_arp={:.4f},{:.4f},{:.4f}", slot->held_arp.x(), slot->held_arp.y(),
                                             slot->held_arp.z()));
        }
        StationUser& u = *slot;
        const std::optional<StationCarriedPlace> carried = stationCarriedPlace(ctx, si);
        if (carried) stationUserMeasureFrom(u, carried->enu, carried->sigma_enu);
        const std::optional<StationUserEpoch> e = stationUserEpoch(u, obs->second, sol);
        if (!e) continue;
        ++q.epochs;
        u.last_epoch_s = now_s;
        stationQuestionRead(run, ep, si, rec, u, *e, u.engine->consumerSatRows());   // may end the receiver: u ends here
    }
    tally.restart = false;
}

int networkStationQuestionRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (ctx.knobs.station_question == StationQuestionForm::Off) return 0;
    const StationAskCounters& n = ctx.counters.ask;
    const StationQuestionCounters& q = ctx.counters.question;
    long long standing = 0;
    std::string names;
    for (std::size_t i = 0; i < v.setup.stations.size(); ++i) {
        const net::StationVerdictRecord* rec =
            net::get(ctx.entities.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
        if (rec == nullptr || !rec->ask.open()) continue;
        ++standing;
        names += (names.empty() ? "" : " ") + v.setup.stations[i].name;
    }
    v.log->info("Network (station verdict, the question answered by the proof): ARMED, form {} "
                "(network.station_verdict_question); rule K takes nobody out.  {} window(s) closed, {} station-window(s) read, "
                "{} at or under {:g} (smallest {:.1e}{}), {} station-link(s) left out for a satellite most stations refuse: {} "
                "question(s) opened ({} within two hours of a closing, at a less probable count; {} integer(s) of the hour before let go), {} repeated at a standing or "
                "just closed question, {} not opened at a station the earthquake response had opened; {} integer(s) given up.  "
                "0 read is inert wiring.",
                stationQuestionFormName(ctx.knobs.station_question), n.windows, n.read, n.under, StationAskRule::kAskLevel, n.smallest_p,
                n.smallest_at.empty() ? "" : ", " + n.smallest_at, q.shared, n.opened, n.asked_again, q.young_links, n.repeated,
                n.not_asked_shield, n.given_up);
    v.log->info("Network (station verdict, the question answered by the proof): {} proof(s) begun ({} receiver(s) failed to "
                "start), {} epoch(s) with a solution.  {} question(s) closed at the held place, {:.0f} min after the question "
                "in the mean, {} integer(s) decided while it stood let go then; {} fresh start(s) of a station asked again within the wait after such a closing, {} of them at once, without a second question ({} integer(s) given back); {} at a new place, taken out for a second proof; {} settled at another place that was not taken; {} proof(s) went on past "
                "their limit of {:.0f} min, their receiver holding its integers; {} begun again there, {} after a network-wide gap, {} for a receiver that moved by more than it states.  {} ended by another out edge, {} by an "
                "opening; {} put back by a warm resume; {} datum receiver(s) that asked went out with their data, {} station(s) whose receiver stood far from the held place went out and began a new proof, {} whose second receiver moved too; "
                "{} stand at the end{}{}.  {} wrong first link(s) opened after a "
                "closing.  Rule K's own bar named {} time(s) and took nobody out.",
                q.proofs, q.receivers_failed, q.epochs, q.held, q.held > 0 ? q.held_minutes / static_cast<double>(q.held) : 0.0, q.closing_links, q.fresh, q.fresh_at_once, q.fresh_links,
                q.settled_out, q.elsewhere, q.extended, StationUserRule::kSettleLimitS / 60.0, q.again_limit, q.again_gap, q.again_moved, n.overtaken,
                n.ended_opening, q.restored, q.datum_out, q.far_out, q.no_witness_out, standing, names.empty() ? "" : ": ", names, n.first_links, n.k_not_acting);
    v.log->info("Network (station verdict, the second proof): ARMED.  {} proof(s) settled away from the held place and moved nobody, a new "
                "receiver begun; {} time(s) it stood at the same place ({:.0f} min later in the mean; {} of them before its own stated sigma sufficed) and the station was adopted there, "
                "{} time(s) at a third place, {} time(s) at the held place, where the station returned; {} word(s) did "
                "not count, the estimate still moving.",
                q.second_asked, q.second_agreed, q.second_agreed > 0 ? q.second_minutes / static_cast<double>(q.second_agreed) : 0.0, q.second_agreed_early,
                q.second_differed, q.second_held, ctx.counters.rc_word_withheld);
    v.log->info("Network (station verdict, 2 to 4 cm off): {} proof(s) stood there for half an hour, a second "
                "receiver begun with the station in; {} time(s) it stood at the same place and the station was adopted there, {} time(s) at "
                "another and {} time(s) with a mean within 2 cm, the question closed at the held place.  {} question(s) closed there without an answer after {:.0f} h.  "
                "{} bar(s) not set or widened while a first proof stood, {} integer(s) decided since one given back at a closing without a proof.",
                q.near_asked, q.near_adopted, q.near_differed, q.near_mean_held, q.limit_closed, kStationQuestionLimitS / 3600.0,
                q.bars_spared, q.near_links);
    if (!stationQuestionBars(ctx.knobs.station_question)) return 0;
    const NetworkRingFix* rf = ctx.carry.ring_fix.get();
    v.log->info("Network (station verdict, the bar): ARMED, datum roles {}.  {} bar(s) begun ({} at a return), {} made the whole "
                "station's; {:.0f} min barred in the bars ended: {} at the closing, {} at a window without a refused link, "
                "{} at an ordinary window after a return, {} at that bar's limit, {} dropped for another actor.  "
                "{} link-epoch(s) refused by a bar, {} link-epoch(s) waited for their turn after one, {} easing(s) ended at an "
                "ordinary window; {} integer(s) given back at a bar's later begin, {} link(s) that left the tree under a bar kept "
                "none.", ctx.knobs.question_roles ? "given up too" : "kept", q.bars, q.bars_return, q.bars_widened, q.bar_minutes,
                q.ended_closing, q.ended_quiet, q.ended_ordinary, q.ended_limit, q.ended_other,
                rf != nullptr ? rf->counters.refused[static_cast<std::size_t>(RingFixRefuse::Asked)] : 0,
                rf != nullptr ? rf->counters.refused_one_an_epoch : 0, q.eased, q.bar_given_up, n.not_inherited);
    return 0;
}

}  // namespace GnssProcessor
