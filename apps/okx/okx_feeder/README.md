# okx_feeder

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`okx_feeder` shows how each captured record moves through the feed handler. The following
nodes print to stdout in response order.

| Printer | Output |
| --- | --- |
| `proxy_sim_service` | Prints `feed_started` and `feed_finished`, each with its timestamp in Unix microseconds and UTC. |
| `md_printer` | Prints the receive timestamp, qualified symbol, and original payload for every record, then passes it to `nom::okx::feed_parser`. |
| `ob_printer` | Prints the simulation book as a price-and-size table on each `finish_ob_update` and one line for each platform `ticker` or `trade`. |

The assembly enables `emit_sim_ob_update_events` on the OKX builder. The simulation builder
clears the active book on `start_ob_snapshot` and applies each level update. On every
`finish_ob_update`, `sim_ob_validator` compares the full native and simulated books before
the printer reads the result. A mismatch stops replay and the app exits with an error.

The app calls `app.ctx().run_feeder()` between `app_start` and `app_stop`.
For a nonempty replay, `proxy_sim_service` prints the start time before the first record
and the last delivered record's receive time after all its events.
Synchronous replay needs no separate clock. The proxy forwards `ctx.feed_instrument()` through
`ctx.current_instrument()` and the record's `recv_ts` through `ctx.current_time()`.
The simulation builder and the ticker and trade printers use these two accessors.
Each platform output starts with the capture receive time in UTC (`YYYY-MM-DD HH:MM:SS.ffffffZ`),
followed by the qualified symbol, event type, and the same receive time in Unix microseconds. Events
from the same record share the receive time and symbol. Raw records print their receive time in Unix microseconds.
A ticker shows the best bid and ask. An acknowledgement produces only its raw line. The builder
logs an error for a malformed numeric level and continues applying the row. The assembly and
printers are defined in [main.cpp][main].

The table shows up to ten levels per side. The lowest asks appear above the highest bids.
Both sections run in descending price order, so the best ask and best bid meet in the middle.
Prices and the spread use the decimal places of the instrument's `tick_size`. Sizes use those
of its `lot_size`. For BTC spot, a tick of `0.1` and a lot of `0.00000001` give one and eight places.
An empty side shows dashes and the spread reads `none`.

```text
2026-12-08 01:36:46.123456Z okx_spot.BTC-USDT finish_ob_update 1796693806123456 spread:1.0
               Ask price |                     Size
                   102.0 |               0.00002153
                   101.0 |               4.00000000
               Bid price |                     Size
                   100.0 |               2.00000000
                    99.0 |               1.00000000
```

## Run the sample captures

From the repository root, build the app and set `NOM_MD_DATA_DIR` to the directory
containing the spot and perpetual capture folders.

```bash
cmake --preset dev
cmake --build --preset dev --target okx_feeder
export NOM_MD_DATA_DIR="$PWD/external/example_data"
build/dev/bin/okx_feeder --config build/dev/config/okx_feeder/okx_feeder.json
```

The [example configuration][config] uses the same `instruments` list as
[instrument_db][instruments]. Its `file_feeder` map assigns each qualified
symbol to a split capture folder. This entry selects the BTC spot session.

```json
{
    "okx_spot.BTC-USDT": "{jcfg:run-var NOM_MD_DATA_DIR}/okx-spot-20261208-013645-781"
}
```

`json_config` expands `{jcfg:run-var NOM_MD_DATA_DIR}` from the environment at startup.
Append `--check-config=view` to the run command to print the resolved configuration and exit.

The sample writes diagnostics at `info` and above to `log/okx_feeder.log`, relative to the working
directory. Set `log.level` to change the threshold, or omit `log.file` to send diagnostics to stdout.
The market-data printers always write to stdout.

To replay the first 100 market data records across all instruments, set `"max_events": 100`
inside `file_feeder` or append `--set /file_feeder/max_events=100` to the sample command.
Omitting the field or setting it to `null` replays the whole capture. A value of `0` replays
nothing. A snapshot or a batch of trades counts as one record and produces all its usual output.

### Follow one snapshot

With just `okx_spot.BTC-USDT` mapped to the `okx-spot-20261208-013645-781` capture, append
`--set /file_feeder/max_events=6` to the run command above. The sixth record is a snapshot
received at `1796693806389946` Unix microseconds.

1. `instrument_store` assigns IDs in the configured `instruments` order. `file_feeder`
   resolves BTC by symbol, selects its ID in context, and sends the raw record. `md_printer`
   prints it and forwards it to the parser.
2. `nom::okx::feed_parser` emits `start_snapshot`, one notification for each of the 400 bids
   and 400 asks, then `finish_depth_update`. During each level callback, the native builder
   reads the price and quantity as text from `ctx.feed_data()`.
3. `nom::okx::ob_builder` clears the selected native book, sets its timestamp and sends
   `nom::event::sim::start_ob_snapshot`. `nom::ob::sim_ob_builder` clears and timestamps its
   book for the same instrument. The native builder then applies each level and publishes
   its decimal price and quantity to the simulation builder.
4. On `finish_ob_update`, the validator compares both books. The printer reads `curr_sim_ob()`
   and shows a best bid of `46814.6` and a best ask of `46814.7`.

The [feed handler workflow diagram][workflow] shows how the five module nodes connect.
Build prerequisites are in the [repository README][repo].

[main]: main.cpp
[config]: config/okx_feeder.json
[instruments]: ../../instrument_db/README.md
[workflow]: ../../../docs/feed_handler/README.md#okx-feed-handler
[repo]: ../../../README.md
