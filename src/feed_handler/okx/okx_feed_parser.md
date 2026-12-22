# `nom::okx::feed_parser`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

Decodes public OKX `books`, `tickers`, and `trades` messages. It delivers one level, quote,
or trade at a time so the native builder can apply each update as it arrives.

## Configuration

The parser has no JSON settings. Initialize `nom::main_logger` before starting a feed for
parse diagnostics.

## Exposed context

`ctx.feed_data()` returns a `const nom::okx::feed_data&`. Its `recv_ts` comes from
the socket or capture record. Its `orig_ts` comes from the current row's `ts` in Unix milliseconds.
Both are `nom::clock::time_point` values. All levels in a row share both timestamps.

The notification type tells the consumer which union member to read. Only the timestamps
apply at book boundaries. Prices, quantities, and trade IDs are `std::string_view` values
borrowed from the parser. Read them during the synchronous callback and copy any text needed
later. Use `ctx.feed_instrument()->symbol` for the source symbol.

## Emitted events

All notifications below are empty and belong to `nom::okx::event`.
Only the first notification of each parsed `data` row derives from `nom::distinct_event_tag`.
This is `start_snapshot` or `start_depth_update` for books, and `ticker` or `trade` for the other channels.

| Notification | When it fires and what to read from `feed_data()` |
| --- | --- |
| `start_snapshot` | Opens a `books` snapshot row. Both timestamps are available. |
| `start_depth_update` | Opens an incremental `books` row. Both timestamps are available. |
| `level<Side>` | One bid (`nom::side::buy`) or ask (`nom::side::sell`). Read `level.price` and `level.qty`. |
| `finish_depth_update` | Closes either book row, including one with two empty sides. Only the timestamps apply. |
| `ticker` | One row with `bidPx`, `bidSz`, `askPx`, and `askSz`. Read `ticker.bid` and `ticker.ask`. |
| `trade` | One row with `px`, `sz`, `tradeId`, and taker `side`. Read `trade.price`, `trade.qty`, `trade.trade_id`, and `trade.side`. |

## Processed events

The parser receives `nom::event::market_data` from either [source][sources]. The source
has already selected `ctx.feed_instrument()` for the whole message. The parser ignores
wire instrument IDs, messages with an `event` field and channels other than `books`,
`tickers` and `trades`.

## Internal logic

A reusable simdjson DOM parser decodes the message. The node visits each `data` row and reuses
one union for the current level, ticker, or trade. It reads the first two strings of each book
level as price and quantity. Decimal conversion belongs to the native builder.

This example snapshot has one ask and one bid.

```json
{
  "arg": {"channel": "books", "instId": "BTC-USDT"},
  "action": "snapshot",
  "data": [{
    "asks": [["46814.7", "0.2352883", "0", "4"]],
    "bids": [["46814.6", "0.24599941", "0", "3"]],
    "ts": "1796693806207"
  }]
}
```

For this row the parser emits `start_snapshot`, `level<nom::side::buy>`, `level<nom::side::sell>`,
and `finish_depth_update` in that order. Bids are delivered before asks even when the asks
appear first in the JSON. An invalid row timestamp skips the row. A missing or non-string
price or quantity logs an error and skips just that level, so later levels still reach the builder.

[Feed handler module][feed] · [Parser implementation][parser] · [Feed data and event types][events]

[feed]: ../../../docs/feed_handler/README.md
[sources]: ../../../docs/feed_handler/DESIGN.md#feed-sources
[parser]: okx_feed_parser.cppm
[events]: okx_feed_events.cppm
