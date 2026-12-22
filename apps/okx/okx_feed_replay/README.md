# okx_feed_replay

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`okx_feed_replay` shows how each captured record moves through the feed handler. The following
nodes print to stdout in response order.

| Printer | Output |
| --- | --- |
| `proxy_sim_service` | Prints `feed_started` and `feed_finished`, each with its timestamp in Unix microseconds and UTC. |
| `md_printer` | Prints the receive timestamp, qualified symbol, and original payload for every record, then passes it to `nom::okx::feed_parser`. |
| `ob_printer` | Prints the simulation book as a price-and-size table on each `finish_ob_update` and one line for each platform `ticker` or `trade`. |

The assembly enables `emit_sim_ob_update_events` on the OKX builder. The simulation builder
clears the active book on `start_ob_snapshot` and applies each level update. On every
`finish_ob_update`, `sim_ob_validator` compares the symbol and all bid and ask levels
of the native and simulated books before the printer reads the result. A mismatch
stops replay and the app exits with an error.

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
logs an error for a malformed numeric level and continues applying the row. The assembly in
[main.cpp][main] uses the shared [order book printer](../../ob_printer.h).

The table shows the top levels on each side. The lowest asks appear above the highest bids.
Both sections run in descending price order, so the best ask and best bid meet in the middle.
Prices and the spread use the decimal places of the instrument's `tick_size`. Sizes use those
of its `lot_size`. For BTC spot, a tick of `0.1` and a lot of `0.00000001` give one and eight places.
An empty side shows dashes and the spread reads `none`.

Here are the two best levels on each side of the [sample snapshot](#follow-one-snapshot).

```text
2026-12-08 01:36:46.389946Z okx_spot.BTC-USDT finish_ob_update 1796693806389946 spread:0.1
               Ask price |                     Size
                 46815.8 |               0.00001501
                 46814.7 |               0.23528830
               Bid price |                     Size
                 46814.6 |               0.24599941
                 46814.4 |               0.06000000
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
    "okx_spot.BTC-USDT": "{jcfg:run-var NOM_MD_DATA_DIR}/okx-spot-20261208-013645-781"
}
```

`json_config` expands `{jcfg:run-var NOM_MD_DATA_DIR}` from the environment at startup.
Append `--check-config=view` to the run command to print the resolved configuration and exit.

The sample writes diagnostics at `info` and above to `log/okx_feed_replay.log`, relative to the working
directory. Set `log.level` to change the threshold, or omit `log.file` to send diagnostics to stdout.
The market-data printers always write to stdout.

The sample replays 20 BTC spot records. To replay 100 records across the configured streams, set `"max_events": 100`
inside `file_feeder` or append `--set /file_feeder/max_events=100` to the sample command.
Omitting the field or setting it to `null` replays the whole capture. A value of `0` replays
nothing. A snapshot or a batch of trades counts as one record and produces all its usual output.

### Follow one snapshot

Append `--set /file_feeder/max_events=6` to the sample command. The sixth record
is a snapshot received at `1796693806389946` Unix microseconds.

1. `instrument_store` assigns IDs in the configured `instruments` order. `file_feeder`
   binds the stream to `okx_spot.BTC-USDT` and selects that instrument in context.
   `md_printer` prints the raw record and forwards it to the parser.
2. On `start_snapshot`, the native builder clears both sides and sends one empty
   `nom::event::sim::start_ob_snapshot`. The simulation builder clears its book for
   the same instrument.
3. The parser emits one notification for each of the 400 bids and 400 asks. The native
   builder reads each level from `ctx.feed_data()`, converts the price and quantity
   to decimals, updates its book and sends the level to the simulation builder.
4. On `finish_depth_update`, the native builder sends an empty `finish_ob_update`.
   The validator compares the two books. The printer reads `ctx.current_time()` and
   `ctx.curr_sim_ob()` and shows a best bid of `46814.6` and a best ask of `46814.7`.

The [feed handler workflow diagram][workflow] shows which stages replay shares with live feeds.
Build prerequisites are in the [repository README][repo].

[main]: main.cpp
[config]: config/okx_feed_replay.json
[instruments]: ../../instrument_db/README.md
[workflow]: ../../../docs/feed_handler/README.md#okx-feed-handler
[repo]: ../../../README.md
