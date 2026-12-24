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

export module nom.feed_handler:okx_feed_handler;

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.market;
import nom.md;
import :feed_handler_bridge;
import :okx_feed_config;
import :okx_feed_parser;
import :okx_ob_builder;
import :traits;

namespace nom::okx::detail
{
    template <typename Traits> class subscriber
    {
    public:
        class context_mixin
        {
        public:
            instrument_ptr feed_instrument() const noexcept
            {
                return instr_;
            }

            clock::time_point feed_recv_ts() const noexcept
            {
                return last_received_;
            }

        private:
            friend subscriber;
            instrument_ptr instr_;
            clock::time_point last_received_{};
        };

        subscriber()
            : socket_(nom::ctx(this).get_io().get_executor(), url(*cfg().connection->endpoint)),
              period_(static_cast<std::int64_t>(*cfg().connection->heartbeat_sec))
        {
            auto& ctx = nom::ctx(this);
            auto subscribed = std::views::filter(
                ctx.instruments(), [](const instrument& instr) { return instr.symbol.exchange == Traits::exchange; });
            const auto count = std::ranges::distance(subscribed);
            if (count > 1)
                instruments_by_name_.reserve(static_cast<std::size_t>(count));

            const auto& channels = *cfg().channels;
            auto args = nlohmann::json::array();
            for (const auto& instr : subscribed)
            {
                if (count == 1)
                    ctx.instr_ = instrument_ptr{instr};
                else
                    instruments_by_name_.emplace(instr.symbol.name, instrument_ptr{instr});

                for (const auto& channel : channels)
                    args.push_back({{"channel", channel}, {"instId", instr.symbol.name}});
            }
            subscription_ = nlohmann::json{{"op", "subscribe"}, {"args", std::move(args)}}.dump();

            if (period_ != std::chrono::seconds::zero())
            {
                heartbeat_.emplace(ctx.create_timer("okx.heartbeat"));
                heartbeat_->set_callback([this] { on_heartbeat(); });
            }
        }

        void on_request(nom::event::app_start event)
        {
            socket_.connect(web_socket::ws_delegate{std::ref(*this)});
            relay<Traits>::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
            if (heartbeat_)
                heartbeat_->cancel();
            awaiting_pong_ = false;
            socket_.close();
            relay<Traits>::pass_request(this, event);
        }

        void operator()(web_socket& socket, const nom::event::on_connected&)
        {
            // TODO: Use an asynchronous subscription write with a deadline. A slow peer can
            // block all feeds and shutdown timers on the shared I/O loop.
            if (!socket.send(subscription_))
                return fail("could not send subscription");
            if (heartbeat_)
            {
                auto& ctx = nom::ctx(this);
                ctx.last_received_ = clock::now();
                heartbeat_->arm_at(ctx.last_received_ + period_);
            }
        }

        void operator()(web_socket&, const nom::event::ws_data& frame)
        {
            nom::ctx(this).last_received_ = frame.ts;
            const auto payload = frame.sv_data();
            if (payload == "pong")
                awaiting_pong_ = false;
            else
                on_message({frame.ts, payload});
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

        // OKX uses a flat arg object and plain, unescaped instrument names.
        static std::string_view field(std::string_view text,
                                      std::string_view key,
                                      char open = '"',
                                      char close = '"') noexcept
        {
            const auto pos = text.find(key);
            if (pos == text.npos)
                return {};
            const auto colon = text.find_first_not_of(" \t\r\n", pos + key.size());
            if (colon == text.npos || text[colon] != ':')
                return {};
            const auto begin = text.find_first_not_of(" \t\r\n", colon + 1);
            if (begin == text.npos || text[begin] != open)
                return {};
            const auto end = text.find(close, begin + 1);
            if (end == text.npos)
                return {};
            return text.substr(begin + 1, end - begin - 1);
        }

        void on_message(const nom::event::market_data& record)
        {
            // Control messages have no data array. Avoid scanning all the book levels for "event".
            const auto header = record.payload.substr(0, record.payload.find(R"("data":)"));
            if (const auto event = field(header, R"("event")"); !event.empty())
            {
                if (event == "error")
                    fail(record.payload);
                return;
            }

            if (!instruments_by_name_.empty())
            {
                // Search only within arg for instId. Individual rows can carry their own IDs.
                const auto arg = field(record.payload, R"("arg")", '{', '}');
                const auto name = field(arg, R"("instId")");
                if (name.empty() || arg.contains('{'))
                {
                    LERROR("OKX missing or invalid arg.instId");
                    return;
                }
                const auto found = instruments_by_name_.find(name);
                if (found == instruments_by_name_.end())
                {
                    LERROR("OKX received data for an unsubscribed instrument '{}'", name);
                    return;
                }
                nom::ctx(this).instr_ = found->second;
            }
            relay<Traits>::pass_response(this, record);
        }

        void on_heartbeat()
        {
            if (awaiting_pong_)
                return fail("pong timed out");

            const auto next_ping = nom::ctx(this).last_received_ + period_;
            if (clock::now() < next_ping)
            {
                heartbeat_->arm_at(next_ping);
                return;
            }

            if (!socket_.send("ping"))
                return fail("could not send ping");
            awaiting_pong_ = true;
            heartbeat_->arm_after(period_);
        }

        void fail(std::string_view reason)
        {
            LERROR("{} feed failed: {}", enum_to_string(Traits::exchange), reason);
            relay<Traits>::pass_response(this, nom::event::app_failed{});
        }

        web_socket socket_;
        std::chrono::seconds period_;
        std::optional<timer> heartbeat_;
        std::string subscription_;
        std::unordered_map<std::string_view, instrument_ptr> instruments_by_name_;
        bool awaiting_pong_{};
    };
} // namespace nom::okx::detail

export namespace nom
{
    template <typename ParentTraits, exchange Exchange>
        requires(Exchange == exchange::okx_spot || Exchange == exchange::okx_perp)
    struct exchange_feed_handler<ParentTraits, Exchange>
    {
        struct assembly : nom::assembly<assembly,
                                        detail::feed_handler_bridge,
                                        okx::ob_builder,
                                        okx::feed_parser,
                                        okx::detail::subscriber>
        {
            using parent = feed_handler<ParentTraits>;
            static constexpr nom::exchange exchange = Exchange;
            using feed_config = okx::feed_config;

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
