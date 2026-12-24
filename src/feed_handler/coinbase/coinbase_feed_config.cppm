// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/config.h>

export module nom.feed_handler:coinbase_feed_config;

import std;
import nom.json_config;
import :feed_handler_config;

export namespace nom::coinbase
{
    struct spot_connection_config
    {
        cfg_defaulted<cfg_string> endpoint{"wss://ws-feed.exchange.coinbase.com"};
    };
    NOM_JCONFIG(spot_connection_config, endpoint)

    struct spot_feed_config
    {
        cfg_defaulted<spot_connection_config> connection;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"heartbeat", "ticker", "matches", "level2_batch"}};

        std::expected<void, std::string> validate() const
        {
            return nom::detail::validate_channels(*channels);
        }
    };
    NOM_JCONFIG(spot_feed_config, connection, channels)

    struct perp_connection_config
    {
        cfg_defaulted<cfg_string> endpoint{"wss://streams.drb.coinbase.com/ws/api/v2"};
    };
    NOM_JCONFIG(perp_connection_config, endpoint)

    struct perp_feed_config
    {
        cfg_defaulted<perp_connection_config> connection;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"book", "ticker", "trades"}};

        std::expected<void, std::string> validate() const
        {
            return nom::detail::validate_channels(*channels);
        }
    };
    NOM_JCONFIG(perp_feed_config, connection, channels)
} // namespace nom::coinbase
