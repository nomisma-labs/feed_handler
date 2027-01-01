// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/nlohmann_json.h>

export module nom.feed_handler:sim_feed_handler_config;

import std;
import nom.core;
import nom.market;
import :feed_handler_config;
import :sim_traits;

export namespace nom::sim
{
    struct feed_handler_config : nom::feed_handler_config
    {
        // Whole minutes or hours from the first receive timestamp, e.g. "15m" or "2h".
        cfg_optional<cfg_string> stop_after;
        // Absent or null replays at full speed. 1.0 follows the recorded receive times.
        cfg_optional<cfg_double> run_speed;

        std::expected<void, std::string> validate(std::span<const instrument> instruments) const
        {
            if (const auto result = nom::feed_handler_config::validate(instruments); !result)
                return result;
            if (feeds.empty())
                return std::unexpected(": at least one symbol is required");
            if (run_speed && (!std::isfinite(run_speed->get()) || *run_speed <= 0))
                return std::unexpected("/run_speed: expected a finite positive number");
            for (const auto& [exchange, raw] : feeds)
            {
                const auto name = enum_to_string(exchange);
                if (!detail::available_feeds::contains(exchange))
                    return std::unexpected(std::format("/{}: unsupported simulated feed", name));
                const auto symbols = raw.get<cfg_map<cfg_path>>();
                if (symbols.empty())
                    return std::unexpected(std::format("/{}: at least one symbol is required", name));
                for (const auto& [key, folder] : symbols)
                {
                    const auto path = std::format("/{}/{}", name, key);
                    const symbol sym{key};
                    if (sym.exchange != exchange)
                        return std::unexpected(path + ": symbol belongs to a different exchange");
                    if (folder.path.empty())
                        return std::unexpected(path + ": empty feed folder");
                    if (std::ranges::find(instruments, sym, &instrument::symbol) == instruments.end())
                        return std::unexpected(path + " is missing from /instruments");
                }
            }
            return validate_stop_after();
        }

        friend std::true_type nom_config_type(feed_handler_config*)
        {
            return {};
        }

        friend void to_json(nlohmann::json& document, const feed_handler_config& config)
        {
            to_json(document, static_cast<const nom::feed_handler_config&>(config));
            document["stop_after"] = config.stop_after;
            document["run_speed"] = config.run_speed;
        }

        friend void from_json(const nlohmann::json& document, feed_handler_config& config)
        {
            feed_handler_config parsed;
            auto exchanges = nlohmann::json::object();
            for (const auto& [name, value] : document.get_ref<const nlohmann::json::object_t&>())
            {
                if (name == "run_speed")
                {
                    if (!value.is_null())
                        parsed.run_speed = value.get<cfg_double>();
                }
                else if (name == "stop_after")
                {
                    if (!value.is_null())
                        parsed.stop_after = value.get<cfg_string>();
                }
                else
                    exchanges[name] = value;
            }
            from_json(exchanges, static_cast<nom::feed_handler_config&>(parsed));

            // Reject invalid strings during mapping so --set can retry null as a JSON value.
            if (const auto valid = parsed.validate_stop_after(); !valid)
                throw std::invalid_argument("/sim_feed_handler" + valid.error());
            config = std::move(parsed);
        }

    private:
        std::expected<void, std::string> validate_stop_after() const
        {
            if (!stop_after)
                return {};
            const auto& text = *stop_after;
            if (text.size() < 2 || text.front() == '0' || (text.back() != 'm' && text.back() != 'h') ||
                text.find_first_not_of("0123456789") != text.size() - 1)
                return std::unexpected("/stop_after: expected positive whole minutes or hours, e.g. 5m or 1h");
            return {};
        }
    };
} // namespace nom::sim
