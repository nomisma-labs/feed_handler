# `nom::okx::ob_builder`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

Builds the native order book for each configured instrument from OKX snapshots and incremental
depth updates. It also translates OKX ticker and trade rows into platform events. Only book
rows change resting levels.

## Configuration

The standalone builder creates one empty native book for every entry in `ctx.instruments()`
during assembly construction. Inside `nom::feed_handler`, each child builder works on a view
of the parent’s books. It has no JSON settings of its own.

To drive a simulation book, derive the assembly's `custom_traits` from `nom::ob::builder_traits`
and set `emit_ob_level_updates` to `true`. The default is `false`. This compile-time switch
controls only the per-level notifications. [Example assembly][example]

## Exposed context

`ctx.curr_native_ob()` returns the book for `ctx.feed_instrument()` as a `const nom::ob::order_book&`.
During `nom::event::finish_ob_update`, read the completed bids and asks from that book
and the delivery time from `ctx.current_time()`. The symbol is `book.instr_ptr->symbol`.
Use `ctx.get_native_ob(id)` to inspect another book by its store-issued ID.

## Emitted events

The platform events below belong to `nom::event`.

| Response | When it fires and what it carries |
| --- | --- |
| `start_ob_snapshot` | One empty header before the builder clears the native book. |
| `start_ob_update` | One empty header before the builder applies an incremental update. |
| `sim::ob_level_update<Side>` | When enabled, carries the price and absolute resting quantity after the builder applies a level. A deletion carries zero. |
| `finish_ob_update` | Once per completed book row, including an empty row. Read the updated book from context. |
| `ticker` | One valid two-sided quote. Carries numeric `bid` and `ask` levels. |
| `trade` | One valid trade. Carries numeric `price` and `qty`, taker `side` and an owning `std::string trade_id`. |

The builder reuses its platform ticker and trade objects. Copy values that must survive their
synchronous callbacks.

## Processed events

The inputs are empty `nom::okx::event` notifications. The builder reads their fields from
`ctx.feed_data()` during each callback.

- `start_snapshot` selects and clears the native book for `ctx.feed_instrument()`.
  `start_depth_update` selects the existing book and keeps its levels.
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

[example]: ../../apps/okx/okx_feed_replay/main.cpp
[feed]: README.md
[builder]: ../../src/feed_handler/okx/okx_ob_builder.cppm
[events]: ../../src/feed_handler/ob_events.cppm
