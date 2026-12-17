/**
 * @file OutputAge.cpp
 * @brief The age of every position the user puts out in a live rehearsal (see realtime/OutputAge.hpp).
 */
#include "realtime/OutputAge.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>

namespace GnssProcessor {

namespace {

constexpr double kWeekSeconds = 604800.0;
constexpr double kCarriedBarWallS = 0.5;   // the managing session's bar for a carried row, at speed 1

void writeWeekTow(std::ofstream& out, double s) {
    const long week = static_cast<long>(std::floor(s / kWeekSeconds));
    out << week << ',' << fmt::format("{:.3f}", s - static_cast<double>(week) * kWeekSeconds);
}

std::string summary(const char* name, std::vector<double> ages, double speed, bool with_bar) {
    if (ages.empty()) return fmt::format("{} rows 0", name);
    std::sort(ages.begin(), ages.end());
    const double median = ages[ages.size() / 2];
    const double largest = ages.back();
    std::string out = fmt::format("{} rows {}, age median {:.3f} s, largest {:.3f} s of data time ({:.3f} and {:.3f} "
                                  "s of wall time)",
                                  name, ages.size(), median, largest, median / speed, largest / speed);
    if (with_bar) {
        const auto over = std::count_if(ages.begin(), ages.end(),
                                        [&](double a) { return a / speed > kCarriedBarWallS; });
        out += fmt::format(", {} over {:g} s of wall time", over, kCarriedBarWallS);
    }
    return out;
}

}  // namespace

const char* outputKindName(OutputKind kind) {
    return kind == OutputKind::Update ? "update" : "carried";
}

bool outputAgeOpen(OutputAgeTrace& trace, const PaceClock& clock, const std::filesystem::path& path) {
    trace.clock = clock;
    if (!clock.armed()) return false;
    trace.out.open(path);
    if (!trace.out) return false;
    trace.out << "week,tow,kind,anchor_week,anchor_tow,age_s,age_wall_s\n";
    return true;
}

void outputAgeNote(OutputAgeTrace& trace, OutputKind kind, double epoch_s, double anchor_s, double wall_s) {
    if (!trace.clock.armed()) return;
    const double age = paceAgeOf(trace.clock, epoch_s, wall_s);
    (kind == OutputKind::Update ? trace.update_ages_s : trace.carried_ages_s).push_back(age);
    if (!trace.out) return;
    writeWeekTow(trace.out, epoch_s);
    trace.out << ',' << outputKindName(kind) << ',';
    writeWeekTow(trace.out, anchor_s);
    trace.out << ',' << fmt::format("{:.4f},{:.4f}", age, age / trace.clock.speed) << '\n';
}

std::string outputAgeRunEndLine(const OutputAgeTrace& trace) {
    if (!trace.clock.armed()) return {};
    return fmt::format("Output age (network.pace, a live rehearsal; speed {:g}; logs/output_age.csv): {}; {}.",
                       trace.clock.speed, summary("carried", trace.carried_ages_s, trace.clock.speed, true),
                       summary("update", trace.update_ages_s, trace.clock.speed, false));
}

}  // namespace GnssProcessor
