# sim_feeder

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`sim_feeder` replays captured market data in receive-time order. Like
[live_feeder][live], it prints tickers, trades, and up to ten levels per
side of the order book. The [sample configuration][config] replays one
minute of OKX spot and Deribit perpetual data from the bundled captures.

## Replay assembly

The [app][main] adds one [nom::sim::feed_handler][handler] to the assembly.
It uses the same [child storage][holder] as the live handler, with one
child per active exchange key. In the sample, `okx_spot` handles BTC-USDT
and ETH-USDT, and `deribit_perp` handles BTC-PERPETUAL. The handler's
internal `sim_feeder` merges the three streams and sends each record to
the child for its exchange.

```mermaid
flowchart TB
    accTitle: Three capture streams share one replay timeline
    accDescr: The feeder routes records to the OKX spot or Deribit perpetual child. The simulation builder reconstructs each book from level events. The validator compares both books before the printer displays the result.
    store["instrument_store"] -.-> handler
    subgraph handler["nom::sim::feed_handler"]
        feeder["sim_feeder"] -->|market_data| spot["okx_spot<br/>BTC and ETH"]
        feeder -->|market_data| perp["deribit_perp<br/>BTC"]
        spot -.-> books["Native books"]
        perp -.-> books
    end
    handler -->|Start and level events| sim["sim::ob_builder"]
    handler -->|finish_ob_update| check["sim::ob_validator"]
    books -.->|curr_native_ob| check
    sim -.->|curr_sim_ob| check
    check -->|finish_ob_update| printer["ob_printer"]
    handler -->|Tickers and trades| printer
```

Solid arrows show event delivery. Dotted arrows show access to shared resources.
Each [child feed][child] parses its exchange's messages and updates the
native book for the selected instrument. The [simulation builder][builder]
reconstructs the same book from the child's level updates. The [validator][validator]
compares both books after each snapshot or incremental update.

<a name="run"></a>

## Run the example

From the repository root, build the app and point it at the sample captures.

```sh
cmake --preset dev
cmake --build --preset dev --target sim_feeder
export NOM_MD_DATA_DIR="$PWD/external/example_data"
build/dev/bin/sim_feeder --config build/dev/config/sim_feeder/sim_feeder.json
```

The sample runs at full speed and writes diagnostics to `log/sim_feeder.log`
under the working directory. Append `--check-config=view` to inspect the
resolved paths and validate the subscriptions without opening capture files.

<a name="subscriptions"></a>

## Select feeds and symbols

Use exchange names as keys under `sim_feed_handler`. Map each qualified
symbol to its [capture folder][capture]. Omit a symbol to skip its stream
or omit the exchange key to skip the entire feed. With the sample's
`instruments` list, this configuration replays only BTC-USDT on OKX spot.

```json
{
    "sim_feed_handler": {
        "okx_spot": {
            "okx_spot.BTC-USDT": "{jcfg:run-var NOM_MD_DATA_DIR}/okx-spot-20261224-063508-934"
        },
        "stop_after": "1m",
        "run_speed": null
    }
}
```

Every symbol must appear in `instruments` and match its exchange key.
For `okx_spot.BTC-USDT`, the feeder looks up `BTC-USDT` in the folder's
`meta/index.json`. Several symbols can share a folder. The instrument store
assigns IDs in `instruments` order, including instruments without a stream.

| Replay setting | Default | Meaning |
| --- | --- | --- |
| `stop_after` | `null` | Replay all records or limit replay to a positive whole number of minutes or hours, such as `5m` or `1h`. Records exactly at the cutoff are included. |
| `run_speed` | `null` | Replay at full speed or set a positive multiplier. Use `1` for real time or `2` for twice the recorded speed. Pacing changes only the wait between records. |

Append `--set /sim_feed_handler/stop_after=5m` to replay up to five minutes
from the earliest receive time across active streams. Use
`--set /sim_feed_handler/stop_after=null` for the full captures. To replay
the sample minute in about 30 seconds, append `--set /sim_feed_handler/run_speed=2`.

## Using `nom::sim::feed_handler`

Place the consumer before `nom::sim::feed_handler` in the [assembly][main].
The relay delivers responses in reverse order, so the validator checks
each completed book before [ob_printer][printer] displays it.

```cpp
struct assembly : nom::assembly<assembly, nom::config_owner, nom::instrument_store,
                                ob_printer, nom::sim::ob_validator, nom::sim::ob_builder,
                                nom::current_instrument_accessor, proxy_sim_service,
                                nom::sim::feed_handler>
{
    using config = app_config;

    struct custom_traits : nom::event_suppressors, nom::ob::builder_traits
    {
        static constexpr bool emit_ob_level_updates = true;
        using suppressed_requests = nom::type_list<nom::event::app_start, nom::event::app_stop>;
    };
};
```

Each simulated child enables level updates. The parent sets
`emit_ob_level_updates` because `nom::sim::ob_builder` checks that
setting at compile time.

The default exchange selection matches the live handler. To restrict the
assembly to OKX spot, also derive `custom_traits` from `nom::sim::feed_handler_traits`
and add this alias inside `custom_traits`.

```cpp
using supported_feeds = nom::sim::supported_feeds<nom::exchange::okx_spot>;
```

The handler skips capture files for disabled exchanges. At least one
selected exchange must have a configuration.

Add `nom::sim::feed_handler_config sim_feed_handler` to the app config. Call
`sim_feed_handler.validate(instruments)` after `nom::validate_instruments(instruments)`.

## Receiving updates

The handler sends each request to active children in `supported_feeds`
order before passing it along the parent relay. Children inherit the
parent's `suppressed_requests`. The first `app_start` opens the streams.
Call `run_feeder()` after startup to replay them synchronously.

```cpp
app.request(nom::event::app_start{});
app.ctx().run_feeder();
app.request(nom::event::app_stop{});
```

The feeder delivers records in order of receive time, breaking ties by
lower instrument ID. At construction, the handler binds one callback per
active exchange. The callback selects the instrument and receive time in
the child, then calls `respond(record)`. All callbacks for the record
return before the feeder advances that stream.

During each market data callback, `nom::current_instrument_accessor` exposes
the instrument through `ctx.current_instrument()`. [proxy_sim_service][clock]
supplies the recorded receive time through `ctx.current_time()`.

On `nom::event::finish_ob_update`, read `ctx.curr_native_ob()` for the native
book and `ctx.curr_sim_ob()` for the reconstructed book. Use
`ctx.get_native_ob(id)` or `ctx.get_sim_ob(id)` for another instrument.
If the books differ, the validator stops replay with an error. Otherwise,
the printer displays the reconstructed book.

The printer writes one `feed_started` line for all exchanges. To set this
simulation start time, the feeder subtracts ten seconds from the earliest
receive time and rounds down to the start of the UTC hour. The `stop_after`
window starts at the first record itself. On success, `feed_finished`
reports the receive time of the last record delivered.

[main]: main.cpp
[config]: config/sim_feeder.json
[live]: ../live_feeder/README.md
[handler]: ../../src/feed_handler/sim/sim_feed_handler.cppm
[holder]: ../../src/feed_handler/detail/feeds_holder.cppm
[child]: ../../src/feed_handler/sim/sim_exchange_feed_handler.cppm
[capture]: ../../docs/feed_handler/file_feeder.md#capture-input
[builder]: ../../docs/feed_handler/sim_ob_builder.md
[validator]: ../../src/feed_handler/ob/sim/sim_ob_validator.cppm
[printer]: ../ob_printer.h
[clock]: ../proxy_sim_service.h

<!-- Reviewed and approved -->