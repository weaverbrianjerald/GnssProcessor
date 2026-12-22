#pragma once
/**
 * @file TextTrim.hpp
 * @brief Trimming of the text fields of the station information files.
 */
#include <string>

namespace GnssProcessor {

    /**
     * @brief Trim ASCII whitespace at both ends, keeping case (for equipment TYPE / serial compares).
     * @param s The field as read.
     * @return The field without its leading and trailing blanks, tabs and line ends; empty when it holds nothing else.
     */
    inline std::string trimCopy(const std::string& s) {
        const auto b = s.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) return {};
        const auto e = s.find_last_not_of(" \t\r\n");
        return s.substr(b, e - b + 1);
    }

} // namespace GnssProcessor
