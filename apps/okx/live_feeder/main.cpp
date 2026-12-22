// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/config.h>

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

template <typename Traits> struct ob_printer
{
    void on_response(const nom::event::finish_ob_update&) const
    {
        const auto& ctx = nom::ctx(this);
        std::cout << nom::clock::format_utc(ctx.current_time()) << ' ' << ctx.curr_native_ob() << std::endl;
    }

    void on_response(const nom::event::ticker& event) const
    {
        header() << " ticker bid=" << event.bid << " ask=" << event.ask << std::endl;
    }

    void on_response(const nom::event::trade& event) const
    {
        header() << " trade id=" << event.trade_id << " side=" << event.side
                 << " level=" << nom::ob::level{event.price, event.qty} << std::endl;
    }

private:
    std::ostream& header() const
    {
        const auto& ctx = nom::ctx(this);
        return std::cout << nom::clock::format_utc(ctx.current_time()) << ' ' << ctx.current_instrument()->symbol;
    }
};

struct assembly : nom::assembly<assembly,
                                nom::config_owner,
                                nom::asio_service,
                                nom::app_control,
                                nom::instrument_store,
                                ob_printer,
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
                         "Print the five best levels per side for live OKX instruments.\n";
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
        app.ctx().io.run();
        nom::flush_logger(nom::main_logger);
        return app.ctx().status() == nom::app_status::success ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
