/**
 * @file StationCoordinates.cpp
 * @brief The coordinates of a station from its SIF record: the coordinate function at an epoch, the
 *        roster's coordinate and the reduction to the antenna reference point (declared in
 *        products/StationInfoFile.hpp).
 *
 * The registry that reads the files and finds a record is in StationInfoFile.cpp.
 */

#include "products/StationInfoFile.hpp"
#include "products/TextTrim.hpp"
#include "math/Coordinates.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace GnssProcessor {

namespace {

    /// Pick the first non-flagged OCCUPATION record covering @p year
    /// (start <= year < end); otherwise the non-flagged record whose window
    /// midpoint is nearest @p year (an open END is capped at 9000 for the
    /// midpoint).  Returns nullptr when every record is flagged DO_NOT_USE.
    const SifOccupation* selectOccupation(const StationInfo& s, double year) {
        const SifOccupation* best = nullptr;
        double best_dist = 1e30;
        for (const auto& o : s.occupations) {
            if (o.do_not_use) continue;
            if (year >= o.start_year && year < o.end_year) return &o;  // exact window
            const double mid = 0.5 * (o.start_year + std::min(o.end_year, 9000.0));
            const double dist = std::abs(year - mid);
            if (dist < best_dist) { best_dist = dist; best = &o; }
        }
        return best;
    }

    /// True iff some window of @p wins other than the first, in start order,
    /// starts inside [lo, hi] (inclusive) and @p differs from the window before
    /// it.  Windows sharing a start keep their file order (stable sort).
    template <class Window, class Differs>
    bool equipmentChangeInGap(const std::vector<Window>& wins, double lo, double hi,
                              Differs differs) {
        std::vector<const Window*> by_start;
        by_start.reserve(wins.size());
        for (const auto& w : wins) by_start.push_back(&w);
        std::stable_sort(by_start.begin(), by_start.end(),
                         [](const Window* a, const Window* b) { return a->start_year < b->start_year; });
        for (std::size_t i = 1; i < by_start.size(); ++i) {
            const double st = by_start[i]->start_year;
            if (st < lo || st > hi) continue;
            if (differs(*by_start[i - 1], *by_start[i])) return true;
        }
        return false;
    }

    /// The periodic block that supplies the seasonal term at one epoch, and the
    /// selection case that chose it.  @c block is null (and @c reach
    /// NotEvaluated) when the station has no periodic block.
    struct PeriodicChoice {
        const SifPeriodicBlock* block{ nullptr };
        SifPeriodicReach reach{ SifPeriodicReach::NotEvaluated };
    };

    /// Choose the periodic block for @p year, following NGS M-PAGES v1.2
    /// (PeriodicMotion::computeDisplacement).  The blocks are taken in start
    /// order (file order for equal starts; the file order itself is not
    /// chronological for every station).  The first block whose window covers
    /// the year (start <= year < end) wins, so overlapping windows are not
    /// summed.  With none covering: before the first window the first block,
    /// at or after the end of the last window the last block, and inside a gap
    /// the last block, in start order, that ended at or before the year.
    PeriodicChoice selectPeriodicBlock(const StationInfo& s, double year) {
        PeriodicChoice out;
        if (s.periodic.empty()) return out;

        std::vector<const SifPeriodicBlock*> by_start;
        by_start.reserve(s.periodic.size());
        for (const auto& b : s.periodic) by_start.push_back(&b);
        std::stable_sort(by_start.begin(), by_start.end(),
                         [](const SifPeriodicBlock* a, const SifPeriodicBlock* b) {
                             return a->start_year < b->start_year;
                         });

        const SifPeriodicBlock* last_ended = nullptr;  // last block, in start order, with end <= year
        for (const SifPeriodicBlock* b : by_start) {
            if (year >= b->start_year && year < b->end_year) {
                out.block = b;
                out.reach = SifPeriodicReach::Covered;
                return out;
            }
            if (b->end_year <= year) last_ended = b;
        }

        if (year < by_start.front()->start_year) {
            out.block = by_start.front();
            out.reach = SifPeriodicReach::BeforeFirst;
        } else if (year >= by_start.back()->end_year) {
            out.block = by_start.back();
            out.reach = SifPeriodicReach::AfterLast;
        } else {
            // Past the first start and covered by nothing: the first block has
            // ended, so last_ended is set.
            out.block = last_ended;
            out.reach = SifPeriodicReach::InGap;
        }
        return out;
    }

    /// Post-seismic displacement (E, N, U) [m] accumulated by @p year: the sum
    /// over the station's earthquakes of the log/exp relaxation since each event,
    /// d = sum A_log*log(1 + dT/T_log) + sum A_exp*(1 - exp(-dT/T_exp)) with
    /// dT = year - event.  An event at or after @p year contributes nothing.
    Eigen::Vector3d accumulatedPostSeismicEnu(const StationInfo& s, double year) {
        const auto evalComp = [](const SifPsdComponent& comp, double dT) {
            double d = 0.0;
            const std::size_t nlog = std::min(comp.alog.size(), comp.tlog.size());
            for (std::size_t i = 0; i < nlog; ++i)
                if (comp.tlog[i] > 0.0) d += comp.alog[i] * std::log(1.0 + dT / comp.tlog[i]);
            const std::size_t nexp = std::min(comp.aexp.size(), comp.texp.size());
            for (std::size_t i = 0; i < nexp; ++i)
                if (comp.texp[i] > 0.0) d += comp.aexp[i] * (1.0 - std::exp(-dT / comp.texp[i]));
            return d;
        };
        Eigen::Vector3d enu = Eigen::Vector3d::Zero();  // (E, N, U)
        for (const auto& pb : s.psd) {
            const double dT = year - pb.event_year;
            if (dT <= 0.0) continue;  // event has not happened yet at this epoch
            enu.x() += evalComp(pb.east, dT);
            enu.y() += evalComp(pb.north, dT);
            enu.z() += evalComp(pb.up, dT);
        }
        return enu;
    }

} // namespace

std::string describePeriodicExtrapolation(const SifPeriodicEvaluation& p) {
    if (!p.extrapolated()) return {};
    const double yrs = std::abs(p.extrapolation_years);
    switch (p.reach) {
    case SifPeriodicReach::BeforeFirst:
        return fmt::format("epoch is {:.3f} yr before the first periodic block [{:.4f}, {:.4f}); "
                           "that block's seasonal term is applied",
                           yrs, p.block_start_year, p.block_end_year);
    case SifPeriodicReach::AfterLast:
        return fmt::format("epoch is {:.3f} yr after the last periodic block [{:.4f}, {:.4f}); "
                           "that block's seasonal term is applied",
                           yrs, p.block_start_year, p.block_end_year);
    case SifPeriodicReach::InGap:
        return fmt::format("epoch is {:.3f} yr after the periodic block [{:.4f}, {:.4f}) and "
                           "before the next one; the earlier block's seasonal term is applied",
                           yrs, p.block_start_year, p.block_end_year);
    default:
        return {};
    }
}

ResolvedStationCoord resolveStationCoordinate(const StationInfo& s,
                                              double decimal_year,
                                              bool with_periodic,
                                              bool with_psd) {
    ResolvedStationCoord out;
    const SifOccupation* occ = selectOccupation(s, decimal_year);
    if (occ == nullptr) return out;  // no usable solution; caller falls back

    // Extrapolation diagnostics (no effect on the coordinate).  selectOccupation
    // returns a covering window whenever one exists, so the selected record not
    // covering the epoch means none does.
    out.segment_start_year = occ->start_year;
    out.segment_end_year   = occ->end_year;
    if (decimal_year < occ->start_year || decimal_year >= occ->end_year) {
        out.extrapolated = true;
        double gap_lo = 0.0, gap_hi = 0.0;
        if (decimal_year >= occ->end_year) {
            out.extrapolation_years = decimal_year - occ->end_year;
            gap_lo = occ->end_year - SIF_GAP_CHANGE_TOLERANCE_YR;
            gap_hi = decimal_year;
        } else {
            out.extrapolation_years = decimal_year - occ->start_year;  // negative
            gap_lo = decimal_year;
            gap_hi = occ->start_year + SIF_GAP_CHANGE_TOLERANCE_YR;
        }
        // Antenna: model + radome (whole TYPE) or serial; a same-equipment
        // re-log does not count.  Receiver: TYPE only; firmware-only and
        // serial-only updates do not count.
        out.antenna_change_in_gap = equipmentChangeInGap(
            s.antennas, gap_lo, gap_hi,
            [](const SifAntennaWindow& prev, const SifAntennaWindow& cur) {
                return trimCopy(prev.type) != trimCopy(cur.type)
                    || trimCopy(prev.serial) != trimCopy(cur.serial);
            });
        out.receiver_change_in_gap = equipmentChangeInGap(
            s.receivers, gap_lo, gap_hi,
            [](const SifReceiverWindow& prev, const SifReceiverWindow& cur) {
                return trimCopy(prev.type) != trimCopy(cur.type);
            });
    }

    // Linear term: reference coordinate + velocity * (t - t_ref), with t_ref the
    // occupation's own reference epoch (the METADATA epoch only when the record
    // has none; see the loader).
    const double dt = decimal_year - occ->reference_epoch_year;
    out.ecef = occ->coordinates + occ->velocity * dt;

    // Periodic (seasonal) term: one block, chosen by the epoch (the covering
    // block, else the nearest by the M-PAGES rule; see selectPeriodicBlock), so
    // the term does not vanish where the linear term goes on.
    // d = A_cos*cos(w*dT) + A_sin*sin(w*dT), w = 2*pi/period,
    // dT = (t - block ref epoch) in years (NGS / M-PAGES convention).
    if (with_periodic) {
        const PeriodicChoice pc = selectPeriodicBlock(s, decimal_year);
        if (pc.block != nullptr) {
            const SifPeriodicBlock& b = *pc.block;
            out.periodic.reach            = pc.reach;
            out.periodic.block_start_year = b.start_year;
            out.periodic.block_end_year   = b.end_year;
            if (pc.reach == SifPeriodicReach::BeforeFirst)
                out.periodic.extrapolation_years = decimal_year - b.start_year;  // negative
            else if (pc.reach == SifPeriodicReach::AfterLast || pc.reach == SifPeriodicReach::InGap)
                out.periodic.extrapolation_years = decimal_year - b.end_year;

            const double dT = decimal_year - b.reference_epoch_year;
            for (const auto& f : b.freqs) {
                if (f.period_yr == 0.0) continue;
                const double w = 2.0 * 3.14159265358979323846 / f.period_yr;
                const double c = std::cos(w * dT), sn = std::sin(w * dT);
                out.ecef.x() += f.x_cos * c + f.x_sin * sn;
                out.ecef.y() += f.y_cos * c + f.y_sin * sn;
                out.ecef.z() += f.z_cos * c + f.z_sin * sn;
            }
        }
    }

    // Post-seismic deformation: the change of the log/exp relaxation since the
    // occupation's reference epoch, per ENU component.  The reference coordinate
    // is the model position at t_ref with the displacement accumulated by then
    // already in it (it differs from the secular position of the ITRF2020 SSC by
    // psd(t_ref)), so psd(t) alone would count that displacement twice.  The term
    // is zero at t_ref, negative back in time, and an event after t_ref enters in
    // full.
    if (with_psd && !s.psd.empty()) {
        const Eigen::Vector3d enu =
            accumulatedPostSeismicEnu(s, decimal_year)
            - accumulatedPostSeismicEnu(s, occ->reference_epoch_year);
        if (enu.squaredNorm() > 0.0) {
            const Coordinates::Llh llh = Coordinates::ecefToLlh(out.ecef);
            out.ecef += Coordinates::enuToEcef(enu, llh);
        }
    }

    // Propagate the position covariance to the epoch over the same dt as the
    // linear term (the covariance is referred to the occupation's own epoch):
    // with A = [I3 | dt*I3],
    // Cov3(t) = Cxx + dt*(Cxv + Cxv^T) + dt^2*Cvv.  (The periodic/PSD sigma
    // contributions are sub-mm and intentionally omitted from the datum prior.)
    if (occ->has_covariance) {
        const Eigen::Matrix3d Cxx = occ->covariance.topLeftCorner<3, 3>();
        const Eigen::Matrix3d Cxv = occ->covariance.topRightCorner<3, 3>();
        const Eigen::Matrix3d Cvv = occ->covariance.bottomRightCorner<3, 3>();
        out.covariance = Cxx + dt * (Cxv + Cxv.transpose()) + (dt * dt) * Cvv;
        out.has_covariance = true;
    }

    out.valid = true;
    return out;
}

std::optional<SifRosterCoordinate> resolveRosterCoordinate(const StationInfoFile& registry,
                                                           const std::string& station_name,
                                                           double decimal_year) {
    // A roster station without position_ecef has no position to confirm a
    // prefix candidate with: find() then accepts an exact ID, a DOMES number or
    // a bare 4-char code, and rejects (and logs) a longer prefix-only name.
    const StationInfo* s = registry.find(station_name);
    if (s == nullptr) return std::nullopt;
    // Full SIF coordinate function at the run date (see resolveStationCoordinate):
    //   x(t) = x_ref + v * (t - t_ref) + periodic(t)
    //          + [post-seismic(t) - post-seismic(t_ref)]
    // with x_ref/v the occupation solution at that occupation's own reference
    // epoch (typically ITRF2020 at 2020.0), so the returned ECEF is the
    // survey-grade coordinate propagated to decimal_year, as a fixed-coordinate
    // network roster requires.
    const ResolvedStationCoord rc = resolveStationCoordinate(*s, decimal_year,
                                                             /*with_periodic=*/true,
                                                             /*with_psd=*/true);
    if (!rc.valid) return std::nullopt;
    SifRosterCoordinate out;
    out.ecef       = rc.ecef;
    out.epoch_year = decimal_year;
    out.extrapolated           = rc.extrapolated;
    out.extrapolation_years    = rc.extrapolation_years;
    out.segment_start_year     = rc.segment_start_year;
    out.segment_end_year       = rc.segment_end_year;
    out.antenna_change_in_gap  = rc.antenna_change_in_gap;
    out.receiver_change_in_gap = rc.receiver_change_in_gap;
    out.periodic               = rc.periodic;
    return out;
}

SifArpReduction reduceSifCoordinateToArp(const StationInfo& s,
                                         const Eigen::Vector3d& grp_ecef,
                                         double decimal_year,
                                         const Eigen::Vector3d* rinex_delta_hen) {
    SifArpReduction out;
    out.arp_ecef = grp_ecef;

    // The covering SIF antenna window, the same one the a-priori antenna QC
    // reports on.  ARP_MINUS_GRP_ENU is stored (E, N, U); markerToArp takes the
    // RINEX (H, E, N) order.
    for (const auto& aw : s.antennas) {
        if (decimal_year < aw.start_year || decimal_year >= aw.end_year) continue;
        out.has_sif_eccentricity = true;
        out.sif_delta_hen = Eigen::Vector3d(aw.arp_minus_grp_enu(2),
                                            aw.arp_minus_grp_enu(0),
                                            aw.arp_minus_grp_enu(1));
        break;
    }

    if (rinex_delta_hen != nullptr) {
        out.delta_hen = *rinex_delta_hen;
        out.source = SifEccentricitySource::RinexHeader;
        if (out.has_sif_eccentricity)
            out.eccentricity_disagreement_m = (out.delta_hen - out.sif_delta_hen).norm();
    } else if (out.has_sif_eccentricity) {
        out.delta_hen = out.sif_delta_hen;
        out.source = SifEccentricitySource::SifAntennaWindow;
    } else {
        return out;
    }

    out.arp_ecef = Coordinates::markerToArp(grp_ecef, out.delta_hen);
    return out;
}

} // namespace GnssProcessor
