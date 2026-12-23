# Proposal for replaying multiple exchanges in one simulation

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

The [OKX replay application][replay] connects one file feeder to one exchange's
parser and native order book builder. To replay OKX and Deribit together, we
need to route each record to the right parser while preserving the order of
records across both exchanges.

[`file_feeder`][feeder] already merges streams by receive time, breaking ties
in favor of the lower instrument ID. It selects the instrument before delivering
each record. Both options keep one merge and one pair of `feed_started` and
`feed_finished` events for a successful, nonempty replay.

## Option 1 — Route by type in one assembly

```mermaid
flowchart TB
    accTitle: Exchange tags select a parser in a flat assembly
    feeder["file_feeder"] --> router["market_data router"]
    router -->|okx_spot tag| op["okx::feed_parser"]
    router -->|deribit_perp tag| dp["deribit::feed_parser"]
    op --> ob["okx::ob_builder"]
    dp --> db["deribit::ob_builder"]
    ob --> out["Platform events"]
    db --> out
```

The router reads `ctx.feed_instrument()->symbol.exchange` and selects a
compile-time tag. The OKX spot branch passes that tag alongside the record.

```cpp
relay::pass_response(this, exchange_tag<exchange::okx_spot>{}, record);
```

The matching parser's tagged `on_response` calls its existing
`on_response(const nom::event::market_data&)`. Exchange-specific native events
then select the corresponding builder.

The assembly includes a parser and builder for each supported protocol.
One pair can handle both spot and perpetual tags when the parser supports both.
The application can replay any subset of the compiled protocols. Adding a
protocol requires changing the assembly and the router.

The main integration work is in the shared context. Each parser currently
exposes `feed_data()`, and each builder exposes `curr_native_ob()` and
`get_native_ob(id)`. Tags resolve event delivery, but these names would still
collide. Each builder needs access to its own parser's data, and one context
owner must expose the native book vector for all instruments.

## Option 2 — Register child feeds with one replay source

```mermaid
flowchart TB
    accTitle: The replay source dispatches each record to one registered child feed
    source["File feeder with registered callbacks"] -->|okx_spot callback| okx
    source -->|deribit_perp callback| deribit
    subgraph handler["nom::feed_handler"]
        okx["OKX child<br/>feed_parser → ob_builder"] -->|via bridge| parent["Parent relay"]
        deribit["Deribit child<br/>feed_parser → ob_builder"] -->|via bridge| parent
    end
    parent --> out["Platform events"]
```

Use the [`supported_feeds` trait][traits] to select a family of simulated
exchange handlers. Each configured exchange gets a child assembly with its own
parser and builder. A replay input node takes the live subscriber's place.

1. Before replay starts, each child registers a callback under its exchange.
   The source can bind each instrument stream to its callback once.
2. For each record, the source calls the selected callback synchronously with
   the instrument and `market_data`. The child exposes the selected instrument
   through `feed_instrument()` before delivering the record to its parser.
3. The builder updates the native book owned by [`nom::feed_handler`][handler].
   The child's [bridge][bridge] provides access to those books and forwards
   platform events to the parent with the current instrument and receive time.

This keeps each parser's context local. The new work is connecting the replay
source to the children and ensuring callbacks cannot outlive their feeds.

## Recommendation for review

Start with option 2. It keeps the exchange parsers and builders unchanged
and lets `nom::feed_handler` own all native books, as it does for live feeds.
Reuse the file feeder's merge logic and deliver records through the registered
callbacks. This leaves `nom::feed_handler` as the sole provider of
`feed_instrument()` in the parent context.

One configuration decision remains open. The application could derive the
active exchanges from the symbols in `file_feeder` or require an explicit
`feed_handler` entry for each exchange. Deriving the list avoids declaring
the same markets twice. Explicit entries give each child a place for
exchange-specific replay settings.

In either design, one [simulation book builder][sim] reconstructs separate
books from the platform events. For a first check, interleave OKX spot and
Deribit perpetual captures, including records with equal receive times.
Verify that the merged order follows the feeder's tie rule, each native book
matches its simulated book after every update, and each instrument produces
the same events as in its standalone replay.

[replay]: ../apps/okx/okx_feed_replay/main.cpp
[feeder]: ../src/feed_handler/sim/file_feeder.md
[traits]: ../src/feed_handler/traits.cppm
[handler]: ../src/feed_handler/feed_handler.cppm
[bridge]: ../src/feed_handler/detail/feed_handler_bridge.cppm
[sim]: ../src/feed_handler/ob/sim/sim_ob_builder.md
