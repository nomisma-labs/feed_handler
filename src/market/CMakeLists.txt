# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_lib(market IMPORT_STD
    MODULES market.cppm exchange.cppm inst_id.cppm instrument.cppm symbol.cppm
    PUBLIC_DEPS nom::base_enum nom::json_config fmt::fmt)

nom_install_package(TARGETS market DEPENDENCIES "base 0.9" "json_config 0.9.1" "fmt 12")
