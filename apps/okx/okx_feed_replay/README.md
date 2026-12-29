# okx_feed_replay

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`okx_feed_replay` builds two order books from a capture. The native builder
processes OKX messages. The simulation builder reconstructs the book from the
events a strategy receives. The app compares the two books after each update.

## Replay assembly

The [assembly][main] connects the feed components directly. Between `app_start`
and `app_stop`, the app calls `app.ctx().run_feeder()`. The file feeder processes
one record at a time and waits for all callbacks to return before delivering the next.

```mermaid
flowchart TB
    accTitle: From a captured OKX record to a validated order book
    accDescr: The file feeder sends each record through the raw printer and OKX parser to the native builder. The simulation builder applies level updates. The validator compares both books before the printer displays the simulated book. Tickers and trades go straight to the printer.
    feeder["file_feeder"] --> raw["md_printer"]
    raw -->|market_data| parser["okx::feed_parser"]
    parser -->|OKX feed events| native["okx::ob_builder"]
    native -->|Start and level events| sim["ob::sim_ob_builder"]
    native -->|finish_ob_update| check["ob::sim_ob_validator"]
    sim -.->|Simulated book| check
    check -->|finish_ob_update| printer["ob_printer"]
    native -->|ticker or trade| printer
```

Solid arrows show event delivery. `md_printer` prints each raw record and
forwards the same `market_data` event to the parser. The assembly enables
`emit_ob_level_updates` so the simulation builder can apply each change.
A snapshot replaces both sides of the book. An incremental update changes
only the specified prices.

The dotted arrow shows how the validator reads the simulated book through
`ctx.curr_sim_ob()`. On each `finish_ob_update`, it compares the symbol and
every bid and ask with the native book in `ctx.curr_native_ob()`. If the books
match, it forwards the empty event to [ob_printer][printer], which displays
the simulated book. A mismatch stops replay with an error.

The file feeder selects an instrument from `instrument_store` for each record.
`current_instrument_accessor` exposes it through `ctx.current_instrument()`, and
`proxy_sim_service` supplies the record's receive time through `ctx.current_time()`.

## Reading the output

Two nodes write to stdout.

| Printer | Output |
| --- | --- |
| [md_printer][raw] | Receive time in Unix microseconds, qualified symbol and original JSON for each record, before parsing. |
| [ob_printer][printer] | Replay start and finish times, up to ten levels per side of each validated book, and one line per ticker or trade. |

For a nonempty replay, `feed_started` gives the simulation start time and
`feed_finished` gives the receive time of the last record. Each book, ticker or
trade line starts with the receive time in UTC, the qualified symbol, the event
type and the same time in Unix microseconds. Match that timestamp and symbol to
the raw record above it. A ticker shows the best bid and ask. A subscription
acknowledgement produces only a raw line.

In the book table, the lowest asks appear above the highest bids.
Both sections run in descending price order, so the best ask and best bid meet in the middle.
Prices and the spread use the decimal places of the instrument's `tick_size`. Sizes use those
of its `lot_size`. For BTC spot, a tick of `0.1` and a lot of `0.00000001` give one and eight places.
An empty side shows dashes and the spread reads `none`.

This excerpt shows the two best bids and asks from the first snapshot in the sample capture.

```text
2026-12-24 06:35:09.418800Z okx_spot.BTC-USDT finish_ob_update 1798094109418800 spread:0.1
               Ask price |                     Size
                 47812.9 |               1.38766208
                 47812.2 |               0.62431297
               Bid price |                     Size
                 47812.1 |               0.22575777
                 47811.9 |               0.00002109
```

## Run the sample captures

From the repository root, build the app and set `NOM_MD_DATA_DIR` to the directory
containing the spot and perpetual capture folders.

```bash
cmake --preset dev
cmake --build --preset dev --target okx_feed_replay
export NOM_MD_DATA_DIR="$PWD/external/example_data"
build/dev/bin/okx_feed_replay --config build/dev/config/okx_feed_replay/okx_feed_replay.json
```

The [example configuration][config] uses the same `instruments` list as
[instrument_db][instruments]. Its `file_feeder` map assigns each qualified
symbol to a split capture folder. This entry selects the BTC spot session.

```json
{
    "okx_spot.BTC-USDT": "{jcfg:run-var NOM_MD_DATA_DIR}/okx-spot-20261224-063508-934"
}
```

`json_config` expands `{jcfg:run-var NOM_MD_DATA_DIR}` from the environment at startup.
Append `--check-config=view` to the run command to print the resolved configuration and exit.

The sample writes diagnostics at `info` and above to `log/okx_feed_replay.log`, relative to the working
directory. Set `log.level` to change the threshold, or omit `log.file` to send diagnostics to stdout.
The market-data printers always write to stdout.

The sample replays 20 BTC spot records. To replay up to 100 records, set
`"max_events": 100` inside `file_feeder` or append `--set /file_feeder/max_events=100`
to the sample command. The limit applies across all streams listed in `file_feeder`.
Omitting the field or setting it to `null` replays the whole capture. A value of `0` replays
nothing. A snapshot or a batch of trades counts as one record and produces all its usual output.

### Follow one snapshot

Look for the first raw record with `"action":"snapshot"` in the sample output.

1. `instrument_store` assigns IDs in the configured `instruments` order. `file_feeder`
   binds the stream to `okx_spot.BTC-USDT` and selects that instrument in context.
   `md_printer` prints the raw record and forwards it to the parser.
2. On `start_snapshot`, the native builder sends `nom::event::start_ob_snapshot`.
   The simulation builder clears its book during this callback. The native builder
   clears its own book once the callback returns.
3. The parser emits one notification per bid and ask. The native
   builder reads each level from `ctx.feed_data()`, converts the price and quantity
   to decimals, updates its book and sends the level to the simulation builder.
   It logs and skips invalid numeric levels, then continues with the row.
4. On `finish_depth_update`, the native builder sends an empty `finish_ob_update`.
   The validator compares the two books. The printer reads `ctx.current_time()` and
   `ctx.curr_sim_ob()` and prints the top levels.

The [feed handler workflow diagram][workflow] shows which stages replay shares with live feeds.
Build prerequisites are in the [repository README][repo].

[main]: main.cpp
[raw]: ../../md_printer.h
[printer]: ../../ob_printer.h
[config]: config/okx_feed_replay.json
[instruments]: ../../instrument_db/README.md
[workflow]: ../../../docs/feed_handler/README.md#okx-feed-handler
[repo]: ../../../README.md
