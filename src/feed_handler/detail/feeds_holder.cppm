// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

#include <cassert>
#include <spd_logger/logging.h>

export module nom.feed_handler:feeds_holder;

import std;
import nom.core;
import nom.market;
import :feed_handler_config;
import :traits;

namespace nom::detail
{
    template <typename Feed> struct feed_index
    {
        Feed* feed{};
    };

    template <typename ParentTraits, typename SupportedFeeds> struct feeds_holder;

    template <typename ParentTraits, template <exchange...> typename SupportedFeeds, exchange... Exchanges>
    struct feeds_holder<ParentTraits, SupportedFeeds<Exchanges...>>
        : private feed_index<typename SupportedFeeds<Exchanges...>::template feed<ParentTraits, Exchanges>>...
    {
        static_assert(sizeof...(Exchanges) > 0, "At least one supported exchange is required");
        using parent = feed_handler<ParentTraits>;
        using supported_feeds = SupportedFeeds<Exchanges...>;
        template <exchange Exchange> using feed = typename supported_feeds::template feed<ParentTraits, Exchange>;

        // Delegation ensures ~feeds_holder() destroys completed feeds if a later constructor throws.
        feeds_holder(parent* owner, const feed_handler_config& config) : feeds_holder()
        {
            for (const auto& [exchange, feed_config] : config)
            {
                if (!supported_feeds::contains(exchange))
                    LINFO("Ignoring disabled feed {}", enum_to_string(exchange));
            }

            const auto size = (feed_size<Exchanges>(config) + ...);
            if (size == 0)
                throw std::invalid_argument("/feed_handler: no selected exchange has a feed configuration");

            arena_.resize(size);
            std::size_t offset{};
            (init_feed<Exchanges>(owner, config, offset), ...);
        }

        feeds_holder(const feeds_holder&) = delete;
        feeds_holder& operator=(const feeds_holder&) = delete;

        ~feeds_holder()
        {
            (destroy_feed<Exchanges>(), ...);
        }

        template <exchange Exchange> feed<Exchange>* get_feed() noexcept
        {
            return feed_index<feed<Exchange>>::feed;
        }

        template <typename Event> void request_all(Event command)
        {
            // TODO: If a child triggers app_stop synchronously during app_start, skip the remaining
            // starts in this broadcast. A later restart must still reach every configured feed.
            (request<Exchanges>(command), ...);
        }

    private:
        feeds_holder() = default;

        template <exchange Exchange> static std::size_t feed_size(const feed_handler_config& config) noexcept
        {
            using feed_type = feed<Exchange>;
            // Allow for the maximum padding before this feed, regardless of the current address.
            constexpr auto size = sizeof(feed_type) + (alignof(feed_type) - 1);
            static_assert(size <= std::numeric_limits<std::size_t>::max() / sizeof...(Exchanges));
            return config.has_config<Exchange>() ? size : 0;
        }

        template <exchange Exchange>
        void init_feed(parent* owner, const feed_handler_config& config, std::size_t& offset)
        {
            if (!config.has_config<Exchange>())
                return;

            LINFO("Initializing {} feed", enum_to_string(Exchange));
            using feed_type = feed<Exchange>;
            void* storage = arena_.data() + offset;
            auto space = arena_.size() - offset;
            auto* slot = static_cast<feed_type*>(std::align(alignof(feed_type), sizeof(feed_type), storage, space));
            assert(slot);
            auto& child = feed_index<feed_type>::feed;
            child = std::construct_at(slot, owner, config.get_config<Exchange>());
            offset = arena_.size() - space + sizeof(feed_type);
        }

        template <exchange Exchange> void destroy_feed() noexcept
        {
            if (auto* child = get_feed<Exchange>())
                std::destroy_at(child);
        }

        template <exchange Exchange, typename Event> void request(Event command)
        {
            if (auto* child = get_feed<Exchange>())
                child->request(command);
        }

        std::vector<std::byte> arena_;
    };
} // namespace nom::detail
