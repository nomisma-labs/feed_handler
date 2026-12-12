# instrument_db

This example loads a list of instruments and prints one per line in configuration order.
Run it from the repository root with the example configuration.

```bash
cmake --preset dev
cmake --build --preset dev --target instrument_db
NOM_CONFIG_DIR=../config build/dev/bin/instrument_db
```

Use `--config <file>` to select another configuration. The output shows `id=INVALID`
because instrument IDs are assigned when instruments enter storage.

The four symbols in the [example configuration][config] match the
[OKX captures][captures] from December 8, 2026. The sizes come from OKX's December 9
public instrument lists for `SPOT` and `SWAP`. The config maps `tickSz` to `tick_size`,
`lotSz` to `lot_size`, and `minSz` to `min_ord_size`. OKX expresses lot and minimum
order sizes in the base currency for spot and in contracts for perpetuals.

[config]: config/instrument_db.json
[captures]: ../../external/example_data
