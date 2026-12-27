/**
 * @file StateText.cpp
 * @brief The text of a saved state (see products/StateText.hpp).
 */

#include "products/StateText.hpp"

#include <cerrno>
#include <cstdlib>
#include <ctime>
#include <system_error>

namespace GnssProcessor {
namespace state_text {

std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find(',', start);
        if (pos == std::string::npos) {
            out.push_back(line.substr(start));
            break;
        }
        out.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return out;
}

bool parseD(const std::string& s, double& v) {
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    v = std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size() && errno != ERANGE;
}

bool parseI(const std::string& s, long long& v) {
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    v = std::strtoll(s.c_str(), &end, 10);
    return end == s.c_str() + s.size() && errno != ERANGE;
}

bool parseU(const std::string& s, unsigned long long& v) {
    if (s.empty() || s[0] == '-') return false;
    errno = 0;
    char* end = nullptr;
    v = std::strtoull(s.c_str(), &end, 10);
    return end == s.c_str() + s.size() && errno != ERANGE;
}

bool parseB(const std::string& s, bool& v) {
    if (s == "0") { v = false; return true; }
    if (s == "1") { v = true;  return true; }
    return false;
}

bool parseHex64(const std::string& s, uint64_t& v) {
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    v = std::strtoull(s.c_str(), &end, 16);
    return end == s.c_str() + s.size() && errno != ERANGE;
}

std::string utcNowIso() {
    char utc[32] = "unknown";
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    std::strftime(utc, sizeof utc, "%Y-%m-%dT%H:%M:%SZ", &tmv);
    return utc;
}

bool replaceFile(const std::filesystem::path& tmp, const std::filesystem::path& path, std::string* err) {
    // Atomic replace.  MSVC's std::filesystem::rename maps to
    // MoveFileExW(MOVEFILE_COPY_ALLOWED | MOVEFILE_REPLACE_EXISTING) (see the
    // toolset's crt/src/stl/filesystem.cpp), so an existing destination is
    // replaced in one step.  COPY_ALLOWED degrades to copy+delete only across
    // volumes; the temp file lives beside the target (path + ".tmp"), on the same
    // volume, so the replace is a metadata-only atomic rename.  On this primary
    // path a crash at any point leaves either the old complete file or the new
    // complete file at @p path; the previous snapshot is never opened or written
    // in place.
    //
    // The remove+rename fallback below is a portability backstop for an
    // implementation that refuses an existing target.  It is not reached on MSVC
    // (the rename above already replaces an existing destination) and, unlike the
    // primary rename, it is not atomic: a crash between the remove and the rename
    // leaves no file at @p path.  The intact "<path>.tmp" survives that window
    // (recoverable by hand), and the branch runs only after the atomic replace has
    // already failed, so the narrow non-atomic gap is accepted.
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::error_code ec_rm;
        std::filesystem::remove(path, ec_rm);
        std::filesystem::rename(tmp, path, ec);
        if (ec) {
            std::filesystem::remove(tmp, ec_rm);
            if (err) *err = "atomic replace of '" + path.string() + "' failed: " + ec.message();
            return false;
        }
    }
    return true;
}

} // namespace state_text
} // namespace GnssProcessor
