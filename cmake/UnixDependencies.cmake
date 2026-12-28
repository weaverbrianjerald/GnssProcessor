# Third-party packages on Linux (included by the top-level CMakeLists.txt when the
# platform is not Windows).
#
# Packages are found through CMAKE_PREFIX_PATH, which names the directory they were
# installed into.  The versions of the Windows build (vcpkg.json) are the ones to
# install: another Eigen version changes the arithmetic of the kernels.
# Recipe: docs/onboarding/linux_build.md.
#
# Targets this file guarantees: Eigen3::Eigen, spdlog::spdlog, nlohmann_json::nlohmann_json,
# GTest::GTest, GTest::Main, CURL::libcurl, ZLIB::ZLIB, Threads::Threads, netCDF::netcdf.

find_package(Threads REQUIRED)
find_package(Eigen3 3.4 REQUIRED NO_MODULE)
find_package(spdlog REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(GTest REQUIRED)
find_package(CURL REQUIRED)
find_package(ZLIB REQUIRED)

# netCDF installs a CMake package only when it was itself built with CMake.  Cluster
# modules are often autotools or Spack builds, which provide nc-config instead.
find_package(netCDF CONFIG QUIET)
if(NOT TARGET netCDF::netcdf)
    find_program(NC_CONFIG_EXECUTABLE nc-config)
    if(NC_CONFIG_EXECUTABLE)
        execute_process(COMMAND ${NC_CONFIG_EXECUTABLE} --prefix
                        OUTPUT_VARIABLE NC_CONFIG_PREFIX OUTPUT_STRIP_TRAILING_WHITESPACE)
    endif()
    find_path(NETCDF_INCLUDE_DIR netcdf.h HINTS "${NC_CONFIG_PREFIX}/include")
    find_library(NETCDF_LIBRARY netcdf HINTS "${NC_CONFIG_PREFIX}/lib" "${NC_CONFIG_PREFIX}/lib64")
    if(NOT NETCDF_INCLUDE_DIR OR NOT NETCDF_LIBRARY)
        message(FATAL_ERROR "netCDF-C not found: load its module, or add its prefix to CMAKE_PREFIX_PATH")
    endif()
    add_library(netCDF::netcdf UNKNOWN IMPORTED)
    set_target_properties(netCDF::netcdf PROPERTIES
        IMPORTED_LOCATION "${NETCDF_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${NETCDF_INCLUDE_DIR}")
    message(STATUS "netCDF: ${NETCDF_LIBRARY}")
endif()
