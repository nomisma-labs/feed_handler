// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/config.h>

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.md;

namespace okx_feeder
{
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

    std::ostream& print_header(std::string_view event_type,
                               nom::clock::time_point received_at,
                               const nom::symbol& symbol)
    {
        return std::cout << nom::clock::format_utc(received_at) << ' ' << symbol << ' ' << event_type << ' '
                         << nom::clock::ts(received_at);
    }

    void print_book_side(std::string_view price_heading, auto&& levels, const nom::instrument_format& format)
    {
        const auto print_row = [](const auto& price, const auto& size)
        {
            constexpr int column_width = 24;
            std::cout << std::setw(column_width) << price << " | " << std::setw(column_width) << size << '\n';
        };

        print_row(price_heading, "Size");
        if (levels.empty())
            print_row("-", "-");
        for (const auto& level : levels)
            print_row(nom::ob::fmt_decimal{level.price, format.price_places},
                      nom::ob::fmt_decimal{level.qty, format.qty_places});
    }

    template <typename Traits> struct ob_printer
    {
        void on_response(const nom::event::finish_ob_update&) const
        {
            const auto& book = nom::ctx(this).curr_sim_ob();
            const auto& format = book.instr_ptr->format;
            print_header("finish_ob_update", book.ts, book.instr_ptr->symbol) << " spread:";
            if (book.asks.empty() || book.bids.empty())
                std::cout << "none\n";
            else
            {
                const auto spread = book.asks.front().price - book.bids.front().price;
                std::cout << nom::ob::fmt_decimal{spread, format.price_places} << '\n';
            }
            constexpr int max_levels = 10;
            print_book_side("Ask price", std::views::take(book.asks, max_levels) | std::views::reverse, format);
            print_book_side("Bid price", std::views::take(book.bids, max_levels), format);
        }

        void on_response(const nom::event::ticker& event) const
        {
            const auto& ctx = nom::ctx(this);
            print_header("ticker", ctx.current_time(), ctx.current_instrument()->symbol)
                << " bid=" << event.bid << " ask=" << event.ask << '\n';
        }

        void on_response(const nom::event::trade& event) const
        {
            const auto& ctx = nom::ctx(this);
            print_header("trade", ctx.current_time(), ctx.current_instrument()->symbol)
                << " id=" << event.trade_id << " side=" << event.side
                << " level=" << nom::ob::level{event.price, event.qty} << '\n';
        }
    };

    template <typename Traits> struct proxy_sim_service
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

        void on_response(const nom::event::sim::feed_started& event) const noexcept
        {
            std::cout << nom::clock::ts(event.start_time) << " feed_started "
                      << nom::clock::format_utc(event.start_time) << std::endl;
        }

        void on_response(const nom::event::sim::feed_finished& event) const noexcept
        {
            std::cout << nom::clock::ts(event.last_recv_ts) << " feed_finished "
                      << nom::clock::format_utc(event.last_recv_ts) << std::endl;
        }
    };

    struct assembly : nom::assembly<assembly,
                                    nom::config_owner,
                                    nom::instrument_store,
                                    ob_printer,
                                    //...simulated feeds
                                    nom::ob::sim_ob_validator,
                                    nom::ob::sim_ob_builder,
                                    proxy_sim_service,
                                    //...real feeds
                                    nom::okx::ob_builder,
                                    nom::okx::feed_parser,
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
} // namespace okx_feeder

int main(int argc, char** argv)
{
    try
    {
        const auto arguments = nom::jcfg::parse_config_arguments(argc, argv, NOM_CONFIG_KEY_VALUE);
        if (arguments.help)
        {
            std::cout << "Usage: okx_feeder [options]\n"
                         "Print raw OKX records, the ten best levels per side, tickers, and trades.\n";
            nom::jcfg::print_config_help(std::cout);
            return 0;
        }
        if (!arguments.remaining_arguments.empty())
            throw std::invalid_argument("Unknown argument: " + arguments.remaining_arguments.front());

        if (arguments.options.check_config)
        {
            nom::jcfg::print_config_check<okx_feeder::app_config>(std::cout, arguments.options);
            return 0;
        }

        const auto load_config = [&]
        {
            auto config = nom::jcfg::load_config<okx_feeder::app_config>(arguments.options);
            nom::init_logger(nom::main_logger, *config.value.log);
            return std::move(config.value);
        };
        nom::relay<okx_feeder::assembly> app(load_config());
        app.request(nom::event::app_start{});
        app.ctx().run_feeder();
        app.request(nom::event::app_stop{});
        nom::flush_logger(nom::main_logger);
        return std::cout.flush() ? 0 : 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
