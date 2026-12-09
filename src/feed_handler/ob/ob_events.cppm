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
            clock::time_point received_at;
            clock::time_point exchange_time;
            ob::level bid, ask;
        };

        struct trade
        {
            clock::time_point received_at;
            clock::time_point exchange_time;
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
            struct ob_reset
            {
            };

            struct start_ob_update
            {
                clock::time_point received_at;
                clock::time_point exchange_time{};
            };

            // Absolute resting quantity at this price. Zero removes the level.
            template <nom::side Side> struct ob_level_update : ob::level
            {
            };
        } // namespace sim
    } // namespace event
} // namespace nom
