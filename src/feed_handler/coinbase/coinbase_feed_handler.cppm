// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

export module nom.feed_handler:coinbase_feed_handler;

import std;
import nom.core;
import nom.market;
import :coinbase_feed_config;
import :coinbase_feed_parser;
import :coinbase_md_subscriber;
import :coinbase_ob_builder;
import :deribit_md_subscriber;
import :feed_handler_bridge;
import :traits;

export namespace nom
{
    template <typename ParentTraits, exchange Exchange>
        requires(Exchange == exchange::coinbase_spot || Exchange == exchange::coinbase_perp)
    struct exchange_feed_handler<ParentTraits, Exchange>
    {
        static constexpr bool spot = Exchange == exchange::coinbase_spot;

        template <typename Traits>
        using md_subscriber =
            std::conditional_t<spot, coinbase::detail::md_subscriber<Traits>, deribit::detail::md_subscriber<Traits>>;

        struct assembly : nom::assembly<assembly,
                                        detail::feed_handler_bridge,
                                        coinbase::ob_builder,
                                        coinbase::feed_parser,
                                        md_subscriber>
        {
            using parent = feed_handler<ParentTraits>;
            static constexpr nom::exchange exchange = Exchange;
            using feed_config = std::conditional_t<spot, coinbase::spot_feed_config, coinbase::perp_feed_config>;

            struct custom_traits : event_suppressors, ob::builder_traits
            {
                static constexpr bool shared_native_books = true;
                static constexpr bool emit_ob_level_updates =
                    apply_custom_traits_t<ParentTraits, ob::builder_traits>::emit_ob_level_updates;
                using suppressed_requests = apply_custom_traits_t<ParentTraits, event_suppressors>::suppressed_requests;
            };
        };

        using feed = nom::relay<assembly>;
    };
} // namespace nom
