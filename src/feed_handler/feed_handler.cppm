// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

export module nom.feed_handler;

import std;
import nom.core;
import nom.market;

export import :traits;
export import :feed_handler_config;
export import :feed_handler_bridge;
export import :feeds_holder;
export import :file_feed_stream;
export import :file_feeder;
export import :time_originator;
export import :feed_delay_channel;
export import :sim_traits;
export import :sim_feed_handler_config;
export import :sim_feed_handler_bridge;
export import :sim_exchange_feed_handler;
export import :sim_pacer;
export import :sim_feed_handler;
export import :ob_types;
export import :order_book;
export import :ob_events;
export import :sim_ob_builder;
export import :sim_ob_validator;
export import :subscriber_context;
export import :crypto_com_feed_events;
export import :crypto_com_feed_parser;
export import :crypto_com_ob_builder;
export import :crypto_com_feed_config;
export import :crypto_com_md_subscriber;
export import :crypto_com_feed_handler;
export import :htx_feed_events;
export import :htx_feed_parser;
export import :htx_ob_builder;
export import :htx_feed_config;
export import :htx_md_subscriber;
export import :htx_feed_handler;
export import :coinbase_feed_events;
export import :coinbase_feed_parser;
export import :coinbase_ob_builder;
export import :coinbase_feed_config;
export import :coinbase_md_subscriber;
export import :coinbase_feed_handler;
export import :deribit_feed_events;
export import :deribit_feed_parser;
export import :deribit_ob_builder;
export import :deribit_feed_config;
export import :deribit_md_subscriber;
export import :deribit_feed_handler;
export import :okx_feed_events;
export import :okx_feed_parser;
export import :okx_ob_builder;
export import :okx_feed_config;
export import :okx_md_subscriber;
export import :okx_feed_handler;

export namespace nom
{
    // In synchronous assemblies the strategy sees the instrument being processed by the feed.
    template <typename Traits> struct current_instrument_accessor
    {
        struct context_mixin
        {
            instrument_ptr current_instrument() const noexcept
            {
                return nom::ctx<Traits>(this).feed_instrument();
            }
        };
    };

    template <typename Traits> struct feed_handler
    {
        using relay = nom::relay<Traits>;
        using supported_feeds = typename apply_custom_traits_t<Traits, feed_handler_traits>::supported_feeds;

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

            const ob::order_book& get_native_ob(inst_id id) const noexcept
            {
                return books_[id.id];
            }

            const ob::order_book& curr_native_ob() const noexcept
            {
                return get_native_ob(instr_->id);
            }

        private:
            friend feed_handler;
            std::vector<ob::order_book> books_ = ob::detail::make_order_books(nom::ctx<Traits>(this).instruments());
            instrument_ptr instr_;
            clock::time_point recv_ts_{};
        };

        feed_handler() : feeds_(this, nom::ctx(this).cfg().feed_handler)
        {
        }

        feed_handler(const feed_handler&) = delete;
        feed_handler& operator=(const feed_handler&) = delete;

        std::span<ob::order_book> shared_native_books() noexcept
        {
            return nom::ctx(this).books_;
        }

        void set_feed_context(instrument_ptr instr, clock::time_point recv_ts) noexcept
        {
            auto& ctx = nom::ctx(this);
            ctx.instr_ = instr;
            ctx.recv_ts_ = recv_ts;
        }

        void on_request(const auto& command)
        {
            feeds_.request_all(command);
            relay::pass_request(this, command);
        }

    private:
        detail::feeds_holder<Traits, supported_feeds> feeds_;
    };
} // namespace nom
