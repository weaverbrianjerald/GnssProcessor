#pragma once

/**
 * @file ProductDiskCacheProbe.hpp
 * @brief Test seam of the parsed-product disk cache (src/core/products/ProductDiskCache.cpp): the header of a
 *        cache file, read without its sources.
 *
 * It exists for the suite ProductDiskCacheLoads (tests/test_product_disk_cache_loads.cpp), which reads a real
 * cache folder named by an environment variable and needs each file's source list to load it.  Only
 * ProductDiskCache.cpp and that suite include it; the engine reaches the cache through ProductDiskCache.hpp.
 */

#include "products/ProductDiskCache.hpp"

#include <filesystem>

namespace GnssProcessor::disk_cache_probe {

    /**
     * @brief The header a cache file holds: its format version, kind and source stamps.
     *
     * Reads the whole file with the reader of @c ProductDiskCache::load and its header parse; no checksum,
     * staleness or record check, and nothing is logged.
     *
     * @param file A cache file (@c ProductDiskCache::fileFor).
     * @param[out] out The header; incomplete on failure.
     * @return False when the file cannot be read or holds no readable header.
     */
    bool headerOf(const std::filesystem::path& file, ProductDiskCache::Header& out);

}  // namespace GnssProcessor::disk_cache_probe
