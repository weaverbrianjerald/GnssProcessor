/**
 * @file test_ssr_orbit_clock_parts.cpp
 * @brief SsrCorrectionStore::getOrbitClock returns what it returned when it copied the whole satellite record.
 *
 * getOrbitClock now copies, under the store's lock, only the four parts of a satellite's record it reads (orbit,
 * clock, combined, high-rate clock) where it copied the whole record (with the code and phase biases and their
 * maps).  The reference below is its body at 39d3899 and the file-local helpers it calls, carried verbatim
 * (generated from the source text by gates/optimization/p21_checks/ssr_test_gen.py); only the copy of the store's
 * record is replaced by a reference to the test's mirror of that record.  The store keeps each pushed record as
 * given (pushX assigns the record to its slot), so the mirror, filled by the same pushes, is the store's record.
 *
 * Bed: a fixed-seed sequence of pushes of every record kind (orbit, clock, combined, high-rate clock, code bias,
 * phase bias, URA, slant ionosphere) over 18 satellites with fresh, stale, future and unset times, matching and
 * non-matching IOD-SSR, update intervals and needs_orbit_correction; after every round each satellite (and one
 * absent) is queried at several times and age limits.  Every field of the result is compared, doubles through
 * their bits.
 *
 * Suite: SsrOrbitClockParts.
 */

#include <gtest/gtest.h>

#include "math/TimeUtils.hpp"
#include "products/SsrCorrectionStore.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace GnssProcessor;

namespace {

namespace ref {

// ---- carried verbatim from src/core/products/SsrCorrectionStore.cpp at 39d3899 ----
double secondsBetween(const GnssTime& q, const GnssTime& r) {
    return TimeUtils::continuousGpsSeconds(q) - TimeUtils::continuousGpsSeconds(r);
}

bool freshEnough(const GnssTime& record, const GnssTime& query, double max_age_s) {
    if (record.week == 0 && record.tow == 0.0) return false; // never set
    if (query.week == 0 && query.tow == 0.0)   return true;  // caller doesn't know time; trust the record
    const double age = secondsBetween(query, record);
    // Symmetric tolerance.  A slightly negative age (record stamped just after
    // the query: sub-second clock drift, frame jitter) is accepted.  A record more
    // than max_age_s in the future of the query is not a correction for this
    // observation: it is the desync between live corrections and lagging
    // observations (observations 1.5 h behind fresh SSR give age ≈ −5400 s).
    // Applying it would extrapolate the SSR clock polynomial (c1·dt + c2·dt²)
    // backward over that gap and yield an invalid clock on every satellite.  It
    // is rejected, so the satellite falls back to its broadcast clock, which is
    // consistent with the observation time.
    if (age < -max_age_s) return false;  // record far in the future of the query: reject
    if (age < 0.0) return true;          // slightly negative (drift, jitter): accept
    return age <= max_age_s;
}

// The clock message that a merged correction's clock part came from (a clock or a
// combined record), as a high-rate clock names it: SSR epoch, update interval and
// IOD-SSR.
struct ClockMessage {
    GnssTime epoch_time;
    double   update_interval_s;
    int      iod_ssr;
};

// A high-rate clock refines one clock message: the one with the same IOD-SSR whose
// update interval contains the high-rate epoch (IGS SSR Format v1.00 sec. 4 and
// 4.2).  A delta from an earlier interval refines a polynomial that a newer clock
// message has replaced; a delta from a later one refines a clock message not yet
// received.  Neither is added.  A clock that declares no interval is taken as a 1 s
// one.
bool highRateRefinesClock(const SsrHighRateClock& hr, const ClockMessage& clock) {
    if (hr.iod_ssr != clock.iod_ssr) return false;
    const double since_clock_epoch = secondsBetween(hr.epoch_time, clock.epoch_time);
    const double interval_s        = std::max(clock.update_interval_s, 1.0);
    return since_clock_epoch >= 0.0 && since_clock_epoch < interval_s;
}

// A separate clock record applies only when the orbit it was computed against is
// applied with it.  An RTCM or IGS-SSR clock (needs_orbit_correction) belongs to the
// orbit correction of the same IOD-SSR (IGS SSR Format v1.00 sec. 4); a stream that
// sends the two in separate messages (CAS) can deliver the clock before the orbit,
// after an outage or at start-up, and that clock on the uncorrected broadcast orbit
// leaves the orbit correction out of the range.  A clock defined against the orbit
// the user already holds (the network producer's records) applies on its own.
bool clockHasItsOrbit(const SsrClockCorrection& clock, bool orbit_applied,
                      int applied_orbit_iod_ssr) {
    if (!clock.needs_orbit_correction) return true;
    return orbit_applied && applied_orbit_iod_ssr == clock.iod_ssr;
}

// A code- or phase-bias record is coverage only when it holds at least one bias and
// is fresh.  A stream can send bias messages whose satellite blocks carry no bias
// (BKG and GFZ phase biases, 2026-11-03), and a record that stops being refreshed
// stays in the store; on presence alone both read as full coverage.

// ---- end of the carried helpers ----

/// The test's mirror of the store's private per-satellite record: every part a push can set.
struct MirrorRecord {
    std::optional<SsrOrbitCorrection>    orbit;
    std::optional<SsrClockCorrection>    clock;
    std::optional<SsrCombinedCorrection> combined;
    std::optional<SsrUra>                ura;
    std::optional<SsrSlantIono>          slant_iono;
    std::optional<SsrHighRateClock>      hrclock;
    std::optional<SsrCodeBias>           code_bias;
    std::optional<SsrPhaseBias>          phase_bias;
};

using OrbitClockCorrection = SsrCorrectionStore::OrbitClockCorrection;

/// getOrbitClock at 39d3899 on the mirror record (the caller handles an absent satellite, as the old body did by
/// returning nullopt before the copy).
std::optional<OrbitClockCorrection> getOrbitClock(const MirrorRecord& rec, const GnssTime& query_time,
                                                  double max_age_s) {
    const MirrorRecord& rec_copy = rec;
    // ---- carried verbatim from getOrbitClock at 39d3899, after its copy of the record ----

    OrbitClockCorrection out;
    std::optional<ClockMessage> clock_message;   // the message the clock part came from

    // Combined record (RTCM 1060/1066/...) wins over separate orbit + clock
    // because it guarantees IOD coherence within one message.
    if (rec_copy.combined && freshEnough(rec_copy.combined->received_time, query_time, max_age_s)) {
        // Orbit and clock share one reference time in a combined message: the SSR
        // epoch plus half the update interval (ssrReferenceTime), not received_time.
        // The clock polynomial and RAC rates are defined relative to it, so
        // applyClockToBias / applyOrbitToPosition propagate over the true age.
        const GnssTime t0 = ssrReferenceTime(rec_copy.combined->epoch_time,
                                             rec_copy.combined->update_interval_s);
        out.delta_rac     = rec_copy.combined->delta_rac;
        out.delta_rac_dot = rec_copy.combined->delta_rac_dot;
        out.c0            = rec_copy.combined->c0;
        out.c1            = rec_copy.combined->c1;
        out.c2            = rec_copy.combined->c2;
        out.iode             = rec_copy.combined->iode;
        // A combined message guarantees IOD coherence, so the clock shares the
        // orbit IOD, and the orbit echo is the record's own IOD-SSR and reference
        // time (the consumer's echo check then agrees by construction).
        // (RTF-2)
        out.clock_iode       = rec_copy.combined->iode;
        out.orbit_iod_ssr    = rec_copy.combined->iod_ssr;
        out.orbit_epoch      = t0;
        // Identity of the applied orbit.  For a combined record it equals the echo
        // above by construction (in-message coherence), so the consumer echo check
        // returns Match without a second lookup.
        out.applied_orbit_iod_ssr = rec_copy.combined->iod_ssr;
        out.epoch_time       = t0;
        out.orbit_epoch_time = t0;
        out.has_orbit        = true;
        out.has_clock        = true;
        out.orbit_reference_point = rec_copy.combined->reference_point;  // RTB-5(b)
        clock_message = ClockMessage{rec_copy.combined->epoch_time,
                                     rec_copy.combined->update_interval_s,
                                     rec_copy.combined->iod_ssr};
    } else {
        if (rec_copy.orbit && freshEnough(rec_copy.orbit->received_time, query_time, max_age_s)) {
            out.delta_rac        = rec_copy.orbit->delta_rac;
            out.delta_rac_dot    = rec_copy.orbit->delta_rac_dot;
            out.iode             = rec_copy.orbit->iode;
            out.orbit_epoch_time = ssrReferenceTime(rec_copy.orbit->epoch_time,      // orbit dt base
                                                    rec_copy.orbit->update_interval_s);
            out.applied_orbit_iod_ssr = rec_copy.orbit->iod_ssr; // applied-orbit identity for the echo check
            out.has_orbit        = true;
            out.orbit_reference_point = rec_copy.orbit->reference_point;  // RTB-5(b)
        }
        // A clock waiting for its orbit (clockHasItsOrbit) is not applied: the
        // satellite then has an orbit part or nothing, and stays broadcast-grade
        // until the orbit of the clock's IOD-SSR arrives.
        if (rec_copy.clock && freshEnough(rec_copy.clock->received_time, query_time, max_age_s)
            && clockHasItsOrbit(*rec_copy.clock, out.has_orbit, out.applied_orbit_iod_ssr)) {
            out.c0         = rec_copy.clock->c0;
            out.c1         = rec_copy.clock->c1;
            out.c2         = rec_copy.clock->c2;
            // Separate orbit and clock subtypes (the IGS-SSR norm) can carry
            // different epochs and update intervals.  The clock polynomial uses the
            // clock message's own reference time (its dt enters through c1 and c2),
            // independent of any orbit record's.
            out.epoch_time = ssrReferenceTime(rec_copy.clock->epoch_time,
                                              rec_copy.clock->update_interval_s);
            out.has_clock  = true;
            clock_message  = ClockMessage{rec_copy.clock->epoch_time,
                                          rec_copy.clock->update_interval_s,
                                          rec_copy.clock->iod_ssr};
            // out.iode (the orbit anchor) stays as the orbit branch set it, or at
            // the -1 "unknown" default for a standalone clock: network and IGS-SSR
            // clock streams carry no orbit IODE (RT0-1).
            //
            // The clock gate keys on a separate clock_iode (RTF-2).  A
            // standard SSR clock (iode == -1 on the wire) is referenced to the same
            // broadcast baseline as its paired orbit, so it inherits out.iode.  This
            // keeps the behaviour of the earlier single gate on out.iode: a standard
            // orbit+clock pair stays gated on the orbit IODE, and a standalone
            // network clock stays permissive (-1).  The brdc_rts producer stamps
            // clock->iode >= 0 (its own C0 baseline), which takes precedence, so the
            // consumer gates that clock on the producer's baseline rather than the
            // orbit's.  The orbit coherence echo travels on the clock record.
            out.clock_iode    = (rec_copy.clock->iode >= 0) ? rec_copy.clock->iode : out.iode;
            out.orbit_iod_ssr = rec_copy.clock->orbit_iod_ssr;
            out.orbit_epoch   = rec_copy.clock->orbit_epoch;
            // Per-satellite combined code-correction σ and code/phase correlation
            // from the network-produced clock record (M4, contract v2).  Both are 0
            // for decoded clocks and when emit_combined_sigma is off.  A satellite on
            // a combined message never carries them, because the network producer
            // pushes separate clock records.
            out.combined_code_sigma_m = rec_copy.clock->combined_code_sigma_m;
            out.code_phase_corr       = rec_copy.clock->code_phase_corr;
        }
    }

    // High-rate clock is additive on top of the polynomial of the clock message it
    // refines, and only that one (highRateRefinesClock).  Without a clock part there
    // is nothing for it to refine.
    if (clock_message && rec_copy.hrclock
        && freshEnough(rec_copy.hrclock->received_time, query_time, max_age_s)
        && highRateRefinesClock(*rec_copy.hrclock, *clock_message)) {
        out.hr_clock = rec_copy.hrclock->dc;
    }

    if (!out.has_orbit && !out.has_clock) return std::nullopt;
    return out;
}
// ---- end of the carried body ----

}  // namespace ref

std::uint64_t bitsOf(double x) {
    std::uint64_t b = 0;
    std::memcpy(&b, &x, sizeof b);
    return b;
}

void expectSameTime(const GnssTime& a, const GnssTime& b, const std::string& what) {
    EXPECT_EQ(a.week, b.week) << what;
    EXPECT_EQ(bitsOf(a.tow), bitsOf(b.tow)) << what;
}

void expectSameVector(const Eigen::Vector3d& a, const Eigen::Vector3d& b, const std::string& what) {
    for (int k = 0; k < 3; ++k) EXPECT_EQ(bitsOf(a[k]), bitsOf(b[k])) << what << " [" << k << "]";
}

void expectSame(const std::optional<ref::OrbitClockCorrection>& got,
                const std::optional<ref::OrbitClockCorrection>& want, const std::string& what) {
    ASSERT_EQ(got.has_value(), want.has_value()) << what;
    if (!got) return;
    const auto& g = *got;
    const auto& w = *want;
    expectSameVector(g.delta_rac, w.delta_rac, what + " delta_rac");
    expectSameVector(g.delta_rac_dot, w.delta_rac_dot, what + " delta_rac_dot");
    EXPECT_EQ(bitsOf(g.c0), bitsOf(w.c0)) << what;
    EXPECT_EQ(bitsOf(g.c1), bitsOf(w.c1)) << what;
    EXPECT_EQ(bitsOf(g.c2), bitsOf(w.c2)) << what;
    EXPECT_EQ(bitsOf(g.hr_clock), bitsOf(w.hr_clock)) << what;
    expectSameTime(g.epoch_time, w.epoch_time, what + " epoch_time");
    expectSameTime(g.orbit_epoch_time, w.orbit_epoch_time, what + " orbit_epoch_time");
    EXPECT_EQ(g.iode, w.iode) << what;
    EXPECT_EQ(g.clock_iode, w.clock_iode) << what;
    EXPECT_EQ(g.orbit_iod_ssr, w.orbit_iod_ssr) << what;
    expectSameTime(g.orbit_epoch, w.orbit_epoch, what + " orbit_epoch");
    EXPECT_EQ(g.applied_orbit_iod_ssr, w.applied_orbit_iod_ssr) << what;
    EXPECT_EQ(g.has_orbit, w.has_orbit) << what;
    EXPECT_EQ(g.has_clock, w.has_clock) << what;
    EXPECT_EQ(bitsOf(g.combined_code_sigma_m), bitsOf(w.combined_code_sigma_m)) << what;
    EXPECT_EQ(bitsOf(g.code_phase_corr), bitsOf(w.code_phase_corr)) << what;
    EXPECT_EQ(static_cast<int>(g.orbit_reference_point), static_cast<int>(w.orbit_reference_point)) << what;
}

constexpr int kWeek = 2420;

/// A time near the base: unset (0, 0) one time in eight, else base + offset (offset up to two minutes either way).
GnssTime timeNear(std::mt19937& rng, double base_tow) {
    std::uniform_int_distribution<int> pick(0, 7);
    if (pick(rng) == 0) return GnssTime{ 0, 0.0 };
    std::uniform_int_distribution<int> offset(-240, 240);
    return GnssTime{ kWeek, base_tow + 0.5 * offset(rng) };
}

}  // namespace

TEST(SsrOrbitClockParts, EveryResultEqualsTheBodyThatCopiedTheWholeRecord) {
    std::mt19937 rng(20261206u);
    std::uniform_int_distribution<int> coin(0, 1), iod(0, 3), interval_index(0, 6), kind(0, 7), iode(-1, 3);
    std::uniform_real_distribution<double> value(-5.0, 5.0);
    const double kIntervals[7] = { 0.0, 1.0, 5.0, 10.0, 30.0, 60.0, 300.0 };

    std::vector<std::string> sats;
    for (int i = 1; i <= 12; ++i) sats.push_back((i < 10 ? "G0" : "G") + std::to_string(i));
    for (int i = 1; i <= 6; ++i) sats.push_back("E0" + std::to_string(i));

    SsrCorrectionStore store;
    std::map<std::string, ref::MirrorRecord> mirror;
    SsrHeader header;
    int compared = 0, present = 0;
    double base_tow = 345600.0;

    for (int round = 0; round < 60; ++round, base_tow += 30.0) {
        for (int push = 0; push < 40; ++push) {
            const std::string& sat = sats[static_cast<std::size_t>(rng() % sats.size())];
            ref::MirrorRecord& m = mirror[sat];
            switch (kind(rng)) {
            case 0: {
                SsrOrbitCorrection r;
                r.sat = sat; r.iode = iode(rng);
                r.delta_rac = Eigen::Vector3d(value(rng), value(rng), value(rng));
                r.delta_rac_dot = Eigen::Vector3d(value(rng), value(rng), value(rng)) * 1e-3;
                r.received_time = timeNear(rng, base_tow); r.epoch_time = timeNear(rng, base_tow);
                r.update_interval_s = kIntervals[interval_index(rng)]; r.iod_ssr = iod(rng);
                r.reference_point = coin(rng) ? SsrReferencePoint::CoM : SsrReferencePoint::APC;
                store.pushOrbit(r, header); m.orbit = r;
                break;
            }
            case 1: {
                SsrClockCorrection r;
                r.sat = sat; r.c0 = value(rng); r.c1 = value(rng) * 1e-3; r.c2 = value(rng) * 1e-6;
                r.received_time = timeNear(rng, base_tow); r.epoch_time = timeNear(rng, base_tow);
                r.update_interval_s = kIntervals[interval_index(rng)]; r.iod_ssr = iod(rng);
                r.needs_orbit_correction = coin(rng) != 0; r.disc_counter = iod(rng); r.iode = iode(rng);
                r.orbit_iod_ssr = iode(rng); r.orbit_epoch = timeNear(rng, base_tow);
                r.combined_code_sigma_m = value(rng); r.code_phase_corr = value(rng) * 0.1;
                store.pushClock(r, header); m.clock = r;
                break;
            }
            case 2: {
                SsrCombinedCorrection r;
                r.sat = sat; r.iode = iode(rng);
                r.delta_rac = Eigen::Vector3d(value(rng), value(rng), value(rng));
                r.delta_rac_dot = Eigen::Vector3d(value(rng), value(rng), value(rng)) * 1e-3;
                r.c0 = value(rng); r.c1 = value(rng) * 1e-3; r.c2 = value(rng) * 1e-6;
                r.received_time = timeNear(rng, base_tow); r.epoch_time = timeNear(rng, base_tow);
                r.update_interval_s = kIntervals[interval_index(rng)]; r.iod_ssr = iod(rng);
                r.reference_point = coin(rng) ? SsrReferencePoint::CoM : SsrReferencePoint::APC;
                store.pushCombined(r, header); m.combined = r;
                break;
            }
            case 3: {
                SsrHighRateClock r;
                r.sat = sat; r.dc = value(rng) * 0.01;
                r.received_time = timeNear(rng, base_tow); r.epoch_time = timeNear(rng, base_tow);
                r.update_interval_s = kIntervals[interval_index(rng)]; r.iod_ssr = iod(rng);
                store.pushHighRateClock(r, header); m.hrclock = r;
                break;
            }
            case 4: {
                SsrCodeBias r;
                r.sat = sat; r.bias_per_signal = { { "C1C", value(rng) }, { "C2W", value(rng) } };
                r.received_time = timeNear(rng, base_tow); r.iod_ssr = iod(rng);
                store.pushCodeBias(r, header); m.code_bias = r;
                break;
            }
            case 5: {
                SsrPhaseBias r;
                r.sat = sat;
                r.bias_per_signal["L1C"].bias_m = value(rng);
                r.bias_per_signal["L2W"].bias_m = value(rng);
                r.received_time = timeNear(rng, base_tow); r.iod_ssr = iod(rng);
                store.pushPhaseBias(r, header); m.phase_bias = r;
                break;
            }
            case 6: {
                SsrUra r;
                r.sat = sat; r.ura_m = std::abs(value(rng)); r.received_time = timeNear(rng, base_tow);
                store.pushUra(r, header); m.ura = r;
                break;
            }
            default: {
                SsrSlantIono r;
                r.sat = sat; r.iono_m = value(rng); r.received_time = timeNear(rng, base_tow);
                store.pushSlantIono(r); m.slant_iono = r;
                break;
            }
            }
        }
        std::vector<std::string> queried = sats;
        queried.push_back("G32");   // never pushed
        for (const auto& sat : queried) {
            for (const double max_age : { 5.0, 60.0, 600.0 }) {
                for (int q = 0; q < 3; ++q) {
                    const GnssTime t = timeNear(rng, base_tow);
                    const auto got = store.getOrbitClock(sat, t, max_age);
                    const auto it = mirror.find(sat);
                    const std::optional<ref::OrbitClockCorrection> want =
                        it == mirror.end() ? std::nullopt : ref::getOrbitClock(it->second, t, max_age);
                    expectSame(got, want, sat + " round " + std::to_string(round));
                    ++compared;
                    if (want) ++present;
                }
            }
        }
    }
    EXPECT_EQ(compared, 60 * 19 * 9);
    EXPECT_GT(present, compared / 10) << "too few queries returned a correction to exercise the body";
}
