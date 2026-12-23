# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: MIT
#
# One subdirectory per library (docs/kit/howto.md#a-library).

add_subdirectory(market)
add_subdirectory(feed_handler)
add_subdirectory(sim_feed_handler)

nom_install_package(TARGETS market feed_handler sim_feed_handler
    DEPENDENCIES "base 0.11.1" "json_config 0.11.0" "fmt 12" "md 0.2.3" "simdjson 5.4" Boost ZLIB)
