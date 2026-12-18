# Feed handler module

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

Feed handler nodes collaborate in an application's assembly/relay to turn exchange messages
into per-instrument order books, tickers, and trades. They pass events through the relay
and use the assembly context to select the instrument and book at each stage.

Link `nom::feed_handler` and use `import nom.feed_handler;` to compose the nodes. In the
component guides, `ctx` is the context returned by `nom::ctx(this)` inside a node.

See the [design rationale][design] for this module.

## Components

| Component guide | Responsibility |
| --- | --- |
| [nom::instrument_store][store] | Assigns zero-based IDs in `instruments` order and provides lookup by qualified symbol or ID. |
| [nom::file_feeder][feeder] | Merges symbol-split captures by receive time and selects the source instrument before delivering each raw record. |
| [nom::okx::feed_parser][parser] | Decodes public OKX book, ticker, and trade messages and exposes each level or row through `feed_data()`. |
| [nom::okx::ob_builder][native] | Maintains a native book for each configured instrument and publishes platform events. It can also emit the level updates needed for simulation. |
| [nom::ob::sim_ob_builder][sim] | Reconstructs a second book for each configured instrument from exchange-independent book headers and level updates. |

### OKX feed handler

```mermaid
flowchart LR
    accTitle: OKX feed handler
    accDescr: The instrument store connects to the OKX feed processing group. Inside the group, the feeder sends records to the parser, the parser notifies the native book builder, and a dashed branch carries optional updates to the simulation book builder.
    store["instrument_store"]

    subgraph processing["OKX feed processing"]
        direction TB
        feeder["MD feeder"]
        parser["okx::feed_parser"]
        native["okx::ob_builder (native OB)"]
        sim["ob::sim_ob_builder (sim OB)"]

        feeder -->|market_data| parser
        parser -->|OKX feed notifications| native
        native -.->|"snapshot or update header, then levels"| sim
    end

    store ---|"configured instruments"| processing
    style sim stroke-width:2px,stroke-dasharray:6 4
```
See [okx_feeder replay tool][example] code example.

The single link to `instrument_store` represents shared access through the assembly context.
The feeder resolves each stream with `get_instrument(symbol)`, and the book builders use
`instruments()` to create their books. Inside the group, arrows show event delivery. The dashed
branch feeds the optional simulation book when the native builder enables `emit_sim_ob_update_events`.

## Feed replay workflow

During assembly construction, `instrument_store` assigns each entry in the configured
`instruments` list its zero-based index as an ID. Other nodes look up an instrument by
qualified symbol or store-issued ID through `nom::ctx(this).get_instrument(...)`.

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
time in `last_recv_ts`. In `okx_feeder`, `proxy_sim_service` prints both feed events.
The application can then send `nom::event::app_stop`.

## Feed parser and OB builder workflow

### Decoding OKX market data

For each `nom::event::market_data` from the feeder, `nom::okx::feed_parser` uses simdjson to
decode public OKX `books`, `tickers`, and `trades` messages. Its empty, typed notifications tell
`nom::okx::ob_builder` which fields to read from `ctx.feed_data()` during each callback.

| Notification | Meaning and fields to read |
| --- | --- |
| `nom::okx::event::start_snapshot` | Start of a snapshot row |
| `nom::okx::event::start_depth_update` | Start of an incremental depth row |
| `nom::okx::event::level<Side>` | `level.price` and `level.qty` for one level. All bids arrive before the asks. |
| `nom::okx::event::finish_depth_update` | End of either kind of book row, including a row with two empty sides |
| `nom::okx::event::ticker` | `ticker.bid` and `ticker.ask`, each with its price and quantity |
| `nom::okx::event::trade` | `trade.trade_id`, `trade.side`, `trade.price`, and `trade.qty` |

All notifications for a record share its capture time, `recv_ts`. Each `data` row supplies
its own `orig_ts` from the OKX `ts` field in Unix milliseconds. The builder reads
`nom::okx::feed_data` by const reference. Its union holds one level, ticker, or trade at a time.
Prices, quantities, and trade IDs are borrowed text. A consumer that retains any of this text
copies it before the callback returns. If a level is missing a price or quantity string, the
parser skips that level and reports the error through `nom::main_logger`, which the app
initializes before replay.

### Building the native order book and publishing events

When a book row opens, `nom::okx::ob_builder` selects the book for `ctx.feed_instrument()->id`
and sets `book.ts` to `ctx.feed_data().recv_ts`. A snapshot clears both sides before the first level arrives.
An incremental depth update changes only the supplied prices.

On each `level<Side>` notification, the builder converts the price and quantity to decimals and
immediately applies the update. A positive quantity sets the resting size at that price. Zero
removes the level. Book levels, tickers, and trades accept any finite decimal price, including
zero and negative values. Quantities must be finite and nonnegative. The builder logs and
skips an invalid level and keeps the valid levels already applied.

Each book owns its level pool and stores bids highest first and asks lowest first in
Boost.Intrusive lists. Changing a resting quantity preserves the level's address. A snapshot
invalidates references to all previous levels, including prices that recur in the snapshot.

| Parser notification | Platform event | What the consumer reads |
| --- | --- | --- |
| `finish_depth_update` | `nom::event::finish_ob_update` | One empty notification per completed book row. During the callback, `ctx.curr_native_ob()` exposes the updated bids, asks, and `book.ts`. |
| `ticker` | `nom::event::ticker` | Best bid and ask, each with a numeric price and quantity. Both quotes must be valid. |
| `trade` | `nom::event::trade` | Numeric price and quantity, taker side, and trade ID. |

The builder logs and skips invalid tickers and trades. Strategy consumers read the delivered
instrument and time from `ctx.current_instrument()` and `ctx.current_time()`.
Native consumers can inspect any configured instrument's book with `ctx.get_native_ob(id)`. To retain
the book as it stood at the end of a row, a consumer copies the levels during the finish callback.

## Simulation book

`nom::ob::sim_ob_builder` reconstructs a second book from the native builder's exchange-independent
updates. The native builder publishes those updates when the assembly's `custom_traits` derives
from `nom::ob::builder_traits` and sets `emit_sim_ob_update_events` to `true`. The default is `false`.

With simulation events enabled, the native builder sends the following events for each book row.

| Row | Events in delivery order, relative to `nom::event` |
| --- | --- |
| Snapshot | `sim::start_ob_snapshot` → zero or more `sim::ob_level_update<Side>` → `finish_ob_update` |
| Incremental depth | `sim::start_ob_update` → zero or more `sim::ob_level_update<Side>` → `finish_ob_update` |

Each row starts with exactly one empty header. Both headers select the book for
`ctx.current_instrument()` and set `book.ts` to `ctx.current_time()`. Only `sim::start_ob_snapshot`
clears the existing bids and asks. In synchronous `okx_feeder` replay, `proxy_sim_service` supplies the feed
instrument and capture receive time. With delayed delivery, the feed may already be processing
another instrument when the strategy receives the update.
Each level update gives the absolute quantity at one price. A zero quantity removes a resting level.
Deleting an absent price produces no level event.
The empty `finish_ob_update` marks the completed book, including an empty snapshot or incremental row.
With simulation events disabled, native-book consumers still receive `nom::event::finish_ob_update`.

Consumers read `curr_sim_ob()` or `get_sim_ob(id)` from the assembly context. When present,
`nom::ob::sim_ob_validator` compares the completed native and simulated books on each
`finish_ob_update`. It checks the symbol, timestamp, and every bid and ask in order.
On success it forwards the finish. A mismatch stops replay before downstream consumers see that finish.
The diagnostic identifies the instrument, book timestamps, and the first differing level if the depth differs.
Tickers and trades pass independently through the assembly.

For a working example, follow one captured snapshot through the
[okx_feeder replay tool][snapshot]. Build instructions are in the
[repository README][build].

[design]: DESIGN.md
[store]: ../../src/feed_handler/instrument_store.md
[feeder]: ../../src/feed_handler/file_feeder.md
[parser]: ../../src/feed_handler/okx/okx_feed_parser.md
[native]: ../../src/feed_handler/okx/okx_ob_builder.md
[sim]: ../../src/feed_handler/ob/sim_ob_builder.md
[example]: ../../apps/okx/okx_feeder/README.md
[storage]: https://github.com/nomisma-labs/md/blob/master/docs/md/md_session_store.md#session-metadata-and-processing
[capture]: https://github.com/nomisma-labs/md_capture/blob/master/apps/okx/okx_md_capture/md_capture_policy.md#splitting-a-completed-session
[snapshot]: ../../apps/okx/okx_feeder/README.md#follow-one-snapshot
[build]: ../../README.md#build
