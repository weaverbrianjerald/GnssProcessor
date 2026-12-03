/**
 * @file NetworkConfigTypes.cpp
 * @brief NetworkConfigHolder, and the GnssConfig accessors that read the network section.
 */
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"

namespace GnssProcessor {

NetworkConfigHolder::NetworkConfigHolder() : p_(std::make_unique<NetworkConfig>()) {}
NetworkConfigHolder::~NetworkConfigHolder() = default;
NetworkConfigHolder::NetworkConfigHolder(const NetworkConfigHolder& other)
    : p_(std::make_unique<NetworkConfig>(*other.p_)) {}
NetworkConfigHolder& NetworkConfigHolder::operator=(const NetworkConfigHolder& other) {
    if (this != &other) *p_ = *other.p_;
    return *this;
}

NetworkIfPhaseTdPairs GnssConfig::networkCycleSlipIfPhaseTdPairs() const {
    return network_config_->cycle_slip_if_phase_td_pairs;
}

NetworkMwDetectPairs GnssConfig::networkCycleSlipMwDetectPairs() const {
    return network_config_->cycle_slip_mw_detect_pairs;
}

double GnssConfig::networkExtraBandCodeSigmaScale() const {
    return network_config_->extra_band_code_sigma_scale;
}

double GnssConfig::networkExtraBandPhaseSigmaScale() const {
    return network_config_->extra_band_phase_sigma_scale;
}

double GnssConfig::networkGrossLosColdBoundM() const {
    return network_config_->gross_los_cold_bound_m;
}

bool GnssConfig::networkSecondCodeChannel() const {
    return network_config_->second_code_channel;
}

const std::vector<std::string>& GnssConfig::networkSecondCodeSignals() const {
    return network_config_->second_code_signals;
}

double GnssConfig::networkSecondCodeSigmaScale() const {
    return network_config_->second_code_sigma_scale;
}

bool GnssConfig::networkSecondCodeSystemAware() const {
    return network_config_->second_code_system_aware;
}

bool GnssConfig::networkSecondCodeRowsActive() const {
    return network_config_->second_code_channel || networkChannelModeAll();
}

bool GnssConfig::networkSecondPhaseRowsActive() const {
    return network_config_->second_phase_channel || networkChannelModeAll();
}

bool GnssConfig::networkSecondPhaseChannel() const {
    return network_config_->second_phase_channel;
}

const std::vector<std::string>& GnssConfig::networkSecondPhaseSignals() const {
    return network_config_->second_phase_signals;
}

double GnssConfig::networkSecondPhaseSigmaScale() const {
    return network_config_->second_phase_sigma_scale;
}

bool GnssConfig::networkCycleSlipAnchorSlipHandover() const { return network_config_->cycle_slip_anchor_slip_handover; }

bool GnssConfig::networkCycleSlipMwEvidenceRefloat() const { return network_config_->cycle_slip_mw_evidence_refloat; }

double GnssConfig::networkCycleSlipMwEvidenceRatioMin() const { return network_config_->cycle_slip_mw_evidence_ratio_min; }

int GnssConfig::networkCycleSlipMwEvidenceMinArcEpochs() const { return network_config_->cycle_slip_mw_evidence_min_arc_epochs; }

bool GnssConfig::networkCycleSlipMwReflagSkip() const { return network_config_->cycle_slip_mw_reflag_skip; }

bool GnssConfig::networkCycleSlipCommonBandScope() const { return network_config_->cycle_slip_common_band_scope; }

int GnssConfig::networkCycleSlipCommonBandMinArcEpochs() const { return network_config_->cycle_slip_common_band_min_arc_epochs; }

bool GnssConfig::networkCycleSlipCommonBandRefArc() const { return network_config_->cycle_slip_common_band_ref_arc; }

bool GnssConfig::networkConsumeCombinedSigma() const {
    return getNetworkConfig().closed_loop.consume_combined_sigma;
}

void GnssConfig::setNetworkStationRinexPath(size_t idx, const std::filesystem::path& path) {
    if (idx < network_config_->stations.size())
        network_config_->stations[idx].rinex_path = path;
}

}  // namespace GnssProcessor
