// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/config.h>

export module nom.feed_handler:sim_exchange_feed_handler;

import std;
import nom.core;
import nom.market;
import nom.md;
import :traits;
import :sim_traits;
import :feed_handler_bridge;
import :sim_md_router;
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
    // The section enables this child. All capture paths belong to file_feeder.
    struct sim_feed_config
    {
        std::expected<void, std::string> validate() const noexcept
        {
            return {};
        }
    };
    NOM_JCONFIG(sim_feed_config)
} // namespace nom

namespace nom::detail
{
    template <typename Traits> class sim_feed_input
    {
    public:
        class context_mixin
        {
        public:
            instrument_ptr feed_instrument() const noexcept
            {
                return source_;
            }

            clock::time_point current_time() const noexcept
            {
                return nom::ctx<Traits>(this).feed_data().recv_ts;
            }

        private:
            friend sim_feed_input;
            instrument_ptr source_;
        };

        sim_feed_input(typename Traits::parent* owner, const jcfg::raw_config&) : router_(nom::ctx(owner))
        {
            router_.register_feed(Traits::exchange,
                                  [this](instrument_ptr source, const event::market_data& record)
                                  {
                                      nom::ctx(this).source_ = source;
                                      relay<Traits>::pass_response(this, record);
                                  });
        }

        sim_feed_input(const sim_feed_input&) = delete;
        sim_feed_input& operator=(const sim_feed_input&) = delete;

        ~sim_feed_input()
        {
            router_.unregister_feed(Traits::exchange);
        }

    private:
        sim_md_router& router_;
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

    template <typename Traits> struct sim_feed
    {
        using parent_traits = typename Traits::parent;
        using feed_traits = typename Traits::feed;

        struct assembly : nom::assembly<assembly,
                                        feed_handler_bridge,
                                        feed_traits::template ob_builder,
                                        feed_traits::template feed_parser,
                                        sim_feed_input>
        {
            using parent = feed_handler<parent_traits>;
            static constexpr nom::exchange exchange = Traits::exchange;
            using feed_config = sim_feed_config;

            struct custom_traits : event_suppressors, ob::builder_traits
            {
                static constexpr bool shared_native_books = true;
                static constexpr bool emit_sim_ob_update_events =
                    apply_custom_traits_t<parent_traits, ob::builder_traits>::emit_sim_ob_update_events;
                using suppressed_requests =
                    apply_custom_traits_t<parent_traits, event_suppressors>::suppressed_requests;
            };
        };

        using feed = nom::relay<assembly>;
    };
} // namespace nom::detail

export namespace nom
{
    template <typename ParentTraits, exchange Exchange> struct sim_feed_traits
    {
        static constexpr nom::exchange exchange = Exchange;
        using parent = ParentTraits;
        using feed = detail::sim_feed_assembly_traits<Exchange>;
    };

    template <typename ParentTraits, exchange Exchange>
    struct sim_exchange_feed_handler : detail::sim_feed<sim_feed_traits<ParentTraits, Exchange>>
    {
    };
} // namespace nom
