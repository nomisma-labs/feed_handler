# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: MIT
#
# One subdirectory per library (docs/kit/howto.md#a-library).

add_subdirectory(feed_handler)

nom_install_package(TARGETS feed_handler
    DEPENDENCIES "base 0.11.2" "market 0.1.1" "md 0.2.6" "sim_core 0.1.0" "simdjson 5.4" Boost ZLIB)
