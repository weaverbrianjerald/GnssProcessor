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
 */

#include "products/NetworkStateSnapshot.hpp"   // NetworkStateSnapshot::CouplingCol

namespace GnssProcessor {

struct CoupledShared;   // network/driver/RunTypes.hpp

/**
 * @brief The snapshot record of a term: its kind, the renderings of its identity, its SH
 *        fields, @c s_prev and @c p_prev (the coefficient is the row's, not the record's).
 * @param cs The term.
 * @return The record.
 */
NetworkStateSnapshot::CouplingCol couplingSnapshotCol(const CoupledShared& cs);

}  // namespace GnssProcessor
