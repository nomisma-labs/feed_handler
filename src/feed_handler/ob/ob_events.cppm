// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:ob_events;

import std;
import nom.core;
import nom.market;
import :order_book;

export namespace nom
{
    namespace ob
    {
        struct builder_traits
        {
            static constexpr bool emit_sim_ob_update_events = false;
        };
    } // namespace ob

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
