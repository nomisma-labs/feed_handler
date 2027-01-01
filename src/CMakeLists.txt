# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: MIT
#
# One subdirectory per library (docs/kit/howto.md#a-library).

add_subdirectory(market)
add_subdirectory(feed_handler)

nom_install_package(TARGETS market feed_handler
    DEPENDENCIES "assembly 0.6.3" "base 0.11.2" "json_config 0.11.1" "fmt 12" "md 0.2.6" "simdjson 5.4" Boost ZLIB)
