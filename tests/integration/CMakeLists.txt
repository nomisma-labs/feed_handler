# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: MIT

# Integration checks for library usage and installation (docs/kit/howto.md#library-usage-integration-tests).

nom_library_usage_tests(library_usage)

if(nom_build_tests AND TARGET okx_feeder)
    find_package(Python 3.10 REQUIRED COMPONENTS Interpreter)
    add_test(NAME ${PROJECT_NAME}_okx_feeder_replay
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/okx_feeder_test.py
            $<TARGET_FILE:okx_feeder>)
    set_tests_properties(${PROJECT_NAME}_okx_feeder_replay PROPERTIES LABELS integration)
endif()
