// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/nlohmann_json.h>

module nom.feed_handler;

import std;
import nom.core;
import nom.market;
import :file_feed_stream;

namespace nom::detail
{
    file_feed_stream::file_feed_stream(const instrument& instr, const std::filesystem::path& folder) : instr_ptr(instr)
    {
        const auto index_path = folder / "meta" / "index.json";
        read_fstream index_file(index_path);
        try
        {
            const auto index = nlohmann::json::parse(index_file.stream());
            for (const auto& entry : index.at("files").get_ref<const nlohmann::json::array_t&>())
            {
                if (entry.at("symbol").get_ref<const std::string&>() != instr.symbol.name)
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
            throw std::runtime_error("No feed files for " + instr.symbol.name + " in " + index_path.string());
    }
} // namespace nom::detail
