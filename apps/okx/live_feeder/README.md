# live_feeder

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`live_feeder` prints the top few levels of each order book. It also prints tickers
and trades when subscribed to those channels. The [sample configuration][config]
uses public OKX feeds and requires no account credentials.

## Run the example

From the repository root, build the app and run it for ten seconds.

```sh
cmake --preset dev
cmake --build --preset dev --target live_feeder
build/dev/bin/live_feeder --config build/dev/config/live_feeder/live_feeder.json \
    --set /app_control/exit_after_sec=10
```

Omit the time override to run until Ctrl+C. Append `--check-config=view` to inspect
the configuration before exchange defaults are applied and exit without connecting.

## Select feeds and channels

Use exchange names as keys under `feed_handler`. An empty object enables an
exchange with its own defaults. Omit its key to disable it. This example
requests only OKX spot books.

```json
{
    "feed_handler": {
        "okx_spot": { "channels": ["books"] }
    }
}
```

| OKX setting | Default | Meaning |
| --- | --- | --- |
| `connection.endpoint` | `wss://ws.okx.com/ws/v5/public` | Public TLS WebSocket endpoint |
| `connection.heartbeat_sec` | `20` | Wait 1–29 idle seconds before a text `ping`, then allow the same time for `pong`. Set to `0` to disable both. |
| `channels` | `["books", "tickers", "trades"]` | A nonempty list of distinct channel names |

`--check-config` requires a matching entry in `instruments` for every configured
exchange. At construction the handler skips unsupported exchanges and requires
at least one active feed. The OKX feed checks the heartbeat interval and channel
list. The WebSocket transport checks the endpoint.

Each [OKX subscriber][subscriber] requests all matching instruments in configuration
order. For `okx_spot.BTC-USDT`, the exchange selects the spot connection and
`BTC-USDT` becomes the OKX `instId`. The subscriber passes instrument and channel
names through unchanged. OKX decides whether to accept the request. The
[parser][parser] produces events only for `books`, `tickers` and `trades`.

## Using `nom::feed_handler`

The [example assembly][main] places the consumer before `nom::feed_handler` so
responses reach it on the way back through the relay. With synchronous delivery,
`nom::current_instrument_accessor` makes the feed instrument available to the consumer
as `ctx.current_instrument()`.

```cpp
struct assembly : nom::assembly<assembly, nom::config_owner, nom::asio_service,
                                nom::app_control, nom::instrument_store, ob_printer,
                                nom::current_instrument_accessor, nom::feed_handler>
{
    using config = app_config;

    struct custom_traits : nom::event_suppressors
    {
        using suppressed_requests =
            nom::type_list<nom::event::app_start, nom::event::app_stop, nom::event::app_health_check>;
    };
};
```

To restrict the assembly itself to OKX spot, also derive `custom_traits` from
`nom::feed_handler_traits` and add the following alias inside it.

```cpp
using supported_feeds = nom::supported_feeds<nom::exchange::okx_spot>;
```

Add `nom::feed_handler_config feed_handler` to the app config. Call
`feed_handler.validate(instruments)` after `nom::validate_instruments(instruments)`.

## Receiving updates

On `app_start`, each subscriber connects and sends its request. It handles WebSocket
control messages and selects the instrument before passing market data to the parser.
A single-symbol connection always uses its subscribed instrument. With multiple
symbols, OKX uses `arg.instId` and Deribit uses `params.channel` to identify the
instrument. The subscriber logs and skips messages it cannot match.

The [native builder][builder] updates the parent's books. During
`nom::event::finish_ob_update`, read `ctx.curr_native_ob()` for the completed book.
Use `ctx.get_native_ob(id)` for another instrument. Before forwarding an update,
the live bridge sets the event time on `asio_service`. Each callback for the same
frame reads its receive time through `ctx.current_time()`.

`app_stop` cancels heartbeats and closes the connections. A connection failure,
rejected subscription or missed pong sends `app_failed` to `app_control`, which
shuts down all feeds. The app exits with a failure status.

[main]: main.cpp
[config]: config/live_feeder.json
[subscriber]: ../../../src/feed_handler/okx/okx_md_subscriber.cppm
[parser]: ../../../src/feed_handler/okx/okx_feed_parser.md
[builder]: ../../../src/feed_handler/okx/okx_ob_builder.md
