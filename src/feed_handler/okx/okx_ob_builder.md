# `nom::okx::ob_builder`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

Builds the native order book for each configured instrument from OKX snapshots and incremental
depth updates. It also translates OKX ticker and trade rows into platform events. Only book
rows change resting levels.

## Configuration

The builder creates one empty native book for every entry in `ctx.instruments()` during
assembly construction. It has no JSON settings of its own.

To drive a simulation book, derive the assembly's `custom_traits` from `nom::ob::builder_traits`
and set `emit_sim_ob_update_events` to `true`. The default is `false`. This compile-time switch
controls the three `nom::event::sim` responses. [Example assembly][example]

## Exposed context

`ctx.curr_native_ob()` returns the active instrument's book as a `const nom::ob::order_book&`.
Read it during `nom::event::finish_ob_update` to see both sides after the whole row has been
applied. `book.ts` holds the capture receive time and `book.instr_ptr->symbol` identifies the
instrument. Use `ctx.get_native_ob(id)` to inspect another book by its store-issued ID.

## Emitted events

The platform events below belong to `nom::event`.

| Response | When it fires and what it carries |
| --- | --- |
| `finish_ob_update` | Once per completed book row, including an empty row, with either setting of the simulation switch. This empty event tells consumers to read the book from context. |
| `ticker` | One valid two-sided quote. Carries numeric `bid` and `ask` levels, `received_at`, and `exchange_time`. |
| `trade` | One valid trade. Carries numeric `price` and `qty`, taker `side`, an owning `std::string trade_id`, `received_at`, and `exchange_time`. |
| `sim::ob_reset` | Simulation enabled, snapshot only. Native has cleared both sides. This empty event tells the sim builder to clear the same instrument in one operation. |
| `sim::start_ob_update` | Simulation enabled, every book row. Carries the record's `received_at` and the row's `exchange_time` before any levels. On a snapshot it follows the reset. |
| `sim::ob_level_update<Side>` | Simulation enabled, after applying one level. Carries the price and absolute resting quantity. A deletion carries zero. |

The builder reuses its platform ticker and trade objects. Copy values that must survive their
synchronous callbacks.

## Processed events

The inputs are empty `nom::okx::event` notifications. The builder reads their fields from
`ctx.okx_feed_data()` during each callback.

- `start_snapshot` selects and clears the native book for `ctx.current_instrument()`.
  `start_depth_update` selects the existing book. Both set `book.ts` to `received_at`.
- `level<Side>` supplies one bid or ask through `level.price` and `level.qty`.
  `finish_depth_update` closes either kind of book row.
- `ticker` requires a valid price and quantity on both sides. `trade` takes the price, quantity,
  ID, and side from the parser. An invalid numeric value logs an error and skips that ticker or trade.

## Internal logic

`nom::ob::price` and `nom::ob::qty` both use `boost::decimal::decimal_fast64_t` in market units.
The builder parses each entire text field. Prices must be finite and may be negative or zero.
Quantities must be finite and nonnegative. A bad level is logged and skipped individually.

Bids are sorted highest first and asks lowest first in intrusive lists. A cursor per side advances
through ordered updates and restarts at the front for a repeated or out-of-order price behind it.
A positive quantity inserts a new level or replaces the quantity at that price in place. Zero
removes a resting level. Deleting an absent price produces no simulation event. A replacement
snapshot invalidates references to all previous levels, even when a price reappears.

[Feed handler module][feed] · [Native builder][builder] · [Platform event types][events]

[example]: ../../../apps/okx/okx_feeder/main.cpp
[feed]: ../../../docs/feed_handler/README.md
[builder]: okx_ob_builder.cppm
[events]: ../ob/ob_events.cppm
