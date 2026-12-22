# deribit_feed_replay

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

Replay Deribit spot and perpetual captures through the [same assembly as OKX](../../okx/okx_feed_replay/README.md).
The [application](main.cpp) imports `nom.feed_handler.deribit` and uses
`nom::deribit::feed_parser` and `nom::deribit::ob_builder`. The file feeder selects the instrument
and supplies the receive time. The simulation validator compares every level of the native and
simulated books after each snapshot or change. The printer shows the ten best levels per side.

## Run

From the repository root, set `NOM_MD_DATA_DIR` to the directory containing the capture sessions.
The bundled example data also works.

```sh
cmake --preset complete
cmake --build --preset complete --target deribit_feed_replay
export NOM_MD_DATA_DIR="$PWD/external/example_data"
build/complete/bin/deribit_feed_replay --config build/complete/config/deribit_feed_replay/deribit_feed_replay.json
```

The [sample config](config/deribit_feed_replay.json) replays 20 BTC spot records.
To replay all four streams, replace the `file_feeder` object with the contents of
`file_feeder_example`. The file feeder merges the two hourly files for each instrument
by receive time. Each subscription acknowledgement prints only its raw record.

## Deribit messages

The parser reads the JSON-RPC subscription topic from `params.channel`. Each book snapshot
replaces both sides. A change must reference the previous `change_id` for that instrument
through `prev_change_id`. A gap stops replay before the affected row reaches either book.
The `new` and `change` actions set the absolute amount at a price. A `delete` removes that price.

Each ticker supplies the best prices and amounts. Each entry in a trades array produces a
separate trade with its own exchange timestamp and the receive time of the entire message.
Quantities use Deribit's `amount` throughout. For BTC-PERPETUAL, an amount of 20 represents
two contracts. The sample uses the instrument catalog's `tick_size`, `contract_size` and
`min_trade_amount` for `tick_size`, `lot_size` and `min_ord_size`, respectively.
