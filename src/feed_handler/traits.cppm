// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:traits;

import nom.market;

export namespace nom
{
    template <typename Traits> struct feed_handler;
    template <typename ParentTraits, exchange Exchange> struct exchange_feed_handler;

    template <exchange... Exchanges> struct supported_feeds
    {
        template <typename ParentTraits, exchange Exchange>
        using feed = typename exchange_feed_handler<ParentTraits, Exchange>::feed;

        static constexpr bool contains(nom::exchange exchange) noexcept
        {
            return ((exchange == Exchanges) || ...);
        }
    };

    struct feed_handler_traits
    {
        using supported_feeds = ::nom::supported_feeds<exchange::okx_spot,
                                                       exchange::okx_perp,
                                                       exchange::deribit_spot,
                                                       exchange::deribit_perp,
                                                       exchange::coinbase_spot,
                                                       exchange::coinbase_perp,
                                                       exchange::crypto_com_spot,
                                                       exchange::crypto_com_perp,
                                                       exchange::htx_spot,
                                                       exchange::htx_perp>;
    };

    // Marks the first notification of a logical feed event.
    struct distinct_event_tag
    {
    };

    namespace ob
    {
        struct builder_traits
        {
            static constexpr bool emit_sim_ob_update_events = false;
            static constexpr bool shared_native_books = false;
        };
    } // namespace ob
} // namespace nom
