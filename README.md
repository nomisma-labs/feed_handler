# Feed Handler

<!-- repo-description:begin -->
The [nom.feed_handler module][feed] provides C++ assembly nodes for building
market-data feed handlers. The purpose of a feed handler is to convert raw
exchange messages into order book, ticker, and trade feeds that indicators and
trading strategies can consume. Other feed types, such as candlesticks (k-lines),
can follow.
<!-- repo-description:end -->

Feed handler relies on the market instrument model defined in the
[nom.market module][market].

## Examples

- [live_feeder][live] prints live order books, tickers and trades.
- [okx_feed_replay][replay] replays captured OKX messages and prints raw records,
  order books, tickers, and trades.
- [instrument_db][instruments] loads and prints the instrument definitions
  used by the feed handler.

## Future work
The [simulated feed handler proposal][sim-proposal] compares two ways to replay
multiple exchanges in one simulation.

## Licensing

Project code uses the [Sustainable Use License 1.0][license]. The shared build kit
and the scaffold files listed in [project_license.json][policy] retain their
[MIT license][mit].

## Build

Install the tools listed in [docs/kit/build.md][toolchain], then:

```bash
git submodule update --init --recursive
./bootstrap.sh                   # fresh builds, tests and checks for every preset but release
cmake --workflow --preset dev    # configure, build and test one preset
```

Everyday commands, the presets and what bootstrap checks: [docs/kit/build.md][build].

## Docs

See the [documentation index][docs], [development guide][guide],
[agent instructions][agents], and [changelog][changelog].

[feed]: docs/feed_handler/README.md
[market]: docs/feed_handler/market/README.md
[live]: apps/okx/live_feeder/README.md
[replay]: apps/okx/okx_feed_replay/README.md
[instruments]: apps/instrument_db/README.md
[license]: LICENSE
[policy]: project_license.json
[mit]: cmake/kit/LICENSE
[toolchain]: docs/kit/build.md#toolchain
[build]: docs/kit/build.md
[sim-proposal]: docs/sim_feed_handler_proposal.md
[docs]: docs/README.md
[guide]: docs/kit/howto.md
[agents]: AGENTS.md
[changelog]: CHANGELOG.md
