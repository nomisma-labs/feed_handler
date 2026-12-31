// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:sim_exchange_feed_handler;

import std;
import nom.core;
import nom.market;
import :traits;
import :sim_traits;
import :sim_feed_handler_bridge;
import :okx_feed_parser;
import :okx_ob_builder;
import :deribit_feed_parser;
import :deribit_ob_builder;
import :coinbase_feed_parser;
import :coinbase_ob_builder;
import :crypto_com_feed_parser;
import :crypto_com_ob_builder;
import :htx_feed_parser;
import :htx_ob_builder;

export namespace nom
{
    template <typename Traits> struct sim_feed_handler;
} // namespace nom

namespace nom::detail
{
    // Advance the exchange clock before the builder changes the native book or the bridge publishes the next row.
    template <typename Traits> struct time_originator
    {
        template <std::derived_from<distinct_event_tag> Event> void on_response(const Event& event)
        {
            auto& ctx = nom::ctx(this);
            ctx.update_time(ctx.feed_data().orig_ts);
            relay<Traits>::pass_response(this, event);
        }
    };

    template <exchange Exchange> struct sim_feed_assembly_traits;

    template <exchange Exchange>
        requires(Exchange == exchange::okx_spot || Exchange == exchange::okx_perp)
    struct sim_feed_assembly_traits<Exchange>
    {
        template <typename Traits> using ob_builder = okx::ob_builder<Traits>;
        template <typename Traits> using feed_parser = okx::feed_parser<Traits>;
    };

    template <exchange Exchange>
        requires(Exchange == exchange::deribit_spot || Exchange == exchange::deribit_perp)
    struct sim_feed_assembly_traits<Exchange>
    {
        template <typename Traits> using ob_builder = deribit::ob_builder<Traits>;
        template <typename Traits> using feed_parser = deribit::feed_parser<Traits>;
    };

    template <exchange Exchange>
        requires(Exchange == exchange::coinbase_spot || Exchange == exchange::coinbase_perp)
    struct sim_feed_assembly_traits<Exchange>
    {
        template <typename Traits> using ob_builder = coinbase::ob_builder<Traits>;
        template <typename Traits> using feed_parser = coinbase::feed_parser<Traits>;
    };

    template <exchange Exchange>
        requires(Exchange == exchange::crypto_com_spot || Exchange == exchange::crypto_com_perp)
    struct sim_feed_assembly_traits<Exchange>
    {
        template <typename Traits> using ob_builder = crypto_com::ob_builder<Traits>;
        template <typename Traits> using feed_parser = crypto_com::feed_parser<Traits>;
    };

    template <exchange Exchange>
        requires(Exchange == exchange::htx_spot || Exchange == exchange::htx_perp)
    struct sim_feed_assembly_traits<Exchange>
    {
        template <typename Traits> using ob_builder = htx::ob_builder<Traits>;
        template <typename Traits> using feed_parser = htx::feed_parser<Traits>;
    };

    template <typename ParentTraits, exchange Exchange> struct sim_exchange_feed_handler
    {
        using feed_traits = sim_feed_assembly_traits<Exchange>;

        struct assembly : nom::assembly<assembly,
                                        sim_feed_handler_bridge,
                                        feed_traits::template ob_builder,
                                        time_originator,
                                        feed_traits::template feed_parser>
        {
            using parent = sim_feed_handler<ParentTraits>;
            static constexpr nom::exchange exchange = Exchange;

            struct custom_traits : event_suppressors, ob::builder_traits
            {
                static constexpr bool shared_native_books = true;
                static constexpr bool emit_ob_level_updates = true;
                using suppressed_requests = apply_custom_traits_t<ParentTraits, event_suppressors>::suppressed_requests;
            };
        };

        using feed = nom::relay<assembly>;
    };
} // namespace nom::detail
