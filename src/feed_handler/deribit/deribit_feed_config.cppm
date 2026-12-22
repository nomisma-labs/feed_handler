// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/config.h>

export module nom.feed_handler:deribit_feed_config;

import std;
import nom.json_config;

export namespace nom::deribit
{
    struct connection_config
    {
        cfg_defaulted<cfg_string> endpoint{"wss://www.deribit.com/ws/api/v2"};
    };
    NOM_JCONFIG(connection_config, endpoint)

    struct feed_config
    {
        cfg_defaulted<connection_config> connection;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"book", "ticker", "trades"}};

        std::expected<void, std::string> validate() const
        {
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
} // namespace nom::deribit
