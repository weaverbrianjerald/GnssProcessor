/**
 * @file SetupProductSink.cpp
 * @brief @internal The setup stages of the product sink: the emitter, the product file and its S-basis contract.
 *
 * Two stages of kNetworkSetupStages (ApplicationNetworkSetup.cpp), in the order they run.  The contract carries the
 * settings a replay rebuilds its emitter from, but not every rule armed here: products/NetworkProductIO.hpp names those
 * that travel in no field, and a reader of a stream made under them needs its counters
 * (network.serialize_disc_counters).
 */

#include "network/driver/SetupStages.hpp"

#include "common/GnssIdentity.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/assembly/PhaseFamily.hpp"
#include "network/assembly/SignalRoster.hpp"   // signalRosterPhaseFamilies
#include "network/driver/SetupResult.hpp"
#include "network/solve/Sbasis.hpp"            // SbasisDeclaration
#include "products/BrdcRecordFeed.hpp"         // brdcFeedRuleName
#include "products/NetworkProductEmitter.hpp"
#include "products/NetworkProductIO.hpp"
#include "products/PhaseVisibleStepTest.hpp"   // kPhaseVisibleMinSats
#include "products/WanderTerm.hpp"             // kWanderWindowS, kWanderMinSteps

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <system_error>
#include <utility>

namespace GnssProcessor {

// The emitter's marks of the ring fix's families: the unsettled steps and the continuity guard.
static void armRingFixMarks(const NetworkSetupEnv& env, NetworkProductEmitter& emitter) {   // written
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();

    if (nc.ring_fix.enable && nc.ring_fix.unsettled_steps) {
        emitter.setUnsettledSteps(nc.ring_fix.pairs);
        std::string fams;
        for (const auto& f : nc.ring_fix.pairs) fams += (fams.empty() ? "" : ", ") + f;
        log->warn("Network (ring fix): UNSETTLED STEPS on {}: while a held family's two signals are not both flagged "
                  "settled, both step their phase counters at every emission, and once more when both become "
                  "flagged.", fams);
        // A deciding cascade's third signal is a held family of one: it steps until settled, then only by the other
        // rules (in the log mode it is never held, so it stays a signal of no held family).
        if (!nc.ring_fix.cascade.empty() && !nc.ring_fix.cascade_log) {
            emitter.setUnsettledThirdSignals(nc.ring_fix.cascade);
            std::string th;
            for (const auto& c : nc.ring_fix.cascade) th += (th.empty() ? "" : ", ") + c;
            log->warn("Network (ring fix): UNSETTLED STEPS OF THE CASCADES' THIRD SIGNALS ({}): each a family of one, "
                      "stepping while not flagged settled and once more when its flag rises.", th);
        }
        if (nc.ring_fix.unsettled_steps_unheld) {
            emitter.setUnsettledStepsUnheld(true);
            log->warn("Network (ring fix): UNSETTLED STEPS OF THE SIGNALS OF NO HELD FAMILY: a phase signal that belongs "
                      "to none of {} is never settled, so its phase counter steps at every emission.", fams);
        }
        if (nc.ring_fix.continuity_guard_cyc > 0.0) {
            emitter.setContinuityGuard(nc.ring_fix.continuity_guard_cyc, nc.ring_fix.continuity_guard_hold,
                                       nc.ring_fix.continuity_guard_min_run);
            log->warn("Network (ring fix): CONTINUITY GUARD on {}: a satellite whose level moves more than {:.3f} "
                      "narrow-lane cycle while both its flags stay up and neither counter steps (after {} emissions "
                      "of the run) has both flags lowered for {} emissions; the unsettled steps step its counters.",
                      fams, nc.ring_fix.continuity_guard_cyc, nc.ring_fix.continuity_guard_min_run,
                      nc.ring_fix.continuity_guard_hold);
        }
    }
}

// The owned correction store's emitter and its marks.
int networkSetupEmitter(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();

    // --- Owned product sink (closed-loop isolation) -------------------------
    // The clock-disc toggle makes the emitter maintain and stamp the per-satellite clock
    // discontinuity counter (A2).  The phase-bias disc threshold is the emitter's own
    // default constant, the single source of truth shared with the serialized contract's
    // disc_threshold_m (R9).  The staleness horizon (product-time seconds; 0 = off) turns
    // a key that returns after a longer gap into a first sighting, so no disc counter is
    // bumped against an hours-stale baseline (RTA-11).  Every construction parameter also
    // travels in the serialized contract (pending_contract below).
    setup.emitter.emplace(NetworkProductEmitter::kDefaultDiscThresholdM,
                          config_.networkEmitClockDisc(),
                          config_.networkEmitterStalenessHorizonS(),
                          config_.networkCodeBiasDiscJumpTest(),
                          config_.networkClockDiscOnSetChange(),
                          config_.networkDiscThresholdFracCycles(),
                          nc.disc_mark_scope == "channel",   // per-channel mark scope
                          config_.networkDiscPhaseVisible() ? kPhaseVisibleMinSats : 0);  // discpv=
    NetworkProductEmitter& emitter = *setup.emitter;
    emitter.setDatumMarkClockScope(nc.datum_change_mark_scope == "clock");   // dmscope=
    emitter.setCodeDiscSkipSetChange(config_.networkCodeDiscSkipSetChange());  // cbsetskip=
    if (nc.emit_wander_term) {
        emitter.armWanderTerm();
        log->warn("Network: WANDER TERM on the wire (network.emit_wander_term): each C record carries wnd=, the rms of "
                  "the satellite's 30 s level step (clock less the ionosphere-free combination of the phase biases of "
                  "GPS L1C/L2W, Galileo L1C or L1X with L5Q or L5X) over the trailing {:g} minutes, the "
                  "constellation's median taken out, from {} steps; computed after the emission, the solve unchanged.",
                  kWanderWindowS / 60.0, kWanderMinSteps);
        if (nc.product_output_path.empty())
            log->warn("Network: network.emit_wander_term is set but network.product_output_path is empty: the token "
                      "reaches only the in-process store.");
    }
    if (nc.emit_brdc_records) {
        if (!setup.brdc_apriori)
            log->warn("Network: network.emit_brdc_records is set, but the a priori is not the native broadcast clock "
                      "(network.apriori_source sp3_brdc_clock): there is no stamped record to write; the key is "
                      "inert.");
        else if (nc.product_output_path.empty())
            log->warn("Network: network.emit_brdc_records is set but network.product_output_path is empty: no "
                      "product file, no A record.");
        else
            log->warn("Network: STAMPED BROADCAST RECORDS on the wire (network.emit_brdc_records): each record a C "
                      "record is stamped with is written as an A record before the first epoch that stamps it, the "
                      "epoch's records again after each periodic contract re-broadcast (every {:g} s of product "
                      "time{}), and all of them at the first emitted epoch; the solve unchanged.",
                      config_.networkContractRebroadcastS(),
                      config_.networkContractRebroadcastS() > 0.0 ? "" : ": none, network.contract_rebroadcast_s is "
                                                                         "0, so a user joining late waits for the next "
                                                                         "new record");
    }
    if (!nc.disc_step_class_pairs.empty()) {
        emitter.setStepClassTest(nc.disc_step_class_pairs, nc.disc_step_class_tol_cyc);
        std::string fams;
        for (const auto& f : nc.disc_step_class_pairs) fams += (fams.empty() ? "" : ", ") + f;
        log->warn("Network: STEP-CLASS DECLARATION on {} (tolerance {:.3f} cycle): a whole or fraction "
                  "step of a family's level declares its signals on the phase channel in place of the "
                  "value test; quiet and ionosphere-like steps declare nothing; every satellite signal the "
                  "chain releases is declared at its release epoch.", fams,
                  nc.disc_step_class_tol_cyc);
    }
    // The phase-family members' declarations follow their identities' (network.phase_families).
    {
        std::map<std::pair<char, std::string>, std::string> members;
        for (const PhaseFamilyRow& r : signalRosterPhaseFamilies(config_)) {
            members[{rinexLetter(r.member.sys), r.member.obsCode(ObsType::Phase)}] = r.identity.obsCode(ObsType::Phase);
            // The codes-shared form: a member's code-bias record follows its identity's too.
            if (nc.phase_family_codes)
                members[{rinexLetter(r.member.sys), r.member.obsCode(ObsType::Code)}] = r.identity.obsCode(ObsType::Code);
        }
        if (!members.empty()) emitter.setPhaseFamilyMembers(std::move(members));
    }
    armRingFixMarks(env, emitter);
    return 0;
}

// The declared datum of the contract.
static void contractDatum(const NetworkSetupEnv& env, SbasisContract& pending_contract) {   // written
    const GnssConfig& config_ = env.config;
    const NetworkConfig& nc = env.config.getNetworkConfig();

    // Stamp the S-basis contract into a v2 header (B6).  The declaration semantics
    // are the A3-corrected per-constellation satellite-clock-pin basis.
    pending_contract.decl.reference_receiver_id = nc.clock_datum_station;
    pending_contract.decl.emit_code_bias        = config_.estimateNetworkSatCodeBias();
    // Self-describe the phase-bias gauge in the on-disk contract (T3b).  Under
    // phase_datum_eq34 the emitted bias references a single-receiver chain,
    // not a pivot receiver.  The per-solve declaration (networkClockDatumDeclaration in
    // network/solve/ClockDatum.cpp) makes the same choice, but it feeds only buildSharedDatum: the
    // serialized declaration is this one.  Without this branch the product would declare
    // amb_datum = 0 (PivotReceiverZeroAmbiguity), the legacy single-pivot datum it
    // does not use, and an eq34 wire would contradict itself by also carrying pdr=
    // (stamped only under eq34) among its trailing fields.  A consumer trusting field 5 would
    // build its between-satellite reference on the wrong frame; the enumerator
    // exists so that such a consumer can refuse on "amb_datum differs".  Older eq34
    // wires, written before the eq34 branch, carry that contradiction.  The branch
    // mirrors the isb_datum self-description that follows; with the knob off the
    // default stays (byte-identical).
    if (config_.networkPhaseDatumEq34())
        pending_contract.decl.amb_datum =
            SbasisDeclaration::AmbDatum::SingleReceiverChain;
    if (config_.networkClockDatumBroadcastAnchored()) {
        // Broadcast-anchored clock datum (brdc_rts): declare the per-satellite
        // broadcast-anchor basis and leave clock_pivot_sat empty (no pivot; a
        // config pin is ignored, warned at load).  The anchor sigma is part of
        // the realized gauge, so record it in the declaration.
        pending_contract.decl.isb_datum =
            SbasisDeclaration::IsbDatum::BroadcastAnchoredPerSatellite;
        pending_contract.decl.broadcast_anchor_sigma_m =
            config_.resolveNetworkAprioriClockAnchorSigmaM();
    } else if (config_.networkClockDatumSumToZero()) {
        // Anchor-free clock datum: declare the sum-to-zero basis and leave
        // clock_pivot_sat empty (there is no pivot; a config pin is ignored).
        // The getter is read directly: the run-loop copy
        // (ctx.knobs.clock_sum_to_zero) is built after setup.
        pending_contract.decl.isb_datum =
            SbasisDeclaration::IsbDatum::SumToZeroPerConstellation;
    } else if (!nc.clock_datum_satellite.empty()) {
        pending_contract.decl.clock_pivot_sat[
            constellationKey(systemOfSat(nc.clock_datum_satellite))]
            = nc.clock_datum_satellite;
    }
}

// Resolve the a-priori orbit/clock identity to the resolved SP3 and CLK file
// basenames (the baseline the emitted clock C0 is a delta against); the config
// intent alone is "CODFIN0000000" under auto-detect.  (P1-1)
static std::string contractAprioriId(const NetworkSetupEnv& env, const NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const bool brdc_rts = setup.brdc_rts;

    const auto& dl = config_.getDownloadConfig();
    std::string apriori_id =
        fmt::format("{}{}{:04d}{:03d}", dl.product_source, dl.product_type, dl.year, dl.doy);
    if (config_.networkAprioriBrdcClock()) {
        // The SP3 files in force, the navigation file and the rule
        // ("sp3+brdc:<SP3>|<nav>|ttom").  A consumer (and the replay driver) reads
        // this prefix as "the clock refers to the stamped broadcast ephemeris" and
        // refuses a CLK-bearing root under it.
        bool named_all = false;
        std::string sp3 = aprioriIdentityForWindow(
            config_.getProductPaths(), setup.window_t0_s, setup.window_t1_s, &named_all);
        // The helper names "<SP3>+<CLK>" with "?" for a kind that has no file; the
        // mode loads no CLK, so the CLK half ("+?") is dropped.
        if (sp3.size() >= 2 && sp3.compare(sp3.size() - 2, 2, "+?") == 0)
            sp3.resize(sp3.size() - 2);
        const std::string nav = config_.getNavigationPath().filename().string();
        apriori_id = std::string(kNbpAprioriPrefix) + (sp3.empty() ? std::string("?") : sp3)
                   + "|" + (nav.empty() ? std::string("?") : nav) + "|ttom";
    } else if (brdc_rts) {
        // The a-priori is broadcast ephemeris, so the identity is the nav-file
        // basename ("brdc:<file>").  Once an RTS-orbit source is attached (plan D9
        // seam / RTF-3), this becomes "brdc+rts:<mount>".
        const std::string nav = config_.getNavigationPath().filename().string();
        apriori_id = std::string(kBrdcAprioriPrefix) + (nav.empty() ? std::string("?") : nav);
    } else {
        // Name the files in force during the processing window.  The resolver merges
        // the previous, the observation and the next day's products, and the first
        // merged SP3 / CLK (getProductPath) is the previous day's, so naming it would
        // declare the previous day's products (DOY-128 on a DOY-129 wire).
        bool named_all = false;
        const std::string in_force = aprioriIdentityForWindow(
            config_.getProductPaths(), setup.window_t0_s, setup.window_t1_s, &named_all);
        if (!in_force.empty()) apriori_id = in_force;
        if (named_all)
            log->info("Network: a product file name does not carry an IGS "
                      "long-name span (or none meets the processing window), so the S "
                      "contract's a-priori identity names every merged file of that "
                      "kind: '{}'.", apriori_id);
    }
    return apriori_id;
}

// The emitter's settings, and the holds, a reader of the stream needs to know.
static void contractEmitterSettings(const NetworkSetupEnv& env, SbasisContract& pending_contract) {   // written
    const GnssConfig& config_ = env.config;
    const NetworkConfig& nc = env.config.getNetworkConfig();

    pending_contract.disc_threshold_m   = NetworkProductEmitter::kDefaultDiscThresholdM;  // same constant as the emitter above (R9)
    // The emitter's construction parameters (the disc threshold above, the
    // clock-disc channel flag, the RTA-11 staleness horizon, and the jump-test and
    // mark-scope options below) travel in the contract, so a replay rebuilds the emitter from the file alone.  Its
    // discontinuity counters are the producer's, byte for byte, unless an armed rule travels in no field (file banner)
    // or a mark is scoped to channels, which no R record names.  The horizon serializes as an optional
    // stale= field only when non-zero, so a run with it off writes a
    // byte-identical v2 header.
    pending_contract.emit_clock_disc    = config_.networkEmitClockDisc();
    pending_contract.staleness_horizon_s = config_.networkEmitterStalenessHorizonS();
    pending_contract.code_bias_jump_test = config_.networkCodeBiasDiscJumpTest();
    pending_contract.clock_disc_on_set_change = config_.networkClockDiscOnSetChange();
    pending_contract.disc_threshold_frac_cycles = config_.networkDiscThresholdFracCycles();  // per-λ jump gate, discfrac= (H3)
    pending_contract.disc_mark_scope_channel = (nc.disc_mark_scope == "channel");  // per-channel mark scope, discscope=
    pending_contract.datum_mark_clock_scope = (nc.datum_change_mark_scope == "clock");  // datum-change mark scope, dmscope=
    pending_contract.code_disc_skip_set_change = config_.networkCodeDiscSkipSetChange();  // code set-change term dropped, cbsetskip=
    pending_contract.disc_phase_visible_min_sats =          // phase-visible step test, discpv=
        config_.networkDiscPhaseVisible() ? kPhaseVisibleMinSats : 0;
    pending_contract.emit_pb_hold = nc.emit_pb_hold;  // the phase-bias hold reading rule, pbhold=
    pending_contract.emit_pb_hold_phase_clock =       // pbhold=2: the phase-visible clock is held
        nc.emit_pb_hold && nc.emit_pb_hold_phase_clock;
    pending_contract.emit_pb_hold_smoothed =          // pbhold=3: the smoothed hold
        nc.emit_pb_hold && nc.emit_pb_hold_smoothed;
}

// The conventions of the stream and the records it carries beyond the corrections.
static void contractStreamContents(const NetworkSetupEnv& env, const NetworkSetupResult& setup,
                                   SbasisContract& pending_contract) {   // written
    const GnssConfig& config_ = env.config;
    const NetworkConfig& nc = env.config.getNetworkConfig();

    // The wind-up mode this run applies (wumode=), so a replay or real-time
    // consumer on another mode is caught by checkContract instead of absorbing
    // the whole-cycle frame difference into its ambiguities.
    pending_contract.windup_mode = windUpModeOf(config_);
    // The azimuth at which this run reads the satellite PCV tables (satpcvaz=), so a consumer on the other reading is
    // caught by checkContract.
    pending_contract.sat_pcv_azimuth_from_y = satellitePcvAzimuthFromY(config_);
    // The product carries the network's slant ionosphere (liono=1, the K and L records).
    pending_contract.link_iono = nc.emit_link_iono;
    // The product carries the station wet delays (zwd=1, the K and W records) and the troposphere posture they
    // are residuals to (tropo=<a priori>/<mapping>/<gradients>, the labels of gnss_config.log).  The
    // gradients are the stations' own columns (network.estimate_tropo_gradients), not the single receiver's
    // key, which sets only the consumer's layout.
    pending_contract.zwd = nc.emit_zwd;
    // The product ends each emitted epoch with a Z record (zend=1).
    pending_contract.epoch_end = nc.emit_epoch_end;
    // The C records carry the satellites' wander term (wnd=1, the wnd= token).
    pending_contract.wander_term = nc.emit_wander_term;
    // The product carries the stamped broadcast records (brdcrec=1, the A records), only where there are
    // records to stamp (the native broadcast clock a priori).
    pending_contract.brdc_records = nc.emit_brdc_records && setup.brdc_apriori != nullptr;
    if (nc.emit_zwd)
        pending_contract.tropo = std::string(troposphereAprioriSourceLabel(config_.getTroposphereAprioriSource()))
                                 + "/" + troposphereMappingFunctionLabel(config_.getTroposphereMappingFunction())
                                 + "/" + (nc.estimate_tropo_gradients ? "on" : "off");
    // Advertise the combined-σ age-scaling coefficient on the S line only when the
    // combined-σ channel is on and a coefficient is set, so a run with the channel
    // off (or agek = 0) writes a byte-identical v2 header (no agek= token).
    // (M4, contract v2)
    if (config_.networkEmitCombinedSigma())
        pending_contract.age_scale_k = config_.networkCombinedSigmaAgek();
    // Advertise which statistic the H heartbeat's sigma0 carries, only when the
    // census feed is armed (otherwise no hsig= token, byte-identical).  The census
    // σ̂₀ is a different population from the within-epoch RAIM's, and a consumer
    // thresholding field 5 needs to know which one it reads.  (H-rider)
    if (config_.networkHSigma0PrefitCensus())
        pending_contract.h_sigma0_source = "pc";
}

// The deferred writer opens (and truncates) only at the first emit, so a run
// that emits no epochs would leave a previous run's complete product file at
// this path for a downstream consumer to replay unnoticed.  Remove any
// existing file now, as a truncate at startup would.  Its run count is read first: at a resume, the
// first emit numbers its run after the larger of it and the snapshot's (network.emit_generation_id).
static void removeStaleProductFile(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const std::filesystem::path& prod_path = setup.prod_path;

    if (config_.networkEmitGenerationId())
        setup.prior_product_run_count = NetworkProductReader::headRunCount(prod_path.string());
    std::error_code stale_ec;
    std::filesystem::remove(prod_path, stale_ec);
    if (stale_ec && std::filesystem::exists(prod_path))
        log->warn("Network: could not remove a stale product file at '{}' ({}) — "
                  "if this run emits no epochs, a downstream consumer would replay "
                  "the PREVIOUS run's products from that path.",
                  prod_path.string(), stale_ec.message());
}

// The product file and the S-basis contract its head states.
int networkSetupProductFile(const NetworkSetupEnv& env, NetworkSetupResult& setup) {
    const GnssConfig& config_ = env.config;
    const std::filesystem::path& log_dir_ = env.log_dir;
    const std::shared_ptr<spdlog::logger>& log = env.log;
    const NetworkConfig& nc = env.config.getNetworkConfig();
    const bool brdc_rts = setup.brdc_rts;

    // --- Optional on-disk product serialization -----------------------------
    // A reusable per-epoch dump of the emitted solution (the same pre-emit
    // NetworkSolutionEpoch the in-memory closed loop consumes, plus this epoch's
    // datum-change flag).  Consumer-side experiments, such as the consumer AR-frame
    // work, can replay the products without re-running the multi-station network:
    // NetworkProductReader::replay reproduces this store byte-for-byte; the discontinuity counters too when the file
    // carries them (network.serialize_disc_counters) or the replay can recompute them (file banner).
    auto& prod_path = setup.prod_path;
    // The writer is opened at the first emit, not here, so that the realized
    // per-constellation clock pivots (auto-picked, unknown until the first solve) are
    // stamped into the v2 header, not only the config intent.  pending_contract holds
    // everything known up front; the realized pivots merge in at the first emit, and
    // contract_pending gates that one-shot construction.  (B6, P1-1)
    auto& pending_contract = setup.pending_contract;
    auto& contract_pending = setup.contract_pending;
    if (!nc.product_output_path.empty()) {
        // A relative path lands under the network trace dir, alongside
        // network_solution.csv etc.; an absolute path is used verbatim.
        prod_path = nc.product_output_path;
        if (prod_path.is_relative()) prod_path = log_dir_ / prod_path;
        // The S-basis contract is part of the wire and is always stamped.  A replay of a
        // wire without it rebuilds the default emitter (no clock-discontinuity channel,
        // the flat default phase-bias threshold) and misses every declared clock
        // re-reference, so the declaration cannot depend on an output option.  The
        // records are the same byte for byte as a contract-less writer's; only the
        // header gains the S line.
        contractDatum(env, pending_contract);
        pending_contract.apriori_product_id = contractAprioriId(env, setup);
        // The Galileo message of a broadcast orbit and clock a priori, named on the S line when it is F/NAV
        // (galsrc=fnav) so the users set their ephemeris store the same way; absent otherwise (byte-identical).
        if (brdc_rts && config_.networkBrdcGalileoFnav()) pending_contract.galileo_source = "fnav";
        // The feed rule, named only when it is not the default (toc), so every other S line is unchanged: the
        // users of the product feed their stores at the transmission time (with their own lag, never the switch
        // delay) and follow the stamps.
        if (brdc_rts && config_.networkBrdcFeedTransmission()) {
            pending_contract.brdc_feed           = brdcFeedRuleName(BrdcFeedRule::Transmission);
            pending_contract.brdc_switch_delay_s = config_.networkBrdcSwitchDelayS();
        }
        // Contract identity fields, each serialized as an optional key=value S-line
        // field only when non-empty (RTA-12):
        //  - frame_id / coord_epoch are config declarations (network.frame_id /
        //    network.coord_epoch; the SIF-coordinate path defaults coord_epoch to
        //    the propagation date), with no auto-detection.
        //  - atx_id is the resolved antenna-calibration file this run loaded (the
        //    basename of the merged product path).  When no .atx resolved,
        //    getProductPath returns an empty path and the atx= field is absent; a
        //    consumer that pins expect_atx_id then flags "file '' vs expected ...".
        pending_contract.frame_id    = nc.frame_id;
        pending_contract.coord_epoch = nc.coord_epoch;
        pending_contract.atx_id      = config_.getProductPath("ATX").filename().string();
        //  - orbit_ref: in sp3 mode, SP3 orbits and ATX satellite PCO/PCV mean the
        //    emitted clock C0 is referred to the satellite centre of mass.  The value
        //    is hardcoded, in every a-priori mode, until an SSR orbit source
        //    (APC-referred, per the RTCM SSR convention) lands; then it becomes a
        //    variable of the orbit path selection.
        pending_contract.orbit_ref   = "CoM";
        contractEmitterSettings(env, pending_contract);
        contractStreamContents(env, setup, pending_contract);
        pending_contract.present            = true;
        contract_pending = true;
        removeStaleProductFile(env, setup);
        log->info("Network: will serialize per-epoch products with a v2 S-basis contract "
                  "(realized pivots stamped at first emit, wind-up mode '{}') to '{}'",
                  pending_contract.windup_mode, prod_path.string());
    }
    return 0;
}

}  // namespace GnssProcessor
