#pragma once
/**
 * @file NetworkProductIO.hpp
 * @brief On-disk (de)serialization of the PPP-RTK network joint solution.
 *
 * Sink A of the network product-emit path (@c NetworkProductEmitter) pushes each
 * epoch's estimated satellite-side solution into an in-memory
 * @c SsrCorrectionStore for the in-process closed-loop consumer.  This module
 * adds the persistent half: a writer that appends each @c NetworkSolutionEpoch
 * to a plain-text product file as the producer runs, and a reader that parses it
 * back, so consumer-side experiments (for example the consumer AR-frame work) can
 * replay the products without re-running the multi-station network.
 *
 * The file holds the pre-emit @c NetworkSolutionEpoch (estimable satellite clock
 * and code/phase bias) plus the per-epoch @c datum_changed flag, the one piece of
 * stream state the epoch struct does not carry (the driver sets it on a
 * clock-pivot handover).  By default the discontinuity counters are not
 * serialized: they are stream state owned by @c NetworkProductEmitter and are
 * recomputed deterministically on replay.  Feeding the parsed records back
 * through the same @c NetworkProductEmitter::emitToStore (via @c replay, which
 * also re-applies @c markDatumChange) therefore reproduces the producer's live
 * @c SsrCorrectionStore contents byte-for-byte, discontinuity counters included,
 * as long as the producer's emitter applied only the rules of the eight replay
 * parameters of the S line (the unsettled steps of the ring fix, the step-class
 * declaration, the phase-family member copy, the continuity guard and the chain's
 * release marks are set at the producer's setup and travel in no S token).
 * With @c network.serialize_disc_counters on (RTA-4), the post-emit counter values
 * are also written as optional trailing fields, so a late-joining or tail reader,
 * and a reader of a producer with those rules, takes them from the file; @c replay
 * emits each epoch once, runs its own rules, takes the file values before the
 * records are pushed and reports every value that differed.
 *
 * File format (line-based, '#' comments, comma-separated; one epoch is an @c E
 * line followed by its per-satellite @c C / @c B / @c P records):
 * @code
 *   # gnss_network_product v1
 *   E,<week>,<tow>,<iod_ssr>,<provider_id>,<solution_id>,<datum_changed 0|1>
 *   C,<sat>,<clock_c0_m>                              # satellite clock (has_clock)
 *   B,<sat>,<signal>,<code_bias_m>                    # satellite code bias
 *   P,<sat>,<signal>,<bias_m>,<signal_integer 0|1>,<wide_lane_integer>
 * @endcode
 * Optional records and fields (each present only when its producer toggle is on,
 * so a run with the toggles off writes the base format verbatim):
 * @code
 *   G,<week>,<tow>                          # RT0-4 wall-clock time of generation
 *   I,<generation_id>                       # RTA-3 solution-generation id (after E/G)
 *   E,...,<datum_changed>[,<datum_consts>]  # A2: field 8, the constellation letters whose
 *                                           #   datum re-referenced; a field holding '='
 *                                           #   there is a key=value token, not the set
 *     [,solve=<week>:<tow>]                 #   the epoch of the network solve the B, P and U records
 *                                           #   belong to, when it is not the line's own (the C records
 *                                           #   always are of the line's own; network.fast_engine.slow_product)
 *   R,<sat>[,<sat>...]                      # B1 per-satellite discontinuity bump; a field
 *                                           #   holding '=' is a key=value token, not a sat
 *   U,<sat>,<clock_ura_m>                   # B1 per-satellite URA (1-sigma, m)
 *   C,<sat>,<c0>[,<c1>][,<clock_disc>]      # RTA-4: with counters on, c1 is always
 *     [,iode=<n>][,oiod=<n>]                #   written (0 when absent) so the clock
 *     [,oepoch=<week>:<tow>]                #   disc counter sits at fixed field 5.
 *                                           #   RTF-2: the iode=/oiod=/
 *                                           #   oepoch= key=value tokens carry the
 *                                           #   brdc_rts broadcast-IODE anchor and RTS
 *                                           #   orbit echo (all absent in sp3 mode;
 *                                           #   a field containing '=' ends the
 *                                           #   positional c1/clock_disc parse)
 *   B,<sat>,<signal>,<bias>[,<code_disc>]   # RTA-4 code disc counter (field 5)
 *     [,isc=obs][,lvl=<m>]                  #   isc=obs: an observed inter-signal
 *                                           #   correction; lvl=: declared follow step
 *   P,<sat>,<sig>,<b>,<si>,<wl>[,<ph_disc>] # RTA-4 phase disc counter (field 7)
 *     [,sigma=<m>][,sigc=<m>]               # B1b phase-bias σ (sigma=) and M4 combined
 *                                           #   phase-correction σ (sigc=; clock+phasebias)
 *     [,gen=<n>]                            #   hold generation (network.emit_pb_hold)
 *   C,...[,lvl=<m>]                         # declared clock-level step of the satellite
 *   C,...[,sigcc=<m>][,rho=<val>]           # M4 per-sat combined code-correction σ
 *                                           #   (sigcc=) and code/phase correlation (rho=)
 *   S,...[,gid=<id>][,stale=<sec>]          # RTA-3/RTA-11 trailing key=value fields;
 *     [,run=<n>,runt=<week>/<tow>]          #   the producer run within the generation
 *                                           #   and its first emitted epoch (with gid=)
 *     [,frame=<id>][,cepoch=<epoch>]        #   RTA-12 contract identity fields
 *     [,agek=<val>]                         #   M4 combined-σ age-scaling coefficient
 *     [,atx=<file>][,oref=<CoM|APC>]        #   (each absent when empty);
 *     [,wumode=<mode>]                      #   wind-up mode the producer ran:
 *                                           #   off | fractional | accumulated
 *                                           #   (a wire without it is undeclared)
 *     [,satpcvaz=y]                         #   the satellite PCV tables were read at the
 *                                           #   azimuth from the body Y axis toward X;
 *                                           #   absent = the mirror image, from X toward Y
 *     [,galsrc=<source>]                    #   Galileo message of a broadcast a priori
 *                                           #   (brdc: wire): fnav; absent = every record
 *     [,brdcfeed=<rule>,brdcswitch=<s>]     #   feed rule of a brdc: wire's records:
 *                                           #   transmission, with the network's switch
 *                                           #   delay; absent = by toc
 *     [,cbpin=<const>:<s1>-<s2>...]         #   §1.5 code-bias IF pin pair per
 *                                           #   constellation (the pair the OSB
 *                                           #   stream is internally consistent in)
 *     [,gfpin=<const>:<s1>-<s2>...]         #   Odijk rd 3b: the geometry-free datum
 *                                           #   pair, present only in the slant
 *                                           #   posture (the retired
 *                                           #   network.code_bias_gf_datum; read,
 *                                           #   no longer written by the producer).
 *                                           #   When present, the pinned pair's
 *                                           #   B records are the datum (0) and the
 *                                           #   GF lump lives in the ionosphere
 *     [,sat_gf_datum=<mode>]                #   RF-0d: the value that datum was
 *                                           #   pinned at, zero | broadcast_tgd.
 *                                           #   A separate token from gfpin=; the
 *                                           #   two frames differ by c*T_GD on
 *                                           #   every code bias and by the opposite
 *                                           #   shift in the ionosphere.
 *                                           #   Repeated S lines mid-file are RTA-5
 *                                           #   contract re-broadcasts (positional)
 *     [,stale=<s>][,cbjump=1][,clkset=1]    #   the replay-emitter parameters with the
 *     [,discfrac=<c>][,discpv=<n>]          #   threshold of field 9 and the clock flag
 *     [,discscope=channel]                  #   of field 10 (eight in all)
 *     [,pdr=<rx>][,hsig=<src>]              #   phase-datum receiver; sigma source
 *     [,pbhold=<1|2|3>]                     #   the phase-bias hold: 1 plain, 2 the
 *                                           #   phase-visible clock, 3 smoothed
 *     [,liono=1][,zwd=1]                    #   the regional records: K and L (NIW),
 *     [,tropo=<apriori>/<mapping>/<grad>]   #   K and W and their posture (RGW)
 *     [,zend=1]                             #   the Z record (RGW version 2)
 *     [,wnd=1]                              #   the C records' wnd= token (the wander term)
 *     [,brdcrec=1]                          #   the A records (the stamped broadcast records)
 *   A,<sat>,<iode>,<iodc>,<health>,<src>,   # a broadcast record the C records stamp, before
 *     <toe>,<toc>,<ttom>,<sqrt_a>,<e>,<i0>, #   the epoch whose C records first stamp it and
 *     <idot>,<omega0>,<omega_dot>,<omega>,  #   again after each periodic re-broadcast; times
 *     <m0>,<delta_n>,<crs>,<crc>,<cus>,     #   as <week>:<tow> on the record's own scale
 *     <cuc>,<cis>,<cic>,<af0>,<af1>,<af2>,  #   (ttom "-" when absent); every number exact
 *     <tgd0>,<tgd1>,<fit>                   #   (network.emit_brdc_records)
 *   K,<station>,<x>,<y>,<z>                 # a station, first emitted epoch only
 *   L,<station>,<sat>,<elev>,<iono>,<int>   # a link's slant ionosphere (NIW)
 *   W,<station>,<zwd_m>,<std_m>             # a station's wet delay (RGW)
 *   Z,<week>,<tow>                          # the end of an emitted epoch (RGW v2)
 *   N,<const>,<band_digit>[,ph=<sig>...]    # declared signal roster; a contiguous N
 *     [,co=<sig>...][,comp=<sig>...]        #   block replaces the previous declaration
 *     [,dph=<sig>][,dco=<sig>]
 *   H,<week>,<tow>,<status>,<sigma0>,       # RTA-10 epoch-status heartbeat
 *     <n_sats_published>,<withheld>         #   (network.emit_epoch_status_record)
 * @endcode
 * The @c H heartbeat (RTA-10) is positional, like the S contract line.  It is
 * written immediately before the epoch block it describes (status @c ok /
 * @c partial), or stands alone with no E line for a fully withheld epoch (status
 * @c withheld_sigma0 / @c withheld_gate).  @c withheld is "*" for a fully withheld
 * epoch, "-" on a clean emit, and otherwise the semicolon-joined constellation
 * letters.  @c sigma0 is the global within-epoch σ̂0 ("%.4f"; 0 when unavailable).
 * Like S, H never feeds @c replay: the same file without its H lines reconstructs
 * a byte-identical store.  Format-version note: a pre-RTA-10 reader treats @c H as
 * an unknown tag; it still parses every epoch correctly but sets its sticky
 * @c ok / @c healthy() to false.  Arm @c network.emit_epoch_status_record only when
 * the consumers reading the file are current.  The '#' header legend is
 * grammar-complete (Handoff-§7 schema fix): one line per record tag, declaring
 * every optional positional field and key=value token the writer can emit, shared
 * verbatim by v1 and v2 headers.  A wire-format extension must extend the legend;
 * the test @c HeaderLegendDeclaresEveryEmittedField enforces this.
 * Floating-point fields are written with the shortest round-trippable decimal
 * (fmt's default formatting), so a parse recovers the exact @c double.  A
 * satellite with no @c C line round-trips to @c has_clock=false; a satellite with
 * no records at all is dropped (it would push nothing through @c emitToStore, so
 * the store result is identical).
 */

#include "products/BroadcastEphemerisTypes.hpp" // BroadcastEphemeris (the A records)
#include "products/NetworkProductEmitter.hpp"   // NetworkSolutionEpoch, NetworkProductEmitter
#include "products/SsrCorrectionStore.hpp"      // SsrCorrectionStore, NetworkProducerStatus (RTA-10)
#include "products/SignalDeclaration.hpp"       // NetworkSignalDeclaration
#include "network/solve/Sbasis.hpp"             // SbasisDeclaration (B6 contract)

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace GnssProcessor {

class GnssConfig;   // forward declaration: windUpModeOf takes a const reference

/// Wind-up modes an S line declares with its @c wumode= token (see
/// @c SbasisContract::windup_mode).  The three are different phase frames: the
/// carrier-phase wind-up correction is absent, applied as the wrapped
/// fractional-cycle angle of each epoch, or applied as an angle unwrapped across
/// epochs.  They differ by whole cycles per satellite and signal, which a float
/// ambiguity absorbs without any residual trace.
inline constexpr const char* kWindUpModeOff         = "off";
inline constexpr const char* kWindUpModeFractional  = "fractional";   ///< Wind-up applied as the wrapped fractional-cycle angle of each epoch.
inline constexpr const char* kWindUpModeAccumulated = "accumulated";  ///< Wind-up applied as an angle unwrapped across epochs.

/**
 * @brief The wind-up mode a run's configuration applies.
 *
 * The single owner of the rule that maps configuration to the declared mode:
 * @c off when @c model_corrections.enable_phase_windup is false, otherwise
 * @c accumulated when @c estimation.accumulate_phase_windup is true and
 * @c fractional when it is not.  The producer stamps it into the S line, and a
 * replay or real-time consumer pins its own expectation to it.
 *
 * @param config Run configuration (the producer's, or the consumer's own).
 * @return One of @ref GnssProcessor::kWindUpModeOff "kWindUpModeOff", @ref GnssProcessor::kWindUpModeFractional "kWindUpModeFractional",
 *         @ref GnssProcessor::kWindUpModeAccumulated "kWindUpModeAccumulated".
 */
std::string windUpModeOf(const GnssConfig& config);

/**
 * @brief Whether a run reads the satellite PCV tables at the azimuth the ANTEX format defines, from the body Y axis
 *        toward X.
 *
 * The single owner of the rule that maps configuration to the reading a product declares: true when
 * @c model_corrections.enable_satellite_pcv and @c model_corrections.satellite_pcv_azimuth_from_y are both true.  The
 * producer stamps it into the S line, and a replay or real-time consumer pins its own expectation to it.
 *
 * @param config Run configuration (the producer's, or the consumer's own).
 * @return False for the mirror image, from X toward Y, and for a run that applies no satellite PCV.
 */
bool satellitePcvAzimuthFromY(const GnssConfig& config);

/// S-basis contract stamped into a v2 product header (the "S" line), so a consumer
/// can check compatibility before claiming integer recovery (B6).  Holds the S-basis
/// convention (@ref SbasisDeclaration), the identity of the a-priori orbit/clock
/// product the emitted clock C0 is a delta against, and the phase-bias
/// discontinuity threshold the emitter used.  @c present is true only when a v2
/// header carried it (a v1 file or a run with the contract off leaves it default).
struct SbasisContract {
    SbasisDeclaration decl;                   ///< The realized S-basis convention.
    std::string       apriori_product_id;     ///< A-priori orbit/clock product identity, e.g. "CODFIN2024129".
    /// Phase-bias discontinuity threshold the emitter used.  The default is the
    /// emitter's own single constant (R9); @c makeReplayEmitter applies it to a v1
    /// file with no S line, so it must track the live emitter default.
    double            disc_threshold_m{NetworkProductEmitter::kDefaultDiscThresholdM};
    /// Per-λ fractional-cycle discontinuity threshold
    /// (@c network.disc_threshold_frac_cycles; H3).  When > 0, the emitter's phase
    /// (and opt-in code) jump test uses @c frac·λ(sat,signal) instead of the flat
    /// @c disc_threshold_m.  Sixth replay-emitter construction parameter.
    /// Serialized as an optional trailing @c discfrac= S-line field only when > 0,
    /// so a flat-metre producer writes the S line byte-for-byte as before.
    double            disc_threshold_frac_cycles{0.0};
    /// Whether a per-satellite discontinuity mark bumped only the generations of the
    /// channels the marking site reported, rather than the satellite's clock,
    /// code-bias and phase-bias generations together (@c network.disc_mark_scope).
    /// Seventh replay-emitter construction parameter.  Serialized as an
    /// optional trailing @c discscope=channel S-line field only when armed, so a
    /// producer without it writes the S line byte-for-byte.
    /// The @c R record carries satellite ids and no channel set, so a replay
    /// re-marks with the full satellite scope whatever this field says;
    /// @c checkContract compares it so the divergence is reported.
    bool              disc_mark_scope_channel{false};
    /// Whether a datum change stepped only the clock counters of its constellation, after
    /// the emitter's per-satellite purity check (@c network.datum_change_mark_scope
    /// "clock", card DHH).  A replay-emitter rule (@c setDatumMarkClockScope), serialized
    /// as an optional trailing @c dmscope=clock S-line field only when armed, so a producer
    /// without it writes the S line byte-for-byte.  The @c R record carries no channel set,
    /// so a replay without serialized counters re-marks an R satellite on every channel.
    bool              datum_mark_clock_scope{false};
    /// Whether a code channel's satellite set change was left out of the code-counter rule
    /// (@c network.code_disc_skip_set_change, time-linked code datum only).  A replay-emitter
    /// rule (@c setCodeDiscSkipSetChange), serialized as an optional trailing @c cbsetskip=1
    /// S-line field only when armed, so a producer without it writes the S line byte-for-byte.
    bool              code_disc_skip_set_change{false};
    /// The phase-visible step test (@c network.disc_phase_visible): when > 0, a phase
    /// step is declared on what a user of between-satellite differences sees, the
    /// change of a key's clock less phase bias less the median of that change over the
    /// satellites of its constellation and signal, and the value is the median's
    /// minimum voter count (products/PhaseVisibleStepTest.hpp).  The declaration
    /// assumes a user that differences between satellites the stream corrects: a move
    /// common to every satellite of a signal is not declared, so a user that pairs a
    /// corrected satellite with one the stream does not correct carries it undeclared.
    /// Eighth replay-emitter construction parameter.  Serialized as an optional trailing
    /// @c discpv=\<n\> S-line field only when > 0, so a producer without it writes the
    /// S line byte-for-byte.  0 = the legacy test on the phase bias alone.
    int               disc_phase_visible_min_sats{0};
    /// Whether the producer held each (satellite, signal) emitted phase bias at the
    /// first value of its generation (@c network.emit_pb_hold).  Not a
    /// replay-emitter parameter but a reading rule for the whole phase-bias channel:
    /// when held, a @c P record's @c bias_m is a generation constant rather than a
    /// per-epoch estimate, each record carries a @c gen= token, and a @c phase_disc
    /// bump without a @c gen= change carries no value step, so a consumer re-floats
    /// on @c gen= and ignores the counter.  Serialized as an optional trailing
    /// @c pbhold=1 S-line field only when armed, so a producer without it writes the
    /// S line byte-for-byte.  @c checkContract compares it in both directions, since
    /// a @c gen= payload under a @c pbhold=0 contract (or the reverse) means the
    /// file's contract and records disagree.
    bool              emit_pb_hold{false};
    /// Whether the hold keeps the phase-visible clock instead of the phase bias
    /// (@c network.emit_pb_hold_phase_clock): within a generation a held
    /// @c bias_m moves with the satellite's common-removed clock, so @c clock - bias is
    /// the generation constant and a clock move reaches the code side only.  Serialized
    /// as @c pbhold=2 in place of @c pbhold=1 (a reader that tests @c pbhold != 0 still
    /// reads a hold); @c checkContract compares it.  Never true without
    /// @c emit_pb_hold.
    bool              emit_pb_hold_phase_clock{false};
    /// Whether the hold is the smoothed member (@c network.emit_pb_hold_smoothed):
    /// a held @c bias_m follows the phase-clock transfer minus the clock clone's
    /// passed motion within a generation.  Serialized as @c pbhold=3; @c checkContract compares it.  Never true
    /// without @c emit_pb_hold.
    bool              emit_pb_hold_smoothed{false};
    /// Whether the producer's emitter maintained the per-satellite clock
    /// discontinuity counter (A2).  Second replay-emitter construction parameter;
    /// with the others in this struct it determines the @c NetworkProductEmitter
    /// construction, so a consumer can replay the file with byte-identical
    /// discontinuity counters and no out-of-band knowledge of the producer's config
    /// (see @c makeReplayEmitter).
    bool              emit_clock_disc{false};
    /// The emitter's staleness horizon (s, product time; 0 = off; RTA-11).  Third
    /// replay-emitter construction parameter (see @c makeReplayEmitter).
    /// Serialized as an optional trailing @c stale= field on the S line only when
    /// positive, so a run with it off writes the pre-RTA-11 v2 header byte-for-byte.
    double            staleness_horizon_s{0.0};
    /// Age-scaling coefficient the consumer uses to inflate the combined-correction
    /// variance as σc²·(1 + agek·Δt_age²) (Δt_age = correction content age, s),
    /// replacing the ad-hoc URA staleness ramp for network-corrected rows (M4,
    /// contract v2).  From the producer's @c network.combined_sigma_agek.  Serialized
    /// as an optional trailing @c agek= S-line field only when non-zero, so a
    /// producer that does not declare it writes a byte-identical S line.  A quality
    /// hint, not a replay-emitter parameter: @c makeReplayEmitter ignores it and
    /// @c checkContract does not compare it.
    double            age_scale_k{0.0};
    /// Whether the producer's emitter ran the opt-in code-bias magnitude jump test
    /// (@c network.code_bias_disc_jump_test).  Fourth replay-emitter construction
    /// parameter.  Serialized as an optional trailing @c cbjump=1 field only when
    /// true (byte-identical when off).  @c checkContract compares it.
    bool              code_bias_jump_test{false};
    /// Whether the producer's emitter bumped clock disc counters on a constellation
    /// clock-set change (@c network.clock_disc_on_set_change, the sum-to-zero
    /// datum-move signal).  Fifth replay-emitter construction parameter.  Serialized
    /// as an optional trailing @c clkset=1 field only when true (byte-identical when
    /// off).  @c checkContract compares it.
    bool              clock_disc_on_set_change{false};
    /// Which statistic the H heartbeat's sigma0 field carries (H-rider, edge-queue
    /// §1.6 item 3a).  Empty = the RTA-10 default (the within-epoch RAIM's σ̂₀, 0
    /// when that tier did not run); "pc" = the always-on prefit census's pooled
    /// robust σ̂₀ (@c network.h_sigma0_prefit_census), a pre-solve statistic with the
    /// station common mode removed.  The two are different populations, so the wire
    /// declares which one it carries.  Serialized as an optional trailing @c hsig=
    /// field only when non-empty (byte-identical when off).  An interpretation hint,
    /// not a replay-emitter parameter: @c makeReplayEmitter ignores it and
    /// @c checkContract does not compare it.
    std::string       h_sigma0_source;
    /// The producer's solution-generation id (0 = not stamped; RTA-3).  Serialized
    /// as an optional trailing @c gid= field on the S line only when non-zero, so a
    /// run with it off writes a byte-identical v2 header.  Lets a late joiner recover
    /// the generation from the contract line alone (re-broadcast mid-file, RTA-5).
    uint32_t          generation_id{0};
    /// The producer run that wrote the line, counted within the run's history (@c network.emit_generation_id): 1 at
    /// a cold start, and at a resume the larger of the snapshot's count and the count in the product file the start
    /// replaces, plus 1 (@ref NetworkProductReader::nextRunCount).  Serialized as an optional trailing @c run= field
    /// only when non-zero (the id unarmed writes none), so a run without it writes the S line byte-for-byte.  The
    /// generation id is a datum lineage (a warm resume keeps it); this count tells a reader that a new producer run
    /// began within it.  Not a replay-emitter parameter, and @c checkContract does not compare it.
    uint32_t          run_count{0};
    /// The data epoch of the run's first emitted epoch, "<week>/<tow>" with the tow in whole seconds, written beside
    /// @ref run_count as the trailing @c runt= field (the data epoch, not the wall time: a replay writes the same
    /// line).  The separator is '/', not ':' (see @ref tropo).  Empty when @ref run_count is 0.
    std::string       run_start;
    /// The S line as read, without its line end (the parser fills it; the writer ignores it).  A running check that
    /// compares two S lines token by token (products/ContractRunningCheck.hpp) reads it, so that a field a later
    /// producer adds is compared without a reader change.
    std::string       s_line;
    // --- RTA-12 contract identity fields --------------------------------------
    // Each serializes as an optional trailing key=value S-line field only when
    // non-empty (the gid=/stale= pattern), so a producer that declares none of
    // them writes a byte-identical S line.  checkContract compares each one only
    // when the consumer expectation declares it non-empty (the
    // apriori_product_id semantics).
    /// Reference frame the fixed station coordinates are expressed in, e.g.
    /// "IGS20" (config declaration @c network.frame_id; @c frame= field).
    std::string       frame_id;
    /// Epoch the station coordinates are valid at: a decimal year ("2024.5") or
    /// an ISO date ("2024-07-01").  From @c network.coord_epoch, or defaulted to
    /// the SIF propagation date under @c network.use_sif_coordinates
    /// (@c cepoch= field).
    std::string       coord_epoch;
    /// Basename of the antenna-calibration (ATX) file the producer run loaded,
    /// e.g. "igs20.atx"; empty when unresolvable (@c atx= field).
    std::string       atx_id;
    /// Orbit reference point of the a-priori orbit/clock products: "CoM"
    /// (center of mass; the SP3+ATX convention) or "APC" (antenna phase center;
    /// SSR orbit streams).  @c oref= field.
    std::string       orbit_ref;
    /// Code-bias IF pin pair per constellation: the signal pair the emitted OSB
    /// stream is internally consistent in, keyed by constellation letter with value
    /// "<s1>-<s2>" (e.g. "G" → "C1C-C2L", the pair @c selectIfPinPair realized).
    /// See §1.5 of the day-129 frame-guards report.  The producer's code-bias datum
    /// pins IF(s1,s2) per satellite plus sum-to-zero per (constellation, signal)
    /// channel; IF combinations outside the pinned pair follow data-determined
    /// directions and carry the full frame wander.  A consumer should form its IF
    /// within one frame.  The measured ranking is pinned pair < convention pair <
    /// mixed pair (one signal in, one out); the mixed pair is worst because the
    /// consumer's receiver code-bias state must absorb a between-channel
    /// differential against the moving satellite OSBs.  Serialized as repeated
    /// trailing @c cbpin=\<const\>:\<s1\>-\<s2\> S-line fields only when non-empty
    /// (byte-identical otherwise).  An interpretation hint, not a replay-emitter
    /// parameter: @c makeReplayEmitter ignores it and @c checkContract compares it
    /// only for constellations the consumer declares (the @c clock_pivot_sat
    /// semantics).
    std::map<std::string, std::string> cb_pin_pair;
    /// Per-constellation geometry-free datum pair (the retired
    /// @c network.code_bias_gf_datum, Odijk rd 3b).  Present only in a product whose
    /// producer folded a GF row per satellite in addition to the IF pin (the "slant
    /// posture": free per-LOS ionosphere, no SH field, no GIM).  The producer no longer
    /// builds that row and leaves the field empty; the writer, the parser and
    /// @c checkContract keep it for products written before the retirement.  The value
    /// is @c "<s1>-<s2>", the same pair as @ref cb_pin_pair (the GF row was built on
    /// the IF pin's @c sig1/@c sig2), or the per-channel-family form
    /// (@c "C1C-C5Q+C1X-C5X", see @c docs/record/SPEC_family_gf_datum.md), which the parser
    /// accepts as a value extension rather than a new token.
    ///
    /// Why the pair is on the wire: under the GF datum, IF+GF together span the
    /// pinned pair's whole 2-D subspace, so those two channels' B records are
    /// identically the datum (0) rather than estimates, only j >= 3 carries content,
    /// and each satellite's geometry-free bias has moved into the slant ionosphere
    /// (Odijk Table 8).  That is a different estimable function from the
    /// single-layer posture on a byte-identical record layout.  A consumer or
    /// truth-grader that applies the single-layer S-transform to a GF product gets
    /// wrong results without any error, and no other field on the S line
    /// distinguishes the two (@c cb_datum is a single-valued enum).  The ionosphere
    /// half of that pair is not serialized anywhere: the consumer estimates its own,
    /// which this token tells it to do.
    ///
    /// Serialized as repeated trailing @c gfpin=\<const\>:\<s1\>-\<s2\> S-line fields only
    /// when non-empty (byte-identical otherwise).  An interpretation hint, not a
    /// replay-emitter parameter: @c makeReplayEmitter ignores it (the datum does not
    /// change how emitted values reconstruct into the store) and @c checkContract
    /// compares it only for constellations the consumer declares (the
    /// @c clock_pivot_sat / @ref cb_pin_pair semantics).
    std::map<std::string, std::string> gf_pin_pair;
    /// The value the hard per-satellite geometry-free datum was pinned at:
    /// `"zero"` or `"broadcast_tgd"`; empty when the producer folded no such datum
    /// (`network.sat_gf_datum`, RF-0d).
    ///
    /// A separate field, not an overload of @ref gf_pin_pair.  That token's payload
    /// is its presence ("the geometry-free direction is a datum, not an estimate")
    /// and it carries a signal pair; this one states what the datum was pinned at.
    /// The two modes differ by `c*T_GD` on every emitted code bias of the satellite,
    /// with the opposite shift in the emitted ionosphere (Odijk Table 8: the pinned
    /// lump moves there).  Carrying a mode in `gfpin=`'s value grammar would give one
    /// token two unrelated meanings and break the existing parser's `<const>:<pair>`
    /// contract; a consumer that does not know `sat_gf_datum=` skips it as an
    /// unknown field, as the grammar intends.
    ///
    /// Serialized as a single trailing @c sat_gf_datum=\<mode\> S-line field only when
    /// non-empty, so a producer without it writes the pre-RF-0d S line byte for byte.
    /// An interpretation hint, not a replay-emitter parameter: @c makeReplayEmitter
    /// ignores it (the datum does not change how emitted values reconstruct into the
    /// store) and @c checkContract does not compare it (a consumer estimating its
    /// own ionosphere is consistent under either mode; the absolute interpretation
    /// of the pair differs, which matters to a grader and to anyone combining this
    /// product with an external DCB).
    std::string       sat_gf_datum;
    /// The wind-up mode the producer ran: @ref kWindUpModeOff,
    /// @ref kWindUpModeFractional or @ref kWindUpModeAccumulated; empty when the
    /// wire does not declare it (a product written before the S line carried it).
    ///
    /// @c windup_yaw_model_id (S line field 3) names the wind-up construction; this
    /// field names the mode that construction was applied in.  The two are
    /// independent: a producer and a consumer on the same construction but on
    /// different modes disagree about the phase frame by whole cycles per satellite
    /// and signal.  A float ambiguity absorbs that difference, so no residual
    /// shows it and only the contract can.
    ///
    /// Serialized as a trailing @c wumode=\<mode\> S-line field only when non-empty.
    /// The producer always sets it, so every product it writes declares the mode;
    /// a contract built by hand and left empty writes the S line without the
    /// token.  A reader that predates the token skips it as an unknown field.
    /// Stored verbatim, so a mode a later build adds survives a round trip.
    /// @c checkContract compares it only when both the file and the consumer
    /// expectation declare it: an undeclared wire cannot be verified and is not
    /// refused, so a product written before the declaration keeps replaying.
    /// Not a replay-emitter parameter: @c makeReplayEmitter ignores it.
    std::string       windup_mode;
    /// The producer read the satellite PCV tables at the azimuth the ANTEX format defines, from the body Y axis toward
    /// X (@ref satellitePcvAzimuthFromY); false for the mirror image, from X toward Y.  The satellite clocks and phase
    /// biases of the product hold that reading, and a consumer on the other one models the same signal differently by
    /// up to centimeters in the ionosphere-free phase, most of which its ambiguities, clocks and phase-noise states
    /// absorb.  Serialized as a trailing @c satpcvaz=y S-line field only when true, so a product of the mirror image
    /// writes the S line as before the token.  A file without the token is of the mirror image, so @c checkContract
    /// compares it in both directions.  Not a replay-emitter parameter: @c makeReplayEmitter ignores it.
    bool              sat_pcv_azimuth_from_y{false};
    /// The Galileo navigation message of a broadcast orbit and clock a priori (S line "brdc:<nav>"):
    /// "fnav" when the network's ephemeris store accepted the F/NAV records only (@c network.brdc_galileo_source),
    /// empty otherwise (every record, the later of one toc kept).  Serialized as a trailing @c galsrc=\<source\>
    /// S-line field only when non-empty, so a product without it writes the S line as before.  A user of the wire
    /// sets its ephemeris store to the named source and refuses a source it does not know; a reader that predates
    /// the token skips it.  Not a replay-emitter parameter.
    std::string       galileo_source;
    /// The rule by which the network of a broadcast orbit and clock a priori fed its ephemeris store
    /// (@c network.brdc_feed): "transmission" when each record entered at its transmission time plus the switch delay,
    /// empty when by toc (the default).  Serialized with @ref brdc_switch_delay_s as trailing
    /// @c brdcfeed=\<rule\>,brdcswitch=\<s\> S-line fields only when non-empty, so a product without it writes the
    /// S line as before.  A user of the wire then feeds its store at the transmission time (plus its own lag only) and
    /// refuses a rule it does not know; a reader that predates the tokens skips them.  Not a replay-emitter parameter.
    std::string       brdc_feed;
    /// The network's switch delay in seconds (@c network.brdc_switch_delay_s), written with @ref brdc_feed.
    double            brdc_switch_delay_s{0.0};
    /// The product carries the network's slant ionosphere: the stations' @c K records and each emitted epoch's
    /// @c L records (@c network.emit_link_iono, card NIW).  Serialized as a trailing @c liono=1 S-line field, and
    /// the legend declares @c K and @c L, only when armed, so a producer without it writes the header
    /// byte-for-byte.  A declaration, not a replay-emitter parameter: @c makeReplayEmitter and @c checkContract
    /// ignore it.
    bool              link_iono{false};
    /// The product carries the stations' wet delays: the stations' @c K records and each emitted epoch's @c W
    /// records (@c network.emit_zwd, card RGW).  Serialized as a trailing @c zwd=1 S-line field, and the legend
    /// declares @c K and @c W, only when armed.  A declaration, not a replay-emitter parameter: @c makeReplayEmitter
    /// and @c checkContract ignore it.
    bool              zwd{false};
    /// The troposphere posture the producer's wet delays belong to, "<a priori>/<mapping>/<gradients>" with the
    /// labels its @c gnss_config.log prints (e.g. "gpt3/nmf/off"; card RGW); the gradients are the stations' own
    /// columns (network.estimate_tropo_gradients).  A user's seed reading the @c W records refuses another a priori
    /// model or mapping function and states a gradient difference, as the file source does.  Serialized as a trailing
    /// @c tropo= S-line field when non-empty; the producer sets it with @c zwd.  The separator is '/', not ':': a
    /// reader of a build before the token sends any S field holding ':' to @c decl.clock_pivot_sat.  Stored verbatim.
    std::string       tropo;
    /// The product ends each emitted epoch with a @c Z record and repeats the stations' @c K records after each
    /// periodic re-broadcast (@c network.emit_epoch_end, card RGW version 2).  Serialized as a trailing @c zend=1
    /// S-line field, and the legend declares @c Z, only when armed.  A declaration, not a replay-emitter parameter:
    /// @c makeReplayEmitter and @c checkContract ignore it.
    bool              epoch_end{false};
    /// The product's C records carry the satellites' wander term, the @c wnd= token
    /// (@c network.emit_wander_term; products/WanderTerm.hpp).  Serialized as a trailing @c wnd=1 S-line field, and
    /// the legend declares the C token, only when armed.  A declaration, not a replay-emitter parameter: a record's
    /// token reaches the store whether or not the S line declares it; the user reads the declaration only to state
    /// at its start that its carry's term (@c network.closed_loop.carry.wander_term) has no token to read.
    bool              wander_term{false};
    /// The product carries the broadcast records its C records are stamped with, the @c A records
    /// (@c network.emit_brdc_records): each record before the first epoch whose C records stamp it, every record in
    /// force again after each periodic re-broadcast, and every record in force at the first emitted epoch of a
    /// producer's run.  Serialized as a trailing @c brdcrec=1 S-line field, and the legend declares @c A, only when
    /// armed.  A declaration, not a replay-emitter parameter: the live user of a "sp3+brdc:" wire runs only on a wire
    /// that declares it (its store then holds the network's records, not the receiver's).
    bool              brdc_records{false};
    bool              present{false};         ///< True when parsed from (or written to) a v2 header.
};

/// One station of the link-ionosphere records (the @c K record, @c network.emit_link_iono, card NIW).
struct NetworkProductSite {
    std::string           name;     ///< Station name, as the network writes it (nine characters).
    std::array<double, 3> ecef{};   ///< ECEF position (m), written at the rounding of network_stations.csv (4 decimals).
};

/// One (station, satellite) link's slant ionosphere at an epoch (the @c L record, @c network.emit_link_iono, card
/// NIW).  The numbers are written at the rounding of network_ionosphere.csv, so a reader of either holds the same
/// doubles.
struct NetworkProductLinkIono {
    std::string station;              ///< Station name.
    std::string sat;                  ///< Satellite identifier ("G05").
    double      elevation_deg{0.0};   ///< Elevation of the satellite at the station (degrees, 2 decimals).
    double      iono_m{0.0};          ///< Absolute slant delay on GPS L1, x_lin + x_r (m, 6 decimals; the trace's @c iono_total_m).
    bool        integer{false};       ///< The network holds the link's integers at this epoch (ring fix held or decided, or two chain-pinned bands).
};

/// One station's zenith wet delay at an epoch (the @c W record, @c network.emit_zwd, card RGW).  The numbers are
/// written as @c network_zwd.csv writes them, so a reader of either holds the same doubles.
struct NetworkProductZwd {
    std::string station;       ///< Station name.
    double      zwd_m{0.0};    ///< The station's zenith wet delay (m, 6 decimals; the trace's @c zwd_m).
    double      std_m{0.0};    ///< Its datum-conditioned formal sigma (m, @c {:.6e}; the trace's @c std_m).
};

/// One serialized network-product record: the epoch's solution plus the
/// driver-side @c datum_changed flag (a clock-pivot handover this epoch), which
/// @c NetworkProductReader::replay turns back into a forced discontinuity bump.
struct NetworkProductRecord {
    NetworkSolutionEpoch epoch;                 ///< The estimable satellite-side solution.
    bool                 datum_changed{false};  ///< Clock-pivot / S-basis re-declaration this epoch.
    /// Constellations whose clock datum re-referenced this epoch (A2 per-
    /// constellation scoping).  Serialized as E-line field 8 only when non-empty;
    /// an empty set (old-format files, or a run with per-constellation scoping off)
    /// makes @c replay force a global bump, as before A2.
    std::set<char>       datum_consts;
    /// Satellites the B1 retro-bump flagged for a per-satellite discontinuity this
    /// epoch (a post-emit QC tier caught contamination the previous epoch).
    /// Serialized as a separate @c R record (comma-separated sat ids) only when
    /// non-empty, so a run with the retro-bump off writes the pre-B1 format
    /// verbatim; @c replay turns it back into @c markSatDiscontinuity.
    std::set<std::string> retro_sats;
    /// Discontinuity-counter values parsed from the optional trailing fields
    /// (C field 5 / B field 5 / P field 7; present only when the producer ran with
    /// @c network.serialize_disc_counters, RTA-4).  They are the post-emit counters
    /// of this epoch, identical to what the producer's @c emitToStore pushed into its
    /// live store.  @c replay emits the epoch once with them: the replay emitter runs
    /// its own rules, then takes these values before the records are pushed, and
    /// reports each value that differed.  Empty maps for old files and runs with the
    /// toggle off.
    using SerializedDiscCounters = FiledDiscCounters;
    SerializedDiscCounters serialized_disc;   ///< Counters this epoch's C / B / P records carried; all three maps empty when the file has none.
    /// The S-contract state as of this epoch (RTA-5): set (present=true) when an
    /// S line immediately preceded this epoch's E line (the deferred v2 header S
    /// counts for the first epoch; a mid-file re-broadcast counts for the epoch it
    /// precedes).  A consumer that declares an expectation should run
    /// @c checkContract on every present refresh, not once at end of file.  S
    /// lines never feed @c replay, so replay determinism is unaffected.
    SbasisContract contract_refresh;
    /// This epoch's status heartbeat (RTA-10): set when an H line with matching
    /// week/tow immediately preceded this epoch's E line (the producer writes the
    /// emitted epoch's H right before its block).  A standalone H (fully withheld
    /// epoch) attaches to no record; it surfaces through
    /// @c NetworkProductTail::lastStatus instead.  H lines never feed @c replay.
    std::optional<NetworkProducerStatus> epoch_status;
    /// The producer's declared signal roster as of this epoch:
    /// set when an @c N declaration block immediately preceded this epoch's E
    /// line.  A declaration replaces the previous one wholesale, so the record
    /// carries the whole roster, not a delta.  @c replay pushes it into the consumer
    /// store, where it is the only information that lets a freshness flip
    /// distinguish "the network carries no family for this signal" from "the record
    /// is stale".  Absent on wires written before the signal declaration existed.
    std::optional<NetworkSignalDeclaration> declaration_refresh;
    /// The stations of the link-ionosphere records (@c K records in this epoch's block; card NIW): written once,
    /// in the first emitted epoch's block.  Empty on every other epoch and on a product without them.
    std::vector<NetworkProductSite>     link_sites;
    /// This epoch's slant ionosphere per link (@c L records in this epoch's block; card NIW).  Empty on a product
    /// without them.  Never fed to @c replay: the consumer's ionosphere reads them (@c realtime/NetworkRegionalWire).
    std::vector<NetworkProductLinkIono> link_iono;
    /// This epoch's station wet delays (@c W records in this epoch's block; card RGW).  Empty on a product without
    /// them.  Never fed to @c replay: the user's wet-delay seed reads them (@c realtime/NetworkRegionalWire).
    std::vector<NetworkProductZwd>      zwd;
    /// The broadcast records written before this epoch's block (@c A records; @c network.emit_brdc_records), in file
    /// order.  Empty on a product without them and on most epochs of one with them.  Never fed to @c replay: the user
    /// of a "sp3+brdc:" wire inserts them into its ephemeris store at the record's handover.
    std::vector<BroadcastEphemeris>     brdc_records;
};

/**
 * @class NetworkProductWriter
 * @brief Appends @c NetworkSolutionEpoch records to a product file.
 *
 * Opens the file (truncating) and writes the format header on construction, then
 * appends one block per @c write call.  The stream is flushed/closed when the
 * writer is destroyed.  Check @c good() after construction; a failed open leaves
 * the writer inert (every @c write is a no-op) so the producer can degrade
 * gracefully rather than abort.
 */
class NetworkProductWriter {
public:
    /// @brief Open @p path for writing (truncate) and emit the v1 format header.
    ///
    /// @param path Output product file.  Missing parent directories are created.  A failed
    ///        open leaves the writer inert (see @ref good).
    explicit NetworkProductWriter(const std::string& path);

    /// @brief Open @p path and emit a v2 header carrying @p contract (S-basis declaration,
    /// a-priori product identity, disc threshold) before any epoch (B6).  The
    /// per-epoch E/C/B/P records are unchanged; only the header differs from v1.
    ///
    /// @param path     Output product file.  Missing parent directories are created.  A failed
    ///        open leaves the writer inert (see @ref good).
    /// @param contract S-basis contract written as the header's S line; read during
    ///        construction only, not retained.
    NetworkProductWriter(const std::string& path, const SbasisContract& contract);

    /// @brief True iff the output stream is open and healthy.
    /// @return True while writes will reach the file; false after a failed open or stream error.
    bool good() const { return static_cast<bool>(out_); }

    /// @brief Write one legend comment line ("# " + @p text): a declaration the header's fixed legend cannot carry,
    /// such as the phase-family members' records (network.phase_families).  Readers skip '#' lines.
    /// @param text The line's text, without the leading "# " and the newline.
    void writeNote(const std::string& text) {
        if (out_) out_ << "# " << text << '\n';
    }

    /// @brief Path the writer was constructed with (for diagnostics).
    /// @return The output path exactly as passed to the constructor.
    const std::string& path() const { return path_; }

    /// @brief Append one epoch.  @p datum_changed records a clock-pivot handover this
    /// epoch so a replay can reproduce the forced discontinuity bump.
    /// @p datum_consts (A2) is the set of constellations whose clock datum
    /// re-referenced; it is appended as E-line field 8 only when non-empty, so a
    /// run with per-constellation scoping off writes the pre-A2 format verbatim.
    /// @p retro_sats (B1) is the set of satellites the retro-bump flagged this
    /// epoch; it is written as a separate @c R record only when non-empty, so a run
    /// with the retro-bump off writes the pre-B1 format verbatim.
    /// @p disc_source (RTA-4, @c network.serialize_disc_counters): when non-null,
    /// each C/B/P record gains an optional trailing field carrying the current
    /// (post-emit) discontinuity counter queried from this emitter.  The caller
    /// must pass the emitter whose @c emitToStore just processed @p sol, so the
    /// serialized values are identical to what the store received for this epoch.
    /// On the C line the optional C1 drift field is then always written (0 when
    /// absent) so the clock counter sits at a fixed position.  nullptr (default)
    /// writes the pre-RTA-4 field counts verbatim.
    /// No-op if the stream is not @c good().
    ///
    /// @param sol           The epoch to write (E line plus its per-satellite records).
    /// @param datum_changed True when the driver declared a clock-pivot handover this epoch
    ///        (E-line field 7).
    /// @param datum_consts  RINEX constellation letters whose clock datum re-referenced
    ///        (E-line field 8); empty omits the field.
    /// @param retro_sats    Satellite ids flagged by the retro-bump this epoch (R record);
    ///        empty omits the record.
    /// @param disc_source   Emitter to query for the post-emit discontinuity counters, or
    ///        nullptr (default) to write none.  Not retained.
    /// @param filed         Counters to write in place of an emitter's, for an epoch made from another product's record (a key
    ///        absent writes 0); read only without @p disc_source.  Not retained.
    void write(const NetworkSolutionEpoch& sol, bool datum_changed = false,
               const std::set<char>& datum_consts = {},
               const std::set<std::string>& retro_sats = {},
               const NetworkProductEmitter* disc_source = nullptr,
               const FiledDiscCounters* filed = nullptr);


    /// @brief Append a current machine-parseable "S" contract line mid-file (the periodic /
    /// datum-change contract re-broadcast, RTA-5).  Same grammar as the header S line,
    /// including the optional @c gid= / @c stale= trailing fields.  The caller writes
    /// it before the epoch block it describes, so a positional reader updates its
    /// contract state for the epochs that follow.  No-op if the stream is not
    /// @c good().
    ///
    /// @param contract The contract to broadcast; serialized immediately, not retained.
    void writeContract(const SbasisContract& contract);

    /// @brief Append one positional epoch-status heartbeat line (RTA-10;
    /// @c H,week,tow,status,sigma0,n_sats_published,withheld, see the file banner).
    /// The producer driver writes it before the epoch block on an emit (as for the S
    /// line) and standalone at the gate / σ̂0 withhold sites, which otherwise emit
    /// nothing, so a live tail can distinguish "withheld" from "producer died".  An
    /// empty @p status.withheld is written as "-".  The caller owns the per-epoch
    /// flush (@c network.product_flush_per_epoch), as for epoch blocks.  No-op if
    /// the stream is not @c good().
    ///
    /// @param status The heartbeat to write: content epoch, disposition, global sigma0,
    ///        number of satellites published and the withheld-constellation text.
    void writeEpochStatus(const NetworkProducerStatus& status);

    /// @brief Append the producer's declared signal roster as a contiguous block of @c N
    /// records (see @c products/SignalDeclaration.hpp for the
    /// grammar).  The caller writes it before the epoch block it describes, as for
    /// the S line, and only when the declaration changed, so an unarmed producer
    /// writes nothing and the wire is byte-identical.  The serializer skips a row
    /// with nothing to declare, so a declaration whose rows are all empty writes no
    /// lines.  No-op if the stream is not @c good().
    ///
    /// @param decl The declaration; @c present false writes nothing.
    /// @return The number of records written.
    std::size_t writeSignalDeclaration(const NetworkSignalDeclaration& decl);

    /// @brief Append the network's slant ionosphere of the epoch just written (card NIW,
    /// @c network.emit_link_iono): one @c K record per station of @p sites (written by the producer in the first
    /// emitted epoch's block only), then one @c L record per link of @p links.  The caller writes them after the
    /// epoch's @c write, so they belong to that epoch's block.  Numbers at the rounding of the traces the user's
    /// file source reads: positions 4 decimals (network_stations.csv), elevation 2 and slant 6 decimals
    /// (network_ionosphere.csv).  No-op if the stream is not @c good().
    ///
    /// @param sites  Stations to declare (empty after the first epoch).
    /// @param links  The epoch's links, in the order the trace writes them.
    void writeLinkIono(const std::vector<NetworkProductSite>& sites, const std::vector<NetworkProductLinkIono>& links);

    /// @brief Append the stations' wet delays of the epoch just written (card RGW, @c network.emit_zwd): one @c W
    /// record per row of @p rows, after the epoch's @c K and @c L records.  Numbers as @c network_zwd.csv writes
    /// them (@c zwd_m 6 decimals, @c std_m @c {:.6e}).  No-op if the stream is not @c good().
    ///
    /// @param rows  The epoch's rows, in the order the trace writes them.
    void writeZwd(const std::vector<NetworkProductZwd>& rows);

    /// @brief End the epoch just written (card RGW version 2, @c network.emit_epoch_end): one @c Z record with the
    /// epoch's week and time of week, after its last record, so a live tail completes the epoch without waiting for
    /// the next one.  No-op if the stream is not @c good().
    ///
    /// @param week  The epoch's GPS week.
    /// @param tow   The epoch's time of week (s), written as the @c E line writes it.
    void writeEpochEnd(int week, double tow);

    /// @brief Append one broadcast record the next epoch's C records stamp (@c network.emit_brdc_records): an @c A
    /// line (@ref brdcRecordToWire).  The caller writes the records before the epoch block they precede, after its
    /// @c H line, so a reader attaches them to that epoch (@c NetworkProductRecord::brdc_records).  No-op if the
    /// stream is not @c good().
    ///
    /// @param eph The record (GPS, Galileo, BeiDou or QZSS; the Keplerian fields).
    /// @return The number of bytes written, the newline included (0 when the stream is not good).
    std::size_t writeBrdcRecord(const BroadcastEphemeris& eph);

    /// @brief Flush the output stream to disk (RTA-6).  The producer driver calls this once
    /// per epoch under @c network.product_flush_per_epoch so a live tail consumer
    /// (@ref NetworkProductTail) sees each epoch block as soon as it is written
    /// rather than at ofstream-buffer boundaries (without it, an epoch block larger
    /// than the stream buffer reaches disk in arbitrary partial chunks, and a smaller
    /// one possibly minutes late).  Flushing changes no bytes (the file is identical
    /// with or without it), but a live tail needs it for bounded product latency.
    /// No-op if the stream is not @c good().
    void flush() { if (out_) out_.flush(); }

private:
    /// Emit the format banner + legend; when @p contract is non-null, a v2 banner
    /// plus the machine-parseable "S" contract line (B6).  Called by both ctors.
    void writeHeader_(const SbasisContract* contract);

    /// Serialize one "S" contract line (shared by the v2 header and the RTA-5
    /// mid-file re-broadcast so the two grammars cannot diverge).
    void writeSLine_(const SbasisContract& contract);

    std::string   path_;
    std::ofstream out_;
};

/**
 * @class NetworkProductReader
 * @brief Parses a product file and replays it into an @c SsrCorrectionStore.
 */
class NetworkProductReader {
public:
    /**
     * @brief Parse every epoch from @p path.
     * @param path Product file written by @c NetworkProductWriter.
     * @param ok   Optional out-flag: set false on an open failure or any
     *             malformed line (parsing continues past a bad line), true
     *             otherwise.
     * @return Records in file order (epoch order).  Empty if the file cannot be
     *         opened.
     */
    static std::vector<NetworkProductRecord> read(const std::string& path,
                                                  bool* ok = nullptr);

    /// @brief Overload that also returns the parsed S-basis contract (the v2 "S" header
    /// line; B6).  @p contract_out->present is false for a v1 file or an absent "S"
    /// line (backward-compatible: @p ok stays true and replay is unaffected).
    ///
    /// @p statuses_out, when non-null, is filled with every H heartbeat in file
    /// order (H-rider, edge-queue §1.6 item 3b).  This includes the standalone H
    /// lines of fully withheld epochs, which complete no product record and so
    /// appear neither in the returned records nor in the per-record
    /// @c epoch_status field.  This is the batch-read analogue of
    /// @c NetworkProductTail::lastStatus (the live surface).  H still never feeds
    /// @c replay; the caller decides what to do with the statuses (the
    /// consumer-replay driver forwards them to
    /// @c SsrCorrectionStore::setProducerStatus, mirroring the RT service loop).
    ///
    /// @param path         Product file written by @c NetworkProductWriter.
    /// @param[out] contract_out Receives the parsed S contract; reset to a default contract
    ///        (present false) before parsing.  May be null when the contract is not wanted.
    /// @param[out] ok      Set false on an open failure or any malformed line (parsing
    ///        continues past a bad line), true otherwise.  May be null.
    /// @param[out] statuses_out Receives every H heartbeat in file order, cleared first.
    ///        Null (default) skips status collection.
    /// @return Records in file order (epoch order).  Empty if the file cannot be opened.
    static std::vector<NetworkProductRecord> read(const std::string& path,
                                                  SbasisContract* contract_out,
                                                  bool* ok,
                                                  std::vector<NetworkProducerStatus>* statuses_out = nullptr);

    /// @brief Cross-check a file's S-basis contract against the consumer's @p expected
    /// convention (B6).  Returns true if compatible; on any mismatch returns false
    /// and (if @p mismatches non-null) appends a human-readable line per differing
    /// field.  The caller decides whether a mismatch is a warning or a hard error.
    ///
    /// All eight replay-emitter construction parameters are compared
    /// (@c disc_threshold_m, @c emit_clock_disc, @c staleness_horizon_s,
    /// @c code_bias_jump_test, @c clock_disc_on_set_change,
    /// @c disc_threshold_frac_cycles, @c disc_mark_scope_channel,
    /// @c disc_phase_visible_min_sats), as are the
    /// phase-bias hold flags, the wind-up mode and the azimuth of the satellite PCV
    /// tables.  The wind-up mode is compared
    /// only when both sides declare it (see @c SbasisContract::windup_mode); a
    /// file that does not is accepted, since its mode cannot be verified.
    ///
    /// @param file       Contract parsed from the product file (see @c read).  A contract
    ///        with @c present false is itself reported as a mismatch.
    /// @param expected   The consumer's expected convention.
    /// @param[out] mismatches Optional: one human-readable line is appended per differing
    ///        field.  Null (default) collects nothing.
    /// @return true when every compared field agrees; false on any mismatch.
    static bool checkContract(const SbasisContract& file, const SbasisContract& expected,
                              std::vector<std::string>* mismatches = nullptr);

    /// @brief The producer run (@c run=) of the first S line of a product file, read from its head only: every S
    /// line of one file belongs to the run that opened it (the writer truncates on open), so the first one says it.
    /// Read by a producer at setup, before it removes the stale file, so that its own count follows the file's.
    ///
    /// @param path The product file.
    /// @return The count, or 0 when the file is absent, holds no S line in its first 1 MiB, or its S line has none.
    static uint32_t headRunCount(const std::string& path);

    /// @brief The run count a producer start writes on its S line (@c run=; @c network.emit_generation_id).
    ///
    /// A start without a counted snapshot (a cold start, or a resume of a snapshot written without the id) is run 1
    /// of its generation, whatever the replaced file says.  A resume takes the larger of the snapshot's count and
    /// the replaced file's, plus 1: two starts from one snapshot (a supervisor stepping back to an older snapshot)
    /// still put a new count on the wire, because the second one reads the first one's count from the file.
    ///
    /// @param snapshot_run      The resumed snapshot's count (0: no snapshot, or one without a RUN record).
    /// @param replaced_file_run The count on the first S line of the product file the start replaces
    ///                          (@ref headRunCount; 0: none).
    /// @return The count, at least 1.
    static uint32_t nextRunCount(uint32_t snapshot_run, uint32_t replaced_file_run);

    /// @brief Replace every ',' with ';' so an arbitrary string is safe to write into a
    /// single CSV field of @c network_contract_check.csv (L14).  Defensive: the
    /// current checkContract mismatch strings are comma-free, but this keeps the
    /// check output robust to future message edits.
    ///
    /// @param s Any text, for example one mismatch line from @ref checkContract.
    /// @return A copy of @p s with each comma replaced by a semicolon.
    static std::string csvSanitize(const std::string& s);

    /// @brief Construct an emitter configured as the producer that wrote @p contract, from
    /// the eight replay-emitter construction parameters the contract carries
    /// (@c disc_threshold_m, @c emit_clock_disc, @c staleness_horizon_s,
    /// @c code_bias_jump_test, @c clock_disc_on_set_change,
    /// @c disc_threshold_frac_cycles, @c disc_mark_scope_channel,
    /// @c disc_phase_visible_min_sats), so a replay reproduces every discontinuity
    /// counter, the clock channel included, byte-for-byte with no out-of-band
    /// knowledge of the producer's config.  A v1 file (@c contract.present false)
    /// yields the default emitter, reproducing the pre-B6 replay behavior.  Feed the
    /// same instance to every @c replay call of one file (the emitter carries the
    /// cross-epoch counter state).
    ///
    /// @param contract The S contract parsed from the file (see @c read).
    /// @return A fresh emitter with empty stream state, returned by value.
    static NetworkProductEmitter makeReplayEmitter(const SbasisContract& contract);

    /**
     * @brief Whether a consumer may replay a wire that carries this contract
     *
     * The S contract line is part of every wire written since the line became mandatory: it carries
     * the replay emitter's construction (@ref makeReplayEmitter), the
     * clock-discontinuity channel included.  A wire without it replays with the
     * default emitter, and no clock re-reference the producer declared reaches the
     * replay.  Such a wire (written when the line was optional) is
     * refused unless the consumer requests it through
     * @c network.replay_allow_undeclared_wire, the switch for grading a legacy leg
     * deliberately.
     *
     * @param file             The contract parsed from the wire (present or not).
     * @param allow_undeclared The consumer's @c network.replay_allow_undeclared_wire.
     * @param why              Optional out: empty for a declared wire; otherwise the
     *                         reason, naming the cause and (when refused) the two fixes.
     * @return true when the wire carries a contract, or when it does not and
     *         @p allow_undeclared is set; false otherwise.
     */
    static bool admitsWire(const SbasisContract& file, bool allow_undeclared,
                           std::string* why = nullptr);

    /**
     * @brief Replay one record into @p store via @p emitter, reproducing the live
     *        producer path: a @c markDatumChange (when @c rec.datum_changed) then
     *        @c emitToStore.  The consumer interleaves this with its own per-epoch
     *        processing as @c runNetwork does live, so the store always reflects the
     *        just-replayed epoch.
     *
     * @param rec     One parsed epoch record (see @c read).
     * @param[in,out] store   Destination store; receives the epoch's declared signal roster
     *                (when the record carries one) and the emitted SSR records.
     * @param[in,out] emitter Replay emitter carrying the cross-epoch discontinuity state.  Pass
     *                the same instance for every record of one file, in file order.
     */
    static void replay(const NetworkProductRecord& rec,
                       SsrCorrectionStore& store,
                       NetworkProductEmitter& emitter);
};

/**
 * @class NetworkProductTail
 * @brief Incremental ("tail -f") reader for a growing network product file (RTA-6).
 *
 * A standalone real-time consumer follows the producer's product file while the
 * producer is still appending to it.  Each @ref poll consumes the complete new
 * lines that have appeared since the last poll and returns the newly completed
 * epochs, each exactly once; @ref pollInto also replays every completed epoch into
 * a caller-supplied @c SsrCorrectionStore through the @c NetworkProductReader::replay
 * path the batch reader uses (one shared code path, including the RTA-4
 * serialized-counter adoption), driven by a replay emitter the tail owns, which
 * carries the cross-epoch counter state.
 *
 * Design decisions:
 *  - **Complete lines only.**  Bytes up to the last newline are parsed; a
 *    partial trailing line is buffered until its newline arrives, so a poll
 *    that races the producer's write cannot mis-parse a half-written line.
 *  - **Epoch completion = next E/H line.**  The wire format has no per-epoch
 *    terminator, so an epoch block is known complete only when the next epoch's
 *    E line (or a preceding RTA-10 H heartbeat, which always begins a new epoch
 *    unit) arrives.  A live consumer therefore sees each epoch when the producer
 *    flushes the following one: one product interval of latency.  Emitting at
 *    end-of-data instead would corrupt any epoch whose block straddles an
 *    ofstream buffer flush.  The producer must run
 *    @c network.product_flush_per_epoch for this latency to be bounded at all.
 *  - **Mid-file join** (@p start_at_end, or a consumer restart against a large
 *    file): (i) the contract is picked up from the next S line, so arm
 *    @c network.contract_rebroadcast_s on the producer, or a late joiner has no
 *    contract until the producer restarts; (ii) discontinuity-counter values are
 *    adopted from the wire when present (@c network.serialize_disc_counters)
 *    through replay's adoption path instead of a replay from the start; (iii) the
 *    RTA-3 generation id surfaces per epoch (@c NetworkSolutionEpoch::generation_id)
 *    and on the contract (@c SbasisContract::generation_id).
 *  - **Truncation / rotation.**  A file-size shrink means the producer
 *    restarted (the writer truncates on open): the tail warns, reopens from the
 *    start and resets its parse/emitter state.  A rewrite to the same or a
 *    larger size cannot be told apart from growth (a plain path has no inode
 *    identity); the tail resyncs at the next complete line and recovers its
 *    contract at the next S line.
 *
 * The owned replay emitter is constructed via
 * @c NetworkProductReader::makeReplayEmitter when the first S contract is seen,
 * provided no epoch has been replayed yet (the normal from-the-start case).  A
 * mid-file joiner that replays epochs before its first S line keeps the
 * default-constructed emitter and relies on RTA-4 counter adoption.
 */
class NetworkProductTail {
public:
    /**
     * @brief Attach to @p path.  The file need not exist yet; polls return
     *        nothing until it appears.
     * @param path         Product file being appended to by the producer.
     * @param start_at_end Join at the current end of file (mid-file join)
     *                     instead of parsing from the beginning.  Default false:
     *                     a consumer start replays the whole file so far, which
     *                     reconstructs every discontinuity counter exactly even
     *                     without RTA-4 serialized values.
     */
    explicit NetworkProductTail(const std::string& path, bool start_at_end = false);
    /** @brief Destroy the tail; no file handle is held between polls, so nothing is left open. */
    ~NetworkProductTail();
    /** @brief Deleted: the tail owns file-follow and parse state and is not copyable. */
    NetworkProductTail(const NetworkProductTail&)            = delete;
    /**
     * @brief Deleted: the tail owns file-follow and parse state and is not copy-assignable.
     * @return Not applicable (the operation does not exist).
     */
    NetworkProductTail& operator=(const NetworkProductTail&) = delete;

    /// @brief Path the tail was constructed with (for diagnostics).
    /// @return The followed product file path exactly as passed to the constructor.
    const std::string& path() const;

    /// @brief Current S-basis contract state: the v2 header S line or the most recent
    /// RTA-5 re-broadcast consumed so far.  @c present is false until any S line
    /// has been seen (v1 files, or a mid-file join before the next re-broadcast).
    ///
    /// @return Reference to the tail's own contract; valid until the next @ref poll or
    ///         @ref pollInto, which may update it.
    const SbasisContract& contract() const;

    /// @brief The most recent epoch-status heartbeat (H record, RTA-10) consumed so far,
    /// or @c std::nullopt if none (pre-RTA-10 files, heartbeat off, or a mid-file
    /// join before the next H).  Updates on every consumed H line, including the
    /// standalone heartbeat of a fully withheld epoch, which completes no product
    /// record, so a live consumer can read the producer's last status and its time
    /// whether or not products flowed.  Reset by a rotation reopen.
    ///
    /// @return A copy of the latest heartbeat, or @c std::nullopt when none has been consumed.
    std::optional<NetworkProducerStatus> lastStatus() const;

    /// @brief Keep every heartbeat (H record) consumed from now on, for @ref takeStatuses.  A live user's handover
    /// needs each one in file order (the withheld epochs); @ref lastStatus keeps only the latest, and one poll of a
    /// file written ahead of the user reads many.  Call before the first poll; kept across a rotation reopen.
    void keepStatuses();

    /// @brief The heartbeats consumed since the last call, in file order (empty unless @ref keepStatuses was called).
    ///
    /// @return The heartbeats, which leave the tail.
    std::vector<NetworkProducerStatus> takeStatuses();

    /// @brief True while every consumed line has parsed cleanly (the incremental
    /// equivalent of @c NetworkProductReader::read's @c ok flag; sticky, reset
    /// on a rotation reopen).  A mid-file join's first torn line does not count:
    /// it is discarded before parsing.
    ///
    /// @return false once any consumed line was malformed, until a rotation reopen.
    bool healthy() const;

    /// @brief Number of epochs replayed into a store via @ref pollInto since
    /// construction or the last rotation reopen.
    ///
    /// @return Count of records replayed; @ref poll alone does not advance it.
    std::size_t epochsDelivered() const;

    /**
     * @brief Parse-only poll: consume newly appended complete lines and return
     *        the epochs completed since the last poll (each exactly once, in
     *        file order).  Does not touch any store or the owned emitter.
     * @return The newly completed records; empty when nothing new completed, when the file
     *         does not exist yet, or when it has not grown.
     */
    std::vector<NetworkProductRecord> poll();

    /**
     * @brief Poll and replay each newly completed epoch into @p store via the
     *        owned replay emitter (@c NetworkProductReader::replay, shared
     *        logic, RTA-4 counter adoption included).
     * @param[in,out] store Consumer store that receives each replayed epoch; also receives the
     *                combined-sigma age coefficient once a contract has been seen.
     * @return The completed records, so the caller can inspect per-epoch
     *         metadata (contract refreshes, generation id) without re-parsing.
     */
    std::vector<NetworkProductRecord> pollInto(SsrCorrectionStore& store);

private:
    struct Impl;                    ///< Parse/file state (defined in the .cpp).
    std::unique_ptr<Impl> impl_;
};

/**
 * @brief The a-priori orbit/clock identity of the S contract, naming the SP3 and CLK
 *        files in force during the run's processing window.
 *
 * The path resolver merges the previous, the observation and the next day's products,
 * so the first SP3 in the merged list is the previous day's file and cannot serve as
 * the identity.  A product whose IGS long name carries its span
 * (@c _YYYYDDDHHMM_NNU_, U in M/H/D/W/Y, the start on the GPS time scale) is in force
 * when that half-open span meets the half-open window [@p t0_gps_s, @p t1_gps_s).  The
 * identity lists the SP3 files in force, then the CLK files in force, each in resolver
 * order, joined with '+' (one day: "<sp3>+<clk>", the pre-OWD shape).  When a name of a
 * kind does not parse, or no file of a kind meets the window, every merged file of that
 * kind is named instead and @p named_all is set.  An absent kind reads '?'.
 *
 * @param product_paths The resolved product paths (@c GnssConfig::getProductPaths()).
 * @param t0_gps_s      Window start, continuous GPS seconds.
 * @param t1_gps_s      Window end (exclusive), continuous GPS seconds.
 * @param named_all     Optional out: true when a kind fell back to all its files.
 * @return The identity, or an empty string when there is no SP3 and no CLK file (the
 *         caller keeps its configuration-intent identity).
 */
std::string aprioriIdentityForWindow(const std::vector<std::filesystem::path>& product_paths,
                                     double t0_gps_s, double t1_gps_s,
                                     bool* named_all = nullptr);

/// Prefix of the S line's a priori identity under the native broadcast clock a
/// priori (@c network.apriori_source @c sp3_brdc_clock): "sp3+brdc:<SP3>|<nav>|ttom".
/// Under it every C record's clock refers to the stamped broadcast ephemeris (@c iode=),
/// so a consumer must hold that record and must not load a CLK product.
inline constexpr const char* kNbpAprioriPrefix = "sp3+brdc:";

/// Prefix of the S line's a priori identity under the broadcast orbit and clock a priori
/// (@c network.apriori_source @c brdc_rts with no orbit stream): "brdc:<nav>".  Under it
/// every C record's clock refers to the stamped broadcast ephemeris (@c iode=) and the
/// network evaluated the broadcast orbit, so a consumer must hold the records of that
/// navigation file as the network fed them (@c BrdcRecordFeed) and must load no SP3 or CLK.
inline constexpr const char* kBrdcAprioriPrefix = "brdc:";

/**
 * @brief Whether an S line's a priori identity declares the native broadcast clock.
 * @param apriori_product_id The S line's a priori identity.
 * @return True when it starts with @ref GnssProcessor::kNbpAprioriPrefix "kNbpAprioriPrefix".
 */
inline bool isNbpAprioriId(const std::string& apriori_product_id) {
    return apriori_product_id.rfind(kNbpAprioriPrefix, 0) == 0;
}

/**
 * @brief Whether an S line's a priori identity names precise files, so that the clocks of the product are
 *        corrections to a precise clock file and wrong on any other clock.
 * @param apriori_product_id The S line's a priori identity.
 * @return True when it is not empty and is neither a broadcast identity (@ref kBrdcAprioriPrefix) nor a native
 *         broadcast-clock one (@ref kNbpAprioriPrefix).
 */
inline bool isPreciseAprioriId(const std::string& apriori_product_id) {
    return !apriori_product_id.empty() && apriori_product_id.rfind(kBrdcAprioriPrefix, 0) != 0
        && !isNbpAprioriId(apriori_product_id);
}

/**
 * @brief The navigation file a native broadcast-clock S line names: the second '|' field of
 *        "sp3+brdc:<SP3>|<nav>|ttom".
 * @param apriori_product_id The S line's a priori identity.
 * @return The navigation file's name; empty when the identity is not a native broadcast-clock one or has no
 *         second field.
 */
std::string nbpNavigationName(const std::string& apriori_product_id);

/**
 * @brief One broadcast record as an @c A line of the product (without the newline).
 *
 * Fields: satellite, IODE, IODC, health, data-source word, toe, toc and transmission time (each
 * <week>:<tow> on the record's own scale; the transmission time "-" when the record has none), the 15
 * orbital elements (sqrt_a to cic), af0, af1, af2, the two group delays and the fit interval.  Every number with the
 * shortest decimal that parses back to the same double, so @ref brdcRecordFromWire returns the record
 * exactly.
 * @param eph The record (a Keplerian one: GPS, Galileo, BeiDou or QZSS).
 * @return The line, starting "A,".
 */
std::string brdcRecordToWire(const BroadcastEphemeris& eph);

/**
 * @brief Parse an @c A line's fields (as split by the reader: field 0 is "A").
 * @param f   The fields.
 * @param out The record; its system from the satellite's letter (G, E, C, J).
 * @return False when the field count is wrong, the satellite's letter is not a Keplerian constellation or a time
 *         has no colon (@p out is then unspecified).
 * @throws std::invalid_argument or std::out_of_range when a number does not parse (the reader flags the line).
 */
bool brdcRecordFromWire(const std::vector<std::string>& f, BroadcastEphemeris& out);

} // namespace GnssProcessor
