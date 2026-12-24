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
#include <zlib.h>

export module nom.feed_handler:htx_feed_handler;

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.market;
import nom.md;
import :feed_handler_bridge;
import :htx_feed_config;
import :htx_feed_parser;
import :htx_ob_builder;
import :subscriber_context;
import :traits;

namespace nom::htx::detail
{
    // Each compressed WebSocket message contains one gzip stream. Keep the decoder and its storage between frames.
    class gzip_decoder
    {
    public:
        gzip_decoder() : buffer_(16384)
        {
            if (inflateInit2(&stream_, MAX_WBITS + 16) != Z_OK)
                throw std::runtime_error("Cannot initialize HTX gzip decoder");
        }

        gzip_decoder(const gzip_decoder&) = delete;
        gzip_decoder& operator=(const gzip_decoder&) = delete;

        ~gzip_decoder()
        {
            inflateEnd(&stream_);
        }

        std::string_view decode(std::string_view payload)
        {
            if (!payload.starts_with("\x1f\x8b"))
                return payload;
            if (inflateReset(&stream_) != Z_OK)
                throw std::runtime_error("Cannot reset HTX gzip decoder");
            stream_.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(payload.data()));
            stream_.avail_in = static_cast<uInt>(payload.size());
            for (;;)
            {
                stream_.next_out = reinterpret_cast<Bytef*>(buffer_.data() + stream_.total_out);
                stream_.avail_out = static_cast<uInt>(buffer_.size() - stream_.total_out);
                const auto status = inflate(&stream_, Z_NO_FLUSH);
                if (status == Z_STREAM_END && stream_.avail_in == 0)
                    return {buffer_.data(), stream_.total_out};
                if (status != Z_OK || stream_.avail_out != 0)
                    throw std::runtime_error("Invalid HTX gzip message");
                constexpr std::size_t limit = ws_params::default_max_message_size;
                if (buffer_.size() >= limit)
                    throw std::runtime_error("HTX decoded message exceeds maximum size");
                buffer_.resize(std::min(buffer_.size() * 2, limit));
            }
        }

    private:
        z_stream stream_{};
        std::vector<char> buffer_;
    };

    template <typename Traits> class subscriber
    {
    public:
        using context_mixin = nom::detail::subscriber_context<subscriber>;

        subscriber()
            : socket_(nom::ctx(this).get_io().get_executor(), url(cfg().connection.endpoint)),
              subscribe_timer_(nom::ctx(this).create_timer("htx.subscribe"))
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

                for (const auto& channel : channels)
                {
                    const nlohmann::json request = {{"sub", std::format("market.{}.{}", instr.symbol.name, channel)},
                                                    {"id", std::to_string(requests_.size() + 1)}};
                    requests_.push_back(request.dump());
                }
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
            next_request_ = 0;
            subscribe();
        }

        void operator()(web_socket&, const nom::event::ws_data& frame)
        {
            std::string_view payload;
            try
            {
                payload = decoder_.decode(frame.sv_data());
            }
            catch (const std::runtime_error& error)
            {
                return fail(error.what());
            }
            auto channel = nom::detail::extract_json_field(payload, R"("ch")");
            if (channel.empty())
                return on_control(payload);
            constexpr std::string_view prefix = "market.";
            if (!channel.starts_with(prefix))
                return;

            auto& ctx = nom::ctx(this);
            if (!instruments_by_name_.empty())
            {
                channel.remove_prefix(prefix.size());
                const auto symbol = channel.substr(0, channel.find('.'));
                const auto found = instruments_by_name_.find(symbol);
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
        NOM_GCC16_NOINLINE const feed_config& cfg() noexcept
        {
            return nom::ctx(this).cfg();
        }

        void subscribe()
        {
            if (!socket_.is_connected() || next_request_ == requests_.size())
                return;
            if (!socket_.send(requests_[next_request_]))
                return fail("could not send subscription");
            if (++next_request_ < requests_.size())
                subscribe_timer_.arm_after(std::chrono::milliseconds{200});
        }

        void on_control(std::string_view payload)
        {
            try
            {
                const auto message = nlohmann::json::parse(payload);
                if (message.value("status", "") == "error")
                    return fail(payload);
                if (message.contains("ping"))
                {
                    const nlohmann::json reply = {{"pong", message.at("ping")}};
                    if (!socket_.send(reply.dump()))
                        fail("could not send pong");
                }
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
        std::unordered_map<std::string_view, instrument_ptr> instruments_by_name_;
        timer subscribe_timer_;
        std::vector<std::string> requests_;
        std::size_t next_request_{};
        gzip_decoder decoder_;
    };
} // namespace nom::htx::detail

export namespace nom
{
    template <typename ParentTraits, exchange Exchange>
        requires(Exchange == exchange::htx_spot || Exchange == exchange::htx_perp)
    struct exchange_feed_handler<ParentTraits, Exchange>
    {
        struct assembly : nom::assembly<assembly,
                                        detail::feed_handler_bridge,
                                        htx::ob_builder,
                                        htx::feed_parser,
                                        htx::detail::subscriber>
        {
            using parent = feed_handler<ParentTraits>;
            static constexpr nom::exchange exchange = Exchange;
            using feed_config = htx::feed_config;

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
