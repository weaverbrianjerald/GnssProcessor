/**
 * @file SettingsInEffect.cpp
 * @brief The settings in effect beside the ones asked for (config/SettingsInEffect.hpp).
 */

#include "config/SettingsInEffect.hpp"

#include "config/GnssConfig.hpp"
#include "config/GnssConfigJsonHelpers.hpp"
#include "config/NetworkConfigTypes.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <sstream>
#include <type_traits>

namespace GnssProcessor {
namespace {

template <typename T> struct IsOptional : std::false_type {};
template <typename T> struct IsOptional<std::optional<T>> : std::true_type {};

/// A member's value as JSON: a path as text with forward slashes, an absent optional as null.
template <typename T> nlohmann::json asJson(const T& value) {
    if constexpr (std::is_same_v<T, std::filesystem::path>) return value.generic_string();
    else if constexpr (IsOptional<T>::value) return value ? nlohmann::json(*value) : nlohmann::json();
    else return value;
}

/// A text in the form texts are compared in: lower case, forward slashes.
std::string plain(const std::string& s) {
    std::string out = detail::toLower(s);
    std::replace(out.begin(), out.end(), '\\', '/');
    return out;
}

/// A value as JSON text.  A text that is not UTF-8 (a path in the system's own code page) gets a sign in place of its
/// foreign characters: a table for the log must not end the load.
std::string text(const nlohmann::json& value) {
    return value.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

}  // namespace

std::vector<SettingInEffect> GnssConfig::settingsInEffect() const {
    std::vector<SettingInEffect> out;
    const auto add = [&out](std::string_view setting, std::string_view other_names, const auto& member,
                            std::string_view default_text) {
        out.push_back({ setting, other_names, asJson(member), default_text });
    };
#include "SettingsInEffectGenerated.inc"
    return out;
}

bool sameSettingValue(const nlohmann::json& a, const nlohmann::json& b) {
    if (a.is_number() && b.is_number()) {
        const double x = a.get<double>(), y = b.get<double>();
        if (!std::isfinite(x) || !std::isfinite(y)) return x == y || (std::isnan(x) && std::isnan(y));
        return x == y || std::abs(x - y) <= 1e-6 * std::max(std::abs(x), std::abs(y));
    }
    if (a.is_string() && b.is_string()) return plain(a.get<std::string>()) == plain(b.get<std::string>());
    return a == b;
}

std::vector<ReplacedSetting> settingsReplacedByLoader(const nlohmann::json& file,
                                                      const std::vector<SettingInEffect>& in_effect) {
    std::vector<ReplacedSetting> out;
    for (const SettingInEffect& s : in_effect) {
        // The loader's own order: the path, then the other names.
        const nlohmann::json* asked = detail::resolvePath(file, std::string(s.setting));
        std::istringstream others{ std::string(s.other_names) };
        for (std::string name; asked == nullptr && others >> name;) asked = detail::resolvePath(file, name);
        if (asked == nullptr && s.default_text.empty()) continue;
        const nlohmann::json value = asked ? *asked : nlohmann::json::parse(s.default_text);
        if (!sameSettingValue(value, s.value))
            out.push_back({ s.setting, text(value), text(s.value), asked != nullptr });
    }
    return out;
}

std::vector<ReplacedSetting> settingsThatDiffer(const std::vector<SettingInEffect>& from,
                                                const std::vector<SettingInEffect>& derived) {
    std::vector<ReplacedSetting> out;
    // Both lists come from the one generated table, so they hold the same settings in the same order.
    for (std::size_t i = 0; i < from.size() && i < derived.size(); ++i)
        if (!sameSettingValue(from[i].value, derived[i].value))
            out.push_back({ from[i].setting, text(from[i].value), text(derived[i].value), true });
    return out;
}

void logReplacedSettings(const std::vector<ReplacedSetting>& rows, const std::string& title, const std::string& asked,
                         spdlog::logger& log) {
    log.info("{}: {} setting(s){}", title, rows.size(), rows.empty() ? "." : ":");
    for (const ReplacedSetting& r : rows)
        log.info("    {}: {} {}, in effect {}", r.setting, r.in_file ? asked : "not in the file, default", r.asked,
                 r.in_effect);
}

}  // namespace GnssProcessor
