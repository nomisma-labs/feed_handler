# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_lib(feed_handler IMPORT_STD
    MODULES feed_handler.cppm traits.cppm events.cppm file_feeder.cppm instrument_store.cppm
        ob/types.cppm ob/order_book.cppm ob/sim_ob_builder.cppm ob/sim_ob_validator.cppm
        okx/okx_feed_events.cppm okx/okx_feed_parser.cppm okx/okx_ob_builder.cppm
    SOURCES file_feeder.cpp ob/types.cpp ob/order_book.cpp
    PUBLIC_DEPS nom::base_headers nom::market nom::md Boost::headers simdjson::simdjson)

# The installed module interfaces also use the bundled Boost.Decimal headers.
target_include_directories(feed_handler SYSTEM PUBLIC
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/external/decimal/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/feed_handler/third_party>")
