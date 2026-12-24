// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:ob_events;

import std;
import nom.core;
import nom.market;
import :ob_types;
import :traits;

export namespace nom
{
    namespace event
    {
        struct ticker : distinct_event_tag
        {
            ob::level bid, ask;
        };

        struct trade : distinct_event_tag
        {
            ob::price price{};
            ob::qty qty{};
            nom::side side{};
            std::string trade_id;
        };

        // The native book still contains the previous state during either start notification.
        struct start_ob_snapshot : distinct_event_tag
        {
        };

        struct start_ob_update : distinct_event_tag
        {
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

            // Absolute resting quantity at this price. Zero removes the level.
            template <nom::side Side> struct ob_level_update : ob::level
            {
            };
        } // namespace sim
    } // namespace event
} // namespace nom
