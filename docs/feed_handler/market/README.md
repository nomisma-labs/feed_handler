# Market module

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

[nom.market][module] gives live feeds, replay sources, and trading strategies
a common way to identify instruments and describe their trading parameters.

For example, a strategy may compare the BTC/USDT spot price on OKX with the
price of the BTC/USDT perpetual swap. The spot pair and the swap are separate
instruments. Each has its own symbol, trading parameters, and order book.

## Composition

| Concept | Meaning |
| --- | --- |
| [Exchange][exchange] | A trading venue. The platform treats `okx_spot` and `okx_perp` as separate venues. |
| [Symbol][symbol] | The venue paired with the instrument's native name, preserving its case and separators. |
| [Instrument][instrument] | A product traded on a particular venue, identified by its symbol and described by its trading parameters. |
| [Instrument ID][id] | A number that identifies the instrument within one application instance. |
| [Instrument handle][instrument] | A read-only reference to the instrument definition shared by the application's components. |
| [Display format][instrument] | The number of decimal places used to show prices and quantities. |
| [Side][side] | The direction of a trade or order. In an order book, buy orders are bids and sell orders are asks. |

The [design rationale][design] explains why the platform preserves native
instrument names and assigns IDs locally.

## Configuration

The first dot in a qualified symbol separates the venue from the instrument
name. In `okx_perp.BTC-USDT-SWAP`, the venue is `okx_perp` and the name
used by OKX is `BTC-USDT-SWAP`.

Each instrument has three trading parameters. All three must be finite and
positive.

- `tick_size` is the smallest price increment.
- `lot_size` is the smallest quantity increment.
- `min_ord_size` is the minimum quantity for a single order.

The following example uses illustrative values for the perpetual swap.

```json
{
    "symbol": "okx_perp.BTC-USDT-SWAP",
    "tick_size": 0.25,
    "lot_size": 1,
    "min_ord_size": 2
}
```

## Identity and lifetime

The [instrument store][store] assigns IDs in configuration order, starting
at zero. If the swap is the second instrument in the list, its ID is `1`.
The native and simulation order book builders both use that ID to find
their respective books for the swap without looking up its symbol again.

Reordering the list can change an instrument's ID. Use the qualified symbol
to identify the same instrument across runs.

The store owns the instrument definitions for the lifetime of the assembly.
Components can share a handle to a definition for as long as the store exists.

## Price and quantity precision

The tick size determines how many decimal places to display for prices.
In the example, each tick is `0.25`, so consecutive prices such as
`100.00`, `100.25`, and `100.50` use two decimal places.

The lot size determines how many decimal places to display for quantities.
A lot size of `1` means quantities are whole contracts. With a minimum order
size of `2`, the first three permitted order sizes are `2`, `3`, and `4` contracts.

[module]: ../../../src/market/market.cppm
[store]: ../instrument_store.md
[exchange]: ../../../src/market/exchange.cppm
[symbol]: ../../../src/market/symbol.cppm
[instrument]: ../../../src/market/instrument.cppm
[id]: ../../../src/market/inst_id.cppm
[side]: ../../../src/market/side.cppm
[design]: DESIGN.md

<!-- Reviewed and approved -->