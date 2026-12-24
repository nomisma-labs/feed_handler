// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include "../../replay_app_config.h"

#include "../../md_printer.h"
#include "../../ob_printer.h"
#include "../../proxy_sim_service.h"

import std;
import nom.app;
import nom.core;
import nom.feed_handler;

struct assembly : nom::assembly<assembly,
                                nom::config_owner,
                                nom::instrument_store,
                                ob_printer,
                                //...simulated feeds
                                nom::ob::sim_ob_validator,
                                nom::ob::sim_ob_builder,
                                nom::current_instrument_accessor,
                                proxy_sim_service,
                                //...real feeds
                                nom::deribit::ob_builder,
                                nom::deribit::feed_parser,
                                md_printer,
                                nom::file_feeder>
{
    using config = app_config;

    struct custom_traits : nom::event_suppressors, nom::ob::builder_traits
    {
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
            std::cout << "Usage: deribit_feed_replay [options]\n"
                         "Print raw Deribit records, the ten best levels per side, tickers, and trades.\n";
            nom::jcfg::print_config_help(std::cout);
            return 0;
        }
        if (!arguments.remaining_arguments.empty())
            throw std::invalid_argument("Unknown argument: " + arguments.remaining_arguments.front());
        if (arguments.options.check_config)
        {
            nom::jcfg::print_config_check<app_config>(std::cout, arguments.options);
            return 0;
        }

        const auto load_config = [&]
        {
            auto config = nom::jcfg::load_config<app_config>(arguments.options);
            nom::init_logger(nom::main_logger, *config.value.log);
            return std::move(config.value);
        };
        nom::relay<assembly> app(load_config());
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
