# okx_feed_replay

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`okx_feed_replay` replays captured OKX market data for the instruments selected
in the config. For each instrument, the [native builder][native] updates the order
book from parsed OKX messages. The [simulation builder][simulation] reconstructs
the book from the same events a strategy can receive. The app compares the
books after each snapshot or incremental update.

## Replay assembly

The [assembly][main] connects the feed components directly. Between `app_start`
and `app_stop`, the app calls `app.ctx().run_feeder()`. The [file feeder][feeder]
merges the selected streams by receive time. It waits for all callbacks for
one record to return before delivering the next.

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
forwards the same `market_data` event to the [OKX parser][parser]. The assembly
enables `emit_ob_level_updates` so the simulation builder can apply each
change. A snapshot replaces both sides of the book. An incremental update
affects only the specified price levels.

The dotted arrow shows how the [validator][validator] reads the simulation
book through `ctx.curr_sim_ob()`. It reads the native book through
`ctx.curr_native_ob()`. On each `finish_ob_update`, the validator compares
the symbols and all bid and ask levels. If the books match, it forwards the
empty event to [ob_printer][printer], which displays the top levels of the
simulation book. A mismatch stops replay with an error.

The file feeder looks up each stream's instrument once in the
[instrument store][store] and selects it for every record from that stream.
`current_instrument_accessor` exposes the selected instrument through
`ctx.current_instrument()`, and `proxy_sim_service` supplies the record's
receive time through `ctx.current_time()`.

## Reading the output

Both printers write to standard output.

| Printer | Output |
| --- | --- |
| [md_printer][raw] | The receive time in Unix microseconds, the qualified symbol, and the original JSON for each record before parsing. |
| [ob_printer][printer] | The replay start and finish times, the spread and up to ten levels per side of each validated book, and one line per ticker or trade. |

For a nonempty replay, `feed_started` gives the simulation start time, and
`feed_finished` gives the receive time of the last record delivered.

Each book header, ticker line, or trade line starts with the receive time
in UTC, the qualified symbol, the event type, and the same time in Unix
microseconds. Use the timestamp and symbol to match each event to the
preceding raw record. A single record can produce several events. A ticker
shows the best bid and ask. A subscription acknowledgment produces only
the raw line.

The printer lists asks above bids, with both sides in descending price order.
The best ask and best bid meet in the middle. The instrument's `tick_size`
determines the [display precision][precision] of prices and the spread.
Its `lot_size` determines the precision of quantities. If either side is empty,
the printer shows dashes for that side and `none` for the spread.

This excerpt from a BTC spot snapshot shows the two best levels on each side.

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

Run these commands from the repository root to use the bundled captures.
To use your own captures, set `NOM_MD_DATA_DIR` to the directory containing
the capture folders referenced by your configuration.

```bash
cmake --preset dev
cmake --build --preset dev --target okx_feed_replay
export NOM_MD_DATA_DIR="$PWD/external/example_data"
build/dev/bin/okx_feed_replay --config build/dev/config/okx_feed_replay/okx_feed_replay.json
```

The `instruments` list in the [example configuration][config] uses the same
format as [instrument_db][instruments]. It defines each symbol and its trading
parameters. The `file_feeder` section selects the streams to replay by mapping
each qualified symbol to its capture folder.

To replay the streams listed in `file_feeder_example`, replace the contents
of `file_feeder` with those of `file_feeder_example` in the file passed to
`--config`.

At startup, the app replaces `{jcfg:run-var NOM_MD_DATA_DIR}` with the value
of the environment variable. Append `--check-config=view` to the run command
to print the resolved configuration and exit without replaying any records.

`log.level` sets the minimum severity for diagnostics. If `log.file.path` is
relative, the app resolves it from the working directory. Omit `log.file`
to send diagnostics to standard output. These settings do not affect the
market data printers.

`file_feeder.max_events` limits the total number of raw records across all
selected streams. A snapshot or a batch of trades counts as one record, and
the app processes every row in that record. Omit `max_events` or set it to
`null` to replay all records. Set it to `0` to skip replay. If the field is
present, you can override it on the command line. For example, append
`--set /file_feeder/max_events=100` to replay up to 100 records.

### Follow one snapshot

Find a raw `books` record with `"action":"snapshot"` in the output.

1. `file_feeder` selects the stream's instrument in the assembly context.
   Its ID comes from its position in the configured `instruments` list.
   `md_printer` prints the raw record and forwards it to the parser.
2. On `start_snapshot`, the native builder sends `nom::event::start_ob_snapshot`.
   The simulation builder clears its book during this callback. The native builder
   clears its own book once the callback returns.
3. The parser emits one notification per bid and ask level. The native builder
   reads each level from `ctx.feed_data()`, converts the price and quantity to
   decimals, updates its book, and sends the level update to the simulation
   builder. If a price or quantity is invalid, the native builder logs the
   error, skips that level, and continues with the row.
4. On `finish_depth_update`, the native builder sends an empty `finish_ob_update`.
   The validator compares the two books. The printer reads `ctx.current_time()` and
   `ctx.curr_sim_ob()` and prints the top levels.

The [feed handler workflow diagram][workflow] shows which stages replay shares
with live feeds. The [repository README][repo] links to the build prerequisites.

[main]: main.cpp
[native]: ../../../docs/feed_handler/okx_ob_builder.md
[simulation]: ../../../docs/feed_handler/sim_ob_builder.md
[feeder]: ../../../docs/feed_handler/file_feeder.md
[parser]: ../../../docs/feed_handler/okx_feed_parser.md
[validator]: ../../../src/feed_handler/ob/sim/sim_ob_validator.cppm
[store]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md
[precision]: https://github.com/nomisma-labs/market/blob/master/docs/market/README.md#price-and-quantity-precision
[raw]: ../../md_printer.h
[printer]: ../../ob_printer.h
[config]: config/okx_feed_replay.json
[instruments]: https://github.com/nomisma-labs/market/blob/master/apps/instrument_db/README.md
[workflow]: ../../../docs/feed_handler/README.md#okx-feed-handler
[repo]: ../../../README.md

<!-- Reviewed and approved -->