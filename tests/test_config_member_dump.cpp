/**
 * @file test_config_member_dump.cpp
 * @brief The member dump of a loaded configuration (tests/support/ConfigDump.hpp) over the
 *        configuration files of the repository, and the properties that make it a proof tool.
 *
 * The loader decides more than it reads (it refuses, clamps, derives and forces values), so a
 * change to the loader is proved by comparing the loaded objects, member by member, before and
 * after.  The dump is that comparison's text form.  Locked here:
 *
 *  1. Every JSON file under config/golden/, and a fixed sample of the files directly under
 *     config/ (one PPP, one baseline and one network configuration, kDefaultSample), is loaded
 *     and dumped, one parametrized case per file (ConfigMemberDumpFile, instantiated as Files,
 *     so the shards of a sharded run spread the files).  With the environment variable
 *     GNSS_CONFIG_DUMP_ALL set to a non-empty value, every JSON file directly under config/ is
 *     covered instead of the sample.  When GNSS_CONFIG_DUMP_DIR is set, one text file per
 *     configuration is written there (two builds are then compared with a text diff); otherwise
 *     the files go to the case's temporary folder.  A file that does not load writes
 *     <dump name>.not_loaded.txt with the reason in place of its dump and is printed, not
 *     failed: only the three reference configurations must load (and they must be among the
 *     files: ConfigMemberDump.TheReferenceConfigurationsAreAmongTheFiles).  Each dump has one
 *     "name=value" line per member, sorted, with no name twice.
 *  2. Two loads of one file give the same text, so a difference between two dumps is a
 *     difference of the loaded objects and never noise of the loader or of the dump (in the
 *     same per-file case as 1: the case loads its file twice).
 *  3. The reference configuration's dump is large (more than 500 lines) and lists every
 *     station, so the generated member list is in use.
 *  4. Changing one plain key in a copy of the reference configuration changes exactly the line
 *     of the member that key sets, with the value printed in full precision.
 *
 * Comparing two builds over every configuration file: run each build's test program with both
 * variables set, for example
 *     set GNSS_CONFIG_DUMP_ALL=1
 *     set GNSS_CONFIG_DUMP_DIR=D:\dumps\before      (then D:\dumps\after for the other build)
 *     gnss_tests.exe --gtest_filter=Files/ConfigMemberDumpFile.*
 * and diff the two folders.
 *
 * Runtime.  A load of a field configuration (the field reference, its BeiDou and GPS-only
 * lineages and their day files) parses the whole station registry (about 28 MB of JSON under
 * data/static/sif, ocean tide loading from the registry), about 13 s in Debug; the other files
 * load in a fraction of a second.  Cases 1 to 3 load the committed files as they are on disk:
 * the per-file case loads its file twice (its dump, then a second, fresh load to compare), and
 * case 3 reads the process's first load of the two reference files.  The per-file cases were one
 * case each over all files until 2026-12-06 (270 s and 137 s in Debug, the longest cases of the
 * suite); one case per file lets the shards spread them.  Case 4 loads its base and its
 * edited copies with the registry cut to the roster (tests/support/ReferenceConfigCache.hpp),
 * the same for all of them, so the cut moves no line between them.
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "config/NetworkConfigTypes.hpp"
#include "logging/LogManager.hpp"
#include "support/ConfigDump.hpp"      // gnss_test::configMemberDump
#include "support/ReferenceConfigCache.hpp"  // case 4: the reference parsed once, registry cut
#include "support/TestTempDir.hpp"     // per-process, per-test scratch directory

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace GnssProcessor;

namespace {

/// The three reference configurations (the starting point of every network run); each must load.
const std::vector<std::string> kReferenceConfigs = {
    "golden/golden_field_refound.json",
    "golden/golden_sim_refound.json",
    "golden/golden_field_bds_refound.json",
};

/// A configuration file and the label it is reported under ("ppp_internal.json",
/// "golden/golden_sim_refound.json").
struct ConfigFile {
    fs::path path;
    std::string label;
};

/// The fixed sample of config/ that a default run covers beside config/golden/: one file of each
/// processing family (PPP, baseline, network).  A missing name is simply absent from the set.
const std::set<std::string> kDefaultSample = {
    "ppp_internal.json",
    "baseline_single.json",
    "ppp_rtk_network_internal.json",
};

/// True when GNSS_CONFIG_DUMP_ALL is set to a non-empty value: every file under config/.
bool dumpAll() {
    const char* a = std::getenv("GNSS_CONFIG_DUMP_ALL");
    return a != nullptr && *a != '\0';
}

/// The *.json files under config/golden/ and, directly under config/, every file when
/// GNSS_CONFIG_DUMP_ALL is set or else the fixed sample kDefaultSample; in label order.
std::vector<ConfigFile> configFiles() {
    const fs::path root = fs::path(GNSS_PROJECT_ROOT) / "config";
    const bool all = dumpAll();
    std::vector<ConfigFile> out;
    for (const auto& [dir, prefix] : {std::make_pair(root, std::string()),
                                      std::make_pair(root / "golden", std::string("golden/"))}) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (!e.is_regular_file() || e.path().extension() != ".json") continue;
            const std::string name = e.path().filename().string();
            if (prefix.empty() && !all && kDefaultSample.count(name) == 0) continue;
            out.push_back({e.path(), prefix + name});
        }
    }
    std::sort(out.begin(), out.end(),
              [](const ConfigFile& a, const ConfigFile& b) { return a.label < b.label; });
    return out;
}

/// A file is printed by its label (GoogleTest's listing and failure messages).
void PrintTo(const ConfigFile& f, std::ostream* os) { *os << f.label; }

/// Load @p path into @p cfg; on failure @p why says how it failed (false return or exception).
bool loadQuiet(const fs::path& path, GnssConfig& cfg, std::string& why) {
    try {
        LogManager log;
        if (cfg.loadFromJson(path, log)) return true;
        why = "loadFromJson returned false";
    } catch (const std::exception& e) {
        why = std::string("loadFromJson threw: ") + e.what();
    } catch (...) {
        why = "loadFromJson threw a non-standard exception";
    }
    return false;
}

/// The dump of the file at @p path, or an empty string when it does not load.
std::string dumpOf(const fs::path& path, std::string& why) {
    auto cfg = std::make_unique<GnssConfig>();
    if (!loadQuiet(path, *cfg, why)) return {};
    return gnss_test::configMemberDump(*cfg);
}

/// The first load of one committed file in this process: the configuration, its dump, and why it
/// did not load (empty dump).
struct FirstLoad {
    std::shared_ptr<const GnssConfig> cfg;   ///< null when the file did not load
    std::string dump;
    std::string why;
};

/// The first load of the file at @p path, made once per process and shared by the cases (the
/// file is read from disk unchanged).  Case 2 compares it with a second, fresh load.
const FirstLoad& firstLoad(const fs::path& path) {
    static std::map<std::string, FirstLoad> cache;
    const std::string key = path.generic_string();
    auto it = cache.find(key);
    if (it == cache.end()) {
        FirstLoad f;
        auto cfg = std::make_shared<GnssConfig>();
        if (loadQuiet(path, *cfg, f.why)) {
            f.dump = gnss_test::configMemberDump(*cfg);
            f.cfg = std::move(cfg);
        }
        it = cache.emplace(key, std::move(f)).first;
    }
    return it->second;
}

/// The output folder: GNSS_CONFIG_DUMP_DIR when set, else the test's temporary folder.
fs::path dumpDir() {
    if (const char* d = std::getenv("GNSS_CONFIG_DUMP_DIR")) {
        if (*d) {
            const fs::path p(d);
            std::error_code ec;
            fs::create_directories(p, ec);
            return p;
        }
    }
    return gnss_test::tempDir();
}

/// The dump file name of a label: "golden/x.json" becomes "golden__x.txt".
std::string dumpFileName(const std::string& label) {
    std::string s = label.substr(0, label.size() - std::string(".json").size());
    std::string out;
    for (const char c : s) {
        if (c == '/') out += "__";
        else out += c;
    }
    return out + ".txt";
}

void writeText(const fs::path& p, const std::string& text) {
    std::ofstream f(p, std::ios::binary);
    f << text;
}

/// The lines of a dump, in order.
std::vector<std::string> linesOf(const std::string& dump) {
    std::vector<std::string> out;
    std::istringstream in(dump);
    std::string line;
    while (std::getline(in, line)) out.push_back(line);
    return out;
}

/// A dump as name -> value (the name ends at the first '=': no name contains one).
std::map<std::string, std::string> membersOf(const std::string& dump) {
    std::map<std::string, std::string> out;
    for (const std::string& l : linesOf(dump)) {
        const std::size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        out[l.substr(0, eq)] = l.substr(eq + 1);
    }
    return out;
}

/// The members whose line differs between two dumps, with the value in @p b ("<absent>" when
/// the member is in @p a only).
std::map<std::string, std::string> changedMembers(const std::string& a, const std::string& b) {
    const auto ma = membersOf(a);
    const auto mb = membersOf(b);
    std::map<std::string, std::string> out;
    for (const auto& [name, value] : mb) {
        const auto it = ma.find(name);
        if (it == ma.end() || it->second != value) out[name] = value;
    }
    for (const auto& [name, value] : ma)
        if (mb.find(name) == mb.end()) out[name] = "<absent>";
    return out;
}

/// The reference configuration as JSON (comments allowed, as the loader allows them), parsed
/// once per process, with its station registry cut to its roster (ReferenceConfigCache.hpp).
/// Case 4 loads the base and every edit with the same cut registry, so the cut moves no line
/// between them.
nlohmann::json referenceJson() {
    return gnss_test::referenceConfigWithRosterStationInfo("golden/golden_field_refound.json");
}

/// The dump of @p j written to @p path (one path for the base and the edited copy, so a member
/// that depended on the file's location could not show up as a change).
std::string dumpOfJson(const nlohmann::json& j, const fs::path& path) {
    writeText(path, j.dump(2));
    std::string why;
    const std::string d = dumpOf(path, why);
    EXPECT_FALSE(d.empty()) << path << ": " << why;
    return d;
}

}  // namespace

// ---------------------------------------------------------------------------
//  1 and 2. Each configuration file is loaded and dumped, then loaded again to the same text
// ---------------------------------------------------------------------------

/// One configuration file per case (the files of configFiles(), listed when the cases register).
class ConfigMemberDumpFile : public ::testing::TestWithParam<ConfigFile> {};

TEST_P(ConfigMemberDumpFile, IsLoadedDumpedAndLoadedAgainToTheSameText) {
    const ConfigFile& f = GetParam();
    const bool reference =
        std::find(kReferenceConfigs.begin(), kReferenceConfigs.end(), f.label) != kReferenceConfigs.end();
    const fs::path out_dir = dumpDir();

    // 1. Loaded and dumped; a file that does not load is recorded and printed, and fails only when
    //    it is one of the three reference configurations.
    const FirstLoad& first = firstLoad(f.path);
    const std::string& dump = first.dump;
    if (dump.empty()) {
        writeText(out_dir / (dumpFileName(f.label) + ".not_loaded.txt"), f.label + ": " + first.why + "\n");
        std::cout << "[ConfigMemberDump] not loaded: " << f.label << ": " << first.why << "\n";
        RecordProperty("loaded", 0);
        EXPECT_FALSE(reference) << f.label << " did not load: " << first.why;
        return;
    }
    writeText(out_dir / dumpFileName(f.label), dump);
    RecordProperty("loaded", 1);

    // One "name=value" line per member, sorted, no name twice.
    const std::vector<std::string> lines = linesOf(dump);
    EXPECT_TRUE(std::is_sorted(lines.begin(), lines.end())) << f.label;
    std::set<std::string> names;
    for (const std::string& l : lines) {
        const std::size_t eq = l.find('=');
        ASSERT_NE(eq, std::string::npos) << f.label << ": line without '=': " << l;
        ASSERT_GT(eq, 0u) << f.label << ": line without a name: " << l;
        EXPECT_TRUE(names.insert(l.substr(0, eq)).second)
            << f.label << ": member printed twice: " << l.substr(0, eq);
    }

    // 2. A second, fresh load gives the same text.
    std::string why2;
    const std::string second = dumpOf(f.path, why2);
    ASSERT_FALSE(second.empty()) << f.label << " loaded once and then failed: " << why2;
    if (dump == second) return;
    std::string diff;
    for (const auto& [name, value] : changedMembers(dump, second))
        diff += "  " + name + " -> " + value + "\n";
    ADD_FAILURE() << f.label << ": two loads differ in\n" << diff;
}

/// The case name of a file: its label with every character outside [A-Za-z0-9] replaced by '_'
/// ("golden/golden_sim_refound.json" becomes "golden_golden_sim_refound_json").
static std::string configFileCaseName(const ::testing::TestParamInfo<ConfigFile>& info) {
    std::string out = info.param.label;
    for (char& c : out) {
        const bool keep = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        if (!keep) c = '_';
    }
    return out;
}

INSTANTIATE_TEST_SUITE_P(Files, ConfigMemberDumpFile, ::testing::ValuesIn(configFiles()), configFileCaseName);
// No file found leaves the suite without cases; the case below then fails, so gtest's own
// "uninstantiated" report is not needed as well.
GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(ConfigMemberDumpFile);

/// The three reference configurations are among the files the per-file cases cover (the per-file
/// case then requires each to load).
TEST(ConfigMemberDump, TheReferenceConfigurationsAreAmongTheFiles) {
    const std::vector<ConfigFile> files = configFiles();
    ASSERT_FALSE(files.empty()) << "no configuration file found under " << GNSS_PROJECT_ROOT;
    for (const std::string& ref : kReferenceConfigs) {
        const bool found = std::any_of(files.begin(), files.end(),
                                       [&](const ConfigFile& f) { return f.label == ref; });
        EXPECT_TRUE(found) << ref << " is not among the configuration files";
    }
}

// ---------------------------------------------------------------------------
//  3. The reference dump is large and lists every station
// ---------------------------------------------------------------------------

TEST(ConfigMemberDump, TheReferenceDumpHasMoreThan500LinesAndEveryStation) {
    for (const std::string& ref : {std::string("golden_field_refound.json"),
                                   std::string("golden_sim_refound.json")}) {
        const fs::path path = fs::path(GNSS_PROJECT_ROOT) / "config" / "golden" / ref;
        const FirstLoad& first = firstLoad(path);
        ASSERT_TRUE(first.cfg != nullptr) << ref << ": " << first.why;
        const GnssConfig* cfg = first.cfg.get();
        const std::string& dump = first.dump;
        const std::vector<std::string> lines = linesOf(dump);
        EXPECT_GT(lines.size(), 500u) << ref;

        const auto members = membersOf(dump);
        const auto& stations = cfg->getNetworkConfig().stations;
        ASSERT_GT(stations.size(), 1u) << ref;
        const auto size_it = members.find("getNetworkConfig.stations.size");
        ASSERT_NE(size_it, members.end()) << ref;
        EXPECT_EQ(size_it->second, std::to_string(stations.size())) << ref;
        for (std::size_t i = 0; i < stations.size(); ++i) {
            const std::string key = "getNetworkConfig.stations[" + std::to_string(i) + "].name";
            const auto it = members.find(key);
            ASSERT_NE(it, members.end()) << ref << ": " << key;
            EXPECT_EQ(it->second, stations[i].name) << ref << ": " << key;
        }
        // A plain member read straight from the file, as a spot check of the getter lines.
        const auto mode = members.find("getProcessingMode");
        ASSERT_NE(mode, members.end()) << ref;
        EXPECT_EQ(mode->second, std::to_string(static_cast<long long>(cfg->getProcessingMode())));
    }
}

// ---------------------------------------------------------------------------
//  4. One plain key changes exactly the line of its member
// ---------------------------------------------------------------------------

TEST(ConfigMemberDump, ChangingOnePlainKeyChangesExactlyTheLineOfItsMember) {
    struct Edit {
        const char* what;
        std::function<void(nlohmann::json&)> apply;
        const char* member;   ///< the dump name of the member the key sets
        const char* value;    ///< its dump text after the edit
    };
    const std::vector<Edit> edits = {
        // A floating-point member of the network struct; 0.1 shows the 17 significant digits.
        {"network.epoch_sync_tolerance_s = 0.1",
         [](nlohmann::json& j) { j["network"]["epoch_sync_tolerance_s"] = 0.1; },
         "getNetworkConfig.epoch_sync_tolerance_s", "0.10000000000000001"},
        // A bool member of the network struct, absent from the file (default false).
        {"network.product_flush_per_epoch = true",
         [](nlohmann::json& j) { j["network"]["product_flush_per_epoch"] = true; },
         "getNetworkConfig.product_flush_per_epoch", "true"},
        // A floating-point member of the configuration class, read through its getter.
        {"processing.elevation_mask_deg = 12.5",
         [](nlohmann::json& j) { j["processing"]["elevation_mask_deg"] = 12.5; },
         "getElevationMaskDeg", "12.5"},
    };

    const nlohmann::json base_json = referenceJson();
    const fs::path path = gnss_test::tempPath("reference_copy.json");
    const std::string base = dumpOfJson(base_json, path);
    ASSERT_FALSE(base.empty());

    for (const Edit& e : edits) {
        nlohmann::json j = base_json;
        e.apply(j);
        const std::string edited = dumpOfJson(j, path);
        ASSERT_FALSE(edited.empty()) << e.what;
        const auto changed = changedMembers(base, edited);
        std::string listed;
        for (const auto& [name, value] : changed) listed += "  " + name + "=" + value + "\n";
        ASSERT_EQ(changed.size(), 1u) << e.what << " changed:\n" << listed;
        EXPECT_EQ(changed.begin()->first, e.member) << e.what;
        EXPECT_EQ(changed.begin()->second, e.value) << e.what;
    }
}
