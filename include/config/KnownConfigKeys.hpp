/**
 * @file KnownConfigKeys.hpp
 * @brief Which settings of a configuration the program knows, which are idle because their main switch is off, and which
 *        were given by an old short name.
 *
 * The loader reads the settings it asks for and passes over the rest without a word.  So a typing error, a setting of
 * another version and a setting without its main switch all ran as if they were not in the file.
 * @c GnssConfig::loadFromJson asks the three questions below once, on the whole document, and names what it finds in one
 * warning each (GnssConfigCombinations.cpp).
 *
 * The table behind them is generated from the loader's source and the ledger (scripts/gen_known_keys.py).
 */
#pragma once

#include <nlohmann/json_fwd.hpp>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace GnssProcessor {

/**
 * @brief Whether the loader reads a setting.
 *
 * The rule of scripts/loader_keys.py: the whole dotted path stands in the loader, or one loader function spells it in
 * pieces that join to the path, where the sections its file or its own name says it reads below may be left out.  It
 * judges names, so a real name under a wrong section can pass; a typing error does not.
 *
 * @param path The dotted path, for example @c "network.raim_k_sigma".
 * @return True when the loader reads it.
 */
bool isKnownConfigKey(std::string_view path);

/**
 * @brief The settings of a configuration that the program does not know.
 *
 * A name that starts with an underscore or with two slashes is a remark and is passed over, with everything below it.
 * An empty section asks nothing.  What stands inside a list is not looked at.
 *
 * @param root The merged document (after @c extends).
 * @return Their dotted paths, in the document's order.
 */
std::vector<std::string> unknownConfigKeys(const nlohmann::json& root);

/**
 * @brief The settings of a configuration that act only with a main switch which is off.
 *
 * Only settings that were followed to their readers are judged: the ledger marks them (@c idle_without_parent, beside
 * @c parent, the switch).  A setting counts when the file gives it a value other than its default, and its switch is off
 * in the file, or not in the file and off by default.
 *
 * @param root        The merged document (after @c extends).
 * @param short_names The old short names the load has read (@ref takeShortConfigNames): a switch may stand there.
 * @return Pairs of the setting and its switch, by the setting's name.
 */
std::vector<std::pair<std::string, std::string>> settingsWithoutTheirSwitch(
    const nlohmann::json& root, const std::vector<std::pair<std::string, std::string>>& short_names = {});

/**
 * @brief The old short names a load has used since the last call, each with its full path, and forget them.
 *
 * @c detail::jval and @c detail::jsection note a short name when they fall back to it.  Each thread has its own list.
 *
 * @return Pairs of the short name and the full path, without repeats, by the short name.
 */
std::vector<std::pair<std::string, std::string>> takeShortConfigNames();

namespace detail {
/// Note that the setting @p path was read by its old short name @p short_name (@ref takeShortConfigNames).
void noteShortConfigName(const std::string& path, const std::string& short_name);
}  // namespace detail

}  // namespace GnssProcessor
