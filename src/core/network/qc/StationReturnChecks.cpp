// Three additions to the return of a station the verdict took out: the up check of a settled proof
// (network.station_verdict_up_check), the proof that goes on once past its settle limit
// (network.station_verdict_extend_s) and the place test of an adoption (network.station_verdict_place_test).  The file
// comment of include/network/qc/StationReturnChecks.hpp states the rules
// and their numbers.

#include "network/qc/StationReturnChecks.hpp"

#include "config/GnssConfig.hpp"
#include "math/Coordinates.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
#include "network/qc/StationPlaceTest.hpp"
#include "network/qc/StationReturn.hpp"    // StationUser, StationUserProof, stationUserMoveOf
#include "network/runend/RunEnd.hpp"
#include "network/state/Entities.hpp"
#include "network/state/RunContext.hpp"
#include "realtime/RealTimeEngine.hpp"     // the station-user's engine, for its destructor

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <cmath>

namespace GnssProcessor {

bool stationReturnUpContradicted(const Eigen::Vector3d& offset_enu, const Eigen::Vector3d& sigma_enu, double bar_m) {
    const double up = std::abs(offset_enu.z());
    return !stationUserMoveOf(offset_enu, sigma_enu).adopt && up > bar_m
           && up > StationUserRule::kMovedSigmas * sigma_enu.z();
}

void stationOperatorRefuse(net::StationVerdictRecord& rec) {
    rec.final_out = net::StationVerdictFinal::OperatorRefused;   // no proof and no retry: out until a command
    rec.way.final_s = -1.0;
    rec.way.next_retry_s = -1.0;
    rec.way.failed = 0;
    rec.way.trying = false;
    rec.way.proof_s = -1.0;
}

bool stationReturnUpCheck(const StationReturnCheckSinks& sinks, const std::string& name, const StationUser& user,
                          double bar_m, int n_out, net::StationVerdictRecord& rec) {
    const Eigen::Vector3d &off = user.proof.at.offset_enu, &sig = user.proof.at.sigma_enu;
    if (stationUserMoveOf(off, sig).adopt) return false;
    ++sinks.counters.rc_up_read;
    if (!stationReturnUpContradicted(off, sig, bar_m)) return false;
    const bool refused = rec.way.operator_check;
    const double held_h = Coordinates::ecefToLlh(user.held_arp).h_m;
    const double proven_h = held_h + off.z();
    const double tow = sinks.time.tow;
    const std::string heights = fmt::format("held height {:.4f} m, proven height {:.4f} m, {:+.4f} m, over {:g} m "
                                            "(sigma U {:.4f} m; E {:.4f} N {:.4f} m); {} station(s) out", held_h,
                                            proven_h, off.z(), bar_m, sig.z(), off.x(), off.y(), n_out);
    if (refused) {
        ++sinks.counters.rc_operator_refused;
        stationOperatorRefuse(rec);
        sinks.report.push_back(
            fmt::format("OPERATOR'S COORDINATE REFUSED {} at tow {:.1f}: {}; the station's own proof is one of the two "
                        "that can be wrong; out until the operator's next command: the same coordinate with the word "
                        "confirmed is taken, another is proven", name, tow, heights));
    } else {
        ++sinks.counters.rc_up_reported;
        sinks.report.push_back(
            fmt::format("UP CONTRADICTED {} at tow {:.1f}: {}; it returns at its held height{}, the difference is "
                        "reported and not adopted", name, tow, heights,
                        rec.way.operator_coord ? " (the operator's)" : ""));
    }
    if (sinks.topo)
        sinks.traces.emitEvent(sinks.time, "TOPOLOGY", refused ? "sta_operator_refused" : "sta_up_contradicted", "",
                               name, off.z(), bar_m, refused ? "stay_out" : "measure_only",
                               fmt::format("held_h={:.4f};proven_h={:.4f};enu={:.4f},{:.4f},{:.4f};"
                                           "sigma={:.4f},{:.4f},{:.4f};coordinate={};stations_out={}", held_h, proven_h,
                                           off.x(), off.y(), off.z(), sig.x(), sig.y(), sig.z(),
                                           rec.way.operator_coord ? "operator" : "own", n_out));
    return refused;
}

bool stationProofFailsOnUpSigmaAlone(const StationUserProof& p) {
    return p.epochs > 0 && p.fail == kStationUserBarSigma && p.last_sigma_enu.x() <= StationUserRule::kSigmaHM
           && p.last_sigma_enu.y() <= StationUserRule::kSigmaHM && p.last_sigma_enu.z() > StationUserRule::kSigmaUM;
}

bool stationProofExtend(const StationReturnCheckSinks& sinks, const std::string& name, StationUser* user,
                        double extend_s) {
    if (extend_s <= 0.0 || user == nullptr || user->extended_s > 0.0) return false;
    ++sinks.counters.rc_at_limit;
    if (!stationProofFailsOnUpSigmaAlone(user->proof)) return false;
    user->extended_s = extend_s;
    ++sinks.counters.rc_extended;
    const Eigen::Vector3d& sig = user->proof.last_sigma_enu;
    sinks.report.push_back(
        fmt::format("PROOF EXTENDED {} at tow {:.1f}: at its settle limit on the stated up sigma alone, {:.4f} m over "
                    "{:g} m ({} epoch(s) with a solution); it goes on for {:g} s more, once", name, sinks.time.tow,
                    sig.z(), StationUserRule::kSigmaUM, user->proof.epochs, extend_s));
    if (sinks.topo)
        sinks.traces.emitEvent(sinks.time, "TOPOLOGY", "sta_proof_extended", "", name, sig.z(),
                               StationUserRule::kSigmaUM, "prove",
                               fmt::format("extend_s={:g};epochs={};sigma={:.4f},{:.4f},{:.4f}", extend_s,
                                           user->proof.epochs, sig.x(), sig.y(), sig.z()));
    return true;
}

bool stationPlaceAsked(const Eigen::Vector3d& offset_enu) {
    return std::hypot(offset_enu.x(), offset_enu.y()) < kStationPlaceAskedUnderM;
}

bool stationPlaceProven(const StationReturnCheckSinks& sinks, const std::string& name, StationUser& user,
                        const std::vector<ConsumerSatRow>& rows) {
    StationUserProof& p = user.proof;
    StationReturnCheckCounters& c = sinks.counters;
    if (!stationPlaceAsked(p.at.offset_enu)) {
        ++c.rc_place_far;
        return true;
    }
    // Not proven until the test says so: the next epoch settles again, or falls back under the floors.
    p.settled = false;
    p.fail |= kStationUserBarPlace;
    ++c.rc_place_waited;
    if (p.epochs < user.place_next_epoch) return false;
    const Eigen::Vector3d &off = p.at.offset_enu, &sig = p.at.sigma_enu;
    const StationPlaceReading r = stationPlaceTest(stationPlaceRows(rows, off));
    if (!r.read) {
        ++c.rc_place_unread;
        return false;   // no evidence either way: asked again at the next epoch
    }
    ++c.rc_place_read;
    ++user.place_tests;
    user.place_chance = r.chance;
    user.place_next_epoch = p.epochs + kStationPlaceEveryEpochs;
    const bool moved = r.moved();
    const std::string said =
        fmt::format("settled at E {:.4f} N {:.4f} m; the epoch alone says E {:.4f} N {:.4f} m (sigma {:.4f} {:.4f}) from "
                    "{} satellites, {} degree(s) of freedom, chance {:.2e}", off.x(), off.y(), r.move_en.x(),
                    r.move_en.y(), r.sigma_en.x(), r.sigma_en.y(), r.n, r.dof, r.chance);
    sinks.report.push_back(fmt::format("PLACE TEST {} at tow {:.1f} (reading {}): {}: {}", name, sinks.time.tow,
                                       user.place_tests, said,
                                       moved ? "moved" : "not proven, the proof goes on"));
    if (sinks.topo)
        sinks.traces.emitEvent(sinks.time, "TOPOLOGY", "sta_place_test", "", name, r.chance, kStationPlaceLevel,
                               moved ? "recouple" : "prove",
                               fmt::format("settled={:.4f},{:.4f},{:.4f};sigma={:.4f},{:.4f};epoch_move={:.4f},{:.4f};"
                                           "epoch_sigma={:.4f},{:.4f};n={};dof={};scale={:.3f};reading={}", off.x(),
                                           off.y(), off.z(), sig.x(), sig.y(), r.move_en.x(), r.move_en.y(),
                                           r.sigma_en.x(), r.sigma_en.y(), r.n, r.dof, r.scale, user.place_tests));
    if (!moved) return false;
    ++c.rc_place_moved;
    --c.rc_place_waited;
    p.settled = true;
    p.fail &= ~static_cast<std::uint32_t>(kStationUserBarPlace);
    return true;
}

std::string stationPlaceWords(StationReturnCheckCounters& c, const StationUser& user,
                              const std::vector<ConsumerSatRow>& rows, bool adopts) {
    if (adopts)
        return stationPlaceAsked(user.proof.at.offset_enu)
                   ? fmt::format(";place_chance={:.2e};place_tests={}", user.place_chance, user.place_tests)
                   : fmt::format(";place_chance=far;place_tests={}", user.place_tests);
    const StationPlaceReading r = stationPlaceTest(stationPlaceRows(rows, user.proof.at.offset_enu));
    c.rc_place_held_read += r.read;
    c.rc_place_held_low += r.moved();
    return fmt::format(";place_chance={};place_tests={};place_n={};place_dof={};place_scale={:.3f}",
                       r.read ? fmt::format("{:.2e}", r.chance) : std::string("unread"), user.place_tests, r.n, r.dof,
                       r.scale);
}

int networkStationReturnChecksRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_up_check && ctx.knobs.proof_extend_s <= 0.0 && !ctx.knobs.station_place_test) return 0;
    const StationReturnCheckCounters& c = ctx.counters;
    if (ctx.knobs.station_up_check)
        v.log->info("Network (station verdict, the up check): ARMED (network.station_verdict_up_check).  {} settled "
                    "proof(s) without a horizontal move read; {} over {:g} m from the held height: {} reported, the "
                    "station back at its held coordinate, {} operator's coordinate(s) refused (the station out until the "
                    "operator's next command); {} refused coordinate(s) confirmed by the operator.  0 proofs read with "
                    "returns at the held coordinate above is inert wiring.",
                    c.rc_up_read, c.rc_up_reported + c.rc_operator_refused, ctx.knobs.station_up_bar_m,
                    c.rc_up_reported, c.rc_operator_refused, c.rc_operator_confirmed);
    if (ctx.knobs.proof_extend_s > 0.0)
        v.log->info("Network (station verdict, the extension): ARMED (network.station_verdict_extend_s {:g} s).  {} "
                    "proof(s) read at the settle limit, {} on the up sigma alone and gone on.",
                    ctx.knobs.proof_extend_s, c.rc_at_limit, c.rc_extended);
    if (ctx.knobs.station_place_test)
        v.log->info("Network (station verdict, the place test): ARMED (network.station_verdict_place_test).  {} "
                    "reading(s) at settled proofs past the floors of moved, level {:g}: {} moved (adopted), {} not proven; "
                    "{} proof(s) settled {:g} m or more off, adopted without it; "
                    "{} epoch(s) such a proof went on, {} of them with too few held satellites to read.  At proofs "
                    "settled under the floors {} reading(s), {} under the level (written, not acted on).",
                    c.rc_place_read, kStationPlaceLevel, c.rc_place_moved, c.rc_place_read - c.rc_place_moved,
                    c.rc_place_far, kStationPlaceAskedUnderM,
                    c.rc_place_waited, c.rc_place_unread, c.rc_place_held_read, c.rc_place_held_low);
    return 0;
}

}  // namespace GnssProcessor
