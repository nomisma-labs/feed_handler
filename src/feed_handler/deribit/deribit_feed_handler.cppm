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

export module nom.feed_handler:deribit_feed_handler;

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.market;
import nom.md;
import :deribit_feed_config;
import :deribit_feed_parser;
import :deribit_ob_builder;
import :feed_handler_bridge;
import :traits;

namespace nom::deribit::detail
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
                return recv_ts_;
            }

        private:
            friend subscriber;
            instrument_ptr instr_;
            clock::time_point recv_ts_{};
        };

        subscriber() : socket_(nom::ctx(this).get_io().get_executor(), url(*cfg().connection->endpoint))
        {
            auto params = socket_.params();
            params.active_ping = ws_params::client_ping_probe{};
            socket_.update_params(params);

            auto& ctx = nom::ctx(this);
            auto subscribed = std::views::filter(
                ctx.instruments(), [](const instrument& instr) { return instr.symbol.exchange == Traits::exchange; });
            const auto count = static_cast<std::size_t>(std::ranges::distance(subscribed));
            const auto& channels = *cfg().channels;
            // The lookup keys borrow the topic strings, so reserve all their storage before indexing them.
            topics_.reserve(count * channels.size());
            if (count > 1)
                instruments_by_topic_.reserve(count * channels.size());

            for (const auto& instr : subscribed)
            {
                if (count == 1)
                    ctx.instr_ = instrument_ptr{instr};
                for (const auto& channel : channels)
                {
                    const auto& topic = topics_.emplace_back(std::format("{}.{}.100ms", channel, instr.symbol.name));
                    if (count > 1)
                        instruments_by_topic_.emplace(topic, instrument_ptr{instr});
                }
            }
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
            const nlohmann::json request = {
                {"jsonrpc", "2.0"}, {"id", 1}, {"method", "public/subscribe"}, {"params", {{"channels", topics_}}}};
            if (!socket.send(request.dump()))
                fail("could not send subscription");
        }

        void operator()(web_socket&, const nom::event::ws_data& frame)
        {
            const auto payload = frame.sv_data();
            if (field(payload, R"("method")") != "subscription")
                return on_reply(payload);

            auto& ctx = nom::ctx(this);
            if (!instruments_by_topic_.empty())
            {
                const auto topic = field(payload, R"("channel")");
                const auto found = instruments_by_topic_.find(topic);
                if (found == instruments_by_topic_.end())
                {
                    LERROR(
                        "{} received data for an unsubscribed channel '{}'", enum_to_string(Traits::exchange), topic);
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
        NOM_GCC16_NOINLINE const typename Traits::feed_config& cfg() noexcept
        {
            return nom::ctx(this).cfg();
        }

        // Deribit sends plain method and channel strings. Leave the data object to the feed parser.
        static std::string_view field(std::string_view text, std::string_view key) noexcept
        {
            const auto pos = text.find(key);
            if (pos == text.npos)
                return {};
            const auto colon = text.find_first_not_of(" \t\r\n", pos + key.size());
            if (colon == text.npos || text[colon] != ':')
                return {};
            const auto begin = text.find_first_not_of(" \t\r\n", colon + 1);
            if (begin == text.npos || text[begin] != '"')
                return {};
            const auto end = text.find('"', begin + 1);
            if (end == text.npos)
                return {};
            return text.substr(begin + 1, end - begin - 1);
        }

        void on_reply(std::string_view payload)
        {
            try
            {
                const auto reply = nlohmann::json::parse(payload);
                if (reply.contains("error"))
                    fail(reply.at("error").dump());
                else if (reply.value("id", 0) == 1 &&
                         !std::ranges::is_permutation(topics_, reply.at("result").get<std::vector<std::string>>()))
                    fail("Exchange acknowledged an incomplete subscription");
            }
            catch (const nlohmann::json::exception& error)
            {
                fail(error.what());
            }
        }

        void fail(std::string_view reason)
        {
            LERROR("{} feed failed: {}", enum_to_string(Traits::exchange), reason);
            relay<Traits>::pass_response(this, nom::event::app_failed{});
        }

        web_socket socket_;
        std::vector<std::string> topics_;
        std::unordered_map<std::string_view, instrument_ptr> instruments_by_topic_;
    };
} // namespace nom::deribit::detail

export namespace nom
{
    template <typename ParentTraits, exchange Exchange>
        requires(Exchange == exchange::deribit_spot || Exchange == exchange::deribit_perp)
    struct exchange_feed_handler<ParentTraits, Exchange>
    {
        struct assembly : nom::assembly<assembly,
                                        detail::feed_handler_bridge,
                                        deribit::ob_builder,
                                        deribit::feed_parser,
                                        deribit::detail::subscriber>
        {
            using parent = feed_handler<ParentTraits>;
            static constexpr nom::exchange exchange = Exchange;
            using feed_config = deribit::feed_config;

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
