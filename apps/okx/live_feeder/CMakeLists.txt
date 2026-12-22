# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_app(live_feeder IMPORT_STD SOURCES main.cpp DEPS nom::app nom::asio_comm nom::core nom::feed_handler nom::market)
