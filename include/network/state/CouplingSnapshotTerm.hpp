#pragma once
/**
 * @file CouplingSnapshotTerm.hpp
 * @brief A carried regression term (@c CoupledShared) and its record in the warm-resume
 *        snapshot's coupling dictionary (@c NetworkStateSnapshot::CouplingCol, the @c QS line).
 *
 * The term holds its satellite and signal as a typed identity (@ref CarriedId); the record
 * holds them as texts.  The writer renders the identity, so the texts are the ones the term's
 * strings held, byte for byte: the canonical renderings ("G05", "L1C") and the empty text for
 * an absent part (a clock's signal, a bias whose signal is empty, an SH-VTEC term's satellite
 * and signal).
 *
 * The snapshot write builds its dictionary and each carried row's @c QL / @c QZ entries through
 * @ref couplingSnapshotPack; the warm resume restores a term through @ref coupledSharedFromSnapshot.
 */

#include "products/NetworkStateSnapshot.hpp"   // NetworkStateSnapshot::CouplingCol

#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

struct CoupledShared;              // network/driver/RunTypes.hpp
struct CouplingExactRunCounters;   // network/carry/CouplingExact.hpp

/**
 * @brief The snapshot record of a term: its kind, the renderings of its identity, its SH
 *        fields, @c s_prev and @c p_prev (the coefficient is the row's, not the record's).
 * @param cs The term.
 * @return The record.
 */
NetworkStateSnapshot::CouplingCol couplingSnapshotCol(const CoupledShared& cs);

/**
 * @brief The term of a snapshot record (the warm-resume restore of a coupling row's entry).
 *
 * The texts become the typed identity through @ref carriedIdCounted: a text that is not a
 * canonical rendering (an older or edited snapshot; never one this producer wrote) raises
 * @c cpl_terms_no_identity and, the first time in the run, writes the warning, so the snapshot
 * announces itself at the resume; the term is then kept with no identity (no key, no column: a
 * departed term, marginalized by its @c p_prev as any departed term).
 *
 * @param q     The record.
 * @param coeff The entry's coefficient (from the row's @c QL / @c QZ line).
 * @param c     The run's counters (the count and the warning latch are written).
 * @param log   Logger for the one warning; may be null.
 * @return The term.
 */
CoupledShared coupledSharedFromSnapshot(const NetworkStateSnapshot::CouplingCol& q, double coeff,
                                        CouplingExactRunCounters& c, spdlog::logger* log);

/**
 * @brief The key of the snapshot's coupling dictionary: kind, satellite text, signal text, SH
 *        degree, order, trig, layer, @c s_prev, @c p_prev (the texts are the renderings).
 */
using CouplingSnapshotKey = std::tuple<int, std::string, std::string, int, int, int, int, double, double>;

/// The dictionary ids of one snapshot write, by key (ordered, so the ids are deterministic).
struct CouplingSnapshotDict {
    std::map<CouplingSnapshotKey, int> id_of;   ///< key -> index in the snapshot's @c coupling_dict
};

/**
 * @brief One carried row's coupling into the snapshot: its terms' dictionary ids (new columns
 *        appended to @p cols) and coefficients in harvest order (the @c QL / @c QZ entries).
 *
 * The value pair is part of the dictionary key, not only the payload: the harvest assigns
 * @c s_prev and @c p_prev from the shared column alone, but a station whose harvest failed keeps
 * an older coupling, so an identity-only key would restore its row against the wrong frame.  A
 * row is written whole or not at all: a term with a non-finite coefficient, @c s_prev or
 * @c p_prev, or a negative @c p_prev, omits the row, before any column is appended.
 *
 * @param cpl  The row's terms.
 * @param dict The write's dictionary ids (written).
 * @param cols The snapshot's coupling dictionary (new columns appended).
 * @param ents The row's (id, coefficient) entries (cleared, then written).
 * @return Whether the row is written (false: omitted, or no terms).
 */
bool couplingSnapshotPack(const std::vector<CoupledShared>& cpl, CouplingSnapshotDict& dict,
                          std::vector<NetworkStateSnapshot::CouplingCol>& cols,
                          std::vector<std::pair<int, double>>& ents);

}  // namespace GnssProcessor
