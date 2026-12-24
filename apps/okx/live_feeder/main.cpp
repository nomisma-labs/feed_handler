// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/config.h>

#include "../../ob_printer.h"

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.feed_handler;
import nom.market;

struct app_config
{
    nom::cfg_defaulted<nom::log_config> log;
    nom::cfg_defaulted<nom::app_control_config> app_control;
    nom::cfg_vector<nom::instrument> instruments;
    nom::feed_handler_config feed_handler;

    std::expected<void, std::string> validate() const
    {
        if (const auto result = log->validate(); !result)
            return std::unexpected("/log" + result.error());
        if (const auto result = app_control->validate(); !result)
            return std::unexpected("/app_control" + result.error());
        if (const auto result = nom::validate_instruments(instruments); !result)
            return std::unexpected("/instruments: " + result.error());
        if (const auto result = feed_handler.validate(instruments); !result)
            return std::unexpected("/feed_handler" + result.error());
        return {};
    }
};
NOM_JCONFIG(app_config, log, app_control, instruments, feed_handler)

struct assembly : nom::assembly<assembly,
                                nom::config_owner,
                                nom::asio_service,
                                nom::app_control,
                                nom::instrument_store,
                                ob_printer,
                                nom::current_instrument_accessor,
                                nom::feed_handler>
{
    using config = app_config;

    struct custom_traits : nom::event_suppressors
    {
        using suppressed_requests =
            nom::type_list<nom::event::app_start, nom::event::app_stop, nom::event::app_health_check>;
    };
};

int main(int argc, char** argv)
{
    try
    {
        const auto arguments = nom::jcfg::parse_config_arguments(argc, argv, NOM_CONFIG_KEY_VALUE);
        if (arguments.help)
        {
            std::cout << "Usage: live_feeder [options]\n"
                         "Print order books, tickers and trades for the configured instruments.\n";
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

        const auto config = nom::jcfg::load_config<app_config>(arguments.options);
        nom::init_logger(nom::main_logger, *config.value.log);
        nom::relay<assembly> app(config.value);
        app.request(nom::event::app_start{});
        app.ctx().get_io().run();
        nom::flush_logger(nom::main_logger);
        return app.ctx().status() == nom::app_status::success ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
