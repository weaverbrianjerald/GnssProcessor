#pragma once
/**
 * @file HostForLog.hpp
 * @brief The host of a configured address as a log may name it.
 */

#include <string>
#include <string_view>

namespace GnssProcessor {

/**
 * @brief A host without the login that may stand before it.
 *
 * libcurl takes a caster given as "user:password@host", so a configured host can hold a password.  Every log line that
 * names a configured host prints this form; the connection itself uses the host as configured.
 *
 * @param host The host as configured.
 * @return What stands behind the last '@'; the whole host when it has none.
 */
inline std::string hostForLog(std::string_view host) {
    const auto at = host.rfind('@');
    return std::string(at == std::string_view::npos ? host : host.substr(at + 1));
}

}  // namespace GnssProcessor
