#pragma once
/**
 * @file SettingsInEffect.hpp
 * @brief What the program does with a file's settings: each setting as the file asks for it beside the value in effect.
 *
 * The loader does not always keep what it reads.  It bounds a value, switches off a setting whose companion is off, or
 * arms another one with it, and the network's built-in user starts from a copy of the file with some settings replaced.
 * The tables printed at the start name these differences, so that a log shows the run and not only the request:
 *
 *   - after the load, the settings in effect otherwise than the file asks
 *     (@ref GnssProcessor::settingsReplacedByLoader);
 *   - at the built-in user, and at a live user with the network-consumer profile, the settings it runs with otherwise
 *     than its file (@ref GnssProcessor::settingsThatDiffer).
 *
 * The pairs of a setting and the member that holds it are generated from the loader's source
 * (scripts/gen_settings_in_effect.py).  A setting that is parsed into another type, converted, or read into a local
 * first is not followed; the script lists those with @c --left.  Passwords, account names and addresses, in which a
 * login can stand, are left out on purpose (other log lines name a host by logging/HostForLog.hpp).
 * What a part of the network decides later for itself (@c NetworkKnobs) is not in the tables either.
 */

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace spdlog { class logger; }

namespace GnssProcessor {

/// @brief One setting after the load, with the value its member holds.
struct SettingInEffect {
    std::string_view setting;      ///< The setting's dotted path.
    std::string_view other_names;  ///< The other names the loader takes it by: paths separated by blanks; often none.
    nlohmann::json   value;        ///< The value in effect.
    std::string_view default_text; ///< The loader's default as JSON text; empty when it is not a plain literal.
};

/// @brief A setting whose value in effect is not the one asked for.
struct ReplacedSetting {
    std::string_view setting;      ///< The setting's dotted path.
    std::string      asked;        ///< The value asked for, as JSON text.
    std::string      in_effect;    ///< The value in effect, as JSON text.
    bool             in_file;      ///< False: the file does not name the setting, and @c asked is the default.
};

/**
 * @brief Whether two values of a setting are the same value: numbers within a millionth of their size (a member may be
 *        of single precision) or both unset (NaN), texts without regard to case and to the kind of slash.
 * @param a One value.
 * @param b The other.
 * @return True when they are.
 */
bool sameSettingValue(const nlohmann::json& a, const nlohmann::json& b);

/**
 * @brief The settings in effect otherwise than a file asks for them.
 * @param file      The file as loaded, with what it extends merged in.
 * @param in_effect The configuration's settings (@c GnssConfig::settingsInEffect).
 * @return The differences, in the order of the settings.  A setting the file does not name is judged by its default,
 *         and left out when that is not a plain literal.
 */
std::vector<ReplacedSetting> settingsReplacedByLoader(const nlohmann::json& file,
                                                      const std::vector<SettingInEffect>& in_effect);

/**
 * @brief The settings in which a derived configuration differs from the one it was derived from.
 * @param from    The settings of the original.
 * @param derived The settings of the derived one.
 * @return The differences, in the order of the settings; @c asked is the original's value.
 */
std::vector<ReplacedSetting> settingsThatDiffer(const std::vector<SettingInEffect>& from,
                                                const std::vector<SettingInEffect>& derived);

/**
 * @brief Prints a table of replaced settings: a line with their number, then one line for each.
 * @param rows  The table.
 * @param title What the table is, as the beginning of its first line.
 * @param asked The name of the column of the values asked for ("the file asks", "the file").
 * @param log   The logger.
 */
void logReplacedSettings(const std::vector<ReplacedSetting>& rows, const std::string& title, const std::string& asked,
                         spdlog::logger& log);

}  // namespace GnssProcessor
