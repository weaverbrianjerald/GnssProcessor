#pragma once

/**
 * @file SameProductRecords.hpp
 * @brief Bit-for-bit equality of the parsed product records (OrbitData, ClockData, AntennaData), for the suites of
 *        the parsed-product cache.
 */

#include "products/ProductTypes.hpp"
#include "support/SameBits.hpp"   // gnss_test::sameBits

#include <cstddef>
#include <cstring>
#include <vector>

namespace gnss_test {

/** @brief Two GPS times with the same week and the same bits of the time of week. */
inline bool sameRecordTime(const GnssProcessor::GnssTime& a, const GnssProcessor::GnssTime& b) {
    return a.week == b.week && sameBits(a.tow, b.tow);
}

/** @brief Two vectors with the same bits in every component. */
inline bool sameRecordVec(const Eigen::Vector3d& a, const Eigen::Vector3d& b) {
    return sameBits(a.x(), b.x()) && sameBits(a.y(), b.y()) && sameBits(a.z(), b.z());
}

/** @brief Two orbit records equal in every field and bit. */
inline bool sameRecord(const GnssProcessor::OrbitData& a, const GnssProcessor::OrbitData& b) {
    return a.satellite == b.satellite && sameRecordTime(a.time, b.time) && sameRecordVec(a.position, b.position) &&
           sameRecordVec(a.velocity, b.velocity) && a.position_valid == b.position_valid &&
           a.velocity_valid == b.velocity_valid && a.iode == b.iode &&
           std::memcmp(&a.accuracy_sigma_m, &b.accuracy_sigma_m, sizeof(float)) == 0;
}

/** @brief Two clock records equal in every field and bit. */
inline bool sameRecord(const GnssProcessor::ClockData& a, const GnssProcessor::ClockData& b) {
    return a.satellite == b.satellite && sameRecordTime(a.time, b.time) &&
           sameRecordTime(a.start_time, b.start_time) && sameRecordTime(a.end_time, b.end_time) &&
           sameBits(a.clock_bias, b.clock_bias) && sameBits(a.clock_bias_sigma, b.clock_bias_sigma) &&
           sameBits(a.clock_rate, b.clock_rate) && sameBits(a.clock_rate_sigma, b.clock_rate_sigma) &&
           a.has_rate == b.has_rate && a.iode == b.iode;
}

/** @brief Two antenna models equal in every field and bit. */
inline bool sameRecord(const GnssProcessor::AntennaData& a, const GnssProcessor::AntennaData& b) {
    if (a.type != b.type || a.pco.size() != b.pco.size() || a.pcv.size() != b.pcv.size()) return false;
    for (auto i = a.pco.begin(), j = b.pco.begin(); i != a.pco.end(); ++i, ++j)
        if (i->first != j->first || !sameRecordVec(i->second, j->second)) return false;
    for (auto i = a.pcv.begin(), j = b.pcv.begin(); i != a.pcv.end(); ++i, ++j) {
        if (i->first != j->first || i->second.size() != j->second.size()) return false;
        for (std::size_t r = 0; r < i->second.size(); ++r) {
            if (i->second[r].size() != j->second[r].size()) return false;
            for (std::size_t c = 0; c < i->second[r].size(); ++c)
                if (!sameBits(i->second[r][c], j->second[r][c])) return false;
        }
    }
    return sameBits(a.dazi, b.dazi) && sameBits(a.dzen, b.dzen) && sameBits(a.zen1, b.zen1) &&
           sameRecordTime(a.valid_from, b.valid_from) && sameRecordTime(a.valid_until, b.valid_until);
}

/** @brief Two record lists of the same length, equal record by record. */
template <class Record>
bool sameRecordList(const std::vector<Record>& a, const std::vector<Record>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!sameRecord(a[i], b[i])) return false;
    return true;
}

}  // namespace gnss_test
