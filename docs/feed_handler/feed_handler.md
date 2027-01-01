# `nom::feed_handler`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

[nom::feed_handler][node] lets one consumer receive order book updates, tickers and
trades from several exchanges. It creates one child assembly per active
exchange. Each child runs its own feed parser and OB builder.

The parent assembly supplies the [instrument store][store] from `nom.market`.
The store owns the instrument definitions and assigns their IDs. The feed handler
owns one native order book per instrument. Each child uses the instrument ID
to update the corresponding book.

In the [live_feeder example][live], responses travel back through the
[parent assembly][app] to the same consumer, `ob_printer`.

```mermaid
flowchart TB
    accTitle: OKX and Deribit child assemblies in one feed handler
    accDescr: The instrument store supplies instruments to the feed handler, which owns the native books. In each child, the subscriber sends market data to the parser, which sends exchange events to the builder. The OKX builder updates books 0 and 1. The Deribit builder updates book 2. Both bridges forward platform events through the parent relay to ob_printer.
    subgraph handler["nom::feed_handler"]
        subgraph holder["nom::detail::feeds_holder"]
            subgraph okx["OKX child assembly (okx_spot)"]
                okxSub["okx::detail::md_subscriber"] -->|market_data| okxParser["okx::feed_parser"]
                okxParser -->|OKX events| okxBuilder["okx::ob_builder"]
                okxBuilder -->|Platform events| okxBridge["feed_handler_bridge"]
            end
            subgraph deribit["Deribit child assembly (deribit_perp)"]
                deribitSub["deribit::detail::md_subscriber"] -->|market_data| deribitParser["deribit::feed_parser"]
                deribitParser -->|Deribit events| deribitBuilder["deribit::ob_builder"]
                deribitBuilder -->|Platform events| deribitBridge["feed_handler_bridge"]
            end
        end
        books["Native order books by instrument ID"]
        okxBuilder -.->|Updates books 0 and 1| books
        deribitBuilder -.->|Updates book 2| books
    end
    store["nom::instrument_store (nom.market)"] -.->|Instruments| books
    okxBridge --> printer["ob_printer"]
    deribitBridge --> printer
    books -.->|"ctx.curr_native_ob()"| printer
```

With the configuration below, [feeds_holder][holder] creates two child assemblies
and forwards requests to both via `request_all()`. Solid arrows show responses.
Dotted arrows show access to the instruments and native books.

## Configuration

The top-level `instruments` array lists the [instrument definitions][instruments]
used by the store. The [feed handler configuration][config] uses
[exchange names from `nom.market`][exchanges] as keys under `feed_handler`.
Each key must match the exchange of at least one configured instrument.

The following configuration creates **two feeds and three books**. The OKX spot feed
subscribes to books for both BTC and ETH. The empty `deribit_perp` object selects the
[default Deribit channels][deribit-config] for BTC.

```json
{
  "instruments": [
    {"symbol": "okx_spot.BTC-USDT", "tick_size": 0.1, "lot_size": 0.00000001, "min_ord_size": 0.00001},
    {"symbol": "okx_spot.ETH-USDT", "tick_size": 0.01, "lot_size": 0.000001, "min_ord_size": 0.0001},
    {"symbol": "deribit_perp.BTC-PERPETUAL", "tick_size": 0.5, "lot_size": 10, "min_ord_size": 10}
  ],
  "feed_handler": {
    "okx_spot": {
      "connection": { "endpoint": "wss://ws.okx.com/ws/v5/public", "heartbeat_sec": 20 },
      "channels": ["books"]
    },
    "deribit_perp": {}
  }
}
```

### Feed selection

The [`supported_feeds` trait][traits] determines at compile time which exchange
feeds the assembly can run. During assembly construction, the handler creates
a child for each supported exchange configured under `feed_handler`. It skips
configured exchanges outside that set and requires at least one active feed.

The default live feeds cover spot and perpetual markets on OKX, Deribit,
Coinbase, Crypto.com, and HTX. Spot and perpetual markets have separate
exchange keys and separate children.

To restrict the assembly to OKX spot, derive its `custom_traits` from
`nom::feed_handler_traits` and add this alias to the derived type.

```cpp
using supported_feeds = nom::supported_feeds<nom::exchange::okx_spot>;
```

With this restriction, the same configuration creates **one feed and three books**.
The Deribit book stays empty. Restricting the feeds leaves the store's
[instrument IDs][ids] unchanged, so the two OKX books still use IDs 0 and 1.

## Exposed context

| Accessor | What the consumer reads |
| --- | --- |
| `ctx.feed_instrument()` | The instrument selected for the current feed event. Use `->symbol` or `->id` to identify it. |
| `ctx.feed_recv_ts()` | The receive timestamp of the source message. All rows in that message share it. |
| `ctx.curr_native_ob()` | A read-only reference to the selected instrument's native book. |
| `ctx.get_native_ob(id)` | A read-only reference to any native book by its store-issued instrument ID. |

## Emitted events

Each child has a bridge that forwards platform events to the parent relay.
Levels, tickers and trades use the [order book types][types]
`nom::ob::price` and `nom::ob::qty`, which currently alias `nom::price` and
`nom::qty` from `nom.market`.

| Event | What the consumer sees |
| --- | --- |
| `nom::event::start_ob_snapshot` | The previous book. The builder clears both sides after this callback. |
| `nom::event::start_ob_update` | The previous book. The builder retains levels untouched by the update. |
| `nom::event::sim::ob_level_update<Side>` | The price and new absolute quantity after a level change. Zero removes the level. |
| `nom::event::finish_ob_update` | The completed book in `ctx.curr_native_ob()`, even when the row contains no levels. |
| `nom::event::ticker` or `nom::event::trade` | A quote or trade for the selected instrument. |
| `nom::event::app_failed` | A live subscriber reported a failure. In `live_feeder`, `app_control` stops all feeds. |

Each book row has one empty start event and one empty finish event. To
receive individual levels as well, derive the parent's `custom_traits` from
`nom::ob::builder_traits` and set `emit_ob_level_updates` to `true`. The
default live feeds leave this option off.

## Processed events

The handler sends each request, including `app_health_check`, to all active
children in `supported_feeds` order and then passes it along the parent relay.
On `app_start`, live subscribers connect and subscribe. On `app_stop`, they
close their connections. A restart reuses the children constructed with the
assembly.

## Internal logic

### Live feeds

Each [live child][child] has its own connection and shares the parent's I/O loop.
In the example above, an ETH update arrives on the OKX connection. The
[subscriber][subscriber] reads `arg.instId` and selects `ETH-USDT` (instrument
ID 1). The [parser][parser] decodes the message, and the [native builder][builder]
writes directly to book 1 in the parent's array.

The [live bridge][bridge] uses `nom::distinct_event_tag` to identify the first
platform event of each row. Before forwarding the event, the bridge sets the
parent's instrument and receive timestamp and updates the live clock. The book
header, level events, and finish event all share that selection. During the finish callback,
`ctx.curr_native_ob()` and `ctx.get_native_ob(ctx.feed_instrument()->id)`
refer to the same book. In `live_feeder`, `nom::current_instrument_accessor`
also exposes the selected instrument as `ctx.current_instrument()`.

### Exchange-specific behavior

The same parsers handle live messages and replayed captures. On [OKX][builder],
[Deribit][deribit], Coinbase, and Crypto.com, a snapshot replaces both sides
of the book. Incremental updates change only the specified price levels.

- **[Coinbase][coinbase]** sends a `snapshot` on its spot feed, followed by
  `l2update` batches that can change both sides of the book. A `match` message
  reports the maker's side. If the maker buys, the platform trade event
  reports a sell. The perpetual feed uses the Deribit JSON-RPC format.
  For both markets, the parser sends Coinbase events to the native builder.
- **[Crypto.com][crypto]** can include market data in the first subscription
  reply. The parser processes those rows immediately. It treats `book` as a
  snapshot and `book.update` as an incremental update.

[Feed handler module][module] · [Node implementation][node]

[store]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md
[instruments]: https://github.com/nomisma-labs/market/blob/master/docs/market/README.md#configuration
[ids]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md#internal-logic
[types]: ../../src/feed_handler/ob/types.cppm
[app]: ../../apps/live_feeder/main.cpp
[live]: ../../apps/live_feeder/README.md
[exchanges]: https://github.com/nomisma-labs/market/blob/master/src/market/exchange.cppm
[traits]: ../../src/feed_handler/traits.cppm
[config]: ../../src/feed_handler/feed_handler_config.cppm
[holder]: ../../src/feed_handler/detail/feeds_holder.cppm
[child]: ../../src/feed_handler/okx/okx_feed_handler.cppm
[subscriber]: ../../src/feed_handler/okx/okx_md_subscriber.cppm
[parser]: okx_feed_parser.md
[builder]: okx_ob_builder.md
[bridge]: ../../src/feed_handler/detail/feed_handler_bridge.cppm
[deribit-config]: ../../src/feed_handler/deribit/deribit_feed_config.cppm
[deribit]: ../../apps/deribit/deribit_feed_replay/README.md#deribit-messages
[coinbase]: ../../src/feed_handler/coinbase/coinbase_feed_parser.cppm
[crypto]: ../../src/feed_handler/crypto_com/crypto_com_feed_parser.cppm
[module]: README.md
[node]: ../../src/feed_handler/feed_handler.cppm

<!-- Reviewed and approved -->