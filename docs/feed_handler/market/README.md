# Market foundation types

Link `nom::market` and use `import nom.market;`. For an installed package,
call `find_package(feed_handler CONFIG REQUIRED)` first.

See the [design rationale][design] for this module.

## Configuration

A `nom::exchange` identifies a market such as `okx_perp`. A `nom::symbol` pairs
that exchange with its instrument name. Both use JSON strings in `NOM_JCONFIG`
fields. A qualified symbol such as `okx_perp.BTC-USDT-SWAP` splits at the first
dot, so an instrument name can itself contain dots.

A `nom::instrument` requires a qualified symbol and three sizes. Call
`instrument::validate()` before assigning an ID to check that `tick_size`,
`lot_size` and `min_ord_size` are finite and strictly positive.

```json
{
    "symbol": "okx_perp.BTC-USDT-SWAP",
    "tick_size": 0.25,
    "lot_size": 1,
    "min_ord_size": 2
}
```

## Identity and lifetime

The `id` field has type `nom::inst_id` and holds the instrument's internal storage
index. A freshly loaded instrument has the reserved ID 65535 until storage assigns
its index. `is_valid()` checks whether an ID has been assigned. A default
`instrument{}` also has an invalid symbol and zero sizes.

A `nom::instrument_ptr` constructed from an instrument lvalue provides read-only
access through `*` and `->`. The instrument must outlive the handle and stay at the
same address. A default handle refers to the shared, read-only `instrument::invalid`.
Instruments and handles compare by ID, including comparisons with a handle on
either side of an instrument.

Both `operator<<` and `fmt::format` print the ID, symbol and three sizes. A
handle prints in the short form `instrument_ptr{okx_perp.BTC-USDT-SWAP}`.

## Price and quantity precision

`instrument_store` calls `instr.init(id)` once to assign `instr.id` and compute
`instr.format`. Both fields are excluded from JSON. The formatter derives
`price_places` from `tick_size` and `qty_places` from `lot_size`. For the example
above, prices use two decimal places and quantities use zero.

For a standalone instrument, check `instr.validate()` before calling
`instr.init(id)`. Treat the initialized instrument as immutable. If you change
the tick or lot size in a copy, validate and initialize the copy before use.

[design]: DESIGN.md
