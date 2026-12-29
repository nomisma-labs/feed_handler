# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_app(live_feeder IMPORT_STD SOURCES main.cpp DEPS nom::app nom::asio_comm nom::core nom::feed_handler nom::market)

nom_jcfg_generate(live_feeder SOURCE live_feeder_jcfg.json BUILD_WITH_APP)
nom_jcfg_test(live_feeder okx)
nom_jcfg_test(live_feeder deribit)
nom_jcfg_test(live_feeder coinbase)
nom_jcfg_test(live_feeder crypto_com)
nom_jcfg_test(live_feeder htx)
