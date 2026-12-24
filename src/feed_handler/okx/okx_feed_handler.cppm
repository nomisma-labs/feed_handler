// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:okx_feed_handler;

import nom.core;
import nom.market;
import :feed_handler_bridge;
import :okx_feed_config;
import :okx_feed_parser;
import :okx_md_subscriber;
import :okx_ob_builder;
import :traits;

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
                                        okx::detail::md_subscriber>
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
