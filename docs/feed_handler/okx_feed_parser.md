# `nom::okx::feed_parser`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

The [parser][parser] participates in the [feed processing workflow][workflow] by decoding public OKX `books`,
`tickers`, and `trades` messages. It delivers one level, quote, or trade at a time so the
[native OB builder][okx_ob_builder] can apply each update as it arrives.

## Configuration

The parser has no JSON settings. For parse diagnostics, initialize `nom::main_logger`
before starting a feed.

## Exposed context

`ctx.feed_data()` exposes the parsed data for the current trade, ticker, or OB level via a union.

The notification type tells the consumer which union member to read. Prices, quantities,
and trade IDs are `std::string_view` values borrowed from the parser. The OB builder reads
these values while handling the event synchronously and copies any text it needs later.
`ctx.feed_instrument()` exposes the source symbol and instrument information.

## Emitted events

Only the first notification of each parsed `data` row derives from `nom::distinct_event_tag`.
Later in the assembly pipe, the type tag is used to identify the event header.
The first notification is `start_snapshot` or `start_depth_update` for books and
`ticker` or `trade` for the other channels.

| Notification | When it fires and what to read from `feed_data()` |
| --- | --- |
| `nom::okx::event::start_snapshot` | Opens a `books` snapshot row. |
| `nom::okx::event::start_depth_update` | Opens an incremental `books` row. |
| `nom::okx::event::level<Side>` | One bid (`nom::side::buy`) or ask (`nom::side::sell`). Read `level.price` and `level.qty`. |
| `nom::okx::event::finish_depth_update` | Closes either kind of book row, including one with two empty sides. |
| `nom::okx::event::ticker` | One row with `bidPx`, `bidSz`, `askPx`, and `askSz`. Read `ticker.bid` and `ticker.ask`. |
| `nom::okx::event::trade` | One row with `px`, `sz`, `tradeId`, and the taker `side`. Read `trade.price`, `trade.qty`, `trade.trade_id`, and `trade.side`. |

## Processed events

The parser receives `nom::event::market_data` from either [source][sources]. The source
has already selected `ctx.feed_instrument()` for the whole message. The parser ignores
wire instrument IDs, messages with an `event` field, and channels other than `books`,
`tickers`, and `trades`.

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

For this row, the parser emits `start_snapshot`, `level<nom::side::buy>`, `level<nom::side::sell>`,
and `finish_depth_update` in [that order](README.md#building-the-native-order-book-and-publishing-events).

[Feed handler module][feed] · [Parser implementation][parser] · [Feed data and event types][events]

[workflow]: README.md#okx-feed-handler
[okx_ob_builder]: okx_ob_builder.md
[feed]: README.md
[sources]: DESIGN.md#feed-sources
[parser]: ../../src/feed_handler/okx/okx_feed_parser.cppm
[events]: ../../src/feed_handler/okx/okx_feed_events.cppm

<!-- Reviewed and approved -->