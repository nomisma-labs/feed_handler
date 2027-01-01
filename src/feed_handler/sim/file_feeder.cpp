// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/nlohmann_json.h>

module nom.feed_handler;

import std;
import nom.core;
import nom.market;
import :file_feeder;

namespace nom::sim
{
    void to_json(nlohmann::json& document, const file_feeder_config& config)
    {
        document = nlohmann::json::object();
        if (config.max_events)
            document["max_events"] = *config.max_events;
        for (const auto& [symbol, folder] : config.feeds)
            document[nlohmann::json(symbol).get<std::string>()] = folder;
    }

    void from_json(const nlohmann::json& document, file_feeder_config& config)
    {
        file_feeder_config parsed;
        for (const auto& [name, value] : document.get_ref<const nlohmann::json::object_t&>())
        {
            if (name != "max_events")
                parsed.feeds.emplace(symbol(name), value.get<cfg_path>());
            else if (!value.is_null())
                parsed.max_events = value.get<cfg_uint>();
        }
        config = std::move(parsed);
    }

    std::expected<void, std::string> file_feeder_config::validate() const
    {
        if (feeds.empty())
            return std::unexpected(": at least one symbol is required");
        for (const auto& [symbol, folder] : feeds)
        {
            if (folder.path.empty())
                return std::unexpected("/" + nlohmann::json(symbol).get<std::string>() + ": empty feed folder");
        }
        return {};
    }
} // namespace nom::sim
