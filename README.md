# Feed Handler

<!-- repo-description:begin -->
The [nom.feed_handler module][feed] provides components for building
market-data feed handlers. The purpose of a feed handler is to convert raw
exchange messages into order book, ticker, and trade feeds that indicators and
trading strategies can consume. Other feed types, such as candlesticks (k-lines),
can follow.
<!-- repo-description:end -->

The feed handler relies on the market instrument model defined in the
[nom.market module][market].

## Examples

- [live_feeder][live] prints live order books, tickers, and trades.
- [sim_feeder][sim-feeder] replays captures from several exchanges in receive-time
  order and compares native and simulated order books.
- [okx_feed_replay][replay] replays captured OKX messages and prints raw records,
  order books, tickers, and trades.
- [instrument_db][instruments] loads and prints the instrument definitions
  used by the feed handler.

## Build

Install the tools listed in [docs/kit/build.md][toolchain] before running
the following commands.

```bash
git submodule update --init --recursive
./bootstrap.sh                   # fresh builds, tests, and checks for every preset except release
cmake --workflow --preset dev    # configure, build, and test one preset
```

See [docs/kit/build.md][build] for everyday commands, available presets,
and the checks that `bootstrap.sh` runs.

## Docs

See the [documentation index][docs] and [changelog][changelog].

## Licensing

Project code uses the [Sustainable Use License 1.0][license]. The shared build kit
and the scaffold files listed in [project_license.json][policy] retain their
[MIT license][mit].

[feed]: docs/feed_handler/README.md
[market]: https://github.com/nomisma-labs/market/blob/master/docs/market/README.md
[live]: apps/live_feeder/README.md
[replay]: apps/okx/okx_feed_replay/README.md
[instruments]: https://github.com/nomisma-labs/market/blob/master/apps/instrument_db/README.md
[license]: LICENSE
[policy]: project_license.json
[mit]: cmake/kit/LICENSE
[toolchain]: docs/kit/build.md#toolchain
[build]: docs/kit/build.md
[sim-feeder]: apps/sim_feeder/README.md
[docs]: docs/README.md
[changelog]: CHANGELOG.md

<!-- Reviewed and approved -->