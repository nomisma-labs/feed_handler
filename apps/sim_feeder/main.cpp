// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/config.h>

#include "../ob_printer.h"
#include "../replay_observer.h"

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.sim_feed_handler;

struct sim_config
{
    nom::cfg_defaulted<nom::log_config> log;
    nom::cfg_vector<nom::instrument> instruments;
    nom::sim_feeder_config sim_feeder;
    nom::feed_handler_config feed_handler;

    std::expected<void, std::string> validate() const
    {
        if (const auto result = log->validate(); !result)
            return std::unexpected("/log" + result.error());
        if (const auto result = nom::validate_instruments(instruments); !result)
            return std::unexpected("/instruments: " + result.error());
        if (const auto result = sim_feeder.validate(); !result)
            return std::unexpected("/sim_feeder" + result.error());

        for (const auto& symbol : sim_feeder.feeds | std::views::keys)
        {
            if (std::ranges::find(instruments, symbol, &nom::instrument::symbol) == instruments.end())
            {
                std::ostringstream error;
                error << "/sim_feeder/" << symbol << " is missing from /instruments";
                return std::unexpected(std::move(error).str());
            }
            if (!feed_handler.feeds.contains(symbol.exchange))
                return std::unexpected(std::format("/feed_handler/{}: missing branch for sim_feeder input",
                                                   nom::enum_to_string(symbol.exchange)));
        }

        for (const auto& [exchange, raw] : feed_handler)
        {
            const auto name = nom::enum_to_string(exchange);
            if (!nom::simulated_feeds::contains(exchange))
                return std::unexpected(std::format("/feed_handler/{}: unsupported simulated feed", name));
            if (!raw.config.is_object())
                return std::unexpected(std::format("/feed_handler/{}: expected an object", name));
            if (std::ranges::none_of(sim_feeder.feeds | std::views::keys,
                                     [exchange](const auto& symbol) { return symbol.exchange == exchange; }))
                return std::unexpected(std::format("/feed_handler/{}: no matching /sim_feeder input", name));
        }
        return {};
    }
};
NOM_JCONFIG(sim_config, log, instruments, sim_feeder, feed_handler)

struct assembly : nom::assembly<assembly,
                                nom::config_owner,
                                nom::instrument_store,
                                ob_printer,
                                nom::ob::sim_ob_validator,
                                nom::ob::sim_ob_builder,
                                replay_observer,
                                nom::feed_handler,
                                nom::sim_feeder>
{
    using config = sim_config;

    struct custom_traits : nom::event_suppressors, nom::ob::builder_traits, nom::feed_handler_traits
    {
        using supported_feeds = nom::simulated_feeds;
        static constexpr bool emit_sim_ob_update_events = true;
        using suppressed_requests = nom::type_list<nom::event::app_start, nom::event::app_stop>;
    };
};

int main(int argc, char** argv)
{
    try
    {
        const auto arguments = nom::jcfg::parse_config_arguments(argc, argv, NOM_CONFIG_KEY_VALUE);
        if (arguments.help)
        {
            std::cout
                << "Usage: sim_feeder [options]\n"
                   "Replay captures from multiple exchanges and compare native and simulated order books.\n"
                   "Optional sim_feeder.stop_after limits replay to whole minutes or hours (e.g. 5m or 1h)\n"
                   "from the first receive timestamp, including records at the cutoff. Omit it for full replay.\n";
            nom::jcfg::print_config_help(std::cout);
            return 0;
        }
        if (!arguments.remaining_arguments.empty())
            throw std::invalid_argument("Unknown argument: " + arguments.remaining_arguments.front());
        if (arguments.options.check_config)
        {
            nom::jcfg::print_config_check<sim_config>(std::cout, arguments.options);
            return 0;
        }

        const auto config = nom::jcfg::load_config<sim_config>(arguments.options);
        nom::init_logger(nom::main_logger, *config.value.log);
        nom::relay<assembly> app(config.value);
        app.request(nom::event::app_start{});
        app.ctx().run_feeder();
        app.request(nom::event::app_stop{});
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
