# Feed Handler - Design Rationale

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

The feed handler turns raw market data into order books, tickers and trades
that strategies can consume through a common interface. The key design
decision is where to introduce that interface. The feed parser sends
exchange-specific notifications to the native order book (OB) builder. The builder
applies each update and publishes the results as platform events.
The [OKX workflow][workflow] shows where live data and replay enter this path.
(Throughout this document, we use the OKX feed handler and its components
as examples, but the same principles apply to any other exchange.)

Conceptually, a feed handler contains two elements.

1. A reference database that contains both current and historical information
   about available financial instruments. Currently, `nom.market` provides
   the simplest version of such a database, the [instrument store](#instrument-store).
2. A market data processing workflow that consists of a [feed source](#feed-sources),
   a [feed parser](#feed-parser) and a [native OB builder](#native-order-book-builder).

```mermaid
flowchart TB
    accTitle: Market data processing workflow
    accDescr: The workflow uses the instrument store. A live or replay source delivers raw market data to the feed parser. The parser sends exchange-specific notifications to the native order book builder, which publishes platform events to strategies.
    store[("Instrument store")]
    subgraph workflow["Market data processing workflow"]
        direction LR
        source["Feed source<br/>(live or replay)"] -->|Raw market data| parser["Feed parser"]
        parser -->|Exchange-specific<br/>notifications| builder["Native OB builder"]
    end
    store -.- workflow
    workflow -->|Platform events| strategy["Strategy"]
```

## Instrument Store

The [nom.market module][market] defines what an instrument is.
Its [instrument_store][store] node determines which
instruments the application works with. At startup, it reads the configured
`instruments` list and assigns each entry its zero-based position as a local
instrument ID.

Each instrument's qualified symbol determines which feed can subscribe to
it. For example, `okx_spot.BTC-USDT` belongs to the spot feed because its
exchange is `okx_spot`. The exchange-specific name `BTC-USDT` passes through
unchanged. This keeps instrument classification in one place and avoids
inferring a market from naming conventions.

The current store loads every configured instrument. For example, the
[default configuration][config] for `okx_feed_replay` defines four instruments
but replays only one. Both book builders allocate a book for each of the four.

## Feed Sources

A source selects the instrument in `ctx.feed_instrument()` before delivering
`nom::event::market_data` with the receive time and original payload. Live
and replay sources can therefore use the same feed parser and native book builder.

**Live subscriptions.** The [OKX subscriber][live] builds the exchange's
subscription request and handles connection messages. A single connection
can carry subscriptions for one or more instruments. For a multi-symbol
subscription, the subscriber parses just enough of each incoming message
to identify the target symbol. On OKX, it uses the `arg.instId` field.

**Replay.** The [file_feeder][feeder] node binds each capture stream to an
instrument once. The storage format affects how efficiently the feeder can
read records. The [md module][storage] defines the record format, and
[md_capture][capture] splits a session into per-symbol files. Only the
feeder needs to understand this layout.

**Multi-symbol replay.** `file_feeder` merges per-symbol streams into a
single stream ordered by receive time. When timestamps match across streams,
the lower instrument ID takes precedence.

**Exchange independence.** `file_feeder` treats message payloads as opaque
data. Adding an exchange that uses the same capture format requires no
changes to `file_feeder`.

## Venue-Specific Feed Processing

The core of a feed handler consists of two components, a feed parser and
an order book builder. The parser is inherently venue-specific because it
decodes the venue's market data protocol. The order book builder is less
dependent on the venue, yet we deliberately keep it venue-specific for
efficiency.

Could a single order book builder serve all venues?

A shared builder would require a common representation of feed events
between the parser and the builder. Each parser would have to adapt the
venue's protocol to that representation. For example, some venues send
trades in batches while others send them individually. If the interface
required batches, a parser receiving individual trades would have to wrap
each one in a single-element batch.

Keeping both components venue-specific lets us tailor their interaction
to the underlying protocol, at the cost of some duplication of order book
building logic across venues.

### Feed Parser

The current OKX feed parser uses simdjson, a newer and widely adopted
alternative to RapidJSON for high-performance JSON parsing. The choice
is largely a matter of style and reflects current practice. We plan to
benchmark both libraries on the same captured market data.

An alternative is direct parsing, which treats JSON as a text serialization
format for a specific exchange protocol. A specialized parser can extract
the required fields directly from the payload, avoiding DOM construction
and much of the overhead of general-purpose JSON processing.

Direct parsing can reduce latency at the cost of increased implementation
complexity. A practical approach is to develop and validate a JSON-based
parser first, then use it as a reference implementation to verify the
direct parser against the same captured market data.

### Order Book Representation

An order book consists of two intrusive lists of price levels, one for
bids in descending price order and one for asks in ascending price order.
Both lists allocate their nodes from a shared `boost::object_pool`
dedicated to that book.

The intention is to combine the memory locality benefits of pooled
allocation with the low cost of insertion and removal offered by linked
lists once the position is known.

The trade-off is linear access by level index. This is generally
acceptable for order book processing, where activity tends to concentrate
near the top of the book.

### Native Order Book Builder

The OKX order book builder works directly with the feed parser's native
representation of market data. Each time the parser signals a level,
the builder reads its price and quantity from `ctx.feed_data()`,
converts them to decimals and applies the update.

**Depth updates.** The builder applies incremental depth updates using
an in-place two-way merge algorithm. For an ordered batch of `K` distinct
price updates reaching depth `D` on one side, the traversal cost is
`O(K + D)`. Updates near the top of the book are particularly efficient,
while a single update to a distant level may require traversing the entire
side of the book. If a repeated or out-of-order price falls behind the
merge cursor, the builder restarts the search from the top.

**Ticker and trade adjustments.** The builder maintains an unadjusted
order book based exclusively on snapshots and incremental depth updates.
Ticker and trade adjustments are deliberately left to separate components,
preserving access to the original book and allowing different adjustment
policies to coexist.

**Snapshot handling.** A snapshot clears the existing order book and
populates it anew. An alternative would be to merge the snapshot with
the existing book, preserving unchanged levels. Given the relatively
infrequent occurrence of snapshots in live trading, the current design
favors simplicity.

**Book events.** Each row starts with `nom::event::start_ob_snapshot` or
`nom::event::start_ob_update` while the previous native book is still intact.
Both headers derive from `distinct_event_tag`, so the live bridge can set the
instrument and time once per row. The builder sends `nom::event::finish_ob_update`
when the row is complete, even if it contained no levels.

**Simulation support.** The compile-time option `emit_ob_level_updates` defaults
to `false`. When enabled, the native builder also sends
`nom::event::sim::ob_level_update<Side>` with the price and new absolute quantity.
The simulation builder uses the header to select the book for `ctx.current_instrument()`
and clears both sides only for a snapshot. A zero quantity removes the level.

## Common Feed Representation

The native builder updates the book for `ctx.feed_instrument()`. A strategy
reads `ctx.current_instrument()` and `ctx.current_time()` for the event being
delivered. In synchronous replay, the two instruments coincide. With delayed
delivery, the feed may already be processing another instrument.

Time belongs to the event. All rows in one message share its receive time
(`recv_ts`), while each row carries its own exchange time (`orig_ts`).
Delivery time can differ from both. Keeping timestamps out of the book lets
replay compare native and simulated books by symbol and price levels alone.

On `nom::event::finish_ob_update`, native consumers read `ctx.curr_native_ob()`
and simulated strategies read `ctx.curr_sim_ob()`. Tickers and trades arrive as
separate `nom::event::ticker` and `nom::event::trade` events. A strategy
can consume all three feeds without interpreting venue-specific messages.

### Simulation Order Book

The simulation order book represents the state of an instrument's order
book at a particular stage of the simulation, for example, as seen by
the strategy. Both the native and simulation builders use the same order
book representation and the same two-way merge algorithm.

We also call it the **universal order book** because the native OB builder
provides a unified stream of events. The platform defines these events
independently of exchange protocols, so the same `sim_ob_builder` can
serve all venues.

**Backtesting optimization.** Recording the unified event stream once,
together with instrument identities and timing, would allow subsequent
runs to replay it directly into `sim_ob_builder`. For repeated backtests
on the same data, raw message parsing and native order book construction
would then run only once.

**Read next** → [Feed handler module][feed]

[feed]: README.md
[workflow]: README.md#okx-feed-handler
[live]: ../../src/feed_handler/okx/okx_md_subscriber.cppm
[market]: https://github.com/nomisma-labs/market/blob/master/docs/market/README.md
[store]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md
[config]: ../../apps/okx/okx_feed_replay/config/okx_feed_replay.json
[feeder]: file_feeder.md
[storage]: https://github.com/nomisma-labs/md/blob/master/docs/md/md_logger.md#text-and-file-handling
[capture]: https://github.com/nomisma-labs/md_capture/blob/master/apps/okx/okx_md_capture/README.md

<!-- Reviewed and approved -->