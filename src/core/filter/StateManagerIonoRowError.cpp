/*!
 * \file StateManagerIonoRowError.cpp
 * \brief The iono row error family of StateManager: the error of a satellite's plane ionosphere correction at the
 *        user as a first-order Gauss-Markov state (network.closed_loop.iono_file_error_state).
 *
 * Birth at the start of a pass, propagation over one step before the epoch's rows and pruning at the end of the
 * pass; the decisions are realtime/NetworkIonoRowError's, the real-time consumer calls these.
 */

#include "filter/StateManager.hpp"

namespace GnssProcessor {

    int StateManager::getIonoRowErrorIndex(const std::string& satellite) const {
        const auto it = iono_row_error_indices_.find(satellite);
        return it != iono_row_error_indices_.end() ? static_cast<int>(it->second) : -1;
    }

    size_t StateManager::birthIonoRowErrorState(const std::string& satellite, double initial_var_m2) {
        const auto it = iono_row_error_indices_.find(satellite);
        if (it != iono_row_error_indices_.end()) {
            // removeStateAtIndex shifts every higher index of every dynamic map, this one included.
            removeStateAtIndex(it->second);
            iono_row_error_indices_.erase(satellite);
        }
        const size_t index = appendState(0.0, initial_var_m2);
        iono_row_error_indices_[satellite] = index;
        ++iono_row_error_births_;
        return index;
    }

    void StateManager::propagateIonoRowErrorState(const std::string& satellite, double phi, double q_m2) {
        const auto it = iono_row_error_indices_.find(satellite);
        if (it == iono_row_error_indices_.end()) return;
        const auto i = static_cast<Eigen::Index>(it->second);
        state_vector_(i) *= phi;
        covariance_.row(i) *= phi;
        covariance_.col(i) *= phi;
        covariance_(i, i) += q_m2;
    }

    void StateManager::pruneIonoRowErrorStatesExcept(const std::set<std::string>& keep_sats) {
        if (iono_row_error_indices_.empty()) return;
        std::vector<std::string> to_remove;
        for (const auto& [sat, idx] : iono_row_error_indices_)
            if (!keep_sats.count(sat)) to_remove.push_back(sat);
        for (const auto& sat : to_remove) {
            const auto it = iono_row_error_indices_.find(sat);
            if (it == iono_row_error_indices_.end()) continue;
            removeStateAtIndex(it->second);   // re-reads nothing: the next satellite's index is looked up again
            iono_row_error_indices_.erase(sat);
            ++iono_row_error_prunes_;
        }
    }

}  // namespace GnssProcessor
