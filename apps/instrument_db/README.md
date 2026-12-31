# instrument_db

`instrument_db` reads the `instruments` array from a JSON file, validates each
entry, and prints one instrument per line in configuration order.

## Run the example

Run these commands from the root of the `feed_handler` repository.

```bash
cmake --preset dev
cmake --build --preset dev --target instrument_db
NOM_CONFIG_DIR=../config build/dev/bin/instrument_db
```

The app resolves `NOM_CONFIG_DIR=../config` relative to the executable's
directory and finds the [example configuration][config] at
`build/dev/config/instrument_db/instrument_db.json`. Use `--config <file>`
to select another file. Add `--check-config` to print a validation report
and exit before listing the instruments.

Each line shows `id=INVALID` because the app prints the definitions directly
from the configuration. The [instrument store][store] assigns zero-based IDs
to its own copies during assembly construction.

## Example instruments

The example configuration defines four instruments on OKX. It lists the
`BTC-USDT` and `ETH-USDT` spot pairs and their perpetual swaps.

| Configuration field | Meaning |
| --- | --- |
| `symbol` | Exchange-qualified symbol, such as `okx_spot.BTC-USDT`. |
| `tick_size` | Minimum price increment. |
| `lot_size` | Minimum increment in order size. |
| `min_ord_size` | Minimum order size. |

The app checks that all three size values are finite and positive.

[config]: config/instrument_db.json
[store]: ../../docs/feed_handler/instrument_store.md#internal-logic

<!-- Reviewed and approved -->