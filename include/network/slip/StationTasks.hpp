#pragma once
/**
 * @file StationTasks.hpp
 * @brief The loop of the slip scans whose stations work in parallel, one task a station.
 *
 * A task writes its own station's slots alone.  What a station adds to a shared list, sum or counter it keeps in a value
 * of its own, and the caller puts these values into the shared one after the loop, in station order: the result is then
 * the same bytes at any thread count.
 */

#include <cstddef>
#include <exception>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Run one task for each station, in parallel over the stations or one after the other.
 *
 * An exception must not leave a parallel region: it is kept with its station, every other station still runs, and the
 * lowest station's is rethrown after the loop.
 * @param n           The number of stations; nothing runs for 0 or less.
 * @param parallel_on The stations run in parallel; else in station order on the calling thread.
 * @param n_threads   OpenMP thread count (at least 1).
 * @param task        Called once as @c task(i) for every station index below @p n.
 */
template <class Task>
void forEachSlipStation(int n, bool parallel_on, int n_threads, const Task& task) {
    if (n <= 0) return;
    std::vector<std::exception_ptr> errors(static_cast<std::size_t>(n));
    #pragma omp parallel for schedule(dynamic) num_threads(n_threads) if(parallel_on)
    for (int i = 0; i < n; ++i) {
        try {
            task(i);
        } catch (...) {
            errors[static_cast<std::size_t>(i)] = std::current_exception();
        }
    }
    for (const std::exception_ptr& e : errors)
        if (e) std::rethrow_exception(e);
}

}  // namespace GnssProcessor
