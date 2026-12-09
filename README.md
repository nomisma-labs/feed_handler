# feed_handler

<!-- repo-description:begin -->
The [`nom.feed_handler` module](src/feed_handler/README.md) provides C++ assembly nodes for
building market-data feed handlers. The goal is to turn raw exchange messages into order book,
ticker, and trade feeds that indicators and trading strategies can consume. Other feed types,
such as candlesticks (k-lines), can follow.
<!-- repo-description:end -->

The module replays captured OKX market data and builds a separate order book for each instrument.
`file_feeder` merges the capture streams by receive time. `nom::okx::feed_parser` exposes each
depth level's price and quantity in the assembly context and signals its side to `nom::okx::ob_builder`.
The builder converts those fields to decimals, applies the snapshot or update, and notifies
consumers once the book is ready in the assembly context. For simulation, it can also publish
snapshot resets and each price level's new quantity. The exchange-independent `nom::ob::sim_ob_builder`
uses those events to build a second book for each instrument. `nom::ob::sim_ob_validator` compares
both books on each completed update. Public ticker and trade messages
produce separate `nom::event::ticker` and `nom::event::trade` events.

`instrument_store` assigns each configured instrument an ID shared by these nodes. The exchange,
symbol, and instrument types come from the [`nom.market` module](src/market/README.md).

## Examples

The [okx_feeder example](apps/okx/okx_feeder/README.md) runs the nodes on OKX spot and perpetual
captures and prints raw records, order books, tickers, and trades. The
[instrument_db example](apps/instrument_db/README.md) shows how to load and print the instrument
definitions used by the feed handler.

## Licensing

Project code uses the [Sustainable Use License 1.0](LICENSE). The shared build kit and the
scaffold files listed in [project_license.json](project_license.json) retain their
[MIT license](cmake/kit/LICENSE).

## Build

Install the tools listed in [docs/kit/build.md](docs/kit/build.md#toolchain), then:

```bash
git submodule update --init --recursive
./bootstrap.sh                   # fresh builds, tests and checks for every preset but release
cmake --workflow --preset dev    # configure, build and test one preset
```

Everyday commands, the presets and what bootstrap checks: [docs/kit/build.md](docs/kit/build.md).

## Docs

See the [documentation index](docs/README.md), [development guide](docs/kit/howto.md),
[agent instructions](AGENTS.md), and [changelog](CHANGELOG.md).
