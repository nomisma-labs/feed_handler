# `nom::okx::ob_builder`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

The [OKX OB builder][builder] node builds the native order book for each configured instrument from OKX snapshots
and incremental depth updates. It also translates OKX ticker and trade rows into platform events.

## Configuration

The standalone builder creates one empty native book for every entry in `ctx.instruments()`
during assembly construction.

For simulation, you must set `nom::ob::builder_traits::emit_ob_level_updates = true`
in the assembly's `custom_traits`. This compile-time switch controls whether the builder
emits the level events used to construct the Sim OB. [Example assembly][example]

## Exposed context

`ctx.curr_native_ob()` returns the book for `ctx.feed_instrument()`. The OB builder emits
`nom::event::finish_ob_update` to signal that OB construction is complete.
`ctx.get_native_ob(id)` exposes a book by its instrument ID.

## Emitted events

| Response | When it fires and what it carries |
| --- | --- |
| `nom::event::start_ob_snapshot` | One empty header before the builder clears the native book. |
| `nom::event::start_ob_update` | One empty header before the builder applies an incremental update. |
| `nom::event::sim::ob_level_update<Side>` | When enabled, carries the price and absolute resting quantity after the builder applies a level. A deletion carries zero. |
| `nom::event::finish_ob_update` | Once per completed book row, including an empty row. Read the updated book from the context. |
| `nom::event::ticker` | One valid two-sided quote. Carries numeric `bid` and `ask` levels. |
| `nom::event::trade` | One valid trade. Carries numeric `price` and `qty`, the taker `side`, and an owning `std::string trade_id`. |

The builder reuses its platform ticker and trade objects. Copy values that must survive their
synchronous callbacks.

## Processed events

During each callback, the builder reads the event fields that the [OKX feed parser](okx_feed_parser.md)
exposes through `ctx.feed_data()`.

- `nom::okx::event::start_snapshot` selects and clears the native book for `ctx.feed_instrument()`.
- `nom::okx::event::start_depth_update` selects the existing book and keeps its levels.
- `nom::okx::event::level<Side>` supplies one bid or ask through `level.price` and `level.qty`.
- `nom::okx::event::finish_depth_update` closes either kind of book row.
- `nom::okx::event::ticker` requires a valid price and quantity on both sides.
- `nom::okx::event::trade` takes the price, quantity, ID, and side from the parser.

## Internal logic

The [order book types][types] `nom::ob::price` and `nom::ob::qty` currently alias
`nom::price` and `nom::qty` from [nom.market][market].
The builder parses each entire text field. Prices must be finite and may be negative or zero.
Quantities must be finite and nonnegative.

Bids are sorted highest first and asks lowest first in intrusive lists. A cursor per side advances
through ordered updates and restarts at the front for a repeated or out-of-order price behind it.
A positive quantity inserts a new level or replaces the quantity at that price in place. Zero
removes a resting level. A replacement snapshot clears and repopulates all OB levels.

[Feed handler module][feed] · [Native OKX OB builder][builder] · [Platform event types][events]

[example]: ../../apps/okx/okx_feed_replay/main.cpp
[feed]: README.md
[builder]: ../../src/feed_handler/okx/okx_ob_builder.cppm
[events]: ../../src/feed_handler/ob_events.cppm
[types]: ../../src/feed_handler/ob/types.cppm
[market]: https://github.com/nomisma-labs/market/blob/master/docs/market/README.md

<!-- Reviewed and approved -->