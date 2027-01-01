// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:sim_traits;

import nom.market;

export namespace nom::sim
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
} // namespace nom::sim

namespace nom::sim::detail
{
    // Validation accepts every implemented replay feed, including feeds disabled by an assembly.
    using available_feeds = supported_feeds<exchange::okx_spot,
                                            exchange::okx_perp,
                                            exchange::deribit_spot,
                                            exchange::deribit_perp,
                                            exchange::coinbase_spot,
                                            exchange::coinbase_perp,
                                            exchange::crypto_com_spot,
                                            exchange::crypto_com_perp,
                                            exchange::htx_spot,
                                            exchange::htx_perp>;
} // namespace nom::sim::detail

export namespace nom::sim
{
    struct feed_handler_traits
    {
        using supported_feeds = detail::available_feeds;
    };
} // namespace nom::sim
