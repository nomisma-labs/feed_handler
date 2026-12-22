# live_feeder

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`live_feeder` prints the receive time in UTC, qualified symbol, spread and five best
levels on each side after every completed order book row. It also prints tickers and
trades when subscribed to those channels. The [sample configuration][config] requests
BTC spot and perpetual books on two public OKX WebSocket connections. No account
credentials are needed.

## Run the example

From the repository root, build the app and run it for ten seconds.

```sh
cmake --preset dev
cmake --build --preset dev --target live_feeder
build/dev/bin/live_feeder --config build/dev/config/live_feeder/live_feeder.json \
    --set /app_control/exit_after_sec=10
```

Omit the time override to run until Ctrl+C. Append `--check-config=view` to inspect
the resolved settings and exit without connecting.

## Select feeds and channels

Use exchange names as keys under `feed_handler`. An empty object enables that
exchange with the defaults below. Omit its key to disable it. For example, this
configuration fragment requests only spot books.

```json
{
    "feed_handler": {
        "okx_spot": { "channels": ["books"] }
    }
}
```

| Setting per exchange | Default | Meaning |
| --- | --- | --- |
| `connection.endpoint` | `wss://ws.okx.com/ws/v5/public` | Public TLS WebSocket endpoint |
| `connection.heartbeat_sec` | `20` | Wait 1–29 idle seconds before a text `ping`, then allow the same time for `pong`. Set to `0` to disable both. |
| `channels` | `["books", "tickers", "trades"]` | A nonempty list of distinct channel names |

`--check-config` validates the heartbeat interval and channel list and requires
a matching entry in `instruments` for every configured exchange. At construction
the handler skips unsupported exchanges and requires at least one active feed.
The WebSocket transport checks the endpoint.

Each [subscriber][subscriber] requests all matching instruments in configuration
order. For `okx_spot.BTC-USDT`, the exchange selects the spot connection and
`BTC-USDT` becomes the OKX `instId`. The subscriber passes instrument and channel
names through unchanged. OKX decides whether to accept the request. The
[parser][parser] produces events only for `books`, `tickers` and `trades`.

## Using `nom::feed_handler`

The [example assembly][main] places the consumer before `nom::feed_handler` so
responses reach it on the way back through the relay. The default traits support
`okx_spot` and `okx_perp`.

```cpp
struct assembly : nom::assembly<assembly, nom::config_owner, nom::asio_service,
                                nom::app_control, nom::instrument_store, ob_printer,
                                nom::feed_handler>
{
    using config = app_config;

    struct custom_traits : nom::event_suppressors
    {
        using suppressed_requests =
            nom::type_list<nom::event::app_start, nom::event::app_stop, nom::event::app_health_check>;
    };
};
```

To restrict the assembly itself to spot, also derive `custom_traits` from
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
symbols the subscriber looks up `arg.instId` within that connection. It logs and
skips messages with a missing or unknown ID in this case.

The [native builder][builder] updates the parent's books. During
`nom::event::finish_ob_update`, read `ctx.curr_native_ob()` for the completed book.
Use `ctx.get_native_ob(id)` for another instrument. For books, tickers and trades,
`ctx.current_instrument()` identifies the source and `ctx.current_time()` gives the
frame's receive time. Copy values you need after the callback.

`app_stop` cancels heartbeats and closes the connections. A connection failure,
rejected subscription or missed pong sends `app_failed` to `app_control`, which
shuts down all feeds. The app exits with a failure status.

[main]: main.cpp
[config]: config/live_feeder.json
[subscriber]: ../../../src/feed_handler/okx/okx_feed_handler.cppm
[parser]: ../../../src/feed_handler/okx/okx_feed_parser.md
[builder]: ../../../src/feed_handler/okx/okx_ob_builder.md
