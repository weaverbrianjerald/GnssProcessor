/**
 * @file ExtraBandScope.hpp
 * @brief The extra-band primitive shared by the two knobs of the L5 phase posture
 *        (docs/record/refound/L5P_l5_phase_posture_2026-09-21.md).
 *
 * A three-band lineage carries one signal per band per station (the canonical
 * latch), so "the station's primary pair" and "the pair whose two signals are
 * both on the constellation's ionosphere-free pin bands" name the same two
 * signals.  The extra-band scoping uses the same vocabulary: an extra-band signal is one whose
 * band is neither band of the pin pair; on GPS that is band 5
 * against the pinned L1/L2.
 *
 * The pin pair is the BIA product's satellite clock-reference pair (@c PppModel reads it for the clock-ref band lock)
 * or, where the product names none and the caller passes the configuration, the stand-in of
 * @c estimation.receiver_code_bias_stand_in: one rule with @c ReceiverBiasResolver::resolveReceiverBias, which decides
 * by it whether a receiver code bias is a reference-band DCB or an extra-band IFB.  With no bias file and the stand-in
 * off, as in the two reference files, there is no pin pair and nothing is extra-band.
 *
 * The keys that consume it:
 *
 *  - `network.cycle_slip.mw_detect_pairs` scopes which Melbourne-
 *    Wubbena pairs the network forms, in the PASS-A slip scan (network/slip/PassASlipScan.cpp);
 *  - `network.extra_band_code_sigma_scale` and `network.extra_band_phase_sigma_scale` scale the code and the
 *    phase sigma of an extra-band signal, where the row weights are formed in
 *    @c networkSplitStation (network/assembly/StationSplit.cpp).
 *
 * @ref GnssProcessor::networkPinBandsFor "networkPinBandsFor" is also read by ClockLevel.cpp and SignalRosterSites.cpp.
 *
 * The predicates are pure and are unit-tested directly (tests/network/test_extra_band_code_sigma.cpp,
 * test_mw_detect_pair_scope.cpp); only @ref GnssProcessor::networkPinBandsFor "networkPinBandsFor"
 * touches global state, and it only reads the product cache.
 */
#ifndef GNSS_PROCESSOR_NETWORK_EXTRA_BAND_SCOPE_HPP
#define GNSS_PROCESSOR_NETWORK_EXTRA_BAND_SCOPE_HPP

#include <string>

namespace GnssProcessor {

class GnssConfig;

/**
 * @struct NetworkPinBands
 * @brief The two RINEX band digits of one constellation's ionosphere-free pin pair.
 *
 * Band digits, not band names: '1' and '2' for GPS, '1'
 * and '5' for Galileo.  A default-constructed value is invalid and means "this
 * constellation's pin pair could not be resolved"; every consumer treats it as
 * "change nothing", not as "every band is extra".
 */
struct NetworkPinBands {
    char band1{ '\0' };   ///< First pin band digit, e.g. '1'.
    char band2{ '\0' };   ///< Second pin band digit, e.g. '2'.

    /**
     * @brief True when both digits were resolved and are distinct.
     * @return True for a usable pin pair; false for a default-constructed (unresolved) value or
     *         when both digits are the same.
     */
    bool valid() const {
        return band1 != '\0' && band2 != '\0' && band1 != band2;
    }
};

/**
 * @brief Resolve a constellation's ionosphere-free pin bands from the BIA product.
 *
 * Reads the satellite clock-reference observables of the process-wide
 * @c ProductCache (the `SATELLITE_CLOCK_REFERENCE_OBSERVABLES` header of the
 * .BIA file, e.g. `G C1W C2W`) and returns their two band digits.  This is a const
 * read of a map that is filled once at product load and not mutated during the
 * epoch loop, so it is safe from the per-station parallel produce (the same
 * contract @c ReceiverBiasResolver::resolveReceiverBias relies on).
 *
 * @param system_char RINEX system character ('G', 'E', 'R', 'C', 'J', 'S').
 * @param reference_config Null (the clock level, the roster's census): the product's pin pair alone.  The
 *         extra-band scopes (the split's code and phase deweights, the wide-lane pair scope) pass the configuration:
 *         without a product pair they then read the stand-in pair of estimation.receiver_code_bias_stand_in, through
 *         the one rule (ReceiverBiasResolver::referenceBandDigits), so their keys act without a bias file.
 * @return The pin bands, or an invalid value when the constellation has no clock-reference entry (and, with a
 *         configuration, no stand-in either) or its signals are malformed.
 */
NetworkPinBands networkPinBandsFor(char system_char, const GnssConfig* reference_config = nullptr);

/**
 * @brief Is @p signal on a band that is neither band of the pin pair?
 *
 * Pure.  The definition of an extra-band signal, applied to one RINEX
 * observation code.  An invalid @p pin answers false for every signal: nothing
 * is extra-band when the pin pair is unknown, so a consumer keeps its
 * pre-knob behaviour instead of acting on a guess.
 *
 * @param signal RINEX observation code, e.g. "C5Q" or "L1W".
 * @param pin    The constellation's pin bands (@ref GnssProcessor::networkPinBandsFor "networkPinBandsFor").
 * @return True when the signal's band digit is neither pin band.
 */
bool networkSignalIsExtraBand(const std::string& signal, const NetworkPinBands& pin);

/**
 * @brief May the network form the Melbourne-Wubbena pair (@p sig1, @p sig2)
 *        under `network.cycle_slip.mw_detect_pairs: primary`?
 *
 * Pure.  True when both signals sit on a pin band; on a lineage that latches one
 * signal per band, that is the station's primary pair and no other.  An invalid
 * @p pin answers true for every pair: the scope cannot be applied without the pin
 * bands, and dropping every pair would silence the detector instead of narrowing
 * it.  The slip-scan caller does not count this case separately.
 *
 * @param sig1 First phase signal of the pair, e.g. "L1C".
 * @param sig2 Second phase signal of the pair, e.g. "L5Q".
 * @param pin  The constellation's pin bands (@ref GnssProcessor::networkPinBandsFor "networkPinBandsFor").
 * @return True when the pair is the primary pair (or the pin is unknown).
 */
bool networkMwPairInPrimaryScope(const std::string& sig1, const std::string& sig2,
                                 const NetworkPinBands& pin);

// ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

struct NetworkRunEndView;

/**
 * @brief Run-end report: the extra-band phase and code deweights.
 *
 * First the phase rows folded at the scaled sigma, then the code rows folded at theirs and the code
 * rows left unscaled for want of a pin pair, each summed from the stations.
 *
 * Gate: each part has its own, `config_.networkExtraBandPhaseSigmaScale() > 1.0` for the phase and
 * `config_.networkExtraBandCodeSigmaScale() > 1.0` for the code.
 *
 * @param v The run at its end (network/runend/RunEnd.hpp).
 * @return 0 (this report does not set the exit code).
 */
int networkExtraBandScopeRunEnd(const NetworkRunEndView& v);

// ---- End of the run-end reports ----

}  // namespace GnssProcessor

#endif  // GNSS_PROCESSOR_NETWORK_EXTRA_BAND_SCOPE_HPP
