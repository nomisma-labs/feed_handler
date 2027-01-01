# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_lib(market IMPORT_STD
    MODULES market.cppm decimal.cppm exchange.cppm inst_id.cppm instrument.cppm instrument_store.cppm side.cppm symbol.cppm
    SOURCES decimal.cpp
    PUBLIC_DEPS nom::assembly nom::base_headers nom::json_config Boost::headers fmt::fmt)

# The installed module interfaces also use the bundled Boost.Decimal headers.
target_include_directories(market SYSTEM PUBLIC
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/external/decimal/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/market/third_party>")
