/**
 * @file test_ocean_grid_path.cpp
 * @brief Where the ocean tide loading grid is read from (`data_download.nc_path`): in internal mode a
 *        relative path is read under the data root, so a starting configuration finds the grid on any
 *        machine and from any working folder.
 *
 * Covered:
 *   - internal mode: a relative path is taken under `files.internal_data_root`, an absolute one as
 *     written, and an absent or empty one stays empty (no grid is taken that was not asked for);
 *   - production mode: the path as written;
 *   - the four starting configurations name the grid of their data root and no folder of their own.
 * Not covered here: the reading of the grid itself (test_otl_grid_translation.cpp,
 * test_otl_grid_check.cpp).
 */

#include <gtest/gtest.h>

#include "config/GnssConfig.hpp"
#include "logging/LogManager.hpp"
#include "support/TestTempDir.hpp"   // per-process, per-test scratch directory

#include <filesystem>
#include <fstream>
#include <string>

using namespace GnssProcessor;
namespace fs = std::filesystem;

namespace {

/// The grid's path as the loader keeps it, from a configuration with the given data source and
/// `data_download` object on the data root @p root.
fs::path gridPath(const fs::path& root, const std::string& data_source, const std::string& data_download) {
    const fs::path path = gnss_test::tempDir() / "config.json";
    std::ofstream(path) << R"({"data_source": ")" << data_source << R"(", "files": {"internal_data_root": ")"
                        << root.generic_string() << R"("}, "processing": {"mode": "ppp"}, "data_download": )"
                        << data_download << "}";
    LogManager log;
    GnssConfig cfg;
    EXPECT_TRUE(cfg.loadFromJson(path, log));
    return cfg.getDownloadConfig().nc_path;
}

/// The data root of the cases, in the form the loader keeps it.
fs::path dataRoot() {
    const fs::path root = gnss_test::tempDir() / "data";
    fs::create_directories(root);
    return fs::weakly_canonical(root);
}

} // namespace

TEST(OceanGridPathTest, InternalModeReadsARelativePathUnderTheDataRoot) {
    const fs::path root = dataRoot();
    EXPECT_EQ(gridPath(root, "internal", R"({"nc_path": "static/nc/EOT20_load.nc"})"),
              root / "static" / "nc" / "EOT20_load.nc");
}

TEST(OceanGridPathTest, AnAbsolutePathIsKeptAsWritten) {
    const fs::path root = dataRoot();
    const fs::path grid = fs::weakly_canonical(gnss_test::tempDir()) / "elsewhere" / "EOT20_load.nc";
    EXPECT_EQ(gridPath(root, "internal", R"({"nc_path": ")" + grid.generic_string() + R"("})"), grid);
}

TEST(OceanGridPathTest, NoPathTakesNoGridEvenWithOneUnderTheDataRoot) {
    const fs::path root = dataRoot();
    fs::create_directories(root / "static" / "nc");
    std::ofstream(root / "static" / "nc" / "EOT20_load.nc") << "placeholder\n";
    EXPECT_TRUE(gridPath(root, "internal", "{}").empty());
    EXPECT_TRUE(gridPath(root, "internal", R"({"nc_path": ""})").empty());
}

TEST(OceanGridPathTest, ProductionModeKeepsTheRelativePathAsWritten) {
    EXPECT_EQ(gridPath(dataRoot(), "production", R"({"nc_path": "nc/EOT20_load.nc"})"), fs::path("nc/EOT20_load.nc"));
}

TEST(OceanGridPathTest, TheStartingConfigurationsReadTheGridOfTheirDataRoot) {
    for (const char* name : { "ppp_internal.json", "ppp_rtk_internal.json", "ppp_start_dual.json", "ppp_rtk_start.json" }) {
        SCOPED_TRACE(name);
        LogManager log;
        GnssConfig cfg;
        ASSERT_TRUE(cfg.loadFromJson(fs::path(GNSS_PROJECT_ROOT) / "config" / name, log));
        EXPECT_TRUE(cfg.getModelCorrections().enable_ocean_tide_loading);
        EXPECT_EQ(cfg.getDownloadConfig().nc_path, cfg.getInternalDataRoot() / "static" / "nc" / "EOT20_load.nc");
    }
}
