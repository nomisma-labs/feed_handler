# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_app(instrument_db IMPORT_STD SOURCES main.cpp DEPS nom::market nom::json_config)

if(nom_build_tests)
    add_test(NAME ${PROJECT_NAME}_instrument_db_example
        COMMAND instrument_db --config "${CMAKE_BINARY_DIR}/config/instrument_db/instrument_db.json")
    set_tests_properties(${PROJECT_NAME}_instrument_db_example PROPERTIES LABELS config)
endif()
