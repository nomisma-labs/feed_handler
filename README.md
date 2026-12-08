# feed_handler

<!-- repo-description:begin -->
This repository is for C++ feed handlers. Each handler converts raw data from a supported market
into feeds that indicators and trading strategies can consume. The initial focus is on order book,
ticker, and trade feeds. Other feed types, such as candlesticks (k-lines), can follow.
<!-- repo-description:end -->

For the exchange, symbol, and instrument types used by feed handlers, see the
[market module](src/market/README.md). The [instrument_db example](apps/instrument_db/README.md)
loads and prints the four OKX instruments in the sample captures.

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
