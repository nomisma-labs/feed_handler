// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/nlohmann_json.h>

module nom.feed_handler;

import std;
import nom.core;
import nom.market;
import :file_feeder;

namespace nom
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
} // namespace nom

namespace nom::detail
{
    file_feed_stream::file_feed_stream(const instrument& value, const std::filesystem::path& folder) : source(value)
    {
        const auto index_path = folder / "meta" / "index.json";
        read_fstream index_file(index_path);
        try
        {
            const auto index = nlohmann::json::parse(index_file.stream());
            for (const auto& entry : index.at("files").get_ref<const nlohmann::json::array_t&>())
            {
                if (entry.at("symbol").get_ref<const std::string&>() != value.symbol.name)
                    continue;
                const auto& name = entry.at("path").get_ref<const std::string&>();
                if (std::filesystem::path(name).has_parent_path())
                    throw std::runtime_error("Invalid feed filename in " + index_path.string() + ": " + name);
                auto path = folder / name;
                if (!std::filesystem::exists(path))
                    throw std::runtime_error("Feed file not found: " + path.string());
                files_.push_back(std::move(path));
            }
        }
        catch (const nlohmann::json::exception& error)
        {
            throw std::runtime_error("Invalid per-symbol index " + index_path.string() + ": " + error.what());
        }
        if (files_.empty())
            throw std::runtime_error("No feed files for " + value.symbol.name + " in " + index_path.string());
    }
} // namespace nom::detail
