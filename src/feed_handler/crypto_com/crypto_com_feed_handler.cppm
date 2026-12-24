// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:crypto_com_feed_handler;

import nom.core;
import nom.market;
import :crypto_com_feed_config;
import :crypto_com_feed_parser;
import :crypto_com_md_subscriber;
import :crypto_com_ob_builder;
import :feed_handler_bridge;
import :traits;

export namespace nom
{
    template <typename ParentTraits, exchange Exchange>
        requires(Exchange == exchange::crypto_com_spot || Exchange == exchange::crypto_com_perp)
    struct exchange_feed_handler<ParentTraits, Exchange>
    {
        struct assembly : nom::assembly<assembly,
                                        detail::feed_handler_bridge,
                                        crypto_com::ob_builder,
                                        crypto_com::feed_parser,
                                        crypto_com::detail::md_subscriber>
        {
            using parent = feed_handler<ParentTraits>;
            static constexpr nom::exchange exchange = Exchange;
            using feed_config = crypto_com::feed_config;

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
