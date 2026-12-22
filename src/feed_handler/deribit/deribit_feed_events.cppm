// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler.deribit:feed_events;

import std;
import nom.core;
import nom.feed_handler;
import nom.market;

export namespace nom::deribit
{
    struct feed_data
    {
        clock::time_point recv_ts, orig_ts;

        struct quote
        {
            double price, qty;
        };
        struct ticker_quotes
        {
            quote bid, ask;
        };
        struct trade_fields
        {
            double price, qty;
            std::string_view trade_id;
            nom::side side;
        };

        // Only trade_id borrows storage from the parser, for the duration of the callback.
        union
        {
            quote level{};
            ticker_quotes ticker;
            trade_fields trade;
        };
    };

    namespace event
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
    } // namespace event
} // namespace nom::deribit
