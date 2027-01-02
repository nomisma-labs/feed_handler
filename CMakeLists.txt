# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: MIT

cmake_minimum_required(VERSION 4.4)

include(cmake/kit/std_modules.cmake)

# The version lives only here; releases are tagged v<version> (docs/kit/build.md#versioning).
project(feed_handler
    VERSION 0.18.0
    DESCRIPTION "C++ market-data feed handlers for Nomisma"
    LANGUAGES CXX)

include(cmake/kit/nom_kit.cmake)
nom_project_options()
nom_find_boost()

if(nom_install)
    include(GNUInstallDirs)
    install(FILES ${PROJECT_SOURCE_DIR}/LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${PROJECT_NAME})
    # The parser partition includes simdjson's DOM headers when consumers compile their own module interfaces.
    install(DIRECTORY external/simdjson/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(FILES external/simdjson/LICENSE external/simdjson/LICENSE-MIT
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/simdjson)
endif()

nom_require_submodule(external/md)
nom_require_submodule(external/market)
nom_require_submodule(external/sim_core)
nom_require_submodule(external/simdjson)
set(SIMDJSON_INSTALL ${nom_install})
set(SIMDJSON_SINGLEHEADER OFF)
FetchContent_Declare(md SOURCE_DIR ${PROJECT_SOURCE_DIR}/external/md)
FetchContent_Declare(market SOURCE_DIR ${PROJECT_SOURCE_DIR}/external/market)
FetchContent_Declare(sim_core SOURCE_DIR ${PROJECT_SOURCE_DIR}/external/sim_core)
FetchContent_Declare(simdjson SOURCE_DIR ${PROJECT_SOURCE_DIR}/external/simdjson SYSTEM)
FetchContent_MakeAvailable(md market sim_core simdjson)

# Discover Catch2 before any code directory can register an inline test suite.
if(nom_build_tests)
    enable_testing()
    nom_find_catch2()
endif()

add_subdirectory(src)

if(nom_build_apps)
    add_subdirectory(apps)
endif()

if(nom_build_tests)
    add_subdirectory(tests)
endif()
