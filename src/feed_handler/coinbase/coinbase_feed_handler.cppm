// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

#include <base/util/compiler_workarounds.h>
#include <json_config/nlohmann_json.h>
#include <spd_logger/logging.h>

export module nom.feed_handler:coinbase_feed_handler;

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.market;
import nom.md;
import :coinbase_feed_config;
import :coinbase_feed_parser;
import :coinbase_ob_builder;
import :deribit_feed_handler;
import :feed_handler_bridge;
import :subscriber_context;
import :traits;

namespace nom::coinbase::detail
{
    template <typename Traits> class spot_subscriber
    {
    public:
        using context_mixin = nom::detail::subscriber_context<spot_subscriber>;

        spot_subscriber() : socket_(nom::ctx(this).get_io().get_executor(), url(*cfg().connection->endpoint))
        {
            auto& ctx = nom::ctx(this);
            auto subscribed = std::views::filter(
                ctx.instruments(), [](const instrument& instr) { return instr.symbol.exchange == Traits::exchange; });
            const auto count = std::ranges::distance(subscribed);
            std::vector<std::string_view> products;
            for (const auto& instr : subscribed)
            {
                if (count == 1)
                    ctx.instr_ = instrument_ptr{instr};
                else
                    instruments_by_name_.emplace(instr.symbol.name, instrument_ptr{instr});

                products.push_back(instr.symbol.name);
            }
            const nlohmann::json request = {
                {"type", "subscribe"}, {"product_ids", products}, {"channels", *cfg().channels}};
            subscription_ = request.dump();
        }

        void on_request(nom::event::app_start event)
        {
            socket_.connect(web_socket::ws_delegate{std::ref(*this)});
            relay<Traits>::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
            socket_.close();
            relay<Traits>::pass_request(this, event);
        }

        void operator()(web_socket& socket, const nom::event::on_connected&)
        {
            if (!socket.send(subscription_))
                fail("could not send subscription");
        }

        void operator()(web_socket&, const nom::event::ws_data& frame)
        {
            const auto payload = frame.sv_data();
            const auto type = nom::detail::extract_json_field(payload, R"("type")");
            if (type == "error")
                return fail(payload);
            if (type == "subscriptions" || type == "heartbeat")
                return;

            auto& ctx = nom::ctx(this);
            if (!instruments_by_name_.empty())
            {
                const auto product = nom::detail::extract_json_field(payload, R"("product_id")");
                const auto found = instruments_by_name_.find(product);
                if (found == instruments_by_name_.end())
                {
                    LERROR("Coinbase received data for an unsubscribed product '{}'", product);
                    return;
                }
                ctx.instr_ = found->second;
            }
            ctx.recv_ts_ = frame.ts;
            relay<Traits>::pass_response(this, nom::event::market_data{frame.ts, payload});
        }

        void operator()(web_socket&, const nom::event::on_disconnected& event)
        {
            fail(event.reason);
        }

        void operator()(web_socket&, const nom::event::network_error& event)
        {
            fail(event.message);
        }

    private:
        // GCC 16 loses the bridge's initialization order when it inlines this lookup into the constructor.
        NOM_GCC16_NOINLINE const spot_feed_config& cfg() noexcept
        {
            return nom::ctx(this).cfg();
        }

        void fail(std::string_view reason)
        {
            LERROR("{} feed failed: {}", enum_to_string(Traits::exchange), reason);
            relay<Traits>::pass_response(this, nom::event::app_failed{});
        }

        web_socket socket_;
        std::unordered_map<std::string_view, instrument_ptr> instruments_by_name_;
        std::string subscription_;
    };
} // namespace nom::coinbase::detail

export namespace nom
{
    template <typename ParentTraits, exchange Exchange>
        requires(Exchange == exchange::coinbase_spot || Exchange == exchange::coinbase_perp)
    struct exchange_feed_handler<ParentTraits, Exchange>
    {
        static constexpr bool spot = Exchange == exchange::coinbase_spot;

        template <typename Traits>
        using subscriber =
            std::conditional_t<spot, coinbase::detail::spot_subscriber<Traits>, deribit::detail::subscriber<Traits>>;

        struct assembly : nom::assembly<assembly,
                                        detail::feed_handler_bridge,
                                        coinbase::ob_builder,
                                        coinbase::feed_parser,
                                        subscriber>
        {
            using parent = feed_handler<ParentTraits>;
            static constexpr nom::exchange exchange = Exchange;
            using feed_config = std::conditional_t<spot, coinbase::spot_feed_config, coinbase::perp_feed_config>;

            struct custom_traits : event_suppressors, ob::builder_traits
            {
                static constexpr bool shared_native_books = true;
                static constexpr bool emit_sim_ob_update_events =
                    apply_custom_traits_t<ParentTraits, ob::builder_traits>::emit_sim_ob_update_events;
                using suppressed_requests = apply_custom_traits_t<ParentTraits, event_suppressors>::suppressed_requests;
            };
        };

        using feed = nom::relay<assembly>;
    };
} // namespace nom
