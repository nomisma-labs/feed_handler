# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: MIT

# Integration checks for library usage and installation (docs/kit/howto.md#library-usage-integration-tests).

nom_library_usage_tests(library_usage)

if(nom_build_tests AND TARGET sim_feeder)
    find_package(Python 3.10 REQUIRED COMPONENTS Interpreter)
    add_test(NAME ${PROJECT_NAME}_sim_feeder
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/sim_feeder_test.py
            $<TARGET_FILE:sim_feeder>)
    set_tests_properties(${PROJECT_NAME}_sim_feeder PROPERTIES LABELS integration TIMEOUT 30)
endif()

if(nom_build_tests AND TARGET okx_feed_replay)
    find_package(Python 3.10 REQUIRED COMPONENTS Interpreter)
    add_test(NAME ${PROJECT_NAME}_okx_feed_replay
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/okx_feed_replay_test.py
            $<TARGET_FILE:okx_feed_replay>)
    set_tests_properties(${PROJECT_NAME}_okx_feed_replay PROPERTIES LABELS integration)
endif()

if(nom_build_tests AND TARGET deribit_feed_replay)
    find_package(Python 3.10 REQUIRED COMPONENTS Interpreter)
    add_test(NAME ${PROJECT_NAME}_deribit_feed_replay
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/deribit_feed_replay_test.py
            $<TARGET_FILE:deribit_feed_replay>)
    set_tests_properties(${PROJECT_NAME}_deribit_feed_replay PROPERTIES LABELS integration)
endif()

foreach(market IN ITEMS coinbase crypto_com htx)
    if(nom_build_tests AND TARGET ${market}_feed_replay)
        find_package(Python 3.10 REQUIRED COMPONENTS Interpreter)
        add_test(NAME ${PROJECT_NAME}_${market}_feed_replay
            COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/market_replay_test.py
                $<TARGET_FILE:${market}_feed_replay>)
        set_tests_properties(${PROJECT_NAME}_${market}_feed_replay PROPERTIES LABELS integration)
    endif()
endforeach()

if(nom_build_tests AND TARGET live_feeder)
    find_package(Python 3.10 REQUIRED COMPONENTS Interpreter)
    find_program(openssl_executable openssl REQUIRED)
    add_test(NAME ${PROJECT_NAME}_live_feeder
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/live_feeder_test.py
            $<TARGET_FILE:live_feeder> ${openssl_executable})
    set_tests_properties(${PROJECT_NAME}_live_feeder PROPERTIES LABELS integration TIMEOUT 30)
    add_test(NAME ${PROJECT_NAME}_live_markets
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/live_markets_test.py
            $<TARGET_FILE:live_feeder> ${openssl_executable} ${NOM_GEN_CONFIG_DIR})
    set_tests_properties(${PROJECT_NAME}_live_markets PROPERTIES LABELS integration TIMEOUT 30)
endif()
