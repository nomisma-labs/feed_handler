// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:okx_feed_events;

import std;
import nom.core;
import nom.market;
import :traits;

export namespace nom::okx
{
    struct feed_data
    {
        clock::time_point recv_ts, orig_ts;

        struct quote
        {
            std::string_view price, qty;
        };
        struct ticker_quotes
        {
            quote bid, ask;
        };
        struct trade_fields
        {
            std::string_view price, qty, trade_id;
            nom::side side;
        };

        // The notification selects the fields to read. Book boundaries expose only the timestamps.
        union
        {
            quote level{};
            ticker_quotes ticker;
            trade_fields trade;
        };
    };
} // namespace nom::okx

export namespace nom::okx::event
{
    struct start_snapshot : distinct_event_tag
    {
    };

    struct start_depth_update : distinct_event_tag
    {
    };

    struct finish_depth_update
    {
    };

    template <nom::side Side> struct level
    {
    };

    struct ticker : distinct_event_tag
    {
    };

    struct trade : distinct_event_tag
    {
    };
} // namespace nom::okx::event
