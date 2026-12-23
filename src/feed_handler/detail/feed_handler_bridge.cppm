// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:feed_handler_bridge;

import std;
import nom.core;
import nom.market;
import :order_book;

export namespace nom::detail
{
    template <typename ChildTraits> struct feed_handler_bridge
    {
        using parent_type = typename ChildTraits::parent;
        using feed_config = typename ChildTraits::feed_config;

        class context_mixin
        {
        public:
            context_mixin(parent_type* owner, const jcfg::raw_config& config)
                : parent_(owner), config_(parse_config(config))
            {
                if (const auto result = config_.validate(); !result)
                    throw std::invalid_argument(
                        std::format("/feed_handler/{}{}", enum_to_string(ChildTraits::exchange), result.error()));
            }

            auto& parent() const noexcept
            {
                return nom::ctx(parent_);
            }

            const feed_config& cfg() const noexcept
            {
                return config_;
            }

            const auto& instruments() const noexcept
            {
                return parent().instruments();
            }

            std::span<ob::order_book> shared_native_books() const noexcept
            {
                return parent().books_;
            }

            auto& get_io() const noexcept
            {
                return parent().io;
            }

            auto create_timer(std::string name) const
            {
                return parent().create_timer(std::move(name));
            }

        private:
            friend feed_handler_bridge;

            static feed_config parse_config(const jcfg::raw_config& config)
            {
                try
                {
                    return config.get<feed_config>();
                }
                catch (const std::bad_alloc&)
                {
                    throw;
                }
                catch (const std::exception& error)
                {
                    throw std::invalid_argument(
                        std::format("/feed_handler/{}: {}", enum_to_string(ChildTraits::exchange), error.what()));
                }
            }

            parent_type* parent_;
            feed_config config_;
        };

        template <typename Event> void on_response(const Event& event)
        {
            nom::ctx(this).parent_->template pass_feed_response<ChildTraits::exchange>(event);
        }
    };
} // namespace nom::detail
