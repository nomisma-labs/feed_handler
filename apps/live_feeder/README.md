# live_feeder

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`live_feeder` prints up to ten levels on each side of a live order book. It also
prints tickers and trades when you subscribe to those channels. The
[sample configuration][config] subscribes to public OKX spot and perpetual
order books for BTC. It requires no account credentials.

## Live assembly

The [app][main] adds one [nom::feed_handler][handler] to the assembly. The
handler creates a child feed for each active exchange key. In the sample,
`okx_spot` and `okx_perp` open separate WebSocket connections and deliver
updates to the same [ob_printer][printer].

```mermaid
flowchart TB
    accTitle: Two OKX feeds share one live order book printer
    accDescr: The spot and perpetual feeds share the instrument store and I/O loop. Each updates its own native book and sends book events to the same printer. The printer reads the selected book from the feed handler.
    store["instrument_store"] -.->|Instruments| handler
    io["asio_service"] -.->|I/O loop| handler
    subgraph handler["nom::feed_handler"]
        spot["okx_spot<br/>BTC-USDT"] -.->|Updates| books["Native order books"]
        perp["okx_perp<br/>BTC-USDT-SWAP"] -.->|Updates| books
    end
    spot -->|Book events| printer["ob_printer"]
    perp -->|Book events| printer
    books -.->|curr_native_ob| printer
```

Solid arrows show event delivery. Dotted arrows show access to shared resources.
Each [OKX child feed][child] combines a subscriber, a parser, a native order book
builder, and a bridge. The builder updates the book for the selected instrument.
The bridge forwards events to the app, so the printer handles both feeds in the
same callback.

## Run the example

From the repository root, build the app and run it for ten seconds.

```sh
cmake --preset dev
cmake --build --preset dev --target live_feeder
build/dev/bin/live_feeder --config build/dev/config/live_feeder/live_feeder.json \
    --set /app_control/exit_after_sec=10
```

Omit the time override to run the app until you press Ctrl+C. Append
`--check-config=view` to inspect the configuration before exchange defaults
are applied. The app then exits without connecting.

## Select feeds and channels

Use exchange names as keys under `feed_handler`. To disable a feed, omit its
key. This example requests only OKX spot books.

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
| `connection.heartbeat_sec` | `20` | After 1–29 seconds of inactivity, send a text `ping` and allow the same amount of time for a `pong`. Set this value to `0` to disable both. |
| `channels` | `["books", "tickers", "trades"]` | A nonempty list of distinct channel names |

`--check-config` requires a matching entry in `instruments` for every configured
exchange. During construction, the handler skips unsupported exchanges and requires
at least one active feed. The OKX feed checks the heartbeat interval and channel
list. The WebSocket transport checks the endpoint.

Each [OKX subscriber][subscriber] requests all matching instruments in configuration
order. In `okx_spot.BTC-USDT`, the `okx_spot` prefix selects the spot connection,
and `BTC-USDT` becomes the OKX `instId`. The subscriber passes instrument and channel
names through unchanged. OKX decides whether to accept the request. The
[parser][parser] produces events only for `books`, `tickers`, and `trades`.

## Using `nom::feed_handler`

Place the consumer before `nom::feed_handler` in the [assembly][main]. The relay
delivers responses in reverse order, so `ob_printer` receives events from the
handler. During each callback, `nom::current_instrument_accessor` exposes the
selected instrument through `ctx.current_instrument()`.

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
`nom::feed_handler_traits` and add the following alias to `custom_traits`.

```cpp
using supported_feeds = nom::supported_feeds<nom::exchange::okx_spot>;
```

Add `nom::feed_handler_config feed_handler` to the app config. Call
`feed_handler.validate(instruments)` after `nom::validate_instruments(instruments)`.

## Receiving updates

On `app_start`, each subscriber initiates a WebSocket connection. Once connected,
it sends one or more subscription requests. It handles WebSocket control messages
and selects the instrument before passing market data to the parser.
On a single-symbol connection, the subscriber uses the same instrument for
every message. On a multi-symbol connection, the OKX subscriber identifies
the instrument by `arg.instId`, and the Deribit subscriber uses `params.channel`.
Both subscribers log and skip messages they cannot match.

The [native builder][builder] writes directly to the books owned by `nom::feed_handler`.
On `nom::event::finish_ob_update`, read `ctx.curr_native_ob()` for the completed
book. Use `ctx.get_native_ob(id)` for another instrument. The bridge sets the
clock on `asio_service` before forwarding an update. All callbacks for the same
frame read the same receive time through `ctx.current_time()`.

`app_stop` cancels heartbeats and closes the connections. If a connection fails,
a subscription is rejected, or a `pong` fails to arrive in time, the subscriber
sends `app_failed` to `app_control`, which shuts down all feeds. The app exits
with a failure status.

[main]: main.cpp
[config]: config/live_feeder.json
[handler]: ../../docs/feed_handler/feed_handler.md
[child]: ../../src/feed_handler/okx/okx_feed_handler.cppm
[printer]: ../ob_printer.h
[subscriber]: ../../src/feed_handler/okx/okx_md_subscriber.cppm
[parser]: ../../docs/feed_handler/okx_feed_parser.md
[builder]: ../../docs/feed_handler/okx_ob_builder.md

<!-- Reviewed and approved -->