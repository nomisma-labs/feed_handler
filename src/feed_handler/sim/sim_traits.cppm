// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:sim_traits;

import nom.market;
import :traits;

namespace nom::detail
{
    template <typename ParentTraits, exchange Exchange> struct sim_exchange_feed_handler;

    template <exchange... Exchanges> struct sim_supported_feeds : supported_feeds<Exchanges...>
    {
        template <typename ParentTraits, exchange Exchange>
        using feed = typename sim_exchange_feed_handler<ParentTraits, Exchange>::feed;
    };

    template <exchange... Exchanges> constexpr auto as_simulated_feeds(supported_feeds<Exchanges...>)
    {
        return sim_supported_feeds<Exchanges...>{};
    }

    using simulated_feeds = decltype(as_simulated_feeds(feed_handler_traits::supported_feeds{}));
} // namespace nom::detail
