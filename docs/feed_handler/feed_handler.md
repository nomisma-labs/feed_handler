# `nom::feed_handler`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

`nom::feed_handler` lets one consumer receive order book updates, tickers and
trades from several exchanges. It creates one child assembly per active
exchange and owns one native order book per instrument. Each child runs its
own parser and builder. All children use the IDs assigned by the
[instrument store][store].

Link the CMake target `nom::feed_handler` and use `import nom.feed_handler;`.
In the [live_feeder assembly][app], the instrument store and the consumer
both precede the node. Responses travel back through the assembly, so the
same consumer handles updates from every child.

## Configuration

Add a `nom::feed_handler_config feed_handler` field to the application
configuration. The keys under `feed_handler` are exact exchange names.
An empty object enables the exchange with its defaults. Omit the key to
leave the exchange disabled.

This [live_feeder][live] configuration creates **two feeds and three books**.
The OKX spot feed subscribes to books for both BTC and ETH. The Deribit
perpetual feed uses its default channels for BTC.

```json
{
  "instruments": [
    {"symbol": "okx_spot.BTC-USDT", "tick_size": 0.1, "lot_size": 0.00000001, "min_ord_size": 0.00001},
    {"symbol": "okx_spot.ETH-USDT", "tick_size": 0.01, "lot_size": 0.000001, "min_ord_size": 0.0001},
    {"symbol": "deribit_perp.BTC-PERPETUAL", "tick_size": 0.5, "lot_size": 10, "min_ord_size": 10}
  ],
  "feed_handler": {
    "okx_spot": {"channels": ["books"]},
    "deribit_perp": {}
  }
}
```

### Feed selection

The [supported_feeds trait][traits] determines at compile time which exchanges
the assembly can run. The default live feeds cover spot and perpetual markets on OKX,
Deribit, Coinbase, Crypto.com and HTX. Spot and perpetual markets have
separate exchange keys and separate children.

To restrict the assembly to OKX spot, derive its `custom_traits` from
`nom::feed_handler_traits` and add this alias inside it.

```cpp
using supported_feeds = nom::supported_feeds<nom::exchange::okx_spot>;
```

With this restriction, the same configuration creates **one feed and three books**.
The Deribit book stays empty. The instrument store assigns IDs in
configuration order, so changing the active feeds leaves the IDs unchanged.

### Validation

1. When loading the JSON, [feed_handler_config][config] rejects unknown
   exchange names and keeps each exchange's settings as raw JSON.
2. In `live_feeder`, `--check-config` calls `nom::validate_instruments` and
   then `feed_handler.validate(instruments)`. Every configured exchange
   needs a matching instrument, even if the assembly excludes that exchange.
3. During construction, the [feed holder][holder] skips unsupported exchanges.
   Each selected child parses and validates its own settings. Construction
   fails if no configured exchange is supported.

## Exposed context

In a consumer callback, `ctx` is the context returned by `nom::ctx(this)`.

| Accessor | What the consumer reads |
| --- | --- |
| `ctx.feed_instrument()` | The instrument selected for the current feed event. Use `->symbol` or `->id` to identify it. |
| `ctx.feed_recv_ts()` | The receive timestamp of the source message. All rows in that message share it. |
| `ctx.curr_native_ob()` | A read-only reference to the selected instrument's native book. |
| `ctx.get_native_ob(id)` | A read-only reference to any native book by its store-issued ID. |

Before the first market data event, `feed_instrument()` refers to
`instrument::invalid`. Use `curr_native_ob()` only after an instrument has
been selected. Book references reflect later changes. Copy the levels
during the callback to retain a snapshot.

## Emitted events

Each child has a bridge that forwards platform events to the parent relay.
Event names below are relative to `nom::event`.

| Event | What the consumer sees |
| --- | --- |
| `start_ob_snapshot` | The previous book. The builder clears both sides after this callback. |
| `start_ob_update` | The previous book. The builder retains levels untouched by the update. |
| `sim::ob_level_update<Side>` | The price and new absolute quantity after a level change. Zero removes the level. |
| `finish_ob_update` | The completed book in `ctx.curr_native_ob()`, including after a row with no levels. |
| `ticker` or `trade` | A quote or trade for the selected instrument. |
| `app_failed` | A live subscriber reported a failure. In `live_feeder`, `app_control` stops all feeds. |

Each book row has one empty start event and one empty finish event. To
receive individual levels as well, derive the parent's `custom_traits` from
`nom::ob::builder_traits` and set `emit_ob_level_updates` to `true`. The
default live feeds leave this option off.

## Processed events

The handler sends each request, including `app_health_check`, to all active
children in `supported_feeds` order, then passes it along the parent relay.
On `app_start`, live subscribers connect and subscribe. On `app_stop`, they
close their connections. A restart reuses the children constructed with the
assembly.

## Internal logic

### Live feeds

Each [live child][child] has its own connection and shares the parent's I/O loop.
In the example above, an ETH update arrives on the OKX connection. The
[subscriber][subscriber] reads `arg.instId` and selects `ETH-USDT`, instrument
ID 1. The [parser][parser] decodes the message, and the [native builder][builder]
writes directly to book 1 in the parent's array.

The [live bridge][bridge] recognizes the first platform event of a row by
`nom::distinct_event_tag`. Before forwarding it, the bridge sets the parent's
instrument and receive timestamp and updates the live clock. The book header,
levels and finish all share that selection. During the finish callback,
`ctx.curr_native_ob()` and `ctx.get_native_ob(ctx.feed_instrument()->id)`
refer to the same book. In `live_feeder`, `nom::current_instrument_accessor`
also exposes the selected instrument as `ctx.current_instrument()`.

### Exchange-specific behavior

The same parsers handle live messages and replayed captures. On [OKX][builder],
[Deribit][deribit], Coinbase and Crypto.com, a snapshot establishes the book
and subsequent updates change individual levels. HTX replaces both sides
with every depth message.

- **[Coinbase][coinbase]** spot sends a `snapshot` followed by `l2update`
  batches that can change both sides. A `match` reports the maker's side,
  so a maker buy becomes a sell in the platform trade event. Perpetuals use
  the Deribit JSON-RPC format. The parser checks `prev_change_id` against the
  last `change_id` for that instrument. Both markets emit Coinbase events.
- **[Crypto.com][crypto]** can include market data in the first subscription
  reply. The parser processes those rows immediately. It treats `book` as a
  snapshot and `book.update` as an incremental update. It rejects an update
  if `pu` differs from the previous `u` for that instrument.
- **[HTX][htx]** spot trades use `tradeId` because the composite `id` can
  exceed 64 bits. Perpetual depth and trade sizes are in contracts. The
  parser reads the trade's `amount` field to keep both in the same units.

### Multi-exchange replay

The simulator's [sim_feeder application][sim] selects `nom::simulated_feeds`
as its `supported_feeds` type. Each child registers a callback with one
replay source. The source merges captures by receive time and routes each
record to the child for its exchange. The parser, native builder and parent
books work as they do for live data.

The simulator's delay channel delivers updates at their recorded receive
times. By then, the native feed may already be processing another instrument.
A strategy downstream of the channel reads
`ctx.current_instrument()` and the [simulation book][simulation] through
`ctx.curr_sim_ob()`.

[Feed handler module][module] · [Node implementation][node] · [Node tests][tests]

[store]: instrument_store.md
[app]: ../../apps/okx/live_feeder/main.cpp
[live]: ../../apps/okx/live_feeder/README.md
[traits]: ../../src/feed_handler/traits.cppm
[config]: ../../src/feed_handler/feed_handler_config.cppm
[holder]: ../../src/feed_handler/detail/feeds_holder.cppm
[child]: ../../src/feed_handler/okx/okx_feed_handler.cppm
[subscriber]: ../../src/feed_handler/okx/okx_md_subscriber.cppm
[parser]: okx_feed_parser.md
[builder]: okx_ob_builder.md
[bridge]: ../../src/feed_handler/detail/feed_handler_bridge.cppm
[deribit]: ../../apps/deribit/deribit_feed_replay/README.md#deribit-messages
[coinbase]: ../../src/feed_handler/coinbase/coinbase_feed_parser.cppm
[crypto]: ../../src/feed_handler/crypto_com/crypto_com_feed_parser.cppm
[htx]: ../../src/feed_handler/htx/htx_feed_parser.cppm
[sim]: https://github.com/nomisma-labs/simulator/blob/master/apps/sim_feeder/main.cpp
[simulation]: sim_ob_builder.md
[module]: README.md
[node]: ../../src/feed_handler/feed_handler.cppm
[tests]: ../../tests/unit/okx_feed/feed_handler_test.cxx
