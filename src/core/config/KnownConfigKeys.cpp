/**
 * @file KnownConfigKeys.cpp
 * @brief The table of settings the program knows, and the three questions of KnownConfigKeys.hpp.
 */

#include "config/KnownConfigKeys.hpp"

#include "config/GnssConfigJsonHelpers.hpp"

#include <nlohmann/json.hpp>

#include <iterator>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace GnssProcessor {

namespace {

/// A name that one loader function spells: a whole path, a section or the last piece of a path.
struct ReadName {
    int              reader;   ///< Index into kReaders.
    std::string_view name;
};

/// A setting that acts only while its main switch is on.
struct SwitchedSetting {
    std::string_view setting;
    std::string_view main_switch;
    std::string_view default_json;       ///< The setting's default, as JSON text.
    bool             switch_on_default;  ///< The switch without an entry in the file.
};

#include "KnownConfigKeysGenerated.inc"

/// The table, arranged for the question.
struct Table {
    std::vector<std::unordered_set<std::string_view>>      names;        ///< Per reader.
    std::unordered_set<std::string_view>                   all;
    std::unordered_map<std::string_view, std::vector<int>> readers_of;   ///< Last piece of a name to its readers.
    Table() : names(std::size(kReaders)) {
        for (const ReadName& n : kReadNames) {
            names[static_cast<std::size_t>(n.reader)].insert(n.name);
            all.insert(n.name);
            std::vector<int>& r = readers_of[n.name.substr(n.name.rfind('.') + 1)];   // npos + 1 is 0: the whole name
            if (r.empty() || r.back() != n.reader) r.push_back(n.reader);
        }
    }
};

const Table& table() {
    static const Table t;
    return t;
}

/// Where each piece of a dotted path starts, and one past the end's separator.
std::vector<std::size_t> pieceStarts(std::string_view path) {
    std::vector<std::size_t> at{ 0 };
    for (std::size_t i = 0; i < path.size(); ++i)
        if (path[i] == '.') at.push_back(i + 1);
    at.push_back(path.size() + 1);
    return at;
}

/// Whether the pieces of @p path from piece @p first on are covered by names of @p spelled, end to end.
bool tiles(std::string_view path, const std::vector<std::size_t>& at, std::size_t first,
           const std::unordered_set<std::string_view>& spelled) {
    std::vector<bool> reached(at.size(), false);
    reached[first] = true;
    for (std::size_t end = first + 1; end < at.size(); ++end)
        for (std::size_t from = first; from < end && !reached[end]; ++from)
            reached[end] = reached[from] && spelled.count(path.substr(at[from], at[end] - at[from] - 1)) != 0;
    return reached.back();
}

/// Whether the reader's file or own name holds the section name @p piece, underscores left out.
bool namedFor(std::string_view reader, std::string_view piece) {
    std::string s;
    for (const char c : piece)
        if (c != '_') s += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return reader.find(s) != std::string_view::npos;
}

bool isRemark(const std::string& name) { return name.rfind('_', 0) == 0 || name.rfind("//", 0) == 0; }

void collectUnknown(const nlohmann::json& node, const std::string& prefix, std::vector<std::string>& out) {
    for (const auto& [name, value] : node.items()) {
        if (isRemark(name)) continue;
        const std::string path = prefix + name;
        if (value.is_object()) collectUnknown(value, path + ".", out);
        else if (!isKnownConfigKey(path)) out.push_back(path);
    }
}

bool isOn(const nlohmann::json& v) {
    if (v.is_boolean()) return v.get<bool>();
    if (v.is_number()) return v.get<double>() != 0.0;
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        return !s.empty() && s != "off" && s != "none";
    }
    return !v.is_null() && !v.empty();
}

/// Short name to full path, as the calling thread's loads have used them.
std::map<std::string, std::string>& shortNames() {
    thread_local std::map<std::string, std::string> names;
    return names;
}

}  // namespace

bool isKnownConfigKey(std::string_view path) {
    const Table& t = table();
    if (t.all.count(path) != 0) return true;
    for (const std::string_view free : kFreeTables)   // the user chooses the names below these
        if (path.size() > free.size() + 1 && path[free.size()] == '.' && path.substr(0, free.size()) == free)
            return true;
    const std::vector<std::size_t> at = pieceStarts(path);
    const std::size_t n = at.size() - 1;   // pieces
    if (n < 2) return false;
    const auto readers = t.readers_of.find(path.substr(at[n - 1]));
    if (readers == t.readers_of.end()) return false;
    for (const int r : readers->second) {
        const auto& spelled = t.names[static_cast<std::size_t>(r)];
        for (std::size_t first = 0; first < n; ++first) {   // the sections before `first` are the reader's own
            if (first > 0 && !namedFor(kReaders[r], path.substr(at[first - 1], at[first] - at[first - 1] - 1))) break;
            if (tiles(path, at, first, spelled)) return true;
        }
    }
    return false;
}

std::vector<std::string> unknownConfigKeys(const nlohmann::json& root) {
    std::vector<std::string> out;
    if (root.is_object()) collectUnknown(root, "", out);
    return out;
}

std::vector<std::pair<std::string, std::string>> settingsWithoutTheirSwitch(
    const nlohmann::json& root, const std::vector<std::pair<std::string, std::string>>& short_names) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!root.is_object()) return out;
    for (const SwitchedSetting& s : kSwitchedSettings) {
        const nlohmann::json* value = detail::resolvePath(root, std::string(s.setting));
        if (value == nullptr || *value == nlohmann::json::parse(s.default_json)) continue;
        const nlohmann::json* main_switch = detail::resolvePath(root, std::string(s.main_switch));
        for (const auto& [short_name, path] : short_names)
            if (main_switch == nullptr && path == s.main_switch) main_switch = detail::resolvePath(root, short_name);
        if (main_switch != nullptr ? isOn(*main_switch) : s.switch_on_default) continue;
        out.emplace_back(s.setting, s.main_switch);
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> takeShortConfigNames() {
    std::vector<std::pair<std::string, std::string>> out(shortNames().begin(), shortNames().end());
    shortNames().clear();
    return out;
}

void detail::noteShortConfigName(const std::string& path, const std::string& short_name) {
    if (!path.empty() && path != short_name) shortNames().emplace(short_name, path);
}

}  // namespace GnssProcessor
