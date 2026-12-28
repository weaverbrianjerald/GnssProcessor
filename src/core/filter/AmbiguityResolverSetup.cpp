/**
 * @file AmbiguityResolverSetup.cpp
 * @brief The shared builder of the ambiguity resolver's configuration.
 *
 * See AmbiguityResolverSetup.hpp.
 */

#include "filter/AmbiguityResolverSetup.hpp"

#include "config/GnssConfig.hpp"

namespace GnssProcessor {

AmbiguityResolverConfig makeAmbiguityResolverConfig(const GnssConfig& config) {
    AmbiguityResolverConfig ar_config;
    ar_config.ar_mode               = config.getArMode();
    ar_config.ratio_threshold       = config.getArRatioThreshold();
    ar_config.elevation_mask_ar     = config.getArElevationMask();
    ar_config.hold_variance         = config.getArHoldVariance();
    ar_config.min_epochs            = config.getArMinEpochs();
    ar_config.max_position_sigma_m  = config.getArMaxPositionSigma();
    ar_config.ratio_upper_bound     = config.getArRatioUpperBound();
    ar_config.no_ratio_upper_bound  = config.getArNoRatioUpperBound();
    ar_config.success_rate_replaces_sigma_gate = config.getArSuccessRateReplacesSigmaGate();
    ar_config.nl_pair_sigma_test    = config.getArNlPairSigmaTest();
    ar_config.nl_pair_test_floor    = { config.getArNlPairTestFloorCyc(), config.getArNlPairTestFloorMinAgeS() };
    ar_config.nl_pair_settle_test   = config.getArNlPairSettleTest();
    ar_config.nl_pair_held_through_reference = config.getArNlPairHeldThroughReference();
    ar_config.nl_pair_common_test   = config.getArNlPairCommonTest();
    ar_config.nl_pair_common_scope  = config.getArNlPairCommonScope();
    ar_config.nl_pair_small_call_odds = config.getArNlPairSmallCallOdds();
    ar_config.nl_pair_small_call_scope = config.getArNlPairSmallCallScope();
    ar_config.nl_pair_small_call_given_max_sigma = config.getArNlPairSmallCallGivenMaxSigma();
    ar_config.search_includes_pivot = config.getArSearchIncludesPivot();
    ar_config.nl_pair_odds_gate = config.getArNlPairOddsGate();
    ar_config.wl_admit_sigma_test   = config.getArWlAdmitSigmaTest();
    ar_config.wl_admit_rounding_test = config.getArWlAdmitRoundingTest();
    ar_config.wl_rounding_alpha     = config.getArWlRoundingAlpha();
    ar_config.wl_rounding_scope     = config.getArWlRoundingScope();
    ar_config.wl_rounding_settle_test = config.getArWlRoundingSettleTest();
    ar_config.wl_newcomer_settle_test = config.getArWlNewcomerSettleTest();
    ar_config.wl_rounding_receiver_scale = config.getArWlRoundingReceiverScale();
    ar_config.wl_rounding_adds      = config.getArWlRoundingAdds();
    ar_config.gate_alpha            = config.getArGateAlpha();
    ar_config.log_search_spectrum   = config.getArLogSearchSpectrum();
    ar_config.log_search_candidates = config.getArLogSearchCandidates();
    ar_config.log_search_covariance = config.getArLogSearchCovariance();
    ar_config.ratio_odds_form       = config.getArRatioOddsForm();
    // nl_sigma_scale and wl_sigma_scale stay 1 here: the engine that knows the receiver type
    // looks its class up (receiverClassScale) and sets them.
    ar_config.wl_only               = config.getArWlOnly();
    ar_config.wl_only_pseudo_var    = config.getArWlOnlyPseudoVar();
    ar_config.wl_max_frac           = config.getArWlMaxFrac();
    ar_config.min_success_rate      = config.getArMinSuccessRate();
    ar_config.wl_only_ffr           = config.getArWlOnlyFfr();
    ar_config.wl_only_min_arc_count = config.getArWlOnlyMinArcCount();
    ar_config.wl_only_max_innov_cyc = config.getArWlOnlyMaxInnovCyc();
    ar_config.min_arc_info          = config.getArMinArcInfo();
    ar_config.nl_max_per_pair_frac  = config.getArNlMaxPerPairFrac();
    ar_config.nl_iono_free_row      = config.getArNlIonoFreeRow();
    ar_config.wl_from_float         = config.getArWlFromFloat();
    ar_config.wl_branch_check       = config.getArWlBranchCheck();
    ar_config.wl_branch_persist_s   = config.getArWlBranchPersistS();
    ar_config.extra_signals         = config.getArExtraSignals();
    ar_config.third_signal_float    = config.getArThirdSignalFloat();
    ar_config.ewl_decided_first     = config.getArEwlDecidedFirst();
    ar_config.band5_unsettled_response = config.getArBand5UnsettledResponse();
    ar_config.ewl_pivot_handover    = config.getArEwlPivotHandover();
    ar_config.third_signal_restart_scope = config.getArThirdSignalRestartScope();
    ar_config.ewl_rekey_on_reference_change = config.getArEwlRekeyOnReferenceChange();
    ar_config.primary_bands         = config.getArPrimaryBands();
    ar_config.nl_sigma_floor_cyc    =config.getArNlSigmaFloorCyc();
    ar_config.hold_release_cyc      = config.getArHoldReleaseCyc();
    ar_config.search_unheld_only    = config.getArSearchUnheldOnly();
    ar_config.fix_by_constellation  = config.getArFixByConstellation();
    ar_config.refloat_partner_signal = config.getArRefloatPartnerSignal();
    ar_config.enable_partial_ar     = config.getArEnablePartialAr();
    ar_config.ar_active_systems     = config.getArActiveSystems();
    ar_config.state_ambiguity_basis = config.getStateAmbiguityBasis();
    return ar_config;
}

} // namespace GnssProcessor
