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

export module nom.feed_handler:crypto_com_feed_handler;

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.market;
import nom.md;
import :crypto_com_feed_config;
import :crypto_com_feed_parser;
import :crypto_com_ob_builder;
import :feed_handler_bridge;
import :subscriber_context;
import :traits;

namespace nom::crypto_com::detail
{
    template <typename Traits> class subscriber
    {
    public:
        using context_mixin = nom::detail::subscriber_context<subscriber>;

        subscriber()
            : socket_(nom::ctx(this).get_io().get_executor(), url(*cfg().connection->endpoint)),
              subscribe_timer_(nom::ctx(this).create_timer("crypto_com.subscribe"))
        {
            auto& ctx = nom::ctx(this);
            auto subscribed = std::views::filter(
                ctx.instruments(), [](const instrument& instr) { return instr.symbol.exchange == Traits::exchange; });
            const auto count = std::ranges::distance(subscribed);
            const auto& channels = *cfg().channels;
            for (const auto& instr : subscribed)
            {
                if (count == 1)
                    ctx.instr_ = instrument_ptr{instr};
                else
                    instruments_by_name_.emplace(instr.symbol.name, instrument_ptr{instr});

                const auto& name = instr.symbol.name;
                for (const auto& channel : channels)
                    topics_.push_back(channel == "depth" ? "book." + name + ".10" : channel + '.' + name);
            }
            subscribe_timer_.set_callback([this] { subscribe(); });
        }

        void on_request(nom::event::app_start event)
        {
            socket_.connect(web_socket::ws_delegate{std::ref(*this)});
            relay<Traits>::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
            subscribe_timer_.cancel();
            socket_.close();
            relay<Traits>::pass_request(this, event);
        }

        void operator()(web_socket&, const nom::event::on_connected&)
        {
            // Crypto.com asks clients to delay their first request by one second.
            subscribe_timer_.arm_after(std::chrono::seconds{1});
        }

        void operator()(web_socket&, const nom::event::ws_data& frame)
        {
            const auto payload = frame.sv_data();
            // Both subscription replies and streamed data can have an id. Leave successful results to the parser.
            if (!payload.contains(R"("code":0)") || !payload.contains(R"("result")"))
            {
                if (!on_reply(payload))
                    return;
            }

            auto& ctx = nom::ctx(this);
            if (!instruments_by_name_.empty())
            {
                const auto name = nom::detail::extract_json_field(payload, R"("instrument_name")");
                const auto found = instruments_by_name_.find(name);
                if (found == instruments_by_name_.end())
                    return;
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
        NOM_GCC16_NOINLINE const feed_config& cfg() noexcept
        {
            return nom::ctx(this).cfg();
        }

        void subscribe()
        {
            if (!socket_.is_connected())
                return;
            const nlohmann::json request = {{"id", 1},
                                            {"method", "subscribe"},
                                            {"params", {{"channels", topics_}}},
                                            {"nonce", clock::unix_milliseconds()}};
            if (!socket_.send(request.dump()))
                fail("could not send subscription");
        }

        bool on_reply(std::string_view payload)
        {
            try
            {
                const auto reply = nlohmann::json::parse(payload);
                if (reply.value("code", 0) != 0)
                    fail(payload);
                else if (reply.value("method", "") == "public/heartbeat")
                {
                    const nlohmann::json response = {{"id", reply.at("id")}, {"method", "public/respond-heartbeat"}};
                    if (!socket_.send(response.dump()))
                        fail("could not send heartbeat response");
                }
                else
                    return reply.contains("result");
            }
            catch (const nlohmann::json::exception& error)
            {
                fail(error.what());
            }
            return false;
        }

        void fail(std::string_view reason)
        {
            LERROR("{} feed failed: {}", enum_to_string(Traits::exchange), reason);
            relay<Traits>::pass_response(this, nom::event::app_failed{});
        }

        web_socket socket_;
        std::unordered_map<std::string_view, instrument_ptr> instruments_by_name_;
        timer subscribe_timer_;
        std::vector<std::string> topics_;
    };
} // namespace nom::crypto_com::detail

export namespace nom
{
    template <typename ParentTraits, exchange Exchange>
        requires(Exchange == exchange::crypto_com_spot || Exchange == exchange::crypto_com_perp)
    struct exchange_feed_handler<ParentTraits, Exchange>
    {
        struct assembly : nom::assembly<assembly,
                                        detail::feed_handler_bridge,
                                        crypto_com::ob_builder,
                                        crypto_com::feed_parser,
                                        crypto_com::detail::subscriber>
        {
            using parent = feed_handler<ParentTraits>;
            static constexpr nom::exchange exchange = Exchange;
            using feed_config = crypto_com::feed_config;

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
