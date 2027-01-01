# Feed handler module

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

The `nom.feed_handler` module defines pluggable components that supply a trading
strategy with market data feeds. This document shows how those components
implement the original [design][design].

## Components

This document uses the `OKX` feed handler to illustrate the native feed processing
workflow. The framework also supports other exchanges, including `Deribit` and
`Crypto.com` (see the full list of supported exchanges in [NOM_MARKET_EXCHANGE_LIST][exchanges]).

| Component guide                 | Responsibility                                                                                                                        |
| ------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------- |
| [nom::instrument_store][store]  | This node from `nom.market` stores instrument definitions, assigns IDs and supports lookup by symbol or ID.                           |
| [nom::feed_handler][handler]    | Runs one child feed per active exchange and gives the application access to all native order books.                                   |
| [nom::sim_feed_handler][replay] | Merges capture streams in receive-time order and routes each record to its exchange's parser and native book builder.                  |
| [nom::file_feeder][feeder]      | Reads the configured capture files and delivers `market_data` events in receive-time order.                                           |
| [nom::okx::feed_parser][parser] | Decodes public OKX order book (OB) snapshots, depth updates, tickers and trades.                                                      |
| [nom::okx::ob_builder][native]  | Maintains a native OB for each instrument and publishes book, ticker and trade events. It can also emit level updates for simulation. |
| [nom::ob::sim_ob_builder][sim]  | Reconstructs a second book for each instrument from exchange-independent OB events.                                                   |

### OKX feed handler

The diagram below illustrates the general workflow of a native feed handler. It starts
with a feed source—either a live subscriber or a file feeder replay component.
The [OKX subscriber][subscriber] and the [file feeder][feeder] both identify and publish an instrument
before delivering `nom::event::market_data`. The parser and native builder follow the
same steps for either source.

```mermaid
flowchart TB
    accTitle: Live and replay inputs to the OKX feed handler
    accDescr: The live subscriber and file feeder select instruments from the same store. Either source delivers market data to the OKX parser and native book builder. Optional book updates feed the simulation builder.
    store["instrument_store"]
    subgraph handler["OKX feed handler"]
        live["OKX subscriber"] -->|market_data/JSON| parser["okx::feed_parser"]
        replay["file_feeder"] -->|market_data/JSON| parser
        parser -->|OKX events| native["okx::ob_builder"]
        native -.->|Unified OB events| sim["ob::sim_ob_builder"]
    end
    store -.- handler
```

The dotted line shows access to `instrument_store` through the assembly context. Arrows show
event delivery. The dashed arrow carries optional updates to the [simulation book][simulation-book].

## Integration options

There are two ways to integrate feed handler components into an application,
depending on whether you are a framework developer or a platform user.

The framework is extensible. It already supports feeds from several exchanges,
and more integrations are planned. Developers integrating a new exchange work
with low-level components such as `file_feeder` and the exchange's native
`feed_parser` and `ob_builder`. Once the integration is complete,
`nom::feed_handler` gives platform users a more convenient, high-level interface.

[okx_feed_replay][ofr_readme] illustrates low-level integration. For a multi-exchange
assembly, see [live_feeder][lf_readme] for live subscriptions and [sim_feeder][replay]
for replay from capture files.

## Feed parser and OB builder workflow

### Parsing OKX market data

For each `nom::event::market_data` from either source, `nom::okx::feed_parser` uses simdjson to
parse public OKX `books`, `tickers`, and `trades` messages. The feed parser notifies
`nom::okx::ob_builder` using the events in the table below. The actual parsed data
is exposed via `ctx.feed_data()` during each event callback.

| Notification                           | Meaning and fields to read                                                    |
| -------------------------------------- | ----------------------------------------------------------------------------- |
| `nom::okx::event::start_snapshot`      | Start of a snapshot row                                                       |
| `nom::okx::event::start_depth_update`  | Start of an incremental depth row                                             |
| `nom::okx::event::level<Side>`         | `level.price` and `level.qty` for one level. All bids arrive before the asks. |
| `nom::okx::event::finish_depth_update` | End of either kind of book row, including a row with two empty sides          |
| `nom::okx::event::ticker`              | `ticker.bid` and `ticker.ask`, each with its price and quantity               |
| `nom::okx::event::trade`               | `trade.trade_id`, `trade.side`, `trade.price`, and `trade.qty`                |

The examples below show raw ticker and trade messages as they appear in the MD capture file.
```
1798094109507066 {"arg":{"channel":"tickers","instId":"BTC-USDT"},"data":[{"instType":"SPOT","instId":"BTC-USDT","last":"47812.9","lastSz":"0.00001","askPx":"47812.2","askSz":"0.62431297","bidPx":"47812.1","bidSz":"0.22575777","open24h":"47096.7","high24h":"47978.5","low24h":"46124.2","sodUtc0":"47063.8","sodUtc8":"46677","volCcy24h":"315745859.985053251","vol24h":"6704.31222726","ts":"1798094109364"}]}
1798094109532980 {"arg":{"channel":"trades","instId":"BTC-USDT"},"data":[{"instId":"BTC-USDT","tradeId":"1111352492","px":"47812.1","sz":"0.00001","side":"sell","ts":"1798094109495","count":"1","source":"0","seqId":88121832554}]}
```

The feed source exposes the message's receive time through `ctx.feed_recv_ts()`.
In the ticker example above, this is the first field (`1798094109507066`).
Each `data` row supplies its own `orig_ts` from the OKX `ts` field in Unix milliseconds.
The union in `nom::okx::feed_data` holds one level, ticker, or trade.

### Building the native order book and publishing events

When a book row opens, `nom::okx::ob_builder` sends one empty start event. Consumers
can still read the previous native book during this callback. Once it returns, a snapshot
clears both sides. An incremental depth update changes only the supplied prices.

On each `level<Side>` notification, the builder converts the price and quantity to decimals and
immediately applies the update. A positive quantity sets the resting size at that price. Zero
removes the level. Book levels, tickers, and trades accept any finite decimal price, including
zero and negative values. Quantities must be finite and nonnegative. The builder logs and
skips an invalid level and keeps the valid levels already applied.

Each book owns its level pool and stores bids highest first and asks lowest first in
Boost.Intrusive lists. Changing a resting quantity preserves the level's address. A snapshot
invalidates references to all previous levels, including those whose prices recur in the snapshot.

The OB builder implements a two-way merge between each sorted side of the order book
and the corresponding levels in the incoming depth update. The algorithm is relatively
slow in the worst case. In practice, most market activity occurs near the top of the book,
so the amortized time complexity is O(1) per incoming level.

```mermaid
sequenceDiagram
    accTitle: Event sequence for one OKX incremental depth update
    accDescr: Consumers can read the previous book on start_ob_update. The parser sends bids before asks. The builder applies each valid level and can publish a notification for each applied change. Consumers can read the updated book on finish_ob_update, even when the row contains no levels.
    participant P as okx::feed_parser
    participant B as okx::ob_builder
    participant C as Consumers

    P->>B: start_depth_update
    B->>C: start_ob_update
    Note over C: Read the previous book<br/>via ctx.curr_native_ob()

    loop Zero or more levels, bids before asks
        P->>B: level#60;Side#62;
        Note over B: Apply the level if valid
        opt emit_ob_level_updates enabled
            B->>C: sim::ob_level_update#60;Side#62;
        end
    end

    P->>B: finish_depth_update
    B->>C: finish_ob_update
    Note over C: Read the updated book<br/>via ctx.curr_native_ob()
```

| Parser notification   | Platform event                  | What the consumer reads                                                                                       |
| --------------------- | ------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| `start_snapshot`      | `nom::event::start_ob_snapshot` | The native book before both sides are cleared.                                                                |
| `start_depth_update`  | `nom::event::start_ob_update`   | The native book before the incremental update.                                                                |
| `finish_depth_update` | `nom::event::finish_ob_update`  | One empty notification per completed book row. Read the updated bids and asks through `ctx.curr_native_ob()`. |
| `ticker`              | `nom::event::ticker`            | Best bid and ask, each with a numeric price and quantity. Both quotes must be valid.                          |
| `trade`               | `nom::event::trade`             | Numeric price and quantity, taker side, and trade ID.                                                         |

The order book, the current timestamp, and the instrument are exposed via the OB builder context.

## Simulation order book

`nom::ob::sim_ob_builder` reconstructs a secondary book from the native builder's exchange-independent
updates. Each child of `nom::sim_feed_handler` enables level notifications independently of the
parent assembly. If the parent includes `nom::ob::sim_ob_builder`, its `custom_traits` must also
derive from `nom::ob::builder_traits` and set `emit_ob_level_updates = true` to satisfy the
builder's compile-time check.
The process of reconstructing the Sim OB plays an important role in simulation and backtesting.
For instance, OB reconstruction is used to simulate MD latency.

| Row               | Events in delivery order, relative to `nom::event`                                   |
| ----------------- | ------------------------------------------------------------------------------------ |
| Snapshot          | `start_ob_snapshot` → zero or more `sim::ob_level_update<Side>` → `finish_ob_update` |
| Incremental depth | `start_ob_update` → zero or more `sim::ob_level_update<Side>` → `finish_ob_update`   |

Each OB update group starts with exactly one header event
(`start_ob_snapshot` or `start_ob_update`). Both headers select the book for
`ctx.current_instrument()`. The simulation builder clears both sides on `start_ob_snapshot`.
Each level update gives the absolute quantity at one price. A zero quantity removes a resting level.
Deleting an absent price produces no level event.
The empty `finish_ob_update` marks the completed book, including an empty snapshot or incremental row.

The Sim OB builder exposes its order book via the context. For a working example,
follow one captured snapshot through [okx_feed_replay][snapshot].

[design]: DESIGN.md
[feeds]: ../../src/feed_handler/traits.cppm
[exchanges]: https://github.com/nomisma-labs/market/blob/master/src/market/exchange.cppm
[store]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md
[handler]: feed_handler.md
[replay]: ../../apps/sim_feeder/README.md
[subscriber]: ../../src/feed_handler/okx/okx_md_subscriber.cppm
[feeder]: file_feeder.md
[parser]: okx_feed_parser.md
[native]: okx_ob_builder.md
[sim]: sim_ob_builder.md
[simulation-book]: #simulation-order-book
[ofr_readme]: ../../apps/okx/okx_feed_replay/README.md
[lf_readme]: ../../apps/live_feeder/README.md
[snapshot]: ../../apps/okx/okx_feed_replay/README.md#follow-one-snapshot
[build]: ../../README.md#build

<!-- Reviewed and approved -->
