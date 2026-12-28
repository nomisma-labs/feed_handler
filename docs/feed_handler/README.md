# Feed handler module

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

The `nom.feed_handler` module defines pluggable components that supply a trading
strategy with market data feeds. This document shows how those components
implement the original [design][design].

## Components

This document uses the OKX feed handler to illustrate the native feed processing
workflow. The framework also supports other exchanges, including Deribit and
Crypto.com (see full list of supported exchanges at [NOM_MARKET_EXCHANGE_LIST](../../src/market/exchange.cppm))

| Component guide                 | Responsibility                                                                                                                        |
| ------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------- |
| [nom::instrument_store][store]  | Stores instrument definitions, assigns IDs and supports lookup by symbol or ID.                                                       |
| [nom::feed_handler][handler]    | Runs one child feed per active exchange and gives the application access to all native order books.                                   |
| [nom::file_feeder][feeder]      | Reads the configured capture files and delivers `market_data` events in receive-time order.                                           |
| [nom::okx::feed_parser][parser] | Decodes public OKX order book (OB) snapshots, depth updates, tickers and trades.                                                      |
| [nom::okx::ob_builder][native]  | Maintains a native OB for each instrument and publishes book, ticker and trade events. It can also emit level updates for simulation. |
| [nom::ob::sim_ob_builder][sim]  | Reconstructs a second book for each instrument from exchange-independent OB events.                                                   |

### OKX feed handler

The diagram below illustrates general workflow of native feed handler. It starts with a feed source - either live subscriber or file feederr replay component.
The [OKX subscriber][subscriber] and the [file feeder][feeder] both identify and publish an instrument
before delivering `nom::event::market_data`. The parser and native builder follow the
same steps for either source.

```mermaid
flowchart TB
    accTitle: Live and replay inputs to the OKX feed handler
    accDescr: The live subscriber and file feeder select instruments from the same store. Either source delivers market data to the OKX parser and native book builder. Optional book updates feed the simulation builder.
    store["instrument_store"]
    subgraph handler["OKX feed handler"]
        live["OKX subscriber"] -->|market_data| parser["okx::feed_parser"]
        replay["file_feeder"] -->|market_data| parser
        parser -->|OKX events| native["okx::ob_builder"]
        native -.->|Unified OB events| sim["ob::sim_ob_builder"]
    end
    store -.- handler
```

The dotted line shows access to `instrument_store` through the assembly context. Arrows show
event delivery. The dashed arrow carries optional updates to the [simulation book](#simulation-book).

## Live feed workflow

Place `nom::feed_handler` after the consumer in the assembly. At construction it
creates one feed for each exchange that the assembly supports and the configuration
enables. These feeds share the parent's instrument IDs, I/O loop and native books.

On `app_start`, each subscriber connects and sends its subscription. It handles
connection messages and selects the instrument for each market data message.
The native builder updates the shared book directly. The parent forwards book,
ticker and trade notifications to the consumer. In the live assembly,
`current_instrument_accessor` exposes the feed instrument as `ctx.current_instrument()`
and `asio_service` supplies the receive time through `ctx.current_time()`.
On `app_stop`, the subscribers close their connections.

See [live_feeder][live] for the assembly, subscription settings and a runnable example.

## Feed replay workflow

After `app.request(nom::event::app_start{})` returns, the application calls
`app.ctx().run_feeder()` to replay the configured streams synchronously.
Each qualified symbol in `file_feeder`, such as `okx_spot.BTC-USDT`, maps to a
split capture folder. Several symbols can share a folder. The feeder selects
entries in `meta/index.json` by the exchange's instrument name, such as `BTC-USDT`,
and reads the matching files in index order. The on-disk layout and split output are
documented in [md session storage][storage] and [md_capture's OKX capture policy][capture].

The feeder merges streams by receive timestamp. Equal timestamps across symbols
follow the order in `instruments`. Records within each symbol retain their file order.
A timestamp that goes backwards within one symbol, even across files, stops replay
with an error.

Before delivering any records, the [feeder][feeder] sends one `nom::event::sim::feed_started`
response for a nonempty replay.
For each record, the feeder delivers a synchronous `nom::event::market_data` response.
A receiving node can read `nom::ctx(this).feed_instrument()` to identify the source
and copy `event.payload` if it needs the bytes after the handler returns.
After the last record, `nom::event::sim::feed_finished` carries that record's receive
time in `last_recv_ts`. In [okx_feed_replay][example], `ob_printer` prints both feed events.
The application can then send `nom::event::app_stop`.

## Feed parser and OB builder workflow

### Decoding OKX market data

For each `nom::event::market_data` from either source, `nom::okx::feed_parser` uses simdjson to
decode public OKX `books`, `tickers`, and `trades` messages. Its empty, typed notifications tell
`nom::okx::ob_builder` which fields to read from `ctx.feed_data()` during each callback.

| Notification                           | Meaning and fields to read                                                    |
| -------------------------------------- | ----------------------------------------------------------------------------- |
| `nom::okx::event::start_snapshot`      | Start of a snapshot row                                                       |
| `nom::okx::event::start_depth_update`  | Start of an incremental depth row                                             |
| `nom::okx::event::level<Side>`         | `level.price` and `level.qty` for one level. All bids arrive before the asks. |
| `nom::okx::event::finish_depth_update` | End of either kind of book row, including a row with two empty sides          |
| `nom::okx::event::ticker`              | `ticker.bid` and `ticker.ask`, each with its price and quantity               |
| `nom::okx::event::trade`               | `trade.trade_id`, `trade.side`, `trade.price`, and `trade.qty`                |

The source exposes the message's receive time through `ctx.feed_recv_ts()`.
Each `data` row supplies its own `orig_ts` from the OKX `ts` field in Unix milliseconds. The builder reads
`nom::okx::feed_data` by const reference. Its union holds one level, ticker, or trade at a time.
Prices, quantities, and trade IDs are borrowed text. A consumer that retains any of this text
copies it before the callback returns. If a level is missing a price or quantity string, the
parser skips that level and reports the error through `nom::main_logger`, which the app
initializes before starting the feed.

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
invalidates references to all previous levels, including prices that recur in the snapshot.

| Parser notification   | Platform event                  | What the consumer reads                                                                                       |
| --------------------- | ------------------------------- | ------------------------------------------------------------------------------------------------------------- |
| `start_snapshot`      | `nom::event::start_ob_snapshot` | The native book before both sides are cleared.                                                                |
| `start_depth_update`  | `nom::event::start_ob_update`   | The native book before the incremental update.                                                                |
| `finish_depth_update` | `nom::event::finish_ob_update`  | One empty notification per completed book row. Read the updated bids and asks through `ctx.curr_native_ob()`. |
| `ticker`              | `nom::event::ticker`            | Best bid and ask, each with a numeric price and quantity. Both quotes must be valid.                          |
| `trade`               | `nom::event::trade`             | Numeric price and quantity, taker side, and trade ID.                                                         |

The builder logs and skips invalid tickers and trades. Strategy consumers read the delivered
instrument and time from `ctx.current_instrument()` and `ctx.current_time()`.
Native consumers can inspect any configured instrument's book with `ctx.get_native_ob(id)`. To retain
the book as it stood at the end of a row, a consumer copies the levels during the finish callback.

## Simulation book

`nom::ob::sim_ob_builder` reconstructs a second book from the native builder's exchange-independent
updates. To enable individual level notifications, derive the assembly's `custom_traits`
from `nom::ob::builder_traits` and set `emit_ob_level_updates` to `true`.
The default is `false`, which leaves the start and finish notifications in place.

| Row               | Events in delivery order, relative to `nom::event`                                   |
| ----------------- | ------------------------------------------------------------------------------------ |
| Snapshot          | `start_ob_snapshot` → zero or more `sim::ob_level_update<Side>` → `finish_ob_update` |
| Incremental depth | `start_ob_update` → zero or more `sim::ob_level_update<Side>` → `finish_ob_update`   |

Each row starts with exactly one empty header. Both headers select the book for
`ctx.current_instrument()`. The simulation builder clears both sides on `start_ob_snapshot`.
Each level update gives the absolute quantity at one price. A zero quantity removes a resting level.
Deleting an absent price produces no level event.
The empty `finish_ob_update` marks the completed book, including an empty snapshot or incremental row.

Consumers read `ctx.curr_sim_ob()` or `ctx.get_sim_ob(id)`. In synchronous replay,
`nom::ob::sim_ob_validator` compares the symbol and every bid and ask in order on each
`finish_ob_update`. A mismatch stops replay before downstream consumers see that finish.
The diagnostic includes the delivery time and the first differing level if the depth differs.
Tickers and trades pass independently through the assembly.

For a working example, follow one captured snapshot through the
[okx_feed_replay example][snapshot]. Build instructions are in the
[repository README][build].

[design]: DESIGN.md
[store]: instrument_store.md
[handler]: feed_handler.md
[subscriber]: ../../src/feed_handler/okx/okx_md_subscriber.cppm
[live]: ../../apps/okx/live_feeder/README.md
[feeder]: file_feeder.md
[parser]: okx_feed_parser.md
[native]: okx_ob_builder.md
[sim]: sim_ob_builder.md
[example]: ../../apps/okx/okx_feed_replay/README.md
[storage]: https://github.com/nomisma-labs/md/blob/master/docs/md/md_session_store.md#session-metadata-and-processing
[capture]: https://github.com/nomisma-labs/md_capture/blob/master/apps/okx/okx_md_capture/md_capture_policy.md#splitting-a-completed-session
[snapshot]: ../../apps/okx/okx_feed_replay/README.md#follow-one-snapshot
[build]: ../../README.md#build
