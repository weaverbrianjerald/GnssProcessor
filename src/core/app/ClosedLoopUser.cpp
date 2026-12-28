/**
 * @file ClosedLoopUser.cpp
 * @brief The user of a network-mode file's held-out station, shared by the replay and the live user (see the header).
 *
 * The bodies are the replay driver's (ApplicationConsumerReplay.cpp before 2026-12-17), moved here so that the live
 * user runs them too; the replay's log lines and files are unchanged but for the settings line at the start.
 */

#include "app/ClosedLoopUser.hpp"

#include "config/NetworkConfigTypes.hpp"
#include "config/SettingsInEffect.hpp"
#include "config/UserCarryConfig.hpp"        // the cadence, the outage bound and the network interval (card U1S)
#include "config/UserZwdPriorConfig.hpp"     // zwd_prior_source (card RGW)
#include "config/BandIdentityConfig.hpp"     // the station check (network.band_identity)
#include "filter/HeldMemory.hpp"             // the detached hold's test trace
#include "filter/PostFitScreenTrace.hpp"     // the post-fit screen trace
#include "logging/LogManager.hpp"
#include "math/Coordinates.hpp"
#include "network/solve/Sbasis.hpp"          // kWindUpYawModelId (wind-up model revision pin)
#include "logging/TraceFile.hpp"
#include "products/LiveEphemerisStore.hpp"
#include "products/ProductCache.hpp"
#include "realtime/ConsumerSatTrace.hpp"
#include "realtime/ConsumerTrace.hpp"

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>

namespace GnssProcessor {

// ---------------------------------------------------------------------------------------------------------------------
// The hour bands and the loss-of-lock carry
// ---------------------------------------------------------------------------------------------------------------------

void ClosedLoopHourBand::add(double v) {
    ++n;
    sum += v;
    min = std::min(min, v);
    max = std::max(max, v);
    vals.push_back(v);
}

double ClosedLoopHourBand::mean() const { return n ? sum / static_cast<double>(n) : 0.0; }

double ClosedLoopHourBand::quantile(double q) {
    if (vals.empty()) return 0.0;
    std::sort(vals.begin(), vals.end());
    const double pos = q * static_cast<double>(vals.size() - 1);
    const std::size_t lo = static_cast<std::size_t>(std::floor(pos));
    const std::size_t hi = static_cast<std::size_t>(std::ceil(pos));
    const double frac = pos - static_cast<double>(lo);
    return vals[lo] * (1.0 - frac) + vals[hi] * frac;
}

std::size_t closedLoopLliCarry(ClosedLoopLliCarry& carry, const std::vector<RinexObservation>& obs) {
    std::size_t kept = 0;
    for (const RinexObservation& o : obs)
        for (const auto& [code, flag] : o.lli_flags) {
            if (flag == 0 || o.measurements.count(code) == 0) continue;
            carry[{ o.satellite, code }] |= flag;
            ++kept;
        }
    return kept;
}

std::size_t closedLoopLliApply(ClosedLoopLliCarry& carry, std::vector<RinexObservation>& obs) {
    if (carry.empty()) return 0;
    std::size_t given = 0;
    for (RinexObservation& o : obs) {
        std::vector<std::string> codes;   // the observables holding a value (the map is not written while iterated)
        for (const auto& [code, value] : o.measurements) {
            (void)value;
            codes.push_back(code);
        }
        for (const std::string& code : codes) {
            const auto it = carry.find({ o.satellite, code });
            if (it == carry.end()) continue;
            o.lli_flags[code] |= it->second;
            carry.erase(it);
            ++given;
        }
    }
    return given;
}

std::size_t closedLoopSkippedFlags(ClosedLoopLliCarry& carry, const std::vector<RinexObservation>& obs,
                                   bool cadence_at_network_epochs) {
    if (cadence_at_network_epochs) return 0;   // the engine's buffer owns them
    return closedLoopLliCarry(carry, obs);
}

// ---------------------------------------------------------------------------------------------------------------------
// The configuration, the settings line and the S line
// ---------------------------------------------------------------------------------------------------------------------

std::string closedLoopUserStationProblem(const ClosedLoopConfig& cl, bool live) {
    // A receiver without an observation file (the live user of a stream): the header from the station's keys.
    const bool header_from_keys = (live || cl.virtual_station) && cl.station.rinex_path.empty() && cl.station.has_header;
    // Without truth there is nothing to grade against, so this is fatal rather than a "disable the harness" degrade.
    if (cl.station.name.empty() || (cl.station.rinex_path.empty() && !header_from_keys) || !cl.station.has_position)
        return "network.closed_loop.station is incomplete — it needs name + rinex_path + position_ecef (the truth "
               "coordinates the position error is graded against).";
    if (header_from_keys) {
        if (cl.station.antenna.empty() || !cl.station.has_approx_position)
            return "network.closed_loop.station without rinex_path (a receiver without an observation file) needs "
                   "antenna and approx_position_ecef: the header a file would give (with radome, antenna_delta_hen, "
                   "receiver_type).";
        return {};
    }
    if (cl.station.has_header)
        return "network.closed_loop.station gives rinex_path and the header keys of a receiver without an observation "
               "file (antenna, radome, antenna_delta_hen, approx_position_ecef, receiver_type): the header is the "
               "file's, so give one of the two (the keys only on the live user, network.closed_loop.live).";
    if (!std::filesystem::exists(cl.station.rinex_path))
        return fmt::format("consumer RINEX '{}' does not exist.", cl.station.rinex_path.string());
    return {};
}

std::string closedLoopUserInertIonoNote(const ClosedLoopConfig& cl, const std::string& reader) {
    if (!cl.consume_network_iono) return {};
    return fmt::format("closed_loop.consume_network_iono is on, but the SH-VTEC slant iono is an IN-PROCESS supply with "
                       "no product-wire record — {} cannot receive it.  The setting is INERT here (the consumer floats "
                       "its own iono); this arm is therefore not comparable to an in-process iono-supplied harness run.",
                       reader);
}

GnssConfig closedLoopUserConfig(const GnssConfig& file) {
    GnssConfig user = file.deriveClosedLoopConsumerConfig();
    // The engine reads the header of this file (antenna type, eccentricity, approximate position); the epochs come
    // from the driver.
    user.setObservationPath(file.getNetworkConfig().closed_loop.station.rinex_path);
    return user;
}

std::string closedLoopUserSettingsLine(const GnssConfig& user_config) {
    const NetworkConfig& n = user_config.getNetworkConfig();
    const ClosedLoopConfig& cl = n.closed_loop;
    const std::string iono = !cl.iono_file ? std::string("off")
                                           : fmt::format("{} ({})", cl.iono_source, cl.iono_file_combine);
    const std::string zwd = !(cl.zwd_prior && cl.zwd_prior->seed()) ? std::string("off") : cl.zwd_prior->source;
    const bool station_check = n.band_identity && n.band_identity->armed();
    const UserCarryConfig carry_defaults;
    const UserCarryConfig& carry = cl.carry ? *cl.carry : carry_defaults;
    const std::string cadence =
        carry.atNetworkEpochs()
            ? fmt::format("network_epochs (the filter at the network's epochs, every {:g} s; the seconds between "
                          "carried)", carry.network_interval_s)
        : cl.epoch_wait_s > 0.0
            ? std::string("every_epoch (an epoch off the network's grid is skipped, its loss-of-lock flags carried)")
            : std::string("every_epoch (every observation epoch)");
    return fmt::format("(1) ionosphere {}; (2) wet-delay seed {}; (3) keep tests: datum {}, mark {}, form {}; "
                       "(4) ratio {:g}; (5) station check {}; (6) cadence: {}; (7) wait {:g} s; "
                       "(8) outage after {:g} s; (9) elevation mask {:g} deg; (10) fixing mask {:g} deg",
                       iono, zwd, cl.datum_change_keep_holds ? "on" : "off", cl.mark_keep_unstepped ? "on" : "off",
                       cl.keep_test_form, user_config.getArRatioThreshold(),
                       station_check ? "on (network.band_identity)" : "off", cadence, cl.epoch_wait_s,
                       carry.outage_after_s, user_config.getElevationMaskDeg(), user_config.getArElevationMask());
}

std::string closedLoopUserReplacedLine(const GnssConfig& file, const GnssConfig& user_config) {
    const auto rule = [](const GnssConfig& c) {
        return std::string(c.canonicalSignalRule() == CanonicalSignalRule::Priority ? "priority" : "count");
    };
    const auto age = [](const GnssConfig& c) {
        return c.enableSsrBiasMaxAge() ? fmt::format("{:g} s", c.getSsrBiasMaxAge()) : std::string("none");
    };
    const auto bands = [](const GnssConfig& c) {
        switch (c.getFrequencyMode()) {
            case FrequencyMode::Dual:   return std::string("dual");
            case FrequencyMode::Triple: return std::string("triple");
            case FrequencyMode::All:    return std::string("all");
            default:                    return std::string("independent");
        }
    };
    const auto item = [](const char* name, const std::string& user, const std::string& asked) {
        return user == asked ? fmt::format("{} {} (as the file)", name, user)
                             : fmt::format("{} {} (the file: {})", name, user, asked);
    };
    return item("(a) tracking signal of a band by", rule(user_config), rule(file)) + "; "
         + item("(b) variance factor of a code without a bias", fmt::format("{:g}", user_config.noBiaCodeDownweight()),
                fmt::format("{:g}", file.noBiaCodeDownweight())) + "; "
         + item("(c) age limit on the network's biases", age(user_config), age(file)) + "; "
         + item("(d) elevation mask", fmt::format("{:g} deg", user_config.getElevationMaskDeg()),
                fmt::format("{:g} deg", file.getElevationMaskDeg()))
         + (bands(user_config) == bands(file) ? "" : "; " + item("(e) bands", bands(user_config), bands(file)));
}

bool closedLoopUserCheckContract(const GnssConfig& file, const SbasisContract& file_contract,
                                 const std::string& source, const std::string& who, spdlog::logger& log) {
    const NetworkConfig& nc = file.getNetworkConfig();
    // The expectation takes the file's own contract with the clock pivot cleared, then pins the wind-up model
    // revision to the one this binary implements and the wind-up mode to the one this consumer runs.  The comparison
    // therefore checks only the conventions the code and the consumer's configuration fix, not the ones the operator
    // chooses.  A product written before the wind-up sign fix (windup_id "nominal": satellite clocks and phase biases
    // that absorbed +2*phi_wu) replayed into a corrected consumer is a phase-frame mismatch that degrades integer
    // recovery and would be misattributed to product quality unless it is named here.  A mismatch warns and does not
    // abort, so a legacy leg can still be graded on purpose, but not silently.
    //
    // The wind-up mode (off, fractional, accumulated) is a second, independent convention: the same construction
    // applied in another mode is another phase frame, by whole cycles per satellite and signal, which the consumer's
    // float ambiguities absorb with no residual trace.  The consumer's mode is read from its own configuration; the
    // closed-loop derivation copies that configuration, so the derived consumer runs the same mode.  A wire written
    // before the product declared its mode cannot be verified and is reported as such, not refused.
    //
    // The azimuth at which the satellite PCV tables are read is pinned to this consumer's own reading.  A file without
    // the token was made with the mirror image, so a mismatch is seen in both directions.
    if (file_contract.present) {
        SbasisContract replay_expectation = file_contract;
        replay_expectation.decl.clock_pivot_sat.clear();   // pivots evolve
        replay_expectation.decl.windup_yaw_model_id = kWindUpYawModelId;
        replay_expectation.windup_mode = windUpModeOf(file);
        replay_expectation.sat_pcv_azimuth_from_y = satellitePcvAzimuthFromY(file);
        std::vector<std::string> mismatches;
        if (NetworkProductReader::checkContract(file_contract, replay_expectation, &mismatches)) {
            log.info("{}: S-basis contract verified (windup model '{}', wind-up mode {}).", who,
                     file_contract.decl.windup_yaw_model_id,
                     file_contract.windup_mode.empty()
                         ? "undeclared by the wire, unverified; this consumer runs '" +
                               replay_expectation.windup_mode + "'"
                         : "'" + file_contract.windup_mode + "'");
        } else {
            std::string joined;
            for (const auto& m : mismatches) {
                if (!joined.empty()) joined += "; ";
                joined += m;
            }
            log.warn("{}: S-basis contract MISMATCH — the product was emitted under a different convention than this "
                     "binary implements; the replayed frame is incompatible and every position/AR grade downstream is "
                     "confounded.  Continuing anyway (legacy-leg grading), but do NOT read this run as a "
                     "product-quality measurement.  {}",
                     who, joined);
        }
        return true;
    }
    // A wire without the S line is refused unless network.replay_allow_undeclared_wire is set.  Without the contract
    // the replay emitter falls back to the defaults, which include no clock-discontinuity channel, so the replay
    // cannot reproduce the producer's declarations and diverges from the in-process consumer.  A legacy leg can still
    // be graded, with a warning.
    std::string why;
    if (!NetworkProductReader::admitsWire(file_contract, nc.replay_allow_undeclared_wire, &why)) {
        log.error("{}: '{}': {}", who, source, why);
        return false;
    }
    log.warn("{}: product file carries no S-basis contract (v1 wire) — conventions are UNVERIFIABLE, including the "
             "carrier-phase wind-up model revision (this binary: '{}').  A pre-fix product is indistinguishable here.",
             who, kWindUpYawModelId);
    log.warn("{}: {}", who, why);
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The build
// ---------------------------------------------------------------------------------------------------------------------

namespace {

/// Whether a loaded precise product would shadow the broadcast records the wire refers to; logs the reason.
bool preciseProductShadows(const ClosedLoopUserWire& wire, bool nbp_wire, bool brdc_wire, const std::string& who,
                           spdlog::logger& log) {
    if (nbp_wire && ProductCache::getInstance().getClockCount() > 0) {
        log.error("{}: the product's S line declares a native broadcast clock ('{}'), but {} CLK sample(s) were "
                   "loaded from the data root; a CLK would shadow the broadcast clock the wire refers to.  Use the "
                   "native data root (no CLK files).", who, wire.contract.apriori_product_id,
                   ProductCache::getInstance().getClockCount());
        return true;
    }
    if (brdc_wire && (ProductCache::getInstance().getOrbitCount() > 0
                      || ProductCache::getInstance().getClockCount() > 0)) {
        log.error("{}: the product's S line declares the broadcast orbit and clock ('{}'), but {} SP3 orbit node(s) "
                   "and {} CLK sample(s) were loaded from the data root; a precise orbit or clock would shadow the "
                   "broadcast records the wire refers to.  Use a data root without SP3 and CLK files.", who,
                   wire.contract.apriori_product_id, ProductCache::getInstance().getOrbitCount(),
                   ProductCache::getInstance().getClockCount());
        return true;
    }
    return false;
}

/// Open the trace files.  False, with an error logged, when the epoch trace cannot be written.
///
/// Same schema as NetworkRunTraces' closed_loop_trace.csv so one grading script reads harness runs and these runs
/// alike.  Written here (not through NetworkRunTraces) because that class owns the producer's stream set and
/// constructing it would demand producer state a user has none of; the header, row and formatter are shared
/// (ConsumerTrace.hpp).
bool openTraces(ClosedLoopUser& u) {
    auto& log = u.log;
    const std::string& who = u.who;
    const std::filesystem::path& log_dir = u.log_dir;
    const RealTimeEngine& consumer = *u.engine;
    const NetworkConfig& nc = u.file->getNetworkConfig();
    const ClosedLoopConfig& cl = nc.closed_loop;
    std::filesystem::create_directories(log_dir);
    const std::filesystem::path cl_path = log_dir / "closed_loop_trace.csv";
    u.cl_trace.open(cl_path);
    if (!u.cl_trace) {
        log->error("{}: failed to open {}", who, cl_path.string());
        return false;
    }
    u.cl_trace << consumerTraceHeader(u.config.getArFixByConstellation());
    const std::string cannot = who + ": failed to open";
    // Per-satellite companion (network.trace_consumer_sat): the header and the row formatter are the in-process
    // stream's (ConsumerSatTrace.hpp), and the stamp is the (week, tow) of the closed_loop_trace.csv row, so the two
    // files join exactly.  Unarmed, nothing is opened.
    if (nc.trace_consumer_sat) {
        const std::filesystem::path cls_path = log_dir / "closed_loop_sat_trace.csv";
        openTraceFile(u.cl_sat_trace, cls_path, *log, cannot, kConsumerSatTraceHeader);
    }
    // The detached hold's test trace (estimation.ambiguity_resolution.detached_hold): one row per constellation's
    // held set tested and per entry test, stamped like closed_loop_trace.csv.  Unarmed, nothing is opened.
    if (consumer.detachedHoldActive()) {
        const std::filesystem::path clh_path = log_dir / "closed_loop_held_test.csv";
        openTraceFile(u.cl_held_trace, clh_path, *log, cannot, heldTestTraceHeader() + '\n');
    }
    // The post-fit screen trace (filter.trace_postfit_screen): one row per exclusion, phase action and re-admission
    // of the user filter's post-fit screen, stamped like closed_loop_trace.csv.  Unarmed, nothing is opened.
    if (consumer.postFitScreenTraceActive()) {
        const std::filesystem::path pfs_path = log_dir / "closed_loop_postfit_screen.csv";
        openTraceFile(u.cl_pfs_trace, pfs_path, *log, cannot, kPostFitScreenTraceHeader);
    }
    // The observe-mode integer search's two files (network.closed_loop.ar_observe with trace_ar_fixes): the headers
    // and the row formatters are the in-process streams' (ArObserve.hpp), the stamp is the (week, tow) of the
    // closed_loop_trace.csv row.  Unarmed, nothing is opened.
    if (u.observe_on && cl.trace_ar_fixes) {
        const std::filesystem::path fix_path = log_dir / "closed_loop_ar_fixes.csv";
        const std::filesystem::path ep_path  = log_dir / "closed_loop_ar_epoch.csv";
        openTraceFile(u.cl_ar_fix_trace, fix_path, *log, cannot, kArFixTraceHeader);
        openTraceFile(u.cl_ar_epoch_trace, ep_path, *log, cannot, kArEpochTraceHeader);
    }
    return true;
}

/// Truth in the frame the consumer estimates: the configured coordinate is a published (monument-referenced)
/// position, the state is the ARP.  The truth is reduced by the eccentricity of the station's RINEX header (the
/// engine's header) so up_m carries no antenna-height offset.  The reduction is an exact no-op on a 0/0/0 header,
/// which keeps these arms comparable to the live-harness numbers they are graded against.
void setTruth(ClosedLoopUser& u) {
    auto& log = u.log;
    const std::string& who = u.who;
    const RealTimeEngine& consumer = *u.engine;
    const ClosedLoopConfig& cl = u.file->getNetworkConfig().closed_loop;
    u.truth = Eigen::Vector3d(cl.station.position_ecef.data());
    {
        const Eigen::Vector3d hen = consumer.headerAntennaDeltaHen();
        u.truth = Coordinates::markerToArp(u.truth, hen);
        if (hen.norm() > 1e-6)
            log->info("{}: truth reduced marker -> ARP via ANTENNA: DELTA H/E/N ({:.4f}, {:.4f}, {:.4f}) m", who,
                      hen(0), hen(1), hen(2));
    }
    u.truth_llh = Coordinates::ecefToLlh(u.truth);
}

/// The window and the handover.
///
/// Contract: the store reflects this epoch's products before the consumer reads them.  The live harness emits and
/// then consumes within one epoch, and a consumer lagging by one epoch would grade a stream one interval stale
/// (30 s at a 30 s cadence).  The handover therefore passes every record up to and including the current
/// observation time plus sync_tol, and passes records in order even across skipped or windowed-out observation
/// epochs, so the emitter's cross-epoch counter state stays continuous.
void openHandover(ClosedLoopUser& u, const ClosedLoopUserWire& wire) {
    const GnssConfig& file = *u.file;
    const NetworkConfig& nc = file.getNetworkConfig();
    const ClosedLoopConfig& cl = nc.closed_loop;
    RealTimeEngine& consumer = *u.engine;
    const bool live = (wire.records == nullptr);
    u.sync_tol = std::max(0.5, nc.epoch_sync_tolerance_s);
    u.start_offset_s = file.networkStartOffsetHours() * 3600.0;
    u.max_duration_s = file.getMaxDuration();
    // The network records reach the user only through the handover (card RGW version 2): every record and heartbeat
    // at or before the processed epoch, in file order, into the store and its emitter, the wire chain and the
    // regional pair's growing tables.  With network.closed_loop.epoch_wait_s 0 (the default) each observation epoch
    // is handed over at once, as before; above 0 an observation epoch of the user's receiver waits in `pending` until
    // its network epoch is complete, withheld, missed or found between network epochs (replay_latency_s delays each
    // record's visibility), and the queue decides whether it runs or is skipped (never run without the network's
    // rows, however long the network stays away: an outage is a long skip).  The grid before two records are known is
    // the network interval the user is told (network.closed_loop.network_interval_s, 30 s), owned by the carry's
    // settings (config/UserCarryConfig.hpp); its default applies when the closed_loop object holds none.
    const UserCarryConfig carry_defaults;
    const UserCarryConfig& carry_cfg = cl.carry ? *cl.carry : carry_defaults;
    const double network_interval_s = carry_cfg.network_interval_s;
    u.handover = std::make_unique<NetworkEpochQueue>(cl.epoch_wait_s, cl.replay_latency_s, u.sync_tol,
                                                     network_interval_s);
    // Where the queue waits, a skip longer than the wind-up accumulator's horizon (or a gap of the receiver) restarts
    // it: the response re-floats what the restart stepped (realtime/WindUpRestartResponse.hpp), armed here without
    // its key.
    if (u.handover->waits()) consumer.armWindUpRestartResponse();
    if (!live) {
        u.handover->stage(*wire.records, *wire.statuses);
        u.records_total = wire.records->size();
        u.statuses_total = wire.statuses->size();
    }
}

} // namespace

std::unique_ptr<ClosedLoopUser> closedLoopUserOpen(const GnssConfig& file, ClosedLoopUserWire& wire,
                                                   const std::filesystem::path& log_dir, LogManager& log_manager,
                                                   const std::string& who, const std::string& end_tag) {
    auto log = log_manager.getLogger("main_log");
    const NetworkConfig& nc = file.getNetworkConfig();
    const ClosedLoopConfig& cl = nc.closed_loop;
    const bool live = (wire.records == nullptr);
    const bool nbp_wire = wire.contract.present && isNbpAprioriId(wire.contract.apriori_product_id);
    // The live user's broadcast records are the network's own, carried by the wire (A records, brdcrec=1): its
    // receiver's records may be another upload than the one the network stamps.
    if (live && nbp_wire && !wire.contract.brdc_records) {
        log->error("{}: the product's S line declares a native broadcast clock ('{}') without its stamped records "
                   "(brdcrec=1, network.emit_brdc_records); the live user takes its broadcast records from the wire "
                   "only (the replay feeds them from the navigation file).", who, wire.contract.apriori_product_id);
        return nullptr;
    }
    const bool brdc_wire = wire.contract.present
        && wire.contract.apriori_product_id.rfind(kBrdcAprioriPrefix, 0) == 0;
    if (live && brdc_wire) {
        log->error("{}: the product's S line declares the broadcast orbit and clock ('{}'); the live user does not "
                   "stage its broadcast records (the replay feeds them from the navigation file).", who,
                   wire.contract.apriori_product_id);
        return nullptr;
    }
    if (live && wire.head.empty()) {
        log->error("{}: no product record to start from.", who);
        return nullptr;
    }

    // --- The consumer engine ----------------------------------------------------------------------------------------
    // Identical construction to networkSetupClosedLoopUser (network/driver/SetupUser.cpp), so the paths cannot
    // diverge in what "the consumer" means.
    auto owned = std::make_unique<ClosedLoopUser>(closedLoopUserConfig(file));
    ClosedLoopUser& u = *owned;
    u.who = who;
    u.end_tag = end_tag;
    u.file = &file;
    u.log_dir = log_dir;
    u.log = log;
    u.nbp_feed = std::move(wire.nbp_feed);
    u.brdc_feed = std::move(wire.brdc_feed);
    u.brdc_wire = brdc_wire;
    u.brdc_records = nbp_wire && wire.contract.brdc_records;
    const GnssConfig& consumer_config = u.config;
    log->info("{}: user settings: {}", who, closedLoopUserSettingsLine(consumer_config));
    log->info("{}: the user beside its file: {}", who, closedLoopUserReplacedLine(file, consumer_config));
    logReplacedSettings(settingsThatDiffer(file.settingsInEffect(), consumer_config.settingsInEffect()),
                        who + ": the user's settings in effect otherwise than its file", "the file", *log);

    const ClosedLoopConfig& ccl = consumer_config.getNetworkConfig().closed_loop;
    const bool wire_sources = ccl.iono_source == "wire" || (ccl.zwd_prior && ccl.zwd_prior->fromWire());
    if (live && wire_sources && !(ccl.epoch_wait_s > 0.0)) {
        log->error("{}: the regional pair from the wire (network.closed_loop.iono_source or zwd_prior_source "
                   "\"wire\") needs its tables to grow at each handover on the live user: set "
                   "network.closed_loop.epoch_wait_s above 0 (with a wait of 0 the tables are filled from the whole "
                   "file at the start, which a live user does not have).", who);
        return nullptr;
    }
    // The carry's wander term reads the C records' wnd= token; a wire that does not declare it gives none.
    if (ccl.carry && ccl.carry->wander_term && !wire.contract.wander_term)
        log->warn("{}: network.closed_loop.carry.wander_term is on, but the product's S line does not declare the C "
                  "records' wander term (wnd=1, network.emit_wander_term): no record carries a token, so the carry "
                  "adds nothing.", who);
    if (live && ccl.replay_latency_s > 0.0) {
        log->error("{}: network.closed_loop.replay_latency_s is a test delay of the replay; the live user's records "
                   "arrive when the producer writes them.", who);
        return nullptr;
    }
    u.first_record_s = TimeUtils::continuousGpsSeconds(
        live ? wire.head.front().epoch.epoch_time : wire.records->front().epoch.epoch_time);

    u.emitter = NetworkProductReader::makeReplayEmitter(wire.contract);
    u.engine = std::make_unique<RealTimeEngine>(u.config, log_manager);
    RealTimeEngine& consumer = *u.engine;
    // The regional pair from these records (network.closed_loop.iono_source and zwd_prior_source "wire", cards NIW
    // and RGW), with the producer's heartbeats for the withheld epochs.  The replay gives every record (all live to
    // the end of its driver); the live user gives the first record, the head of the tables that grow at each handover.
    if (wire_sources) {
        if (live) {
            u.head = std::move(wire.head);
            consumer.setRegionalWireRecords(&u.head, nullptr);
        } else {
            consumer.setRegionalWireRecords(wire.records, wire.statuses);
        }
    }
    // A receiver without an observation file (the live user of a stream): its header from the station's keys.
    const bool header_from_keys = (live || cl.virtual_station) && cl.station.rinex_path.empty();
    if (header_from_keys) consumer.setStationHeader(cl.station);
    if (!consumer.initialize()) {
        log->error("{}: consumer engine initialize() failed.", who);
        return nullptr;
    }
    // A virtual station has the null antenna: no entry, no correction.
    if (header_from_keys && !cl.virtual_station && !consumer.receiverAntennaMatched()) {
        log->error("{}: the station's antenna '{}' (network.closed_loop.station.antenna and radome) is not in the "
                   "ANTEX file, with its radome or with radome NONE: a wrong antenna name stops the start.", who,
                   consumer.receiverAntennaType());
        return nullptr;
    }
    consumer.setArIgnoreMwWl(!consumer_config.getArWlOnly());
    if (preciseProductShadows(wire, nbp_wire, brdc_wire, who, *log)) return nullptr;
    // The per-satellite readout, armed before the product-routing branch as the harness does
    // (network/driver/SetupUser.cpp), so the baseline arm has it too.  Measure-only: the consumer's solve is unchanged.
    consumer.setConsumerSatTrace(nc.trace_consumer_sat);
    // The wire's integer-frame declarations for the observe-mode search: the file's phase datum now (-1 for a wire
    // without an S line, which the chain gate refuses), and the chain component of each phase bias as its record is
    // handed over.
    u.observe_on = consumer_config.arObserve();
    u.wire_chain.amb_datum = wire.contract.present ? static_cast<int>(wire.contract.decl.amb_datum) : -1;
    if (u.observe_on) consumer.setWireChainContext(u.wire_chain);
    if (brdc_wire && !(cl.consume_network_products && cl.consume_network_clock)) {
        log->error("{}: the product's S line declares the broadcast orbit and clock ('{}'); its clock records are the "
                   "whole correction of the broadcast clock, so the user must consume them "
                   "(network.closed_loop.consume_network_products and consume_network_clock).", who,
                   wire.contract.apriori_product_id);
        return nullptr;
    }
    // On a broadcast-referenced wire the orbit is pinned to the clock's stamped record and a satellite whose stamped
    // record is not held is left out (RealTimeEngine::dropUnheldStamped); the store carries the declaration.
    if (brdc_wire) u.store.setBroadcastReferencedWire(true);
    // On the native broadcast clock wire the clock alone follows the stamped record, and a satellite whose stamped
    // record is not held is left out too (the orbit is the precise one).
    if (nbp_wire) u.store.setStampedClockWire(true);
    // The live user's store holds the wire's records only: the receiver's own are ignored (GLONASS aside).
    if (live && u.brdc_records) {
        LiveEphemerisStore::getInstance().setReceiverRecords(false);
        log->info("{}: the broadcast records are the wire's (A records): the receiver's own GPS, Galileo and BeiDou "
                  "records are not inserted.", who);
    }
    if (cl.consume_network_products) {
        consumer.setSsrStore(&u.store, cl.consume_network_clock, /*bias=*/true);
        log->info("{}: consumer '{}' reading the OWNED replay store ({}), AR mode {}, wl_only {}, model {}.", who,
                  cl.station.name,
                  cl.consume_network_clock ? "full: network clock + phase bias"
                                           : "bias-only: precise clock + network phase bias",
                  consumer_config.getArMode(), consumer_config.getArWlOnly() ? "on" : "off",
                  cl.consumer_undifferenced ? "undifferenced" : "BSSD");
    } else {
        log->info("{}: BASELINE arm — precise products only, the replay store is NOT injected "
                  "(closed_loop.consume_network_products = false).", who);
    }

    if (!openTraces(u)) return nullptr;
    setTruth(u);
    openHandover(u, wire);
    u.regional_growing = consumer.regionalWireGrowing();
    u.contract_check_on = cl.contract_check_running;
    if (u.contract_check_on)
        log->info("{}: the running check of the product's S line is on (network.closed_loop.contract_check_running): "
                  "a contract that differs from the first one bars fixing until one that matches it.", who);
    return owned;
}

// ---------------------------------------------------------------------------------------------------------------------
// The epochs
// ---------------------------------------------------------------------------------------------------------------------

namespace {

/// The running check of the S line that precedes a record (network.closed_loop.contract_check_running): compared with
/// the first one at the record's handover, so the response follows the data's order.
void checkContractRunning(ClosedLoopUser& u, const NetworkProductRecord& rec) {
    const double t_s = TimeUtils::continuousGpsSeconds(rec.epoch.epoch_time);
    u.last_record_s = t_s;
    if (!rec.contract_refresh.present) return;
    const SbasisContract& c = rec.contract_refresh;
    const ContractRunningStep step = contractRunningObserve(u.contract_check, c.s_line, t_s);
    const std::string at = fmt::format("{}:{:.0f}", rec.epoch.epoch_time.week, rec.epoch.epoch_time.tow);
    const std::string run = c.run_count != 0 ? fmt::format("run {} from {}", c.run_count, c.run_start) : "no run mark";
    switch (step.event) {
    case ContractRunningEvent::First:
    case ContractRunningEvent::Same:
        return;
    case ContractRunningEvent::NewRun:
        u.log->info("{}: the product's S line before {} is a new producer run of the same generation ({}, gid {}): "
                    "counted.", u.who, at, run, c.generation_id);
        return;
    case ContractRunningEvent::NewGeneration:
        u.log->info("{}: the product's S line before {} is a new generation (gid {}, {}): counted; the engine resets "
                    "the network-corrected ambiguities on its I record.", u.who, at, c.generation_id, run);
        return;
    case ContractRunningEvent::Refused: {
        std::string fields;
        for (const auto& f : step.diff.changed) fields += (fields.empty() ? "" : "; ") + f;
        u.log->warn("{}: the product's S line before {} differs from the contract the user started on ({}; {}): "
                    "fixing barred, every hold released, the output marked, until an S line that matches it.",
                    u.who, at, fields, run);
        u.engine->setFixingBarred(true);
        return;
    }
    case ContractRunningEvent::StillRefused:
        return;
    case ContractRunningEvent::Restored:
        u.log->info("{}: the product's S line before {} matches the contract the user started on again ({}): fixing "
                    "resumes from the float.", u.who, at, run);
        u.engine->setFixingBarred(false);
        return;
    }
}

/// The replay's check of one A record against the navigation file's records of its satellite and IODE: equal in every
/// field the wire carries, different, or missing.
void compareBrdcRecord(ClosedLoopUser& u, const BroadcastEphemeris& eph) {
    const BrdcClockApriori& feed = *u.nbp_feed;
    if (u.nbp_feed_index.empty())
        for (std::size_t i = 0; i < feed.recordCount(); ++i) {
            const BroadcastEphemeris& r = feed.record(static_cast<int>(i));
            u.nbp_feed_index[{ r.satellite, r.iode }].push_back(static_cast<int>(i));
        }
    const auto it = u.nbp_feed_index.find({ eph.satellite, eph.iode });
    if (it == u.nbp_feed_index.end()) {
        ++u.brdc_records_missing;
        return;
    }
    const std::string wire = brdcRecordToWire(eph);
    bool same_toc = false;
    for (const int i : it->second) {
        const BroadcastEphemeris& r = feed.record(i);
        if (brdcRecordToWire(r) == wire) {
            ++u.brdc_records_equal;
            return;
        }
        same_toc = same_toc || (r.kepler.toc.week == eph.kepler.toc.week && r.kepler.toc.tow == eph.kepler.toc.tow);
    }
    if (same_toc) ++u.brdc_records_differ;
    else ++u.brdc_records_missing;
}

/// The handover of one record: into the store and its emitter, the wire chain and the regional pair's tables.  The
/// running check of the S line comes first (the S line precedes the record), then the record's stamped broadcast
/// records (A): into the broadcast store for the live user, compared with the navigation file for the replay.
void handOverRecord(ClosedLoopUser& u, const NetworkProductRecord& rec) {
    if (u.contract_check_on) checkContractRunning(u, rec);
    if (u.brdc_records) {
        if (u.nbp_feed) {
            for (const BroadcastEphemeris& eph : rec.brdc_records) compareBrdcRecord(u, eph);
        } else {
            for (const BroadcastEphemeris& eph : rec.brdc_records) {
                LiveEphemerisStore::getInstance().insertTransmitted(eph);
                ++u.brdc_records_inserted;
            }
        }
    }
    NetworkProductReader::replay(rec, u.store, u.emitter);
    if (u.observe_on) absorbWireChain(u.wire_chain, rec.epoch);
    if (u.regional_growing) u.engine->regionalWireAdd(rec);
}

/// Each H into the owned store, the batch analogue of the live tail wiring of ApplicationRealtime: keyed on the content
/// epoch, pushed once.  This includes the standalone H records of fully withheld epochs, which complete no product
/// record and are the epochs where the consumer most needs the producer's status.  The engine reads the store surface
/// per processed epoch (logProducerStatus logs one-shot transitions).  The solve is unaffected: the status channel is
/// observability, not a correction.
void handOverStatus(ClosedLoopUser& u, const NetworkProducerStatus& st) {
    const double hkey = st.time.week * 604800.0 + st.time.tow;
    if (hkey != u.last_status_pushed_s) {
        u.last_status_pushed_s = hkey;
        u.store.setProducerStatus(st);
        ++u.n_h_pushed;
    }
    if (u.regional_growing) u.engine->regionalWireAddStatus(st);
}

/// This epoch's rows of the trace files that are open.
void writeEpochTraces(ClosedLoopUser& u, const ClosedLoopUserEpoch& se, double err3d, const Eigen::Vector3d& enu,
                      bool ar_ran, const AmbiguityResolution& ar) {
    RealTimeEngine& consumer = *u.engine;
    {
        const Eigen::Matrix3d pos_cov = consumer.getPositionCovariance();
        ConsumerTraceRow row;
        row.week      = se.time.week;
        row.tow       = se.time.tow;
        row.n_sats    = se.obs.size();
        row.err_3d_m  = err3d;
        row.err_enu_m = enu;
        row.sig_enu_m = enuSigmaFromEcefCovariance(pos_cov, u.truth_llh);
        row.sig_3d_m  = sigma3dFromCovariance(pos_cov);
        fillConsumerTraceAr(row, ar_ran, ar);
        row.by_constellation = u.config.getArFixByConstellation();
        // An epoch the rule for satellites without their stream records left without a corrected solution (below
        // the solvable floor) is marked; never set unless that rule is armed.
        if (consumer.lastEpochWithoutCorrectedSolution()) row.ar_gate = "no_corrected_solution";
        // Float under a refused product contract (the running check); never set unless that check is on.
        if (consumer.fixingBarred()) row.ar_gate = "contract_refused";
        u.cl_trace << formatConsumerTraceRow(row);
    }
    if (u.cl_pfs_trace.is_open()) {
        for (const auto& r : consumer.postFitScreenRows())
            u.cl_pfs_trace << formatPostFitScreenRow(se.time.week, se.time.tow, r);
        u.n_pfs_rows += static_cast<long long>(consumer.postFitScreenRows().size());
    }
    if (u.cl_held_trace.is_open()) {
        for (const auto& r : consumer.heldTestRows())
            u.cl_held_trace << formatHeldTestTraceRow(se.time.week, se.time.tow, r);
        u.n_held_rows += static_cast<long long>(consumer.heldTestRows().size());
    }
    if (u.cl_sat_trace.is_open()) {
        const auto& rows = consumer.consumerSatRows();
        for (const auto& r : rows)
            u.cl_sat_trace << formatConsumerSatRow(se.time.week, se.time.tow, r);
        u.n_cst_rows += static_cast<long long>(rows.size());
        if (!rows.empty()) ++u.n_cst_epochs;
    }
    // The observe-mode search of this epoch, when the engine ran one (a deferred or update-less epoch leaves an
    // invalid buffer and writes nothing).
    if (u.cl_ar_fix_trace.is_open() || u.cl_ar_epoch_trace.is_open()) {
        const ArObserveEpoch& search = consumer.arObserveEpoch();
        if (search.valid) {
            const ArEpochErrors err = arEpochErrors(search.summary, u.truth, u.truth_llh);
            if (u.cl_ar_epoch_trace.is_open())
                u.cl_ar_epoch_trace << formatArEpochRow(se.time.week, se.time.tow, search.summary, err);
            if (u.cl_ar_fix_trace.is_open())
                for (const auto& r : search.rows)
                    u.cl_ar_fix_trace << formatArFixRow(se.time.week, se.time.tow, r, search.summary);
            u.n_ar_trace_rows += static_cast<long long>(search.rows.size());
            ++u.n_ar_trace_epochs;
        }
    }
}

/// Hands over the network records of an epoch and feeds the broadcast records known by then.
void handOverUpTo(ClosedLoopUser& u, double now_s) {
    const std::size_t replayed_here = u.handover->handOver(
        now_s, [&u](const NetworkProductRecord& rec) { handOverRecord(u, rec); },
        [&u](const NetworkProducerStatus& st) { handOverStatus(u, st); });
    if (replayed_here == 0) ++u.n_no_products;
    // The broadcast records transmitted by this epoch, so the stamped record of every replayed C record is held (the
    // producer fed the store the same way).
    if (u.nbp_feed) u.nbp_feed->feedStore(LiveEphemerisStore::getInstance(), now_s);
    // The broadcast records whose toc this epoch has reached, as the network fed its store.
    if (u.brdc_feed) u.brdc_feed->feed(LiveEphemerisStore::getInstance(), now_s);
}

/// One observation epoch through the filter, after the handover of the network records at or before it.
void processOne(ClosedLoopUser& u, ClosedLoopUserEpoch se) {
    RealTimeEngine& consumer = *u.engine;
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);
    LogManager::setCurrentEpochTime(se.time);

    // Hand over the network records of this epoch.
    handOverUpTo(u, now_s);
    // The engine buffers observations that arrived ahead of their corrections; a fresh product epoch must wake that
    // buffer exactly as the live tail path does.
    consumer.notifyProductsAdvanced();

    if (se.obs.empty()) return;
    // The loss-of-lock flags of the epochs skipped since the last one that ran (none with a wait of 0).
    u.n_lli_given += closedLoopLliApply(u.lli_carry, se.obs);

    if (u.observe_on) consumer.setWireChainContext(u.wire_chain);
    // Under "every_epoch" (the default) this is processEpoch.  Under "network_epochs" a second between two network
    // epochs is carried (closed_loop_carry.csv) and leaves this trace and the hour bands alone, so they hold the
    // network epochs only (card U1S).  A network epoch the carry gave at its arrival (its records came later) is
    // updated late: taken out of the buffer by its own time, its anchor with the satellites unbroken since it.
    if (se.carried_on_arrival) {
        (void)consumer.updateNetworkEpoch(se.time);
    } else if (consumer.submitObservationEpoch(se.obs) == RealTimeEngine::CadenceStep::Carried) {
        return;
    }
    ++u.n_processed;

    const Eigen::Vector3d pos = consumer.getPosition();
    const Eigen::Vector3d d   = pos - u.truth;
    const Eigen::Vector3d enu = Coordinates::ecefToEnu(d, u.truth_llh);
    const double err3d = d.norm();

    const bool ar_ran = consumer.arRanThisEpoch();
    const AmbiguityResolution& ar = consumer.lastArResult();
    const bool fixed = ar_ran && ar.success;
    if (ar_ran) ++u.n_ar_ran;
    if (fixed) {
        ++u.n_ar_fixed;
        u.sum_fixed += ar.num_fixed;
        if (u.first_fix_tow < 0.0) { u.first_fix_tow = se.time.tow; u.first_fix_week = se.time.week; }
    }
    constexpr std::size_t kRecentWindow = 30;
    u.recent_err3d.push_back(err3d);
    if (u.recent_err3d.size() > kRecentWindow) u.recent_err3d.pop_front();

    // Hour bands anchored on the first processed epoch, banded in integer milliseconds, not by truncating a floating
    // divide.  `now_s` is week·604800 + tow, about 1.4e9 s, where one ulp is about 0.24 µs, and `tow` itself carries
    // residue from the calendar→GPS conversion.  An epoch on an hour boundary can therefore evaluate to
    // 3599.999999999… and truncate into the previous band, giving uneven band counts (121/119/120 instead of
    // 120/120/120 at 30 s).  Rounding the elapsed time to the nearest millisecond (far above the residue and finer
    // than any real epoch schedule) and then dividing as integers removes the boundary case.  The start-offset seek
    // compares on the same grid (TimeUtils::offsetReached).
    if (u.hour0_s < 0.0) u.hour0_s = now_s;
    const long long elapsed_ms = TimeUtils::elapsedMs(now_s, u.hour0_s);
    const int hour = static_cast<int>(elapsed_ms / 3600000LL);
    u.band_3d[hour].add(err3d);
    u.band_up[hour].add(enu.z());

    writeEpochTraces(u, se, err3d, enu, ar_ran, ar);

    if (u.n_processed == 1 || u.n_processed % 120 == 0)
        u.log->info("{}: ep {} (tow {:.1f}) — {} sats, 3D err {:.3f} m (E {:.3f} N {:.3f} U {:.3f}), products "
                    "replayed {}/{}.", u.who, u.n_processed, se.time.tow, se.obs.size(), err3d, enu.x(), enu.y(),
                    enu.z(), u.handover->recordsHandedOver(), u.records_total);
}

/// Under the cadence "network_epochs" (card U1S) an epoch the queue skips still reaches the user: a second between
/// network epochs is carried, and a withheld or missed network epoch folds its flags into the buffer for the next
/// update while the carry goes on.  An epoch the carry gave at its arrival has only its network epoch left to skip.
void carrySkipped(ClosedLoopUser& u, const ClosedLoopUserEpoch& e, NetworkEpochState why) {
    RealTimeEngine& consumer = *u.engine;
    if (e.obs.empty()) return;
    LogManager::setCurrentEpochTime(e.time);
    if (e.carried_on_arrival) {
        if (why != NetworkEpochState::Between) consumer.skipNetworkEpochAt(e.time);
        return;
    }
    if (why == NetworkEpochState::Between) (void)consumer.submitObservationEpoch(e.obs);
    else (void)consumer.skipNetworkEpoch(e.obs);
}

/// The waiting observation epochs whose network epoch is decided, in order: a complete one through the filter with
/// the network's rows; one off the network's grid never (the carry's); a missed or withheld network epoch skipped,
/// however long the network stays away (the update of t_n never runs without the network's rows; the next complete
/// epoch steps the filter over the whole gap).  The queue counts each at both edges.  A skipped epoch's loss-of-lock
/// flags reach the next epoch that runs: under "every_epoch" through this file's carry, under "network_epochs" through
/// the engine's buffer.  A skipped network epoch also advances the wind-up accumulator (geometry only), under both
/// cadences, so a skip of any length unwraps at the network interval; a second between network epochs does not.
void drain(ClosedLoopUser& u, double newest_s) {
    while (!u.pending.empty()) {
        const double t_n = TimeUtils::continuousGpsSeconds(u.pending.front().time);
        const NetworkEpochState state = u.handover->state(t_n, newest_s);
        if (state == NetworkEpochState::Waiting) return;
        ClosedLoopUserEpoch head = std::move(u.pending.front());
        u.pending.pop_front();
        const NetworkEpochAction action = u.handover->decide(t_n, state, newest_s);
        if (action == NetworkEpochAction::Skip) {
            const bool at_network_epochs = u.engine->cadenceAtNetworkEpochs();
            u.n_lli_kept += closedLoopSkippedFlags(u.lli_carry, head.obs, at_network_epochs);
            if (state != NetworkEpochState::Between) (void)u.engine->walkWindUpThrough(head.obs);
            if (at_network_epochs) carrySkipped(u, head, state);
            continue;
        }
        processOne(u, std::move(head));
    }
}

/// Under the cadence "network_epochs" (card U1S) an epoch the window leaves out still enters the user's buffer, so its
/// loss-of-lock flags reach the next network epoch as the 30 s decimation carries them.
void outsideWindow(ClosedLoopUser& u, const ClosedLoopUserEpoch& e) {
    if (!u.engine->cadenceAtNetworkEpochs() || e.obs.empty()) return;
    u.engine->bufferOutsideWindow(e.obs);
}

} // namespace

void closedLoopUserAppend(ClosedLoopUser& u, std::vector<NetworkProductRecord> records,
                          const std::vector<NetworkProducerStatus>& statuses) {
    u.records_total += records.size();
    u.statuses_total += statuses.size();
    for (NetworkProductRecord& r : records) u.handover->append(std::move(r));
    for (const NetworkProducerStatus& s : statuses) u.handover->appendStatus(s);
    // New records can complete the epochs waiting for them.
    if (u.handover->waits() && !u.window_over && !u.pending.empty()) drain(u, u.newest_obs_s);
}

std::vector<PredictedSatellite> closedLoopUserPredict(ClosedLoopUser& u, const GnssTime& time,
                                                      const std::vector<RinexObservation>& wanted) {
    LogManager::setCurrentEpochTime(time);
    handOverUpTo(u, TimeUtils::continuousGpsSeconds(time));
    return u.engine->predictObservations(wanted);
}

void closedLoopUserPredictEnd(const ClosedLoopUser& u) { u.engine->logUserRunEndReport(u.end_tag.c_str()); }

bool closedLoopUserEpoch(ClosedLoopUser& u, ClosedLoopUserEpoch se) {
    if (u.window_over) return false;
    const double now_s = TimeUtils::continuousGpsSeconds(se.time);

    // Nothing to consume before the product stream starts: a consumer with consume_network_clock=true would run
    // broadcast-grade (every satellite dropped) and only pollute the grading.  Fast-forward instead.
    if (now_s + u.sync_tol < u.first_record_s) {
        outsideWindow(u, se);
        return true;
    }

    // Window semantics identical to the producer: start_offset anchors on the first eligible epoch, max_duration on
    // the first epoch past the start offset.
    if (u.start_offset_s > 0.0) {
        if (u.start_anchor_s < 0.0) u.start_anchor_s = now_s;
        if (!TimeUtils::offsetReached(now_s, u.start_anchor_s, u.start_offset_s)) {
            outsideWindow(u, se);
            return true;
        }
    }
    if (u.max_duration_s > 0.0) {
        if (!u.dur_anchored) {
            u.dur_anchor_s = now_s;
            u.dur_anchored = true;
        } else if (now_s - u.dur_anchor_s >= u.max_duration_s) {
            u.log->info("{}: reached max processing duration ({:.1f} s of data); stopping.", u.who, u.max_duration_s);
            u.window_over = true;
            return false;
        }
    }
    if (!u.handover->waits()) {   // no wait: the epoch's network records at once (before version 2)
        processOne(u, std::move(se));
        return true;
    }
    // An epoch without the user's receiver is not the user's t_n: never queued, so never skipped or run; the network
    // records of its time go into the store at the next handover, in order.
    const bool queued = !se.obs.empty();
    if (!queued) ++u.n_rx_missing;
    else u.pending.push_back(std::move(se));
    u.newest_obs_s = now_s;
    drain(u, now_s);
    // Under the cadence "network_epochs": an epoch still waiting after the drain of its own arrival (the drain pops in
    // order, so it is the back of the queue) is carried now, as the live path gives every second at once; its network
    // epoch's update or skip follows when decided.
    if (queued && !u.pending.empty() && u.engine->cadenceAtNetworkEpochs()) {
        ClosedLoopUserEpoch& waiting = u.pending.back();
        LogManager::setCurrentEpochTime(waiting.time);
        (void)u.engine->carryObservationEpoch(waiting.obs);
        waiting.carried_on_arrival = true;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The run end
// ---------------------------------------------------------------------------------------------------------------------

namespace {

/// Flush the trace files and log how many rows each optional one holds.
void flushTraces(ClosedLoopUser& u) {
    auto& log = u.log;
    const std::string& who = u.who;
    u.cl_trace.flush();
    if (u.cl_pfs_trace.is_open()) {
        u.cl_pfs_trace.flush();
        log->info("{}: post-fit screen trace: {} rows -> {}", who, u.n_pfs_rows,
                  (u.log_dir / "closed_loop_postfit_screen.csv").string());
    }
    if (u.cl_held_trace.is_open()) {
        u.cl_held_trace.flush();
        log->info("{}: detached hold test trace: {} rows -> {}", who, u.n_held_rows,
                  (u.log_dir / "closed_loop_held_test.csv").string());
    }
    const NetworkConfig& nc = u.file->getNetworkConfig();
    // The readout's on-path counter: 0 rows on an armed run means the consumer deferred every epoch.  Printed only
    // when armed.
    if (nc.trace_consumer_sat) {
        u.cl_sat_trace.flush();
        log->info("{}: per-sat consumer trace: {} rows over {} consumer epoch(s) -> {}", who, u.n_cst_rows,
                  u.n_cst_epochs, (u.log_dir / "closed_loop_sat_trace.csv").string());
    }
    // The observe-mode search's on-path counter: 0 epochs on an armed run means the search stage never ran (no
    // applied update).  Printed only when armed.
    if (u.cl_ar_fix_trace.is_open() || u.cl_ar_epoch_trace.is_open()) {
        u.cl_ar_fix_trace.flush();
        u.cl_ar_epoch_trace.flush();
        log->info("{}: observe-mode AR trace: {} rows over {} searched consumer epoch(s) -> {} and {}", who,
                  u.n_ar_trace_rows, u.n_ar_trace_epochs, (u.log_dir / "closed_loop_ar_fixes.csv").string(),
                  (u.log_dir / "closed_loop_ar_epoch.csv").string());
    }
}

/// The run-end lines of the user's engine, the wire's broadcast records and the replay emitter, in their fixed order.
void logRunEndSummaries(ClosedLoopUser& u) {
    auto& log = u.log;
    const std::string& who = u.who;
    RealTimeEngine& consumer = *u.engine;
    // The engine's own summaries, in the rt_engine log.  Called here because the users never call
    // RealTimeEngine::flush(); the lines below are this driver's, in the main log.
    consumer.logUserRunEndReport(u.end_tag.c_str());
    if (u.brdc_records && u.nbp_feed)
        log->info("{}: the wire's stamped broadcast records against the navigation file: {} equal, {} differ, {} "
                  "missing.", who, u.brdc_records_equal, u.brdc_records_differ, u.brdc_records_missing);
    else if (u.brdc_records)
        log->info("{}: {} broadcast record(s) from the wire inserted into the store; {} receiver record(s) ignored.",
                  who, u.brdc_records_inserted, LiveEphemerisStore::getInstance().receiverRecordsIgnored());
    if (u.brdc_wire && LiveEphemerisStore::getInstance().galileoSourceRejected() > 0)
        log->info("{}: Galileo source {}: {} Galileo record(s) of another message ignored by the store.", who,
                  LiveEphemerisStore::galileoSourceName(LiveEphemerisStore::getInstance().galileoSource()),
                  LiveEphemerisStore::getInstance().galileoSourceRejected());
    // The phase-visible step test on the user's own emitter (silent unless the file's S line declares discpv=).  A
    // replay from the file's first epoch reproduces the producer's run-end counts of the test.
    if (u.emitter.discPhaseVisibleMinSats() > 0) {
        const PhaseVisibleCounters& pvc = u.emitter.phaseVisibleCounters();
        const NetworkProductEmitter::PhaseVisibleEdges& pve = u.emitter.phaseVisibleEdges();
        log->info("{}: phase-visible step test (discpv={}) on the replay emitter: group-epochs {} ({} against the "
                  "median, {} below the minimum count); keys tested {}, declared {} ({} below the minimum); legacy "
                  "verdicts on the tested keys {}; first records {}, returns {} against an older baseline and {} past "
                  "the horizon, forced {}, without a clock {}.",
                  who, u.emitter.discPhaseVisibleMinSats(), pvc.groups, pvc.groups_median, pvc.groups_below_min,
                  pvc.keys_tested, pvc.keys_stepped, pvc.keys_stepped_below_min, pve.legacy_would_step,
                  pve.first_records, pve.returns_fresh, pve.returns_stale, pve.forced, pve.no_clock);
    }
}

/// Hourly level bands, the summary this series supports (a single Theil-Sen slope over it is invalid).
void logHourBands(ClosedLoopUser& u) {
    auto& log = u.log;
    const std::string& who = u.who;
    log->info("{} hourly bands (hour from first processed epoch):", who);
    log->info("  hour  n     3D mean   3D med    3D p95    3D max    up mean   up min    up max");
    std::ofstream bands(u.log_dir / "consumer_replay_hourly.csv");
    if (bands)
        bands << "hour,n,err3d_mean_m,err3d_median_m,err3d_p95_m,err3d_max_m,"
                 "up_mean_m,up_min_m,up_max_m\n";
    for (auto& [hour, b] : u.band_3d) {
        auto& up = u.band_up[hour];
        const double med = b.quantile(0.5), p95 = b.quantile(0.95);
        const double umean = up.mean();
        log->info("  {:>4}  {:>4}  {:>8.3f}  {:>8.3f}  {:>8.3f}  {:>8.3f}  {:>8.3f}  {:>8.3f}  {:>8.3f}",
                  hour, b.n, b.mean(), med, p95, b.max, umean, up.min, up.max);
        if (bands)
            bands << hour << ',' << b.n << ','
                  << fmt::format("{:.4f}", b.mean()) << ','
                  << fmt::format("{:.4f}", med) << ','
                  << fmt::format("{:.4f}", p95) << ','
                  << fmt::format("{:.4f}", b.max) << ','
                  << fmt::format("{:.4f}", umean) << ','
                  << fmt::format("{:.4f}", up.min) << ','
                  << fmt::format("{:.4f}", up.max) << '\n';
    }
}

} // namespace

int closedLoopUserEnd(ClosedLoopUser& u) {
    auto& log = u.log;
    RealTimeEngine& consumer = *u.engine;
    const std::string& who = u.who;
    // The end of the observations: every record is visible; the epochs still waiting are decided on what the file
    // holds (an epoch whose network record exists is complete, as at latency 0).
    if (u.handover->waits()) {
        drain(u, std::numeric_limits<double>::infinity());
        log->info("{}: {} Observation epochs without the user's receiver: {}.", who, u.handover->runEndLine(),
                  u.n_rx_missing);
        if (u.n_lli_kept > 0 || !u.lli_carry.empty())
            log->info("{}: loss-of-lock flags of skipped epochs: {} kept, {} observables took them at the next epoch "
                      "that ran, {} still carried at the end.", who, u.n_lli_kept, u.n_lli_given,
                      u.lli_carry.size());
    }
    flushTraces(u);

    if (u.contract_check_on) {
        const auto [n_epochs, n_released] = consumer.fixingBarCounts();
        log->info("{}: running check of the S line: {}; epochs under the bar {}, satellites released {}.", who,
                  contractRunningRunEndLine(u.contract_check, u.last_record_s), n_epochs, n_released);
    }

    // Counters, not the absence of crashes: a run that processed epochs but never advanced the product cursor is
    // inert and returns a failure rather than reading as a clean run.
    if (u.n_processed == 0) {
        log->error("{}: 0 epochs processed — no observation epoch overlapped the product stream.  Check the station's "
                   "date and the config window.", who);
        return 1;
    }
    // The heartbeat channel's own counter.  "0 of N forwarded" with H records on the wire means the interleave is
    // mis-wired; "0 on the wire" means the producer ran without emit_epoch_status_record.
    log->info("{}: H heartbeats — {} on the wire, {} forwarded to the consumer store (batch analogue of the RTA-6 "
              "tail surface).", who, u.statuses_total, u.n_h_pushed);
    const std::size_t rec_cursor = u.handover->recordsHandedOver();
    if (rec_cursor == 0) {
        log->error("{}: 0 product records replayed over {} processed epochs — the store was never filled, so this run "
                   "graded plain PPP, not the network stream.", who, u.n_processed);
        return 1;
    }

    double recent_rms = 0.0;
    for (double v : u.recent_err3d) recent_rms += v * v;
    recent_rms = u.recent_err3d.empty() ? 0.0
                                        : std::sqrt(recent_rms / static_cast<double>(u.recent_err3d.size()));

    log->info("{} COMPLETE: {} epochs processed, {} product records replayed ({} epochs had no fresh product), AR ran "
              "{} / fixed {} (mean {:.1f} sats), first fix {}, last-{} 3D RMS {:.4f} m.",
              who, u.n_processed, rec_cursor, u.n_no_products, u.n_ar_ran, u.n_ar_fixed,
              u.n_ar_fixed ? static_cast<double>(u.sum_fixed) / static_cast<double>(u.n_ar_fixed) : 0.0,
              u.first_fix_tow < 0.0 ? std::string{"none"}
                                    : fmt::format("week {} tow {:.1f}", u.first_fix_week, u.first_fix_tow),
              u.recent_err3d.size(), recent_rms);

    logRunEndSummaries(u);
    logHourBands(u);
    return 0;
}

} // namespace GnssProcessor
