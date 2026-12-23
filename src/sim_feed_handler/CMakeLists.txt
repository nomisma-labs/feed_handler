# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_lib(sim_feed_handler IMPORT_STD
    MODULES sim_feed_handler.cppm sim_traits.cppm sim_feeder.cppm sim_exchange_feed_handler.cppm
    PUBLIC_DEPS nom::app nom::base_headers nom::core nom::feed_handler nom::market nom::md)
