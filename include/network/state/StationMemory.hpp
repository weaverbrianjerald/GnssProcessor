#pragma once
/**
 * @file StationMemory.hpp
 * @brief The stations' own memory across a resume: the snapshot's station memory section.
 *
 * A run resumed from a snapshot otherwise restarts each station's accumulated phase wind-up at
 * the raw angle of its first epoch, while the uninterrupted run continues its unwrapped angle.
 * The two then differ by whole cycles on every arc whose accumulator passed half a cycle since it
 * began, alike on every signal of the satellite, and the carries and held integers the resume
 * restores in the writer's frame sit a whole turn off in the resumed run's frame.  With
 * @c network.state_snapshot_station_memory_capture the snapshot carries that memory as one
 * section of its own, from its header line @c STMEM,v5,<fingerprint> through @c SMEND (a section of v4, without the
 * lines @c GH, @c IM, @c IE, @c IC, @c BI and @c CS, is read too):
 *  - the wind-up accumulator of every satellite each station has seen, one line
 *    @c WU,<station>,<satellite>,<angle_rad>,<epoch_s>,<start_epoch_s> per entry, in station
 *    order and then satellite order.  The angle is in radians (never cycles: the conversion does
 *    not round-trip bit for bit), the times in continuous GPS seconds, every double in the
 *    shortest form that reads back to the same value;
 *  - the slip channel's processed-epoch counter, one line @c SQE,<epoch_idx>, so the epoch stamps of the
 *    arcs below keep their meaning (the resumed run's counter continues instead of restarting at 0);
 *  - the GF arc-jump trigger's arcs (@c network.cycle_slip.gf_arc_jump), one line
 *    @c GA,<station>,<satellite>,<last_epoch>,<last_t_s>,<sig1>,<sig2>,<gf_m>,<has_ref>,<ref_step_m>,
 *    <ref_span_s>,<flag_run>,<n>,<r_1>,...,<r_n> per arc: without them every arc restarts at the seam and
 *    flags without its robust scale for about 20 epochs (461 flags against 97 in the first 30 minutes of a
 *    resumed DOY 129 leg).  One line @c GH,<station>,<satellite>,<has_prev_step>,<prev_step_m>,<last_mw_m>,<last_mw_epoch>
 *    and six lists (each its length and its values: the recent steps, the two wide-lane windows, and the arc's own values of the
 *    test's three terms) follows it: without them the test judges the first epochs in the network's scale and not in the arc's own;
 *  - the settings those slip tests' lines depend on, one line @c IM before them, with the run's epoch interval (s) as the last value:
 *    written under others or at another interval, @c GH, @c IE, @c IC, @c IP and @c CS are not taken and those parts begin anew;
 *  - each station's own noise scale in the ionosphere-free slip test, one line @c IP,<station>,<pair>,<samples>,<scale> per signal pair:
 *    without them the test's bar leans on the network's scale for the first ten minutes;
 *  - the ionosphere-free slip detector of every station that has one: one line @c IE,<station>,<detect() calls>,<last epoch>,
 *    <shortest step>,<wet delay given>,<its value, variance, epoch and growth> and one line
 *    @c IC,<station>,<chain>,... per gradient chain, with the epoch, the reference and its gate, and every satellite's last
 *    gradient and wet mapping function (chains without their detector's line are not taken): without them no satellite has a double difference in the first epoch, so the jump test lacks the term that tells
 *    a slip of many cycles from the ionosphere;
 *  - the wide-lane slip test of every station that has one: lines @c MS, @c ML, @c MA, @c MD, @c MB (network/state/WideLaneMemory.hpp).  Where they are
 *    taken, the warm-up of @c network.resume_slip_warmup_ep is left out;
 *  - the raw slip history of every station: one line @c RH (the step scales and the LLI credibility),
 *    one line @c RP per satellite (its previous raw row and the epoch it came from) and one line @c RS per
 *    satellite and signal (the per-signal continuity record): without them a satellite whose gap spans the
 *    seam re-enters unmeasured and is refloated;
 *  - the gross line-of-sight screen's states: one line @c GL per line of sight (its streaks, its declaration
 *    and the cold-bound flag) and one line @c GT per station (the station tier): without them a line of
 *    sight or station declared before the seam folds at full weight in the resumed run until the evidence
 *    is re-earned;
 *  - the sizes of each satellite's last steps (@c network.clock_anchor_step_release): one line @c CS,<satellite>,<n>,<sizes>: without
 *    them the release of a held clock takes its floor alone for ten epochs;
 *  - the band identity check (@c network.band_identity): one line
 *    @c BI,<station>,<constellation>,<failing since>,<failing epochs>,<clean since>,<parked since>,<third band firing>,<n>,<satellites>
 *    per constellation with a memory at a station: without them a constellation parked for a wrong second band is back in the
 *    network until the check has parked it again;
 *  - the station verdict (@c network.station_verdict): one line @c SV per station with a record: its state, the
 *    evidence of its last edge, with @c station_verdict_return the return's five fields (out edges, adoptions, the
 *    final out, the pending cold entry, the return time) and with @c station_verdict_fraction, @c _pull or @c _variance
 *    whether it returned at its held coordinate.  Without them a station out before the seam would return unchecked.
 *    Its windows (rule K, the pull, rule V) stand in the lines @c VN, @c VW and @c VV (network/state/VerdictWindowMemory.hpp).
 *    The residual classes' running scales and the census's phase stand in @c VF and @c VC, the marks still owed in @c DP (network/state/ProductMemory.hpp),
 *    the coordinate screen's scale in @c KS and the open window after an earthquake in @c KO (network/state/ScreenMemory.hpp), the edges open at
 *    the end of an epoch in @c OP, @c OA and @c OB (network/state/OpenEdgeMemory.hpp);
 *    With @c network.station_verdict_retry the way back's eight fields end the line behind the mark @c WB (the final
 *    edge, the next retry, the failed retries, a retry under way, the last three out edges, the operator's coordinate),
 *    so no wait starts again; with @c network.station_verdict_commands one line @c SC, the last command applied;
 *  - the questions to stations that stay in (@c network.station_verdict_question): one line
 *    @c SQ,<station>,<open since>,<barred since>,<no new question before>,<probability>,<asked>,<last ordinary window>,
 *    <first link opened>,<constellation to start anew>,<constellations barred, - for all>,<easing since>,<what set the bar>,<fresh start>,<asked again>
 *    per station with one of them: without them a restart would forget a
 *    standing question, and the next one would take back every integer the station holds.  Its proof is not saved, it
 *    begins again.  And one line @c SF,<station>,<settled at>,<its out edge>,<x>,<y>,<z>,<sigma east>,<north>,<up>,<worst codes>,<proofs>
 *    per station out whose proof settled away from its held place: the receiver begun after it, not saved, begins again and has
 *    to agree with it (network/qc/StationSecondProof.hpp);
 *  - the held coordinates the return adopted (@c network.station_verdict_return) or the operator gave: one line
 *    @c SA,<station>,<x>,<y>,<z> per such station, the coordinate the run holds at the snapshot:
 *    without them the resumed run would hold the station at the configured coordinate it left.  The return's
 *    fingerprint token refuses this section to a run without the return.
 * The header's fingerprint covers the keys that give the angles and the arcs their meaning
 * (@ref networkStationMemoryFingerprintTokens); the snapshot's own configuration fingerprint does not carry
 * them, so arming the capture or the restore does not change it.  With the restore armed under accumulated
 * wind-up, an absent or refused section refuses the whole warm resume (below).
 *
 * With @c network.resume_station_memory_restore a warm resume stages the section and
 * @ref networkStationMemoryRestore puts each entry back, verbatim, before the first epoch, when
 * the section's fingerprint matches the run's.  Stale entries (a satellite that set before the
 * snapshot) are restored too: the uninterrupted run keeps them, so a satellite returning past the
 * continuity horizon takes the restart branch and enters the restart ledger
 * (@c network.cycle_slip.windup_restart_refloat drains it) in both runs alike, where a resumed run
 * without the entry would seed silently.  When the section is absent or cannot be restored, the whole
 * warm resume is refused under accumulated wind-up (@ref networkStationMemoryResumeRefusal) and goes on without
 * the section under fractional.  A line for a station not in the run, or a malformed line, is refused and counted,
 * and so is every wind-up line of a station whose model keeps no accumulator (fractional wind-up).
 */

#include <cstdint>
#include <string>
#include <vector>

namespace GnssProcessor {

class GnssConfig;
struct NetworkEpoch;
struct NetworkRun;
struct SyncedEpoch;

/**
 * @brief The tokens of the station memory section's fingerprint: the configuration keys that
 *        give the saved state its meaning.
 *
 * The wind-up model, its accumulation, horizon, frame (Sun-referenced, noon turn and, when on, eclipse attitude)
 * and gap bridge (range, step, eclipse shadow scale); the GF arc-jump trigger; whether the raw slip history
 * keeps per-signal records; the gross line-of-sight screen; and, each only when on, the station verdict's keys.
 *
 * @param config The configuration.
 * @return The tokens, several keys to one where they belong together, in a fixed order.
 */
std::vector<std::string> networkStationMemoryFingerprintTokens(const GnssConfig& config);

/**
 * @brief The station memory section's fingerprint: the FNV-1a hash of its tokens.
 * @param config The configuration.
 * @return The fingerprint the section's header carries, and its restore compares.
 */
std::uint64_t networkStationMemoryFingerprint(const GnssConfig& config);

/**
 * @brief The fingerprint of a token list, as the header writes it (16 lower-case hexadecimal digits of the FNV-1a
 *        hash of the tokens, each followed by the unit separator).
 * @param tokens The tokens, in their order.
 * @return The fingerprint text.
 */
std::string stationMemoryFingerprintText(const std::vector<std::string>& tokens);

/**
 * @brief The token a saved fingerprint differs from this run's by, when it differs by one: this run's token list
 *        with one token taken out, with one on/off token (@c station_verdict=1, its @c _return, @c _fraction, @c _pull
 *        or @c _variance) put in at any place, or with the wind-up frame's eclipse mark turned, hashes to it.
 * @param saved  The section header's fingerprint text.
 * @param tokens This run's tokens (@ref networkStationMemoryFingerprintTokens).
 * @return A clause naming the token ("this run has 'X' and the writer did not", "the writer had 'X' and this run
 *         does not", "the writer had 'X' where this run has 'Y'"); empty when no one-token difference matches.
 */
std::string stationMemoryTokenDifference(const std::string& saved, const std::vector<std::string>& tokens);

/**
 * @brief Write the station memory section of the snapshot (network.state_snapshot_station_memory_capture).
 *
 * Called by the snapshot writer after the epoch; reads the run and changes nothing.
 *
 * @param run The run: its configuration (the fingerprint, what is written), the stations, the slip channel, the
 *            gross line-of-sight and verdict states of the entity tables, the last operator command.
 * @param[out] n_records The number of record lines written (for the writer's counters).
 * @return The section, newline-terminated lines from its @c STMEM header through @c SMEND.
 */
std::string networkStationMemoryWrite(const NetworkRun& run, long long& n_records);

/**
 * @brief Restore the station memory section a warm resume staged
 *        (network.resume_station_memory_restore).
 *
 * A no-op when nothing was staged.  When the section's header carries this build's version and a
 * fingerprint equal to the run's (@ref networkStationMemoryFingerprint), it puts every record
 * back where the writer read it and logs the counts.  Otherwise it restores
 * nothing, and a warning and a counter say so (under accumulated wind-up such a resume was
 * refused before this).  The staged text is consumed.
 *
 * @param[in,out] run The run; writes the stations' wind-up accumulators and held coordinates, the slip channel's
 *                    counter and histories, the gross and verdict states, the last command and the counters.
 */
void networkStationMemoryRestore(NetworkRun& run);

/**
 * @brief A run's interval between two processed epochs, known before its first one: from its synchronized epochs, on live streams its
 *        setting (@c network.streaming.epoch_interval_s).
 * @param run The run, set up.
 * @return Seconds; 0 where it is not known.
 */
double networkRunEpochStepS(const NetworkRun& run);

/**
 * @brief The interval between two processed epochs of a run over files: the middle one of the steps between its epochs, so that
 *        gaps and single short steps do not count.
 * @param epochs  The run's synchronized epochs, in time order.
 * @param every_n Every how many of them one is processed (network.epoch_decimation_n).
 * @return Seconds; 0 with fewer than two epochs.
 */
double networkEpochStepS(const std::vector<SyncedEpoch>& epochs, std::size_t every_n);

/**
 * @brief Whether the slip tests' lines of a section mean in this run what they meant in the writer's.
 * @param saved    What the section's line @c IM holds behind its name: the writer's settings and, last, its epoch interval.
 * @param settings This run's settings, in the same form.
 * @param step_s   This run's epoch interval (s); 0: not known.
 * @return The settings are equal, and the intervals are equal or one of them is not known.
 */
bool networkSlipMemoryFits(const std::string& saved, const std::string& settings, double step_s);

/**
 * @brief Why a station memory section cannot be restored, or empty when it can: its header must carry this build's
 *        version and a fingerprint equal to the run's (@ref networkStationMemoryFingerprint).
 * @param section The section (from its @c STMEM header), or empty when the snapshot carries none.
 * @param config  The configuration.
 * @return Empty when the section restores; otherwise the reason ("absent", or the header's refusal).
 */
std::string networkStationMemorySectionRefusal(const std::string& section, const GnssConfig& config);

/**
 * @brief Why a warm resume must not go on for the station memory, or empty when it may.
 *
 * Under accumulated wind-up a resume without the stations' wind-up accumulators restarts every accumulator at its
 * first epoch, while the restored carries and held integers stay in the writer's frame: each one on an arc whose
 * accumulator had passed half a cycle sits one whole turn off.  Two repairs that kept such a resume failed on the
 * simulator: releasing the restored holds, then also refloating the restored ambiguity carries as wind-up restarts.
 * Both left integers the truth contradicts, and the second held fewer links than a cold start from hour 2 on.  So when
 * @c network.resume_station_memory_restore is armed under accumulated wind-up and the section is absent or refused,
 * the warm resume is refused whole: under @c network.state_snapshot_require the run stops before its first epoch,
 * otherwise it starts cold at its first epoch (network/state/WarmResume.cpp, resumeCheckStationMemory).
 *
 * @param section The snapshot's station memory section, or empty.
 * @param config  The configuration.
 * @return Empty when the resume may go on (the restore not armed, fractional wind-up, or the section restores);
 *         otherwise the reason.
 */
std::string networkStationMemoryResumeRefusal(const std::string& section, const GnssConfig& config);

/**
 * @brief The seam event of a resume refused for the station memory: one row at the run's first epoch, which starts
 *        cold (a measure-only observer, @c kNetworkEpochObservers, slot Admitted).
 *
 * The row (tier @c RESUME, event @c station_memory_cold_start, action @c cold_start) names the reason.  Written once,
 * and only when the resume was refused for it.
 *
 * @param run The run: the refusal's counters and the events trace.
 * @param ep  The epoch (its time stamps the row).
 */
void networkStationMemoryColdStartEvent(NetworkRun& run, const NetworkEpoch& ep);

}  // namespace GnssProcessor
