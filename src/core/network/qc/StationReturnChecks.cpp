// Two additions to the return of a station the verdict took out: the up check of a settled proof
// (network.station_verdict_up_check) and the proof that goes on once past its settle limit
// (network.station_verdict_extend_s).  The file comment of include/network/qc/StationReturnChecks.hpp states the rules
// and their numbers.

#include "network/qc/StationReturnChecks.hpp"

#include "config/GnssConfig.hpp"
#include "math/Coordinates.hpp"
#include "network/diag/RunTraces.hpp"
#include "network/driver/Epoch.hpp"
#include "network/driver/Run.hpp"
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

int networkStationReturnChecksRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    if (!ctx.knobs.station_up_check && ctx.knobs.proof_extend_s <= 0.0) return 0;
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
    return 0;
}

}  // namespace GnssProcessor
