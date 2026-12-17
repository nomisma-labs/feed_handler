// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:events;

import std;
import nom.core;
import nom.market;
import :order_book;

export namespace nom
{
    namespace event
    {
        struct ticker
        {
            ob::level bid, ask;
        };

        struct trade
        {
            ob::price price{};
            ob::qty qty{};
            nom::side side{};
            std::string trade_id;
        };

        struct finish_ob_update
        {
        };

        namespace sim
        {
            struct feed_started
            {
                clock::hour_point start_time;
            };

            struct feed_finished
            {
                clock::time_point last_recv_ts;
            };

            struct ob_reset
            {
            };

            struct start_ob_update
            {
            };

            // Absolute resting quantity at this price. Zero removes the level.
            template <nom::side Side> struct ob_level_update : ob::level
            {
            };
        } // namespace sim
    } // namespace event
} // namespace nom
