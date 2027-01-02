// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:time_originator;

import std;
import nom.core;
import :traits;

export namespace nom::sim
{
    // Advance the exchange clock before the builder changes the native book or the bridge publishes the next row.
    template <typename Traits> struct time_originator
    {
        template <std::derived_from<distinct_event_tag> Event> void on_response(const Event& event)
        {
            auto& ctx = nom::ctx(this);
            ctx.update_time(ctx.feed_data().orig_ts);
            relay<Traits>::pass_response(this, event);
        }
    };
} // namespace nom::sim
