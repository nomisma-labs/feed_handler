// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/config.h>

export module nom.feed_handler:htx_feed_config;

import std;
import nom.json_config;
import :feed_handler_config;

export namespace nom::htx
{
    struct connection_config
    {
        cfg_string endpoint;
    };
    NOM_JCONFIG(connection_config, endpoint)

    struct feed_config
    {
        connection_config connection;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"bbo", "trade.detail", "depth.step0"}};

        std::expected<void, std::string> validate() const
        {
            return nom::detail::validate_channels(*channels);
        }
    };
    NOM_JCONFIG(feed_config, connection, channels)
} // namespace nom::htx
