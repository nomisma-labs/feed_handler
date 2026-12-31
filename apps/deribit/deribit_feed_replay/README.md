# deribit_feed_replay

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

`deribit_feed_replay` replays captured Deribit spot and perpetual market data.
The [application][main] follows the same workflow as the [OKX replay app][okx].
It uses [`nom::deribit::feed_parser`][parser] and [`nom::deribit::ob_builder`][builder]
from `nom.feed_handler` to parse Deribit messages and update the native order
book for each selected instrument.

For each record, the [file feeder][feeder] selects the instrument and supplies
the receive time. The [simulation builder][simulation] reconstructs the book
from the native builder's events. After each snapshot or incremental update,
the [validator][validator] compares the symbols and all bid and ask levels
in the native and simulation books. A mismatch stops replay. If the books
match, [ob_printer][printer] displays up to ten levels per side of the
simulation book.

## Run

Run these commands from the repository root to use the bundled captures.
To use your own captures, set `NOM_MD_DATA_DIR` to the directory containing
the capture folders referenced by your configuration.

```sh
cmake --preset complete
cmake --build --preset complete --target deribit_feed_replay
export NOM_MD_DATA_DIR="$PWD/external/example_data"
build/complete/bin/deribit_feed_replay --config build/complete/config/deribit_feed_replay/deribit_feed_replay.json
```

The `instruments` list in the [sample configuration][config] defines each
symbol and its trading parameters. Under `file_feeder`, map each qualified
symbol you want to replay to its capture folder. To use the alternative set
of streams, replace `file_feeder` with the contents of `file_feeder_example`
in the file passed to `--config`.

For each instrument, the file feeder reads the files in the order listed in
`meta/index.json`. It merges the instrument streams by receive time.
`file_feeder.max_events` limits the total number of raw records across all
selected streams. Omit `max_events` or set it to `null` to replay all records.

## Deribit messages

[md_printer][raw] prints each record before the parser reads it.
Subscription acknowledgments produce only a raw line. For JSON-RPC
notifications, the parser reads `params.channel` to distinguish book updates,
tickers, and trades.

A `snapshot` replaces both sides of the book. For each `change`, the parser
checks that `prev_change_id` matches the last `change_id` for that instrument.
If the previous ID is missing or the IDs differ, replay stops before either
book changes. The `new` and `change` actions set the absolute quantity at a
price. The `delete` action removes that price level.

Each ticker gives the best bid and ask prices and quantities. In a `trades`
notification, the parser reads the exchange timestamp of each trade in
`params.data` and emits a separate event for each one. The printer shows
the receive time, which all trades in the message share.

The app reads `tick_size`, `lot_size`, and `min_ord_size` from the instrument
configuration. In [Deribit's instrument specification][spec], `tick_size`
gives the price increment, and `min_trade_amount` gives both the quantity
increment and the minimum order size.

The printer reports trade quantities in Deribit's `amount` units.
`contract_size` gives the amount per contract. For example, a
`BTC-PERPETUAL` contract is worth 10 USD, so a trade with an `amount` of
20 USD represents two contracts. The printer shows a quantity of `20`.

[main]: main.cpp
[okx]: ../../okx/okx_feed_replay/README.md
[parser]: ../../../src/feed_handler/deribit/deribit_feed_parser.cppm
[builder]: ../../../src/feed_handler/deribit/deribit_ob_builder.cppm
[feeder]: ../../../docs/feed_handler/file_feeder.md
[simulation]: ../../../docs/feed_handler/sim_ob_builder.md
[validator]: ../../../src/feed_handler/ob/sim/sim_ob_validator.cppm
[printer]: ../../ob_printer.h
[config]: config/deribit_feed_replay.json
[raw]: ../../md_printer.h
[spec]: https://docs.deribit.com/api-reference/market-data/public-get_instrument

<!-- Reviewed and approved -->