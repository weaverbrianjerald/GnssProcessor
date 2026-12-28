#pragma once
/**
 * @file FastProductCounters.hpp
 * @brief The counters of the one product of two processes (network/emit/FastProduct.hpp), apart from it so that the run context
 *        does not include the product's reader and writer.
 */

namespace GnssProcessor {

/// @brief Counters of the one product (a base of NetworkServiceCounters).
struct FastProductCounters {
    long long fp_epochs{0};       ///< Epochs written with clocks.
    long long fp_withheld{0};     ///< Epochs written as an H line alone.
    long long fp_clocks{0};       ///< Clocks written.
    long long fp_without{0};      ///< Satellites (per epoch) the solve had a clock for and the fast solve did not.
    long long fp_few{0};          ///< Of them, seen in phase by too few stations.
    long long fp_young{0};        ///< Of them, just risen at a solve that is no longer young.
    long long fp_taken{0};        ///< Solves whose marks were written.
    long long fp_joined{0};       ///< Solves never used whose marks were joined with them.
    long long fp_marked{0};       ///< Epochs that carried a datum change or a retro-bump.
    long long fp_no_epoch{0};     ///< Epochs whose solve has no epoch in the slow product.
};

}  // namespace GnssProcessor
