# sim_feeder

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`sim_feeder` replays captured market data on a shared simulation clock. Like
[live_feeder][live], it prints tickers, trades, and up to ten levels per
side of the order book. The [sample configuration][config] replays one
minute of OKX spot and Deribit perpetual data from the bundled captures.

## Replay assembly

The [app][main] adds one [nom::sim::feed_handler][handler] to the assembly.
It uses the same [child storage][holder] as the live handler, with one
child per active exchange key. In the sample, `okx_spot` handles BTC-USDT
and ETH-USDT, and `deribit_perp` handles BTC-PERPETUAL. The handler's
internal `sim_feeder` merges the three streams in receive-time order and
sends each record to the child for its exchange.

```mermaid
flowchart TB
    accTitle: Timed replay across OKX and Deribit
    accDescr: The exchange feeds update native books and advance a shared clock. The delay channel delivers each update when its timer fires. The printer reads the reconstructed book after each book update.
    store["instrument_store"] -.-> handler
    subgraph handler["nom::sim::feed_handler"]
        direction LR
        feeder["sim_feeder"] -->|market_data| spot["okx_spot<br/>BTC and ETH"]
        feeder -->|market_data| perp["deribit_perp<br/>BTC"]
        spot -.-> books["Native books"]
        perp -.-> books
    end
    handler -.->|Exchange time| clock["sim::time_service"]
    handler -->|Normalized updates| delay["sim::feed_delay_channel"]
    clock -.->|Timer callback| delay
    delay -->|Book headers and levels| sim["sim::ob_builder"]
    delay -->|finish_ob_update, tickers and trades| printer["ob_printer"]
    sim -.->|curr_sim_ob| printer
```

Solid arrows show market data events. Dotted arrows show context access
and timer callbacks.

Each [child feed][child] advances the [simulation clock][clock] using the
exchange timestamp before updating its native book. The [delay channel][delay]
queues each update until its recorded receive time. When the timer fires,
the [simulation builder][builder] applies the header and levels of a book
update. On `finish_ob_update`, [ob_printer][printer] reads the reconstructed
book. The native book may already contain later changes, so comparing the
two at this point would flag valid differences.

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

The [app][main] imports `nom.feed_handler` and `nom.sim_core`. The relay
delivers responses in reverse assembly order, so the delay channel receives
market data from the handler before the builder or printer sees it.

```cpp
struct assembly : nom::assembly<assembly,
                                nom::config_owner,
                                nom::sim::time_service,
                                nom::instrument_store,
                                ob_printer,
                                nom::sim::ob_builder,
                                nom::sim::feed_delay_channel,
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
`run_feeder()` replays the streams until the cutoff or the end of input.

```cpp
app.request(nom::event::app_start{});
app.ctx().run_feeder();
app.request(nom::event::app_stop{});
```

The feeder delivers records in order of receive time, breaking ties by
lower instrument ID. At construction, the handler binds one callback per
active exchange. The callback selects the instrument and receive time in
the child, then calls `respond(record)`. The feeder can advance to the next
record while updates from the previous one are still queued.

During delivery, the delay channel supplies `ctx.current_instrument()` for
the queued update. The time service supplies its delivery time through
`ctx.current_time()`. The printer reads the current instrument's book from
`ctx.curr_sim_ob()`. The context also provides `ctx.get_sim_ob(id)` for
other instruments.

The relay routes both lifecycle events directly to `nom::sim::time_service`.
The app prints only market data. A single `nom::event::sim::started` sets
the clock for all exchanges. The feeder subtracts ten seconds from the
earliest receive time and rounds down to the start of the UTC hour.
The `stop_after` window starts at the first record itself.

On `nom::event::sim::finished`, the time service runs timers through the
later of the last record's receive time and the current simulation time.
If a replay error interrupts the feed, the feeder skips the finish event
and any pending updates remain undelivered.

[main]: main.cpp
[config]: config/sim_feeder.json
[live]: ../live_feeder/README.md
[handler]: ../../src/feed_handler/sim/sim_feed_handler.cppm
[holder]: ../../src/feed_handler/detail/feeds_holder.cppm
[child]: ../../src/feed_handler/sim/sim_exchange_feed_handler.cppm
[capture]: ../../docs/feed_handler/file_feeder.md#capture-input
[builder]: ../../docs/feed_handler/sim_ob_builder.md
[delay]: ../../docs/feed_handler/feed_delay_channel.md
[printer]: ../ob_printer.h
[clock]: https://github.com/nomisma-labs/sim_core/blob/v0.1.0/docs/sim_core/README.md#simulation-lifecycle

<!-- Reviewed and approved -->