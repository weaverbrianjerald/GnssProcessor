/**
 * @file FileExtension.hpp
 * @brief The one test of a product file's extension.
 *
 * The files of a run are found by @ref GnssProcessor::PathResolver "PathResolver" in any letter case, so every later
 * reader of the resolved list tests the extension the same way.  A test of its own that takes capitals only passes a
 * lower-case file over without a word.
 */
#pragma once

#include <cctype>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace GnssProcessor {

/**
 * @brief Whether a path has an extension, in any letter case.
 *
 * @param path The file.
 * @param ext  The extension with its dot (".SP3").
 * @return True when the path's last extension equals @p ext but for the case of ASCII letters.
 */
inline bool hasFileExtension(const std::filesystem::path& path, std::string_view ext) {
    const std::string have = path.extension().string();
    if (have.size() != ext.size()) return false;
    for (std::size_t i = 0; i < ext.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(have[i])) != std::tolower(static_cast<unsigned char>(ext[i])))
            return false;
    return true;
}

}  // namespace GnssProcessor
