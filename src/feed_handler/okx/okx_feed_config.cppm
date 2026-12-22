// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/config.h>

export module nom.feed_handler:okx_feed_config;

import std;
import nom.json_config;

export namespace nom::okx
{
    struct connection_config
    {
        cfg_defaulted<cfg_string> endpoint{"wss://ws.okx.com/ws/v5/public"};
        cfg_defaulted<cfg_uint> heartbeat_sec{20}; // 0 disables the OKX text ping and pong timeout.
    };
    NOM_JCONFIG(connection_config, endpoint, heartbeat_sec)

    struct feed_config
    {
        cfg_defaulted<connection_config> connection;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"books", "tickers", "trades"}};

        std::expected<void, std::string> validate() const
        {
            if (*connection->heartbeat_sec >= 30)
                return std::unexpected("/connection/heartbeat_sec must be 0 (disabled) or 1..29");
            if (channels->empty())
                return std::unexpected("/channels must be nonempty");
            std::unordered_set<std::string_view> seen;
            for (const auto& channel : *channels)
            {
                if (!seen.insert(channel).second)
                    return std::unexpected("/channels: duplicate channel " + channel);
            }
            return {};
        }
    };
    NOM_JCONFIG(feed_config, connection, channels)
} // namespace nom::okx
