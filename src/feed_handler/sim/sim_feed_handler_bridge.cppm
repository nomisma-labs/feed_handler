// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:sim_feed_handler_bridge;

import std;
import nom.core;
import nom.market;
import :order_book;
import :traits;

namespace nom::sim::detail
{
    template <typename Traits> struct sim_feed_handler_bridge
    {
        using parent_type = typename Traits::parent;

        class context_mixin
        {
        public:
            context_mixin(parent_type* owner, const jcfg::raw_config&) : parent_(owner)
            {
            }

            auto& parent() const noexcept
            {
                return nom::ctx(parent_);
            }

            const auto& instruments() const noexcept
            {
                return parent().instruments();
            }

            std::span<ob::order_book> shared_native_books() const noexcept
            {
                return parent_->shared_native_books();
            }

            void update_time(clock::time_point ts)
            {
                // Synchronous replay uses the recorded receive time directly.
                if constexpr (requires { parent().update_time(ts); })
                    parent().update_time(ts);
            }

            void set_feed_context(instrument_ptr instr, clock::time_point recv_ts) noexcept
            {
                instr_ = instr;
                recv_ts_ = recv_ts;
            }

            instrument_ptr feed_instrument() const noexcept
            {
                return instr_;
            }

            clock::time_point feed_recv_ts() const noexcept
            {
                return recv_ts_;
            }

        private:
            friend sim_feed_handler_bridge;
            parent_type* parent_;
            instrument_ptr instr_;
            clock::time_point recv_ts_{};
        };

        template <typename Event> void on_response(const Event& event)
        {
            auto& ctx = nom::ctx(this);
            // Timers fired by time_originator must still see the previous parent context.
            if constexpr (std::derived_from<Event, distinct_event_tag>)
                ctx.parent_->set_feed_context(ctx.feed_instrument(), ctx.feed_recv_ts());
            parent_type::relay::pass_response(ctx.parent_, event);
        }
    };
} // namespace nom::sim::detail
