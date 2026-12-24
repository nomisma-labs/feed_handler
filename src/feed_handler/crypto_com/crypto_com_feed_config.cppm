// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/config.h>

export module nom.feed_handler:crypto_com_feed_config;

import std;
import nom.json_config;
import :feed_handler_config;

export namespace nom::crypto_com
{
    struct connection_config
    {
        cfg_defaulted<cfg_string> endpoint{"wss://stream.crypto.com/exchange/v1/market"};
    };
    NOM_JCONFIG(connection_config, endpoint)

    struct feed_config
    {
        cfg_defaulted<connection_config> connection;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"ticker", "trade", "depth"}};

        std::expected<void, std::string> validate() const
        {
            return nom::detail::validate_channels(*channels);
        }
    };
    NOM_JCONFIG(feed_config, connection, channels)
} // namespace nom::crypto_com
