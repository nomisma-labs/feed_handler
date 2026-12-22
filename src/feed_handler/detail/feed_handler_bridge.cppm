// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:feed_handler_bridge;

import std;
import nom.core;
import :order_book;

export namespace nom::detail
{
    template <typename ChildTraits> struct feed_handler_bridge
    {
        using parent = typename ChildTraits::parent;
        using feed_config = typename ChildTraits::feed_config;

        class context_mixin
        {
        public:
            context_mixin(parent* owner, const feed_config& config) : parent_(owner), config_(config)
            {
            }

            const feed_config& cfg() const noexcept
            {
                return config_;
            }

            const auto& instruments() const noexcept
            {
                return nom::ctx(parent_).instruments();
            }

            std::span<ob::order_book> shared_native_books() const noexcept
            {
                return nom::ctx(parent_).books_;
            }

            auto& get_io() const noexcept
            {
                return nom::ctx(parent_).io;
            }

            auto create_timer(std::string name) const
            {
                return nom::ctx(parent_).create_timer(std::move(name));
            }

        private:
            friend feed_handler_bridge;
            parent* parent_;
            const feed_config& config_;
        };

        template <typename Event> void on_response(const Event& event)
        {
            nom::ctx(this).parent_->template pass_feed_response<ChildTraits::exchange>(event);
        }
    };
} // namespace nom::detail
