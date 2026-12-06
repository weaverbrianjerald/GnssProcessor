#pragma once

/**
 * @file StationInfoScanProbe.hpp
 * @brief Test seam of the SIF registry's scan (src/core/products/StationInfoFile.cpp): the outcome of the scan of
 *        a text, by the automatic path (the fast tokenizer, or the nlohmann pass when the text is outside its
 *        subset) or with the nlohmann pass forced.
 *
 * It exists for the suite StationInfoFastScan (tests/test_station_info_fast_scan.cpp), which holds the fast path's
 * outcome against the nlohmann pass's.  Only StationInfoFile.cpp and that suite include it; the engine reads SIF
 * files through StationInfoFile (products/StationInfoFile.hpp).
 */

#include <string>

namespace GnssProcessor::sif_scan_probe {

    /**
     * @brief Everything StationInfoFile::load takes from the scan of @p text, as text, one item per line.
     *
     * The lines: the failed flag and the parser's error text; when the scan did not fail, also the METADATA span
     * (whether the last METADATA value is an object, and its first and one-past-last offsets in @p text), the
     * METADATA REFERENCE_EPOCH (hexadecimal float, so bit for bit) and REFERENCE_FRAME, whether the last STATIONS
     * value is an array, the record count, and each record's text span, ID and DOMES.  Two equal strings are two
     * equal scans for load().
     *
     * @param text           A SIF file's text, as load() reads it (text mode).
     * @param force_nlohmann True: today's pass, the nlohmann parser over the whole text, without trying the fast
     *                       path.  False: the automatic path that load() uses.
     * @param fast_taken     When not null, set to true when the fast path produced the scan, false when the
     *                       nlohmann pass did.
     * @return The outcome as text.
     */
    std::string scanOutcome(const std::string& text, bool force_nlohmann, bool* fast_taken);

}  // namespace GnssProcessor::sif_scan_probe
