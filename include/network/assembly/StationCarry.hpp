#pragma once
/**
 * @file StationCarry.hpp
 * @brief The station's carried-prior section: the frame, the walk of kStationCarrySteps, and the diagonal prior finalize.
 *
 * A family file of PASS B's station build: the steps of the family in
 * kStationBuildSteps / kStationCarrySteps (network/assembly/StationBuild.hpp), cut from
 * networkPassB_'s produce loop (scripts/nom_pb1b_cut.py) and edited by hand since.
 */

#include <cstdint>

namespace GnssProcessor {

// ---- PASS B station steps, declarations ----

struct StationBuild;                       // network/assembly/StationBuild.hpp
struct StationCarryFrame;                  // network/assembly/StationBuild.hpp
enum class StationStep : std::uint8_t;     // network/assembly/StationBuild.hpp

/**
 * @brief The carried-prior section: builds the station's StationCarryFrame and walks
 *        kStationCarrySteps over it.
 *
 * Step `carried_priors` of kStationBuildSteps (network/assembly/StationBuild.hpp); its kinds: the
 * union of kStationCarrySteps' kinds. It returns at once unless `legacy_local_inject ||
 * rx_cb_on || rx_cb_datum || opin_on`. Records: the frame (its steps write the records). Cut
 * from networkPassB_'s produce loop, and edited since.
 * @param build One station's build: the station and its slot writable, the run read only.
 * @return StationStep::Next.
 */
StationStep networkStationCarriedPriors(StationBuild& build);

/**
 * @brief Sorts and coalesces the diagonal priors into the station's slot.
 *
 * Step `prior_finalize` of kStationCarrySteps (network/assembly/StationBuild.hpp); its kinds: none
 * (it records only). Records: carry_*, prior_*, carry_merged, prior_merged. Cut from
 * networkPassB_'s produce loop, and edited since.
 * @param carry The station's carry frame (the build, the priors, the coupling builder, the
 *              block columns).
 */
void networkStationPriorFinalize(StationCarryFrame& carry);

// ---- End of the PASS B station steps, declarations ----

} // namespace GnssProcessor
