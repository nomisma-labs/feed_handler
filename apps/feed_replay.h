// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include <json_config/config.h>

#include "ob_printer.h"

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.md;

struct app_config
{
    nom::cfg_types::cfg_defaulted<nom::log_config> log;
    nom::cfg_vector<nom::instrument> instruments;
    nom::file_feeder_config file_feeder;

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

template <typename Traits> struct md_printer
{
    void on_response(const nom::event::market_data& event)
    {
        std::cout << nom::clock::ts(event.recv_ts) << ' ' << nom::ctx(this).feed_instrument()->symbol << ' '
                  << event.payload << '\n';
        nom::relay<Traits>::pass_response(this, event);
    }
};

template <typename Traits> struct replay_observer
{
    void on_response(const nom::event::sim::feed_started& event) const noexcept
    {
        std::cout << nom::clock::ts(event.start_time) << " feed_started " << nom::clock::format_utc(event.start_time)
                  << std::endl;
    }

    void on_response(const nom::event::sim::feed_finished& event) const noexcept
    {
        std::cout << nom::clock::ts(event.last_recv_ts) << " feed_finished "
                  << nom::clock::format_utc(event.last_recv_ts) << std::endl;
    }
};

template <typename Traits> struct proxy_sim_service : replay_observer<Traits>
{
    struct context_mixin
    {
        inline nom::clock::time_point current_time() const noexcept
        {
            return nom::ctx<Traits>(this).feed_data().recv_ts;
        }

        inline nom::instrument_ptr current_instrument() const noexcept
        {
            return nom::ctx<Traits>(this).feed_instrument();
        }
    };
};
