# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

find_package(ZLIB REQUIRED)

nom_lib(feed_handler IMPORT_STD
    MODULES feed_handler.cppm traits.cppm ob_events.cppm sim/file_feeder.cppm instrument_store.cppm
        sim/sim_feed_handler.cppm sim/sim_feed_handler_config.cppm sim/sim_pacer.cppm sim/sim_traits.cppm
        sim/sim_feed_handler_bridge.cppm sim/sim_exchange_feed_handler.cppm
        feed_handler_config.cppm detail/feed_handler_bridge.cppm detail/feeds_holder.cppm detail/file_feed_stream.cppm
        ob/types.cppm ob/order_book.cppm ob/sim/sim_ob_builder.cppm ob/sim/sim_ob_validator.cppm
        detail/subscriber_context.cppm
        crypto_com/crypto_com_feed_events.cppm crypto_com/crypto_com_feed_parser.cppm crypto_com/crypto_com_ob_builder.cppm
        crypto_com/crypto_com_feed_config.cppm crypto_com/crypto_com_md_subscriber.cppm crypto_com/crypto_com_feed_handler.cppm
        htx/htx_feed_events.cppm htx/htx_feed_parser.cppm htx/htx_ob_builder.cppm
        htx/htx_feed_config.cppm htx/htx_md_subscriber.cppm htx/htx_feed_handler.cppm
        coinbase/coinbase_feed_events.cppm coinbase/coinbase_feed_parser.cppm coinbase/coinbase_ob_builder.cppm
        coinbase/coinbase_feed_config.cppm coinbase/coinbase_md_subscriber.cppm coinbase/coinbase_feed_handler.cppm
        deribit/deribit_feed_events.cppm deribit/deribit_feed_parser.cppm deribit/deribit_ob_builder.cppm
        deribit/deribit_feed_config.cppm deribit/deribit_md_subscriber.cppm deribit/deribit_feed_handler.cppm
        okx/okx_feed_events.cppm okx/okx_feed_parser.cppm okx/okx_ob_builder.cppm
        okx/okx_feed_config.cppm okx/okx_md_subscriber.cppm okx/okx_feed_handler.cppm
    SOURCES feed_handler_config.cpp detail/file_feed_stream.cpp sim/file_feeder.cpp ob/types.cpp ob/order_book.cpp
    PUBLIC_DEPS nom::base_headers nom::market nom::md Boost::headers simdjson::simdjson ZLIB::ZLIB)

# The installed module interfaces also use the bundled Boost.Decimal headers.
target_include_directories(feed_handler SYSTEM PUBLIC
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/external/decimal/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/feed_handler/third_party>")
