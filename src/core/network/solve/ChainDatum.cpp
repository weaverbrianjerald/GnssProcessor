/**
 * @file ChainDatum.cpp
 * @brief Eq-34 single-receiver-chain phase-bias datum (see the header).
 *
 * networkElectChainDatum runs one election: it builds a ChainElection (the caller's parameters, the entity tables and
 * knobs they resolve to, the epoch's chain record and the election's results) and calls the helpers of the anonymous
 * namespace in the order their banner gives.  The file also holds the carry shift (eq34ShiftCarry, first), the run-end
 * report (networkChainDatumRunEnd), the pin audit after PASS B's consume (networkEq34PinAudit) and the harvest of the
 * receiver phase biases (networkHarvestRxPhaseBias).
 */

#include "network/solve/ChainDatum.hpp"
#include "network/assembly/PhaseFamily.hpp"   // phaseFamilyCodeOf: the band of an arc (chainBandSignalOf, chainArcSignalsOf)

#include "network/state/RunContext.hpp"
#include "config/GnssConfig.hpp"
#include "network/ar/ArcGraph.hpp"    // the group graph, its components and the chain forest
#include "network/ar/ArcLife.hpp"     // the arcs' life stamps (the kept row's test, the chain's record)
#include "network/solve/ChainChordTable.hpp"   // chainWavelengthM (the level row's mark)
#include "network/solve/ChainFrame.hpp"   // ChainEpochObs (the chain's record)
#include "network/carry/Coupling.hpp"
#include "network/assembly/Responses.hpp"   // prmRespond / ResponseSite
#include "filter/StateKeySchema.hpp"
#include "common/GnssIdentity.hpp"   // systemOfSat, letterOfSat, rinexLetter, constellationKey, the ids, nominalWavelengthOfDigitM

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <tuple>
#include <utility>

// The run-end reports at the end of this file:
#include "network/runend/RunEnd.hpp"
#include "network/driver/RunTypes.hpp"
#include "network/state/StationParams.hpp"   // the station's parameter set: the election's ambiguity values
#include <memory>
#include <spdlog/spdlog.h>
#include <string>
#include "network/driver/Epoch.hpp"   // NetworkEpoch
#include "network/driver/Run.hpp"     // NetworkRun
#include "network/driver/RunGroups.hpp"      // NetworkEngines (the slip channel: the gap resumptions)
#include "network/ar/RingFix.hpp"            // ringFixGatherKeepEvidence (the keep-carry path's entry evidence)
#include "network/slip/RawObservables.hpp"   // GapResumption
#include "network/driver/SetupResult.hpp"
#include "network/solve/Estimator.hpp"
#include "network/diag/RunTraces.hpp"
#include "rinex/MultiRinexSync.hpp"
#include <fmt/format.h>
#include "network/carry/LocalCarryHarvest.hpp"   // HarvestBorder, StationHarvestBlock
#include "atmosphere/SphericalHarmonicIonosphere.hpp"
#include "network/diag/AmbStateTrace.hpp"   // AmbStateRow / ambStateNoteErase
#include "network/ar/AmbFloat.hpp"       // ambFloatBirthFloor
#include "network/carry/CarryVce.hpp"
#include "network/assembly/ParamInventory.hpp" // rxIfbFamilyReseeded
#include "network/qc/PriorResidual.hpp"    // prior-residual census (SPEC_prior_residual_census)
#include "network/qc/StationReturn.hpp"    // StationUserRule::kRootBarS (a returned station's first hour)
#include "network/solve/NormalEquations.hpp"
#include "network/solve/Sbasis.hpp"          // NetworkSbasis::Plan
#include <set>

namespace GnssProcessor {

void eq34ShiftCarry(NetworkCarryState& carry, net::NetworkEntities& entities,
                    const std::map<std::pair<std::string, std::string>, double>& shift_sat,
                    const std::map<std::tuple<int, char, std::string>, double>& shift_rxg,
                    const std::map<std::pair<int, std::string>, double>& shift_rpb,
                    long long& n_values, long long& n_terms, CarrySiteCounts* counts,
                    bool complete, const PhaseFamilyTable* families) {
    n_values = 0;
    n_terms  = 0;
    if (shift_sat.empty() && shift_rxg.empty()) return;
    // A carried satellite phase bias and every coupling term on it take the same step,
    // the one rule of a phase-bias shift (phaseBiasShiftOf: finite and nonzero).
    const auto satStep = [&](const std::string& sat, const std::string& sig, double& s) {
        s = phaseBiasShiftOf(shift_sat, sat, sig);
        return s != 0.0;
    };
    forEachCarriedReference(
        carry, entities, carryMechanismSiteMask(CarryMechanism::Eq34Shift, complete),
        [&](const CarriedRef& r) -> bool {
            if (r.kind != SharedParamKind::PhaseBias) return false;
            double d = 0.0;
            switch (r.site) {
                case CarrySite::AmbiguityValue:
                case CarrySite::HoldAmbiguityValue: {   // the held one: network.carry_rebase_complete
                    // -Δb_s - Δδ_r, formed in that order and added once.  A carried ambiguity is keyed by its arc's
                    // signal; the shifts by its band's (the identity for a member of a phase family).
                    const std::string band_sig =
                        families != nullptr ? phaseFamilyCodeOf(*families, systemOfSat(r.sat), r.signal) : r.signal;
                    auto bs = shift_sat.find({r.sat, band_sig});
                    if (bs != shift_sat.end()) d -= bs->second;
                    if (!r.sat.empty()) {
                        auto dr = shift_rxg.find(std::make_tuple(
                            r.station, letterOfSat(r.sat), band_sig));
                        if (dr != shift_rxg.end()) d -= dr->second;
                    }
                    if (!(d != 0.0 && std::isfinite(d))) return false;
                    if (r.site == CarrySite::AmbiguityValue) ++n_values;
                    break;
                }
                case CarrySite::PbLevelPrev:   // network.carry_rebase_complete: as the carried phase bias
                    if (!satStep(r.sat, r.signal, d)) return false;
                    break;
                case CarrySite::RxPhaseBiasValue: {
                    auto it = shift_rpb.find({r.station, r.signal});
                    if (it == shift_rpb.end() || !std::isfinite(it->second) || it->second == 0.0)
                        return false;
                    d = it->second;
                    ++n_values;
                    break;
                }
                case CarrySite::PrevCarry:
                    if (!satStep(r.sat, r.signal, d)) return false;
                    ++n_values;
                    break;
                default:   // a coupling term on a shifted satellite column (same sign as the carry)
                    if (!satStep(r.sat, r.signal, d)) return false;
                    ++n_terms;
                    break;
            }
            *r.value += d;
            return true;
        },
        counts);
}

namespace {

// =====================================================================================
//  The chain election's helpers.  networkElectChainDatum (below) walks them in order:
//  group the usable keys, form the families, then per family build its graph, seed the
//  incumbent tree, elect the datum receivers and grow the forests, and per band record
//  the pins and walk the frame steps; the last step replaces the sticky baselines.
// =====================================================================================

/// "No receiver elected".
constexpr std::size_t kNoReceiver = static_cast<std::size_t>(-1);

/// The most family lines (network.phase_datum_eq34_family_pairs) the log takes over a run.
constexpr long long kChainFamilyLineCap = 40;

/// The (constellation, phase signal) group of a usable key; groups are visited in
/// (RINEX letter, signal) order.
struct ChainGroupKey {
    System      sys;
    std::string signal;
    bool operator<(const ChainGroupKey& o) const {
        const char a = rinexLetter(sys), b = rinexLetter(o.sys);
        return a != b ? a < b : signal < o.signal;
    }
};

/// The usable keys of the present stations, grouped by (constellation, phase signal).
struct ChainGroups {
    std::map<ChainGroupKey, std::set<std::string>>                      sats;  ///< group -> its satellites
    std::map<ChainGroupKey, std::map<size_t, std::vector<std::string>>> arcs;  ///< group -> station -> satellites, in usable-key order
};

/// The text key of a band, "<constellation key>|<signal>" ("G|L1C"): its key in the station table's cells, the record's
/// groups, the audit, the declared gauge.  Other files render the same text: the pin fold, the ring fix, the snapshot.
std::string chainBandText(const ChainGroupKey& k) { return constellationKey(k.sys) + "|" + k.signal; }

/// The band a station-table cell's text key names (the inverse of chainBandText); none for another key.
std::optional<ChainGroupKey> chainBandOfText(const std::string& text) {
    if (text.size() < 3 || text[1] != '|') return std::nullopt;
    return ChainGroupKey{systemFromLetter(text[0]), text.substr(2)};
}

/// The receiver phase-bias parameter's key of a band ("GPS_RPB_L1C").
std::string chainRpbKey(const ChainGroupKey& k) {
    return StateKeys::makeReceiverPhaseBiasKey(systemName(k.sys), k.signal);
}

/// A receiver's band in the election's maps: its roster index and the band, ordered by (station, band).  The station
/// table keys the same cell by the band's text (chainBandText).
struct ChainStationBand {
    int           station{-1};   ///< The receiver's roster index.
    ChainGroupKey band;          ///< The band.
    bool operator<(const ChainStationBand& o) const { return station != o.station ? station < o.station : band < o.band; }
};

/// One phase signal of a family, with the constants the election reads for it.
struct ChainBand {
    ChainGroupKey key;             ///< The band: its constellation and phase signal.
    std::string signal;            ///< The phase signal ("L1C").
    bool        roundable{false};  ///< A CDMA constellation: its pin targets are rounded to whole cycles.
    double      lambda_m{0.0};     ///< The carrier wavelength for that rounding (0: none).
    std::string rpb_key;           ///< The receiver phase-bias key of the signal (chainRpbKey).
    std::string text;              ///< The band's text key (chainBandText): station-table cells, record groups, audit.
};

/// One election family: a constellation with one band, or with two bands (its only two signals, or a configured pair).
/// A family grows its spanning forest over all of its bands, so a pair family pins the same
/// tree edges on both.  Bit b of every band mask is band b of @ref bands.
struct ChainFamily {
    System                 sys{System::Unknown};
    std::vector<ChainBand> bands;   ///< One or two, in the order of the signal strings.

    bool         pair() const { return bands.size() == 2; }
    std::uint8_t mask() const { return static_cast<std::uint8_t>((1u << bands.size()) - 1u); }
    /// The family kind as the traces name it.
    const char*  kind() const { return pair() ? "pair" : "signal"; }
    /// "G|L1C" for a one-band family, "G|L1C+L2W" for a pair.
    std::string  label() const {
        std::string s = bands.front().text;
        for (std::size_t b = 1; b < bands.size(); ++b) s += "+" + bands[b].signal;
        return s;
    }
};

struct ChainComponentPlan;

/// What every step of one election reads and writes: the caller's parameters, the tables and
/// knobs they resolve to, the observatory and the results the last step replaces the sticky
/// baselines with.
struct ChainElection {
    ChainElection(NetworkRunContext& ctx_, const GnssConfig& config,
                  const std::shared_ptr<spdlog::logger>& log_, std::vector<NetStation>& stations_,
                  const std::vector<bool>& present_, const PhaseDatumCandidates& cnd_,
                  const AnchorHygiene& hyg_,
                  const std::set<std::pair<int, std::string>>& carry_slipped_ambs_,
                  EpochEvents& events_, net::NetworkEntities& entities_, net::StationTable& sta_rows_,
                  ChainEpochObs& chain_obs_, double now_s_)
        : ctx(ctx_), log(log_), stations(stations_), present(present_), cnd(cnd_), hyg(hyg_),
          carry_slipped_ambs(carry_slipped_ambs_), events(events_), entities(entities_),
          sta_rows(sta_rows_), sig_rows(entities_.sat_signals), arc_rows(entities_.arcs),
          this_epoch_anchor(events_.phase_datum.this_epoch_anchor),
          eq34_reref(events_.phase_datum.eq34_reref), chain_obs(chain_obs_),
          shift_on(ctx_.knobs.eq34_shift_on), longevity(ctx_.knobs.eq34_longevity),
          held_by_life(ctx_.carry.ring_fix != nullptr && ctx_.carry.ring_fix->held_first_by_life),
          highest_first(ctx_.knobs.eq34_highest_first),
          extend_only(ctx_.knobs.eq34_extend_only), slip_aware(ctx_.knobs.eq34_slip_aware),
          seed_round(ctx_.knobs.eq34_seed_round), seed_rehost(ctx_.knobs.eq34_seed_round_rehost),
          pair_family(ctx_.knobs.eq34_pair_family),
          kept_row(ctx_.knobs.eq34_row_kept), returning_row(ctx_.knobs.eq34_row_returning),
          rehost_row(ctx_.knobs.eq34_row_rehost), root_row(ctx_.knobs.eq34_row_root),
          slip_row(ctx_.knobs.eq34_row_slip), merge_split_row(ctx_.knobs.eq34_row_merge_split),
          restored_lives(ctx_.carry.resume.chain_pin_lives), now_s(now_s_),
          pref_rx(config.networkPhaseDatumEq34Receiver()),
          // Under carry_invariant pin-to-round is off: the frame is re-realized each epoch and
          // continuity is held by the invariant DD carry.  (Seed-round, below, can still round
          // the targets.)
          pin_round(config.networkPhaseDatumEq34PinRound() && !ctx_.knobs.carry_invariant) {
        for (size_t i = 0; i < stations.size(); ++i)
            chain_index_of[stations[i].name] = static_cast<int>(i);
        // The station verdict's bar (network/qc/StationVerdict.hpp): a suspect or out station, or one a question
        // has barred (network/qc/StationAsk.hpp), is neither a component's datum receiver nor a satellite's host while
        // another station can be.
        if (ctx_.knobs.station_verdict) {
            verdict_barred.assign(stations.size(), 0);
            for (size_t i = 0; i < stations.size(); ++i) {
                const net::StationVerdictRecord* v =
                    net::get(entities_.stations, StationId{static_cast<int>(i)}, &net::StationState::verdict);
                const bool out = v != nullptr && v->state != net::StationVerdictState::In;
                // A question's bar names constellations (network/qc/StationBar.hpp); network.station_verdict_ask's, all.
                const bool asked = v != nullptr && ctx_.knobs.question_roles && (v->ask.barred() || v->ask.easing());
                // While its question stands a station is elected nobody's datum receiver, of the other constellations either:
                // the role would leave with the bar's widening and the data would stay (network/qc/StationQuestion.hpp).
                if (v != nullptr && v->ask.open() && ctx_.knobs.question_roles && stationQuestionBars(ctx_.knobs.station_question)) {
                    if (root_barred.empty()) root_barred.assign(stations.size(), 0);
                    root_barred[i] = 1;
                }
                if (out || asked) {
                    verdict_barred[i] = 1;
                    if (!out && !v->ask.bar_of.empty()) barred_of[i] = v->ask.bar_of;
                    any_barred = true;
                } else if (ctx_.knobs.station_verdict_return && v != nullptr && v->returned_s >= 0.0
                           && now_s - v->returned_s < StationUserRule::kRootBarS) {
                    // A station back from the verdict has no carried receiver phase bias: not a datum receiver
                    // for its first hour back (its hosts are elected as first sightings by its cold entry).
                    if (root_barred.empty()) root_barred.assign(stations.size(), 0);
                    root_barred[i] = 1;
                }
            }
        }
    }

    /// @brief Whether the station verdict bars roster station @p i from a constellation's datum roles this epoch.
    /// @param i   The roster index.
    /// @param sys The constellation of the family being elected.
    /// @return True for a suspect or out station under network.station_verdict, and for one a question has barred there.
    bool barred(std::size_t i, System sys) const {
        if (!any_barred || i >= verdict_barred.size() || verdict_barred[i] == 0) return false;
        const auto of = barred_of.find(i);
        return of == barred_of.end() || of->second.find(rinexLetter(sys)) != std::string::npos;
    }
    /// @brief Whether the station verdict bars roster station @p i from the datum-receiver election this epoch.
    /// @param i   The roster index.
    /// @param sys The constellation of the family being elected.
    /// @return True when @ref barred, or for a station in its first hour back from the verdict's return.
    bool barredAsRoot(std::size_t i, System sys) const {
        return barred(i, sys) || (i < root_barred.size() && root_barred[i] != 0);
    }
    std::vector<char> verdict_barred;   ///< By roster index: the station verdict bars the station (suspect or out, or barred by a question).
    std::map<std::size_t, std::string> barred_of;   ///< By roster index: the constellations a question's bar names, where it does not name all.
    bool              any_barred{false};   ///< At least one station is barred this epoch.
    std::vector<char> root_barred;         ///< By roster index: back from the verdict's return for under an hour (empty when none).

    NetworkRunContext&                            ctx;
    const std::shared_ptr<spdlog::logger>&        log;
    std::vector<NetStation>&                      stations;
    const std::vector<bool>&                      present;
    const PhaseDatumCandidates&                   cnd;
    const AnchorHygiene&                          hyg;
    const std::set<std::pair<int, std::string>>&  carry_slipped_ambs;
    EpochEvents&                                  events;
    net::NetworkEntities&                         entities;   ///< eq34_rx_parent: the station signals; datum_rx: the constellation channels
    net::StationTable&                            sta_rows;   ///< rpb: the station signals
    const net::SatSignalTable&                    sig_rows;   ///< the incumbent anchors and the component roots, written only by the replacements at the end
    const net::ArcTable&                          arc_rows;   ///< the arcs' retained edges and pin targets
    std::map<std::string, std::string>&           this_epoch_anchor;
    std::set<std::pair<std::string, std::string>>& eq34_reref;
    ChainEpochObs&                                chain_obs;  ///< the epoch's chain record, filled by every election (ChainFrame.hpp)

    const bool        shift_on;
    const bool        longevity;
    /// The held-first walk tries the held arcs by remaining life (network.ring_fix.held_first_by_life): the arcs'
    /// lives are scored, and the elevations snapshotted for the next epoch's rising test, as under longevity.
    const bool        held_by_life;
    const bool        highest_first;   ///< New tree edges are taken highest first (network.phase_datum_eq34_highest_first).
    const bool        extend_only;
    const bool        slip_aware;
    const bool        seed_round;
    const bool        seed_rehost;
    const bool        pair_family;
    const bool        kept_row;    ///< The kept row of the event table is armed (network.phase_datum_eq34_event_rows).
    const bool        returning_row;   ///< The returning row of the event table is armed.
    const bool        rehost_row;      ///< The rehost row of the event table is armed.
    const bool        root_row;        ///< The root row of the event table is armed.
    const bool        slip_row;        ///< The slip row of the event table is armed.
    const bool        merge_split_row; ///< The merge and split row of the event table is armed.
    /// The pinned lives were restored from the snapshot's chain memory section and this is the first election since:
    /// the kept row judges each on this run's own ledger and flags (arcRestoredLifeContinues).
    const bool        restored_lives;
    const double      now_s;           ///< This epoch in continuous GPS seconds (the age of a receiver phase-bias carry).
    const std::string pref_rx;
    const bool        pin_round;

    std::map<std::string, int> chain_index_of;   ///< station name -> roster index (the verdict's host bar, the record)

    // This epoch's receiver-side parent edges and per-satellite component roots; they replace
    // eq34_rx_parent / eq34_sat_root wholesale after the election, so the maps always describe
    // one epoch's tree.
    /// (band, station, satellite) -> the arc's own ambiguity key and phase signal, as the census allocated them
    /// (groupChainKeys); read through chainEdgeKeys.
    std::map<std::tuple<ChainGroupKey, std::size_t, std::string>, std::pair<std::string, std::string>> arc_keys;
    std::map<ChainStationBand, std::string> new_rx_parent;   ///< receiver band -> its parent satellite
    std::map<std::string, std::string> new_sat_root;          ///< satellite band -> its component's root
    /// Band -> the datum receiver of its largest component at this election, to the band's remembered datum receiver
    /// (datum_rx) when the baselines advance; a band with no elected component keeps its last one.
    std::map<ChainGroupKey, std::string> new_datum_rx;
    // This epoch's pin targets (to eq34_prev_target) and the carry S-transformation shift maps
    // collected by the shift walks: the step per (satellite, signal), per (station, constellation,
    // signal) and per (station, receiver phase-bias key).
    std::map<std::pair<int, std::string>, double>         new_prev_target;
    // The life stamp of every pinned tree edge at this election (to eq34_pin_life), filled only with
    // the kept row armed.
    std::map<std::pair<int, std::string>, ArcLifeStamp>   new_pin_life;
    std::map<std::pair<std::string, std::string>, double> shift_sat;
    std::map<std::tuple<int, char, std::string>, double>  shift_rxg;
    std::map<std::pair<int, std::string>, double>         shift_rpb;
    // Rank bookkeeping: the recorded pins must equal the gauge dimension, the sum over components of
    // n_c + m_c.
    int n_pins = 0, gauge_dim = 0;
    // The tree edges kept across a row gap while their carry lives (extend-only): replaces the arcs' retained edges.
    std::set<std::pair<int, std::string>> new_retained_edges;
    /// Satellite band -> the parent station of a tree edge kept across a row gap (extend-only): written by
    /// retainGapEdges, joined to this epoch's anchors when the baselines advance.
    std::map<std::string, std::string> retained_anchor;
    /// The bands elected so far at this election ("<constellation key>|<signal>"): a cascade's third band reads its
    /// pair's trees of this election from @ref this_epoch_anchor and @ref new_rx_parent when they are here, else from
    /// the last election's maps (network.ring_fix.cascade_tree).
    std::set<ChainGroupKey> elected_bands;

    /// True when a row that releases edges (the returning, the rehost, the slip or the merge and split row) is armed.
    bool cutsEdges() const { return returning_row || rehost_row || slip_row || merge_split_row; }
    /// True when a row that reads the memory of earlier trees (the returning or the slip row) is armed.
    bool remembersTrees() const { return returning_row || slip_row; }

    // The releasing rows, filled only with a row armed.
    /// The cut releases of this election, in election order (one per released edge).
    std::vector<ChainReleaseObs> releases;
    /// (satellite, signal) of every satellite of a moved side -> its release (an index into @ref releases).
    std::map<std::pair<std::string, std::string>, std::size_t> release_sats;
    /// Every receiver band of a moved side -> its release.
    std::map<ChainStationBand, std::size_t> release_rx;
    /// The restored pinned lives this election judged ended (station, ambiguity key, why), for the one line that names
    /// them; filled only at the first election after a resume that restored them.
    std::vector<std::string>    restored_ended;
    /// The vertices of this election's trees, for the memory of the next: ambiguity keys, and receiver bands.
    std::set<std::string>       new_seen_sats;
    std::set<ChainStationBand>  new_seen_rx;
    /// (band, station name) of every component root of the last election: a receiver some satellite of the band
    /// remembers as its root.
    std::set<std::pair<ChainGroupKey, std::string>> prev_roots;

    // The root row, filled only with the row armed.
    /// (band, old root name) -> the component of the band's family that keeps that old root (rebuilt at the start of
    /// each band).
    std::map<std::pair<ChainGroupKey, std::string>, const ChainComponentPlan*> root_keepers;
    /// Every datum receiver band the row pinned or kept pinned -> its target (m); replaces
    /// @c StationSignalState::eq34_root_rpb_target (keyed by the band's chainRpbKey) after the election.
    std::map<ChainStationBand, double> new_root_targets;
    /// (band, datum receiver roster index) -> the old root the receiver's handover was pinned against.  Read by the
    /// satellite edges below that receiver.
    std::map<std::pair<ChainGroupKey, std::size_t>, std::string> root_handed;

    // The level row (network.ring_fix.level_agreement), filled only with a move asked of this election.
    std::map<std::string, RingFixLevelMove> level_now;   ///< Satellite -> its move, for every move this election can take.
    std::map<std::string, int>              level_arc;   ///< Satellite -> the chosen arc in the family's graph (one family at a time).

    // The merge and split row, filled only with the row armed.
    /// Ambiguity key of every satellite of this election's trees -> its component's datum receiver;
    /// replaces @c SatSignalState::eq34_tree_root after the election.
    std::map<std::string, std::string> new_tree_root_sats;
    /// Every receiver band of this election's trees -> its component's datum receiver; replaces
    /// @c StationSignalState::eq34_tree_root after the election.
    std::map<ChainStationBand, std::string> new_tree_root_rx;
};

/// The coverage count of a station in a constellation (0 when unknown).
int chainCoverage(const ChainElection& el, System sys, std::size_t i) {
    const auto it = el.cnd.cover.find(rinexLetter(sys));
    if (it == el.cnd.cover.end()) return 0;
    const auto jt = it->second.find(i);
    return jt == it->second.end() ? 0 : jt->second;
}

/// True when arc (station @p ri, ambiguity key @p amb) is in this epoch's free-epoch latch (the relevel drain's freed
/// arcs): the one test of the latch for the election's rows and readers.
bool chainArcLatched(const ChainElection& el, std::size_t ri, const std::string& amb) {
    return el.events.slip.relevel.free_ambs.count({static_cast<int>(ri), amb}) != 0;
}

/// The latch test of one signal of a ring-fix link (chainArcLatched).
bool chainArcLatched(const ChainElection& el, int station, const std::string& sat, const std::string& signal) {
    return chainArcLatched(el, static_cast<std::size_t>(station), StateKeys::makeAmbiguityKey(sat, signal));
}

/// True when a ring-fix link can carry its held integer into the election: held, its residual monitor not tripped,
/// and neither of its two signals latched this epoch.  The one rule of the held-first walk (chainHeldArcs), the
/// cascade's leads (chainCascadeLead) and the rehost row's keep (chainHeldInteger).
bool chainHeldLinkUsable(const ChainElection& el, const RingFixLinkId& id, const RingFixLink& L) {
    return L.held && !L.monitor_trip && !chainArcLatched(el, id.station, id.sat, id.sig1)
        && !chainArcLatched(el, id.station, id.sat, id.sig2);
}

/// The two keys of a tree edge's satellite end.  The arc's own ambiguity key names the station's
/// ambiguity column and what is keyed by it (the latch, the carries, the pins, the previous target, the pin life, the
/// sigma scale); the satellite band's key names the band's state (the satellite's anchor, root and tree memory).  They
/// are equal while every arc carries its band's signal, as after the phase-family intake's rename; a member of a
/// family that keeps its own arc name has distinct keys.
struct ChainEdgeKeys {
    std::string arc;          ///< The arc's own ambiguity key ("E05_L1X").
    std::string arc_signal;   ///< The arc's own phase signal ("L1X").
    std::string band;         ///< The satellite band's key: the satellite and the band's identity signal ("E05_L1C").
};

/// The keys of the edge (station @p ri, satellite @p sat) on @p band: the arc's from the census, else the band's.
ChainEdgeKeys chainEdgeKeys(const ChainElection& el, const ChainBand& band, std::size_t ri, const std::string& sat) {
    ChainEdgeKeys k;
    k.band = StateKeys::makeAmbiguityKey(sat, band.signal);
    const auto it = el.arc_keys.find({band.key, ri, sat});
    if (it != el.arc_keys.end()) {
        k.arc = it->second.first;
        k.arc_signal = it->second.second;
    } else {
        k.arc = k.band;
        k.arc_signal = band.signal;
    }
    return k;
}

/// The band of an arc's phase signal: its family's identity for a member of network.phase_families, the signal itself
/// otherwise.  The one map from an arc to its band in the election.
std::string chainBandSignalOf(const ChainElection& el, System sys, const std::string& arc_signal) {
    return phaseFamilyCodeOf(el.ctx.roster.phase_families, sys, arc_signal);
}

/// The arc signals that stand for a band at a station, in the order they are tried: the band's own signal, then each
/// member of its family (network.phase_families).  The inverse of chainBandSignalOf, for an arc the census does not
/// name this epoch (a retained gap edge).
std::vector<std::string> chainArcSignalsOf(const ChainElection& el, System sys, const std::string& band_signal) {
    std::vector<std::string> out{band_signal};
    const std::optional<SignalId> s = SignalId::fromObsCode(sys, band_signal);
    if (!s) return out;
    for (const PhaseFamilyRow& r : el.ctx.roster.phase_families)
        if (r.identity == *s) out.push_back(r.member.obsCode(ObsType::Phase));
    return out;
}

/// The ring fix's link on arc (ri, sat) that has the band as one of its two signals, as this election reads it.
struct ChainHeldLink {
    const RingFixLinkId* id{nullptr};     ///< The link.
    long long            n{0};            ///< Its integer on the band (cycles); read only where it is usable.
    double               decided_s{-1.0}; ///< When it was decided (continuous GPS seconds, the carried values' clock).
    bool                 usable{false};   ///< Held, its monitor not tripped, no signal latched (chainHeldLinkUsable).
    bool                 checked{false};  ///< The evidence of a gap and of the near-null signature was asked for.
    RingFixEntryVerdict  verdict{RingFixEntryVerdict::NotHeld};   ///< Whether a new edge may take the integer (chainEntryStep, keep-carry's rule).
};

/// The link of arc (ri, sat) on @p band and whether a new tree edge may take its integer; none when the ring fix has
/// no link there.  It counts nothing: chainHeldInteger counts the check of a re-host, draftPinTarget reads the integer.
std::optional<ChainHeldLink> chainHeldLink(const ChainElection& el, const ChainBand& band, std::size_t ri,
                                           const std::string& sat) {
    const NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr) return std::nullopt;
    const int sta = static_cast<int>(ri);
    for (auto it = rf->links.lower_bound(RingFixLinkId{sta, sat, "", ""});
         it != rf->links.end() && it->first.station == sta && it->first.sat == sat; ++it) {
        const auto& [id, L] = *it;
        // A link's signals are its arcs'; the band's is its identity's.
        const bool first = chainBandSignalOf(el, band.key.sys, id.sig1) == band.signal;
        if (!first && chainBandSignalOf(el, band.key.sys, id.sig2) != band.signal) continue;
        ChainHeldLink h;
        h.id = &id;
        h.n = first ? L.n1 : L.n2;
        h.decided_s = L.decided_s;
        h.usable = chainHeldLinkUsable(el, id, L);
        h.checked = rf->entryGapChecked();   // entry_revalidate, or resume_response's gap part
        RingFixEntryEvidence ev;
        if (h.checked)
            if (const auto ke = rf->keep_evidence.find(id); ke != rf->keep_evidence.end()) ev = ke->second;
        ev.usable = h.usable;
        h.verdict = chainEntryStep(ChainEntryKind::KeepCarry, ev, h.checked, rf->nn_max_if_m);
        return h;
    }
    return std::nullopt;
}

/// True when this arc slipped this epoch: under the slip-aware election it is in the slip funnel, and
/// under the slip row it is in the free-epoch latch.  Both are complete by the ordering contract (every
/// PASS-A drain, signal integrity and measurement admission run before the election).  The key is
/// (station, ambiguity), the same as the C3c membership test, so the election and the DD-prior build
/// agree on which arcs are slipped.
bool chainArcSlipped(const ChainElection& el, std::size_t ri, const std::string& sat,
                     const std::string& sig) {
    if (!el.slip_aware && !el.slip_row) return false;
    const std::pair<int, std::string> key{static_cast<int>(ri), StateKeys::makeAmbiguityKey(sat, sig)};
    return (el.slip_aware && el.carry_slipped_ambs.count(key) != 0) || (el.slip_row && chainArcLatched(el, ri, key.second));
}

/// True when a requested cut of a tree edge names the arc (station @p ri, @p sat) of a pair family.  Requests come from
/// network.ring_fix.tree_edge_test "cut", .network_stop_test_level and .link_iono_screen.  The edge loses its seat on
/// both bands at this election (the slip row's de-seat path, cause tree_edge_split), and with no other route to its
/// child the slip row releases it.  False without a request.
bool chainArcCut(const ChainElection& el, const ChainFamily& fam, std::size_t ri, const std::string& sat) {
    const NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr || rf->tree_edge.requests.empty() || !fam.pair()) return false;
    for (const auto& [edge, req] : rf->tree_edge.requests) {
        if (std::get<0>(edge) != static_cast<int>(ri) || std::get<1>(edge) != sat) continue;
        for (const ChainBand& band : fam.bands)
            if (band.text == req.group) return true;
    }
    return false;
}

/// The elevation of satellite @p sat at station @p ri (degrees); -1e9 without one (unreachable for a live arc).
double chainArcElevation(const ChainElection& el, std::size_t ri, const std::string& sat) {
    const auto it = el.cnd.sat_el[ri].find(sat);
    return it == el.cnd.sat_el[ri].end() ? -1e9 : it->second;
}

/// Longevity score of arc (station ri, sat) (I4): higher means a longer expected life and so a
/// better new tree edge (fewer future deaths, fewer b_s re-references).  A rising arc (elevation
/// grew since last epoch, tracked in eq34_prev_el) will not set soon, so it is lifted above every
/// setting arc (+90 deg, one quadrant); within a class the higher elevation wins.  Low-elevation
/// setting arcs cause the churn and rank last.  Called only under the longevity election or the
/// held-first walk by life (network.ring_fix.held_first_by_life); eq34_prev_el is snapshotted under either.
///
/// Slip-aware: an arc that slipped this epoch is the worst new tree edge at any elevation.  As a
/// tree edge it invalidates every fundamental cycle that closes through it, so the whole dependent
/// chord set refloats instead of the one DD the slip affects.  It is demoted below every clean arc
/// (the clean band is [0,180]) and the ordering within the slipped set is kept, so that if the
/// graph leaves no alternative the completion picks the most durable slipped arc.  The score is
/// read once per arc and band and epoch, as the arc's durability in the family graph, so the
/// counter counts each slipped arc once per band and epoch.
double chainArcLife(ChainElection& el, std::size_t ri, const std::string& sat, const std::string& sig) {
    auto ei = el.cnd.sat_el[ri].find(sat);
    if (ei == el.cnd.sat_el[ri].end()) return -1e9;   // no elevation (unreachable for a live arc)
    const double elevation = ei->second;
    const double* pe = net::getLos(el.entities.los, static_cast<int>(ri), sat,
                                   &net::LosState::eq34_prev_el);
    const bool rising = (pe != nullptr && elevation > *pe + 1e-6);
    const double life = elevation + (rising ? 90.0 : 0.0);
    if (chainArcSlipped(el, ri, sat, sig)) {
        ++el.ctx.counters.eq34_slip_demoted;
        return life - 1000.0;
    }
    return life;
}

/// The component roots of the last election, for the returning, slip and root rows: a receiver that some satellite of a
/// band remembers as its root (eq34_sat_root) was a vertex of that band's tree, whichever tree.  Every
/// root has a satellite below it, so the satellites' memory names every root of the last election.
void collectPreviousRoots(ChainElection& el) {
    net::forEach(el.sig_rows, &net::SatSignalState::eq34_sat_root,
                 [&](const SatSignalId& id, const std::string& root) {
                     if (id.sat == SatId{} || id.signal == SignalId{}) return;   // a row that names no arc
                     el.prev_roots.insert({ChainGroupKey{id.sat.sys, net::signalKey(id.signal)}, root});
                 });
}

/// Group the ungated (sat, signal) keys of the present stations into (constellation, signal)
/// groups.  (sat, signal) is recovered from the phase-bias key value so the "sat_signal" '_'
/// split is unambiguous.
ChainGroups groupChainKeys(ChainElection& el) {
    ChainGroups groups;
    for (size_t i = 0; i < el.stations.size(); ++i) {
        if (!el.present[i]) continue;
        for (const auto& [amb, pbkey] : el.cnd.usable_keys[i]) {
            if (!el.cnd.union_keys.count(amb)) {                  // gated out
                ++el.chain_obs.gated_keys;
                continue;
            }
            const auto p = net::satPhaseBiasKey(pbkey);
            if (!p || p->sat == SatId{}) continue;
            const std::string pb_sat = net::satKey(p->sat);
            const ChainGroupKey key{ p->sat.sys, net::signalKey(p->signal) };
            groups.sats[key].insert(pb_sat);
            groups.arcs[key][i].push_back(pb_sat);
            // The arc's own key: the census's ambiguity key (its signal the arc's, the group's the band's).
            if (const std::optional<StateKeys::AmbiguityKeyParts> a = StateKeys::parseAmbiguityKey(amb))
                el.arc_keys[{key, i, pb_sat}] = {amb, a->signal};
        }
    }
    return groups;
}

/// The band of a group: its signal, rounding wavelength and keys.
ChainBand makeChainBand(System sys, const std::string& signal) {
    ChainBand band;
    band.signal = signal;
    // The pin-to-round and the seed-round apply to the CDMA constellations only: a GLONASS
    // (FDMA) or SBAS group keeps the unrounded target.
    band.roundable = sys == System::GPS || sys == System::Galileo
                  || sys == System::BeiDou || sys == System::QZSS;
    // The signal's carrier wavelength for that rounding, from the band digit alone as the
    // traits table declares it (BeiDou digit 1 is B1C there, where SignalId::band reads L1I as
    // B1I); 0 where the signal does not parse or the band is unknown.  No FDMA group is
    // rounded, so the slot is 0.
    if (band.roundable)
        if (const auto s = SignalId::fromObsCode(sys, signal))
            band.lambda_m = nominalWavelengthOfDigitM(sys, s->digit);
    band.key     = ChainGroupKey{sys, signal};
    band.rpb_key = chainRpbKey(band.key);
    band.text    = chainBandText(band.key);
    return band;
}

/// One constellation's families under configured pairs (network.phase_datum_eq34_family_pairs): each pair
/// whose two signals the constellation tracks is a family (its signals in signal-string order, as the knob
/// holds them), and every other signal a family of its own; in visit order, by each family's first signal.
/// The loader lets a signal belong to one pair at most.
std::vector<std::vector<std::string>> chainConfiguredFamilies(
    const std::vector<std::string>& signals, const std::vector<std::pair<std::string, std::string>>& pairs) {
    std::set<std::string> left(signals.begin(), signals.end());
    std::vector<std::vector<std::string>> out;
    for (const auto& [a, b] : pairs)
        if (left.count(a) != 0 && left.count(b) != 0) {
            out.push_back({a, b});
            left.erase(a);
            left.erase(b);
        }
    for (const std::string& s : left) out.push_back({s});
    std::sort(out.begin(), out.end(), [](const std::vector<std::string>& x, const std::vector<std::string>& y) {
        return x.front() < y.front();
    });
    return out;
}

/// One constellation's families this epoch, each the list of its bands' phase signals, in visit order.  With
/// the pair family off every signal is its own family, in signal-string order.  With it on, a constellation
/// that tracks exactly two phase signals of different bands forms one pair family of them; one that tracks
/// more than two forms the configured pairs it tracks (chainConfiguredFamilies) when the list names it; any
/// other is elected per signal this epoch.
std::vector<std::vector<std::string>> chainFamiliesOf(const ChainElection& el, System sys,
                                                      const std::vector<std::string>& signals) {
    if (el.pair_family && signals.size() == 2) {
        const auto a = SignalId::fromObsCode(sys, signals[0]);
        const auto b = SignalId::fromObsCode(sys, signals[1]);
        if (a && b && a->digit != b->digit) return {signals};
    }
    if (el.pair_family && signals.size() > 2) {
        const auto cp = el.ctx.knobs.eq34_family_pairs.find(sys);
        if (cp != el.ctx.knobs.eq34_family_pairs.end()) return chainConfiguredFamilies(signals, cp->second);
    }
    std::vector<std::vector<std::string>> out;
    for (const std::string& s : signals) out.push_back({s});
    return out;
}

/// The text of a family: "E:L1C/L5Q" for a pair, "E:L1C" for a family of one band.
std::string chainFamilyText(System sys, const std::vector<std::string>& signals) {
    std::string t = std::string(1, rinexLetter(sys)) + ":" + signals.front();
    if (signals.size() == 2) t += "/" + signals.back();
    return t;
}

/// Count one constellation's families of this epoch and name them in the log when they change, with the
/// signals elected per signal (network.phase_datum_eq34_family_pairs armed only; at most
/// kChainFamilyLineCap lines over the run).
void noteChainFamilies(ChainElection& el, System sys, const std::vector<std::vector<std::string>>& fams) {
    auto& c = el.ctx.counters;
    std::string text, pairs, singles;
    for (const std::vector<std::string>& sigs : fams) {
        const std::string f = chainFamilyText(sys, sigs);
        ++c.eq34_family_epochs[f];
        text += (text.empty() ? "" : " ") + f;
        if (sigs.size() == 2) pairs += (pairs.empty() ? "" : ", ") + f;
        else                  singles += (singles.empty() ? "" : " ") + sigs.front();
    }
    std::string& last = c.eq34_family_line[sys];
    if (text == last) return;
    last = text;
    if (c.eq34_family_lines >= kChainFamilyLineCap) return;
    ++c.eq34_family_lines;
    el.log->info("Network (eq34 family pairs): {} at TOW {:.0f}: {}{}{}.", systemName(sys),
                 std::fmod(el.now_s, 604800.0), pairs.empty() ? "no pair family" : "pair families " + pairs,
                 singles.empty() ? "" : "; elected per signal: ", singles);
}

/// Count one constellation-epoch under the pair family: seen, and when it holds a family of one band, elected per
/// signal, with its signal set and cause in the run-end tally.  The serial election is the only
/// writer; the run-end line is the only reader.
void notePairFallback(ChainElection& el, System sys, const std::vector<std::string>& signals, bool single) {
    auto& c = el.ctx.counters;
    ++c.eq34_pair_epochs_by_sys[sys];
    if (!single) return;
    ++c.eq34_pair_fallbacks;
    ++c.eq34_pair_fallbacks_by_sys[sys];
    const bool configured = el.ctx.knobs.eq34_family_pairs.count(sys) != 0;
    c.eq34_pair_fallback_sets.add({sys, signals, chainPairFallbackCause(sys, signals, configured)});
}

/// The families of this epoch, in visit order (RINEX letter, then each constellation's families in the
/// order chainFamiliesOf gives).  The pair family's counters count the families of two bands and the
/// constellation-epochs that hold a family of one band; with the configured pairs armed, the families are
/// also counted one by one and named in the log when they change.
std::vector<ChainFamily> formChainFamilies(ChainElection& el, const ChainGroups& groups) {
    std::vector<ChainFamily> families;
    const bool armed = !el.ctx.knobs.eq34_family_pairs.empty();   // network.phase_datum_eq34_family_pairs
    for (auto it = groups.sats.begin(); it != groups.sats.end();) {
        const System sys = it->first.sys;
        std::vector<std::string> signals;   // this constellation's, in signal-string order
        for (; it != groups.sats.end() && it->first.sys == sys; ++it) signals.push_back(it->first.signal);
        const std::vector<std::vector<std::string>> fams = chainFamiliesOf(el, sys, signals);
        bool single = false;
        for (const std::vector<std::string>& sigs : fams) {
            ChainFamily f;
            f.sys = sys;
            for (const std::string& s : sigs) f.bands.push_back(makeChainBand(sys, s));
            families.push_back(std::move(f));
            if (sigs.size() == 2) ++el.ctx.counters.eq34_pair_families;
            else                  single = true;
        }
        if (el.pair_family) notePairFallback(el, sys, signals, single);
        if (armed) noteChainFamilies(el, sys, fams);
    }
    return families;
}

/// A family's observation graph with the name lookups of its slots.
struct ChainGraph {
    arcgraph::ArcGraph        graph;
    std::map<std::string, int> slot_of_name;   ///< station name -> station slot
    std::map<std::string, int> slot_of_sat;    ///< satellite name -> satellite slot

    /// A station slot's roster index.
    size_t staIdx(int slot) const {
        return static_cast<size_t>(graph.stations[static_cast<size_t>(slot)].index);
    }
    /// A satellite slot's name.
    std::string satName(int slot) const { return graph.sats[static_cast<size_t>(slot)].str(); }
    /// The number of vertices (stations, then satellites).
    size_t nVertices() const { return graph.stations.size() + graph.sats.size(); }
};

/// The family's observation graph (network/ar/ArcGraph.hpp).  Station slots follow the roster
/// index (ascending) over every station with an arc on any of the family's bands, and satellite
/// slots the union of the bands' satellites in string order, the vertex order of the string
/// graph this replaced.  The rows follow band by band, each band's arcs station-major in
/// usable-key order, the order the components are united in; an arc both bands carry merges into
/// its first band's row.  Each row carries what the walk reads: the band's presence bit, its slip bit (the slip-aware
/// election, the slip row, a requested cut), its longevity score (the longevity election, or the held-first walk by
/// life), its elevation (highest first only) and the host verdict (hygiene's and the station verdict's).  A satellite name without a
/// canonical SatId is left out of the graph and warned about; none is expected, as the keys hold canonical names.
ChainGraph buildChainGraph(ChainElection& el, const ChainGroups& groups, const ChainFamily& fam) {
    std::set<std::string> sats;
    std::set<size_t> stations;
    for (const ChainBand& band : fam.bands) {
        const ChainGroupKey key{fam.sys, band.signal};
        const auto& band_sats = groups.sats.at(key);
        sats.insert(band_sats.begin(), band_sats.end());
        for (const auto& [i, slist] : groups.arcs.at(key)) stations.insert(i);
    }
    std::map<std::string, SatId> sat_id;   // the family's satellite name -> its id
    int n_noncanonical = 0;
    for (const auto& s : sats) {
        const std::optional<SatId> k = SatId::parse(s);
        if (k && k->str() == s) sat_id.emplace(s, *k);
        else                    ++n_noncanonical;
    }
    if (n_noncanonical > 0)
        el.log->warn("Network[eq34]: {} satellite name(s) of group {} have no canonical "
                     "SatId; their arcs are left out of the chain datum's graph.",
                     n_noncanonical, fam.label());
    std::vector<StationId> station_order;
    for (size_t i : stations) station_order.push_back(StationId{static_cast<int>(i)});
    std::vector<SatId> sat_order;
    for (const auto& [name, id] : sat_id) sat_order.push_back(id);
    std::vector<arcgraph::ArcRow> rows;
    for (std::size_t b = 0; b < fam.bands.size(); ++b) {
        const ChainBand& band = fam.bands[b];
        const auto bit = static_cast<std::uint8_t>(1u << b);
        for (const auto& [i, slist] : groups.arcs.at(ChainGroupKey{fam.sys, band.signal}))
            for (const auto& s : slist) {
                const auto id = sat_id.find(s);
                if (id == sat_id.end()) continue;
                arcgraph::ArcRow row;
                row.station       = StationId{static_cast<int>(i)};
                row.sat           = id->second;
                row.present       = bit;
                const ChainEdgeKeys k = chainEdgeKeys(el, band, i, s);   // the arc's slip, life and age are its own
                // A cut of the tree-edge test marks the arc on every band of the family, as a slip would.
                row.slipped       = (chainArcSlipped(el, i, s, k.arc_signal) || chainArcCut(el, fam, i, s)) ? bit : 0;
                row.durability    = (el.longevity || el.held_by_life) ? chainArcLife(el, i, s, k.arc_signal) : 0.0;
                row.elevation_deg = el.highest_first ? chainArcElevation(el, i, s) : 0.0;
                // A new edge at a station the verdict bars is refused in the first pass, as a hygiene-ineligible
                // host is; hygiene's own eligibility is read only while its refusal is in force.
                row.eligible_host = !el.any_barred ? el.hyg.eligibleHost(i, k.arc)
                                  : el.barred(i, fam.sys) ? false
                                  : (el.hyg.active && el.hyg.min_arc_ep > 0) ? el.hyg.eligibleHost(i, k.arc)
                                                                            : true;
                rows.push_back(row);
            }
    }
    arcgraph::ArcFamily family;
    family.sys = fam.sys;
    for (const ChainBand& band : fam.bands)
        if (const auto signal = SignalId::fromObsCode(fam.sys, band.signal)) family.bands.push_back(*signal);
    ChainGraph cg;
    cg.graph = arcgraph::buildArcGraph(family, station_order, sat_order, rows);
    for (int s = 0; s < static_cast<int>(cg.graph.stations.size()); ++s)
        cg.slot_of_name[el.stations[cg.staIdx(s)].name] = s;
    for (int k = 0; k < static_cast<int>(cg.graph.sats.size()); ++k) cg.slot_of_sat[cg.satName(k)] = k;
    return cg;
}

/// An incumbent tree edge that lost its seat because its arc slipped this epoch.
struct SlippedSeed {
    int  arc{-1};              ///< The arc.
    bool sat_is_child{true};   ///< It attached the satellite at the last election (else the station).
};

/// The incumbent tree arcs of a family, in seed order.
struct ChainSeeds {
    std::vector<int>              family;  ///< Every band's incumbent arcs: what the family's forest is seeded with.
    std::vector<std::vector<int>> band;    ///< Pair family only: per band, the arcs of that band's own maps (the band extension's seed).
    std::vector<std::vector<SlippedSeed>> slipped;   ///< Slip row only: per band, the edges of that band's maps that lost their seat.
};

/// The arc of a move of the re-attachment of untied satellites (network.ring_fix.reattach) for one satellite on one
/// band of a family: the chosen station's arc in this election's graph, when it exists and is not slipped on the
/// family's bands; -1 otherwise (no move, or nothing to take: the incumbent then stays).
int untiedMoveArc(const ChainElection& el, const ChainGraph& cg, const ChainFamily& fam, const std::string& signal,
                  const std::string& sat) {
    const NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr || !rf->reattach) return -1;
    const auto m = rf->untied_moves.find({signal, sat});
    if (m == rf->untied_moves.end() || m->second.station < 0) return -1;
    const auto ni = cg.slot_of_name.find(el.stations[static_cast<std::size_t>(m->second.station)].name);
    const auto ki = cg.slot_of_sat.find(sat);
    if (ni == cg.slot_of_name.end() || ki == cg.slot_of_sat.end()) return -1;
    const int arc = arcgraph::arcIndex(cg.graph, ni->second, ki->second);
    if (arc < 0 || arcgraph::slippedIn(cg.graph, arc, fam.mask())) return -1;
    return arc;
}

/// The moves the level agreement asks of this election for one family (network.ring_fix.level_agreement): each that can be
/// taken in both bands goes to @c level_now with its arc; any other is recorded as missed with its cause.  A move can be
/// taken when its link is an arc of this election's graph on both bands, not slipped, its station not barred, and both bands'
/// floats are carried.
void takeLevelMoves(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg) {
    el.level_arc.clear();
    NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr || !rf->level.on || rf->level.moves.empty() || !fam.pair()) return;
    RingFixLevelAgreement& L = rf->level;
    for (auto it = L.moves.begin(); it != L.moves.end();) {
        const std::string& sat = it->first;
        const RingFixLevelMove& m = it->second;
        const bool mine = systemOfSat(sat) == fam.sys && fam.bands.size() == 2
                       && ((fam.bands[0].signal == m.sig1 && fam.bands[1].signal == m.sig2)
                           || (fam.bands[0].signal == m.sig2 && fam.bands[1].signal == m.sig1));
        if (!mine) { ++it; continue; }
        const char* cause = nullptr;
        int arc = -1;
        if (m.station < 0 || static_cast<std::size_t>(m.station) >= el.stations.size()) {
            cause = "station_unknown";
        } else {
            const auto ni = cg.slot_of_name.find(el.stations[static_cast<std::size_t>(m.station)].name);
            const auto ki = cg.slot_of_sat.find(sat);
            if (ni != cg.slot_of_name.end() && ki != cg.slot_of_sat.end()) arc = arcgraph::arcIndex(cg.graph, ni->second, ki->second);
            if (arc < 0 || cg.graph.rows[static_cast<std::size_t>(arc)].present != fam.mask()) cause = "no_arc";
            else if (arcgraph::slippedIn(cg.graph, arc, fam.mask())) cause = "slipped";
            else if (el.barred(static_cast<std::size_t>(m.station), fam.sys)) cause = "station_barred";
            else
                for (const ChainBand& band : fam.bands) {
                    const ChainEdgeKeys k = chainEdgeKeys(el, band, static_cast<std::size_t>(m.station), sat);
                    const LocalCarry* lc = net::getArc(el.entities.arcs, std::make_tuple(m.station, sat, k.arc_signal), &net::ArcState::amb);
                    if (lc == nullptr || !std::isfinite(lc->value_abs) || !(band.lambda_m > 0.0)) cause = "no_carry";
                    else if (chainArcLatched(el, static_cast<std::size_t>(m.station), k.arc)) cause = "freed";
                }
        }
        if (cause != nullptr) {
            for (const std::string& sig : {m.sig1, m.sig2}) L.outcomes.push_back({m.family, sat, sig, m.station, false, 0.0, cause});
            L.counters.missed += 2;
        } else {
            el.level_arc[sat] = arc;
            el.level_now[sat] = m;
        }
        it = L.moves.erase(it);
    }
}

/// Whether a station's edge to its parent satellite is given up with that satellite's move: a held link ties its branch to
/// the rest of the network (ringFixLevelUnseat).
bool levelUnseats(const ChainElection& el, const std::string& sat, int station) {
    if (el.level_arc.count(sat) == 0) return false;
    return el.level_now.at(sat).unseat.count(station) != 0;
}

/// Sticky-tree seed (spec D2 step 3): the incumbent tree edges (satellite-side parents in
/// anchor_incumbent, one per (satellite, signal); receiver-side parents in eq34_rx_parent, one per
/// station and band ("G|L1C")) that are still live this epoch (the station is in the
/// family's arcs and still tracks the satellite).  Both maps are replaced wholesale each
/// election, so together they hold last epoch's tree with each edge in one map.  Any live subset
/// of a tree is a forest, so seeding it cannot close a cycle.  The seed is a list of the graph's
/// arcs in seed order: for each band in turn, its anchor_incumbent arcs, then its receiver
/// parents in station-name order.
///
/// Slip-aware: a slipped incumbent loses its sticky seed.  The incumbent queue drains before the
/// new-edge walk, so a seeded edge is in effect unconditional, and an incumbent that slipped this
/// epoch should leave the tree: every chord whose fundamental cycle runs through it is lost with
/// it.  Dropping the seed does not discard the edge; it moves it to the new-edge walk, where the
/// first pass refuses it (and arcLife ranks it last under longevity), so it is re-admitted only
/// if the component has no other route to the vertex.  The resulting mass refloat is then forced
/// by the topology.  In a pair family an arc is slipped when either band's integer may have
/// changed, an arc named by both bands' maps is seeded and counted once, and a de-seeded arc
/// counts once however many maps named it.  In a one-band family every map entry counts.
ChainSeeds seedIncumbents(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg) {
    ChainSeeds seeds;
    seeds.band.resize(fam.bands.size());
    seeds.slipped.resize(fam.bands.size());
    std::set<int> in_family, deseeded;
    for (std::size_t b = 0; b < fam.bands.size(); ++b) {
        const ChainBand& band = fam.bands[b];
        std::set<int> in_band;
        const auto seedEdge = [&](const std::string& sta, const std::string& sat, bool sat_is_child) {
            const auto ni = cg.slot_of_name.find(sta);
            const auto ki = cg.slot_of_sat.find(sat);
            if (ni == cg.slot_of_name.end() || ki == cg.slot_of_sat.end()) return;
            const int arc = arcgraph::arcIndex(cg.graph, ni->second, ki->second);
            if (arc < 0) return;
            if (arcgraph::slippedIn(cg.graph, arc, fam.mask())) {
                if (!fam.pair() || deseeded.insert(arc).second) ++el.ctx.counters.eq34_slip_deseeded;
                if (el.slip_row) seeds.slipped[b].push_back(SlippedSeed{arc, sat_is_child});
                return;
            }
            if (!fam.pair()) { seeds.family.push_back(arc); return; }
            if (in_band.insert(arc).second) seeds.band[b].push_back(arc);
            if (in_family.insert(arc).second) seeds.family.push_back(arc);
        };
        for (const auto& [sid, srow] : el.sig_rows) {
            if (!srow.anchor_incumbent) continue;
            const std::string& sta = *srow.anchor_incumbent;
            if (sid.sat == SatId{} || sid.signal == SignalId{}) continue;   // a row that names no arc
            if (sid.sat.sys != fam.sys || net::signalKey(sid.signal) != band.signal) continue;
            // The station verdict's bar: a satellite hosted by a barred station is not seeded there.
            if (el.any_barred) {
                const auto bi = el.chain_index_of.find(sta);
                if (bi != el.chain_index_of.end() && el.barred(static_cast<std::size_t>(bi->second), fam.sys)) {
                    ++el.ctx.counters.sv_host_barred;
                    continue;
                }
            }
            // The re-attachment (network.ring_fix.reattach): a move's chosen arc replaces the satellite's incumbent.
            if (untiedMoveArc(el, cg, fam, band.signal, net::satKey(sid.sat)) >= 0) continue;
            if (!el.level_arc.empty() && el.level_arc.count(net::satKey(sid.sat)) != 0) continue;   // the level row's move
            seedEdge(sta, net::satKey(sid.sat), true);
        }
        // The receiver-side parents of this band, in station-name order (O3: the order of the
        // "<name>|<c>|<sigma>" keys they had).
        net::byStationName(el.entities.stations, el.entities.names,
                           [&](const StationId& id, const net::StationState&) {
            const std::string* sat = net::get(el.entities.stations, id, &net::StationState::signals, band.text,
                                              &net::StationSignalState::eq34_rx_parent);
            if (sat && !el.level_arc.empty() && levelUnseats(el, *sat, id.index)) {
                if (b == 0) ++el.ctx.carry.ring_fix->level.counters.unseated;
                return;
            }
            if (sat) seedEdge(el.entities.names.names[id.index], *sat, false);
        });
    }
    return seeds;
}

/// The datum receiver r1 of a component, from the bands it is elected over: the configured
/// receiver; else the per-component sticky vote; else the remembered datum receiver of the first
/// band that has one, if it names a station of the component; else the highest coverage.  The vote: the
/// component's satellites remember last epoch's root (eq34_sat_root, per band); the station most
/// of them remember is re-elected if it is still in this component (every band of the family
/// votes, so a satellite votes once per band).  The group-level datum_rx slot remembers only the
/// largest component's r1, so without this vote small fragments would re-elect by coverage every
/// epoch, each change a full fragment re-level.  Vote ties break by station name.
std::size_t electDatumReceiver(const ChainElection& el, System sys, const ChainBand* bands,
                               std::size_t n_bands, const std::vector<size_t>& all_rx,
                               const std::vector<std::string>& comp_sats) {
    // The station verdict's bar: the election runs over the component's stations the verdict does not bar,
    // unless it bars them all.
    std::vector<size_t> unbarred;
    if (el.any_barred || !el.root_barred.empty())
        for (size_t i : all_rx)
            if (!el.barredAsRoot(i, sys)) unbarred.push_back(i);
    const bool use_unbarred = !unbarred.empty() && unbarred.size() < all_rx.size();
    if (use_unbarred) ++el.ctx.counters.sv_root_barred;
    const std::vector<size_t>& rx_list = use_unbarred ? unbarred : all_rx;
    std::size_t r1 = kNoReceiver;
    if (!el.pref_rx.empty())
        for (size_t i : rx_list)
            if (el.stations[i].name == el.pref_rx) { r1 = i; break; }
    if (r1 == kNoReceiver) {
        std::map<std::string, int> root_votes;
        for (std::size_t b = 0; b < n_bands; ++b)
            for (const auto& s : comp_sats) {
                const std::string* rt = net::getSig(el.sig_rows,
                                                    StateKeys::makeAmbiguityKey(s, bands[b].signal),
                                                    &net::SatSignalState::eq34_sat_root);
                if (rt != nullptr) ++root_votes[*rt];
            }
        int best_v = 0; std::string best_name;
        for (const auto& [nm, v] : root_votes)
            if (v > best_v || (v == best_v && nm < best_name)) {
                best_v = v; best_name = nm;
            }
        if (best_v > 0)
            for (size_t i : rx_list)
                if (el.stations[i].name == best_name) { r1 = i; break; }
    }
    for (std::size_t b = 0; b < n_bands && r1 == kNoReceiver; ++b) {
        const std::string* drx = net::get(el.entities.constellations, sys,
                                          &net::ConstellationState::channels, bands[b].signal,
                                          &net::ChannelState::datum_rx);
        if (drx == nullptr) continue;
        for (size_t i : rx_list)
            if (el.stations[i].name == *drx) { r1 = i; break; }
        break;   // the first band that has one decides; a receiver outside this component leaves it to the coverage
    }
    if (r1 == kNoReceiver) {
        int best = -1;
        for (size_t i : rx_list) {
            const int cv = chainCoverage(el, sys, i);
            if (cv > best
                || (cv == best && el.stations[i].name < el.stations[r1].name)) {
                best = cv; r1 = i;
            }
        }
    }
    return r1;
}

/// One component with its elected datum receiver and its grown forest: what a band records.
struct ChainComponentPlan {
    std::size_t              r1{kNoReceiver};  ///< The datum receiver (roster index).
    std::vector<size_t>      rx_list;          ///< The component's stations (ascending roster index, as their slots are).
    std::vector<std::string> sats;             ///< Its satellites (string order).
    std::vector<int>         vertices;         ///< Its vertices: the station slots, then the satellite slots.
    std::vector<int>         bridged;          ///< Satellite slots grounded by a pin bridge (one-band family only).
    std::vector<int>         roots;            ///< The forest's roots, as vertices: r1, then the bridged satellites.
    arcgraph::SpanningForest forest;           ///< The spanning forest of the component.
};

/// The satellites of a component whose gauge a pin-bridge row realizes on the shared side
/// (eq34 reattach hygiene): a bridged satellite enters the walk already grounded, with no
/// parent edge and no ambiguity pin, and the walk may pass through it to reach receivers.  The
/// pair family never has one (the loader refuses the combination), so its trees are rooted at
/// the datum receiver alone.
std::vector<int> bridgedSlots(const ChainElection& el, const ChainFamily& fam, const ChainGraph& cg,
                              const arcgraph::Component& comp) {
    std::vector<int> slots;
    if (fam.pair() || !el.hyg.active || el.hyg.bridged.empty()) return slots;
    for (int k : comp.sats)
        if (el.hyg.isBridged(StateKeys::makeAmbiguityKey(cg.satName(k), fam.bands[0].signal)))
            slots.push_back(k);
    return slots;
}

/// Elect the datum receiver of a component and grow its spanning forest (the sticky two-queue
/// BFS of arcgraph::growChainForest from the roots).  The incumbent queue drains completely
/// before any new graph edge is explored, so a surviving old subtree, even one detached upstream,
/// is re-attached through its own old edges (one new edge per detached fragment) and is not
/// re-wired vertex by vertex: a tree-edge pin moves only when its arc died or lost its seat (a slip, under slip-aware
/// election or the slip row; a cut; a barred host; an untied move; a lead arc).  Pure: it writes nothing the pins read.
///
/// @param bands   The bands the component is elected over (the family's, or a band-only
///                component's single band).
/// @param n_bands How many.
/// @return The plan, or none when the component has no station to elect (unreachable).
std::optional<ChainComponentPlan> planChainComponent(const ChainElection& el, const ChainFamily& fam,
                                                     const ChainGraph& cg, const arcgraph::Component& comp,
                                                     const ChainBand* bands, std::size_t n_bands,
                                                     const std::vector<int>& incumbent_arcs,
                                                     const arcgraph::ForestRules& rules,
                                                     const std::vector<int>& chain_rank,
                                                     const std::vector<int>& station_rank) {
    ChainComponentPlan plan;
    // The component's stations (ascending roster index, as their slots are) and satellites
    // (string order).
    for (int s : comp.stations) plan.rx_list.push_back(cg.staIdx(s));
    for (int k : comp.sats) plan.sats.push_back(cg.satName(k));
    plan.r1 = electDatumReceiver(el, fam.sys, bands, n_bands, plan.rx_list, plan.sats);
    if (plan.r1 == kNoReceiver) return std::nullopt;   // empty (unreachable)
    for (int s : comp.stations) plan.vertices.push_back(arcgraph::stationVertex(cg.graph, s));
    for (int k : comp.sats) plan.vertices.push_back(arcgraph::satVertex(cg.graph, k));
    const int r1_slot = comp.stations[static_cast<size_t>(
        std::find(plan.rx_list.begin(), plan.rx_list.end(), plan.r1) - plan.rx_list.begin())];
    // eq34 reattach hygiene INC-2: the spanning structure is a forest rooted at {r1} and the
    // bridged satellites, and the rank arithmetic still closes: 1 RPB pin + B bridge rows
    // + (n_c + m_c - 1 - B) tree edges = n_c + m_c.  Bridge rows are counted as pins for that
    // cross-check.
    plan.roots.push_back(arcgraph::stationVertex(cg.graph, r1_slot));
    plan.bridged = bridgedSlots(el, fam, cg, comp);
    for (int k : plan.bridged) plan.roots.push_back(arcgraph::satVertex(cg.graph, k));
    plan.forest = arcgraph::growChainForest(cg.graph, comp, plan.roots, incumbent_arcs, rules,
                                            chain_rank, station_rank);
    return plan;
}

/// A family's components with their plans, and the datum receiver of its largest component.
struct ChainFamilyPlan {
    std::vector<ChainComponentPlan> comps;          ///< In component order (the order of their root satellites).
    std::string                     best_datum_rx;  ///< The datum receiver of the largest component (the first on a tie).
};

/// The rules of the walk's new edges.  A new tree edge is grown only onto an arc whose ambiguity
/// has converged (age >= eq34_anchor_min_arc_ep; INC-1).  The walk runs twice: the first pass
/// admits eligible edges only, so a mature host wins over a fresh one regardless of the
/// longevity rank order; if that leaves vertices unreachable (their only connection to the
/// component runs through a fresh arc), the second pass admits everything and counts each
/// unavoidable cold pin.  The incumbent queue is not filtered: keeping the incumbent is not a
/// reattach, and blocking it would cause the handover this rule is meant to prevent.
/// Slip-aware, or with the slip row armed: a slipped arc is refused in the first pass on the same terms as a cold
/// host, and admitted in the second.  The refusal is a rule of its own, not only the arcLife ranking, because
/// arcLife orders the walk's own new edges only under the longevity election; relying on it would leave slip
/// avoidance inactive wherever longevity is off (its default).  Avoiding a slipped tree edge is a
/// correctness preference, not a longevity heuristic.  Without this refusal, de-seeding an
/// incumbent would be worse than no action: the walk would hand the edge straight back and pay a
/// datum handover for it.  Under longevity a receiver tries its longest-lived satellites first,
/// and a satellite its most durable tracker (highest per-constellation coverage, the robust
/// receiver of spec D2 step 3, then the arc's own longevity); off, the legacy satellite-name and
/// station-index orders.
/// Highest first: a new edge is the highest link on offer from the whole hung part, under the same
/// refusals and after the incumbent and held arcs.
arcgraph::ForestRules chainForestRules(const ChainElection& el, std::uint8_t band_mask) {
    arcgraph::ForestRules rules;
    rules.band_mask               = band_mask;
    rules.refuse_ineligible_first = (el.hyg.active && el.hyg.min_arc_ep > 0) || el.any_barred;
    rules.refuse_slipped_first    = el.slip_aware || el.slip_row;
    rules.by_durability           = el.longevity;
    rules.held_by_life            = el.held_by_life;
    rules.highest_first           = el.highest_first;
    return rules;
}

/// The arcs of a family's graph whose integers the ring fix holds (network.ring_fix.held_first): a
/// held link not latched this epoch, its monitor not tripped, on the family's bands.  The walk tries
/// them first whenever a vertex needs a new edge, so a re-attachment keeps the held integers' frame.
/// Empty without the option (the walk as built).
std::vector<char> chainHeldArcs(const ChainElection& el, const ChainFamily& fam, const ChainGraph& cg) {
    std::vector<char> held;
    const NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr || !rf->held_first) return held;
    std::set<std::string> fam_sigs;
    for (const ChainBand& b : fam.bands) fam_sigs.insert(b.signal);
    std::set<std::pair<std::size_t, std::string>> ok;   // (station index, satellite)
    for (const auto& [id, L] : rf->links) {
        // A link's signals are its arcs'; the family's are its bands'.
        if (!fam_sigs.count(chainBandSignalOf(el, fam.sys, id.sig1))
            && !fam_sigs.count(chainBandSignalOf(el, fam.sys, id.sig2)))
            continue;
        if (!chainHeldLinkUsable(el, id, L)) continue;
        ok.insert({static_cast<std::size_t>(id.station), id.sat});
    }
    if (ok.empty()) return held;
    held.assign(cg.graph.rows.size(), 0);
    bool any = false;
    for (std::size_t a = 0; a < cg.graph.rows.size(); ++a)
        if (ok.count({cg.staIdx(cg.graph.row_station[a]), cg.satName(cg.graph.row_sat[a])}) != 0) held[a] = 1, any = true;
    if (!any) held.clear();   // no held arc in this family's graph: the walk as built
    return held;
}

/// The arcs of a family's graph that are tree edges of one band of its constellation: at this election when that
/// band was elected already (this_epoch_anchor and new_rx_parent), else at the last election (anchor_incumbent and
/// eq34_rx_parent).  Per arc of @p cg: 1 for a tree edge.
std::vector<char> chainBandTreeArcs(const ChainElection& el, const ChainGraph& cg, System sys,
                                    const std::string& signal) {
    std::vector<char> tree(cg.graph.rows.size(), 0);
    const ChainGroupKey band{sys, signal};
    const std::string cell = chainBandText(band);
    const bool now = el.elected_bands.count(band) != 0;
    const auto mark = [&](int s, int k) {
        const int arc = arcgraph::arcIndex(cg.graph, s, k);
        if (arc >= 0) tree[static_cast<std::size_t>(arc)] = 1;
    };
    // The satellite-side edges: each satellite's parent station.
    for (int k = 0; k < static_cast<int>(cg.graph.sats.size()); ++k) {
        const std::string band_amb = StateKeys::makeAmbiguityKey(cg.satName(k), signal);
        const std::string* sta = nullptr;
        if (now) {
            const auto it = el.this_epoch_anchor.find(band_amb);
            if (it != el.this_epoch_anchor.end()) sta = &it->second;
        } else {
            sta = net::getSig(el.sig_rows, band_amb, &net::SatSignalState::anchor_incumbent);
        }
        if (sta == nullptr) continue;
        if (const auto ni = cg.slot_of_name.find(*sta); ni != cg.slot_of_name.end()) mark(ni->second, k);
    }
    // The receiver-side edges: each station's parent satellite.
    for (int s = 0; s < static_cast<int>(cg.graph.stations.size()); ++s) {
        const std::size_t ri = cg.staIdx(s);
        const std::string* sat = nullptr;
        if (now) {
            const auto it = el.new_rx_parent.find(ChainStationBand{static_cast<int>(ri), band});
            if (it != el.new_rx_parent.end()) sat = &it->second;
        } else {
            sat = net::get(el.entities.stations, StationId{static_cast<int>(ri)}, &net::StationState::signals, cell,
                           &net::StationSignalState::eq34_rx_parent);
        }
        if (sat == nullptr) continue;
        if (const auto ki = cg.slot_of_sat.find(*sat); ki != cg.slot_of_sat.end()) mark(s, ki->second);
    }
    return tree;
}

/// A cascade's third band grown on its pair's forest (network.ring_fix.cascade_tree): the cascade, and the lead rank
/// of every arc of the band's graph.
struct ChainCascadeLead {
    const RingFixCascade* cascade{nullptr};   ///< The cascade whose third band the family is (null: none).
    std::vector<char>     rank;               ///< Per arc: its lead rank (ringFixCascadeLeadRank); empty: no lead arc.
};

/// The lead ranks of a family that is the one band of a cascade's third signal, with the option armed: per arc,
/// whether it is a tree edge of both bands of the cascade's pair (chainBandTreeArcs), a link the pair holds (held, its
/// monitor not tripped, neither signal freed this epoch), an incumbent of the band (the seed), slipped on the band, and
/// an eligible host.  Empty otherwise.
ChainCascadeLead chainCascadeLead(const ChainElection& el, const ChainFamily& fam, const ChainGraph& cg,
                                  const ChainSeeds& seeds) {
    ChainCascadeLead lead;
    const NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr || !rf->cascade_tree || fam.bands.size() != 1) return lead;
    const std::string ck = constellationKey(fam.sys);
    for (const RingFixCascade& c : rf->cascades)
        if (c.ck == ck && c.s3 == fam.bands[0].signal) lead.cascade = &c;
    if (lead.cascade == nullptr) return lead;
    const RingFixCascade& c = *lead.cascade;
    const std::size_t n_arcs = cg.graph.rows.size();
    const std::vector<char> tree1 = chainBandTreeArcs(el, cg, fam.sys, c.s1);
    const std::vector<char> tree2 = chainBandTreeArcs(el, cg, fam.sys, c.s2);
    std::vector<char> held(n_arcs, 0);
    for (const auto& [id, L] : rf->links) {
        if (chainBandSignalOf(el, fam.sys, id.sig1) != c.s1 || chainBandSignalOf(el, fam.sys, id.sig2) != c.s2
            || id.sat.empty() || id.sat[0] != c.letter)
            continue;
        if (!chainHeldLinkUsable(el, id, L)) continue;
        const auto ni = cg.slot_of_name.find(el.stations[static_cast<std::size_t>(id.station)].name);
        const auto ki = cg.slot_of_sat.find(id.sat);
        if (ni == cg.slot_of_name.end() || ki == cg.slot_of_sat.end()) continue;
        const int arc = arcgraph::arcIndex(cg.graph, ni->second, ki->second);
        if (arc >= 0) held[static_cast<std::size_t>(arc)] = 1;
    }
    std::vector<char> incumbent(n_arcs, 0);
    for (int a : seeds.family)
        if (a >= 0 && static_cast<std::size_t>(a) < n_arcs) incumbent[static_cast<std::size_t>(a)] = 1;
    lead.rank.assign(n_arcs, 0);
    bool any = false;
    for (std::size_t a = 0; a < n_arcs; ++a) {
        const int r = ringFixCascadeLeadRank(tree1[a] != 0 && tree2[a] != 0, held[a] != 0, incumbent[a] != 0,
                                            arcgraph::slippedIn(cg.graph, static_cast<int>(a), fam.mask()),
                                            cg.graph.rows[a].eligible_host);
        lead.rank[a] = static_cast<char>(r);
        any = any || r > 0;
    }
    if (!any) lead.rank.clear();   // no lead arc: the walk as built
    return lead;
}

/// The third band's tree edges of this election by how the walk took them, into the cascade's run counters.  A lead
/// arc of the re-attachment (@p untied_arcs, rank 1 like a pair tree edge) is counted with the other edges, not as a
/// pair tree edge: one lead kind per mechanism.
void tallyCascadeTree(ChainElection& el, const RingFixCascade& c, const ChainFamilyPlan& plan,
                      const std::set<int>& untied_arcs) {
    long long pair = 0, held = 0, other = 0;
    for (const ChainComponentPlan& cp : plan.comps)
        for (const arcgraph::TreeEdge& e : cp.forest.edges) {
            if (e.lead == 1 && untied_arcs.count(e.arc) == 0) ++pair;
            else if (e.lead >= 2)                             ++held;
            else                                              ++other;
        }
    ringFixCountCascadeTree(*el.ctx.carry.ring_fix, c, pair, held, other);
}

/// The family's components, each with its datum receiver and forest, in component order.  The
/// connected components come in the order of their roots: under the shared link rule (a station
/// is united under a satellite, arc by arc) every root is a satellite, so the components come in
/// the string order of their root satellites; chainVertexRank also orders the second pass's
/// frontier (receivers by the decimal string of their roster index, then satellites).  With
/// @p lead_rank (a cascade's third band on its pair's forest, untied moves) the walk takes the lead arcs first.
ChainFamilyPlan planChainFamily(const ChainElection& el, const ChainFamily& fam, const ChainGraph& cg,
                                const ChainSeeds& seeds, const std::vector<int>& chain_rank,
                                const std::vector<int>& station_rank, const std::vector<char>& lead_rank) {
    ChainFamilyPlan fp;
    arcgraph::ForestRules rules = chainForestRules(el, fam.mask());
    const std::vector<char> held = chainHeldArcs(el, fam, cg);
    if (!held.empty()) rules.held_arcs = &held;
    if (!lead_rank.empty()) rules.lead_rank = &lead_rank;
    std::size_t best_comp = 0;
    for (const arcgraph::Component& comp : arcgraph::arcComponents(cg.graph, fam.mask(), chain_rank)) {
        std::optional<ChainComponentPlan> plan =
            planChainComponent(el, fam, cg, comp, fam.bands.data(), fam.bands.size(), seeds.family,
                               rules, chain_rank, station_rank);
        if (!plan) continue;
        if (plan->rx_list.size() > best_comp) {
            best_comp = plan->rx_list.size();
            fp.best_datum_rx = el.stations[plan->r1].name;
        }
        fp.comps.push_back(std::move(*plan));
    }
    return fp;
}

/// One tree edge as the shift walk consumes it: the attached vertex, its parent and the pin's frame
/// step.  pinmove = this pin's exact displacement of its pinned float vs last epoch's frame;
/// known = false where the step is not computable (a re-pin without a carry; a root handover,
/// a common fractional step that no integer transform can express); shiftable = the step came
/// from the new host's own state and may be S-transformed even with the global carry-shift knob
/// off (always false unless the seed-round re-host frame is armed); release = an event row released this edge
/// (release_row says which), so the attached vertex and its subtree are the moved side of a cut release.
struct TreeStep {
    int    child{-1};      ///< The attached vertex.
    int    parent{-1};     ///< The vertex it hangs under.
    double pinmove{0.0};
    bool   known{true};
    bool   shiftable{false};
    bool   release{false};
    ChainReleaseRow release_row{ChainReleaseRow::Returning};   ///< The row that released the edge (meaningful when @ref release).
    bool   root_kept{false};   ///< The root row left the edge known through a pinned handover (@ref PinDraft::root_kept).
    bool   tree_edge_split{false};   ///< The slip row released the edge for a cut of the tree-edge test (@ref PinDraft::tree_edge_split).
};

/// One band's walk over a family: the frame step of every vertex across the band's components
/// and its extension (components are disjoint, so one vector per band equals one per component),
/// and the observatory's bookkeeping.
struct BandWalk {
    explicit BandWalk(const ChainGraph& cg)
        : vshift(cg.nVertices(), 0.0), vknown(cg.nVertices(), 0), vdepth(cg.nVertices(), 0),
          owner(cg.nVertices(), -1), vrelease(cg.nVertices(), 0), vrel_root(cg.nVertices(), -1),
          vparent(cg.nVertices(), -1), vold_root(cg.nVertices()) {}

    /// One tree of the band: a component's plan with the index the observatory gave it.
    struct Tree {
        const ChainComponentPlan* plan;
        int                       comp;  ///< The observatory's component index (per band).
        std::size_t               obs;   ///< Its record in chain_obs.comps.
    };

    std::vector<double> vshift;  ///< Per vertex: the frame step of its subtree's carries (m).
    std::vector<char>   vknown;  ///< Per vertex: that step is known.
    std::vector<int>    vdepth;  ///< Per vertex: its depth below its root (observatory only).
    std::vector<int>    owner;   ///< Per vertex: the index in @ref trees of the tree it belongs to (-1: none yet).
    std::vector<char>   vrelease;   ///< Per vertex: it lies in the moved side of a cut release (any releasing row).
    std::vector<int>    vrel_root;  ///< Per vertex: the vertex whose released edge put it in that moved side, itself included (-1: none).
    std::vector<int>    vparent;    ///< Per vertex: the vertex it hangs under at this election (-1: a root, or no vertex of the band's trees).
    std::vector<std::string> vold_root;   ///< Per vertex: the root of the last election's tree it was in, or for a vertex in none the nearest root above it (filled only with the merge and split row armed).
    std::set<int>       tree_arcs;  ///< The arcs of the band's trees at this election (filled only with the slip row armed).
    std::map<int, std::size_t> release_of;   ///< Released vertex -> its release (an index into ChainElection::releases).
    std::vector<Tree>   trees;   ///< The band's trees, in election order.
    std::deque<ChainComponentPlan> band_only;  ///< Plans of components only this band spans (pair family); a deque so the trees' pointers stay valid.
    int                 next_comp{0};          ///< The observatory's next component index.
};

/// What the as-built rule drafted for a pin: the facts an event row's integer rule replaces.
struct PinAsBuilt {
    double target{0.0};
    double pinmove{0.0};
    bool   known{true};
    bool   edge_changed{false};
    bool   seed_deferred{false};
    bool   seed_rounded{false};
    bool   frame_shiftable{false};
};

/// A pin's target and frame step, and the facts they were read from.
struct PinDraft {
    double target{0.0};
    double carry_val{std::numeric_limits<double>::quiet_NaN()};  ///< The new host's carried value (NaN: none read).
    bool   seed_deferred{false};
    bool   seed_rounded{false};
    /// The new host's pre-pin float (INC-2, SPEC 8.5).  Finite only when the state exists and INC-2
    /// is armed; on a re-host it is this pin's exact frame-step baseline (the pin moves the float
    /// from here to `target`, so the satellite's step is -(target - seed_x) exactly).
    double seed_x{std::numeric_limits<double>::quiet_NaN()};
    bool   frame_shiftable{false};
    double pinmove{0.0};
    bool   known{true};
    bool   edge_changed{false};
    /// An event row's integer rule replaced the draft: the target, step and host facts above are
    /// then what the row set, and @ref as_built is what the as-built rule drafted.  The kept row holds an edge (the
    /// rehost row too, on a held integer); the merge, returning, rehost and slip rows release it (@ref released too).
    bool       held{false};
    bool       released{false};   ///< A releasing row's cut release replaced the draft.
    ChainReleaseRow release_row{ChainReleaseRow::Returning};   ///< The row that released the edge (meaningful when @ref released).
    /// The root row kept this edge's frame through a root handover: the as-built rule would have marked
    /// the step unknown (the satellite remembers the old root), and the pinned handover left it known.
    bool       root_kept{false};
    /// The merge and split row: both ends of the edge were in one tree at the last election, and this
    /// component's datum receiver continues another, so the edge lies inside an absorbed side.  Its
    /// satellite remembers another root, and the kept row may hold it all the same.
    bool       absorbed{false};
    std::string merge_from;   ///< The merge and split row released the edge: the root of the old tree of its child.
    std::string merge_into;   ///< ...and the root of the old tree its parent's side continues.
    PinAsBuilt as_built;   ///< Meaningful only when @ref held.
    bool       tree_edge_split{false};   ///< The slip row released the edge for a cut of the tree-edge test, not a slip.
};

/// What the as-built rule drafted for a pin: the draft itself unless an event row replaced it.
PinAsBuilt asBuilt(const PinDraft& d) {
    if (d.held) return d.as_built;
    return PinAsBuilt{d.target, d.pinmove, d.known && !d.root_kept, d.edge_changed, d.seed_deferred,
                      d.seed_rounded, d.frame_shiftable};
}

/// The previous target of the pin of arc (station, @p arc_amb, the arc's own key), as this election reads it: the pin
/// audit's fold-realized seed-round target where the last epoch's audit recorded one (the pin was declared with its
/// target deferred), else the target the last election wrote; null when the arc was no pin.
const double* chainPrevTarget(const ChainElection& el, int station, const std::string& arc_amb) {
    if (const double* realized = net::getArcAmb(el.arc_rows, station, arc_amb, &net::ArcState::eq34_seed_realized))
        return realized;
    return net::getArcAmb(el.arc_rows, station, arc_amb, &net::ArcState::eq34_prev_target);
}

/// The seed-round target of the pin of arc (ri, amb; @p amb the arc's own key) that has no carry-round target: the arc's
/// frozen target when it has one, else lambda*round of the value its station's state holds, else (the
/// state is not born yet) a deferral to the fold.  Writes the target and the seed facts of @p d and
/// counts as the seed round does (docs/SPEC_eq34_seed_round.md; the rule is stated at
/// draftPinTarget).  The caller has checked that the seed round is armed and the band roundable.
/// The first-sighting target of a pin is this one, or 0 without the seed round.
void draftSeedRoundTarget(ChainElection& el, const ChainBand& band, std::size_t ri,
                          const std::string& amb, PinDraft& d) {
    auto ambStateValue = [&]() -> double {
        const int sidx = findAmbiguity(el.stations[ri].params, amb);
        if (sidx < 0) return std::numeric_limits<double>::quiet_NaN();
        return slotAt(el.stations[ri].params, sidx).x_lin;
    };
    // Freeze after first realization (INC-1, SPEC 8.5): a frame is realized once.  Reuse this
    // (station, amb)'s previously realized target unchanged (on the same host: pinmove 0, no
    // step, no reref) and round only on a first realization.  Re-rounding every epoch ratchets
    // the invariant carry (docs/record/SPEC_synthetic_minimum_network.md 13.7).
    const double* ptf = chainPrevTarget(el, static_cast<int>(ri), amb);
    if (ptf != nullptr) {
        d.target = *ptf;
        d.seed_rounded = true;
        ++el.ctx.counters.seed_round_frozen;
        // A frozen target can still land on a re-hosted edge (the entry survived through the I2
        // retention or the fold feedback), and that step is equally computable, so read the
        // pre-pin float here too (INC-2).  Only when armed, so with INC-2 off the freeze branch
        // keeps its single map lookup.
        if (el.seed_rehost) d.seed_x = ambStateValue();
    } else {
        const double lam = band.lambda_m;
        if (std::isfinite(lam) && lam > 0.0) {
            const int sidx = findAmbiguity(el.stations[ri].params, amb);
            if (sidx >= 0) {
                const double x = slotAt(el.stations[ri].params, sidx).x_lin;
                if (std::isfinite(x)) {
                    if (el.seed_rehost) d.seed_x = x;   // re-host step baseline (INC-2)
                    d.target = lam * std::round(x / lam);
                    d.seed_rounded = true;
                    ++el.ctx.counters.seed_round_pins;
                    const double y = std::abs(d.target - x);
                    if (y > el.ctx.counters.seed_round_max_abs_y_m)
                        el.ctx.counters.seed_round_max_abs_y_m = y;
                }
            } else {
                el.stations[ri].pinned_amb_seed_lambda[amb] = lam;
                d.seed_deferred = true;
            }
        }
    }
}

/// The pin target of the tree edge (ri, sat) on one band.  Target = 0 on a first-sighting edge
/// (unless seed-round applies, below); on a re-pin of an already-lit (sat, signal) (pin-to-round),
/// the |.|-minimizing integer lambda*round(carried float/lambda), so the emitted-bias frame step
/// is about 0 cycles.
///
/// An arc whose link was decided after its carried float was last solved takes the link's integer in place of that
/// rounding.  The hold has not pulled the float yet, and the two bands' floats still carry the link's ionosphere: rounded
/// one by one they can miss the pair that was decided, and the pin would then move the whole side behind it by whole
/// cycles.  Once an epoch has been solved with the hold the float stands on the integer and the rounding gives it back; a
/// float that has left it since was set free by something (the second solve of an epoch), and the pin follows the float.
///
/// Seed-round (docs/SPEC_eq34_seed_round.md) applies when the carry-round did not engage (first
/// sighting; incumbent whose carry is dead; or every epoch under carry_invariant, where pin-to-round
/// is off by the invariant-carry design).  The target would then be the cold absolute 0, which puts
/// the seeded phase-code offset into the datum frame (km-scale on the sim bed; SPEC_synthetic_minimum_network 12.8).
/// Instead, round the value the state holds, so |pin innovation| <= lambda/2 by construction.  When
/// the state does not exist yet (cold start or new arc; PASS B's pre-pass allocates it), defer the
/// rounding to the fold via pinned_amb_seed_lambda; networkEq34PinAudit hands the realized target to the
/// next election as the arc's eq34_seed_realized (chainPrevTarget).  `known` is cleared for deferred pins.
PinDraft draftPinTarget(ChainElection& el, const ChainBand& band, std::size_t ri,
                        const std::string& sat, const ChainEdgeKeys& k) {
    PinDraft d;
    if (el.pin_round && net::getSig(el.sig_rows, k.band, &net::SatSignalState::anchor_incumbent) != nullptr) {
        auto lc = net::getArc(el.entities.arcs, std::make_tuple(static_cast<int>(ri), sat, k.arc_signal),
                              &net::ArcState::amb);
        if (lc != nullptr && band.roundable) {
            const double lam = band.lambda_m;
            if (std::isfinite(lam) && lam > 0.0) {
                d.carry_val = lc->value_abs;
                d.target = lam * std::round(d.carry_val / lam);
                if (const std::optional<ChainHeldLink> h = chainHeldLink(el, band, ri, sat);
                    h.has_value() && h->verdict == RingFixEntryVerdict::Known && lc->last_seen_s <= h->decided_s) {
                    const double held = lam * static_cast<double>(h->n);
                    if (held != d.target) ++el.ctx.counters.eq34_pin_decided;
                    d.target = held;
                }
            }
        }
    }
    if (el.seed_round && !std::isfinite(d.carry_val) && band.roundable)
        draftSeedRoundTarget(el, band, ri, k.arc, d);
    return d;
}

/// The frame step a pin puts on the tree, and whether its edge changed host.  The attach side
/// selects which endpoint the edge attaches: the satellite (parent edge to this_epoch_anchor) or
/// the receiver (parent edge to new_rx_parent).
void draftPinStep(ChainElection& el, const ChainBand& band, const ChainComponentPlan& plan,
                  std::size_t ri, const std::string& sat, const ChainEdgeKeys& k, bool sat_is_child,
                  PinDraft& d) {
    NetStation& host = el.stations[ri];
    if (sat_is_child) {
        const std::string* ai = net::getSig(el.sig_rows, k.band, &net::SatSignalState::anchor_incumbent);
        d.edge_changed = (ai != nullptr && *ai != host.name);
        el.this_epoch_anchor[k.band] = host.name;
        // Root handover: the component frame steps by the datum receivers' fractional delta
        // difference, which is not an integer and not computable here, so unknown.  The root row's
        // pinned handover keeps the frame the old root's satellites carry: an edge whose satellite
        // remembers exactly the old root that handover was pinned against is known.
        const std::string* rt = net::getSig(el.sig_rows, k.band, &net::SatSignalState::eq34_sat_root);
        if (rt != nullptr && *rt != el.stations[plan.r1].name) {
            const auto handed = el.root_handed.find({band.key, plan.r1});
            if (handed != el.root_handed.end() && handed->second == *rt) {
                d.root_kept = true;
            } else {
                d.known = false;
            }
        }
        el.new_sat_root[k.band] = el.stations[plan.r1].name;
    } else {
        const std::string* rp =
            net::get(el.entities.stations, StationId{static_cast<int>(ri)},
                     &net::StationState::signals, band.text,
                     &net::StationSignalState::eq34_rx_parent);
        d.edge_changed = (rp != nullptr && *rp != sat);
        el.new_rx_parent[ChainStationBand{static_cast<int>(ri), band.key}] = sat;
    }
    if (d.edge_changed) {
        // Re-pin at a new station: the float there sat at carry_val and the pin drives it to
        // target, an exact, known displacement iff the carry exists.
        if (std::isfinite(d.carry_val)) d.pinmove = d.target - d.carry_val;
        // No carry, but under seed-round (INC-2, SPEC 8.5) the station's own ambiguity state is
        // the pre-pin value, and it is exact: it is the estimator's own number, not a leveling
        // carry that can drift (the I1c mechanism that made carry_shift harmful in the field does
        // not apply).  The frame step is therefore computable, and the edge stays shiftable even
        // with the global carry-shift knob off.  That keeps the (sat,sigma) out of eq34_reref, so
        // its carried PB prior is folded (S-transformed) instead of marginalized for the epoch.
        else if (el.seed_rehost && std::isfinite(d.seed_x)) {
            d.pinmove = d.target - d.seed_x;
            d.frame_shiftable = true;
            ++el.ctx.counters.seed_round_rehost_framed;
            const double st_abs = std::abs(d.pinmove);
            if (st_abs > el.ctx.counters.seed_round_rehost_max_step_m)
                el.ctx.counters.seed_round_rehost_max_step_m = st_abs;
        } else {
            d.known = false;
            // Counted only when armed, so that with INC-2 off the run-end block stays
            // byte-identical.
            if (el.seed_rehost) ++el.ctx.counters.seed_round_rehost_cold;
        }
    } else {
        // Same station: its float was hard-pinned at last epoch's target, so the displacement is
        // exactly the target difference (no carry noise involved).
        const double* pt = chainPrevTarget(el, static_cast<int>(ri), k.arc);
        d.pinmove = d.target - (pt != nullptr ? *pt : 0.0);
    }
    // Seed-round bookkeeping: a deferred pin's target is decided at the fold, so no frame step is
    // computable here (the serial consume feeds the realized target back as next epoch's
    // baseline).  An election-side seed target that moved since last epoch (the float crossed a
    // half-integer, or a dropped station lost last epoch's deferred feedback) is a frame
    // re-realization, not a transformable shift: it goes through the validated reref hygiene,
    // not the v2-shift walk.  INC-2 exempts the framed re-host: its step is an exactly computed
    // frame move, not a same-station target change, so it takes the shift walk (and its own
    // counter) instead of the reref hygiene.
    if (d.seed_deferred) d.known = false;
    else if (d.seed_rounded && d.pinmove != 0.0 && !d.frame_shiftable) {
        d.known = false;
        ++el.ctx.counters.seed_round_target_steps;
    }
}

/// True when @p cyc is a whole number of cycles (within 1e-6).
bool wholeCycles(double cyc) { return std::isfinite(cyc) && std::abs(cyc - std::round(cyc)) <= 1e-6; }


/// What the last election's tree says about an arc (station, satellite) on a band: the satellite's
/// incumbent anchor, the station's incumbent receiver-side parent for the band, and whether either
/// names the other endpoint.  The kept, rehost and slip rows and the observatory classify an edge by
/// these two reads.
struct IncumbentEdge {
    const std::string* inc_sat{nullptr};   ///< The (satellite, signal)'s incumbent anchor station (null: none).
    const std::string* inc_rx{nullptr};    ///< The station's incumbent receiver-side parent satellite on the band (null: none).
    bool was_sat_edge{false};              ///< The satellite's incumbent anchor is this station.
    bool was_rx_edge{false};               ///< The station's incumbent parent is this satellite.
};

/// Read the last election's tree for the arc (@p ri, @p sat) on @p band; @p band_amb is the satellite band's key (the
/// satellite's anchor is the band's state).  Reads the entities the election replaces only after it ends.
IncumbentEdge incumbentEdgeOf(const ChainElection& el, const ChainBand& band, std::size_t ri,
                              const std::string& sat, const std::string& band_amb) {
    IncumbentEdge inc;
    inc.inc_sat = net::getSig(el.sig_rows, band_amb, &net::SatSignalState::anchor_incumbent);
    inc.inc_rx =
        net::get(el.entities.stations, StationId{static_cast<int>(ri)}, &net::StationState::signals,
                 band.text, &net::StationSignalState::eq34_rx_parent);
    inc.was_sat_edge = inc.inc_sat != nullptr && *inc.inc_sat == el.stations[ri].name;
    inc.was_rx_edge  = inc.inc_rx != nullptr && *inc.inc_rx == sat;
    return inc;
}

/// The root of the tree a vertex of @p band was in at the last election ("": it was in none).
///
/// @param ri         The receiver's roster index (read when @p sat_vertex is false).
/// @param band_amb   The satellite band's key (read when @p sat_vertex is true).
/// @param sat_vertex The vertex is the satellite.
std::string oldTreeRootOf(const ChainElection& el, const ChainBand& band, std::size_t ri, const std::string& band_amb,
                          bool sat_vertex) {
    const std::string* root =
        sat_vertex ? net::getSig(el.sig_rows, band_amb, &net::SatSignalState::eq34_tree_root)
                   : net::get(el.entities.stations, StationId{static_cast<int>(ri)}, &net::StationState::signals,
                              band.text, &net::StationSignalState::eq34_tree_root);
    return root != nullptr ? *root : std::string();
}

/// The merge half of the merge and split row of the chain's event table, applied to a pin after the
/// as-built draft and before the other rows.  Each vertex of a band's walk carries the root of the last
/// election's tree it was in; a vertex that was in no tree carries the one above it.  An edge whose child
/// was in a tree other than the one its parent's side carries joins two old trees: it is released (the cut
/// release of its moved side, the child and its subtree), whichever other row its arc would fall under,
/// because the two trees' frames differ by a real number no carried value relates.  The pin keeps the
/// target the as-built rule drafted (the rounded carry of the arc, or the first-sighting target) with an
/// unknown step.  An edge with both ends in one old tree, when the datum receiver continues another, lies
/// inside the absorbed side and is marked for the kept row (@ref PinDraft::absorbed): its integer stands,
/// and the release above it moves it with its side.  A datum receiver that was in no tree starts its walk
/// with no old tree to compare with, so a merge at the same election as such a handover is not seen.
///
/// @param plan   The tree the edge hangs in.
/// @param child  The vertex the edge attaches.
/// @param parent The vertex it hangs under.
/// @param walk   The band's walk; records the child's old tree.
/// @param d      The as-built draft; replaced in place when the edge is released.
void applyMergeRow(ChainElection& el, const ChainBand& band, const ChainComponentPlan& plan, std::size_t ri,
                   const std::string& band_amb, bool sat_is_child, int child, int parent, BandWalk& walk, PinDraft& d) {
    const std::string old_root = oldTreeRootOf(el, band, ri, band_amb, sat_is_child);
    const std::string above = walk.vold_root[static_cast<std::size_t>(parent)];
    walk.vold_root[static_cast<std::size_t>(child)] = old_root.empty() ? above : old_root;
    if (old_root.empty() || above.empty()) return;
    if (old_root == above) {
        const std::string& continued = walk.vold_root[static_cast<std::size_t>(plan.roots.front())];
        d.absorbed = !continued.empty() && old_root != continued;
        return;
    }
    // Released.  What the as-built draft would have done is tallied and kept for the observatory.
    auto& cnt = el.ctx.counters;
    ++cnt.eq34_mg_released;
    if (!asBuilt(d).known)     ++cnt.eq34_mg_asbuilt_unknown;
    else if (d.pinmove == 0.0) ++cnt.eq34_mg_asbuilt_zero;
    else if (band.lambda_m > 0.0 && wholeCycles(d.pinmove / band.lambda_m)) ++cnt.eq34_mg_asbuilt_whole;
    else                       ++cnt.eq34_mg_asbuilt_frac;
    d.as_built = asBuilt(d);
    d.held = true;
    d.released = true;
    d.release_row = ChainReleaseRow::Merge;
    d.merge_from = old_root;
    d.merge_into = above;
    d.pinmove = 0.0;
    d.known = false;
    d.frame_shiftable = false;
}

/// The kept row of the chain's event table, applied to a pin after the as-built draft.  An edge is
/// held when all of these hold:
///  - its arc was a tree edge at the last election, in either direction: the (satellite, signal)'s
///    incumbent anchor names this station, or this station's incumbent receiver-side parent for the
///    band names this satellite;
///  - the arc is not in this epoch's free-epoch latch (a freed arc is the slip row's case), nor named by a cut of the
///    tree-edge test (also the slip row's case: @p cut);
///  - no earlier row released it (the merge and split row);
///  - for a satellite child, the (satellite, signal)'s remembered root is absent, or this component's
///    datum receiver, or the old root of a handover the root row pinned (@ref PinDraft::root_kept), or
///    any root when the edge lies inside an absorbed side (@ref PinDraft::absorbed);
///  - the arc has a previous target;
///  - the arc has a remembered pin life and it continues (@c arcPinnedLifeContinues); at the first
///    election after a resume that restored the pinned lives, the restored life is judged on this
///    run's own ledger and flags instead (@c arcRestoredLifeContinues).
/// A held edge keeps its previous target and takes no frame step of its own: pin displacement 0, a
/// known step, no host change, not shiftable.  The shift walk then gives its child the parent's
/// step exactly and passes an unknown parent step down.  The draft's direction bookkeeping
/// (@c this_epoch_anchor, @c new_sat_root, @c new_rx_parent) is left as it is: it describes this
/// epoch's tree.  An edge that is not held keeps the as-built draft.
///
/// Every pinned edge, held or not, remembers its life stamp for the next election.  Each incumbent arc is
/// counted once, as held or under the first cause that applies; one that only a cut names (@p cut) is not counted.
///
/// @param plan The tree the edge hangs in (its datum receiver is the satellite's root).
/// @param cut  A cut of the tree-edge test names the arc (chainArcCut).
/// @param d    The as-built draft; replaced in place when the edge is held.
void applyKeptRow(ChainElection& el, const ChainBand& band, const ChainComponentPlan& plan,
                  std::size_t ri, const std::string& sat, const ChainEdgeKeys& k, bool sat_is_child, bool cut,
                  PinDraft& d) {
    auto& cnt = el.ctx.counters;
    const std::pair<int, std::string> key{static_cast<int>(ri), k.arc};
    ArcLifeKeys keys;
    keys.arc = std::make_tuple(static_cast<int>(ri), sat, k.arc_signal);
    keys.amb = key;
    const ArcLifeStamp now = arcLifeStamp(el.ctx, keys);
    el.new_pin_life[key] = now;
    if (d.held) return;
    const IncumbentEdge inc = incumbentEdgeOf(el, band, ri, sat, k.band);
    const bool was_sat_edge = inc.was_sat_edge;
    const bool was_rx_edge  = inc.was_rx_edge;
    if (!was_sat_edge && !was_rx_edge) return;
    if (chainArcLatched(el, ri, k.arc)) { ++cnt.eq34_kept_not_freed; return; }
    if (cut) return;   // a cut of the tree-edge test: the slip row releases the edge it could not de-seat
    if (sat_is_child) {
        const std::string* root = net::getSig(el.sig_rows, k.band, &net::SatSignalState::eq34_sat_root);
        if (root != nullptr && *root != el.stations[plan.r1].name && !d.root_kept && !d.absorbed) {
            ++cnt.eq34_kept_not_root;
            return;
        }
    }
    const double* prev = chainPrevTarget(el, key.first, k.arc);
    if (prev == nullptr) { ++cnt.eq34_kept_not_target; return; }
    const ArcLifeStamp* at_pin = net::getArcAmb(el.arc_rows, key.first, k.arc, &net::ArcState::eq34_pin_life);
    if (at_pin == nullptr) { ++cnt.eq34_kept_not_life; return; }
    if (el.restored_lives) {
        // A life restored from the snapshot: its stamp counts the writer's epochs, so it is judged
        // once, here, on this run's own ledger and flags.
        if (!arcRestoredLifeContinues(now)) {
            ++cnt.eq34_kept_restored_ended;
            ++cnt.eq34_kept_not_ended;
            el.restored_ended.push_back(fmt::format("{} {} ({})", el.stations[ri].name, k.arc,
                                                    now.flag_ep >= 0 ? "flagged" : "gap or dead"));
            return;
        }
        ++cnt.eq34_kept_restored_continued;
    } else if (!arcPinnedLifeContinues(*at_pin, now)) {
        ++cnt.eq34_kept_not_ended;
        return;
    }

    // Held.  What the as-built draft would have done is tallied and kept for the observatory.
    ++cnt.eq34_kept_held;
    if (const ArcRecord* r = el.ctx.arc_ledger.find(keys.arc); r != nullptr && arcRunDatedAgain(*r))
        ++cnt.eq34_kept_from_return;
    if (d.absorbed) ++cnt.eq34_mg_absorbed_held;
    const bool flipped = sat_is_child ? (!was_sat_edge && was_rx_edge) : (!was_rx_edge && was_sat_edge);
    if (flipped) ++cnt.eq34_kept_flipped;
    if (!asBuilt(d).known) {
        ++cnt.eq34_kept_unknown;
    } else if (d.pinmove != 0.0) {
        if (band.lambda_m > 0.0 && wholeCycles(d.pinmove / band.lambda_m)) ++cnt.eq34_kept_step_whole;
        else                                                               ++cnt.eq34_kept_step_frac;
    }
    if (d.edge_changed) ++cnt.eq34_kept_rehost;
    d.as_built = asBuilt(d);
    d.held = true;
    d.target = *prev;
    d.pinmove = 0.0;
    d.known = true;
    d.edge_changed = false;
    d.frame_shiftable = false;
    if (d.seed_deferred) {   // the fold would round the state again: the frozen target stands
        el.stations[ri].pinned_amb_seed_lambda.erase(k.arc);
        d.seed_deferred = false;
    }
}

/// True when the child of a tree edge was absent from the last election's tree on its band.  A
/// satellite is absent when it has no incumbent anchor.  A receiver is absent when it has no
/// incumbent parent and was no root of the last election either: not the band's remembered datum
/// receiver, and not the remembered root of any satellite of the band (a former root that is a
/// child now is a root handover, not a return).  A satellite that was a pin-bridged root of the
/// last election (network.phase_datum_time_linked) had no parent edge either, and reads as absent:
/// the row does not tell it from a satellite that left, because the pin bridge is outside its rule.
bool childAbsentFromLastTree(const ChainElection& el, System sys, const ChainBand& band, std::size_t ri,
                             const std::string& band_amb, bool sat_is_child) {
    if (sat_is_child)
        return net::getSig(el.sig_rows, band_amb, &net::SatSignalState::anchor_incumbent) == nullptr;
    const std::string* parent =
        net::get(el.entities.stations, StationId{static_cast<int>(ri)}, &net::StationState::signals,
                 band.text, &net::StationSignalState::eq34_rx_parent);
    if (parent != nullptr) return false;
    const std::string& name = el.stations[ri].name;
    const std::string* datum = net::get(el.entities.constellations, sys, &net::ConstellationState::channels,
                                        band.signal, &net::ChannelState::datum_rx);
    if (datum != nullptr && *datum == name) return false;
    return el.prev_roots.count({band.key, name}) == 0;
}

/// True when the child of a tree edge was a vertex of the tree at an earlier election on its band.
bool childSeenInEarlierTree(const ChainElection& el, const ChainBand& band, std::size_t ri,
                            const std::string& band_amb, bool sat_is_child) {
    if (sat_is_child) {
        const std::optional<SatSignalId> id = net::satSignalKey(band_amb);
        return id && net::has(el.sig_rows, *id, &net::SatSignalState::eq34_tree_seen);
    }
    return net::has(el.entities.stations, StationId{static_cast<int>(ri)}, &net::StationState::signals,
                    band.text, &net::StationSignalState::eq34_tree_seen);
}

/// Replace a target the draft read from the arc's old-frame carry with the first-sighting target (0, or
/// the seed round's).  A draft that read no carry already holds the first-sighting target.
void retakeFirstSightingTarget(ChainElection& el, const ChainBand& band, std::size_t ri,
                               const std::string& arc_amb, PinDraft& d) {
    if (!std::isfinite(d.carry_val)) return;
    d.target = 0.0;
    d.seed_x = std::numeric_limits<double>::quiet_NaN();
    d.seed_rounded = false;
    d.seed_deferred = false;
    if (el.seed_round && band.roundable) draftSeedRoundTarget(el, band, ri, arc_amb, d);
}

/// The returning row of the chain's event table, applied to a pin after the as-built draft and the
/// kept row.  A tree edge is released (the cut release of its moved side) when all of these hold:
///  - the kept row did not decide the edge;
///  - its child vertex was absent from the last election's tree on this band
///    (@ref childAbsentFromLastTree);
///  - the child was a vertex of the tree at an earlier election on this band (@c eq34_tree_seen),
///    so a vertex never seen is a birth and keeps the as-built draft;
///  - its arc is not in this epoch's free-epoch latch (a freed arc is the slip row's case, counted
///    as left to it).
/// A released edge takes the first-sighting target in place of the draft (0, or the seed round's;
/// the draft may have read the target from the arc's old-frame carry, which the row does not trust)
/// and an unknown step.  The walk then re-references the satellites of the moved
/// side and drops the receiver phase-bias carries of its receivers, and releaseCutCarries erases
/// the leveling carries that touch it.  The draft's host facts (@c edge_changed) are left as they
/// are, and its facts are kept in @c d.as_built for the observatory.  The step stays unknown here
/// whatever the edge's integer, by the returning row's rule in @c chainEntryStep (network/ar/RingFix.hpp,
/// the one owner of a held entry's step); whether a held entry link makes the moved side's step known
/// across the cut is the ring fix's own case of that decision.
///
/// @param sys  The constellation of the family.
/// @param d    The draft; replaced in place when the edge is released.
void applyReturningRow(ChainElection& el, System sys, const ChainBand& band, std::size_t ri,
                       const ChainEdgeKeys& k, bool sat_is_child, PinDraft& d) {
    if (d.held) return;
    if (!childAbsentFromLastTree(el, sys, band, ri, k.band, sat_is_child)) return;
    if (!childSeenInEarlierTree(el, band, ri, k.band, sat_is_child)) return;
    auto& cnt = el.ctx.counters;
    if (chainArcLatched(el, ri, k.arc)) {
        ++cnt.eq34_ret_not_freed;
        return;
    }
    // Released.  What the as-built draft would have done is tallied and kept for the observatory.
    ++cnt.eq34_ret_released;
    if (!asBuilt(d).known)     ++cnt.eq34_ret_asbuilt_unknown;
    else if (d.pinmove == 0.0) ++cnt.eq34_ret_asbuilt_zero;
    else if (band.lambda_m > 0.0 && wholeCycles(d.pinmove / band.lambda_m)) ++cnt.eq34_ret_asbuilt_whole;
    else                       ++cnt.eq34_ret_asbuilt_frac;
    if (std::isfinite(d.carry_val)) ++cnt.eq34_ret_asbuilt_pinround;
    d.as_built = asBuilt(d);
    d.held = true;
    d.released = true;
    retakeFirstSightingTarget(el, band, ri, k.arc, d);
    d.pinmove = 0.0;
    d.known = chainEntryStep(ChainEntryKind::ReturningRow, RingFixEntryEvidence{}, false, 0.0)
           == RingFixEntryVerdict::Known;
    d.frame_shiftable = false;
}

/// Remedy (a) (network.ring_fix.rehost_keep_carry): the integer the ring fix holds on arc (ri, sat) for the band,
/// when the link is held and usable (held, its residual monitor not tripped, neither of its bands in this epoch's
/// free-epoch latch) and the one owner of a held entry's step (@c chainEntryStep, keep-carry's rule) takes it as a
/// known step; none otherwise, and none without the option.  With network.ring_fix.entry_revalidate, or with
/// network.ring_fix.resume_response not "off", the check reads the evidence gathered before the election
/// (@c NetworkRingFix::keep_evidence), its outcome is counted and a refusal recorded for the decision seam's events.
std::optional<long long> chainHeldInteger(const ChainElection& el, const ChainBand& band, std::size_t ri,
                                          const std::string& sat) {
    NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr || !rf->rehost_keep_carry) return std::nullopt;
    const std::optional<ChainHeldLink> h = chainHeldLink(el, band, ri, sat);
    if (!h.has_value()) return std::nullopt;
    if (h->checked && h->usable) ringFixCountKeepCheck(*rf, *h->id, h->verdict);
    if (h->verdict != RingFixEntryVerdict::Known) return std::nullopt;
    return h->n;
}

/// The held third-signal integer of a cascade link on arc (ri, sat) of a cascade's third band, and its cascade
/// (network.ring_fix.cascade_rehost_keep; ringFixCascadeKeepInteger); none without the option, for a band that is no
/// cascade's third signal, or when the link is not held, its monitor tripped or a signal freed this epoch.
std::optional<std::pair<long long, const RingFixCascade*>> chainCascadeHeldInteger(const ChainElection& el,
                                                                                   const ChainBand& band,
                                                                                   std::size_t ri,
                                                                                   const std::string& sat) {
    const NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr || !rf->cascade_rehost_keep || sat.empty()) return std::nullopt;
    for (const RingFixCascade& c : rf->cascades) {
        if (c.letter != sat[0] || c.s3 != band.signal) continue;
        const auto it = rf->cascade_links.find(RingFixLinkId{static_cast<int>(ri), sat, c.ref, c.s3});
        if (it == rf->cascade_links.end()) return std::nullopt;
        const int sta = static_cast<int>(ri);
        const std::optional<long long> n3 = ringFixCascadeKeepInteger(
            it->second, chainArcLatched(el, sta, sat, c.ref), chainArcLatched(el, sta, sat, c.s3));
        if (!n3) return std::nullopt;
        return std::make_pair(*n3, &c);
    }
    return std::nullopt;
}

/// The tolerance of network.ring_fix.rehost_keep_carry and .cascade_rehost_keep: a re-host onto a held link is kept
/// only when the new host's carry sits on the held integer to within this many cycles (the hold's own residual,
/// micrometres on the simulator and on days 144 and 145 of 2026).
constexpr double kRehostKeepZeroStepCyc = 1e-4;

/// Remedy (a)'s keep test of a re-host onto a link held at integer @p n: when kept, the draft takes the integer at a
/// step of 0 (its as-built facts kept for the observatory); otherwise the draft is left as it is.  Off the integer
/// means kRehostKeepZeroStepCyc or more off it.
RingFixRehostKeep keepOnHeldInteger(const ChainBand& band, long long n, PinDraft& d) {
    const double target = static_cast<double>(n) * band.lambda_m;
    const bool   carry  = band.lambda_m > 0.0 && std::isfinite(d.carry_val);
    const bool   on_int = carry && std::abs(target - d.carry_val) < kRehostKeepZeroStepCyc * band.lambda_m;
    if (on_int && d.known) {
        d.as_built = asBuilt(d);
        d.held     = true;
        d.target   = target;
        d.pinmove  = 0.0;
        return RingFixRehostKeep::Kept;
    }
    return carry && !on_int ? RingFixRehostKeep::OffInteger : RingFixRehostKeep::NotKept;
}

/// The rehost row of the chain's event table, applied to a pin after the as-built draft, the kept row
/// and the returning row.  A tree edge is released (the cut release of its moved side) when all of
/// these hold:
///  - no earlier row decided the edge;
///  - its child had a parent at the last election (a satellite has an incumbent anchor, a receiver an
///    incumbent receiver-side parent for the band);
///  - its arc was no tree edge at the last election, in either direction;
///  - its arc is not in this epoch's free-epoch latch (a freed arc is the slip row's case, counted as
///    left to it).
/// These are the observatory's re-host class.  The pin keeps the target the as-built rule drafted,
/// which is already an integer (a just-decided link's, the rounded carry of the new host, or the seed round's target on a
/// cold re-host), with an unknown step: the integer of a chord the previous epoch certified is not
/// read, so every re-host takes this rule.  The walk then re-references the satellites of the moved
/// side and drops the receiver phase-bias carries of its receivers, and releaseCutCarries erases the
/// leveling carries that touch it.  The draft's facts are kept in @c d.as_built for the observatory.
///
/// One exception (network.ring_fix.rehost_keep_carry): when the new edge's arc is a link the ring fix holds and
/// the new host's carry sits on the held integer (within kRehostKeepZeroStepCyc: the hold's own residual), the
/// re-host changes nothing physical: the edge takes the held integer, the step is 0, and the moved side keeps its
/// carries.  A held link whose carry is off its integer (one decided at the previous epoch, before the hold has
/// pulled its carry) is released as above: a fractional step carried into the moved side would move every chord
/// through it off its integer, held links included, and the ring fix sees no cut to re-express them
/// by.  Kept only where the host's carry exists and the draft's step was known otherwise (no unpinned
/// root handover).  With network.ring_fix.cascade_rehost_keep the same holds for a re-host of a cascade's third band
/// onto a link the cascade holds, at its held third-signal integer.
///
/// @param d The draft; replaced in place when the edge is released or kept on a held integer.
void applyRehostRow(ChainElection& el, const ChainBand& band, std::size_t ri, const std::string& sat,
                    const ChainEdgeKeys& k, bool sat_is_child, PinDraft& d) {
    if (d.held) return;
    const IncumbentEdge inc = incumbentEdgeOf(el, band, ri, sat, k.band);
    const bool had_parent = sat_is_child ? inc.inc_sat != nullptr : inc.inc_rx != nullptr;
    if (!had_parent || inc.was_sat_edge || inc.was_rx_edge) return;
    auto& cnt = el.ctx.counters;
    if (chainArcLatched(el, ri, k.arc)) {
        ++cnt.eq34_rh_not_freed;
        return;
    }
    // Kept on a held integer (remedy (a)): the host's carry on the held integer, a step of 0; a pair's held link
    // first, else (network.ring_fix.cascade_rehost_keep) a held cascade link of a third band.
    if (const std::optional<long long> held = chainHeldInteger(el, band, ri, sat); held.has_value()) {
        const RingFixRehostKeep kept = keepOnHeldInteger(band, *held, d);
        ringFixCountRehost(*el.ctx.carry.ring_fix, nullptr, kept);
        if (kept == RingFixRehostKeep::Kept) return;
    } else if (const auto held3 = chainCascadeHeldInteger(el, band, ri, sat); held3.has_value()) {
        const RingFixRehostKeep kept = keepOnHeldInteger(band, held3->first, d);
        ringFixCountRehost(*el.ctx.carry.ring_fix, held3->second, kept);
        if (kept == RingFixRehostKeep::Kept) return;
    }
    // Released.  What the as-built draft would have done is tallied and kept for the observatory.
    ++cnt.eq34_rh_released;
    if (!asBuilt(d).known)     ++cnt.eq34_rh_asbuilt_unknown;
    else if (d.pinmove == 0.0) ++cnt.eq34_rh_asbuilt_zero;
    else if (band.lambda_m > 0.0 && wholeCycles(d.pinmove / band.lambda_m)) ++cnt.eq34_rh_asbuilt_whole;
    else                       ++cnt.eq34_rh_asbuilt_frac;
    if (std::isfinite(d.carry_val)) ++cnt.eq34_rh_carry;
    else                            ++cnt.eq34_rh_cold;
    d.as_built = asBuilt(d);
    d.held = true;
    d.released = true;
    d.release_row = ChainReleaseRow::Rehost;
    d.pinmove = 0.0;
    d.known = false;
    d.frame_shiftable = false;
}

/// The level row (network.ring_fix.level_agreement), applied to a satellite's edge after the as-built draft and the earlier
/// rows.  The edge on the chosen link of a move takes that link's own integer, and its step is the known one that takes the
/// link's carried float onto it, so the shift walk moves every carried value of the satellite and of what hangs below it and
/// nothing is erased.  An edge an earlier row decided, or whose step is unknown for another reason (a root handover), is left
/// to its row and recorded as missed.  The draft's facts are kept in @c d.as_built for the observatory.
void applyLevelRow(ChainElection& el, const ChainBand& band, std::size_t ri, const std::string& sat, const ChainEdgeKeys& k,
                   PinDraft& d) {
    const auto it = el.level_now.find(sat);
    if (it == el.level_now.end()) return;
    const RingFixLevelMove& m = it->second;
    if (band.signal != m.sig1 && band.signal != m.sig2) return;
    RingFixLevelAgreement& L = el.ctx.carry.ring_fix->level;
    RingFixLevelOutcome o{m.family, sat, band.signal, m.station, false, 0.0, ""};
    const LocalCarry* lc = net::getArc(el.entities.arcs, std::make_tuple(static_cast<int>(ri), sat, k.arc_signal), &net::ArcState::amb);
    if (static_cast<int>(ri) != m.station)                      o.cause = "other_link";
    else if (d.held)                                            o.cause = "other_row";
    else if (!d.known)                                          o.cause = "unknown_step";
    else if (lc == nullptr || !std::isfinite(lc->value_abs))    o.cause = "no_carry";
    else {
        d.as_built = asBuilt(d);
        d.held = true;
        d.target = static_cast<double>(band.signal == m.sig1 ? m.n1 : m.n2) * band.lambda_m;
        d.pinmove = d.target - lc->value_abs;
        d.frame_shiftable = false;
        if (d.seed_deferred) {   // the fold would round the state again: the link's integer stands
            el.stations[ri].pinned_amb_seed_lambda.erase(k.arc);
            d.seed_deferred = false;
        }
        o.applied = true;
        o.step_m = -d.pinmove;
    }
    ++(o.applied ? L.counters.applied : L.counters.missed);
    L.outcomes.push_back(std::move(o));
}

/// Count an edge the slip row acted on under each cause the latch holds for its key.
/// @return The bits (0: the latch names the arc on the family's other band only, or a requested cut took the seat).
std::uint16_t tallySlipCause(ChainElection& el, const std::pair<int, std::string>& key) {
    const auto& free_cause = el.events.slip.relevel.free_cause;
    const auto cz = free_cause.find(key);
    const std::uint16_t cause = cz == free_cause.end() ? std::uint16_t{0} : cz->second;
    latchCauseCount(cause, el.ctx.counters.eq34_sl_by_cause);
    return cause;
}

/// The slip row of the chain's event table, applied to a pin after the as-built draft and the earlier
/// rows.  The election has already refused the arcs of the epoch's free-epoch latch while another route
/// exists: a slipped incumbent lost its seat in @ref seedIncumbents and a new edge on a slipped arc waits
/// for the second pass of the forest.  An edge on a slipped arc is therefore one no other route could
/// replace, and it is released (the cut release of its moved side) when its arc is in the latch on this
/// band, unless its child was absent from the last tree and never seen in an earlier one (that is a birth,
/// and keeps the as-built draft).  Of the earlier rows only the merge row acts on a latched arc.  In a pair family the
/// band whose arc did not slip does not come here: its pin keeps the frame, and the kept row can hold it.
///
/// The released pin's target is the first-sighting one for a returning child, whose carry is in an old
/// frame; the arc's previous target when the arc was a tree edge at the last election, so the moved side
/// steps by the slip and no more; else what the as-built rule drafted (the rounded carry or 0).  The step
/// is unknown: the walk re-references the satellites of the moved side and drops the receiver phase-bias
/// carries of its receivers, and releaseCutCarries erases the leveling carries that touch it.  The draft's
/// facts are kept in @c d.as_built for the observatory.
///
/// A cut of the tree-edge test (@p cut, cause tree_edge_split) takes the same release: the election refused the arc
/// as a slip would, so an edge still on it is one no other route could replace.
///
/// @param sys The constellation of the family.
/// @param cut A cut of the tree-edge test names the arc (chainArcCut).
/// @param d   The draft; replaced in place when the edge is released.
void applySlipRow(ChainElection& el, System sys, const ChainBand& band, std::size_t ri, const std::string& sat,
                  const ChainEdgeKeys& k, bool sat_is_child, bool cut, PinDraft& d) {
    if (d.held) return;
    const bool latched = chainArcLatched(el, ri, k.arc);
    if (!latched && !cut) return;
    auto& cnt = el.ctx.counters;
    const bool absent = childAbsentFromLastTree(el, sys, band, ri, k.band, sat_is_child);
    if (absent && !childSeenInEarlierTree(el, band, ri, k.band, sat_is_child)) {
        ++cnt.eq34_sl_birth;
        return;
    }
    // Released.  What the as-built draft would have done is tallied and kept for the observatory.
    ++cnt.eq34_sl_released;
    tallySlipCause(el, {static_cast<int>(ri), k.arc});
    if (!asBuilt(d).known)     ++cnt.eq34_sl_asbuilt_unknown;
    else if (d.pinmove == 0.0) ++cnt.eq34_sl_asbuilt_zero;
    else if (band.lambda_m > 0.0 && wholeCycles(d.pinmove / band.lambda_m)) ++cnt.eq34_sl_asbuilt_whole;
    else                       ++cnt.eq34_sl_asbuilt_frac;
    const IncumbentEdge inc = incumbentEdgeOf(el, band, ri, sat, k.band);
    const double* prev = chainPrevTarget(el, static_cast<int>(ri), k.arc);
    d.as_built = asBuilt(d);
    d.held = true;
    d.released = true;
    d.release_row = ChainReleaseRow::Slip;
    d.tree_edge_split = cut && !latched;
    if (absent) {
        retakeFirstSightingTarget(el, band, ri, k.arc, d);
    } else if ((inc.was_sat_edge || inc.was_rx_edge) && prev != nullptr) {
        d.target = *prev;
        if (d.seed_deferred) {   // the fold would round the state again: the previous target stands
            el.stations[ri].pinned_amb_seed_lambda.erase(k.arc);
            d.seed_deferred = false;
        }
    }
    d.pinmove = 0.0;
    d.known = false;
    d.frame_shiftable = false;
}

/// True when a satellite of @p sats remembers, on @p band, a component root other than the station
/// @p name (@c eq34_sat_root).
bool anySatRemembersOtherRoot(const ChainElection& el, const ChainBand& band,
                              const std::vector<std::string>& sats, const std::string& name) {
    for (const std::string& s : sats) {
        const std::string* rt = net::getSig(el.sig_rows, StateKeys::makeAmbiguityKey(s, band.signal),
                                            &net::SatSignalState::eq34_sat_root);
        if (rt != nullptr && *rt != name) return true;
    }
    return false;
}

/// The root row's table of keepers for one band of a family: for each root of the last election, the
/// component that keeps it.  The pieces of an old root are the components that hold a satellite
/// remembering it.  The keeper is the piece that holds the old root's station; when the old root left,
/// it is the largest piece (the first on a tie).  The observatory reads a split the same way: the piece
/// that keeps the old root continues it and the others split off.  A component only one band spans
/// (@c extendBand) is in no table.
///
/// @param comps The family's components.
void buildRootKeepers(ChainElection& el, const ChainBand& band,
                      const std::vector<ChainComponentPlan>& comps) {
    el.root_keepers.clear();
    std::map<std::string, std::vector<const ChainComponentPlan*>> pieces;   // old root -> its pieces
    for (const ChainComponentPlan& cp : comps) {
        std::set<std::string> roots;
        for (const std::string& s : cp.sats) {
            const std::string* rt = net::getSig(el.sig_rows, StateKeys::makeAmbiguityKey(s, band.signal),
                                                &net::SatSignalState::eq34_sat_root);
            if (rt != nullptr) roots.insert(*rt);
        }
        for (const std::string& r : roots) pieces[r].push_back(&cp);
    }
    for (const auto& [root, list] : pieces) {
        const ChainComponentPlan* keeper = nullptr;
        for (const ChainComponentPlan* cp : list)
            for (size_t i : cp->rx_list)
                if (el.stations[i].name == root) keeper = cp;
        if (keeper == nullptr) {
            std::size_t largest = 0;
            for (const ChainComponentPlan* cp : list) {
                const std::size_t size = cp->rx_list.size() + cp->sats.size();
                if (keeper == nullptr || size > largest) { keeper = cp; largest = size; }
            }
        }
        el.root_keepers[{band.key, root}] = keeper;
    }
}

/// The root row of the chain's event table, applied to one component of one band before its tree
/// edges are drafted.  A datum receiver that is new takes the frame the satellites of the old root
/// carry when its receiver phase bias is pinned at the value the last solve gave it, in place of 0;
/// then nothing steps.  The row pins the handover when all of these hold:
///  - the datum receiver is not a root of the last election (a root that stays a root keeps the target
///    it was pinned at, if it has one: its bias is not refreshed by the carry while it is pinned);
///  - some satellite of the component remembers another root;
///  - the datum receiver had a parent edge in the last tree on the band, whose satellite's remembered
///    root is the old root (otherwise the old root is unknown);
///  - the component is the keeper of that old root (@ref buildRootKeepers), or, with the merge and
///    split row armed, any other piece of it, so a split's other pieces keep the frame too; off, they
///    run as built;
///  - the datum receiver has a receiver phase-bias carry no older than the carry horizon.
/// Every other handover runs the as-built rule and is counted by cause.  A pinned handover records the
/// old root, so that the satellite edges below the receiver that remember it are not marked unknown
/// (@ref draftPinStep).  Every handover counted here is recorded with its outcome in the epoch's chain record,
/// whether or not the observatory is armed.
///
/// @param plan       The component (its datum receiver is the new root).
/// @param comp_index The observatory's component index of the component on this band.
void applyRootRow(ChainElection& el, const ChainBand& band, const ChainComponentPlan& plan,
                  int comp_index) {
    const std::size_t r = plan.r1;
    const std::string& name = el.stations[r].name;
    const StationId sid{static_cast<int>(r)};
    auto& cnt = el.ctx.counters;
    // A root that stays a root keeps its pin target.
    if (el.prev_roots.count({band.key, name}) != 0) {
        const double* kept = net::get(el.entities.stations, sid, &net::StationState::signals,
                                      band.rpb_key, &net::StationSignalState::eq34_root_rpb_target);
        if (kept != nullptr) {
            el.stations[r].pinned_rpb_targets[band.rpb_key] = *kept;
            el.new_root_targets[ChainStationBand{static_cast<int>(r), band.key}] = *kept;
        }
        return;
    }
    if (!anySatRemembersOtherRoot(el, band, plan.sats, name)) return;   // a first election or a new component
    ++cnt.eq34_root_handovers;
    ChainRootObs rec;
    rec.group    = band.text;
    rec.signal   = band.signal;
    rec.comp     = comp_index;
    rec.new_root = name;
    auto decided = [&](ChainRootOutcome outcome, long long& counter) {
        ++counter;
        rec.outcome = outcome;
        el.chain_obs.roots.push_back(rec);
    };
    // The old root: the root the satellite that was this receiver's parent remembers.
    const std::string* parent = net::get(el.entities.stations, sid, &net::StationState::signals,
                                         band.text, &net::StationSignalState::eq34_rx_parent);
    const std::string* old_root =
        parent == nullptr ? nullptr
                          : net::getSig(el.sig_rows, StateKeys::makeAmbiguityKey(*parent, band.signal),
                                        &net::SatSignalState::eq34_sat_root);
    if (old_root == nullptr) { decided(ChainRootOutcome::NotVertex, cnt.eq34_root_not_vertex); return; }
    rec.old_root = *old_root;
    const auto keeper = el.root_keepers.find({band.key, *old_root});
    const bool in_table = keeper != el.root_keepers.end();
    rec.split = in_table && keeper->second != &plan;
    if (!in_table || (rec.split && !el.merge_split_row)) {
        decided(ChainRootOutcome::NotKeeper, cnt.eq34_root_not_keeper);
        return;
    }
    const LocalCarry* rc = net::get(el.sta_rows, sid, &net::StationState::signals, band.rpb_key,
                                    &net::StationSignalState::rpb);
    const double gap = rc == nullptr ? 0.0 : el.now_s - rc->last_seen_s;
    if (rc == nullptr || !(gap >= 0.0 && gap <= el.ctx.knobs.pl_max_gap_s)) {
        if (rec.split) ++cnt.eq34_split_no_carry;
        decided(ChainRootOutcome::NoCarry, cnt.eq34_root_not_carry);
        return;
    }
    el.stations[r].pinned_rpb_targets[band.rpb_key] = rc->value_abs;
    el.new_root_targets[ChainStationBand{static_cast<int>(r), band.key}] = rc->value_abs;
    el.root_handed[{band.key, r}] = *old_root;
    rec.target_m = rc->value_abs;
    rec.sigma_m  = std::sqrt(rc->var);
    ++cnt.eq34_root_pinned;
    if (rec.split) ++cnt.eq34_split_pinned;
    rec.outcome = ChainRootOutcome::Pinned;
    el.chain_obs.roots.push_back(rec);
}

/// Remember both endpoints of a recorded tree edge as vertices of this election's tree on the
/// band, for the next election's @c eq34_tree_seen.
void noteTreeVertices(ChainElection& el, const ChainBand& band, std::size_t ri, const std::string& band_amb) {
    el.new_seen_sats.insert(band_amb);
    el.new_seen_rx.insert(ChainStationBand{static_cast<int>(ri), band.key});
}

/// Record the pin: the target the station folds, the next epoch's baseline and the pin count.
/// eq34 reattach hygiene (docs/SPEC_eq34_reattach_hygiene.md): this pin's host arc is (ri, amb)
/// whichever endpoint the edge attaches.  Count the reattach (the satellite-side host moved;
/// networkSolPrep traces this event as PHASE_DATUM/eq34_reattach) and, when the host arc is younger than the end of
/// the fresh-pin ramp, give the pin fold an INC-3 sigma multiplier so the datum row is
/// soft enough for the data to pull the cold ambiguity instead of re-levelling the component onto
/// its code-seeded value.  Inert (no map entry, no counter) when the reattach hygiene is off.
void notePin(ChainElection& el, std::size_t ri, const std::string& arc_amb, bool sat_is_child,
             const PinDraft& d) {
    el.new_prev_target[{static_cast<int>(ri), arc_amb}] = d.target;
    el.stations[ri].pinned_amb_targets[arc_amb] = d.target;
    ++el.n_pins;
    if (el.hyg.active) {
        if (d.edge_changed && sat_is_child) ++el.ctx.counters.hyg.reattaches;
        const double sc = el.hyg.pinSigmaScale(ri, arc_amb);
        if (sc > 1.0) {
            el.stations[ri].pinned_amb_sigma_scale[arc_amb] = sc;
            ++el.ctx.counters.hyg.fresh_pin_ramps;
        }
    }
}

/// The frame observatory's record of one tree edge: the facts the as-built rule used and what it
/// did with them.  Only appends to the epoch's ChainEpochObs; nothing in the election reads it.
void traceTreeEdge(ChainElection& el, const ChainFamily& fam, const ChainBand& band,
                   const ChainComponentPlan& plan, int comp_index, std::size_t ri,
                   const std::string& sat, const ChainEdgeKeys& k, bool sat_is_child,
                   const arcgraph::TreeEdge& edge, const PinDraft& d) {
    ChainEdgeObs o;
    o.group = band.text;
    o.sys = constellationKey(fam.sys);
    o.signal = band.signal;
    o.family = fam.kind();
    o.comp = comp_index;
    o.r1 = el.stations[plan.r1].name;
    o.station = static_cast<int>(ri);
    o.station_name = el.stations[ri].name;
    o.sat = sat;
    o.sat_is_child = sat_is_child;
    const std::string rkey = chainVertexKey(static_cast<int>(ri)), skey = chainVertexKey(sat);
    o.child  = sat_is_child ? skey : rkey;
    o.parent = sat_is_child ? rkey : skey;
    o.lambda_m = band.lambda_m;
    // The facts as the election realized them, and the as-built facts they replace (the same
    // unless an event row decided the edge).
    const PinAsBuilt ab = asBuilt(d);
    o.target_m = d.target;
    if (const double* pt = chainPrevTarget(el, static_cast<int>(ri), k.arc))
        o.prev_target_m = *pt;
    o.carry_m = d.carry_val;
    o.pinmove_m = d.pinmove;
    o.known = d.known;
    o.edge_changed = d.edge_changed;
    o.row_armed = d.held || d.root_kept;
    o.slip_released = d.released && d.release_row == ChainReleaseRow::Slip;
    o.merge_released = d.released && d.release_row == ChainReleaseRow::Merge;
    o.absorbed = d.absorbed;
    o.merge_from = d.merge_from;
    o.merge_into = d.merge_into;
    o.legacy_target_m = ab.target;
    o.legacy_pinmove_m = ab.pinmove;
    o.legacy_known = ab.known;
    // The incumbent tree (last epoch's, replaced only after the election): this arc as the
    // satellite's parent edge or as the station's.
    const IncumbentEdge inc = incumbentEdgeOf(el, band, ri, sat, k.band);
    const std::string* inc_sat = inc.inc_sat;
    const std::string* inc_rx  = inc.inc_rx;
    const bool was_sat_edge = inc.was_sat_edge;
    const bool was_rx_edge  = inc.was_rx_edge;
    if (sat_is_child) {
        o.had_parent = inc_sat != nullptr;
        o.incumbent_same = was_sat_edge;
        o.incumbent_flipped = !was_sat_edge && was_rx_edge;
        if (inc_sat != nullptr) {
            const auto ix = el.chain_index_of.find(*inc_sat);
            o.prev_parent = ix != el.chain_index_of.end() ? chainVertexKey(static_cast<int>(ix->second)) : std::string();
        }
        const std::string* rt = net::getSig(el.sig_rows, k.band, &net::SatSignalState::eq34_sat_root);
        o.root_unknown = rt != nullptr && *rt != el.stations[plan.r1].name;
    } else {
        o.had_parent = inc_rx != nullptr;
        o.incumbent_same = was_rx_edge;
        o.incumbent_flipped = !was_rx_edge && was_sat_edge;
        if (inc_rx != nullptr) o.prev_parent = chainVertexKey(*inc_rx);
    }
    // The cause names what the as-built rule did or would have done.
    if (o.root_unknown)          o.cause = ChainLegacyCause::RootHandover;
    else if (ab.seed_deferred)   o.cause = ChainLegacyCause::SeedDeferred;
    else if (ab.seed_rounded && ab.pinmove != 0.0 && !ab.frame_shiftable)
                                 o.cause = ChainLegacyCause::SeedStep;
    else if (ab.edge_changed)
        o.cause = std::isfinite(d.carry_val) ? ChainLegacyCause::RehostCarry
                : ab.frame_shiftable         ? ChainLegacyCause::RehostFramed
                                             : ChainLegacyCause::RehostCold;
    else o.cause = std::isfinite(o.prev_target_m) ? ChainLegacyCause::SameEdge
                                                  : ChainLegacyCause::FirstSighting;
    o.from_incumbent = edge.from_incumbent;
    o.second_pass = edge.pass == 2;
    o.held_first = edge.held_first;
    const auto sc = el.stations[ri].pinned_amb_sigma_scale.find(k.arc);
    if (sc != el.stations[ri].pinned_amb_sigma_scale.end() && sc->second > 1.0) {
        o.sigma_scale = sc->second;
        ++el.chain_obs.soft_pins;
    }
    ArcLifeKeys lk;
    lk.arc = std::make_tuple(static_cast<int>(ri), sat, k.arc_signal);
    lk.amb = {static_cast<int>(ri), k.arc};
    const ArcLifeStamp ls = arcLifeStamp(el.ctx, lk);
    o.life_stamp = fmt::format("g{}.r{}.c{}.b{}.d{}.l{:.0f}.f{}", ls.adm_generation,
                               ls.adm_run_start, ls.has_carry ? 1 : 0, ls.birth_ep,
                               ls.dropped_ep, ls.relevel_s, ls.flag_ep);
    el.chain_obs.edges.push_back(std::move(o));
}

/// Record one tree edge (r, s): pin ambiguity z^s_r at station r, on one band.  Target = 0 on a
/// first-sighting edge (unless seed-round applies); on a re-pin of an already-lit (sat, signal),
/// the |.|-minimizing integer (see draftPinTarget), so the emitted-bias frame step is about 0
/// cycles.  The edge's attach side selects which endpoint it attaches.
///
/// @param plan       The tree the edge hangs in (its datum receiver is the satellite's root).
/// @param comp_index The observatory's component index of that tree on this band.
/// @param walk       The band's walk (the merge and split row reads and records the vertices' old trees).
/// @return The edge as the shift walk consumes it.
TreeStep recordTreeEdge(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg,
                        const ChainBand& band, const ChainComponentPlan& plan, int comp_index,
                        const arcgraph::TreeEdge& edge, BandWalk& walk) {
    const int         sta_slot     = cg.graph.row_station[static_cast<size_t>(edge.arc)];
    const int         sat_slot     = cg.graph.row_sat[static_cast<size_t>(edge.arc)];
    const size_t      ri           = cg.staIdx(sta_slot);
    const std::string sat          = cg.satName(sat_slot);
    const bool        sat_is_child = edge.attaches_sat;
    const ChainEdgeKeys k = chainEdgeKeys(el, band, ri, sat);   // the arc's key and the satellite band's
    // Slip-aware: this arc is becoming a tree edge.  If it slipped this epoch, the election could
    // not avoid it (the component has no other route to the vertex), and every cycle through it
    // refloats.  Counted separately so that "deseeded > 0" is not read as "no slipped arc ended up
    // in the tree".
    if (chainArcSlipped(el, ri, sat, k.arc_signal)) ++el.ctx.counters.eq34_slip_readmitted;
    // Gap re-pin metric (I2): this edge was retained across a gap (its carry outlived the row
    // absence) and is resuming now.  The incumbent seed made it a recognized edge, so the
    // pin-to-round re-pins it to its pre-gap integer (step ~0) instead of the first-sighting 0 a
    // wholesale replace would have used.  Counts these re-pins.
    if (el.extend_only
        && net::hasArcAmb(el.arc_rows, static_cast<int>(ri), k.arc, &net::ArcState::eq34_retained_edge))
        ++el.ctx.counters.eq34_gap_repin_total;
    PinDraft d = draftPinTarget(el, band, ri, sat, k);
    draftPinStep(el, band, plan, ri, sat, k, sat_is_child, d);
    const int rv = arcgraph::stationVertex(cg.graph, sta_slot);
    const int sv = arcgraph::satVertex(cg.graph, sat_slot);
    if (el.merge_split_row) {
        applyMergeRow(el, band, plan, ri, k.band, sat_is_child, sat_is_child ? sv : rv, sat_is_child ? rv : sv, walk, d);
        const std::string& root_name = el.stations[plan.r1].name;
        if (sat_is_child) el.new_tree_root_sats[k.band] = root_name;
        else              el.new_tree_root_rx[ChainStationBand{static_cast<int>(ri), band.key}] = root_name;
    }
    const bool cut = chainArcCut(el, fam, ri, sat);   // a requested cut of a tree edge names the arc (chainArcCut)
    if (el.kept_row) applyKeptRow(el, band, plan, ri, sat, k, sat_is_child, cut, d);
    if (el.returning_row) applyReturningRow(el, fam.sys, band, ri, k, sat_is_child, d);
    if (el.remembersTrees()) noteTreeVertices(el, band, ri, k.band);
    if (sat_is_child && !el.level_now.empty()) applyLevelRow(el, band, ri, sat, k, d);
    if (el.rehost_row) applyRehostRow(el, band, ri, sat, k, sat_is_child, d);
    if (el.slip_row) applySlipRow(el, fam.sys, band, ri, sat, k, sat_is_child, cut, d);
    notePin(el, ri, k.arc, sat_is_child, d);
    traceTreeEdge(el, fam, band, plan, comp_index, ri, sat, k, sat_is_child, edge, d);
    return TreeStep{sat_is_child ? sv : rv, sat_is_child ? rv : sv, d.pinmove, d.known, d.frame_shiftable,
                    d.released, d.release_row, d.root_kept, d.tree_edge_split};
}

/// "No release".
constexpr std::size_t kNoRelease = static_cast<std::size_t>(-1);

/// The releasing rows' bookkeeping of one tree step in the walk.  A vertex lies in the moved side of
/// a cut release when its own edge was released or the vertex above it lies in one; the walk is in
/// attachment order, so a released vertex opens its release (the edge it was attached by, the
/// band and the component) and every vertex below it joins the nearest release above it: a vertex
/// of a moved side is listed once.  The satellites go to ChainElection::release_sats (the keys to
/// declare moved), the receivers to ChainElection::release_rx (whose carries releaseCutCarries
/// erases).
///
/// @return The index in ChainElection::releases of the release the vertex lies in, or kNoRelease.
std::size_t walkRelease(ChainElection& el, const ChainGraph& cg, const ChainBand& band,
                        const TreeStep& st, BandWalk& walk) {
    const auto v = static_cast<size_t>(st.child), p = static_cast<size_t>(st.parent);
    walk.vrelease[v] = (st.release || walk.vrelease[p]) ? 1 : 0;
    walk.vrel_root[v] = st.release ? st.child : walk.vrel_root[p];
    if (!walk.vrelease[v]) return kNoRelease;
    const int  n_sta      = static_cast<int>(cg.graph.stations.size());
    const bool sat_vertex = arcgraph::isSatVertex(cg.graph, st.child);
    if (st.release) {
        ChainReleaseObs r;
        r.row          = st.release_row;
        r.group        = band.text;
        r.signal       = band.signal;
        r.comp         = walk.trees[static_cast<size_t>(walk.owner[v])].comp;
        r.sat_is_child = sat_vertex;
        r.station      = static_cast<int>(cg.staIdx(sat_vertex ? st.parent : st.child));
        r.sat          = cg.satName((sat_vertex ? st.child : st.parent) - n_sta);
        r.vertex       = sat_vertex ? chainVertexKey(r.sat) : chainVertexKey(r.station);
        r.tree_edge_split = st.tree_edge_split;
        walk.release_of[st.child] = el.releases.size();
        el.releases.push_back(std::move(r));
    }
    const std::size_t idx = walk.release_of.at(walk.vrel_root[v]);
    ChainReleaseObs& r = el.releases[idx];
    if (sat_vertex) {
        const std::string sat = cg.satName(st.child - n_sta);
        r.sats.push_back(sat);
        el.release_sats[{sat, band.signal}] = idx;
    } else {
        const int sta = static_cast<int>(cg.staIdx(st.child));
        r.stations.push_back(sta);
        el.release_rx[ChainStationBand{sta, band.key}] = idx;
    }
    return idx;
}

/// Shift walk: the carry S-transformation (spec D4 "v2 = SHIFT"), realized at election, where the
/// step is known, so no emit-site plumbing is needed.  A pin displacement propagates down the
/// chain with alternating sign:
///   db_s = -d(delta_parent) - pinmove(edge)
///   d(delta_r) = -db_parent - pinmove(edge)
/// so the whole subtree's frame move is exact and every carried quantity can be transformed into
/// the new basis (variances untouched, no information lost) instead of erased.  Erase/skip
/// (eq34_reref) remains only where the step is not transformed: a re-pin with no carry, a root handover the root row
/// did not pin (common fractional), an edge a row released, a seed target deferred or moved, and, with the shift off,
/// any nonzero step.  `order` is in attachment order, parents strictly first, so one forward pass works; the parents'
/// steps are the band walk's (a root's is a known zero, seeded by the caller).
void walkFrameSteps(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg,
                    const ChainBand& band, const std::vector<TreeStep>& order, BandWalk& walk) {
    for (const TreeStep& st : order) {
        const auto v = static_cast<size_t>(st.child), p = static_cast<size_t>(st.parent);
        walk.vparent[v] = st.parent;
        // Shift off (default): any nonzero pin displacement is treated as unknown, so the
        // erase/skip hygiene handles it (the validated B4/B7-class behavior).  Shift on: exact
        // transforms flow to the apply block of the last step.  INC-2 adds a third case for one
        // edge class only, a seed-round re-host whose step came from the new host's own state, and
        // it composes with the walk unchanged: the nonzero step it seeds propagates through the
        // (pinmove == 0) frozen edges below it as it would in a shift-on run.
        const bool   k = st.known && walk.vknown[p]
                      && (el.shift_on || st.pinmove == 0.0 || st.shiftable);
        const double s = k ? (-walk.vshift[p] - st.pinmove) : 0.0;
        walk.vshift[v] = s;
        walk.vknown[v] = k ? 1 : 0;
        // A vertex in the moved side of a cut release is unknown (its released edge says so), so the
        // branches below re-reference its satellites and drop its receivers' carries; the release
        // only keeps the count of what it took.
        const std::size_t rel = el.cutsEdges() ? walkRelease(el, cg, band, st, walk) : kNoRelease;
        if (arcgraph::isSatVertex(cg.graph, st.child)) {
            const std::string sat =
                cg.satName(st.child - static_cast<int>(cg.graph.stations.size()));
            if (!k)          el.eq34_reref.insert({sat, band.signal});
            else if (s != 0.0) el.shift_sat[{sat, band.signal}] = s;
            if (k && st.root_kept) ++el.ctx.counters.eq34_root_kept_edges;
        } else {
            const int idx = static_cast<int>(cg.staIdx(st.child));
            if (!k) {
                // Unknown frame step: the carried delta_{r,sigma} belongs to an unrecoverable
                // retired frame.  Counted only when an entry was erased.
                if (net::drop(el.sta_rows, StationId{idx}, &net::StationState::signals, band.rpb_key,
                              &net::StationSignalState::rpb) != 0) {
                    prmRespond(el.ctx.counters.prm_resp, ResponseSite::RpbEq34Erase);
                    if (rel != kNoRelease) ++el.releases[rel].rpb;
                }
            } else if (s != 0.0) {
                el.shift_rxg[std::make_tuple(idx, rinexLetter(fam.sys), band.signal)] = s;
                el.shift_rpb[{idx, band.rpb_key}] = s;
            }
        }
    }
}


/// The observatory's depth and frame step of each recorded edge: the edges were appended from
/// index edge0 in the order of `order`, parents strictly first, so one forward pass works.
void observeDepths(ChainElection& el, const std::vector<TreeStep>& order, std::size_t edge0,
                   BandWalk& walk) {
    for (std::size_t k = 0; k < order.size(); ++k) {
        const auto v = static_cast<size_t>(order[k].child), p = static_cast<size_t>(order[k].parent);
        walk.vdepth[v] = walk.vdepth[p] + 1;
        ChainEdgeObs& o = el.chain_obs.edges[edge0 + k];
        o.depth = walk.vdepth[v];
        o.step_m = walk.vknown[v] ? walk.vshift[v] : std::numeric_limits<double>::quiet_NaN();
    }
}

/// The observatory's record of one tree: each edge's depth and frame step, then every chord's
/// fundamental cycle with the targets on its tree path.  The chords of the tree's own vertices
/// only: a vertex a band extension attaches afterwards has no chord record.
void observeTree(ChainElection& el, const ChainGraph& cg, int b, const ChainBand& band,
                 const arcgraph::SpanningForest& forest, const std::vector<TreeStep>& order,
                 std::size_t edge0, std::size_t obs, BandWalk& walk) {
    ChainEpochObs& chain_obs = el.chain_obs;
    observeDepths(el, order, edge0, walk);
    std::map<std::pair<int, std::string>, double> target_of;   // (station, sat) -> target
    for (std::size_t k = 0; k < order.size(); ++k) {
        const ChainEdgeObs& o = chain_obs.edges[edge0 + k];
        target_of[{o.station, o.sat}] = o.target_m;
    }
    chain_obs.comps[obs].n_edges = static_cast<int>(order.size());
    const arcgraph::CycleBasis basis = arcgraph::fundamentalBasis(cg.graph, forest, b);
    for (const arcgraph::BasisCycle& bc : basis.cycles) {
        ChainChordCycle cc;
        cc.station = static_cast<int>(cg.staIdx(cg.graph.row_station[static_cast<size_t>(bc.pivot_arc)]));
        cc.sat = cg.satName(cg.graph.row_sat[static_cast<size_t>(bc.pivot_arc)]);
        cc.signal = band.signal;
        cc.cycle = bc.cycle;
        for (const arcgraph::CycleTerm& term : bc.cycle.terms) {
            const int ts = term.arc.station.index;
            const std::string tsat = term.arc.sat.str();
            if (ts == cc.station && tsat == cc.sat) continue;   // the chord itself
            const auto it = target_of.find({ts, tsat});
            if (it == target_of.end() || !(band.lambda_m > 0.0)) {
                cc.pins_integer = false;
                continue;
            }
            const double kc = it->second / band.lambda_m;
            if (std::abs(kc - std::round(kc)) > 1e-6) cc.pins_integer = false;
            cc.pin_sum_cyc += term.coeff * kc;
        }
        chain_obs.chords.push_back(std::move(cc));
    }
}

/// Record one component's tree on one band: the datum receiver's receiver phase-bias pin and the
/// declared gauge dimension, the observatory's component record, the pin of every tree edge in
/// attachment order and the shift walk down them.  recordTreeEdge is replayed over the forest's
/// edges in attachment order once the walk is done, which is exact because the walk reads nothing
/// recordTreeEdge writes; each edge gives the shift walk a TreeStep (child, parent, the pin's frame step).
///
/// Per (constellation, signal) connected component with n_c stations and m_c satellites:
/// (n_c + m_c - 1) tree-edge ambiguity pins + 1 RPB pin = n_c + m_c, the gauge dimension.  Every
/// RPB-carrying station is a tree vertex, so it gets at least one pin and its N_rr stays PD (the
/// rank invariant D3c).
///
/// @param b    The family band index.
/// @param plan The component's plan (its datum receiver, its forest and its bridged roots).
/// @param walk The band's walk; the tree is entered into it.
void electBandComponent(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg, int b,
                        const ChainComponentPlan& plan, BandWalk& walk) {
    const ChainBand& band = fam.bands[static_cast<size_t>(b)];
    const int n_members = static_cast<int>(plan.rx_list.size() + plan.sats.size());   // n_c + m_c
    // r1's RPB pin: the receiver half of the gauge (delta_{r1,sigma}=0).
    el.stations[plan.r1].pinned_rpb_keys.insert(band.rpb_key);
    if (el.root_row) applyRootRow(el, band, plan, walk.next_comp);
    if (el.remembersTrees()) el.new_seen_rx.insert(ChainStationBand{static_cast<int>(plan.r1), band.key});
    ++el.n_pins;
    el.gauge_dim += n_members;
    el.events.phase_datum.eq34_epoch_declared[band.text] += n_members;
    // The observatory's record of this component; its edges follow from index edge0
    // (recordTreeEdge appends them in attachment order, as `order`).
    const int comp_index = walk.next_comp++;
    const std::size_t edge0 = el.chain_obs.edges.size();
    const std::size_t obs = el.chain_obs.comps.size();
    {
        ChainComponentObs k;
        k.group = band.text;
        k.sys = constellationKey(fam.sys);
        k.signal = band.signal;
        k.comp = comp_index;
        k.r1 = el.stations[plan.r1].name;
        k.r1_station = static_cast<int>(plan.r1);
        for (size_t i : plan.rx_list) k.stations.push_back(static_cast<int>(i));
        k.sats = plan.sats;
        k.declared = n_members;
        el.chain_obs.comps.push_back(std::move(k));
    }
    // A bridged satellite's gauge is realized on the shared side, by a soft pseudo-obs row holding
    // b_s at its last solved level (networkInjectPinBridgePrior).  Bridge rows are counted as
    // pins for the rank cross-check.
    for (int k : plan.bridged) {
        ++el.n_pins;
        // Audit: a bridge pin is realized on the shared side, so the station-side fold
        // expectation is declared - bridged.
        ++el.events.phase_datum.eq34_epoch_bridged[band.text];
        el.chain_obs.comps[obs].bridged.push_back(cg.satName(k));
        ++el.chain_obs.bridges;
    }
    walk.trees.push_back(BandWalk::Tree{&plan, comp_index, obs});
    for (int v : plan.vertices) walk.owner[static_cast<size_t>(v)] = static_cast<int>(walk.trees.size()) - 1;
    // The merge and split row: the walk starts from the old trees of its roots, which join this election's memory.
    if (el.merge_split_row) {
        const std::string& root_name = el.stations[plan.r1].name;
        walk.vold_root[static_cast<size_t>(plan.roots.front())] = oldTreeRootOf(el, band, plan.r1, "", false);
        el.new_tree_root_rx[ChainStationBand{static_cast<int>(plan.r1), band.key}] = root_name;
        for (int k : plan.bridged) {
            const std::string band_amb = StateKeys::makeAmbiguityKey(cg.satName(k), band.signal);
            walk.vold_root[static_cast<size_t>(arcgraph::satVertex(cg.graph, k))] =
                oldTreeRootOf(el, band, plan.r1, band_amb, true);
            el.new_tree_root_sats[band_amb] = root_name;
        }
    }
    std::vector<TreeStep> order;
    for (const arcgraph::TreeEdge& edge : plan.forest.edges) {
        // A new edge on a non-eligible host is an unavoidable cold pin (the second pass admitted it); one the
        // station verdict's bar made ineligible is not hygiene's.
        if (edge.ineligible_host
            && !el.barred(static_cast<std::size_t>(cg.graph.rows[static_cast<std::size_t>(edge.arc)].station.index), fam.sys))
            ++el.ctx.counters.hyg.cold_fallback_pins;
        if (el.slip_row) walk.tree_arcs.insert(edge.arc);
        order.push_back(recordTreeEdge(el, fam, cg, band, plan, comp_index, edge, walk));
    }
    // r1 and every bridged satellite are roots of the walk.  A bridged satellite's frame does not
    // move either (the bridge row holds b_s at its previous value), so it seeds the walk with a
    // known zero step.  The subtree below it therefore keeps its carries instead of being
    // re-referenced (no eq34_reref entry, no local-carry erase); this is the purpose of the bridge.
    for (int r : plan.roots) {
        walk.vshift[static_cast<size_t>(r)] = 0.0;
        walk.vknown[static_cast<size_t>(r)] = 1;
    }
    walkFrameSteps(el, fam, cg, band, order, walk);
    observeTree(el, cg, b, band, plan.forest, order, edge0, obs, walk);
}

/// Attach the vertices that only band b tracks to the pair trees of the component K they connect
/// to (K: a component of the band's own graph that holds pair-tree vertices).  The pair trees'
/// vertices are the roots, band b's own incumbent arcs the seed; every edge the growth records
/// attaches one band-only vertex through an arc only band b carries, and is pinned on band b
/// alone, under the pair tree that vertex hangs in.  The shift walk continues over them from
/// their parents' steps.
void extendPairTrees(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg, int b,
                     const arcgraph::Component& comp, const std::vector<int>& in_pair,
                     const std::vector<int>& band_only, const std::vector<int>& band_seeds,
                     const arcgraph::ForestRules& rules, const std::vector<int>& chain_rank,
                     const std::vector<int>& station_rank, BandWalk& walk) {
    const ChainBand& band = fam.bands[static_cast<size_t>(b)];
    const arcgraph::SpanningForest forest =
        arcgraph::growChainForest(cg.graph, comp, in_pair, band_seeds, rules, chain_rank, station_rank);
    // The band-only vertices join the gauge: n_c + m_c grows by one per vertex, and each takes a
    // tree-edge pin (counted as the edges are recorded).
    el.gauge_dim += static_cast<int>(band_only.size());
    el.events.phase_datum.eq34_epoch_declared[band.text] += static_cast<int>(band_only.size());
    const std::size_t edge0 = el.chain_obs.edges.size();
    std::vector<TreeStep> order;
    for (const arcgraph::TreeEdge& edge : forest.edges) {
        if (edge.ineligible_host
            && !el.barred(static_cast<std::size_t>(cg.graph.rows[static_cast<std::size_t>(edge.arc)].station.index), fam.sys))
            ++el.ctx.counters.hyg.cold_fallback_pins;
        const auto arc = static_cast<size_t>(edge.arc);
        const int sv = arcgraph::stationVertex(cg.graph, cg.graph.row_station[arc]);
        const int kv = arcgraph::satVertex(cg.graph, cg.graph.row_sat[arc]);
        const int child  = edge.attaches_sat ? kv : sv;
        const int parent = edge.attaches_sat ? sv : kv;
        const int tree = walk.owner[static_cast<size_t>(parent)];   // the parent was attached before its child
        walk.owner[static_cast<size_t>(child)] = tree;
        const BandWalk::Tree& t = walk.trees[static_cast<size_t>(tree)];
        if (el.slip_row) walk.tree_arcs.insert(edge.arc);
        order.push_back(recordTreeEdge(el, fam, cg, band, *t.plan, t.comp, edge, walk));
        ++el.ctx.counters.eq34_pair_ext_edges;
    }
    walkFrameSteps(el, fam, cg, band, order, walk);
    observeDepths(el, order, edge0, walk);
    // Each attached vertex joins the observatory's record of the tree it hangs in.
    for (const TreeStep& st : order) {
        ChainComponentObs& k = el.chain_obs.comps[walk.trees[static_cast<size_t>(
            walk.owner[static_cast<size_t>(st.child)])].obs];
        if (arcgraph::isSatVertex(cg.graph, st.child))
            k.sats.push_back(cg.satName(st.child - static_cast<int>(cg.graph.stations.size())));
        else
            k.stations.push_back(static_cast<int>(cg.staIdx(st.child)));
        ++k.declared;
        ++k.n_edges;
    }
}

/// The band extension of a pair family (band b): the vertices that band tracks and no pair tree
/// attached.  A band-only vertex is one whose arcs on the band are all arcs the other band does
/// not carry.  Each component K of the band's own graph that holds some is either attached to the
/// pair trees it touches (extendPairTrees) or, when it holds no pair-tree vertex at all, elected
/// on its own as a one-band component (its datum receiver among its stations, its receiver
/// phase-bias pin on this band, its tree).
///
/// @param band_seeds Band b's incumbent arcs (the arcs of that band's own maps).
void extendBand(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg, int b,
                const std::vector<int>& band_seeds, const std::vector<int>& chain_rank,
                const std::vector<int>& station_rank, BandWalk& walk) {
    const ChainBand& band = fam.bands[static_cast<size_t>(b)];
    const auto bit = static_cast<std::uint8_t>(1u << b);
    arcgraph::ForestRules rules = chainForestRules(el, bit);
    const std::vector<char> held = chainHeldArcs(el, fam, cg);
    if (!held.empty()) rules.held_arcs = &held;
    for (const arcgraph::Component& comp : arcgraph::arcComponents(cg.graph, bit, chain_rank)) {
        std::vector<int> in_pair, band_only;   // the component's vertices, in ascending vertex id
        for (int s : comp.stations) {
            const int v = arcgraph::stationVertex(cg.graph, s);
            (walk.owner[static_cast<size_t>(v)] >= 0 ? in_pair : band_only).push_back(v);
        }
        for (int k : comp.sats) {
            const int v = arcgraph::satVertex(cg.graph, k);
            (walk.owner[static_cast<size_t>(v)] >= 0 ? in_pair : band_only).push_back(v);
        }
        if (band_only.empty()) continue;
        if (!in_pair.empty()) {
            extendPairTrees(el, fam, cg, b, comp, in_pair, band_only, band_seeds, rules, chain_rank,
                            station_rank, walk);
            continue;
        }
        std::optional<ChainComponentPlan> plan =
            planChainComponent(el, fam, cg, comp, &band, 1, band_seeds, rules, chain_rank, station_rank);
        if (!plan) continue;
        walk.band_only.push_back(std::move(*plan));
        ++el.ctx.counters.eq34_pair_band_only_comps;
        electBandComponent(el, fam, cg, b, walk.band_only.back(), walk);
    }
}

/// The slip row's record of the edges of one band that left the tree because their arc slipped: the
/// incumbent edges that lost their seat and are no tree edge of the band after the walk.  An arc the
/// second pass took back is the edge's own row's (@ref applySlipRow, or the kept row on the band whose
/// arc did not slip), and an arc absent from this band left it for that reason, so neither counts.  The
/// old child's vertex says where it hangs now, and which release took its moved side.
///
/// @param b       The family band index.
/// @param slipped The band's edges that lost their seat (@ref ChainSeeds::slipped).
/// @param walk    The band's walk, done.
void noteDeseats(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg, std::size_t b,
                 const std::vector<SlippedSeed>& slipped, const BandWalk& walk) {
    const ChainBand& band = fam.bands[b];
    const auto bit = static_cast<std::uint8_t>(1u << b);
    auto& cnt = el.ctx.counters;
    for (const SlippedSeed& seed : slipped) {
        const auto arc = static_cast<std::size_t>(seed.arc);
        if (walk.tree_arcs.count(seed.arc) != 0 || (cg.graph.rows[arc].present & bit) == 0) continue;
        const int sta_slot = cg.graph.row_station[arc], sat_slot = cg.graph.row_sat[arc];
        const std::size_t ri = cg.staIdx(sta_slot);
        const std::string sat = cg.satName(sat_slot);
        const std::pair<int, std::string> key{static_cast<int>(ri), chainEdgeKeys(el, band, ri, sat).arc};
        const std::uint16_t cause = tallySlipCause(el, key);
        const bool latched = chainArcLatched(el, ri, key.second);
        const bool cut = !latched && chainArcCut(el, fam, ri, sat);   // a cut of the tree-edge test, not a slip
        ++cnt.eq34_sl_deseated;
        if (!latched && !cut) ++cnt.eq34_sl_deseated_family;
        const int rv = arcgraph::stationVertex(cg.graph, sta_slot);
        const int sv = arcgraph::satVertex(cg.graph, sat_slot);
        const auto vertexKey = [&](int v) {
            return arcgraph::isSatVertex(cg.graph, v)
                       ? chainVertexKey(cg.satName(v - static_cast<int>(cg.graph.stations.size())))
                       : chainVertexKey(static_cast<int>(cg.staIdx(v)));
        };
        const auto child = static_cast<std::size_t>(seed.sat_is_child ? sv : rv);
        ChainDeseatObs o;
        o.group = band.text;
        o.signal = band.signal;
        o.station = static_cast<int>(ri);
        o.station_name = el.stations[ri].name;
        o.sat = sat;
        o.sat_is_child = seed.sat_is_child;
        o.child = vertexKey(static_cast<int>(child));
        o.parent = vertexKey(seed.sat_is_child ? rv : sv);
        o.lambda_m = band.lambda_m;
        if (const double* prev = chainPrevTarget(el, key.first, key.second))
            o.prev_target_m = *prev;
        o.cause = cause;
        o.band_latched = latched;
        o.tree_edge_split = cut;
        if (walk.owner[child] >= 0) o.comp = walk.trees[static_cast<std::size_t>(walk.owner[child])].comp;
        if (walk.vparent[child] >= 0) o.new_parent = vertexKey(walk.vparent[child]);
        if (walk.vrelease[child]) {
            const ChainReleaseObs& rel = el.releases[walk.release_of.at(walk.vrel_root[child])];
            o.released = true;
            o.release_row = rel.row;
            o.release_station = rel.station;
            o.release_sat = rel.sat;
            o.release_vertex = rel.vertex;
        }
        el.chain_obs.deseats.push_back(std::move(o));
    }
}

/// How the highest-first growth hung a family's trees at this election (network.phase_datum_eq34_highest_first), into
/// the run counters: the new edges it took, those a held link took before it, the edges kept, and the deepest vertex.
void tallyHighestFirst(ChainElection& el, const ChainGraph& cg, const ChainFamilyPlan& plan) {
    auto& c = el.ctx.counters.eq34_highest;
    for (const ChainComponentPlan& cp : plan.comps) {
        ++c.elections;
        std::vector<int> depth(cg.nVertices(), 0);   // edges from the root; every parent comes before its children
        for (const arcgraph::TreeEdge& e : cp.forest.edges) {
            if (e.highest_first)       ++c.edges;
            else if (e.held_first)     ++c.held;
            else if (e.from_incumbent) ++c.kept;
            const auto arc = static_cast<std::size_t>(e.arc);
            const int sv = arcgraph::stationVertex(cg.graph, cg.graph.row_station[arc]);
            const int kv = arcgraph::satVertex(cg.graph, cg.graph.row_sat[arc]);
            const int d = depth[static_cast<std::size_t>(e.attaches_sat ? sv : kv)] + 1;
            depth[static_cast<std::size_t>(e.attaches_sat ? kv : sv)] = d;
            c.max_depth = std::max(c.max_depth, d);
        }
    }
}

/// One move of the re-attachment the walk is asked to take on one band (network.ring_fix.reattach).
struct UntiedLead {
    std::string       signal;   ///< The band's signal.
    std::string       sat;      ///< The satellite.
    int               arc{-1};  ///< The chosen arc in this election's graph.
    RingFixUntiedMove move;     ///< The move (chosen station, family).
};

/// The moves of the re-attachment on this family's bands (network.ring_fix.reattach): each chosen arc becomes a lead
/// arc of rank 1, so the walk takes it as soon as its station is attached, before any incumbent, held or new edge
/// (the satellite's incumbent was not seeded, seedIncumbents).  A move whose arc is absent or slipped is missed at once,
/// its incumbent seeded as usual.
std::vector<UntiedLead> untiedLeads(ChainElection& el, const ChainFamily& fam, const ChainGraph& cg,
                                    std::vector<char>& lead_rank) {
    std::vector<UntiedLead> out;
    NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    if (rf == nullptr || !rf->reattach || rf->untied_moves.empty()) return out;
    const std::string ck = constellationKey(fam.sys);
    for (const ChainBand& band : fam.bands) {
        for (auto it = rf->untied_moves.begin(); it != rf->untied_moves.end();) {
            const std::string signal = it->first.first;
            const std::string sat = it->first.second;
            if (signal != band.signal || constellationKey(systemOfSat(sat)) != ck) {
                ++it;
                continue;
            }
            const int arc = untiedMoveArc(el, cg, fam, signal, sat);
            if (arc < 0) {
                const RingFixUntiedOutcome missed{it->second.family, signal, sat, it->second.station, -1, false};
                ++it;   // the outcome retires this move
                ringFixRecordUntiedOutcome(*rf, missed);
                continue;
            }
            if (lead_rank.empty()) lead_rank.assign(cg.graph.rows.size(), 0);
            lead_rank[static_cast<std::size_t>(arc)] = 1;
            out.push_back({signal, sat, arc, it->second});
            ++it;
        }
    }
    return out;
}

/// What the walk did with this family's moves (network.ring_fix.reattach): applied when the satellite's tree edge is
/// the chosen arc, missed otherwise (it was reached another way first).  The outcomes go to the ring fix's events and
/// the moves are consumed.
void tallyUntiedMoves(ChainElection& el, const ChainGraph& cg, const ChainFamilyPlan& plan,
                      const std::vector<UntiedLead>& leads) {
    NetworkRingFix* rf = el.ctx.carry.ring_fix.get();
    std::map<std::string, int> edge_of;   // satellite -> the arc that attaches it at this election
    for (const ChainComponentPlan& cp : plan.comps)
        for (const arcgraph::TreeEdge& e : cp.forest.edges)
            if (e.attaches_sat) edge_of[cg.satName(cg.graph.row_sat[static_cast<std::size_t>(e.arc)])] = e.arc;
    for (const UntiedLead& l : leads) {
        const auto e = edge_of.find(l.sat);
        const int taken = e == edge_of.end()
                              ? -1
                              : static_cast<int>(cg.staIdx(cg.graph.row_station[static_cast<std::size_t>(e->second)]));
        const bool applied = e != edge_of.end() && e->second == l.arc;
        ringFixRecordUntiedOutcome(*rf, {l.move.family, l.signal, l.sat, l.move.station, taken, applied});
    }
}

/// Elect one family: its graph, its incumbent seed, its components with their datum receivers
/// and forests, then per band the pins and the shift walk of every component (and, in a pair
/// family, the band's extension), and the datum receiver the band will remember (written when
/// the baselines advance).  The band loop is
/// outside the component loop, so a family whose bands' graphs coincide records its rows and
/// counts band by band, each in the order a one-band family has.
void electFamily(ChainElection& el, const ChainGroups& groups, const ChainFamily& fam) {
    const ChainGraph cg = buildChainGraph(el, groups, fam);
    takeLevelMoves(el, fam, cg);   // network.ring_fix.level_agreement: before the seed, which leaves out what a move replaces
    const ChainSeeds seeds = seedIncumbents(el, fam, cg);
    const std::vector<int> chain_rank = arcgraph::chainVertexRank(cg.graph);
    std::vector<int> station_rank;   // per station slot: the coverage
    for (int s = 0; s < static_cast<int>(cg.graph.stations.size()); ++s)
        station_rank.push_back(chainCoverage(el, fam.sys, cg.staIdx(s)));
    const ChainCascadeLead lead = chainCascadeLead(el, fam, cg, seeds);   // empty unless a cascade's third band
    std::vector<char> lead_rank = lead.rank;
    const std::vector<UntiedLead> untied = untiedLeads(el, fam, cg, lead_rank);   // network.ring_fix.reattach
    for (const auto& [sat, arc] : el.level_arc) {   // a move's arc is taken as soon as its station is attached
        (void)sat;
        if (lead_rank.empty()) lead_rank.assign(cg.graph.rows.size(), 0);
        lead_rank[static_cast<std::size_t>(arc)] = 1;
    }
    const ChainFamilyPlan plan = planChainFamily(el, fam, cg, seeds, chain_rank, station_rank, lead_rank);
    if (lead.cascade != nullptr) {
        std::set<int> untied_arcs;
        for (const UntiedLead& u : untied) untied_arcs.insert(u.arc);
        tallyCascadeTree(el, *lead.cascade, plan, untied_arcs);
    }
    if (!untied.empty()) tallyUntiedMoves(el, cg, plan, untied);
    if (el.highest_first) tallyHighestFirst(el, cg, plan);
    for (std::size_t b = 0; b < fam.bands.size(); ++b) {
        BandWalk walk(cg);
        if (el.root_row) buildRootKeepers(el, fam.bands[b], plan.comps);
        for (const ChainComponentPlan& cp : plan.comps)
            electBandComponent(el, fam, cg, static_cast<int>(b), cp, walk);
        if (fam.pair())
            extendBand(el, fam, cg, static_cast<int>(b), seeds.band[b], chain_rank, station_rank, walk);
        if (el.slip_row) noteDeseats(el, fam, cg, b, seeds.slipped[b], walk);
        if (!plan.best_datum_rx.empty()) el.new_datum_rx[fam.bands[b].key] = plan.best_datum_rx;
        el.elected_bands.insert(fam.bands[b].key);
    }
}

/// Rank cross-check (D3): recorded pins == sum (n_c + m_c).  A mismatch means a component was
/// mis-pinned before the W5 gate ever runs.
void checkChainGauge(const ChainElection& el) {
    const std::shared_ptr<spdlog::logger>& log = el.log;
    auto& eq34_mismatch_epochs = el.ctx.counters.eq34_mismatch_epochs;
    const int eq34_n_pins = el.n_pins, eq34_gauge_dim = el.gauge_dim;
    if (eq34_n_pins != eq34_gauge_dim) {
        ++eq34_mismatch_epochs;
        log->warn("Network[eq34]: pin/gauge mismatch — recorded {} pins vs "
                  "gauge dimension {} (Σ n_c+m_c over components); the W5 "
                  "null-space gate will catch an under/over-constrained datum.",
                  eq34_n_pins, eq34_gauge_dim);
    } else
        log->debug("Network[eq34]: chain datum — {} pins == gauge dim {} "
                   "(1 RPB + tree edges per component).",
                   eq34_n_pins, eq34_gauge_dim);
}

/// Carry hygiene (D4): erase the phase-leveling local carries for any re-referenced (sat,sigma) at
/// every station, before PASS B consumes the carry.  The b_s frame stepped by an amount the shift
/// walk did not transform, so the carried floats are stale.  They refloat in this epoch's solve (safe: the
/// realized wire step is usually 0 under pin-to-round, and erasing an already-integer carry costs
/// one epoch of continuity).
void eraseReferencedCarries(ChainElection& el) {
    NetworkRunContext& ctx = el.ctx;
    net::NetworkEntities& entities = el.entities;
    const std::shared_ptr<spdlog::logger>& log = el.log;
    auto& eq34_reref = el.eq34_reref;
    auto& eq34_reref_total = ctx.counters.eq34_reref_total;
    auto& eq34_erase_total = ctx.counters.eq34_erase_total;
    if (!eq34_reref.empty()) {
        eq34_reref_total += static_cast<long long>(eq34_reref.size());
        // The first post-resume epoch's share of that total, the quantity the
        // datum-continuity check is graded on (SPEC_event_harness §21.7).
        // Measure-only; the latch is cleared at the emit site, so a withheld first
        // epoch folds into the window.
        if (ctx.carry.resume_datum_first_ep)
            ctx.counters.n_resume_datum_first_reref +=
                static_cast<long long>(eq34_reref.size());
        int n_erased = 0;
        // The re-referenced (sat, signal) keys' leveling carries, at every station.
        net::eraseIf(entities.arcs, &net::ArcState::amb, [&](const ArcId& id, const LocalCarry&) {
            // The re-referenced keys are satellite bands; a carry is an arc, mapped to its band.
            const std::pair<std::string, std::string> key{
                net::satKey(id.sat), chainBandSignalOf(el, id.sat.sys, net::signalKey(id.signal))};
            if (eq34_reref.count(key)) {
                ++n_erased;
                ++ctx.counters.n_cr_eq34_reref;   // carry-retirement census: frame step
                prmRespond(ctx.counters.prm_resp, ResponseSite::AmbEq34Erase);
                // The carries of a satellite of a moved side are part of its cut release.
                const auto rel = el.release_sats.find(key);
                if (rel != el.release_sats.end()) ++el.releases[rel->second].arcs;
                return true;
            }
            return false;
        });
        eq34_erase_total += n_erased;
        if (n_erased > 0)
            log->debug("Network[eq34]: {} local ambiguity carry(ies) erased for "
                       "{} re-referenced (sat,σ) — refloat next epoch.",
                       n_erased, eq34_reref.size());
    }
}

/// The cut release of the carries, for the returning, rehost, slip and merge rows: every leveling carry that relates a moved side to
/// the rest is erased.  eraseReferencedCarries has erased the carries of the satellites of the moved
/// sides (the walk re-referenced them) at every station, present or absent; this erases the carries
/// of the receivers of the moved sides on their band, to every satellite outside the moved sides,
/// present or absent, so no chord to a satellite outside the cut survives in the old frame.  The
/// receivers' phase-bias carries were dropped by the walk.  It then counts what each release took,
/// adding the satellite phase-bias priors of the moved sides (the re-reference marginalizes those
/// this epoch; the count is measure-only), and writes the releases to the chain's record, which the ring fix reads.
void releaseCutCarries(ChainElection& el) {
    if (!el.cutsEdges()) return;
    NetworkRunContext& ctx = el.ctx;
    net::NetworkEntities& entities = el.entities;
    auto& cnt = ctx.counters;
    if (!el.release_rx.empty()) {
        std::set<int> stations;   // the receivers of the moved sides
        for (const auto& [key, rel] : el.release_rx) stations.insert(key.station);
        net::eraseIf(entities.arcs, &net::ArcState::amb, [&](const ArcId& id, const LocalCarry&) {
            if (stations.count(id.station.index) == 0) return false;
            const auto rel = el.release_rx.find(ChainStationBand{
                id.station.index,
                ChainGroupKey{id.sat.sys, chainBandSignalOf(el, id.sat.sys, net::signalKey(id.signal))}});
            if (rel == el.release_rx.end()) return false;
            ++el.releases[rel->second].arcs;
            ++cnt.n_cr_eq34_reref;   // carry-retirement census: frame step
            prmRespond(cnt.prm_resp, ResponseSite::AmbEq34Erase);
            return true;
        });
    }
    for (const CarryPrior& cp : ctx.carry.prev_carry) {
        if (cp.kind != SharedParamKind::PhaseBias) continue;
        const auto rel = el.release_sats.find({cp.sat, cp.signal});
        if (rel != el.release_sats.end()) ++el.releases[rel->second].pb;
    }
    // What each release took is counted under the row that released it.
    for (const ChainReleaseObs& r : el.releases) {
        const auto ofRow = [&r](long long& ret, long long& rh, long long& sl, long long& mg) -> long long& {
            switch (r.row) {
                case ChainReleaseRow::Rehost: return rh;
                case ChainReleaseRow::Slip:   return sl;
                case ChainReleaseRow::Merge:  return mg;
                default:                      return ret;
            }
        };
        ofRow(cnt.eq34_ret_arcs, cnt.eq34_rh_arcs, cnt.eq34_sl_arcs, cnt.eq34_mg_arcs) += r.arcs;
        ofRow(cnt.eq34_ret_rpb, cnt.eq34_rh_rpb, cnt.eq34_sl_rpb, cnt.eq34_mg_rpb) += r.rpb;
        ofRow(cnt.eq34_ret_pb, cnt.eq34_rh_pb, cnt.eq34_sl_pb, cnt.eq34_mg_pb) += r.pb;
        ofRow(cnt.eq34_ret_declared, cnt.eq34_rh_declared, cnt.eq34_sl_declared, cnt.eq34_mg_declared)
            += static_cast<long long>(r.sats.size());
        if (r.arcs + r.rpb + r.pb > 0)
            ++ofRow(cnt.eq34_ret_with_state, cnt.eq34_rh_with_state, cnt.eq34_sl_with_state, cnt.eq34_mg_with_state);
    }
    el.chain_obs.releases = el.releases;
}

/// Carry S-transformation apply (the carries move with the pins).  The text of the rule is the
/// comment at its start; the traversal itself is eq34ShiftCarry.
void applyCarryShift(ChainElection& el) {
    NetworkRunContext& ctx = el.ctx;
    net::NetworkEntities& entities = el.entities;
    const auto& shift_sat = el.shift_sat;
    const auto& shift_rxg = el.shift_rxg;
    const auto& shift_rpb = el.shift_rpb;
    auto& eq34_cpl_sprev_total = ctx.counters.eq34_cpl_sprev_total;
    auto& eq34_shift_total = ctx.counters.eq34_shift_total;
    // Carry S-transformation apply: shift every carried quantity into
    // this epoch's frame (Δz = −Δb_s − Δδ_r on the local ambiguity
    // carries; Δδ_r on the RPB carries; Δb_s on the shared PB carried
    // priors).  Variances untouched: this is an exact basis change,
    // not a refloat.  Runs before PASS B consumes any carry.
    //
    // Coupling references move with the carries (docs/record/SPEC_card1_coupling_carry.md
    // §14): D4 shifts `lc.value_abs` below and also every coupling `s_prev` on a
    // shifted PB column (SPEC_card1_coupling_carry §14).  A coupling row's RHS is
    // y = (value_abs − x_lin) + Σ_j M_j·ŝ_prev,j , and `CoupledShared::s_prev` and
    // `CarryPrior::value` hold the same number for the same identity (both are
    // `x_s(j)` at harvest: the LocalCarryHarvest.cpp s_prev assignment and the
    // prev_carry stash).  For a gauge-invariant row the two moves cancel under a
    // known frame step; shifting one reference without the other injects the frame
    // step as row bias.  The same rule holds at Relevel.cpp's eph
    // cutover: the row's functional u = r + Mᵀs is frame-consistent only if all
    // carried references move together.
    //
    // The coupling walk sits outside the per-carry `d != 0` guard, because a carry
    // whose own (sat,σ) did not move can still hold coupling terms on other
    // satellites' shifted columns.  Only `shift_sat` participates: SharedParamKind
    // spans satellite-side + SH columns, so the receiver-side maps
    // (`shift_rxg`/`shift_rpb`) have no coupling image.  The D4 erase above does not
    // cover these keys: the erase set (`eq34_reref`) and the shift set (`shift_sat`)
    // are mutually exclusive by construction at the population site, so the shifted
    // keys are exactly those whose carries survive.  With coupling off the stashes
    // are empty and the walk leaves the output byte-identical.
    // The walk is the traversal of carried references.  It moves the satellite phase biases, the ambiguities, the
    // receiver phase biases, and the s_prev of the phase-bias coupling terms in the ambiguity, wet-delay and receiver
    // phase-bias carries, in the order of CarrySite; with network.carry_rebase_complete the owed sites too.
    if (!shift_sat.empty() || !shift_rxg.empty()) {
        CarrySiteCounts prm_cc;
        long long n_shifted = 0, n_cpl = 0;
        eq34ShiftCarry(ctx.carry, entities, shift_sat, shift_rxg, shift_rpb, n_shifted, n_cpl, &prm_cc,
                       ctx.knobs.rebase_complete, &ctx.roster.phase_families);
        if (!shift_sat.empty()) eq34_cpl_sprev_total += n_cpl;
        eq34_shift_total += n_shifted;
        // The held emissions of the shifted families, left in the old
        // frame (PbHold is exempt from the shift).  Measure-only.
        net::forEach(ctx.entities.sat_signals, &net::SatSignalState::pb_hold,
                     [&](const SatSignalId& id, const net::PbHoldKey&) {
            const auto sh = shift_sat.find({net::satKey(id.sat), net::signalKey(id.signal)});
            if (sh != shift_sat.end() && sh->second != 0.0)
                ++ctx.counters.prm_pbhold_unmoved_at_shift;
        });
        ++ctx.counters.prm_ref_calls[static_cast<int>(CarryMechanism::Eq34Shift)];
        carryTallyMoved(ctx.counters.prm_ref_moved, CarryMechanism::Eq34Shift, prm_cc);
    }
}

/// I2 (de Jonge §3.5 extend-only): before the wholesale swap, merge
/// back the identity of any tree edge that was not seen this epoch but
/// whose phase-leveling carry (ArcState::amb) is still alive: its
/// sat-side parent (retained_anchor, joined to this_epoch_anchor when the
/// baselines advance), receiver-side parent
/// (new_rx_parent), component root (new_sat_root) and pinned integer
/// (new_prev_target).  A momentary row gap then does not count as a
/// dead arc.  The edge sits inert in the incumbent maps (never seeded,
/// because the seed admits live arcs only, so the spanning-forest
/// invariant holds), and in the epoch its arc resumes it is a
/// recognized incumbent whose pin-to-round re-pins to the same integer
/// (emitted-bias step ≈ 0) instead of re-leveling from a first-sighting
/// 0.  The carry's liveness serves as the age stamp: it is gap-pruned at
/// phase_leveling_max_gap_s, and a genuine reroute or handover erases
/// it, so an edge past that horizon (or re-referenced) is dropped and
/// refloats as a first sighting, by which point the peer carries are
/// gone too.  Keys are receiver-indexed pins {receiver idx,
/// "sat_signal"}; the two parent maps hold each edge in one direction.
void retainGapEdges(ChainElection& el) {
    NetworkRunContext& ctx = el.ctx;
    net::NetworkEntities& entities = el.entities;
    const net::SatSignalTable& sig_rows = el.sig_rows;
    const net::ArcTable& arc_rows = el.arc_rows;
    std::vector<NetStation>& stations = el.stations;
    const auto& this_epoch_anchor = el.this_epoch_anchor;
    auto& retained_anchor = el.retained_anchor;
    auto& new_rx_parent = el.new_rx_parent;
    auto& new_sat_root = el.new_sat_root;
    auto& new_prev_target = el.new_prev_target;
    auto& new_retained_edges = el.new_retained_edges;
    const bool eq34_extend_only = el.extend_only;
    if (eq34_extend_only) {
        std::map<std::string, size_t> gname2idx;
        for (size_t i = 0; i < stations.size(); ++i)
            gname2idx[stations[i].name] = i;
        auto carryAlive = [&](size_t idx, const std::string& sat,
                              const std::string& sig) -> bool {
            return (net::getArc(ctx.entities.arcs, std::make_tuple(
                static_cast<int>(idx), sat, sig), &net::ArcState::amb) != nullptr) != 0;
        };
        // The ambiguity key of the station's arc on a band whose carry is alive ("": none).  The arc is absent from
        // this epoch's census, so it is found among the band's arc signals (chainArcSignalsOf).
        auto aliveArcAmb = [&](size_t idx, System sys, const std::string& sat,
                               const std::string& band_signal) -> std::string {
            for (const std::string& a : chainArcSignalsOf(el, sys, band_signal))
                if (carryAlive(idx, sat, a)) return StateKeys::makeAmbiguityKey(sat, a);
            return std::string();
        };
        // Sat-side parents (amb → parent station) + their component roots.
        for (const auto& [sid, srow] : sig_rows) {
            if (!srow.anchor_incumbent) continue;
            const std::string amb = net::ambKey(sid);
            const std::string& sta = *srow.anchor_incumbent;
            if (this_epoch_anchor.count(amb)) continue;    // re-seen live
            if (sid.sat == SatId{} || sid.signal == SignalId{}) continue;   // a row that names no arc
            auto gi = gname2idx.find(sta);
            if (gi == gname2idx.end()) continue;
            // The retained edge is the parent station's arc on the band (amb is the satellite band's key).
            const std::string arc_amb = aliveArcAmb(gi->second, sid.sat.sys, net::satKey(sid.sat),
                                                    net::signalKey(sid.signal));
            if (arc_amb.empty()) continue;  // dead ⇒ drop
            retained_anchor.emplace(amb, sta);
            new_retained_edges.emplace(static_cast<int>(gi->second), arc_amb);
            const std::string* sr = net::getSig(sig_rows, amb, &net::SatSignalState::eq34_sat_root);
            if (sr != nullptr)
                new_sat_root.emplace(amb, *sr);
        }
        // Receiver-side parents (receiver band -> sat), from the station table's band cells.
        net::byStationName(entities.stations, entities.names,
                           [&](const StationId& sid, const net::StationState& row) {
          for (const auto& [family, cell] : row.signals) {
            if (!cell.eq34_rx_parent) continue;
            const std::optional<ChainGroupKey> band = chainBandOfText(family);
            if (!band) continue;
            const std::string& sat = *cell.eq34_rx_parent;
            auto gi = gname2idx.find(entities.names.names[sid.index]);
            if (gi == gname2idx.end()) continue;
            const ChainStationBand key{static_cast<int>(gi->second), *band};
            if (new_rx_parent.count(key)) continue;
            const std::string arc_amb = aliveArcAmb(gi->second, band->sys, sat, band->signal);
            if (arc_amb.empty()) continue;
            new_rx_parent.emplace(key, sat);
            new_retained_edges.emplace(static_cast<int>(gi->second), arc_amb);
          }
        });
        // Pinned integers ({receiver idx, "sat_signal"} → target): the previous targets as chainPrevTarget reads them.
        for (const auto& [aid, arow] : arc_rows) {
            const std::optional<double>& prev = arow.eq34_seed_realized ? arow.eq34_seed_realized : arow.eq34_prev_target;
            if (!prev) continue;
            const std::pair<int, std::string> k = net::arcPair(aid);
            const double tgt = *prev;
            if (new_prev_target.count(k)) continue;
            if (aid.sat == SatId{} || aid.signal == SignalId{}) continue;   // a row that names no arc
            if (!carryAlive(static_cast<size_t>(k.first), net::satKey(aid.sat), net::signalKey(aid.signal)))
                continue;
            new_prev_target.emplace(k, tgt);
        }
    }
}

/// Sticky baselines for next epoch: this epoch's tree becomes the
/// incumbent forest (sat parents + receiver parents, replaced
/// wholesale so the pair of maps always describes one tree), each
/// sat remembers its component root for the r1-handover check, and
/// each pin remembers its target for the same-station pinmove.
/// anchor_incumbent doubles as the was-lit gate for pin-to-round
/// (every tree sat has exactly one parent edge).
///
void advanceChainBaselines(ChainElection& el) {
    net::NetworkEntities& entities = el.entities;
    std::vector<NetStation>& stations = el.stations;
    const std::vector<bool>& present = el.present;
    const auto& sat_el = el.cnd.sat_el;
    auto& this_epoch_anchor = el.this_epoch_anchor;
    auto& new_rx_parent = el.new_rx_parent;
    auto& new_sat_root = el.new_sat_root;
    auto& new_prev_target = el.new_prev_target;
    auto& new_retained_edges = el.new_retained_edges;
    const bool eq34_extend_only = el.extend_only;
    const bool eq34_longevity = el.longevity || el.held_by_life;   // the arc life's rising test reads the snapshot
    // The tree edges kept across a row gap join this epoch's anchors (the epoch's event, which the emitter and the
    // oracle pin read, holds both), and the anchors become the incumbent forest.
    for (const auto& [amb, sta] : el.retained_anchor) this_epoch_anchor.emplace(amb, sta);
    net::assignSig(entities, &net::SatSignalState::anchor_incumbent, this_epoch_anchor);
    // The receiver-side parents are replaced wholesale (receiver band -> sat, keyed by the band's text in the table).
    net::dropAll(entities.stations, &net::StationState::signals,
                 &net::StationSignalState::eq34_rx_parent);
    for (const auto& [key, sat] : new_rx_parent)
        net::put(entities.stations, StationId{key.station}, &net::StationState::signals, chainBandText(key.band),
                 &net::StationSignalState::eq34_rx_parent) = sat;
    // Each band's remembered datum receiver: the receiver of its largest component at this election; a band with no
    // elected component keeps its last one.
    for (const auto& [band, rx] : el.new_datum_rx)
        net::put(entities.constellations, band.sys, &net::ConstellationState::channels, band.signal,
                 &net::ChannelState::datum_rx) = rx;
    net::assignSig(entities, &net::SatSignalState::eq34_sat_root, new_sat_root);
    net::assignArcAmb(entities, &net::ArcState::eq34_prev_target, new_prev_target);
    // The pin audit's fold-realized seed-round targets were this election's previous targets; the targets just
    // written replace them.
    net::dropAll(entities.arcs, &net::ArcState::eq34_seed_realized);
    // The pinned lives of this election's tree edges, replaced wholesale like the targets (an arc
    // that is no tree edge now drops out); written only with the kept row armed.
    if (el.kept_row)
        net::assignArcAmb(entities, &net::ArcState::eq34_pin_life, el.new_pin_life);
    // The vertices of this election's trees join the memory of the vertices seen in an earlier tree
    // (never cleared); written only with a row armed that reads it (the returning or the slip row).
    if (el.remembersTrees()) {
        for (const std::string& amb : el.new_seen_sats)
            if (const std::optional<SatSignalId> id = net::satSignalKey(amb))
                net::mark(entities.sat_signals, *id, &net::SatSignalState::eq34_tree_seen);
        for (const ChainStationBand& key : el.new_seen_rx)
            net::mark(entities.stations, StationId{key.station}, &net::StationState::signals, chainBandText(key.band),
                      &net::StationSignalState::eq34_tree_seen);
    }
    // The datum receivers the root row pinned at a carried value replace the memory of the targets
    // wholesale: a receiver that is no root now loses its target.  Written only with the root row armed.
    if (el.root_row) {
        net::dropAll(entities.stations, &net::StationState::signals,
                     &net::StationSignalState::eq34_root_rpb_target);
        for (const auto& [key, value] : el.new_root_targets)
            net::put(entities.stations, StationId{key.station}, &net::StationState::signals, chainRpbKey(key.band),
                     &net::StationSignalState::eq34_root_rpb_target) = value;
    }
    // The vertices of this election's trees with their datum receivers replace the memory of the last
    // election's trees wholesale.  Written only with the merge and split row armed.
    if (el.merge_split_row) {
        net::assignSig(entities, &net::SatSignalState::eq34_tree_root, el.new_tree_root_sats);
        net::dropAll(entities.stations, &net::StationState::signals, &net::StationSignalState::eq34_tree_root);
        for (const auto& [key, root] : el.new_tree_root_rx)
            net::put(entities.stations, StationId{key.station}, &net::StationState::signals, chainBandText(key.band),
                     &net::StationSignalState::eq34_tree_root) = root;
    }
    if (eq34_extend_only)
        net::assignArcAmbFlags(entities, &net::ArcState::eq34_retained_edge, new_retained_edges);
    // Snapshot this epoch's arc elevations (I4) so next epoch's arcLife
    // can tell a rising arc from a setting one.  Rebuilt wholesale (a
    // pruned arc drops out); skipped, so the map stays empty, when neither the
    // longevity election nor the held-first walk by life is on.
    if (eq34_longevity) {
        net::dropAll(entities.los, &net::LosState::eq34_prev_el);
        for (size_t i = 0; i < stations.size(); ++i) {
            if (!present[i]) continue;
            for (const auto& [sat, elevation] : sat_el[i])
                net::putLos(entities, static_cast<int>(i), sat, &net::LosState::eq34_prev_el) = elevation;
        }
    }
}

/// At the first election after a resume that restored the pinned lives: one line with what the kept
/// row judged (the ended lives by name), and the hand-off is cleared, so that from the next election
/// on the row compares this run's own stamps.
void closeRestoredLives(ChainElection& el) {
    if (!el.restored_lives) return;
    el.ctx.carry.resume.chain_pin_lives = false;   // written: consumed by this election
    const auto& c = el.ctx.counters;
    constexpr std::size_t kNamed = 20;
    std::string named;
    for (std::size_t i = 0; i < el.restored_ended.size() && i < kNamed; ++i)
        named += (i == 0 ? ": " : ", ") + el.restored_ended[i];
    if (el.restored_ended.size() > kNamed) named += fmt::format(" and {} more", el.restored_ended.size() - kNamed);
    el.log->info("Network (chain restore): the first election after the resume judged {} restored pinned life(s) "
                 "on this run's own ledger and flags: {} continue, {} ended{}.",
                 c.eq34_kept_restored_continued + c.eq34_kept_restored_ended, c.eq34_kept_restored_continued,
                 c.eq34_kept_restored_ended, named);
}

/// What later stages have to know of this election until a solution is stored, kept in the run's state.  The tree is
/// the incumbent from here on, so when the epoch ends without one (the rank gate, the sigma0 ceiling, a failed
/// solve) the next election finds no change.  The re-referenced satellites' carried phase biases, still in the old
/// frame, stay out of the folds until the stash replaces them, and the released keys reach the step declaration at
/// the next emission.
void keepMarksUntilStored(ChainElection& el) {
    auto& carry = el.ctx.carry;   // written: phase_anchor_reref, chain_release_keys
    carry.phase_anchor_reref.insert(el.eq34_reref.begin(), el.eq34_reref.end());
    const std::set<std::pair<std::string, std::string>> released = chainDeclaredKeys(el.chain_obs);
    carry.chain_release_keys.insert(released.begin(), released.end());
    // A level the level row moved: every satellite whose carried phase bias took a part of a cycle with it.
    if (el.level_now.empty()) return;
    RingFixLevelAgreement& L = el.ctx.carry.ring_fix->level;
    std::set<System> moved;
    for (const RingFixLevelOutcome& o : L.outcomes)
        if (o.applied) moved.insert(systemOfSat(o.sat));
    for (const auto& [key, step] : el.shift_sat) {
        const double lambda = chainWavelengthM(key.first, key.second);
        if (moved.count(systemOfSat(key.first)) == 0 || !(lambda > 0.0)) continue;
        const double cyc = step / lambda;
        if (std::abs(cyc - std::round(cyc)) <= kRingFixLevelStepTolCyc) continue;
        carry.chain_release_keys.insert(key);
        ++L.counters.marked;
    }
}

/// The last step of the election: the rank cross-check, the carry hygiene (the re-reference erase,
/// the releasing rows' cut release, the S-transformation apply and the extend-only merge-back), the marks
/// that outlive an epoch without a stored solution and the sticky baselines for the next epoch.  The families'
/// results are in the election's maps and sets; nothing here reads a family again.
void finishChainElection(ChainElection& el) {
    el.chain_obs.shift_sat = el.shift_sat;
    el.chain_obs.shift_rpb = el.shift_rpb;
    checkChainGauge(el);
    eraseReferencedCarries(el);
    releaseCutCarries(el);
    keepMarksUntilStored(el);
    applyCarryShift(el);
    retainGapEdges(el);
    advanceChainBaselines(el);
    closeRestoredLives(el);
}

}  // namespace

void networkElectChainDatum(NetworkRunContext& ctx,
                            const GnssConfig& config_,
                            const std::shared_ptr<spdlog::logger>& log,
                            std::vector<NetStation>& stations,
                            const std::vector<bool>& present,
                            const PhaseDatumCandidates& cnd,
                            const AnchorHygiene& hyg,
                            const std::set<std::pair<int, std::string>>& carry_slipped_ambs,
                            std::set<std::string>& shared_phase_keys, EpochEvents& events,
                            double now_s) {
    net::NetworkEntities& entities = ctx.entities;   // written: every table (the chain's carries, memories and pins)
    net::StationTable& sta_rows = ctx.entities.stations;   // written: the receiver phase-bias carries
    // The chain's record (network/solve/ChainFrame.hpp): every election records each tree edge, component, chord,
    // root handover and cut release.  The election only appends to it; after the election the ring fix reads it
    // (networkRingFixHoldEpoch, networkRingFixStopTest, networkRingFixDecide), and so do networkEmitStore,
    // networkEmitLinkIono and, with network.trace_chain_datum or network.trace_rpb_states, the frame observatory.
    events.phase_datum.chain = std::make_shared<ChainEpochObs>();   // written: a fresh record
    ChainEpochObs& chain_obs = *events.phase_datum.chain;
    chain_obs.armed = true;
    ChainElection el(ctx, config_, log, stations, present, cnd, hyg, carry_slipped_ambs, events,
                     entities, sta_rows, chain_obs, now_s);

    if (ctx.carry.ring_fix) ctx.carry.ring_fix->level.outcomes.clear();   // the last election's (network.ring_fix.level_agreement)

    // Eq-34 / de Jonge single-receiver-chain datum.  Per family (a constellation's signal, or
    // with network.phase_datum_eq34_family "pair" two signals of different bands) connected
    // component of the bipartite (receiver x satellite) observation graph, elect a datum
    // receiver r1 (its RPB is pinned to 0, or by the root row at its carried value) and pin the ambiguities on the
    // edges of a spanning tree rooted at r1.  Every between-satellite reference is then an integer combination
    // across the whole component, including satellites r1 does not see, because each chain hop
    // contributes only an integer (the hop receiver's fractional bias is its own estimable RPB
    // state delta_{r,sigma} and is not part of the pin).  With full visibility (regional case)
    // this is the Odijk Eq-34 star (CC-R).  The shared set is the ungated union (as in the
    // retired ensemble datum); the chain pins fix the enlarged (receiver+satellite) gauge.  Per
    // (const,sigma) component with n_c stations and m_c sats: (n_c+m_c-1) tree-edge ambiguity
    // pins + 1 RPB pin = n_c+m_c, the gauge dimension.  Every RPB-carrying station is a tree
    // vertex, so it gets >=1 pin and its N_rr stays PD (the rank invariant D3c).
    for (auto& st : stations) {
        st.pinned_amb_targets.clear();
        st.pinned_rpb_keys.clear();
        st.pinned_rpb_targets.clear();       // the root row's pin targets (empty => every key pinned at 0)
        st.pinned_amb_sigma_scale.clear();   // eq34 hygiene INC-3 (empty => no scaling)
        st.pinned_amb_seed_lambda.clear();   // seed-round fold-deferred (empty => inert)
    }
    // this_epoch_anchor is an epoch event: empty at the epoch's start.
    // Chain-pin audit (SPEC_synthetic_minimum_network 14 T1): this epoch's per-group
    // declared gauge dimension + shared-side bridge pins, filled by the families (epoch events).
    // Read after PASS B's serial consume.
    shared_phase_keys.clear();
    for (const auto& [amb, pbkey] : cnd.union_keys) shared_phase_keys.insert(pbkey);
    if (el.remembersTrees() || el.root_row) collectPreviousRoots(el);
    const ChainGroups groups = groupChainKeys(el);
    for (const ChainFamily& fam : formChainFamilies(el, groups)) electFamily(el, groups, fam);
    finishChainElection(el);
}

void networkElectChainDatum(NetworkRun& run, const NetworkEpoch& ep, const PhaseDatumCandidates& cnd,
                            const AnchorHygiene& hyg, EpochPassA& pass_a, EpochEvents& events) {
    // ---- From the run and the epoch ----
    // Reads bind through `ep`; writes bind through the output parameters (marked `// written`).
    NetworkRunContext& ctx = run.ctx;   // written: the chain's carries, memories and counters; the ring fix's evidence
    const GnssConfig& config_ = run.config;
    const std::shared_ptr<spdlog::logger>& log = run.log;
    std::vector<NetStation>& stations = run.setup.stations;   // written: the stations' pins
    const std::vector<GapResumption>& slip_resumptions = run.engines.slip_qc.epoch.resumptions;
    const std::vector<bool>& present = pass_a.present;
    std::set<std::string>& shared_phase_keys = pass_a.shared_phase_keys;   // written
    const std::set<std::pair<int, std::string>>& carry_slipped_ambs = ep.funnel.carry_slipped_ambs;
    const double now_s = ep.clock.pl_now_s;
    const bool phase_datum_eq34 = ctx.knobs.phase_datum_eq34;
    // ---- End of the bindings ----
    if (!phase_datum_eq34) return;
    // The ring fix's keep-carry check reads evidence gathered here, after PASS A (the gap resumptions are final) and
    // before the election (network.ring_fix.entry_revalidate, or network.ring_fix.resume_response not "off").
    if (NetworkRingFix* rf = ctx.carry.ring_fix.get()) ringFixGatherKeepEvidence(*rf, slip_resumptions);
    networkElectChainDatum(ctx, config_, log, stations, present, cnd, hyg, carry_slipped_ambs, shared_phase_keys,
                           events, now_s);
}

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

/**
 * @brief Run-end section: the eq34 chain datum's totals over the run: the (satellite, signal) re-references,
 *        the carry values erased and S-transformed, the coupling references re-based, the gap re-pins and the
 *        pin/gauge-mismatch epochs.
 *
 * Gate: returns 0 at once unless `config_.networkPhaseDatumEq34()`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34TotalsRunEnd(const NetworkRunEndView& v) {
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    const auto& eq34_reref_total = v.ctx.counters.eq34_reref_total;
    const auto& eq34_erase_total = v.ctx.counters.eq34_erase_total;
    const auto& eq34_shift_total = v.ctx.counters.eq34_shift_total;
    const auto& eq34_cpl_sprev_total = v.ctx.counters.eq34_cpl_sprev_total;
    const auto& eq34_gap_repin_total = v.ctx.counters.eq34_gap_repin_total;
    const auto& eq34_mismatch_epochs = v.ctx.counters.eq34_mismatch_epochs;
    if (!config_.networkPhaseDatumEq34()) return 0;
    log->info("Network (eq34): {} (sat,σ) re-reference(s), {} local carry "
              "value(s) erased, {} carry value(s) S-transformed (v2-shift), "
              "{} coupling s_prev reference(s) re-based with them (§14 — on an "
              "eq34+coupling lineage 0 here with nonzero shifts is the "
              "wiring-inert alarm), "
              "{} gap re-pin(s) (I2 extend-only: arcs resumed to their pre-gap "
              "integer), {} pin/gauge-mismatch epoch(s) over the run.",
              eq34_reref_total, eq34_erase_total, eq34_shift_total,
              eq34_cpl_sprev_total,
              eq34_gap_repin_total, eq34_mismatch_epochs);
    return 0;
}

// ---- The pair family's elections per signal, by name ----

const char* chainPairFallbackCauseName(ChainPairFallbackCause c) {
    switch (c) {
        case ChainPairFallbackCause::OneSignal:            return "one signal";
        case ChainPairFallbackCause::TwoOfOneBand:         return "two of one band";
        case ChainPairFallbackCause::UnparsedSignal:       return "a signal without a band";
        case ChainPairFallbackCause::ThreeOrMore:          return "three or more";
        case ChainPairFallbackCause::NotInConfiguredPairs: return "a signal not in the configured pairs";
    }
    return "?";
}

ChainPairFallbackCause chainPairFallbackCause(System sys, const std::vector<std::string>& signals,
                                              bool has_configured_pairs) {
    if (signals.size() <= 1) return ChainPairFallbackCause::OneSignal;
    if (signals.size() == 2) {
        const auto a = SignalId::fromObsCode(sys, signals[0]);
        const auto b = SignalId::fromObsCode(sys, signals[1]);
        return (a && b) ? ChainPairFallbackCause::TwoOfOneBand : ChainPairFallbackCause::UnparsedSignal;
    }
    return has_configured_pairs ? ChainPairFallbackCause::NotInConfiguredPairs : ChainPairFallbackCause::ThreeOrMore;
}

std::string chainPairFallbackKeyText(const ChainPairFallbackKey& k) {
    std::string sigs;
    for (const std::string& s : k.signals) sigs += (sigs.empty() ? "" : " ") + s;
    return fmt::format("{} {{{}}} {}", rinexLetter(k.sys), sigs, chainPairFallbackCauseName(k.cause));
}

std::string chainPairFallbackClause(const ChainDatumCounters& c) {
    std::string per_sys;
    for (const auto& [sys, seen] : c.eq34_pair_epochs_by_sys) {
        const auto f = c.eq34_pair_fallbacks_by_sys.find(sys);
        const long long n = f != c.eq34_pair_fallbacks_by_sys.end() ? f->second : 0;
        per_sys += per_sys.empty()
                       ? fmt::format("{} {} of {} constellation-epoch(s) elected per signal", systemName(sys), n, seen)
                       : fmt::format(", {} {} of {}", systemName(sys), n, seen);
    }
    return fmt::format("  Per constellation: {}; per signal: {}.", per_sys.empty() ? "none seen" : per_sys,
                       c.eq34_pair_fallback_sets.text(chainPairFallbackKeyText));
}

// ---- End of the pair family's elections per signal ----

/**
 * @brief Run-end section: the pair family (network.phase_datum_eq34_family "pair"): the pair families elected,
 *        the constellation-epochs elected per signal instead, the extension edges and the band-only components.
 *
 * Gate: returns 0 at once unless `ctx.knobs.eq34_pair_family`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34PairFamilyRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // The pair family (network.phase_datum_eq34_family "pair"), reported only when armed so that
    // a twin with the knob off keeps a run-end block byte-identical to a build without it.
    if (!ctx.knobs.eq34_pair_family) return 0;
    const auto& c = ctx.counters;
    // Both lines end with the per-constellation account and the elections per signal by name.
    if (c.eq34_pair_families == 0)
        log->warn("Network (eq34 pair family): ARMED but ZERO pair families were formed - every "
                  "constellation-epoch ({} of them) was elected per signal.  Standing invariant "
                  "#4: that is INERT, not validated.  A pair family needs a constellation that "
                  "tracks exactly two phase signals of different bands in an epoch.{}",
                  c.eq34_pair_fallbacks, chainPairFallbackClause(c));
    else
        log->info("Network (eq34 pair family): {} pair family(ies) elected, {} "
                  "constellation-epoch(s) elected per signal instead (one signal, three or more, "
                  "or two of one band); {} extension edge(s) attached a vertex only one band "
                  "tracks to a pair tree on that band, and {} band-only component(s) were elected "
                  "on their own band.{}",
                  c.eq34_pair_families, c.eq34_pair_fallbacks, c.eq34_pair_ext_edges,
                  c.eq34_pair_band_only_comps, chainPairFallbackClause(c));
    return 0;
}

/**
 * @brief Run-end section: the configured pair families (network.phase_datum_eq34_family_pairs): the families
 *        by constellation-epoch and the family lines written.
 *
 * Gate: returns 0 at once unless the configured pair list is not empty (`ctx.knobs.eq34_family_pairs`).
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34FamilyPairsRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // The configured pair families (network.phase_datum_eq34_family_pairs), reported only when armed so that a
    // twin without the list keeps a run-end block byte-identical to a build without it.
    if (ctx.knobs.eq34_family_pairs.empty()) return 0;
    const auto& c = ctx.counters;
    std::string armed, formed;
    long long configured_epochs = 0;
    for (const auto& [sys, pairs] : ctx.knobs.eq34_family_pairs)
        for (const auto& [a, b] : pairs) {
            const std::string f = chainFamilyText(sys, {a, b});
            armed += (armed.empty() ? "" : ", ") + f;
            const auto it = c.eq34_family_epochs.find(f);
            configured_epochs += it != c.eq34_family_epochs.end() ? it->second : 0;
        }
    for (const auto& [f, n] : c.eq34_family_epochs) formed += (formed.empty() ? "" : ", ") + f + " " + std::to_string(n);
    if (configured_epochs == 0)
        log->warn("Network (eq34 family pairs): ARMED [{}] but NO configured pair family was formed (no "
                  "constellation tracked more than two phase signals with a listed pair).  Standing invariant "
                  "#4: that is INERT, not validated.  Families by constellation-epoch: {}.",
                  armed, formed.empty() ? "none" : formed);
    else
        log->info("Network (eq34 family pairs): armed [{}]; families by constellation-epoch: {}; {} family "
                  "line(s) written{}.", armed, formed, c.eq34_family_lines,
                  c.eq34_family_lines >= kChainFamilyLineCap ? " (the cap)" : "");
    return 0;
}

/**
 * @brief Run-end section: the kept row: the incumbent tree edges held and not held, by cause, and the restored
 *        pinned lives the first election after a resume judged.
 *
 * Gate: returns 0 at once unless `ctx.knobs.eq34_row_kept`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34KeptRowRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // The kept row (network.phase_datum_eq34_event_rows "kept"), reported only when armed so that a
    // twin with the row off keeps a run-end block byte-identical to a build without it.
    if (!ctx.knobs.eq34_row_kept) return 0;
    const auto& c = ctx.counters;
    const long long not_held = c.eq34_kept_not_freed + c.eq34_kept_not_root + c.eq34_kept_not_target
                             + c.eq34_kept_not_life + c.eq34_kept_not_ended;
    if (c.eq34_kept_held == 0)
        log->warn("Network (eq34 kept row): ARMED but held NO edge ({} incumbent tree edge(s) were "
                  "not held). Standing invariant #4: that is INERT, not validated. A row holds an "
                  "edge only when its arc was a tree edge at the last election with a previous "
                  "target and a continuing pinned life.", not_held);
    else
        log->info("Network (eq34 kept row): {} incumbent tree edge(s) held at their previous "
                  "target with no frame step of their own, {} of them with the arc's direction "
                  "reversed.  The as-built rule would have taken an unknown step on {} of them "
                  "(re-referencing the subtree), a whole-cycle step on {}, another nonzero step on "
                  "{} and read a host change on {}.",
                  c.eq34_kept_held, c.eq34_kept_flipped, c.eq34_kept_unknown,
                  c.eq34_kept_step_whole, c.eq34_kept_step_frac, c.eq34_kept_rehost);
    log->info("Network (eq34 kept row): {} incumbent tree edge(s) not held: {} in the epoch's "
              "free-epoch latch, {} with another remembered root, {} with no previous target, {} "
              "with no remembered pinned life, {} whose pinned life ended.  All of these tallies are "
              "per election: an edge counts once per election, and a target the as-built rule would "
              "re-read differently counts at every election until the two agree.",
              not_held, c.eq34_kept_not_freed, c.eq34_kept_not_root, c.eq34_kept_not_target,
              c.eq34_kept_not_life, c.eq34_kept_not_ended);
    if (c.eq34_kept_restored_continued + c.eq34_kept_restored_ended > 0)
        log->info("Network (eq34 kept row): of the pinned lives restored at the resume, the first election "
                  "judged {} continuing and {} ended on this run's own ledger and flags (the ended ones are "
                  "among the {} whose pinned life ended).",
                  c.eq34_kept_restored_continued, c.eq34_kept_restored_ended, c.eq34_kept_not_ended);
    if (c.eq34_kept_from_return > 0)
        log->info("Network (eq34 kept row): {} of the held were held although the ledger did not see the station in "
                  "the epoch after the arc's return (withheld, left out by the decimation, or without rows of the "
                  "station): a life counts from the return, not from the epoch the ledger next saw the arc.",
                  c.eq34_kept_from_return);
    return 0;
}

/**
 * @brief Run-end section: the returning row: the returning edges released, what the releases took and
 *        declared, and the edges left to the slip row.
 *
 * Gate: returns 0 at once unless `ctx.knobs.eq34_row_returning`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34ReturningRowRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // The returning row (network.phase_datum_eq34_event_rows "returning"), reported only when armed
    // for the same reason.
    if (!ctx.knobs.eq34_row_returning) return 0;
    const auto& c = ctx.counters;
    if (c.eq34_ret_released == 0)
        log->warn("Network (eq34 returning row): ARMED but released NO edge ({} returning edge(s) were "
                  "left to the slip row). Standing invariant #4: that is INERT, not validated. A row "
                  "releases an edge only when its child vertex was absent from the last election's tree "
                  "and a vertex of an earlier one.", c.eq34_ret_not_freed);
    else
        log->info("Network (eq34 returning row): {} returning edge(s) released, {} of them with state "
                  "(a leveling carry, a receiver phase-bias carry or a satellite phase-bias prior) on "
                  "the moved side.  The releases erased {} leveling carry(ies) and dropped {} receiver "
                  "phase-bias carry(ies), took {} satellite phase-bias prior(s) and declared {} "
                  "(satellite, signal) key(s) moved.  The as-built rule would have taken a known zero "
                  "step on {} of the released edges, a whole-cycle step on {}, another nonzero step on "
                  "{} and an unknown step on {}, and read its target from the arc's old-frame carry "
                  "(pin-to-round) on {}.",
                  c.eq34_ret_released, c.eq34_ret_with_state, c.eq34_ret_arcs, c.eq34_ret_rpb,
                  c.eq34_ret_pb, c.eq34_ret_declared, c.eq34_ret_asbuilt_zero,
                  c.eq34_ret_asbuilt_whole, c.eq34_ret_asbuilt_frac, c.eq34_ret_asbuilt_unknown,
                  c.eq34_ret_asbuilt_pinround);
    log->info("Network (eq34 returning row): {} returning edge(s) left to the slip row (the arc is in "
              "the epoch's free-epoch latch).  The tallies are per election: an edge counts once per "
              "election.", c.eq34_ret_not_freed);
    return 0;
}

/**
 * @brief Run-end section: the tree pins that took the pair the ring fix had decided where the band's rounded float was
 *        another integer.
 *
 * Gate: returns 0 at once when there was none.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34DecidedPinRunEnd(const NetworkRunEndView& v) {
    const long long n = v.ctx.counters.eq34_pin_decided;
    if (n > 0)
        v.log->info("Network (eq34 pin targets): {} pin(s) of links that had just been decided took the decided integer; "
                    "the band's float by itself would have rounded to another.", n);
    return 0;
}

/**
 * @brief Run-end section: the rehost row: the re-host edges released, what the releases took and declared, and
 *        the edges left to the slip row.
 *
 * Gate: returns 0 at once unless `ctx.knobs.eq34_row_rehost`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34RehostRowRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // The rehost row (network.phase_datum_eq34_event_rows "rehost"), reported only when armed for the
    // same reason.
    if (!ctx.knobs.eq34_row_rehost) return 0;
    const auto& c = ctx.counters;
    if (c.eq34_rh_released == 0)
        log->warn("Network (eq34 rehost row): ARMED but released NO edge ({} re-host edge(s) were "
                  "left to the slip row). Standing invariant #4: that is INERT, not validated. A row "
                  "releases an edge only when its child had a parent at the last election and its "
                  "arc was no tree edge then.", c.eq34_rh_not_freed);
    else
        log->info("Network (eq34 rehost row): {} re-host edge(s) released, {} of them with state "
                  "(a leveling carry, a receiver phase-bias carry or a satellite phase-bias prior) on "
                  "the moved side.  The releases erased {} leveling carry(ies) and dropped {} receiver "
                  "phase-bias carry(ies), took {} satellite phase-bias prior(s) and declared {} "
                  "(satellite, signal) key(s) moved.  The as-built rule would have taken a known zero "
                  "step on {} of the released edges, a whole-cycle step on {}, another nonzero step on "
                  "{} and an unknown step on {}, and read its target from the new host's carried "
                  "value (pin-to-round) on {} (a cold re-host on {}).",
                  c.eq34_rh_released, c.eq34_rh_with_state, c.eq34_rh_arcs, c.eq34_rh_rpb,
                  c.eq34_rh_pb, c.eq34_rh_declared, c.eq34_rh_asbuilt_zero,
                  c.eq34_rh_asbuilt_whole, c.eq34_rh_asbuilt_frac, c.eq34_rh_asbuilt_unknown,
                  c.eq34_rh_carry, c.eq34_rh_cold);
    log->info("Network (eq34 rehost row): {} re-host edge(s) left to the slip row (the arc is in "
              "the epoch's free-epoch latch).  The tallies are per election: an edge counts once per "
              "election.", c.eq34_rh_not_freed);
    return 0;
}

/**
 * @brief Run-end section: the root row: the root handovers seen, pinned at a carried receiver phase bias and
 *        left as built, by cause.
 *
 * Gate: returns 0 at once unless `ctx.knobs.eq34_row_root`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34RootRowRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // The root row (network.phase_datum_eq34_event_rows "root"), reported only when armed for the same
    // reason.  A run with no handover at all has nothing to pin: that reads as no event, not a failure.
    if (!ctx.knobs.eq34_row_root) return 0;
    const auto& c = ctx.counters;
    if (c.eq34_root_handovers == 0)
        log->info("Network (eq34 root row): ARMED, and the election saw no root handover (no component "
                  "took a datum receiver other than the root its satellites remember): nothing to pin, "
                  "so the row did not act.");
    else if (c.eq34_root_pinned == 0)
        log->warn("Network (eq34 root row): ARMED but pinned NO handover ({} seen: {} left as built "
                  "because the new root was no vertex of the last tree, {} because the component was a "
                  "split piece that does not keep the old root, {} because the new root had no "
                  "receiver phase-bias carry inside the horizon). Standing invariant #4: that is INERT, "
                  "not validated.", c.eq34_root_handovers, c.eq34_root_not_vertex,
                  c.eq34_root_not_keeper, c.eq34_root_not_carry);
    else
        log->info("Network (eq34 root row): {} root handover(s) seen, {} pinned at the new root's "
                  "carried receiver phase bias and {} satellite edge(s) kept in the old root's frame "
                  "(the as-built rule marks every one unknown); {} left as built ({} the new root was "
                  "no vertex of the last tree, {} a split piece that does not keep the old root, {} no "
                  "carried bias inside the horizon).  The tallies are per election: a component counts "
                  "once per band and election.", c.eq34_root_handovers, c.eq34_root_pinned,
                  c.eq34_root_kept_edges, c.eq34_root_not_vertex + c.eq34_root_not_keeper
                  + c.eq34_root_not_carry, c.eq34_root_not_vertex, c.eq34_root_not_keeper,
                  c.eq34_root_not_carry);
    return 0;
}

/**
 * @brief Run-end section: the slip row: the slipped tree edges de-seated and released, what the releases took
 *        and declared, and the edges by the latch's cause bit.
 *
 * Gate: returns 0 at once unless `ctx.knobs.eq34_row_slip`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34SlipRowRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // The slip row (network.phase_datum_eq34_event_rows "slip"), reported only when armed for the same
    // reason.  A run in which no tree edge slipped has nothing to de-seat: that reads as no event, not a
    // failure.
    if (!ctx.knobs.eq34_row_slip) return 0;
    const auto& c = ctx.counters;
    if (c.eq34_sl_deseated + c.eq34_sl_released == 0)
        log->info("Network (eq34 slip row): ARMED, and no tree edge of any election had its arc in the "
                  "free-epoch latch: nothing to de-seat, so the row did not act ({} latched arc(s) on a "
                  "birth edge kept the as-built rule).", c.eq34_sl_birth);
    else
        log->info("Network (eq34 slip row): {} slipped tree edge(s) de-seated at the slip epoch, {} of them "
                  "on a band whose own arc did not slip (one tree per pair family); the old child re-attaches "
                  "through a new edge, which is that edge's own row's.  {} edge(s) on a slipped arc released "
                  "because no other route reached the child, {} of them with state (a leveling carry, a "
                  "receiver phase-bias carry or a satellite phase-bias prior) on the moved side; those releases "
                  "erased {} leveling carry(ies), dropped {} receiver phase-bias carry(ies), took {} satellite "
                  "phase-bias prior(s) and declared {} (satellite, signal) key(s) moved.  The as-built rule "
                  "would have taken a known zero step on {} of the released edges, a whole-cycle step on {}, "
                  "another nonzero step on {} and an unknown step on {}.  {} latched arc(s) on a birth edge "
                  "kept the as-built rule.  The tallies are per election and band.",
                  c.eq34_sl_deseated, c.eq34_sl_deseated_family, c.eq34_sl_released, c.eq34_sl_with_state,
                  c.eq34_sl_arcs, c.eq34_sl_rpb, c.eq34_sl_pb, c.eq34_sl_declared, c.eq34_sl_asbuilt_zero,
                  c.eq34_sl_asbuilt_whole, c.eq34_sl_asbuilt_frac, c.eq34_sl_asbuilt_unknown, c.eq34_sl_birth);
    log->info("Network (eq34 slip row): de-seated and released edges by the latch's cause bit: {}.",
              latchCauseWords(c.eq34_sl_by_cause));
    return 0;
}

/**
 * @brief Run-end section: the merge and split row: the split pieces pinned or left as built, the edges joining
 *        two old trees released and what the releases took and declared.
 *
 * Gate: returns 0 at once unless `ctx.knobs.eq34_row_merge_split`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34MergeSplitRowRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // The merge and split row (network.phase_datum_eq34_event_rows "merge_split"), reported only when armed
    // for the same reason.  A run whose graph never split or merged has nothing to act on: that reads as no
    // event, not a failure.
    if (!ctx.knobs.eq34_row_merge_split) return 0;
    const auto& c = ctx.counters;
    if (c.eq34_mg_released + c.eq34_split_pinned + c.eq34_split_no_carry == 0)
        log->info("Network (eq34 merge and split row): ARMED, and no tree edge joined two trees of the last "
                  "election and no piece split off without the old root: nothing to act on, so the row did "
                  "not act.");
    else
        log->info("Network (eq34 merge and split row): {} split piece(s) pinned at the new root's carried "
                  "receiver phase bias, {} left as built with no carried bias inside the horizon.  {} tree "
                  "edge(s) joining two old trees released, {} of them with state (a leveling carry, a receiver "
                  "phase-bias carry or a satellite phase-bias prior) on the moved side; those releases erased "
                  "{} leveling carry(ies), dropped {} receiver phase-bias carry(ies), took {} satellite "
                  "phase-bias prior(s) and declared {} (satellite, signal) key(s) moved, and the kept row held "
                  "{} tree edge(s) inside the absorbed sides at their targets.  The as-built rule would have "
                  "taken a known zero step on {} of the released edges, a whole-cycle step on {}, another "
                  "nonzero step on {} and an unknown step on {}.  The tallies are per election and band.",
                  c.eq34_split_pinned, c.eq34_split_no_carry, c.eq34_mg_released, c.eq34_mg_with_state,
                  c.eq34_mg_arcs, c.eq34_mg_rpb, c.eq34_mg_pb, c.eq34_mg_declared, c.eq34_mg_absorbed_held,
                  c.eq34_mg_asbuilt_zero, c.eq34_mg_asbuilt_whole, c.eq34_mg_asbuilt_frac,
                  c.eq34_mg_asbuilt_unknown);
    return 0;
}

/**
 * @brief Run-end section: the chain-pin audit: declared, folded and landed pins per (constellation, signal)
 *        group, and the groups that ran short.
 *
 * Gate: returns 0 at once unless `config_.networkPhaseDatumEq34()`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34PinAuditRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // Chain-pin audit (docs/record/SPEC_synthetic_minimum_network.md §14 T1, measured record
    // §12.8): declared → folded → landed per (constellation, signal).  The election's
    // per-epoch cross-check only proves that the election recorded Σ (n_c + m_c) pins;
    // foldAmb/foldRpb return early without a message (no state, no live phase row), and
    // a station drop takes its folded pins with it, so "landed" is the number that
    // constrained the gauge.  A short group means the chain datum ran under-constrained
    // and the W5 near-null it is meant to remove is still open (the motivating case is
    // the W6+SH n-invariant L2W phase-bias common mode).  The number is reported rather
    // than inferred from the absence of a warning (invariant #4).
    if (!config_.networkPhaseDatumEq34()) return 0;
    const auto& pa = ctx.counters.eq34_pin_audit;
    if (pa.epochs == 0) {
        log->warn("Network (eq34 pin audit): ARMED but ZERO epochs audited — "
                  "every epoch aborted before the serial consume finished, or "
                  "the election never ran.  Nothing about the chain datum is "
                  "certified by this run.");
    }
    bool any_short = false;
    for (const auto& [grp, decl] : pa.declared) {
        auto at = [&](const std::map<std::string, long long>& m) -> long long {
            const auto it = m.find(grp); return it == m.end() ? 0 : it->second;
        };
        const int  n_short = [&]{ const auto it = pa.short_epochs.find(grp);
                                  return it == pa.short_epochs.end() ? 0 : it->second; }();
        const int  worst   = [&]{ const auto it = pa.worst_short.find(grp);
                                  return it == pa.worst_short.end() ? 0 : it->second; }();
        const long long bridged = at(pa.bridged);
        const long long landed  = at(pa.landed);
        if (n_short > 0) {
            any_short = true;
            log->warn("Network (eq34 pin audit) {}: SHORT in {} of {} epoch(s) "
                      "(worst −{} pins) — declared {} (−{} bridged), folded {}, "
                      "landed {}; fold refusals: {} no-state, {} no-row; {} "
                      "folded pin(s) lost to dropped stations.  The chain datum "
                      "ran UNDER-CONSTRAINED in those epochs.",
                      grp, n_short, pa.epochs, worst, decl, bridged,
                      at(pa.folded), landed, at(pa.miss_state), at(pa.miss_row),
                      at(pa.dropped_station));
        } else {
            log->info("Network (eq34 pin audit) {}: COMPLETE all {} epoch(s) — "
                      "declared {} (−{} bridged), folded {}, landed {} "
                      "(fold refusals: {} no-state, {} no-row; {} lost to "
                      "dropped stations).",
                      grp, pa.epochs, decl, bridged, at(pa.folded), landed,
                      at(pa.miss_state), at(pa.miss_row),
                      at(pa.dropped_station));
        }
    }
    if (pa.epochs > 0 && !any_short)
        log->info("Network (eq34 pin audit): every (constellation,signal) "
                  "group landed its full declared gauge dimension every "
                  "audited epoch — the chain pins are NOT the open near-null.");
    return 0;
}

/**
 * @brief Run-end section: the seed round: the seed-rounded pin targets, the largest pin innovation and, with
 *        the re-host frame armed, the carry-less re-hosts.
 *
 * Gate: returns 0 at once unless `config_.networkPhaseDatumEq34SeedRound()`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34SeedRoundRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    // Seed-round run tallies (docs/SPEC_eq34_seed_round.md §5).  The assertion is
    // |pin innovation| ≤ λ/2 on every pin, which holds by construction of std::round
    // at both computation sites, so a violation is a logic error (stale λ map entry,
    // mismatched state), never a property of the data.
    if (!config_.networkPhaseDatumEq34SeedRound()) return 0;
    const auto& c = ctx.counters;
    const long long sr_total = c.seed_round_pins + c.seed_round_deferred;
    if (sr_total == 0) {
        log->warn("Network (eq34 seed-round): ARMED but ZERO pins were "
                  "seed-rounded — every elected pin took the carry-round or "
                  "legacy-0 path.  Standing invariant #4: that is INERT, not "
                  "validated.  Expected on a warm resume whose carries all "
                  "survived; on a COLD start it means the knob never engaged "
                  "— check the election wiring.");
    } else {
        log->info("Network (eq34 seed-round): {} pin target(s) seed-rounded "
                  "({} at the election from a live state, {} fold-deferred "
                  "for states born in PASS B, {} FROZEN reuses of a "
                  "previously realized target — INC-1), max |pin innovation| "
                  "{:.4f} m, {} same-station target step(s) (each routed "
                  "through the reref hygiene, never the v2-shift walk).",
                  sr_total, c.seed_round_pins, c.seed_round_deferred,
                  c.seed_round_frozen,
                  c.seed_round_max_abs_y_m, c.seed_round_target_steps);
        if (c.seed_round_max_abs_y_m > 0.13)
            log->warn("Network (eq34 seed-round): max |pin innovation| "
                      "{:.4f} m EXCEEDS λ/2 of every GNSS phase band "
                      "(≤ 0.1274 m) — that is a LOGIC ERROR in the seed-round "
                      "target computation, not a data property.  Do not "
                      "trust this run's datum realization.",
                      c.seed_round_max_abs_y_m);
    }
    // Re-host ledger (§8.5, INC-2).  Reported only when armed, so a twin with the
    // knob off keeps a run-end block byte-identical to a build without it.
    if (config_.networkPhaseDatumEq34SeedRoundRehostFrame()) {
        const long long rh = c.seed_round_rehost_framed
                           + c.seed_round_rehost_cold;
        if (rh == 0)
            log->warn("Network (eq34 seed-round INC-2): ARMED but NO tree pin "
                      "ever re-hosted without a carry — the frame-continuous "
                      "re-host path never ran.  Standing invariant #4: INERT, "
                      "not validated.");
        else
            log->info("Network (eq34 seed-round INC-2): {} carry-less re-host(s) "
                      "— {} FRAMED (step taken from the new host's own state, "
                      "carries S-transformed, the (sat,signal) kept out of "
                      "eq34_reref) and {} COLD (no allocated state ⇒ legacy "
                      "unknown step + reref).  Max |frame step| {:.4f} m: that "
                      "is bounded by λ/2 only while the new host's float sits on "
                      "the realized frame, so read a large value as evidence the "
                      "solution had drifted off it, NOT as a health violation.",
                      rh, c.seed_round_rehost_framed,
                      c.seed_round_rehost_cold,
                      c.seed_round_rehost_max_step_m);
    }
    return 0;
}

/**
 * @brief Run-end section: the highest-first growth of the chain's tree: the new edges it took, those held links took
 *        before it, the edges kept and the deepest tree.
 *
 * Gate: returns 0 at once unless `ctx.knobs.eq34_highest_first`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34HighestFirstRunEnd(const NetworkRunEndView& v) {
    if (!v.ctx.knobs.eq34_highest_first) return 0;
    const auto& c = v.ctx.counters.eq34_highest;
    v.log->info("Network (eq34 highest first): {} tree(s) grown; new edges: {} taken as the highest link on offer, {} "
                "taken before it by a held link; {} edge(s) kept from the election before; the deepest tree {} edges "
                "from its root.", c.elections, c.edges, c.held, c.kept, c.max_depth);
    if (c.edges == 0)
        v.log->warn("Network (eq34 highest first): ARMED but it took no edge - the key was INERT this run.");
    return 0;
}

/**
 * @brief Run-end section: the slip-aware election: the slipped incumbents de-seeded, the demotions and the
 *        slipped arcs that became tree edges anyway.
 *
 * Gate: returns 0 at once unless `config_.networkPhaseDatumEq34SlipAwareElection()`.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
static int networkEq34SlipAwareRunEnd(const NetworkRunEndView& v) {
    const NetworkRunContext& ctx = v.ctx;
    const GnssConfig& config_ = v.config;
    const std::shared_ptr<spdlog::logger>& log = v.log;
    if (!config_.networkPhaseDatumEq34SlipAwareElection()) return 0;
    const long long ds = ctx.counters.eq34_slip_deseeded;
    const long long ra = ctx.counters.eq34_slip_readmitted;
    log->info("Network (slip-aware election): {} slipped incumbent(s) DE-SEEDED "
              "from the sticky tree, {} arcLife demotion(s) (slipped arcs ranked last, "
              "each counted once per epoch; inert without the longevity election), "
              "and {} slipped arc(s) became a tree edge "
              "ANYWAY because the component had no other route to the vertex.  A slipped "
              "TREE edge refloats every fundamental cycle through it; a slipped CHORD "
              "costs one DD — so (de-seeded − re-admitted) is the mass-refloat this "
              "converted to a rank-1 kill, and the re-admitted count is the share the "
              "graph topology, not the policy, still forces.",
              ds, ctx.counters.eq34_slip_demoted, ra);
    if (ds == 0)
        log->warn("Network: the slip-aware election is ARMED but DE-SEEDED "
                  "NOTHING — no slipped arc was ever an incumbent tree edge this run.  "
                  "Standing invariant #4: that is INERT, not proof the policy works.  "
                  "Check that slips reached the funnel at all (the slip-QC lines above); "
                  "with few slips and a dense graph a zero here is genuinely expected.");
    else if (ra >= ds)
        log->warn("Network: the slip-aware election de-seeded {} arc(s) but {} "
                  "slipped arc(s) still ended up in the tree — the graph, not the "
                  "election, is the binding constraint here and this knob is buying "
                  "little.  A denser observation graph (or a per-component redundancy "
                  "check) is the lever, not this policy.", ds, ra);
    return 0;
}

// Run-end report of this subsystem: its sections in print order (declared in
// network/solve/ChainDatum.hpp).
int networkChainDatumRunEnd(const NetworkRunEndView& v) {
    return networkRunEndSections(v, {
        networkEq34TotalsRunEnd,
        networkEq34PairFamilyRunEnd,
        networkEq34FamilyPairsRunEnd,
        networkEq34KeptRowRunEnd,
        networkEq34ReturningRowRunEnd,
        networkEq34DecidedPinRunEnd,
        networkEq34RehostRowRunEnd,
        networkEq34RootRowRunEnd,
        networkEq34SlipRowRunEnd,
        networkEq34MergeSplitRowRunEnd,
        networkEq34PinAuditRunEnd,
        networkEq34SeedRoundRunEnd,
        networkEq34HighestFirstRunEnd,
        networkEq34SlipAwareRunEnd
    });
}

// ---- End of the run-end reports ----

// ---- PASS B serial stages (generated by scripts/nom_pb1_cut.py) ----

void networkEq34PinAudit(NetworkRun& run, const NetworkEpoch& ep, const EpochAssembly& assembly,
                         bool epoch_ok) {
    // ---- From the run and the epoch (generated by scripts/nom_pb1_cut.py,
    //      each line checked by scripts/nom_pb1_verify.py). Reads bind through `ep`; writes bind
    //      through the output parameters and are marked `// written`. ----
    NetworkRunContext& ctx = run.ctx;
    NetworkSetupResult& setup = run.setup;
    const std::vector<StationAssembly>& asm_res = assembly.asm_res;
    const std::vector<int>& est_index_of = assembly.est_index_of;
    const EpochEvents::PhaseDatum& phase_datum_ev = ep.events.phase_datum;
    // ---- End of the bindings ----
    net::NetworkEntities& entities = ctx.entities;   // written: arcs
    // The alias lines of networkPassB_ this stage reads, verbatim.
    auto& stations = setup.stations;
    const bool phase_datum_eq34        = ctx.knobs.phase_datum_eq34;

    // Chain-pin audit (SPEC_synthetic_minimum_network §14 T1): compare the pins that
    // landed (folded by foldAmb/foldRpb and on a station est.addStation accepted)
    // against the election's declared per-group gauge dimension Σ (n_c + m_c), minus
    // the hygiene bridge pins realized on the shared side.  Serial, after the consume,
    // so acceptance is known (est_index_of ≥ 0); an aborted epoch (pivot failure)
    // never reaches a solve and is not audited.  The tallies are log-only; the seed round's realized targets,
    // handed to the next election below, are the one thing written here that a solve depends on.
    if (!(phase_datum_eq34 && epoch_ok)) return;
    auto& pa = ctx.counters.eq34_pin_audit;
    ++pa.epochs;
    std::map<std::string, long long> folded_ep, landed_ep;
    for (size_t i = 0; i < stations.size(); ++i) {
        for (const auto& [grp, t] : asm_res[i].pin_audit) {
            folded_ep[grp]     += t[0];
            pa.miss_state[grp] += t[1];
            pa.miss_row[grp]   += t[2];
            if (est_index_of[i] >= 0) landed_ep[grp] += t[0];
        }
        // Hand each accepted station's fold-realized targets to the next election,
        // which reads them as the pins' previous targets (the seed round's pinmove
        // baseline, §3.4).  Without this the election
        // reads the provisional 0 and computes a spurious km-scale step every
        // epoch, re-referencing the (sat,σ) permanently.  A dropped station's pin
        // did not land; its arc re-elects from scratch in the next epoch.
        if (est_index_of[i] >= 0) {
            for (const auto& [amb, tgt, y] : asm_res[i].pin_seed_targets) {
                net::putArcAmb(entities, static_cast<int>(i), amb, &net::ArcState::eq34_seed_realized) = tgt;
                ++ctx.counters.seed_round_deferred;
                const double ay = std::abs(y);
                if (ay > ctx.counters.seed_round_max_abs_y_m)
                    ctx.counters.seed_round_max_abs_y_m = ay;
            }
        }
    }
    for (const auto& [grp, decl] : phase_datum_ev.eq34_epoch_declared) {
        const auto bit = phase_datum_ev.eq34_epoch_bridged.find(grp);
        const long long bridged =
            bit == phase_datum_ev.eq34_epoch_bridged.end() ? 0 : bit->second;
        pa.declared[grp] += decl;
        pa.bridged[grp]  += bridged;
        pa.folded[grp]   += folded_ep[grp];
        pa.landed[grp]   += landed_ep[grp];
        pa.dropped_station[grp] += folded_ep[grp] - landed_ep[grp];
        const long long short_n = (decl - bridged) - landed_ep[grp];
        if (short_n > 0) {
            ++pa.short_epochs[grp];
            if (static_cast<int>(short_n) > pa.worst_short[grp])
                pa.worst_short[grp] = static_cast<int>(short_n);
        }
    }
}

// ---- End of the PASS B serial stages ----

// ---- Harvest half (generated by scripts/nom_hv1_cut.py) ----

void networkHarvestRxPhaseBias(NetworkRun& run, const NetworkEpoch& ep) {
    // ---- From the run, the epoch and the harvest (generated by
    //      scripts/nom_hv1_cut.py, each line checked by scripts/nom_hv1_verify.py). ----
    NetworkRunContext& ctx = run.ctx;
    const NetworkEstimator& est = run.engines.est;
    const Eigen::VectorXd& x_s = ep.solve.x_s;
    std::vector<NetStation>& stations = run.setup.stations;
    const std::vector<int>& est_index_of = ep.assembly.est_index_of;
    const std::vector<StationAssembly>& asm_res = ep.assembly.asm_res;
    const NetworkSbasis::Plan& plan = ep.solve.plan;
    double pl_now_s = ep.clock.pl_now_s;
    net::StationTable& sta_rows = ctx.entities.stations;   // the station carries
    const double eq34_rpb_q = ctx.knobs.eq34_rpb_q;
    // network.phase_datum_eq34_rpb_in_block: the stash happened in the block harvest
    // (networkHarvestRxPbBlock), with the border regression and the block row.
    const bool rpb_blk_on = ctx.knobs.rpb_blk_on;
    // ---- End of the bindings ----
    // --- RPB carry (eq34): harvest δ̂_{r,σ}, stash and prune ----------
    // Mirrors the ZWD harvest.  This diagonal route has no coupling harvest for RPB columns
    // (the in-block route has one), on purpose: coupling rows would give the RPB a de facto
    // shared-border footprint (the D6 v2 caveat zone, tuGaugeRestore group
    // exclusions); the diagonal conditional variance keeps the carry strictly
    // local and conservative.
    if (!(eq34_rpb_q > 0.0)) return;
    // The in-block route stashed its entries in the block harvest; a diagonal entry written
    // here would have no regression and no block row.  The prune below serves both routes.
    for (size_t i = 0; i < stations.size() && !rpb_blk_on; ++i) {
        if (est_index_of[i] < 0) continue;
        const StationAssembly& R = asm_res[i];
        if (R.pl_rpb.empty()) continue;
        const std::size_t est_idx =
            static_cast<std::size_t>(est_index_of[i]);
        Eigen::VectorXd xr, vard;
        std::vector<Eigen::Index> cols;
        cols.reserve(R.pl_rpb.size());
        for (const auto& t : R.pl_rpb) cols.push_back(std::get<1>(t));
        try {
            xr = est.reconstructStation(est_idx, x_s);
            vard = est.conditionalLocalVarianceDiag(
                est_idx, cols, plan.shared_datum);
        } catch (...) { continue; }
        for (std::size_t a = 0; a < R.pl_rpb.size(); ++a) {
            const auto& [rpb_key, rcol, rx_lin] = R.pl_rpb[a];
            if (rcol < 0 || rcol >= xr.size()) continue;
            const double value_abs = rx_lin + xr(rcol);
            const double var = (a < static_cast<std::size_t>(vard.size()))
                                   ? vard(a) : -1.0;
            if (!std::isfinite(value_abs) || !(var > 0.0)
                || !std::isfinite(var)) continue;
            net::put(sta_rows, StationId{static_cast<int>(i)}, &net::StationState::signals, rpb_key,
                     &net::StationSignalState::rpb) =
                LocalCarry{value_abs, var, pl_now_s};
        }
    }
    // The horizon is the registry's (network.phase_leveling_max_gap_s, the same
    // double as pl_max_gap_s).
    carryGapPrune(sta_rows, &net::StationState::signals, &net::StationSignalState::rpb, pl_now_s,
                  ctx.params.spec(NetworkParamKind::RxPhaseBias).gap_horizon_s,
                  [&](const auto&, const auto&, const auto&) {
                      ++ctx.counters.n_cr_rpb_gap_prune;   // same predicate, same census
                      prmRespond(ctx.counters.prm_resp, ResponseSite::RpbGapPrune);
                  });
}

// ---- End of the harvest half ----

} // namespace GnssProcessor
