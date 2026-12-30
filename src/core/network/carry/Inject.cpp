/**
 * @file Inject.cpp
 * @brief Event harness: producer-side fault injector (see Inject.hpp).
 */
#include "network/carry/Inject.hpp"

#include "network/state/RunContext.hpp"
#include "network/driver/SetupResult.hpp"
#include "common/Constants.hpp"
#include "common/GnssIdentity.hpp"
#include "math/Coordinates.hpp"
#include "math/TimeUtils.hpp"
#include "model/PppModel.hpp"
#include "common/PppUtils.hpp"
#include "logging/LogManager.hpp"
#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "network/diag/RunTraces.hpp"
#include "rinex/MultiRinexSync.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <limits>

// The run-end reports at the end of this file:
#include "network/runend/RunEnd.hpp"
#include <memory>

namespace GnssProcessor {

    namespace {

        /// Half-epoch guard on the tow match, matching @c rhs_attrib_tow's 0.25 s.
        constexpr double kTowGuard = 0.25;

        /// @brief True when the event's window has opened at @p tow.
        bool started(const NetworkInjectEvent& ev, double tow) {
            return tow >= ev.tow - kTowGuard;
        }

        /// @brief True while a windowed event (@c outage, @c doppler_scale) is inside its window.
        bool inWindow(const NetworkInjectEvent& ev, double tow) {
            return started(ev, tow) && tow < ev.tow + ev.duration_s - kTowGuard;
        }

        /// @brief True while a held kind (@c sat_health, @c station_step, @c code_step, @c noise, @c antenna_move)
        ///        is in force: from its tow, for @c duration_s, or to the run end when that is 0.
        bool held(const NetworkInjectEvent& ev, double tow) {
            return started(ev, tow)
                   && (ev.duration_s <= 0.0 || tow < ev.tow + ev.duration_s - kTowGuard);
        }

        /// @brief True at and after the closing edge of an event with a positive duration.
        bool ended(const NetworkInjectEvent& ev, double tow) {
            return ev.duration_s > 0.0 && tow >= ev.tow + ev.duration_s - kTowGuard;
        }

        /// @brief True when an outage acts after its window (a re-acquisition shift or flag).
        bool actsOnReturn(const NetworkInjectEvent& ev) {
            return ev.delta_cycles != 0.0 || ev.flag_lli;
        }

        /// @brief The outage's signal scope: the listed phase codes, or empty for "" / "all".
        std::set<std::string> signalList(const std::string& s) {
            std::set<std::string> out;
            if (s.empty() || s == "all") return out;
            std::string tok;
            for (const char c : s + ";") {
                if (c == ';' || c == ',') {
                    if (!tok.empty()) out.insert(tok);
                    tok.clear();
                } else if (!std::isspace(static_cast<unsigned char>(c))) {
                    tok.push_back(c);
                }
            }
            return out;
        }

        /// @brief The scope as written back in a trace row ("L1C+L2W", or "all").
        std::string scopeText(const std::set<std::string>& phases) {
            std::string out;
            for (const std::string& p : phases) out += (out.empty() ? "" : "+") + p;
            return out.empty() ? std::string("all") : out;
        }

        /**
         * @brief True when @p code is a channel of one of the listed phase signals.
         *
         * A receiver that loses lock on a signal loses its carrier and its code together,
         * so the scope of "L1C" is every observable of band 1 with tracking attribute C:
         * C1C, L1C, D1C and S1C.
         */
        bool inSignalScope(const std::string& code, const std::set<std::string>& phases) {
            if (code.size() < 3) return false;
            for (const std::string& p : phases)
                if (p.size() >= 3 && code[1] == p[1] && code[2] == p[2]) return true;
            return false;
        }

        /// @brief Mark one observable absent in one channel (the maps have no erase).
        template <class T>
        void dropSlot(ObsValueMap<T>& m, const std::string& code) {
            if (m.count(code)) m.at(code) = ObsAbsent<T>::value();
        }

        /// @brief Drop the observables of @p o in the signal scope; returns how many.
        long long dropSignals(RinexObservation& o, const std::set<std::string>& phases) {
            std::vector<std::string> codes;
            for (const auto& kv : o.measurements) codes.push_back(kv.first);
            long long n = 0;
            for (const std::string& code : codes) {
                if (!inSignalScope(code, phases)) continue;
                dropSlot(o.measurements, code);
                dropSlot(o.variances, code);
                dropSlot(o.lli_flags, code);
                ++n;
            }
            return n;
        }

        /// @brief True when the record still holds a code or a phase observable.
        bool hasCodeOrPhase(const RinexObservation& o) {
            for (const auto& kv : o.measurements) {
                const ObsType t = obsTypeOf(kv.first);
                if (t == ObsType::Code || t == ObsType::Phase) return true;
            }
            return false;
        }

        /**
         * @brief The re-acquisition after an outage: shift and flag the returned phase.
         *
         * Adds @p delta cycles to every phase observable in the scope (every phase code of
         * the record when @p phases is empty) and, when @p lli, raises LLI 0x1 on it.
         *
         * @return Phase observables touched.
         */
        long long shiftReturn(RinexObservation& o, const std::set<std::string>& phases,
                              double delta, bool lli) {
            std::vector<std::string> codes;
            for (const auto& kv : o.measurements) codes.push_back(kv.first);
            long long n = 0;
            for (const std::string& code : codes) {
                if (obsTypeOf(code) != ObsType::Phase) continue;
                if (!phases.empty() && !inSignalScope(code, phases)) continue;
                if (delta != 0.0) o.measurements[code] += delta;
                if (lli) o.lli_flags[code] |= 0x1;
                ++n;
            }
            return n;
        }

        /**
         * @brief Move one station's held coordinate by @p d (ECEF, metres).
         *
         * The three copies the epoch reads move together: the station's coordinate (the
         * geometry of the diagnostics and screens), the model state @c computeModels
         * evaluates the rows at, and the linearization points of the position slots.
         */
        void moveHeldCoordinate(NetStation& sta, const Eigen::Vector3d& d) {
            moveStationHeldCoordinate(sta, d);   // network/driver/RunTypes.hpp: the one owner of the move
        }

        /// @brief The three copies of the held coordinate, as found (ECEF, then x_lin).
        std::array<double, 6> heldCoordinate(const NetStation& sta) {
            std::array<double, 6> x{ sta.ecef.x(), sta.ecef.y(), sta.ecef.z(), 0.0, 0.0, 0.0 };
            for (std::size_t a = 0; a < 3; ++a) {
                const int k = sta.params.position[a];
                x[3 + a] = (k >= 0 && static_cast<std::size_t>(k) < sta.params.slots.size())
                               ? sta.params.slots[static_cast<std::size_t>(k)].x_lin
                               : 0.0;
            }
            return x;
        }

        /// @brief Put back what @ref heldCoordinate read: the return is exact to the bit,
        ///        where adding the negated shift would round.
        void restoreHeldCoordinate(NetStation& sta, const std::array<double, 6>& x) {
            sta.ecef = Eigen::Vector3d(x[0], x[1], x[2]);
            sta.pstate.position = sta.ecef;
            for (std::size_t a = 0; a < 3; ++a) {
                const int k = sta.params.position[a];
                if (k >= 0 && static_cast<std::size_t>(k) < sta.params.slots.size())
                    sta.params.slots[static_cast<std::size_t>(k)].x_lin = x[3 + a];
            }
        }

        /**
         * @brief Write an unhealthy span [@p t0, @p t1) of @p sat into a health series.
         *
         * The series is a step function per satellite whose first step's status also holds
         * before its time.  The new steps are the old status OR the span, evaluated at every
         * old breakpoint, at both edges of the span and at one leading point (time 0) that
         * keeps the status before the first old step; consecutive equal statuses merge.
         */
        void forceUnhealthy(NetworkSbasis::SatHealth& h, const std::string& sat, double t0,
                            double t1) {
            const NetworkSbasis::SatHealth before = h;
            std::vector<double> ts{ 0.0, t0 };
            if (std::isfinite(t1)) ts.push_back(t1);
            const auto it = before.sats.find(sat);
            if (it != before.sats.end())
                for (const NetworkSbasis::SatHealthStep& x : it->second) ts.push_back(x.t_gps_s);
            std::sort(ts.begin(), ts.end());
            ts.erase(std::unique(ts.begin(), ts.end()), ts.end());
            std::vector<NetworkSbasis::SatHealthStep> steps;
            for (const double t : ts) {
                const bool bad = (t >= t0 && t < t1) || before.unhealthyAt(sat, t);
                if (!steps.empty() && steps.back().unhealthy == bad) continue;
                steps.push_back(NetworkSbasis::SatHealthStep{ t, bad });
            }
            h.sats[sat] = std::move(steps);
        }

        /// @brief True from the event's tow on until its onset has been logged (@p already).
        bool isOnsetEpoch(const NetworkInjectEvent& ev, double tow, bool already) {
            return !already && started(ev, tow);
        }

        /**
         * @brief Add @p step_m metres of non-dispersive range to one observation.
         *
         * Code observables (@c C*) take the metres directly; phase observables
         * (@c L*) take @c step_m/lambda cycles, because RINEX phase is in cycles
         * at this site and @c PppModel::computeModels derives both
         * @c PppObservation::observed (metres, via the wavelength) and
         * @c raw_observed (cycles, read by MW, GF and IF-TD) from this one entry.
         * A phase code whose wavelength does not resolve is left unchanged and
         * not counted, so the count includes only observables that moved.
         *
         * Shared by @c sat_clock_step (all stations, one satellite), @c rx_clock_step (one station, all
         * satellites) and @c antenna_move (one station, each satellite its own range change).  The two
         * clock steps differ only in which index they sweep, which is the duality between a
         * satellite-clock jump and a receiver-clock jump.
         *
         * @return Observables actually moved.
         */
        long long addRangeStep(RinexObservation& o, double step_m, const PppUtils* utils) {
            long long n = 0;
            // Snapshot the codes first: operator[] may reallocate a privately-grown
            // layout, which would invalidate an iterator over `measurements`.
            std::vector<std::string> codes;
            codes.reserve(o.measurements.size());
            for (const auto& kv : o.measurements) codes.push_back(kv.first);
            for (const auto& code : codes) {
                const ObsType type = obsTypeOf(code);
                if (type == ObsType::Code) {
                    o.measurements[code] += step_m;
                    ++n;
                } else if (type == ObsType::Phase) {
                    const double lam = utils
                            ? utils->getWavelength(o.system, code, o.satellite) : 0.0;
                    if (lam > 0.0) {
                        o.measurements[code] += step_m / lam;
                        ++n;
                    }
                }
            }
            return n;
        }

        /**
         * @brief Add @p step_m metres to the code observables (@c C*) of one observation: every
         *        one, or only @p code when it names one ("C1C"; empty or "all" is every one).
         *
         * The phase, Doppler and strength observables are left alone, so the fault is a
         * code-only error on that line of sight (the @c code_step kind).
         *
         * @return Code observables moved.
         */
        long long addCodeStep(RinexObservation& o, double step_m, const std::string& code) {
            const bool one = !code.empty() && code != "all";
            long long n = 0;
            for (auto&& kv : o.measurements)   // the iterator yields a pair of references by value
                if (obsTypeOf(kv.first) == ObsType::Code && (!one || kv.first == code)) {
                    kv.second += step_m;
                    ++n;
                }
            return n;
        }

        /**
         * @brief True when @p o is in the satellite scope of a @c code_step or @c noise event: its
         *        satellite ("G05"), every satellite ("all"), or its constellation's letter ("G").
         */
        bool inSatScope(const RinexObservation& o, const std::string& scope) {
            if (scope.empty() || scope == "all") return true;
            if (scope.size() == 1) return o.system == systemFromName(scope);
            return o.satellite == scope;
        }

        /// @brief splitmix64's finalizer: a full-avalanche 64-bit mixer (the noise kind's key).
        std::uint64_t noiseMix(std::uint64_t x) {
            x += 0x9E3779B97F4A7C15ULL;
            x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
            x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
            return x ^ (x >> 31);
        }

        /**
         * @brief Add white noise to the code and phase observables of one observation (the
         *        @c noise kind).
         *
         * Each observable takes its own standard normal from @ref networkInjectNoiseDraw, keyed
         * by the event, the station, the satellite, the observable and the epoch, so a rerun
         * draws the same values while two observables, two epochs or two events draw
         * independently.  The code takes @c code_sigma_m metres times the draw; the phase, in
         * cycles here, takes @c phase_sigma_m metres over its wavelength times the draw.  The
         * Doppler and strength observables are left alone, and a phase code whose wavelength
         * does not resolve is not moved.
         *
         * @return Observables moved.
         */
        long long addNoise(RinexObservation& o, const NetworkInjectEvent& e, std::size_t idx,
                           double tow, const PppUtils* utils) {
            const bool one = !e.signal.empty() && e.signal != "all";
            // Snapshot the codes first, as addRangeStep does.
            std::vector<std::string> codes;
            codes.reserve(o.measurements.size());
            for (const auto& kv : o.measurements) codes.push_back(kv.first);
            long long n = 0;
            for (const std::string& code : codes) {
                if (one && code != e.signal) continue;
                const ObsType type = obsTypeOf(code);
                if (type == ObsType::Code && e.code_sigma_m > 0.0) {
                    o.measurements[code] +=
                            e.code_sigma_m * networkInjectNoiseDraw(idx, e.station, o.satellite, code, tow);
                    ++n;
                } else if (type == ObsType::Phase && e.phase_sigma_m > 0.0) {
                    const double lam = utils ? utils->getWavelength(o.system, code, o.satellite) : 0.0;
                    if (lam > 0.0) {
                        o.measurements[code] += e.phase_sigma_m / lam
                                                * networkInjectNoiseDraw(idx, e.station, o.satellite, code, tow);
                        ++n;
                    }
                }
            }
            return n;
        }

        /**
         * @brief Multiply the Doppler observables of one band by @p factor.
         *
         * The code and the phase are left alone, so nothing an estimate reads moves (the @c doppler_scale kind).
         *
         * @param o      The observation.
         * @param prefix "D" and the RINEX band digit ("D5").
         * @param factor The factor.
         * @return Doppler observables moved.
         */
        long long scaleDoppler(RinexObservation& o, const std::string& prefix, double factor) {
            long long n = 0;
            for (auto&& kv : o.measurements)   // the iterator yields a pair of references by value
                if (kv.first.compare(0, prefix.size(), prefix) == 0) {
                    kv.second *= factor;
                    ++n;
                }
            return n;
        }

    } // namespace

    double networkInjectNoiseDraw(std::size_t event, const std::string& station, const std::string& sat,
                                  const std::string& code, double tow) {
        // FNV-1a over the key's text, a separator after each field so that ("ab", "c") and
        // ("a", "bc") differ; then the event and the epoch (rounded to the millisecond, so that
        // floating-point noise in the tow cannot change the draw), each through the mixer.
        std::uint64_t h = 0xCBF29CE484222325ULL;
        for (const std::string* s : { &station, &sat, &code }) {
            for (const unsigned char c : *s) { h ^= c; h *= 0x100000001B3ULL; }
            h ^= 0xFFULL;
            h *= 0x100000001B3ULL;
        }
        h = noiseMix(h ^ noiseMix(static_cast<std::uint64_t>(event)));
        h = noiseMix(h ^ noiseMix(static_cast<std::uint64_t>(std::llround(tow * 1000.0))));
        // Box-Muller on two uniforms built from 53 bits each: u1 in (0, 1], u2 in [0, 1).  Written
        // out rather than drawn through <random>, whose normal distribution is not specified to
        // the bit across standard libraries.
        const std::uint64_t a = noiseMix(h);
        const std::uint64_t b = noiseMix(a);
        constexpr double kUnit  = 1.0 / 9007199254740992.0;   // 2^-53
        constexpr double kTwoPi = 6.283185307179586476925286766559;
        const double u1 = (static_cast<double>(a >> 11) + 1.0) * kUnit;
        const double u2 = static_cast<double>(b >> 11) * kUnit;
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(kTwoPi * u2);
    }

    std::array<double, 3> networkInjectAntennaDisplacement(const NetworkInjectEvent& e, double tow) {
        const std::array<double, 3> zero{ 0.0, 0.0, 0.0 };
        if (!started(e, tow) || ended(e, tow)) return zero;
        const double s = std::max(0.0, tow - e.tow);
        const std::array<double, 3> vec{ e.east_m, e.north_m, e.up_m };
        if (e.mode == "ramp") {
            const double f = e.ramp_s > 0.0 ? std::min(1.0, s / e.ramp_s) : 1.0;
            return { f * vec[0], f * vec[1], f * vec[2] };
        }
        if (e.mode != "table") return vec;   // "step"
        // The last row whose second is reached; the seconds do not decrease, so the walk stops
        // at the first row not reached, and two rows at one second both count as reached.
        const auto& rows = e.table;
        std::size_t n_reached = 0;
        while (n_reached < rows.size() && rows[n_reached][0] <= s + kTowGuard) ++n_reached;
        if (n_reached == 0) return zero;
        const auto& a = rows[n_reached - 1];
        if (n_reached == rows.size()) return { a[1], a[2], a[3] };
        // The next row's second is past s, hence past a's: the span is positive.
        const auto& b = rows[n_reached];
        const double f = std::clamp((s - a[0]) / (b[0] - a[0]), 0.0, 1.0);
        return { a[1] + f * (b[1] - a[1]), a[2] + f * (b[2] - a[2]), a[3] + f * (b[3] - a[3]) };
    }

    double networkInjectRangeChange(const std::array<double, 3>& sat, const std::array<double, 3>& rx,
                                    const std::array<double, 3>& d_ecef) {
        const Eigen::Vector3d p(sat[0], sat[1], sat[2]);
        const Eigen::Vector3d r(rx[0], rx[1], rx[2]);
        const Eigen::Vector3d d(d_ecef[0], d_ecef[1], d_ecef[2]);
        return (p - (r + d)).norm() - (p - r).norm();
    }

    void networkInjectArm(NetworkRunContext& ctx, const GnssConfig& config_,
                          LogManager& log_manager,
                          const std::shared_ptr<spdlog::logger>& log,
                          NetworkSetupResult* setup) {
        const auto& ic = config_.getNetworkConfig().inject;
        auto& st = ctx.inject;
        st.armed = false;
        if (!ic.enable || ic.events.empty()) return;

        st.events    = ic.events;
        st.n_applied.assign(st.events.size(), 0);
        st.onset_logged.assign(st.events.size(), false);
        st.release_logged.assign(st.events.size(), false);
        st.n_window.assign(st.events.size(), 0);
        st.signal_scope.assign(st.events.size(), {});
        st.station_index.assign(st.events.size(), -1);
        st.station_shift.assign(st.events.size(), { 0.0, 0.0, 0.0 });
        st.station_orig.assign(st.events.size(), { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 });
        st.move_ref.assign(st.events.size(), { 0.0, 0.0, 0.0 });
        st.move_enu_to_ecef.assign(st.events.size(), { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 });
        st.move_ready.assign(st.events.size(), false);
        for (std::size_t i = 0; i < st.events.size(); ++i)
            if (st.events[i].kind == "outage")
                st.signal_scope[i] = signalList(st.events[i].signal);
        st.setup = setup;
        st.utils = std::make_shared<PppUtils>(log_manager);
        st.armed = true;

        // The readers of a broadcast health flip on this posture.  The "exclude" door ran at
        // setup on the broadcast as parsed, so this seam removes the flagged satellite's
        // observations itself; the "pivot" and coverage elections query the series, into
        // which each flip's span is written here.
        {
            std::string readers;
            const auto add = [&readers](const char* r) {
                readers += readers.empty() ? std::string(r) : std::string(",") + r;
            };
            if (config_.networkSatHealth() == 2) add("exclude");
            if (config_.networkSatHealth() == 1) add("pivot");
            if (config_.networkPivotElection() != 0) add("pivot_election");
            st.health_readers = readers.empty() ? std::string("none") : readers;
            st.health_exclude = config_.networkSatHealth() == 2;
        }
        for (const NetworkInjectEvent& e : st.events) {
            if (e.kind == "sat_health") {
                if (st.health_readers == "none") {
                    log->warn("Network (fault inject): the sat_health flip of {} at TOW {:.1f} is "
                              "UNREAD on this posture (network.sat_health off and "
                              "network.pivot_election off): it fires, and nothing acts on it.",
                              e.sat, e.tow);
                } else if (setup) {
                    // The series is on the continuous GPS scale; a leg never spans a week
                    // rollover, so the week is the processing window's.
                    const double week_s = std::floor(setup->window_t0_s / 604800.0) * 604800.0;
                    const double t0 = week_s + e.tow - kTowGuard;
                    const double t1 = e.duration_s > 0.0
                                          ? week_s + e.tow + e.duration_s - kTowGuard
                                          : std::numeric_limits<double>::infinity();
                    forceUnhealthy(setup->sat_health, e.sat, t0, t1);
                    ++st.n_health_spans;
                }
            } else if (e.kind == "station_step") {
                bool found = false;
                if (setup)
                    for (const NetStation& s : setup->stations) found = found || s.name == e.station;
                if (!found)
                    log->error("Network (fault inject): station_step names '{}', which is not a "
                               "roster station of this run; it cannot fire, and the run end "
                               "will fail it.", e.station);
            }
        }

        // antenna_move: the antenna moves from the station's coordinate as found now, in its local
        // frame, and the satellites are taken from the station's own model geometry (the orbit source
        // its rows are built on).  A station off the roster leaves the event unable to fire.
        std::vector<int> move_station(st.events.size(), -1);
        bool any_move = false;
        for (std::size_t i = 0; i < st.events.size(); ++i) {
            const NetworkInjectEvent& e = st.events[i];
            if (e.kind != "antenna_move") continue;
            any_move = true;
            if (setup)
                for (std::size_t j = 0; j < setup->stations.size(); ++j)
                    if (setup->stations[j].name == e.station && setup->stations[j].model) {
                        move_station[i] = static_cast<int>(j);
                        break;
                    }
            if (move_station[i] < 0) {
                log->error("Network (fault inject): antenna_move names '{}', which is not a roster "
                           "station of this run with a model; it cannot fire, and the run end will "
                           "fail it.", e.station);
                continue;
            }
            const Eigen::Vector3d r = setup->stations[static_cast<std::size_t>(move_station[i])].ecef;
            const Coordinates::Llh llh = Coordinates::ecefToLlh(r);
            const Eigen::Matrix3d m = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad);
            st.move_ref[i] = { r.x(), r.y(), r.z() };
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 3; ++b) st.move_enu_to_ecef[i][static_cast<std::size_t>(3 * a + b)] = m(a, b);
            st.move_ready[i] = true;
        }
        if (any_move && setup) {
            const std::vector<std::array<double, 3>> refs = st.move_ref;
            st.sat_position = [setup, move_station, refs](std::size_t ev, const std::string& sat, int week,
                                                          double tow) -> std::optional<std::array<double, 3>> {
                if (ev >= move_station.size() || move_station[ev] < 0) return std::nullopt;
                const NetStation& sta = setup->stations[static_cast<std::size_t>(move_station[ev])];
                if (!sta.model) return std::nullopt;
                const Model::Geometry& geo = sta.model->getGeometry();
                const Eigen::Vector3d r(refs[ev][0], refs[ev][1], refs[ev][2]);
                // The light time, twice: the position at transmission, then the flight time from it.
                double tau = 0.075;
                Eigen::Vector3d p = Eigen::Vector3d::Zero();
                for (int it = 0; it < 2; ++it) {
                    GnssTime t;
                    t.week = week;
                    t.tow = tow - tau;
                    if (t.tow < 0.0) { t.tow += 604800.0; --t.week; }
                    p = geo.getSatellitePV(sat, t).first;
                    if (!p.allFinite() || !(p.norm() > 1.0e6)) return std::nullopt;
                    tau = (p - r).norm() / Constants::SPEED_OF_LIGHT;
                }
                // The Earth turns during the flight: the transmission-time position in the frame of
                // the reception.
                const double a = Constants::EARTH_ANGULAR_VELOCITY * tau;
                const double c = std::cos(a), s = std::sin(a);
                return std::array<double, 3>{ c * p.x() + s * p.y(), -s * p.x() + c * p.y(), p.z() };
            };
        }

        std::string list;
        for (std::size_t i = 0; i < st.events.size(); ++i) {
            const auto& e = st.events[i];
            list += fmt::format("{}#{} {}@{:.1f}", i ? "; " : "", i, e.kind, e.tow);
            if (!e.station.empty()) list += " sta=" + e.station;
            if (!e.sat.empty())     list += " sat=" + e.sat;
            if (!e.signal.empty())  list += " sig=" + e.signal;
            if (e.kind == "slip")           list += fmt::format(" d={:.3f}cyc", e.delta_cycles);
            if (e.kind == "fixed_cycle_plant") list += fmt::format(" d={:.0f}cyc", e.delta_cycles);
            if (e.kind == "ring_fix_plant")
            {
                const std::string d = e.delta2_cycles != 0.0
                                          ? fmt::format(" d=({:.0f}, {:.0f})cyc", e.delta_cycles, e.delta2_cycles)
                                          : fmt::format(" d={:.0f}cyc", e.delta_cycles);
                list += e.mode == "to_tree" ? d + " band 1 at the tree entry"
                      : e.mode == "chord"   ? d + " both bands with their carried entries"
                                            : d + " both bands";
            }
            if (e.kind == "outage") {
                list += fmt::format(" dur={:.0f}s", e.duration_s);
                if (e.delta_cycles != 0.0) list += fmt::format(" return_d={:.3f}cyc", e.delta_cycles);
                if (e.flag_lli)            list += " return_lli";
            }
            if (e.kind == "sat_health")
                list += fmt::format(" dur={:.0f}s readers={}", e.duration_s, st.health_readers);
            if (e.kind == "station_step")
                list += fmt::format(" enu=({:.4f},{:.4f},{:.4f})m dur={:.0f}s", e.east_m,
                                    e.north_m, e.up_m, e.duration_s);
            if (e.kind == "anchor_handover")list += " mode=" + e.mode;
            if (e.kind == "withhold")       list += fmt::format(" exit={} dur={:.0f}s", e.mode, e.duration_s);
            if (e.kind == "sat_clock_step" || e.kind == "rx_clock_step")
                list += fmt::format(" step={:.3f}m", e.step_m);
            if (e.kind == "code_step")
                list += fmt::format(" code_step={:.3f}m dur={:.0f}s", e.step_m, e.duration_s);
            if (e.kind == "noise")
                list += fmt::format(" code_sigma={:.4f}m phase_sigma={:.5f}m dur={:.0f}s",
                                    e.code_sigma_m, e.phase_sigma_m, e.duration_s);
            if (e.kind == "doppler_scale")
                list += fmt::format(" signal={} factor={:.5f} dur={:.0f}s", e.signal, e.factor, e.duration_s);
            if (e.kind == "antenna_move") {
                list += " mode=" + e.mode;
                if (e.mode == "table") {
                    const auto& last = e.table.back();
                    list += fmt::format(" rows={} last=({:.0f}s,{:.4f},{:.4f},{:.4f})m", e.table.size(), last[0],
                                        last[1], last[2], last[3]);
                } else {
                    list += fmt::format(" enu=({:.4f},{:.4f},{:.4f})m", e.east_m, e.north_m, e.up_m);
                }
                if (e.mode == "ramp") list += fmt::format(" ramp={:.0f}s", e.ramp_s);
                list += fmt::format(" dur={:.0f}s", e.duration_s);
            }
            // Oracle ambiguity pin (simulation only): the scope defines the event, so
            // it is printed in the arming line; otherwise a leg whose scope differed
            // from the one the operator wrote would be graded as the intended arm.
            if (e.kind == "oracle_pin")
                list += fmt::format(" scope={} sigma={:.2e}m", e.scope, e.sigma_m);
        }
        log->warn("Network (fault inject): ARMED with {} scripted event(s) — this run's "
                  "input is DELIBERATELY CORRUPTED and its products are a harness "
                  "fixture, not a solution.  [{}]", st.events.size(), list);
    }

    const SyncedEpoch& networkInjectEpoch(NetworkRunContext& ctx,
                                          const std::shared_ptr<spdlog::logger>& log,
                                          NetworkRunTraces& traces,
                                          const SyncedEpoch& se_raw,
                                          SyncedEpoch& scratch) {
        auto& st = ctx.inject;

        // The staged directives live for one epoch; a directive that survived its
        // epoch would act again at every later election.  All five vectors are
        // cleared here, ahead of the armed guard, because `anchor_now_slip` is
        // staged by the production anchor-slip handover
        // (network.cycle_slip.anchor_slip_handover), which also runs on unarmed
        // runs where the injector returns early.  Clearing empty containers does
        // not affect the solve, so the unarmed path stays byte-identical.
        st.anchor_now.clear();
        st.arc_erase_now.clear();
        st.anchor_now_slip.clear();
        st.fixed_cycle_plant_now.clear();
        st.ring_fix_plant_now.clear();
        st.field_misread_now.clear();

        if (!st.armed) return se_raw;          // byte-identical path: no copy

        const double tow = se_raw.time.tow;

        // Partition this epoch's due events by whether they touch observations.  An outage
        // acts inside its window (the drop) and, with a re-acquisition shift or flag, after
        // it; a health flag touches observations only where "exclude" reads it.
        std::vector<std::size_t> obs_due;
        for (std::size_t i = 0; i < st.events.size(); ++i) {
            const auto& e = st.events[i];
            const bool due =
                (e.kind == "slip"            && started(e, tow))
             || (e.kind == "sat_clock_step"  && started(e, tow))
             || (e.kind == "code_step"       && held(e, tow))
             || (e.kind == "noise"           && held(e, tow))
             || (e.kind == "antenna_move"    && held(e, tow))
             || (e.kind == "doppler_scale"   && inWindow(e, tow))
             || (e.kind == "rx_clock_step"   && started(e, tow))
             || (e.kind == "outage"          && inWindow(e, tow))
             || (e.kind == "outage"          && actsOnReturn(e) && ended(e, tow)
                 && (e.delta_cycles != 0.0 || !st.release_logged[i]))
             || (e.kind == "sat_health"      && st.health_exclude && held(e, tow));
            if (due) obs_due.push_back(i);
        }

        const SyncedEpoch* out = &se_raw;
        if (!obs_due.empty()) {
            scratch = se_raw;                  // the only copy, taken only when something is due
            out = &scratch;
        }

        auto row = [&](const NetworkInjectEvent& e, const char* action,
                       std::optional<double> stat, const std::string& detail) {
            traces.emitEvent(se_raw.time, "INJECT", e.kind.c_str(), e.sat, e.station,
                             stat, std::nullopt, action, detail);
        };

        // --- observation-side kinds -------------------------------------------------
        for (std::size_t idx : obs_due) {
            const auto& e = st.events[idx];
            const bool onset = isOnsetEpoch(e, tow, st.onset_logged[idx]);
            long long touched = 0;

            if (e.kind == "outage") {
                // Scope: one satellite or every one ("all", a whole-station outage); every
                // signal of it, or the listed ones while its others track.
                const bool all_sats = e.sat == "all";
                const std::set<std::string>& phases = st.signal_scope[idx];
                const auto in_sat = [&](const RinexObservation& o) {
                    return all_sats || o.satellite == e.sat;
                };
                auto sit = scratch.by_station.find(e.station);
                if (inWindow(e, tow)) {
                    if (sit != scratch.by_station.end()) {
                        auto& v = sit->second;
                        const std::size_t before = v.size();
                        if (phases.empty()) {
                            v.erase(std::remove_if(v.begin(), v.end(), in_sat), v.end());
                            touched = static_cast<long long>(before - v.size());
                            if (all_sats) st.n_outage_station_recs += touched;
                        } else {
                            for (auto& o : v)
                                if (in_sat(o)) touched += dropSignals(o, phases);
                            st.n_outage_signal_obs += touched;
                            // A record left with no code or phase is a record the receiver
                            // did not write; it leaves like one.
                            v.erase(std::remove_if(v.begin(), v.end(),
                                                   [](const RinexObservation& o) {
                                                       return !hasCodeOrPhase(o);
                                                   }),
                                    v.end());
                        }
                    }
                    if (touched) ++st.n_window[idx];
                    if (touched && onset) {
                        // The pre-existing plain-outage row text is kept; a scoped or
                        // re-acquiring outage appends its scope.
                        std::string detail = fmt::format("outage_begin;dropped={};dur_s={:.0f}",
                                                         touched, e.duration_s);
                        if (all_sats || !phases.empty() || actsOnReturn(e))
                            detail += fmt::format(";sats={};signals={};return_d={:.3f};lli={}",
                                                  all_sats ? "all" : e.sat, scopeText(phases),
                                                  e.delta_cycles, e.flag_lli ? 1 : 0);
                        row(e, "injected", e.duration_s, detail);
                    }
                } else if (sit != scratch.by_station.end()) {
                    // After the window: the re-acquisition.  The shift persists (the new
                    // integer); the LLI flag is raised at the first epoch back only.
                    const bool first_back = !st.release_logged[idx];
                    for (auto& o : sit->second)
                        if (in_sat(o))
                            touched += shiftReturn(o, phases, e.delta_cycles,
                                                   e.flag_lli && first_back);
                    if (first_back) st.n_outage_return_obs += touched;
                }
            } else if (e.kind == "sat_health") {
                // "exclude" reads the flag: the satellite leaves every station's record,
                // the held-out consumer's included, as the setup door removes it.
                for (auto& [sta, vec] : scratch.by_station) {
                    const std::size_t before = vec.size();
                    vec.erase(std::remove_if(vec.begin(), vec.end(),
                                             [&](const RinexObservation& o) {
                                                 return o.satellite == e.sat;
                                             }),
                              vec.end());
                    touched += static_cast<long long>(before - vec.size());
                }
                st.n_health_obs_removed += touched;
                // The flag's own ledger (fired, epochs in force, rows) is kept below with
                // the other held kind, because under "pivot" no observation moves.
                continue;
            } else if (e.kind == "slip") {
                auto sit = scratch.by_station.find(e.station);
                if (sit != scratch.by_station.end())
                    for (auto& o : sit->second) {
                        if (o.satellite != e.sat) continue;
                        if (!o.measurements.count(e.signal)) continue;
                        // RINEX phase is in cycles here; computeModels multiplies by
                        // the wavelength downstream, so one write moves both the
                        // metre-valued design row and the cycle-valued MW/GF/IF-TD feed.
                        // A step, not a ramp: the same delta every epoch from tow on.
                        o.measurements[e.signal] += e.delta_cycles;
                        if (e.flag_lli && onset)
                            o.lli_flags[e.signal] |= 0x1;   // "lost lock since last epoch"
                        ++touched;
                    }
                if (touched && onset)
                    row(e, "injected", e.delta_cycles,
                        fmt::format("slip_onset;signal={};lli={};rows={}", e.signal,
                                    e.flag_lli ? 1 : 0, touched));
            } else if (e.kind == "code_step") {
                // A code error at the station while the step holds, the phase untouched, so the
                // slip detectors see a code-only fault: step_m metres on the code observables of
                // one satellite (a gross code error on one line of sight), or of every satellite or
                // one constellation's, every code signal or one (a receiver code bias step; a clock
                // step seen by the code alone).
                const bool wide = e.sat == "all" || e.sat.size() == 1
                                  || (!e.signal.empty() && e.signal != "all");
                long long n_sats = 0;
                auto sit = scratch.by_station.find(e.station);
                if (sit != scratch.by_station.end())
                    for (auto& o : sit->second) {
                        if (!inSatScope(o, e.sat)) continue;
                        const long long n = addCodeStep(o, e.step_m, e.signal);
                        if (n) ++n_sats;
                        touched += n;
                    }
                if (touched) ++st.n_window[idx];
                if (touched && onset) {
                    // The row of one line of sight keeps its text; a wider scope appends it.
                    std::string detail = fmt::format("code_step_onset;rows={};dur_s={:.0f}", touched,
                                                     e.duration_s);
                    if (wide)
                        detail += fmt::format(";sats={};scope={};signal={}", n_sats, e.sat,
                                              e.signal.empty() ? std::string("all") : e.signal);
                    row(e, "injected", e.step_m, detail);
                }
            } else if (e.kind == "noise") {
                // A receiver noisier than its weights say: white noise on the code and the phase of
                // the station's observables in scope, drawn afresh at every epoch while it holds.
                long long n_sats = 0;
                auto sit = scratch.by_station.find(e.station);
                if (sit != scratch.by_station.end())
                    for (auto& o : sit->second) {
                        if (!inSatScope(o, e.sat)) continue;
                        const long long n = addNoise(o, e, idx, tow, st.utils.get());
                        if (n) ++n_sats;
                        touched += n;
                    }
                st.n_noise_obs += touched;
                if (touched) ++st.n_window[idx];
                if (touched && onset)
                    row(e, "injected", e.code_sigma_m,
                        fmt::format("noise_onset;rows={};sats={};scope={};signal={};code_sigma_m={:.4f};"
                                    "phase_sigma_m={:.5f};dur_s={:.0f}",
                                    touched, n_sats, e.sat, e.signal.empty() ? std::string("all") : e.signal,
                                    e.code_sigma_m, e.phase_sigma_m, e.duration_s));
            } else if (e.kind == "antenna_move") {
                // The antenna moved by d (local East, North, Up), the held coordinate still: every code observable
                // takes the range change dr to its satellite and every phase observable dr cycles of its wavelength
                // (addRangeStep), dr exact from the satellite at transmission.  Nothing moves before the displacement
                // is non-zero (a table's first row may come later than the tow).
                const std::array<double, 3> d = networkInjectAntennaDisplacement(e, tow);
                const bool moved = d[0] != 0.0 || d[1] != 0.0 || d[2] != 0.0;
                auto sit = scratch.by_station.find(e.station);
                if (moved && st.move_ready[idx] && st.sat_position && sit != scratch.by_station.end()) {
                    const auto& m = st.move_enu_to_ecef[idx];
                    const std::array<double, 3> d_ecef{ m[0] * d[0] + m[1] * d[1] + m[2] * d[2],
                                                        m[3] * d[0] + m[4] * d[1] + m[5] * d[2],
                                                        m[6] * d[0] + m[7] * d[1] + m[8] * d[2] };
                    for (auto& o : sit->second) {
                        const std::optional<std::array<double, 3>> p =
                                st.sat_position(idx, o.satellite, se_raw.time.week, tow);
                        if (!p) {
                            ++st.n_move_no_position;
                            continue;
                        }
                        const double dr = networkInjectRangeChange(*p, st.move_ref[idx], d_ecef);
                        touched += addRangeStep(o, dr, st.utils.get());
                        st.move_max_range_m = std::max(st.move_max_range_m, std::abs(dr));
                    }
                }
                st.n_move_obs += touched;
                if (touched) ++st.n_window[idx];
                if (touched && onset)
                    row(e, "injected", std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]),
                        fmt::format("antenna_move_onset;mode={};e={:.4f};n={:.4f};u={:.4f};rows={};ramp_s={:.0f};"
                                    "table_rows={};dur_s={:.0f}",
                                    e.mode, d[0], d[1], d[2], touched, e.ramp_s, e.table.size(), e.duration_s));
            } else if (e.kind == "doppler_scale") {
                // A band whose columns hold another band's measurements, as the band identity check sees it: the
                // band's Doppler times the ratio of the two frequencies, for one constellation at one station while
                // the window is open.  The code and the phase stay, so only the check can see it.
                const System sys = systemFromName(e.sat);
                auto sit = scratch.by_station.find(e.station);
                if (sit != scratch.by_station.end())
                    for (auto& o : sit->second) {
                        if (o.system != sys) continue;
                        touched += scaleDoppler(o, e.signal, e.factor);
                    }
                if (touched) ++st.n_window[idx];
                if (touched && onset)
                    row(e, "injected", e.factor,
                        fmt::format("doppler_scale_onset;signal={};rows={};dur_s={:.0f}", e.signal, touched,
                                    e.duration_s));
            } else if (e.kind == "sat_clock_step") {
                // y = L~ - (rho - c.dt^s + ...).  Adding step_m to every code
                // observable and step_m/lambda cycles to every phase observable of
                // this satellite is equivalent to adding step_m to the a-priori
                // satellite clock.
                for (auto& [sta, vec] : scratch.by_station)
                    for (auto& o : vec) {
                        if (o.satellite != e.sat) continue;
                        touched += addRangeStep(o, e.step_m, st.utils.get());
                    }
                if (touched && onset)
                    row(e, "injected", e.step_m,
                        fmt::format("clock_step_onset;rows={}", touched));
            } else {   // rx_clock_step, the exact dual of sat_clock_step
                // Same residual, other index: y = L~ - (rho + c.dt_r - c.dt^s + ...),
                // so adding step_m metres to every code observable and step_m/lambda
                // cycles to every phase observable of every satellite at one station
                // is equivalent to adding step_m to that station's receiver clock
                // c.dt_r.  A receiver clock jump is station-common and
                // non-dispersive, and it persists: the same delta is applied every
                // epoch from tow on, never as a one-epoch spike (a receiver that
                // steps its clock does not step it back).  Nothing here is
                // satellite- or band-scoped; the loader refuses a `sat` or a
                // `signal` for this kind.
                long long n_sats = 0;
                auto sit = scratch.by_station.find(e.station);
                if (sit != scratch.by_station.end())
                    for (auto& o : sit->second) {
                        const long long n = addRangeStep(o, e.step_m, st.utils.get());
                        if (n) ++n_sats;
                        touched += n;
                    }
                if (touched && onset)
                    row(e, "injected", e.step_m,
                        fmt::format("rx_clock_step_onset;sats={};rows={}", n_sats, touched));
            }

            if (touched) {
                ++st.n_applied[idx];
                if (onset) {
                    st.onset_logged[idx] = true;
                    ++st.fired_by_kind[e.kind];
                    log->warn("Network (fault inject): TOW {:.1f} event #{} {} FIRED "
                              "(sta='{}' sat='{}' sig='{}') — {} observable(s) touched.",
                              tow, idx, e.kind, e.station, e.sat, e.signal, touched);
                }
            }
        }

        // --- held kinds: a health flag and a coordinate step, onset and epochs in force --
        for (std::size_t i = 0; i < st.events.size(); ++i) {
            const auto& e = st.events[i];
            if ((e.kind != "sat_health" && e.kind != "station_step") || !held(e, tow)) continue;
            if (e.kind == "station_step" && !st.onset_logged[i]) {
                // The step lands once, at the first epoch at or after its tow; the roster
                // station keeps it until the closing edge moves it back.
                if (!st.setup) continue;
                std::vector<NetStation>& roster = st.setup->stations;
                int k = -1;
                for (std::size_t j = 0; j < roster.size(); ++j)
                    if (roster[j].name == e.station) { k = static_cast<int>(j); break; }
                if (k < 0) continue;                    // never fires: the run end fails it
                NetStation& sta = roster[static_cast<std::size_t>(k)];
                const Coordinates::Llh llh = Coordinates::ecefToLlh(sta.ecef);
                const Eigen::Vector3d d = Coordinates::enuToEcefMatrix(llh.lat_rad, llh.lon_rad)
                                          * Eigen::Vector3d(e.east_m, e.north_m, e.up_m);
                st.station_orig[i] = heldCoordinate(sta);
                moveHeldCoordinate(sta, d);
                st.station_index[i] = k;
                st.station_shift[i] = { d.x(), d.y(), d.z() };
                ++st.n_station_steps;
                row(e, "injected", d.norm(),
                    fmt::format("station_step;e={:.4f};n={:.4f};u={:.4f};dx={:.4f};dy={:.4f};"
                                "dz={:.4f};dur_s={:.0f}", e.east_m, e.north_m, e.up_m, d.x(),
                                d.y(), d.z(), e.duration_s));
            } else if (e.kind == "sat_health" && !st.onset_logged[i]) {
                row(e, "injected", e.duration_s,
                    fmt::format("health_flip;unhealthy;readers={};dur_s={:.0f}",
                                st.health_readers, e.duration_s));
            }
            ++st.n_applied[i];
            if (!st.onset_logged[i]) {
                st.onset_logged[i] = true;
                ++st.fired_by_kind[e.kind];
                log->warn("Network (fault inject): TOW {:.1f} event #{} {} FIRED "
                          "(sta='{}' sat='{}').", tow, i, e.kind, e.station, e.sat);
            }
        }

        // --- closing edges (the re-coupling edge, invariant #7) ----------------------
        // The first epoch at or after the end of an event with a positive duration (outage, health flag, code step,
        // noise, Doppler scale, antenna move, coordinate step): one "released" row each; the coordinate moves back.
        for (std::size_t i = 0; i < st.events.size(); ++i) {
            const auto& e = st.events[i];
            if (!st.onset_logged[i] || st.release_logged[i] || !ended(e, tow)) continue;
            if (e.kind == "outage") {
                std::string detail =
                        fmt::format("outage_end;epochs_dropped={}", st.n_window[i]);
                if (actsOnReturn(e))
                    detail += fmt::format(";return_d={:.3f};lli={}", e.delta_cycles,
                                          e.flag_lli ? 1 : 0);
                row(e, "released", e.duration_s, detail);
            } else if (e.kind == "sat_health") {
                row(e, "released", e.duration_s,
                    fmt::format("health_flip_end;epochs_flagged={}", st.n_applied[i]));
            } else if (e.kind == "code_step") {
                row(e, "released", e.duration_s,
                    fmt::format("code_step_end;epochs_stepped={}", st.n_window[i]));
            } else if (e.kind == "noise") {
                row(e, "released", e.duration_s,
                    fmt::format("noise_end;epochs_noised={}", st.n_window[i]));
            } else if (e.kind == "doppler_scale") {
                row(e, "released", e.duration_s,
                    fmt::format("doppler_scale_end;epochs_scaled={}", st.n_window[i]));
            } else if (e.kind == "antenna_move") {
                ++st.n_move_returns;
                row(e, "released", e.duration_s,
                    fmt::format("antenna_return;epochs_moved={}", st.n_window[i]));
            } else if (e.kind == "withhold") {
                row(e, "released", e.duration_s,
                    fmt::format("withhold_end;exit={};epochs_withheld={}", e.mode, st.n_applied[i]));
            } else if (e.kind == "station_step") {
                const int k = st.station_index[i];
                if (k >= 0 && st.setup
                    && static_cast<std::size_t>(k) < st.setup->stations.size()) {
                    restoreHeldCoordinate(st.setup->stations[static_cast<std::size_t>(k)],
                                          st.station_orig[i]);
                    ++st.n_station_returns;
                }
                row(e, "released", e.duration_s,
                    fmt::format("station_return;epochs_stepped={}", st.n_applied[i]));
            } else {
                continue;
            }
            st.release_logged[i] = true;
        }

        // --- decision-side kinds: stage a one-epoch directive ------------------------
        for (std::size_t i = 0; i < st.events.size(); ++i) {
            const auto& e = st.events[i];
            if (!isOnsetEpoch(e, tow, st.onset_logged[i])) continue;
            if (e.kind == "anchor_handover") {
                InjectAnchorDirective d;
                d.sat    = e.sat;
                d.signal = e.signal.empty() ? "all" : e.signal;
                d.cold   = (e.mode == "cold");
                st.anchor_now.push_back(std::move(d));
                // The ledger entry is closed after the election, at readback.
            } else if (e.kind == "arc_erase") {
                InjectArcErase a;
                a.station  = e.station;
                a.sat      = e.sat;
                a.mode     = e.mode.empty() ? std::string("erase") : e.mode;
                a.ev_index = i;
                // Band scope: "" / "all" => every signal (the production scope).
                if (!e.signal.empty() && e.signal != "all") {
                    std::string tok;
                    for (char c : e.signal + ";")
                        if (c == ';' || c == ',') {
                            if (!tok.empty()) a.signals.insert(tok);
                            tok.clear();
                        } else if (!std::isspace(static_cast<unsigned char>(c))) {
                            tok.push_back(c);
                        }
                }
                st.arc_erase_now.push_back(std::move(a));
                // The ledger entry is closed by the consumer.  The PASS-A drain (free_epoch) closes it only when
                // it matched an ambiguity; the T4 block (every erase mode) closes it whenever the station is in
                // the solve, also with no ambiguity of the satellite there.  An entry left open reaches the
                // never-fired hard error.
            } else if (e.kind == "fixed_cycle_plant") {
                // Re-staged at every epoch until the fixed-cycle seam closes the ledger
                // entry: it fires at the first epoch at which the ledger holds the arc.
                st.fixed_cycle_plant_now.push_back(InjectFixedCyclePlant{
                    e.station, e.sat, e.signal, std::llround(e.delta_cycles), i});
            } else if (e.kind == "ring_fix_plant") {
                // Re-staged at every epoch until the ring fix's hold epoch fires it: at the first epoch at which the
                // ring fix holds a link of the station and satellite, or (mode to_tree) such a link enters the tree.
                st.ring_fix_plant_now.push_back(InjectRingFixPlant{
                    e.station, e.sat, std::llround(e.delta_cycles), i, e.mode == "to_tree", e.mode == "chord",
                    std::llround(e.delta2_cycles)});
            } else if (e.kind == "field_misread") {
                // Re-staged at every epoch until a stop is read as a smooth field.
                st.field_misread_now.push_back(InjectFieldMisread{e.station, {e.east_m, e.north_m, e.up_m}, e.sigma_m, i});
            }
        }
        return *out;
    }

    bool networkInjectWithhold(NetworkRunContext& ctx, const std::shared_ptr<spdlog::logger>& log,
                               NetworkRunTraces& traces, const GnssTime& time, const char* exit) {
        auto& st = ctx.inject;
        if (!st.armed) return false;
        bool ends = false;
        for (std::size_t i = 0; i < st.events.size(); ++i) {
            const auto& e = st.events[i];
            if (e.kind != "withhold" || e.mode != exit) continue;
            const bool holds = e.duration_s > 0.0 ? inWindow(e, time.tow)
                                                  : isOnsetEpoch(e, time.tow, st.onset_logged[i]);
            if (!holds) continue;
            if (!ends) ++st.n_withheld_epochs;
            ends = true;
            ++st.n_applied[i];
            if (st.onset_logged[i]) continue;
            st.onset_logged[i] = true;
            ++st.fired_by_kind[e.kind];
            traces.emitEvent(time, "INJECT", e.kind.c_str(), "", "", e.duration_s, std::nullopt, "injected",
                             fmt::format("withhold;exit={};dur_s={:.0f}", e.mode, e.duration_s));
            log->warn("Network (fault inject): TOW {:.1f} event #{} withhold FIRED: the epoch ends through the exit "
                      "'{}', without a stored or emitted solution.", time.tow, i, e.mode);
        }
        return ends;
    }

    int networkInjectRunEnd(const NetworkRunContext& ctx,
                            const std::shared_ptr<spdlog::logger>& log) {
        auto& st = ctx.inject;
        if (!st.armed) return 0;

        long long n_fired = 0;
        std::vector<std::string> never;
        for (std::size_t i = 0; i < st.events.size(); ++i) {
            const auto& e = st.events[i];
            if (st.n_applied[i] > 0) { ++n_fired; continue; }
            never.push_back(fmt::format(
                "#{} {} (sta='{}' sat='{}' sig='{}') armed at tow {:.1f} never fired",
                i, e.kind, e.station, e.sat, e.signal, e.tow));
        }
        std::string by_kind;
        for (const auto& [k, n] : st.fired_by_kind)
            by_kind += fmt::format("{}{}={}", by_kind.empty() ? "" : ", ", k, n);
        if (by_kind.empty()) by_kind = "none";

        std::string by_mode;
        for (const auto& [m, n] : st.arc_erase_mode_acted)
            by_mode += fmt::format("{}{}={}", by_mode.empty() ? "" : ", ", m, n);
        if (by_mode.empty()) by_mode = "none";
        log->info("Network (fault inject): {} event(s) armed, {} fired ({}), {} never "
                  "fired.  Injected T4 erases refloated {} carried chord(s).  Study-1 "
                  "path census (mode=chords acted): {}.  Attribution: "
                  "network_events.csv tier INJECT (network.trace_events).",
                  st.events.size(), n_fired, by_kind, never.size(),
                  st.n_arc_erase_acted, by_mode);
        // The scenario kinds' two edges, printed only when one is scheduled.
        bool any_scenario = false;
        for (const auto& e : st.events)
            any_scenario = any_scenario || e.kind == "sat_health" || e.kind == "station_step"
                           || e.kind == "code_step" || e.kind == "doppler_scale" || e.kind == "noise"
                           || e.kind == "antenna_move"
                           || (e.kind == "outage"
                               && (e.sat == "all" || !e.signal.empty() || actsOnReturn(e)));
        if (any_scenario) {
            long long n_released = 0;
            for (std::size_t i = 0; i < st.events.size(); ++i)
                if (st.release_logged[i]) ++n_released;
            log->info("Network (fault inject): scenario edges: {} closing edge(s) released; "
                      "outages dropped {} signal observable(s) and {} whole-station record(s), "
                      "{} phase observable(s) shifted or flagged at the return; health flips "
                      "read by '{}' ({} span(s) written into the series, {} observation(s) "
                      "removed under exclude); {} coordinate step(s) applied, {} moved back.",
                      n_released, st.n_outage_signal_obs, st.n_outage_station_recs,
                      st.n_outage_return_obs, st.health_readers, st.n_health_spans,
                      st.n_health_obs_removed, st.n_station_steps, st.n_station_returns);
        }
        bool any_noise = false;
        for (const auto& e : st.events) any_noise = any_noise || e.kind == "noise";
        if (any_noise)
            log->info("Network (fault inject): noise: {} observable(s) moved by a draw over the run.",
                      st.n_noise_obs);
        bool any_move = false;
        for (const auto& e : st.events) any_move = any_move || e.kind == "antenna_move";
        if (any_move)
            log->info("Network (fault inject): antenna moves: {} observable(s) moved over the run, the largest "
                      "range change {:.4f} m; {} record(s) of a moved station without a satellite position left "
                      "unshifted; {} antenna(s) put back.",
                      st.n_move_obs, st.move_max_range_m, st.n_move_no_position, st.n_move_returns);

        if (st.n_withheld_epochs > 0)
            log->info("Network (fault inject): withheld epochs: {} epoch(s) ended by a planted withhold.",
                      st.n_withheld_epochs);

        if (!never.empty()) {
            // Same rule as the simulator's scripted schedule: a leg whose event did
            // not fire would otherwise be graded as a null and reported as "the
            // event had no effect".
            for (const auto& s : never)
                log->error("Network (fault inject): FAIL — {}.  Check the station/sat "
                           "names against the roster, the signal against the RINEX "
                           "obs codes, and the tow against this leg's epoch window.",
                           s);
            return 1;
        }
        return 0;
    }

    // ---- Run-end reports (generated by scripts/nom_td_cut.py) ----

    // Run-end report: the event harness (fault injection).
    int networkInjectRunEnd(const NetworkRunEndView& v) {
        const NetworkRunContext& ctx = v.ctx;
        const std::shared_ptr<spdlog::logger>& log = v.log;

        // Event harness run-end (network/carry/Inject.cpp): the clause, and the hard error
        // for every event that never fired.  Read before the zero-emit guard so an armed but
        // silent event is reported even on a run that also produced nothing.
        const int inject_rc = networkInjectRunEnd(ctx, log);
        return inject_rc;
    }

    // ---- End of the run-end reports ----

} // namespace GnssProcessor
