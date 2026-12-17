/**
 * @file NetworkEpochHandover.cpp
 * @brief The handover of network epochs to the user (card RGW version 2).
 */

#include "realtime/NetworkEpochHandover.hpp"

#include "math/TimeUtils.hpp"

#include <fmt/format.h>

#include <algorithm>
#include <cmath>

namespace GnssProcessor {

namespace {

/// True for the heartbeat states that declare the epoch withheld.
bool declaresWithheld(const NetworkProducerStatus& st) {
    using State = NetworkProducerStatus::State;
    return st.state == State::WithheldSigma0 || st.state == State::WithheldGate || st.state == State::WithheldShGate;
}

}  // namespace

const char* networkEpochStateName(NetworkEpochState state) {
    switch (state) {
        case NetworkEpochState::Complete: return "complete";
        case NetworkEpochState::Withheld: return "withheld";
        case NetworkEpochState::Between:  return "between";
        case NetworkEpochState::Waiting:  return "waiting";
        case NetworkEpochState::Missed:   return "missed";
    }
    return "?";
}

NetworkEpochQueue::NetworkEpochQueue(double wait_s, double latency_s, double sync_tol_s, double outage_after_s,
                                     double network_interval_s)
    : wait_s_(wait_s), latency_s_(latency_s), tol_s_(sync_tol_s), outage_after_s_(outage_after_s),
      told_interval_s_(std::max(0.0, network_interval_s)) {}

double NetworkEpochQueue::recordSeconds(const NetworkProductRecord& rec) {
    return TimeUtils::continuousGpsSeconds(rec.epoch.epoch_time);
}

double NetworkEpochQueue::statusSeconds(const NetworkProducerStatus& st) {
    return TimeUtils::continuousGpsSeconds(st.time);
}

std::int64_t NetworkEpochQueue::keyOf(double seconds) {
    return static_cast<std::int64_t>(std::llround(seconds * 10.0));
}

void NetworkEpochQueue::noteEpoch(double epoch_s) {
    if (records_.empty()) {
        first_s_ = epoch_s;
    } else {
        const double gap = std::abs(epoch_s - last_s_);   // an out-of-order file must not hide the spacing
        if (gap > tol_s_ && (interval_s_ <= 0.0 || gap < interval_s_)) interval_s_ = gap;
    }
    last_s_ = epoch_s;
}

bool NetworkEpochQueue::onGrid(double t_n_s) const {
    double step = 0.0, origin = 0.0;
    if (interval_s_ > 0.0) {   // the records' grid, before and after the first record
        step = interval_s_;
        origin = first_s_;
    } else if (told_interval_s_ > 0.0) {   // fewer than two records: the interval the user is told
        step = told_interval_s_;
        origin = records_.empty() ? 0.0 : first_s_;
    } else {
        return false;   // no grid known: no epoch is on it
    }
    const double k = std::round((t_n_s - origin) / step);
    return std::abs(t_n_s - origin - k * step) <= tol_s_;
}

void NetworkEpochQueue::stage(const std::vector<NetworkProductRecord>& records,
                              const std::vector<NetworkProducerStatus>& statuses) {
    records_.reserve(records_.size() + records.size());
    for (const NetworkProductRecord& r : records) {
        noteEpoch(recordSeconds(r));
        records_.push_back(&r);
    }
    statuses_.reserve(statuses_.size() + statuses.size());
    for (const NetworkProducerStatus& s : statuses) statuses_.push_back(&s);
}

void NetworkEpochQueue::append(NetworkProductRecord record) {
    noteEpoch(recordSeconds(record));
    owned_records_.push_back(std::move(record));
    records_.push_back(&owned_records_.back());
}

void NetworkEpochQueue::appendStatus(const NetworkProducerStatus& status) {
    owned_statuses_.push_back(status);
    statuses_.push_back(&owned_statuses_.back());
}

bool NetworkEpochQueue::visible(double epoch_s, double newest_obs_s) const {
    return epoch_s + latency_s_ <= newest_obs_s + 1e-6;
}

NetworkEpochState NetworkEpochQueue::state(double t_n_s, double newest_obs_s) const {
    if (wait_s_ <= 0.0) return NetworkEpochState::Complete;   // no wait: every epoch at once (before version 2)
    bool later_visible = false;
    for (std::size_t i = cursor_; i < records_.size(); ++i) {
        const double e = recordSeconds(*records_[i]);
        if (e > t_n_s + tol_s_) {
            later_visible = visible(e, newest_obs_s);
            break;
        }
        if (std::abs(e - t_n_s) <= tol_s_ && visible(e, newest_obs_s)) return NetworkEpochState::Complete;
    }
    for (std::size_t j = status_cursor_; j < statuses_.size(); ++j) {
        const double e = statusSeconds(*statuses_[j]);
        if (e > t_n_s + tol_s_) {
            later_visible = later_visible || visible(e, newest_obs_s);
            break;
        }
        if (std::abs(e - t_n_s) <= tol_s_ && visible(e, newest_obs_s) && declaresWithheld(*statuses_[j]))
            return NetworkEpochState::Withheld;
    }
    if (!onGrid(t_n_s)) return NetworkEpochState::Between;
    if (newest_obs_s - t_n_s > wait_s_ || later_visible) return NetworkEpochState::Missed;
    return NetworkEpochState::Waiting;
}

NetworkEpochAction NetworkEpochQueue::decide(double t_n_s, NetworkEpochState state, double newest_obs_s) {
    if (!waits()) return NetworkEpochAction::Run;   // no wait: no decision, nothing counted (before version 2)
    NetworkHandoverCounters& c = counters_;
    if (state == NetworkEpochState::Complete) {
        ++c.complete;
        if (std::isfinite(newest_obs_s)) c.waits_s.push_back(std::max(0.0, newest_obs_s - t_n_s));
        else ++c.decided_at_end;   // the end of the observations: decided on what the file holds, no wait
        if (outage_) {
            ++c.outage_ends;
            if (have_complete_) c.longest_outage_s = std::max(c.longest_outage_s, t_n_s - last_complete_s_);
        } else if (skipped_since_complete_ > 0) {
            ++c.resumes;
            c.longest_skip_s = std::max(c.longest_skip_s, t_n_s - last_complete_s_);
        }
        have_complete_ = true;
        last_complete_s_ = t_n_s;
        skipped_since_complete_ = 0;
        outage_ = false;
        return NetworkEpochAction::Run;
    }
    if (state == NetworkEpochState::Between) {   // never run, in an outage least of all: the carry's
        ++c.skipped_between;
        return NetworkEpochAction::Skip;
    }
    if (state == NetworkEpochState::Missed) missed_.insert(keyOf(t_n_s));
    if (!have_complete_) {   // nothing to carry and nothing to fix yet
        ++c.skipped_before_first;
        return NetworkEpochAction::Skip;
    }
    if (t_n_s - last_complete_s_ > outage_after_s_) {   // an outage: the network's epochs run without the pair
        if (!outage_) ++c.outages;
        outage_ = true;
        if (state == NetworkEpochState::Withheld) ++c.outage_withheld;
        else ++c.outage_missed;
        return NetworkEpochAction::RunWithoutPair;
    }
    ++skipped_since_complete_;
    if (state == NetworkEpochState::Withheld) ++c.skipped_withheld;
    else ++c.skipped_missed;
    return NetworkEpochAction::Skip;
}

std::size_t NetworkEpochQueue::handOver(double t_n_s,
                                        const std::function<void(const NetworkProductRecord&)>& on_record,
                                        const std::function<void(const NetworkProducerStatus&)>& on_status) {
    std::size_t n = 0;
    while (cursor_ < records_.size() && recordSeconds(*records_[cursor_]) <= t_n_s + tol_s_) {
        const NetworkProductRecord& rec = *records_[cursor_];
        const double e = recordSeconds(rec);
        ++cursor_;
        if (e < newest_record_s_ - tol_s_) {   // older than one handed over: it would replace the newer in the store
            ++counters_.out_of_order;
            continue;
        }
        if (!missed_.empty() && missed_.count(keyOf(e))) ++counters_.late;
        on_record(rec);
        newest_record_s_ = std::max(newest_record_s_, e);
        ++n;
    }
    while (status_cursor_ < statuses_.size() && statusSeconds(*statuses_[status_cursor_]) <= t_n_s + tol_s_) {
        const NetworkProducerStatus& st = *statuses_[status_cursor_];
        const double e = statusSeconds(st);
        ++status_cursor_;
        if (e < newest_status_s_ - tol_s_) {
            ++counters_.statuses_out_of_order;
            continue;
        }
        on_status(st);
        newest_status_s_ = std::max(newest_status_s_, e);
        ++counters_.statuses;
    }
    counters_.records += static_cast<long long>(n);
    return n;
}

std::string NetworkEpochQueue::runEndLine() const {
    const NetworkHandoverCounters& c = counters_;
    std::vector<double> w = c.waits_s;
    double median = 0.0, largest = 0.0;
    if (!w.empty()) {
        std::sort(w.begin(), w.end());
        median = w[w.size() / 2];
        largest = w.back();
    }
    return fmt::format(
        "Network epoch handover (network.closed_loop.epoch_wait_s {:g} s, replay_latency_s {:g} s, outage after {:g} s, "
        "network interval told {:g} s, card RGW version 2): {} user epochs run complete; never run: {} between "
        "network epochs (off the grid, spacing {:g} s), {} network epochs before the first complete one; skipped "
        "within the outage bound: {} withheld, {} missed, {} resumes after a skip (longest step {:.0f} s); {} outages, "
        "run without the pair: {} withheld, {} missed, {} ended by a complete epoch (longest {:.0f} s); {} records "
        "handed over after their epoch was missed (late); {} records and {} heartbeats older than one handed over (out "
        "of order: dropped, never read); wait at the decision median {:.1f} s, largest {:.1f} s (receiver clock), {} "
        "decided at the end of the observations; {} records, {} heartbeats.",
        wait_s_, latency_s_, outage_after_s_, told_interval_s_, c.complete, c.skipped_between, networkInterval(),
        c.skipped_before_first, c.skipped_withheld, c.skipped_missed, c.resumes, c.longest_skip_s, c.outages,
        c.outage_withheld, c.outage_missed, c.outage_ends, c.longest_outage_s, c.late, c.out_of_order,
        c.statuses_out_of_order, median, largest, c.decided_at_end, c.records, c.statuses);
}

}  // namespace GnssProcessor
