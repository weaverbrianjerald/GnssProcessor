/**
 * @file ProductCache.cpp
 * @brief Implementation of the singleton ProductCache for GNSS products.
 */

#include "products/ProductCache.hpp"
#include "products/ProductParser.hpp"
#include <chrono>

namespace GnssProcessor {

ProductCache& ProductCache::getInstance() {
    // Thread-safe initialization in C++11 and later
    static ProductCache instance;
    return instance;
}

bool ProductCache::loadProducts(ProductParser& parser, LogManager& log_manager) {
    // Fast path: already loaded
    if (loaded_.load(std::memory_order_acquire)) {
        log_manager.getLogger("product_cache")->debug("Products already cached, skipping reload");
        return true;
    }

    // Thread-safe loading with double-checked locking
    std::lock_guard<std::mutex> lock(load_mutex_);

    // Check again after acquiring lock
    if (loaded_.load(std::memory_order_relaxed)) {
        log_manager.getLogger("product_cache")->debug("Products loaded by another thread");
        return true;
    }

    auto start_time = std::chrono::high_resolution_clock::now();

    try {
        log_manager.getLogger("product_cache")->info("Loading products into cache (move semantics)...");

        // Move the data out of the parser instead of copying it. The parser's
        // vectors are left empty; products are loaded once per cache lifetime.
        orbits_   = std::make_shared<const std::vector<OrbitData>>(parser.moveOrbits());
        clocks_   = std::make_shared<const std::vector<ClockData>>(parser.moveClocks());
        antennas_ = std::make_shared<const std::vector<AntennaData>>(parser.moveAntennas());
        biases_   = std::make_shared<const std::vector<BiasData>>(parser.moveBiases());
        clock_ref_signals_ = parser.moveClockRefSignals();
        erps_     = std::make_shared<const std::vector<ErpData>>(parser.moveErps());
        klobuchar_coeffs_ = parser.moveKlobucharCoeffs();

        // Validate essential products
        if (orbits_->empty()) {
            log_manager.getLogger("product_cache")->warn("No orbit data loaded");
        }
        if (clocks_->empty()) {
            log_manager.getLogger("product_cache")->warn("No clock data loaded");
        }

        // Mark as loaded with release semantics
        loaded_.store(true, std::memory_order_release);

        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);

        log_manager.getLogger("product_cache")->info(
            "Product cache loaded in {} ms (move semantics): "
            "{} orbits, {} clocks, {} antennas, {} biases, {} ERPs, {} Klobuchar coeffs",
            duration.count(),
            orbits_->size(), clocks_->size(), antennas_->size(),
            biases_->size(), erps_->size(), klobuchar_coeffs_.size()
        );

        return true;
    }
    catch (const std::exception& e) {
        log_manager.getLogger("product_cache")->error(
            "Failed to load product cache: {}", e.what()
        );
        clearCacheLocked_();   // load_mutex_ is already held by this call
        return false;
    }
}

void ProductCache::clearCache() {
    std::lock_guard<std::mutex> lock(load_mutex_);
    clearCacheLocked_();
}

void ProductCache::clearCacheLocked_() {
    // Release the shared product copies (rebind to empty so getX() stays safe).
    // A model component still holding a getXShared() handle keeps its copy alive
    // until it releases the handle. clock_ref_signals_ is not cleared here.
    orbits_   = std::make_shared<const std::vector<OrbitData>>();
    clocks_   = std::make_shared<const std::vector<ClockData>>();
    antennas_ = std::make_shared<const std::vector<AntennaData>>();
    biases_   = std::make_shared<const std::vector<BiasData>>();
    erps_     = std::make_shared<const std::vector<ErpData>>();

    klobuchar_coeffs_.clear();
    klobuchar_coeffs_.shrink_to_fit();

    loaded_.store(false, std::memory_order_release);
}

} // namespace GnssProcessor