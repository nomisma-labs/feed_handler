# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

cmake_minimum_required(VERSION 4.4)
include(${CMAKE_CURRENT_LIST_DIR}/../../../cmake/kit/std_modules.cmake)
project(feed_handler_library_usage LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(LIBRARY_USAGE_MODE STREQUAL "package")
    find_package(feed_handler CONFIG REQUIRED)
else()
    include(FetchContent)
    FetchContent_Declare(feed_handler SOURCE_DIR ${LIBRARY_USAGE_SOURCE_DIR})
    FetchContent_MakeAvailable(feed_handler)
endif()

enable_testing()
add_executable(use_library use_library_test.cxx)
target_link_libraries(use_library PRIVATE nom::feed_handler)
nom_enable_std_modules(use_library)
add_test(NAME use_library COMMAND use_library --config "${CMAKE_CURRENT_SOURCE_DIR}/market.json")
