// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include <json_config/config.h>

import std;
import nom.core;
import nom.feed_handler;
import nom.market;

struct app_config
{
    nom::cfg_types::cfg_defaulted<nom::log_config> log;
    nom::cfg_vector<nom::instrument> instruments;
    nom::sim::file_feeder_config file_feeder;

    std::expected<void, std::string> validate() const
    {
        if (const auto result = log->validate(); !result)
            return std::unexpected("/log" + result.error());
        if (const auto result = nom::validate_instruments(instruments); !result)
            return std::unexpected("/instruments: " + result.error());
        if (const auto result = file_feeder.validate(); !result)
            return std::unexpected("/file_feeder" + result.error());
        for (const auto& symbol : file_feeder.feeds | std::views::keys)
        {
            if (std::ranges::find(instruments, symbol, &nom::instrument::symbol) == instruments.end())
            {
                std::ostringstream error;
                error << "/file_feeder/" << symbol << " is missing from /instruments";
                return std::unexpected(std::move(error).str());
            }
        }
        return {};
    }
};
NOM_JCONFIG(app_config, log, instruments, file_feeder)
