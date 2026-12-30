# `nom::instrument_store`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

The store owns the instrument definitions for the lifetime of the assembly and serves as a
reference database for instrument information. Live subscribers, replay streams and book
builders share the same internally assigned instrument IDs. This makes it possible to
create efficient instrument-specific processing workflows using a flat array indexed by
instrument ID.

## Configuration

The store reads the top-level `instruments` array during assembly construction. Each entry
supplies a qualified symbol, tick size, lot size, and minimum order size. This is the
minimum set of fields required by a trading system. More fields, such as instrument
classification and underlying assets, will be added later.

```json
{
  "instruments": [
    {"symbol": "okx_spot.BTC-USDT", "tick_size": 0.1, "lot_size": 0.00000001, "min_ord_size": 0.00001}
  ]
}
```

## Exposed context

| Accessor | Expected use |
| --- | --- |
| `ctx.instruments()` | Enumerate all instruments in configuration order. The read-only vector defines the ID space for native and simulated books. |
| `ctx.get_instrument(symbol)` | Resolve a qualified `nom::symbol` to a `const nom::instrument&`. An unknown symbol throws `std::out_of_range`. |
| `ctx.get_instrument(id)` | Look up a record by a `nom::inst_id` issued by this store. This overload indexes the vector directly and requires a valid ID. |

The store keeps the records at stable addresses, so nodes can retain a read-only instrument
reference for the lifetime of the assembly.

## Emitted events

None. Nodes discover instruments through the context.

## Processed events

None. The store is ready when assembly construction finishes, before `nom::event::app_start`.

## Internal logic

An instrument's ID is its zero-based position in the configured `instruments` list. Moving
an entry changes its ID. Use `ctx.get_instrument(symbol).id` to find the ID for a qualified
symbol in the current assembly. In `nom::feed_handler`, all exchange feeds update the
parent's native books using these IDs.

`validate_instruments()` checks the count, calls `instrument::validate()` on each
entry and rejects duplicate qualified symbols. The 16-bit ID reserves `65535` as
invalid, so a store can hold up to 65,535 instruments.

The store validates the entire list before calling `prepare_instruments()`.
Preparation copies each entry, calls `instrument::init(id)` on the copy and
indexes it by symbol. The configuration remains unchanged. Native and simulated
books share the same read-only instrument and its format.

[Feed handler module][feed] · [Market types][market] · [Store implementation][store]

[feed]: README.md
[market]: market/README.md
[store]: ../../src/feed_handler/instrument_store.cppm

<!-- Reviewed and approved -->