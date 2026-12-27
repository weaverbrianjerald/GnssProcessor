/**
 * @file RealTimeEnginePredict.cpp
 * @brief The prediction of a noise-free receiver at the engine's place (card VRS): the observation equation of the
 *        filter's rows, evaluated without the filter.
 *
 * The path is the epoch of @c RealTimeEngine::processEpoch up to its rows: the same modeled values, the same signals,
 * the same drops of satellites without a usable correction.  In place of the filter's states stand the network's own
 * values at the place: the slant ionosphere of @c network.closed_loop.iono_file and the wet delay of
 * @c network.closed_loop.zwd_prior.  The terms of a real receiver (clock, biases, ambiguity, phase colour) are left out.
 * Nothing of the filter is read or written beside the epoch time.
 */

#include "realtime/RealTimeEngine.hpp"

#include "common/ParamRef.hpp"
#include "math/TimeUtils.hpp"
#include "measurement/MeasurementModel.hpp"
#include "measurement/ObservationEquation.hpp"
#include "products/SsrCorrectionStore.hpp"
#include "realtime/AppliedCorrection.hpp"
#include "realtime/NetworkIonoConstraint.hpp"
#include "realtime/NetworkZwdPrior.hpp"
#include "realtime/VirtualObservation.hpp"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GnssProcessor {

namespace {

/// The terms of the equation that do not belong to a real receiver.
constexpr ObsEffects kNoiseFreeEffects = effectsOf({ ObsEffect::Modeled, ObsEffect::Troposphere, ObsEffect::Ionosphere,
                                                     ObsEffect::SsrBias });

/// Passes of the model for the time of emission (see the loop).
constexpr int kEmissionPasses = 4;

/// The two parameters the prediction knows: the wet delay and one satellite's slant ionosphere.
struct PlaceView {
    double zwd_m{ 0.0 };
    double ionosphere_m{ 0.0 };

    ParamSlot find(const ParamRef& ref) const {
        if (ref.kind == NetworkParamKind::Zwd) return ParamSlot{ 0, zwd_m };
        if (ref.kind == NetworkParamKind::SlantIono) return ParamSlot{ 1, ionosphere_m };
        return ParamSlot{};
    }
};

/// Whether an observable is one the prediction gives: a code or a phase.
bool isCodeOrPhase(const std::string& signal) {
    return !signal.empty() && (signal[0] == 'C' || signal[0] == 'L');
}

/// Whether the stream marks the bias of every phase of a satellite as an integer (false without a phase).
bool everyPhaseInteger(const SsrCorrectionStore& store, const PppObservation& obs) {
    int phases = 0;
    for (const auto& [signal, modeled] : obs.modeled) {
        (void)modeled;
        if (signal.empty() || signal[0] != 'L') continue;
        const auto bias = store.getPhaseBias(obs.satellite, signal);
        if (!bias || !bias->signal_integer) return false;
        ++phases;
    }
    return phases > 0;
}

}  // namespace

std::vector<PredictedSatellite> RealTimeEngine::predictObservations(const std::vector<RinexObservation>& wanted) {
    std::vector<PredictedSatellite> out;
    if (wanted.empty() || !ppp_model_ || !meas_model_ || !state_manager_ || !iono_supply_.file || !zwd_prior_)
        return out;
    RtEpochContext ctx{ wanted };
    ctx.current_time = wanted.front().time;
    ctx.epoch_prefix = "[RT] ";
    state_manager_->setStateEpochTime(ctx.current_time);
    LogManager::setCurrentEpochTime(ctx.current_time);
    const double now_s = TimeUtils::continuousGpsSeconds(ctx.current_time);
    const NetworkIonoEpoch* links = iono_supply_.file->epochAt(now_s);
    const std::optional<double> zwd_m = zwd_prior_->valueAt(now_s);
    if (links == nullptr || !zwd_m) return out;   // the network gave nothing for this epoch: neither does the place

    state_manager_->updatePppStateFromVector(state_manager_->getStateVector(), ppp_state_, *state_manager_);
    refreshDeclaredRoster_();
    // The model takes the time of emission from the observed code, and a receiver without errors has none to give: the
    // first pass starts from a rough code, each further one from the modeled code of the pass before.  A code wrong by
    // 100 m moves the satellite by a millimetre, and a pass leaves far less than that after the second.
    std::vector<RinexObservation> trial = wanted;
    for (int pass = 0; pass < kEmissionPasses; ++pass) {
        ctx.modeled_obs.clear();
        ctx.drop_reasons.clear();
        if (!ppp_model_->computeModels(trial, ppp_state_, ctx.modeled_obs, &ctx.drop_reasons)) return out;
        if (pass + 1 == kEmissionPasses) break;
        std::map<std::string, const PppObservation*> by_sat;
        for (const PppObservation& obs : ctx.modeled_obs) by_sat[obs.satellite] = &obs;
        for (RinexObservation& obs : trial) {
            const auto it = by_sat.find(obs.satellite);
            if (it == by_sat.end()) continue;
            for (const auto& [signal, modeled] : it->second->modeled)
                if (signal[0] == 'C' && obs.measurements.count(signal) != 0) obs.measurements[signal] = modeled;
        }
    }
    dropUnheldStamped(ctx);
    dropBroadcastGrade(ctx);
    dropUnrecorded(ctx);

    std::vector<IonoFileUserSat> offered;
    offered.reserve(ctx.modeled_obs.size());
    for (const PppObservation& obs : ctx.modeled_obs) offered.push_back({ obs.satellite, obs.elevation });
    std::map<std::string, IonoFileCorrection> ionosphere;
    for (IonoFileCorrection& c : iono_supply_.constraint.corrections(links, offered, iono_supply_.offsets, now_s))
        ionosphere.emplace(c.sat, std::move(c));

    const SsrCorrectionStore& store = ssrStore();
    for (const PppObservation& obs : ctx.modeled_obs) {
        PredictedSatellite p;
        p.sat = obs.satellite;
        p.elevation_deg = obs.elevation;
        const auto it = ionosphere.find(obs.satellite);
        p.has_ionosphere = it != ionosphere.end() && it->second.valid;
        const auto clock = store.getOrbitClock(obs.satellite, ctx.current_time);
        p.integer = clock.has_value() && everyPhaseInteger(store, obs);   // the wire's word, with or without a value
        if (!p.has_ionosphere) {
            out.push_back(std::move(p));
            continue;
        }
        p.leverage = it->second.leverage_u;
        p.ionosphere_m = it->second.value_m;
        const PlaceView view{ *zwd_m, p.ionosphere_m };
        for (const auto& [signal, modeled] : obs.modeled) {
            (void)modeled;
            if (!isCodeOrPhase(signal)) continue;
            ObsTermValues terms;
            const std::optional<double> value =
                meas_model_->predictRow(obs, signal, ParamLookup(view), kNoiseFreeEffects, terms);
            if (!value) continue;
            p.value_m[signal] = *value;
            if (signal[0] != 'L') continue;
            p.correction_m[signal] = appliedCorrectionM(clock ? clock->c0 : 0.0, terms[ObsEffect::SsrBias])
                                   + terms[ObsEffect::Ionosphere];
        }
        out.push_back(std::move(p));
    }
    return out;
}

}  // namespace GnssProcessor
