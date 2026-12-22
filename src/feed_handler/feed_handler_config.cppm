// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/config.h>

export module nom.feed_handler:feed_handler_config;

import std;
import nom.json_config;
import nom.market;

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

        std::expected<void, std::string> validate() const;
    };
    NOM_JCONFIG(feed_config, connection, channels)
} // namespace nom::okx

export namespace nom
{
    struct feed_handler_config
    {
        // Exchange names such as "okx_spot" and "okx_perp" are direct keys under "feed_handler".
        std::map<exchange, okx::feed_config> feeds;

        template <exchange Exchange> bool has_config() const noexcept
        {
            return feeds.contains(Exchange);
        }

        template <exchange Exchange> const auto& get_config() const
        {
            return feeds.at(Exchange);
        }

        auto begin() const noexcept
        {
            return feeds.begin();
        }

        auto end() const noexcept
        {
            return feeds.end();
        }

        std::expected<void, std::string> validate(std::span<const instrument> instruments) const;

        friend std::true_type nom_config_type(feed_handler_config*)
        {
            return {};
        }

        friend void to_json(nlohmann::json& document, const feed_handler_config& config)
        {
            document = nlohmann::json::object();
            for (const auto& [exchange, feed] : config.feeds)
                document[enum_to_string(exchange)] = feed;
        }

        friend void from_json(const nlohmann::json& document, feed_handler_config& config)
        {
            feed_handler_config parsed;
            for (const auto& [name, value] : document.get_ref<const nlohmann::json::object_t&>())
            {
                const auto exchange = to_exchange(name);
                if (exchange == nom::exchange::invalid)
                    throw std::invalid_argument("Unknown feed exchange: " + name);
                parsed.feeds.emplace(exchange, value.get<okx::feed_config>());
            }
            config = std::move(parsed);
        }
    };
} // namespace nom
