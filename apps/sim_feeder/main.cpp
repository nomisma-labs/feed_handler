// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include "../feed_replay.h"

struct sim_config : app_config
{
    nom::feed_handler_config feed_handler;

    std::expected<void, std::string> validate() const
    {
        if (const auto result = app_config::validate(); !result)
            return result;

        for (const auto& symbol : file_feeder.feeds | std::views::keys)
            if (!feed_handler.feeds.contains(symbol.exchange))
                return std::unexpected(std::format("/feed_handler/{}: missing branch for file_feeder input",
                                                   nom::enum_to_string(symbol.exchange)));

        for (const auto& [exchange, raw] : feed_handler)
        {
            const auto name = nom::enum_to_string(exchange);
            if (!nom::simulated_feeds::contains(exchange))
                return std::unexpected(std::format("/feed_handler/{}: unsupported simulated feed", name));
            if (!raw.config.is_object())
                return std::unexpected(std::format("/feed_handler/{}: expected an object", name));
            if (std::ranges::none_of(file_feeder.feeds | std::views::keys,
                                     [exchange](const auto& symbol) { return symbol.exchange == exchange; }))
                return std::unexpected(std::format("/feed_handler/{}: no matching /file_feeder input", name));
        }
        return {};
    }
};
NOM_JCONFIG(sim_config, log, instruments, file_feeder, feed_handler)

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
            std::cout << "Usage: sim_feeder [options]\n"
                         "Replay captures from multiple exchanges and compare native and simulated order books.\n";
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
